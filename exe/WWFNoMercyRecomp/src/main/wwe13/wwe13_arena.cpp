// [wwe13 2026-11-28] See wwe13_arena.h. Each step is tools/wwe13's, in the same order with the same arithmetic (doubles where the
// Python has them), so the file comes out the same bytes: ypac.py (EPAC / EPK8, PACH, BPE), tpl.py (texture lists, TPL), yobj.py
// (the rigid parts of a YOBJ), arena_pack.py (the arena in No Mercy's world).
#include "wwe13_arena.h"
#include "wwe13_body.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <array>
#include <cstring>
#include <functional>
#include <map>
#include <optional>
#include <stdexcept>
#include <tuple>

namespace wwe13_arena {

namespace {

using Bytes = std::vector<uint8_t>;
struct Short : std::runtime_error { Short() : std::runtime_error("short") {} };     // (a read past the end: Python's struct.error)

// Reads a little-endian 32-bit value.
uint32_t le32(const uint8_t* p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; }
// Reads a little-endian 16-bit value.
uint16_t le16(const uint8_t* p) { return uint16_t(p[0] | p[1] << 8); }
// Reads a big-endian 32-bit value; throws Short if it would run past the
// data.
uint32_t be32(const Bytes& d, int64_t p) { if (p < 0 || size_t(p) + 4 > d.size()) throw Short(); return uint32_t(d[p]) << 24 | uint32_t(d[p + 1]) << 16 | uint32_t(d[p + 2]) << 8 | d[p + 3]; }
// Reads one byte; throws Short if it is past the data.
uint8_t be8(const Bytes& d, int64_t p) { if (p < 0 || size_t(p) >= d.size()) throw Short(); return d[size_t(p)]; }
// Reads a big-endian 16-bit value; throws Short if it would run past the
// data.
uint16_t be16(const Bytes& d, int64_t p) { if (p < 0 || size_t(p) + 2 > d.size()) throw Short(); return uint16_t(d[p] << 8 | d[p + 1]); }
// Reads a big-endian 32-bit float.
float bef(const Bytes& d, int64_t p) { const uint32_t u = be32(d, p); float f; std::memcpy(&f, &u, 4); return f; }
// A copy of part of the data, cut short at its end; empty when the start is
// past the end.
Bytes slice(const Bytes& d, size_t a, size_t n) { if (a >= d.size()) return {}; return Bytes(d.begin() + a, d.begin() + std::min(d.size(), a + n)); }

// ---- ypac.py --------------------------------------------------------------------------------------------------------------
struct Entry { std::string tag, name; size_t off, size; };
// Lists the entries of an EPAC or EPK8 pack directory: each with its tag,
// name, offset and size. Anything else, or a directory cut short, gives what
// was read so far.
std::vector<Entry> epac(const Bytes& b) {
    std::vector<Entry> out;
    if (b.size() < 8 || (std::memcmp(b.data(), "EPAC", 4) && std::memcmp(b.data(), "EPK8", 4))) return out;
    const bool k8 = !std::memcmp(b.data(), "EPK8", 4);
    const size_t nl = k8 ? 8 : 4, dir = le32(b.data() + 4);
    size_t p = 0x800;
    const size_t end = 0x800 + dir;
    while (p + 12 <= end && p + 12 <= b.size()) {
        std::string tag(reinterpret_cast<const char*>(b.data() + p), 4);
        while (!tag.empty() && (tag.back() == ' ' || tag.back() == '\0')) tag.pop_back();
        const uint16_t words = le16(b.data() + p + 4);
        p += 12;
        for (size_t k = 0; k < size_t(words) * 4 / (nl + 8); k++) {
            if (p + nl + 8 > b.size()) return out;
            std::string name(reinterpret_cast<const char*>(b.data() + p), nl);
            while (!name.empty() && (name.back() == ' ' || name.back() == '\0')) name.pop_back();
            const uint32_t off = le32(b.data() + p + nl), size = le32(b.data() + p + nl + 4);
            p += nl + 8;
            out.push_back({ tag, name, 0x4000 + size_t(off) * 0x800, size_t(size) * 0x100 });
        }
    }
    return out;
}
// Splits a PACH container into its numbered parts.
std::vector<std::pair<uint32_t, Bytes>> pach(const Bytes& b) {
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

// ---- tpl.py ---------------------------------------------------------------------------------------------------------------
struct Pic { uint32_t w, h; Bytes rgba; };
// Whether a texture format is one the decoder handles.
bool supported(uint32_t f) { return f <= 6 || f == 14; }
// (maker 13) GX's hardware widens a 5-, 6- or 3-bit channel by repeating its bits (as the hardware does: Dolphin's TextureDecoder,
// Convert5To8 / Convert6To8 / Convert3To8), not by x 255 / 31
int w5(uint32_t v) { return int((v << 3) | (v >> 2)); }
// A 6-bit colour value widened to 8 bits.
int w6(uint32_t v) { return int((v << 2) | (v >> 4)); }
// A 3-bit colour value widened to 8 bits.
int w3(uint32_t v) { return int((v << 5) | (v << 2) | (v >> 1)); }
// Splits an RGB565 colour into 8-bit channels.
void rgb565(uint32_t c, int& r, int& g, int& b) { r = w5((c >> 11) & 31); g = w6((c >> 5) & 63); b = w5(c & 31); }
// Decodes a GameCube/Wii texture of the given size and format, starting at an
// offset, into RGBA. Reads past the end of the data count as zero. See the
// note inside on how the compressed format's in-between colours are worked
// out.
Bytes decode(const Bytes& t, uint32_t w, uint32_t h, uint32_t fmt, uint32_t at) {
    Bytes px(size_t(w) * h * 4, 0);
    auto put = [&](uint32_t x, uint32_t y, int r, int g, int b, int a) {
        if (x < w && y < h) { uint8_t* q = &px[(size_t(y) * w + x) * 4]; q[0] = uint8_t(r); q[1] = uint8_t(g); q[2] = uint8_t(b); q[3] = uint8_t(a); }
    };
    auto byte = [&](size_t i) -> int { return i < t.size() ? t[i] : 0; };
    auto w16 = [&](size_t i) -> uint32_t { return uint32_t(byte(i)) << 8 | uint32_t(byte(i + 1)); };
    size_t p = at;
    if (fmt == 14) {
        for (uint32_t by = 0; by < h; by += 8)
            for (uint32_t bx = 0; bx < w; bx += 8)
                for (uint32_t sub = 0; sub < 4; sub++) {
                    const uint32_t c0 = w16(p), c1 = w16(p + 2), bits = w16(p + 4) << 16 | w16(p + 6);
                    p += 8;
                    int a[3], b2[3];
                    rgb565(c0, a[0], a[1], a[2]); rgb565(c1, b2[0], b2[1], b2[2]);
                    int pal[4][4];
                    for (int k = 0; k < 3; k++) { pal[0][k] = a[k]; pal[1][k] = b2[k]; }
                    pal[0][3] = pal[1][3] = 255;
                    // (maker 13: GX's CMPR as its hardware decodes it -- the in-between colours 5/8 + 3/8, not thirds; with c0 <= c1 the
                    //  see-through texel keeps the halfway colour, not black, so a filtered cut-out's edge isn't darkened)
                    if (c0 > c1) {
                        for (int k = 0; k < 3; k++) { pal[2][k] = (b2[k] * 3 + a[k] * 5) >> 3; pal[3][k] = (a[k] * 3 + b2[k] * 5) >> 3; }
                        pal[2][3] = pal[3][3] = 255;
                    } else {
                        for (int k = 0; k < 3; k++) { pal[2][k] = (a[k] + b2[k]) / 2; pal[3][k] = pal[2][k]; }
                        pal[2][3] = 255; pal[3][3] = 0;
                    }
                    const uint32_t ox = bx + (sub & 1) * 4, oy = by + (sub >> 1) * 4;
                    for (uint32_t j = 0; j < 16; j++) { const int* c = pal[(bits >> (30 - 2 * j)) & 3]; put(ox + (j & 3), oy + (j >> 2), c[0], c[1], c[2], c[3]); }
                }
        return px;
    }
    if (fmt == 6) {
        for (uint32_t by = 0; by < h; by += 4)
            for (uint32_t bx = 0; bx < w; bx += 4) {
                for (uint32_t j = 0; j < 16; j++)
                    put(bx + (j & 3), by + (j >> 2), byte(p + 2 * j + 1), byte(p + 32 + 2 * j), byte(p + 32 + 2 * j + 1), byte(p + 2 * j));
                p += 64;
            }
        return px;
    }
    static const uint32_t BW[7] = { 8, 8, 8, 4, 4, 4, 4 }, BH[7] = { 8, 4, 4, 4, 4, 4, 4 }, BPP[7] = { 4, 8, 8, 16, 16, 16, 32 };
    const uint32_t bw = BW[fmt], bh = BH[fmt], bpp = BPP[fmt];
    for (uint32_t by = 0; by < h; by += bh)
        for (uint32_t bx = 0; bx < w; bx += bw) {
            for (uint32_t j = 0; j < bw * bh; j++) {
                const uint32_t x = bx + j % bw, y = by + j / bw;
                if (fmt == 0) { int v = (byte(p + j / 2) >> (j % 2 == 0 ? 4 : 0)) & 15; v *= 17; put(x, y, v, v, v, 255); }
                else if (fmt == 1) { const int v = byte(p + j); put(x, y, v, v, v, 255); }
                else if (fmt == 2) { const int v = byte(p + j), i = (v & 15) * 17; put(x, y, i, i, i, (v >> 4) * 17); }
                else if (fmt == 3) { const int a = byte(p + 2 * j), i = byte(p + 2 * j + 1); put(x, y, i, i, i, a); }
                else if (fmt == 4) { int r, g, b; rgb565(w16(p + 2 * j), r, g, b); put(x, y, r, g, b, 255); }
                else if (fmt == 5) {
                    const uint32_t c = w16(p + 2 * j);
                    if (c & 0x8000) put(x, y, w5((c >> 10) & 31), w5((c >> 5) & 31), w5(c & 31), 255);
                    else put(x, y, int((c >> 8) & 15) * 17, int((c >> 4) & 15) * 17, int(c & 15) * 17, w3((c >> 12) & 7));
                }
            }
            p += bw * bh * bpp / 8;
        }
    return px;
}
// Whether a block of data is a texture list.
bool is_texlist(const Bytes& d) {
    return d.size() > 0x30 && d[4] == 0 && d[5] == 1 && d[6] == 0 && d[7] == 0 && !std::memcmp(d.data() + 0x20, "tpl\0", 4) &&
           std::memcmp(d.data(), "DUMY", 4) != 0;
}
// Whether a block of data is a YOBJ model.
bool is_yobj(const Bytes& d) { return d.size() >= 0x1C && !std::memcmp(d.data(), "DUMY", 4) && !std::memcmp(d.data() + 0x18, "YOBJ", 4); }
// tpl.tex_list + the first image of each, as arena_pack.py keeps them: a name's first supported picture
// (includes Wii GX C8 paletted format fmt == 9 used by STG/CELL textures cage_ami, cell_hone, cell_pipe).
void take_pictures(const Bytes& d, std::map<std::string, Pic>& pics) {
    const uint32_t n = le32(d.data());
    for (uint32_t i = 0; i < n; i++) {
        const size_t e = 16 + size_t(32) * i;
        if (e + 28 > d.size()) return;
        std::string name(reinterpret_cast<const char*>(d.data() + e), strnlen(reinterpret_cast<const char*>(d.data() + e), 16));
        const Bytes t = slice(d, le32(d.data() + e + 24), le32(d.data() + e + 20));
        if (t.size() < 12 || t[0] != 0x00 || t[1] != 0x20 || t[2] != 0xAF || t[3] != 0x30) continue;
        const uint32_t imgs = be32(t, 4), table = be32(t, 8);
        if (!imgs) continue;
        const uint32_t ih = be32(t, table);
        const uint32_t ph = (table + 8 <= t.size()) ? be32(t, table + 4) : 0u;
        const uint32_t h = be16(t, ih), w = be16(t, ih + 2), fmt = be32(t, ih + 4), data = be32(t, ih + 8);
        if (pics.count(name)) continue;
        if (fmt == 9u && ph != 0u && ph + 12 <= t.size() && w > 0 && h > 0 && w <= 1024 && h <= 1024) {
            const uint32_t ecnt = be16(t, ph);
            const uint32_t pfmt = be32(t, ph + 4);
            const uint32_t pdata_off = be32(t, ph + 8);
            std::vector<std::array<uint8_t, 4>> pal(ecnt);
            for (uint32_t k = 0; k < ecnt; k++) {
                const uint16_t v = be16(t, pdata_off + size_t(k) * 2);
                if (pfmt == 0u) {
                    const uint8_t a = uint8_t(v >> 8), iv = uint8_t(v & 0xFFu);
                    pal[k] = { iv, iv, iv, a };
                } else if (pfmt == 1u) {
                    int r, g, b; rgb565(v, r, g, b);
                    pal[k] = { uint8_t(r), uint8_t(g), uint8_t(b), 255 };
                } else {
                    if (v & 0x8000u) {
                        pal[k] = { uint8_t(w5((v >> 10) & 31u)), uint8_t(w5((v >> 5) & 31u)),
                                   uint8_t(w5(v & 31u)), 255 };
                    } else {
                        pal[k] = { uint8_t(((v >> 8) & 15u) * 17u), uint8_t(((v >> 4) & 15u) * 17u),
                                   uint8_t((v & 15u) * 17u), uint8_t(w3((v >> 12) & 7u)) };
                    }
                }
            }
            Bytes rgba(size_t(w) * h * 4, 0);
            size_t p = data;
            for (uint32_t by = 0; by < h; by += 4)
                for (uint32_t bx = 0; bx < w; bx += 8)
                    for (uint32_t j = 0; j < 32; j++) {
                        const uint8_t idx_v = p < t.size() ? t[p] : 0;
                        p++;
                        const uint32_t x = bx + (j & 7u), y = by + (j >> 3u);
                        if (x < w && y < h && idx_v < pal.size()) {
                            std::memcpy(&rgba[(size_t(y) * w + x) * 4], pal[idx_v].data(), 4);
                        }
                    }
            pics[name] = { w, h, std::move(rgba) };
        } else if (supported(fmt)) {
            pics[name] = { w, h, decode(t, w, h, fmt, data) };
        }
    }
}

// ---- yobj.py --------------------------------------------------------------------------------------------------------------
struct Tri { int tex; int mat; uint16_t v[3][3]; };       // (tex -1: none; mat: its material; each corner: point, colour, uv)
// (nrm: a point's normal -- one per point, float x, y, z, at the mesh's normals' place: GX lights each point by it)
// (bone: a rigid mesh's bone, its u16 at +2 -- its points are in that bone's frame; the ring's post and pads, step 9)
// (mat_flags: each material's u16 at +0xC -- bit 0 set: two-sided GX_CULL_NONE, clear: single-sided GX_CULL_BACK, maker 17)
struct Mesh { std::vector<std::array<float, 3>> pos, nrm; std::vector<Bytes> col; std::vector<std::array<double, 2>> uv; std::vector<Tri> tris; std::vector<uint16_t> mat_flags; uint32_t bone = 0; bool skinned = false; };
// Reads a YOBJ model: its meshes (points, normals, texture coordinates,
// colours and triangle strips) and the names of its textures. A skinned mesh
// is read in its bind pose. Returns false if there is no model or it is cut
// short.
bool read_yobj(const Bytes& d, std::vector<Mesh>& meshes, std::vector<std::string>& texnames) {
    try {
        static const char kY[4] = { 'Y', 'O', 'B', 'J' };
        const auto it = std::search(d.begin(), d.end(), kY, kY + 4);
        if (it == d.end()) return false;
        const int64_t B = int64_t(it - d.begin()) + 8;
        const uint32_t nmesh = be32(d, B) & 0xFFFF, mesh_at = be32(d, B + 4);
        const uint32_t nmat = be32(d, B + 16), mat_at = be32(d, B + 20), ntex = be32(d, B + 24), tex_at = be32(d, B + 28);
        texnames.clear();
        for (uint32_t i = 0; i < ntex; i++) {
            const Bytes s = slice(d, size_t(B + tex_at + 16 * int64_t(i)), 16);
            texnames.push_back(std::string(s.begin(), std::find(s.begin(), s.end(), uint8_t(0))));
        }
        std::vector<int> mat_tex;
        std::vector<uint16_t> mat_flags;
        for (uint32_t k = 0; k < nmat; k++) {
            const int64_t m = B + mat_at + 20 * int64_t(k);
            mat_flags.push_back(be16(d, m + 12));
            const uint32_t stage = be32(d, m + 16);
            const uint32_t tev = stage ? be32(d, B + stage + 0x18) : 0;
            const uint32_t tex = tev ? be16(d, B + tev + 0x12) : 0xFFFF;
            mat_tex.push_back(tex < ntex ? int(tex) : -1);
        }
        meshes.clear();
        for (uint32_t i = 0; i < nmesh; i++) {
            const int64_t h = B + mesh_at + 0x40 * int64_t(i);
            // (wwe13crowd 2026-12-01) the mesh's layout, its u16 at +4: 0x200 skinned, 0x4 a colour index in each strip entry, 0x2 a
            // uv index (yobj.py; every stage's meshes): a rigid mesh's float points, or a skinned mesh in its bind pose
            const uint32_t kind = be16(d, h + 4);
            const bool skinned = kind & 0x200;
            const int64_t step = 2 + (kind & 4 ? 2 : 0) + (kind & 2 ? 2 : 0);
            uint32_t npos = be16(d, h), ngroups = skinned ? be8(d, h + 7) : be16(d, h + 6);
            const uint32_t pos_at = be32(d, h + 12), groups_at = be32(d, h + 24), nrm_at = skinned ? 0 : be32(d, h + 16);
            const uint32_t col_at = be32(d, h + 32), uv_at = be32(d, h + 36), ncol = be16(d, h + 40), nuv = be16(d, h + 42);
            Mesh m;
            m.skinned = skinned;
            m.mat_flags = mat_flags;
            if (skinned) {                     // (s16 point and s16 4.12 normal a vertex, the point's fraction bits at +0x2C)
                const uint32_t pf = be8(d, h + 44);
                for (uint32_t k = 0; k < npos; k++) {
                    const int64_t e = B + pos_at + 12 * int64_t(k);
                    std::array<float, 3> p, n;
                    // (the normal's three s16 are stored z, x, y -- measured against the faces round each vertex on every skinned part of
                    //  Raw '98: 0.97-1.00 agreement, about 0 read as x, y, z; yobj.py)
                    for (int c = 0; c < 3; c++) { p[size_t(c)] = float(int16_t(be16(d, e + 2 * c)) / double(1u << pf)); n[size_t((c + 2) % 3)] = float(int16_t(be16(d, e + 6 + 2 * c)) / 4096.0); }
                    m.pos.push_back(p); m.nrm.push_back(n);
                }
            } else {
                m.bone = be16(d, h + 2);
                for (uint32_t k = 0; k < npos; k++) m.pos.push_back({ bef(d, B + pos_at + 12 * int64_t(k)), bef(d, B + pos_at + 12 * int64_t(k) + 4), bef(d, B + pos_at + 12 * int64_t(k) + 8) });
                if (nrm_at) for (uint32_t k = 0; k < npos; k++) m.nrm.push_back({ bef(d, B + nrm_at + 12 * int64_t(k)), bef(d, B + nrm_at + 12 * int64_t(k) + 4), bef(d, B + nrm_at + 12 * int64_t(k) + 8) });
            }
            if (!skinned || col_at) for (uint32_t k = 0; k < ncol; k++) m.col.push_back(slice(d, size_t(B + col_at + 4 * int64_t(k)), 4));
            const uint32_t uvf = skinned ? be8(d, h + 8) : 10;
            for (uint32_t k = 0; k < nuv; k++) {
                const uint16_t u = be16(d, B + uv_at + 4 * int64_t(k)), v = be16(d, B + uv_at + 4 * int64_t(k) + 2);
                if (skinned) m.uv.push_back({ u / double(1u << uvf), v / double(1u << uvf) });   // (unsigned, its own fraction bits)
                else m.uv.push_back({ int16_t(u) / 1024.0, int16_t(v) / 1024.0 });
            }
            for (uint32_t g = 0; g < ngroups; g++) {
                const uint32_t a = be16(d, B + groups_at + 8 * int64_t(g)), nstrips = be16(d, B + groups_at + 8 * int64_t(g) + 2), at = be32(d, B + groups_at + 8 * int64_t(g) + 4);
                const uint32_t mat = a >> 8;
                int64_t p = B + at;
                for (uint32_t s = 0; s < nstrips; s++) {
                    const uint32_t n = be32(d, p);
                    std::vector<std::array<uint16_t, 3>> v(n);
                    for (uint32_t k = 0; k < n; k++) {          // (point [, colour] [, uv]; a missing one 0xFFFF: none)
                        const int64_t e = p + 4 + step * int64_t(k);
                        int64_t q = e + 2;
                        v[k][0] = be16(d, e);
                        v[k][1] = kind & 4 ? be16(d, q) : uint16_t(0xFFFF);
                        if (kind & 4) q += 2;
                        v[k][2] = kind & 2 ? be16(d, q) : uint16_t(0xFFFF);
                    }
                    p += 4 + step * int64_t(n);
                    for (uint32_t k = 0; k + 2 < n; k++) {
                        const std::array<uint16_t, 3>& x = k % 2 == 0 ? v[k] : v[k + 1];
                        const std::array<uint16_t, 3>& y = k % 2 == 0 ? v[k + 1] : v[k];
                        const std::array<uint16_t, 3>& z = v[k + 2];
                        if (x[0] != y[0] && y[0] != z[0] && x[0] != z[0]) {
                            Tri t;
                            t.tex = mat < mat_tex.size() ? mat_tex[mat] : -1;
                            t.mat = mat < mat_tex.size() ? int(mat) : -1;
                            for (int c = 0; c < 3; c++) { t.v[0][c] = x[c]; t.v[1][c] = y[c]; t.v[2][c] = z[c]; }
                            m.tris.push_back(t);
                        }
                    }
                }
            }
            meshes.push_back(std::move(m));
        }
        return true;
    } catch (const Short&) {
        return false;
    }
}

// The stage's part 50001: each part's draw flags (arena_pack.py's part_flags: a line a part, "67 a z l(44600) n p"; s blended,
// a added, k blended before the shadows, z no depth write, l(n) lit, w / wh in a match only by the move camera, x left out in
// heavy match types, g in a match only). A part it doesn't list: 0, solid and unlit.
constexpr uint32_t ADDED = 1, BLENDED = 2, NO_Z = 4, LIT = 8, MOVE_CAM = 16, HEAVY_OFF = 32, GAME_ONLY = 64, BEFORE_SHADOWS = 128;
constexpr uint32_t EVENTS_ONLY = 256;     // ("e": shown in events only -- never in a match: not made into the arena)
// Reads the stage's part table (text): for each part number at the start of a
// line, the flags that follow it.
std::map<uint32_t, uint32_t> part_flags(const Bytes& text) {
    std::map<uint32_t, uint32_t> out;
    size_t at = 0;
    while (at < text.size()) {
        size_t end = at;
        while (end < text.size() && text[end] != '\n') end++;
        std::vector<std::string> w;
        std::string cur;
        for (size_t k = at; k < end; k++) {
            const uint8_t u = text[k];
            // (Python's split() on the latin1 text: any whitespace -- the line's \r too, and \x1c-\x1f, \x85, \xa0)
            if (u == ' ' || (u >= 0x09 && u <= 0x0D) || (u >= 0x1C && u <= 0x1F) || u == 0x85 || u == 0xA0) { if (!cur.empty()) { w.push_back(cur); cur.clear(); } }
            else cur += char(u);
        }
        if (!cur.empty()) w.push_back(cur);
        at = end + 1;
        if (w.empty() || !std::all_of(w[0].begin(), w[0].end(), [](char c) { return c >= '0' && c <= '9'; })) continue;
        uint32_t f = 0;
        for (size_t k = 1; k < w.size(); k++) {
            const std::string t = w[k].substr(0, w[k].find('('));
            if (t == "a") f |= ADDED;
            else if (t == "s") f |= BLENDED;
            else if (t == "k") f |= BLENDED | BEFORE_SHADOWS;
            else if (t == "z") f |= NO_Z;
            else if (t == "l") f |= LIT;
            else if (t == "w" || t == "wh") f |= MOVE_CAM;
            else if (t == "x") f |= HEAVY_OFF;
            else if (t == "g") f |= GAME_ONLY;
            else if (t == "e") f |= EVENTS_ONLY;
        }
        out[uint32_t(std::stoul(w[0]))] = f;
    }
    return out;
}
// (solid, then the blended -- k's first: before the shadows -- then the added)
int rank_of(uint32_t f) { return f & ADDED ? 3 : f & BEFORE_SHADOWS ? 1 : f & BLENDED ? 2 : 0; }

// A copy of a string with ASCII letters in lower case.
std::string lower(std::string s) { for (char& c : s) if (c >= 'A' && c <= 'Z') c = char(c + 32); return s; }
// Whether a name contains any of the given keys.
bool any_in(const std::string& n, const std::vector<std::string>& keys) { for (const std::string& k : keys) if (n.find(k) != std::string::npos) return true; return false; }

// Appends a 32-bit value, least significant byte first.
void put32(Bytes& o, uint32_t v) { for (int k = 0; k < 4; k++) o.push_back(uint8_t(v >> (8 * k))); }
// Appends a number as a 32-bit float.
void putf(Bytes& o, double v) { const float f = float(v); uint32_t u; std::memcpy(&u, &f, 4); put32(o, u); }

// ---- the far crowd (wwe13crowd step 7.2, 2026-12-01; arena_pack.py's far_quads / corners_of / row_text / seat_density /
// seat_uv, the same steps in the same order): WWE '13's painted far crowd is not made; its places go to the card crowd as stand
// quads, and a sloped band of it keeps its surface with the stage's own seat picture
using P3 = std::array<double, 3>;
// A float point as doubles.
P3 dbl(const std::array<float, 3>& p) { return { double(p[0]), double(p[1]), double(p[2]) }; }
// A value rounded to single precision, as a double.
double f32d(double v) { return double(float(v)); }
// Whether a triangle stands upright: its normal is closer to level than to
// vertical.
bool vertical(const P3& p0, const P3& p1, const P3& p2) {     // (a standing triangle: its normal more level than not)
    const P3 a = { p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2] }, b = { p2[0] - p0[0], p2[1] - p0[1], p2[2] - p0[2] };
    const double n0 = a[1] * b[2] - a[2] * b[1], n1 = a[2] * b[0] - a[0] * b[2], n2 = a[0] * b[1] - a[1] * b[0];
    return std::fabs(n1) * 2.0 < std::sqrt(n0 * n0 + n1 * n1 + n2 * n2);
}
// a far quad's stand quad (c0 c1 the first row's edge, c2 c3 the last's); false: too small to seat anyone
bool corners_of(bool va, const std::vector<P3>& pts, std::array<P3, 4>& c) {
    if (va) {
        std::vector<size_t> o(pts.size());
        for (size_t k = 0; k < o.size(); k++) o[k] = k;
        std::stable_sort(o.begin(), o.end(), [&](size_t a, size_t b) { return -pts[a][1] < -pts[b][1]; });
        P3 b0 = pts[o[0]], b1 = pts[o[1]];
        const double y = std::max(b0[1], b1[1]);
        b0[1] = b1[1] = y;
        const P3 a = { pts[1][0] - pts[0][0], pts[1][1] - pts[0][1], pts[1][2] - pts[0][2] };
        const P3 b = { pts[2][0] - pts[0][0], pts[2][1] - pts[0][1], pts[2][2] - pts[0][2] };
        double nx = a[1] * b[2] - a[2] * b[1], nz = a[0] * b[1] - a[1] * b[0];
        const double ln = std::sqrt(nx * nx + nz * nz);
        if (ln == 0) return false;
        nx = nx / ln; nz = nz / ln;
        const double mx = (b0[0] + b1[0]) / 2.0, mz = (b0[2] + b1[2]) / 2.0;
        if (nx * -mx + nz * -mz < 0) { nx = -nx; nz = -nz; }
        c = { b0, b1, P3{ f32d(b0[0] + nx), y, f32d(b0[2] + nz) }, P3{ f32d(b1[0] + nx), y, f32d(b1[2] + nz) } };
    } else {
        std::vector<size_t> o(pts.size());
        for (size_t k = 0; k < o.size(); k++) o[k] = k;
        std::stable_sort(o.begin(), o.end(), [&](size_t a, size_t b) { return pts[a][1] < pts[b][1]; });
        if (pts.size() == 4) {
            const P3 &c0 = pts[o[0]], &c1 = pts[o[1]], &f0 = pts[o[2]], &f1 = pts[o[3]];
            double d0 = 0.0, d1 = 0.0;
            for (int k = 0; k < 3; k++) { d0 += (f0[size_t(k)] - c0[size_t(k)]) * (f0[size_t(k)] - c0[size_t(k)]); d1 += (f1[size_t(k)] - c0[size_t(k)]) * (f1[size_t(k)] - c0[size_t(k)]); }
            c = d0 <= d1 ? std::array<P3, 4>{ c0, c1, f0, f1 } : std::array<P3, 4>{ c0, c1, f1, f0 };
        } else {
            const double y0 = pts[o[0]][1], y1 = pts[o[1]][1], y2 = pts[o[2]][1];
            if (y1 - y0 <= y2 - y1) c = { pts[o[0]], pts[o[1]], pts[o[2]], pts[o[2]] };
            else c = { pts[o[1]], pts[o[2]], pts[o[0]], pts[o[0]] };
        }
    }
    if ((c[1][0] - c[0][0]) * (c[1][0] - c[0][0]) + (c[1][2] - c[0][2]) * (c[1][2] - c[0][2]) < 1.0) return false;
    if ((c[1][0] - c[0][0]) * (c[2][2] - c[0][2]) - (c[1][2] - c[0][2]) * (c[2][0] - c[0][0]) > 0) c = { c[1], c[0], c[3], c[2] };
    return true;
}
// (step 7.3, arena_pack.py's ring_fit) a point of the ring area moved round No Mercy's ring, each axis apart: up to the aisle's
// half width as it is; to WWE '13's ring edge squeezed onto No Mercy's (under its ring); to the barricade's outer face moved in
// whole by the difference. Outside the box (the outer faces, the height above the floor) it stays.
std::array<float, 3> ring_fit(const Recipe::RingFit& g, double r, const std::array<float, 3>& p) {
    const double x = p[0], y = p[1], z = p[2];
    if (!(std::fabs(x) <= g.outer_x && -g.outer_zm <= z && z <= g.outer_zp && -y <= g.height)) return p;
    auto f = [&](double v) {
        const double a = std::fabs(v);
        if (a <= g.aisle) return v;
        const double b = a <= g.ring_w13 ? g.aisle + (a - g.aisle) * (r - g.aisle) / (g.ring_w13 - g.aisle) : a - (g.ring_w13 - r);
        return v > 0 ? b : -b;
    };
    return { float(f(x)), p[1], float(f(z)) };
}
// One row of the far crowd's seats as text: each of its four corners as x, z
// and height.
std::string row_text(const std::array<P3, 4>& c) {             // (x z height a corner, WWE '13's units / 10, as part 21201)
    std::string o;
    char b[64];
    for (size_t i = 0; i < 4; i++) {
        std::snprintf(b, sizeof b, "%s%.9g %.9g %.9g", i ? "  " : "", c[i][0] / 10.0, c[i][2] / 10.0, -c[i][1] / 10.0);
        o += b;
    }
    return o + "\n";
}
// Where a point lies within a block of seats, as (u, v) counted in seats
// along the row and up the rows at the given densities.
std::array<double, 2> seat_uv(const std::array<P3, 4>& c, const P3& p, const std::array<double, 2>& dens) {
    double rx = c[1][0] - c[0][0], rz = c[1][2] - c[0][2];
    const double rl = std::sqrt(rx * rx + rz * rz);
    rx = rx / rl; rz = rz / rl;
    P3 d = { c[2][0] - c[0][0], c[2][1] - c[0][1], c[2][2] - c[0][2] };
    const double a = d[0] * rx + d[2] * rz;
    d = { d[0] - a * rx, d[1], d[2] - a * rz };
    const double dl = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    const P3 w = { p[0] - c[0][0], p[1] - c[0][1], p[2] - c[0][2] };
    const double u = (w[0] * rx + w[2] * rz) / dens[0];
    const double v = dl != 0 ? ((w[0] * d[0] + w[1] * d[1] + w[2] * d[2]) / dl) / dens[1] : 0.0;
    return { u, v };
}

}  // namespace

// Unpacks a "BPE " (byte pair encoded) block. Returns false if the data isn't
// one or is damaged.
bool bpe_unpack(const uint8_t* d, size_t n, std::vector<uint8_t>& out) {
    out.clear();
    if (n < 16 || std::memcmp(d, "BPE ", 4)) return false;
    const uint32_t packed = le32(d + 8), size = le32(d + 12);
    size_t p = 16;
    const size_t end = std::min(n, p + packed);
    uint8_t left[256], right[256] = {};
    std::vector<uint8_t> stack;
    while (p < end && out.size() < size) {
        for (int i = 0; i < 256; i++) left[i] = uint8_t(i);
        int c = 0;
        while (true) {
            if (p >= n) return false;
            int count = d[p++];
            if (count > 127) { c += count - 127; count = 0; }
            if (c == 256) break;
            if (c > 256) return false;
            for (int k = 0; k <= count; k++) {
                if (p >= n || c >= 256) return false;
                left[c] = d[p++];
                if (c != left[c]) { if (p >= n) return false; right[c] = d[p++]; }
                c++;
            }
            if (c == 256) break;
        }
        if (p + 2 > n) return false;
        const size_t len = size_t(d[p]) | size_t(d[p + 1]) << 8;
        p += 2;
        for (size_t k = 0; k < len && p + k < n; k++) {
            stack.push_back(d[p + k]);
            while (!stack.empty()) {
                const uint8_t x = stack.back(); stack.pop_back();
                if (x == left[x]) out.push_back(x);
                else { stack.push_back(right[x]); stack.push_back(left[x]); }
            }
        }
        p += len;
    }
    return true;
}

// The offset and size of every entry in a pack with the given tag and name.
std::vector<std::pair<size_t, size_t>> pack_entries(const std::vector<uint8_t>& b, const std::string& tag, const std::string& name) {
    std::vector<std::pair<size_t, size_t>> out;
    for (const Entry& e : epac(b)) if (e.tag == tag && e.name == name) out.push_back({ e.off, e.size });
    return out;
}
// The numbered parts of a PACH container (the public form of pach()).
std::vector<std::pair<uint32_t, std::vector<uint8_t>>> pach_parts(const std::vector<uint8_t>& b) { return pach(b); }

// Decodes every picture of a texture list by name. Returns false if the data
// isn't a texture list or is cut short.
bool texlist_pictures(const std::vector<uint8_t>& d, std::map<std::string, Picture>& out) {
    out.clear();
    if (!is_texlist(d)) return false;
    std::map<std::string, Pic> pics;
    try { take_pictures(d, pics); } catch (const Short&) { return false; }
    for (auto& [name, p] : pics) out[name] = Picture{ p.w, p.h, std::move(p.rgba) };
    return true;
}

// The triangles of a rigid model part with their points and texture
// coordinates. Returns false if the part isn't a readable model or has none.
bool rigid_triangles(const std::vector<uint8_t>& part, std::vector<std::array<float, 3>>& points, std::vector<RigidTri>& tris) {
    std::vector<Mesh> ms;
    std::vector<std::string> names;
    points.clear(); tris.clear();
    if (!read_yobj(part, ms, names) || ms.empty() || ms[0].uv.empty()) return false;
    const Mesh& m = ms[0];
    points = m.pos;
    for (const Tri& t : m.tris) {
        RigidTri o{};
        for (int c = 0; c < 3; c++) {
            const uint16_t p = t.v[c][0], u = t.v[c][2];
            if (p >= m.pos.size() || u >= m.uv.size()) return false;
            o.v[c] = int(p); o.s[c] = m.uv[u][0]; o.t[c] = m.uv[u][1];
        }
        tris.push_back(o);
    }
    return !tris.empty();
}

// Decodes the pictures of a named stage in the arena pack. why says what was
// wrong when it fails.
bool stage_pictures(const std::vector<uint8_t>& bg, const std::string& stage, std::map<std::string, Picture>& out, std::string& why) {
    out.clear();
    std::optional<Entry> st;
    for (const Entry& e : epac(bg)) if (e.tag == "STG" && e.name == stage) st = e;     // (the last entry of that name: make_picture's)
    if (!st || st->off >= bg.size()) { why = "the arena pack has no stage " + stage; return false; }
    std::map<std::string, Pic> pics;
    try {
        for (auto& [id, raw] : pach(slice(bg, st->off, st->size))) {
            Bytes d;
            if (raw.size() >= 4 && !std::memcmp(raw.data(), "BPE ", 4)) { if (!bpe_unpack(raw.data(), raw.size(), d)) d.clear(); }
            else d = std::move(raw);
            if (is_texlist(d)) take_pictures(d, pics);
        }
    } catch (const Short&) { why = "stage " + stage + "'s texture list runs past its end"; return false; }
    for (auto& [name, p] : pics) out[name] = Picture{ p.w, p.h, std::move(p.rgba) };
    if (out.empty()) { why = "stage " + stage + " has no pictures"; return false; }
    return true;
}

// (wwe13crowd 2026-12-01) WWE '13's own rules, from its program (arena_pack.py stage_rules): each number is the immediate of an
// instruction of its stage loader / barricade, whose other bits are checked to be that instruction's.
bool stage_rules(const std::vector<uint8_t>& dol, StageRules& out, std::string& why) {
    auto at = [&](uint32_t a, uint32_t n) -> const uint8_t* {       // (a DOL's 18 sections: offsets, addresses, sizes)
        if (dol.size() < 0xD8) return nullptr;
        for (int i = 0; i < 18; i++) {
            const uint32_t off = be32(dol, 4 * i), ad = be32(dol, 0x48 + 4 * i), sz = be32(dol, 0x90 + 4 * i);
            if (sz && ad <= a && uint64_t(a) + n <= uint64_t(ad) + sz && uint64_t(off) + (a - ad) + n <= dol.size()) return dol.data() + off + (a - ad);
        }
        return nullptr;
    };
    bool ok = true;
    auto imm = [&](uint32_t a, uint32_t top) -> uint32_t {
        const uint8_t* p = at(a, 4);
        const uint32_t w = p ? uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3] : 0;
        if (!p || w >> 16 != top) { ok = false; return 0; }
        return w & 0xFFFF;
    };
    out = StageRules{};
    out.models_end = imm(0x8013997C, 0x281E);                                 // cmplwi r30, N: the stage loader's parts 0 .. N-1
    const uint32_t base = imm(0x80139B90, 0x9363);                            // stw r27, base(r3): the stage's model array
    const uint32_t c = imm(0x80139EC0, 0x835C), e = imm(0x80139EC4, 0x833C);   // lwz r26 / r25: model[190 + i], model[194 + i]
    const uint32_t hi = imm(0x80139EA8, 0x3FA0), lo = imm(0x80139EB0, 0x3BBD); // lis r29 / addi r29, r29: the places' table
    const uint32_t n = imm(0x80139F04, 0x2C1B), stride = imm(0x80139F08, 0x3BFF);
    if (ok && c >= base && e >= base) {
        out.corner_first = (c - base) / 4; out.sign_first = (e - base) / 4;
        const uint32_t table = (hi << 16) + uint32_t(int32_t(int16_t(uint16_t(lo))));
        for (uint32_t i = 0; i < n; i++) {
            const uint8_t* p = at(table + stride * i, 12);
            if (!p) { why = "main.dol has no barricade table"; return false; }
            std::array<float, 3> v;
            for (int k = 0; k < 3; k++) { const uint32_t u = uint32_t(p[4 * k]) << 24 | uint32_t(p[4 * k + 1]) << 16 | uint32_t(p[4 * k + 2]) << 8 | p[4 * k + 3]; std::memcpy(&v[size_t(k)], &u, 4); }
            out.corners.push_back(v);
        }
        out.known = true;
        return true;
    }
    // WWE '12 (USA, SW6E78): stage loader cmplwi r30, 0xC0 at 0x801476E4 (parts 0..191; curved barricade corners are baked directly into pid 2).
    ok = true;
    out = StageRules{};
    const uint32_t w12_end = imm(0x801476E4, 0x281E);
    const uint32_t w12_end2 = imm(0x80147C30, 0x281E);
    if (ok && w12_end == 192 && w12_end2 == 192) {
        out.models_end = w12_end;
        out.known = true;
        return true;
    }
    why = "main.dol isn't WWE '13 or WWE '12's program (its stage loader)";
    return false;
}

// (wwe13crowd, the stage's own light, 2026-12-01; arena_pack.py light_rules) Each number is read from the player's main.dol: the
// immediate of the instruction that uses it, the instruction's other bits checked; a float is its SDA2 constant (r2, set at
// 8000428C / 80004290, plus the lfs's offset).
bool light_rules(const std::vector<uint8_t>& dol, LightRules& out, std::string& why) {
    auto at = [&](uint32_t a, uint32_t n) -> const uint8_t* {
        if (dol.size() < 0xD8) return nullptr;
        for (int i = 0; i < 18; i++) {
            const uint32_t off = be32(dol, 4 * i), ad = be32(dol, 0x48 + 4 * i), sz = be32(dol, 0x90 + 4 * i);
            if (sz && ad <= a && uint64_t(a) + n <= uint64_t(ad) + sz && uint64_t(off) + (a - ad) + n <= dol.size()) return dol.data() + off + (a - ad);
        }
        return nullptr;
    };
    bool ok = true;
    auto word = [&](uint32_t a) -> uint32_t { const uint8_t* p = at(a, 4); if (!p) { ok = false; return 0; } return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; };
    auto imm = [&](uint32_t a, uint32_t top) -> uint32_t { const uint32_t w = word(a); if (w >> 16 != top) { ok = false; return 0; } return w & 0xFFFF; };
    const uint32_t r2 = imm(0x8000428C, 0x3C40) << 16 | imm(0x80004290, 0x6042);           // lis r2 / ori r2, r2: the SDA2 base
    auto sda = [&](uint32_t a, uint32_t top) -> float {                                     // lfs fN, d(r2): its constant
        const uint32_t d = imm(a, top);
        const uint32_t v = word(r2 + uint32_t(int32_t(int16_t(uint16_t(d)))));
        float f; std::memcpy(&f, &v, 4); return f;
    };
    out = LightRules{};
    out.node_base = uint32_t((int32_t(int16_t(uint16_t(imm(0x80741284, 0x3FBE)))) << 16) + int32_t(int16_t(uint16_t(imm(0x8074128C, 0x3BBD)))));
    uint32_t col0 = imm(0x8070A980, 0xC023), amb = imm(0x8070AA14, 0xC003);                 // lfs f1, 0x80(r3) / lfs f0, 0xB0(r3): slots
    out.count = imm(0x8070A9FC, 0x2C1B);                                                    // cmpwi r27, 3: the lights
    uint32_t dx = imm(0x8070A928, 0xC3A4), dy = imm(0x8070A944, 0xC3A5), dz = imm(0x8070A95C, 0xC3A5);
    out.other_light = imm(0x806F2A94, 0x2819);                                              // cmplwi r25, 1
    out.scale_one = sda(0x806F2AC0, 0xC022);                                                // lfs f1, -0x73C(r2): 255
    out.scale_two = sda(0x806F2AC8, 0xC022);                                                // lfs f1, -0x718(r2): 510
    out.clamp = sda(0x806F29CC, 0xC3E2);                                                    // lfs f31, -0x73C(r2): 255
    out.flip = sda(0x806F299C, 0xC382);                                                     // lfs f28, -0x720(r2): -1
    out.dist = sda(0x806F29AC, 0xC3A2);                                                     // lfs f29, -0x71C(r2): -1e6
    out.amb_mul = sda(0x806F2D78, 0xC022);                                                  // lfs f1, -0x714(r2): 2
    out.amb_unit = sda(0x806E7E30, 0xC002);                                                 // lfs f0, -0x788(r2): 255
    if (!ok || col0 < 0x40 || (col0 - 0x40) % 0x10 || amb < 0x40 || (amb - 0x40) % 0x10 || dx != 0xC0 || dy != 0xD0 || dz != 0xE0 || !out.count || out.count > 3) {
        // Fallback: WWE '12 (USA, SW6E78) stage light rules.
        ok = true;
        out = LightRules{};
        const uint32_t r2_12 = imm(0x8000428C, 0x3C40) << 16 | imm(0x80004290, 0x6042);
        auto sda12 = [&](uint32_t a, uint32_t top) -> float {
            const uint32_t d = imm(a, top);
            const uint32_t v = word(r2_12 + uint32_t(int32_t(int16_t(uint16_t(d)))));
            float f; std::memcpy(&f, &v, 4); return f;
        };
        out.node_base = uint32_t((int32_t(int16_t(uint16_t(imm(0x8070A940, 0x3FBE)))) << 16) + int32_t(int16_t(uint16_t(imm(0x8070A948, 0x3BBD)))));
        col0 = imm(0x806D151C, 0xC023); amb = imm(0x806D15B0, 0xC003);
        out.count = imm(0x806D1598, 0x2C1B);
        dx = imm(0x806D14C4, 0xC3A4); dy = imm(0x806D14E0, 0xC3A5); dz = imm(0x806D14F8, 0xC3A5);
        out.other_light = imm(0x806B9220, 0x2819);
        out.scale_one = sda12(0x806B924C, 0xC022);
        out.scale_two = sda12(0x806B9254, 0xC022);
        out.clamp = sda12(0x806B9158, 0xC3E2);
        out.flip = sda12(0x806B9128, 0xC382);
        out.dist = sda12(0x806B9138, 0xC3A2);
        out.amb_mul = sda12(0x806B9504, 0xC022);
        out.amb_unit = sda12(0x806AE358, 0xC002);
        if (!ok || col0 < 0x40 || (col0 - 0x40) % 0x10 || amb < 0x40 || (amb - 0x40) % 0x10 || dx != 0xC0 || dy != 0xD0 || dz != 0xE0 || !out.count || out.count > 3) {
            why = "main.dol isn't WWE '13 or WWE '12's program (its stage light)"; return false;
        }
    }
    out.first_slot = (col0 - 0x40) / 0x10; out.amb_slot = (amb - 0x40) / 0x10;            // (slot k's colour at +0x40 + 0x10 k)
    out.known = true;
    return true;
}

namespace {
// The stage's light model (part 30000; wwe13_stands.cpp read_light has its layout): each node's standing colour (its YANM's colour
// track, kind 1, id 0x72F8C451) and its turn (its kind 33 track, id 0x5CF4BFA7: two key lists of (u32 value, u32 frame); the
// first a turn about x, 0x80000000 a half turn -- measured: 44500's 0x20000000 is the block's direction (0, 0.7071, 0.7071) in
// WWE '13 -- the second never set on the disc). A node whose colour or turn changes over its keys isn't ported: refused.
struct LightNode { bool col = false, turn = false; float rgb[3] = { 0, 0, 0 }; int32_t ax = 0; };
// Reads the stage's light model: each light node's colour and direction by
// name. A light that changes colour or turns over time is refused, with the
// reason, since that isn't carried over.
bool light_model(const Bytes& m, std::map<std::string, LightNode>& out, std::string& why) {
    try {
        const uint32_t dir = be32(m, 8), mot = be32(m, 12);
        const uint32_t n = be16(m, int64_t(dir) + 2);
        for (uint32_t i = 0; i < n; i++) {
            const int64_t nd = int64_t(dir) + 0x28 * (1 + int64_t(i));
            const Bytes nm = slice(m, size_t(nd + 4), 0x20);
            const std::string name(nm.begin(), std::find(nm.begin(), nm.end(), uint8_t(0)));
            const int64_t y = int64_t(mot) + be32(m, int64_t(dir) + 0x28 * (int64_t(n) + 1) + 0x28 * int64_t(i) + 0x24);
            if (be32(m, y) != 0x59414E4Du) continue;                                     // ("YANM")
            LightNode L;
            const uint32_t tracks = be16(m, y + 10);
            int64_t t = y + 0x10;
            for (uint32_t k = 0; k < tracks; k++) {
                const uint32_t size = be32(m, t) & 0xFFFFFFu, kind = be8(m, t), id = be32(m, t + 4);
                auto keys = [&](int list, std::vector<uint32_t>& v) {
                    const int64_t ko = y + 8 + be32(m, t + 8 + 8 * list), kc = be32(m, t + 12 + 8 * list);
                    for (int64_t q = 0; q < kc; q++) v.push_back(be32(m, ko + 8 * q));
                };
                if (kind == 1 && id == 0x72F8C451u && size == 0x20) {
                    std::vector<uint32_t> v; keys(0, v);
                    for (uint32_t x : v) if (x) { why = "light " + name + " changes its colour: not ported"; return false; }
                    for (int c = 0; c < 3; c++) L.rgb[c] = bef(m, t + 0x14 + 4 * c);
                    L.col = true;
                } else if (kind == 33 && id == 0x5CF4BFA7u && size == 0x28) {
                    std::vector<uint32_t> a, b; keys(0, a); keys(1, b);
                    for (uint32_t x : a) if (x != a[0]) { why = "light " + name + " turns: not ported"; return false; }
                    for (uint32_t x : b) if (x) { why = "light " + name + " has a second turn: not ported"; return false; }
                    L.ax = a.empty() ? 0 : int32_t(a[0]);
                    L.turn = true;
                }
                if (!size) break;
                t += size;
            }
            out[name] = L;
        }
    } catch (const Short&) { why = "the stage's light model runs past its end"; return false; }
    return true;
}
// The ambient register WWE '13 makes of a colour (0..1): x amb_unit (806E7E30), x amb_mul, clamped and truncated (806F28A0)
uint32_t amb_of(const LightRules& L, const float rgb[3]) {
    uint32_t v = 0;
    for (int c = 0; c < 3; c++) {
        const float u = float(float(rgb[c] * L.amb_unit) * L.amb_mul);
        v |= uint32_t(u >= L.clamp ? 255 : int(u)) << (16 - 8 * c);
    }
    return v;
}
// The part's l(n) from part 50001's line ("20 n l(44601)"): n, or 0
// (the line's words as part_flags splits them; the first "l(n)" word's n, its digits)
std::map<uint32_t, uint32_t> part_lights(const Bytes& text) {
    std::map<uint32_t, uint32_t> out;
    size_t at = 0;
    while (at < text.size()) {
        size_t end = at;
        while (end < text.size() && text[end] != '\n') end++;
        std::vector<std::string> w;
        std::string cur;
        for (size_t k = at; k < end; k++) {
            const uint8_t u = text[k];
            if (u == ' ' || (u >= 0x09 && u <= 0x0D) || (u >= 0x1C && u <= 0x1F) || u == 0x85 || u == 0xA0) { if (!cur.empty()) { w.push_back(cur); cur.clear(); } }
            else cur += char(u);
        }
        if (!cur.empty()) w.push_back(cur);
        at = end + 1;
        if (w.empty() || !std::all_of(w[0].begin(), w[0].end(), [](char c) { return c >= '0' && c <= '9'; })) continue;
        for (size_t k = 1; k < w.size(); k++) {
            if (w[k].size() < 3 || w[k][0] != 'l' || w[k][1] != '(') continue;
            uint32_t n = 0; size_t q = 2;
            while (q < w[k].size() && w[k][q] >= '0' && w[k][q] <= '9') n = n * 10 + uint32_t(w[k][q++] - '0');
            out[uint32_t(std::stoul(w[0]))] = n;
            break;
        }
    }
    return out;
}
}  // namespace

// ---- the ring (wwe13crowd step 9; tools/wwe13/ring.py, its twin, has the whole story; docs/WWE13.md "WWE '13's ring on No
// Mercy's") ------------------------------------------------------------------------------------------------------------------
// (ring_rules) each number read from the player's main.dol: the immediate of the instruction that uses it, the rest of the
// instruction checked, or the SDA2 constant / table the code loads.
bool ring_rules(const std::vector<uint8_t>& dol, RingRules& out, std::string& why) {
    auto at = [&](uint32_t a, uint32_t n) -> const uint8_t* {
        if (dol.size() < 0xD8) return nullptr;
        for (int i = 0; i < 18; i++) {
            const uint32_t off = be32(dol, 4 * i), ad = be32(dol, 0x48 + 4 * i), sz = be32(dol, 0x90 + 4 * i);
            if (sz && ad <= a && uint64_t(a) + n <= uint64_t(ad) + sz && uint64_t(off) + (a - ad) + n <= dol.size()) return dol.data() + off + (a - ad);
        }
        return nullptr;
    };
    bool ok = true;
    auto word = [&](uint32_t a) -> uint32_t { const uint8_t* p = at(a, 4); if (!p) { ok = false; return 0; } return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; };
    auto imm = [&](uint32_t a, uint32_t top) -> uint32_t { const uint32_t w = word(a); if (w >> 16 != top) { ok = false; return 0; } return w & 0xFFFF; };
    auto s16 = [](uint32_t v) { return int32_t(int16_t(uint16_t(v))); };
    auto flt = [&](uint32_t a) { const uint32_t v = word(a); float f; std::memcpy(&f, &v, 4); return f; };
    const uint32_t r2 = imm(0x8000428C, 0x3C40) << 16 | imm(0x80004290, 0x6042);
    auto sda = [&](uint32_t a, uint32_t top) { return flt(r2 + uint32_t(s16(imm(a, top)))); };
    auto table = [&](uint32_t hi_at, uint32_t hi_top, uint32_t lo_at, uint32_t lo_top) { return (imm(hi_at, hi_top) << 16) + uint32_t(s16(imm(lo_at, lo_top))); };
    out = RingRules{};
    out.rope = imm(0x8013F8E4, 0x3880); out.link = imm(0x8013FA14, 0x3880); out.pad = imm(0x8013FB44, 0x3880);   // li r4, part
    out.mat = imm(0x8013FCCC, 0x3880); out.post = imm(0x8013FD10, 0x3880);
    static const uint32_t apron_at[4][2] = { { 0x8013FD9C, 0x8013FDD4 }, { 0x8013FDE4, 0x8013FE1C }, { 0x8013FE2C, 0x8013FE64 }, { 0x8013FE74, 0x8013FEAC } };
    bool seen[4] = { false, false, false, false };
    for (const auto& pa : apron_at) {
        const uint32_t side = imm(pa[1], 0x3880);                                          // li r4, side (801404D4)
        if (side >= 4 || seen[side]) { ok = false; break; }
        seen[side] = true; out.aprons[side] = imm(pa[0], 0x3880);
    }
    const uint32_t n = imm(0x800D1D38, 0x2C16);                                            // cmpwi r22, 4: the corners
    out.ropes = imm(0x800D1D28, 0x2C15);                                                   // cmpwi r21, 3: a corner's ropes
    const uint32_t posts = table(0x800D1A94, 0x3FC0, 0x800D1AA4, 0x3BDE), pstride = imm(0x800D1D40, 0x3A73);
    const uint32_t turns = table(0x800D1A90, 0x3FA0, 0x800D1A9C, 0x3BBD), tstride = imm(0x800D1D34, 0x3A52);
    out.turn = sda(0x800D1AA0, 0xC3E2);                                                    // lfs f31: a quarter turn
    out.pad_step = sda(0x800D1D90, 0xC022); out.pad_base = sda(0x800D1D98, 0xC002);
    out.rope_y = sda(0x800CFCD4, 0xC022); out.rope_dy = sda(0x800CFCCC, 0xC022); out.rope_corner = sda(0x800CFCDC, 0xC022);
    const uint32_t places = table(0x800D4820, 0x3C80, 0x800D4828, 0x3884);
    const uint32_t words = imm(0x800D4824, 0x3800);                                         // li r0, 8: word pairs copied
    out.apron_turn = sda(0x800D48E4, 0xC3E2);
    out.link_rope_bone = imm(0x800D1C48, 0x3863) / 0x40; out.link_post_bone = imm(0x800D1BFC, 0x3863) / 0x40;   // addi r3, r3, 0x40 bone
    out.pad_bone = imm(0x800D1CE4, 0x3863) / 0x40;
    if (ok && n == 4 && out.ropes == 3 && words == 8) {
        for (uint32_t i = 0; i < n; i++) {
            out.posts.push_back({ flt(posts + pstride * i), flt(posts + pstride * i + 4), flt(posts + pstride * i + 8) });
            out.turns.push_back(flt(turns + tstride * i));
        }
        for (uint32_t i = 0; i < 4; i++) out.apron_places[i] = { flt(places + 16 * i), flt(places + 16 * i + 4), flt(places + 16 * i + 8) };
        if (ok) { out.known = true; return true; }
    }
    // Fallback: WWE '12 (USA, SW6E78) ring rules.
    ok = true;
    out = RingRules{};
    const uint32_t r2_12 = imm(0x8000428C, 0x3C40) << 16 | imm(0x80004290, 0x6042);
    auto sda12 = [&](uint32_t a, uint32_t top) { return flt(r2_12 + uint32_t(s16(imm(a, top)))); };
    out.rope = imm(0x80149D4C, 0x3880); out.link = imm(0x80149E6C, 0x3880); out.pad = imm(0x80149F8C, 0x3880);
    out.mat = imm(0x8014A0FC, 0x3880); out.post = imm(0x8014A13C, 0x3880);
    static const uint32_t apron_at12[4][2] = { { 0x8014A1C0, 0x8014A1F4 }, { 0x8014A204, 0x8014A238 }, { 0x8014A248, 0x8014A27C }, { 0x8014A28C, 0x8014A2C0 } };
    bool seen12[4] = { false, false, false, false };
    for (const auto& pa : apron_at12) {
        const uint32_t side = imm(pa[1], 0x3880);
        if (side >= 4 || seen12[side]) { ok = false; break; }
        seen12[side] = true; out.aprons[side] = imm(pa[0], 0x3880);
    }
    out.ropes = 3;
    out.rope_dy = sda12(0x800CF330, 0xC022);
    out.rope_y = sda12(0x800CF338, 0xC022);
    out.rope_corner = sda12(0x800CBA28, 0xC002);
    out.apron_turn = sda12(0x800D46BC, 0xC3E2);
    out.turn = out.apron_turn;
    out.pad_step = out.apron_turn;
    // WWE '12 models pid 964 axis-aligned along +X (0 deg) and rotates by turns[c] (0x8081B770: -45/+45/+135/-135 deg);
    // setting pad_base = turns[2] (+3*pi/4) makes pad_step*((c+1)%4) + pad_base + turn == turns[c] for all 4 corners.
    out.pad_base = flt(0x8081B778u);
    // WWE '12 pid 952 has bone 0 ("root") at the rope hook end and bone 1 ("bone01") at the ring post end.
    out.link_rope_bone = 0; out.link_post_bone = 1; out.pad_bone = 0;
    const uint32_t places12 = (imm(0x800D45A0, 0x3F20) << 16) + uint32_t(s16(imm(0x800D45A4, 0x8759)));
    for (uint32_t i = 0; i < 4; i++) {
        out.posts.push_back({ flt(0x8081B6F0u + 16 * i), flt(0x8081B6F0u + 16 * i + 4), flt(0x8081B6F0u + 16 * i + 8) });
        out.turns.push_back(flt(0x8081B770u + 4 * i));
        out.apron_places[i] = { flt(places12 + 16 * i), flt(places12 + 16 * i + 4), flt(places12 + 16 * i + 8) };
    }
    if (!ok) { why = "main.dol isn't WWE '13 or WWE '12's program (its ring)"; return false; }
    out.known = true;
    return true;
}

namespace {
// A ring point as the pieces file has it: No Mercy's world, its picture's s / t, its normal (the ring's channel takes its material
// from a register: white).
struct RingPt { double x, y, z, s, t, nx, ny, nz; };
using RingTri = std::array<RingPt, 3>;
struct RingOut { uint32_t piece; std::string picture; std::vector<RingTri> tris; };
// A point (x, z) turned about the vertical axis by an angle.
std::pair<double, double> turn_y(double a, double x, double z) { const double c = std::cos(a), s = std::sin(a); return { x * c + z * s, -x * s + z * c }; }
struct Bone { std::array<float, 3> t, r; int32_t parent; };
// Reads a YOBJ model's bones: parent, position and rotation of each.
std::vector<Bone> yobj_bones(const Bytes& d) {
    static const char kY[4] = { 'Y', 'O', 'B', 'J' };
    const auto it = std::search(d.begin(), d.end(), kY, kY + 4);
    std::vector<Bone> out;
    if (it == d.end()) return out;
    const int64_t B = int64_t(it - d.begin()) + 8;
    const uint32_t nb = be32(d, B + 8), at = be32(d, B + 12);
    for (uint32_t i = 0; i < nb; i++) {
        const int64_t b = B + at + 80 * int64_t(i);
        out.push_back({ { bef(d, b + 16), bef(d, b + 20), bef(d, b + 24) }, { bef(d, b + 32), bef(d, b + 36), bef(d, b + 40) }, int32_t(be32(d, b + 48)) });
    }
    return out;
}
// (maker 17) YOBJ rigid-bone transforms for unskinned stage meshes: local = R_xyz(r) + t (row-vector Rx*Ry*Rz matching
// wwe13_motion.cpp:245), chained world[b] = local[b] * world[parent]; applied to m.pos and m.nrm before place / ring_fit / bounds.
using Mat4 = std::array<std::array<double, 4>, 4>;
// The product of two 4x4 matrices.
Mat4 mat_mul(const Mat4& a, const Mat4& b) {
    Mat4 o{};
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 4; j++) {
            double s = 0.0;
            for (int k = 0; k < 4; k++) s += a[size_t(i)][size_t(k)] * b[size_t(k)][size_t(j)];
            o[size_t(i)][size_t(j)] = s;
        }
    return o;
}
// A bone's local matrix from its rotation angles and position.
Mat4 bone_local(const Bone& b) {
    const double sx = std::sin(double(b.r[0])), cx = std::cos(double(b.r[0]));
    const double sy = std::sin(double(b.r[1])), cy = std::cos(double(b.r[1]));
    const double sz = std::sin(double(b.r[2])), cz = std::cos(double(b.r[2]));
    return {{
        { cz * cy, sz * cy, -sy, 0.0 },
        { cz * sy * sx - sz * cx, sz * sy * sx + cz * cx, sx * cy, 0.0 },
        { cz * sy * cx + sz * sx, sz * sy * cx - cz * sx, cx * cy, 0.0 },
        { double(b.t[0]), double(b.t[1]), double(b.t[2]), 1.0 }
    }};
}
// Moves each rigid mesh of a model to where its bone puts it, working out
// every bone's world matrix from its parents (a bone chain that loops back on
// itself is given the identity).
void apply_rigid_bones(const Bytes& d, std::vector<Mesh>& meshes) {
    std::vector<Bone> bones;
    try { bones = yobj_bones(d); } catch (const Short&) { return; }
    if (bones.empty()) return;
    const size_t n = bones.size();
    std::vector<Mat4> world(n);
    std::vector<int> state(n, 0);          // (0 unvisited, 1 visiting, 2 done)
    std::vector<bool> is_id(n, true);
    std::function<void(size_t)> build = [&](size_t i) {
        if (state[i] == 2) return;
        if (state[i] == 1) { world[i] = {{{1,0,0,0},{0,1,0,0},{0,0,1,0},{0,0,0,1}}}; is_id[i] = true; return; }
        state[i] = 1;
        const Bone& b = bones[i];
        const bool local_nz = b.t[0] != 0.0f || b.t[1] != 0.0f || b.t[2] != 0.0f || b.r[0] != 0.0f || b.r[1] != 0.0f || b.r[2] != 0.0f;
        Mat4 M = bone_local(b);
        bool id = !local_nz;
        if (b.parent >= 0 && size_t(b.parent) < n && size_t(b.parent) != i) {
            build(size_t(b.parent));
            if (!is_id[size_t(b.parent)]) { M = mat_mul(M, world[size_t(b.parent)]); id = false; }
        }
        world[i] = M; is_id[i] = id; state[i] = 2;
    };
    for (size_t i = 0; i < n; i++) build(i);
    for (Mesh& m : meshes) {
        if (m.skinned || m.bone >= n || is_id[m.bone]) continue;
        const Mat4& M = world[m.bone];
        for (auto& p : m.pos) {
            const double x = p[0], y = p[1], z = p[2];
            p = { float(x * M[0][0] + y * M[1][0] + z * M[2][0] + M[3][0]),
                  float(x * M[0][1] + y * M[1][1] + z * M[2][1] + M[3][1]),
                  float(x * M[0][2] + y * M[1][2] + z * M[2][2] + M[3][2]) };
        }
        for (auto& nm : m.nrm) {
            const double x = nm[0], y = nm[1], z = nm[2];
            nm = { float(x * M[0][0] + y * M[1][0] + z * M[2][0]),
                   float(x * M[0][1] + y * M[1][1] + z * M[2][1]),
                   float(x * M[0][2] + y * M[1][2] + z * M[2][2]) };
        }
    }
}

// (a bone's bind place: its parents' places added -- the ring's bones turn only about y, and only a bone with no turned parent)
bool bone_place(const std::vector<Bone>& bones, int i, std::array<double, 3>& p) {
    p = { 0.0, 0.0, 0.0 };
    if (i < 0 || size_t(i) >= bones.size()) return false;
    while (i >= 0) {
        if (size_t(i) >= bones.size()) return false;
        const Bone& b = bones[size_t(i)];
        const bool parent_turns = b.parent >= 0 && size_t(b.parent) < bones.size() &&
                                  (bones[size_t(b.parent)].r[0] != 0.0f || bones[size_t(b.parent)].r[1] != 0.0f || bones[size_t(b.parent)].r[2] != 0.0f);
        if (b.r[0] != 0.0f || b.r[2] != 0.0f || (b.r[1] != 0.0f && parent_turns)) return false;
        for (int c = 0; c < 3; c++) p[size_t(c)] += double(b.t[size_t(c)]);
        i = b.parent;
    }
    return true;
}
// The ring's height map: WWE '13's height above the floor onto No Mercy's -- knots from the floor up (the floor, the mat, the
// three ropes), the true scale (above) past the top rope.
struct Knots { std::vector<std::pair<double, double>> k; double above = 1.0; };
// Maps a height through a piecewise-linear table of knots; beyond the last
// knot it carries on at the table's final slope.
double vmap(double h, const Knots& K) {
    const auto& k = K.k;
    if (h <= k[0].first) return k[0].second + (h - k[0].first) * (k[1].second - k[0].second) / (k[1].first - k[0].first);
    for (size_t i = 0; i + 1 < k.size(); i++)
        if (h <= k[i + 1].first) return k[i].second + (h - k[i].first) * (k[i + 1].second - k[i].second) / (k[i + 1].first - k[i].first);
    return k.back().second + (h - k.back().first) * K.above;
}

// Makes the ring from the stage's ring parts: mat, aprons, posts, turnbuckles
// and ropes, re-shaped to the game's ring by the ring rules, lit with the
// stage's lights, and grouped by piece and picture. Also reports the rope
// colours. why says what was missing or malformed when it fails.
bool make_ring(const std::map<uint32_t, const Bytes*>& parts, const std::map<std::string, Pic>& pics, const RingRules& R,
               const Recipe::RingArt& NM, double scale, uint32_t amb, const std::array<uint32_t, 3>& lcol,
               const std::array<std::array<float, 3>, 3>& lpos, uint32_t nlights, std::vector<RingOut>& out, RopeColours& ropes,
               std::array<std::array<int, 3>, 3>& centres, std::string& why) {
    out.clear();
    std::vector<uint32_t> need = { R.mat, R.post, R.pad, R.link, R.rope };
    for (uint32_t a : R.aprons) need.push_back(a);
    for (uint32_t p : need) if (!parts.count(p)) { why = "the stage has no ring part " + std::to_string(p); return false; }
    auto put = [&](uint32_t piece, const std::string& name, const RingTri& t) {
        for (auto& o : out) if (o.piece == piece && o.picture == name) { o.tris.push_back(t); return; }
        out.push_back({ piece, name, { t } });
    };
    auto tex_of = [](const std::vector<std::string>& names, int t) { if (t < 0 || size_t(t) >= names.size()) return std::string(); std::string s = names[size_t(t)]; return s.substr(0, s.find('.')); };
    auto read = [&](uint32_t pid, std::vector<Mesh>& ms, std::vector<std::string>& names) {
        if (!read_yobj(*parts.at(pid), ms, names)) { why = "ring part " + std::to_string(pid) + " isn't a model"; return false; }
        return true;
    };
    // (each triangle: a point's place and normal from place(), its uv the strip entry's)
    using Place = std::function<void(const Mesh&, uint16_t, RingPt&)>;
    auto tris = [&](uint32_t piece, const Mesh& m, const std::vector<std::string>& names, const Place& place) {
        for (const Tri& t : m.tris) {
            const std::string nm = tex_of(names, t.tex);
            if (!pics.count(nm)) continue;
            RingTri tri;
            for (int k = 0; k < 3; k++) {
                const uint16_t pi = t.v[k][0], ui = t.v[k][2];
                if (pi >= m.pos.size() || pi >= m.nrm.size() || ui >= m.uv.size()) { why = "a ring part's strip runs past its points"; return false; }
                place(m, pi, tri[size_t(k)]);
                tri[size_t(k)].s = m.uv[ui][0]; tri[size_t(k)].t = m.uv[ui][1];
            }
            put(piece, nm, tri);
        }
        return true;
    };
    std::vector<Mesh> ms;
    std::vector<std::string> names;
    // the mat: its top's height and its edge, from its own mesh (the points its triangles use)
    if (!read(R.mat, ms, names)) return false;
    double mat_w = 0.0, mat_h = 0.0;
    bool any = false;
    for (const Mesh& m : ms)
        for (const Tri& t : m.tris)
            for (int k = 0; k < 3; k++) {
                if (t.v[k][0] >= m.pos.size()) { why = "the mat's strip runs past its points"; return false; }
                const auto& q = m.pos[t.v[k][0]];
                const double e = std::max(std::fabs(double(q[0])), std::fabs(double(q[2])));
                if (!any || e > mat_w) mat_w = e;
                if (!any || -double(q[1]) > mat_h) mat_h = -double(q[1]);
                any = true;
            }
    if (!any || mat_w <= 0) { why = "the mat has no shape"; return false; }
    // WWE '12 stores the ring mat (pid 953) in local space at y=0 and elevates it by -posts[0].y (120) at runtime.
    const double mat_y_shift = (mat_h <= 0.0 && !R.posts.empty() && R.posts[0][1] < 0.0f) ? double(R.posts[0][1]) : 0.0;
    if (mat_h <= 0.0) mat_h = -mat_y_shift;
    if (mat_h <= 0.0) { why = "the mat has no shape"; return false; }
    const double kxz = NM.mat_edge / mat_w, ky = NM.mat_height / mat_h;
    Knots K;
    K.k = { { 0.0, 0.0 }, { mat_h, NM.mat_height } };
    for (uint32_t r = 0; r < R.ropes; r++) K.k.push_back({ -(double(R.rope_y) - double(r) * double(R.rope_dy)), NM.ropes[r] });
    K.above = scale;
    auto flat = [&](double x, double y, double z, double n0, double n1, double n2, RingPt& o) {
        o.x = -x * kxz; o.y = -y * ky; o.z = z * kxz;
        const double nx = -n0 / kxz, ny = -n1 / ky, nz = n2 / kxz;
        double L = std::sqrt(nx * nx + ny * ny + nz * nz); if (L == 0.0) L = 1.0;
        o.nx = nx / L; o.ny = ny / L; o.nz = nz / L;
    };
    for (const Mesh& m : ms)
        if (!tris(PIECE_RING_MAT, m, names, [&](const Mesh& mm, uint16_t p, RingPt& o) {
                flat(mm.pos[p][0], mm.pos[p][1] + mat_y_shift, mm.pos[p][2], mm.nrm[p][0], mm.nrm[p][1], mm.nrm[p][2], o); })) return false;
    // the aprons: side i's part at its place, turned i quarter turns
    for (int i = 0; i < 4; i++) {
        if (!read(R.aprons[size_t(i)], ms, names)) return false;
        const double a = double(R.apron_turn) * i;
        const auto& P = R.apron_places[size_t(i)];
        for (const Mesh& m : ms)
            if (!tris(PIECE_RING_APRON, m, names, [&](const Mesh& mm, uint16_t p, RingPt& o) {
                    const auto [x, z] = turn_y(a, mm.pos[p][0], mm.pos[p][2]);
                    const auto [nx, nz] = turn_y(a, mm.nrm[p][0], mm.nrm[p][2]);
                    flat(x + double(P[0]), double(mm.pos[p][1]) + double(P[1]), z + double(P[2]), nx, mm.nrm[p][1], nz, o); })) return false;
    }
    // the corner: WWE '13's corner 2 (+x, +z), No Mercy's first (x < 0, z > 0)
    const int c = 2;
    const double post_nm = NM.post, rope_nm = NM.rope_corner;
    const double sx = R.posts[size_t(c)][0] > 0 ? 1.0 : -1.0, sz = R.posts[size_t(c)][2] > 0 ? 1.0 : -1.0;
    // the post: on its bone, turned c quarter turns; its centre onto No Mercy's post
    if (!read(R.post, ms, names)) return false;
    {
        const std::vector<Bone> bones = yobj_bones(*parts.at(R.post));
        const double pa = double(R.turn) * c;
        for (const Mesh& m : ms) {
            std::array<double, 3> bp;
            if (m.bone >= bones.size() || !bone_place(bones, int(m.bone), bp)) { why = "the post's mesh has no bone the ring can place"; return false; }
            const bool local_post = (std::fabs(bp[0]) < 1.0 && std::fabs(bp[2]) < 1.0);
            const double br = bones[m.bone].r[1];
            const auto [cx, cz] = turn_y(pa, bp[0], bp[2]);
            const double post_y_off = local_post ? double(R.posts[size_t(c)][1]) : bp[1];
            const double post_sx = local_post ? sx : (cx > 0 ? 1.0 : -1.0);
            const double post_sz = local_post ? sz : (cz > 0 ? 1.0 : -1.0);
            if (!tris(PIECE_RING_POST, m, names, [&](const Mesh& mm, uint16_t p, RingPt& o) {
                    const auto& q = mm.pos[p]; const auto& n = mm.nrm[p];
                    auto [x, z] = turn_y(br, q[0], q[2]);
                    std::tie(x, z) = turn_y(pa, x + bp[0], z + bp[2]);
                    auto [nx, nz] = turn_y(br, n[0], n[2]);
                    std::tie(nx, nz) = turn_y(pa, nx, nz);
                    const double ox = (x - cx) * scale, oz = (z - cz) * scale;
                    const double X = post_sx * post_nm + ox, Z = post_sz * post_nm + oz;
                    const double h = -(double(q[1]) + post_y_off);
                    const double Y = vmap(h, K);
                    const double e = 0.5;
                    const double sy = (vmap(h + e, K) - vmap(h - e, K)) / (2 * e);
                    const double NX = -nx / scale, NY = -double(n[1]) / sy, NZ = nz / scale;
                    double L = std::sqrt(NX * NX + NY * NY + NZ * NZ); if (L == 0.0) L = 1.0;
                    o.x = -X; o.y = Y; o.z = Z; o.nx = NX / L; o.ny = NY / L; o.nz = NZ / L; })) return false;
        }
    }
    // the pads: each on its bone at the rope's corner point, turned
    if (!read(R.pad, ms, names)) return false;
    for (const Mesh& m : ms) if (m.bone != R.pad_bone) { why = "the pad's mesh isn't on the bone the ring places"; return false; }
    {
        const double a = double(R.pad_step) * ((c + 1) % 4) + double(R.pad_base) + double(R.turn);
        for (uint32_t r = 0; r < R.ropes; r++) {
            const double P[3] = { sx * rope_nm, -NM.ropes[r], sz * rope_nm };
            for (const Mesh& m : ms)
                if (!tris(PIECE_RING_PAD, m, names, [&](const Mesh& mm, uint16_t p, RingPt& o) {
                        const auto& q = mm.pos[p]; const auto& n = mm.nrm[p];
                        const auto [x, z] = turn_y(a, double(q[0]) * scale, double(q[2]) * scale);
                        const auto [nx, nz] = turn_y(a, n[0], n[2]);
                        o.x = -(x + P[0]); o.y = -(double(q[1]) * scale + P[1]); o.z = z + P[2];
                        o.nx = -nx; o.ny = -double(n[1]); o.nz = nz; })) return false;
        }
    }
    // the turnbuckle hardware: its bones' shares, each bone turned the corner's turn at its place (the rope's end at the rope
    // corner, the other at the post) at the rope's height
    if (!read(R.link, ms, names)) return false;
    {
        wwe13_body::Body bd;
        std::string bw;
        if (!wwe13_body::read(*parts.at(R.link), bd, bw) || bd.meshes.size() != ms.size()) { why = "the turnbuckle hardware isn't a skinned model (" + bw + ")"; return false; }
        const std::vector<Bone> bones = yobj_bones(*parts.at(R.link));
        std::vector<std::array<double, 3>> ends(bones.size());
        for (size_t k = 0; k < bones.size(); k++) if (!bone_place(bones, int(k), ends[k])) { why = "the turnbuckle hardware's bones turn: not ported"; return false; }
        const int near = int(R.link_rope_bone), far = int(R.link_post_bone);
        for (const auto& mesh : bd.meshes) for (const auto& v : mesh.vertices) for (int b : v.bones)
            if (b != near && b != far) { why = "the turnbuckle hardware has a bone the ring doesn't place"; return false; }
        if (size_t(std::max(near, far)) >= ends.size()) { why = "the turnbuckle hardware has too few bones"; return false; }
        const double a = double(R.turns[size_t(c)]);
        for (uint32_t r = 0; r < R.ropes; r++) {
            const double y = -NM.ropes[r];
            for (size_t mi = 0; mi < ms.size(); mi++) {
                const auto& verts = bd.meshes[mi].vertices;
                if (verts.size() != ms[mi].pos.size()) { why = "the turnbuckle hardware's two readings differ"; return false; }
                if (!tris(PIECE_RING_LINK, ms[mi], names, [&](const Mesh& mm, uint16_t p, RingPt& o) {
                        const auto& q = mm.pos[p]; const auto& n = mm.nrm[p];
                        double X = 0.0, Y = 0.0, Z = 0.0;
                        for (size_t j = 0; j < verts[p].bones.size(); j++) {
                            const int b = verts[p].bones[j];
                            const double w = verts[p].w[j];
                            const auto& bp = ends[size_t(b)];
                            const auto [x, z] = turn_y(a, (double(q[0]) - bp[0]) * scale, (double(q[2]) - bp[2]) * scale);
                            const double Px = sx * (b == near ? rope_nm : post_nm), Pz = sz * (b == near ? rope_nm : post_nm);
                            X += w * (x + Px);
                            Y += w * ((double(q[1]) - bp[1]) * scale + y);
                            Z += w * (z + Pz);
                        }
                        const auto [nx, nz] = turn_y(a, n[0], n[2]);
                        o.x = -X; o.y = -Y; o.z = Z; o.nx = -nx; o.ny = -double(n[1]); o.nz = nz; })) return false;
            }
        }
    }
    // the ropes' colour: No Mercy's rope points (top, bottom, out, in) from WWE '13's rope picture and light
    if (!read(R.rope, ms, names)) return false;
    std::map<int, std::vector<double>> rows;
    std::string pic;
    for (const Mesh& m : ms)
        for (const Tri& t : m.tris) {
            std::string nm = tex_of(names, t.tex);
            if (!pics.count(nm)) {
                // One Night Only '97 (0033) omits ar_rop00 in favor of UK ropes (ar_rop01 / ar_rop01_red / ar_rop01_blue)
                if (pics.count("ar_rop01")) nm = "ar_rop01";
                else if (pics.count("ar_rop01_red")) nm = "ar_rop01_red";
                else continue;
            }
            if (pic.empty()) pic = nm;
            for (int k = 0; k < 3; k++) {
                const uint16_t pi = t.v[k][0], ui = t.v[k][2];
                if (pi >= m.pos.size() || ui >= m.uv.size()) { why = "the rope's strip runs past its points"; return false; }
                const auto& q = m.pos[pi];
                const int side = q[1] < -1.0f ? 0 : q[1] > 1.0f ? 1 : 2;
                rows[side].push_back(m.uv[ui][1]);
            }
        }
    if (pic.empty() || rows.size() != 3) { why = "the rope part's picture or shape isn't a rope's"; return false; }
    const Pic& P = pics.at(pic);
    auto row_colour = [&](double v, double cc[3]) {
        const double yy = v * P.h - 0.5;
        const double y0 = std::floor(yy), f = yy - y0;
        const int64_t H = int64_t(P.h), r0 = ((int64_t(y0) % H) + H) % H, r1 = ((int64_t(y0) + 1) % H + H) % H;
        for (int ch = 0; ch < 3; ch++) {
            int64_t s0 = 0, s1 = 0;
            for (uint32_t x = 0; x < P.w; x++) { s0 += P.rgba[4 * (size_t(r0) * P.w + x) + size_t(ch)]; s1 += P.rgba[4 * (size_t(r1) * P.w + x) + size_t(ch)]; }
            cc[ch] = (double(s0) * (1.0 - f) + double(s1) * f) / P.w;
        }
    };
    double side_v[3];
    for (int s = 0; s < 3; s++) { double sum = 0.0; for (double v : rows[s]) sum += v; side_v[s] = sum / double(rows[s].size()); }
    const double looks[4][4] = { { side_v[0], 0.0, 1.0, 0.0 }, { side_v[1], 0.0, -1.0, 0.0 }, { side_v[2], 0.0, 0.0, 1.0 }, { side_v[2], 0.0, 0.0, -1.0 } };
    for (int k = 0; k < 4; k++) {
        double cc[3];
        row_colour(looks[k][0], cc);
        int lit[3];
        for (int ch = 0; ch < 3; ch++) lit[ch] = int((amb >> (16 - 8 * ch)) & 0xFFu);
        for (uint32_t i = 0; i < nlights && i < 3; i++) {
            const double Px = lpos[i][0], Py = lpos[i][1], Pz = lpos[i][2];
            const double L = std::sqrt(Px * Px + Py * Py + Pz * Pz);
            const double dd = (looks[k][1] * Px + looks[k][2] * Py + looks[k][3] * Pz) / L;
            if (dd <= 0) continue;
            for (int ch = 0; ch < 3; ch++) lit[ch] += int(dd * double((lcol[i] >> (16 - 8 * ch)) & 0xFFu) + 0.5);
        }
        for (int ch = 0; ch < 3; ch++) { const int l = std::min(255, lit[ch]); ropes[size_t(k)][size_t(ch)] = (int(cc[ch] + 0.5) * (l + (l >> 7))) >> 8; }
    }
    // each corner piece's centre: the middle of its box, rounded (RingMade::corners)
    for (int k = 0; k < 3; k++) {
        double lo[3] = { 0, 0, 0 }, hi[3] = { 0, 0, 0 };
        bool any = false;
        for (const RingOut& o : out)
            if (o.piece == PIECE_RING_POST + uint32_t(k))
                for (const RingTri& t : o.tris)
                    for (const RingPt& q : t) {
                        const double v[3] = { q.x, q.y, q.z };
                        for (int c = 0; c < 3; c++) { if (!any || v[c] < lo[c]) lo[c] = v[c]; if (!any || v[c] > hi[c]) hi[c] = v[c]; }
                        any = true;
                    }
        if (!any) { why = "a corner piece came out empty"; return false; }
        for (int c = 0; c < 3; c++) centres[size_t(k)][size_t(c)] = int(std::floor((lo[c] + hi[c]) / 2.0 + 0.5));
    }
    return true;
}
// Extract the ringside barricade inner-face polyline from raw vertical inner-facing XZ segments (pid 2 and corners 190..193).
void build_barricade(const std::vector<std::array<double, 4>>& raw_segs, bool have_walk, int aisle_x, Barricade& out) {
    out.segs.clear();
    out.back = -1;
    if (raw_segs.empty()) return;
    auto dist2 = [](double ax, double az, double bx, double bz) { return std::hypot(ax - bx, az - bz); };
    std::vector<std::array<double, 4>> segs;
    for (const auto& s : raw_segs) {
        bool dup = false;
        for (const auto& e : segs)
            if (dist2(s[0], s[1], e[0], e[1]) < 1.5 && dist2(s[2], s[3], e[2], e[3]) < 1.5) { dup = true; break; }
        if (!dup) segs.push_back(s);
    }
    int start = -1;
    double best_x = 1e30;
    for (size_t i = 0; i < segs.size(); i++) {
        if (segs[i][0] > 100.0 && segs[i][1] > 550.0 && segs[i][0] < best_x) { best_x = segs[i][0]; start = int(i); }
    }
    if (start < 0) return;
    std::vector<uint8_t> used(segs.size(), 0);
    std::vector<std::array<double, 4>> chain;
    chain.push_back(segs[size_t(start)]);
    used[size_t(start)] = 1;
    for (;;) {
        const double bx = chain.back()[2], bz = chain.back()[3];
        int bi = -1;
        double bd = 1e30;
        for (size_t i = 0; i < segs.size(); i++) {
            if (used[i]) continue;
            const double d = dist2(segs[i][0], segs[i][1], bx, bz);
            if (d < bd) { bd = d; bi = int(i); }
        }
        if (bi < 0) break;
        if (bd > 10.0) {
            const double nx = segs[size_t(bi)][0], nz = segs[size_t(bi)][1];
            if (bz < -800.0 && nz < -800.0 && bx > 0.0 && nx < 0.0) chain.push_back({ bx, bz, nx, nz });
            else break;
        }
        used[size_t(bi)] = 1;
        auto s = segs[size_t(bi)];
        const double g = dist2(s[0], s[1], bx, bz);
        if (g > 0.5 && g <= 10.0) { s[0] = bx; s[1] = bz; }
        chain.push_back(s);
    }
    std::vector<std::array<double, 4>> merged;
    for (const auto& s : chain) {
        if (!merged.empty()) {
            auto& prev = merged.back();
            const double dx1 = prev[2] - prev[0], dz1 = prev[3] - prev[1], l1 = std::hypot(dx1, dz1);
            const double dx2 = s[2] - s[0], dz2 = s[3] - s[1], l2 = std::hypot(dx2, dz2);
            if (l1 > 0.0 && l2 > 0.0 && (dx1 * dx2 + dz1 * dz2) / (l1 * l2) > 0.999 && dist2(s[0], s[1], prev[2], prev[3]) < 2.0) {
                prev[2] = s[2]; prev[3] = s[3];
                continue;
            }
        }
        merged.push_back(s);
    }
    if (merged.size() < 6) return;
    // Convert to integer endpoints cleanly chained (sharing exact vertex coords)
    std::vector<std::array<int, 2>> pts;
    pts.reserve(merged.size() + 1);
    for (const auto& s : merged) pts.push_back({ int(std::llround(s[0])), int(std::llround(s[1])) });
    pts.push_back({ int(std::llround(merged.back()[2])), int(std::llround(merged.back()[3])) });
    // Snap aisle mouth endpoints cleanly to +-aisle_x when within 15u so walk path and barricade meet seamlessly
    if (have_walk && aisle_x > 0) {
        if (std::abs(pts.front()[0] - aisle_x) <= 15) pts.front()[0] = aisle_x;
        if (std::abs(pts.back()[0] + aisle_x) <= 15) pts.back()[0] = -aisle_x;
    }
    // Find the -z back wall segment (crosses x = 0 at z < -700, going +x -> -x) and level its Z
    for (size_t i = 0; i + 1 < pts.size(); i++) {
        if (pts[i][0] > 0 && pts[i + 1][0] < 0 && pts[i][1] < -700 && pts[i + 1][1] < -700) {
            const int bz = int(std::llround(0.5 * (pts[i][1] + pts[i + 1][1])));
            pts[i][1] = pts[i + 1][1] = bz;
            out.back = int(i);
            break;
        }
    }
    for (size_t i = 0; i + 1 < pts.size(); i++) {
        if (pts[i][0] == pts[i + 1][0] && pts[i][1] == pts[i + 1][1]) continue;
        out.segs.push_back({ pts[i][0], pts[i][1], pts[i + 1][0], pts[i + 1][1] });
    }
    // Re-locate back index in case any degenerate segment was skipped
    out.back = -1;
    for (size_t i = 0; i < out.segs.size(); i++) {
        if (out.segs[i][0] > 0 && out.segs[i][2] < 0 && out.segs[i][1] < -700 && out.segs[i][3] < -700) { out.back = int(i); break; }
    }
}

// Reusable single-pass premultiplied Catmull-Rom cubic compositor for authentic WWF Attitude Scratch emblem.
// Preserves sharp hand-scratched edges, internal black gaps, and unaltered white/crimson colors (zero dimming).
// When `dark_ink` is true (e.g. light posterboard crowd signs), white strokes map to dark charcoal ink while
// preserving the deep crimson red underline.
void composite_wwf_scratch_cubic(Pic& dst, const Picture& src, int dst_x, int dst_y, int dst_w, int dst_h, bool dark_ink = false) {
    const int W = int(dst.w), H = int(dst.h);
    const int sw = int(src.w), sh = int(src.h);
    if (W <= 0 || H <= 0 || sw <= 0 || sh <= 0 || dst_w <= 0 || dst_h <= 0) return;

    auto cubic_w = [](float t) -> float {
        t = std::fabs(t);
        if (t < 1.0f) return 1.5f * t * t * t - 2.5f * t * t + 1.0f;
        if (t < 2.0f) return -0.5f * t * t * t + 2.5f * t * t - 4.0f * t + 2.0f;
        return 0.0f;
    };

    const int y_lo = std::max(0, dst_y), y_hi = std::min(H, dst_y + dst_h);
    const int x_lo = std::max(0, dst_x), x_hi = std::min(W, dst_x + dst_w);
    for (int y = y_lo; y < y_hi; ++y) {
        const float sy = ((float(y - dst_y) + 0.5f) / float(dst_h)) * float(sh) - 0.5f;
        const int iy = int(std::floor(sy));
        for (int x = x_lo; x < x_hi; ++x) {
            const float sx = ((float(x - dst_x) + 0.5f) / float(dst_w)) * float(sw) - 0.5f;
            const int ix = int(std::floor(sx));

            float pr = 0.0f, pg = 0.0f, pb = 0.0f, pa = 0.0f;
            for (int ky = -1; ky <= 2; ++ky) {
                const float wy = cubic_w(sy - float(iy + ky));
                const int cy = std::clamp(iy + ky, 0, sh - 1);
                for (int kx = -1; kx <= 2; ++kx) {
                    const float w = wy * cubic_w(sx - float(ix + kx));
                    const int cx = std::clamp(ix + kx, 0, sw - 1);
                    const uint8_t* q = &src.rgba[4u * (size_t(cy) * size_t(sw) + size_t(cx))];
                    const float qa = q[3] / 255.0f;
                    pr += w * float(q[0]) * qa;
                    pg += w * float(q[1]) * qa;
                    pb += w * float(q[2]) * qa;
                    pa += w * qa;
                }
            }
            const float a = std::clamp(pa, 0.0f, 1.0f);
            if (a <= 0.005f) continue;

            const float denom = std::max(pa, 1e-4f);
            float sr = std::clamp(pr / denom, 0.0f, 255.0f);
            float sg = std::clamp(pg / denom, 0.0f, 255.0f);
            float sb = std::clamp(pb / denom, 0.0f, 255.0f);
            if (dark_ink && !(sr > sg + 40.0f && sr > sb + 35.0f)) {
                sr = 42.0f; sg = 42.0f; sb = 46.0f;
            }

            uint8_t* d = &dst.rgba[4u * (size_t(y) * size_t(W) + size_t(x))];
            d[0] = uint8_t(std::clamp(int(std::lround(d[0] * (1.0f - a) + sr * a)), 0, 255));
            d[1] = uint8_t(std::clamp(int(std::lround(d[1] * (1.0f - a) + sg * a)), 0, 255));
            d[2] = uint8_t(std::clamp(int(std::lround(d[2] * (1.0f - a) + sb * a)), 0, 255));
            d[3] = 255;
        }
    }
}

// Bilinearly upscales a source RGBA8 picture to WxH.
Pic upscale_bilinear_pic(const uint8_t* src, int ow, int oh, int W, int H) {
    Pic out;
    out.w = uint32_t(W);
    out.h = uint32_t(H);
    out.rgba.resize(size_t(W) * size_t(H) * 4u, 255);
    for (int y = 0; y < H; ++y) {
        const float fy = std::clamp(((float(y) + 0.5f) / float(H)) * float(oh) - 0.5f, 0.0f, float(oh - 1));
        const int y0 = int(std::floor(fy)), y1 = std::min(y0 + 1, oh - 1);
        const float ty = fy - float(y0);
        for (int x = 0; x < W; ++x) {
            const float fx = std::clamp(((float(x) + 0.5f) / float(W)) * float(ow) - 0.5f, 0.0f, float(ow - 1));
            const int x0 = int(std::floor(fx)), x1 = std::min(x0 + 1, ow - 1);
            const float tx = fx - float(x0);
            const uint8_t* p00 = &src[4u * (size_t(y0) * size_t(ow) + size_t(x0))];
            const uint8_t* p10 = &src[4u * (size_t(y0) * size_t(ow) + size_t(x1))];
            const uint8_t* p01 = &src[4u * (size_t(y1) * size_t(ow) + size_t(x0))];
            const uint8_t* p11 = &src[4u * (size_t(y1) * size_t(ow) + size_t(x1))];
            uint8_t* d = &out.rgba[4u * (size_t(y) * size_t(W) + size_t(x))];
            for (int c = 0; c < 4; ++c) {
                const float top = float(p00[c]) * (1.0f - tx) + float(p10[c]) * tx;
                const float bot = float(p01[c]) * (1.0f - tx) + float(p11[c]) * tx;
                d[c] = uint8_t(std::clamp(int(std::lround(top * (1.0f - ty) + bot * ty)), 0, 255));
            }
        }
    }
    return out;
}

// Reconstructs a clean background cloth/vinyl by inpainting all masked logo pixels from surrounding clean border texels.
Bytes inpaint_dark_surface(const Pic& orig, const std::vector<uint8_t>& mask, int margin_x, int margin_y) {
    const int ow = int(orig.w), oh = int(orig.h);
    double sum_r = 0.0, sum_g = 0.0, sum_b = 0.0;
    int bg_cnt = 0;
    for (int i = 0; i < ow * oh; ++i) {
        if (!mask[size_t(i)]) {
            const uint8_t* p = &orig.rgba[4u * size_t(i)];
            sum_r += p[0]; sum_g += p[1]; sum_b += p[2]; ++bg_cnt;
        }
    }
    const uint8_t def_r = uint8_t(bg_cnt > 0 ? std::lround(sum_r / bg_cnt) : 28);
    const uint8_t def_g = uint8_t(bg_cnt > 0 ? std::lround(sum_g / bg_cnt) : 28);
    const uint8_t def_b = uint8_t(bg_cnt > 0 ? std::lround(sum_b / bg_cnt) : 28);

    auto mirror_coord = [](int v, int span) -> int {
        if (span <= 1) return 0;
        const int p = 2 * (span - 1);
        int m = v % p;
        if (m < 0) m += p;
        return m < span ? m : p - m;
    };

    Bytes cloth(size_t(ow) * size_t(oh) * 4u, 255);
    for (int y = 0; y < oh; ++y) {
        for (int x = 0; x < ow; ++x) {
            const size_t idx = size_t(y) * size_t(ow) + size_t(x);
            uint8_t* dst = &cloth[4u * idx];
            if (!mask[idx]) {
                const uint8_t* src = &orig.rgba[4u * idx];
                dst[0] = src[0]; dst[1] = src[1]; dst[2] = src[2]; dst[3] = 255;
            } else {
                const int sx_l = mirror_coord(x, margin_x);
                const int sx_r = ow - 1 - mirror_coord(ow - 1 - x, margin_x);
                const int sy_t = mirror_coord(y, margin_y);
                const int sy_b = oh - 1 - mirror_coord(oh - 1 - y, margin_y);
                const int sx = (x < ow / 2) ? sx_l : sx_r;
                const int sy = (y < oh / 2) ? sy_t : sy_b;
                const uint8_t* p1 = !mask[size_t(y) * size_t(ow) + size_t(sx)] ? &orig.rgba[4u * (size_t(y) * size_t(ow) + size_t(sx))] : nullptr;
                const uint8_t* p2 = !mask[size_t(sy) * size_t(ow) + size_t(x)] ? &orig.rgba[4u * (size_t(sy) * size_t(ow) + size_t(x))] : nullptr;
                const uint8_t* p3 = !mask[size_t(sy) * size_t(ow) + size_t(sx)] ? &orig.rgba[4u * (size_t(sy) * size_t(ow) + size_t(sx))] : nullptr;
                if (p1 && p2) {
                    dst[0] = uint8_t((int(p1[0]) + int(p2[0])) / 2);
                    dst[1] = uint8_t((int(p1[1]) + int(p2[1])) / 2);
                    dst[2] = uint8_t((int(p1[2]) + int(p2[2])) / 2);
                } else if (p1) {
                    dst[0] = p1[0]; dst[1] = p1[1]; dst[2] = p1[2];
                } else if (p2) {
                    dst[0] = p2[0]; dst[1] = p2[1]; dst[2] = p2[2];
                } else if (p3) {
                    dst[0] = p3[0]; dst[1] = p3[1]; dst[2] = p3[2];
                } else {
                    dst[0] = def_r; dst[1] = def_g; dst[2] = def_b;
                }
                dst[3] = 255;
            }
        }
    }
    Bytes smooth = cloth;
    for (int y = 1; y + 1 < oh; ++y) {
        for (int x = 1; x + 1 < ow; ++x) {
            const size_t idx = size_t(y) * size_t(ow) + size_t(x);
            if (!mask[idx]) continue;
            int sr = 0, sg = 0, sb = 0;
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx) {
                    const uint8_t* p = &cloth[4u * (size_t(y + dy) * size_t(ow) + size_t(x + dx))];
                    sr += p[0]; sg += p[1]; sb += p[2];
                }
            uint8_t* d = &smooth[4u * idx];
            d[0] = uint8_t(sr / 9); d[1] = uint8_t(sg / 9); d[2] = uint8_t(sb / 9);
        }
    }
    return smooth;
}

// Anti-aliased 4x-supersampled SDF stroke renderer for crisp condensed Attitude Era broadcast lettering
// on 256x256 arena fascia banners (where horizontal world stretch is 2.332:1).
void draw_sdf_text_banner(Pic& dst, const char* text, int x0, int y0, int char_w, int char_h, int step_x,
                          float stroke_x, float stroke_y, uint8_t cr, uint8_t cg, uint8_t cb) {
    struct Seg { float x0, y0, x1, y1; };
    auto glyph_segs = [](char ch, std::vector<Seg>& out) {
        out.clear();
        auto add = [&](float a, float b, float c, float d) { out.push_back({ a, b, c, d }); };
        switch (ch) {
            case 'W': add(0.08f,0.08f, 0.24f,0.92f); add(0.24f,0.92f, 0.50f,0.34f); add(0.50f,0.34f, 0.76f,0.92f); add(0.76f,0.92f, 0.92f,0.08f); break;
            case 'F': add(0.16f,0.08f, 0.16f,0.92f); add(0.16f,0.08f, 0.88f,0.08f); add(0.16f,0.48f, 0.76f,0.48f); break;
            case 'C': add(0.86f,0.14f, 0.28f,0.08f); add(0.28f,0.08f, 0.14f,0.22f); add(0.14f,0.22f, 0.14f,0.78f); add(0.14f,0.78f, 0.28f,0.92f); add(0.28f,0.92f, 0.86f,0.86f); break;
            case 'O': add(0.28f,0.08f, 0.72f,0.08f); add(0.72f,0.08f, 0.86f,0.22f); add(0.86f,0.22f, 0.86f,0.78f); add(0.86f,0.78f, 0.72f,0.92f); add(0.72f,0.92f, 0.28f,0.92f); add(0.28f,0.92f, 0.14f,0.78f); add(0.14f,0.78f, 0.14f,0.22f); add(0.14f,0.22f, 0.28f,0.08f); break;
            case 'M': add(0.12f,0.92f, 0.12f,0.08f); add(0.12f,0.08f, 0.50f,0.62f); add(0.50f,0.62f, 0.88f,0.08f); add(0.88f,0.08f, 0.88f,0.92f); break;
            case 'T': add(0.08f,0.08f, 0.92f,0.08f); add(0.50f,0.08f, 0.50f,0.92f); break;
            case 'H': add(0.16f,0.08f, 0.16f,0.92f); add(0.84f,0.08f, 0.84f,0.92f); add(0.16f,0.48f, 0.84f,0.48f); break;
            case 'Q': add(0.28f,0.08f, 0.72f,0.08f); add(0.72f,0.08f, 0.86f,0.22f); add(0.86f,0.22f, 0.86f,0.78f); add(0.86f,0.78f, 0.72f,0.92f); add(0.72f,0.92f, 0.28f,0.92f); add(0.28f,0.92f, 0.14f,0.78f); add(0.14f,0.78f, 0.14f,0.22f); add(0.14f,0.22f, 0.28f,0.08f); add(0.58f,0.70f, 0.92f,0.96f); break;
            case 'S': add(0.84f,0.16f, 0.70f,0.08f); add(0.70f,0.08f, 0.26f,0.08f); add(0.26f,0.08f, 0.14f,0.20f); add(0.14f,0.20f, 0.14f,0.38f); add(0.14f,0.38f, 0.28f,0.48f); add(0.28f,0.48f, 0.72f,0.52f); add(0.72f,0.52f, 0.86f,0.64f); add(0.86f,0.64f, 0.86f,0.80f); add(0.86f,0.80f, 0.72f,0.92f); add(0.72f,0.92f, 0.26f,0.92f); add(0.26f,0.92f, 0.14f,0.82f); break;
            case 'P': add(0.16f,0.08f, 0.16f,0.92f); add(0.16f,0.08f, 0.72f,0.08f); add(0.72f,0.08f, 0.86f,0.20f); add(0.86f,0.20f, 0.86f,0.42f); add(0.86f,0.42f, 0.72f,0.54f); add(0.72f,0.54f, 0.16f,0.54f); break;
            case 'Z': add(0.14f,0.08f, 0.86f,0.08f); add(0.86f,0.08f, 0.14f,0.92f); add(0.14f,0.92f, 0.86f,0.92f); break;
            case 'N': add(0.16f,0.92f, 0.16f,0.08f); add(0.16f,0.08f, 0.84f,0.92f); add(0.84f,0.92f, 0.84f,0.08f); break;
            case 'E': add(0.16f,0.08f, 0.16f,0.92f); add(0.16f,0.08f, 0.86f,0.08f); add(0.16f,0.48f, 0.74f,0.48f); add(0.16f,0.92f, 0.86f,0.92f); break;
            case '.': add(0.46f,0.84f, 0.54f,0.92f); add(0.54f,0.84f, 0.46f,0.92f); break;
            default: break;
        }
    };
    const int W = int(dst.w), H = int(dst.h);
    std::vector<Seg> segs;
    int cx = x0;
    for (const char* p = text; *p; ++p) {
        const char ch = *p;
        const int gw = (ch == '.') ? std::max(5, char_w / 2) : char_w;
        const int gstep = (ch == '.') ? std::max(6, step_x / 2) : step_x;
        glyph_segs(ch, segs);
        if (!segs.empty()) {
            const int x_lo = std::max(0, cx - 2), x_hi = std::min(W, cx + gw + 2);
            const int y_lo = std::max(0, y0 - 2), y_hi = std::min(H, y0 + char_h + 2);
            for (int y = y_lo; y < y_hi; ++y) {
                for (int x = x_lo; x < x_hi; ++x) {
                    int hits = 0;
                    for (int sy = 0; sy < 4; ++sy) {
                        const float py = (float(y) + (float(sy) + 0.5f) * 0.25f - float(y0)) / float(char_h);
                        for (int sx = 0; sx < 4; ++sx) {
                            const float px = (float(x) + (float(sx) + 0.5f) * 0.25f - float(cx)) / float(gw);
                            bool inside = false;
                            for (const Seg& sg : segs) {
                                const float vx = sg.x1 - sg.x0, vy = sg.y1 - sg.y0;
                                const float wx = px - sg.x0, wy = py - sg.y0;
                                const float l2 = vx * vx + vy * vy;
                                const float t = (l2 > 1e-6f) ? std::clamp((wx * vx + wy * vy) / l2, 0.0f, 1.0f) : 0.0f;
                                const float dx = (px - (sg.x0 + t * vx)) / stroke_x;
                                const float dy = (py - (sg.y0 + t * vy)) / stroke_y;
                                if (dx * dx + dy * dy <= 1.0f) { inside = true; break; }
                            }
                            if (inside) ++hits;
                        }
                    }
                    if (hits > 0) {
                        const float a = float(hits) / 16.0f;
                        uint8_t* d = &dst.rgba[4u * (size_t(y) * size_t(W) + size_t(x))];
                        d[0] = uint8_t(std::clamp(int(std::lround(d[0] * (1.0f - a) + float(cr) * a)), 0, 255));
                        d[1] = uint8_t(std::clamp(int(std::lround(d[1] * (1.0f - a) + float(cg) * a)), 0, 255));
                        d[2] = uint8_t(std::clamp(int(std::lround(d[2] * (1.0f - a) + float(cb) * a)), 0, 255));
                        d[3] = 255;
                    }
                }
            }
        }
        cx += gstep;
    }
}

// Reconstructs era-accurate WWF Attitude Scratch logos directly onto ALL 22 WWE '13 Attitude Era stage textures
// (stages 0028..0049, strictly excluding modern arenas 0000..0016) during W13A build:
//   - "wwe_logo*" : stage entrance center curtain + side stage banners
//   - "ar_tb01"   : ring turnbuckle pads (world U/V 0.656:1 -> 166x102 in 256x256)
//   - "ad_1"/"ad_2"/"ad_3": bowl fascia boards (WWF Scratch + crisp WWF.COM / WWF.THQ.COM / SHOP [WWF] ZONE)
//   - stage-specific unpatched WW scratch logos on Attitude Era aprons, skirts & stage logos (0029, 0040, 0046, 0047, etc.)
void apply_wwf_era_logos(const std::string& stage, const WwfLogos& logos, std::map<std::string, Pic>& pics) {
    if (!is_attitude_era_stage(stage)) return;
    if (logos.scratch.w == 0 || logos.scratch.h == 0 || logos.scratch.rgba.size() < size_t(logos.scratch.w) * logos.scratch.h * 4u) return;

    auto to_low = [](const std::string& s) {
        std::string r = s;
        for (char& c : r) c = char(std::tolower(static_cast<unsigned char>(c)));
        return r;
    };

    std::string patched_names;
    std::string other_brand_names;

    // 1. Stage entrance center curtain, high side banners & alpha-keyed standalone WW scratch stage logos.
    for (auto& kv : pics) {
        const std::string lk = to_low(kv.first);
        const bool is_wwe_logo = (lk == "wwe_logo" || lk.rfind("wwe_logo", 0) == 0);
        // Also detect standalone alpha-cutout 64x64/128x128 censored WW scratch logos (e.g. WrestleMania XV stage logo).
        bool is_alpha_ww_stage_logo = false;
        if (!is_wwe_logo && (kv.second.w == 64 || kv.second.w == 128) && kv.second.h == kv.second.w && stage == "0047") {
            const Pic& o = kv.second;
            const int ow = int(o.w), oh = int(o.h);
            int transparent_corners = 0, white_hi = 0, red_lo = 0;
            for (int cy : { 0, oh - 1 })
                for (int cx : { 0, ow - 1 })
                    if (o.rgba[4u * (size_t(cy) * size_t(ow) + size_t(cx)) + 3u] < 32) ++transparent_corners;
            if (transparent_corners >= 3) {
                for (int y = 0; y < oh; ++y)
                    for (int x = 0; x < ow; ++x) {
                        const uint8_t* p = &o.rgba[4u * (size_t(y) * size_t(ow) + size_t(x))];
                        if (p[3] < 128) continue;
                        if (y < (oh * 3) / 4 && p[0] > 185 && p[1] > 185 && p[2] > 185) ++white_hi;
                        if (y >= (oh * 5) / 8 && int(p[0]) > 140 && int(p[1]) < 60 && int(p[2]) < 60) ++red_lo;
                    }
                const int area = ow * oh;
                if (white_hi > area / 20 && red_lo > area / 90 && red_lo < area / 5) is_alpha_ww_stage_logo = true;
            }
        }
        if (!is_wwe_logo && !is_alpha_ww_stage_logo) continue;
        if (kv.second.w < 16 || kv.second.h < 16) continue;
        const Pic& orig = kv.second;
        const int ow = int(orig.w), oh = int(orig.h);
        // Check if texture uses alpha transparency at corners (cutout emblem vs opaque dark cloth).
        int trans_c = 0;
        for (int cy : { 0, oh - 1 })
            for (int cx : { 0, ow - 1 })
                if (orig.rgba[4u * (size_t(cy) * size_t(ow) + size_t(cx)) + 3u] < 32) ++trans_c;
        if (trans_c >= 3) {
            Pic out;
            out.w = 256; out.h = 256;
            out.rgba.assign(256u * 256u * 4u, 0);
            // Premultiplied alpha-preserving composite of WWF scratch onto transparent 256x256 canvas
            const Picture& src = logos.scratch;
            const int sw = int(src.w), sh = int(src.h);
            const int dx0 = 14, dy0 = 12, dw = 228, dh = 232;
            for (int y = dy0; y < dy0 + dh; ++y) {
                const float sy = std::clamp(((float(y - dy0) + 0.5f) / float(dh)) * float(sh) - 0.5f, 0.0f, float(sh - 1));
                const int y0 = int(std::floor(sy)), y1 = std::min(y0 + 1, sh - 1);
                const float ty = sy - float(y0);
                for (int x = dx0; x < dx0 + dw; ++x) {
                    const float sx = std::clamp(((float(x - dx0) + 0.5f) / float(dw)) * float(sw) - 0.5f, 0.0f, float(sw - 1));
                    const int x0 = int(std::floor(sx)), x1 = std::min(x0 + 1, sw - 1);
                    const float tx = sx - float(x0);
                    const uint8_t* p00 = &src.rgba[4u * (size_t(y0) * size_t(sw) + size_t(x0))];
                    const uint8_t* p10 = &src.rgba[4u * (size_t(y0) * size_t(sw) + size_t(x1))];
                    const uint8_t* p01 = &src.rgba[4u * (size_t(y1) * size_t(sw) + size_t(x0))];
                    const uint8_t* p11 = &src.rgba[4u * (size_t(y1) * size_t(sw) + size_t(x1))];
                    float pr = 0, pg = 0, pb = 0, pa = 0;
                    const float ws[4] = { (1 - tx) * (1 - ty), tx * (1 - ty), (1 - tx) * ty, tx * ty };
                    const uint8_t* ps[4] = { p00, p10, p01, p11 };
                    for (int k = 0; k < 4; ++k) {
                        const float ka = float(ps[k][3]) / 255.0f;
                        pr += ws[k] * float(ps[k][0]) * ka;
                        pg += ws[k] * float(ps[k][1]) * ka;
                        pb += ws[k] * float(ps[k][2]) * ka;
                        pa += ws[k] * ka;
                    }
                    uint8_t* d = &out.rgba[4u * (size_t(y) * 256u + size_t(x))];
                    if (pa > 0.01f) {
                        d[0] = uint8_t(std::clamp(int(std::lround(pr / pa)), 0, 255));
                        d[1] = uint8_t(std::clamp(int(std::lround(pg / pa)), 0, 255));
                        d[2] = uint8_t(std::clamp(int(std::lround(pb / pa)), 0, 255));
                        d[3] = uint8_t(std::clamp(int(std::lround(pa * 255.0f)), 0, 255));
                    }
                }
            }
            kv.second = std::move(out);
            if (!patched_names.empty()) patched_names += ",";
            patched_names += kv.first + "(alpha)";
            continue;
        }
        std::vector<uint8_t> raw_mask(size_t(ow) * size_t(oh), 0), mask(size_t(ow) * size_t(oh), 0);
        for (int y = 0; y < oh; ++y)
            for (int x = 0; x < ow; ++x) {
                const uint8_t* p = &orig.rgba[4u * (size_t(y) * size_t(ow) + size_t(x))];
                if (std::max({ int(p[0]), int(p[1]), int(p[2]) }) > 52 || int(p[0]) - int(p[2]) > 14)
                    raw_mask[size_t(y) * size_t(ow) + size_t(x)] = 1;
            }
        for (int y = 0; y < oh; ++y)
            for (int x = 0; x < ow; ++x) {
                uint8_t hit = 0;
                for (int dy = -2; dy <= 2 && !hit; ++dy)
                    for (int dx = -2; dx <= 2; ++dx)
                        if (raw_mask[size_t(std::clamp(y + dy, 0, oh - 1)) * size_t(ow) + size_t(std::clamp(x + dx, 0, ow - 1))]) { hit = 1; break; }
                mask[size_t(y) * size_t(ow) + size_t(x)] = hit;
            }
        const Bytes cloth = inpaint_dark_surface(orig, mask, std::max(3, ow / 12), std::max(3, oh / 16));
        Pic out = upscale_bilinear_pic(cloth.data(), ow, oh, 256, 256);
        composite_wwf_scratch_cubic(out, logos.scratch, 30, 30, 196, 195);
        kv.second = std::move(out);
        if (!patched_names.empty()) patched_names += ",";
        patched_names += kv.first;
    }

    // 1b. Stage-specific 256x64 Attitude Era aprons & stage-front skirts containing censored WW scratch logos:
    //   - 0029 SmackDown '99 ring apron ([WW].COM -> [WWF].COM)
    //   - 0040 Judgment Day '98 stage skirt (left WW -> WWF)
    //   - 0046 St. Valentine's Day Massacre '99 stage skirt (top-left WW above M -> WWF)
    if (stage == "0029" || stage == "0040" || stage == "0046") {
        for (auto& kv : pics) {
            if (kv.second.w != 256 || kv.second.h != 64) continue;
            const Pic& orig = kv.second;
            auto count_box = [&](int x0, int y0, int x1, int y1, int& whites, int& reds, int& darks) {
                whites = reds = darks = 0;
                for (int y = y0; y <= y1; ++y)
                    for (int x = x0; x <= x1; ++x) {
                        const uint8_t* p = &orig.rgba[4u * (size_t(y) * 256u + size_t(x))];
                        if (p[0] > 165 && p[1] > 165 && p[2] > 165) ++whites;
                        else if (int(p[0]) > 105 && int(p[0]) > int(p[1]) + 35 && int(p[0]) > int(p[2]) + 35) ++reds;
                        else if (p[0] < 48 && p[1] < 48 && p[2] < 48) ++darks;
                    }
            };
            if (stage == "0029") {
                // SmackDown '99 apron: dark cloth on sides, WW in x=[82..120], ".COM" in x=[116..168]
                int ww_w, ww_r, ww_d, com_w, com_r, com_d, side_w, side_r, side_d;
                count_box(82, 8, 118, 54, ww_w, ww_r, ww_d);
                count_box(122, 22, 168, 48, com_w, com_r, com_d);
                count_box(8, 12, 64, 52, side_w, side_r, side_d);
                if (ww_w >= 90 && ww_r >= 4 && com_w >= 180 && side_d > 1400 && side_w < 30) {
                    std::vector<uint8_t> mask(256u * 64u, 0);
                    for (int y = 6; y <= 56; ++y)
                        for (int x = 80; x <= 122; ++x) {
                            // Preserve the circular white dot "." before COM at x=[115..123], y=[27..38]
                            if (x >= 115 && y >= 27 && y <= 38) continue;
                            const uint8_t* p = &orig.rgba[4u * (size_t(y) * 256u + size_t(x))];
                            if (std::max({ int(p[0]), int(p[1]), int(p[2]) }) > 48 || int(p[0]) - int(p[2]) > 14)
                                mask[size_t(y) * 256u + size_t(x)] = 1;
                        }
                    // Dilate 1px strictly inside WW sub-rect (never touching the dot)
                    std::vector<uint8_t> dmask = mask;
                    for (int y = 6; y <= 56; ++y)
                        for (int x = 80; x <= 121; ++x) {
                            if (x >= 114 && y >= 26 && y <= 39) continue;
                            for (int dy = -1; dy <= 1; ++dy)
                                for (int dx = -1; dx <= 1; ++dx)
                                    if (mask[size_t(y + dy) * 256u + size_t(x + dx)]) dmask[size_t(y) * 256u + size_t(x)] = 1;
                        }
                    Bytes cloth = orig.rgba;
                    for (int y = 6; y <= 56; ++y)
                        for (int x = 80; x <= 121; ++x) {
                            if (!dmask[size_t(y) * 256u + size_t(x)]) continue;
                            // Mirror cleanly from the adjacent unbranded black curtain on the left (x = 40..78)
                            const int sx = 78 - ((x - 80) % 36);
                            const uint8_t* s = &orig.rgba[4u * (size_t(y) * 256u + size_t(sx))];
                            uint8_t* d = &cloth[4u * (size_t(y) * 256u + size_t(x))];
                            d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; d[3] = 255;
                        }
                    Pic out = upscale_bilinear_pic(cloth.data(), 256, 64, 512, 128);
                    composite_wwf_scratch_cubic(out, logos.scratch, 148, 12, 86, 102);
                    kv.second = std::move(out);
                    if (!patched_names.empty()) patched_names += ",";
                    patched_names += kv.first + "(sd99_apron)";
                }
            } else if (stage == "0040") {
                // Judgment Day '98 stage skirt: WW on left x=[14..62], y=[6..59], big title x=[72..236]
                int ww_w, ww_r, ww_d, gap_w, gap_r, gap_d, title_w, title_r, title_d;
                count_box(14, 6, 62, 59, ww_w, ww_r, ww_d);
                count_box(63, 6, 70, 58, gap_w, gap_r, gap_d);
                count_box(76, 10, 224, 50, title_w, title_r, title_d);
                if (ww_w >= 100 && ww_r >= 10 && gap_w < 12 && (title_w + title_r) >= 200) {
                    Bytes cloth = orig.rgba;
                    for (int y = 4; y <= 61; ++y)
                        for (int x = 12; x <= 63; ++x) {
                            const int sx = (x < 38) ? (x % 11) : (64 + (x % 6));
                            const uint8_t* s = &orig.rgba[4u * (size_t(y) * 256u + size_t(sx))];
                            uint8_t* d = &cloth[4u * (size_t(y) * 256u + size_t(x))];
                            d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; d[3] = 255;
                        }
                    Pic out = upscale_bilinear_pic(cloth.data(), 256, 64, 512, 128);
                    composite_wwf_scratch_cubic(out, logos.scratch, 22, 10, 106, 108);
                    kv.second = std::move(out);
                    if (!patched_names.empty()) patched_names += ",";
                    patched_names += kv.first + "(jd98_skirt)";
                }
            } else if (stage == "0046") {
                // St. Valentine's Day Massacre '99 stage skirt: WW top-left x=[33..65], y=[1..32], red MASSACRE below
                int ww_w, ww_r, ww_d, left_w, left_r, left_d, mass_w, mass_r, mass_d;
                count_box(34, 2, 64, 26, ww_w, ww_r, ww_d);
                count_box(4, 6, 28, 56, left_w, left_r, left_d);
                count_box(48, 22, 210, 56, mass_w, mass_r, mass_d);
                if (ww_w >= 50 && left_w < 20 && mass_r >= 400) {
                    Bytes cloth = orig.rgba;
                    for (int y = 1; y <= 33; ++y)
                        for (int x = 32; x <= 66; ++x) {
                            const uint8_t* p = &orig.rgba[4u * (size_t(y) * 256u + size_t(x))];
                            // Erase only the white/silver WW strokes above/around the M and the red slash strictly left of M (x<=46)
                            const bool is_white_ww = (p[0] > 76 && p[1] > 76 && p[2] > 76 && (y <= 24 || x <= 56));
                            const bool is_left_slash = (x <= 46 && y >= 18 && y <= 33 && int(p[0]) > int(p[2]) + 16);
                            if (!is_white_ww && !is_left_slash) continue;
                            const int sx = 8 + (x % 20);
                            const uint8_t* s = &orig.rgba[4u * (size_t(y) * 256u + size_t(sx))];
                            uint8_t* d = &cloth[4u * (size_t(y) * 256u + size_t(x))];
                            d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; d[3] = 255;
                        }
                    Pic out = upscale_bilinear_pic(cloth.data(), 256, 64, 512, 128);
                    composite_wwf_scratch_cubic(out, logos.scratch, 64, 4, 70, 58);
                    kv.second = std::move(out);
                    if (!patched_names.empty()) patched_names += ",";
                    patched_names += kv.first + "(svdm99_skirt)";
                }
            }
        }
    }

    // 2. Ring turnbuckle pads ("ar_tb01" & Raw '97 secondary/emissive "ar_tb01_sc", 64x64 -> 256x256).
    for (auto& kv : pics) {
        const std::string lk = to_low(kv.first);
        if (lk != "ar_tb01" && lk != "ar_tb01_sc") continue;
        if (kv.second.w != 64 || kv.second.h != 64) continue;
        const Pic& orig = kv.second;
        const int ow = 64, oh = 64;
        std::vector<uint8_t> raw_mask(size_t(ow) * size_t(oh), 0), mask(size_t(ow) * size_t(oh), 0);
        for (int y = 10; y <= 43; ++y)
            for (int x = 11; x <= 56; ++x) {
                const uint8_t* p = &orig.rgba[4u * (size_t(y) * size_t(ow) + size_t(x))];
                if (std::max({ int(p[0]), int(p[1]), int(p[2]) }) > 60 || int(p[0]) - int(p[2]) > 14)
                    raw_mask[size_t(y) * size_t(ow) + size_t(x)] = 1;
            }
        for (int y = 0; y < oh; ++y)
            for (int x = 0; x < ow; ++x) {
                uint8_t hit = 0;
                for (int dy = -2; dy <= 2 && !hit; ++dy)
                    for (int dx = -2; dx <= 2; ++dx)
                        if (raw_mask[size_t(std::clamp(y + dy, 0, oh - 1)) * size_t(ow) + size_t(std::clamp(x + dx, 0, ow - 1))]) { hit = 1; break; }
                mask[size_t(y) * size_t(ow) + size_t(x)] = hit;
            }
        const Bytes vinyl = inpaint_dark_surface(orig, mask, 8, 9);
        Pic out = upscale_bilinear_pic(vinyl.data(), ow, oh, 256, 256);
        composite_wwf_scratch_cubic(out, logos.scratch, 45, 55, 166, 102);
        kv.second = std::move(out);
        if (!patched_names.empty()) patched_names += ",";
        patched_names += kv.first;
    }

    // 3, 4 & 5. Arena upper-stand fascia ribbons ("ad_1", "ad_2", and "ad_3", 64x64 -> 256x256; world U/V = 2.332).
    // Recreates clean, razor-sharp 256x256 Attitude Era WWF branding with authentic condensed lettering
    // (replacing smudged pixel-erased E->F edits on ad_1/ad_2 AND removing THQ's censored ShopZone scribbles on ad_3).
    for (auto& kv : pics) {
        const std::string lk = to_low(kv.first);
        const bool is_ad1 = (lk == "ad_1" || lk == "ad_1_sc");
        const bool is_ad2 = (lk == "ad_2" || lk == "ad_2_sc");
        const bool is_ad3 = (lk == "ad_3" || lk == "ad_3_sc");
        if (!is_ad1 && !is_ad2 && !is_ad3) continue;
        if (kv.second.w != 64 || kv.second.h != 64) continue;
        const Bytes& base = kv.second.rgba;
        auto sample_bg = [&](int x0, int y0, int x1, int y1, uint8_t& r, uint8_t& g, uint8_t& b) {
            int sr = 0, sg = 0, sb = 0, cnt = 0;
            for (int y = y0; y <= y1; ++y)
                for (int x = x0; x <= x1; ++x) {
                    const uint8_t* p = &base[4u * (size_t(y) * 64u + size_t(x))];
                    sr += p[0]; sg += p[1]; sb += p[2]; ++cnt;
                }
            r = uint8_t(cnt ? sr / cnt : 30);
            g = uint8_t(cnt ? sg / cnt : 30);
            b = uint8_t(cnt ? sb / cnt : 28);
        };
        auto fill_rect = [](Pic& pic, int x0, int y0, int x1, int y1, uint8_t r, uint8_t g, uint8_t b) {
            for (int y = std::max(0, y0); y < std::min(int(pic.h), y1); ++y)
                for (int x = std::max(0, x0); x < std::min(int(pic.w), x1); ++x) {
                    uint8_t* d = &pic.rgba[4u * (size_t(y) * size_t(pic.w) + size_t(x))];
                    d[0] = r; d[1] = g; d[2] = b; d[3] = 255;
                }
        };

        if (is_ad3) {
            // ad_3: Top half had censored/scribbled ShopZone; Bottom half has authentic "Please. Don't try this at home."
            uint8_t br = 30, bg = 30, bb = 28;
            sample_bg(0, 0, 5, 4, br, bg, bb);
            Pic out = upscale_bilinear_pic(base.data(), 64, 64, 256, 256);
            // Cleanly reconstruct top half (y=[0..127]) with Attitude Era crimson ShopZone ribbon + authentic WWF scratch:
            //   [ SHOP ]  [WWF Scratch]  [ ZONE ]
            fill_rect(out, 0, 0, 256, 128, br, bg, bb);
            // Deep Attitude Era crimson banner bar with subtle dark top/bottom pinstripe edge
            fill_rect(out, 6, 18, 250, 110, 138, 24, 22);
            fill_rect(out, 6, 22, 250, 106, 162, 30, 26);
            // Clean dark badge backing behind central WWF scratch emblem so white strokes pop cleanly at distance
            fill_rect(out, 98, 12, 158, 116, br, bg, bb);
            draw_sdf_text_banner(out, "SHOP", 14, 30, 18, 68, 20, 0.145f, 0.082f, 244, 240, 230);
            draw_sdf_text_banner(out, "ZONE", 164, 30, 18, 68, 20, 0.145f, 0.082f, 244, 240, 230);
            composite_wwf_scratch_cubic(out, logos.scratch, 101, 10, 54, 108);
            kv.second = std::move(out);
            if (!patched_names.empty()) patched_names += ",";
            patched_names += kv.first;
            continue;
        }

        int br_bright = 0;
        for (int y = 44; y <= 51; ++y)
            for (int x = 42; x <= 58; ++x)
                if (base[4u * (size_t(y) * 64u + size_t(x))] > 140) ++br_bright;
        const bool is_wwethq_board = (br_bright >= 20);

        if (is_wwethq_board) {
            uint8_t br = 30, bg = 30, bb = 28, b2r = 34, b2g = 34, b2b = 34;
            sample_bg(0, 0, 4, 4, br, bg, bb);
            sample_bg(56, 35, 62, 40, b2r, b2g, b2b);
            Pic out = upscale_bilinear_pic(base.data(), 64, 64, 256, 256);
            // Clean top half: centered WWF Attitude Scratch on sampled dark background
            fill_rect(out, 0, 0, 256, 128, br, bg, bb);
            composite_wwf_scratch_cubic(out, logos.scratch, 100, 8, 56, 112);
            // Clean bottom right half: replace blurry/smudged WWE.THQ.COM with crisp vector-rendered WWF.THQ.COM
            fill_rect(out, 88, 140, 252, 242, b2r, b2g, b2b);
            draw_sdf_text_banner(out, "WWF.THQ.COM", 94, 162, 13, 58, 15, 0.155f, 0.088f, 232, 232, 230);
            kv.second = std::move(out);
        } else {
            uint8_t br = 30, bg = 30, bb = 28;
            sample_bg(58, 0, 63, 4, br, bg, bb);
            Pic out = upscale_bilinear_pic(base.data(), 64, 64, 256, 256);
            // Clean top half: WWF Attitude Scratch + crisp vector-rendered WWF.COM (replaces smudged E->F edit)
            fill_rect(out, 0, 0, 256, 128, br, bg, bb);
            composite_wwf_scratch_cubic(out, logos.scratch, 16, 10, 54, 108);
            draw_sdf_text_banner(out, "WWF.COM", 82, 26, 21, 76, 23, 0.145f, 0.082f, 236, 236, 234);
            kv.second = std::move(out);
        }
        if (!patched_names.empty()) patched_names += ",";
        patched_names += kv.first;
    }

    // Diagnostic audit: log any other textures with wwe/tb/ad_/apron/logo names so we can verify full coverage.
    for (const auto& kv : pics) {
        const std::string lk = to_low(kv.first);
        if (lk == "wwe_logo" || lk.rfind("wwe_logo", 0) == 0 || lk == "ar_tb01" || lk == "ar_tb01_sc" ||
            lk == "ad_1" || lk == "ad_1_sc" || lk == "ad_2" || lk == "ad_2_sc" || lk == "ad_3" || lk == "ad_3_sc") continue;
        if (lk.find("wwe") != std::string::npos || lk.find("ar_tb") != std::string::npos || lk.find("ad_") != std::string::npos || lk.find("apron") != std::string::npos || lk.find("logo") != std::string::npos) {
            if (!other_brand_names.empty()) other_brand_names += ",";
            other_brand_names += kv.first + "(" + std::to_string(kv.second.w) + "x" + std::to_string(kv.second.h) + ")";
        }
    }
    fprintf(stderr, "[wwf_logos] stage %s: patched=[%s] other=[%s]\n",
            stage.c_str(), patched_names.c_str(), other_brand_names.c_str());
}

}  // namespace

// Makes a whole arena file (W13A) from a stage of the arena pack by the
// recipe: unpacks the stage's parts, lights them as WWE '13 lights a stage in
// a match, places and scales them to the game's ring, and writes textures,
// vertices, draws and lights. The optional outputs receive what the walk-in,
// the far crowd, the ring and the barricade need. why says what was wrong
// when it fails.
bool make_picture(const std::vector<uint8_t>& bg, const Recipe& r, std::vector<uint8_t>& out, std::string& why, size_t* triangles,
                  WalkInput* walk, std::string* far_rows, RingMade* ring_made, Barricade* barricade) {
    if (walk) { walk->set.clear(); walk->crowd.clear(); walk->screens.clear(); }
    if (barricade) { barricade->segs.clear(); barricade->back = -1; }
    std::vector<std::array<double, 4>> bar_raw;
    // the stage's parts (the last directory entry of that name, as arena_pack.py's loop leaves it), each unpacked
    std::optional<Entry> stage;
    for (const Entry& e : epac(bg)) if (e.tag == "STG" && e.name == r.stage) stage = e;
    if (!stage || stage->off >= bg.size()) { why = "the arena pack has no stage " + r.stage; return false; }
    std::vector<std::pair<uint32_t, Bytes>> parts;
    Bytes light_model_part, flag_text;                 // (part 30000: the stage's light model; part 50001: its parts' draw flags)
    for (auto& [id, raw] : pach(slice(bg, stage->off, stage->size))) {
        Bytes d;
        if (raw.size() >= 4 && !std::memcmp(raw.data(), "BPE ", 4)) { if (!bpe_unpack(raw.data(), raw.size(), d)) d.clear(); }
        else d = std::move(raw);
        if (id == 30000) light_model_part = d;
        if (id == 50001) flag_text = d;
        parts.push_back({ id, std::move(d) });
    }
    if (parts.empty()) { why = "stage " + r.stage + " isn't a model pack"; return false; }
    std::map<std::string, Pic> pics;
    for (const auto& [id, d] : parts) if (is_texlist(d)) take_pictures(d, pics);
    apply_wwf_era_logos(r.stage, r.wwf_logos, pics);
    const std::map<uint32_t, uint32_t> flags = part_flags(flag_text);
    // the stage's light, as WWE '13 sets it for a stage model in a match (light_rules; docs/WWE13.md "The stage's light"): the light
    // model's nodes for slots first_slot .. + count - 1 (the three lights) and amb_slot (the ambient); a part with l(n) takes node n's
    // colour as its ambient (8013F38C gives each distinct l(n) of the stage's models a slot -- at most 20 -- if the model has the node)
    if (!r.light.known) { why = "the stage's light rules weren't read"; return false; }
    std::map<std::string, LightNode> nodes;
    if (light_model_part.empty()) { why = "stage " + r.stage + " has no light model (part 30000)"; return false; }
    if (!light_model(light_model_part, nodes, why)) return false;
    auto node = [&](uint32_t id) -> const LightNode* { const auto it = nodes.find(std::to_string(id)); return it == nodes.end() ? nullptr : &it->second; };
    std::array<uint32_t, 3> lcol{}; std::array<std::array<float, 3>, 3> lpos{};
    for (uint32_t i = 0; i < r.light.count; i++) {
        const LightNode* L = node(r.light.node_base + r.light.first_slot + i);
        if (!L || !L->col || !L->turn) { why = "stage " + r.stage + "'s light model has no light " + std::to_string(r.light.node_base + r.light.first_slot + i); return false; }
        const float sc = i == r.light.other_light ? r.light.scale_one : r.light.scale_two;
        for (int c = 0; c < 3; c++) {
            const float v = float(std::min(1.0f, std::max(0.0f, L->rgb[c])) * sc);                  // (8070A8C4 clamps to 0..1)
            lcol[i] |= uint32_t(v >= r.light.clamp ? 255 : int(v)) << (16 - 8 * c);
        }
        // its direction: (0, 1, 0) turned about x (807736xx: the node's turn applied to (0, 1, 0)); then 806F28A0's place
        const double a = double(L->ax) * 3.14159265358979323846 / 2147483648.0;
        const float d[3] = { 0.0f, float(std::cos(a)), float(std::sin(a)) };
        lpos[i] = { float(d[0] * r.light.dist), float(float(r.light.flip * d[1]) * r.light.dist), float(float(r.light.flip * d[2]) * r.light.dist) };
    }
    const LightNode* A = node(r.light.node_base + r.light.amb_slot);
    if (!A || !A->col) { why = "stage " + r.stage + "'s light model has no ambient " + std::to_string(r.light.node_base + r.light.amb_slot); return false; }
    float arg[3]; for (int c = 0; c < 3; c++) arg[c] = std::min(1.0f, std::max(0.0f, A->rgb[c]));
    const uint32_t stage_amb = amb_of(r.light, arg);
    const std::map<uint32_t, uint32_t> plights = part_lights(flag_text);
    std::map<uint32_t, uint32_t> part_amb;                 // (a part's ambient register)
    {
        std::map<uint32_t, int> slot;
        for (const auto& [pid, d] : parts) {
            if (!is_yobj(d) || (r.rules.known && pid >= r.rules.models_end)) continue;
            const auto it = plights.find(pid);
            if (it == plights.end() || !it->second) continue;
            const LightNode* L = node(it->second);
            if (!L || !L->col) continue;                    // (8076B6A4: no such node -- no light)
            if (!slot.count(it->second)) { if (slot.size() >= 20) { why = "stage " + r.stage + " names more than 20 lights"; return false; } slot[it->second] = int(slot.size()); }
            part_amb[pid] = amb_of(r.light, L->rgb);
        }
    }
    auto amb_for = [&](uint32_t pid) { const auto it = part_amb.find(pid); return it == part_amb.end() ? stage_amb : it->second; };
    std::map<std::string, int> tex_index;
    std::vector<std::string> tex_list;
    struct Corner { std::array<float, 3> p; std::array<double, 2> uv; Bytes c; bool aisle; std::array<float, 3> n; };
    using Key = std::tuple<int, uint32_t, uint32_t>;                                    // (picture, part's flags, its ambient)
    std::map<Key, std::vector<std::array<Corner, 3>>> by_tex;                             // (a picture's triangles by their part's flags and ambient)
    struct FarTri { std::array<Corner, 3> tri; uint32_t flags, amb; };
    std::vector<FarTri> far_tris;                                                         // (the far crowd's triangles, their part's flags and ambient)
    std::vector<std::pair<std::array<P3, 3>, std::array<std::array<double, 2>, 3>>> seats;   // (the seat picture's points and uvs)
    if (far_rows) far_rows->clear();
    std::map<uint32_t, bool> have;
    for (const auto& [pid, d] : parts) have[pid] = true;
    // (wwe13crowd step 13) the stage's movie screens: WWE '13's movie parts (other systems' parts, past the stage's models), each
    // mesh with the recipe's screen picture names its triangles -- the picture across it as the part lays it, its uvs taken to
    // 0..1 over their own span (a part laying out another movie's shape: 808's 0..0.6875). A mesh with the very points of a screen
    // already taken is the same screen (another movie layout): left out. Its plane and box: for its still picture, below.
    struct Screen { std::vector<std::array<Corner, 3>> tris; std::vector<std::array<std::array<float, 3>, 3>> raw_tris; std::vector<std::array<float, 3>> pts; P3 lo, hi, n, p0; uint32_t role = SCREEN_ROLE_TITANTRON; };
    std::vector<Screen> screens;
    if (!r.screens.empty() && r.rules.known) {
        const bool have_803 = have.count(803u) != 0;
        for (const auto& [pid, d] : parts) {
            if (!is_yobj(d) || pid < r.rules.models_end) continue;
            // pid 800 is an alternate full-frame Titantron layout; skip it when pid 803 is present,
            // but keep 801 (arena MOV wall), 803 (full Titantron), 804 (wrestler MVSW wall),
            // 806 (wrestler minitron), 807 (arena minitron), 808 (split Titantron), and 809 (LED ribbon).
            if (pid == 800 && have_803) continue;
            std::vector<Mesh> meshes;
            std::vector<std::string> names;
            if (!read_yobj(d, meshes, names)) continue;
            apply_rigid_bones(d, meshes);
            for (Mesh& m : meshes) {
                std::vector<const Tri*> mine;
                std::string matched_tex;
                for (const Tri& t : m.tris) {
                    std::string tname;
                    if (t.tex >= 0 && size_t(t.tex) < names.size()) { tname = names[size_t(t.tex)]; tname = tname.substr(0, tname.find('.')); }
                    if (!tname.empty() && any_in(lower(tname), r.screens)) {
                        mine.push_back(&t);
                        if (matched_tex.empty()) matched_tex = lower(tname);
                    }
                }
                if (mine.empty()) continue;
                uint32_t role = SCREEN_ROLE_TITANTRON;
                if (pid == 803 || pid == 800) role = SCREEN_ROLE_TITANTRON;
                else if (pid == 808) role = SCREEN_ROLE_TITANTRON_SPLIT;
                else if (pid == 804) role = SCREEN_ROLE_WALL_WRESTLER;
                else if (pid == 801) role = SCREEN_ROLE_WALL_ARENA;
                else if (pid == 806) role = SCREEN_ROLE_MINI_WRESTLER;
                else if (pid == 807) role = SCREEN_ROLE_MINI_ARENA;
                else if (pid == 809) role = SCREEN_ROLE_BANNER;
                else if (matched_tex.find("header_wall") != std::string::npos) role = SCREEN_ROLE_WALL_WRESTLER;
                else if (matched_tex.find("arena_movie") != std::string::npos) role = SCREEN_ROLE_BANNER;
                double u0 = 1e30, u1 = -1e30, v0 = 1e30, v1 = -1e30;
                bool ok = true;
                std::vector<std::array<float, 3>> pts;
                for (const Tri* t : mine)
                    for (int k = 0; k < 3; k++) {
                        const uint16_t pi = t->v[k][0], ui = t->v[k][2];
                        if (pi >= m.pos.size() || ui >= m.uv.size()) { ok = false; break; }
                        u0 = std::min(u0, m.uv[ui][0]); u1 = std::max(u1, m.uv[ui][0]); v0 = std::min(v0, m.uv[ui][1]); v1 = std::max(v1, m.uv[ui][1]);
                        if (std::find(pts.begin(), pts.end(), m.pos[pi]) == pts.end()) pts.push_back(m.pos[pi]);
                    }
                if (!ok || !(u1 > u0) || !(v1 > v0) || pts.size() < 3) continue;
                Screen s;
                s.role = role;
                s.pts = pts;
                s.lo = s.hi = dbl(pts[0]);
                for (const auto& p : pts) for (int c = 0; c < 3; c++) { s.lo[size_t(c)] = std::min(s.lo[size_t(c)], double(p[size_t(c)])); s.hi[size_t(c)] = std::max(s.hi[size_t(c)], double(p[size_t(c)])); }
                const P3 a = dbl(m.pos[mine[0]->v[0][0]]), b = dbl(m.pos[mine[0]->v[1][0]]), c = dbl(m.pos[mine[0]->v[2][0]]);
                const P3 e1 = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, e2 = { c[0] - a[0], c[1] - a[1], c[2] - a[2] };
                P3 n = { e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0] };
                const double len = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
                if (!(len > 0)) continue;
                for (double& x : n) x /= len;
                s.n = n; s.p0 = a;
                bool same = false;
                for (const Screen& o : screens) {
                    if (o.role != s.role) continue;
                    const double ndot = std::fabs(o.n[0] * s.n[0] + o.n[1] * s.n[1] + o.n[2] * s.n[2]);
                    if (ndot > 0.99 &&
                        std::fabs(o.lo[0] - s.lo[0]) <= 2.0 && std::fabs(o.hi[0] - s.hi[0]) <= 2.0 &&
                        std::fabs(o.lo[1] - s.lo[1]) <= 2.0 && std::fabs(o.hi[1] - s.hi[1]) <= 2.0 &&
                        std::fabs(o.lo[2] - s.lo[2]) <= 2.0 && std::fabs(o.hi[2] - s.hi[2]) <= 2.0) {
                        same = true; break;
                    }
                }
                if (same) continue;
                for (const Tri* t : mine) {
                    s.raw_tris.push_back({ m.pos[t->v[0][0]], m.pos[t->v[1][0]], m.pos[t->v[2][0]] });
                }
                for (auto& p : m.pos) if (r.ring.on) p = ring_fit(r.ring, r.ring.ring_nm / r.scale, p);
                double zmin = m.pos[0][2], zmax = m.pos[0][2];
                for (const auto& p : m.pos) { zmin = std::min<double>(zmin, p[2]); zmax = std::max<double>(zmax, p[2]); }
                const bool aisle = r.fit_aisle && zmin >= r.fit.aisle_min && zmax <= r.fit.aisle_max;
                // Preserve exact YOBJ UVs for every movie screen role so Titantron (803/808),
                // Header/Wall (801/804), Minitron (806/807), and LED Ribbon (809) match WWE '13 1:1.
                for (const Tri* t : mine) {
                    std::array<Corner, 3> tri;
                    for (int k = 0; k < 3; k++) {
                        const uint16_t pi = t->v[k][0], ci = t->v[k][1], ui = t->v[k][2];
                        tri[size_t(k)] = { m.pos[pi], { m.uv[ui][0], m.uv[ui][1] },
                                           ci < m.col.size() ? m.col[ci] : Bytes{ 255, 255, 255, 255 }, aisle,
                                           pi < m.nrm.size() ? m.nrm[pi] : std::array<float, 3>{ 0.0f, -1.0f, 0.0f } };
                    }
                    s.tris.push_back(tri);
                }
                screens.push_back(std::move(s));
            }
        }
    }
    // Feed vertical movie screens (Titantron, Walltron, Minitron -- excluding aerial LED ribbon banners) into
    // walk->set and walk->screens so low-Y video walls are solid collidable geometry and never receive a fake door.
    if (walk && r.walk && !screens.empty()) {
        for (const Screen& s : screens) {
            if (s.role == SCREEN_ROLE_BANNER) continue;
            for (const auto& tri : s.tris) {
                const double tzmin = std::min({ double(tri[0].p[2]), double(tri[1].p[2]), double(tri[2].p[2]) });
                const double tzmax = std::max({ double(tri[0].p[2]), double(tri[1].p[2]), double(tri[2].p[2]) });
                if (tzmax < r.walk_min || tzmin > r.walk_max) continue;
                wwe13_walk::Tri w;
                for (int k = 0; k < 3; k++) {
                    w[size_t(k)] = { double(tri[size_t(k)].p[0]) * r.scale, -double(tri[size_t(k)].p[1]) * r.scale, double(tri[size_t(k)].p[2]) * r.scale };
                }
                const double ymin = std::min({ w[0][1], w[1][1], w[2][1] });
                if (ymin < 420.0) {
                    walk->set.push_back(w);
                    walk->screens.push_back(w);
                }
            }
        }
    }
    // Match static stage triangles lying directly on a movie screen (flat plane+box or curved/multi-panel
    // vertex match, such as RAW/SmackDown pid 74 or WM28 pid 56/65) so static placeholders hide cleanly
    // whenever their movie role is active instead of Z-fighting.
    bool have_wall_w = false;
    for (const Screen& s : screens) if (s.role == SCREEN_ROLE_WALL_WRESTLER) { have_wall_w = true; break; }
    auto pt_near_screen = [](const std::array<float, 3>& q, const Screen& s, double tol) -> bool {
        if (double(q[0]) < s.lo[0] - tol || double(q[0]) > s.hi[0] + tol ||
            double(q[1]) < s.lo[1] - tol || double(q[1]) > s.hi[1] + tol ||
            double(q[2]) < s.lo[2] - tol || double(q[2]) > s.hi[2] + tol) return false;
        const float ftol = float(tol);
        for (const auto& r : s.pts) {
            if (std::fabs(q[0] - r[0]) <= ftol && std::fabs(q[1] - r[1]) <= ftol && std::fabs(q[2] - r[2]) <= ftol) return true;
        }
        // Also match vertices lying on a subdivided flat screen triangle (e.g. RAW pid 74 left wall).
        for (const auto& st : s.raw_tris) {
            const float x0 = std::min({ st[0][0], st[1][0], st[2][0] }), x1 = std::max({ st[0][0], st[1][0], st[2][0] });
            const float y0 = std::min({ st[0][1], st[1][1], st[2][1] }), y1 = std::max({ st[0][1], st[1][1], st[2][1] });
            const float z0 = std::min({ st[0][2], st[1][2], st[2][2] }), z1 = std::max({ st[0][2], st[1][2], st[2][2] });
            if (q[0] < x0 - ftol || q[0] > x1 + ftol || q[1] < y0 - ftol || q[1] > y1 + ftol || q[2] < z0 - ftol || q[2] > z1 + ftol) continue;
            const P3 a = dbl(st[0]), b = dbl(st[1]), c = dbl(st[2]);
            const P3 e1 = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, e2 = { c[0] - a[0], c[1] - a[1], c[2] - a[2] };
            const P3 tn = { e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0] };
            const double tl = std::sqrt(tn[0] * tn[0] + tn[1] * tn[1] + tn[2] * tn[2]);
            if (tl <= 1e-6) continue;
            const double dist = ((double(q[0]) - a[0]) * tn[0] + (double(q[1]) - a[1]) * tn[1] + (double(q[2]) - a[2]) * tn[2]) / tl;
            if (std::fabs(dist) <= tol) return true;
        }
        return false;
    };
    auto on_screen_role_tri = [&](const std::array<float, 3>& p0, const std::array<float, 3>& p1, const std::array<float, 3>& p2, uint32_t pf_val) -> int {
        const bool is_game_only = (pf_val & GAME_ONLY) != 0u && (pf_val & ADDED) == 0u;
        // Permanent borders/cabinets (GAME_ONLY == 0) must sit strictly coplanar (<= 0.5u) to be considered a
        // screen still; prevents hiding metallic frames behind video walls (e.g. Extreme Rules d[29]/d[39]).
        const double tol = is_game_only ? 2.5 : 0.5;
        const std::array<float, 3> mid = { (p0[0] + p1[0] + p2[0]) / 3.0f, (p0[1] + p1[1] + p2[1]) / 3.0f, (p0[2] + p1[2] + p2[2]) / 3.0f };
        for (const Screen& s : screens) {
            if (s.role == SCREEN_ROLE_TITANTRON_SPLIT || s.role == SCREEN_ROLE_MINI_WRESTLER) continue;
            if (s.role == SCREEN_ROLE_WALL_ARENA && have_wall_w) continue;
            const bool h0 = pt_near_screen(p0, s, tol), h1 = pt_near_screen(p1, s, tol), h2 = pt_near_screen(p2, s, tol);
            if (h0 && h1 && h2) return int(s.role);
            if (is_game_only) {
                // Catch GAME_ONLY screen-tip triangles whose inner edge penetrates coplanar with a movie screen
                // (e.g. Extreme Rules '13 X-blade tips at dZ=0) or sits slightly in front of an LED apron (<= 8u).
                const int hits_tight = int(pt_near_screen(p0, s, 1.0)) + int(pt_near_screen(p1, s, 1.0)) + int(pt_near_screen(p2, s, 1.0));
                if (hits_tight >= 2 || (hits_tight >= 1 && pt_near_screen(mid, s, 1.0))) return int(s.role);
                if (pt_near_screen(p0, s, 8.0) && pt_near_screen(p1, s, 8.0) && pt_near_screen(p2, s, 8.0)) return int(s.role);
            }
        }
        return -1;
    };
    for (const auto& [pid, d] : parts) {
        if (!is_yobj(d)) continue;
        // (WWE '13's rules: the stage's models are its parts 0 .. N-1; a barricade corner 190 + i, and its sign 194 + i, stand at
        //  the i-th place of the barricade's table -- a translation)
        const std::array<float, 3>* place = nullptr;
        if (r.rules.known) {
            if (pid >= r.rules.models_end) continue;
            for (size_t i = 0; i < r.rules.corners.size(); i++)
                if (pid == r.rules.corner_first + i || (pid == r.rules.sign_first + i && have.count(uint32_t(r.rules.corner_first + i)))) place = &r.rules.corners[i];
        }
        std::vector<Mesh> meshes;
        std::vector<std::string> names;
        if (!read_yobj(d, meshes, names)) continue;
        // Skip static empty announce chairs (pid 7 on padded stages, pid 8 on 0039/0043, pid 9 on guardrail stages) -- replaced by
        // JR & King's own chair.w13; identify by textures chair_00..02 so pid 7 banners/tables and 0048 floor chairs are kept.
        {
            bool any_tex = false, all_chair = true;
            for (const Mesh& m : meshes)
                for (const Tri& t : m.tris)
                    if (t.tex >= 0 && size_t(t.tex) < names.size()) {
                        const std::string nm = lower(names[size_t(t.tex)].substr(0, names[size_t(t.tex)].find('.')));
                        if (nm.empty()) continue;
                        any_tex = true;
                        if (nm != "chair_00" && nm != "chair_01" && nm != "chair_02") { all_chair = false; break; }
                    }
            if (any_tex && all_chair) continue;
        }
        apply_rigid_bones(d, meshes);
        const bool is_bar_pid = barricade && (pid == 2 || (r.rules.known && pid >= r.rules.corner_first && pid < r.rules.corner_first + r.rules.corners.size()));
        for (Mesh& m : meshes) {
            std::vector<std::array<float, 3>> raw_pos;
            if (!screens.empty() && !place) raw_pos = m.pos;
            if (place) for (auto& p : m.pos) for (int c = 0; c < 3; c++) p[size_t(c)] = float(double(p[size_t(c)]) + double((*place)[size_t(c)]));
            if (r.ring.on) for (auto& p : m.pos) p = ring_fit(r.ring, r.ring.ring_nm / r.scale, p);
            double zmin = 0, zmax = 0;
            if (!m.pos.empty()) { zmin = zmax = m.pos[0][2]; for (const auto& p : m.pos) { zmin = std::min<double>(zmin, p[2]); zmax = std::max<double>(zmax, p[2]); } }
            const bool aisle = r.fit_aisle && zmin >= r.fit.aisle_min && zmax <= r.fit.aisle_max;
            for (const Tri& t : m.tris) {
                std::string tname;
                if (t.tex >= 0 && size_t(t.tex) < names.size()) { tname = names[size_t(t.tex)]; tname = tname.substr(0, tname.find('.')); }
                if (tname.empty() || !pics.count(tname) || any_in(lower(tname), r.skip)) continue;
                const bool is_far = any_in(lower(tname), r.far_tier);
                if (!is_far && !tex_index.count(tname)) { tex_index[tname] = int(tex_list.size()); tex_list.push_back(tname); }
                const auto pf = flags.find(pid);
                const uint32_t pf_val = pf == flags.end() ? 0u : pf->second;
                if (pf_val & EVENTS_ONLY) continue;
                const uint32_t cull = (t.mat >= 0 && size_t(t.mat) < m.mat_flags.size() && (m.mat_flags[size_t(t.mat)] & 1u)) ? 0u : DRAW_CULL_BACK;
                std::array<Corner, 3> tri;
                bool ok = true;
                for (int k = 0; k < 3 && ok; k++) {
                    const uint16_t pi = t.v[k][0], ci = t.v[k][1], ui = t.v[k][2];
                    if (pi >= m.pos.size() || ui >= m.uv.size()) { ok = false; break; }
                    tri[size_t(k)] = { m.pos[pi], m.uv[ui], ci < m.col.size() ? m.col[ci] : Bytes{ 255, 255, 255, 255 }, aisle,
                                       pi < m.nrm.size() ? m.nrm[pi] : std::array<float, 3>{ 0.0f, -1.0f, 0.0f } };
                }
                uint32_t still = 0u;
                if (ok && !is_far && !raw_pos.empty()) {
                    const int sr = on_screen_role_tri(raw_pos[t.v[0][0]], raw_pos[t.v[1][0]], raw_pos[t.v[2][0]], pf_val);
                    if (sr >= 0) still = DRAW_SCREEN_STILL | (uint32_t(sr) << DRAW_SCREEN_ROLE_SHIFT);
                }
                if (ok && is_far) far_tris.push_back({ tri, pf_val | cull, amb_for(pid) });
                else if (ok) {
                    by_tex[Key{ tex_index[tname], pf_val | still | cull, amb_for(pid) }].push_back(tri);
                    if (!r.seat_picture.empty() && tname == r.seat_picture)
                        seats.push_back({ { dbl(tri[0].p), dbl(tri[1].p), dbl(tri[2].p) }, { tri[0].uv, tri[1].uv, tri[2].uv } });
                }
                // Extract ringside barricade inner-face edges from pid 2 and corners 190..193 at y in [10, 90]
                if (ok && is_bar_pid) {
                    double p[3][3];
                    for (int k = 0; k < 3; k++) {
                        p[k][0] = -double(tri[size_t(k)].p[0]) * r.scale;
                        p[k][1] = -double(tri[size_t(k)].p[1]) * r.scale;
                        p[k][2] = double(tri[size_t(k)].p[2]) * r.scale;
                    }
                    const double y_lo = std::min({ p[0][1], p[1][1], p[2][1] }), y_hi = std::max({ p[0][1], p[1][1], p[2][1] });
                    if (y_hi >= 20.0 && y_lo <= 80.0) {
                        const double e1[3] = { p[1][0] - p[0][0], p[1][1] - p[0][1], p[1][2] - p[0][2] };
                        const double e2[3] = { p[2][0] - p[0][0], p[2][1] - p[0][1], p[2][2] - p[0][2] };
                        // GX CW front face -> front normal = e2 x e1
                        double nx = e2[1] * e1[2] - e2[2] * e1[1], ny = e2[2] * e1[0] - e2[0] * e1[2], nz = e2[0] * e1[1] - e2[1] * e1[0];
                        const double nl = std::sqrt(nx * nx + ny * ny + nz * nz);
                        if (nl > 1e-3 && std::fabs(ny / nl) <= 0.3) {
                            nx /= nl; nz /= nl;
                            double best_d2 = -1.0; int ia = 0, ib = 1;
                            for (int a = 0; a < 3; a++) for (int b = a + 1; b < 3; b++) {
                                const double d2 = (p[a][0] - p[b][0]) * (p[a][0] - p[b][0]) + (p[a][2] - p[b][2]) * (p[a][2] - p[b][2]);
                                if (d2 > best_d2) { best_d2 = d2; ia = a; ib = b; }
                            }
                            if (best_d2 >= 8.0 * 8.0) {
                                double ax = p[ia][0], az = p[ia][2], bx = p[ib][0], bz = p[ib][2];
                                if (std::max(az, bz) <= 640.0) {
                                    const double mx = 0.5 * (ax + bx), mz = 0.5 * (az + bz), dist = std::hypot(mx, mz);
                                    if (dist > 1.0 && ((-mx) * nx + (-mz) * nz) >= 0.45 * dist) {
                                        if ((bz - az) * nx + (-(bx - ax)) * nz < 0.0) { std::swap(ax, bx); std::swap(az, bz); }
                                        const double dx = bx - ax, dz = bz - az, sl = std::hypot(dx, dz);
                                        if (!(sl < 40.0 && std::fabs(dx * mx + dz * mz) > 0.5 * sl * dist))
                                            bar_raw.push_back({ ax, az, bx, bz });
                                    }
                                }
                            }
                        }
                    }
                }
                // (the walk's triangles in No Mercy's gameplay/collision coordinates: the stage/crowd draw tree renders arena.w13's
                //  X_w13 = -p[0]*scale at gameplay x = -X_w13 = +p[0]*scale because set_frame_camera negates Z)
                const bool in_crowd = any_in(lower(tname), r.crowd);
                if (ok && walk && r.walk) {
                    if (in_crowd) {
                        wwe13_walk::Tri w;
                        for (int k = 0; k < 3; k++) w[size_t(k)] = { double(tri[size_t(k)].p[0]) * r.scale, -double(tri[size_t(k)].p[1]) * r.scale, double(tri[size_t(k)].p[2]) * r.scale };
                        walk->crowd.push_back(w);
                    } else if ((pf_val & (ADDED | NO_Z)) == 0 && (pid != 0 || r.walk_p.x_max > 0)) {
                        const double tzmin = std::min({ double(tri[0].p[2]), double(tri[1].p[2]), double(tri[2].p[2]) });
                        const double tzmax = std::max({ double(tri[0].p[2]), double(tri[1].p[2]), double(tri[2].p[2]) });
                        const double y_lim = r.walk_p.x_max > 0 ? 140.0 : 400.0;
                        wwe13_walk::Tri w;
                        for (int k = 0; k < 3; k++) w[size_t(k)] = { double(tri[size_t(k)].p[0]) * r.scale, -double(tri[size_t(k)].p[1]) * r.scale, double(tri[size_t(k)].p[2]) * r.scale };
                        if (tzmax >= r.walk_min && tzmin <= r.walk_max && std::min({ w[0][1], w[1][1], w[2][1] }) < y_lim)
                            walk->set.push_back(w);
                    }
                }
            }
        }
    }
    if (barricade) build_barricade(bar_raw, r.walk, r.walk_p.aisle_x, *barricade);
    if (!far_tris.empty()) {
        // the seat picture's size in the world (the mean length of one uv unit along u and v over the triangles it is drawn on)
        double su = 0.0, sv = 0.0;
        int n = 0;
        for (const auto& [P, U] : seats) {
            const P3 e1 = { P[1][0] - P[0][0], P[1][1] - P[0][1], P[1][2] - P[0][2] }, e2 = { P[2][0] - P[0][0], P[2][1] - P[0][1], P[2][2] - P[0][2] };
            const double du1 = U[1][0] - U[0][0], dv1 = U[1][1] - U[0][1], du2 = U[2][0] - U[0][0], dv2 = U[2][1] - U[0][1];
            const double det = du1 * dv2 - du2 * dv1;
            if (det == 0) continue;
            P3 pu, pv;
            for (int k = 0; k < 3; k++) { pu[size_t(k)] = (e1[size_t(k)] * dv2 - e2[size_t(k)] * dv1) / det; pv[size_t(k)] = (e2[size_t(k)] * du1 - e1[size_t(k)] * du2) / det; }
            su += std::sqrt(pu[0] * pu[0] + pu[1] * pu[1] + pu[2] * pu[2]);
            sv += std::sqrt(pv[0] * pv[0] + pv[1] * pv[1] + pv[2] * pv[2]);
            n++;
        }
        const bool dens_ok = n > 0;
        const std::array<double, 2> dens = { dens_ok ? su / n : 0.0, dens_ok ? sv / n : 0.0 };
        // paired into quads: two triangles sharing an edge, both standing or both sloped, in order, the first later one that fits
        // (for sloped tiers, require coplanar face normals and a 2-top / 2-bottom height split so adjacent curved-bowl sections
        //  sharing a side edge never form a 1-top / 3-bottom quad that cascades spectators out across the balcony/ribbon board)
        auto unit_normal = [](const P3& a, const P3& b, const P3& c) -> P3 {
            const P3 u = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
            const P3 v = { c[0] - a[0], c[1] - a[1], c[2] - a[2] };
            const P3 n = { u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0] };
            const double len = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
            return len > 1e-12 ? P3{ n[0] / len, n[1] / len, n[2] / len } : P3{ 0.0, 0.0, 0.0 };
        };
        std::vector<bool> used(far_tris.size(), false);
        for (size_t i = 0; i < far_tris.size(); i++) {
            if (used[i]) continue;
            used[i] = true;
            const std::vector<P3> pa = { dbl(far_tris[i].tri[0].p), dbl(far_tris[i].tri[1].p), dbl(far_tris[i].tri[2].p) };
            const bool va = vertical(pa[0], pa[1], pa[2]);
            const P3 na = va ? P3{ 0.0, 0.0, 0.0 } : unit_normal(pa[0], pa[1], pa[2]);
            std::vector<P3> pts = pa;
            std::vector<size_t> mine = { i };
            auto in = [](const std::vector<P3>& v, const P3& q) { return std::find(v.begin(), v.end(), q) != v.end(); };
            for (size_t j = i + 1; j < far_tris.size(); j++) {
                if (used[j]) continue;
                const std::vector<P3> pb = { dbl(far_tris[j].tri[0].p), dbl(far_tris[j].tri[1].p), dbl(far_tris[j].tri[2].p) };
                std::vector<P3> shared;
                for (const P3& q : pb) if (in(pa, q) && !in(shared, q)) shared.push_back(q);
                if (shared.size() == 2 && vertical(pb[0], pb[1], pb[2]) == va) {
                    P3 extra = pb[0];
                    bool has_extra = false;
                    for (const P3& q : pb) if (!in(pa, q)) { extra = q; has_extra = true; break; }
                    if (!has_extra) continue;
                    if (!va) {
                        const P3 nb = unit_normal(pb[0], pb[1], pb[2]);
                        const double ndot = std::fabs(na[0] * nb[0] + na[1] * nb[1] + na[2] * nb[2]);
                        if (ndot <= 0.998) continue;
                        std::array<double, 4> ys = { pa[0][1], pa[1][1], pa[2][1], extra[1] };
                        std::sort(ys.begin(), ys.end());
                        const double gap = ys[2] - ys[1];
                        if (gap <= 1.0 || (ys[1] - ys[0]) >= 0.5 * gap || (ys[3] - ys[2]) >= 0.5 * gap) continue;
                    }
                    used[j] = true;
                    pts.push_back(extra);
                    mine.push_back(j);
                    break;
                }
            }
            std::array<P3, 4> c;
            if (!corners_of(va, pts, c)) continue;
            if (far_rows) *far_rows += row_text(c);
            if (va || !dens_ok || !pics.count(r.seat_picture)) continue;
            if (!tex_index.count(r.seat_picture)) { tex_index[r.seat_picture] = int(tex_list.size()); tex_list.push_back(r.seat_picture); }
            for (size_t k : mine) {
                std::array<Corner, 3> t = far_tris[k].tri;
                for (Corner& q : t) q.uv = seat_uv(c, dbl(q.p), dens);
                by_tex[Key{ tex_index[r.seat_picture], far_tris[k].flags, far_tris[k].amb }].push_back(t);
            }
        }
    }
    std::vector<Key> order;
    for (auto& kv : by_tex) order.push_back(kv.first);
    std::stable_sort(order.begin(), order.end(), [&](const Key& a, const Key& b) {
        return rank_of(std::get<1>(a)) != rank_of(std::get<1>(b)) ? rank_of(std::get<1>(a)) < rank_of(std::get<1>(b)) : a < b; });
    auto aisle_z = [&](double z) {
        const double a0 = r.fit.w13_foot, a1 = r.fit.w13_top, b0 = r.fit.nm_foot, b1 = r.fit.nm_top;
        if (z <= a0) return z + (b0 - a0);
        if (z <= a1) return b0 + (z - a0) * (b1 - b0) / (a1 - a0);
        const double a2 = r.fit.w13_back, b2 = r.fit.nm_back;
        if (a2 > a1 && b2 > b1) {                   // (the deck between the ramp's top and the stage's entrance, then the set behind)
            if (z <= a2) return b1 + (z - a1) * (b2 - b1) / (a2 - a1);
            return z + (b2 - a2);
        }
        return z + (b1 - a1);
    };
    auto aisle_y = [&](double y) {                  // (up to the stage's height onto No Mercy's; the set above it moved whole)
        const double h = r.fit.w13_height, g = r.fit.nm_height;
        return y <= h ? y * g / h : y + (g - h);
    };
    Bytes points, idx, draws;
    uint32_t npoints = 0, nidx = 0, ndraws = 0;
    for (const auto& key : order) {
        const int ti = std::get<0>(key);
        const uint32_t first = nidx;
        for (const auto& tri : by_tex[key])
            for (const Corner& c : tri) {
                put32(idx, npoints); nidx++;
                double X = -double(c.p[0]) * r.scale, Y = -double(c.p[1]) * r.scale, Z = double(c.p[2]) * r.scale;
                if (c.aisle) { Y = aisle_y(Y); Z = aisle_z(Z); }
                putf(points, X); putf(points, Y); putf(points, Z); putf(points, c.uv[0]); putf(points, c.uv[1]);   // (GX's s, t as they are: t 0 at the first row)
                // (the point's own colour: the channel's material colour -- its mesh's colour array, as WWE '13's list feeds it --
                //  lit by the native view)
                for (int k = 0; k < 4; k++) points.push_back(uint8_t(k < int(c.c.size()) ? c.c[size_t(k)] : 255));
                putf(points, -double(c.n[0])); putf(points, -double(c.n[1])); putf(points, double(c.n[2]));   // (its normal, turned as the point)
                npoints++;
            }
        put32(draws, uint32_t(ti)); put32(draws, first); put32(draws, nidx - first); put32(draws, std::get<1>(key));
        put32(draws, any_in(lower(tex_list[size_t(ti)]), r.crowd) ? PIECE_CROWD : PIECE_SET); put32(draws, std::get<2>(key)); ndraws++;
    }
    // Optional disc-extracted static replacement texture for the stock arena minitron/header slice (v < 0.39 of MOV atlas).
    int mini_still_ti = -1;
    if (!r.mini_still.empty()) {
        const std::string want_lo = lower(r.mini_still);
        for (const auto& [pname, _] : pics) {
            if (lower(pname) == want_lo) {
                if (!tex_index.count(pname)) { tex_index[pname] = int(tex_list.size()); tex_list.push_back(pname); }
                mini_still_ti = tex_index[pname];
                break;
            }
        }
    }
    auto emit_screen_draw = [&](const std::vector<std::array<Corner, 3>>& tris, uint32_t tex_id, uint32_t role, bool remap_mini_v) {
        if (tris.empty()) return;
        const uint32_t first = nidx;
        for (const auto& tri : tris)
            for (const Corner& c : tri) {
                put32(idx, npoints); nidx++;
                double X = -double(c.p[0]) * r.scale, Y = -double(c.p[1]) * r.scale, Z = double(c.p[2]) * r.scale;
                if (c.aisle) { Y = aisle_y(Y); Z = aisle_z(Z); }
                const double v_out = remap_mini_v ? std::clamp(double(c.uv[1]) / 0.389, 0.0, 1.0) : double(c.uv[1]);
                putf(points, X); putf(points, Y); putf(points, Z); putf(points, c.uv[0]); putf(points, v_out);
                for (int k = 0; k < 4; k++) points.push_back(uint8_t(k < int(c.c.size()) ? c.c[size_t(k)] : 255));
                putf(points, -double(c.n[0])); putf(points, -double(c.n[1])); putf(points, double(c.n[2]));
                npoints++;
            }
        put32(draws, tex_id); put32(draws, first); put32(draws, nidx - first); put32(draws, DRAW_MOVIE_SCREEN | (role << DRAW_SCREEN_ROLE_SHIFT));
        put32(draws, PIECE_SET); put32(draws, stage_amb); ndraws++;
    };
    // (wwe13crowd step 13) the movie screens: a draw each, after the stage's, no picture of the file's (SCREEN_PICTURE), the set's
    for (const Screen& s : screens) {
        if (mini_still_ti >= 0 && s.role == SCREEN_ROLE_MINI_ARENA) {
            emit_screen_draw(s.tris, uint32_t(mini_still_ti), s.role, true);
        } else if (mini_still_ti >= 0 && s.role == SCREEN_ROLE_WALL_ARENA) {
            std::vector<std::array<Corner, 3>> header_tris, wall_tris;
            for (const auto& tri : s.tris) {
                if (tri[0].uv[1] < 0.42f && tri[1].uv[1] < 0.42f && tri[2].uv[1] < 0.42f) header_tris.push_back(tri);
                else wall_tris.push_back(tri);
            }
            emit_screen_draw(header_tris, uint32_t(mini_still_ti), s.role, true);
            emit_screen_draw(wall_tris, SCREEN_PICTURE, s.role, false);
        } else {
            emit_screen_draw(s.tris, SCREEN_PICTURE, s.role, false);
        }
    }
    // (wwe13crowd step 9) WWE '13's ring art on No Mercy's ring (make_ring): its pieces after the stage's, lit as the stage, solid.
    // A stage whose ring can't be made is made without it (No Mercy's ring art stays), as an arena's stands.
    if (ring_made) *ring_made = RingMade{};
    if (r.ring_art.on) {
        std::map<uint32_t, const Bytes*> by_id;
        for (const auto& [pid, d] : parts) by_id[pid] = &d;
        std::vector<RingOut> ring;
        RopeColours rc{};
        std::array<std::array<int, 3>, 3> centres{};
        std::string rwhy;
        if (!r.ring_prog.known) rwhy = "the ring's rules weren't read";
        else if (make_ring(by_id, pics, r.ring_prog, r.ring_art, r.scale, stage_amb, lcol, lpos, r.light.count, ring, rc, centres, rwhy)) {
            for (const RingOut& o : ring) {
                if (!tex_index.count(o.picture)) { tex_index[o.picture] = int(tex_list.size()); tex_list.push_back(o.picture); }
                const uint32_t first = nidx;
                for (const RingTri& t : o.tris)
                    for (const RingPt& q : t) {
                        put32(idx, npoints); nidx++;
                        putf(points, q.x); putf(points, q.y); putf(points, q.z); putf(points, q.s); putf(points, q.t);
                        for (int k = 0; k < 4; k++) points.push_back(255);
                        putf(points, q.nx); putf(points, q.ny); putf(points, q.nz);
                        npoints++;
                    }
                put32(draws, uint32_t(tex_index[o.picture])); put32(draws, first); put32(draws, nidx - first); put32(draws, 0);
                put32(draws, o.piece); put32(draws, stage_amb); ndraws++;
            }
            if (ring_made) { ring_made->made = true; ring_made->ropes = rc; ring_made->corners = centres; }
        }
        if (ring_made) ring_made->why = rwhy;
    }
    if (!ndraws) { why = "stage " + r.stage + ": no models came out"; return false; }
    out.clear();
    out.insert(out.end(), { 'W', '1', '3', 'A' });
    put32(out, 5); put32(out, uint32_t(tex_list.size())); put32(out, npoints); put32(out, nidx); put32(out, ndraws);
    for (const std::string& name : tex_list) { const Pic& p = pics[name]; put32(out, p.w); put32(out, p.h); out.insert(out.end(), p.rgba.begin(), p.rgba.end()); }
    out.insert(out.end(), points.begin(), points.end());
    out.insert(out.end(), idx.begin(), idx.end());
    out.insert(out.end(), draws.begin(), draws.end());
    // the stage's lights as GX loads them for a stage model: each one's colour register (0x00RRGGBB) and its place in the camera's
    // space (WWE '13's units); then the units: No Mercy's world units to WWE '13's one (the recipe's scale)
    put32(out, r.light.count);
    for (uint32_t i = 0; i < r.light.count; i++) { put32(out, lcol[i]); for (int c = 0; c < 3; c++) putf(out, lpos[i][size_t(c)]); }
    putf(out, r.scale);
    if (triangles) *triangles = nidx / 3;
    return true;
}

// Makes the announcers' chair model from stage 0030's part 7, lit with that
// stage's lights.
bool make_chair(const std::vector<uint8_t>& bg, const LightRules& light, std::vector<uint8_t>& out, std::string& why, double scale) {
    if (!light.known) { why = "the stage's light rules weren't read"; return false; }
    std::optional<Entry> stage;
    for (const Entry& e : epac(bg)) if (e.tag == "STG" && e.name == "0030") stage = e;
    if (!stage || stage->off >= bg.size()) { why = "the arena pack has no stage 0030"; return false; }
    std::vector<std::pair<uint32_t, Bytes>> parts;
    Bytes light_model_part, chair_part;
    for (auto& [id, raw] : pach(slice(bg, stage->off, stage->size))) {
        Bytes d;
        if (raw.size() >= 4 && !std::memcmp(raw.data(), "BPE ", 4)) { if (!bpe_unpack(raw.data(), raw.size(), d)) d.clear(); }
        else d = std::move(raw);
        if (id == 30000) light_model_part = d;
        if (id == 7) chair_part = d;
        parts.push_back({ id, std::move(d) });
    }
    if (chair_part.empty() || !is_yobj(chair_part)) { why = "stage 0030 has no chair model (part 7)"; return false; }
    std::map<std::string, Pic> pics;
    for (const auto& [id, d] : parts) if (is_texlist(d)) take_pictures(d, pics);
    // Stage 0030 lights (used as fallback metadata in the W13A v5 file)
    std::map<std::string, LightNode> nodes;
    if (light_model_part.empty() || !light_model(light_model_part, nodes, why)) { if (why.empty()) why = "stage 0030 has no light model"; return false; }
    auto node = [&](uint32_t id) -> const LightNode* { const auto it = nodes.find(std::to_string(id)); return it == nodes.end() ? nullptr : &it->second; };
    std::array<uint32_t, 3> lcol{}; std::array<std::array<float, 3>, 3> lpos{};
    for (uint32_t i = 0; i < light.count; i++) {
        const LightNode* L = node(light.node_base + light.first_slot + i);
        if (!L || !L->col || !L->turn) { why = "stage 0030 light missing"; return false; }
        const float sc = i == light.other_light ? light.scale_one : light.scale_two;
        for (int c = 0; c < 3; c++) {
            const float v = float(std::min(1.0f, std::max(0.0f, L->rgb[c])) * sc);
            lcol[i] |= uint32_t(v >= light.clamp ? 255 : int(v)) << (16 - 8 * c);
        }
        const double a = double(L->ax) * 3.14159265358979323846 / 2147483648.0;
        const float d[3] = { 0.0f, float(std::cos(a)), float(std::sin(a)) };
        lpos[i] = { float(d[0] * light.dist), float(float(light.flip * d[1]) * light.dist), float(float(light.flip * d[2]) * light.dist) };
    }
    const LightNode* A = node(light.node_base + light.amb_slot);
    if (!A || !A->col) { why = "stage 0030 ambient missing"; return false; }
    float arg[3]; for (int c = 0; c < 3; c++) arg[c] = std::min(1.0f, std::max(0.0f, A->rgb[c]));
    const uint32_t stage_amb = amb_of(light, arg);

    std::vector<Mesh> meshes;
    std::vector<std::string> names;
    if (!read_yobj(chair_part, meshes, names) || meshes.empty()) { why = "stage 0030 part 7 isn't readable"; return false; }
    apply_rigid_bones(chair_part, meshes);
    // Chair A: all vertices with raw WWE '13 x > 0, converted to NM coords at `scale`
    double xmin = 1e30, xmax = -1e30, ymin = 1e30, ymax = -1e30, zmin = 1e30, zmax = -1e30;
    std::vector<std::array<double, 3>> nm_pos;
    for (const Mesh& m : meshes)
        for (const auto& p : m.pos) {
            if (p[0] <= 0.0f) continue;
            const double X = -double(p[0]) * scale, Y = -double(p[1]) * scale, Z = double(p[2]) * scale;
            xmin = std::min(xmin, X); xmax = std::max(xmax, X);
            ymin = std::min(ymin, Y); ymax = std::max(ymax, Y);
            zmin = std::min(zmin, Z); zmax = std::max(zmax, Z);
            nm_pos.push_back({ X, Y, Z });
        }
    if (nm_pos.empty()) { why = "stage 0030 part 7 has no Chair A vertices"; return false; }
    const double cx = 0.5 * (xmin + xmax), cz = 0.5 * (zmin + zmax);
    // Measure Chair A's yaw from its top backrest vertices (y > ymax - 10) and un-rotate so it faces +z
    double lx = 0, lz = 0, rx = 0, rz = 0; int nl = 0, nr = 0;
    for (const auto& p : nm_pos) {
        if (p[1] > ymax - 10.0) {
            if (p[0] < cx) { lx += p[0]; lz += p[2]; nl++; }
            else { rx += p[0]; rz += p[2]; nr++; }
        }
    }
    const double yaw = (nl > 0 && nr > 0) ? -std::atan2((rz / nr) - (lz / nl), (rx / nr) - (lx / nl)) : (16.33 * 3.14159265358979323846 / 180.0);
    const double cy = std::cos(yaw), sy = std::sin(yaw);

    std::map<std::string, int> tex_index;
    std::vector<std::string> tex_list;
    struct Vtx { double x, y, z, s, t; Bytes c; double nx, ny, nz; };
    std::map<std::pair<int, uint32_t>, std::vector<std::array<Vtx, 3>>> by_tex;
    for (const Mesh& m : meshes) {
        for (const Tri& t : m.tris) {
            bool all_a = true;
            for (int k = 0; k < 3; k++) {
                const uint16_t pi = t.v[k][0], ui = t.v[k][2];
                if (pi >= m.pos.size() || ui >= m.uv.size() || m.pos[pi][0] <= 0.0f) { all_a = false; break; }
            }
            if (!all_a) continue;
            std::string tname;
            if (t.tex >= 0 && size_t(t.tex) < names.size()) { tname = names[size_t(t.tex)]; tname = tname.substr(0, tname.find('.')); }
            if (tname.empty() || !pics.count(tname)) continue;
            if (!tex_index.count(tname)) { tex_index[tname] = int(tex_list.size()); tex_list.push_back(tname); }
            const uint32_t cull = (t.mat >= 0 && size_t(t.mat) < m.mat_flags.size() && (m.mat_flags[size_t(t.mat)] & 1u)) ? 0u : DRAW_CULL_BACK;
            std::array<Vtx, 3> tri{};
            for (int k = 0; k < 3; k++) {
                const uint16_t pi = t.v[k][0], ci = t.v[k][1], ui = t.v[k][2];
                const double X0 = -double(m.pos[pi][0]) * scale - cx;
                const double Y0 = -double(m.pos[pi][1]) * scale - ymin;
                const double Z0 = double(m.pos[pi][2]) * scale - cz;
                const double X = X0 * cy - Z0 * sy, Z = X0 * sy + Z0 * cy;
                const auto n0 = pi < m.nrm.size() ? m.nrm[pi] : std::array<float, 3>{ 0.0f, -1.0f, 0.0f };
                const double NX0 = -double(n0[0]), NY0 = -double(n0[1]), NZ0 = double(n0[2]);
                const double NX = NX0 * cy - NZ0 * sy, NZ = NX0 * sy + NZ0 * cy;
                tri[size_t(k)] = { X, Y0, Z, m.uv[ui][0], m.uv[ui][1],
                                   ci < m.col.size() ? m.col[ci] : Bytes{ 255, 255, 255, 255 }, NX, NY0, NZ };
            }
            by_tex[{ tex_index[tname], cull }].push_back(tri);
        }
    }
    if (by_tex.empty()) { why = "stage 0030 part 7 produced no triangles"; return false; }
    Bytes points, idx, draws;
    uint32_t npoints = 0, nidx = 0, ndraws = 0;
    for (const auto& [key, tris] : by_tex) {
        const uint32_t first = nidx;
        for (const auto& tri : tris)
            for (const Vtx& v : tri) {
                put32(idx, npoints++); nidx++;
                putf(points, v.x); putf(points, v.y); putf(points, v.z); putf(points, v.s); putf(points, v.t);
                for (int k = 0; k < 4; k++) points.push_back(uint8_t(k < int(v.c.size()) ? v.c[size_t(k)] : 255));
                putf(points, v.nx); putf(points, v.ny); putf(points, v.nz);
            }
        put32(draws, uint32_t(key.first)); put32(draws, first); put32(draws, nidx - first); put32(draws, key.second);
        put32(draws, PIECE_SET); put32(draws, stage_amb); ndraws++;
    }
    out.clear();
    out.insert(out.end(), { 'W', '1', '3', 'A' });
    put32(out, 5); put32(out, uint32_t(tex_list.size())); put32(out, npoints); put32(out, nidx); put32(out, ndraws);
    for (const std::string& name : tex_list) { const Pic& p = pics[name]; put32(out, p.w); put32(out, p.h); out.insert(out.end(), p.rgba.begin(), p.rgba.end()); }
    out.insert(out.end(), points.begin(), points.end());
    out.insert(out.end(), idx.begin(), idx.end());
    out.insert(out.end(), draws.begin(), draws.end());
    put32(out, light.count);
    for (uint32_t i = 0; i < light.count; i++) { put32(out, lcol[i]); for (int c = 0; c < 3; c++) putf(out, lpos[i][size_t(c)]); }
    putf(out, scale);
    return true;
}

// Renders a full-bleed RGBA8 shot of a W13A v5 arena at arbitrary (out_w, out_h, ss) with a software
// z-buffer rasterizer. Preserves MOVE_CAM (0x0010) draws so WWE '12 stages render completely.
bool render_w13a_shot_rgba(const std::vector<uint8_t>& w13a, int out_w, int out_h, int ss,
                           const RingMade* ring, const float eye_in[3], const float at_in[3],
                           bool draw_crowd, std::vector<uint8_t>& rgba_out, std::string& why) {
    if (out_w <= 0 || out_h <= 0 || ss <= 0 || ss > 4) {
        why = "preview: bad output dimensions";
        return false;
    }
    size_t pos = 0;
    auto rd = [&](void* dst, size_t n) -> bool {
        if (pos + n > w13a.size()) return false;
        std::memcpy(dst, w13a.data() + pos, n); pos += n; return true;
    };
    char magic[4] = {}; uint32_t h[5] = {};
    if (!rd(magic, 4) || std::memcmp(magic, "W13A", 4) || !rd(h, sizeof h) || h[0] != 5) {
        why = "preview: arena.w13 isn't W13A v5"; return false;
    }
    struct Tex { uint32_t w = 0, h = 0; const uint8_t* px = nullptr; };
    std::vector<Tex> texs(h[1]);
    for (uint32_t i = 0; i < h[1]; i++) {
        uint32_t wh[2] = {};
        if (!rd(wh, 8) || !wh[0] || !wh[1] || pos + size_t(wh[0]) * wh[1] * 4 > w13a.size()) { why = "preview: bad texture"; return false; }
        texs[i] = { wh[0], wh[1], w13a.data() + pos };
        pos += size_t(wh[0]) * wh[1] * 4;
    }
    struct Vtx { float x, y, z, s, t; uint8_t c[4]; float nx, ny, nz; };
    std::vector<Vtx> verts(h[2]);
    for (uint32_t i = 0; i < h[2]; i++) {
        struct { float x, y, z, s, t; uint8_t c[4]; float nx, ny, nz; } q;
        if (!rd(&q, 36)) { why = "preview: truncated verts"; return false; }
        verts[i] = { q.x, q.y, q.z, q.s, q.t, { q.c[0], q.c[1], q.c[2], q.c[3] }, q.nx, q.ny, q.nz };
    }
    std::vector<uint32_t> idx(h[3]);
    if (!rd(idx.data(), size_t(h[3]) * 4)) { why = "preview: truncated indices"; return false; }
    struct Draw { uint32_t tex, first, count, flags, piece, amb; };
    std::vector<Draw> draws(h[4]);
    for (uint32_t i = 0; i < h[4]; i++) {
        uint32_t d[6] = {};
        if (!rd(d, 24)) { why = "preview: truncated draws"; return false; }
        draws[i] = { d[0], d[1], d[2], d[3], d[4], d[5] };
    }
    struct Light { int c[3]; float p[3]; };
    uint32_t nl = 0;
    if (!rd(&nl, 4) || nl > 8) { why = "preview: bad light count"; return false; }
    std::vector<Light> lights(nl);
    for (uint32_t i = 0; i < nl; i++) {
        uint32_t col = 0; float lp[3] = {};
        if (!rd(&col, 4) || !rd(lp, 12)) { why = "preview: truncated lights"; return false; }
        lights[i] = { { int((col >> 16) & 255), int((col >> 8) & 255), int(col & 255) }, { lp[0], lp[1], lp[2] } };
    }
    float units = 1.0f;
    if (!rd(&units, 4)) { why = "preview: truncated units"; return false; }

    // Supersampled software z-buffer rasterizer -> box-downsampled (out_w x out_h)
    const int PW = out_w, PH = out_h, SS = ss, RW = PW * SS, RH = PH * SS;
    std::vector<uint8_t> fb(size_t(RW) * RH * 4, 0);
    for (size_t i = 0; i < size_t(RW) * RH; i++) { fb[4 * i] = 8; fb[4 * i + 1] = 8; fb[4 * i + 2] = 12; fb[4 * i + 3] = 255; }
    std::vector<float> zbuf(size_t(RW) * RH, 1e30f);

    const float eye[3] = { eye_in[0], eye_in[1], eye_in[2] };
    const float at[3]  = { at_in[0],  at_in[1],  at_in[2]  };
    auto norm3 = [](float v[3]) {
        const float l = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        if (l > 1e-6f) { v[0] /= l; v[1] /= l; v[2] /= l; }
    };
    float fwd[3] = { at[0] - eye[0], at[1] - eye[1], at[2] - eye[2] }; norm3(fwd);
    float right[3] = { -fwd[2], 0.0f, fwd[0] }; norm3(right);
    float up[3] = { right[1] * fwd[2] - right[2] * fwd[1], right[2] * fwd[0] - right[0] * fwd[2], right[0] * fwd[1] - right[1] * fwd[0] };
    const float fov_y = 50.0f * 3.14159265358979323846f / 180.0f;
    const float focal = (0.5f * float(RH)) / std::tan(0.5f * fov_y);
    const float cx = 0.5f * float(RW), cy = 0.5f * float(RH);
    constexpr float ZNEAR = 25.0f;

    auto map_uv = [](float u, uint32_t cm) -> float {
        if (cm & 2u) return std::clamp(u, 0.0f, 1.0f);
        if (cm & 1u) {
            const float f = std::floor(u);
            const float frac = u - f;
            return (int(f) & 1) ? (1.0f - frac) : frac;
        }
        return u - std::floor(u);
    };

    struct CV { float x, y, z, s, t, r, g, b; };
    auto raster_tri = [&](const CV& a, const CV& b, const CV& c, const Tex* tx, bool cull_back, uint32_t cms, uint32_t cmt) {
        const float ia = 1.0f / a.z, ib = 1.0f / b.z, ic = 1.0f / c.z;
        const float ax = cx + focal * a.x * ia, ay = cy - focal * a.y * ia;
        const float bx = cx + focal * b.x * ib, by = cy - focal * b.y * ib;
        const float gx = cx + focal * c.x * ic, gy = cy - focal * c.y * ic;
        const float area = (bx - ax) * (gy - ay) - (by - ay) * (gx - ax);
        if (std::fabs(area) < 1e-4f) return;
        if (cull_back && area < 0.0f) return;
        const float inv_area = 1.0f / area;
        const int x0 = std::max(0, int(std::floor(std::min({ ax, bx, gx }))));
        const int x1 = std::min(RW - 1, int(std::ceil(std::max({ ax, bx, gx }))));
        const int y0 = std::max(0, int(std::floor(std::min({ ay, by, gy }))));
        const int y1 = std::min(RH - 1, int(std::ceil(std::max({ ay, by, gy }))));
        if (x0 > x1 || y0 > y1) return;
        const float as = a.s * ia, at_ = a.t * ia, ar = a.r * ia, ag = a.g * ia, ab = a.b * ia;
        const float bs = b.s * ib, bt_ = b.t * ib, br = b.r * ib, bg_ = b.g * ib, bb = b.b * ib;
        const float cs = c.s * ic, ct_ = c.t * ic, cr = c.r * ic, cg = c.g * ic, cb_ = c.b * ic;
        for (int py = y0; py <= y1; py++) {
            const float fy = float(py) + 0.5f;
            for (int px = x0; px <= x1; px++) {
                const float fx = float(px) + 0.5f;
                const float w0 = ((bx - fx) * (gy - fy) - (by - fy) * (gx - fx)) * inv_area;
                const float w1 = ((gx - fx) * (ay - fy) - (gy - fy) * (ax - fx)) * inv_area;
                const float w2 = 1.0f - w0 - w1;
                if (w0 < 0.0f || w1 < 0.0f || w2 < 0.0f) continue;
                const float iz = w0 * ia + w1 * ib + w2 * ic;
                if (iz <= 0.0f) continue;
                const float z = 1.0f / iz;
                const size_t pi = size_t(py) * RW + size_t(px);
                if (z >= zbuf[pi]) continue;
                float tr = 255.0f, tg = 255.0f, tb = 255.0f, ta = 255.0f;
                if (tx) {
                    const float u = map_uv((w0 * as + w1 * bs + w2 * cs) * z, cms);
                    const float v = map_uv((w0 * at_ + w1 * bt_ + w2 * ct_) * z, cmt);
                    const float fxu = u * float(tx->w) - 0.5f, fyv = v * float(tx->h) - 0.5f;
                    const int iu0 = int(std::floor(fxu)), iv0 = int(std::floor(fyv));
                    const float fu = fxu - float(iu0), fv = fyv - float(iv0);
                    auto idx_cm = [](int q, int m, uint32_t cm) {
                        if (cm & 2u) return std::clamp(q, 0, m - 1);
                        q %= m; return q < 0 ? q + m : q;
                    };
                    const int u0 = idx_cm(iu0, int(tx->w), cms), u1 = idx_cm(iu0 + 1, int(tx->w), cms);
                    const int v0 = idx_cm(iv0, int(tx->h), cmt), v1 = idx_cm(iv0 + 1, int(tx->h), cmt);
                    const uint8_t* p00 = tx->px + 4u * (size_t(v0) * tx->w + size_t(u0));
                    const uint8_t* p10 = tx->px + 4u * (size_t(v0) * tx->w + size_t(u1));
                    const uint8_t* p01 = tx->px + 4u * (size_t(v1) * tx->w + size_t(u0));
                    const uint8_t* p11 = tx->px + 4u * (size_t(v1) * tx->w + size_t(u1));
                    const float k00 = (1.0f - fu) * (1.0f - fv), k10 = fu * (1.0f - fv), k01 = (1.0f - fu) * fv, k11 = fu * fv;
                    ta = k00 * p00[3] + k10 * p10[3] + k01 * p01[3] + k11 * p11[3];
                    if (ta < 76.0f) continue;
                    tr = k00 * p00[0] + k10 * p10[0] + k01 * p01[0] + k11 * p11[0];
                    tg = k00 * p00[1] + k10 * p10[1] + k01 * p01[1] + k11 * p11[1];
                    tb = k00 * p00[2] + k10 * p10[2] + k01 * p01[2] + k11 * p11[2];
                }
                const float lr = (w0 * ar + w1 * br + w2 * cr) * z;
                const float lg = (w0 * ag + w1 * bg_ + w2 * cg) * z;
                const float lb = (w0 * ab + w1 * bb + w2 * cb_) * z;
                zbuf[pi] = z;
                fb[4 * pi]     = uint8_t(std::min(255.0f, std::max(0.0f, tr * lr / 255.0f + 0.5f)));
                fb[4 * pi + 1] = uint8_t(std::min(255.0f, std::max(0.0f, tg * lg / 255.0f + 0.5f)));
                fb[4 * pi + 2] = uint8_t(std::min(255.0f, std::max(0.0f, tb * lb / 255.0f + 0.5f)));
                fb[4 * pi + 3] = 255;
            }
        }
    };
    auto clip_and_draw = [&](const CV tri[3], const Tex* tx, bool cull_back, uint32_t cms, uint32_t cmt) {
        CV poly[4]; int pn = 0;
        for (int i = 0; i < 3; i++) {
            const CV& cur = tri[i], &nxt = tri[(i + 1) % 3];
            const bool ci = cur.z >= ZNEAR, ni = nxt.z >= ZNEAR;
            if (ci) poly[pn++] = cur;
            if (ci != ni) {
                const float t = (ZNEAR - cur.z) / (nxt.z - cur.z);
                poly[pn++] = { cur.x + t * (nxt.x - cur.x), cur.y + t * (nxt.y - cur.y), ZNEAR,
                               cur.s + t * (nxt.s - cur.s), cur.t + t * (nxt.t - cur.t),
                               cur.r + t * (nxt.r - cur.r), cur.g + t * (nxt.g - cur.g), cur.b + t * (nxt.b - cur.b) };
            }
        }
        if (pn >= 3) raster_tri(poly[0], poly[1], poly[2], tx, cull_back, cms, cmt);
        if (pn == 4) raster_tri(poly[0], poly[2], poly[3], tx, cull_back, cms, cmt);
    };
    auto lit_v = [&](const Vtx& v, uint32_t amb_reg, float rx, float ry, float rz, float nx, float ny, float nz) -> CV {
        const int amb[3] = { int((amb_reg >> 16) & 255), int((amb_reg >> 8) & 255), int(amb_reg & 255) };
        int lacc[3] = { amb[0], amb[1], amb[2] };
        for (const Light& L : lights) {
            if (!L.c[0] && !L.c[1] && !L.c[2]) continue;
            const float lx = L.p[0] * units - rx, ly = L.p[1] * units - ry, lz = L.p[2] * units - rz;
            const float dot = lx * nx + ly * ny + lz * nz;
            if (dot <= 0.0f) continue;
            const float dd = dot / std::sqrt(lx * lx + ly * ly + lz * lz);
            for (int c = 0; c < 3; c++) lacc[c] += int(dd * float(L.c[c]) + 0.5f);
        }
        float rgb[3];
        for (int c = 0; c < 3; c++) {
            const int l = nl > 0 ? std::min(255, std::max(0, int((lacc[c] + 18) * 1.35f + 0.5f)))
                                 : std::min(255, std::max(0, lacc[c]));
            rgb[c] = float((int(v.c[c]) * (l + (l >> 7))) >> 8);
        }
        const float dx = rx - eye[0], dy = ry - eye[1], dz = rz - eye[2];
        return { dx * right[0] + dy * right[1] + dz * right[2],
                 dx * up[0]    + dy * up[1]    + dz * up[2],
                 dx * fwd[0]   + dy * fwd[1]   + dz * fwd[2], v.s, v.t, rgb[0], rgb[1], rgb[2] };
    };

    for (const Draw& d : draws) {
        if (!d.count || d.tex >= texs.size()) continue;
        if (d.piece == PIECE_CROWD && !draw_crowd) continue;
        if (d.flags & (1u | 4u | DRAW_MOVIE_SCREEN | DRAW_CROWD_FRAME_B)) continue;
        const bool shared_corner = (d.piece == PIECE_RING_POST || d.piece == PIECE_RING_PAD || d.piece == PIECE_RING_LINK);
        const bool per_corner = (d.piece >= PIECE_RING_CORNER_BASE && d.piece < PIECE_RING_CORNER_BASE + 12u);
        const int r0 = per_corner ? int((d.piece - PIECE_RING_CORNER_BASE) / 3u) : 0;
        const int r1 = shared_corner ? 4 : (r0 + 1);
        static const float CS[4] = { 1.0f, 0.0f, -1.0f, 0.0f }, SN[4] = { 0.0f, 1.0f, 0.0f, -1.0f };
        const bool cull_back = (d.flags & DRAW_CULL_BACK) != 0;
        const uint32_t cms = (d.flags >> DRAW_CMS_SHIFT) & 3u, cmt = (d.flags >> DRAW_CMT_SHIFT) & 3u;
        for (int r = r0; r < r1; r++) {
            const float cs = CS[r], sn = SN[r];
            for (uint32_t k = 0; k + 2 < d.count; k += 3) {
                CV tri[3];
                for (int j = 0; j < 3; j++) {
                    const Vtx& v = verts[idx[d.first + k + uint32_t(j)]];
                    const float rx = v.x * cs + v.z * sn, ry = v.y, rz = -v.x * sn + v.z * cs;
                    const float nx = v.nx * cs + v.nz * sn, ny = v.ny, nz = -v.nx * sn + v.nz * cs;
                    tri[j] = lit_v(v, d.amb, rx, ry, rz, nx, ny, nz);
                }
                clip_and_draw(tri, &texs[d.tex], cull_back, cms, cmt);
            }
        }
    }
    const float rr_r = ring && ring->made ? float(ring->ropes[0][0]) : 180.0f;
    const float rr_g = ring && ring->made ? float(ring->ropes[0][1]) : 32.0f;
    const float rr_b = ring && ring->made ? float(ring->ropes[0][2]) : 36.0f;
    static const float RC[4][2] = { { -230.0f, -230.0f }, { 230.0f, -230.0f }, { 230.0f, 230.0f }, { -230.0f, 230.0f } };
    static const float RY[3] = { 140.0f, 175.0f, 210.0f };
    auto world_cv = [&](float wx, float wy, float wz) -> CV {
        const float dx = wx - eye[0], dy = wy - eye[1], dz = wz - eye[2];
        return { dx * right[0] + dy * right[1] + dz * right[2],
                 dx * up[0]    + dy * up[1]    + dz * up[2],
                 dx * fwd[0]   + dy * fwd[1]   + dz * fwd[2], 0.0f, 0.0f, rr_r, rr_g, rr_b };
    };
    for (float y : RY) {
        for (int s = 0; s < 4; s++) {
            const float x0 = RC[s][0], z0 = RC[s][1], x1 = RC[(s + 1) % 4][0], z1 = RC[(s + 1) % 4][1];
            const CV q0 = world_cv(x0, y + 3.5f, z0), q1 = world_cv(x1, y + 3.5f, z1);
            const CV q2 = world_cv(x1, y - 3.5f, z1), q3 = world_cv(x0, y - 3.5f, z0);
            const CV t1[3] = { q0, q1, q2 }, t2[3] = { q0, q2, q3 };
            clip_and_draw(t1, nullptr, false, 0, 0); clip_and_draw(t2, nullptr, false, 0, 0);
        }
    }

    // Box downsample RW x RH -> PW x PH
    rgba_out.assign(size_t(PW) * PH * 4, 255);
    for (int y = 0; y < PH; y++) {
        for (int x = 0; x < PW; x++) {
            int sum[3] = { 0, 0, 0 };
            for (int dy = 0; dy < SS; dy++)
                for (int dx = 0; dx < SS; dx++) {
                    const uint8_t* p = &fb[4 * ((y * SS + dy) * RW + (x * SS + dx))];
                    sum[0] += p[0]; sum[1] += p[1]; sum[2] += p[2];
                }
            uint8_t* o = &rgba_out[4 * (size_t(y) * PW + size_t(x))];
            for (int c = 0; c < 3; c++) o[c] = uint8_t((sum[c] + (SS * SS) / 2) / (SS * SS));
            o[3] = 255;
        }
    }
    return true;
}

// Renders a small 128 x 96 preview picture of a W13A arena with a simple
// software renderer, from the given eye point towards the given target,
// optionally with the ring's logo and the crowd.
bool render_w13a_preview(const std::vector<uint8_t>& w13a, const Picture* logo_pic, const RingMade* ring,
                         const float eye_in[3], const float at_in[3], bool draw_crowd, std::vector<uint8_t>& rgba128x96, std::string& why) {
    constexpr int PW = 100, PH = 74;
    std::vector<uint8_t> photo;
    if (!render_w13a_shot_rgba(w13a, PW, PH, 3, ring, eye_in, at_in, draw_crowd, photo, why)) {
        return false;
    }

    constexpr int CW = 128, CH = 96;
    rgba128x96.assign(CW * CH * 4, 0);
    auto fill = [&](int x0, int y0, int x1, int y1, uint8_t r, uint8_t g, uint8_t b, uint8_t a_) {
        for (int y = y0; y < y1; y++)
            for (int x = x0; x < x1; x++) {
                uint8_t* p = &rgba128x96[4 * (y * CW + x)];
                p[0] = r; p[1] = g; p[2] = b; p[3] = a_;
            }
    };
    fill(0, 0, 102, 76, 255, 255, 255, 255);
    for (int y = 0; y < PH; y++)
        for (int x = 0; x < PW; x++)
            std::memcpy(&rgba128x96[4 * ((y + 1) * CW + (x + 1))], &photo[4 * (y * PW + x)], 4);
    if (logo_pic && logo_pic->w > 0 && logo_pic->h > 0) {
        fill(70, 44, 126, 96, 255, 255, 255, 255);
        fill(71, 45, 125, 95, 0, 0, 0, 255);
        const int lw = int(logo_pic->w), lh = int(logo_pic->h);
        const int dh = lw == lh ? 48 : std::min(48, std::max(1, (52 * lh + lw / 2) / lw));
        const int dw = lw == lh ? 52 : std::min(52, std::max(1, (dh * lw + lh / 2) / lh));
        const int x0 = 72 + (52 - dw) / 2, y0 = 46 + (48 - dh) / 2;
        for (int y = 0; y < dh; y++) {
            const double sy0 = double(y) * lh / dh, sy1 = double(y + 1) * lh / dh;
            const int iy0 = int(std::floor(sy0)), iy1 = std::min(lh - 1, int(std::ceil(sy1)) - 1);
            for (int x = 0; x < dw; x++) {
                const double sx0 = double(x) * lw / dw, sx1 = double(x + 1) * lw / dw;
                const int ix0 = int(std::floor(sx0)), ix1 = std::min(lw - 1, int(std::ceil(sx1)) - 1);
                double sa = 0, sr = 0, sg = 0, sb = 0, wtot = 0;
                for (int sy = iy0; sy <= iy1; sy++) {
                    const double wy = std::min(sy1, double(sy + 1)) - std::max(sy0, double(sy));
                    for (int sx = ix0; sx <= ix1; sx++) {
                        const double wx = std::min(sx1, double(sx + 1)) - std::max(sx0, double(sx));
                        const double w = wx * wy;
                        const uint8_t* sp = &logo_pic->rgba[4 * (size_t(sy) * size_t(lw) + size_t(sx))];
                        const double af = sp[3] / 255.0;
                        sr += sp[0] * af * w; sg += sp[1] * af * w; sb += sp[2] * af * w; sa += sp[3] * w; wtot += w;
                    }
                }
                if (wtot <= 0 || sa <= 0) continue;
                const double a_ = std::min(255.0, sa / wtot);
                const double inv_a = sa > 1e-6 ? 255.0 / sa : 0.0;
                const double r_ = std::min(255.0, sr * inv_a), g_ = std::min(255.0, sg * inv_a), b_ = std::min(255.0, sb * inv_a);
                uint8_t* dst = &rgba128x96[4 * ((y0 + y) * CW + (x0 + x))];
                const double af = a_ / 255.0;
                dst[0] = uint8_t(std::min(255.0, r_ * af + dst[0] * (1.0 - af) + 0.5));
                dst[1] = uint8_t(std::min(255.0, g_ * af + dst[1] * (1.0 - af) + 0.5));
                dst[2] = uint8_t(std::min(255.0, b_ * af + dst[2] * (1.0 - af) + 0.5));
                dst[3] = 255;
            }
        }
    }
    return true;
}

// Renders the standard preview of an arena, from the fixed viewpoint, with
// its ring logo.
bool render_preview(const std::vector<uint8_t>& bg, const std::string& stage, const std::vector<uint8_t>& w13a,
                    const std::string& logo_name, const RingMade* ring, std::vector<uint8_t>& rgba128x96, std::string& why) {
    const float eye[3] = { -660.0f, 430.0f, -940.0f };
    const float at[3]  = {   40.0f, 220.0f,  850.0f };
    Picture logo;
    const Picture* lp = nullptr;
    if (!logo_name.empty()) {
        std::map<std::string, Picture> spics;
        std::string sw;
        if (stage_pictures(bg, stage, spics, sw)) {
            const std::string want = lower(logo_name);
            for (const auto& [k, v] : spics) if (lower(k) == want) { logo = v; lp = &logo; break; }
        }
    }
    return render_w13a_preview(w13a, lp, ring, eye, at, true, rgba128x96, why);
}

// Makes the entrance smoke effect file from the particle pack's smoke
// picture.
bool make_smoke_fx(const std::vector<uint8_t>& prtcls, std::vector<uint8_t>& out, std::string& why) {
    try {
        for (const Entry& e : epac(prtcls)) {
            if (e.name != "0103" && e.name != "0050") continue;
            for (const auto& [pid, pdata] : pach(slice(prtcls, e.off, e.size))) {
                if (pid != 0xAu) continue;
                Bytes raw = pdata;
                if (raw.size() >= 4 && !std::memcmp(raw.data(), "BPE ", 4)) {
                    Bytes u;
                    if (!bpe_unpack(raw.data(), raw.size(), u)) continue;
                    raw = std::move(u);
                }
                for (const auto& [pid2, pdata2] : pach(raw)) {
                    if (pid2 == 0u) continue;
                    Bytes raw2 = pdata2;
                    if (raw2.size() >= 4 && !std::memcmp(raw2.data(), "BPE ", 4)) {
                        Bytes u;
                        if (!bpe_unpack(raw2.data(), raw2.size(), u)) continue;
                        raw2 = std::move(u);
                    }
                    if (raw2.size() < 16) continue;
                    const uint32_t cnt = le32(raw2.data());
                    if (cnt == 0 || cnt > 64 || 16 + size_t(cnt) * 28 > raw2.size()) continue;
                    for (uint32_t i = 0; i < cnt; i++) {
                        const uint8_t* rec = raw2.data() + 16 + size_t(i) * 28;
                        std::string tname(reinterpret_cast<const char*>(rec), 16);
                        const size_t nul = tname.find('\0');
                        if (nul != std::string::npos) tname.resize(nul);
                        if (tname != "Smoke0001") continue;
                        const uint32_t tsz = le32(rec + 20), toff = le32(rec + 24);
                        const Bytes t = slice(raw2, toff, tsz);
                        if (t.size() < 20 || be32(t, 0) != 0x0020AF30u) continue;
                        const uint32_t img_off = be32(t, 12), pal_off = be32(t, 16);
                        const uint32_t h = be16(t, img_off), w = be16(t, img_off + 2);
                        const uint32_t fmt = be32(t, img_off + 4), data_off = be32(t, img_off + 8);
                        if (w == 0 || h == 0 || w > 512 || h > 512) continue;
                        Bytes rgba;
                        if (fmt == 9u && pal_off != 0u) {
                            const uint32_t ecnt = be16(t, pal_off);
                            const uint32_t pfmt = be32(t, pal_off + 4);
                            const uint32_t pdata_off = be32(t, pal_off + 8);
                            std::vector<std::array<uint8_t, 4>> pal(ecnt);
                            for (uint32_t k = 0; k < ecnt; k++) {
                                const uint16_t v = be16(t, pdata_off + size_t(k) * 2);
                                if (pfmt == 0u) {
                                    const uint8_t a = uint8_t(v >> 8), iv = uint8_t(v & 0xFFu);
                                    pal[k] = { iv, iv, iv, a };
                                } else if (pfmt == 1u) {
                                    int r, g, b; rgb565(v, r, g, b);
                                    pal[k] = { uint8_t(r), uint8_t(g), uint8_t(b), 255 };
                                } else {
                                    if (v & 0x8000u) {
                                        pal[k] = { uint8_t(((v >> 10) & 31) * 255 / 31), uint8_t(((v >> 5) & 31) * 255 / 31),
                                                   uint8_t((v & 31) * 255 / 31), 255 };
                                    } else {
                                        pal[k] = { uint8_t(((v >> 8) & 15) * 17), uint8_t(((v >> 4) & 15) * 17),
                                                   uint8_t((v & 15) * 17), uint8_t(((v >> 12) & 7) * 255 / 7) };
                                    }
                                }
                            }
                            rgba.assign(size_t(w) * h * 4, 0);
                            size_t p = data_off;
                            for (uint32_t by = 0; by < h; by += 4)
                                for (uint32_t bx = 0; bx < w; bx += 8)
                                    for (uint32_t j = 0; j < 32; j++) {
                                        const uint8_t idx_v = p < t.size() ? t[p] : 0;
                                        p++;
                                        const uint32_t x = bx + (j & 7u), y = by + (j >> 3u);
                                        if (x < w && y < h && idx_v < pal.size()) {
                                            uint8_t* q = &rgba[(size_t(y) * w + x) * 4];
                                            std::memcpy(q, pal[idx_v].data(), 4);
                                        }
                                    }
                        } else if (supported(fmt)) {
                            rgba = decode(t, w, h, fmt, data_off);
                        } else {
                            continue;
                        }
                        out.clear();
                        out.insert(out.end(), { 'W', '1', '3', 'F' });
                        put32(out, 1u); put32(out, w); put32(out, h);
                        out.insert(out.end(), rgba.begin(), rgba.end());
                        return true;
                    }
                }
            }
        }
        why = "Smoke0001 not found in pac/prtcls.pac";
        return false;
    } catch (const std::exception& ex) {
        why = ex.what();
        return false;
    }
}

bool make_cell_fx(const std::vector<uint8_t>& bg_pac, std::vector<uint8_t>& out, std::string& why) {
    try {
        std::map<std::string, Picture> pics;
        if (!stage_pictures(bg_pac, "CELL", pics, why)) {
            if (why.empty()) why = "STG/CELL not found in pac/bg/bg.pac";
            return false;
        }
        static const char* const kNames[3] = { "cage_ami", "cell_hone", "cell_pipe" };
        const Picture* found[3] = { nullptr, nullptr, nullptr };
        for (int i = 0; i < 3; ++i) {
            for (const auto& [k, v] : pics) {
                if (lower(k) == kNames[i]) { found[i] = &v; break; }
            }
            if (!found[i] || found[i]->w == 0 || found[i]->h == 0 ||
                found[i]->rgba.size() != size_t(found[i]->w) * found[i]->h * 4u) {
                why = std::string("STG/CELL missing texture ") + kNames[i];
                return false;
            }
        }
        out.clear();
        out.insert(out.end(), { 'W', '1', '3', 'C' });
        put32(out, 1u); // version
        put32(out, 3u); // count: 0=cage_ami, 1=cell_hone, 2=cell_pipe
        for (int i = 0; i < 3; ++i) {
            put32(out, found[i]->w);
            put32(out, found[i]->h);
            out.insert(out.end(), found[i]->rgba.begin(), found[i]->rgba.end());
        }
        return true;
    } catch (const std::exception& ex) {
        why = ex.what();
        return false;
    }
}

}  // namespace wwe13_arena
