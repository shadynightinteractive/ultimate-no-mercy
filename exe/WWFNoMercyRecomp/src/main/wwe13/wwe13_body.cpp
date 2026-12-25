// [wwe13crowd 2026-11-30] See wwe13_body.h; each step is tools/wwe13/body.py's, in the same order with the same arithmetic.
#include "wwe13_body.h"

#include <cstring>
#include <stdexcept>

namespace wwe13_body {

namespace {

using Bytes = std::vector<uint8_t>;
struct Short : std::runtime_error { Short() : std::runtime_error("short") {} };
// Reads a big-endian 32-bit value; throws Short past the end.
uint32_t u32(const Bytes& d, size_t p) { if (p + 4 > d.size()) throw Short(); return uint32_t(d[p]) << 24 | uint32_t(d[p + 1]) << 16 | uint32_t(d[p + 2]) << 8 | d[p + 3]; }
// Reads a big-endian 16-bit value; throws Short past the end.
uint16_t u16(const Bytes& d, size_t p) { if (p + 2 > d.size()) throw Short(); return uint16_t(d[p] << 8 | d[p + 1]); }
// Reads a big-endian signed 16-bit value.
int16_t s16(const Bytes& d, size_t p) { return int16_t(u16(d, p)); }
// Reads one byte; throws Short past the end.
uint8_t u8(const Bytes& d, size_t p) { if (p >= d.size()) throw Short(); return d[p]; }
// Reads a big-endian 32-bit float.
double fl(const Bytes& d, size_t p) { const uint32_t u = u32(d, p); float f; std::memcpy(&f, &u, 4); return f; }
// Reads a name of up to 16 characters, ending at the first zero byte.
std::string name16(const Bytes& d, size_t p) {
    if (p + 16 > d.size()) throw Short();
    std::string s(reinterpret_cast<const char*>(d.data() + p), 16);
    return s.substr(0, s.find('\0'));
}

}  // namespace

// Reads a wrestler's body model (YOBJ): bones, texture and material names,
// and the skinned meshes with each vertex's bones and weights. why says what
// was wrong when it fails.
bool read(const Bytes& d, Body& out, std::string& why) {
    out = Body{};
    try {
        size_t y = std::string::npos;
        for (size_t i = 0; i + 4 <= d.size(); i++) if (!std::memcmp(d.data() + i, "YOBJ", 4)) { y = i; break; }
        if (y == std::string::npos) { why = "no YOBJ"; return false; }
        const size_t B = y + 8;
        const uint32_t h0 = u32(d, B), nmesh = h0 & 0xFFFF, mesh_at = u32(d, B + 4);
        const uint32_t nbone = u32(d, B + 8), bone_at = u32(d, B + 12), nmat = u32(d, B + 16), mat_at = u32(d, B + 20);
        const uint32_t ntex = u32(d, B + 24), tex_at = u32(d, B + 28);
        out.version = int(h0 >> 16);
        for (uint32_t i = 0; i < nbone; i++) {
            const size_t b = B + bone_at + 80 * size_t(i);
            Bone bn;
            bn.name = name16(d, b);
            for (int k = 0; k < 3; k++) { bn.t[size_t(k)] = fl(d, b + 16 + 4 * k); bn.r[size_t(k)] = fl(d, b + 32 + 4 * k); }
            bn.parent = int32_t(u32(d, b + 48));
            bn.length = fl(d, b + 52);
            for (int k = 0; k < 4; k++) bn.sphere[size_t(k)] = fl(d, b + 64 + 4 * k);
            out.bones.push_back(bn);
        }
        for (uint32_t i = 0; i < ntex; i++) out.textures.push_back(name16(d, B + tex_at + 16 * size_t(i)));
        for (uint32_t k = 0; k < nmat; k++) {
            const size_t m = B + mat_at + 20 * size_t(k);
            out.materials.push_back({ u8(d, m), u8(d, m + 1), u8(d, m + 2), u8(d, m + 3) });
        }
        for (uint32_t mi = 0; mi < nmesh; mi++) {
            const size_t h = B + mesh_at + 0x40 * size_t(mi);
            const uint32_t nv = u16(d, h), typ = u16(d, h + 4), nrec = u8(d, h + 6), ngrp = u8(d, h + 7), uvfrac = u8(d, h + 8);
            if (typ != 0x0203) { why = "mesh " + std::to_string(mi) + " isn't a skinned body"; return false; }
            const uint32_t v_at = u32(d, h + 12), rec_at = u32(d, h + 20), grp_at = u32(d, h + 24), uv_at = u32(d, h + 36), nuv = u32(d, h + 40);
            const uint32_t pfrac = u8(d, h + 44);
            Mesh m;
            for (uint32_t k = 0; k < nv; k++) {
                Vertex v;
                const size_t e = B + v_at + 12 * size_t(k);
                for (int c = 0; c < 3; c++) {
                    v.p[size_t(c)] = s16(d, e + 2 * c) / double(1u << pfrac);
                    v.n[size_t(c)] = s16(d, e + 6 + 2 * c) / 4096.0;
                }
                m.vertices.push_back(v);
            }
            uint32_t at = 0;
            for (uint32_t r = 0; r < nrec; r++) {
                const size_t e = B + rec_at + 0x14 * size_t(r);
                const int b3[3] = { u16(d, e), u16(d, e + 2), u16(d, e + 4) };
                const uint32_t nb = u16(d, e + 6), cnt = u32(d, e + 8), w_at = u32(d, e + 12), pad = u8(d, e + 19);
                if (nb < 1 || nb > 3 || uint64_t(at) + cnt + pad > nv) { why = "mesh " + std::to_string(mi) + " record " + std::to_string(r); return false; }
                for (uint32_t k = 0; k < cnt; k++) {
                    Vertex& v = m.vertices[at + k];
                    v.bones.assign(b3, b3 + nb);
                    if (nb == 1) v.w = { 1.0 };
                    else {
                        const double w1 = u16(d, B + w_at + 4 * size_t(k)) / 4096.0, w2 = u16(d, B + w_at + 4 * size_t(k) + 2) / 4096.0;
                        v.w = { 1.0 - w1 - (nb == 3 ? w2 : 0.0), w1 };
                        if (nb == 3) v.w.push_back(w2);
                    }
                }
                at += cnt + pad;
            }
            for (uint32_t k = 0; k < nuv; k++)
                m.uvs.push_back({ u16(d, B + uv_at + 4 * size_t(k)) / double(1u << uvfrac), u16(d, B + uv_at + 4 * size_t(k) + 2) / double(1u << uvfrac) });
            for (uint32_t g = 0; g < ngrp; g++) {
                const uint32_t a = u16(d, B + grp_at + 8 * size_t(g)), nstrips = u16(d, B + grp_at + 8 * size_t(g) + 2);
                size_t p = B + u32(d, B + grp_at + 8 * size_t(g) + 4);
                for (uint32_t s = 0; s < nstrips; s++) {
                    const uint32_t n = u32(d, p);
                    std::vector<std::array<int, 2>> v;
                    for (uint32_t k = 0; k < n; k++) v.push_back({ u16(d, p + 4 + 4 * size_t(k)), u16(d, p + 6 + 4 * size_t(k)) });
                    p += 4 + 4 * size_t(n);
                    for (uint32_t k = 0; k + 2 < n; k++) {
                        const std::array<std::array<int, 2>, 3> t = k % 2 == 0 ? std::array<std::array<int, 2>, 3>{ v[k], v[k + 1], v[k + 2] }
                                                                             : std::array<std::array<int, 2>, 3>{ v[k + 1], v[k], v[k + 2] };
                        if (t[0][0] == t[1][0] || t[1][0] == t[2][0] || t[0][0] == t[2][0]) continue;
                        for (const auto& x : t)
                            if (uint32_t(x[0]) >= at || uint32_t(x[1]) >= nuv || m.vertices[size_t(x[0])].bones.empty()) {
                                why = "mesh " + std::to_string(mi) + ": a strip past its vertices or uvs";
                                return false;
                            }
                        m.tris.push_back({ int(a >> 8), t });
                    }
                }
            }
            for (int k = 0; k < 4; k++) m.sphere[size_t(k)] = fl(d, h + 0x30 + 4 * k);
            out.meshes.push_back(std::move(m));
        }
    } catch (const Short&) {
        why = "a table runs past the part";
        return false;
    }
    return true;
}

// Places a mesh's vertices by the given bone matrices: each vertex is the
// weighted sum of its positions under its bones.
std::vector<std::array<double, 3>> skin(const Mesh& m, const std::vector<Matrix>& mats) {
    std::vector<std::array<double, 3>> out(m.vertices.size(), std::array<double, 3>{ 0, 0, 0 });
    for (size_t k = 0; k < m.vertices.size(); k++) {
        const Vertex& v = m.vertices[k];
        for (size_t i = 0; i < v.bones.size(); i++) {
            if (size_t(v.bones[i]) >= mats.size()) continue;
            const Matrix& M = mats[size_t(v.bones[i])];
            for (int c = 0; c < 3; c++)
                out[k][size_t(c)] += v.w[i] * (v.p[0] * M[size_t(c)] + v.p[1] * M[size_t(4 + c)] + v.p[2] * M[size_t(8 + c)] + M[size_t(12 + c)]);
        }
    }
    return out;
}

// The body as JSON, for the tools and tests.
nlohmann::json to_json(const Body& b) {
    using nlohmann::json;
    json bones = json::array(), meshes = json::array();
    for (const Bone& x : b.bones)
        bones.push_back({ { "name", x.name }, { "t", x.t }, { "r", x.r }, { "parent", x.parent }, { "length", x.length }, { "sphere", x.sphere } });
    for (const Mesh& m : b.meshes) {
        json verts = json::array(), tris = json::array();
        for (const Vertex& v : m.vertices) verts.push_back({ { "p", v.p }, { "n", v.n }, { "bones", v.bones }, { "w", v.w } });
        for (const Tri& t : m.tris) tris.push_back({ { "material", t.material }, { "v", t.v } });
        meshes.push_back({ { "vertices", verts }, { "uvs", m.uvs }, { "triangles", tris }, { "sphere", m.sphere } });
    }
    return { { "version", b.version }, { "bones", bones }, { "textures", b.textures }, { "materials", b.materials }, { "meshes", meshes } };
}

}  // namespace wwe13_body
