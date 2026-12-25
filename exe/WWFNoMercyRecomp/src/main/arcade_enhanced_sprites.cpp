// arcade_enhanced_sprites.cpp: Native first-launch / rescan 4x sprite upscaler for Enhanced Mode.
//
// Reads 2D UI/HUD/menu/portrait TEX\0 assets directly from the player's local ROMs on first launch
// (or when ROMs change / content\reimport.txt is present), upscales each whole image once in pure C++
// (4x edge-directed xBR for crisp HUD/fonts/banners/icons; 4x anti-ringing Lanczos-3 + RCAS for
// wrestler portraits, arena previews, and painted menu backgrounds), and saves them into a single
// compact persistent pack: content\enhanced_sprites.pak (endures across launches and game updates).
//
// Runtime in Enhanced Mode:
//   1. Player texturepacks\ always take priority if installed.
//   2. Pre-built content\enhanced_sprites.pak serves both whole TEX\0 sprites and arbitrary 0xF4
//      overlapping sub-tiles cropped directly out of the pre-upscaled 4x whole image (ZERO seams!).
//   3. Dynamic 2D text (wrestler nameplates, custom CAW names, palette-flashing HUD states) uses the
//      same native 4x edge-directed scaler on first upload and stays cached in VRAM.
//   4. Classic Mode completely bypasses this system for 100% authentic original N64 pixels.
#include "arcade_enhanced_sprites.h"
#include "arcade_host.h"
#include "arcade_startup_status.h"
#include "../romimport/ri_core.h"
#include "../romimport/ri_roms.h"
#include "miniz.h"
#include "json/json.hpp"
#define XXH_INLINE_ALL
#include "xxHash/xxh3.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <list>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <unordered_set>

namespace arcade_enhanced_sprites {

namespace {

namespace fs = std::filesystem;

constexpr char kPackMagic[8] = { 'U', 'N', 'M', 'E', 'S', 'P', '0', '1' };
constexpr uint32_t kPackVersion = 4u;
constexpr uint32_t kScale = 4u;
constexpr uint32_t kFlagCompressed = 1u;
constexpr uint32_t kFlagPhoto = 2u;

#pragma pack(push, 1)
struct PackHeader {
    char magic[8];
    uint32_t version;
    uint32_t entry_count;
    uint64_t index_offset;
};

struct PackEntry {
    uint64_t hash;
    uint64_t data_offset;
    uint32_t comp_size;
    uint32_t raw_size;
    uint16_t up_w;
    uint16_t up_h;
    uint32_t flags;
};
#pragma pack(pop)

// Exact match to arcade_view.cpp::rgba5551(u32 v) so XXH3 hashes match bit-for-bit.
inline uint32_t rgba5551(uint32_t v) {
    const uint32_t r = ((v >> 11) & 31u) * 255u / 31u;
    const uint32_t g = ((v >> 6) & 31u) * 255u / 31u;
    const uint32_t b = ((v >> 1) & 31u) * 255u / 31u;
    return r | (g << 8) | (b << 16) | (((v & 1u) ? 255u : 0u) << 24);
}

inline uint8_t clamp_u8(int v) {
    return static_cast<uint8_t>(v < 0 ? 0 : (v > 255 ? 255 : v));
}

inline uint8_t clamp_u8_f(float v) {
    const int iv = static_cast<int>(std::lround(v));
    return clamp_u8(iv);
}

// Bleed opaque neighbor RGB into fully transparent (alpha == 0) pixels so edge interpolation
// never pulls black or magenta garbage across sprite silhouettes.
void bleed_transparent_rgb(std::vector<uint8_t>& rgba, uint32_t w, uint32_t h) {
    if (w < 2u || h < 2u) return;
    const size_t npix = size_t(w) * size_t(h);
    std::vector<uint8_t> filled(npix, 0u);
    bool has_zero = false, has_opaq = false;
    for (size_t i = 0; i < npix; ++i) {
        const uint8_t a = rgba[i * 4u + 3u];
        if (a == 0u) has_zero = true;
        else { filled[i] = 1u; has_opaq = true; }
    }
    if (!has_zero || !has_opaq) return;
    for (int pass = 0; pass < 3; ++pass) {
        std::vector<uint8_t> tmp = rgba;
        std::vector<uint8_t> next_filled = filled;
        bool any = false;
        for (uint32_t y = 0; y < h; ++y) {
            const uint32_t y0 = y ? y - 1u : 0u;
            const uint32_t y1 = (y + 1u < h) ? y + 1u : h - 1u;
            for (uint32_t x = 0; x < w; ++x) {
                const size_t idx = size_t(y) * w + x;
                if (filled[idx]) continue;
                const uint32_t x0 = x ? x - 1u : 0u;
                const uint32_t x1 = (x + 1u < w) ? x + 1u : w - 1u;
                uint32_t sr = 0, sg = 0, sb = 0, cnt = 0;
                for (uint32_t ny = y0; ny <= y1; ++ny) {
                    for (uint32_t nx = x0; nx <= x1; ++nx) {
                        const size_t nidx = size_t(ny) * w + nx;
                        if (filled[nidx]) {
                            sr += rgba[nidx * 4u + 0u];
                            sg += rgba[nidx * 4u + 1u];
                            sb += rgba[nidx * 4u + 2u];
                            cnt++;
                        }
                    }
                }
                if (cnt > 0u) {
                    tmp[idx * 4u + 0u] = static_cast<uint8_t>(sr / cnt);
                    tmp[idx * 4u + 1u] = static_cast<uint8_t>(sg / cnt);
                    tmp[idx * 4u + 2u] = static_cast<uint8_t>(sb / cnt);
                    next_filled[idx] = 1u;
                    any = true;
                }
            }
        }
        rgba.swap(tmp);
        filled.swap(next_filled);
        if (!any) break;
    }
}

// ---- Cleanroom 4x Edge-Directed xBR Pixel-Art Upscaler -----------------------------------------------
// Analyzes each pixel's 5x5 neighborhood in perceptual YCbCr + alpha space to detect 45-deg,
// 26.6-deg (2:1), and 63.4-deg (1:2) diagonal edges and render crisp anti-aliased 4x curves
// while preserving sharp horizontal/vertical lines and zero transparent-edge dark fringes.
struct Px {
    uint8_t r, g, b, a;
};

inline Px load_px(const uint8_t* src, uint32_t w, uint32_t h, int x, int y) {
    x = std::clamp(x, 0, int(w) - 1);
    y = std::clamp(y, 0, int(h) - 1);
    const uint8_t* p = src + (size_t(y) * w + size_t(x)) * 4u;
    return { p[0], p[1], p[2], p[3] };
}

inline int px_dist(Px p1, Px p2) {
    const int da = std::abs(int(p1.a) - int(p2.a));
    // If both pixels are fully transparent, treat as identical regardless of RGB.
    if (p1.a == 0 && p2.a == 0) return 0;
    const int dr = std::abs(int(p1.r) - int(p2.r));
    const int dg = std::abs(int(p1.g) - int(p2.g));
    const int db = std::abs(int(p1.b) - int(p2.b));
    // Perceptual YCbCr distance weighted alongside alpha difference.
    const int dy = (299 * dr + 587 * dg + 114 * db) / 1000;
    const int du = std::abs((-169 * (int(p1.r) - int(p2.r)) - 331 * (int(p1.g) - int(p2.g)) + 500 * (int(p1.b) - int(p2.b))) / 1000);
    const int dv = std::abs(( 500 * (int(p1.r) - int(p2.r)) - 419 * (int(p1.g) - int(p2.g)) -  81 * (int(p1.b) - int(p2.b))) / 1000);
    return dy * 48 + du * 7 + dv * 6 + da * 56;
}

inline bool px_eq(Px p1, Px p2) {
    return px_dist(p1, p2) < 1200;
}

// Premultiplied-alpha blend: dst = dst * (1 - num/den) + src * (num/den)
inline Px blend_px(Px dst, Px src, int num, int den) {
    const int w1 = den - num;
    const int w2 = num;
    const int a_out = (int(dst.a) * w1 + int(src.a) * w2 + (den / 2)) / den;
    if (a_out <= 0) {
        return { dst.r, dst.g, dst.b, 0 };
    }
    // Weight RGB by alpha so transparent texels never darken opaque outlines.
    const int wa1 = w1 * int(dst.a);
    const int wa2 = w2 * int(src.a);
    const int wat = wa1 + wa2;
    if (wat <= 0) return { dst.r, dst.g, dst.b, clamp_u8(a_out) };
    const int r = (int(dst.r) * wa1 + int(src.r) * wa2 + (wat / 2)) / wat;
    const int g = (int(dst.g) * wa1 + int(src.g) * wa2 + (wat / 2)) / wat;
    const int b = (int(dst.b) * wa1 + int(src.b) * wa2 + (wat / 2)) / wat;
    return { clamp_u8(r), clamp_u8(g), clamp_u8(b), clamp_u8(a_out) };
}

// Applies one rotated quadrant of the 4x xBR kernel to the 4x4 output block for center pixel pe.
inline void xbr4_quadrant(Px pe, Px pi, Px ph, Px pf, Px pg, Px pc, Px pd, Px pb,
                          Px f4, Px i4, Px h5, Px i5,
                          Px& n15, Px& n14, Px& n11, Px& n3, Px& n7, Px& n10, Px& n13, Px& n12) {
    const bool eq_eh = px_eq(pe, ph);
    const bool eq_ef = px_eq(pe, pf);
    if (eq_eh || eq_ef) return;

    const int e = px_dist(pe, pc) + px_dist(pe, pg) + px_dist(pi, h5) + px_dist(pi, f4) + 4 * px_dist(ph, pf);
    const int i = px_dist(ph, pd) + px_dist(ph, i5) + px_dist(pf, i4) + px_dist(pf, pb) + 4 * px_dist(pe, pi);
    if (e >= i) return;

    const Px col = (px_dist(pe, pf) <= px_dist(pe, ph)) ? pf : ph;
    const bool do_line = (!px_eq(pf, pb) && !px_eq(ph, pd)) ||
                         (px_eq(pe, pi) && !px_eq(pf, i4) && !px_eq(ph, i5)) ||
                         px_eq(pe, pg) || px_eq(pe, pc);
    if (!do_line) {
        // Gentle corner anti-aliasing when not a strong continuous edge.
        n15 = blend_px(n15, col, 1, 2);
        return;
    }

    const int ke = px_dist(pf, pg);
    const int ki = px_dist(ph, pc);
    const bool ex2 = !px_eq(pe, pc) && !px_eq(pb, pc);
    const bool ex3 = !px_eq(pe, pg) && !px_eq(pd, pg);

    const bool left_21 = (ke * 2 <= ki) && ex3;
    const bool up_12   = (ki * 2 <= ke) && ex2;

    if (left_21 && up_12) {
        // Both shallow & steep constraints satisfied -> full smooth corner bevel.
        n15 = col;
        n14 = col;
        n11 = col;
        n13 = blend_px(n13, col, 3, 4);
        n7  = blend_px(n7,  col, 3, 4);
        n10 = blend_px(n10, col, 1, 2);
        n12 = blend_px(n12, col, 1, 4);
        n3  = blend_px(n3,  col, 1, 4);
    } else if (left_21) {
        // 26.6-degree (2:1) horizontal-leaning diagonal edge.
        n15 = col;
        n14 = col;
        n13 = blend_px(n13, col, 3, 4);
        n12 = blend_px(n12, col, 1, 4);
        n11 = blend_px(n11, col, 3, 4);
        n10 = blend_px(n10, col, 1, 4);
    } else if (up_12) {
        // 63.4-degree (1:2) vertical-leaning diagonal edge.
        n15 = col;
        n11 = col;
        n7  = blend_px(n7,  col, 3, 4);
        n3  = blend_px(n3,  col, 1, 4);
        n14 = blend_px(n14, col, 3, 4);
        n10 = blend_px(n10, col, 1, 4);
    } else {
        // Crisp 45-degree diagonal edge.
        n15 = col;
        n14 = blend_px(n14, col, 3, 4);
        n11 = blend_px(n11, col, 3, 4);
        n10 = blend_px(n10, col, 1, 4);
    }
}

void upscale_xbr_4x(const uint8_t* src, uint32_t w, uint32_t h, std::vector<uint8_t>& dst) {
    std::vector<uint8_t> clean(src, src + size_t(w) * size_t(h) * 4u);
    bleed_transparent_rgb(clean, w, h);

    const uint32_t ow = w * kScale;
    const uint32_t oh = h * kScale;
    dst.resize(size_t(ow) * size_t(oh) * 4u);

    for (uint32_t y = 0; y < h; ++y) {
        const int iy = int(y);
        for (uint32_t x = 0; x < w; ++x) {
            const int ix = int(x);
            // 5x5 stencil around center pixel E
            const Px a1 = load_px(clean.data(), w, h, ix - 1, iy - 2);
            const Px b1 = load_px(clean.data(), w, h, ix,     iy - 2);
            const Px c1 = load_px(clean.data(), w, h, ix + 1, iy - 2);

            const Px a0 = load_px(clean.data(), w, h, ix - 2, iy - 1);
            const Px pa = load_px(clean.data(), w, h, ix - 1, iy - 1);
            const Px pb = load_px(clean.data(), w, h, ix,     iy - 1);
            const Px pc = load_px(clean.data(), w, h, ix + 1, iy - 1);
            const Px c4 = load_px(clean.data(), w, h, ix + 2, iy - 1);

            const Px d0 = load_px(clean.data(), w, h, ix - 2, iy);
            const Px pd = load_px(clean.data(), w, h, ix - 1, iy);
            const Px pe = load_px(clean.data(), w, h, ix,     iy);
            const Px pf = load_px(clean.data(), w, h, ix + 1, iy);
            const Px f4 = load_px(clean.data(), w, h, ix + 2, iy);

            const Px g0 = load_px(clean.data(), w, h, ix - 2, iy + 1);
            const Px pg = load_px(clean.data(), w, h, ix - 1, iy + 1);
            const Px ph = load_px(clean.data(), w, h, ix,     iy + 1);
            const Px pi = load_px(clean.data(), w, h, ix + 1, iy + 1);
            const Px i4 = load_px(clean.data(), w, h, ix + 2, iy + 1);

            const Px g5 = load_px(clean.data(), w, h, ix - 1, iy + 2);
            const Px h5 = load_px(clean.data(), w, h, ix,     iy + 2);
            const Px i5 = load_px(clean.data(), w, h, ix + 1, iy + 2);

            // 4x4 output block initialized with edge-aware smooth-gradient interpolation:
            //  - Across hard edges (text, outlines, alpha cutouts, dist >= 2200): stays 100% crisp E so xBR stays razor-sharp.
            //  - Across soft low-contrast gradients (metallic spirit-bar chrome, shaded logo bevels, dist < 2200): smoothly
            //    interpolates subpixels so chrome plates & shaded interiors look HD instead of chunky 4x4 blocks!
            Px e[16];
            if (pe.a >= 16u) {
                constexpr int kSoftMax = 2200;
                auto soft_gate = [&](Px n) -> int {
                    if (std::abs(int(pe.a) - int(n.a)) > 16) return 0;
                    const int d = px_dist(pe, n);
                    if (d >= kSoftMax) return 0;
                    return ((kSoftMax - d) * 256) / kSoftMax;
                };
                const int ga = soft_gate(pa), gb = soft_gate(pb), gc = soft_gate(pc);
                const int gd = soft_gate(pd), gf = soft_gate(pf);
                const int gg = soft_gate(pg), gh = soft_gate(ph), gi = soft_gate(pi);
                if ((ga | gb | gc | gd | gf | gg | gh | gi) == 0) {
                    for (int k = 0; k < 16; ++k) e[k] = pe;
                } else {
                    static constexpr int kOff[4] = { 3, 1, 1, 3 };
                    for (int sy = 0; sy < 4; ++sy) {
                        const Px vn = (sy < 2) ? pb : ph;
                        const int gv = (sy < 2) ? gb : gh;
                        const int fy = kOff[sy];
                        const int wy0 = 8 - fy;
                        for (int sx = 0; sx < 4; ++sx) {
                            const Px hn = (sx < 2) ? pd : pf;
                            const int gh_ = (sx < 2) ? gd : gf;
                            const Px dn = (sx < 2) ? ((sy < 2) ? pa : pg) : ((sy < 2) ? pc : pi);
                            const int gd_ = (sx < 2) ? ((sy < 2) ? ga : gg) : ((sy < 2) ? gc : gi);
                            const int fx = kOff[sx];
                            const int wx0 = 8 - fx;
                            const int w_e = wx0 * wy0 * 256;
                            const int w_h = fx * wy0 * gh_;
                            const int w_v = wx0 * fy * gv;
                            const int w_d = fx * fy * gd_;
                            const int wt = w_e + w_h + w_v + w_d;
                            const int r = (int(pe.r) * w_e + int(hn.r) * w_h + int(vn.r) * w_v + int(dn.r) * w_d + (wt / 2)) / wt;
                            const int g = (int(pe.g) * w_e + int(hn.g) * w_h + int(vn.g) * w_v + int(dn.g) * w_d + (wt / 2)) / wt;
                            const int b = (int(pe.b) * w_e + int(hn.b) * w_h + int(vn.b) * w_v + int(dn.b) * w_d + (wt / 2)) / wt;
                            e[sy * 4 + sx] = { clamp_u8(r), clamp_u8(g), clamp_u8(b), pe.a };
                        }
                    }
                }
            } else {
                for (int k = 0; k < 16; ++k) e[k] = pe;
            }

            // 0 deg (bottom-right)
            xbr4_quadrant(pe, pi, ph, pf, pg, pc, pd, pb, f4, i4, h5, i5,
                          e[15], e[14], e[11], e[3], e[7], e[10], e[13], e[12]);
            // 90 deg (top-right)
            xbr4_quadrant(pe, pc, pf, pb, pi, pa, ph, pd, b1, c1, f4, c4,
                          e[3], e[7], e[2], e[0], e[1], e[6], e[11], e[15]);
            // 180 deg (top-left)
            xbr4_quadrant(pe, pa, pb, pd, pc, pg, pf, ph, d0, a0, b1, a1,
                          e[0], e[1], e[4], e[12], e[8], e[5], e[2], e[3]);
            // 270 deg (bottom-left)
            xbr4_quadrant(pe, pg, pd, ph, pa, pi, pb, pf, h5, g5, d0, g0,
                          e[12], e[8], e[13], e[15], e[14], e[9], e[4], e[0]);

            for (uint32_t sy = 0; sy < 4u; ++sy) {
                uint8_t* row = dst.data() + (size_t(y * 4u + sy) * ow + size_t(x * 4u)) * 4u;
                for (uint32_t sx = 0; sx < 4u; ++sx) {
                    const Px& p = e[sy * 4u + sx];
                    row[sx * 4u + 0u] = p.r;
                    row[sx * 4u + 1u] = p.g;
                    row[sx * 4u + 2u] = p.b;
                    row[sx * 4u + 3u] = p.a;
                }
            }
        }
    }
}

// ---- Cleanroom 4x Anti-Ringing Lanczos-3 + RCAS Upscaler (Portraits, Belts, Backgrounds) -------------
inline float lanczos3(float x) {
    x = std::fabs(x);
    if (x < 1e-6f) return 1.0f;
    if (x >= 3.0f) return 0.0f;
    constexpr float kPi = 3.14159265358979323846f;
    const float px = kPi * x;
    const float px3 = px / 3.0f;
    return (std::sin(px) / px) * (std::sin(px3) / px3);
}

void upscale_photo_4x(const uint8_t* src, uint32_t w, uint32_t h, std::vector<uint8_t>& dst) {
    std::vector<uint8_t> clean(src, src + size_t(w) * size_t(h) * 4u);
    bleed_transparent_rgb(clean, w, h);

    const uint32_t ow = w * kScale;
    const uint32_t oh = h * kScale;

    // Precompute 4 sub-pixel phases of 6-tap Lanczos-3 kernel (exact center-aligned resampling).
    float kw[4][6];
    for (uint32_t ph = 0; ph < 4u; ++ph) {
        const float f = (float(ph) + 0.5f) / 4.0f - 0.5f; // [-0.375, -0.125, +0.125, +0.375]
        float sum = 0.0f;
        for (int t = 0; t < 6; ++t) {
            const float d = float(t - 2) - f;
            kw[ph][t] = lanczos3(d);
            sum += kw[ph][t];
        }
        for (int t = 0; t < 6; ++t) kw[ph][t] /= sum;
    }

    // Horizontal pass: w x h -> ow x h (float RGBA, premultiplied-safe with local anti-ringing clamp).
    std::vector<float> mid(size_t(ow) * size_t(h) * 4u);
    for (uint32_t y = 0; y < h; ++y) {
        const uint8_t* srow = clean.data() + size_t(y) * w * 4u;
        float* drow = mid.data() + size_t(y) * ow * 4u;
        for (uint32_t ox = 0; ox < ow; ++ox) {
            const int ix = int(ox / 4u);
            const uint32_t ph = ox & 3u;
            const int ix_next = (ph >= 2u) ? std::min(ix + 1, int(w) - 1) : std::max(ix - 1, 0);
            float acc[4] = { 0, 0, 0, 0 };
            for (int t = 0; t < 6; ++t) {
                const int sx = std::clamp(ix + (t - 2), 0, int(w) - 1);
                const float wt = kw[ph][t];
                const uint8_t* p = srow + size_t(sx) * 4u;
                acc[0] += p[0] * wt;
                acc[1] += p[1] * wt;
                acc[2] += p[2] * wt;
                acc[3] += p[3] * wt;
            }
            // Local anti-ringing clamp between the two nearest source samples.
            const uint8_t* p0 = srow + size_t(ix) * 4u;
            const uint8_t* p1 = srow + size_t(ix_next) * 4u;
            for (int c = 0; c < 4; ++c) {
                const float lo = float(std::min(p0[c], p1[c]));
                const float hi = float(std::max(p0[c], p1[c]));
                drow[ox * 4u + c] = std::clamp(acc[c], lo, hi);
            }
        }
    }

    // Vertical pass: ow x h -> ow x oh.
    std::vector<float> res(size_t(ow) * size_t(oh) * 4u);
    for (uint32_t oy = 0; oy < oh; ++oy) {
        const int iy = int(oy / 4u);
        const uint32_t ph = oy & 3u;
        const int iy_next = (ph >= 2u) ? std::min(iy + 1, int(h) - 1) : std::max(iy - 1, 0);
        float* drow = res.data() + size_t(oy) * ow * 4u;
        for (uint32_t ox = 0; ox < ow; ++ox) {
            float acc[4] = { 0, 0, 0, 0 };
            for (int t = 0; t < 6; ++t) {
                const int sy = std::clamp(iy + (t - 2), 0, int(h) - 1);
                const float wt = kw[ph][t];
                const float* p = mid.data() + (size_t(sy) * ow + ox) * 4u;
                acc[0] += p[0] * wt;
                acc[1] += p[1] * wt;
                acc[2] += p[2] * wt;
                acc[3] += p[3] * wt;
            }
            const float* p0 = mid.data() + (size_t(iy) * ow + ox) * 4u;
            const float* p1 = mid.data() + (size_t(iy_next) * ow + ox) * 4u;
            for (int c = 0; c < 4; ++c) {
                const float lo = std::min(p0[c], p1[c]);
                const float hi = std::max(p0[c], p1[c]);
                drow[ox * 4u + c] = std::clamp(acc[c], lo, hi);
            }
        }
    }

    // Gentle Contrast-Adaptive Sharpening (RCAS) for crisp facial detail without skin noise.
    dst.resize(size_t(ow) * size_t(oh) * 4u);
    constexpr float kSharp = 0.32f;
    for (uint32_t y = 0; y < oh; ++y) {
        const uint32_t ym = y ? y - 1u : 0u;
        const uint32_t yp = (y + 1u < oh) ? y + 1u : oh - 1u;
        for (uint32_t x = 0; x < ow; ++x) {
            const uint32_t xm = x ? x - 1u : 0u;
            const uint32_t xp = (x + 1u < ow) ? x + 1u : ow - 1u;
            const float* e = res.data() + (size_t(y)  * ow + x)  * 4u;
            const float* n = res.data() + (size_t(ym) * ow + x)  * 4u;
            const float* s = res.data() + (size_t(yp) * ow + x)  * 4u;
            const float* l = res.data() + (size_t(y)  * ow + xm) * 4u;
            const float* r = res.data() + (size_t(y)  * ow + xp) * 4u;
            uint8_t* out = dst.data() + (size_t(y) * ow + x) * 4u;
            for (int c = 0; c < 3; ++c) {
                const float mn = std::min({ e[c], n[c], s[c], l[c], r[c] });
                const float mx = std::max({ e[c], n[c], s[c], l[c], r[c] });
                const float amp = std::sqrt(std::clamp(std::min(mn, 255.0f - mx) / std::max(mx, 1.0f), 0.0f, 1.0f));
                const float wt = -kSharp * amp * 0.22f;
                const float v = (e[c] + wt * (n[c] + s[c] + l[c] + r[c])) / (1.0f + 4.0f * wt);
                out[c] = clamp_u8_f(std::clamp(v, mn, mx));
            }
            out[3] = clamp_u8_f(e[3]);
        }
    }
}

// Decodes a ROM TEX\0 file (CI4 or CI8 with embedded RGBA5551 TLUT) into RGBA8 pixels.
bool decode_tex0(const ri::Bytes& raw, uint32_t& out_w, uint32_t& out_h, uint8_t& out_bpp,
                 std::vector<uint8_t>& out_rgba) {
    if (raw.size() < 48u || std::memcmp(raw.data(), "TEX\0", 4) != 0) return false;
    const uint32_t w = ri::be16(raw, 4);
    const uint32_t h = ri::be16(raw, 6);
    const uint8_t bpp = raw[8];
    const uint8_t fmt = raw[9];
    const uint32_t pal_n = ri::be16(raw, 10);
    if (w == 0u || h == 0u || w > 512u || h > 512u) return false;
    if ((bpp != 4u && bpp != 8u) || fmt != 2u) return false;
    const size_t pal_bytes = size_t(pal_n) * 2u;
    const size_t pix_bytes = (size_t(w) * size_t(h) * size_t(bpp)) / 8u;
    if (16u + pal_bytes + pix_bytes > raw.size()) return false;

    uint32_t pal[256] = {};
    const uint32_t pal_lim = std::min<uint32_t>(pal_n, 256u);
    for (uint32_t i = 0; i < pal_lim; ++i) {
        pal[i] = rgba5551(ri::be16(raw, 16u + size_t(i) * 2u));
    }

    out_w = w;
    out_h = h;
    out_bpp = bpp;
    out_rgba.resize(size_t(w) * size_t(h) * 4u);
    uint32_t* dst = reinterpret_cast<uint32_t*>(out_rgba.data());
    const uint8_t* pix = raw.data() + 16u + pal_bytes;
    const size_t npix = size_t(w) * size_t(h);
    if (bpp == 4u) {
        for (size_t i = 0; i < npix; ++i) {
            const uint8_t byte = pix[i >> 1];
            const uint32_t ci = (i & 1u) ? (byte & 15u) : (byte >> 4);
            dst[i] = pal[ci];
        }
    } else {
        for (size_t i = 0; i < npix; ++i) {
            dst[i] = pal[pix[i]];
        }
    }
    return true;
}

// Classifies whether a TEX\0 graphic is photographic/painted art (portraits, arena thumbnails,
// full-screen backgrounds) vs crisp pixel-art UI/HUD/fonts/banners.
bool is_photo_sprite(const std::string& game, uint32_t file_id, uint32_t w, uint32_t h,
                     uint8_t bpp, const std::vector<uint8_t>& rgba) {
    // 128x96 arena preview cards are always photographic arena stills.
    if (w == 128u && h == 96u) return true;
    // Large full-screen 320x240 / 480x240 sheets: distinguish photographic intro/backstage art
    // from clean vector-style graphic logos & legal text screens (WWF No Mercy title, THQ, AKI,
    // Asmik Ace, JAKKS, WWF logo, Legal text) by measuring flat-run ratio directly on the pixels.
    if (w >= 256u && h >= 120u) {
        if (bpp == 4u) return false;
        size_t flat = 0, total = 0;
        for (uint32_t y = 1u; y < h; ++y) {
            for (uint32_t x = 1u; x < w; ++x) {
                const size_t c = (size_t(y) * w + x) * 4u;
                const size_t l = (size_t(y) * w + (x - 1u)) * 4u;
                const size_t u = (size_t(y - 1u) * w + x) * 4u;
                const bool eq_l = (rgba[c] == rgba[l] && rgba[c + 1] == rgba[l + 1] && rgba[c + 2] == rgba[l + 2] && rgba[c + 3] == rgba[l + 3]);
                const bool eq_u = (rgba[c] == rgba[u] && rgba[c + 1] == rgba[u + 1] && rgba[c + 2] == rgba[u + 2] && rgba[c + 3] == rgba[u + 3]);
                if (eq_l && eq_u) flat++;
                total++;
            }
        }
        // Graphic logos & text screens have >= 65% flat uniform regions; dense photos have < 55%.
        return (total > 0u) && (flat * 100u < total * 65u);
    }
    // Superstar Select 64x64 wrestler portraits (all AKI games + No Mercy portrait banks).
    if (w == 64u && h == 64u) {
        if (game == "nomercy" && ((file_id >= 0x457Cu && file_id <= 0x468Cu) || (file_id >= 0x4845u && file_id <= 0x4992u))) {
            // Check opacity: wrestler portraits are mostly opaque (>80%), whereas icons have large transparency.
            size_t opaq = 0;
            const size_t npix = size_t(w) * size_t(h);
            for (size_t i = 0; i < npix; ++i) if (rgba[i * 4u + 3u] >= 128u) opaq++;
            if (opaq * 5u >= npix * 4u) return true;
        }
        if (bpp == 8u) {
            size_t opaq = 0;
            const size_t npix = size_t(w) * size_t(h);
            for (size_t i = 0; i < npix; ++i) if (rgba[i * 4u + 3u] >= 128u) opaq++;
            if (opaq * 5u >= npix * 4u) return true;
        }
    }
    return false;
}

// ---- Pack Reader State & LRU Whole-Sheet Cache -------------------------------------------------------
struct PackState {
    std::mutex mu;
    bool loaded = false;
    fs::path pak_path;
    std::ifstream file;
    std::unordered_map<uint64_t, PackEntry> index;

    // Small bounded LRU cache of recently decompressed whole 4x images so multi-tile 0xF4 menu/HUD
    // draws (e.g. 20 tiles from one 320x240 background) only decompress the sheet once!
    struct CachedSheet {
        uint64_t hash = 0;
        uint32_t w = 0, h = 0;
        std::vector<uint8_t> rgba;
    };
    static constexpr size_t kMaxCachedSheets = 16u;
    std::list<CachedSheet> lru;
    std::unordered_map<uint64_t, std::list<CachedSheet>::iterator> lru_map;
};

PackState g_pack;

bool load_pack_index_locked(const fs::path& pak_path) {
    g_pack.loaded = false;
    g_pack.index.clear();
    g_pack.lru.clear();
    g_pack.lru_map.clear();
    if (g_pack.file.is_open()) g_pack.file.close();

    std::error_code ec;
    if (!fs::is_regular_file(pak_path, ec)) return false;
    std::ifstream f(pak_path, std::ios::binary);
    if (!f) return false;

    PackHeader hdr{};
    f.read(reinterpret_cast<char*>(&hdr), sizeof(hdr));
    if (!f || std::memcmp(hdr.magic, kPackMagic, 8) != 0 || hdr.version != kPackVersion) return false;
    if (hdr.entry_count == 0u || hdr.entry_count > 500000u) return false;

    f.seekg(static_cast<std::streamoff>(hdr.index_offset), std::ios::beg);
    std::vector<PackEntry> entries(hdr.entry_count);
    f.read(reinterpret_cast<char*>(entries.data()), static_cast<std::streamsize>(entries.size() * sizeof(PackEntry)));
    if (!f) return false;

    g_pack.index.reserve(entries.size());
    for (const PackEntry& e : entries) {
        g_pack.index[e.hash] = e;
    }
    g_pack.pak_path = pak_path;
    g_pack.file = std::move(f);
    g_pack.loaded = true;
    return true;
}

const PackState::CachedSheet* fetch_sheet_locked(uint64_t hash) {
    auto lit = g_pack.lru_map.find(hash);
    if (lit != g_pack.lru_map.end()) {
        g_pack.lru.splice(g_pack.lru.begin(), g_pack.lru, lit->second);
        return &(*lit->second);
    }
    auto it = g_pack.index.find(hash);
    if (it == g_pack.index.end()) return nullptr;
    const PackEntry& e = it->second;

    std::vector<uint8_t> comp(e.comp_size);
    g_pack.file.clear();
    g_pack.file.seekg(static_cast<std::streamoff>(e.data_offset), std::ios::beg);
    g_pack.file.read(reinterpret_cast<char*>(comp.data()), static_cast<std::streamsize>(e.comp_size));
    if (!g_pack.file) return nullptr;

    std::vector<uint8_t> raw;
    if (e.flags & kFlagCompressed) {
        raw.resize(e.raw_size);
        mz_ulong dst_len = e.raw_size;
        if (mz_uncompress(raw.data(), &dst_len, comp.data(), static_cast<mz_ulong>(comp.size())) != MZ_OK ||
            dst_len != e.raw_size) {
            return nullptr;
        }
    } else {
        raw = std::move(comp);
    }

    if (g_pack.lru.size() >= PackState::kMaxCachedSheets) {
        const uint64_t old_h = g_pack.lru.back().hash;
        g_pack.lru_map.erase(old_h);
        g_pack.lru.pop_back();
    }
    g_pack.lru.push_front(PackState::CachedSheet{ hash, e.up_w, e.up_h, std::move(raw) });
    g_pack.lru_map[hash] = g_pack.lru.begin();
    return &g_pack.lru.front();
}

struct WorkItem {
    std::string game;
    uint32_t file_id = 0;
    uint32_t w = 0, h = 0;
    uint8_t bpp = 4;
    bool photo = false;
    bool glyph_strip = false;
    uint64_t whole_hash = 0;
    std::vector<uint8_t> orig_rgba;
};

struct BuiltRecord {
    uint64_t hash = 0;
    uint16_t up_w = 0, up_h = 0;
    uint32_t raw_size = 0;
    uint32_t flags = 0;
    std::vector<uint8_t> data;
};

BuiltRecord compress_record(uint64_t hash, uint32_t up_w, uint32_t up_h, bool photo,
                            const std::vector<uint8_t>& rgba) {
    BuiltRecord r;
    r.hash = hash;
    r.up_w = static_cast<uint16_t>(up_w);
    r.up_h = static_cast<uint16_t>(up_h);
    r.raw_size = static_cast<uint32_t>(rgba.size());
    r.flags = photo ? kFlagPhoto : 0u;

    mz_ulong bound = mz_compressBound(static_cast<mz_ulong>(rgba.size()));
    std::vector<uint8_t> comp(bound);
    mz_ulong out_len = bound;
    if (mz_compress2(comp.data(), &out_len, rgba.data(), static_cast<mz_ulong>(rgba.size()), MZ_BEST_SPEED) == MZ_OK &&
        out_len < rgba.size()) {
        comp.resize(out_len);
        r.data = std::move(comp);
        r.flags |= kFlagCompressed;
    } else {
        r.data = rgba;
    }
    return r;
}

}  // namespace

uint64_t hash_rgba(const uint8_t* rgba, size_t bytes, uint32_t w, uint32_t h) {
    const uint64_t size_seed = (uint64_t(w) << 32) | uint32_t(h);
    return XXH3_64bits_withSeed(rgba, bytes, size_seed);
}

void ensure_built(const fs::path& top_dir, const fs::path& content_dir, bool force_rebuild) {
    const fs::path pak_path = content_dir / "enhanced_sprites.pak";
    const fs::path note_path = content_dir / "firstrun.json";
    std::error_code ec;

    // Load firstrun.json to check whether the pack is already built for the current ROM set & version.
    nlohmann::json rec = nlohmann::json::object();
    if (fs::is_regular_file(note_path, ec)) {
        try {
            std::ifstream f(note_path, std::ios::binary);
            if (f) rec = nlohmann::json::parse(f);
            if (!rec.is_object()) rec = nlohmann::json::object();
        } catch (...) {
            rec = nlohmann::json::object();
        }
    }

    // Build a fast signature of available ROM files (names + sizes) so adding a new ROM triggers a one-time rebuild.
    std::vector<std::string> sig_parts;
    auto note_rom_dir = [&](const fs::path& d, const char* tag) {
        if (!fs::is_directory(d, ec)) return;
        for (const auto& entry : fs::directory_iterator(d, ec)) {
            if (!entry.is_regular_file(ec)) continue;
            std::string ext = entry.path().extension().string();
            for (char& c : ext) c = char(std::tolower(static_cast<unsigned char>(c)));
            if (ext == ".z64" || ext == ".v64" || ext == ".n64" || ext == ".zip" || ext == ".xdelta") {
                sig_parts.push_back(std::string(tag) + ":" + entry.path().filename().string() + ":" +
                                    std::to_string(entry.file_size(ec)));
            }
        }
    };
    note_rom_dir(top_dir / "roms", "roms");
    if (fs::is_regular_file(top_dir / "wwf.nomercy.us.z64", ec)) {
        sig_parts.push_back("root:wwf.nomercy.us.z64:" + std::to_string(fs::file_size(top_dir / "wwf.nomercy.us.z64", ec)));
    }
    std::sort(sig_parts.begin(), sig_parts.end());
    std::string sig_concat;
    for (const auto& s : sig_parts) { sig_concat += s; sig_concat += '\n'; }
    const std::string roms_sig = ri::sha256_hex(reinterpret_cast<const uint8_t*>(sig_concat.data()), sig_concat.size());

    const bool up_to_date =
        !force_rebuild &&
        fs::is_regular_file(pak_path, ec) &&
        rec.contains("enhanced_sprites") && rec["enhanced_sprites"].is_object() &&
        rec["enhanced_sprites"].value("state", std::string()) == "done" &&
        rec["enhanced_sprites"].value("version", 0u) == kPackVersion &&
        rec["enhanced_sprites"].value("roms_sig", std::string()) == roms_sig;

    if (up_to_date) {
        std::lock_guard<std::mutex> lk(g_pack.mu);
        if (load_pack_index_locked(pak_path)) {
            std::fprintf(stderr, "[enhanced_sprites] loaded %zu pre-upscaled sprites from %s\n",
                         g_pack.index.size(), arcade::shown(pak_path).c_str());
            std::fflush(stderr);
            return;
        }
    }

    // Collect all unique 2D TEX\0 sprites from available ROMs.
    std::vector<WorkItem> work;
    std::unordered_set<uint64_t> seen_hashes;
    auto scan_rom_files = [&](const std::string& game, const ri::RomFiles& rf) {
        const bool primary_ui_rom = (game == "nomercy");
        const size_t before = work.size();
        const uint32_t cnt = rf.count();
        for (uint32_t idx = 1u; idx <= cnt; ++idx) {
            // Skip No Mercy's 72 64x64 CI8 Titantron carrier frames (replaced by real video at runtime),
            // and No Mercy Plus V3's expanded Titantron video frame banks (idx >= 0x4859).
            if (game == "nomercy" && idx >= 0x4859u && idx <= 0x48C4u) continue;
            if (game == "nmplus_v3" && idx >= 0x4859u) continue;
            const ri::Bytes* raw = rf.get(idx);
            if (!raw || raw->size() < 48u || std::memcmp(raw->data(), "TEX\0", 4) != 0) continue;
            // Secondary AKI ROMs (No Mercy Plus V3, Revenge, WM2000, World Tour, VPW64, VPW2) never display
            // their own title/menu screens in Ultimate No Mercy -- only their 64x64 wrestler portraits and
            // 128x96 arena preview cards are rendered.
            if (!primary_ui_rom) {
                const uint32_t hdr_w = ri::be16(*raw, 4);
                const uint32_t hdr_h = ri::be16(*raw, 6);
                const bool is_portrait = (hdr_w == 64u && hdr_h == 64u);
                const bool is_arena_card = (hdr_w == 128u && hdr_h == 96u);
                if (!is_portrait && !is_arena_card) continue;
            }
            WorkItem wi;
            wi.game = game;
            wi.file_id = idx;
            if (!decode_tex0(*raw, wi.w, wi.h, wi.bpp, wi.orig_rgba)) continue;
            wi.whole_hash = hash_rgba(wi.orig_rgba.data(), wi.orig_rgba.size(), wi.w, wi.h);
            if (!seen_hashes.insert(wi.whole_hash).second) continue;
            wi.photo = is_photo_sprite(game, idx, wi.w, wi.h, wi.bpp, wi.orig_rgba);
            wi.glyph_strip = (!wi.photo && wi.w == 16u && wi.h > 16u && (wi.h % 16u) == 0u);
            work.push_back(std::move(wi));
        }
        const size_t added = work.size() - before;
        if (added > 0u) {
            std::fprintf(stderr, "[enhanced_sprites] scanned %s: +%zu sprites\n", game.c_str(), added);
        }
    };

    try {
        ri::Roms roms(top_dir / "roms");
        bool got_nomercy = false;
        static const char* const kScanGames[] = {
            "nomercy", "nmplus_v3", "revenge", "wm2000", "worldtour", "vpw64", "vpw2"
        };
        for (const char* gname : kScanGames) {
            const ri::RomFiles* rf = roms.files(gname);
            if (!rf) continue;
            if (std::strcmp(gname, "nomercy") == 0) got_nomercy = true;
            scan_rom_files(gname, *rf);
        }
        // Developer/staging fallback: root wwf.nomercy.us.z64 when roms\ doesn't contain No Mercy.
        if (!got_nomercy && fs::is_regular_file(top_dir / "wwf.nomercy.us.z64", ec)) {
            ri::Bytes b = ri::read_rom_file(top_dir / "wwf.nomercy.us.z64");
            if (const ri::GameInfo* gi = ri::game_info("nomercy"); gi && !b.empty()) {
                ri::RomFiles rf(std::make_shared<ri::Bytes>(std::move(b)), *gi);
                scan_rom_files("nomercy", rf);
            }
        }
    } catch (const std::exception& e) {
        std::fprintf(stderr, "[enhanced_sprites] ROM scan stopped: %s\n", e.what());
        std::fflush(stderr);
        return;
    }

    if (work.empty()) return;

    startup_status::say(startup_status::Kind::Making,
                        "upscaling " + std::to_string(work.size()) + " Enhanced Mode sprites (first run only)");
    std::fprintf(stderr, "[enhanced_sprites] building %s from %zu ROM sprites...\n",
                 arcade::shown(pak_path).c_str(), work.size());
    std::fflush(stderr);

    const auto t0 = std::chrono::steady_clock::now();
    const unsigned n_threads = std::max(1u, std::min<unsigned>(std::thread::hardware_concurrency(), 8u));
    std::atomic<size_t> next_idx{ 0 };
    std::vector<std::vector<BuiltRecord>> thread_out(n_threads);
    std::vector<std::thread> workers;
    workers.reserve(n_threads);

    for (unsigned t = 0; t < n_threads; ++t) {
        workers.emplace_back([&, t]() {
            auto& out = thread_out[t];
            while (true) {
                const size_t i = next_idx.fetch_add(1, std::memory_order_relaxed);
                if (i >= work.size()) break;
                const WorkItem& wi = work[i];
                if (wi.glyph_strip) {
                    // Upscale each 16x16 glyph cell independently so adjacent digits/glyphs never bleed
                    // across cell borders, assembling both the full 4x sheet AND individual 16x16 cell hashes!
                    const uint32_t cells = wi.h / 16u;
                    std::vector<uint8_t> sheet(size_t(wi.w * kScale) * size_t(wi.h * kScale) * 4u);
                    std::vector<uint8_t> cell_up;
                    for (uint32_t c = 0; c < cells; ++c) {
                        const uint8_t* cell_src = wi.orig_rgba.data() + size_t(c) * 16u * 16u * 4u;
                        const uint64_t ch = hash_rgba(cell_src, 16u * 16u * 4u, 16u, 16u);
                        upscale_xbr_4x(cell_src, 16u, 16u, cell_up);
                        std::memcpy(sheet.data() + size_t(c) * 64u * 64u * 4u, cell_up.data(), cell_up.size());
                        out.push_back(compress_record(ch, 64u, 64u, false, cell_up));
                    }
                    out.push_back(compress_record(wi.whole_hash, wi.w * kScale, wi.h * kScale, false, sheet));
                } else {
                    std::vector<uint8_t> up;
                    if (wi.photo) upscale_photo_4x(wi.orig_rgba.data(), wi.w, wi.h, up);
                    else          upscale_xbr_4x(wi.orig_rgba.data(), wi.w, wi.h, up);
                    out.push_back(compress_record(wi.whole_hash, wi.w * kScale, wi.h * kScale, wi.photo, up));
                }
            }
        });
    }
    for (auto& th : workers) th.join();

    // Deduplicate and write atomically to content\enhanced_sprites.pak.tmp -> content\enhanced_sprites.pak.
    fs::create_directories(content_dir, ec);
    const fs::path tmp_path = content_dir / "enhanced_sprites.pak.tmp";
    std::ofstream out(tmp_path, std::ios::binary | std::ios::trunc);
    if (!out) return;

    PackHeader hdr{};
    std::memcpy(hdr.magic, kPackMagic, 8);
    hdr.version = kPackVersion;
    out.write(reinterpret_cast<const char*>(&hdr), sizeof(hdr));

    std::vector<PackEntry> index;
    std::unordered_set<uint64_t> written_hashes;
    uint64_t offset = sizeof(PackHeader);
    for (auto& vec : thread_out) {
        for (BuiltRecord& r : vec) {
            if (!written_hashes.insert(r.hash).second) continue;
            PackEntry e{};
            e.hash = r.hash;
            e.data_offset = offset;
            e.comp_size = static_cast<uint32_t>(r.data.size());
            e.raw_size = r.raw_size;
            e.up_w = r.up_w;
            e.up_h = r.up_h;
            e.flags = r.flags;
            out.write(reinterpret_cast<const char*>(r.data.data()), static_cast<std::streamsize>(r.data.size()));
            offset += r.data.size();
            index.push_back(e);
        }
    }

    hdr.entry_count = static_cast<uint32_t>(index.size());
    hdr.index_offset = offset;
    out.write(reinterpret_cast<const char*>(index.data()), static_cast<std::streamsize>(index.size() * sizeof(PackEntry)));
    out.seekp(0, std::ios::beg);
    out.write(reinterpret_cast<const char*>(&hdr), sizeof(hdr));
    out.flush();
    const bool write_ok = bool(out);
    out.close();
    if (!write_ok) {
        fs::remove(tmp_path, ec);
        return;
    }

    {
        std::lock_guard<std::mutex> lk(g_pack.mu);
        if (g_pack.file.is_open()) g_pack.file.close();
        fs::remove(pak_path, ec);
        fs::rename(tmp_path, pak_path, ec);
        if (ec) return;
        load_pack_index_locked(pak_path);
    }

    // Persist build record into content\firstrun.json so subsequent launches skip instantly.
    rec["enhanced_sprites"] = {
        { "version", kPackVersion },
        { "roms_sig", roms_sig },
        { "entries", index.size() },
        { "state", "done" }
    };
    const std::string rec_str = rec.dump(2) + "\n";
    const fs::path note_tmp = content_dir / "firstrun.json.esp.tmp";
    {
        std::ofstream nf(note_tmp, std::ios::binary | std::ios::trunc);
        nf.write(rec_str.data(), static_cast<std::streamsize>(rec_str.size()));
    }
    fs::remove(note_path, ec);
    fs::rename(note_tmp, note_path, ec);

    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    const uint64_t pak_bytes = fs::file_size(pak_path, ec);
    std::fprintf(stderr, "[enhanced_sprites] built %s: %zu entries (%.1f MB) in %.2f s\n",
                 arcade::shown(pak_path).c_str(), index.size(), pak_bytes / 1048576.0, secs);
    std::fflush(stderr);
}

bool lookup_whole_and_crop(uint64_t whole_hash,
                           uint32_t full_w, uint32_t full_h,
                           uint32_t ox, uint32_t oy, uint32_t w, uint32_t h,
                           uint32_t& out_w, uint32_t& out_h,
                           std::vector<uint8_t>& out_rgba) {
    if (w == 0u || h == 0u || ox + w > full_w || oy + h > full_h) return false;
    std::lock_guard<std::mutex> lk(g_pack.mu);
    if (!g_pack.loaded) return false;
    const PackState::CachedSheet* sheet = fetch_sheet_locked(whole_hash);
    if (!sheet) return false;
    if (sheet->w != full_w * kScale || sheet->h != full_h * kScale) return false;

    if (ox == 0u && oy == 0u && w == full_w && h == full_h) {
        out_w = sheet->w;
        out_h = sheet->h;
        out_rgba = sheet->rgba;
        return true;
    }

    const uint32_t sx = ox * kScale;
    const uint32_t sy = oy * kScale;
    const uint32_t sw = w * kScale;
    const uint32_t sh = h * kScale;
    out_w = sw;
    out_h = sh;
    out_rgba.resize(size_t(sw) * size_t(sh) * 4u);
    const size_t row_bytes = size_t(sw) * 4u;
    for (uint32_t r = 0; r < sh; ++r) {
        const uint8_t* src_row = sheet->rgba.data() + (size_t(sy + r) * sheet->w + sx) * 4u;
        std::memcpy(out_rgba.data() + size_t(r) * row_bytes, src_row, row_bytes);
    }
    return true;
}

bool lookup_tile(uint64_t tile_hash, uint32_t& out_w, uint32_t& out_h, std::vector<uint8_t>& out_rgba) {
    std::lock_guard<std::mutex> lk(g_pack.mu);
    if (!g_pack.loaded) return false;
    const PackState::CachedSheet* sheet = fetch_sheet_locked(tile_hash);
    if (!sheet) return false;
    out_w = sheet->w;
    out_h = sheet->h;
    out_rgba = sheet->rgba;
    return true;
}

namespace {
struct Dyn2DCacheEntry {
    uint32_t w = 0, h = 0;
    uint64_t use = 0;
    std::vector<uint8_t> rgba;
};
std::mutex g_dyn2d_mu;
std::unordered_map<uint64_t, Dyn2DCacheEntry> g_dyn2d_cache;
uint64_t g_dyn2d_use = 0;
size_t g_dyn2d_bytes = 0;
constexpr size_t kDyn2DCacheMaxBytes = 64u * 1024u * 1024u;
}  // namespace

bool upscale_dynamic_2d(uint32_t& w, uint32_t& h, std::vector<uint8_t>& rgba) {
    // Only upscale crisp small-to-medium 2D HUD/font/UI sprites (avoid full-screen framebuffer copies).
    if (w < 8u || h < 8u || w > 256u || h > 256u) return false;
    const size_t src_bytes = size_t(w) * size_t(h) * 4u;
    if (src_bytes > rgba.size()) return false;

    const uint64_t key = hash_rgba(rgba.data(), src_bytes, w, h);
    {
        std::lock_guard<std::mutex> lk(g_dyn2d_mu);
        auto it = g_dyn2d_cache.find(key);
        if (it != g_dyn2d_cache.end() && it->second.w == w * kScale && it->second.h == h * kScale) {
            it->second.use = ++g_dyn2d_use;
            w = it->second.w;
            h = it->second.h;
            rgba = it->second.rgba;
            return true;
        }
    }

    std::vector<uint8_t> up;
    upscale_xbr_4x(rgba.data(), w, h, up);
    const uint32_t uw = w * kScale;
    const uint32_t uh = h * kScale;

    {
        std::lock_guard<std::mutex> lk(g_dyn2d_mu);
        const size_t add_bytes = up.size();
        while (g_dyn2d_bytes + add_bytes > kDyn2DCacheMaxBytes && !g_dyn2d_cache.empty()) {
            auto victim = g_dyn2d_cache.begin();
            for (auto it = g_dyn2d_cache.begin(); it != g_dyn2d_cache.end(); ++it) {
                if (it->second.use < victim->second.use) victim = it;
            }
            g_dyn2d_bytes -= victim->second.rgba.size();
            g_dyn2d_cache.erase(victim);
        }
        Dyn2DCacheEntry ent;
        ent.w = uw;
        ent.h = uh;
        ent.use = ++g_dyn2d_use;
        ent.rgba = up;
        g_dyn2d_bytes += ent.rgba.size();
        g_dyn2d_cache[key] = std::move(ent);
    }

    w = uw;
    h = uh;
    rgba = std::move(up);
    return true;
}

bool ready() {
    std::lock_guard<std::mutex> lk(g_pack.mu);
    return g_pack.loaded && !g_pack.index.empty();
}

}  // namespace arcade_enhanced_sprites
