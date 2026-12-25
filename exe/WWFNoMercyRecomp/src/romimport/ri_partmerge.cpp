// ri_partmerge.cpp (worldtour, 2026-12-01): one model part made of two -- a part that rides another rigidly merged into it, mesh
// and picture. The C++ twin of tools\handlers\handlers\aki\partmerge.py (its notes say why and how); every step in integers, in
// the Python's order, so both give the same bytes.
#include "ri_akimodel.h"
#include <algorithm>
#include <array>

namespace ri {

static constexpr int PM_COLOURS = 16;
static constexpr int PM_BLOCK = 32;

// A byte value as a signed number.
static int pm_s8(int v) { return v > 127 ? v - 256 : v; }

// Reads a mesh's vertex and triangle counts, checking that the mesh is of the
// kind this code handles and is as long as its counts say.
static void pm_parts(const Bytes& m, int& nv, int& nt) {
    if (m.size() < 8 || (m[0] & 0x80)) fail("partmerge: not a mesh with texture coordinates and normals of its own");
    nv = m[1] & 0x7F; nt = m[2];
    if (m.size() < (size_t)(8 + 8 * nv + 3 * nt)) fail("partmerge: a mesh shorter than its counts");
}

// The range of a mesh's horizontal texture coordinates.
static void pm_s_range(const Bytes& m, int& lo, int& hi) {
    int nv, nt; pm_parts(m, nv, nt);
    int hu = m[7] & 0xF0;
    lo = 1 << 30; hi = -1;
    for (int i = 0; i < nv; i++) { int s = m[8 + 8 * i + 3] + hu; lo = std::min(lo, s); hi = std::max(hi, s); }
}

// Joins two meshes into one, with the second one's texture coordinates
// shifted by b_ds so each keeps its own half of a joined picture. The meshes
// must agree on their flags.
Bytes merge_mesh(const Bytes& a, const Bytes& b, int b_ds) {
    int nva, nta, nvb, ntb;
    pm_parts(a, nva, nta); pm_parts(b, nvb, ntb);
    if ((a[1] & 0x80) != (b[1] & 0x80)) fail("partmerge: the meshes' point-count flags differ");
    if (b[3]) fail("partmerge: the riding mesh has vertex groups of its own");
    if (nva + nvb > 127 || nta + ntb > 127) fail("partmerge: more than 127 points or triangles");
    int sa = (a[0] & 0x7F) + 1, sb = (b[0] & 0x7F) + 1;
    int offa[3], offb[3];
    for (int q = 0; q < 3; q++) { offa[q] = pm_s8(a[4 + q]) * 16; offb[q] = pm_s8(b[4 + q]) * 16; }
    int hua = a[7] & 0xF0, hva = (a[7] << 4) & 0xF0, hub = b[7] & 0xF0, hvb = (b[7] << 4) & 0xF0;
    Bytes out(a.begin(), a.begin() + 8);
    out[1] = (uint8_t)((a[1] & 0x80) | (nva + nvb));
    out[2] = (uint8_t)(nta + ntb);
    out.insert(out.end(), a.begin() + 8, a.begin() + 8 + 8 * nva);
    for (int i = 0; i < nvb; i++) {
        const uint8_t* p = &b[8 + 8 * i];
        uint8_t q[8];
        for (int k = 0; k < 3; k++) {
            int v = (pm_s8(p[k]) + offb[k]) * sb;
            if (v % sa) fail("partmerge: a point the merged mesh's scale can't hold");
            // (Python's v // sa: v is a multiple of sa here, so C++'s division is the same)
            int c = v / sa - offa[k];
            if (c < -128 || c > 127) fail("partmerge: a point outside the merged mesh's offsets");
            q[k] = (uint8_t)(c & 0xFF);
        }
        int s = p[3] + hub + b_ds - hua, t = p[4] + hvb - hva;
        if (s < 0 || s > 255 || t < 0 || t > 255) fail("partmerge: texture coordinates the merged mesh can't hold");
        q[3] = (uint8_t)s; q[4] = (uint8_t)t; q[5] = p[5]; q[6] = p[6]; q[7] = p[7];
        out.insert(out.end(), q, q + 8);
    }
    size_t o = 8 + 8 * (size_t)nva;
    out.insert(out.end(), a.begin() + o, a.begin() + o + 3 * nta);
    o = 8 + 8 * (size_t)nvb;
    for (int i = 0; i < 3 * ntb; i++) { uint8_t x = b[o + i]; out.push_back((uint8_t)((x & 0x80) | ((x & 0x7F) + nva))); }
    if (out.size() & 1) out.push_back(0);
    return out;
}

// ---- the picture ---------------------------------------------------------------------------------------------------------------
static void pm_rgb(uint32_t c, int v[3]) { v[0] = (c >> 11) & 31; v[1] = (c >> 6) & 31; v[2] = (c >> 1) & 31; }

// A texture's pixels as colours, looked up through its palette.
static std::vector<uint32_t> pm_texels(const Bytes& tex, const Bytes& pal) {
    int w = tex[0] + 1, h = tex[1] + 1;
    std::vector<uint32_t> out;
    for (int i = 0; i < w * h; i++) {
        uint8_t b = tex[8 + (i >> 1)];
        int k = (i & 1) ? (b & 15) : (b >> 4);
        out.push_back((size_t)(2 * k + 2) <= pal.size() ? be16(pal, 2 * k) : 0);
    }
    return out;
}

struct PmCluster { int alpha; int64_t w, s[3]; };

// partmerge.py reduce_colours: counts (colour -> texels, in colour order) -> palette, colour -> index
static void pm_reduce(const std::map<uint32_t, int64_t>& counts, std::vector<uint32_t>& pal, std::map<uint32_t, int>& index) {
    pal.clear(); index.clear();
    if ((int)counts.size() <= PM_COLOURS) {
        for (auto& [c, n] : counts) { index[c] = (int)pal.size(); pal.push_back(c); }
        return;
    }
    std::vector<PmCluster> cl;
    for (auto& [c, n] : counts) {
        int v[3]; pm_rgb(c, v);
        cl.push_back(PmCluster{ (int)(c & 1), n, { v[0] * n, v[1] * n, v[2] * n } });
    }
    while ((int)cl.size() > PM_COLOURS) {
        std::vector<std::array<int64_t, 3>> means;
        for (auto& x : cl) means.push_back({ (16 * x.s[0] + x.w) / (2 * x.w), (16 * x.s[1] + x.w) / (2 * x.w), (16 * x.s[2] + x.w) / (2 * x.w) });
        bool have = false; int64_t bn = 0, bd = 1; size_t bi = 0, bj = 0;
        for (size_t i = 0; i < cl.size(); i++)
            for (size_t j = i + 1; j < cl.size(); j++) {
                if (cl[i].alpha != cl[j].alpha) continue;
                int64_t d2 = 0;
                for (int k = 0; k < 3; k++) { int64_t d = means[i][k] - means[j][k]; d2 += d * d; }
                int64_t num = cl[i].w * cl[j].w * d2, den = cl[i].w + cl[j].w;
                if (!have || num * bd < bn * den) { have = true; bn = num; bd = den; bi = i; bj = j; }
            }
        if (!have) fail("partmerge: more colours of each alpha than the palette holds");
        cl[bi].w += cl[bj].w;
        for (int k = 0; k < 3; k++) cl[bi].s[k] += cl[bj].s[k];
        cl.erase(cl.begin() + (ptrdiff_t)bj);
    }
    for (auto& x : cl) {
        int64_t v[3];
        for (int k = 0; k < 3; k++) v[k] = std::min<int64_t>((2 * x.s[k] + x.w) / (2 * x.w), 31);
        pal.push_back((uint32_t)(v[0] << 11 | v[1] << 6 | v[2] << 1 | x.alpha));
    }
    for (auto& [c, n] : counts) {
        int a[3]; pm_rgb(c, a);
        int best = -1, bdist = 0;
        for (size_t k = 0; k < pal.size(); k++) {
            if ((pal[k] & 1) != (c & 1)) continue;
            int p[3]; pm_rgb(pal[k], p);
            int d = 0;
            for (int q = 0; q < 3; q++) d += (a[q] - p[q]) * (a[q] - p[q]);
            if (best < 0 || d < bdist) { best = (int)k; bdist = d; }
        }
        index[c] = best;
    }
}

// Joins two rigid parts into one: one mesh, and one picture holding both
// parts' textures side by side with a shared palette.
MergedPart merge_rigid_part(const Bytes& a_mesh, const Bytes& a_tex, const Bytes& a_pal,
                            const Bytes& b_mesh, const Bytes& b_tex, const Bytes& b_pal) {
    int a0, a1, b0, b1;
    pm_s_range(a_mesh, a0, a1); pm_s_range(b_mesh, b0, b1);
    int blk = a0 / PM_BLOCK;
    if (blk % 2 || a1 >= (blk + 1) * PM_BLOCK || b1 >= (b0 / PM_BLOCK + 1) * PM_BLOCK)
        fail("partmerge: texture coordinates outside one 32-texel block");
    int ds = (blk + 1) * PM_BLOCK - (b0 / PM_BLOCK) * PM_BLOCK;
    // joint_picture
    for (const Bytes* t : { &a_tex, &b_tex })
        if (t->size() < 8 || (*t)[2] != 0 || (*t)[0] + 1 != PM_BLOCK || (*t)[6] != 5) fail("partmerge: not a 32-wide CI4 picture");
    if (a_tex[1] != b_tex[1] || a_tex[7] != b_tex[7]) fail("partmerge: pictures of different heights");
    int h = a_tex[1] + 1;
    std::vector<uint32_t> ta = pm_texels(a_tex, a_pal), tb = pm_texels(b_tex, b_pal);
    std::map<uint32_t, int64_t> counts;
    for (uint32_t c : ta) counts[c]++;
    for (uint32_t c : tb) counts[c]++;
    std::vector<uint32_t> pal; std::map<uint32_t, int> index;
    pm_reduce(counts, pal, index);
    pal.resize(PM_COLOURS, 0);
    int w = 2 * PM_BLOCK;
    MergedPart M;
    M.tex.assign(a_tex.begin(), a_tex.begin() + 8);
    M.tex[0] = (uint8_t)(w - 1); M.tex[3] = PM_COLOURS; M.tex[6] = 6;
    M.tex.resize(8 + (size_t)(w * h / 2), 0);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            uint32_t c = x < PM_BLOCK ? ta[y * PM_BLOCK + x] : tb[y * PM_BLOCK + x - PM_BLOCK];
            int i = y * w + x, k = index.at(c);
            M.tex[8 + (i >> 1)] |= (uint8_t)((i & 1) ? k : k << 4);
        }
    M.pal.resize(2 * PM_COLOURS);
    for (int k = 0; k < PM_COLOURS; k++) put_be16(&M.pal[2 * k], pal[k]);
    M.mesh = merge_mesh(a_mesh, b_mesh, ds);
    return M;
}

}  // namespace ri
