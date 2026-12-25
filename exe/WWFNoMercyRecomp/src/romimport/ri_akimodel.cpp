// ri_akimodel.cpp (phase3 p3folders, 2026-11-19): the AKI handlers' shared model core -- see ri_akimodel.h.
//
// Float arithmetic here is Python's (IEEE double, the same operations in the same order: the build has no float
// contraction), and the maths functions are the C runtime's that CPython calls (pow, atan2, sqrt), so the skin tests and
// the hand palette come out as the Python's to the bit. math.hypot is CPython 3.10's own (vector_norm), not the C one.
#include "ri_akimodel.h"
#include "ri_json.h"
#include "ri_arenascan.h"
#include "rr_core.h"
#include <algorithm>
#include <cmath>

namespace ri {

// ==== handlers\aki\model.py =================================================================================================
uint32_t Pool::one(const Bytes& b) {
    auto it = by_.find(b);
    if (it != by_.end()) return it->second;
    uint32_t v = POOL0 + (uint32_t)data.size();
    by_[b] = v; data.push_back(b);
    return v;
}

// Adds a texture and its palette to the pool as a pair of file numbers
// (reusing the pair if the same two were added before) and returns the
// texture's number and the palette's.
std::pair<uint32_t, uint32_t> Pool::pair(const Bytes& tex, const Bytes& pal) {
    auto key = std::make_pair(tex, pal);
    auto it = by_pair_.find(key);
    uint32_t q;
    if (it != by_pair_.end()) q = it->second;
    else {
        q = POOL0 + (uint32_t)data.size();
        by_pair_[key] = q; data.push_back(pal); data.push_back(tex); pairs.insert(q);
    }
    return { q + 1, q };
}

// The offsets, within a model description, of every field that holds a file
// number (three per part), worked out once.
const std::vector<int>& model_fields() {
    static std::vector<int> f = [] {
        std::vector<int> out;
        for (int k = 1; k < 28; k++) { int o = part_offset(k); out.push_back(o); out.push_back(o + 2); out.push_back(o + 4); }
        return out;
    }();
    return f;
}

// Writes a wrestler folder's model files: every pooled file the descriptions
// refer to, numbered in order of first use, plus the list that maps them.
// Returns how many files were written.
size_t model_write(const fs::path& folder, const std::vector<Bytes>& descs, const Pool& pool) {
    std::set<uint32_t> used, keep;
    for (auto& d : descs)
        for (int o : model_fields()) { uint32_t v = be16(d, o); if (pool.ours(v)) used.insert(v); }
    for (uint32_t v : used) {                   // (a pair stays a pair: both or neither)
        keep.insert(v);
        if (pool.pairs.count(v)) keep.insert(v + 1);
        if (pool.pairs.count(v - 1)) keep.insert(v - 1);
    }
    std::vector<uint32_t> order(keep.begin(), keep.end());
    std::map<uint32_t, int> local;
    for (size_t i = 0; i < order.size(); i++) local[order[i]] = (int)i;
    fs::create_directories(folder / "model" / "files");
    ojson names = ojson::array();
    for (uint32_t v : order) {
        const Bytes& b = pool.get(v);
        std::string n = "files/" + sha1_hex(b).substr(0, 16) + ".bin";
        write_new_file(folder / "model" / fs::path(n), b);
        names.push_back(n);
    }
    ojson cos = ojson::array();
    for (size_t c = 0; c < descs.size(); c++) {
        Bytes d = descs[c];
        ojson fields = ojson::array();
        for (int o : model_fields()) {
            uint32_t v = be16(d, o);
            if (pool.ours(v)) { fields.push_back(ojson::array({ o, local[v] })); put_be16(d.data() + o, 0); }
        }
        write_new_file(folder / "model" / strf("c%zu.bin", c), d);
        ojson co = ojson::object();
        co["descriptor"] = strf("c%zu.bin", c); co["keep"] = ojson::array({ 0x254 }); co["fields"] = fields;
        cos.push_back(co);
    }
    ojson j = ojson::object();
    j["format"] = 1;
    j["about"] = "his own low-detail model, one descriptor per costume (handlers/aki/model.py has the format)";
    j["files"] = names; j["costumes"] = cos;
    // (json.dump into a file opened "w": Python's text mode on Windows, CRLF line ends; no newline at the end)
    write_new_file(folder / "model" / "model.json", json_file_text(j, 1));
    return order.size();
}

// ==== colour maths (Python's) ===============================================================================================
// Python's float % (the result takes the divisor's sign)
static double pymod(double x, double y) {
    double m = std::fmod(x, y);
    if (m != 0.0) { if ((y < 0) != (m < 0)) m += y; }
    else m = std::copysign(0.0, y);
    return m;
}

// CPython 3.10 mathmodule.c vector_norm (math.hypot): the sum of squares carried in double-double, then corrected
static double py_hypot2(double a, double b) {
    double vec[2] = { std::fabs(a), std::fabs(b) };
    double max = std::max(vec[0], vec[1]);
    if (std::isinf(max)) return max;
    if (std::isnan(a) || std::isnan(b)) return NAN;
    if (max == 0.0) return max;
    const double T27 = 134217729.0;
    double x, csum = 1.0, oldcsum, frac = 0.0, scale, t, hi, lo, h;
    int max_e;
    std::frexp(max, &max_e);
    if (max_e < -1023) fail("hypot: subnormal values aren't expected here");
    scale = std::ldexp(1.0, -max_e);
    for (int i = 0; i < 2; i++) {
        x = vec[i] * scale;
        t = x * T27; hi = t - (t - x); lo = x - hi;
        x = hi * hi; oldcsum = csum; csum += x; frac += (oldcsum - csum) + x;
        x = 2.0 * hi * lo; oldcsum = csum; csum += x; frac += (oldcsum - csum) + x;
        x = lo * lo; oldcsum = csum; csum += x; frac += (oldcsum - csum) + x;
    }
    h = std::sqrt(csum - 1.0 + frac);
    x = h; t = x * T27; hi = t - (t - x); lo = x - hi;
    x = -hi * hi; oldcsum = csum; csum += x; frac += (oldcsum - csum) + x;
    x = -2.0 * hi * lo; oldcsum = csum; csum += x; frac += (oldcsum - csum) + x;
    x = -lo * lo; oldcsum = csum; csum += x; frac += (oldcsum - csum) + x;
    x = csum - 1.0 + frac;
    return (h + x / (2.0 * h)) / scale;
}

// colorsys.rgb_to_hsv
static void rgb_to_hsv(double r, double g, double b, double& h, double& s, double& v) {
    double maxc = std::max({ r, g, b }), minc = std::min({ r, g, b });
    v = maxc;
    if (minc == maxc) { h = 0.0; s = 0.0; return; }
    s = (maxc - minc) / maxc;
    double rc = (maxc - r) / (maxc - minc), gc = (maxc - g) / (maxc - minc), bc = (maxc - b) / (maxc - minc);
    if (r == maxc) h = bc - gc;
    else if (g == maxc) h = 2.0 + rc - bc;
    else h = 4.0 + gc - rc;
    h = pymod(h / 6.0, 1.0);
}

typedef std::array<double, 3> C3d;

// A 5551 colour as 8-bit red, green and blue (the low three bits zero).
std::array<int, 3> rgb5551(uint32_t v) { return { (int)((v >> 11) << 3), (int)(((v >> 6) & 31) << 3), (int)(((v >> 1) & 31) << 3) }; }

// A texture's pixels as palette indices, for both the 8-bit and the 4-bit
// formats.
std::vector<int> tex_pixels(const Bytes& tex) {             // wmport._pix
    int w = tex[0] + 1, h = tex[1] + 1;
    std::vector<int> out;
    if (tex[2] == 1) { for (int i = 0; i < w * h && 8 + i < (int)tex.size(); i++) out.push_back(tex[8 + i]); return out; }
    for (int i = 0; i < w * h / 2 && 8 + i < (int)tex.size(); i++) { out.push_back(tex[8 + i] >> 4); out.push_back(tex[8 + i] & 15); }
    return out;
}

// Whether a colour counts as skin by the simple hue, saturation and
// brightness test.
bool wm_skin(double r, double g, double b) {                // wmport._skin (and skintone.W_skin: the same test)
    double hh, ss, vv;
    rgb_to_hsv(r / 255.0, g / 255.0, b / 255.0, hh, ss, vv);
    return (hh < 50.0 / 360 || hh > 345.0 / 360) && 0.15 <= ss && ss <= 0.78 && vv >= 0.22 && r > b + 25;
}

// A colour in CIE Lab.
static C3d lab(const C3d& c) {                               // skintone._lab
    auto lin = [](double u) { u /= 255.0; return u <= 0.04045 ? u / 12.92 : std::pow((u + 0.055) / 1.055, 2.4); };
    double r = lin(c[0]), g = lin(c[1]), b = lin(c[2]);
    double x = (0.4124 * r + 0.3576 * g + 0.1805 * b) / 0.95047;
    double y = 0.2126 * r + 0.7152 * g + 0.0722 * b;
    double z = (0.0193 * r + 0.1192 * g + 0.9505 * b) / 1.08883;
    auto f = [](double t) { return t > 0.008856 ? std::pow(t, 1.0 / 3) : 7.787 * t + 16.0 / 116; };
    return { 116 * f(y) - 16, 500 * (f(x) - f(y)), 200 * (f(y) - f(z)) };
}

// A colour as lightness, chroma and hue angle in degrees.
static void lch(const C3d& c, double& L, double& C, double& h) {
    C3d l = lab(c);
    L = l[0]; C = py_hypot2(l[1], l[2]);
    h = std::atan2(l[2], l[1]) * (180.0 / 3.141592653589793);      // (math.degrees: x * radToDeg)
}

// A colour's HSV hue in degrees, with the top of the circle wrapped to just
// below zero so reds near 0 compare as neighbours.
static double hsv_hue(const C3d& c) {
    double h, s, v;
    rgb_to_hsv(c[0] / 255.0, c[1] / 255.0, c[2] / 255.0, h, s, v);
    h *= 360.0;
    return h > 345.0 ? h - 360.0 : h;
}

static constexpr double SKIN_HUE0 = 5.0, SKIN_HUE1 = 25.0, SKIN_DH = 12.0, SKIN_C = 0.4, SKIN_DL0 = 45.0, SKIN_DL1 = 35.0;
static constexpr double DEEP_DH = 6.0, FACE_DARKER = 25.0, FACE_FAR = 15.0;
static constexpr int FACE_PIX = 150, WRIST_PIX = 200;

// Whether a colour is close to the wrestler's own skin tone: hue within a
// tolerance, enough chroma, and lightness within a band.
static bool near_skin(const C3d& c, const C3d& own) {
    double L, C, h, L0, C0, h0;
    lch(c, L, C, h); lch(own, L0, C0, h0);
    const double dh = pymod(h - h0, 360.0);
    const double hue_dist = dh > 180.0 ? 360.0 - dh : dh;
    return hue_dist <= SKIN_DH && C >= SKIN_C * C0 && L0 - SKIN_DL0 <= L && L <= L0 + SKIN_DL1;
}

// Whether a colour is skin, including the deeply saturated skin tones the
// simple test misses, as long as the hue is close to the wrestler's own.
bool deep_skin(const C3d& c, const C3d& own) {
    if (wm_skin(c[0], c[1], c[2])) return true;
    double hh, ss, vv;
    rgb_to_hsv(c[0] / 255.0, c[1] / 255.0, c[2] / 255.0, hh, ss, vv);
    double h = hsv_hue(c), h0 = hsv_hue(own);
    return ss > 0.78 && vv >= 0.15 && c[0] > c[2] + 25 && SKIN_HUE0 <= h && h < SKIN_HUE1 && std::fabs(h - h0) <= DEEP_DH;
}

// Whether two colours are far apart in Lab (lightness counted at half
// weight).
static bool far_(const C3d& a, const C3d& b) {
    C3d la = lab(a), lb = lab(b);
    double d0 = 0.5 * (la[0] - lb[0]), d1 = la[1] - lb[1], d2 = la[2] - lb[2];
    return std::sqrt(d0 * d0 + d1 * d1 + d2 * d2) > FACE_FAR;
}
// Whether the face is clearly lighter than the body.
static bool darker(const C3d& body, const C3d& face) { return lab(face)[0] - lab(body)[0] > FACE_DARKER; }

// The share of a part's texture pixels that are skin coloured (by the
// wrestler's own tone when it is known). An empty texture counts as all skin.
double part_skin_frac(const Bytes& tex, const Bytes& pal, const std::optional<C3d>& own) {
    auto px = tex_pixels(tex);
    if (px.empty()) return 1.0;
    std::vector<std::array<int, 3>> cs;
    cs.reserve(pal.size() / 2);
    for (size_t i = 0; i + 1 < pal.size(); i += 2) cs.push_back(rgb5551(be16(pal, i)));
    std::vector<uint8_t> ok(cs.size(), 0);
    for (size_t i = 0; i < cs.size(); i++) {
        C3d c{ (double)cs[i][0], (double)cs[i][1], (double)cs[i][2] };
        ok[i] = own ? deep_skin(c, *own) : wm_skin(c[0], c[1], c[2]);
    }
    size_t n = 0;
    for (int i : px) if (i >= 0 && (size_t)i < ok.size() && ok[i]) n++;
    return (double)n / (double)px.size();
}

// Estimates a wrestler's skin colour from his model: the average skin colour
// over the parts that are mostly skin, leaving the hands out, falling back to
// parts that are at least half skin. Returns nothing when no part qualifies.
std::optional<C3d> estimate_desc_skin(const Bytes& d, const Pool& pool, const RomFiles& nm) {
    auto data = [&](uint32_t i) -> const Bytes& { return i >= POOL0 ? pool.get(i) : nm(i); };
    auto colours = [](const Bytes& pal) {
        std::vector<std::array<int, 3>> cs;
        for (size_t i = 0; i + 1 < pal.size(); i += 2) cs.push_back(rgb5551(be16(pal, i)));
        return cs;
    };
    auto first = [](const C3d& c) {
        if (!wm_skin(c[0], c[1], c[2])) return false;
        double h = hsv_hue(c);
        return SKIN_HUE0 <= h && h < SKIN_HUE1;
    };
    auto is_hand = [](int k) { return k == 9 || k == 10 || k == 17 || k == 18; };
    auto scan = [&](bool strict) -> std::optional<C3d> {
        double full_acc[3] = { 0, 0, 0 }, half_acc[3] = { 0, 0, 0 };
        long full_n = 0, half_n = 0;
        for (int k = 1; k < 20; k++) {
            if (k == 4 || k == 5) continue;
            uint32_t t = be16(d, 8 * k + 2), q = be16(d, 8 * k + 4);
            if (!t || !q) continue;
            auto cs = colours(data(q));
            auto px = tex_pixels(data(t));
            long n = 0; double acc[3] = { 0, 0, 0 };
            for (int i : px) {
                if (i < 0 || (size_t)i >= cs.size()) continue;
                C3d c{ (double)cs[i][0], (double)cs[i][1], (double)cs[i][2] };
                if (strict ? first(c) : wm_skin(c[0], c[1], c[2])) {
                    for (int j = 0; j < 3; j++) acc[j] += cs[i][j];
                    n++;
                }
            }
            double frac = (double)n / (double)std::max<size_t>(1, px.size());
            if (frac >= 0.95 && !is_hand(k)) { for (int j = 0; j < 3; j++) full_acc[j] += acc[j]; full_n += n; }
            if (frac >= 0.5) { for (int j = 0; j < 3; j++) half_acc[j] += acc[j]; half_n += n; }
        }
        if (full_n) return C3d{ full_acc[0] / full_n, full_acc[1] / full_n, full_acc[2] / full_n };
        if (half_n) return C3d{ half_acc[0] / half_n, half_acc[1] / half_n, half_acc[2] / half_n };
        return std::nullopt;
    };
    std::optional<C3d> own = scan(true);
    std::optional<C3d> face;
    {
        double acc[3] = { 0, 0, 0 }; long n = 0;
        for (int k : { 4, 5, 20 }) {
            uint32_t t = be16(d, 8 * k + 2), q = be16(d, 8 * k + 4);
            if (!t || !q) continue;
            auto cs = colours(data(q));
            for (int i : tex_pixels(data(t)))
                if (i >= 0 && (size_t)i < cs.size() && first({ (double)cs[i][0], (double)cs[i][1], (double)cs[i][2] })) {
                    for (int j = 0; j < 3; j++) acc[j] += cs[i][j];
                    n++;
                }
        }
        if (n >= FACE_PIX) face = C3d{ acc[0] / n, acc[1] / n, acc[2] / n };
    }
    if (face && own && darker(*own, *face)) own = face;
    if (!own && face) own = face;
    if (!own) own = scan(false);
    return own;
}

// Whether a wrestler wears gloves: one of his palm textures is less skin than
// the threshold.
bool palm_is_gloved(const Bytes& d, const Pool& pool, const RomFiles& nm, const std::optional<C3d>& fallback_own, double thresh) {
    auto data = [&](uint32_t i) -> const Bytes& { return i >= POOL0 ? pool.get(i) : nm(i); };
    std::optional<C3d> own = estimate_desc_skin(d, pool, nm);
    if (!own) own = fallback_own;
    for (int k : { 9, 17 }) {
        uint32_t t = be16(d, 8 * k + 2), q = be16(d, 8 * k + 4);
        if (!t || !q) continue;
        if (part_skin_frac(data(t), data(q), own) < thresh) return true;
    }
    return false;
}

// Recolours No Mercy's finger texture to match the source game's hand: the
// source's finger pixels are split into skin and non-skin, and the target's
// palette indices, ordered by brightness, are given the matching colours.
// Returns the new texture and palette.
std::pair<Bytes, Bytes> rev_fingers_remap(const Bytes& wm_tex, const Bytes& wm_pal, const Bytes& src_tex, const Bytes& src_pal,
                                          const std::optional<C3d>& own) {
    auto read_colors = [](const Bytes& pal) {
        std::vector<std::array<int, 3>> out;
        out.reserve(pal.size() / 2);
        for (size_t i = 0; i + 1 < pal.size(); i += 2) out.push_back(rgb5551(be16(pal, i)));
        return out;
    };
    auto lum_of = [](const std::array<int, 3>& c) { return 0.299 * c[0] + 0.587 * c[1] + 0.114 * c[2]; };
    struct PL { double l; std::array<int, 3> c; };
    auto pl_less = [](const PL& a, const PL& b) {
        if (a.l != b.l) return a.l < b.l;
        if (a.c[0] != b.c[0]) return a.c[0] < b.c[0];
        if (a.c[1] != b.c[1]) return a.c[1] < b.c[1];
        return a.c[2] < b.c[2];
    };

    const size_t w = (size_t)wm_tex[0] + 1, h = (size_t)wm_tex[1] + 1;
    const size_t n_wpx = std::min(wm_tex.size() > 8 ? wm_tex.size() - 8 : (size_t)0, w * h);
    auto wc = read_colors(wm_pal);
    auto sc = read_colors(src_pal);

    // Extract source finger pixels (supports CI8 and CI4) and separate skin vs non-skin
    const size_t sw = (size_t)src_tex[0] + 1;
    auto spx = tex_pixels(src_tex);
    std::vector<uint8_t> sc_skin(sc.size(), 0);
    for (size_t i = 0; i < sc.size(); i++) {
        C3d c{ (double)sc[i][0], (double)sc[i][1], (double)sc[i][2] };
        sc_skin[i] = own ? deep_skin(c, *own) : wm_skin(c[0], c[1], c[2]);
    }
    std::vector<PL> skin_px, nonskin_px;
    skin_px.reserve(spx.size());
    nonskin_px.reserve(spx.size());
    size_t knuckle_nonskin = 0, knuckle_total = 0;
    for (size_t idx = 0; idx < spx.size(); idx++) {
        int pi = spx[idx];
        if (pi < 0 || (size_t)pi >= sc.size()) continue;
        const auto& c = sc[pi];
        PL pl{ lum_of(c), c };
        const size_t x = sw ? (idx % sw) : 0;
        const bool in_knuckle = (x * 2 >= sw);
        if (in_knuckle) knuckle_total++;
        if (sc_skin[pi]) skin_px.push_back(pl);
        else {
            nonskin_px.push_back(pl);
            if (in_knuckle) knuckle_nonskin++;
        }
    }
    std::sort(skin_px.begin(), skin_px.end(), pl_less);
    std::sort(nonskin_px.begin(), nonskin_px.end(), pl_less);
    const size_t total_src = skin_px.size() + nonskin_px.size();
    const double skin_frac = total_src ? (double)skin_px.size() / (double)total_src : 1.0;

    // Order of unique palette indices in wm_tex sorted stably by luminance (ascending index tie-break)
    std::map<int, long> total_count;
    int max_idx = 0;
    for (size_t i = 0; i < n_wpx; i++) {
        int idx = wm_tex[8 + i];
        total_count[idx]++;
        if (idx > max_idx) max_idx = idx;
    }
    std::vector<int> order;
    order.reserve(total_count.size());
    for (auto& [i, cnt] : total_count) order.push_back(i);
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
        return lum_of(wc.at(a)) < lum_of(wc.at(b));
    });

    auto map_region = [&](Bytes& pal, int idx_off, const std::map<int, long>& cnts, long tot, const std::vector<PL>& src) {
        if (src.empty()) return;
        const double denom = (double)std::max<long>(1, tot);
        long seen = 0;
        for (int i : order) {
            auto it = cnts.find(i);
            long cn = it != cnts.end() ? it->second : 0;
            double mid = ((double)seen + (double)cn / 2.0) / denom;
            seen += cn;
            size_t at = std::min(src.size() - 1, (size_t)(int64_t)(mid * (double)src.size()));
            const auto& c = src[at].c;
            size_t po = 2 * (size_t)(i + idx_off);
            if (po + 1 < pal.size())
                put_be16(&pal[po], (uint32_t)(((c[0] >> 3) << 11) | ((c[1] >> 3) << 6) | ((c[2] >> 3) << 1) | 1));
        }
    };

    Bytes new_pal = wm_pal;
    if (new_pal.size() < 512) new_pal.resize(512, 0);

    // Regime 1: Solid glove (< 15% skin) -> 100% non-skin glove colors, zero skin blotches
    if (skin_frac < 0.15 || skin_px.empty()) {
        map_region(new_pal, 0, total_count, (long)n_wpx, nonskin_px.empty() ? skin_px : nonskin_px);
        return { wm_tex, new_pal };
    }
    // Regime 2: Bare fingers (> 85% skin) -> 100% clean skin colors
    if (skin_frac > 0.85 || nonskin_px.empty()) {
        map_region(new_pal, 0, total_count, (long)n_wpx, skin_px);
        return { wm_tex, new_pal };
    }
    // Regime 3: Two-tone fingerless / half-taped gloves (15%..85% skin)
    // WM2000 32x64 finger UV space (verified on WM2000 Undertaker & Shamrock parts 10 & 18):
    //   x = 0..7  is the knuckle band (proximal phalanx)
    //   x = 8..31 is the exposed fingers (proximal-to-distal)
    // For fingerless gloves (non-skin concentrated in knuckle half of source), put glove on x=0..7.
    // For mid-finger tape (e.g. VPW64 FINGERS_ONLY where knuckles are bare skin), put tape on x=12..19.
    const bool knuckle_glove = (knuckle_nonskin * 2 >= knuckle_total);
    const size_t band_x0 = knuckle_glove ? 0 : (w * 3) / 8;
    const size_t band_x1 = knuckle_glove ? std::min<size_t>(w, w / 4) : std::min<size_t>(w, (w * 5) / 8);
    const int off = (max_idx < 16) ? 16 : 128;
    if (max_idx + off >= 256) {
        // Fallback if a custom WM2000 finger texture uses high CI8 indices
        map_region(new_pal, 0, total_count, (long)n_wpx, skin_px);
        return { wm_tex, new_pal };
    }
    Bytes new_tex = wm_tex;
    std::map<int, long> skin_cnts, band_cnts;
    long skin_tot = 0, band_tot = 0;
    for (size_t i = 0; i < n_wpx; i++) {
        const size_t x = w ? (i % w) : 0;
        const int idx = wm_tex[8 + i];
        if (x >= band_x0 && x < band_x1) {
            new_tex[8 + i] = (uint8_t)(idx + off);
            band_cnts[idx]++;
            band_tot++;
        } else {
            skin_cnts[idx]++;
            skin_tot++;
        }
    }
    map_region(new_pal, 0, skin_cnts, skin_tot, skin_px);
    map_region(new_pal, off, band_cnts, band_tot, nonskin_px);
    return { new_tex, new_pal };
}

// Packs a colour into 5551 with the given alpha bit, each channel rounded to
// 5 bits.
static uint32_t pack5551(const C3d& c, uint32_t alpha) {       // skintone._pack
    auto q = [](double x) { return (uint32_t)std::min(31, std::max(0, (int)(x / 8.0 + 0.5))); };
    return (q(c[0]) << 11) | (q(c[1]) << 6) | (q(c[2]) << 1) | alpha;
}

// A copy of a palette with one of its 16-colour rows moved to the top.
static Bytes bake(const Bytes& pal, int row) {               // wmport._bake: palette row `row` copied to the top
    Bytes b = pal;
    std::memcpy(b.data(), pal.data() + 0x20 * row, 0x20);
    return b;
}

// ==== handlers\aki\skintone.py ================================================================================================
static constexpr uint32_t SKEL_WM_FLAGS = 0x264, SKEL_WM_NMHANDS = 0x40000000;
static const int SKIN_KEEP[3] = { 4, 5, 20 };                  // wmport.SKIN_KEEP: the head, its own

// The hand meshes and picture No Mercy's own builder uses for a man.
const HandKit& man_kit() {        // wmport.NM_HAND_MESH / NM_HAND_PIC: No Mercy's builder's hands for a man of body type 3
    static HandKit k{ { { 9, 0x1112 }, { 10, 0x1113 }, { 17, 0x1119 }, { 18, 0x111A } }, 0x296E, 0x296D, false };
    return k;
}
// The hand meshes and picture used for a woman.
const HandKit& woman_kit() {      // skintone.WOMAN_KIT: No Mercy's women's palms and picture, the straight finger meshes
    static HandKit k{ { { 9, 0x118A }, { 10, 0x145D }, { 17, 0x1191 }, { 18, 0x145E } }, 0x2A96, 0x2A95, true };
    return k;
}

namespace {
struct Pic { std::vector<std::array<int, 3>> cs; std::vector<int> px; };
struct Measure { double frac; long n; C3d avg; };
}

// Gives an imported model No Mercy's hands: swaps in the hand kit's meshes
// and recolours the hand picture to the wrestler's skin tone (estimated from
// his model, or remembered from an earlier costume), keeping gloves when he
// wears them. Returns the changed model description.
Bytes nm_hands(const Bytes& model, Pool& pool, const RomFiles& nm, Skins& skins, const std::string& who, const HandKit& kit,
               bool rev_ported, bool keep_source_hands) {
    Bytes d = model;
    auto data = [&](uint32_t i) -> const Bytes& { return i >= POOL0 ? pool.get(i) : nm(i); };
    auto colours = [](const Bytes& pal) {
        std::vector<std::array<int, 3>> cs;
        for (size_t i = 0; i + 1 < pal.size(); i += 2) cs.push_back(rgb5551(be16(pal, i)));
        return cs;
    };
    std::map<int, Pic> pics;                                     // (k in order: the Python's dict is filled 1..19)
    for (int k = 1; k < 20; k++) {
        uint32_t t = be16(d, 8 * k + 2), q = be16(d, 8 * k + 4);
        if (!t || k == 4 || k == 5) continue;
        pics[k] = Pic{ colours(data(q)), tex_pixels(data(t)) };
    }
    typedef std::function<bool(const C3d&)> Test;
    auto measure = [&](const Test& test) {
        std::map<int, Measure> out;
        for (auto& [k, p] : pics) {
            std::vector<int> ok(p.cs.size());
            for (size_t i = 0; i < p.cs.size(); i++) ok[i] = test({ (double)p.cs[i][0], (double)p.cs[i][1], (double)p.cs[i][2] });
            long n = 0, sum[3] = { 0, 0, 0 };
            for (int i : p.px)
                if (i < (int)p.cs.size() && ok[i]) { n++; for (int j = 0; j < 3; j++) sum[j] += p.cs[i][j]; }
            Measure m;
            m.frac = (double)n / (double)std::max<size_t>(1, p.px.size()); m.n = n;
            for (int j = 0; j < 3; j++) m.avg[j] = (double)sum[j] / (double)std::max<long>(1, n);
            out[k] = m;
        }
        return out;
    };
    auto is_hand = [&](int k) { return k == 9 || k == 10 || k == 17 || k == 18; };   // (wmport.NM_HAND_MESH's parts)
    auto src_of = [&](const std::map<int, Measure>& parts, std::vector<int>* full_out) {
        std::vector<int> full, half;
        for (auto& [k, p] : parts) { if (p.frac >= 0.95 && !is_hand(k)) full.push_back(k); if (p.frac >= 0.5) half.push_back(k); }
        if (full_out) *full_out = full;
        return full.empty() ? half : full;
    };
    auto weighted = [&](const std::map<int, Measure>& parts, const std::vector<int>& src, long& tot) {
        tot = 0; for (int k : src) tot += parts.at(k).n;
        C3d m{};
        for (int j = 0; j < 3; j++) {
            double s = 0; for (int k : src) s += parts.at(k).avg[j] * (double)parts.at(k).n;
            m[j] = s / (double)tot;
        }
        return m;
    };
    auto mean_of = [&](const std::map<int, Measure>& parts) -> std::optional<C3d> {
        long tot; std::vector<int> src = src_of(parts, nullptr);
        C3d m = weighted(parts, src, tot);
        if (!tot) return std::nullopt;
        return m;
    };
    Test first = [](const C3d& c) { if (!wm_skin(c[0], c[1], c[2])) return false; double h = hsv_hue(c); return SKIN_HUE0 <= h && h < SKIN_HUE1; };
    std::optional<C3d> own = mean_of(measure(first));
    std::optional<C3d> face;
    {
        double acc[3] = { 0, 0, 0 }; long n = 0;
        for (int k : SKIN_KEEP) {
            uint32_t t = be16(d, 8 * k + 2), q = be16(d, 8 * k + 4);
            if (!t) continue;
            auto cs = colours(data(q));
            for (int i : tex_pixels(data(t)))
                if (i < (int)cs.size() && first({ (double)cs[i][0], (double)cs[i][1], (double)cs[i][2] })) {
                    for (int j = 0; j < 3; j++) acc[j] += cs[i][j];
                    n++;
                }
        }
        if (n >= FACE_PIX) face = C3d{ acc[0] / n, acc[1] / n, acc[2] / n };
    }
    bool from_face = false;
    std::optional<C3d> ref = face;
    if (!ref && skins.tone.count(who)) ref = skins.tone[who];
    if (ref && own && darker(*own, *ref)) { own = ref; from_face = true; }
    if (!own && skins.tone.count(who)) own = skins.tone[who];
    if (!own) own = mean_of(measure([](const C3d& c) { return wm_skin(c[0], c[1], c[2]); }));
    if (!own) {
        if (keep_source_hands) return d;
        throw NoSkin(who + ": no bare skin in any costume so far (its skin tone unknown)");
    }
    C3d o = *own;
    auto parts = measure([&](const C3d& c) { return wm_skin(c[0], c[1], c[2]) && near_skin(c, o); });
    std::vector<int> full;
    std::vector<int> src = src_of(parts, &full);
    std::optional<C3d> keep;
    if (rev_ported) {
        if (!skins.bare.count(who)) skins.bare[who] = std::set<int>(full.begin(), full.end());
        else {
            std::vector<int> bare;
            for (int k : skins.bare[who]) if (parts.count(k) && parts[k].frac >= 0.95) bare.push_back(k);
            if (!bare.empty()) src = bare;
            else if (skins.tone.count(who)) keep = skins.tone[who];
        }
    }
    long tot;
    C3d wmean = weighted(parts, src, tot);
    C3d have;
    if (keep) have = *keep;
    else if (tot) { have = wmean; if (!skins.tone.count(who)) skins.tone[who] = have; }
    else if (skins.tone.count(who) && face && far_(*face, skins.tone[who])) have = *face;
    else if (skins.tone.count(who)) have = skins.tone[who];
    else if (from_face) { have = o; skins.tone[who] = have; }
    else {
        if (keep_source_hands) return d;
        throw NoSkin(who + ": no bare skin in any costume so far (its skin tone unknown)");
    }
    if (keep_source_hands) return d;
    // the hands: the skin at his wrists (his forearms', parts 11 and 16, when they show enough of it), else his skin's
    auto wparts = measure([&](const C3d& c) { return deep_skin(c, o) && near_skin(c, o); });
    std::vector<int> fore;
    for (int k : { 11, 16 }) if (wparts.count(k) && wparts[k].n >= WRIST_PIX) fore.push_back(k);
    C3d target = have;
    if (!fore.empty()) {
        long n = 0; for (int k : fore) n += wparts[k].n;
        C3d wrist;
        for (int j = 0; j < 3; j++) { double s = 0; for (int k : fore) s += wparts[k].avg[j] * (double)wparts[k].n; wrist[j] = s / (double)n; }
        if (!far_(wrist, have)) target = wrist;
    }
    // hand_in_skin: No Mercy's hand picture in the palette row nearest the target, each colour times target / that row's mean
    const Bytes& pic = nm(kit.pic);
    std::vector<int> px = tex_pixels(pic);
    C3d means[8];
    for (int r = 0; r < 8; r++) {
        auto cs = colours(bake(nm(kit.pal), r));
        long s[3] = { 0, 0, 0 };
        for (int i : px) for (int j = 0; j < 3; j++) s[j] += cs.at(i)[j];
        for (int j = 0; j < 3; j++) means[r][j] = (double)s[j] / (double)px.size();
    }
    int row = 0; double best = 0;
    for (int r = 0; r < 8; r++) {
        double e = 0;
        for (int j = 0; j < 3; j++) { double x = means[r][j] - target[j]; e += x * x; }
        if (r == 0 || e < best) { best = e; row = r; }
    }
    C3d gain;
    for (int j = 0; j < 3; j++) gain[j] = target[j] / std::max(1.0, means[row][j]);
    Bytes pal = bake(nm(kit.pal), row);
    for (int i = 0; i < 16; i++) {
        uint32_t v = be16(pal, 2 * i);
        auto c = rgb5551(v);
        C3d x;
        for (int j = 0; j < 3; j++) x[j] = std::min(255.0, c[j] * gain[j]);
        put_be16(pal.data() + 2 * i, pack5551(x, v & 1));
    }
    auto [t, q] = pool.pair(pic, pal);
    for (auto& [k, mesh] : kit.mesh) { put_be16(d.data() + 8 * k, mesh); put_be16(d.data() + 8 * k + 2, t); put_be16(d.data() + 8 * k + 4, q); }
    put_be32(d.data() + SKEL_WM_FLAGS, be32(d, SKEL_WM_FLAGS) | SKEL_WM_NMHANDS);
    return d;
}

// ==== handlers\aki\handfit.py ================================================================================================
static int s8(int v) { return v > 127 ? v - 256 : v; }

// A mesh's vertices in model units (the stored values scaled and offset as
// the mesh header says).
static std::vector<std::array<int, 3>> mesh_verts(const Bytes& m) {
    int sc = (m[0] & 0x7F) + 1, nv = m[1] & 0x7F;
    int off[3] = { s8(m[4]) * 16, s8(m[5]) * 16, s8(m[6]) * 16 };
    std::vector<std::array<int, 3>> out;
    for (int j = 0; j < nv; j++) {
        std::array<int, 3> v;
        for (int q = 0; q < 3; q++) v[q] = (s8(m[8 + 8 * j + q]) + off[q]) * sc;
        out.push_back(v);
    }
    return out;
}

// Moves each palm so that it meets the end of its forearm, for models whose
// forearms came from another game's skeleton. Returns the adjusted
// descriptions.
std::vector<Bytes> fit_wrists(const std::vector<Bytes>& descs, Pool& pool, const RomFiles& nm) {
    static const int PAIRS[2][2] = { { 11, 9 }, { 16, 17 } };   // (forearm, palm): right, left
    static constexpr uint32_t SKEL_WM_REV = 0x80000000u;
    std::vector<Bytes> out;
    for (auto d : descs) {
        if (be32(d, SKEL_WM_FLAGS) & (SKEL_WM_NMHANDS | SKEL_WM_REV)) {
            for (auto& pr : PAIRS) {
                uint32_t fm = be16(d, 8 * pr[0]), pm = be16(d, 8 * pr[1]);
                if (!fm || !pm || !pool.ours(fm)) continue;
                Bytes fore = pool.get(fm);
                const Bytes& palm = pool.ours(pm) ? pool.get(pm) : nm(pm);
                auto vf = mesh_verts(fore), vp = mesh_verts(palm);
                if (vf.empty() || vp.empty()) continue;
                int g1 = fore[3] >> 4, g2 = fore[3] & 15;
                std::vector<int> idxs;
                if (g2 > 0 && g1 + g2 <= (int)vf.size()) {
                    for (int j = g1; j < g1 + g2; j++) idxs.push_back(j);
                } else {
                    int min_y = INT32_MAX;
                    for (auto& v : vf) min_y = std::min(min_y, v[1]);
                    for (int j = 0; j < (int)vf.size(); j++) if (vf[j][1] <= min_y + 2) idxs.push_back(j);
                }
                if (idxs.empty()) continue;
                int top_y = INT32_MIN;
                for (auto& v : vp) top_y = std::max(top_y, v[1]);
                std::vector<std::array<int, 3>> top, w;
                for (int j : idxs) w.push_back(vf[j]);
                for (auto& v : vp) if (v[1] >= top_y - 2) top.push_back(v);
                auto mean = [](const std::vector<std::array<int, 3>>& vs, int q) {
                    long long s = 0; for (auto& v : vs) s += v[q]; return (double)s / (double)vs.size();
                };
                int sc = (fore[0] & 0x7F) + 1;
                int dx = (int)py_round_int((mean(top, 0) - mean(w, 0)) / (double)sc) * sc;
                int dy = (int)py_round_int((mean(top, 1) - mean(w, 1)) / (double)sc) * sc;
                int dz = (int)py_round_int((mean(top, 2) - mean(w, 2)) / (double)sc) * sc;
                if (std::max({ std::abs(dx), std::abs(dy), std::abs(dz) }) < 1) continue;   // (MIN_GAP = 1)
                Bytes nw = fore;
                bool ok = dx % sc == 0 && dy % sc == 0 && dz % sc == 0;
                for (int j : idxs) {
                    if (!ok) break;
                    int o = 8 + 8 * j;
                    for (auto [qq, dv] : { std::pair<int, int>{ 0, dx }, std::pair<int, int>{ 1, dy }, std::pair<int, int>{ 2, dz } }) {
                        int v = s8(nw[o + qq]) + dv / sc;
                        if (v < -128 || v > 127) { ok = false; break; }
                        nw[o + qq] = (uint8_t)(v & 0xFF);
                    }
                }
                if (!ok) continue;
                put_be16(d.data() + 8 * pr[0], pool.one(nw));
            }
        }
        out.push_back(std::move(d));
    }
    return out;
}

// ==== tools\romrender\rr_model.py ==============================================================================================
namespace {
typedef long long i64;
// Integer division rounding toward minus infinity.
i64 fdiv(i64 a, i64 b) { i64 q = a / b; if ((a % b != 0) && ((a < 0) != (b < 0))) q--; return q; }
// Integer division rounded to nearest.
i64 rdiv(i64 a, i64 b) { return fdiv(2 * a + b, 2 * b); }
// Cosine in the renderer's fixed-point angle units (the sine a quarter turn
// on).
i64 icos(i64 a) { return rr::isin(a + 0x4000); }
// Degrees as 65536ths of a turn.
i64 deg(i64 d) { return rdiv(d * 65536, 360); }
// A vector scaled to length 65536 (fixed-point unit length).
std::array<i64, 3> norm16(const std::array<i64, 3>& v) {
    i64 n = rr::isqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    std::array<i64, 3> o;
    for (int k = 0; k < 3; k++) o[k] = v[k] >= 0 ? fdiv(v[k] * 65536, n) : -fdiv(-v[k] * 65536, n);
    return o;
}
// The cross product of two integer vectors.
std::array<i64, 3> cross(const std::array<i64, 3>& a, const std::array<i64, 3>& b) {
    return { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0] };
}
struct Pt { i64 x, y, z, s, t, nx, ny, nz; };
struct Part { int k; std::vector<Pt> pts; std::vector<std::array<int, 3>> tris; bool nrm; rr::Texture tex; };

// Makes a renderer texture from a game texture and its palette, using palette
// row "group" when it is above zero, with the texture's wrap and mirror
// flags.
rr::Texture texture_from_tex(const Bytes& tex, const Bytes& pal0, int group) {
    i64 w = tex[0] + 1, h = tex[1] + 1;
    Bytes pal = pal0;
    if (group > 0 && pal.size() >= (size_t)(0x20 * (group + 1))) std::memcpy(pal.data(), pal0.data() + 0x20 * group, 0x20);
    size_t n = pal.size() / 2;
    auto wrap_mode = [](int f) -> i64 { return (f & 2) ? 2 : ((f & 1) ? 1 : 0); };
    rr::Texture t{ w, h, wrap_mode(tex[4]), wrap_mode(tex[5]), {} };
    for (i64 i = 0; i < w * h; i++) {
        size_t k;
        if (tex[2] == 1) k = tex.at(8 + i);
        else { uint8_t b = tex.at(8 + (i >> 1)); k = (i & 1) == 0 ? (b >> 4) : (b & 15); }
        t.texels.push_back(k < n ? (uint16_t)((pal[2 * k] << 8) | pal[2 * k + 1]) : 0);
    }
    return t;
}

// Collects the drawable parts of a model description: each part's mesh,
// texture and palette, joined to its parent the way the model's skeleton
// says, and with the right palette row for parts that use one.
std::vector<Part> model_parts(const Bytes& desc, const FieldGetter& get) {
    bool wm = be32(desc, 0x268) == 0x574D324B;                 // (drawn_parts: joined WrestleMania 2000's way)
    std::vector<int> ks;
    if (wm) { for (int k = 1; k <= 20; k++) ks.push_back(k); ks.insert(ks.end(), { 25, 26, 27 }); }
    else { for (int k = 1; k < 20; k++) if (k != 4) ks.push_back(k); ks.insert(ks.end(), { 20, 21, 22, 23, 24, 25, 26, 27 }); }
    // group_rows: the parts that get palette row g over row 0
    std::set<int> grp; int g = desc[0x255];
    if (!(g >= 128 || g == 0)) {
        if (wm) { for (int k = 1; k < 20; k++) if (k != 4 && k != 5) grp.insert(k); }
        else { for (int k = 1; k < 25; k++) grp.insert(k); if (desc[0x254] & 2) grp.erase(20); }
    } else g = 0;
    std::vector<Part> out;
    for (int k : ks) {
        int o = part_offset(k);
        auto m = get(o);
        if (!m || m->size() < 8) continue;
        auto tex = get(o + 2), pal = get(o + 4);
        if (!tex || tex->empty() || !pal || pal->empty()) continue;
        const Bytes& M = *m;
        Part p; p.k = k;
        bool alt = M[0] & 0x80; int sc = (M[0] & 0x7F) + 1, nv = M[1] & 0x7F, nt = M[2];
        int off[3] = { s8(M[4]) * 16, s8(M[5]) * 16, s8(M[6]) * 16 };
        int hu = M[7] & 0xF0, hv = (M[7] << 4) & 0xF0;
        for (int i = 0; i < nv; i++) {
            int o2 = 8 + 8 * i;
            Pt q;
            q.x = (s8(M.at(o2)) + off[0]) * sc; q.y = (s8(M.at(o2 + 1)) + off[1]) * sc; q.z = (s8(M.at(o2 + 2)) + off[2]) * sc;
            if (alt) {
                q.s = ((i64)((M[o2 + 4] << 8) | M[o2 + 5]) << 5) + 8; q.t = ((i64)((M[o2 + 6] << 8) | M[o2 + 7]) << 5) + 8;
                q.nx = q.ny = q.nz = 0;
            } else {
                q.s = ((i64)(M[o2 + 3] + hu) << 5) + 8; q.t = ((i64)(M[o2 + 4] + hv) << 5) + 8;
                q.nx = s8(M[o2 + 5]); q.ny = s8(M[o2 + 6]); q.nz = s8(M[o2 + 7]);
            }
            p.pts.push_back(q);
        }
        int o3 = 8 + 8 * nv;
        for (int i = 0; i < nt; i++) p.tris.push_back({ M.at(o3 + 3 * i) & 0x7F, M.at(o3 + 3 * i + 1) & 0x7F, M.at(o3 + 3 * i + 2) & 0x7F });
        p.nrm = !alt;
        p.tex = texture_from_tex(*tex, *pal, grp.count(k) ? g : 0);
        out.push_back(std::move(p));
    }
    return out;
}

constexpr i64 AMBIENT = 150, DIFFUSE = 150, DIST = 600;

// The bounding box of the named parts. Returns false if none of them is
// present.
bool bounds(const std::vector<Part>& parts, std::initializer_list<int> ks, i64 b[6]) {
    bool any = false;
    for (auto& p : parts) {
        if (std::find(ks.begin(), ks.end(), p.k) == ks.end()) continue;
        for (auto& q : p.pts) {
            if (!any) { b[0] = b[1] = q.x; b[2] = b[3] = q.y; b[4] = b[5] = q.z; any = true; }
            else {
                b[0] = std::min(b[0], q.x); b[1] = std::max(b[1], q.x); b[2] = std::min(b[2], q.y);
                b[3] = std::max(b[3], q.y); b[4] = std::min(b[4], q.z); b[5] = std::max(b[5], q.z);
            }
        }
    }
    return any;
}
}  // namespace

const char* const PHOTO_HOW = "rendered by tools\\romrender (our renderer) from his model as this folder has it (costume 1): "
                              "head and shoulders, turned 15 degrees, lit from the left";

// Renders a wrestler's select-screen photo from his model with the software
// renderer: a three-quarter portrait framed on the head and shoulders, lit
// from over the camera's left shoulder, then reduced to 15 colours plus a
// clear one.
Bytes photo_from_model(const Bytes& desc, const FieldGetter& get) {
    std::vector<Part> parts = model_parts(desc, get);
    const i64 W = 64, H = 64, SS = 4;
    // portrait_camera(parts, 64, 64, deg(YAW = 15), 7, 4, 14)
    i64 face[6], head[6];
    if (!bounds(parts, { 5 }, face) && !bounds(parts, { 5, 20, 21 }, face)) fail("photo: the model has no head");
    if (!bounds(parts, { 5, 20, 21 }, head)) std::memcpy(head, face, sizeof head);
    i64 top = head[3], chin = face[2];
    i64 hh = std::max<i64>(1, top - chin);
    i64 win = fdiv(hh * 7, 4);
    i64 cx = fdiv(face[0] + face[1], 2), cz = fdiv(face[4] + face[5], 2);
    i64 cy = top + fdiv(win, 14) - fdiv(win, 2);
    i64 turn = deg(15), sn = rr::isin(turn), cs = icos(turn);
    std::array<i64, 3> eye{ cx + fdiv(DIST * sn, 65536), cy, cz + fdiv(DIST * cs, 65536) }, at{ cx, cy, cz };
    i64 focal16 = fdiv(H * 16 * DIST, win);
    // look_at
    rr::Camera cam;
    auto f = norm16({ at[0] - eye[0], at[1] - eye[1], at[2] - eye[2] });
    auto r = norm16(cross(f, { 0, 1, 0 }));
    auto u = cross(r, f);
    for (auto& c : u) c = c >= 0 ? (c >> 16) : -((-c) >> 16);
    for (int k = 0; k < 3; k++) { cam.eye[k] = eye[k]; cam.right[k] = r[k]; cam.up[k] = u[k]; cam.fwd[k] = f[k]; }
    cam.focal16 = focal16; cam.cx16 = W * 8; cam.cy16 = H * 8; cam.near8 = 8 * 256;
    // scene_of: the light from over the camera's left shoulder; each point's shade from its normal
    auto L = norm16({ -cam.right[0] * 10 + cam.up[0] * 12 - cam.fwd[0] * 13, -cam.right[1] * 10 + cam.up[1] * 12 - cam.fwd[1] * 13,
                      -cam.right[2] * 10 + cam.up[2] * 12 - cam.fwd[2] * 13 });
    std::vector<rr::Texture> texs;
    std::vector<rr::Tri> tris;
    for (auto& p : parts) {
        i64 ti = (i64)texs.size();
        texs.push_back(p.tex);
        std::vector<rr::Vtx> vs;
        for (auto& q : p.pts) {
            i64 sh = 200;
            if (p.nrm) {
                i64 nn = rr::isqrt(q.nx * q.nx + q.ny * q.ny + q.nz * q.nz);
                if (nn == 0) sh = AMBIENT + DIFFUSE / 2;
                else {
                    i64 dd = q.nx * L[0] + q.ny * L[1] + q.nz * L[2];
                    sh = dd <= 0 ? AMBIENT : AMBIENT + fdiv(DIFFUSE * dd, nn * 65536);
                }
            }
            vs.push_back({ q.x, q.y, q.z, q.s, q.t, sh, sh, sh });
        }
        for (auto& t : p.tris)
            if (t[0] < (int)vs.size() && t[1] < (int)vs.size() && t[2] < (int)vs.size())
                tris.push_back(rr::Tri{ ti, 1 /* CULL_BACK */, { vs[t[0]], vs[t[1]], vs[t[2]] } });
    }
    const i64 bg[4] = { 0, 0, 0, 0 };
    std::vector<uint8_t> px = rr::render(texs, tris, cam, bg, W, H, SS);
    // photo_bin: 15 colours by median cut in RGB555 over the opaque pixels, colour 0 clear
    std::vector<rr::C3> cols; std::vector<size_t> opaque;
    for (size_t i = 0; i < (size_t)(W * H); i++)
        if (px[4 * i + 3]) {
            opaque.push_back(i);
            cols.push_back({ rdiv(px[4 * i] * 31, 255), rdiv(px[4 * i + 1] * 31, 255), rdiv(px[4 * i + 2] * 31, 255) });
        }
    std::vector<rr::C3> pal; std::vector<i64> idx;
    rr::quantise(cols, 15, pal, idx);
    std::vector<int> ci(W * H, 0);
    for (size_t j = 0; j < opaque.size(); j++) ci[opaque[j]] = (int)idx[j] + 1;
    Bytes out(32 + 2048, 0);
    for (size_t i = 0; i < pal.size() && i < 15; i++)
        put_be16(out.data() + 2 * (i + 1), (uint32_t)((pal[i][0] << 11) | (pal[i][1] << 6) | (pal[i][2] << 1) | 1));
    for (size_t i = 0; i < ci.size(); i += 2) out[32 + i / 2] = (uint8_t)((ci[i] << 4) | ci[i + 1]);
    return out;
}

// Renders the photo for a model whose files are in the pool or in No Mercy's
// own ROM.
Bytes photo_from_pool(const Bytes& desc, const Pool& pool, const RomFiles& nm) {
    return photo_from_model(desc, [&](int o) -> std::optional<Bytes> {
        uint32_t v = be16(desc, o);
        if (!v) return std::nullopt;
        if (pool.ours(v)) return pool.get(v);
        const Bytes* b = nm.get(v);
        if (!b) return std::nullopt;
        return *b;
    });
}

// ==== Python number forms ======================================================================================================
long long py_round_int(double x) { return (long long)std::nearbyint(x); }   // (the default rounding: to nearest, ties to even)

// Rounds to nd decimal places exactly as Python's round() does: on the exact
// decimal value of the double, ties to even.
double py_round(double x, int nd) {
    // CPython's float round(x, n): the exact decimal value rounded to n places, ties to even, read back. The C runtime's
    // printf gives the exact digits of the double (it has at most 1074 of them; 40 places are past any tie these values have
    // ... checked: a tie needs x * 10^n + 0.5 to be a whole number, and the digits below are exact either way).
    if (!std::isfinite(x)) return x;
    char buf[512];
    snprintf(buf, sizeof buf, "%.60f", std::fabs(x));
    std::string s = buf;
    size_t dot = s.find('.');
    std::string ip = s.substr(0, dot), fp = s.substr(dot + 1);
    std::string keep = ip + fp.substr(0, nd), rest = fp.substr(nd);
    bool up;
    if (rest[0] > '5') up = true;
    else if (rest[0] < '5') up = false;
    else {
        bool more = rest.find_first_not_of('0', 1) != std::string::npos;
        up = more || ((keep.back() - '0') & 1);
    }
    if (up) {
        int i = (int)keep.size() - 1;
        while (i >= 0 && keep[i] == '9') keep[i--] = '0';
        if (i >= 0) keep[i]++; else keep.insert(keep.begin(), '1');
    }
    std::string num = keep.substr(0, keep.size() - nd) + "." + keep.substr(keep.size() - nd);
    double v = std::strtod(num.c_str(), nullptr);
    return x < 0 ? -v : v;
}

}  // namespace ri
