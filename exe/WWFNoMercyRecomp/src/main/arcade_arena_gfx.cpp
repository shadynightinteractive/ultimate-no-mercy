// arcade_arena_gfx.cpp -- Native first-launch HD + SD arena broadcast graphics generator.
// Builds authentic thumbnails (preview_hd.png), widescreen VS backdrops (backdrop_hd.png +
// Classic CI4 backdrop.bin), entrance nameplates (nameplate_bar.png, nameplate_logo.png,
// nameplate.bin), and show-opening banners/bugs (show_open_banner.png, show_open_bug.png)
// directly from the player's own ROMs, Wii discs (WWE '13 / WWE '12), and built arena.w13
// meshes -- zero copyrighted art shipped, zero external tools required.

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <numeric>
#include <string>
#include <thread>
#include <tuple>
#include <utility>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

#include "json/json.hpp"
#include "lodepng/lodepng.h"
#include "ultramodern/lockstep.hpp"
#include "arcade_host.h"
#include "arcade_startup_status.h"
#include "wwe13/wwe13_arena.h"
#include "wwe13/wwe13_media.h"
#include "../romimport/ri_roms.h"
#include "../romimport/ri_wmport.h"

namespace {
namespace fs = std::filesystem;
using json = nlohmann::json;
using Bytes = std::vector<uint8_t>;
using Rgb3 = std::array<uint8_t, 3>;

constexpr double kPi = 3.14159265358979323846;

void log_gfx(const std::string& s) {
    std::fprintf(stderr, "[arena_gfx] %s\n", s.c_str());
    std::fflush(stderr);
}

std::string lower_str(std::string s) {
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

inline uint8_t clamp_u8(double v) {
    if (v <= 0.0) return 0u;
    if (v >= 255.0) return 255u;
    return uint8_t(v + 0.5);
}

inline uint8_t clamp_u8_f(float v) {
    if (v <= 0.0f) return 0u;
    if (v >= 255.0f) return 255u;
    return uint8_t(v + 0.5f);
}

inline uint16_t be16(const uint8_t* p) { return uint16_t((uint16_t(p[0]) << 8) | p[1]); }
inline uint32_t be32(const uint8_t* p) {
    return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3];
}
inline uint32_t le32(const uint8_t* p) {
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}
inline void put_be16(uint8_t* p, uint16_t v) { p[0] = uint8_t(v >> 8); p[1] = uint8_t(v & 0xFFu); }
inline void put_be32(uint8_t* p, uint32_t v) {
    p[0] = uint8_t((v >> 24) & 0xFFu); p[1] = uint8_t((v >> 16) & 0xFFu);
    p[2] = uint8_t((v >> 8) & 0xFFu);  p[3] = uint8_t(v & 0xFFu);
}

inline uint16_t rgba_to_5551(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    if (a < 128u) return 0u;
    return uint16_t(((uint32_t(r >> 3) << 11) | (uint32_t(g >> 3) << 6) | (uint32_t(b >> 3) << 1) | 1u));
}

inline std::array<uint8_t, 4> rgba5551_to_rgba(uint16_t v) {
    return {
        uint8_t(((v >> 11) & 31u) * 255u / 31u),
        uint8_t(((v >> 6) & 31u) * 255u / 31u),
        uint8_t(((v >> 1) & 31u) * 255u / 31u),
        uint8_t((v & 1u) ? 255u : 0u)
    };
}

// ============================================================================
// Lightweight RGBA8 Image + Lanczos / Gaussian / Compositing Primitives
// ============================================================================
struct Img {
    int w = 0;
    int h = 0;
    Bytes px; // RGBA8, size == w * h * 4

    Img() = default;
    Img(int width, int height, uint8_t r = 0, uint8_t g = 0, uint8_t b = 0, uint8_t a = 0)
        : w(width), h(height), px(size_t(std::max(0, width)) * size_t(std::max(0, height)) * 4u, 0u) {
        if (r || g || b || a) {
            for (size_t i = 0; i < px.size(); i += 4) {
                px[i + 0] = r; px[i + 1] = g; px[i + 2] = b; px[i + 3] = a;
            }
        }
    }
    bool empty() const { return w <= 0 || h <= 0 || px.size() < size_t(w) * size_t(h) * 4u; }
    uint8_t* at(int x, int y) { return &px[(size_t(y) * size_t(w) + size_t(x)) * 4u]; }
    const uint8_t* at(int x, int y) const { return &px[(size_t(y) * size_t(w) + size_t(x)) * 4u]; }
};

bool write_file_atomic(const fs::path& dst, const void* data, size_t size) {
    std::error_code ec;
    fs::create_directories(dst.parent_path(), ec);
    const fs::path tmp = dst.parent_path() / (dst.filename().string() + ".tmp");
    {
        std::ofstream o(tmp, std::ios::binary);
        if (!o) return false;
        o.write(reinterpret_cast<const char*>(data), std::streamsize(size));
        if (!o) { fs::remove(tmp, ec); return false; }
    }
    fs::rename(tmp, dst, ec);
    if (ec) {
        std::error_code ec2;
        fs::remove(dst, ec2);
        ec.clear();
        fs::rename(tmp, dst, ec);
        if (ec) { fs::remove(tmp, ec2); return false; }
    }
    return true;
}

bool save_png_rgba(const fs::path& dst, const Img& im) {
    if (im.empty()) return false;
    std::vector<unsigned char> png;
    if (lodepng::encode(png, im.px, unsigned(im.w), unsigned(im.h), LCT_RGBA, 8) != 0) return false;
    return write_file_atomic(dst, png.data(), png.size());
}

bool save_png_rgb(const fs::path& dst, const Img& im) {
    if (im.empty()) return false;
    Bytes rgb(size_t(im.w) * size_t(im.h) * 3u);
    const size_t n = size_t(im.w) * size_t(im.h);
    for (size_t i = 0; i < n; ++i) {
        rgb[i * 3 + 0] = im.px[i * 4 + 0];
        rgb[i * 3 + 1] = im.px[i * 4 + 1];
        rgb[i * 3 + 2] = im.px[i * 4 + 2];
    }
    std::vector<unsigned char> png;
    if (lodepng::encode(png, rgb, unsigned(im.w), unsigned(im.h), LCT_RGB, 8) != 0) return false;
    return write_file_atomic(dst, png.data(), png.size());
}

bool read_bytes_file(const fs::path& p, Bytes& out) {
    std::ifstream in(p, std::ios::binary | std::ios::ate);
    if (!in) return false;
    const auto sz = in.tellg();
    if (sz <= 0) return false;
    out.resize(size_t(sz));
    in.seekg(0);
    return bool(in.read(reinterpret_cast<char*>(out.data()), sz));
}

json read_json_file(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return in ? json::parse(in, nullptr, false) : json();
}

// Detect blank dark-blue gradient preview_hd.png files previously written by the old custom-mod fallback.
bool is_blank_placeholder_preview(const fs::path& p) {
    std::error_code ec;
    if (!fs::is_regular_file(p, ec)) return true;
    const auto fsz = fs::file_size(p, ec);
    if (ec || fsz == 0u) return true;
    if (fsz >= 32768u) return false; // Real 512x384 3D arena previews are ~120-350 KB
    Bytes px;
    unsigned w = 0, h = 0;
    if (lodepng::decode(px, w, h, p.string()) != 0 || w == 0 || h == 0) return true;
    if (w != 512u || h != 384u) return false;
    double sum_l = 0.0, sum_l2 = 0.0;
    size_t n = 0;
    for (unsigned y = 24u; y < h - 24u; y += 8u) {
        for (unsigned x = 24u; x < w - 24u; x += 8u) {
            const size_t o = (size_t(y) * w + x) * 4u;
            const double l = 0.299 * px[o + 0] + 0.587 * px[o + 1] + 0.114 * px[o + 2];
            sum_l += l;
            sum_l2 += l * l;
            ++n;
        }
    }
    if (n == 0) return true;
    const double mean = sum_l / double(n);
    const double var = std::max(0.0, sum_l2 / double(n) - mean * mean);
    return std::sqrt(var) < 10.0 && mean < 45.0;
}

Img crop_img(const Img& src, int x0, int y0, int x1, int y1) {
    x0 = std::clamp(x0, 0, src.w);
    y0 = std::clamp(y0, 0, src.h);
    x1 = std::clamp(x1, x0, src.w);
    y1 = std::clamp(y1, y0, src.h);
    Img out(x1 - x0, y1 - y0);
    for (int y = 0; y < out.h; ++y) {
        std::memcpy(out.at(0, y), src.at(x0, y0 + y), size_t(out.w) * 4u);
    }
    return out;
}

Img trim_alpha(const Img& im, uint8_t thresh = 24u) {
    if (im.empty()) return im;
    int min_x = im.w, min_y = im.h, max_x = -1, max_y = -1;
    for (int y = 0; y < im.h; ++y) {
        for (int x = 0; x < im.w; ++x) {
            if (im.at(x, y)[3] >= thresh) {
                if (x < min_x) min_x = x;
                if (y < min_y) min_y = y;
                if (x > max_x) max_x = x;
                if (y > max_y) max_y = y;
            }
        }
    }
    if (max_x < min_x || max_y < min_y) return im;
    return crop_img(im, min_x, min_y, max_x + 1, max_y + 1);
}

Img rotate90_ccw(const Img& src) {
    if (src.empty()) return src;
    Img out(src.h, src.w);
    for (int y = 0; y < src.h; ++y) {
        for (int x = 0; x < src.w; ++x) {
            const int nx = y;
            const int ny = src.w - 1 - x;
            std::memcpy(out.at(nx, ny), src.at(x, y), 4u);
        }
    }
    return out;
}

Img flip_horizontal(const Img& src) {
    if (src.empty()) return src;
    Img out(src.w, src.h);
    for (int y = 0; y < src.h; ++y) {
        for (int x = 0; x < src.w; ++x) {
            std::memcpy(out.at(src.w - 1 - x, y), src.at(x, y), 4u);
        }
    }
    return out;
}

double lanczos3(double x) {
    x = std::fabs(x);
    if (x < 1e-8) return 1.0;
    if (x >= 3.0) return 0.0;
    const double px = kPi * x;
    return (std::sin(px) / px) * (std::sin(px / 3.0) / (px / 3.0));
}

// High-quality separable Lanczos-3 resampler with premultiplied alpha so transparent edges never fringe.
Img resize_lanczos(const Img& src, int nw, int nh) {
    if (src.empty() || nw <= 0 || nh <= 0) return {};
    if (src.w == nw && src.h == nh) return src;

    struct Tap { int idx; float w; };
    auto build_taps = [](int src_n, int dst_n) {
        std::vector<std::vector<Tap>> rows(static_cast<size_t>(dst_n));
        const double scale = double(src_n) / double(dst_n);
        const double support = (scale > 1.0) ? (3.0 * scale) : 3.0;
        const double inv_s = (scale > 1.0) ? (1.0 / scale) : 1.0;
        for (int i = 0; i < dst_n; ++i) {
            const double center = (double(i) + 0.5) * scale - 0.5;
            const int lo = std::max(0, int(std::floor(center - support)));
            const int hi = std::min(src_n - 1, int(std::ceil(center + support)));
            double wsum = 0.0;
            auto& row = rows[size_t(i)];
            row.reserve(size_t(hi - lo + 1));
            for (int j = lo; j <= hi; ++j) {
                const double w = lanczos3((double(j) - center) * inv_s);
                if (std::fabs(w) > 1e-7) {
                    row.push_back({ j, float(w) });
                    wsum += w;
                }
            }
            if (std::fabs(wsum) > 1e-9) {
                const float inv = float(1.0 / wsum);
                for (auto& t : row) t.w *= inv;
            }
        }
        return rows;
    };

    const auto tx = build_taps(src.w, nw);
    const auto ty = build_taps(src.h, nh);

    // Horizontal pass into premultiplied float buffer (nw x src.h x 4)
    std::vector<float> tmp(size_t(nw) * size_t(src.h) * 4u, 0.0f);
    for (int y = 0; y < src.h; ++y) {
        const uint8_t* srow = src.at(0, y);
        float* drow = &tmp[size_t(y) * size_t(nw) * 4u];
        for (int x = 0; x < nw; ++x) {
            float r = 0.0f, g = 0.0f, b = 0.0f, a = 0.0f;
            for (const Tap& t : tx[size_t(x)]) {
                const uint8_t* p = srow + size_t(t.idx) * 4u;
                const float af = p[3] * (1.0f / 255.0f);
                const float wa = t.w * af;
                r += p[0] * wa;
                g += p[1] * wa;
                b += p[2] * wa;
                a += p[3] * t.w;
            }
            float* o = drow + size_t(x) * 4u;
            o[0] = r; o[1] = g; o[2] = b; o[3] = a;
        }
    }

    // Vertical pass -> unpremultiplied RGBA8
    Img out(nw, nh);
    for (int y = 0; y < nh; ++y) {
        uint8_t* drow = out.at(0, y);
        const auto& taps = ty[size_t(y)];
        for (int x = 0; x < nw; ++x) {
            float r = 0.0f, g = 0.0f, b = 0.0f, a = 0.0f;
            for (const Tap& t : taps) {
                const float* p = &tmp[(size_t(t.idx) * size_t(nw) + size_t(x)) * 4u];
                r += p[0] * t.w;
                g += p[1] * t.w;
                b += p[2] * t.w;
                a += p[3] * t.w;
            }
            const float ac = std::clamp(a, 0.0f, 255.0f);
            uint8_t* o = drow + size_t(x) * 4u;
            if (ac > 0.5f) {
                const float inv_af = 255.0f / ac;
                o[0] = clamp_u8_f(r * inv_af);
                o[1] = clamp_u8_f(g * inv_af);
                o[2] = clamp_u8_f(b * inv_af);
                o[3] = clamp_u8_f(ac);
            } else {
                o[0] = o[1] = o[2] = o[3] = 0u;
            }
        }
    }
    return out;
}

void alpha_composite(Img& dst, const Img& src, int ox, int oy) {
    if (dst.empty() || src.empty()) return;
    const int x0 = std::max(0, -ox);
    const int y0 = std::max(0, -oy);
    const int x1 = std::min(src.w, dst.w - ox);
    const int y1 = std::min(src.h, dst.h - oy);
    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            const uint8_t* s = src.at(x, y);
            const float sa = s[3] * (1.0f / 255.0f);
            if (sa <= 0.0f) continue;
            uint8_t* d = dst.at(ox + x, oy + y);
            if (sa >= 0.999f) {
                std::memcpy(d, s, 4u);
                continue;
            }
            const float da = d[3] * (1.0f / 255.0f);
            const float oa = sa + da * (1.0f - sa);
            if (oa <= 1e-6f) {
                d[0] = d[1] = d[2] = d[3] = 0u;
                continue;
            }
            const float inv = 1.0f / oa;
            for (int c = 0; c < 3; ++c) {
                d[c] = clamp_u8_f((s[c] * sa + d[c] * da * (1.0f - sa)) * inv);
            }
            d[3] = clamp_u8_f(oa * 255.0f);
        }
    }
}

Img gaussian_blur(const Img& src, double radius) {
    if (src.empty() || radius <= 0.1) return src;
    const int k = std::max(1, int(std::ceil(radius * 2.5)));
    std::vector<float> kern(size_t(2 * k + 1));
    const double inv2s2 = 1.0 / (2.0 * radius * radius);
    double sum = 0.0;
    for (int i = -k; i <= k; ++i) {
        const double w = std::exp(-double(i * i) * inv2s2);
        kern[size_t(i + k)] = float(w);
        sum += w;
    }
    for (float& w : kern) w = float(w / sum);

    std::vector<float> tmp(size_t(src.w) * size_t(src.h) * 4u, 0.0f);
    for (int y = 0; y < src.h; ++y) {
        for (int x = 0; x < src.w; ++x) {
            float r = 0, g = 0, b = 0, a = 0;
            for (int i = -k; i <= k; ++i) {
                const int sx = std::clamp(x + i, 0, src.w - 1);
                const uint8_t* p = src.at(sx, y);
                const float w = kern[size_t(i + k)];
                const float af = p[3] * (1.0f / 255.0f);
                r += p[0] * af * w;
                g += p[1] * af * w;
                b += p[2] * af * w;
                a += p[3] * w;
            }
            float* o = &tmp[(size_t(y) * size_t(src.w) + size_t(x)) * 4u];
            o[0] = r; o[1] = g; o[2] = b; o[3] = a;
        }
    }
    Img out(src.w, src.h);
    for (int y = 0; y < src.h; ++y) {
        for (int x = 0; x < src.w; ++x) {
            float r = 0, g = 0, b = 0, a = 0;
            for (int i = -k; i <= k; ++i) {
                const int sy = std::clamp(y + i, 0, src.h - 1);
                const float* p = &tmp[(size_t(sy) * size_t(src.w) + size_t(x)) * 4u];
                const float w = kern[size_t(i + k)];
                r += p[0] * w; g += p[1] * w; b += p[2] * w; a += p[3] * w;
            }
            uint8_t* o = out.at(x, y);
            const float ac = std::clamp(a, 0.0f, 255.0f);
            if (ac > 0.5f) {
                const float inv = 255.0f / ac;
                o[0] = clamp_u8_f(r * inv);
                o[1] = clamp_u8_f(g * inv);
                o[2] = clamp_u8_f(b * inv);
                o[3] = clamp_u8_f(ac);
            }
        }
    }
    return out;
}

void enhance_contrast(Img& im, float factor) {
    if (im.empty() || std::fabs(factor - 1.0f) < 1e-4f) return;
    double sum = 0.0;
    const size_t n = size_t(im.w) * size_t(im.h);
    for (size_t i = 0; i < n; ++i) {
        const uint8_t* p = &im.px[i * 4u];
        sum += 0.299 * p[0] + 0.587 * p[1] + 0.114 * p[2];
    }
    const float mean = float(sum / double(std::max<size_t>(1u, n)));
    for (size_t i = 0; i < n; ++i) {
        uint8_t* p = &im.px[i * 4u];
        for (int c = 0; c < 3; ++c) p[c] = clamp_u8_f(mean + (float(p[c]) - mean) * factor);
    }
}

void enhance_color(Img& im, float factor) {
    if (im.empty() || std::fabs(factor - 1.0f) < 1e-4f) return;
    const size_t n = size_t(im.w) * size_t(im.h);
    for (size_t i = 0; i < n; ++i) {
        uint8_t* p = &im.px[i * 4u];
        const float l = 0.299f * p[0] + 0.587f * p[1] + 0.114f * p[2];
        for (int c = 0; c < 3; ++c) p[c] = clamp_u8_f(l + (float(p[c]) - l) * factor);
    }
}

void enhance_brightness(Img& im, float factor) {
    if (im.empty() || std::fabs(factor - 1.0f) < 1e-4f) return;
    const size_t n = size_t(im.w) * size_t(im.h);
    for (size_t i = 0; i < n; ++i) {
        uint8_t* p = &im.px[i * 4u];
        for (int c = 0; c < 3; ++c) p[c] = clamp_u8_f(float(p[c]) * factor);
    }
}

void to_grayscale(Img& im) { enhance_color(im, 0.0f); }

void force_opaque(Img& im) {
    for (size_t i = 3; i < im.px.size(); i += 4) im.px[i] = 255u;
}

void draw_rect_outline(Img& im, int x0, int y0, int x1, int y1, int width, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    for (int t = 0; t < width; ++t) {
        const int lx0 = x0 + t, ly0 = y0 + t, lx1 = x1 - t, ly1 = y1 - t;
        if (lx0 > lx1 || ly0 > ly1) break;
        auto blend = [&](int x, int y) {
            if (x < 0 || y < 0 || x >= im.w || y >= im.h) return;
            uint8_t* d = im.at(x, y);
            const float sa = a * (1.0f / 255.0f);
            const float da = d[3] * (1.0f / 255.0f);
            const float oa = sa + da * (1.0f - sa);
            if (oa <= 1e-6f) return;
            d[0] = clamp_u8_f((r * sa + d[0] * da * (1.0f - sa)) / oa);
            d[1] = clamp_u8_f((g * sa + d[1] * da * (1.0f - sa)) / oa);
            d[2] = clamp_u8_f((b * sa + d[2] * da * (1.0f - sa)) / oa);
            d[3] = clamp_u8_f(oa * 255.0f);
        };
        for (int x = lx0; x <= lx1; ++x) { blend(x, ly0); blend(x, ly1); }
        for (int y = ly0 + 1; y < ly1; ++y) { blend(lx0, y); blend(lx1, y); }
    }
}

// Flood-fill transparent border removal for N64 opaque-background mat/stage logos.
Img strip_border_bg(const Img& im) {
    if (im.empty()) return im;
    const uint8_t* c0 = im.at(0, 0);
    const uint8_t* c1 = im.at(im.w - 1, 0);
    const uint8_t* c2 = im.at(0, im.h - 1);
    const uint8_t* c3 = im.at(im.w - 1, im.h - 1);
    if (c0[3] < 32 && c1[3] < 32 && c2[3] < 32 && c3[3] < 32) return im;
    const uint8_t* cs[4] = { c0, c1, c2, c3 };
    int same = 0;
    for (int k = 0; k < 4; ++k) {
        const int diff = std::abs(int(cs[k][0]) - int(c0[0])) + std::abs(int(cs[k][1]) - int(c0[1])) + std::abs(int(cs[k][2]) - int(c0[2]));
        if (diff < 36 && cs[k][3] > 200) ++same;
    }
    if (same < 3) return im;
    const int ref[3] = { c0[0], c0[1], c0[2] };
    Img out = im;
    std::vector<uint8_t> vis(size_t(im.w) * size_t(im.h), 0u);
    std::vector<std::pair<int, int>> st = { {0, 0}, {im.w - 1, 0}, {0, im.h - 1}, {im.w - 1, im.h - 1} };
    while (!st.empty()) {
        auto [x, y] = st.back();
        st.pop_back();
        if (x < 0 || y < 0 || x >= im.w || y >= im.h) continue;
        const size_t idx = size_t(y) * size_t(im.w) + size_t(x);
        if (vis[idx]) continue;
        vis[idx] = 1u;
        uint8_t* p = out.at(x, y);
        const int diff = std::abs(int(p[0]) - ref[0]) + std::abs(int(p[1]) - ref[1]) + std::abs(int(p[2]) - ref[2]);
        if (diff < 42) {
            p[0] = p[1] = p[2] = p[3] = 0u;
            st.push_back({x + 1, y}); st.push_back({x - 1, y});
            st.push_back({x, y + 1}); st.push_back({x, y - 1});
        }
    }
    return out;
}

Rgb3 dominant_accent(const Img& im, Rgb3 def = { 180, 35, 35 }) {
    if (im.empty()) return def;
    const Img sm = resize_lanczos(im, 32, 32);
    Rgb3 best = def;
    double best_score = -1.0;
    for (int y = 0; y < sm.h; ++y) {
        for (int x = 0; x < sm.w; ++x) {
            const uint8_t* p = sm.at(x, y);
            if (p[3] < 128u) continue;
            const int mx = std::max({ int(p[0]), int(p[1]), int(p[2]) });
            const int mn = std::min({ int(p[0]), int(p[1]), int(p[2]) });
            const double sat = double(mx - mn) / 255.0;
            const double lum = double(int(p[0]) + int(p[1]) + int(p[2])) / (3.0 * 255.0);
            const double sc = sat * (0.4 + 0.6 * lum);
            if (lum > 0.18 && lum < 0.92 && sc > best_score) {
                best_score = sc;
                best = { p[0], p[1], p[2] };
            }
        }
    }
    return (best_score > 0.18) ? best : def;
}

// ============================================================================
// Crisp Built-in Broadcast Font (for LIVE! and COPYRIGHT YEAR badges)
// ============================================================================
const char* const* glyph_5x7(char ch) {
    ch = char(std::toupper(static_cast<unsigned char>(ch)));
    static const char* const G_SPACE[7] = { ".....", ".....", ".....", ".....", ".....", ".....", "....." };
    static const char* const G_BANG[7]  = { "..#..", "..#..", "..#..", "..#..", "..#..", ".....", "..#.." };
    static const char* const G_0[7]     = { ".###.", "#...#", "#..##", "#.#.#", "##..#", "#...#", ".###." };
    static const char* const G_1[7]     = { "..#..", ".##..", "..#..", "..#..", "..#..", "..#..", ".###." };
    static const char* const G_2[7]     = { ".###.", "#...#", "....#", "..##.", ".#...", "#....", "#####" };
    static const char* const G_3[7]     = { "####.", "....#", "....#", ".###.", "....#", "....#", "####." };
    static const char* const G_4[7]     = { "...#.", "..##.", ".#.#.", "#..#.", "#####", "...#.", "...#." };
    static const char* const G_5[7]     = { "#####", "#....", "####.", "....#", "....#", "#...#", ".###." };
    static const char* const G_6[7]     = { ".###.", "#....", "####.", "#...#", "#...#", "#...#", ".###." };
    static const char* const G_7[7]     = { "#####", "....#", "...#.", "..#..", ".#...", ".#...", ".#..." };
    static const char* const G_8[7]     = { ".###.", "#...#", "#...#", ".###.", "#...#", "#...#", ".###." };
    static const char* const G_9[7]     = { ".###.", "#...#", "#...#", ".####", "....#", "...#.", ".##.." };
    static const char* const G_C[7]     = { ".###.", "#...#", "#....", "#....", "#....", "#...#", ".###." };
    static const char* const G_E[7]     = { "#####", "#....", "#....", "####.", "#....", "#....", "#####" };
    static const char* const G_G[7]     = { ".###.", "#...#", "#....", "#.###", "#...#", "#...#", ".###." };
    static const char* const G_H[7]     = { "#...#", "#...#", "#...#", "#####", "#...#", "#...#", "#...#" };
    static const char* const G_I[7]     = { ".###.", "..#..", "..#..", "..#..", "..#..", "..#..", ".###." };
    static const char* const G_L[7]     = { "#....", "#....", "#....", "#....", "#....", "#....", "#####" };
    static const char* const G_O[7]     = { ".###.", "#...#", "#...#", "#...#", "#...#", "#...#", ".###." };
    static const char* const G_P[7]     = { "####.", "#...#", "#...#", "####.", "#....", "#....", "#...." };
    static const char* const G_R[7]     = { "####.", "#...#", "#...#", "####.", "#.#..", "#..#.", "#...#" };
    static const char* const G_T[7]     = { "#####", "..#..", "..#..", "..#..", "..#..", "..#..", "..#.." };
    static const char* const G_V[7]     = { "#...#", "#...#", "#...#", "#...#", "#...#", ".#.#.", "..#.." };
    static const char* const G_Y[7]     = { "#...#", "#...#", ".#.#.", "..#..", "..#..", "..#..", "..#.." };
    switch (ch) {
        case '!': return G_BANG;
        case '0': return G_0; case '1': return G_1; case '2': return G_2; case '3': return G_3; case '4': return G_4;
        case '5': return G_5; case '6': return G_6; case '7': return G_7; case '8': return G_8; case '9': return G_9;
        case 'C': return G_C; case 'E': return G_E; case 'G': return G_G; case 'H': return G_H; case 'I': return G_I;
        case 'L': return G_L; case 'O': return G_O; case 'P': return G_P; case 'R': return G_R; case 'T': return G_T;
        case 'V': return G_V; case 'Y': return G_Y;
        default: return G_SPACE;
    }
}

void draw_broadcast_text(Img& dst, const std::string& text, int x0, int y0, int x1, int y1,
                         uint8_t r, uint8_t g, uint8_t b, uint8_t a, bool center = true) {
    if (text.empty() || x1 <= x0 || y1 <= y0) return;
#ifdef _WIN32
    // Crisp anti-aliased Windows GDI Arial Bold text (matches broadcast show-opening lower thirds).
    {
        const int bw = std::max(4, x1 - x0);
        const int bh = std::max(4, y1 - y0);
        // Supersample 2x for clean subpixel-free alpha edges.
        const int sw = bw * 2, sh = bh * 2;
        HDC hdc = CreateCompatibleDC(nullptr);
        if (hdc) {
            BITMAPINFO bmi{};
            bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            bmi.bmiHeader.biWidth = sw;
            bmi.bmiHeader.biHeight = -sh;
            bmi.bmiHeader.biPlanes = 1;
            bmi.bmiHeader.biBitCount = 32;
            bmi.bmiHeader.biCompression = BI_RGB;
            void* bits = nullptr;
            HBITMAP hbmp = CreateDIBSection(hdc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
            if (hbmp && bits) {
                std::memset(bits, 0, size_t(sw) * size_t(sh) * 4u);
                HGDIOBJ old_bmp = SelectObject(hdc, hbmp);
                int fsize = int(std::lround(double(sh) * 0.92));
                std::wstring wtext(text.begin(), text.end());
                HFONT hf = nullptr;
                for (int tries = 0; tries < 6; ++tries) {
                    if (hf) DeleteObject(hf);
                    hf = CreateFontW(-fsize, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, ANSI_CHARSET,
                                     OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                                     DEFAULT_PITCH | FF_SWISS, L"Arial");
                    HGDIOBJ of = SelectObject(hdc, hf);
                    SIZE sz{};
                    GetTextExtentPoint32W(hdc, wtext.c_str(), int(wtext.size()), &sz);
                    SelectObject(hdc, of);
                    if (sz.cx <= sw - 4 || fsize <= 12) break;
                    fsize = std::max(12, int(std::lround(double(fsize) * double(sw - 6) / double(std::max<LONG>(1, sz.cx)))));
                }
                if (hf) {
                    HGDIOBJ old_f = SelectObject(hdc, hf);
                    SetBkMode(hdc, TRANSPARENT);
                    SetTextColor(hdc, RGB(255, 255, 255));
                    RECT rc{ 0, 0, sw, sh };
                    UINT fmt = DT_SINGLELINE | DT_VCENTER | (center ? DT_CENTER : DT_LEFT) | DT_NOPREFIX;
                    DrawTextW(hdc, wtext.c_str(), int(wtext.size()), &rc, fmt);
                    GdiFlush();
                    SelectObject(hdc, old_f);
                    DeleteObject(hf);

                    // Downsample 2x2 alpha mask from white-on-black DIB and composite shadow + text
                    Img glyph(bw, bh);
                    Img shad(bw, bh);
                    const uint8_t* src = static_cast<const uint8_t*>(bits);
                    bool any_px = false;
                    for (int y = 0; y < bh; ++y) {
                        for (int x = 0; x < bw; ++x) {
                            const int s00 = src[((y * 2 + 0) * sw + (x * 2 + 0)) * 4 + 1];
                            const int s10 = src[((y * 2 + 0) * sw + (x * 2 + 1)) * 4 + 1];
                            const int s01 = src[((y * 2 + 1) * sw + (x * 2 + 0)) * 4 + 1];
                            const int s11 = src[((y * 2 + 1) * sw + (x * 2 + 1)) * 4 + 1];
                            const int cov = (s00 + s10 + s01 + s11 + 2) >> 2;
                            if (cov > 0) {
                                any_px = true;
                                uint8_t* gp = glyph.at(x, y);
                                gp[0] = r; gp[1] = g; gp[2] = b; gp[3] = uint8_t((cov * int(a)) / 255);
                                uint8_t* sp = shad.at(x, y);
                                sp[0] = 0; sp[1] = 0; sp[2] = 0; sp[3] = uint8_t((cov * 220) / 255);
                            }
                        }
                    }
                    SelectObject(hdc, old_bmp);
                    DeleteObject(hbmp);
                    DeleteDC(hdc);
                    if (any_px) {
                        alpha_composite(dst, shad, x0 + 2, y0 + 2);
                        alpha_composite(dst, glyph, x0, y0);
                        return;
                    }
                } else {
                    SelectObject(hdc, old_bmp);
                    DeleteObject(hbmp);
                    DeleteDC(hdc);
                }
            } else {
                DeleteDC(hdc);
            }
        }
    }
#endif
    // Fallback supersampled 5x7 glyph strip (non-Windows or GDI unavailable).
    const int gw = int(text.size()) * 6 - 1;
    const int gh = 7;
    Img strip(gw * 4 + 4, gh * 4 + 4);
    for (size_t ci = 0; ci < text.size(); ++ci) {
        const char* const* g5 = glyph_5x7(text[ci]);
        for (int gy = 0; gy < 7; ++gy) {
            for (int gx = 0; gx < 5; ++gx) {
                if (g5[gy][gx] != '#') continue;
                const int bx = int(ci) * 24 + gx * 4 + 2;
                const int by = gy * 4 + 2;
                for (int dy = 0; dy < 4; ++dy) {
                    for (int dx = 0; dx < 4; ++dx) {
                        uint8_t* p = strip.at(bx + dx, by + dy);
                        p[0] = r; p[1] = g; p[2] = b; p[3] = a;
                    }
                }
            }
        }
    }
    const Img trimmed = trim_alpha(strip, 16);
    if (trimmed.empty()) return;
    const int bw = std::max(4, x1 - x0);
    const int bh = std::max(4, y1 - y0);
    const double sc = std::min(double(bw) / double(trimmed.w), double(bh) / double(trimmed.h));
    const int nw = std::max(1, int(std::lround(trimmed.w * sc)));
    const int nh = std::max(1, int(std::lround(trimmed.h * sc)));
    const Img scaled = resize_lanczos(trimmed, nw, nh);
    const int px = center ? (x0 + (bw - nw) / 2) : x0;
    const int py = y0 + (bh - nh) / 2;

    Img shad(nw, nh);
    for (int y = 0; y < nh; ++y) {
        for (int x = 0; x < nw; ++x) {
            uint8_t* d = shad.at(x, y);
            d[0] = 0; d[1] = 0; d[2] = 0;
            d[3] = uint8_t((int(scaled.at(x, y)[3]) * 220) / 255);
        }
    }
    alpha_composite(dst, shad, px + 2, py + 2);
    alpha_composite(dst, scaled, px, py);
}

// ============================================================================
// Graphic Compositors (Native Full-HD RGBA8)
// ============================================================================
void paste_fit(Img& dst, const Img& src, int x0, int y0, int x1, int y1, int pad = 4, int align_x = 0) {
    // align_x: -1 left, 0 center, +1 right
    if (src.empty()) return;
    const Img tr = trim_alpha(src, 24u);
    if (tr.w < 2 || tr.h < 2) return;
    const int bw = std::max(4, (x1 - x0) - 2 * pad);
    const int bh = std::max(4, (y1 - y0) - 2 * pad);
    const double sc = std::min(double(bw) / double(tr.w), double(bh) / double(tr.h));
    const int nw = std::max(1, int(std::lround(tr.w * sc)));
    const int nh = std::max(1, int(std::lround(tr.h * sc)));
    const Img im = resize_lanczos(tr, nw, nh);
    int px = x0 + (x1 - x0 - nw) / 2;
    if (align_x < 0) px = x0 + pad;
    else if (align_x > 0) px = x1 - pad - nw;
    const int py = y0 + (y1 - y0 - nh) / 2;
    alpha_composite(dst, im, px, py);
}

Img fit_logo_badge(const Img& logo_im, int size = 256, int pad = 12) {
    Img canvas(size, size);
    if (logo_im.empty()) return canvas;
    const Img lg0 = trim_alpha(logo_im, 24u);
    if (lg0.w <= 0 || lg0.h <= 0) return canvas;
    const double sc = std::min(double(size - 2 * pad) / double(lg0.w), double(size - 2 * pad) / double(lg0.h));
    const int nw = std::max(1, int(std::lround(lg0.w * sc)));
    const int nh = std::max(1, int(std::lround(lg0.h * sc)));
    const Img lg = resize_lanczos(lg0, nw, nh);
    const int ox = (size - nw) / 2;
    const int oy = (size - nh) / 2;

    Img shadow(size, size);
    const int sy_off = std::min(size - nh, oy + std::max(2, size / 64));
    for (int y = 0; y < nh; ++y) {
        for (int x = 0; x < nw; ++x) {
            uint8_t* d = shadow.at(ox + x, sy_off + y);
            d[3] = uint8_t(int(lg.at(x, y)[3]) * 80 / 100);
        }
    }
    shadow = gaussian_blur(shadow, std::max(1.5, double(size) / 72.0));
    alpha_composite(canvas, shadow, 0, 0);
    alpha_composite(canvas, lg, ox, oy);
    return canvas;
}

Img make_styled_bar(Rgb3 accent, const Rgb3* accent2 = nullptr, int width = 768, int height = 128) {
    const float r = float(accent[0]), g = float(accent[1]), b = float(accent[2]);
    const float r2 = accent2 ? float((*accent2)[0]) : std::min(255.0f, r * 1.28f + 38.0f);
    const float g2 = accent2 ? float((*accent2)[1]) : std::min(255.0f, g * 1.28f + 38.0f);
    const float b2 = accent2 ? float((*accent2)[2]) : std::min(255.0f, b * 1.28f + 38.0f);
    const int pad_y = std::max(4, height / 16);
    const int pad_x = std::max(6, width / 128);
    const float in_h = float(std::max(1, height - 2 * pad_y - 1));

    Img out(width, height);
    for (int y = 0; y < height; ++y) {
        const bool y_in = (y >= pad_y && y < height - pad_y);
        const float ny_in = std::clamp(float(y - pad_y) / in_h, 0.0f, 1.0f);
        const float v_grad = 0.36f + 0.64f * (1.0f - std::fabs(ny_in - 0.42f) * 1.35f);
        const float scan = ((y % 4) < 2) ? 1.0f : 0.94f;
        const bool top_o = y_in && (y < pad_y + 4);
        const bool top_i = y_in && (y >= pad_y + 4 && y < pad_y + 7);
        const bool bot_o = y_in && (y >= height - pad_y - 4);
        const bool bot_i = y_in && (y >= height - pad_y - 7 && y < height - pad_y - 4);
        for (int x = 0; x < width; ++x) {
            const bool inside = y_in && (x >= pad_x && x < width - pad_x);
            if (!inside) continue;
            const float nx = float(x) / float(width - 1);
            const float edge_glow = std::pow(std::max(0.0f, 1.0f - std::min(nx, 1.0f - nx) * 3.4f), 1.4f);
            const float dsh = (nx - 0.28f - 0.14f * ny_in) / 0.14f;
            const float sheen = std::exp(-dsh * dsh) * 0.24f;
            const float k = (0.14f + 0.36f * edge_glow + sheen) * v_grad * scan;

            float cr = std::clamp(r * k + 12.0f * v_grad + 35.0f * sheen, 8.0f, 255.0f);
            float cg = std::clamp(g * k + 12.0f * v_grad + 35.0f * sheen, 8.0f, 255.0f);
            float cb = std::clamp(b * k + 15.0f * v_grad + 40.0f * sheen, 10.0f, 255.0f);
            float ca = 236.0f;

            const bool side = (x < pad_x + 6 || x >= width - pad_x - 6);
            float mul = 0.0f;
            if (side) mul = 0.82f;
            if (bot_i) mul = 0.55f;
            if (top_i) mul = 0.58f;
            if (bot_o) mul = 0.92f;
            if (top_o) mul = 1.02f;
            if (mul > 0.0f) {
                const float rail_hi = 0.85f + 0.15f * std::sin(nx * float(kPi));
                cr = std::clamp(r2 * mul * rail_hi, 0.0f, 255.0f);
                cg = std::clamp(g2 * mul * rail_hi, 0.0f, 255.0f);
                cb = std::clamp(b2 * mul * rail_hi, 0.0f, 255.0f);
                ca = 255.0f;
            }
            uint8_t* p = out.at(x, y);
            p[0] = clamp_u8_f(cr); p[1] = clamp_u8_f(cg); p[2] = clamp_u8_f(cb); p[3] = clamp_u8_f(ca);
        }
    }
    return out;
}

Img process_w13_bar(const Img& bar_im, Rgb3 accent, float darken = 1.0f, int width = 768, int height = 128) {
    Img b = resize_lanczos(trim_alpha(bar_im, 24u), width, height);
    if (b.empty()) return make_styled_bar(accent, nullptr, width, height);
    if (darken < 0.99f) enhance_brightness(b, darken);
    Img backing(width, height);
    const uint8_t fr = uint8_t(int(accent[0]) * 8 / 100);
    const uint8_t fg = uint8_t(int(accent[1]) * 8 / 100);
    const uint8_t fb = uint8_t(int(accent[2]) * 10 / 100);
    for (int y = 0; y < height; ++y) {
        int x0 = -1, x1 = -1;
        for (int x = 0; x < width; ++x) {
            if (b.at(x, y)[3] >= 64u) {
                if (x0 < 0) x0 = x;
                x1 = x;
            }
        }
        if (x0 >= 0 && x1 > x0) {
            for (int x = x0; x <= x1; ++x) {
                uint8_t* d = backing.at(x, y);
                d[0] = fr; d[1] = fg; d[2] = fb; d[3] = 215u;
            }
        }
    }
    alpha_composite(backing, b, 0, 0);
    return backing;
}

Img make_subtitle_strip(int width, int height, Rgb3 accent) {
    Img out(width, height);
    for (int y = 0; y < height; ++y) {
        const float t = float(y) / float(std::max(1, height - 1));
        const uint8_t r = clamp_u8_f(12.0f + 8.0f * (1.0f - t) + accent[0] * 0.04f);
        const uint8_t g = clamp_u8_f(14.0f + 8.0f * (1.0f - t) + accent[1] * 0.04f);
        const uint8_t b = clamp_u8_f(20.0f + 10.0f * (1.0f - t) + accent[2] * 0.05f);
        for (int x = 0; x < width; ++x) {
            uint8_t* p = out.at(x, y);
            if (y < 2) {
                p[0] = clamp_u8_f(130.0f + accent[0] * 0.35f);
                p[1] = clamp_u8_f(135.0f + accent[1] * 0.35f);
                p[2] = clamp_u8_f(145.0f + accent[2] * 0.35f);
                p[3] = 245u;
            } else if (y >= height - 3 || x < 4 || x >= width - 4) {
                p[0] = accent[0]; p[1] = accent[1]; p[2] = accent[2]; p[3] = 250u;
            } else {
                p[0] = r; p[1] = g; p[2] = b; p[3] = 228u;
            }
        }
    }
    return out;
}

Img make_hd_preview(const Img& arena_im, const Img* logo_im, Rgb3 accent, bool bw = false, int ow = 512, int oh = 384) {
    Img img = resize_lanczos(arena_im, ow, oh);
    force_opaque(img);
    if (bw) to_grayscale(img);
    enhance_contrast(img, 1.08f);
    if (!bw) enhance_color(img, 1.06f);

    for (int y = 0; y < oh; ++y) {
        const float ny = float(y) / float(oh);
        const float fy = std::clamp((ny - 0.40f) / 0.60f, 0.0f, 1.0f);
        for (int x = 0; x < ow; ++x) {
            const float nx = float(x) / float(ow);
            const float fx = std::clamp((nx - 0.45f) / 0.55f, 0.0f, 1.0f);
            const float shade = 1.0f - 0.36f * fx * fy;
            uint8_t* p = img.at(x, y);
            p[0] = clamp_u8_f(p[0] * shade);
            p[1] = clamp_u8_f(p[1] * shade);
            p[2] = clamp_u8_f(p[2] * shade);
            p[3] = 255u;
        }
    }

    const Rgb3 brgb = bw ? Rgb3{ 170, 170, 175 } : accent;
    draw_rect_outline(img, 0, 0, ow - 1, oh - 1, 4, 14, 16, 22, 255);
    draw_rect_outline(img, 4, 4, ow - 5, oh - 5, 2,
                      clamp_u8_f(brgb[0] * 0.85f + 40.0f),
                      clamp_u8_f(brgb[1] * 0.85f + 40.0f),
                      clamp_u8_f(brgb[2] * 0.85f + 40.0f), 220);

    if (logo_im && !logo_im->empty()) {
        const Img lg0 = trim_alpha(*logo_im, 24u);
        if (lg0.w > 4 && lg0.h > 4) {
            const double max_w = double(ow) * 0.44;
            const double max_h = double(oh) * 0.44;
            const double sc = std::min(max_w / double(lg0.w), max_h / double(lg0.h));
            const int nw = std::max(1, int(std::lround(lg0.w * sc)));
            const int nh = std::max(1, int(std::lround(lg0.h * sc)));
            Img lg = resize_lanczos(lg0, nw, nh);
            if (bw) to_grayscale(lg);
            const int px = ow - nw - 14;
            const int py = oh - nh - 12;

            Img shad(nw + 24, nh + 24);
            for (int y = 0; y < nh; ++y) {
                for (int x = 0; x < nw; ++x) {
                    shad.at(x + 12, y + 12)[3] = uint8_t(int(lg.at(x, y)[3]) * 240 / 255);
                }
            }
            shad = gaussian_blur(shad, 4.0);
            alpha_composite(img, shad, px - 12, py - 12 + 3);
            alpha_composite(img, lg, px, py);
        }
    }
    return img;
}

Img make_hd_vs_backdrop(const Img& base_im, const Img* logo_im, Rgb3 accent, bool bw = false,
                        int ow = 1280, int oh = 720, bool is_matchhd = false) {
    Img crop = base_im;
    force_opaque(crop);
    // Cleanly crop legacy 128x96 preview.bin to its inner 98x72 3D arena frame (excluding white border & black outer margin)
    // and smoothly fill only the small bottom-right stamped logo box overlap (x>=68, y>=42).
    if (crop.w == 128 && crop.h == 96) {
        for (int y = 42; y < 74; ++y) {
            for (int x = 68; x < 100; ++x) {
                const uint8_t* top_p = crop.at(x, 41);
                const uint8_t* left_p = crop.at(67, y);
                const float ty = float(y - 41) / 33.0f;
                const float tx = float(x - 67) / 33.0f;
                const float w_left = tx / (tx + ty + 1e-4f);
                const float w_top = 1.0f - w_left;
                const float dark = 0.84f - 0.14f * std::min(1.0f, (tx + ty) * 0.5f);
                uint8_t* dp = crop.at(x, y);
                for (int c = 0; c < 3; ++c) {
                    dp[c] = clamp_u8_f((left_p[c] * w_left + top_p[c] * w_top) * dark);
                }
            }
        }
        crop = crop_img(crop, 2, 2, 100, 74);
    }

    const double src_ar = double(crop.w) / double(std::max(1, crop.h));
    const double dst_ar = double(ow) / double(std::max(1, oh));
    if (src_ar > dst_ar * 1.05) {
        const int keep_w = std::clamp(int(std::lround(crop.h * dst_ar)), 1, crop.w);
        const int x0 = (crop.w - keep_w) / 2;
        crop = crop_img(crop, x0, 0, x0 + keep_w, crop.h);
    } else if (dst_ar > src_ar * 1.15 && !is_matchhd) {
        const int keep_h = std::clamp(int(std::lround(crop.w / dst_ar)), 1, crop.h);
        const int y0 = std::max(0, (crop.h - keep_h) / 2);
        crop = crop_img(crop, 0, y0, crop.w, std::min(crop.h, y0 + keep_h));
    }

    Img bg = resize_lanczos(crop, ow, oh);
    force_opaque(bg);
    if (base_im.w < ow / 2) bg = gaussian_blur(bg, 1.1);
    enhance_contrast(bg, is_matchhd ? 1.18f : 1.28f);

    const float ar = bw ? 195.0f : float(accent[0]);
    const float ag = bw ? 195.0f : float(accent[1]);
    const float ab = bw ? 195.0f : float(accent[2]);
    const float mx = std::max({ ar, ag, ab, 1.0f });
    const float tr = ar * 230.0f / mx, tg = ag * 230.0f / mx, tb = ab * 230.0f / mx;

    for (int y = 0; y < oh; ++y) {
        const float ny = (float(y) - oh * 0.48f) / (oh * 0.5f);
        const float scan = ((y % 4) < 2) ? 1.0f : 0.96f;
        const float beam_y = std::max(0.0f, 1.0f - std::fabs(ny + 0.22f) * 1.4f);
        for (int x = 0; x < ow; ++x) {
            const float nx = (float(x) - ow * 0.5f) / (ow * 0.5f);
            const float vig = std::clamp(1.0f - 0.52f * nx * nx - 0.28f * ny * ny, 0.24f, 1.0f);
            const float beam = std::max(0.0f, 1.0f - std::fabs(nx) * 2.1f) * beam_y;
            uint8_t* p = bg.at(x, y);
            const float lum = std::clamp((0.30f * p[0] + 0.59f * p[1] + 0.11f * p[2]) / 255.0f, 0.0f, 1.0f);
            float dr, dg, db;
            if (bw) {
                const float gl = std::clamp((lum - 0.06f) * 1.18f, 0.0f, 1.0f) * 235.0f;
                dr = dg = db = gl * vig * scan + 28.0f * beam;
            } else if (is_matchhd) {
                constexpr float tw = 0.22f;
                dr = (tr * lum * tw + p[0] * (1.0f - tw)) * vig * scan + tr * 0.14f * beam;
                dg = (tg * lum * tw + p[1] * (1.0f - tw)) * vig * scan + tg * 0.14f * beam;
                db = (tb * lum * tw + p[2] * (1.0f - tw)) * vig * scan + tb * 0.14f * beam;
            } else {
                const float lum_g = std::clamp((lum - 0.08f) * 1.22f, 0.0f, 1.0f);
                dr = (tr * lum_g * 0.45f + p[0] * 0.55f) * vig * scan + tr * 0.16f * beam;
                dg = (tg * lum_g * 0.45f + p[1] * 0.55f) * vig * scan + tg * 0.16f * beam;
                db = (tb * lum_g * 0.45f + p[2] * 0.55f) * vig * scan + tb * 0.16f * beam;
            }
            p[0] = clamp_u8_f(dr);
            p[1] = clamp_u8_f(dg);
            p[2] = clamp_u8_f(db);
            p[3] = 255u;
        }
    }

    if (logo_im && !logo_im->empty()) {
        const Img lg0 = trim_alpha(*logo_im, 24u);
        if (lg0.w > 4 && lg0.h > 4) {
            const double max_w = double(ow) * (148.0 / 320.0) * ((double(ow) / double(oh) > 1.5) ? 0.76 : 1.0);
            const double max_h = double(oh) * (86.0 / 240.0);
            const double sc = std::min(max_w / double(lg0.w), max_h / double(lg0.h));
            const int nw = std::max(1, int(std::lround(lg0.w * sc)));
            const int nh = std::max(1, int(std::lround(lg0.h * sc)));
            Img lg = resize_lanczos(lg0, nw, nh);
            if (bw) to_grayscale(lg);
            const int cx = (ow - nw) / 2;
            const int cy = int(double(oh) * (22.0 / 240.0)) + (int(max_h) - nh) / 2;

            const double blur_r = std::max(3.0, double(ow) / 110.0);
            const int pad = int(std::ceil(blur_r * 3.0)) + 2;
            Img glow(nw + 2 * pad, nh + 2 * pad);
            for (int y = 0; y < nh; ++y) {
                for (int x = 0; x < nw; ++x) {
                    glow.at(x + pad, y + pad)[3] = lg.at(x, y)[3];
                }
            }
            glow = gaussian_blur(glow, blur_r);
            alpha_composite(bg, glow, cx - pad, cy - pad + std::max(2, oh / 180));
            alpha_composite(bg, lg, cx, cy);
        }
    }
    return bg;
}

Img build_rom_show_open_banner(const Img* bar_im, const Img* logo_im, Rgb3 accent, const char* live_text = "LIVE!") {
    constexpr int W = 768, H = 160;
    Img canvas(W, H);
    Img top_bar = (bar_im && !bar_im->empty()) ? resize_lanczos(*bar_im, W, 112) : make_styled_bar(accent, nullptr, W, 112);
    alpha_composite(canvas, top_bar, 0, 0);
    if (logo_im && !logo_im->empty()) paste_fit(canvas, *logo_im, 24, 4, 410, 108, 4, -1);
    draw_broadcast_text(canvas, live_text, 516, 28, 740, 86, 248, 250, 255, 255, true);
    alpha_composite(canvas, make_subtitle_strip(W - 12, 44, accent), 6, 114);
    return canvas;
}

Img build_rom_show_open_bug(const Img* logo_im, const Img* fed_logo_im, const char* year_text, Rgb3 accent) {
    constexpr int W = 320, H = 80;
    Img out = make_subtitle_strip(W, H, accent);
    if (logo_im && !logo_im->empty()) paste_fit(out, *logo_im, 8, 6, 146, H - 6, 2, 0);
    const int cx = (logo_im && !logo_im->empty()) ? 152 : 18;
    const int rx = (fed_logo_im && !fed_logo_im->empty()) ? 248 : (W - 12);
    draw_broadcast_text(out, "COPYRIGHT", cx, 18, rx, 35, 225, 232, 244, 245, false);
    draw_broadcast_text(out, year_text, cx, 40, rx, 59, 246, 210, 92, 255, false);
    if (fed_logo_im && !fed_logo_im->empty()) paste_fit(out, *fed_logo_im, 254, 8, W - 8, H - 8, 2, 0);
    return out;
}

Img assemble_letters(const std::map<uint32_t, Img>& s10, const std::vector<uint32_t>& order) {
    std::vector<Img> parts;
    int max_h = 0;
    for (uint32_t k : order) {
        auto it = s10.find(k);
        if (it != s10.end() && !it->second.empty()) {
            Img tr = trim_alpha(it->second, 24u);
            if (!tr.empty()) {
                max_h = std::max(max_h, tr.h);
                parts.push_back(std::move(tr));
            }
        }
    }
    if (parts.empty() || max_h <= 0) return {};
    const int gap = std::max(4, max_h / 5);
    int total_w = gap * int(parts.size() - 1);
    for (const auto& p : parts) total_w += p.w;
    Img out(total_w, max_h);
    int cx = 0;
    for (const auto& p : parts) {
        alpha_composite(out, p, cx, (max_h - p.h) / 2);
        cx += p.w + gap;
    }
    return out;
}

Img build_w13_show_open_banner(const std::string& stage, const std::map<uint32_t, Img>& s10,
                               const Img& fallback_bar, const Img* fallback_logo, Rgb3 accent) {
    constexpr int W = 768, H = 160;
    auto has = [&](uint32_t k) { auto it = s10.find(k); return it != s10.end() && !it->second.empty(); };
    auto get = [&](uint32_t k) -> const Img& { return s10.at(k); };
    Img canvas(W, H);
    const Img sub_strip = make_subtitle_strip(W - 12, 44, accent);

    if (stage == "0030" && has(0) && has(1)) {
        alpha_composite(canvas, process_w13_bar(get(1), accent, 1.0f, W, 112), 0, 0);
        paste_fit(canvas, get(0), 68, 14, 345, 98, 4, 0);
        alpha_composite(canvas, has(2) ? process_w13_bar(get(2), accent, 1.0f, W, 48) : sub_strip, has(2) ? 0 : 6, has(2) ? 112 : 114);
        return canvas;
    }
    if (stage == "0035" && has(0) && has(1)) {
        alpha_composite(canvas, process_w13_bar(get(1), accent, 1.0f, W, 112), 0, 0);
        paste_fit(canvas, get(0), 22, 6, 210, 106, 2, 0);
        alpha_composite(canvas, sub_strip, 6, 114);
        return canvas;
    }
    if (stage == "0036" && has(1) && has(3)) {
        alpha_composite(canvas, process_w13_bar(get(3), accent, 1.0f, W, 112), 0, 0);
        paste_fit(canvas, get(1), 26, 6, 360, 106, 4, -1);
        draw_broadcast_text(canvas, "LIVE!", 520, 28, 736, 86, 248, 250, 255, 255, true);
        alpha_composite(canvas, sub_strip, 6, 114);
        return canvas;
    }
    if (stage == "0037" && has(0) && has(1) && has(2)) {
        alpha_composite(canvas, process_w13_bar(get(2), accent, 1.0f, W, 112), 0, 0);
        paste_fit(canvas, get(1), 28, 8, 300, 104, 4, -1);
        paste_fit(canvas, get(0), 470, 24, 725, 88, 4, 1);
        alpha_composite(canvas, has(3) ? process_w13_bar(get(3), accent, 1.0f, W, 48) : sub_strip, has(3) ? 0 : 6, has(3) ? 112 : 114);
        return canvas;
    }
    if (stage == "0038" && has(0) && has(1) && has(3)) {
        alpha_composite(canvas, process_w13_bar(get(3), accent, 1.0f, W, 112), 0, 0);
        paste_fit(canvas, get(1), 24, 6, 360, 106, 4, -1);
        paste_fit(canvas, get(0), 430, 24, 734, 88, 4, 1);
        alpha_composite(canvas, sub_strip, 6, 114);
        return canvas;
    }
    if (stage == "0039" && has(4) && has(6)) {
        alpha_composite(canvas, process_w13_bar(get(6), accent, 0.92f, W, 112), 0, 0);
        paste_fit(canvas, get(4), 24, 4, 370, 108, 2, -1);
        const Img live_im = assemble_letters(s10, { 3, 2, 7, 1, 0 });
        if (!live_im.empty()) paste_fit(canvas, live_im, 475, 28, 725, 84, 4, 1);
        alpha_composite(canvas, sub_strip, 6, 114);
        return canvas;
    }
    if (stage == "0040" && has(0) && has(1) && has(2)) {
        alpha_composite(canvas, process_w13_bar(get(2), accent, 1.0f, W, 112), 0, 0);
        paste_fit(canvas, get(1), 24, 6, 360, 106, 4, -1);
        paste_fit(canvas, get(0), 490, 20, 730, 92, 4, 1);
        alpha_composite(canvas, sub_strip, 6, 114);
        return canvas;
    }
    if (stage == "0041" && has(4)) {
        alpha_composite(canvas, resize_lanczos(fallback_bar, W, 112), 0, 0);
        if (has(6)) paste_fit(canvas, get(6), 16, 4, 128, 108, 2, 0);
        paste_fit(canvas, get(4), 130, 4, 420, 108, 4, -1);
        const Img live_im = assemble_letters(s10, { 3, 2, 7, 1, 0 });
        if (!live_im.empty()) paste_fit(canvas, live_im, 490, 26, 736, 86, 4, 1);
        alpha_composite(canvas, sub_strip, 6, 114);
        return canvas;
    }
    if (stage == "0042" && has(4) && has(5)) {
        alpha_composite(canvas, process_w13_bar(get(5), accent, 1.0f, W, 112), 0, 0);
        paste_fit(canvas, get(4), 26, 12, 410, 100, 4, -1);
        const Img live_im = assemble_letters(s10, { 3, 2, 7, 1, 0 });
        if (!live_im.empty()) paste_fit(canvas, live_im, 490, 28, 720, 84, 4, 1);
        alpha_composite(canvas, has(6) ? process_w13_bar(get(6), accent, 1.0f, W, 48) : sub_strip, has(6) ? 0 : 6, has(6) ? 112 : 114);
        return canvas;
    }
    if (stage == "0043" && has(1) && has(2) && has(3)) {
        alpha_composite(canvas, process_w13_bar(get(3), accent, 0.85f, W, 112), 0, 0);
        paste_fit(canvas, get(2), 34, 4, 240, 108, 2, 0);
        paste_fit(canvas, get(1), 520, 4, 720, 108, 2, 0);
        alpha_composite(canvas, sub_strip, 6, 114);
        return canvas;
    }
    if ((stage == "0048" || stage == "0049") && has(0) && has(1)) {
        const Rgb3 a2 = { 255, 195, 55 };
        Img top_plate = has(2) ? process_w13_bar(rotate90_ccw(trim_alpha(get(2), 24u)), { 240, 120, 20 }, 0.62f, W, 112)
                               : make_styled_bar({ 230, 105, 18 }, &a2, W, 112);
        alpha_composite(canvas, top_plate, 0, 0);
        paste_fit(canvas, get(1), 20, 2, 360, 110, 2, -1);
        paste_fit(canvas, get(0), 470, 18, 738, 94, 4, 1);
        alpha_composite(canvas, sub_strip, 6, 114);
        return canvas;
    }
    if (stage == "0029" && has(0) && has(1) && has(3)) {
        Img top_plate = has(2) ? process_w13_bar(get(2), accent, 0.85f, W, 112) : resize_lanczos(fallback_bar, W, 112);
        alpha_composite(canvas, top_plate, 0, 0);
        paste_fit(canvas, get(3), 26, 8, 290, 74, 2, -1);
        paste_fit(canvas, get(1), 26, 72, 290, 104, 2, -1);
        paste_fit(canvas, get(0), 294, 8, 344, 104, 2, -1);
        draw_broadcast_text(canvas, "LIVE!", 510, 28, 738, 86, 248, 250, 255, 255, true);
        alpha_composite(canvas, sub_strip, 6, 114);
        return canvas;
    }
    if ((stage == "0044" || stage == "0045" || stage == "0046" || stage == "0033" || stage == "0034") && has(0) && has(1)) {
        alpha_composite(canvas, resize_lanczos(fallback_bar, W, 112), 0, 0);
        paste_fit(canvas, get(1), 24, 4, 370, 108, 4, -1);
        paste_fit(canvas, get(0), 470, 16, 738, 96, 4, 1);
        alpha_composite(canvas, sub_strip, 6, 114);
        return canvas;
    }
    if (stage == "0032" && has(1) && has(2)) {
        alpha_composite(canvas, resize_lanczos(fallback_bar, W, 112), 0, 0);
        paste_fit(canvas, get(2), 24, 4, 360, 108, 4, -1);
        paste_fit(canvas, get(1), 470, 16, 738, 96, 4, 1);
        alpha_composite(canvas, sub_strip, 6, 114);
        return canvas;
    }
    if (stage == "0031" && has(3) && has(4)) {
        alpha_composite(canvas, resize_lanczos(fallback_bar, W, 112), 0, 0);
        paste_fit(canvas, get(4), 24, 4, 340, 108, 4, -1);
        paste_fit(canvas, get(3), 470, 22, 736, 90, 4, 1);
        alpha_composite(canvas, sub_strip, 6, 114);
        return canvas;
    }
    if (stage == "0047" && has(0)) {
        alpha_composite(canvas, resize_lanczos(fallback_bar, W, 112), 0, 0);
        const Img* lg = (fallback_logo && !fallback_logo->empty()) ? fallback_logo : (has(1) ? &get(1) : nullptr);
        if (lg) paste_fit(canvas, *lg, 24, 4, 380, 108, 4, -1);
        paste_fit(canvas, get(0), 490, 24, 734, 88, 4, 1);
        alpha_composite(canvas, sub_strip, 6, 114);
        return canvas;
    }
    if (stage == "0028" && has(3)) {
        alpha_composite(canvas, resize_lanczos(fallback_bar, W, 112), 0, 0);
        paste_fit(canvas, get(3), 28, 6, 360, 106, 4, -1);
        draw_broadcast_text(canvas, "LIVE!", 510, 28, 738, 86, 248, 250, 255, 255, true);
        alpha_composite(canvas, sub_strip, 6, 114);
        return canvas;
    }
    return build_rom_show_open_banner(&fallback_bar, fallback_logo, accent, "LIVE!");
}

Img build_w13_show_open_bug(const Img* bug_im, const Img* fallback_logo, Rgb3 accent) {
    constexpr int W = 320, H = 80;
    if (bug_im && !bug_im->empty()) {
        const Img tr = trim_alpha(*bug_im, 24u);
        if (tr.w >= 32 && tr.h >= 12) {
            Img out(W, H);
            paste_fit(out, tr, 0, 0, W, H, 2, 1);
            return out;
        }
    }
    return build_rom_show_open_bug(fallback_logo, nullptr, "1999", accent);
}

// ============================================================================
// Median-Cut Quantizer + N64 CI8 Nameplate / CI4 40-Tile VS Backdrop Encoders
// ============================================================================
std::vector<Rgb3> median_cut_palette(const std::vector<Rgb3>& samples, int max_colors) {
    if (samples.empty() || max_colors <= 0) return { { 0, 0, 0 } };
    struct Box {
        std::vector<Rgb3> pts;
        int range() const {
            if (pts.size() <= 1) return 0;
            uint8_t lo[3] = { 255, 255, 255 }, hi[3] = { 0, 0, 0 };
            for (const auto& c : pts) {
                for (int k = 0; k < 3; ++k) {
                    if (c[k] < lo[k]) lo[k] = c[k];
                    if (c[k] > hi[k]) hi[k] = c[k];
                }
            }
            return std::max({ int(hi[0] - lo[0]), int(hi[1] - lo[1]), int(hi[2] - lo[2]) });
        }
        int best_ch() const {
            uint8_t lo[3] = { 255, 255, 255 }, hi[3] = { 0, 0, 0 };
            for (const auto& c : pts) {
                for (int k = 0; k < 3; ++k) {
                    if (c[k] < lo[k]) lo[k] = c[k];
                    if (c[k] > hi[k]) hi[k] = c[k];
                }
            }
            const int d0 = hi[0] - lo[0], d1 = hi[1] - lo[1], d2 = hi[2] - lo[2];
            if (d0 >= d1 && d0 >= d2) return 0;
            return (d1 >= d2) ? 1 : 2;
        }
    };
    std::vector<Box> boxes;
    boxes.push_back({ samples });
    while (int(boxes.size()) < max_colors) {
        int best_i = -1, best_r = 0;
        for (int i = 0; i < int(boxes.size()); ++i) {
            if (boxes[size_t(i)].pts.size() < 2) continue;
            const int r = boxes[size_t(i)].range();
            if (r > best_r) { best_r = r; best_i = i; }
        }
        if (best_i < 0) break;
        Box b = std::move(boxes[size_t(best_i)]);
        boxes.erase(boxes.begin() + best_i);
        const int ch = b.best_ch();
        const size_t mid = b.pts.size() / 2;
        std::nth_element(b.pts.begin(), b.pts.begin() + std::ptrdiff_t(mid), b.pts.end(),
                         [ch](const Rgb3& a, const Rgb3& c) { return a[size_t(ch)] < c[size_t(ch)]; });
        Box b2;
        b2.pts.assign(b.pts.begin() + std::ptrdiff_t(mid), b.pts.end());
        b.pts.resize(mid);
        boxes.push_back(std::move(b));
        boxes.push_back(std::move(b2));
    }
    std::vector<Rgb3> pal;
    pal.reserve(boxes.size());
    for (const auto& b : boxes) {
        if (b.pts.empty()) continue;
        uint64_t sr = 0, sg = 0, sb = 0;
        for (const auto& c : b.pts) { sr += c[0]; sg += c[1]; sb += c[2]; }
        const size_t n = b.pts.size();
        pal.push_back({ uint8_t(sr / n), uint8_t(sg / n), uint8_t(sb / n) });
    }
    if (pal.empty()) pal.push_back({ 0, 0, 0 });
    return pal;
}

int nearest_pal_idx(const std::vector<Rgb3>& pal, int r, int g, int b) {
    int best = 0, best_d = 1 << 30;
    for (int i = 0; i < int(pal.size()); ++i) {
        const int dr = r - int(pal[size_t(i)][0]);
        const int dg = g - int(pal[size_t(i)][1]);
        const int db = b - int(pal[size_t(i)][2]);
        const int d = dr * dr + dg * dg + db * db;
        if (d < best_d) { best_d = d; best = i; }
    }
    return best;
}

Bytes encode_ci8_tex64x32(const Img& im_in) {
    const Img im = resize_lanczos(im_in, 64, 32);
    std::vector<Rgb3> samples;
    samples.reserve(64 * 32);
    for (int y = 0; y < 32; ++y) {
        for (int x = 0; x < 64; ++x) {
            const uint8_t* p = im.at(x, y);
            if (p[3] >= 96u) samples.push_back({ p[0], p[1], p[2] });
        }
    }
    const auto pal = median_cut_palette(samples, 255);
    Bytes out(16 + 512 + 2048, 0u);
    std::memcpy(out.data(), "TEX\0", 4u);
    put_be16(&out[4], 64u);
    put_be16(&out[6], 32u);
    put_be16(&out[8], 0x0802u);
    put_be16(&out[10], 256u);
    put_be32(&out[12], 0u);
    put_be16(&out[16], 0u);
    for (size_t k = 0; k < std::min<size_t>(255u, pal.size()); ++k) {
        put_be16(&out[16 + 2 * (k + 1)], rgba_to_5551(pal[k][0], pal[k][1], pal[k][2], 255u));
    }
    for (int y = 0; y < 32; ++y) {
        for (int x = 0; x < 64; ++x) {
            const uint8_t* p = im.at(x, y);
            out[528 + size_t(y) * 64u + size_t(x)] = (p[3] >= 96u) ? uint8_t(nearest_pal_idx(pal, p[0], p[1], p[2]) + 1) : 0u;
        }
    }
    return out;
}

Bytes encode_nameplate_bin(const Img& bar_im, const Img& logo_im) {
    const Img bar = resize_lanczos(bar_im, 128, 32);
    const Img logo = resize_lanczos(logo_im, 64, 64);
    Bytes out;
    out.reserve(4u * 2576u);
    auto append = [&](const Bytes& b) { out.insert(out.end(), b.begin(), b.end()); };
    append(encode_ci8_tex64x32(crop_img(bar, 0, 0, 64, 32)));
    append(encode_ci8_tex64x32(crop_img(bar, 64, 0, 128, 32)));
    append(encode_ci8_tex64x32(crop_img(logo, 0, 0, 64, 32)));
    append(encode_ci8_tex64x32(crop_img(logo, 0, 32, 64, 64)));
    return out;
}

Bytes encode_backdrop_bin(const Img& im_in) {
    const Img rgb = resize_lanczos(im_in, 320, 240);
    std::vector<Rgb3> samples;
    samples.reserve(320 * 240 / 4);
    for (int y = 0; y < 240; y += 2) {
        for (int x = 0; x < 320; x += 2) {
            const uint8_t* p = rgb.at(x, y);
            samples.push_back({ p[0], p[1], p[2] });
        }
    }
    const auto pal = median_cut_palette(samples, 16);

    // Floyd-Steinberg dithered 320x240 CI4 index image
    std::vector<float> buf(size_t(320) * 240u * 3u);
    for (int y = 0; y < 240; ++y) {
        for (int x = 0; x < 320; ++x) {
            const uint8_t* p = rgb.at(x, y);
            float* d = &buf[(size_t(y) * 320u + size_t(x)) * 3u];
            d[0] = float(p[0]); d[1] = float(p[1]); d[2] = float(p[2]);
        }
    }
    std::vector<uint8_t> idx(size_t(320) * 240u, 0u);
    for (int y = 0; y < 240; ++y) {
        for (int x = 0; x < 320; ++x) {
            float* cur = &buf[(size_t(y) * 320u + size_t(x)) * 3u];
            const int r = std::clamp(int(cur[0] + 0.5f), 0, 255);
            const int g = std::clamp(int(cur[1] + 0.5f), 0, 255);
            const int b = std::clamp(int(cur[2] + 0.5f), 0, 255);
            const int pi = nearest_pal_idx(pal, r, g, b);
            idx[size_t(y) * 320u + size_t(x)] = uint8_t(pi & 15);
            const float er = float(r) - float(pal[size_t(pi)][0]);
            const float eg = float(g) - float(pal[size_t(pi)][1]);
            const float eb = float(b) - float(pal[size_t(pi)][2]);
            auto push_err = [&](int nx, int ny, float k) {
                if (nx < 0 || nx >= 320 || ny < 0 || ny >= 240) return;
                float* q = &buf[(size_t(ny) * 320u + size_t(nx)) * 3u];
                q[0] += er * k; q[1] += eg * k; q[2] += eb * k;
            };
            push_err(x + 1, y,     7.0f / 16.0f);
            push_err(x - 1, y + 1, 3.0f / 16.0f);
            push_err(x,     y + 1, 5.0f / 16.0f);
            push_err(x + 1, y + 1, 1.0f / 16.0f);
        }
    }

    Bytes out(32u + 40u * 960u, 0u);
    for (size_t k = 0; k < std::min<size_t>(16u, pal.size()); ++k) {
        put_be16(&out[2u * k], rgba_to_5551(pal[k][0], pal[k][1], pal[k][2], 255u));
    }
    for (int t = 0; t < 40; ++t) {
        const int x0 = (t % 5) * 64;
        const int y0 = (t / 5) * 30;
        const size_t base = 32u + size_t(t) * 960u;
        for (int y = 0; y < 30; ++y) {
            const size_t row = base + size_t(y) * 32u;
            for (int x = 0; x < 64; x += 2) {
                const uint8_t hi = idx[size_t(y0 + y) * 320u + size_t(x0 + x)] & 15u;
                const uint8_t lo = idx[size_t(y0 + y) * 320u + size_t(x0 + x + 1)] & 15u;
                out[row + size_t(x >> 1)] = uint8_t((hi << 4) | lo);
            }
        }
    }
    return out;
}

// ============================================================================
// N64 ROM Decoders (TEX\0, AKI raw pal+tex, 6-tile preview, 40-tile backdrop)
// ============================================================================
Img decode_tex0(const Bytes& raw) {
    if (raw.size() < 16 || std::memcmp(raw.data(), "TEX\0", 4) != 0) return {};
    const int w = int(be16(&raw[4]));
    const int h = int(be16(&raw[6]));
    const int ncl = int(be16(&raw[10]));
    if (w <= 0 || h <= 0 || w > 1024 || h > 1024 || ncl <= 0 || 16 + 2 * ncl > int(raw.size())) return {};
    std::vector<std::array<uint8_t, 4>> pal(static_cast<size_t>(ncl));
    for (int k = 0; k < ncl; ++k) pal[size_t(k)] = rgba5551_to_rgba(be16(&raw[16 + 2 * k]));
    const uint8_t* pix = &raw[size_t(16 + 2 * ncl)];
    const size_t pix_n = raw.size() - size_t(16 + 2 * ncl);
    Img out(w, h);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const size_t i = size_t(y) * size_t(w) + size_t(x);
            int ix = 0;
            if (ncl <= 16) {
                const size_t bi = i >> 1;
                if (bi < pix_n) ix = ((x & 1) == 0) ? (pix[bi] >> 4) : (pix[bi] & 15);
            } else {
                if (i < pix_n) ix = pix[i];
            }
            if (ix < ncl) std::memcpy(out.at(x, y), pal[size_t(ix)].data(), 4u);
        }
    }
    return out;
}

Img decode_aki_raw_pic(const Bytes& pal_bytes, const Bytes& tex_bytes) {
    if (tex_bytes.size() < 8 || pal_bytes.size() < 2) return {};
    const int w = (tex_bytes[6] <= 10u) ? (1 << tex_bytes[6]) : (int(tex_bytes[0]) + 1);
    const int h = (tex_bytes[7] <= 10u) ? (1 << tex_bytes[7]) : (int(tex_bytes[1]) + 1);
    const bool ci8 = (tex_bytes[2] == 1u);
    const int ncl = int(pal_bytes.size() / 2);
    std::vector<std::array<uint8_t, 4>> pal(static_cast<size_t>(ncl));
    for (int k = 0; k < ncl; ++k) pal[size_t(k)] = rgba5551_to_rgba(be16(&pal_bytes[size_t(2 * k)]));
    const uint8_t* pix = &tex_bytes[8];
    const size_t pix_n = tex_bytes.size() - 8u;
    Img out(w, h);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const size_t idx = size_t(y) * size_t(w) + size_t(x);
            int ix = 0;
            if (ci8) {
                if (idx < pix_n) ix = pix[idx];
            } else {
                const size_t bi = idx >> 1;
                if (bi < pix_n) ix = ((idx & 1u) == 0u) ? (pix[bi] >> 4) : (pix[bi] & 15);
            }
            if (ix < ncl) std::memcpy(out.at(x, y), pal[size_t(ix)].data(), 4u);
        }
    }
    return out;
}

Img decode_preview_tiles_bytes(const uint8_t* raw6, size_t n) {
    if (!raw6 || n < 6u * 2576u) return {};
    Img out(128, 96);
    for (int k = 0; k < 6; ++k) {
        Bytes tile_raw(raw6 + size_t(k) * 2576u, raw6 + size_t(k + 1) * 2576u);
        Img tile = decode_tex0(tile_raw);
        if (!tile.empty()) alpha_composite(out, tile, 64 * (k / 3), 32 * (k % 3));
    }
    return out;
}

Img decode_backdrop_bytes(const uint8_t* data, size_t n) {
    if (!data || n < 32u + 40u * 960u) return {};
    std::array<Rgb3, 16> pal{};
    for (int k = 0; k < 16; ++k) {
        const auto c = rgba5551_to_rgba(be16(data + size_t(2 * k)));
        pal[size_t(k)] = { c[0], c[1], c[2] };
    }
    Img out(320, 240, 0, 0, 0, 255);
    for (int t = 0; t < 40; ++t) {
        const uint8_t* raw = data + 32u + size_t(t) * 960u;
        const int x0 = (t % 5) * 64;
        const int y0 = (t / 5) * 30;
        for (int y = 0; y < 30; ++y) {
            const uint8_t* row = raw + size_t(y) * 32u;
            for (int x = 0; x < 64; x += 2) {
                const uint8_t b = row[x >> 1];
                const Rgb3& c0 = pal[(b >> 4) & 15u];
                const Rgb3& c1 = pal[b & 15u];
                uint8_t* p0 = out.at(x0 + x, y0 + y);
                p0[0] = c0[0]; p0[1] = c0[1]; p0[2] = c0[2]; p0[3] = 255u;
                uint8_t* p1 = out.at(x0 + x + 1, y0 + y);
                p1[0] = c1[0]; p1[1] = c1[1]; p1[2] = c1[2]; p1[3] = 255u;
            }
        }
    }
    return out;
}

Img decode_rom_backdrop(const ri::RomFiles& rf, uint32_t fid0) {
    const Bytes* t0 = rf.get(fid0);
    if (!t0 || t0->size() < 32u + 960u) return {};
    std::array<Rgb3, 16> pal{};
    for (int k = 0; k < 16; ++k) {
        const auto c = rgba5551_to_rgba(be16(&(*t0)[size_t(2 * k)]));
        pal[size_t(k)] = { c[0], c[1], c[2] };
    }
    Img out(320, 240, 0, 0, 0, 255);
    for (int t = 0; t < 40; ++t) {
        const uint8_t* raw = nullptr;
        size_t rsz = 0;
        if (t == 0) {
            raw = t0->data() + 32;
            rsz = t0->size() - 32;
        } else {
            const Bytes* ft = rf.get(fid0 + uint32_t(t));
            if (!ft || ft->size() < 960u) continue;
            raw = ft->data();
            rsz = ft->size();
        }
        if (rsz < 960u) continue;
        const int x0 = (t % 5) * 64;
        const int y0 = (t / 5) * 30;
        for (int y = 0; y < 30; ++y) {
            const uint8_t* row = raw + size_t(y) * 32u;
            for (int x = 0; x < 64; x += 2) {
                const uint8_t b = row[x >> 1];
                const Rgb3& c0 = pal[(b >> 4) & 15u];
                const Rgb3& c1 = pal[b & 15u];
                uint8_t* p0 = out.at(x0 + x, y0 + y);
                p0[0] = c0[0]; p0[1] = c0[1]; p0[2] = c0[2]; p0[3] = 255u;
                uint8_t* p1 = out.at(x0 + x + 1, y0 + y);
                p1[0] = c1[0]; p1[1] = c1[1]; p1[2] = c1[2]; p1[3] = 255u;
            }
        }
    }
    return out;
}

// ============================================================================
// Wii TPL Full Decoder (I4, I8, IA4, IA8, RGB565, RGB5A3, RGBA8, CI4, CI8, CMPR)
// + EPAC/PACH/BPE Extractors for MatchHD.pac, menuHD.pac, evtgdhd.pac
// ============================================================================
inline int w5(uint32_t v) { return int((v << 3) | (v >> 2)); }
inline int w6(uint32_t v) { return int((v << 2) | (v >> 4)); }
inline int w3(uint32_t v) { return int((v << 5) | (v << 2) | (v >> 1)); }

std::vector<Img> decode_tpl_all(const uint8_t* t, size_t sz) {
    std::vector<Img> out;
    if (!t || sz < 12 || be32(t) != 0x0020AF30u) return out;
    const uint32_t n_img = be32(t + 4);
    const uint32_t tbl_off = be32(t + 8);
    if (n_img == 0 || n_img > 1024 || tbl_off + size_t(n_img) * 8u > sz) return out;

    auto rd8 = [&](size_t i) -> uint8_t { return i < sz ? t[i] : 0u; };
    auto rd16 = [&](size_t i) -> uint16_t { return uint16_t((uint16_t(rd8(i)) << 8) | rd8(i + 1)); };

    for (uint32_t idx = 0; idx < n_img; ++idx) {
        const uint32_t ih = be32(t + tbl_off + size_t(idx) * 8u);
        const uint32_t ph = be32(t + tbl_off + size_t(idx) * 8u + 4u);
        if (ih == 0 || ih + 12u > sz) continue;
        const int h = int(be16(t + ih));
        const int w = int(be16(t + ih + 2));
        const uint32_t fmt = be32(t + ih + 4);
        const uint32_t at = be32(t + ih + 8);
        if (w <= 0 || h <= 0 || w > 2048 || h > 2048) continue;

        Img im(w, h);
        auto put = [&](int x, int y, int r, int g, int b, int a) {
            if (x >= 0 && x < w && y >= 0 && y < h) {
                uint8_t* q = im.at(x, y);
                q[0] = uint8_t(r); q[1] = uint8_t(g); q[2] = uint8_t(b); q[3] = uint8_t(a);
            }
        };

        size_t p = at;
        if (fmt == 8u || fmt == 9u) {
            if (ph == 0 || ph + 12u > sz) continue;
            const uint32_t n_ent = be16(t + ph);
            const uint32_t pfmt = be32(t + ph + 4);
            const uint32_t pat = be32(t + ph + 8);
            std::vector<std::array<uint8_t, 4>> pal(n_ent);
            for (uint32_t i = 0; i < n_ent; ++i) {
                const uint16_t v = rd16(pat + size_t(i) * 2u);
                if (pfmt == 0u) {
                    const uint8_t iv = uint8_t(v & 0xFFu), av = uint8_t(v >> 8);
                    pal[i] = { iv, iv, iv, av };
                } else if (pfmt == 1u) {
                    pal[i] = { uint8_t(w5((v >> 11) & 31u)), uint8_t(w6((v >> 5) & 63u)), uint8_t(w5(v & 31u)), 255u };
                } else {
                    if (v & 0x8000u) {
                        pal[i] = { uint8_t(w5((v >> 10) & 31u)), uint8_t(w5((v >> 5) & 31u)), uint8_t(w5(v & 31u)), 255u };
                    } else {
                        pal[i] = { uint8_t(((v >> 8) & 15u) * 17u), uint8_t(((v >> 4) & 15u) * 17u),
                                   uint8_t((v & 15u) * 17u), uint8_t(w3((v >> 12) & 7u)) };
                    }
                }
            }
            const int bw = 8, bh = (fmt == 8u) ? 8 : 4;
            for (int by = 0; by < h; by += bh) {
                for (int bx = 0; bx < w; bx += bw) {
                    for (int j = 0; j < bw * bh; ++j) {
                        const uint32_t ix = (fmt == 8u)
                            ? ((rd8(p + size_t(j >> 1)) >> ((j & 1) == 0 ? 4 : 0)) & 15u)
                            : rd8(p + size_t(j));
                        if (ix < n_ent) {
                            const auto& c = pal[ix];
                            put(bx + (j % bw), by + (j / bw), c[0], c[1], c[2], c[3]);
                        }
                    }
                    p += (fmt == 8u) ? 32u : 32u;
                }
            }
        } else if (fmt == 14u) {
            for (int by = 0; by < h; by += 8) {
                for (int bx = 0; bx < w; bx += 8) {
                    for (int sub = 0; sub < 4; ++sub) {
                        const uint16_t c0 = rd16(p), c1 = rd16(p + 2);
                        const uint32_t bits = (uint32_t(rd16(p + 4)) << 16) | rd16(p + 6);
                        p += 8;
                        int pal[4][4];
                        pal[0][0] = w5((c0 >> 11) & 31u); pal[0][1] = w6((c0 >> 5) & 63u); pal[0][2] = w5(c0 & 31u); pal[0][3] = 255;
                        pal[1][0] = w5((c1 >> 11) & 31u); pal[1][1] = w6((c1 >> 5) & 63u); pal[1][2] = w5(c1 & 31u); pal[1][3] = 255;
                        if (c0 > c1) {
                            for (int c = 0; c < 3; ++c) {
                                pal[2][c] = (2 * pal[0][c] + pal[1][c]) / 3;
                                pal[3][c] = (pal[0][c] + 2 * pal[1][c]) / 3;
                            }
                            pal[2][3] = pal[3][3] = 255;
                        } else {
                            for (int c = 0; c < 3; ++c) {
                                pal[2][c] = (pal[0][c] + pal[1][c]) / 2;
                                pal[3][c] = 0;
                            }
                            pal[2][3] = 255; pal[3][3] = 0;
                        }
                        const int sx = bx + (sub & 1) * 4, sy = by + (sub >> 1) * 4;
                        for (int j = 0; j < 16; ++j) {
                            const int ci = int((bits >> (30 - 2 * j)) & 3u);
                            put(sx + (j & 3), sy + (j >> 2), pal[ci][0], pal[ci][1], pal[ci][2], pal[ci][3]);
                        }
                    }
                }
            }
        } else if (fmt == 6u) {
            for (int by = 0; by < h; by += 4) {
                for (int bx = 0; bx < w; bx += 4) {
                    for (int j = 0; j < 16; ++j) {
                        const int a = rd8(p + size_t(j) * 2u);
                        const int r = rd8(p + size_t(j) * 2u + 1u);
                        const int g = rd8(p + 32u + size_t(j) * 2u);
                        const int b = rd8(p + 32u + size_t(j) * 2u + 1u);
                        put(bx + (j & 3), by + (j >> 2), r, g, b, a);
                    }
                    p += 64u;
                }
            }
        } else if (fmt == 5u) {
            for (int by = 0; by < h; by += 4) {
                for (int bx = 0; bx < w; bx += 4) {
                    for (int j = 0; j < 16; ++j) {
                        const uint16_t v = rd16(p); p += 2;
                        if (v & 0x8000u) put(bx + (j & 3), by + (j >> 2), w5((v >> 10) & 31u), w5((v >> 5) & 31u), w5(v & 31u), 255);
                        else put(bx + (j & 3), by + (j >> 2), ((v >> 8) & 15u) * 17, ((v >> 4) & 15u) * 17, (v & 15u) * 17, w3((v >> 12) & 7u));
                    }
                }
            }
        } else if (fmt == 4u) {
            for (int by = 0; by < h; by += 4) {
                for (int bx = 0; bx < w; bx += 4) {
                    for (int j = 0; j < 16; ++j) {
                        const uint16_t v = rd16(p); p += 2;
                        put(bx + (j & 3), by + (j >> 2), w5((v >> 11) & 31u), w6((v >> 5) & 63u), w5(v & 31u), 255);
                    }
                }
            }
        } else if (fmt == 3u) {
            for (int by = 0; by < h; by += 4) {
                for (int bx = 0; bx < w; bx += 4) {
                    for (int j = 0; j < 16; ++j) {
                        const int a = rd8(p), iv = rd8(p + 1); p += 2;
                        put(bx + (j & 3), by + (j >> 2), iv, iv, iv, a);
                    }
                }
            }
        } else if (fmt == 2u) {
            for (int by = 0; by < h; by += 4) {
                for (int bx = 0; bx < w; bx += 8) {
                    for (int j = 0; j < 32; ++j) {
                        const uint8_t v = rd8(p++);
                        const int a = (v >> 4) * 17, iv = (v & 15) * 17;
                        put(bx + (j & 7), by + (j >> 3), iv, iv, iv, a);
                    }
                }
            }
        } else if (fmt == 1u) {
            for (int by = 0; by < h; by += 4) {
                for (int bx = 0; bx < w; bx += 8) {
                    for (int j = 0; j < 32; ++j) {
                        const int iv = rd8(p++);
                        put(bx + (j & 7), by + (j >> 3), iv, iv, iv, 255);
                    }
                }
            }
        } else if (fmt == 0u) {
            for (int by = 0; by < h; by += 8) {
                for (int bx = 0; bx < w; bx += 8) {
                    for (int j = 0; j < 64; ++j) {
                        const uint8_t b = rd8(p + size_t(j >> 1));
                        const int iv = (((j & 1) == 0) ? (b >> 4) : (b & 15)) * 17;
                        put(bx + (j & 7), by + (j >> 3), iv, iv, iv, 255);
                    }
                    p += 32u;
                }
            }
        } else {
            continue;
        }
        out.push_back(std::move(im));
    }
    return out;
}

struct EpacEntry { std::string tag, name; size_t off, size; };

std::vector<EpacEntry> parse_epac(const Bytes& b) {
    std::vector<EpacEntry> out;
    if (b.size() < 8 || (std::memcmp(b.data(), "EPAC", 4) && std::memcmp(b.data(), "EPK8", 4))) return out;
    const bool k8 = !std::memcmp(b.data(), "EPK8", 4);
    const size_t nl = k8 ? 8u : 4u;
    const size_t dir = le32(b.data() + 4);
    size_t p = 0x800;
    const size_t end = 0x800 + dir;
    while (p + 12 <= end && p + 12 <= b.size()) {
        std::string tag(reinterpret_cast<const char*>(b.data() + p), 4);
        while (!tag.empty() && (tag.back() == ' ' || tag.back() == '\0')) tag.pop_back();
        const uint16_t words = uint16_t(b[p + 4] | (uint16_t(b[p + 5]) << 8));
        p += 12;
        const size_t cnt = size_t(words) * 4u / (nl + 8u);
        for (size_t k = 0; k < cnt; ++k) {
            if (p + nl + 8 > b.size()) return out;
            std::string name(reinterpret_cast<const char*>(b.data() + p), nl);
            while (!name.empty() && (name.back() == ' ' || name.back() == '\0')) name.pop_back();
            const uint32_t off = le32(b.data() + p + nl);
            const uint32_t size = le32(b.data() + p + nl + 4);
            p += nl + 8;
            const size_t abs_off = 0x4000u + size_t(off) * 0x800u;
            const size_t abs_sz = size_t(size) * 0x100u;
            if (abs_off < b.size()) out.push_back({ tag, name, abs_off, std::min(abs_sz, b.size() - abs_off) });
        }
    }
    return out;
}

Bytes maybe_bpe(const uint8_t* p, size_t n) {
    if (n >= 4 && std::memcmp(p, "BPE ", 4) == 0) {
        Bytes u;
        if (wwe13_arena::bpe_unpack(p, n, u)) return u;
    }
    return Bytes(p, p + n);
}

struct WalkImg { std::vector<uint32_t> path; int idx; Img im; };

void walk_pach_tpls(const Bytes& raw_in, std::vector<uint32_t>& path, std::vector<WalkImg>& out) {
    const Bytes raw = maybe_bpe(raw_in.data(), raw_in.size());
    if (raw.size() >= 8 && std::memcmp(raw.data(), "PACH", 4) == 0) {
        for (auto& [pid, pdata] : wwe13_arena::pach_parts(raw)) {
            path.push_back(pid);
            walk_pach_tpls(pdata, path, out);
            path.pop_back();
        }
    } else if (raw.size() >= 12 && be32(raw.data()) == 0x0020AF30u) {
        auto imgs = decode_tpl_all(raw.data(), raw.size());
        for (int i = 0; i < int(imgs.size()); ++i) {
            out.push_back({ path, i, std::move(imgs[size_t(i)]) });
        }
    }
}

struct DiscGfxBank {
    std::map<std::string, Img> mlye_bgs;    // stage "0030" -> RGB backdrop
    std::map<std::string, Img> etex_bars;   // stage "0030" -> bar RGBA
    std::map<std::string, Img> etex_logos;  // stage "0030" -> logo RGBA
    std::map<std::string, Img> unil_logos;  // stage "0030" -> logo RGBA
    std::map<std::string, std::map<uint32_t, Img>> s10_map; // stage -> sub10 pid -> RGBA
    std::map<std::string, Img> s20_map;     // stage -> sub20 copyright bug RGBA
};

double img_rgb_mean(const Img& im) {
    if (im.empty()) return 0.0;
    uint64_t s = 0;
    const size_t n = size_t(im.w) * size_t(im.h);
    for (size_t i = 0; i < n; ++i) {
        s += im.px[i * 4 + 0] + im.px[i * 4 + 1] + im.px[i * 4 + 2];
    }
    return double(s) / double(n * 3u);
}

bool read_first_disc_file(wwe13_media::Source& src, const std::vector<const char*>& paths, Bytes& out) {
    for (const char* p : paths) {
        std::string why;
        if (src.has(p) && src.read(p, out, why) && !out.empty()) return true;
    }
    return false;
}

void extract_disc_gfx(wwe13_media::Source& src, DiscGfxBank& bank, const char* label) {
    // 1. MatchHD.pac -> MLYE/MB* VS backdrops
    Bytes match_pac;
    if (read_first_disc_file(src, { "pac/menu/MatchHD.pac", "pac/menu/matchhd.pac", "pac/menu/Match.pac" }, match_pac)) {
        for (const auto& e : parse_epac(match_pac)) {
            if (e.tag != "MLYE" || e.name.size() != 4 || e.name[0] != 'M' || e.name[1] != 'B' ||
                !std::isdigit(static_cast<unsigned char>(e.name[2])) || !std::isdigit(static_cast<unsigned char>(e.name[3])))
                continue;
            const std::string stage = "00" + e.name.substr(2);
            const Bytes raw = maybe_bpe(match_pac.data() + e.off, e.size);
            if (raw.size() < 8 || std::memcmp(raw.data(), "PACH", 4) != 0) continue;
            for (const auto& [pid, pd] : wwe13_arena::pach_parts(raw)) {
                if (pid != 7001u) continue;
                const Bytes dec = maybe_bpe(pd.data(), pd.size());
                if (dec.size() < 16) continue;
                const uint32_t cnt = le32(dec.data());
                if (cnt == 0 || cnt >= 64) continue;
                std::map<std::string, Img> tex_map;
                for (uint32_t i = 0; i < cnt; ++i) {
                    const size_t base = 16u + size_t(i) * 32u;
                    if (base + 32u > dec.size()) break;
                    std::string nm(reinterpret_cast<const char*>(dec.data() + base), 16);
                    const size_t nul = nm.find('\0');
                    if (nul != std::string::npos) nm.resize(nul);
                    nm = lower_str(nm);
                    const uint32_t esz = le32(dec.data() + base + 20);
                    const uint32_t eoff = le32(dec.data() + base + 24);
                    if (eoff + 4u <= dec.size() && be32(dec.data() + eoff) == 0x0020AF30u) {
                        const size_t avail = std::min<size_t>(esz, dec.size() - eoff);
                        auto imgs = decode_tpl_all(dec.data() + eoff, avail);
                        if (!imgs.empty()) tex_map[nm] = std::move(imgs[0]);
                    }
                }
                Img bg_im;
                auto it_bg = tex_map.find("bg");
                if (it_bg != tex_map.end() && it_bg->second.w >= 512 && it_bg->second.h >= 256) {
                    Img cand = it_bg->second;
                    force_opaque(cand);
                    if (img_rgb_mean(cand) >= 28.0) bg_im = std::move(cand);
                }
                if (bg_im.empty()) {
                    auto it1 = tex_map.find("matchup_bg01"), it2 = tex_map.find("matchup_bg02");
                    if (it1 != tex_map.end() && it2 != tex_map.end()) {
                        Img l_im = it1->second, r_im = it2->second;
                        force_opaque(l_im); force_opaque(r_im);
                        Img st(l_im.w + r_im.w, std::max(l_im.h, r_im.h), 0, 0, 0, 255);
                        alpha_composite(st, l_im, 0, 0);
                        alpha_composite(st, r_im, l_im.w, 0);
                        if (img_rgb_mean(st) >= 28.0) bg_im = std::move(st);
                    }
                }
                if (bg_im.empty()) {
                    int best_area = 0;
                    const Img* best_p = nullptr;
                    for (const auto& [nm, im] : tex_map) {
                        if (nm.find("bg") != std::string::npos && im.w >= 128 && im.w * im.h > best_area) {
                            best_area = im.w * im.h;
                            best_p = &im;
                        }
                    }
                    if (best_p) {
                        Img cand = *best_p;
                        force_opaque(cand);
                        if (img_rgb_mean(cand) >= 28.0) bg_im = std::move(cand);
                    }
                }
                if (!bg_im.empty()) bank.mlye_bgs[stage] = std::move(bg_im);
            }
        }
    }

    // 2. menuHD.pac -> UNIL/P* show logos
    Bytes menu_pac;
    if (read_first_disc_file(src, { "pac/menu/menuHD.pac", "pac/menu/menuhd.pac", "pac/menu/menu.pac" }, menu_pac)) {
        for (const auto& e : parse_epac(menu_pac)) {
            if (e.tag != "UNIL" || e.name.size() != 4 || e.name[0] != 'P') continue;
            if (!std::isdigit(static_cast<unsigned char>(e.name[1])) ||
                !std::isdigit(static_cast<unsigned char>(e.name[2])) ||
                !std::isdigit(static_cast<unsigned char>(e.name[3]))) continue;
            const std::string stage = "0" + e.name.substr(1);
            Bytes slice_b(menu_pac.begin() + std::ptrdiff_t(e.off), menu_pac.begin() + std::ptrdiff_t(e.off + e.size));
            std::vector<uint32_t> path;
            std::vector<WalkImg> imgs;
            walk_pach_tpls(slice_b, path, imgs);
            if (!imgs.empty()) bank.unil_logos[stage] = std::move(imgs[0].im);
        }
    }

    // 3. evtgdhd.pac -> ETEX bars, logos, sub 10 LIVE! banners, sub 20 copyright bugs
    Bytes evt_pac;
    if (read_first_disc_file(src, { "pac/evt/evtgdhd.pac", "pac/evt/evtgd.pac" }, evt_pac)) {
        for (const auto& e : parse_epac(evt_pac)) {
            if (e.tag != "ETEX" || e.name.size() != 4) continue;
            bool all_dig = true;
            for (char c : e.name) if (!std::isdigit(static_cast<unsigned char>(c))) { all_dig = false; break; }
            if (!all_dig) continue;
            const int st_num = std::atoi(e.name.c_str());
            if (st_num < 0 || st_num >= 100) continue;
            Bytes slice_b(evt_pac.begin() + std::ptrdiff_t(e.off), evt_pac.begin() + std::ptrdiff_t(e.off + e.size));
            std::vector<uint32_t> path;
            std::vector<WalkImg> imgs;
            walk_pach_tpls(slice_b, path, imgs);

            Img best_bar;
            double best_bar_score = -1.0;
            std::map<uint32_t, Img> d10;
            for (auto& wi : imgs) {
                if (wi.path.empty()) continue;
                const uint32_t top_pid = wi.path[0];
                if (wi.path.size() >= 2 && top_pid == 10u) {
                    d10[wi.path[1]] = wi.im;
                } else if (wi.path.size() >= 2 && top_pid == 20u && wi.path[1] == 0u) {
                    bank.s20_map[e.name] = wi.im;
                }
                if (top_pid != 0u && top_pid != 10u) continue;
                if (wi.path.size() == 2 && wi.path[0] == 0u && wi.path[1] == 0u && !bank.etex_logos.count(e.name)) {
                    bank.etex_logos[e.name] = wi.im;
                }
                const double aspect = double(wi.im.w) / double(std::max(1, wi.im.h));
                if (wi.im.w >= 256 && wi.im.h >= 32 && aspect >= 3.0) {
                    Img trimmed = trim_alpha(wi.im, 24u);
                    if (trimmed.w >= 180 && trimmed.h >= 20) {
                        const double pri = (top_pid == 0u) ? 2.0 : 1.5;
                        const bool bonus_pid = (wi.path.size() == 2 &&
                            ((wi.path[0] == 0u && wi.path[1] == 1u) || (wi.path[0] == 10u && (wi.path[1] == 0u || wi.path[1] == 1u))));
                        const double sc = double(trimmed.w) * pri + (bonus_pid ? 120.0 : 0.0) + (trimmed.h >= 40 ? 80.0 : 0.0);
                        if (sc > best_bar_score) {
                            best_bar_score = sc;
                            best_bar = std::move(trimmed);
                        }
                    }
                }
            }
            if (!best_bar.empty()) bank.etex_bars[e.name] = std::move(best_bar);
            if (!d10.empty()) bank.s10_map[e.name] = std::move(d10);
        }
    }

    log_gfx(std::string(label) + ": extracted " + std::to_string(bank.mlye_bgs.size()) + " MatchHD backdrops, " +
            std::to_string(bank.unil_logos.size()) + " UNIL logos, " + std::to_string(bank.etex_bars.size()) + " ETEX bars");
}

// ============================================================================
// Helper: Render W13A 3D shot directly into Img
// ============================================================================
bool render_w13a_img(const Bytes& w13a, int w, int h, int ss, const Rgb3& rope_rgb,
                     const float eye[3], const float at[3], Img& out) {
    wwe13_arena::RingMade rm;
    rm.made = true;
    rm.ropes[0] = { int(rope_rgb[0]), int(rope_rgb[1]), int(rope_rgb[2]) };
    Bytes rgba;
    std::string why;
    if (!wwe13_arena::render_w13a_shot_rgba(w13a, w, h, ss, &rm, eye, at, true, rgba, why) ||
        rgba.size() != size_t(w) * size_t(h) * 4u) {
        return false;
    }
    out.w = w;
    out.h = h;
    out.px = std::move(rgba);
    return true;
}

Rgb3 read_rope_rgb_from_arena_json(const json& aj, Rgb3 def = { 180, 32, 36 }) {
    auto read_arr = [&](const json& arr) -> bool {
        if (!arr.is_array() || arr.empty() || !arr[0].is_array() || arr[0].size() < 3) return false;
        def = {
            uint8_t(std::clamp(arr[0][0].get<int>(), 0, 255)),
            uint8_t(std::clamp(arr[0][1].get<int>(), 0, 255)),
            uint8_t(std::clamp(arr[0][2].get<int>(), 0, 255))
        };
        return true;
    };
    if (aj.is_object()) {
        if (aj.contains("ring") && aj["ring"].is_object() && aj["ring"].contains("ropes") && read_arr(aj["ring"]["ropes"]))
            return def;
        if (aj.contains("ropes") && read_arr(aj["ropes"]))
            return def;
    }
    return def;
}

// Check whether a folder arena is missing any of its 8 broadcast graphics (or has a poisoned blank preview_hd.png).
bool folder_arena_needs_gfx(const fs::path& dir) {
    std::error_code ec;
    if (!fs::is_regular_file(dir / "arena.w13", ec)) return false;
    if (is_blank_placeholder_preview(dir / "preview_hd.png")) return true;
    static const char* const kPngs[] = {
        "backdrop_hd.png", "nameplate_bar.png", "nameplate_logo.png",
        "show_open_banner.png", "show_open_bug.png"
    };
    for (const char* f : kPngs) {
        if (!fs::is_regular_file(dir / f, ec) || fs::file_size(dir / f, ec) == 0u) return true;
    }
    if (!fs::is_regular_file(dir / "backdrop.bin", ec) || fs::file_size(dir / "backdrop.bin", ec) != 38432u) return true;
    if (!fs::is_regular_file(dir / "nameplate.bin", ec) || fs::file_size(dir / "nameplate.bin", ec) != 4u * 2576u) return true;
    return false;
}

std::vector<fs::path> find_disc_candidates(const fs::path& top) {
    std::vector<fs::path> out;
    std::error_code ec;
    auto scan_dir = [&](const fs::path& dir) {
        if (!fs::is_directory(dir, ec)) return;
        for (const auto& e : fs::directory_iterator(dir, ec)) {
            const std::string ext = lower_str(e.path().extension().string());
            if (e.is_regular_file(ec) && (ext == ".rvz" || ext == ".wia" || ext == ".iso" || ext == ".wbfs" ||
                                          ext == ".gcz" || ext == ".ciso" || ext == ".gcm" || ext == ".wdf")) {
                out.push_back(e.path());
            } else if (e.is_directory(ec) && fs::is_directory(e.path() / "sys", ec) && fs::is_directory(e.path() / "files", ec)) {
                out.push_back(e.path());
            }
        }
    };
    scan_dir(top / "roms");
    scan_dir(top);
    std::sort(out.begin(), out.end());
    return out;
}

std::unique_ptr<wwe13_media::Source> open_wii_disc(const fs::path& top, const char* id_prefix, uint64_t expected_bg_bytes) {
    for (const fs::path& p : find_disc_candidates(top)) {
        std::string why;
        auto s = wwe13_media::Source::open(p, why);
        if (!s) continue;
        const std::string gid = s->game_id();
        if (gid.rfind(id_prefix, 0) == 0) return s;
        uint64_t bgsz = 0;
        if (expected_bg_bytes > 0 && s->size_of("pac/bg/bg.pac", bgsz) && bgsz == expected_bg_bytes) return s;
    }
    return nullptr;
}

// ============================================================================
// 1. Classic AKI Arenas (World Tour, VPW64, VPW2)
// ============================================================================
Img extract_aki97_mat_logo(const ri::RomFiles& rf, uint32_t ov1_rom, uint32_t ov1_vram,
                           uint32_t ring_pals_ptrs_vram, int v, bool bw) {
    const Bytes& rom = rf.rom();
    auto ov1 = [&](uint32_t vram) -> size_t { return size_t(ov1_rom) + size_t(vram - ov1_vram); };
    const size_t ptr_off = ov1(ring_pals_ptrs_vram) + size_t(v) * 4u;
    if (ptr_off + 4u > rom.size()) return {};
    const uint32_t rp_vram = be32(&rom[ptr_off]);
    if (rp_vram < ov1_vram) return {};
    const size_t rp_off = ov1(rp_vram) + 6u;
    if (rp_off + 4u > rom.size()) return {};
    const uint16_t p3 = be16(&rom[rp_off]);
    const uint16_t p4 = be16(&rom[rp_off + 2u]);
    const Bytes* pal3 = rf.get(p3), *tex3 = rf.get(uint32_t(p3) + 1u);
    const Bytes* pal4 = rf.get(p4), *tex4 = rf.get(uint32_t(p4) + 1u);
    if (!pal3 || !tex3 || !pal4 || !tex4) return {};
    Img l_im = decode_aki_raw_pic(*pal3, *tex3);
    Img r_im = decode_aki_raw_pic(*pal4, *tex4);
    if (l_im.empty() || r_im.empty()) return {};
    Img comb(l_im.w + r_im.w, std::max(l_im.h, r_im.h));
    alpha_composite(comb, l_im, 0, 0);
    alpha_composite(comb, r_im, l_im.w, 0);
    if (bw) to_grayscale(comb);
    return strip_border_bg(comb);
}

int build_aki_arena_gfx(const fs::path& top, ri::Roms& roms) {
    const fs::path aki_root = top / "content" / "aki_arenas";
    std::error_code ec;
    if (!fs::is_directory(aki_root, ec)) return 0;

    std::vector<std::string> todo;
    for (const auto& e : fs::directory_iterator(aki_root, ec)) {
        if (!e.is_directory(ec)) continue;
        const std::string fn = e.path().filename().string();
        if (fn.empty() || fn[0] == '_') continue;
        if (folder_arena_needs_gfx(e.path())) todo.push_back(fn);
    }
    if (todo.empty()) return 0;
    std::sort(todo.begin(), todo.end());

    startup_status::say(startup_status::Kind::Making, "Classic AKI arena thumbnails and VS backdrops");

    static const std::map<std::string, Rgb3> kAkiAccents = {
        { "vpw2_01_budokan",        { 205, 45, 50 } },
        { "vpw2_02_tokyo_dome",     { 50, 125, 220 } },
        { "vpw2_03_aki_hall",       { 195, 145, 45 } },
        { "vpw2_04_outdoor_stadium",{ 45, 165, 115 } },
        { "vpw2_05_dome_road",      { 165, 65, 195 } },
        { "vpw64_01_nsw",           { 195, 45, 45 } },
        { "vpw64_02_ewf",           { 45, 115, 210 } },
        { "vpw64_03_wou",           { 185, 145, 40 } },
        { "vpw64_04_daw",           { 155, 55, 175 } },
        { "vpw64_05_ilw",           { 45, 165, 145 } },
        { "vpw64_06_wcw",           { 50, 120, 215 } },
        { "vpw64_07_nwo",           { 195, 195, 205 } },
        { "vpw64_08_shirokuro",     { 175, 175, 175 } },
        { "wt_01_wcw",              { 50, 120, 215 } },
        { "wt_02_nwo",              { 195, 195, 205 } },
        { "wt_03_doa",              { 195, 55, 45 } },
        { "wt_04_iu",               { 45, 165, 145 } },
    };
    static const std::map<std::string, int> kV64V = {
        { "vpw64_01_nsw", 0 }, { "vpw64_02_ewf", 1 }, { "vpw64_03_wou", 2 }, { "vpw64_04_daw", 3 },
        { "vpw64_05_ilw", 4 }, { "vpw64_06_wcw", 5 }, { "vpw64_07_nwo", 6 }, { "vpw64_08_shirokuro", 8 },
    };
    static const std::map<std::string, int> kWtV = {
        { "wt_01_wcw", 0 }, { "wt_02_nwo", 1 }, { "wt_03_doa", 2 }, { "wt_04_iu", 3 },
    };
    struct CamPair { float eye[3]; float at[3]; };
    static const std::map<std::string, CamPair> kVpw2Insets = {
        { "vpw2_01_budokan",         { { -260, 220, -480 }, {    0, 380,  460 } } },
        { "vpw2_02_tokyo_dome",      { { -320, 240, -520 }, {    0, 420,  600 } } },
        { "vpw2_03_aki_hall",        { { -360, 240, -460 }, {  180, 310,  420 } } },
        { "vpw2_04_outdoor_stadium", { { -380, 220, -520 }, { -120, 520,  560 } } },
        { "vpw2_05_dome_road",       { { -140, 260,  480 }, {    0, 210, 1680 } } },
    };

    // Pre-extract ROM-sourced logos on the main thread (ri::Roms isn't thread-safe for concurrent lazy init)
    std::map<std::string, Img> pre_logos;
    if (const ri::RomFiles* rf = roms.files("vpw64")) {
        for (const auto& [fn, v] : kV64V) {
            pre_logos[fn] = extract_aki97_mat_logo(*rf, 0xF6D170u, 0x80088000u, 0x800E8740u, v, fn == "vpw64_08_shirokuro");
        }
    }
    if (const ri::RomFiles* rf = roms.files("worldtour")) {
        for (const auto& [fn, v] : kWtV) {
            pre_logos[fn] = extract_aki97_mat_logo(*rf, 0xA69570u, 0x80090000u, 0x800E6348u, v, false);
        }
    }

    std::atomic<size_t> next_i{ 0 };
    std::atomic<int> built{ 0 };
    const unsigned n_threads = std::clamp(std::thread::hardware_concurrency(), 1u, 6u);

    auto worker = [&]() {
        while (true) {
            const size_t i = next_i.fetch_add(1);
            if (i >= todo.size()) break;
            const std::string& folder = todo[i];
            const fs::path adir = aki_root / folder;
            Bytes w13a;
            if (!read_bytes_file(adir / "arena.w13", w13a)) continue;
            const json aj = read_json_file(adir / "arena.json");
            const Rgb3 rope_rgb = read_rope_rgb_from_arena_json(aj, { 100, 100, 100 });
            const bool bw = (folder == "vpw64_08_shirokuro");
            const auto ait = kAkiAccents.find(folder);
            const Rgb3 accent = (ait != kAkiAccents.end()) ? ait->second : Rgb3{ 65, 130, 210 };

            float eye[3] = { -580.0f, 390.0f, -680.0f };
            float at[3]  = {   20.0f, 130.0f,   80.0f };
            if (folder == "vpw2_05_dome_road") {
                eye[0] = -340; eye[1] = 440; eye[2] = -640;
                at[0]  =   10; at[1]  = 145; at[2]  =  480;
            } else if (folder.rfind("vpw2_", 0) == 0) {
                eye[0] = -620; eye[1] = 410; eye[2] = -760;
                at[0]  =   20; at[1]  = 160; at[2]  =  120;
            }

            Img shot_prev, shot_wide;
            if (!render_w13a_img(w13a, 512, 384, 2, rope_rgb, eye, at, shot_prev)) continue;
            if (!render_w13a_img(w13a, 640, 360, 2, rope_rgb, eye, at, shot_wide)) shot_wide = shot_prev;

            Img logo;
            const bool is_vpw2_inset = (kVpw2Insets.count(folder) != 0);
            if (is_vpw2_inset) {
                const auto& cam = kVpw2Insets.at(folder);
                if (render_w13a_img(w13a, 256, 256, 2, rope_rgb, cam.eye, cam.at, logo)) {
                    draw_rect_outline(logo, 0, 0, 255, 255, 6, 240, 242, 248, 255);
                    draw_rect_outline(logo, 6, 6, 249, 249, 3, 20, 22, 28, 255);
                }
            } else {
                auto lit = pre_logos.find(folder);
                if (lit != pre_logos.end()) logo = lit->second;
            }
            const Img* lp = logo.empty() ? nullptr : &logo;

            std::error_code fec;
            const Img bar = make_styled_bar(accent, nullptr, 768, 128);
            const Img badge = lp ? fit_logo_badge(*lp, 256, 14) : Img(256, 256);

            if (!fs::is_regular_file(adir / "nameplate_bar.png", fec)) save_png_rgba(adir / "nameplate_bar.png", bar);
            if (!fs::is_regular_file(adir / "nameplate_logo.png", fec)) save_png_rgba(adir / "nameplate_logo.png", badge);
            if (!fs::is_regular_file(adir / "nameplate.bin", fec) || fs::file_size(adir / "nameplate.bin", fec) != 4u * 2576u) {
                const Bytes nb = encode_nameplate_bin(bar, badge);
                write_file_atomic(adir / "nameplate.bin", nb.data(), nb.size());
            }
            if (!fs::is_regular_file(adir / "show_open_banner.png", fec)) {
                save_png_rgba(adir / "show_open_banner.png", build_rom_show_open_banner(&bar, lp, accent, "LIVE!"));
            }
            if (!fs::is_regular_file(adir / "show_open_bug.png", fec)) {
                const char* yr = (folder.rfind("vpw2_", 0) == 0) ? "2000" : "1997";
                save_png_rgba(adir / "show_open_bug.png", build_rom_show_open_bug(lp, nullptr, yr, accent));
            }
            if (is_blank_placeholder_preview(adir / "preview_hd.png")) {
                save_png_rgba(adir / "preview_hd.png", make_hd_preview(shot_prev, lp, accent, bw, 512, 384));
            }
            const bool need_bd_hd = !fs::is_regular_file(adir / "backdrop_hd.png", fec);
            const bool need_bd_bin = (!fs::is_regular_file(adir / "backdrop.bin", fec) || fs::file_size(adir / "backdrop.bin", fec) != 38432u);
            if (need_bd_hd || need_bd_bin) {
                const Img* vs_logo = is_vpw2_inset ? nullptr : lp;
                const Img vs_bg = make_hd_vs_backdrop(shot_wide, vs_logo, accent, bw, 1280, 720, false);
                if (need_bd_hd) save_png_rgb(adir / "backdrop_hd.png", vs_bg);
                if (need_bd_bin) {
                    const Bytes bb = encode_backdrop_bin(vs_bg);
                    write_file_atomic(adir / "backdrop.bin", bb.data(), bb.size());
                }
            }
            built.fetch_add(1);
        }
    };

    std::vector<std::thread> pool;
    for (unsigned t = 0; t < std::min<unsigned>(n_threads, unsigned(todo.size())); ++t) pool.emplace_back(worker);
    for (auto& th : pool) th.join();
    log_gfx("classic AKI arenas: built graphics for " + std::to_string(built.load()) + " arena(s)");
    return built.load();
}

// ============================================================================
// 2. WWE '13 & WWE '12 Arenas
// ============================================================================
int build_wwe_disc_arena_gfx(const fs::path& top, const fs::path& arenas_root, const fs::path& recipe_path,
                             const char* game_label, const char* id_prefix, bool is_wwe12, const Img* wcw_fed_logo) {
    std::error_code ec;
    if (!fs::is_directory(arenas_root, ec)) return 0;
    const json meta = read_json_file(recipe_path);
    if (!meta.is_object() || !meta.contains("arenas") || !meta["arenas"].is_array()) return 0;

    struct Job { std::string folder, stage, era; };
    std::vector<Job> todo;
    for (const auto& item : meta["arenas"]) {
        if (!item.is_object()) continue;
        const std::string folder = item.value("folder", std::string());
        const std::string stage = item.value("stage", std::string());
        if (folder.empty() || stage.empty()) continue;
        const fs::path adir = arenas_root / fs::u8path(folder);
        if (!fs::is_directory(adir, ec)) continue;
        if (folder_arena_needs_gfx(adir)) {
            todo.push_back({ folder, stage, item.value("era", std::string("modern")) });
        }
    }
    if (todo.empty()) return 0;

    startup_status::say(startup_status::Kind::Making, std::string(game_label) + " arena thumbnails and VS backdrops");

    DiscGfxBank bank;
    const uint64_t expected_bg = (meta.contains("pack") && meta["pack"].is_object()) ? meta["pack"].value("bytes", uint64_t(0)) : 0ull;
    if (auto disc = open_wii_disc(top, id_prefix, expected_bg)) {
        extract_disc_gfx(*disc, bank, game_label);
    } else {
        log_gfx(std::string(game_label) + ": disc not present in roms\\; generating 3D preview & backdrop graphics from arena.w13");
    }

    std::atomic<size_t> next_i{ 0 };
    std::atomic<int> built{ 0 };
    const unsigned n_threads = std::clamp(std::thread::hardware_concurrency(), 1u, 6u);

    auto worker = [&]() {
        while (true) {
            const size_t i = next_i.fetch_add(1);
            if (i >= todo.size()) break;
            const Job& job = todo[i];
            const fs::path adir = arenas_root / fs::u8path(job.folder);
            Bytes w13a;
            if (!read_bytes_file(adir / "arena.w13", w13a)) continue;
            const json aj = read_json_file(adir / "arena.json");
            const Rgb3 rope_rgb = read_rope_rgb_from_arena_json(aj, { 180, 32, 36 });

            const Img* logo = nullptr;
            auto uit = bank.unil_logos.find(job.stage);
            if (uit != bank.unil_logos.end() && !uit->second.empty()) logo = &uit->second;
            else {
                auto eit = bank.etex_logos.find(job.stage);
                if (eit != bank.etex_logos.end() && !eit->second.empty()) logo = &eit->second;
            }
            const Rgb3 accent = logo ? dominant_accent(*logo, { 180, 40, 40 }) : Rgb3{ 180, 40, 40 };

            Img bar;
            auto bit = bank.etex_bars.find(job.stage);
            if (bit != bank.etex_bars.end() && !bit->second.empty()) {
                bar = process_w13_bar(bit->second, accent, 1.0f, 768, 128);
            } else {
                bar = make_styled_bar(accent, nullptr, 768, 128);
            }
            const Img badge = logo ? fit_logo_badge(*logo, 256, 12) : Img(256, 256);

            std::error_code fec;
            if (!fs::is_regular_file(adir / "nameplate_bar.png", fec)) save_png_rgba(adir / "nameplate_bar.png", bar);
            if (!fs::is_regular_file(adir / "nameplate_logo.png", fec)) save_png_rgba(adir / "nameplate_logo.png", badge);
            if (!fs::is_regular_file(adir / "nameplate.bin", fec) || fs::file_size(adir / "nameplate.bin", fec) != 4u * 2576u) {
                const Bytes nb = encode_nameplate_bin(bar, badge);
                write_file_atomic(adir / "nameplate.bin", nb.data(), nb.size());
            }

            if (!fs::is_regular_file(adir / "show_open_banner.png", fec)) {
                Img so_ban;
                if (is_wwe12) {
                    so_ban = build_rom_show_open_banner(&bar, logo, accent, "LIVE!");
                } else {
                    static const std::map<uint32_t, Img> kEmptyS10;
                    auto s10it = bank.s10_map.find(job.stage);
                    so_ban = build_w13_show_open_banner(job.stage, (s10it != bank.s10_map.end()) ? s10it->second : kEmptyS10, bar, logo, accent);
                }
                save_png_rgba(adir / "show_open_banner.png", so_ban);
            }
            if (!fs::is_regular_file(adir / "show_open_bug.png", fec)) {
                auto s20it = bank.s20_map.find(job.stage);
                Img so_bug;
                if (s20it != bank.s20_map.end() && !s20it->second.empty()) {
                    so_bug = build_w13_show_open_bug(&s20it->second, logo, accent);
                } else if (is_wwe12 && job.era == "wcw") {
                    so_bug = build_rom_show_open_bug(logo, wcw_fed_logo, "1998", accent);
                } else if (is_wwe12) {
                    so_bug = build_rom_show_open_bug(logo, nullptr, "2011", accent);
                } else {
                    so_bug = build_w13_show_open_bug(nullptr, logo, accent);
                }
                save_png_rgba(adir / "show_open_bug.png", so_bug);
            }

            const float eye[3] = { -660.0f, 430.0f, -940.0f };
            const float at[3]  = {   40.0f, 220.0f,  850.0f };
            const bool need_prev = is_blank_placeholder_preview(adir / "preview_hd.png");
            const bool need_bd_hd = !fs::is_regular_file(adir / "backdrop_hd.png", fec);
            const bool need_bd_bin = (!fs::is_regular_file(adir / "backdrop.bin", fec) || fs::file_size(adir / "backdrop.bin", fec) != 38432u);
            auto mit = bank.mlye_bgs.find(job.stage);
            // WWE '13 MatchHD stages whose MLYE bg has Attitude Era chapter text ("GANG RULZ", "HART & SOUL") or
            // low-res zoomed text ("SUN"): render the crisp 3D arena.w13 wide shot + centered UNIL show logo instead.
            const bool skip_mlye_bg = !is_wwe12 && (
                job.stage == "0032" || job.stage == "0034" || job.stage == "0048" || job.stage == "0049"
            );
            // WWE '13 MatchHD stages whose MLYE bg already has the full show title/logo baked across the center:
            // keep the authentic MatchHD artwork clean without stamping a duplicate UNIL logo on top.
            const bool mlye_has_baked_logo = !is_wwe12 && (
                job.stage == "0010" || job.stage == "0028" || job.stage == "0035" || job.stage == "0036" ||
                job.stage == "0038" || job.stage == "0045" || job.stage == "0046" || job.stage == "0047"
            );
            const Img* mlye_bg = (!skip_mlye_bg && mit != bank.mlye_bgs.end() && !mit->second.empty()) ? &mit->second : nullptr;

            Img shot_prev;
            if (need_prev || ((need_bd_hd || need_bd_bin) && !mlye_bg)) {
                if (!render_w13a_img(w13a, 512, 384, 2, rope_rgb, eye, at, shot_prev)) {
                    Bytes pbin;
                    if (read_bytes_file(adir / "preview.bin", pbin)) {
                        shot_prev = decode_preview_tiles_bytes(pbin.data(), pbin.size());
                    }
                }
            }
            if (need_prev && !shot_prev.empty()) {
                save_png_rgba(adir / "preview_hd.png", make_hd_preview(shot_prev, logo, accent, false, 512, 384));
            }
            if (need_bd_hd || need_bd_bin) {
                Img shot_wide;
                const Img* vs_src = mlye_bg;
                if (!vs_src) {
                    if (render_w13a_img(w13a, 640, 360, 2, rope_rgb, eye, at, shot_wide)) vs_src = &shot_wide;
                    else if (!shot_prev.empty()) vs_src = &shot_prev;
                }
                if (vs_src && !vs_src->empty()) {
                    const Img* vs_logo = (mlye_bg && mlye_has_baked_logo) ? nullptr : logo;
                    const Img vs_bg = make_hd_vs_backdrop(*vs_src, vs_logo, accent, false, 1280, 720, mlye_bg != nullptr);
                    if (need_bd_hd) save_png_rgb(adir / "backdrop_hd.png", vs_bg);
                    if (need_bd_bin) {
                        const Bytes bb = encode_backdrop_bin(vs_bg);
                        write_file_atomic(adir / "backdrop.bin", bb.data(), bb.size());
                    }
                }
            }
            built.fetch_add(1);
        }
    };

    std::vector<std::thread> pool;
    for (unsigned t = 0; t < std::min<unsigned>(n_threads, unsigned(todo.size())); ++t) pool.emplace_back(worker);
    for (auto& th : pool) th.join();
    log_gfx(std::string(game_label) + " arenas: built graphics for " + std::to_string(built.load()) + " arena(s)");
    return built.load();
}

// ============================================================================
// 3. Built-in Added Arenas (Revenge 6 + WM2000 7 -> content/arena_gfx/added_0..12)
// ============================================================================
int build_added_arena_gfx(const fs::path& top, ri::Roms& roms, const Img* wwf_scratch, const Img* wcw_fed) {
    const fs::path wmport_path = top / "content" / "wmport.bin";
    std::error_code ec;
    if (!fs::is_regular_file(wmport_path, ec)) return 0;

    struct AddedDef { int idx; bool is_wm; int vid; uint32_t f0; uint32_t f1; Rgb3 accent; };
    static const AddedDef kDefs[13] = {
        { 0,  false, 0, 0x36Bu,  0u,      { 210, 165, 40 } },
        { 1,  false, 4, 0x3AAu,  0u,      { 220, 105, 25 } },
        { 2,  false, 3, 0x3C4u,  0u,      { 35, 175, 195 } },
        { 3,  true,  0, 0x0151u, 0x0152u, { 200, 30, 30 } },
        { 4,  false, 1, 0x35Au,  0u,      { 190, 190, 200 } },
        { 5,  false, 2, 0x38Bu,  0u,      { 45, 110, 220 } },
        { 6,  false, 5, 0x3D8u,  0u,      { 195, 45, 50 } },
        { 7,  true,  1, 0x0153u, 0u,      { 230, 110, 20 } },
        { 8,  true,  2, 0x0155u, 0x0154u, { 45, 100, 215 } },
        { 9,  true,  3, 0x0157u, 0x0156u, { 175, 145, 40 } },
        { 10, true,  4, 0x0159u, 0x0158u, { 190, 45, 45 } },
        { 11, true,  5, 0x015Bu, 0x015Cu, { 55, 145, 220 } },
        { 12, true,  6, 0u,      0x015Du, { 215, 155, 35 } },
    };
    static const uint32_t kWmUiLogoPair[7] = { 0x0085u, 0x0091u, 0x0087u, 0x0089u, 0x008Bu, 0x008Du, 0x008Fu };
    static const uint32_t kWmStageLogos[7] = { 0x65Fu,  0x669u,  0x67Fu,  0x673u,  0x6ADu,  0x6C1u,  0x68Bu  };

    auto needs_added = [&](int idx) {
        const fs::path odir = top / "content" / "arena_gfx" / ("added_" + std::to_string(idx));
        static const char* const kFiles[] = {
            "preview_hd.png", "backdrop_hd.png", "nameplate_bar.png",
            "nameplate_logo.png", "show_open_banner.png", "show_open_bug.png"
        };
        for (const char* f : kFiles) if (!fs::is_regular_file(odir / f, ec)) return true;
        if (!fs::is_regular_file(odir / "nameplate.bin", ec) || fs::file_size(odir / "nameplate.bin", ec) != 4u * 2576u) return true;
        return false;
    };

    bool any_rev = false, any_wm = false;
    for (const auto& d : kDefs) {
        if (!needs_added(d.idx)) continue;
        if (d.is_wm) any_wm = true; else any_rev = true;
    }
    if (!any_rev && !any_wm) return 0;

    const ri::RomFiles* rev_rf = any_rev ? roms.files("revenge") : nullptr;
    const ri::RomFiles* wm_rf  = any_wm  ? roms.files("wm2000")  : nullptr;
    if (!rev_rf && !wm_rf) return 0;

    Bytes wmport;
    if (!read_bytes_file(wmport_path, wmport)) return 0;
    static const uint8_t kSig[12] = { 'T','E','X',0, 0x00,0x40, 0x00,0x20, 0x08,0x02, 0x01,0x00 };
    std::vector<size_t> prev_offs;
    size_t pos = 0;
    while (pos + 2576u <= wmport.size()) {
        auto it = std::search(wmport.begin() + std::ptrdiff_t(pos), wmport.end(), std::begin(kSig), std::end(kSig));
        if (it == wmport.end()) break;
        const size_t hit = size_t(it - wmport.begin());
        if (hit + 2576u > wmport.size()) break;
        prev_offs.push_back(hit);
        pos = hit + 2576u;
    }
    uint32_t ebits = 15u;
    if (fs::is_regular_file(top / "firstrun" / "plan.bin", ec)) {
        const json rec = read_json_file(top / "content" / "firstrun.json");
        ebits = (rec.is_object() && rec.value("state", std::string()) == "done" && rec.value("extras_in", false))
            ? (rec.value("extras_bits", 0u) & 15u) : 0u;
    }
    int expected_present = 0;
    for (const auto& d : kDefs) {
        const uint32_t need_src = ri::wm_arena_source(d.idx);
        if (ebits != 0u && (ebits & need_src) == need_src) ++expected_present;
    }
    if (expected_present == 0 || prev_offs.size() < size_t(expected_present) * 6u) return 0;

    int built = 0;
    int present_slot = 0;
    for (const auto& d : kDefs) {
        const uint32_t need_src = ri::wm_arena_source(d.idx);
        if (ebits == 0u || (ebits & need_src) != need_src) continue;
        const int slot = present_slot++;
        if (!needs_added(d.idx)) continue;
        if (d.is_wm && !wm_rf) continue;
        if (!d.is_wm && !rev_rf) continue;

        const fs::path odir = top / "content" / "arena_gfx" / ("added_" + std::to_string(d.idx));
        fs::create_directories(odir, ec);

        Img logo, bar, badge, so_ban, so_bug;
        if (!d.is_wm) {
            const Bytes* pb = rev_rf->get(d.f0);
            const Bytes* tb = rev_rf->get(d.f0 + 1u);
            if (pb && tb) logo = strip_border_bg(decode_aki_raw_pic(*pb, *tb));
            bar = make_styled_bar(d.accent, nullptr, 768, 128);
            badge = logo.empty() ? Img(256, 256) : fit_logo_badge(logo, 256, 12);
            so_ban = build_rom_show_open_banner(&bar, logo.empty() ? nullptr : &logo, d.accent, "LIVE!");
            so_bug = build_rom_show_open_bug(logo.empty() ? nullptr : &logo, wcw_fed, "1998", d.accent);
        } else {
            if (d.f0 == 0x015Bu && d.f1 == 0x015Cu) {
                const Bytes* lb = wm_rf->get(0x015Bu), *rb = wm_rf->get(0x015Cu);
                Img comb(128, 64);
                if (lb) alpha_composite(comb, decode_tex0(*lb), 0, 0);
                if (rb) alpha_composite(comb, decode_tex0(*rb), 64, 0);
                bar = process_w13_bar(comb, d.accent, 0.65f, 768, 128);
                const Bytes* lp = wm_rf->get(kWmStageLogos[d.vid]), *lt = wm_rf->get(kWmStageLogos[d.vid] + 1u);
                if (lp && lt) logo = strip_border_bg(decode_aki_raw_pic(*lp, *lt));
                badge = logo.empty() ? Img(256, 256) : fit_logo_badge(logo, 256, 14);
            } else if (d.f0 == 0x0153u) {
                const Rgb3 a2 = { 255, 190, 50 };
                bar = make_styled_bar(d.accent, &a2, 768, 128);
                const Bytes* lp = wm_rf->get(kWmStageLogos[d.vid]), *lt = wm_rf->get(kWmStageLogos[d.vid] + 1u);
                if (lp && lt) logo = strip_border_bg(decode_aki_raw_pic(*lp, *lt));
                badge = logo.empty() ? Img(256, 256) : fit_logo_badge(logo, 256, 14);
            } else {
                Img bar_im;
                if (d.f0) { if (const Bytes* b = wm_rf->get(d.f0)) bar_im = decode_tex0(*b); }
                if (d.f1) { if (const Bytes* b = wm_rf->get(d.f1)) logo = decode_tex0(*b); }
                const float dk = (d.f0 == 0x0155u || d.f0 == 0x0157u) ? 0.55f : ((d.f0 == 0x0151u) ? 0.72f : 0.85f);
                bar = bar_im.empty() ? make_styled_bar(d.accent, nullptr, 768, 128) : process_w13_bar(bar_im, d.accent, dk, 768, 128);
                badge = logo.empty() ? Img(256, 256) : fit_logo_badge(logo, 256, 12);
            }
            const uint32_t f0 = kWmUiLogoPair[d.vid];
            const Bytes* wlb = wm_rf->get(f0), *wrb = wm_rf->get(f0 + 1u);
            Img wm_show_logo;
            if (wlb && wrb) {
                Img wl = decode_tex0(*wlb), wr = decode_tex0(*wrb);
                if (!wl.empty() && !wr.empty()) {
                    wm_show_logo = Img(wl.w + wr.w, std::max(wl.h, wr.h));
                    alpha_composite(wm_show_logo, wl, 0, 0);
                    alpha_composite(wm_show_logo, wr, wl.w, 0);
                }
            }
            Img so_bar = bar;
            if (d.vid == 5) enhance_brightness(so_bar, 0.45f);
            const Img* slp = wm_show_logo.empty() ? (logo.empty() ? nullptr : &logo) : &wm_show_logo;
            so_ban = build_rom_show_open_banner(&so_bar, slp, d.accent, "LIVE!");
            so_bug = build_rom_show_open_bug(slp, wwf_scratch, "1999", d.accent);
        }

        Bytes raw6(6u * 2576u);
        for (int k = 0; k < 6; ++k) {
            std::memcpy(&raw6[size_t(k) * 2576u], &wmport[prev_offs[size_t(slot * 6 + k)]], 2576u);
        }
        Img orig_prev = decode_preview_tiles_bytes(raw6.data(), raw6.size());
        if (orig_prev.empty()) continue;

        // Decode the clean unobstructed 320x240 40-tile 3D VS backdrop stored right after the 6 preview tiles in wmport.bin.
        const size_t bd_off = prev_offs[size_t(slot * 6 + 5)] + 2576u;
        Img orig_bd_320;
        if (bd_off + 38432u <= wmport.size()) {
            orig_bd_320 = decode_backdrop_bytes(wmport.data() + bd_off, wmport.size() - bd_off);
        }

        if (!fs::is_regular_file(odir / "nameplate_bar.png", ec)) save_png_rgba(odir / "nameplate_bar.png", bar);
        if (!fs::is_regular_file(odir / "nameplate_logo.png", ec)) save_png_rgba(odir / "nameplate_logo.png", badge);
        if (!fs::is_regular_file(odir / "nameplate.bin", ec) || fs::file_size(odir / "nameplate.bin", ec) != 4u * 2576u) {
            const Bytes nb = encode_nameplate_bin(bar, badge);
            write_file_atomic(odir / "nameplate.bin", nb.data(), nb.size());
        }
        if (!fs::is_regular_file(odir / "show_open_banner.png", ec)) save_png_rgba(odir / "show_open_banner.png", so_ban);
        if (!fs::is_regular_file(odir / "show_open_bug.png", ec)) save_png_rgba(odir / "show_open_bug.png", so_bug);

        const Img* lp = logo.empty() ? nullptr : &logo;
        if (!fs::is_regular_file(odir / "backdrop_hd.png", ec)) {
            const Img& vs_src = orig_bd_320.empty() ? orig_prev : orig_bd_320;
            save_png_rgb(odir / "backdrop_hd.png", make_hd_vs_backdrop(vs_src, lp, d.accent, false, 1280, 720, false));
        }
        if (!fs::is_regular_file(odir / "preview_hd.png", ec)) {
            Img clean = orig_prev;
            force_opaque(clean);
            for (int y = 42; y < 74; ++y) {
                for (int x = 68; x < 100; ++x) {
                    const uint8_t* top_p = clean.at(x, 41);
                    const uint8_t* left_p = clean.at(67, y);
                    const float ty = float(y - 41) / 33.0f;
                    const float tx = float(x - 67) / 33.0f;
                    const float w_left = tx / (tx + ty + 1e-4f);
                    const float w_top = 1.0f - w_left;
                    const float dark = 0.84f - 0.14f * std::min(1.0f, (tx + ty) * 0.5f);
                    uint8_t* dp = clean.at(x, y);
                    for (int c = 0; c < 3; ++c) {
                        dp[c] = clamp_u8_f((left_p[c] * w_left + top_p[c] * w_top) * dark);
                    }
                }
            }
            save_png_rgba(odir / "preview_hd.png", make_hd_preview(crop_img(clean, 2, 2, 100, 74), lp, d.accent, false, 512, 384));
        }
        ++built;
    }
    if (built) log_gfx("Revenge/WM2000 arenas: built HD graphics for " + std::to_string(built) + " arena(s)");
    return built;
}

// ============================================================================
// 4. Stock WWF No Mercy Arenas (stock_0..9 -> content/arena_gfx/stock_0..9)
// ============================================================================
int build_stock_nm_arena_gfx(const fs::path& top, const ri::RomFiles* nm_rf, const Img* wwf_scratch) {
    if (!nm_rf) return 0;
    std::error_code ec;
    struct StockSpec { uint32_t logo_fid, bar_fid, prev_fid0; Rgb3 accent; };
    static const StockSpec kSpecs[10] = {
        { 0x4673u, 0x4674u, 0x4641u, { 205, 35, 35 } },
        { 0x4678u, 0x4679u, 0x4665u, { 140, 130, 125 } },
        { 0x467Au, 0x467Bu, 0x463Bu, { 40, 115, 220 } },
        { 0x467Du, 0x467Cu, 0x466Bu, { 185, 150, 45 } },
        { 0x467Eu, 0x467Fu, 0x4635u, { 215, 155, 35 } },
        { 0x4680u, 0x4681u, 0x464Du, { 195, 45, 45 } },
        { 0x4682u, 0x4683u, 0x4659u, { 185, 38, 52 } },
        { 0x4685u, 0x4684u, 0x4647u, { 185, 195, 210 } },
        { 0x4688u, 0x4689u, 0x4653u, { 40, 175, 225 } },
        { 0x468Bu, 0x468Cu, 0x465Fu, { 205, 42, 32 } },
    };

    int built = 0;
    for (int v = 0; v < 10; ++v) {
        const fs::path odir = top / "content" / "arena_gfx" / ("stock_" + std::to_string(v));
        const bool need_bar  = !fs::is_regular_file(odir / "nameplate_bar.png", ec);
        const bool need_logo = !fs::is_regular_file(odir / "nameplate_logo.png", ec);
        const bool need_ban  = !fs::is_regular_file(odir / "show_open_banner.png", ec);
        const bool need_bug  = !fs::is_regular_file(odir / "show_open_bug.png", ec);
        const bool need_bd   = !fs::is_regular_file(odir / "backdrop_hd.png", ec);
        if (!need_bar && !need_logo && !need_ban && !need_bug && !need_bd) continue;

        fs::create_directories(odir, ec);
        const auto& sp = kSpecs[v];
        const Bytes* lb = nm_rf->get(sp.logo_fid);
        const Bytes* bb = nm_rf->get(sp.bar_fid);
        if (!lb || !bb) continue;
        const Img nm_logo = decode_tex0(*lb);
        const Img nm_bar_raw = decode_tex0(*bb);

        Img nm_bar;
        if (sp.bar_fid == 0x4674u) {
            const Rgb3 a2 = { 185, 192, 205 };
            nm_bar = make_styled_bar(sp.accent, &a2, 768, 128);
            const Img cap = resize_lanczos(trim_alpha(nm_bar_raw, 24u), 92, 124);
            alpha_composite(nm_bar, cap, 2, 2);
            alpha_composite(nm_bar, flip_horizontal(cap), 768 - 94, 2);
        } else {
            const float dk = (sp.bar_fid == 0x467Fu) ? 0.50f : ((sp.bar_fid == 0x4683u || sp.bar_fid == 0x4681u) ? 0.78f : 0.92f);
            nm_bar = process_w13_bar(nm_bar_raw, sp.accent, dk, 768, 128);
        }

        if (need_bar) save_png_rgba(odir / "nameplate_bar.png", nm_bar);
        if (need_logo) save_png_rgba(odir / "nameplate_logo.png", fit_logo_badge(nm_logo, 256, 12));
        if (need_ban) {
            Img so_ban;
            if (sp.bar_fid == 0x4674u) {
                so_ban = Img(768, 160);
                alpha_composite(so_ban, resize_lanczos(nm_bar, 768, 112), 0, 0);
                paste_fit(so_ban, nm_logo, 104, 8, 360, 104, 4, -1);
                draw_broadcast_text(so_ban, "LIVE!", 470, 28, 668, 86, 248, 250, 255, 255, true);
                alpha_composite(so_ban, make_subtitle_strip(756, 44, sp.accent), 6, 114);
            } else {
                so_ban = build_rom_show_open_banner(&nm_bar, &nm_logo, sp.accent, "LIVE!");
            }
            save_png_rgba(odir / "show_open_banner.png", so_ban);
        }
        if (need_bug) {
            save_png_rgba(odir / "show_open_bug.png", build_rom_show_open_bug(&nm_logo, wwf_scratch, "2000", sp.accent));
        }
        if (need_bd) {
            const Img bd_sd = decode_rom_backdrop(*nm_rf, 0x468Du + 40u * uint32_t(v));
            if (!bd_sd.empty()) {
                save_png_rgb(odir / "backdrop_hd.png", make_hd_vs_backdrop(bd_sd, nullptr, sp.accent, false, 1280, 720, true));
            }
        }
        ++built;
    }
    if (built) log_gfx("Stock No Mercy arenas: built HD graphics for " + std::to_string(built) + " arena(s)");
    return built;
}

}  // namespace

// Entry point called from main.cpp right after arcade_wwe13_media_build() and arcade_aki_arenas_build().
// Fast no-op when all present arenas already have valid HD + SD graphics; automatically fills missing
// graphics and heals any blank placeholder preview_hd.png on fresh installs or upgrades.
void arcade_arena_gfx_build() {
    const char* off = std::getenv("NM_ARENA_GFX");
    if ((off && std::strcmp(off, "0") == 0) || ultramodern::lockstep::on()) return;

    const fs::path top = arcade::program_folder();
    const fs::path roms_dir = top / "roms";
    std::error_code ec;

    // Quick pre-check: avoid touching ROMs or Wii discs if every present arena already has valid graphics.
    const bool has_roms_dir = fs::is_directory(roms_dir, ec);
    bool need_any_stock = false;
    if (has_roms_dir) {
        for (int v = 0; v < 10; ++v) {
            const fs::path d = top / "content" / "arena_gfx" / ("stock_" + std::to_string(v));
            if (!fs::is_regular_file(d / "backdrop_hd.png", ec) || !fs::is_regular_file(d / "nameplate_bar.png", ec) ||
                !fs::is_regular_file(d / "nameplate_logo.png", ec) || !fs::is_regular_file(d / "show_open_banner.png", ec) ||
                !fs::is_regular_file(d / "show_open_bug.png", ec)) {
                need_any_stock = true;
                break;
            }
        }
    }
    bool need_any_added = false;
    if (has_roms_dir && fs::is_regular_file(top / "content" / "wmport.bin", ec)) {
        uint32_t ebits = 15u;
        if (fs::is_regular_file(top / "firstrun" / "plan.bin", ec)) {
            const json rec = read_json_file(top / "content" / "firstrun.json");
            ebits = (rec.is_object() && rec.value("state", std::string()) == "done" && rec.value("extras_in", false))
                ? (rec.value("extras_bits", 0u) & 15u) : 0u;
        }
        for (int i = 0; i < 13; ++i) {
            const uint32_t need_src = ri::wm_arena_source(i);
            if (ebits == 0u || (ebits & need_src) != need_src) continue;
            const fs::path d = top / "content" / "arena_gfx" / ("added_" + std::to_string(i));
            if (!fs::is_regular_file(d / "preview_hd.png", ec) || !fs::is_regular_file(d / "backdrop_hd.png", ec) ||
                !fs::is_regular_file(d / "nameplate_bar.png", ec) || !fs::is_regular_file(d / "show_open_banner.png", ec)) {
                need_any_added = true;
                break;
            }
        }
    }
    auto any_dir_needs = [&](const fs::path& root) -> bool {
        if (!fs::is_directory(root, ec)) return false;
        for (const auto& e : fs::directory_iterator(root, ec)) {
            if (!e.is_directory(ec)) continue;
            const std::string fn = e.path().filename().string();
            if (!fn.empty() && fn[0] != '_' && folder_arena_needs_gfx(e.path())) return true;
        }
        return false;
    };
    const bool need_aki   = any_dir_needs(top / "content" / "aki_arenas");
    const bool need_wwe13 = any_dir_needs(top / "content" / "wwe13_arenas");
    const bool need_wwe12 = any_dir_needs(top / "content" / "wwe12_arenas");

    if (!need_any_stock && !need_any_added && !need_aki && !need_wwe13 && !need_wwe12) return;

    ri::Roms roms(roms_dir);
    Img wwf_scratch, wcw_fed;
    const ri::RomFiles* nm_rf = (need_any_stock || need_any_added) ? roms.files("nomercy") : nullptr;
    if (nm_rf) {
        if (const Bytes* b = nm_rf->get(0x4685u)) wwf_scratch = decode_tex0(*b);
    }
    if (need_any_added || need_wwe12) {
        if (const ri::RomFiles* rev_rf = roms.files("revenge")) {
            if (const Bytes* b = rev_rf->get(0x0118u)) wcw_fed = decode_tex0(*b);
        }
    }
    const Img* wwf_p = wwf_scratch.empty() ? nullptr : &wwf_scratch;
    const Img* wcw_p = wcw_fed.empty() ? nullptr : &wcw_fed;

    int total = 0;
    if (need_any_stock && nm_rf) total += build_stock_nm_arena_gfx(top, nm_rf, wwf_p);
    if (need_any_added)          total += build_added_arena_gfx(top, roms, wwf_p, wcw_p);
    if (need_aki)                total += build_aki_arena_gfx(top, roms);
    if (need_wwe13)              total += build_wwe_disc_arena_gfx(top, top / "content" / "wwe13_arenas",
                                                                   top / "assets" / "wwe13" / "arenas.json",
                                                                   "WWE '13", "S3X", false, wcw_p);
    if (need_wwe12)              total += build_wwe_disc_arena_gfx(top, top / "content" / "wwe12_arenas",
                                                                   top / "assets" / "wwe12" / "arenas.json",
                                                                   "WWE '12", "SW6", true, wcw_p);
    if (total > 0) {
        startup_status::say(startup_status::Kind::Added, "arena thumbnails and VS backdrops for " + std::to_string(total) + " arenas");
    }
}
