// Classic AKI N64 arenas (Virtual Pro Wrestling 2, WCW vs. nWo: World Tour, Virtual Pro Wrestling 64),
// built at first start from the player's own ROMs in roms\ into content\aki_arenas\<folder>\ as W13A v5
// native-piece folder arenas (no game data shipped; zero changes to wmport.bin or base arena indices).
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <tuple>
#include <vector>
#include "json/json.hpp"
#include "ultramodern/lockstep.hpp"
#include "arcade_host.h"
#include "arcade_startup_status.h"
#include "wwe13/wwe13_arena.h"
#include "../romimport/ri_roms.h"
#include "../romimport/rr_core.h"

namespace {
namespace fs = std::filesystem;
using json = nlohmann::json;
using Bytes = std::vector<uint8_t>;

constexpr int AKI_ARENAS_VERSION = 9;
const char* const RECORD_KEY = "aki_arenas";

// Writes one line to the error log with the "[aki_arenas]" prefix and flushes
// it at once, so it is seen even if the build stops soon after.
void log_aki(const std::string& s) {
    std::fprintf(stderr, "[aki_arenas] %s\n", s.c_str());
    std::fflush(stderr);
}

// Reads a byte as a signed 8-bit number (128..255 become -128..-1).
inline int s8(uint8_t b) { return b > 127 ? int(b) - 256 : int(b); }
// Reads a big-endian 16-bit value at an offset; gives 0 when the read would
// run past the end of the data.
inline uint16_t be16(const Bytes& d, size_t off) {
    if (off + 2 > d.size()) return 0;
    return uint16_t((uint16_t(d[off]) << 8) | d[off + 1]);
}
// Reads a big-endian 32-bit value at an offset; gives 0 when the read would
// run past the end of the data.
inline uint32_t be32(const Bytes& d, size_t off) {
    if (off + 4 > d.size()) return 0;
    return (uint32_t(d[off]) << 24) | (uint32_t(d[off + 1]) << 16) | (uint32_t(d[off + 2]) << 8) | d[off + 3];
}
// Appends a 32-bit value to the output, least significant byte first (the
// byte order of the arena file being written).
inline void put32(Bytes& out, uint32_t v) {
    out.push_back(uint8_t(v & 0xFF));
    out.push_back(uint8_t((v >> 8) & 0xFF));
    out.push_back(uint8_t((v >> 16) & 0xFF));
    out.push_back(uint8_t((v >> 24) & 0xFF));
}
// Appends a number to the output as a 32-bit float, in the same byte order as
// put32.
inline void putf(Bytes& out, double dv) {
    const float fv = float(dv);
    uint32_t u = 0;
    std::memcpy(&u, &fv, 4);
    put32(out, u);
}

// ---- Decoded AKI N64 mesh & texture ----
struct AkiMesh {
    std::vector<std::array<double, 3>> pts;
    std::vector<std::array<int64_t, 2>> uv;
    std::vector<std::array<uint8_t, 3>> rgb;
    std::vector<std::array<int, 3>> tris;
    bool alt = false;
};

// Decodes one AKI mesh record into points and triangles. The first three
// bytes hold the layout flag and scale, the vertex count and the triangle
// count; the function fails if the record is too short for the counts it
// declares or if no triangle comes out of it.
bool decode_aki_mesh(const Bytes& d, AkiMesh& m) {
    m = AkiMesh{};
    if (d.size() < 8) return false;
    const bool alt = (d[0] & 0x80u) != 0u;
    const int sc = int(d[0] & 0x7Fu) + 1;
    const int nv = int(d[1] & 0x7Fu);
    const int nt = int(d[2]);
    if (nv == 0 || nt == 0) return false;
    if (d.size() < size_t(8 + 8 * nv + 3 * nt)) return false;
    const int off[3] = { s8(d[4]) * 16, s8(d[5]) * 16, s8(d[6]) * 16 };
    const int pu = int(d[7] >> 4) * 16, pv = int(d[7] & 15) * 16;
    m.alt = alt;
    m.pts.reserve(size_t(nv));
    m.uv.reserve(size_t(nv));
    m.rgb.reserve(size_t(nv));
    for (int i = 0; i < nv; i++) {
        const uint8_t* v = &d[size_t(8 + 8 * i)];
        m.pts.push_back({ double((s8(v[0]) + off[0]) * sc),
                          double((s8(v[1]) + off[1]) * sc),
                          double((s8(v[2]) + off[2]) * sc) });
        if (alt) {
            const int64_t u = int64_t((uint16_t(v[4]) << 8) | v[5]);
            const int64_t w = int64_t((uint16_t(v[6]) << 8) | v[7]);
            m.uv.push_back({ u, w });
            m.rgb.push_back({ 255, 255, 255 });
        } else {
            m.uv.push_back({ int64_t(v[3]) + pu, int64_t(v[4]) + pv });
            m.rgb.push_back({ v[5], v[6], v[7] });
        }
    }
    const size_t toff = size_t(8 + 8 * nv);
    m.tris.reserve(size_t(nt));
    for (int i = 0; i < nt; i++) {
        const int a = d[toff + 3u * i], b = d[toff + 3u * i + 1u], c = d[toff + 3u * i + 2u];
        if (a < nv && b < nv && c < nv) m.tris.push_back({ a, b, c });
    }
    return !m.tris.empty();
}

// Turns a mesh about the vertical axis in quarter turns (each one maps x,z to
// z,-x). Negative and large counts wrap around to 0..3.
void rot_mesh(AkiMesh& m, int quarter_turns) {
    // Any count, negative ones included, brought into 0..3.
    const int r = ((quarter_turns % 4) + 4) % 4;
    for (auto& p : m.pts) {
        for (int k = 0; k < r; k++) {
            const double x = p[0], z = p[2];
            p[0] = z;
            p[2] = -x;
        }
    }
}

// Moves every point of a mesh by the given offset.
void shift_mesh(AkiMesh& m, double dx, double dy, double dz) {
    for (auto& p : m.pts) { p[0] += dx; p[1] += dy; p[2] += dz; }
}

// Replace AKI N64 normal sentinel (73, 73, 73) with full white (255, 255, 255) on textured meshes.
void unlit_sentinel(AkiMesh& m) {
    for (auto& c : m.rgb) {
        if (c[0] == 73 && c[1] == 73 && c[2] == 73) c = { 255, 255, 255 };
    }
}

struct AkiPic {
    uint32_t w = 0, h = 0;
    uint8_t cms = 0, cmt = 0;
    Bytes rgba;
};

// Decodes one AKI texture and its palette into a picture. AKI's engine sizes
// 3D textures from masks/maskt at bytes 6 and 7 (1 << masks, 1 << maskt);
// bytes 0/1 can be 0x00 on 1997-era textures like WT 0x3F9 / VPW64 0x38A.
bool decode_aki_tex(const Bytes& tex, const Bytes& pal, bool bw_mode, AkiPic& out) {
    out = AkiPic{};
    if (tex.size() < 8 || pal.size() < 2) return false;
    const uint32_t w = (tex[6] <= 10u) ? (1u << tex[6]) : (uint32_t(tex[0]) + 1u);
    const uint32_t h = (tex[7] <= 10u) ? (1u << tex[7]) : (uint32_t(tex[1]) + 1u);
    const uint8_t fmt = tex[2];
    out.w = w;
    out.h = h;
    out.cms = tex[4] & 3u;
    out.cmt = tex[5] & 3u;
    const size_t n_pal = pal.size() / 2u;
    std::vector<std::array<uint8_t, 4>> lut(std::max<size_t>(256, n_pal), { 0, 0, 0, 0 });
    for (size_t i = 0; i < n_pal && i < 256; i++) {
        const uint16_t c = uint16_t((uint16_t(pal[2 * i]) << 8) | pal[2 * i + 1]);
        uint8_t r = uint8_t(((c >> 11) & 31u) << 3 | ((c >> 11) & 31u) >> 2);
        uint8_t g = uint8_t(((c >> 6) & 31u) << 3 | ((c >> 6) & 31u) >> 2);
        uint8_t b = uint8_t(((c >> 1) & 31u) << 3 | ((c >> 1) & 31u) >> 2);
        const uint8_t a = (c & 1u) ? 255u : 0u;
        if (bw_mode) {
            const uint8_t y = uint8_t((77u * r + 150u * g + 29u * b) >> 8);
            r = g = b = y;
        }
        lut[i] = { r, g, b, a };
    }
    out.rgba.assign(size_t(w) * h * 4u, 0);
    const size_t npix = size_t(w) * h;
    if (fmt == 0) {  // CI4
        for (size_t i = 0; i < npix; i++) {
            const size_t bi = 8u + (i >> 1);
            if (bi >= tex.size()) break;
            const uint8_t idx = (i & 1u) ? (tex[bi] & 0xFu) : (tex[bi] >> 4);
            std::memcpy(&out.rgba[4u * i], lut[idx].data(), 4);
        }
    } else if (fmt == 1) {  // CI8
        for (size_t i = 0; i < npix; i++) {
            const size_t bi = 8u + i;
            if (bi >= tex.size()) break;
            std::memcpy(&out.rgba[4u * i], lut[tex[bi]].data(), 4);
        }
    } else {
        return false;
    }
    return true;
}

// ---- W13A v5 Builder ----
struct W13Builder {
    struct Tex { uint32_t w, h; uint8_t cms, cmt; Bytes rgba; };
    struct Vtx { float x, y, z, s, t; uint8_t r, g, b, a; };
    struct DrawKey {
        uint32_t piece, tex, flags, amb;
        bool operator<(const DrawKey& o) const {
            if (piece != o.piece) return piece < o.piece;
            if (flags != o.flags) return flags < o.flags;
            if (amb != o.amb) return amb < o.amb;
            return tex < o.tex;
        }
    };

    std::vector<Tex> texs;
    std::map<uint64_t, uint32_t> tex_cache;
    int white_tex_id = -1;
    std::map<DrawKey, std::vector<std::array<Vtx, 3>>> buckets;

    uint32_t white_tex() {
        if (white_tex_id >= 0) return uint32_t(white_tex_id);
        Tex t{ 1, 1, 2, 2, { 255, 255, 255, 255 } };
        white_tex_id = int(texs.size());
        texs.push_back(std::move(t));
        return uint32_t(white_tex_id);
    }

    int add_tex(const ri::RomFiles& rf, uint32_t tex_id, uint32_t pal_id, bool bw_mode) {
        const uint64_t key = (uint64_t(tex_id) << 32) | uint64_t(pal_id) | (bw_mode ? (1ull << 63) : 0ull);
        auto it = tex_cache.find(key);
        if (it != tex_cache.end()) return int(it->second);
        const Bytes* tb = rf.get(tex_id);
        const Bytes* pb = rf.get(pal_id);
        if (!tb || !pb) return -1;
        AkiPic pic;
        if (!decode_aki_tex(*tb, *pb, bw_mode, pic)) return -1;
        const uint32_t id = uint32_t(texs.size());
        texs.push_back({ pic.w, pic.h, pic.cms, pic.cmt, std::move(pic.rgba) });
        tex_cache[key] = id;
        return int(id);
    }

    void emit_mesh(const AkiMesh& m, uint32_t piece, int tex_idx, uint32_t extra_flags = 0, uint32_t amb = 0x00FFFFFFu) {
        if (m.tris.empty()) return;
        const uint32_t tid = tex_idx >= 0 ? uint32_t(tex_idx) : white_tex();
        const Tex& tx = texs[size_t(tid)];
        const uint32_t flags = extra_flags
                             | (uint32_t(tx.cms & 3u) << wwe13_arena::DRAW_CMS_SHIFT)
                             | (uint32_t(tx.cmt & 3u) << wwe13_arena::DRAW_CMT_SHIFT);
        auto& dst = buckets[{ piece, tid, flags, amb }];
        const double inv_w = tx.w > 0 ? 1.0 / double(tx.w) : 1.0;
        const double inv_h = tx.h > 0 ? 1.0 / double(tx.h) : 1.0;
        for (const auto& t : m.tris) {
            std::array<Vtx, 3> tri{};
            for (int k = 0; k < 3; k++) {
                const int vi = t[size_t(k)];
                const auto& p = m.pts[size_t(vi)];
                const auto& u = m.uv[size_t(vi)];
                const auto& c = m.rgb[size_t(vi)];
                tri[size_t(k)] = {
                    float(p[0]), float(p[1]), float(p[2]),
                    tex_idx >= 0 ? float(double(u[0]) * inv_w) : 0.5f,
                    tex_idx >= 0 ? float(double(u[1]) * inv_h) : 0.5f,
                    c[0], c[1], c[2], 255
                };
            }
            dst.push_back(tri);
        }
    }

    Bytes build(size_t* out_tris = nullptr) const {
        Bytes points, idx, draws;
        uint32_t npoints = 0, nidx = 0, ndraws = 0;
        for (const auto& [key, tris] : buckets) {
            if (tris.empty()) continue;
            const uint32_t first = nidx;
            for (const auto& tri : tris) {
                for (const Vtx& v : tri) {
                    put32(idx, npoints++);
                    nidx++;
                    putf(points, v.x); putf(points, v.y); putf(points, v.z);
                    putf(points, v.s); putf(points, v.t);
                    points.push_back(v.r); points.push_back(v.g); points.push_back(v.b); points.push_back(v.a);
                    putf(points, 0.0); putf(points, 1.0); putf(points, 0.0);
                }
            }
            put32(draws, key.tex);
            put32(draws, first);
            put32(draws, nidx - first);
            put32(draws, key.flags);
            put32(draws, key.piece);
            put32(draws, key.amb);
            ndraws++;
        }
        if (out_tris) *out_tris = size_t(nidx / 3u);
        Bytes out;
        out.insert(out.end(), { 'W', '1', '3', 'A' });
        put32(out, 5u);
        put32(out, uint32_t(texs.size()));
        put32(out, npoints);
        put32(out, nidx);
        put32(out, ndraws);
        for (const Tex& t : texs) {
            put32(out, t.w);
            put32(out, t.h);
            out.insert(out.end(), t.rgba.begin(), t.rgba.end());
        }
        out.insert(out.end(), points.begin(), points.end());
        out.insert(out.end(), idx.begin(), idx.end());
        out.insert(out.end(), draws.begin(), draws.end());
        put32(out, 0u);     // 0 dynamic lights (baked N64 vertex color * amb 0xFFFFFF * ent_light_)
        putf(out, 1.0);
        return out;
    }
};

// Quantize a 128x96 RGBA Arena Select preview card into 6 x 2,576-byte CI8 TEX tiles (15,456 bytes).
Bytes pack_preview_tiles(const Bytes& img) {
    auto write_tex0_ci8_64x32_header = [](Bytes& dst) {
        auto push_be16 = [](Bytes& d, uint16_t v) {
            d.push_back(uint8_t(v >> 8));
            d.push_back(uint8_t(v & 0xFFu));
        };
        dst.push_back('T'); dst.push_back('E'); dst.push_back('X'); dst.push_back(0);
        push_be16(dst, 64u);
        push_be16(dst, 32u);
        dst.push_back(8u);   // CI8
        dst.push_back(2u);   // indexed format
        push_be16(dst, 256u); // palette count
        for (int pad = 0; pad < 4; ++pad) dst.push_back(0u);
    };
    Bytes out;
    out.reserve(6u * 2576u);
    auto c555 = [](int r, int g, int b) -> rr::C3 {
        return { (r * 31 + 127) / 255, (g * 31 + 127) / 255, (b * 31 + 127) / 255 };
    };
    auto p5551 = [](const rr::C3& p) -> uint16_t {
        return uint16_t((p[0] << 11) | (p[1] << 6) | (p[2] << 1) | 1);
    };
    for (int k = 0; k < 6; k++) {
        const int x0 = 64 * (k / 3), y0 = 32 * (k % 3);
        std::vector<size_t> op;
        std::vector<rr::C3> cols;
        std::vector<const uint8_t*> tile;
        tile.reserve(64 * 32);
        for (int y = 0; y < 32; y++)
            for (int x = 0; x < 64; x++)
                tile.push_back(&img[4u * (size_t(y0 + y) * 128u + size_t(x0 + x))]);
        for (size_t i = 0; i < tile.size(); i++)
            if (tile[i][3] >= 128) { op.push_back(i); cols.push_back(c555(tile[i][0], tile[i][1], tile[i][2])); }
        std::vector<rr::C3> pal;
        std::vector<rr::i64> idx;
        rr::quantise(cols, 255, pal, idx);
        Bytes ci(tile.size(), 0);
        for (size_t j = 0; j < op.size(); j++) ci[op[j]] = uint8_t(idx[j] + 1);
        write_tex0_ci8_64x32_header(out);
        std::vector<uint16_t> tl = { 0 };
        for (const auto& p : pal) tl.push_back(p5551(p));
        tl.resize(256, 0);
        for (uint16_t c : tl) { out.push_back(uint8_t(c >> 8)); out.push_back(uint8_t(c)); }
        out.insert(out.end(), ci.begin(), ci.end());
    }
    return out;
}

// Closed 8-segment clockwise rectangular barricade at +-B (matching native_arena_walls.cpp splice_barricade).
json make_closed_barricade(int B) {
    const int H = B / 2;
    return {
        { "back", 4 },
        { "segs", {
            {  0,  B,  H,  B },  // 0 (id 12)
            {  H,  B,  B,  B },  // 1
            {  B,  B,  B, -B },  // 2 (idx14, id 14)
            {  B, -B,  H, -B },  // 3 (back-1, id 15)
            {  H, -B, -H, -B },  // 4 (back, id 16)
            { -H, -B, -B, -B },  // 5 (back+1, id 17)
            { -B, -B, -B,  B },  // 6 (idx18, id 18)
            { -B,  B,  0,  B }   // 7 (N-1, id 20)
        } }
    };
}

// Open-aisle 8-segment rectangular barricade at +-B with +-aisle_x opening on +Z (for VPW2 Dome Road hanamichi).
json make_open_barricade(int B, int aisle_x) {
    const int H = B / 2;
    return {
        { "back", 4 },
        { "segs", {
            {  aisle_x,  B,  H,  B },  // 0 (id 12)
            {  H,  B,  B,  B },        // 1
            {  B,  B,  B, -B },        // 2 (idx14, id 14)
            {  B, -B,  H, -B },        // 3 (back-1, id 15)
            {  H, -B, -H, -B },        // 4 (back, id 16)
            { -H, -B, -B, -B },        // 5 (back+1, id 17)
            { -B, -B, -B,  B },        // 6 (idx18, id 18)
            { -B,  B, -aisle_x,  B }   // 7 (N-1, id 20)
        } }
    };
}

// Walk map for VPW2 Dome Road's elevated hanamichi ramp (draw 19: X=-140..+140, Z=280..1160, flat Y=90).
// Uses a symmetric X0=-240..+240 grid so Y=90 stays strictly inside |X|<=120 (never bleeding onto Y=0 ringside),
// and adds solid hanamichi side walls (props) from Z=280..530 so ringside fighters cannot clip laterally through it.
json make_dome_road_walk() {
    constexpr int CELL = 40;
    constexpr int X0 = -240, Z0 = 280, GW = 12, GH = 23;  // X: -240..+240 (symmetric), Z: 280..1200
    json cells = json::array();
    for (int iz = 0; iz < GH; iz++) {
        const int z = Z0 + iz * CELL + CELL / 2;
        for (int ix = 0; ix < GW; ix++) {
            const int x = X0 + ix * CELL + CELL / 2;
            if (std::abs(x) <= 120 && z >= 280 && z <= 1160) {
                cells.push_back(45);   // Y = 90 (XrsArena cell stores height / 2)
            } else if (z >= 280 && z < 530 && std::abs(x) >= 160) {
                cells.push_back(0);    // Y = 0 ringside floor cleanly outside hanamichi side walls
            } else {
                cells.push_back(255);  // unwalkable crowd / hanamichi side wall strip
            }
        }
    }
    return {
        { "version", 1 },
        { "mouth_z", 530 },
        { "aisle_x", 140 },
        { "floor_end", 530 },
        { "door_line", 800 },
        { "door_id", 0 },
        { "front", 840 },
        { "arrive", { 0, 1080 } },
        { "crash_test", { 0, 900 } },
        { "crowd_z", 680 },
        { "crowd_y", 160 },
        { "path", {
            { -140,  530, -140, 1160, 1 },
            { -140, 1160,  140, 1160, 1 },
            {  140, 1160,  140,  530, 1 }
        } },
        { "props", {
            // Solid left (-X) hanamichi side wall from ring apron (Z=280) to barricade (Z=530)
            {
                { -154, 280, -154, 530 },
                { -154, 530, -140, 530 },
                { -140, 530, -140, 280 },
                { -140, 280, -154, 280 }
            },
            // Solid right (+X) hanamichi side wall from ring apron (Z=280) to barricade (Z=530)
            {
                {  140, 280,  140, 530 },
                {  140, 530,  154, 530 },
                {  154, 530,  154, 280 },
                {  154, 280,  140, 280 }
            }
        } },
        { "floors", {
            { -140, 140, 280, 1160, 90, 90 }
        } },
        { "grid", { { "x0", X0 }, { "z0", Z0 }, { "w", GW }, { "h", GH }, { "cells", cells } } }
    };
}

// Compute rounded bounding-box centers for corner 0 post/pad/link pieces.
std::array<std::array<int, 3>, 3> compute_corner_centers(const AkiMesh& post, const AkiMesh& pad, const AkiMesh& link) {
    std::array<std::array<int, 3>, 3> out{};
    const AkiMesh* ms[3] = { &post, &pad, &link };
    for (int k = 0; k < 3; k++) {
        if (ms[k]->pts.empty()) continue;
        double lo[3] = { 1e9, 1e9, 1e9 }, hi[3] = { -1e9, -1e9, -1e9 };
        for (const auto& p : ms[k]->pts) {
            for (int c = 0; c < 3; c++) { lo[c] = std::min(lo[c], p[c]); hi[c] = std::max(hi[c], p[c]); }
        }
        for (int c = 0; c < 3; c++) out[size_t(k)][size_t(c)] = int(std::floor(0.5 * (lo[c] + hi[c]) + 0.5));
    }
    return out;
}

// Writes one finished arena into its folder under the output root. The files
// are first written to a "_<folder>.part" folder and the old folder is moved
// aside to "_<folder>.old", so a half-written arena is never left where the
// game would read it. Returns whether the arena was written.
bool write_arena_folder(const fs::path& root, const std::string& folder, const json& aj, const Bytes& w13a,
                        const wwe13_arena::Picture* logo_pic, const wwe13_arena::RingMade& ring_made,
                        const float eye[3], const float at[3]) {
    std::error_code ec;
    const fs::path dir = root / fs::u8path(folder);
    const fs::path part = root / fs::u8path("_" + folder + ".part");
    const fs::path old = root / fs::u8path("_" + folder + ".old");
    fs::remove_all(part, ec);
    fs::create_directories(part, ec);

    Bytes preview_bin;
    {
        Bytes rgba;
        std::string pw;
        if (wwe13_arena::render_w13a_preview(w13a, logo_pic, &ring_made, eye, at, true, rgba, pw) && rgba.size() == 128u * 96u * 4u) {
            preview_bin = pack_preview_tiles(rgba);
        } else if (!pw.empty()) {
            log_aki(folder + ": preview warning: " + pw);
        }
    }

    const std::string ajt = aj.dump(1) + "\n";
    bool ok = true;
    { std::ofstream o(part / "arena.json", std::ios::binary); o << ajt; ok = ok && bool(o); }
    { std::ofstream o(part / "arena.w13", std::ios::binary); o.write(reinterpret_cast<const char*>(w13a.data()), std::streamsize(w13a.size())); ok = ok && bool(o); }
    if (!preview_bin.empty()) {
        std::ofstream o(part / "preview.bin", std::ios::binary);
        o.write(reinterpret_cast<const char*>(preview_bin.data()), std::streamsize(preview_bin.size()));
        ok = ok && bool(o);
    }
    const bool had = fs::exists(dir, ec);
    // Preserve nameplate / show-open sidecars across version rebuilds, but drop 3D renders
    // (preview_hd.png, backdrop_hd.png, backdrop.bin) so arcade_arena_gfx_build re-renders them from the updated arena.w13.
    if (ok && had) {
        for (const auto& entry : fs::directory_iterator(dir, ec)) {
            if (!entry.is_regular_file(ec)) continue;
            const std::string fn = entry.path().filename().string();
            if (fn == "arena.json" || fn == "arena.w13" || fn == "preview.bin" ||
                fn == "preview_hd.png" || fn == "backdrop_hd.png" || fn == "backdrop.bin") continue;
            fs::copy_file(entry.path(), part / entry.path().filename(), fs::copy_options::overwrite_existing, ec);
        }
    }
    if (ok && had) { fs::remove_all(old, ec); fs::rename(dir, old, ec); ok = !ec; }
    if (ok) { fs::rename(part, dir, ec); ok = !ec; }
    if (had) {
        if (ok) fs::remove_all(old, ec);
        else if (!fs::exists(dir, ec)) fs::rename(old, dir, ec);
    }
    if (!ok) fs::remove_all(part, ec);
    return ok;
}

// ---- Builder 1: AKI '97 (World Tour & Virtual Pro Wrestling 64) ----
struct Aki97Cfg {
    const char* game;
    uint32_t ov1_rom;
    uint32_t ov1_vram;
    uint32_t ring_meshes_vram;
    uint32_t ring_pals_ptrs_vram;
    uint32_t flr_meshes_vram;
    uint32_t flr_pals_ptrs_vram;
    uint32_t lights_mesh, lights_tex, lights_pal;
    uint32_t pad_s0_mesh, pad_s0_tex, pad_s1_mesh, pad_s1_tex;
    uint32_t conn_mesh, conn_tex, post_mesh, post_tex;
    uint32_t corner_pals_vram;
    uint32_t n_full_vram, crowd_mesh_ptrs_vram, crowd_palA_ptrs_vram, crowd_palB_ptrs_vram;
};

struct Aki97ArenaDef {
    int v;
    const char* folder;
    const char* name;
    int corner_style;   // 0 = JP long pad, 1 = US 3-pad
    bool bw_mode;
};

// Builds every arena of one 1997-engine AKI game (World Tour or VPW64) from
// the player's ROM, using that game's table of addresses (cfg) and its list
// of arenas (defs). Each arena is put together from the ring, the ringside
// floor and guardrail, the lights, the corners and the crowd and stands, then
// written as a folder arena. Returns how many arenas were made; 0 when that
// ROM isn't there.
int build_aki97_game(ri::Roms& roms, const Aki97Cfg& cfg, const std::vector<Aki97ArenaDef>& defs, const fs::path& out_root) {
    const ri::RomFiles* rf = roms.files(cfg.game);
    if (!rf) return 0;
    const Bytes& rom = rf->rom();
    auto ov1 = [&](uint32_t vram) -> size_t { return size_t(cfg.ov1_rom) + size_t(vram - cfg.ov1_vram); };

    uint16_t ring_m[5];
    for (int i = 0; i < 5; i++) ring_m[i] = be16(rom, ov1(cfg.ring_meshes_vram) + 2u * i);
    const uint16_t flr_m = be16(rom, ov1(cfg.flr_meshes_vram));
    const uint16_t bar_m = be16(rom, ov1(cfg.flr_meshes_vram) + 2u);
    uint16_t c_pals[4][3];
    for (int c = 0; c < 4; c++)
        for (int k = 0; k < 3; k++)
            c_pals[c][k] = be16(rom, ov1(cfg.corner_pals_vram) + 2u * (3u * c + k));

    int made = 0;
    for (const Aki97ArenaDef& def : defs) {
        W13Builder b;
        const bool bw = def.bw_mode;

        // 1. Ring (5 meshes, rotated 180 deg Y so center logo reads left-to-right from hard cam)
        const uint32_t rp_vram = be32(rom, ov1(cfg.ring_pals_ptrs_vram) + 4u * uint32_t(def.v));
        if (!rp_vram) continue;
        uint16_t ring_p[5];
        for (int i = 0; i < 5; i++) ring_p[i] = be16(rom, ov1(rp_vram) + 2u * i);
        for (int i = 0; i < 5; i++) {
            const Bytes* mb = rf->get(ring_m[i]);
            AkiMesh m;
            if (!mb || !decode_aki_mesh(*mb, m)) continue;
            unlit_sentinel(m);
            rot_mesh(m, 2);
            // Tiny Y lift on center logo decals (meshes 3, 4) so hardware Z-buffer never Z-fights with mat (mesh 2)
            if (i >= 3) shift_mesh(m, 0.0, 0.35, 0.0);
            const int tid = b.add_tex(*rf, uint32_t(ring_p[i]) + 1u, ring_p[i], bw);
            const uint32_t piece = (i == 0) ? wwe13_arena::PIECE_RING_APRON : wwe13_arena::PIECE_RING_MAT;
            b.emit_mesh(m, piece, tid);
        }

        // 2. Ringside Floor & Guardrail (4 sides @ 0, 90, 180, 270 deg)
        const uint32_t fp_vram = be32(rom, ov1(cfg.flr_pals_ptrs_vram) + 4u * uint32_t(def.v));
        const uint16_t flr_pal = be16(rom, ov1(fp_vram));
        const uint16_t bar_pal = be16(rom, ov1(fp_vram) + 2u);
        const int flr_tid = b.add_tex(*rf, uint32_t(flr_pal) + 1u, flr_pal, bw);
        const int bar_tid = b.add_tex(*rf, uint32_t(bar_pal) + 1u, bar_pal, bw);
        AkiMesh fm, bm;
        const bool ok_fm = rf->get(flr_m) && decode_aki_mesh(*rf->get(flr_m), fm);
        const bool ok_bm = rf->get(bar_m) && decode_aki_mesh(*rf->get(bar_m), bm);
        if (ok_fm) unlit_sentinel(fm);
        if (ok_bm) unlit_sentinel(bm);
        for (int s = 0; s < 4; s++) {
            if (ok_fm) { AkiMesh r = fm; rot_mesh(r, s); b.emit_mesh(r, wwe13_arena::PIECE_SET, flr_tid); }
            if (ok_bm) { AkiMesh r = bm; rot_mesh(r, s); b.emit_mesh(r, wwe13_arena::PIECE_SET, bar_tid); }
        }

        // 3. Overhead Lights Rig at Y = 500 (flip winding + DRAW_CULL_BACK so N64 downward-facing
        //    underside stays visible looking up while cameras looking down from above cull the back-face cleanly)
        if (const Bytes* lb = rf->get(cfg.lights_mesh)) {
            AkiMesh lm;
            if (decode_aki_mesh(*lb, lm)) {
                unlit_sentinel(lm);
                shift_mesh(lm, 0.0, 500.0, 0.0);
                for (auto& t : lm.tris) std::swap(t[1], t[2]);
                const int ltid = b.add_tex(*rf, cfg.lights_tex, cfg.lights_pal, bw);
                b.emit_mesh(lm, wwe13_arena::PIECE_SET, ltid, wwe13_arena::DRAW_CULL_BACK);
            }
        }

        // 4. 4-Color Corners (White/Red/White/Blue) rotated from (+X,+Z) into No Mercy corner 0 frame (-X,+Z)
        AkiMesh post_m, pad_m, conn_m;
        const uint32_t pad_mid = (def.corner_style == 0) ? cfg.pad_s0_mesh : cfg.pad_s1_mesh;
        const uint32_t pad_txid = (def.corner_style == 0) ? cfg.pad_s0_tex : cfg.pad_s1_tex;
        if (const Bytes* d = rf->get(cfg.post_mesh)) { decode_aki_mesh(*d, post_m); unlit_sentinel(post_m); shift_mesh(post_m, 0, 90, 0); rot_mesh(post_m, 3); }
        if (const Bytes* d = rf->get(pad_mid))       { decode_aki_mesh(*d, pad_m);  unlit_sentinel(pad_m);  shift_mesh(pad_m,  0, 125, 0); rot_mesh(pad_m,  3); }
        if (const Bytes* d = rf->get(cfg.conn_mesh)) { decode_aki_mesh(*d, conn_m); unlit_sentinel(conn_m); rot_mesh(conn_m, 3); }
        for (int c = 0; c < 4; c++) {
            const uint32_t base_p = wwe13_arena::PIECE_RING_CORNER_BASE + uint32_t(c) * 3u;
            const int post_tid = b.add_tex(*rf, cfg.post_tex, c_pals[c][2], bw);
            const int pad_tid  = b.add_tex(*rf, pad_txid,     c_pals[c][0], bw);
            const int conn_tid = b.add_tex(*rf, cfg.conn_tex, c_pals[c][1], bw);
            b.emit_mesh(post_m, base_p + 0u, post_tid);
            b.emit_mesh(pad_m,  base_p + 1u, pad_tid);
            b.emit_mesh(conn_m, base_p + 2u, conn_tid);
        }

        // 5. Crowd & Stands (4 quadrants @ 0, 90, 180, 270 deg, with 2-frame A/B animation when palA != palB)
        const uint8_t n_full = rom[ov1(cfg.n_full_vram) + size_t(def.v)];
        const uint32_t cm_vram = be32(rom, ov1(cfg.crowd_mesh_ptrs_vram) + 4u * uint32_t(def.v));
        const uint32_t pa_vram = be32(rom, ov1(cfg.crowd_palA_ptrs_vram) + 4u * uint32_t(def.v));
        const uint32_t pb_vram = be32(rom, ov1(cfg.crowd_palB_ptrs_vram) + 4u * uint32_t(def.v));
        for (uint8_t i = 0; i < n_full; i++) {
            const uint16_t mid = be16(rom, ov1(cm_vram) + 2u * i);
            const uint16_t palA = be16(rom, ov1(pa_vram) + 2u * i);
            const uint16_t palB = be16(rom, ov1(pb_vram) + 2u * i);
            if (!mid || !palA) continue;
            const Bytes* mb = rf->get(mid);
            AkiMesh cm;
            if (!mb || !decode_aki_mesh(*mb, cm)) continue;
            unlit_sentinel(cm);
            const int tidA = b.add_tex(*rf, uint32_t(palA) + 1u, palA, bw);
            const bool anim = (palB != 0 && palB != palA);
            const int tidB = anim ? b.add_tex(*rf, uint32_t(palB) + 1u, palB, bw) : -1;
            for (int q = 0; q < 4; q++) {
                AkiMesh r = cm;
                rot_mesh(r, q);
                if (anim && tidB >= 0) {
                    b.emit_mesh(r, wwe13_arena::PIECE_CROWD, tidA, wwe13_arena::DRAW_CROWD_FRAME_A);
                    b.emit_mesh(r, wwe13_arena::PIECE_CROWD, tidB, wwe13_arena::DRAW_CROWD_FRAME_B);
                } else {
                    b.emit_mesh(r, wwe13_arena::PIECE_CROWD, tidA);
                }
            }
        }

        size_t tris = 0;
        const Bytes w13a = b.build(&tris);
        const auto centers = compute_corner_centers(post_m, pad_m, conn_m);

        // Stitch left + right center mat logo (ring_p[3], ring_p[4]) into a 64x64 RGBA logo badge for preview.bin
        wwe13_arena::Picture logo;
        const wwe13_arena::Picture* logo_ptr = nullptr;
        {
            AkiPic lp, rp;
            const Bytes* lt = rf->get(uint32_t(ring_p[3]) + 1u), *lpal = rf->get(ring_p[3]);
            const Bytes* rt = rf->get(uint32_t(ring_p[4]) + 1u), *rpal = rf->get(ring_p[4]);
            if (lt && lpal && rt && rpal && decode_aki_tex(*lt, *lpal, bw, lp) && decode_aki_tex(*rt, *rpal, bw, rp) &&
                lp.w == rp.w && lp.h == rp.h && lp.w > 0) {
                logo.w = lp.w * 2u;
                logo.h = lp.h;
                logo.rgba.assign(size_t(logo.w) * logo.h * 4u, 0);
                for (uint32_t y = 0; y < lp.h; y++) {
                    std::memcpy(&logo.rgba[4u * (size_t(y) * logo.w)], &lp.rgba[4u * (size_t(y) * lp.w)], size_t(lp.w) * 4u);
                    std::memcpy(&logo.rgba[4u * (size_t(y) * logo.w + lp.w)], &rp.rgba[4u * (size_t(y) * rp.w)], size_t(rp.w) * 4u);
                }
                logo_ptr = &logo;
            }
        }

        wwe13_arena::RingMade rm;
        rm.made = true;
        rm.ropes = { { { 100, 100, 100 }, { 0, 0, 0 }, { 50, 50, 50 }, { 50, 50, 50 } } };
        rm.corners = centers;

        json aj = {
            { "name", def.name },
            { "based_on", 7 },
            { "game_arena", true },
            { "picture", "arena.w13" },
            { "no_stage", true },
            { "no_table", true },
            { "match_start", "in_ring_taunt" },
            { "entrance_start", { 0, 380 } },
            { "walls", { { "x", { 530, 500 } }, { "z_plus", { 530, 500 } }, { "z_minus", { 530, 500 } } } },
            { "barricade", make_closed_barricade(500) },
            { "ring", {
                { "per_corner", true },
                { "ropes", { { 100, 100, 100 }, { 0, 0, 0 }, { 50, 50, 50 }, { 50, 50, 50 } } },
                { "corners", { { centers[0][0], centers[0][1], centers[0][2] },
                               { centers[1][0], centers[1][1], centers[1][2] },
                               { centers[2][0], centers[2][1], centers[2][2] } } }
            } }
        };
        if (bw) aj["bw_mode"] = true;

        const float eye[3] = { -580.0f, 390.0f, -680.0f };
        const float at[3]  = {   20.0f, 130.0f,   80.0f };
        if (write_arena_folder(out_root, def.folder, aj, w13a, logo_ptr, rm, eye, at)) {
            log_aki(std::string(def.folder) + ": built \"" + def.name + "\" (" + std::to_string(tris) + " tris)");
            made++;
        } else {
            log_aki(std::string(def.folder) + ": FAILED to write");
        }
    }
    return made;
}

// ---- Builder 2: Virtual Pro Wrestling 2: Oudou Keishou (5 Playable Arenas) ----
struct Vpw2ArenaDef {
    int v;
    const char* folder;
    const char* name;
    bool dome_road;
    bool has_glows;
    uint16_t badge_pal;
};

// Builds the Virtual Pro Wrestling 2 arenas from the player's ROM: ring mat,
// aprons (with the roof and truss pieces split out), floor, barricades, the
// cheering front row and the crowd and stands, with the per-venue exceptions
// noted inside. Returns how many arenas were made; 0 when the ROM isn't
// there.
int build_vpw2_arenas(ri::Roms& roms, const fs::path& out_root) {
    const ri::RomFiles* rf = roms.files("vpw2");
    if (!rf) return 0;
    const Bytes& rom = rf->rom();
    auto rptr = [&](size_t off) -> size_t {
        const uint32_t v = be32(rom, off);
        return v >= 0x80000400u ? size_t(v - 0x7FFFF400u) : 0u;
    };

    static const std::vector<Vpw2ArenaDef> DEFS = {
        { 1, "vpw2_01_budokan",         "BUDOKAN (VPW2)",         false, true,  0x69Bu },  // Japanese flag emblem
        { 3, "vpw2_02_tokyo_dome",      "TOKYO DOME (VPW2)",      false, true,  0x000u },  // Signature dome-roof inset
        { 0, "vpw2_03_aki_hall",        "AKI HALL (VPW2)",        false, true,  0x000u },  // Signature hall-balcony inset
        { 2, "vpw2_04_outdoor_stadium", "OUTDOOR STADIUM (VPW2)", false, false, 0x000u },  // Signature night-tower inset
        { 4, "vpw2_05_dome_road",       "DOME ROAD (VPW2)",       true,  true,  0x000u },  // Signature hanamichi-gate inset
    };

    // Static VPW2 MAIN ROM offsets (VRAM - 0x7FFFF400)
    constexpr size_t MAT_M = 0x0485BC, MAT_P = 0x0485D4, MAT_N = 0x0485EC;
    constexpr size_t APR_M = 0x0485F8, APR_P = 0x048610, APR_N = 0x048628;
    constexpr size_t FLR_M = 0x048634, FLR_P = 0x04864C, FLR_N = 0x048664;
    constexpr size_t BAR_MA = 0x048544, BAR_MB = 0x04855C, BAR_PSTG = 0x048574, BAR_PA = 0x04858C, BAR_PB = 0x0485A4;
    constexpr size_t CRD_N = 0x048670, CRD_M = 0x048688, CRD_PA = 0x0486A0, CRD_PB = 0x0486B8;
    constexpr size_t UPP_M = 0x0477D0, UPP_PA = 0x0486D0, UPP_PB = 0x0486E8;
    constexpr size_t GLW_P = 0x048700;

    static const uint16_t CORNER_POST_PALS[4] = { 0x544u, 0x546u, 0x545u, 0x546u };  // Red, White, Blue, White

    int made = 0;
    for (const Vpw2ArenaDef& def : DEFS) {
        W13Builder b;
        const int v = def.v;
        const int world_rot = def.dome_road ? 2 : 0;  // VPW2 rotates Dome Road 180 deg Y so hanamichi runs along +Z

        // 1. Ring Mat
        {
            const size_t mp = rptr(MAT_M + 4u * v), pp = rptr(MAT_P + 4u * v);
            const int n = int(int16_t(be16(rom, MAT_N + 2u * v)));
            for (int i = 0; i < n; i++) {
                const uint16_t mid = be16(rom, mp + 2u * i), pid = be16(rom, pp + 2u * i);
                if (!mid || !pid) continue;
                AkiMesh m;
                if (const Bytes* d = rf->get(mid); d && decode_aki_mesh(*d, m)) {
                    unlit_sentinel(m);
                    if (world_rot) rot_mesh(m, world_rot);
                    b.emit_mesh(m, wwe13_arena::PIECE_RING_MAT, b.add_tex(*rf, uint32_t(pid) + 1u, pid, false));
                }
            }
        }

        // Helper: detect flat downward-facing AKI overhead light rigs (Y >= 450, thin Y span, -Y normals)
        // so we apply N64 backface culling (matching G_CULL_BACK: visible looking up, invisible looking down from above).
        auto is_overhead_downward_rig = [](const AkiMesh& m) -> bool {
            if (m.pts.empty() || m.tris.empty()) return false;
            double ylo = 1e9, yhi = -1e9;
            for (const auto& p : m.pts) { ylo = std::min(ylo, p[1]); yhi = std::max(yhi, p[1]); }
            if (ylo < 450.0 || (yhi - ylo) > 45.0) return false;
            int neg = 0, pos = 0;
            for (const auto& t : m.tris) {
                const auto& a = m.pts[t[0]], &bp = m.pts[t[1]], &c = m.pts[t[2]];
                const double cy = (bp[2] - a[2]) * (c[0] - a[0]) - (bp[0] - a[0]) * (c[2] - a[2]);
                if (cy < -1e-3) neg++; else if (cy > 1e-3) pos++;
            }
            return neg > 0 && pos == 0;
        };

        // 2. Aprons (+ Overhead Roof/Flag/Truss/Towers split out into PIECE_SET!)
        {
            const size_t mp = rptr(APR_M + 4u * v), pp = rptr(APR_P + 4u * v);
            const int n = int(int16_t(be16(rom, APR_N + 2u * v)));
            for (int i = 0; i < n; i++) {
                const uint16_t mid = be16(rom, mp + 2u * i), pid = be16(rom, pp + 2u * i);
                if (!mid || !pid) continue;
                AkiMesh m;
                if (const Bytes* d = rf->get(mid); d && decode_aki_mesh(*d, m)) {
                    unlit_sentinel(m);
                    if (world_rot) rot_mesh(m, world_rot);
                    const bool is_ring_apron = (mid >= 0x54Fu && mid <= 0x552u);
                    const int tid = b.add_tex(*rf, uint32_t(pid) + 1u, pid, false);
                    if (!is_ring_apron && is_overhead_downward_rig(m)) {
                        for (auto& t : m.tris) std::swap(t[1], t[2]);
                        b.emit_mesh(m, wwe13_arena::PIECE_SET, tid, wwe13_arena::DRAW_CULL_BACK);
                    } else {
                        b.emit_mesh(m, is_ring_apron ? wwe13_arena::PIECE_RING_APRON : wwe13_arena::PIECE_SET, tid);
                    }
                }
            }
        }

        // 3. Floor (+ Dome Roof)
        {
            const size_t mp = rptr(FLR_M + 4u * v), pp = rptr(FLR_P + 4u * v);
            const int n = int(int16_t(be16(rom, FLR_N + 2u * v)));
            for (int i = 0; i < n; i++) {
                const uint16_t mid = be16(rom, mp + 2u * i), pid = be16(rom, pp + 2u * i);
                if (!mid || !pid) continue;
                AkiMesh m;
                if (const Bytes* d = rf->get(mid); d && decode_aki_mesh(*d, m)) {
                    unlit_sentinel(m);
                    if (world_rot) rot_mesh(m, world_rot);
                    const int tid = b.add_tex(*rf, uint32_t(pid) + 1u, pid, false);
                    if (is_overhead_downward_rig(m)) {
                        for (auto& t : m.tris) std::swap(t[1], t[2]);
                        b.emit_mesh(m, wwe13_arena::PIECE_SET, tid, wwe13_arena::DRAW_CULL_BACK);
                    } else {
                        b.emit_mesh(m, wwe13_arena::PIECE_SET, tid);
                    }
                }
            }
        }

        // 4. Barricades (4 sides @ 0, 90, 180, 270 deg; side 0 uses palStg which omits center on Dome Road +Z!)
        {
            const size_t ma = rptr(BAR_MA + 4u * v), mb = rptr(BAR_MB + 4u * v);
            const size_t ps = rptr(BAR_PSTG + 4u * v), pa = rptr(BAR_PA + 4u * v), pb = rptr(BAR_PB + 4u * v);
            for (int side = 0; side < 4; side++) {
                for (int i = 0; i < 3; i++) {
                    const uint16_t pidA = be16(rom, (side == 0 ? ps : pa) + 2u * i);
                    const uint16_t pidB = be16(rom, (side == 0 ? ps : pb) + 2u * i);
                    const uint16_t midA = be16(rom, ma + 2u * i);
                    const uint16_t midB = be16(rom, mb + 2u * i);
                    if (midA && pidA) {
                        AkiMesh m;
                        if (const Bytes* d = rf->get(midA); d && decode_aki_mesh(*d, m)) {
                            unlit_sentinel(m);
                            rot_mesh(m, side);
                            b.emit_mesh(m, wwe13_arena::PIECE_SET, b.add_tex(*rf, uint32_t(pidA) + 1u, pidA, false));
                        }
                    }
                    if (midB && pidB) {
                        AkiMesh m;
                        if (const Bytes* d = rf->get(midB); d && decode_aki_mesh(*d, m)) {
                            unlit_sentinel(m);
                            rot_mesh(m, side);
                            b.emit_mesh(m, wwe13_arena::PIECE_SET, b.add_tex(*rf, uint32_t(pidB) + 1u, pidB, false));
                        }
                    }
                }
            }
        }

        // 5. Upper Corner Barricades & Cheering Front-Row Hands (4 sides, skip +Z side 0 on Dome Road)
        {
            const size_t pa = rptr(UPP_PA + 4u * v), pb = rptr(UPP_PB + 4u * v);
            for (int side = 0; side < 4; side++) {
                if (def.dome_road && side == 0) continue;
                for (int i = 0; i < 5; i++) {
                    const uint16_t mid = be16(rom, UPP_M + 2u * i);
                    const uint16_t palA = be16(rom, pa + 2u * i);
                    const uint16_t palB = be16(rom, pb + 2u * i);
                    if (!mid || !palA) continue;
                    AkiMesh m;
                    if (const Bytes* d = rf->get(mid); d && decode_aki_mesh(*d, m)) {
                        unlit_sentinel(m);
                        rot_mesh(m, side);
                        const int tidA = b.add_tex(*rf, uint32_t(palA) + 1u, palA, false);
                        const bool anim = (palB != 0 && palB != palA);
                        const int tidB = anim ? b.add_tex(*rf, uint32_t(palB) + 1u, palB, false) : -1;
                        if (anim && tidB >= 0) {
                            b.emit_mesh(m, wwe13_arena::PIECE_CROWD, tidA, wwe13_arena::DRAW_CROWD_FRAME_A);
                            b.emit_mesh(m, wwe13_arena::PIECE_CROWD, tidB, wwe13_arena::DRAW_CROWD_FRAME_B);
                        } else {
                            b.emit_mesh(m, wwe13_arena::PIECE_SET, tidA);
                        }
                    }
                }
            }
        }

        // 6. Crowd & Stands (4 world-space groups g=0..3; rotated 180 deg Y on Dome Road!)
        {
            const size_t cnt_off = rptr(CRD_N + 4u * v);
            const size_t m_tab = rptr(CRD_M + 4u * v);
            const size_t pa_tab = rptr(CRD_PA + 4u * v);
            const size_t pb_tab = rptr(CRD_PB + 4u * v);
            for (int g = 0; g < 4; g++) {
                const uint8_t n = rom[cnt_off + size_t(g)];
                const size_t mp = rptr(m_tab + 4u * g);
                const size_t pap = rptr(pa_tab + 4u * g);
                const size_t pbp = rptr(pb_tab + 4u * g);
                for (uint8_t i = 0; i < n; i++) {
                    const uint16_t mid = be16(rom, mp + 2u * i);
                    const uint16_t palA = be16(rom, pap + 2u * i);
                    const uint16_t palB = be16(rom, pbp + 2u * i);
                    if (!mid || !palA) continue;
                    AkiMesh m;
                    if (const Bytes* d = rf->get(mid); d && decode_aki_mesh(*d, m)) {
                        unlit_sentinel(m);
                        if (world_rot) rot_mesh(m, world_rot);
                        if (v == 0) {
                            // Korakuen Hall's south balcony/pillar facade sits at z = -920..-970 right in front of
                            // No Mercy's match hard-cam. Drop only south-wall triangles (all 3 verts at z <= -880)
                            // while keeping north/east/west balconies, pillars, and all -Z ringside crowd intact.
                            std::vector<std::array<int, 3>> kept;
                            kept.reserve(m.tris.size());
                            for (const auto& t : m.tris) {
                                if (m.pts[t[0]][2] <= -880.0 && m.pts[t[1]][2] <= -880.0 && m.pts[t[2]][2] <= -880.0) continue;
                                kept.push_back(t);
                            }
                            m.tris = std::move(kept);
                            if (m.tris.empty()) continue;
                        }
                        const int tidA = b.add_tex(*rf, uint32_t(palA) + 1u, palA, false);
                        const bool anim = (palB != 0 && palB != palA);
                        const int tidB = anim ? b.add_tex(*rf, uint32_t(palB) + 1u, palB, false) : -1;
                        // Keep Dome Road hanamichi ramp, stage deck, gate & truss pillars in PIECE_SET
                        const bool is_stage = def.dome_road && ((mid >= 0x89Eu && mid <= 0x8A4u) || (mid >= 0x85Eu && mid <= 0x865u));
                        const uint32_t piece = is_stage ? wwe13_arena::PIECE_SET : wwe13_arena::PIECE_CROWD;
                        if (anim && tidB >= 0) {
                            b.emit_mesh(m, piece, tidA, wwe13_arena::DRAW_CROWD_FRAME_A);
                            b.emit_mesh(m, piece, tidB, wwe13_arena::DRAW_CROWD_FRAME_B);
                        } else {
                            b.emit_mesh(m, piece, tidA);
                        }
                    }
                }
            }
        }

        // 7. Overhead Lens-Flare Billboards (0x61C..0x627):
        // NOTE: In AKI's N64 engine (matching gea_build_arena_light_flares / orig_draw_arena_light_flares),
        // these 12 meshes are camera-aligned lens-flare sprites that remain hidden unless the camera looks UP
        // into the lights. Do NOT bake them as static horizontal discs over the ring.
        (void)GLW_P;

        // 8. 4-Color AJPW Ring Corners (Red/White/Blue/White posts 0x53D, white pads 0x543, metallic hardware 0x540)
        // VPW2 corners sit in (+X,-Z) -> rotate 180 deg Y (rot_mesh 2) into No Mercy corner 0 frame (-X,+Z).
        AkiMesh post_m, pad_m, hw_m;
        if (const Bytes* d = rf->get(0x53Du)) { decode_aki_mesh(*d, post_m); unlit_sentinel(post_m); rot_mesh(post_m, 2); }
        if (const Bytes* d = rf->get(0x543u)) { decode_aki_mesh(*d, pad_m);  rot_mesh(pad_m,  2); }
        if (const Bytes* d = rf->get(0x540u)) { decode_aki_mesh(*d, hw_m);   unlit_sentinel(hw_m);   rot_mesh(hw_m,   2); }
        const int hw_tid = b.add_tex(*rf, 0x542u, 0x541u, false);
        for (int c = 0; c < 4; c++) {
            const uint32_t base_p = wwe13_arena::PIECE_RING_CORNER_BASE + uint32_t(c) * 3u;
            const int post_tid = b.add_tex(*rf, 0x547u, CORNER_POST_PALS[c], false);
            b.emit_mesh(post_m, base_p + 0u, post_tid);
            b.emit_mesh(pad_m,  base_p + 1u, -1);       // untextured vertex-shaded pad
            b.emit_mesh(hw_m,   base_p + 2u, hw_tid);
        }

        size_t tris = 0;
        const Bytes w13a = b.build(&tris);
        const auto centers = compute_corner_centers(post_m, pad_m, hw_m);

        wwe13_arena::RingMade rm;
        rm.made = true;
        rm.ropes = { { { 100, 100, 100 }, { 0, 0, 0 }, { 50, 50, 50 }, { 50, 50, 50 } } };
        rm.corners = centers;

        wwe13_arena::Picture logo;
        const wwe13_arena::Picture* logo_ptr = nullptr;
        if (def.badge_pal != 0u) {
            AkiPic p;
            const Bytes* tb = rf->get(uint32_t(def.badge_pal) + 1u), *pb = rf->get(def.badge_pal);
            if (tb && pb && decode_aki_tex(*tb, *pb, false, p)) {
                logo = { p.w, p.h, std::move(p.rgba) };
                logo_ptr = &logo;
            }
        } else {
            // Render a crisp signature 3D venue detail inset (dome roof, Korakuen balcony, light tower, hanamichi gate)
            float ieye[3] = { -160.0f, 180.0f, -340.0f };
            float iat[3]  = {    0.0f, 220.0f,  520.0f };
            if (def.v == 3) {       // Tokyo Dome: sweeping arched dome roof & upper bowl
                ieye[0] = -320.0f; ieye[1] = 240.0f; ieye[2] = -520.0f;
                iat[0]  =    0.0f; iat[1]  = 420.0f; iat[2]  =  600.0f;
            } else if (def.v == 0) { // AKI Hall (Korakuen): iconic orange/wood balcony & ring
                ieye[0] = -360.0f; ieye[1] = 240.0f; ieye[2] = -460.0f;
                iat[0]  =  180.0f; iat[1]  = 310.0f; iat[2]  =  420.0f;
            } else if (def.v == 2) { // Outdoor Stadium: illuminated night floodlight tower
                ieye[0] = -380.0f; ieye[1] = 220.0f; ieye[2] = -520.0f;
                iat[0]  = -120.0f; iat[1]  = 520.0f; iat[2]  =  560.0f;
            } else if (def.dome_road) { // Dome Road: elevated hanamichi ramp & entrance gate
                ieye[0] = -140.0f; ieye[1] = 260.0f; ieye[2] =  480.0f;
                iat[0]  =    0.0f; iat[1]  = 210.0f; iat[2]  = 1680.0f;
            }
            Bytes inset_full;
            std::string iwhy;
            if (wwe13_arena::render_w13a_preview(w13a, nullptr, &rm, ieye, iat, true, inset_full, iwhy) &&
                inset_full.size() == 128u * 96u * 4u) {
                // Crop the 100x74 3D viewport (1..101, 1..75) cleanly into the 52x48 square badge
                logo.w = 100u; logo.h = 74u;
                logo.rgba.resize(100u * 74u * 4u);
                for (uint32_t y = 0; y < 74u; y++) {
                    std::memcpy(&logo.rgba[size_t(y) * 100u * 4u],
                                &inset_full[(size_t(y + 1u) * 128u + 1u) * 4u], 100u * 4u);
                }
                logo_ptr = &logo;
            }
        }

        json aj = {
            { "name", def.name },
            { "based_on", 7 },
            { "game_arena", true },
            { "picture", "arena.w13" },
            { "no_stage", !def.dome_road },
            { "no_table", true },
            { "walls", { { "x", { 530, 530 } }, { "z_plus", { 530, 530 } }, { "z_minus", { 530, 530 } } } },
            { "barricade", def.dome_road ? make_open_barricade(530, 140) : make_closed_barricade(530) },
            { "ring", {
                { "per_corner", true },
                { "ropes", { { 100, 100, 100 }, { 0, 0, 0 }, { 50, 50, 50 }, { 50, 50, 50 } } },
                { "corners", { { centers[0][0], centers[0][1], centers[0][2] },
                               { centers[1][0], centers[1][1], centers[1][2] },
                               { centers[2][0], centers[2][1], centers[2][2] } } }
            } }
        };
        if (def.dome_road) {
            aj["walk"] = make_dome_road_walk();
        } else {
            aj["match_start"] = "ringside_walk";
            aj["entrance_start"] = { 0, 440 };
        }

        const float eye[3] = { def.dome_road ? -340.0f : -620.0f,
                               def.dome_road ?  440.0f :  410.0f,
                               def.dome_road ? -640.0f : -760.0f };
        const float at[3]  = { def.dome_road ?   10.0f :   20.0f,
                               def.dome_road ?  145.0f :  160.0f,
                               def.dome_road ?  480.0f :  120.0f };
        if (write_arena_folder(out_root, def.folder, aj, w13a, logo_ptr, rm, eye, at)) {
            log_aki(std::string(def.folder) + ": built \"" + def.name + "\" (" + std::to_string(tris) + " tris)");
            made++;
        } else {
            log_aki(std::string(def.folder) + ": FAILED to write");
        }
    }
    return made;
}

// Reads a JSON file and returns it if it is an object; a missing, unreadable
// or malformed file gives an empty object instead of an error.
json read_json_file(const fs::path& p) {
    std::ifstream f(p);
    if (!f.good()) return json::object();
    json j = json::parse(f, nullptr, false);
    return j.is_object() ? j : json::object();
}

// Stores this builder's record under its own key in the shared notes file,
// keeping everything else in that file. Written to a temporary file and
// renamed over the old one so the file is never left half-written.
void write_record(const fs::path& note, const json& rec) {
    json root = read_json_file(note);
    root[RECORD_KEY] = rec;
    std::error_code ec;
    fs::create_directories(note.parent_path(), ec);
    const fs::path tmp = fs::path(note).concat(".tmp");
    { std::ofstream o(tmp, std::ios::binary | std::ios::trunc); o << root.dump(2) + "\n"; }
    fs::rename(tmp, note, ec);
}

// Collects lightweight metadata (relative path, size, mtime ticks) for ROM
// candidate files under roms_dir without opening or reading any file contents.
void collect_rom_entries(const fs::path& dir, const fs::path& root,
                         std::vector<std::tuple<std::string, uint64_t, int64_t>>& out) {
    std::error_code ec;
    for (auto it = fs::directory_iterator(dir, ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
        std::error_code e2;
        if (it->is_directory(e2)) {
            if (!e2) collect_rom_entries(it->path(), root, out);
            continue;
        }
        if (!it->is_regular_file(e2) || e2) continue;
        const std::u8string ext_u8 = it->path().extension().u8string();
        std::string ext(reinterpret_cast<const char*>(ext_u8.data()), ext_u8.size());
        for (char& ch : ext) ch = char(std::tolower(static_cast<unsigned char>(ch)));
        if (ext != ".z64" && ext != ".n64" && ext != ".v64" && ext != ".zip") continue;
        const uint64_t sz = it->file_size(e2);
        if (e2) continue;
        const auto mt = it->last_write_time(e2);
        if (e2) continue;
        const std::u8string rel_u8 = it->path().lexically_relative(root).generic_u8string();
        std::string rel(reinterpret_cast<const char*>(rel_u8.data()), rel_u8.size());
        out.emplace_back(std::move(rel), sz, static_cast<int64_t>(mt.time_since_epoch().count()));
    }
}

json build_roms_sig(const fs::path& roms_dir) {
    std::vector<std::tuple<std::string, uint64_t, int64_t>> entries;
    collect_rom_entries(roms_dir, roms_dir, entries);
    std::sort(entries.begin(), entries.end());
    json arr = json::array();
    for (const auto& [rel, sz, mt] : entries) {
        arr.push_back(json::array({ rel, sz, mt }));
    }
    return arr;
}

}  // namespace

// The entry point, run at start-up: builds the classic AKI arenas that are
// missing from content\aki_arenas. Does nothing when switched off by
// NM_AKI_ARENAS=0, during a lockstep run, when there is no roms folder, when
// none of the three ROMs is present, or when every expected arena of the
// current version is already on disk.
void arcade_aki_arenas_build() {
    const char* off = std::getenv("NM_AKI_ARENAS");
    if ((off && std::strcmp(off, "0") == 0) || ultramodern::lockstep::on()) return;
    const fs::path top = arcade::program_folder();
    const fs::path roms_dir = top / "roms";
    std::error_code ec;
    if (!fs::is_directory(roms_dir, ec)) return;

    const fs::path out_root = top / "content" / "aki_arenas";
    const fs::path note = top / "content" / "firstrun.json";
    const json rec = read_json_file(note).value(RECORD_KEY, json::object());

    const int prev_ver = rec.value("version", 0);
    const bool prev_vpw2 = rec.value("vpw2", false);
    const bool prev_wt   = rec.value("worldtour", false);
    const bool prev_v64  = rec.value("vpw64", false);

    auto exists_dir = [&](const char* f) {
        std::error_code dir_ec;
        return fs::is_regular_file(out_root / f / "arena.json", dir_ec);
    };

    // Metadata-only fast skip: avoid reading/hashing ROMs when the version,
    // roms/ candidate listing, and recorded arena folders are all unchanged.
    const json roms_sig = build_roms_sig(roms_dir);
    if (roms_sig.empty()) return;

    auto all_vpw2_present = [&]() {
        static const char* const dirs[] = { "vpw2_01_budokan", "vpw2_02_tokyo_dome", "vpw2_03_aki_hall", "vpw2_04_outdoor_stadium", "vpw2_05_dome_road" };
        for (const char* d : dirs) if (!exists_dir(d)) return false;
        return true;
    };
    auto all_wt_present = [&]() {
        static const char* const dirs[] = { "wt_01_wcw", "wt_02_nwo", "wt_03_doa", "wt_04_iu" };
        for (const char* d : dirs) if (!exists_dir(d)) return false;
        return true;
    };
    auto all_v64_present = [&]() {
        static const char* const dirs[] = { "vpw64_01_nsw", "vpw64_02_ewf", "vpw64_03_wou", "vpw64_04_daw", "vpw64_05_ilw", "vpw64_06_wcw", "vpw64_07_nwo", "vpw64_08_shirokuro" };
        for (const char* d : dirs) if (!exists_dir(d)) return false;
        return true;
    };

    const bool sig_matches = rec.contains("roms_sig") && rec["roms_sig"] == roms_sig;
    if (prev_ver == AKI_ARENAS_VERSION && sig_matches) {
        const bool ok_vpw2 = !prev_vpw2 || all_vpw2_present();
        const bool ok_wt   = !prev_wt   || all_wt_present();
        const bool ok_v64  = !prev_v64  || all_v64_present();
        if (ok_vpw2 && ok_wt && ok_v64) return;
    }

    ri::Roms roms(roms_dir);
    const bool has_vpw2 = roms.rom("vpw2") != nullptr;
    const bool has_wt   = roms.rom("worldtour") != nullptr;
    const bool has_v64  = roms.rom("vpw64") != nullptr;
    if (!has_vpw2 && !has_wt && !has_v64) {
        write_record(note, {
            { "version", AKI_ARENAS_VERSION },
            { "vpw2", false },
            { "worldtour", false },
            { "vpw64", false },
            { "made", rec.value("made", 0) },
            { "roms_sig", roms_sig }
        });
        return;
    }

    const bool need_vpw2 = has_vpw2 && (prev_ver != AKI_ARENAS_VERSION || !prev_vpw2 || !all_vpw2_present());
    const bool need_wt   = has_wt   && (prev_ver != AKI_ARENAS_VERSION || !prev_wt   || !all_wt_present());
    const bool need_v64  = has_v64  && (prev_ver != AKI_ARENAS_VERSION || !prev_v64  || !all_v64_present());
    if (!need_vpw2 && !need_wt && !need_v64) {
        write_record(note, {
            { "version", AKI_ARENAS_VERSION },
            { "vpw2", has_vpw2 },
            { "worldtour", has_wt },
            { "vpw64", has_v64 },
            { "made", rec.value("made", 0) },
            { "roms_sig", roms_sig }
        });
        return;
    }

    fs::create_directories(out_root, ec);
    startup_status::say(startup_status::Kind::Making, "Classic AKI arenas (VPW2 / World Tour / VPW64)");

    int total_made = 0;
    if (need_vpw2) total_made += build_vpw2_arenas(roms, out_root);
    if (need_wt) {
        static const Aki97Cfg WT_CFG = {
            "worldtour", 0xA69570u, 0x80090000u,
            0x800E62C4u, 0x800E6348u, 0x800E6358u, 0x800E6360u,
            0x3DFu, 0x3E1u, 0x3E0u,
            0x3F4u, 0x3F8u, 0x3F3u, 0x3F7u,
            0x3F5u, 0x3F9u, 0x3F6u, 0x3FAu,
            0x800E62ACu,
            0x800E6370u, 0x800E6374u, 0x800E6384u, 0x800E6394u
        };
        static const std::vector<Aki97ArenaDef> WT_DEFS = {
            { 0, "wt_01_wcw", "WCW ARENA (WT)",         1, false },
            { 1, "wt_02_nwo", "NWO ARENA (WT)",         1, false },
            { 2, "wt_03_doa", "DEAD OR ALIVE (WT)",     1, false },
            { 3, "wt_04_iu",  "INDEPENDENT UNION (WT)", 1, false },
        };
        total_made += build_aki97_game(roms, WT_CFG, WT_DEFS, out_root);
    }
    if (need_v64) {
        static const Aki97Cfg V64_CFG = {
            "vpw64", 0xF6D170u, 0x80088000u,
            0x800E86BCu, 0x800E8740u, 0x800E8764u, 0x800E876Cu,
            0x370u, 0x372u, 0x371u,
            0x385u, 0x389u, 0x384u, 0x388u,
            0x386u, 0x38Au, 0x387u, 0x38Bu,
            0x800E86A4u,
            0x800E8790u, 0x800E879Cu, 0x800E87C0u, 0x800E87E4u
        };
        static const std::vector<Aki97ArenaDef> V64_DEFS = {
            { 0, "vpw64_01_nsw",       "NSW (VPW64)",         0, false },
            { 1, "vpw64_02_ewf",       "EWF (VPW64)",         1, false },
            { 2, "vpw64_03_wou",       "WOU (VPW64)",         0, false },
            { 3, "vpw64_04_daw",       "DAW (VPW64)",         0, false },
            { 4, "vpw64_05_ilw",       "ILW (VPW64)",         1, false },
            { 5, "vpw64_06_wcw",       "WCW (VPW64)",         1, false },
            { 6, "vpw64_07_nwo",       "NWO (VPW64)",         1, false },
            { 8, "vpw64_08_shirokuro", "CLASSIC B&W (VPW64)", 1, true  },
        };
        total_made += build_aki97_game(roms, V64_CFG, V64_DEFS, out_root);
    }

    write_record(note, {
        { "version", AKI_ARENAS_VERSION },
        { "vpw2", has_vpw2 },
        { "worldtour", has_wt },
        { "vpw64", has_v64 },
        { "made", total_made },
        { "roms_sig", roms_sig }
    });
    log_aki("done: " + std::to_string(total_made) + " classic AKI arena(s) built");
    if (total_made) {
        startup_status::say(startup_status::Kind::Added, std::to_string(total_made) + " classic AKI arenas");
    }
}
