// See aki_crowd_gen.h.
#include "aki_crowd_gen.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>

namespace aki_crowd {
namespace {

// ---- bytes, hashes, draws ---------------------------------------------------------------------------------------------------
uint32_t be16(const Bytes& b, size_t o) { return o + 2 <= b.size() ? uint32_t(b[o]) << 8 | b[o + 1] : 0u; }
uint32_t be32(const Bytes& b, size_t o) { return o + 4 <= b.size() ? be16(b, o) << 16 | be16(b, o + 2) : 0u; }
int s8(int v) { return v > 127 ? v - 256 : v; }
uint64_t fnv(const void* p, size_t n, uint64_t h = 0xCBF29CE484222325ull) {
    const uint8_t* b = static_cast<const uint8_t*>(p);
    for (size_t i = 0; i < n; i++) { h ^= b[i]; h *= 0x100000001B3ull; }
    return h;
}
template <class T> uint64_t fnv_of(const T& v, uint64_t h) { return fnv(&v, sizeof v, h); }

// The crowd's own random draws (SplitMix64): the same on every machine, so a seed and a ROM give one crowd.
struct Rng {
    uint64_t s;
    explicit Rng(uint64_t seed) : s(seed) {}
    uint64_t next() { uint64_t z = (s += 0x9E3779B97F4A7C15ull); z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull; z = (z ^ (z >> 27)) * 0x94D049BB133111EBull; return z ^ (z >> 31); }
    uint32_t below(uint32_t n) { return n ? uint32_t((next() >> 32) % n) : 0u; }
    float unit() { return float(next() >> 40) / float(1u << 24); }
};

// ---- the model descriptor (ri_akimodel.h / .cpp: part_offset, model_parts) --------------------------------------------------
int part_offset(int k) { return k <= 20 ? 8 * k : 0xA8 + 8 * (k - 21); }
constexpr uint32_t WM_MARK = 0x574D324Bu;                 // a descriptor joined WrestleMania 2000's way (never the game's own builder's)
constexpr uint32_t WOMEN_HAND_PICTURE = 0x2A96u;          // (ri_akimodel.cpp woman_kit: No Mercy's women's hand picture)

// The appearance entry's byte -> the looks struct's byte (tools/nomercy_game.py APP_TO_LOOKS; ri_goldust.cpp SRC2UN)
const uint8_t APP_TO_LOOKS[APP_SIZE][2] = {
    { 0x00, 0x00 }, { 0x01, 0x01 }, { 0x02, 0x03 }, { 0x03, 0x04 }, { 0x04, 0x05 }, { 0x05, 0x06 }, { 0x06, 0x07 }, { 0x07, 0x08 },
    { 0x08, 0x09 }, { 0x09, 0x0A }, { 0x0A, 0x0B }, { 0x1C, 0x0C }, { 0x1D, 0x0F }, { 0x1E, 0x12 }, { 0x1F, 0x13 }, { 0x20, 0x15 },
    { 0x21, 0x18 }, { 0x22, 0x1B }, { 0x0C, 0x1E }, { 0x0D, 0x1F }, { 0x11, 0x21 }, { 0x12, 0x22 }, { 0x13, 0x24 }, { 0x14, 0x25 },
    { 0x0F, 0x27 }, { 0x10, 0x28 }, { 0x15, 0x2A }, { 0x16, 0x2B }, { 0x17, 0x2D }, { 0x18, 0x2E }, { 0x19, 0x30 }, { 0x1A, 0x31 },
    { 0x1B, 0x32 }, { 0x0E, 0x33 }, { 0x23, 0x36 }, { 0x24, 0x37 }, { 0x0B, 0x39 }, { 0x25, 0x3C } };

// ---- the atlas ---------------------------------------------------------------------------------------------------------------
constexpr int PAD = 1;                                    // a picture's gutter, its own edge texels again
constexpr int MAX_LAPS = 4;                               // how many times over a repeated picture is laid out, at most

struct Baked {
    int w = 0, h = 0, base_w = 0, base_h = 0;             // now, and as laid out before any halving
    int x = 0, y = 0, shrunk = 0;
    bool keep = false;                                    // the head's or the face's: halved last
    std::vector<uint8_t> px;
};
int wrapped(int x, int n, int mode) {
    if (mode == 2) return std::min(n - 1, std::max(0, x));
    if (mode == 1) { const int m = ((x % (2 * n)) + 2 * n) % (2 * n); return m < n ? m : 2 * n - 1 - m; }
    return ((x % n) + n) % n;
}
void halve(Baked& b) {
    const int w = std::max(1, b.w / 2), h = std::max(1, b.h / 2);
    std::vector<uint8_t> o(size_t(w) * h * 4);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            for (int c = 0; c < 4; c++) {
                int s = 0;
                for (int dy = 0; dy < 2; dy++) for (int dx = 0; dx < 2; dx++)
                    s += b.px[(size_t(std::min(b.h - 1, 2 * y + dy)) * b.w + std::min(b.w - 1, 2 * x + dx)) * 4 + c];
                o[(size_t(y) * w + x) * 4 + c] = uint8_t((s + 2) / 4);
            }
    b.px = std::move(o); b.w = w; b.h = h; b.shrunk++;
}
// Shelves, the tallest pictures first. False if they don't all fit.
bool shelve(std::vector<Baked>& t) {
    std::vector<size_t> order(t.size());
    for (size_t i = 0; i < t.size(); i++) order[i] = i;
    std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return t[a].h != t[b].h ? t[a].h > t[b].h : t[a].w != t[b].w ? t[a].w > t[b].w : a < b; });
    int x = 0, y = 0, row = 0;
    for (size_t i : order) {
        const int cw = t[i].w + 2 * PAD, ch = t[i].h + 2 * PAD;
        if (cw > ATLAS || ch > ATLAS) return false;
        if (x + cw > ATLAS) { x = 0; y += row; row = 0; }
        if (y + ch > ATLAS) return false;
        t[i].x = x + PAD; t[i].y = y + PAD;
        x += cw; row = std::max(row, ch);
    }
    return true;
}

// ---- the pool file ------------------------------------------------------------------------------------------------------------
struct Wr {
    Bytes b;
    void u32(uint32_t v) { for (int i = 0; i < 4; i++) b.push_back(uint8_t(v >> (8 * i))); }
    void u64(uint64_t v) { u32(uint32_t(v)); u32(uint32_t(v >> 32)); }
    void f(float v) { uint32_t u; std::memcpy(&u, &v, 4); u32(u); }
    void v3(const Vec3& v) { for (float x : v) f(x); }
    void raw(const void* p, size_t n) { const uint8_t* q = static_cast<const uint8_t*>(p); b.insert(b.end(), q, q + n); }
};
struct Rd {
    const Bytes& d; size_t p = 0; bool ok = true;
    explicit Rd(const Bytes& b) : d(b) {}
    bool take(void* q, size_t n) { if (!ok || n > d.size() - p) { ok = false; return false; } std::memcpy(q, d.data() + p, n); p += n; return true; }
    uint32_t u32() { uint8_t x[4] = {}; take(x, 4); return uint32_t(x[0]) | uint32_t(x[1]) << 8 | uint32_t(x[2]) << 16 | uint32_t(x[3]) << 24; }
    uint64_t u64() { const uint64_t lo = u32(); return lo | uint64_t(u32()) << 32; }
    float f() { const uint32_t u = u32(); float v; std::memcpy(&v, &u, 4); return v; }
    Vec3 v3() { Vec3 v; for (float& x : v) x = f(); return v; }
    uint32_t count(size_t each) { const uint32_t n = u32(); if (!ok || uint64_t(n) * each > d.size() - p) { ok = false; return 0; } return n; }
};

// ---- the audit's tallies -----------------------------------------------------------------------------------------------------
// A tally's keys, the most counted first (ties: the smaller first).
template <class K> std::vector<K> ranked(const std::map<K, int>& m) {
    std::vector<std::pair<K, int>> v(m.begin(), m.end());
    std::stable_sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
    std::vector<K> o;
    for (const auto& x : v) o.push_back(x.first);
    return o;
}
bool has(const std::vector<uint8_t>& v, uint8_t x) { return std::find(v.begin(), v.end(), x) != v.end(); }
std::string list(const std::vector<uint8_t>& v) { std::string s; for (uint8_t x : v) s += (s.empty() ? "" : " ") + std::to_string(int(x)); return s.empty() ? "none" : s; }

// A built model's sex: 0 a man's, 1 a woman's, -1 it wouldn't build.
int sex_of(const Source& src, const Looks& k) {
    Bytes d; std::string why;
    if (!src.build_model(k, d, why) || d.size() < DESC_SIZE) return -1;
    return is_female(d) ? 1 : 0;
}
// How wide a built person's hips are for its height (the slimmest women's body type is the one with the least).
bool slimness(const Source& src, const Looks& k, float& out) {
    Bytes d; std::string why;
    std::vector<RawPart> raw;
    if (!src.build_model(k, d, why) || !extract_parts(src, d, raw, why)) return false;
    float lo = 1e30f, hi = -1e30f, x0 = 1e30f, x1 = -1e30f;
    for (const RawPart& p : raw)
        for (const Vec3& v : p.pos) {
            lo = std::min(lo, v[1]); hi = std::max(hi, v[1]);
            if (p.k == PART_PELVIS) { x0 = std::min(x0, v[0]); x1 = std::max(x1, v[0]); }
        }
    if (!(hi > lo) || !(x1 > x0)) return false;
    out = (x1 - x0) / (hi - lo);
    return true;
}
const Wear& worn(const std::vector<Wear>& w, Rng& r) {
    uint32_t total = 0;
    for (const Wear& x : w) total += std::max<uint32_t>(1u, x.weight);
    uint32_t at = r.below(total);
    for (const Wear& x : w) { const uint32_t k = std::max<uint32_t>(1u, x.weight); if (at < k) return x; at -= k; }
    return w.front();
}

}  // namespace

Bytes Looks::unpacked() const {
    Bytes un(LOOKS_SIZE, 0);
    for (const auto& m : APP_TO_LOOKS) un[m[1]] = app[m[0]];
    return un;
}

bool is_female(const Bytes& desc) {
    return be16(desc, size_t(part_offset(PART_R_PALM)) + 2) == WOMEN_HAND_PICTURE || be16(desc, size_t(part_offset(PART_L_PALM)) + 2) == WOMEN_HAND_PICTURE;
}

// ---- a model's parts, as the ROM has them --------------------------------------------------------------------------------------
// The descriptor and the files as ri_akimodel.cpp model_parts reads them: which parts are drawn, which take the skin's
// palette row; a mesh's header (scale, counts, offsets, the picture places' high bits), its 8-byte points (three signed
// bytes, then the picture place and a normal, or -- the high bit of the first byte -- two 16-bit picture places), its
// triangles; a picture's header (width - 1, height - 1, 4 or 8 bits, how it wraps each way) and its RGBA5551 palette.
bool extract_parts(const Source& src, const Bytes& desc, std::vector<RawPart>& out, std::string& why,
                   bool recolor_upper, bool recolor_lower, bool recolor_hair_mesh) {
    out.clear();
    if (desc.size() < DESC_SIZE) { why = "a model descriptor shorter than 0x270 bytes"; return false; }
    const bool wm = be32(desc, 0x268) == WM_MARK;
    std::vector<int> ks;
    if (wm) { for (int k = 1; k <= 20; k++) ks.push_back(k); ks.insert(ks.end(), { 25, 26, 27 }); }
    else { for (int k = 1; k < 20; k++) if (k != 4) ks.push_back(k); for (int k = 20; k <= 27; k++) ks.push_back(k); }
    std::set<int> rows;                                   // the parts that take the skin's palette row
    int g = desc[0x255];
    if (!(g >= 128 || g == 0)) {
        if (wm) { for (int k = 1; k < 20; k++) if (k != 4 && k != 5) rows.insert(k); }
        else { for (int k = 1; k < 25; k++) rows.insert(k); if (desc[0x254] & 2) rows.erase(20); }
    } else g = 0;
    const Bytes* shared_pal = wm ? nullptr : src.file(0x10F5u);
    auto recolor_palette = [&](Bytes& pal, int8_t col0, int8_t col1, size_t pal_off, bool is_ci8) {
        if (!shared_pal || shared_pal->size() < 1024u || pal_off >= pal.size()) return;
        // If a garment provides a primary colour (col0 > 0) without a secondary colour (col1 == 0),
        // recolour key-blue (0x003F) with col0 as well so raw neon key-blue trim/under-shorts never leak.
        const int8_t eff_col1 = (col1 > 0) ? col1 : (col0 > 0 ? col0 : int8_t(0));
        const int8_t cols[2] = { col0, eff_col1 };
        static const uint16_t kMasks[2] = { 0x07C1u, 0x003Fu };
        static const uint8_t  kShifts[2] = { 6u, 1u };
        const size_t avail = (pal.size() - pal_off) / 2u;
        const size_t n_entries = is_ci8 ? avail : std::min<size_t>(16u, avail);
        for (int ci = 0; ci < 2; ++ci) {
            if (cols[ci] <= 0) continue;
            const uint16_t mask = kMasks[ci];
            const uint8_t shift = kShifts[ci];
            for (size_t idx = 0; idx < n_entries; ++idx) {
                const size_t pos = pal_off + idx * 2u;
                const uint16_t orig = static_cast<uint16_t>(be16(pal, pos));
                if (((orig & static_cast<uint16_t>(~mask)) == 0u) && orig >= 2u) {
                    uint16_t rep = 1u;
                    if (cols[ci] < 0x20) {
                        const uint32_t shade = 0xFu - (static_cast<uint32_t>((mask & orig) >> shift) >> 1);
                        const size_t sp_off = static_cast<size_t>(cols[ci] * 16 + static_cast<int>(shade)) * 2u;
                        if (sp_off + 2u <= shared_pal->size()) {
                            rep = static_cast<uint16_t>(be16(*shared_pal, sp_off)) | 1u;
                        }
                    }
                    pal[pos] = static_cast<uint8_t>(rep >> 8);
                    pal[pos + 1] = static_cast<uint8_t>(rep & 0xFFu);
                }
            }
        }
    };
    for (int k : ks) {
        const size_t o = size_t(part_offset(k));
        uint32_t mf = be16(desc, o), tf = be16(desc, o + 2), pf = be16(desc, o + 4);
        int8_t base_col0 = 0, base_col1 = 0;
        if (!wm && k >= 25 && k <= 27) {
            const size_t d_off = 0xCAu + size_t(k - 25) * 8u;
            if (d_off + 6u <= desc.size() && be16(desc, d_off) != 0u) {
                base_col0 = static_cast<int8_t>(desc[d_off + 4u]);
                base_col1 = static_cast<int8_t>(desc[d_off + 5u]);
            }
        } else if (!wm && k == 21) {
            // Matching native_skel.cpp:670-686: part 21 (3D hair/hat piece) gets its palette+texture
            // from descriptor +0x190 (or +0x240) as (pf = h, tf = h + 1) when +0xAA/+0xAC are 0.
            uint32_t h = be16(desc, 0x190u);
            if (h != 0u) {
                base_col0 = static_cast<int8_t>(desc[0x192u]);
                base_col1 = static_cast<int8_t>(desc[0x193u]);
            } else {
                h = be16(desc, 0x240u);
                if (h != 0u) {
                    base_col0 = static_cast<int8_t>(desc[0x242u]);
                    base_col1 = static_cast<int8_t>(desc[0x243u]);
                }
            }
            if (h != 0u && (!tf || !pf)) {
                pf = h;
                tf = h + 1u;
            }
        }
        if (!mf || !tf || !pf) continue;
        const Bytes* Mp = src.file(mf);
        const Bytes* Tp = src.file(tf);
        const Bytes* Pp = src.file(pf);
        if (!Mp || Mp->size() < 8 || !Tp || Tp->empty() || !Pp || Pp->empty()) continue;
        const Bytes& M = *Mp;
        const Bytes& T = *Tp;
        const std::string part = "part " + std::to_string(k);
        const bool alt = M[0] & 0x80;
        const int sc = (M[0] & 0x7F) + 1, nv = M[1] & 0x7F, nt = M[2];
        if (M.size() < size_t(8 + 8 * nv + 3 * nt)) { why = part + ": a mesh shorter than its counts"; return false; }
        const int off[3] = { s8(M[4]) * 16, s8(M[5]) * 16, s8(M[6]) * 16 };
        const int hu = M[7] & 0xF0, hv = (M[7] << 4) & 0xF0;
        if (T.size() < 8) { why = part + ": a picture without its header"; return false; }
        RawPart p;
        p.k = k;
        p.tw = T[0] + 1; p.th = T[1] + 1;
        const bool ci8 = T[2] == 1;
        const size_t texels = size_t(p.tw) * p.th;
        if (T.size() < 8 + (ci8 ? texels : (texels + 1) / 2)) { why = part + ": a picture shorter than its size"; return false; }
        auto wrap_mode = [](int f) { return (f & 2) ? 2 : (f & 1) ? 1 : 0; };
        p.wrap_s = wrap_mode(T[4]); p.wrap_t = wrap_mode(T[5]);
        Bytes pal = *Pp;
        if (rows.count(k) && g > 0 && pal.size() >= size_t(0x20 * (g + 1))) std::memcpy(pal.data(), Pp->data() + 0x20 * g, 0x20);
        if (base_col0 > 0 || base_col1 > 0) recolor_palette(pal, base_col0, base_col1, 0u, ci8);
        const size_t colours = pal.size() / 2;
        p.rgba.resize(texels * 4);
        const uint8_t base_a = (!wm && k == 21 && recolor_hair_mesh) ? 128u : 255u;
        for (size_t i = 0; i < texels; i++) {
            const size_t ix = ci8 ? T[8 + i] : (i & 1) == 0 ? size_t(T[8 + (i >> 1)] >> 4) : size_t(T[8 + (i >> 1)] & 15);
            const uint32_t c = ix < colours ? be16(pal, 2 * ix) : 0u;
            const uint32_t r = (c >> 11) & 31, gr = (c >> 6) & 31, b = (c >> 1) & 31;
            p.rgba[4 * i] = uint8_t(r << 3 | r >> 2); p.rgba[4 * i + 1] = uint8_t(gr << 3 | gr >> 2); p.rgba[4 * i + 2] = uint8_t(b << 3 | b >> 2);
            p.rgba[4 * i + 3] = base_a;
        }
        // Composite WWF No Mercy's native clothing, jeans, footwear, hair, and facial-hair overlay layers
        // from descriptor +0xE0..+0x250 with exact 0x10F5 key-colour recolouring (matching native_skel.cpp).
        if (!wm) {
            auto stamp_overlay = [&](uint32_t otf, uint32_t opf, int row_hint, int8_t col0, int8_t col1, uint8_t mask_alpha) {
                if (!otf || !opf) return;
                const Bytes* OT = src.file(otf);
                const Bytes* OP = src.file(opf);
                if (!OT || !OP || OT->size() < 8 || OP->size() < 2) return;
                const int ow = (*OT)[0] + 1, oh = (*OT)[1] + 1;
                if (ow != p.tw) return;
                const bool oci8 = (*OT)[2] == 1;
                const size_t n_src = size_t(ow) * size_t(oh);
                if (OT->size() < 8 + (oci8 ? n_src : (n_src + 1) / 2)) return;
                const size_t n = size_t(ow) * size_t(std::min(oh, p.th));
                const size_t pal_off = (!oci8 && row_hint > 0 && OP->size() >= size_t(0x20 * (row_hint + 1))) ? size_t(0x20 * row_hint) : 0u;
                Bytes opal = *OP;
                if (col0 > 0 || col1 > 0) recolor_palette(opal, col0, col1, pal_off, oci8);
                const size_t ocnt = (opal.size() - pal_off) / 2;
                // Match No Mercy's real htm_stamp_picture_on_part rule: transparency is tested against the
                // ORIGINAL pre-recolour palette (*OP) == 0x0000 BEFORE 0x10F5 colour substitution, so dark
                // shadow/crease folds whose 0x10F5 shade is 0x0000 still stamp as opaque black instead of
                // punching "ripped" skin-coloured holes through shirts.
                for (size_t i = 0; i < n; i++) {
                    const size_t ix = oci8 ? (*OT)[8 + i] : ((i & 1) == 0 ? size_t((*OT)[8 + (i >> 1)] >> 4) : size_t((*OT)[8 + (i >> 1)] & 15));
                    if (ix >= ocnt) continue;
                    if (be16(*OP, pal_off + 2 * ix) == 0u) continue;
                    const uint32_t c = be16(opal, pal_off + 2 * ix);
                    const uint32_t r = (c >> 11) & 31, gr = (c >> 6) & 31, b = (c >> 1) & 31;
                    p.rgba[4 * i] = uint8_t(r << 3 | r >> 2);
                    p.rgba[4 * i + 1] = uint8_t(gr << 3 | gr >> 2);
                    p.rgba[4 * i + 2] = uint8_t(b << 3 | b >> 2);
                    p.rgba[4 * i + 3] = mask_alpha;
                }
            };
            auto apply_group_a = [&](size_t base_off, const int* map, int count, uint8_t mask_alpha) {
                for (int idx = 0; idx < count; idx++) {
                    if (map[idx] != k) continue;
                    const size_t eo = base_off + size_t(idx) * 4u;
                    if (eo + 4u > desc.size()) break;
                    const uint32_t opf = be16(desc, eo);
                    const int8_t c0 = static_cast<int8_t>(desc[eo + 2u]);
                    const int8_t c1 = static_cast<int8_t>(desc[eo + 3u]);
                    if (opf) stamp_overlay(opf + 1u, opf, 0, c0, c1, mask_alpha);
                }
            };
            // Exact ROM part-map tables (native_skel.cpp: 0x8004FD50, 0x8004FD70, 0x8004FDD0)
            static const int kRingMap[] = { 1, 22, 2, 23, 3, 24, 12, 11, 7, 6, 8, 19, 16, 14, 13, 15, 5 };
            static const int kTorsoMap[] = { 1, 22, 2, 23, 3, 24, 12, 11, 19, 16, 5 };
            static const int kFootMap[] = { 6, 8, 13, 15 };
            static const int kBodyMeshMap[] = { 1, 22, 2, 23, 3, 24, 12, 11, 7, 6, 19, 16, 14, 13, 5, 20, 21 };
            const uint8_t upper_a = recolor_upper ? 128u : 255u;
            const uint8_t lower_a = recolor_lower ? 128u : 255u;
            apply_group_a(0x0E0, kRingMap, int(sizeof(kRingMap) / sizeof(kRingMap[0])), lower_a);
            apply_group_a(0x124, kTorsoMap, int(sizeof(kTorsoMap) / sizeof(kTorsoMap[0])), upper_a);
            apply_group_a(0x1CC, kFootMap, int(sizeof(kFootMap) / sizeof(kFootMap[0])), 255u);
            apply_group_a(0x150, kBodyMeshMap, int(sizeof(kBodyMeshMap) / sizeof(kBodyMeshMap[0])), 255u);
            // Face layers on part 20 (matching native_skel.cpp:727-763): facial hair (+0x248/+0x24A),
            // eyewear/mask (+0x230), forehead hairline (+0x24C/+0x24E) or bandana/hat brow (+0x228), and +0x18C.
            if (k == 20) {
                const uint32_t ftex = be16(desc, 0x248), fpal = be16(desc, 0x24A);
                if (ftex && fpal) stamp_overlay(ftex, fpal, 0, 0, 0, 255u);
                const uint32_t mpal = be16(desc, 0x230);
                if (mpal) stamp_overlay(mpal + 1u, mpal, 0, 0, 0, 255u);
                const uint32_t htex = be16(desc, 0x24C), hpal = be16(desc, 0x24E);
                if (htex && hpal) {
                    stamp_overlay(htex, hpal, 0, 0, 0, 128u);
                } else {
                    const uint32_t h228 = be16(desc, 0x228);
                    // Use dark-brown recolorable fallback (0x1EB6, mask_alpha=128) so front hair/brow
                    // recolors identically to back hair (eliminates white/split front-vs-back hair!).
                    if (h228) stamp_overlay(h228, hpal ? hpal : 0x1EB6u, 0, 0, 0, 128u);
                }
                const uint32_t h18c = be16(desc, 0x18C);
                if (h18c) stamp_overlay(h18c + 1u, h18c, 0, 0, 0, 255u);
            }
            // Head hair overlay (+0x218 on part 5, plus long-hair shoulder/back overlays +0x21C on part 3 and +0x220 on part 24)
            if (k == 5 || k == 3 || k == 24) {
                const uint32_t htex_k = (k == 5) ? be16(desc, 0x218)
                                      : (k == 3) ? be16(desc, 0x21C)
                                                 : be16(desc, 0x220);
                uint32_t hpal = be16(desc, 0x24E);
                if (!hpal) hpal = 0x1EB6u;
                if (htex_k && hpal) stamp_overlay(htex_k, hpal, 0, 0, 0, 128u);
            }
            // Bleed opaque hair RGB into any transparent edge texels (e.g. 0x153D female long hair top row)
            // so anisotropic filtering never pulls white/grey transparent texels across the crown.
            if (k == 5 || k == 21 || k == 20) {
                const int pw = p.tw, ph = p.th;
                if (pw > 0 && ph > 0 && p.rgba.size() >= size_t(pw * ph * 4)) {
                    std::vector<uint8_t> tmp = p.rgba;
                    for (int pass = 0; pass < 2; ++pass) {
                        bool any = false;
                        for (int y = 0; y < ph; ++y) {
                            for (int x = 0; x < pw; ++x) {
                                const size_t o = size_t(y * pw + x) * 4u;
                                if (p.rgba[o + 3u] > 0u) continue;
                                int sr = 0, sg = 0, sb = 0, cnt = 0;
                                for (int dy = -1; dy <= 1; ++dy) {
                                    const int ny = y + dy;
                                    if (ny < 0 || ny >= ph) continue;
                                    for (int dx = -1; dx <= 1; ++dx) {
                                        const int nx = x + dx;
                                        if (nx < 0 || nx >= pw) continue;
                                        const size_t no = size_t(ny * pw + nx) * 4u;
                                        if (p.rgba[no + 3u] > 0u) {
                                            sr += p.rgba[no]; sg += p.rgba[no + 1u]; sb += p.rgba[no + 2u];
                                            cnt++;
                                        }
                                    }
                                }
                                if (cnt > 0) {
                                    tmp[o] = uint8_t(sr / cnt);
                                    tmp[o + 1u] = uint8_t(sg / cnt);
                                    tmp[o + 2u] = uint8_t(sb / cnt);
                                    any = true;
                                }
                            }
                        }
                        if (!any) break;
                        p.rgba.swap(tmp);
                    }
                }
            }
        }
        p.tex_id = fnv(p.rgba.data(), p.rgba.size());
        // the triangles, and the points they use
        std::vector<int> place(size_t(nv), -1);
        const size_t tri_at = size_t(8 + 8 * nv);
        for (int t = 0; t < nt; t++) {
            const int a = M[tri_at + 3 * size_t(t)] & 0x7F, b = M[tri_at + 3 * size_t(t) + 1] & 0x7F, c = M[tri_at + 3 * size_t(t) + 2] & 0x7F;
            if (a >= nv || b >= nv || c >= nv || a == b || b == c || a == c) continue;
            std::array<uint16_t, 3> tri{};
            const int q[3] = { a, b, c };
            for (size_t n = 0; n < 3; n++) {
                int& at = place[size_t(q[n])];
                if (at < 0) {
                    at = int(p.pos.size());
                    const size_t e = size_t(8 + 8 * q[n]);
                    p.pos.push_back({ float((s8(M[e]) + off[0]) * sc), float((s8(M[e + 1]) + off[1]) * sc), float((s8(M[e + 2]) + off[2]) * sc) });
                    if (alt) p.st.push_back({ float(M[e + 4] << 8 | M[e + 5]), float(M[e + 6] << 8 | M[e + 7]) });
                    else p.st.push_back({ float(M[e + 3] + hu), float(M[e + 4] + hv) });
                }
                tri[n] = uint16_t(at);
            }
            p.tris.push_back(tri);
        }
        if (!p.tris.empty()) out.push_back(std::move(p));
    }
    if (out.empty()) { why = "the model has no parts"; return false; }
    return true;
}

// ---- one picture a fan ------------------------------------------------------------------------------------------------------
bool pack_atlas(const std::vector<RawPart>& raw, std::vector<SrcPart>& parts, std::vector<uint8_t>& atlas, std::vector<Tile>& tiles, std::string& why) {
    parts.clear(); tiles.clear();
    struct Use { size_t tile = 0; float s0 = 0, t0 = 0, s1 = 0, t1 = 0; };
    std::vector<Baked> baked;
    std::vector<Use> use(raw.size());
    std::map<uint64_t, size_t> seen;
    for (size_t i = 0; i < raw.size(); i++) {
        const RawPart& p = raw[i];
        if (p.tw <= 0 || p.th <= 0 || p.rgba.size() != size_t(p.tw) * p.th * 4 || p.st.size() != p.pos.size()) { why = "part " + std::to_string(p.k) + " has no whole picture"; return false; }
        // how far over the picture the part's points reach, in whole pictures: laid out so far (a held picture: once)
        float lo[2] = { 1e30f, 1e30f }, hi[2] = { -1e30f, -1e30f };
        for (const auto& st : p.st) for (size_t a = 0; a < 2; a++) { lo[a] = std::min(lo[a], st[a]); hi[a] = std::max(hi[a], st[a]); }
        const int dim[2] = { p.tw, p.th }, mode[2] = { p.wrap_s, p.wrap_t };
        int k0[2], k1[2];
        for (size_t a = 0; a < 2; a++) {
            if (mode[a] == 2) { k0[a] = 0; k1[a] = 1; continue; }
            k0[a] = int(std::floor(lo[a] / float(dim[a]) + 1e-4f));
            k1[a] = std::max(k0[a] + 1, int(std::ceil(hi[a] / float(dim[a]) - 1e-4f)));
            k1[a] = std::min(k1[a], k0[a] + MAX_LAPS);
        }
        uint64_t key = fnv_of(p.tex_id, 0xCBF29CE484222325ull);
        for (int v : { p.wrap_s, p.wrap_t, k0[0], k1[0], k0[1], k1[1] }) key = fnv_of(v, key);
        const auto it = seen.find(key);
        if (it == seen.end()) {
            Baked b;
            b.w = b.base_w = (k1[0] - k0[0]) * p.tw; b.h = b.base_h = (k1[1] - k0[1]) * p.th;
            b.px.resize(size_t(b.w) * b.h * 4);
            for (int y = 0; y < b.h; y++)
                for (int x = 0; x < b.w; x++)
                    std::memcpy(&b.px[(size_t(y) * b.w + x) * 4], &p.rgba[(size_t(wrapped(k0[1] * p.th + y, p.th, p.wrap_t)) * p.tw + wrapped(k0[0] * p.tw + x, p.tw, p.wrap_s)) * 4], 4);
            seen[key] = baked.size();
            use[i].tile = baked.size();
            baked.push_back(std::move(b));
        } else use[i].tile = it->second;
        if (p.k == PART_HEAD || p.k == PART_FIRST_EXTRA) baked[use[i].tile].keep = true;      // (the head and its face pass)
        use[i].s0 = float(k0[0] * p.tw); use[i].s1 = float(k1[0] * p.tw); use[i].t0 = float(k0[1] * p.th); use[i].t1 = float(k1[1] * p.th);
    }
    // fit them: the largest halved until they do, the body's before the head's
    while (!shelve(baked)) {
        int pick = -1;
        for (int pass = 0; pass < 2 && pick < 0; pass++)
            for (size_t i = 0; i < baked.size(); i++) {
                const Baked& b = baked[i];
                if (b.keep != (pass == 1) || std::min(b.w, b.h) < 16) continue;
                if (pick < 0 || b.w * b.h > baked[size_t(pick)].w * baked[size_t(pick)].h) pick = int(i);
            }
        if (pick < 0) { why = "the fan's pictures don't fit one " + std::to_string(ATLAS) + " x " + std::to_string(ATLAS) + " atlas"; return false; }
        halve(baked[size_t(pick)]);
    }
    // the atlas: opaque everywhere -- the pictures' own middle colour between them, each picture with its gutter
    uint64_t sum[3] = { 0, 0, 0 }, n = 0;
    for (const Baked& b : baked) for (size_t i = 0; i < b.px.size(); i += 4) { sum[0] += b.px[i]; sum[1] += b.px[i + 1]; sum[2] += b.px[i + 2]; n++; }
    atlas.assign(size_t(ATLAS) * ATLAS * 4, 255);
    for (size_t i = 0; i < atlas.size(); i += 4) for (size_t c = 0; c < 3; c++) atlas[i + c] = uint8_t(n ? sum[c] / n : 0);
    for (const Baked& b : baked) {
        for (int y = -PAD; y < b.h + PAD; y++)
            for (int x = -PAD; x < b.w + PAD; x++) {
                const uint8_t* s = &b.px[(size_t(std::min(b.h - 1, std::max(0, y))) * b.w + std::min(b.w - 1, std::max(0, x))) * 4];
                uint8_t* d = &atlas[(size_t(b.y + y) * ATLAS + size_t(b.x + x)) * 4];
                d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; d[3] = std::max<uint8_t>(128u, s[3]);
            }
        tiles.push_back({ b.x, b.y, b.w, b.h, b.shrunk });
    }
    for (size_t i = 0; i < raw.size(); i++) {
        const RawPart& p = raw[i];
        const Baked& b = baked[use[i].tile];
        SrcPart o;
        o.k = p.k; o.pos = p.pos; o.tris = p.tris;
        const float ks = float(b.w) / float(b.base_w), kt = float(b.h) / float(b.base_h);
        for (const auto& st : p.st) {
            const float s = std::min(use[i].s1, std::max(use[i].s0, st[0])) - use[i].s0, t = std::min(use[i].t1, std::max(use[i].t0, st[1])) - use[i].t0;
            o.uv.push_back({ (float(b.x) + s * ks) / float(ATLAS), (float(b.y) + t * kt) / float(ATLAS) });
        }
        parts.push_back(std::move(o));
    }
    return true;
}

// ---- the roster's audit ---------------------------------------------------------------------------------------------------------
bool audit(const Source& src, const GenConfig& cfg, Audit& A, std::string& why) {
    A = Audit{};
    std::vector<Looks> stock;
    if (!src.stock_appearances(stock, why)) return false;
    if (stock.empty()) { why = "the ROM's roster is empty"; return false; }
    A.stock_costumes = int(stock.size());
    std::map<uint8_t, int> body_sex;                      // (a body type's sex: one model built for each)
    std::map<uint8_t, int> heads[2], skins, hair_c, facial, boots;
    std::map<std::array<uint8_t, 2>, int> hair[2];
    const Looks* woman = nullptr;                         // (a stock woman's looks: the base other body types are tried on)
    for (const Looks& k : stock) {
        A.stock_faces.insert(k[FACE]);
        auto it = body_sex.find(k[BODY]);
        if (it == body_sex.end()) it = body_sex.emplace(k[BODY], sex_of(src, k)).first;
        if (it->second < 0) continue;
        const size_t s = size_t(it->second);
        if (s == 1) { A.female_bodies.insert(k[BODY]); if (!woman) woman = &k; }
        heads[s][k[HEAD]]++; hair[s][{ k[HAIR], k[FRONT_HAIR] }]++;
        skins[k[SKIN]]++; hair_c[k[HAIR_C]]++; boots[k[BOOTS]]++;
        if (s == 0 && k[FACIAL_HAIR]) facial[k[FACIAL_HAIR]]++;
    }
    for (size_t s = 0; s < 2; s++) { A.heads[s] = ranked(heads[s]); A.hair[s] = ranked(hair[s]); }
    A.skins = ranked(skins); A.hair_colours = ranked(hair_c); A.facial_hairs = ranked(facial);
    std::sort(A.skins.begin(), A.skins.end()); std::sort(A.hair_colours.begin(), A.hair_colours.end());
    A.boots = cfg.boots >= 0 ? uint8_t(cfg.boots) : boots.empty() ? uint8_t(0) : ranked(boots).front();
    // the faces: none a stock costume wears
    for (uint8_t f : cfg.male_faces) {
        if (A.stock_faces.count(f)) { if (!has(A.dropped_faces, f)) A.dropped_faces.push_back(f); }
        else if (!has(A.male_faces, f)) A.male_faces.push_back(f);
    }
    if (!cfg.female_faces.empty()) {
        for (uint8_t f : cfg.female_faces) {
            if (A.stock_faces.count(f)) { if (!has(A.dropped_faces, f)) A.dropped_faces.push_back(f); }
            else if (!has(A.female_faces, f)) A.female_faces.push_back(f);
        }
    } else {
        A.female_faces_audited = true;
        for (int f = 0; f <= cfg.face_scan_max && f < 256; f++)
            if (!A.stock_faces.count(uint8_t(f)) && !has(cfg.male_faces, uint8_t(f))) A.female_faces.push_back(uint8_t(f));
    }
    // the bodies: verify configured male & female body pools against this ROM
    A.male_body = cfg.male_body;
    const Looks* man = nullptr;
    for (const Looks& k : stock) {
        auto it = body_sex.find(k[BODY]);
        if (it != body_sex.end() && it->second == 0) { man = &k; break; }
    }
    if (man) {
        for (uint8_t b : cfg.male_bodies) {
            auto it = body_sex.find(b);
            int bs = (it != body_sex.end()) ? it->second : -1;
            if (it == body_sex.end()) {
                Looks k = *man; k[BODY] = b;
                bs = sex_of(src, k);
                body_sex[b] = bs;
            }
            if (bs == 0 && !has(A.male_body_pool, b)) A.male_body_pool.push_back(b);
        }
    }
    if (A.male_body_pool.empty()) A.male_body_pool.push_back(uint8_t(A.male_body));

    if (cfg.female_body >= 0) A.female_body = cfg.female_body;
    else if (woman) {
        std::set<uint8_t> tried = A.female_bodies;
        for (int b = 0; b <= cfg.body_scan_max && b < 256; b++) {
            if (body_sex.count(uint8_t(b))) continue;                     // (the roster's own are known)
            Looks k = *woman; k[BODY] = uint8_t(b);
            const int bs = sex_of(src, k);
            body_sex[uint8_t(b)] = bs;
            if (bs == 1) tried.insert(uint8_t(b));
        }
        for (uint8_t b : cfg.female_bodies) {
            if (tried.count(b) && !has(A.female_body_pool, b)) A.female_body_pool.push_back(b);
        }
        float best = 1e30f;
        for (uint8_t b : tried) {
            Looks k = *woman; k[BODY] = b;
            float s = 0;
            if (slimness(src, k, s) && s < best) { best = s; A.female_body = b; }
        }
        if (A.female_body_pool.empty() && A.female_body >= 0) A.female_body_pool.push_back(uint8_t(A.female_body));
    }
    if (A.male_faces.empty()) { why = "every configured men's face is a stock wrestler's in this ROM"; return false; }
    return true;
}

std::string Audit::text() const {
    std::ostringstream s;
    s << "roster: " << stock_costumes << " stock costumes wear " << stock_faces.size() << " faces; the crowd wears none of them\n";
    s << "men's faces: " << list(male_faces) << "\n";
    s << "women's faces (" << (female_faces_audited ? "audited: worn by no stock costume and not a men's" : "as configured") << "): " << list(female_faces) << "\n";
    if (!dropped_faces.empty()) s << "dropped (a stock costume of this ROM wears them): " << list(dropped_faces) << "\n";
    s << "bodies: men's [" << list(male_body_pool) << "], women's [" << list(female_body_pool) << "]\n";
    s << "skin tones: " << list(skins) << "; hair colours: " << list(hair_colours) << "; footwear: " << int(boots) << "\n";
    return s.str();
}

// ---- the 30 fans ----------------------------------------------------------------------------------------------------------------
bool generate(const Source& src, const GenConfig& cfg, const std::array<Skeleton, GROUPS>& skel, Pool& out, std::string& why, std::string* report) {
    out = Pool{};
    Audit A;
    if (!audit(src, cfg, A, why)) return false;
    if (cfg.uppers.empty() || cfg.legs.empty()) { why = "the fans' wardrobe is empty"; return false; }
    std::ostringstream log;
    log << A.text();
    const bool women = A.female_body >= 0 && !A.female_faces.empty() && cfg.women_of_five > 0;
    // each sex's faces in a drawn order, taken one after another: no two fans share one while there are enough
    std::vector<uint8_t> faces[2] = { A.male_faces, A.female_faces };
    size_t next_face[2] = { 0, 0 };
    {
        Rng r(cfg.seed ^ 0xFACEull);
        for (auto& f : faces) for (size_t i = f.size(); i > 1; i--) std::swap(f[i - 1], f[r.below(uint32_t(i))]);
    }
    auto pick = [](const std::vector<uint8_t>& v, Rng& r, size_t first_n = SIZE_MAX) -> uint8_t { return v.empty() ? uint8_t(0) : v[r.below(uint32_t(std::min(v.size(), first_n)))]; };
    auto rig_for_body = [&](uint8_t body_id, bool is_woman) -> RigConfig {
        RigConfig rc = cfg.rig;
        if (is_woman) {
            if (body_id == 15 || body_id == 16) {          // Petit 1/2: already slim in ROM, keep natural full arm thickness
                rc.prop.torso_xz = 0.92f; rc.prop.arm_cross = 1.00f; rc.prop.leg_cross = 0.92f;
            } else {                                       // Fit 1..4
                rc.prop.torso_xz = 0.96f; rc.prop.arm_cross = 1.00f; rc.prop.leg_cross = 0.95f;
            }
        } else {
            if (body_id <= 1) {                            // Skinny 1/2: natural everyday build, never toothpick arms
                rc.prop.torso_xz = 0.90f; rc.prop.arm_cross = 0.92f; rc.prop.leg_cross = 0.90f;
            } else if (body_id <= 3) {                     // Medium 1/2
                rc.prop.torso_xz = 0.94f; rc.prop.arm_cross = 0.92f; rc.prop.leg_cross = 0.92f;
            } else if (body_id <= 5) {                     // Thick 1/2
                rc.prop.torso_xz = 0.98f; rc.prop.arm_cross = 0.94f; rc.prop.leg_cross = 0.94f;
            } else {                                       // Fat / Heavy
                rc.prop.torso_xz = 1.04f; rc.prop.arm_cross = 0.96f; rc.prop.leg_cross = 0.96f;
            }
        }
        return rc;
    };
    auto is_recolorable_upper = [](uint8_t id) {
        switch (id) {
            case 36: case 96: case 86: case 100: case 102: case 56: case 1:
            case 72: case 75: case 24: case 120: case 74:
                return true;
            default:
                return false;
        }
    };
    auto is_recolorable_lower = [](uint8_t id) {
        switch (id) {
            case 63: case 64: case 65: case 66: case 78: case 56:
            case 20: case 116: case 99: case 93: case 103:
                return true;
            default:
                return false;
        }
    };
    auto build = [&](const Looks& k, int g, bool is_woman, Archetype& fan, std::string& w) {
        Bytes desc;
        std::vector<RawPart> raw;
        std::vector<SrcPart> parts;
        const bool rec_u = is_recolorable_upper(k[UPPER]);
        const bool rec_l = is_recolorable_lower(k[RING]);
        const bool rec_h = (k[HAT] == 0);
        if (!src.build_model(k, desc, w) || !extract_parts(src, desc, raw, w, rec_u, rec_l, rec_h) || !pack_atlas(raw, parts, fan.atlas, fan.tiles, w)) return false;
        if (!assemble(std::move(parts), skel[size_t(g)], rig_for_body(k[BODY], is_woman), fan.mesh, w)) return false;
        simplify_lod(fan.mesh, fan.lod_mesh, 12.0f);
        return true;
    };
    static const uint8_t kShoeCols[] = { 1, 2, 11, 24, 26 };
    std::map<uint32_t, int> used_outfits;                  // allow up to 4 fans per Attitude Era graphic tee (different faces/builds/pants/groups) and 1 per plain (sex, upper, c1)
    int last_ok = -1;
    for (int a = 0; a < ARCHETYPES; a++) {
        const int g = a / VARIANTS, v = a % VARIANTS;
        const int tier_v = v % RINGSIDE_VARIANTS;          // 0..4 within ringside (0..4) or upper bowl (5..9)
        Archetype& fan = out.fans[size_t(a)];
        fan.group = g; fan.variant = v;
        const size_t s = women && ((tier_v + g) % RINGSIDE_VARIANTS) < cfg.women_of_five ? 1 : 0;
        fan.sex = s ? Sex::Female : Sex::Male;
        const auto& up_pool = (s == 1 && !cfg.female_uppers.empty()) ? cfg.female_uppers : cfg.uppers;
        const auto& lg_pool = (s == 1 && !cfg.female_legs.empty()) ? cfg.female_legs : cfg.legs;
        const auto& bd_pool = (s == 1 && !A.female_body_pool.empty()) ? A.female_body_pool : A.male_body_pool;
        const auto& bt_pool = (s == 1) ? cfg.female_boots : cfg.male_boots;
        bool ok = false;
        std::string w;
        const uint8_t assigned_face = faces[s][next_face[s]++ % faces[s].size()];
        for (int t = 0; t < std::max(1, cfg.max_tries) && !ok; t++) {
            Rng r(cfg.seed * 0x9E3779B97F4A7C15ull + uint64_t(a) * 1000003ull + uint64_t(t) * 7919ull);
            Looks k;
            k[BODY] = bd_pool[(size_t(a) + size_t(t)) % bd_pool.size()];
            k[SKIN] = pick(A.skins, r);
            k[HEAD] = pick(A.heads[s], r, 5);
            k[FACE] = assigned_face;
            if (!A.hair[s].empty()) {
                const auto& h = A.hair[s][r.below(uint32_t(std::min<size_t>(A.hair[s].size(), 16)))];
                k[HAIR] = h[0]; k[FRONT_HAIR] = h[1];
            }
            const auto& hc_pool = cfg.hair_colours.empty() ? A.hair_colours : cfg.hair_colours;
            k[HAIR_C] = pick(hc_pool, r);
            if (s == 0 && !A.facial_hairs.empty() && r.unit() < cfg.facial_hair) k[FACIAL_HAIR] = pick(A.facial_hairs, r, 8);
            // Draw top + colours, keeping plain tees unique per (sex, upper, c1) while allowing iconic Attitude Era graphic tees across multiple distinct fans.
            uint8_t up_id = 0, up_c1 = 0, up_c2 = 0;
            for (int u_try = 0; u_try < 14; ++u_try) {
                const Wear& up = worn(up_pool, r);
                up_id = up.id;
                up_c1 = up.c1.empty() ? uint8_t(0) : up.c1[r.below(uint32_t(up.c1.size()))];
                up_c2 = up.c2.empty() ? uint8_t(0) : up.c2[r.below(uint32_t(up.c2.size()))];
                const uint32_t okey = (uint32_t(s) << 16) | (uint32_t(up_id) << 8) | uint32_t(up_c1);
                const int cap = up.c1.empty() ? 4 : 1;
                if (used_outfits[okey] < cap) break;
            }
            if (up_c1 > 0 && up_c2 == 0) up_c2 = up_c1;
            k[UPPER] = up_id; k[UPPER_C1] = up_c1; k[UPPER_C2] = up_c2;
            const Wear& lg = worn(lg_pool, r);
            k[RING] = lg.id;
            k[RING_C1] = lg.c1.empty() ? uint8_t(0) : lg.c1[r.below(uint32_t(lg.c1.size()))];
            k[RING_C2] = lg.c2.empty() ? ((k[RING_C1] > 0) ? ((lg.id == 99 || lg.id == 93 || lg.id == 103) ? uint8_t(1) : k[RING_C1]) : uint8_t(0))
                                       : lg.c2[r.below(uint32_t(lg.c2.size()))];
            if (cfg.boots >= 0 || bt_pool.empty()) {
                k[BOOTS] = A.boots;
            } else {
                k[BOOTS] = bt_pool[r.below(uint32_t(bt_pool.size()))];
                k[BOOTS_C1] = kShoeCols[r.below(uint32_t(sizeof(kShoeCols)))];
            }
            // Occasional natural No Mercy civilian caps/bandanas and eyeglasses/shades (never excessive).
            const auto& h_pool = (s == 1) ? cfg.female_hats : cfg.male_hats;
            const float h_prob = (s == 1) ? (cfg.hat_chance * 0.5f) : cfg.hat_chance;
            bool has_hat = false;
            if (!h_pool.empty() && t < 3 && r.unit() < h_prob) {
                k[HAT] = h_pool[r.below(uint32_t(h_pool.size()))];
                if (!cfg.hat_colours.empty()) k[HAT_C] = cfg.hat_colours[r.below(uint32_t(cfg.hat_colours.size()))];
                has_hat = true;
            }
            if (!cfg.glasses.empty() && t < 3 && r.unit() < (has_hat ? cfg.glasses_chance * 0.25f : cfg.glasses_chance)) {
                k[MASK] = cfg.glasses[r.below(uint32_t(cfg.glasses.size()))];
            }
            fan.looks = k;
            ok = build(k, g, s == 1, fan, w);
            if (ok) used_outfits[(uint32_t(s) << 16) | (uint32_t(up_id) << 8) | uint32_t(up_c1)]++;
            else log << "fan " << g << "." << v << " try " << t << " (face " << int(k[FACE]) << " body " << int(k[BODY]) << "): " << w << "\n";
        }
        if (!ok && last_ok >= 0) {                        // (a fan that won't build: an earlier fan's person, on this group's skeleton)
            fan.looks = out.fans[size_t(last_ok)].looks; fan.sex = out.fans[size_t(last_ok)].sex;
            ok = build(fan.looks, g, fan.sex == Sex::Female, fan, w);
        }
        if (!ok) { why = "fan " + std::to_string(g) + "." + std::to_string(v) + ": " + w; if (report) *report = log.str(); return false; }
        last_ok = a;
        int shrunk = 0;
        for (const Tile& t : fan.tiles) shrunk += t.shrunk > 0;
        const Looks& k = fan.looks;
        log << "fan " << g << "." << v << ": " << (fan.sex == Sex::Female ? "woman" : "man") << ", body " << int(k[BODY]) << " skin " << int(k[SKIN]) << " head " << int(k[HEAD])
            << " face " << int(k[FACE]) << " hair " << int(k[HAIR]) << "/" << int(k[FRONT_HAIR]) << " colour " << int(k[HAIR_C]) << " facial hair " << int(k[FACIAL_HAIR])
            << " shirt " << int(k[UPPER]) << "(" << int(k[UPPER_C1]) << "/" << int(k[UPPER_C2]) << ") trousers " << int(k[RING]) << "(" << int(k[RING_C1]) << ") shoes " << int(k[BOOTS]) << "; " << fan.mesh.v.size() << " points, "
            << fan.mesh.idx.size() / 3 << " triangles, " << fan.tiles.size() << " pictures (" << shrunk << " halved), " << fan.mesh.welded << " seam points\n";
    }
    out.key = pool_key(src, cfg, skel);
    if (!validate(out, skel, &A.stock_faces, why)) { if (report) *report = log.str(); return false; }
    if (report) *report = log.str();
    return true;
}

bool validate(const Pool& pool, const std::array<Skeleton, GROUPS>& skel, const std::set<uint8_t>* stock_faces, std::string& why) {
    for (int a = 0; a < ARCHETYPES; a++) {
        const Archetype& f = pool.fans[size_t(a)];
        const Skeleton& sk = skel[size_t(a / VARIANTS)];
        const std::string who = "fan " + std::to_string(a / VARIANTS) + "." + std::to_string(a % VARIANTS) + ": ";
        if (sk.bones.empty()) { why = who + "its group has no skeleton"; return false; }
        if (f.group != a / VARIANTS || f.variant != a % VARIANTS) { why = who + "out of its place"; return false; }
        if (stock_faces && stock_faces->count(f.looks[FACE])) { why = who + "wears stock face " + std::to_string(int(f.looks[FACE])); return false; }
        if (f.atlas.size() != size_t(ATLAS) * ATLAS * 4) { why = who + "its atlas isn't 256 x 256 RGBA"; return false; }
        for (size_t i = 3; i < f.atlas.size(); i += 4) if (f.atlas[i] < 120) { why = who + "its atlas has a see-through texel"; return false; }
        const RigMesh& m = f.mesh;
        if (m.v.empty() || m.idx.empty() || m.idx.size() % 3 || m.seam_of.size() != m.v.size()) { why = who + "no mesh"; return false; }
        for (uint32_t i : m.idx) if (i >= m.v.size()) { why = who + "a triangle past its points"; return false; }
        std::array<bool, NAMED_BONES> carries{};
        for (int b = 0; b < NAMED_BONES; b++) carries[size_t(b)] = b != R_SAKOTSU && b != L_SAKOTSU;
        for (const RigVertex& v : m.v) {
            if (!(v.u >= 0.0f && v.u <= 1.0f && v.v >= 0.0f && v.v <= 1.0f)) { why = who + "a point's picture place is off the atlas"; return false; }
            if (v.w1 > WEIGHT_ONE || weight0(v) + weight1(v) != 1.0f) { why = who + "a point's shares don't sum to one"; return false; }
            for (uint8_t b : v.bone) {
                bool named = false;
                for (int n = 0; n < NAMED_BONES; n++) named = named || (carries[size_t(n)] && sk.at[size_t(n)] == int(b));
                if (!named) { why = who + "a point on a bone that carries none"; return false; }
            }
        }
        const float tall = sk.foot_y - sk.head_y, eps = 0.0005f * tall;
        if (std::fabs(m.hi[1] - sk.foot_y) > eps) { why = who + "its soles aren't on the floor"; return false; }
        if (std::fabs(m.skull_top - sk.head_y) > eps) { why = who + "its head's top isn't the body's"; return false; }
        if (m.lo[1] < sk.head_y - 0.15f * tall) { why = who + "it stands above the body's height"; return false; }
        for (int s = 0; s < 2; s++) {
            const std::vector<uint32_t>& ring = s ? m.wrist_l : m.wrist_r;
            if (ring.empty()) { why = who + "a hand without a wrist"; return false; }
            Vec3 c{ 0, 0, 0 };
            for (uint32_t i : ring) { if (i >= m.v.size()) { why = who + "a wrist past its points"; return false; } for (size_t k = 0; k < 3; k++) c[k] += m.v[i].p[k]; }
            const Vec3& te = sk.pos(s ? L_TE : R_TE);
            float d2 = 0;
            for (size_t k = 0; k < 3; k++) { const float d = c[k] / float(ring.size()) - te[k]; d2 += d * d; }
            const float dist = std::sqrt(d2);
            const float wrist_eps = 0.05f * tall;
            if (dist > wrist_eps) {
                why = who + (s ? "its left wrist isn't on l_te (d=" : "its right wrist isn't on r_te (d=") + std::to_string(dist) + ")";
                return false;
            }
        }
    }
    return true;
}

uint64_t pool_key(const Source& src, const GenConfig& cfg, const std::array<Skeleton, GROUPS>& skel) {
    uint64_t h = fnv_of(POOL_VERSION, 0xCBF29CE484222325ull);
    h = fnv_of(src.fingerprint(), h);
    h = fnv_of(cfg.seed, h);
    h = fnv(cfg.male_faces.data(), cfg.male_faces.size(), h); h = fnv(cfg.female_faces.data(), cfg.female_faces.size(), fnv_of(uint8_t(0xFF), h));
    h = fnv(cfg.male_bodies.data(), cfg.male_bodies.size(), h); h = fnv(cfg.female_bodies.data(), cfg.female_bodies.size(), fnv_of(uint8_t(0xFE), h));
    h = fnv(cfg.male_boots.data(), cfg.male_boots.size(), h); h = fnv(cfg.female_boots.data(), cfg.female_boots.size(), fnv_of(uint8_t(0xFD), h));
    h = fnv(cfg.male_hats.data(), cfg.male_hats.size(), h); h = fnv(cfg.female_hats.data(), cfg.female_hats.size(), h);
    h = fnv(cfg.glasses.data(), cfg.glasses.size(), h); h = fnv_of(cfg.hat_chance, h); h = fnv_of(cfg.glasses_chance, h);
    h = fnv(cfg.hair_colours.data(), cfg.hair_colours.size(), fnv_of(uint8_t(0xFC), h));
    for (int v : { cfg.face_scan_max, cfg.male_body, cfg.female_body, cfg.body_scan_max, cfg.boots, cfg.women_of_five, cfg.max_tries }) h = fnv_of(v, h);
    for (const auto* w : { &cfg.uppers, &cfg.female_uppers, &cfg.legs, &cfg.female_legs }) {
        h = fnv_of(uint32_t(w->size()), h);
        for (const Wear& x : *w) {
            h = fnv_of(x.id, h); h = fnv_of(x.weight, h);
            h = fnv_of(uint32_t(x.c1.size()), h); h = fnv(x.c1.data(), x.c1.size(), h);
            h = fnv_of(uint32_t(x.c2.size()), h); h = fnv(x.c2.data(), x.c2.size(), h);
        }
    }
    const RigConfig& r = cfg.rig;
    for (float v : { cfg.facial_hair, r.prop.torso_xz, r.prop.arm_cross, r.prop.leg_cross, r.prop.hand, r.blend.waist, r.blend.neck, r.blend.shoulder, r.blend.elbow,
                     r.blend.wrist, r.blend.hip, r.blend.knee, r.shade.ambient, r.shade.key, r.shade.fill }) h = fnv_of(v, h);
    for (const Skeleton& s : skel) {
        h = fnv_of(uint32_t(s.bones.size()), h); h = fnv_of(s.foot_y, h); h = fnv_of(s.head_y, h);
        for (const RigBone& b : s.bones) { h = fnv(b.name.data(), b.name.size(), h); h = fnv_of(int32_t(b.parent), h); for (float v : b.bind) h = fnv_of(v, h); }
    }
    return h;
}

// ---- the pool file: "AKIC", u32 version, u64 key, then the 18 fans, little-endian ----------------------------------------------
bool save(const Pool& pool, const std::filesystem::path& path, std::string& why) {
    Wr w;
    w.raw("AKIC", 4); w.u32(POOL_VERSION); w.u64(pool.key);
    auto write_mesh = [&](const RigMesh& m) {
        w.u32(uint32_t(m.v.size()));
        for (const RigVertex& v : m.v) { w.v3(v.p); w.v3(v.n); w.f(v.u); w.f(v.v); const uint8_t t[8] = { v.bone[0], v.bone[1], uint8_t(v.w1), uint8_t(v.w1 >> 8), v.shade, v.part, uint8_t(v.seg), v.region }; w.raw(t, 8); }
        for (const auto* l : { &m.idx, &m.wrist_r, &m.wrist_l, &m.seam_of }) { w.u32(uint32_t(l->size())); for (uint32_t i : *l) w.u32(i); }
        w.v3(m.lo); w.v3(m.hi); w.f(m.skull_top); w.u32(uint32_t(m.welded)); w.u32(uint32_t(m.weld_fixed)); w.u32(uint32_t(m.hidden));
    };
    for (const Archetype& f : pool.fans) {
        w.u32(uint32_t(f.group)); w.u32(uint32_t(f.variant)); w.u32(uint32_t(f.sex)); w.raw(f.looks.app.data(), f.looks.app.size());
        write_mesh(f.mesh);
        write_mesh(f.lod_mesh);
        w.u32(uint32_t(f.tiles.size()));
        for (const Tile& t : f.tiles) for (int v : { t.x, t.y, t.w, t.h, t.shrunk }) w.u32(uint32_t(v));
        w.u32(uint32_t(f.atlas.size())); w.raw(f.atlas.data(), f.atlas.size());
    }
    std::error_code ec;
    if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path(), ec);
    std::filesystem::path tmp = path;
    tmp += ".new";                                        // (written whole beside it, then put in its place)
    {
        std::ofstream o(tmp, std::ios::binary | std::ios::trunc);
        if (!o || !o.write(reinterpret_cast<const char*>(w.b.data()), std::streamsize(w.b.size()))) { why = "can't write " + tmp.string(); return false; }
    }
    std::filesystem::rename(tmp, path, ec);
    if (ec) { why = "can't put " + path.string() + " in place: " + ec.message(); return false; }
    return true;
}

bool load(const std::filesystem::path& path, Pool& out, std::string& why) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) { why = "can't open it"; return false; }
    const std::streampos end = in.tellg();
    if (end < 0) { why = "can't read it"; return false; }
    Bytes all(static_cast<size_t>(end));
    in.seekg(0, std::ios::beg);
    if (!all.empty() && !in.read(reinterpret_cast<char*>(all.data()), std::streamsize(all.size()))) { why = "can't read it"; return false; }
    Rd r(all);
    char magic[4] = {};
    r.take(magic, 4);
    if (!r.ok || std::memcmp(magic, "AKIC", 4) || r.u32() != POOL_VERSION) { why = "not a crowd pool of this version"; return false; }
    Pool p;
    p.key = r.u64();
    auto read_mesh = [&](RigMesh& m) {
        m.v.resize(r.count(40));
        for (RigVertex& v : m.v) {
            v.p = r.v3(); v.n = r.v3(); v.u = r.f(); v.v = r.f();
            uint8_t t[8] = {}; r.take(t, 8);
            v.bone[0] = t[0]; v.bone[1] = t[1]; v.w1 = uint16_t(t[2] | t[3] << 8); v.shade = t[4]; v.part = t[5]; v.seg = Seg(t[6] <= uint8_t(Seg::FootL) ? t[6] : 0); v.region = t[7];
        }
        for (auto* l : { &m.idx, &m.wrist_r, &m.wrist_l, &m.seam_of }) { l->resize(r.count(4)); for (uint32_t& i : *l) i = r.u32(); }
        m.lo = r.v3(); m.hi = r.v3(); m.skull_top = r.f(); m.welded = int(r.u32()); m.weld_fixed = int(r.u32()); m.hidden = int(r.u32());
    };
    for (Archetype& f : p.fans) {
        f.group = int(r.u32()); f.variant = int(r.u32()); f.sex = r.u32() ? Sex::Female : Sex::Male; r.take(f.looks.app.data(), f.looks.app.size());
        read_mesh(f.mesh);
        read_mesh(f.lod_mesh);
        f.tiles.resize(r.count(20));
        for (Tile& t : f.tiles) for (int* v : { &t.x, &t.y, &t.w, &t.h, &t.shrunk }) *v = int(r.u32());
        f.atlas.resize(r.count(1));
        r.take(f.atlas.data(), f.atlas.size());
        if (!r.ok) { why = "it is short"; return false; }
    }
    out = std::move(p);
    return true;
}

bool dump(const Pool& pool, const std::filesystem::path& folder, std::string& why) {
    std::error_code ec;
    std::filesystem::create_directories(folder, ec);
    for (const Archetype& f : pool.fans) {
        const std::string name = "fan_" + std::to_string(f.group) + "_" + std::to_string(f.variant);
        std::ofstream obj(folder / (name + ".obj")), mtl(folder / (name + ".mtl"));
        std::ofstream tga(folder / (name + ".tga"), std::ios::binary);
        if (!obj || !mtl || !tga || f.atlas.size() != size_t(ATLAS) * ATLAS * 4) { why = "can't write " + (folder / name).string(); return false; }
        mtl << "newmtl fan\nKd 1 1 1\nmap_Kd " << name << ".tga\n";
        obj << "mtllib " << name << ".mtl\nusemtl fan\n";
        for (const RigVertex& v : f.mesh.v)          // (y up and the face toward +z for a viewer: a half turn about x)
            obj << "v " << v.p[0] << " " << -v.p[1] << " " << -v.p[2] << "\nvt " << v.u << " " << 1.0f - v.v << "\nvn " << v.n[0] << " " << -v.n[1] << " " << -v.n[2] << "\n";
        for (size_t t = 0; t + 2 < f.mesh.idx.size(); t += 3) {
            obj << "f";
            for (size_t e = 0; e < 3; e++) { const uint32_t i = f.mesh.idx[t + e] + 1; obj << " " << i << "/" << i << "/" << i; }
            obj << "\n";
        }
        const uint8_t head[18] = { 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, uint8_t(ATLAS & 255), uint8_t(ATLAS >> 8), uint8_t(ATLAS & 255), uint8_t(ATLAS >> 8), 32, 0x28 };
        Bytes px(f.atlas.size());
        for (size_t i = 0; i < px.size(); i += 4) { px[i] = f.atlas[i + 2]; px[i + 1] = f.atlas[i + 1]; px[i + 2] = f.atlas[i]; px[i + 3] = f.atlas[i + 3]; }
        tga.write(reinterpret_cast<const char*>(head), sizeof head);
        tga.write(reinterpret_cast<const char*>(px.data()), std::streamsize(px.size()));
        if (!obj || !mtl || !tga) { why = "can't write " + (folder / name).string(); return false; }
    }
    return true;
}

}  // namespace aki_crowd

// ---- the player's own No Mercy ROM (compiled with the game: romimport's ROM files and its MIPS emulator) ----------------------
#ifdef AKI_CROWD_WITH_ROMIMPORT
#include "ri_mips.h"
namespace aki_crowd {
namespace {
// Where things are in WWF No Mercy (USA): tools/nomercy_game.py.
constexpr uint32_t NM_MAIN_VRAM = 0x80000400u, NM_MAIN_ROM = 0x1000u;      // the main segment: RAM 0x80000400.. is ROM 0x1000..
constexpr uint32_t NM_OVL_A_VRAM = 0x800D9960u;                           // ... up to ovl_a's place
constexpr uint32_t NM_ROSTER_TABLE = 0x80047124u;                         // [ordinal] -> 4 costume structs of 0x14 bytes
constexpr uint32_t NM_FILE_APPEARANCE = 1;
constexpr uint32_t NM_BUILD_MODEL = 0x80018A3Cu;                          // func_80018A3C(looks struct, descriptor out)
constexpr uint32_t NM_BUF_LOOKS = 0x80786000u, NM_BUF_MODEL = 0x80787000u, NM_STACK = 0x807FF000u;
constexpr int NM_STOCK_FIRST = 1, NM_STOCK_LAST = 64;                     // the Superstars, managers and officials

class RomSource final : public Source {
public:
    RomSource(const ri::Bytes& rom, const ri::RomFiles& files) : rom_(rom), files_(files), image_(ri::Emu::SIZE, 0) {
        const size_t n = NM_OVL_A_VRAM - NM_MAIN_VRAM;
        if (rom.size() < NM_MAIN_ROM + n) ri::fail("the No Mercy ROM is shorter than its main segment");
        std::memcpy(image_.data() + (NM_MAIN_VRAM & 0x7FFFFFu), rom.data() + NM_MAIN_ROM, n);      // (nomercy_game.py Code: the ROM alone)
        print_ = fnv(rom.data(), rom.size());
    }
    const Bytes* file(uint32_t number) const override { return number && number <= files_.count() ? files_.get(number) : nullptr; }
    bool build_model(const Looks& looks, Bytes& desc, std::string& why) const override {
        try {                                             // (ri_goldust.cpp nm_model's steps, on the game's own builder)
            ri::Emu E(image_);
            ri::Bytes un = looks.unpacked();
            un.push_back(0);
            E.wbytes(NM_BUF_LOOKS, un);
            E.wbytes(NM_BUF_MODEL, ri::Bytes(DESC_SIZE, 0));
            E.call(NM_BUILD_MODEL, { NM_BUF_LOOKS, NM_BUF_MODEL }, {}, NM_STACK, 5'000'000);
            desc = E.rbytes(NM_BUF_MODEL, DESC_SIZE);
            return true;
        } catch (const std::exception& e) { why = e.what(); }
        catch (...) { why = "the game's model builder stopped"; }
        return false;
    }
    bool stock_appearances(std::vector<Looks>& out, std::string& why) const override {
        out.clear();
        const Bytes* app = file(NM_FILE_APPEARANCE);
        if (!app) { why = "the ROM has no appearance file"; return false; }
        for (int o = NM_STOCK_FIRST; o <= NM_STOCK_LAST; o++)
            for (uint32_t c = 0; c < 4; c++) {
                const uint32_t ptr = main32(NM_ROSTER_TABLE + 16u * uint32_t(o) + 4u * c);
                const size_t at = main_at(ptr, 0x14);
                if (!at) { why = "the ROM's roster table isn't No Mercy's (USA)"; return false; }
                const size_t entry = size_t(rom_[at + 14]) << 8 | rom_[at + 15];           // (the costume struct's appearance entry)
                if ((entry + 1) * APP_SIZE > app->size()) { why = "a stock costume's appearance entry is past the file"; return false; }
                Looks k;
                std::memcpy(k.app.data(), app->data() + entry * APP_SIZE, APP_SIZE);
                out.push_back(k);
            }
        return true;
    }
    uint64_t fingerprint() const override { return print_; }

private:
    size_t main_at(uint32_t vaddr, size_t n) const {      // a main-segment address's place in the ROM, 0 none
        if (vaddr < NM_MAIN_VRAM || vaddr >= NM_OVL_A_VRAM) return 0;
        const size_t o = size_t(vaddr - NM_MAIN_VRAM) + NM_MAIN_ROM;
        return o + n <= rom_.size() ? o : 0;
    }
    uint32_t main32(uint32_t vaddr) const {
        const size_t o = main_at(vaddr, 4);
        return o ? uint32_t(rom_[o]) << 24 | uint32_t(rom_[o + 1]) << 16 | uint32_t(rom_[o + 2]) << 8 | rom_[o + 3] : 0u;
    }
    const ri::Bytes& rom_;
    const ri::RomFiles& files_;
    ri::Bytes image_;
    uint64_t print_ = 0;
};
}  // namespace

std::unique_ptr<Source> rom_source(const ri::Bytes& rom, const ri::RomFiles& files) { return std::make_unique<RomSource>(rom, files); }
}  // namespace aki_crowd
#endif
