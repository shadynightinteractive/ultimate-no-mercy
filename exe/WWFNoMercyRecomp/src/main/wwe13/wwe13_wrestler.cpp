// wwe13_wrestler.cpp -- WWE '13 (Wii) wrestler extractor (.w13w, photo.bin) and live 97-bone retargeting & skinning
// onto No Mercy's 19-bone AKI skeleton.
#include "wwe13_wrestler.h"
#include "wwe13_arena.h"
#include "../../romimport/rr_core.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <unordered_map>

namespace wwe13_wrestler {

namespace {

using Bytes = std::vector<uint8_t>;
constexpr float PI = 3.14159265358979323846f;
constexpr float DEG2RAD = PI / 180.0f;

struct Short : std::runtime_error { Short() : std::runtime_error("short") {} };

// Reads a little-endian 32-bit value.
inline uint32_t le32(const uint8_t* p) { return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24); }
// Reads a little-endian 16-bit value.
inline uint16_t le16(const uint8_t* p) { return uint16_t(p[0] | (p[1] << 8)); }
// Reads a big-endian 32-bit value; throws Short past the end.
inline uint32_t be32(const Bytes& d, size_t p) { if (p + 4 > d.size()) throw Short(); return (uint32_t(d[p]) << 24) | (uint32_t(d[p + 1]) << 16) | (uint32_t(d[p + 2]) << 8) | d[p + 3]; }
// Reads a big-endian 16-bit value; throws Short past the end.
inline uint16_t be16(const Bytes& d, size_t p) { if (p + 2 > d.size()) throw Short(); return uint16_t((d[p] << 8) | d[p + 1]); }
// Reads a big-endian signed 16-bit value.
inline int16_t bes16(const Bytes& d, size_t p) { return int16_t(be16(d, p)); }
// Reads one byte; throws Short past the end.
inline uint8_t be8(const Bytes& d, size_t p) { if (p >= d.size()) throw Short(); return d[p]; }
// Reads a big-endian 32-bit float.
inline float bef(const Bytes& d, size_t p) { uint32_t u = be32(d, p); float f; std::memcpy(&f, &u, 4); return f; }
// A copy of part of the data, cut short at its end.
inline Bytes slice(const Bytes& d, size_t a, size_t n) { if (a >= d.size()) return {}; return Bytes(d.begin() + a, d.begin() + std::min(d.size(), a + n)); }

// Appends one byte.
inline void push_u8(Bytes& o, uint8_t v) { o.push_back(v); }
// Appends a 16-bit value, low byte first.
inline void push_u16(Bytes& o, uint16_t v) { o.push_back(uint8_t(v)); o.push_back(uint8_t(v >> 8)); }
// Appends a 32-bit value, low byte first.
inline void push_u32(Bytes& o, uint32_t v) { for (int i = 0; i < 4; i++) o.push_back(uint8_t(v >> (8 * i))); }
// Appends a signed 32-bit value, low byte first.
inline void push_i32(Bytes& o, int32_t v) { push_u32(o, uint32_t(v)); }
// Appends a 32-bit float.
inline void push_f32(Bytes& o, float v) { uint32_t u; std::memcpy(&u, &v, 4); push_u32(o, u); }

struct Reader {
    const uint8_t* p = nullptr;
    size_t n = 0, at = 0;
    bool ok(size_t k) const { return at + k <= n; }
    uint8_t u8() { if (!ok(1)) throw Short(); return p[at++]; }
    uint16_t u16() { if (!ok(2)) throw Short(); uint16_t v = le16(p + at); at += 2; return v; }
    uint32_t u32() { if (!ok(4)) throw Short(); uint32_t v = le32(p + at); at += 4; return v; }
    int32_t i32() { return int32_t(u32()); }
    float f32() { uint32_t u = u32(); float f; std::memcpy(&f, &u, 4); return f; }
    Bytes bytes(size_t k) { if (!ok(k)) throw Short(); Bytes b(p + at, p + at + k); at += k; return b; }
};

// ---- EPAC / EPK8 / PACH / BPE ----
struct PacEntry { std::string tag, name; size_t off, size; };

// Lists the entries of an EPAC or EPK8 pack directory.
std::vector<PacEntry> read_epac(const Bytes& b) {
    std::vector<PacEntry> out;
    if (b.size() < 16 || (std::memcmp(b.data(), "EPAC", 4) && std::memcmp(b.data(), "EPK8", 4))) return out;
    const bool k8 = !std::memcmp(b.data(), "EPK8", 4);
    const size_t nl = k8 ? 8 : 4;
    const size_t dir = le32(b.data() + 4);
    const size_t data_at = std::max<size_t>(0x4000, (0x800 + dir + 0x7FFu) & ~size_t(0x7FFu));
    size_t p = 0x800;
    const size_t end = std::min(b.size(), 0x800 + dir);
    while (p + 12 <= end) {
        std::string tag(reinterpret_cast<const char*>(b.data() + p), 4);
        while (!tag.empty() && (tag.back() == ' ' || tag.back() == '\0')) tag.pop_back();
        const uint16_t words = le16(b.data() + p + 4);
        p += 12;
        const size_t cnt = size_t(words) * 4 / (nl + 8);
        for (size_t k = 0; k < cnt; k++) {
            if (p + nl + 8 > b.size()) return out;
            std::string name(reinterpret_cast<const char*>(b.data() + p), nl);
            while (!name.empty() && (name.back() == ' ' || name.back() == '\0')) name.pop_back();
            const uint32_t off = le32(b.data() + p + nl), sz = le32(b.data() + p + nl + 4);
            p += nl + 8;
            out.push_back({ tag, name, data_at + size_t(off) * 0x800, size_t(sz) * 0x100 });
        }
    }
    return out;
}

// Splits a PACH container into its numbered parts.
std::vector<std::pair<uint32_t, Bytes>> read_pach(const Bytes& b) {
    std::vector<std::pair<uint32_t, Bytes>> out;
    if (b.size() < 8 || std::memcmp(b.data(), "PACH", 4)) return out;
    const uint32_t n = le32(b.data() + 4);
    const size_t base = 8 + size_t(12) * n;
    for (uint32_t i = 0; i < n && 8 + 12 * size_t(i) + 12 <= b.size(); i++) {
        const uint8_t* e = b.data() + 8 + 12 * size_t(i);
        out.push_back({ le32(e), slice(b, base + le32(e + 4), le32(e + 8)) });
    }
    return out;
}

// Unpacks the data if it is a "BPE " compressed block; otherwise returns it
// unchanged.
Bytes maybe_bpe(const Bytes& b) {
    if (b.size() >= 16 && !std::memcmp(b.data(), "BPE ", 4)) {
        Bytes u;
        if (wwe13_arena::bpe_unpack(b.data(), b.size(), u)) return u;
    }
    return b;
}

// ---- TPL decoder (CMPR, RGBA8, RGB5A3, RGB565, IA8, C8) ----
inline int w5(uint32_t v) { return int((v << 3) | (v >> 2)); }
// A 6-bit colour value widened to 8 bits.
inline int w6(uint32_t v) { return int((v << 2) | (v >> 4)); }
// A 3-bit colour value widened to 8 bits.
inline int w3(uint32_t v) { return int((v << 5) | (v << 2) | (v >> 1)); }
// Splits an RGB565 colour into 8-bit channels.
inline void rgb565_to_rgb(uint32_t c, int& r, int& g, int& b) { r = w5((c >> 11) & 31); g = w6((c >> 5) & 63); b = w5(c & 31); }

struct DecodedPic { uint32_t w = 0, h = 0; Bytes rgba; };

// Decodes the first image of a TPL texture file into RGBA. Returns false for
// anything that isn't a TPL, is cut short, or has an implausible size.
bool decode_tpl(const Bytes& t, DecodedPic& out) {
    out = DecodedPic{};
    if (t.size() < 20 || be32(t, 0) != 0x0020AF30u) return false;
    const uint32_t tab_off = be32(t, 8);
    if (tab_off + 8 > t.size()) return false;
    const uint32_t img_off = be32(t, tab_off), pal_off = be32(t, tab_off + 4);
    if (img_off + 12 > t.size()) return false;
    const uint32_t h = be16(t, img_off), w = be16(t, img_off + 2);
    const uint32_t fmt = be32(t, img_off + 4), data_off = be32(t, img_off + 8);
    if (w == 0 || h == 0 || w > 1024 || h > 1024) return false;

    out.w = w; out.h = h;
    out.rgba.assign(size_t(w) * h * 4, 0);
    auto put = [&](uint32_t x, uint32_t y, int r, int g, int b, int a) {
        if (x < w && y < h) {
            uint8_t* q = &out.rgba[(size_t(y) * w + x) * 4];
            q[0] = uint8_t(r); q[1] = uint8_t(g); q[2] = uint8_t(b); q[3] = uint8_t(a);
        }
    };
    auto byte = [&](size_t i) -> int { return i < t.size() ? t[i] : 0; };
    auto rd16 = [&](size_t i) -> uint32_t { return uint32_t(byte(i)) << 8 | uint32_t(byte(i + 1)); };

    size_t p = data_off;
    if (fmt == 14u) { // CMPR (DXT1 8x8 superblocks of 2x2 4x4 subblocks)
        for (uint32_t by = 0; by < h; by += 8)
            for (uint32_t bx = 0; bx < w; bx += 8)
                for (uint32_t sy = 0; sy < 2; sy++)
                    for (uint32_t sx = 0; sx < 2; sx++) {
                        const uint32_t c0 = rd16(p), c1 = rd16(p + 2);
                        int r0, g0, b0, r1, g1, b1;
                        rgb565_to_rgb(c0, r0, g0, b0);
                        rgb565_to_rgb(c1, r1, g1, b1);
                        int pal[4][4];
                        pal[0][0] = r0; pal[0][1] = g0; pal[0][2] = b0; pal[0][3] = 255;
                        pal[1][0] = r1; pal[1][1] = g1; pal[1][2] = b1; pal[1][3] = 255;
                        if (c0 > c1) {
                            pal[2][0] = (2 * r0 + r1) / 3; pal[2][1] = (2 * g0 + g1) / 3; pal[2][2] = (2 * b0 + b1) / 3; pal[2][3] = 255;
                            pal[3][0] = (r0 + 2 * r1) / 3; pal[3][1] = (g0 + 2 * g1) / 3; pal[3][2] = (b0 + 2 * b1) / 3; pal[3][3] = 255;
                        } else {
                            pal[2][0] = (r0 + r1) / 2; pal[2][1] = (g0 + g1) / 2; pal[2][2] = (b0 + b1) / 2; pal[2][3] = 255;
                            pal[3][0] = 0; pal[3][1] = 0; pal[3][2] = 0; pal[3][3] = 0;
                        }
                        for (uint32_t y = 0; y < 4; y++) {
                            const int row = byte(p + 4 + y);
                            for (uint32_t x = 0; x < 4; x++) {
                                const int k = (row >> (6 - 2 * x)) & 3;
                                put(bx + sx * 4 + x, by + sy * 4 + y, pal[k][0], pal[k][1], pal[k][2], pal[k][3]);
                            }
                        }
                        p += 8;
                    }
        return true;
    }
    if (fmt == 9u && pal_off != 0u && pal_off + 12 <= t.size()) { // C8 paletted
        const uint32_t ecnt = be16(t, pal_off);
        const uint32_t pfmt = be32(t, pal_off + 4);
        const uint32_t pdata_off = be32(t, pal_off + 8);
        std::vector<std::array<uint8_t, 4>> pal(ecnt);
        for (uint32_t k = 0; k < ecnt; k++) {
            const uint32_t v = rd16(pdata_off + size_t(k) * 2);
            if (pfmt == 0u) { // IA8
                const uint8_t a = uint8_t(v >> 8), iv = uint8_t(v & 0xFFu);
                pal[k] = { iv, iv, iv, a };
            } else if (pfmt == 1u) { // RGB565
                int r, g, b; rgb565_to_rgb(v, r, g, b);
                pal[k] = { uint8_t(r), uint8_t(g), uint8_t(b), 255 };
            } else { // RGB5A3
                if (v & 0x8000u)
                    pal[k] = { uint8_t(w5((v >> 10) & 31)), uint8_t(w5((v >> 5) & 31)), uint8_t(w5(v & 31)), 255 };
                else
                    pal[k] = { uint8_t(((v >> 8) & 15) * 17), uint8_t(((v >> 4) & 15) * 17), uint8_t((v & 15) * 17), uint8_t(w3((v >> 12) & 7)) };
            }
        }
        for (uint32_t by = 0; by < h; by += 4)
            for (uint32_t bx = 0; bx < w; bx += 8)
                for (uint32_t j = 0; j < 32; j++) {
                    const uint32_t idx = uint32_t(byte(p++));
                    const uint32_t x = bx + (j & 7u), y = by + (j >> 3u);
                    if (x < w && y < h && idx < pal.size())
                        put(x, y, pal[idx][0], pal[idx][1], pal[idx][2], pal[idx][3]);
                }
        return true;
    }
    if (fmt == 5u) { // RGB5A3
        for (uint32_t by = 0; by < h; by += 4)
            for (uint32_t bx = 0; bx < w; bx += 4)
                for (uint32_t y = 0; y < 4; y++)
                    for (uint32_t x = 0; x < 4; x++) {
                        const uint32_t v = rd16(p); p += 2;
                        if (v & 0x8000u) put(bx + x, by + y, w5((v >> 10) & 31), w5((v >> 5) & 31), w5(v & 31), 255);
                        else put(bx + x, by + y, ((v >> 8) & 15) * 17, ((v >> 4) & 15) * 17, (v & 15) * 17, w3((v >> 12) & 7));
                    }
        return true;
    }
    if (fmt == 4u) { // RGB565
        for (uint32_t by = 0; by < h; by += 4)
            for (uint32_t bx = 0; bx < w; bx += 4)
                for (uint32_t y = 0; y < 4; y++)
                    for (uint32_t x = 0; x < 4; x++) {
                        int r, g, b; rgb565_to_rgb(rd16(p), r, g, b); p += 2;
                        put(bx + x, by + y, r, g, b, 255);
                    }
        return true;
    }
    if (fmt == 6u) { // RGBA8
        for (uint32_t by = 0; by < h; by += 4)
            for (uint32_t bx = 0; bx < w; bx += 4) {
                for (uint32_t y = 0; y < 4; y++)
                    for (uint32_t x = 0; x < 4; x++) {
                        const size_t k = (y * 4 + x) * 2;
                        put(bx + x, by + y, byte(p + k + 1), byte(p + 32 + k), byte(p + 32 + k + 1), byte(p + k));
                    }
                p += 64;
            }
        return true;
    }
    return false;
}

// Decodes every picture of a texture list, by name.
std::map<std::string, DecodedPic> decode_texlist(const Bytes& raw) {
    std::map<std::string, DecodedPic> pics;
    if (raw.size() < 16) return pics;
    const uint32_t cnt = le32(raw.data());
    if (cnt == 0 || cnt > 256 || 16 + size_t(cnt) * 32 > raw.size()) return pics;
    for (uint32_t i = 0; i < cnt; i++) {
        const uint8_t* rec = raw.data() + 16 + size_t(i) * 32;
        std::string nm(reinterpret_cast<const char*>(rec), 16);
        const size_t nul = nm.find('\0');
        if (nul != std::string::npos) nm.resize(nul);
        const uint32_t tsz = le32(rec + 20), toff = le32(rec + 24);
        DecodedPic pic;
        if (decode_tpl(slice(raw, toff, tsz), pic)) pics[nm] = std::move(pic);
    }
    return pics;
}

// ---- Skinned YOBJ (0x0203 & 0x0207) ----
struct RawBone { std::string name; float t[3], r[3]; int32_t parent; };
struct RawVert { float p[3], n[3]; uint16_t b[3]; float w[3]; bool used = false; };
struct RawTri { int mat; uint16_t vi[3], uvi[3]; };
struct RawYobj {
    std::vector<RawBone> bones;
    std::vector<uint16_t> mat_flags;
    std::vector<std::string> mat_texname;
    std::vector<RawVert> verts;
    std::vector<std::array<float, 2>> uvs;
    std::vector<RawTri> tris;
};

// Reads a skinned YOBJ model: bones, vertices with their bone weights,
// normals, texture coordinates and triangles. why says what was wrong when it
// fails.
bool read_skinned_yobj(const Bytes& d, RawYobj& out, std::string& why) {
    out = RawYobj{};
    try {
        size_t y = std::string::npos;
        for (size_t i = 0; i + 4 <= d.size(); i++) if (!std::memcmp(d.data() + i, "YOBJ", 4)) { y = i; break; }
        if (y == std::string::npos) { why = "no YOBJ"; return false; }
        const size_t B = y + 8;
        const uint32_t h0 = be32(d, B), nmesh = h0 & 0xFFFFu, mesh_at = be32(d, B + 4);
        const uint32_t nbone = be32(d, B + 8), bone_at = be32(d, B + 12);
        const uint32_t nmat = be32(d, B + 16), mat_at = be32(d, B + 20);
        const uint32_t ntex = be32(d, B + 24), tex_at = be32(d, B + 28);
        std::vector<std::string> texnames;
        for (uint32_t i = 0; i < ntex; i++) {
            const size_t tp = B + tex_at + 16 * size_t(i);
            std::string tn(reinterpret_cast<const char*>(d.data() + tp), 16);
            const size_t nul = tn.find('\0');
            if (nul != std::string::npos) tn.resize(nul);
            texnames.push_back(std::move(tn));
        }
        for (uint32_t i = 0; i < nbone; i++) {
            const size_t b = B + bone_at + 80 * size_t(i);
            RawBone bn{};
            std::string nm(reinterpret_cast<const char*>(d.data() + b), 16);
            const size_t nul = nm.find('\0');
            if (nul != std::string::npos) nm.resize(nul);
            bn.name = nm;
            for (int k = 0; k < 3; k++) { bn.t[k] = bef(d, b + 16 + 4 * k); bn.r[k] = bef(d, b + 32 + 4 * k); }
            bn.parent = int32_t(be32(d, b + 48));
            out.bones.push_back(std::move(bn));
        }
        for (uint32_t k = 0; k < nmat; k++) {
            const size_t mp = B + mat_at + 20 * size_t(k);
            out.mat_flags.push_back(be16(d, mp + 12));
            const uint32_t stage = be32(d, mp + 16);
            const uint32_t ntev = stage ? be16(d, B + stage) : 0;
            const uint32_t tev = stage ? be32(d, B + stage + 0x18) : 0;
            std::string found_tex;
            for (uint32_t si = 0; tev && si < std::min<uint32_t>(ntev, 8u); si++) {
                const uint32_t tex = be16(d, B + tev + 0x14u * si + 0x12u);
                if (tex < texnames.size()) { found_tex = texnames[tex]; break; }
            }
            out.mat_texname.push_back(std::move(found_tex));
        }
        for (uint32_t mi = 0; mi < nmesh; mi++) {
            const size_t h = B + mesh_at + 0x40 * size_t(mi);
            const uint32_t nv = be16(d, h), kind = be16(d, h + 4);
            if (!(kind & 0x200u)) continue;
            const uint32_t nrec = be8(d, h + 6), ngrp = be8(d, h + 7), uvfrac = be8(d, h + 8);
            const uint32_t v_at = be32(d, h + 12), rec_at = be32(d, h + 20), grp_at = be32(d, h + 24);
            const uint32_t uv_at = be32(d, h + 36);
            const uint32_t nuv = (kind & 4u) ? be16(d, h + 42) : be32(d, h + 40);
            const uint32_t pfrac = be8(d, h + 44);
            const uint32_t v_base = uint32_t(out.verts.size());
            const uint32_t uv_base = uint32_t(out.uvs.size());
            out.verts.resize(v_base + nv);
            const float inv_p = 1.0f / float(1u << pfrac);
            for (uint32_t k = 0; k < nv; k++) {
                const size_t e = B + v_at + 12 * size_t(k);
                RawVert& v = out.verts[v_base + k];
                v.p[0] = bes16(d, e + 0) * inv_p;
                v.p[1] = bes16(d, e + 2) * inv_p;
                v.p[2] = bes16(d, e + 4) * inv_p;
                // Skinned YOBJ normals are stored (nz, nx, ny) in 4.12 signed fixed point (verified in yobj.py:125)
                const float nz = bes16(d, e + 6) / 4096.0f;
                const float nx = bes16(d, e + 8) / 4096.0f;
                const float ny = bes16(d, e + 10) / 4096.0f;
                v.n[0] = nx; v.n[1] = ny; v.n[2] = nz;
            }
            uint32_t at = 0;
            for (uint32_t r = 0; r < nrec; r++) {
                const size_t e = B + rec_at + 0x14 * size_t(r);
                const uint16_t b3[3] = { be16(d, e), be16(d, e + 2), be16(d, e + 4) };
                const uint32_t nb = be16(d, e + 6), cnt = be32(d, e + 8), w_at = be32(d, e + 12), pad = be8(d, e + 19);
                if (nb < 1 || nb > 3 || at + cnt + pad > nv) { why = "skinned record out of bounds"; return false; }
                for (uint32_t k = 0; k < cnt; k++) {
                    RawVert& v = out.verts[v_base + at + k];
                    v.used = true;
                    v.b[0] = b3[0]; v.b[1] = (nb >= 2) ? b3[1] : b3[0]; v.b[2] = (nb >= 3) ? b3[2] : b3[0];
                    if (nb == 1) { v.w[0] = 1.0f; v.w[1] = 0.0f; v.w[2] = 0.0f; }
                    else if (nb == 2) {
                        const float t1 = std::clamp(be16(d, B + w_at + 4 * size_t(k)) / 4096.0f, 0.0f, 1.0f);
                        v.w[0] = 1.0f - t1; v.w[1] = t1; v.w[2] = 0.0f;
                    } else {
                        // 3-bone YOBJ 0x0207 weights are sequential lerp factors: lerp(lerp(b0, b1, t1), b2, t2)
                        const float t1 = std::clamp(be16(d, B + w_at + 4 * size_t(k)) / 4096.0f, 0.0f, 1.0f);
                        const float t2 = std::clamp(be16(d, B + w_at + 4 * size_t(k) + 2) / 4096.0f, 0.0f, 1.0f);
                        v.w[0] = (1.0f - t1) * (1.0f - t2);
                        v.w[1] = t1 * (1.0f - t2);
                        v.w[2] = t2;
                    }
                }
                at += cnt + pad;
            }
            const float inv_uv = 1.0f / float(1u << uvfrac);
            for (uint32_t k = 0; k < nuv; k++) {
                out.uvs.push_back({ be16(d, B + uv_at + 4 * size_t(k)) * inv_uv,
                                    be16(d, B + uv_at + 4 * size_t(k) + 2) * inv_uv });
            }
            const size_t step = 2 + ((kind & 4u) ? 2 : 0) + ((kind & 2u) ? 2 : 0);
            for (uint32_t g = 0; g < ngrp; g++) {
                const uint32_t a = be16(d, B + grp_at + 8 * size_t(g));
                const uint32_t nstrips = be16(d, B + grp_at + 8 * size_t(g) + 2);
                const int mat = int(a >> 8);
                size_t p = B + be32(d, B + grp_at + 8 * size_t(g) + 4);
                for (uint32_t s = 0; s < nstrips; s++) {
                    const uint32_t n = be32(d, p);
                    p += 4;
                    std::vector<std::pair<uint16_t, uint16_t>> strip;
                    strip.reserve(n);
                    for (uint32_t k = 0; k < n; k++) {
                        const uint16_t pt = be16(d, p);
                        const uint16_t uv = (kind & 2u) ? be16(d, p + ((kind & 4u) ? 4 : 2)) : 0;
                        strip.push_back({ pt, uv });
                        p += step;
                    }
                    for (uint32_t k = 0; k + 2 < n; k++) {
                        const auto a0 = (k & 1u) ? strip[k + 1] : strip[k];
                        const auto a1 = (k & 1u) ? strip[k] : strip[k + 1];
                        const auto a2 = strip[k + 2];
                        if (a0.first == a1.first || a1.first == a2.first || a0.first == a2.first) continue;
                        if (a0.first >= at || a1.first >= at || a2.first >= at) continue;
                        if (a0.second >= nuv || a1.second >= nuv || a2.second >= nuv) continue;
                        out.tris.push_back({ mat,
                            { uint16_t(v_base + a0.first), uint16_t(v_base + a1.first), uint16_t(v_base + a2.first) },
                            { uint16_t(uv_base + a0.second), uint16_t(uv_base + a1.second), uint16_t(uv_base + a2.second) } });
                    }
                }
            }
        }
    } catch (const Short&) { why = "truncated YOBJ"; return false; }
    return !out.verts.empty() && !out.tris.empty();
}

// ---- Quaternion & 3x3 / 4x4 Math ----
using Q4 = std::array<float, 4>;  // (x, y, z, w)
using V3 = std::array<float, 3>;
using M3 = std::array<float, 9>;  // row-major 3x3 (row-vector convention: v' = v * M3)

// The identity quaternion.
inline Q4 q_id() { return { 0.0f, 0.0f, 0.0f, 1.0f }; }
// A quaternion scaled to unit length; a near-zero one becomes the identity.
inline Q4 q_norm(Q4 q) {
    const float l = std::sqrt(q[0]*q[0] + q[1]*q[1] + q[2]*q[2] + q[3]*q[3]);
    if (l < 1e-8f) return q_id();
    const float inv = 1.0f / l;
    return { q[0]*inv, q[1]*inv, q[2]*inv, q[3]*inv };
}
// The conjugate of a quaternion (the inverse rotation, for a unit one).
inline Q4 q_conj(Q4 q) { return { -q[0], -q[1], -q[2], q[3] }; }
// The product of two quaternions.
inline Q4 q_mul(Q4 a, Q4 b) {
    return {
        a[3]*b[0] + a[0]*b[3] + a[1]*b[2] - a[2]*b[1],
        a[3]*b[1] - a[0]*b[2] + a[1]*b[3] + a[2]*b[0],
        a[3]*b[2] + a[0]*b[1] - a[1]*b[0] + a[2]*b[3],
        a[3]*b[3] - a[0]*b[0] - a[1]*b[1] - a[2]*b[2]
    };
}
// The quaternion for a turn of "rad" radians about an axis.
inline Q4 q_axis(float ax, float ay, float az, float rad) {
    const float h = rad * 0.5f, s = std::sin(h), c = std::cos(h);
    return { ax * s, ay * s, az * s, c };
}
// Spherical interpolation between two quaternions along the shorter way;
// nearly equal ones are blended linearly.
inline Q4 q_slerp(Q4 a, Q4 b, float t) {
    float dot = a[0]*b[0] + a[1]*b[1] + a[2]*b[2] + a[3]*b[3];
    if (dot < 0.0f) { dot = -dot; b = { -b[0], -b[1], -b[2], -b[3] }; }
    if (dot > 0.9995f) {
        return q_norm({ a[0] + t*(b[0]-a[0]), a[1] + t*(b[1]-a[1]), a[2] + t*(b[2]-a[2]), a[3] + t*(b[3]-a[3]) });
    }
    const float th = std::acos(std::clamp(dot, -1.0f, 1.0f));
    const float st = std::sin(th);
    const float wa = std::sin((1.0f - t) * th) / st, wb = std::sin(t * th) / st;
    return q_norm({ wa*a[0] + wb*b[0], wa*a[1] + wb*b[1], wa*a[2] + wb*b[2], wa*a[3] + wb*b[3] });
}
// Convert row-vector 3x3 rotation matrix (rows are transformed X, Y, Z basis vectors) to quaternion.
// For row-vector v' = v * R, standard column-vector matrix is R^T, so we transpose when extracting q.
inline Q4 mat4_row_to_q(const float m[16]) {
    // Extract orthonormalized rows r0, r1, r2
    V3 r0 = { m[0], m[1], m[2] }, r1 = { m[4], m[5], m[6] }, r2 = { m[8], m[9], m[10] };
    auto norm3 = [](V3& v) {
        float l = std::sqrt(v[0]*v[0] + v[1]*v[1] + v[2]*v[2]);
        if (l > 1e-7f) { v[0] /= l; v[1] /= l; v[2] /= l; }
    };
    norm3(r0); norm3(r1); norm3(r2);
    // Column-vector rotation matrix C = R^T: C[i][j] = r_j[i]
    const float m00 = r0[0], m01 = r1[0], m02 = r2[0];
    const float m10 = r0[1], m11 = r1[1], m12 = r2[1];
    const float m20 = r0[2], m21 = r1[2], m22 = r2[2];
    const float tr = m00 + m11 + m22;
    Q4 q;
    if (tr > 0.0f) {
        float s = std::sqrt(tr + 1.0f) * 2.0f;
        q = { (m21 - m12) / s, (m02 - m20) / s, (m10 - m01) / s, 0.25f * s };
    } else if (m00 > m11 && m00 > m22) {
        float s = std::sqrt(1.0f + m00 - m11 - m22) * 2.0f;
        q = { 0.25f * s, (m01 + m10) / s, (m02 + m20) / s, (m21 - m12) / s };
    } else if (m11 > m22) {
        float s = std::sqrt(1.0f + m11 - m00 - m22) * 2.0f;
        q = { (m01 + m10) / s, 0.25f * s, (m12 + m21) / s, (m02 - m20) / s };
    } else {
        float s = std::sqrt(1.0f + m22 - m00 - m11) * 2.0f;
        q = { (m02 + m20) / s, (m12 + m21) / s, 0.25f * s, (m10 - m01) / s };
    }
    return q_norm(q);
}
// Rotates a vector by a unit quaternion.
inline V3 q_rot(Q4 q, V3 v) {
    // Rotate column vector v by quaternion q: v' = q * (v,0) * conj(q)
    const float tx = 2.0f * (q[1]*v[2] - q[2]*v[1]);
    const float ty = 2.0f * (q[2]*v[0] - q[0]*v[2]);
    const float tz = 2.0f * (q[0]*v[1] - q[1]*v[0]);
    return {
        v[0] + q[3]*tx + (q[1]*tz - q[2]*ty),
        v[1] + q[3]*ty + (q[2]*tx - q[0]*tz),
        v[2] + q[3]*tz + (q[0]*ty - q[1]*tx)
    };
}
// The 3x3 rotation matrix of a quaternion, in row-vector form.
inline M3 q_to_row_m3(Q4 q) {
    // Row-vector rotation matrix R such that v * R == q_rot(q, v)
    V3 rx = q_rot(q, { 1, 0, 0 });
    V3 ry = q_rot(q, { 0, 1, 0 });
    V3 rz = q_rot(q, { 0, 0, 1 });
    return { rx[0], rx[1], rx[2], ry[0], ry[1], ry[2], rz[0], rz[1], rz[2] };
}
// A row vector times a 3x3 matrix.
inline V3 v_mul_m3(V3 v, const M3& m) {
    return {
        v[0]*m[0] + v[1]*m[3] + v[2]*m[6],
        v[0]*m[1] + v[1]*m[4] + v[2]*m[7],
        v[0]*m[2] + v[1]*m[5] + v[2]*m[8]
    };
}

// Compute WWE '13 bind world positions (exact Euler XYZ local rotation + translation chain, as in wwe13_motion.cpp)
void compute_w13_bind_world(const std::vector<Bone>& bones, std::vector<V3>& out_pos) {
    const size_t nb = bones.size();
    out_pos.assign(nb, { 0, 0, 0 });
    std::vector<Q4> wq(nb, q_id());
    for (size_t i = 0; i < nb; i++) {
        const Bone& b = bones[i];
        // WWE '13 bone local rotation: Euler X then Y then Z (row-vector R = Rx * Ry * Rz -> column q = qz * qy * qx)
        const Q4 qx = q_axis(1, 0, 0, b.r[0]);
        const Q4 qy = q_axis(0, 1, 0, b.r[1]);
        const Q4 qz = q_axis(0, 0, 1, b.r[2]);
        const Q4 ql = q_mul(qz, q_mul(qy, qx));
        if (b.parent >= 0 && size_t(b.parent) < i) {
            const V3 rt = q_rot(wq[size_t(b.parent)], { b.t[0], b.t[1], b.t[2] });
            out_pos[i] = { out_pos[size_t(b.parent)][0] + rt[0],
                           out_pos[size_t(b.parent)][1] + rt[1],
                           out_pos[size_t(b.parent)][2] + rt[2] };
            wq[i] = q_norm(q_mul(wq[size_t(b.parent)], ql));
        } else {
            out_pos[i] = { b.t[0], b.t[1], b.t[2] };
            wq[i] = q_norm(ql);
        }
    }
}

// Map WWE '13 bone names to No Mercy's 19 animated bones & compute T-pose -> NM rest-pose transforms
void build_skeleton_mapping(Model& m) {
    const size_t nb = m.bones.size();
    std::vector<V3> w13_pos;
    compute_w13_bind_world(m.bones, w13_pos);

    // 1. Convert bind world positions into No Mercy model space: Rx(180) * scale -> (+x, -y, -z) * scale
    for (size_t i = 0; i < nb; i++) {
        m.bones[i].bind_pos[0] =  w13_pos[i][0] * m.scale;
        m.bones[i].bind_pos[1] = -w13_pos[i][1] * m.scale;
        m.bones[i].bind_pos[2] = -w13_pos[i][2] * m.scale;
    }

    // 2. Map each bone by name (fallback to parent's mapping so face/prop/accessory bones follow their parent!)
    auto starts = [](const std::string& s, const char* p) { return s.rfind(p, 0) == 0; };
    for (size_t i = 0; i < nb; i++) {
        Bone& b = m.bones[i];
        const std::string& n = b.name;
        b.helper_kind = 0; b.helper_side = 0; b.finger_idx = 0;
        if (n == "Bip" || n == "Bip Pelvis")          { b.nm_bone = 1; }
        else if (n == "Bip Spine")                     { b.nm_bone = 2; }
        else if (n == "Bip Spine1")                    { b.nm_bone = 3; }
        else if (n == "Bip Neck")                      { b.nm_bone = 4; }
        else if (n == "Neck_x")                        { b.nm_bone = 4; b.helper_kind = 3; }
        else if (n == "Bip Head")                      { b.nm_bone = 5; }
        // Legs: +X = anatomical Left (NM 7, 6, 8), -X = anatomical Right (NM 14, 13, 15)
        else if (n == "Bip L Thigh")                   { b.nm_bone = 7;  b.helper_side = 1; }
        else if (n == "L_Thigh_x")                     { b.nm_bone = 7;  b.helper_kind = 2; b.helper_side = 1; }
        else if (n == "Bip L Calf")                    { b.nm_bone = 6;  b.helper_side = 1; }
        else if (n == "Bip L Foot" || n == "Bip L Toe0") { b.nm_bone = 8; b.helper_side = 1; }
        else if (n == "Bip R Thigh")                   { b.nm_bone = 14; b.helper_side = -1; }
        else if (n == "R_Thigh_x")                     { b.nm_bone = 14; b.helper_kind = 2; b.helper_side = -1; }
        else if (n == "Bip R Calf")                    { b.nm_bone = 13; b.helper_side = -1; }
        else if (n == "Bip R Foot" || n == "Bip R Toe0") { b.nm_bone = 15; b.helper_side = -1; }
        // Arms: +X = anatomical Left (NM 12, 11, 9, 10), -X = anatomical Right (NM 19, 16, 17, 18)
        else if (n == "Bip L Clavicle")                { b.nm_bone = 3;  b.helper_kind = 1; b.helper_side = 1; }
        else if (n == "Bip L UpperArm")                { b.nm_bone = 12; b.helper_side = 1; }
        else if (n == "L_UpperArm_x")                  { b.nm_bone = 12; b.helper_kind = 4; b.helper_side = 1; }
        else if (n == "Bip L Forearm" || n == "l_Elbow_j") { b.nm_bone = 11; b.helper_side = 1; }
        else if (n == "L_Wrist_x")                     { b.nm_bone = 11; b.helper_kind = 5; b.helper_side = 1; }
        else if (n == "L_Wrist_x2")                    { b.nm_bone = 11; b.helper_kind = 6; b.helper_side = 1; }
        else if (n == "Bip L Hand")                    { b.nm_bone = 9;  b.helper_side = 1; }
        else if (starts(n, "Bip L Finger")) {
            b.nm_bone = 10; b.helper_kind = 7; b.helper_side = 1;
            const int fi = (n.size() > 12 && n[12] >= '0' && n[12] <= '4') ? (n[12] - '0') : 1;
            const int sg = (n.size() > 13 && n[13] >= '1' && n[13] <= '2') ? (n[13] - '0') : 0;
            b.finger_idx = fi * 4 + sg;
        }
        else if (n == "Bip R Clavicle")                { b.nm_bone = 3;  b.helper_kind = 1; b.helper_side = -1; }
        else if (n == "Bip R UpperArm")                { b.nm_bone = 19; b.helper_side = -1; }
        else if (n == "R_UpperArm_x")                  { b.nm_bone = 19; b.helper_kind = 4; b.helper_side = -1; }
        else if (n == "Bip R Forearm" || n == "r_Elbow_j") { b.nm_bone = 16; b.helper_side = -1; }
        else if (n == "R_Wrist_x")                     { b.nm_bone = 16; b.helper_kind = 5; b.helper_side = -1; }
        else if (n == "R_Wrist_x2")                    { b.nm_bone = 16; b.helper_kind = 6; b.helper_side = -1; }
        else if (n == "Bip R Hand")                    { b.nm_bone = 17; b.helper_side = -1; }
        else if (starts(n, "Bip R Finger")) {
            b.nm_bone = 18; b.helper_kind = 7; b.helper_side = -1;
            const int fi = (n.size() > 12 && n[12] >= '0' && n[12] <= '4') ? (n[12] - '0') : 1;
            const int sg = (n.size() > 13 && n[13] >= '1' && n[13] <= '2') ? (n[13] - '0') : 0;
            b.finger_idx = fi * 4 + sg;
        }
        else if (b.parent >= 0 && size_t(b.parent) < i) {
            b.nm_bone = m.bones[size_t(b.parent)].nm_bone;
            b.helper_side = m.bones[size_t(b.parent)].helper_side;
        } else {
            b.nm_bone = 1;
        }
    }

    // 3. Compute exact bind-to-rest rotation quaternions (in NM space: +X Left, +Y Up, +Z Forward)
    //    Bind pose: arms splayed outward (~15 deg below horizontal, +20 deg elbow forward) and legs splayed ~15 deg outward.
    //    No Mercy rest pose: arms straight down (-Y), legs straight down (-Y).
    auto find_bone = [&](const char* nm) -> int {
        for (size_t i = 0; i < nb; i++) if (m.bones[i].name == nm) return int(i);
        return -1;
    };
    auto vec_to_down_q = [](V3 from, V3 target) -> Q4 {
        auto n3 = [](V3 v) {
            float l = std::sqrt(v[0]*v[0] + v[1]*v[1] + v[2]*v[2]);
            return l > 1e-6f ? V3{ v[0]/l, v[1]/l, v[2]/l } : V3{ 0, -1, 0 };
        };
        V3 a = n3(from), b = n3(target);
        float dot = std::clamp(a[0]*b[0] + a[1]*b[1] + a[2]*b[2], -1.0f, 1.0f);
        if (dot > 0.9999f) return q_id();
        V3 cr = { a[1]*b[2] - a[2]*b[1], a[2]*b[0] - a[0]*b[2], a[0]*b[1] - a[1]*b[0] };
        float cl = std::sqrt(cr[0]*cr[0] + cr[1]*cr[1] + cr[2]*cr[2]);
        if (cl < 1e-6f) return q_id();
        return q_axis(cr[0]/cl, cr[1]/cl, cr[2]/cl, std::acos(dot));
    };
    auto seg_dir = [&](int a, int b) -> V3 {
        if (a < 0 || b < 0) return { 0, -1, 0 };
        return { m.bones[b].bind_pos[0] - m.bones[a].bind_pos[0],
                 m.bones[b].bind_pos[1] - m.bones[a].bind_pos[1],
                 m.bones[b].bind_pos[2] - m.bones[a].bind_pos[2] };
    };

    const int iLU = find_bone("Bip L UpperArm"), iLF = find_bone("Bip L Forearm"), iLH = find_bone("Bip L Hand");
    const int iRU = find_bone("Bip R UpperArm"), iRF = find_bone("Bip R Forearm"), iRH = find_bone("Bip R Hand");
    const int iLT = find_bone("Bip L Thigh"),    iLC = find_bone("Bip L Calf"),    iLA = find_bone("Bip L Foot");
    const int iRT = find_bone("Bip R Thigh"),    iRC = find_bone("Bip R Calf"),    iRA = find_bone("Bip R Foot");

    // Exact data-driven rotations bringing each limb segment from WWE '13 bind direction straight down to (0, -1, 0)!
    const Q4 q_lu = vec_to_down_q(seg_dir(iLU, iLF), { 0.0f, -1.0f, 0.0f });
    const Q4 q_lf = vec_to_down_q(seg_dir(iLF, iLH), { 0.0f, -1.0f, 0.0f });
    const Q4 q_ru = vec_to_down_q(seg_dir(iRU, iRF), { 0.0f, -1.0f, 0.0f });
    const Q4 q_rf = vec_to_down_q(seg_dir(iRF, iRH), { 0.0f, -1.0f, 0.0f });
    const Q4 q_lt = vec_to_down_q(seg_dir(iLT, iLC), { 0.0f, -1.0f, 0.0f });
    const Q4 q_lc = vec_to_down_q(seg_dir(iLC, iLA), { 0.0f, -1.0f, 0.0f });
    const Q4 q_rt = vec_to_down_q(seg_dir(iRT, iRC), { 0.0f, -1.0f, 0.0f });
    const Q4 q_rc = vec_to_down_q(seg_dir(iRC, iRA), { 0.0f, -1.0f, 0.0f });

    for (size_t i = 0; i < nb; i++) {
        Bone& b = m.bones[i];
        Q4 qr = q_id();
        if (b.helper_kind == 1)      qr = q_slerp(q_id(), b.helper_side > 0 ? q_lu : q_ru, 0.15f); // Clavicle gentle drop
        else if (b.nm_bone == 12)    qr = q_lu;
        else if (b.nm_bone == 11 || b.nm_bone == 9 || b.nm_bone == 10) qr = q_lf;
        else if (b.nm_bone == 19)    qr = q_ru;
        else if (b.nm_bone == 16 || b.nm_bone == 17 || b.nm_bone == 18) qr = q_rf;
        else if (b.nm_bone == 7)     qr = q_lt;
        else if (b.nm_bone == 6)     qr = q_lc;
        else if (b.nm_bone == 14)    qr = q_rt;
        else if (b.nm_bone == 13)    qr = q_rc;
        else                         qr = q_id();
        for (int k = 0; k < 4; k++) b.q_bind_to_rest[k] = qr[k];
    }

    // 4. Compute rest_pos and rest_off by walking the bone tree in rest pose:
    //    rest_pos[i] = rest_pos[parent] + q_rot(q_bind_to_rest[parent], bind_pos[i] - bind_pos[parent])
    for (size_t i = 0; i < nb; i++) {
        Bone& b = m.bones[i];
        if (b.parent >= 0 && size_t(b.parent) < i) {
            const Bone& p = m.bones[size_t(b.parent)];
            const V3 boff = { b.bind_pos[0] - p.bind_pos[0], b.bind_pos[1] - p.bind_pos[1], b.bind_pos[2] - p.bind_pos[2] };
            const Q4 pq = { p.q_bind_to_rest[0], p.q_bind_to_rest[1], p.q_bind_to_rest[2], p.q_bind_to_rest[3] };
            const V3 roff = q_rot(pq, boff);
            b.rest_off[0] = roff[0]; b.rest_off[1] = roff[1]; b.rest_off[2] = roff[2];
            b.rest_pos[0] = p.rest_pos[0] + roff[0];
            b.rest_pos[1] = p.rest_pos[1] + roff[1];
            b.rest_pos[2] = p.rest_pos[2] + roff[2];
        } else {
            b.rest_off[0] = b.bind_pos[0]; b.rest_off[1] = b.bind_pos[1]; b.rest_off[2] = b.bind_pos[2];
            b.rest_pos[0] = b.bind_pos[0]; b.rest_pos[1] = b.bind_pos[1]; b.rest_pos[2] = b.bind_pos[2];
        }
    }
    // Pelvis height above lowest rest foot (keeps feet resting cleanly on the mat/ramp!)
    float min_y = 1e9f;
    for (size_t i = 0; i < nb; i++) min_y = std::min(min_y, m.bones[i].rest_pos[1]);
    const int iPelvis = find_bone("Bip Pelvis");
    m.pelvis_rest_y = (iPelvis >= 0 ? m.bones[size_t(iPelvis)].rest_pos[1] : 91.7f) - std::min(0.0f, min_y);
}

// ---- .w13w serialization & deserialization ----
bool load_w13w(const std::filesystem::path& path, Model& out) {
    out = Model{};
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) return false;
    const std::streampos end_pos = in.tellg();
    if (end_pos < 0) return false;
    Bytes buf(static_cast<size_t>(end_pos));
    in.seekg(0, std::ios::beg);
    if (!buf.empty() && !in.read(reinterpret_cast<char*>(buf.data()), static_cast<std::streamsize>(buf.size()))) return false;
    try {
        Reader r{ buf.data(), buf.size(), 0 };
        if (r.u32() != W13W_MAGIC || r.u32() != W13W_VERSION) return false;
        out.scale = r.f32();
        out.body_w = r.u32(); out.body_h = r.u32();
        out.body_rgba = r.bytes(size_t(out.body_w) * out.body_h * 4);
        out.hair_w = r.u32(); out.hair_h = r.u32();
        out.hair_rgba = r.bytes(size_t(out.hair_w) * out.hair_h * 4);
        const uint32_t nb = r.u32();
        out.bones.resize(nb);
        for (uint32_t i = 0; i < nb; i++) {
            const uint8_t slen = r.u8();
            Bytes nb_s = r.bytes(slen);
            out.bones[i].name.assign(reinterpret_cast<const char*>(nb_s.data()), nb_s.size());
            out.bones[i].parent = r.i32();
            for (int k = 0; k < 3; k++) out.bones[i].t[k] = r.f32();
            for (int k = 0; k < 3; k++) out.bones[i].r[k] = r.f32();
        }
        const uint32_t nv = r.u32();
        out.verts.resize(nv);
        for (uint32_t i = 0; i < nv; i++) {
            Vert& v = out.verts[i];
            for (int k = 0; k < 3; k++) v.p[k] = r.f32();
            for (int k = 0; k < 3; k++) v.n[k] = r.f32();
            v.u = r.f32(); v.v = r.f32();
            for (int k = 0; k < 3; k++) v.b[k] = r.u16();
            for (int k = 0; k < 3; k++) v.w[k] = r.f32();
        }
        const uint32_t ni = r.u32();
        out.indices.resize(ni);
        for (uint32_t i = 0; i < ni; i++) out.indices[i] = r.u32();
        const uint32_t nd = r.u32();
        out.draws.resize(nd);
        for (uint32_t i = 0; i < nd; i++) {
            out.draws[i].tex_slot = r.u8();
            out.draws[i].cull = r.u8();
            out.draws[i].idx_start = r.u32();
            out.draws[i].idx_count = r.u32();
        }
        build_skeleton_mapping(out);
        out.ok = true;
        return true;
    } catch (...) {
        out = Model{};
        return false;
    }
}

struct RegisteredWrestler {
    std::filesystem::path folder;
    std::array<std::string, 4> costume_files;
    std::string entrance_file;
    std::unordered_map<std::string, std::unique_ptr<Model>> cache;
};

std::mutex g_reg_mu;
std::vector<RegisteredWrestler> g_registry;

}  // namespace

// Builds a wrestler's model file (.w13w) from a character pack: finds the
// attire's entry, reads its body model and textures, binds hair to the head
// bone, and writes the vertices and triangles grouped by texture and culling.
// why says which piece was missing.
bool build_from_pac(const std::vector<uint8_t>& ch_pac, const std::string& attire_entry,
                    float scale, std::vector<uint8_t>& out_w13w, std::string& why) {
    out_w13w.clear();
    const auto entries = read_epac(ch_pac);
    Bytes emd_data;
    for (const auto& e : entries) {
        if (e.name == attire_entry) { emd_data = slice(ch_pac, e.off, e.size); break; }
    }
    if (emd_data.empty()) { why = "attire " + attire_entry + " not found in character PAC"; return false; }

    Bytes body_raw, hair_raw, tex_raw;
    for (const auto& [pid, pdata] : read_pach(emd_data)) {
        if (pid == 2u) body_raw = maybe_bpe(pdata);
        else if (pid == 10000u) hair_raw = maybe_bpe(pdata);
        else if (pid == 9u) tex_raw = maybe_bpe(pdata);
    }
    if (body_raw.empty()) { why = "part #2 (body YOBJ) missing"; return false; }
    if (tex_raw.empty()) { why = "part #9 (TEXLIST) missing"; return false; }

    RawYobj body_y, hair_y;
    if (!read_skinned_yobj(body_raw, body_y, why)) { why = "body YOBJ: " + why; return false; }
    bool has_hair = false;
    if (!hair_raw.empty()) {
        std::string hw;
        has_hair = read_skinned_yobj(hair_raw, hair_y, hw);
    }
    const auto pics = decode_texlist(tex_raw);
    auto it_col = pics.find("color");
    if (it_col == pics.end()) { why = "'color' texture missing in TEXLIST"; return false; }
    const DecodedPic& col_pic = it_col->second;
    DecodedPic hair_pic;
    auto it_tr = pics.find("trans");
    if (it_tr != pics.end()) hair_pic = it_tr->second;
    else has_hair = false;

    // Find Bip Head bone index in body_y so hair vertices bind directly to Bip Head
    uint16_t head_bone = 0;
    for (size_t i = 0; i < body_y.bones.size(); i++) {
        if (body_y.bones[i].name == "Bip Head") { head_bone = uint16_t(i); break; }
    }

    // Build deduplicated (vertex, uv) streams split by (tex_slot, cull)
    std::vector<Vert> verts;
    std::vector<uint32_t> indices;
    std::vector<DrawGroup> draws;

    auto emit_yobj = [&](const RawYobj& yobj, uint8_t default_tex_slot, bool force_head) {
        // Bucket triangles by (tex_slot 0..1, cull_bucket 0=cull2 / 1=cull0)
        std::vector<uint32_t> grp_idx[2][2];
        std::unordered_map<uint64_t, uint32_t> dedup;
        auto add_corner = [&](uint16_t vi, uint16_t uvi, uint8_t tex_slot) -> uint32_t {
            const uint64_t key = (uint64_t(vi) << 16) | uint64_t(uvi) | (uint64_t(tex_slot) << 40);
            auto it = dedup.find(key);
            if (it != dedup.end()) return it->second;
            const RawVert& rv = yobj.verts[vi];
            const auto& uv = yobj.uvs[uvi];
            Vert v{};
            // Transform bind pose into No Mercy model space: Rx(180) * scale -> (+x, -y, -z) * scale (det = +1)
            v.p[0] =  rv.p[0] * scale;
            v.p[1] = -rv.p[1] * scale;
            v.p[2] = -rv.p[2] * scale;
            v.n[0] =  rv.n[0];
            v.n[1] = -rv.n[1];
            v.n[2] = -rv.n[2];
            const float nl = std::sqrt(v.n[0]*v.n[0] + v.n[1]*v.n[1] + v.n[2]*v.n[2]);
            if (nl > 1e-6f) { v.n[0] /= nl; v.n[1] /= nl; v.n[2] /= nl; }
            v.u = uv[0]; v.v = uv[1];
            if (force_head) {
                v.b[0] = v.b[1] = v.b[2] = head_bone;
                v.w[0] = 1.0f; v.w[1] = 0.0f; v.w[2] = 0.0f;
            } else {
                for (int k = 0; k < 3; k++) { v.b[k] = rv.b[k]; v.w[k] = rv.w[k]; }
            }
            const uint32_t id = uint32_t(verts.size());
            verts.push_back(v);
            dedup[key] = id;
            return id;
        };
        std::map<std::string, size_t> mat_counts;
        for (const RawTri& tr : yobj.tris) {
            std::string tn = (tr.mat >= 0 && size_t(tr.mat) < yobj.mat_texname.size()) ? yobj.mat_texname[size_t(tr.mat)] : std::string();
            for (char& ch : tn) ch = char(std::tolower(static_cast<unsigned char>(ch)));
            mat_counts[tn.empty() ? "(none)" : tn]++;
            uint8_t ts = default_tex_slot;
            if (default_tex_slot == 0) {
                // Skip non-body overlay materials (e.g. "blood" face-bleed overlay in ring attires!)
                if (!tn.empty() && tn.rfind("color", 0) != 0) {
                    if (tn.rfind("trans", 0) == 0 && has_hair) ts = 1;
                    else continue;
                }
            }
            const bool two_sided = (ts == 1) || (tr.mat >= 0 && size_t(tr.mat) < yobj.mat_flags.size() && (yobj.mat_flags[size_t(tr.mat)] & 1u) != 0);
            auto& dst = grp_idx[ts][two_sided ? 1 : 0];
            for (int c = 0; c < 3; c++) dst.push_back(add_corner(tr.vi[c], tr.uvi[c], ts));
        }
        for (const auto& [tn, cnt] : mat_counts) {
            fprintf(stderr, "[wwe13 wrestler] %s slot=%u tex='%s': %zu tris\n", attire_entry.c_str(), unsigned(default_tex_slot), tn.c_str(), cnt);
        }
        for (uint8_t ts = 0; ts < 2; ts++) {
            for (int g = 0; g < 2; g++) {
                if (grp_idx[ts][g].empty()) continue;
                DrawGroup dg{};
                dg.tex_slot = ts;
                dg.cull = (g == 0) ? 2 : 0;
                dg.idx_start = uint32_t(indices.size());
                dg.idx_count = uint32_t(grp_idx[ts][g].size());
                indices.insert(indices.end(), grp_idx[ts][g].begin(), grp_idx[ts][g].end());
                draws.push_back(dg);
            }
        }
    };

    emit_yobj(body_y, 0, false);
    if (has_hair) emit_yobj(hair_y, 1, true);

    // Serialize .w13w
    push_u32(out_w13w, W13W_MAGIC);
    push_u32(out_w13w, W13W_VERSION);
    push_f32(out_w13w, scale);
    push_u32(out_w13w, col_pic.w); push_u32(out_w13w, col_pic.h);
    out_w13w.insert(out_w13w.end(), col_pic.rgba.begin(), col_pic.rgba.end());
    push_u32(out_w13w, has_hair ? hair_pic.w : 0u); push_u32(out_w13w, has_hair ? hair_pic.h : 0u);
    if (has_hair) out_w13w.insert(out_w13w.end(), hair_pic.rgba.begin(), hair_pic.rgba.end());
    push_u32(out_w13w, uint32_t(body_y.bones.size()));
    for (const RawBone& b : body_y.bones) {
        const uint8_t sl = uint8_t(std::min<size_t>(b.name.size(), 63));
        push_u8(out_w13w, sl);
        out_w13w.insert(out_w13w.end(), b.name.begin(), b.name.begin() + sl);
        push_i32(out_w13w, b.parent);
        for (int k = 0; k < 3; k++) push_f32(out_w13w, b.t[k]);
        for (int k = 0; k < 3; k++) push_f32(out_w13w, b.r[k]);
    }
    push_u32(out_w13w, uint32_t(verts.size()));
    for (const Vert& v : verts) {
        for (int k = 0; k < 3; k++) push_f32(out_w13w, v.p[k]);
        for (int k = 0; k < 3; k++) push_f32(out_w13w, v.n[k]);
        push_f32(out_w13w, v.u); push_f32(out_w13w, v.v);
        for (int k = 0; k < 3; k++) push_u16(out_w13w, v.b[k]);
        for (int k = 0; k < 3; k++) push_f32(out_w13w, v.w[k]);
    }
    push_u32(out_w13w, uint32_t(indices.size()));
    for (uint32_t ix : indices) push_u32(out_w13w, ix);
    push_u32(out_w13w, uint32_t(draws.size()));
    for (const DrawGroup& dg : draws) {
        push_u8(out_w13w, dg.tex_slot);
        push_u8(out_w13w, dg.cull);
        push_u32(out_w13w, dg.idx_start);
        push_u32(out_w13w, dg.idx_count);
    }
    return true;
}

// Makes a wrestler's select-screen photo from his portrait in the menu pack,
// which may be a bare TPL, a container holding one, or a texture list.
bool make_photo_bin(const std::vector<uint8_t>& menu_hd_pac, const std::string& group,
                    const std::string& entry, std::vector<uint8_t>& out_photo, std::string& why) {
    out_photo.clear();
    const auto entries = read_epac(menu_hd_pac);
    Bytes raw;
    for (const auto& e : entries) {
        if ((group.empty() || e.tag == group) && e.name == entry) { raw = maybe_bpe(slice(menu_hd_pac, e.off, e.size)); break; }
    }
    if (raw.empty()) { why = "portrait " + group + "/" + entry + " not found"; return false; }
    // May be a bare TPL, a PACH containing a TPL, or a TEXLIST
    DecodedPic pic;
    auto try_find_tpl = [&](const Bytes& b) -> bool {
        if (decode_tpl(b, pic)) return true;
        for (const auto& [pid, pdata] : read_pach(b)) {
            Bytes u = maybe_bpe(pdata);
            if (decode_tpl(u, pic)) return true;
            auto tl = decode_texlist(u);
            if (!tl.empty()) { pic = tl.begin()->second; return true; }
        }
        auto tl = decode_texlist(b);
        if (!tl.empty()) { pic = tl.begin()->second; return true; }
        // Scan for TPL magic 00 20 AF 30
        for (size_t i = 0; i + 20 <= b.size(); i += 4)
            if (b[i] == 0x00 && b[i+1] == 0x20 && b[i+2] == 0xAF && b[i+3] == 0x30)
                if (decode_tpl(slice(b, i, b.size() - i), pic)) return true;
        return false;
    };
    if (!try_find_tpl(raw)) { why = "failed to decode portrait TPL"; return false; }

    // Crop square around opaque head & shoulders (upper body focus, matching No Mercy select photos)
    int x0 = int(pic.w), y0 = int(pic.h), x1 = 0, y1 = 0;
    for (uint32_t y = 0; y < pic.h; y++)
        for (uint32_t x = 0; x < pic.w; x++)
            if (pic.rgba[(size_t(y) * pic.w + x) * 4 + 3] >= 128) {
                x0 = std::min(x0, int(x)); y0 = std::min(y0, int(y));
                x1 = std::max(x1, int(x)); y1 = std::max(y1, int(y));
            }
    if (x0 >= x1 || y0 >= y1) { x0 = 0; y0 = 0; x1 = int(pic.w) - 1; y1 = int(pic.h) - 1; }
    const int bw = x1 - x0 + 1, bh = y1 - y0 + 1;
    const int sq = std::max(64, std::min(bw, bh));
    const int cx = (x0 + x1) / 2;
    const int sx0 = std::clamp(cx - sq / 2, 0, std::max(0, int(pic.w) - sq));
    const int sy0 = std::clamp(y0, 0, std::max(0, int(pic.h) - sq));
    Bytes crop(size_t(sq) * sq * 4, 0);
    for (int y = 0; y < sq; y++)
        for (int x = 0; x < sq; x++) {
            const int px = sx0 + x, py = sy0 + y;
            if (px >= 0 && px < int(pic.w) && py >= 0 && py < int(pic.h))
                std::memcpy(&crop[(size_t(y) * sq + x) * 4], &pic.rgba[(size_t(py) * pic.w + px) * 4], 4);
        }
    const Bytes px64 = rr::resample(crop, sq, sq, 64, 64);

    // Quantize opaque pixels to 15 RGB555 colors (index 0 = transparent)
    std::vector<rr::C3> opaque;
    std::vector<int> px_to_op(64 * 64, -1);
    for (int i = 0; i < 64 * 64; i++) {
        if (px64[size_t(i) * 4 + 3] >= 128) {
            px_to_op[size_t(i)] = int(opaque.size());
            opaque.push_back({ px64[size_t(i) * 4 + 0] >> 3, px64[size_t(i) * 4 + 1] >> 3, px64[size_t(i) * 4 + 2] >> 3 });
        }
    }
    std::vector<rr::C3> pal;
    std::vector<rr::i64> idx;
    if (!opaque.empty()) rr::quantise(opaque, 15, pal, idx);

    out_photo.assign(2080, 0);
    // Entry 0 = 0x0000 (transparent), entries 1..15 = RGBA5551 big-endian
    for (size_t k = 0; k < pal.size() && k < 15; k++) {
        const uint16_t c = uint16_t(((pal[k][0] & 31) << 11) | ((pal[k][1] & 31) << 6) | ((pal[k][2] & 31) << 1) | 1);
        out_photo[2 * (k + 1)] = uint8_t(c >> 8);
        out_photo[2 * (k + 1) + 1] = uint8_t(c & 0xFFu);
    }
    for (int i = 0; i < 64 * 64; i += 2) {
        const uint8_t c0 = px_to_op[size_t(i)] >= 0 ? uint8_t(1 + idx[size_t(px_to_op[size_t(i)])]) : 0u;
        const uint8_t c1 = px_to_op[size_t(i + 1)] >= 0 ? uint8_t(1 + idx[size_t(px_to_op[size_t(i + 1)])]) : 0u;
        out_photo[32 + i / 2] = uint8_t((c0 << 4) | (c1 & 0x0Fu));
    }
    return true;
}

// Empties the registry of wrestler models.
void clear_registry() {
    std::lock_guard<std::mutex> lk(g_reg_mu);
    g_registry.clear();
}

// Registers a wrestler's model files (one per costume, and an entrance one).
// Returns his 1-based ID; 0 means none.
int register_wrestler(const std::filesystem::path& folder, const std::array<std::string, 4>& costume_files,
                      const std::string& entrance_file) {
    std::lock_guard<std::mutex> lk(g_reg_mu);
    g_registry.push_back(RegisteredWrestler{ folder, costume_files, entrance_file, {} });
    return int(g_registry.size());   // 1-based ID (0 = none)
}

static uint64_t g_model_lru_seq = 0;

// The loaded model for a registered wrestler's costume (or his entrance
// attire), loaded on first use and then kept under an LRU cap. Null if he has
// no such file or it can't be loaded.
Model* get_model(int w13_id, int costume, bool entrance) {
    std::filesystem::path disk_path;
    std::string fn;
    {
        std::lock_guard<std::mutex> lk(g_reg_mu);
        if (w13_id <= 0 || size_t(w13_id) > g_registry.size()) return nullptr;
        RegisteredWrestler& rw = g_registry[size_t(w13_id - 1)];
        fn = (entrance && !rw.entrance_file.empty()) ? rw.entrance_file : rw.costume_files[size_t(costume & 3)];
        if (fn.empty()) fn = rw.costume_files[0];
        if (fn.empty()) return nullptr;
        auto it = rw.cache.find(fn);
        if (it != rw.cache.end()) {
            if (it->second && it->second->ok) {
                it->second->last_use = ++g_model_lru_seq;
                return it->second.get();
            }
            return nullptr;
        }
        disk_path = rw.folder / std::filesystem::u8path(fn);
    }
    // Perform .w13w disk I/O & texture parse OUTSIDE g_reg_mu so background prefetch never blocks rendering!
    auto m = std::make_unique<Model>();
    const bool loaded_ok = load_w13w(disk_path, *m);
    if (!loaded_ok) {
        fprintf(stderr, "[wwe13 wrestler] failed to load %s\n", disk_path.string().c_str());
        fflush(stderr);
    } else {
        fprintf(stderr, "[wwe13 wrestler] loaded %s (%zu verts, %zu tris, %zu bones, body %ux%u, hair %ux%u)\n",
                disk_path.filename().string().c_str(), m->verts.size(), m->indices.size() / 3, m->bones.size(),
                m->body_w, m->body_h, m->hair_w, m->hair_h);
        fflush(stderr);
    }
    std::lock_guard<std::mutex> lk(g_reg_mu);
    if (w13_id <= 0 || size_t(w13_id) > g_registry.size()) return nullptr;
    RegisteredWrestler& rw = g_registry[size_t(w13_id - 1)];
    auto it = rw.cache.find(fn);
    if (it != rw.cache.end()) {
        if (it->second && it->second->ok) {
            it->second->last_use = ++g_model_lru_seq;
            return it->second.get();
        }
        return nullptr;
    }
    if (!loaded_ok) {
        rw.cache[fn] = nullptr;
        return nullptr;
    }
    m->last_use = ++g_model_lru_seq;
    Model* ptr = m.get();
    rw.cache[fn] = std::move(m);
    return ptr;
}

void prefetch_model(int w13_id, int costume, bool entrance) {
    (void)get_model(w13_id, costume, entrance);
}

void collect_lru(size_t max_models, std::vector<int>& out_dead_tex_ids) {
    std::lock_guard<std::mutex> lk(g_reg_mu);
    struct LoadedRef {
        RegisteredWrestler* rw;
        std::string key;
        uint64_t last_use;
    };
    std::vector<LoadedRef> loaded;
    for (auto& rw : g_registry) {
        for (auto& kv : rw.cache) {
            if (kv.second && kv.second->ok) {
                loaded.push_back(LoadedRef{ &rw, kv.first, kv.second->last_use });
            }
        }
    }
    if (loaded.size() <= max_models) return;
    std::sort(loaded.begin(), loaded.end(), [](const LoadedRef& a, const LoadedRef& b) {
        return a.last_use < b.last_use;
    });
    const size_t evict_n = loaded.size() - max_models;
    for (size_t i = 0; i < evict_n; ++i) {
        auto it = loaded[i].rw->cache.find(loaded[i].key);
        if (it == loaded[i].rw->cache.end() || !it->second) continue;
        // Skip models touched in the last few lookups (active in-ring wrestlers).
        if (g_model_lru_seq > it->second->last_use + 32u) {
            if (it->second->body_tex_id >= 0) out_dead_tex_ids.push_back(it->second->body_tex_id);
            if (it->second->hair_tex_id >= 0) out_dead_tex_ids.push_back(it->second->hair_tex_id);
            loaded[i].rw->cache.erase(it);
        }
    }
}

// Skins a model for one slot: takes the game's animated bone matrices,
// derives each model bone's rotation and place from them, and writes the
// posed positions and normals.
void skin_slot(const Model& m, const float nm_bones[20][16], int8_t hand_pose,
               std::vector<float>& out_pos, std::vector<float>& out_nrm) {
    const size_t nb = m.bones.size();
    const size_t nv = m.verts.size();
    out_pos.resize(nv * 3);
    out_nrm.resize(nv * 3);

    // 1. Extract live world rotation quaternions & pelvis anchor from No Mercy's 19 animated bones
    Q4 nm_q[20];
    nm_q[0] = q_id();
    for (int k = 1; k <= 19; k++) nm_q[k] = mat4_row_to_q(nm_bones[k]);

    // Foot-plane anchor: keep CM Punk's pelvis at No Mercy's pelvis world position (with proportional foot offset)
    const V3 nm_pelvis_pos = { nm_bones[1][12], nm_bones[1][13], nm_bones[1][14] };
    // Compute finger curl angle from No Mercy's hand pose byte (0..19)
    float curl_rad = 22.0f * DEG2RAD; // relaxed slight curl (pose 0)
    if (hand_pose == 1 || hand_pose == 2 || hand_pose == 4 || hand_pose == 8 || hand_pose == 9 || hand_pose == 11)
        curl_rad = 68.0f * DEG2RAD;   // closed fist / grapple grip
    else if (hand_pose == 3 || hand_pose == 5 || hand_pose == 6 || hand_pose == 7 || hand_pose == 10)
        curl_rad = 8.0f * DEG2RAD;    // open palm / chop / slap

    // 2. Proportional FK walk of all bones in No Mercy world space
    thread_local std::vector<Q4> live_q;
    thread_local std::vector<V3> live_p;
    live_q.clear();
    live_q.resize(nb, q_id());
    live_p.clear();
    live_p.resize(nb, V3{ 0.0f, 0.0f, 0.0f });
    for (size_t i = 0; i < nb; i++) {
        const Bone& b = m.bones[i];
        Q4 q = nm_q[std::clamp(b.nm_bone, 1, 19)];
        if (b.helper_kind == 1) {       // Clavicle: 35% blend Chest -> UpperArm
            q = q_slerp(nm_q[3], nm_q[b.helper_side > 0 ? 12 : 19], 0.35f);
        } else if (b.helper_kind == 2) { // Thigh_x: 50% blend Pelvis -> Thigh
            q = q_slerp(nm_q[1], nm_q[b.helper_side > 0 ? 7 : 14], 0.50f);
        } else if (b.helper_kind == 3) { // Neck_x: 50% blend Neck -> Head
            q = q_slerp(nm_q[4], nm_q[5], 0.50f);
        } else if (b.helper_kind == 4) { // UpperArm_x: 50% blend Chest -> UpperArm
            q = q_slerp(nm_q[3], nm_q[b.helper_side > 0 ? 12 : 19], 0.50f);
        } else if (b.helper_kind == 5) { // Wrist_x: 33% Forearm -> Hand
            q = q_slerp(nm_q[b.helper_side > 0 ? 11 : 16], nm_q[b.helper_side > 0 ? 9 : 17], 0.33f);
        } else if (b.helper_kind == 6) { // Wrist_x2: 67% Forearm -> Hand
            q = q_slerp(nm_q[b.helper_side > 0 ? 11 : 16], nm_q[b.helper_side > 0 ? 9 : 17], 0.67f);
        } else if (b.helper_kind == 7) { // Finger bones: hand rotation + procedural curl around palm local Z
            const int fi = b.finger_idx >> 2, sg = b.finger_idx & 3;
            const float c_ang = (fi == 0 ? 0.45f : 1.0f) * curl_rad * (0.55f + 0.35f * float(sg));
            const Q4 q_hand = nm_q[b.helper_side > 0 ? 9 : 17];
            const Q4 q_curl = q_axis(0.0f, 0.0f, b.helper_side > 0 ? -1.0f : 1.0f, c_ang);
            q = q_norm(q_mul(q_hand, q_curl));
        }
        live_q[i] = q;

        if (b.parent < 0 || size_t(b.parent) >= i || b.name == "Bip" || b.name == "Bip Pelvis") {
            if (b.parent >= 0 && size_t(b.parent) < i && b.name == "Bip Pelvis") {
                live_p[i] = nm_pelvis_pos;
            } else {
                live_p[i] = nm_pelvis_pos;
            }
        } else {
            const V3 ro = q_rot(live_q[size_t(b.parent)], { b.rest_off[0], b.rest_off[1], b.rest_off[2] });
            live_p[i] = { live_p[size_t(b.parent)][0] + ro[0],
                          live_p[size_t(b.parent)][1] + ro[1],
                          live_p[size_t(b.parent)][2] + ro[2] };
        }
    }

    // 3. Build per-bone skinning transforms: p_world = live_p[b] + q_rot(live_q[b] * q_bind_to_rest[b], p_bind - bind_pos[b])
    thread_local std::vector<M3> skin_r;
    thread_local std::vector<V3> skin_t;
    skin_r.clear();
    skin_r.resize(nb);
    skin_t.clear();
    skin_t.resize(nb);
    for (size_t i = 0; i < nb; i++) {
        const Bone& b = m.bones[i];
        const Q4 qr = { b.q_bind_to_rest[0], b.q_bind_to_rest[1], b.q_bind_to_rest[2], b.q_bind_to_rest[3] };
        const Q4 qt = q_norm(q_mul(live_q[i], qr));
        skin_r[i] = q_to_row_m3(qt);
        const V3 rbp = v_mul_m3({ b.bind_pos[0], b.bind_pos[1], b.bind_pos[2] }, skin_r[i]);
        skin_t[i] = { live_p[i][0] - rbp[0], live_p[i][1] - rbp[1], live_p[i][2] - rbp[2] };
    }

    // 4. World-space 3-bone linear blend skinning (positions + normals)
    for (size_t i = 0; i < nv; i++) {
        const Vert& v = m.verts[i];
        float px = 0, py = 0, pz = 0, nx = 0, ny = 0, nz = 0;
        const float wsum = v.w[0] + v.w[1] + v.w[2];
        const float inv_w = (wsum > 1e-6f) ? (1.0f / wsum) : 1.0f;
        for (int k = 0; k < 3; k++) {
            const float w = v.w[k] * inv_w;
            if (w <= 0.0f) continue;
            const size_t bi = v.b[k] < nb ? size_t(v.b[k]) : 0u;
            const M3& R = skin_r[bi];
            const V3& T = skin_t[bi];
            px += w * (v.p[0]*R[0] + v.p[1]*R[3] + v.p[2]*R[6] + T[0]);
            py += w * (v.p[0]*R[1] + v.p[1]*R[4] + v.p[2]*R[7] + T[1]);
            pz += w * (v.p[0]*R[2] + v.p[1]*R[5] + v.p[2]*R[8] + T[2]);
            nx += w * (v.n[0]*R[0] + v.n[1]*R[3] + v.n[2]*R[6]);
            ny += w * (v.n[0]*R[1] + v.n[1]*R[4] + v.n[2]*R[7]);
            nz += w * (v.n[0]*R[2] + v.n[1]*R[5] + v.n[2]*R[8]);
        }
        const float nl = std::sqrt(nx*nx + ny*ny + nz*nz);
        if (nl > 1e-6f) { nx /= nl; ny /= nl; nz /= nl; }
        out_pos[i * 3 + 0] = px; out_pos[i * 3 + 1] = py; out_pos[i * 3 + 2] = pz;
        out_nrm[i * 3 + 0] = nx; out_nrm[i * 3 + 1] = ny; out_nrm[i * 3 + 2] = nz;
    }
}

}  // namespace wwe13_wrestler
