// [wwe13crowd 2026-11-30] See wwe13_crowd.h. Each step is tools/wwe13/crowd_fill.py's, in the same order with the same
// arithmetic, so the file comes out the same bytes; the addresses are WWE '13's (main.dol, USA) that each step ports.
#include "wwe13_crowd.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <utility>
#include "wwe13_arena.h"

namespace wwe13_crowd {

namespace {

using Bytes = std::vector<uint8_t>;

// ---- the Wii CPU's arithmetic ----------------------------------------------------------------------------------------
// (Every value is a single held in a double, as in the CPU's registers. A product of two singles is exact in a double, so
//  "a*c rounded once" is the double product rounded to single; an fmadds is the exact a*c+b rounded to double, then to single,
//  as the emulator computes it: the product exact, the sum rounded once in the double.)
double f32(double x) { return double(float(x)); }
// A fused multiply-add rounded to single precision, as the console's
// processor does it.
double fma32(double a, double c, double b) { return f32(a * c + b); }
// Rounds a double's mantissa to 25 bits, which is what the console's
// processor does to the second operand of a single-precision multiply.
double force25(double x) {           // the C operand of a single-precision multiply: its mantissa rounded to 25 bits (Gekko)
    uint64_t i;
    std::memcpy(&i, &x, 8);
    // Clear the low 27 bits, rounding up when the highest of them was set.
    i = (i & 0xFFFFFFFFF8000000ull) + (i & 0x8000000ull);
    std::memcpy(&x, &i, 8);
    return x;
}
// A single-precision multiply as the console's processor does it, including
// its rounding of the second operand.
double fmuls(double a, double c) { return f32(a * force25(c)); }

// frsqrte: the hardware's estimate (a base and a step per 1/16 of the mantissa range, two ranges by the exponent's low bit)
const int32_t RSQ[32][2] = {
    { 0x1a7e800, -0x568 }, { 0x17cb800, -0x4f3 }, { 0x1552800, -0x48d }, { 0x130c000, -0x435 },
    { 0x10f2000, -0x3e7 }, { 0x0eff000, -0x3a2 }, { 0x0d2e000, -0x365 }, { 0x0b7c000, -0x32e },
    { 0x09e5000, -0x2fc }, { 0x0867000, -0x2d0 }, { 0x06ff000, -0x2a8 }, { 0x05ab800, -0x283 },
    { 0x046a000, -0x261 }, { 0x0339800, -0x243 }, { 0x0218800, -0x226 }, { 0x0105800, -0x20b },
    { 0x3ffa000, -0x7a4 }, { 0x3c29000, -0x700 }, { 0x38aa000, -0x670 }, { 0x3572000, -0x5f2 },
    { 0x3279000, -0x584 }, { 0x2fb7000, -0x524 }, { 0x2d26000, -0x4cc }, { 0x2ac0000, -0x47e },
    { 0x2881000, -0x43a }, { 0x2665000, -0x3fa }, { 0x2468000, -0x3c2 }, { 0x2287000, -0x38e },
    { 0x20c1000, -0x35e }, { 0x1f12000, -0x332 }, { 0x1d79000, -0x30a }, { 0x1bf4000, -0x2e6 } };
// The console processor's reciprocal square root estimate, reproduced from
// its lookup table so results match the original bit for bit. Only positive
// normal numbers are handled, which is all the loader ever asks for.
double frsqrte(double v) {           // (positive normal numbers only: the loader never asks for others)
    uint64_t i;
    std::memcpy(&i, &v, 8);
    const uint64_t man = i & ((1ull << 52) - 1);
    uint64_t exp = i & (0x7FFull << 52);
    const uint64_t lsb = exp & (1ull << 52);
    // (0x3FF << 52) - ((exp - (0x3FE << 52)) // 2): the difference taken signed, halved toward minus infinity
    const int64_t d = int64_t(exp) - int64_t(0x3FEull << 52);
    const int64_t half = d >= 0 ? d / 2 : -((-d + 1) / 2);
    exp = uint64_t(int64_t(0x3FFull << 52) - half) & (0x7FFull << 52);
    const uint64_t k = (lsb | man) >> 37;
    const int64_t base = RSQ[k / 2048][0], dec = RSQ[k / 2048][1];
    const uint64_t out = exp | (uint64_t(base + dec * int64_t(k % 2048)) << 26);
    double r;
    std::memcpy(&r, &out, 8);
    return r;
}
// A float truncated towards zero to an integer.
int trunc_i(double x) { return int(x); }                 // fctiwz (the loader's values are in range)
// An integer as a single-precision float.
double i2f(int i) { return f32(double(i)); }

using V3 = std::array<double, 3>;

// ---- the game's helpers ------------------------------------------------------------------------------------------------
double rsq_step(double x, double e, double half, double three) {    // one Newton step: e' = (3 - e*e*x) * (e * 0.5)
    const double e2 = fmuls(e, e), h = fmuls(e, half);
    const double t = f32(-(e2 * x - three));                            // fnmsubs
    return fmuls(t, h);
}
// The game's own square root (reciprocal square root estimate and one
// refinement step), reproduced exactly.
double sqrt_g(const Constants& k, double x) {                         // 806CE0FC
    if (x == double(k.one)) return x;
    if (!(x > 0)) return 0.0;
    return fmuls(x, rsq_step(x, frsqrte(x), k.rs_half, k.rs_three));
}
// The distance between two points, computed in the game's order of
// operations.
double dist(const Constants& k, const V3& a, const V3& b) {           // 806CC7B4
    const double dy = f32(a[1] - b[1]), dx = f32(a[0] - b[0]), dz = f32(a[2] - b[2]);
    const double s = fma32(dz, dz, fma32(dx, dx, fmuls(dy, dy)));
    return sqrt_g(k, s);
}
// The difference of two vectors, each component rounded to single precision.
V3 sub(const V3& a, const V3& b) { return { f32(a[0] - b[0]), f32(a[1] - b[1]), f32(a[2] - b[2]) }; }
// The sum of two vectors, each component rounded to single precision.
V3 add(const V3& a, const V3& b) { return { f32(a[0] + b[0]), f32(a[1] + b[1]), f32(a[2] + b[2]) }; }
// A vector multiplied by a number, in single precision.
V3 scale(const V3& a, double s) { return { fmuls(a[0], s), fmuls(a[1], s), fmuls(a[2], s) }; }
// A vector scaled to unit length the game's way; a zero vector stays zero.
V3 normalise(const Constants& k, const V3& v) {                       // 80008678
    const double x = v[0], y = v[1], z = v[2];
    if (!(fma32(z, z, fma32(x, x, fmuls(y, y))) > 0)) return { 0.0, 0.0, 0.0 };
    const double s2 = f32(fma32(z, z, fmuls(x, x)) + fmuls(y, y));
    const double e = rsq_step(s2, frsqrte(s2), k.nz_half, k.nz_three);
    return { fmuls(x, e), fmuls(y, e), fmuls(z, e) };
}
// The length of a vector the game's way.
double length(const Constants& k, const V3& v) {                      // 80022F70
    const double x = v[0], y = v[1], z = v[2];
    const double s = f32(fma32(z, z, fmuls(x, x)) + fmuls(y, y));
    if (s == 0) return s;
    return fmuls(s, rsq_step(s, frsqrte(s), k.ln_half, k.ln_three));
}
// The game's own atan2, by table, giving the angle in 256ths of a turn.
double atan2_256(const Constants& k, double y, double x) {           // 80778950: atan2 in 1/256 turns, by its 33-entry table
    if (x == 0 && y == 0) return 0.0;
    bool sub_; double n, d, base;
    if (x >= 0) {
        if (y >= 0) { if (x >= y) { sub_ = false; n = y; d = x; base = 0.0; } else { sub_ = true; n = x; d = y; base = k.at64; } }
        else { y = -y; if (x >= y) { sub_ = true; n = y; d = x; base = 0.0; } else { sub_ = false; n = x; d = y; base = -double(k.at64); } }
    } else {
        x = -x;
        if (y >= 0) { if (x >= y) { sub_ = true; n = y; d = x; base = k.at128; } else { sub_ = false; n = x; d = y; base = k.at64; } }
        else { y = -y; if (x >= y) { sub_ = false; n = y; d = x; base = -double(k.at128); } else { sub_ = true; n = x; d = y; base = -double(k.at64); } }
    }
    const double t = fmuls(f32(n / d), k.at32);
    int i = trunc_i(t);                                                // psq_st as u16 (GQR3): truncated, clamped
    if (i < 0) i = 0;
    if (i > 65535) i = 65535;
    const double fr = f32(t - double(i));
    const double v = f32(double(k.atan[i][0]) + fmuls(fr, k.atan[i][1]));
    return sub_ ? f32(base - v) : f32(base + v);
}

// ---- main.dol -------------------------------------------------------------------------------------------------------------
struct Dol {
    const Bytes& d;
    uint32_t off[18], addr[18], size[18];
    explicit Dol(const Bytes& b) : d(b) {
        for (int i = 0; i < 18; i++) { off[i] = be(4 * i); addr[i] = be(0x48 + 4 * i); size[i] = be(0x90 + 4 * i); }
    }
    uint32_t be(size_t p) const { return p + 4 <= d.size() ? uint32_t(d[p]) << 24 | uint32_t(d[p + 1]) << 16 | uint32_t(d[p + 2]) << 8 | d[p + 3] : 0; }
    const uint8_t* at(uint32_t a, uint32_t n) const {
        for (int i = 0; i < 18; i++)
            if (size[i] && addr[i] <= a && a + n <= addr[i] + size[i] && size_t(off[i]) + (a - addr[i]) + n <= d.size()) return d.data() + off[i] + (a - addr[i]);
        return nullptr;
    }
};
// Reads a big-endian float from the game's program at an address. Returns
// false if the address isn't in it.
bool fl(const Dol& dol, uint32_t a, float& v) {
    const uint8_t* p = dol.at(a, 4);
    if (!p) return false;
    const uint32_t u = uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
    std::memcpy(&v, &u, 4);
    return true;
}
// Reads the immediate value of a "load immediate" instruction at an address
// in the game's program. Returns false if the instruction there is something
// else.
bool li(const Dol& dol, uint32_t a, int& v) {                          // the immediate of "li rD, imm" (addi rD, 0, imm) at a
    const uint8_t* p = dol.at(a, 4);
    if (!p) return false;
    const uint32_t w = uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
    if (w >> 26 != 14 || ((w >> 16) & 31)) return false;
    v = int16_t(uint16_t(w & 0xFFFF));
    return true;
}

// the stand quads: text, 12 numbers a row (4 corners of x, z, height), ';' starts a comment, a blank line between blocks
bool quad_rows(const Bytes& text, std::vector<std::array<double, 12>>& rows, std::string& why) {
    size_t at = 0;
    while (at < text.size()) {
        size_t end = at;
        while (end < text.size() && text[end] != '\n') end++;
        std::string line(reinterpret_cast<const char*>(text.data() + at), end - at);
        at = end + 1;
        const size_t semi = line.find(';');
        if (semi != std::string::npos) line.resize(semi);
        std::vector<std::string> t;
        std::string cur;
        for (char c : line) {
            if (c == ' ' || c == '\t' || c == '\r' || c == '\v' || c == '\f') { if (!cur.empty()) { t.push_back(cur); cur.clear(); } }
            else cur += c;
        }
        if (!cur.empty()) t.push_back(cur);
        if (t.empty()) continue;
        if (t.size() != 12) { why = "a stand quad row of " + std::to_string(t.size()) + " numbers"; return false; }
        std::array<double, 12> r;
        for (int i = 0; i < 12; i++) {
            char* e = nullptr;
            const double v = std::strtod(t[size_t(i)].c_str(), &e);   // (correctly rounded, as Python's float())
            if (!e || *e) { why = "a stand quad number \"" + t[size_t(i)] + "\""; return false; }
            r[size_t(i)] = f32(v);
        }
        rows.push_back(r);
    }
    return true;
}

// How brightly a crowd member is shaded: between the near and far values, by
// how far he is between the near and far distances.
int shade_of(const Constants& k, const Member& m) {                   // 80102648 -> 801024C4 (a stage of type 0x14: full white,
    const double lo = i2f(k.shade[0]), hi = i2f(k.shade[1]);          //  not these arenas)
    const int vn = trunc_i(fmuls(k.c255, fmuls(k.pct, i2f(k.shade[2]))));
    const int vf = trunc_i(fmuls(k.c255, fmuls(k.pct, i2f(k.shade[3]))));
    double d = length(k, { m.x, m.y, m.z });
    if (d < lo) d = lo;
    else if (d > hi) d = hi;
    const double t = f32(-(f32(d - lo) * f32(double(k.one) / f32(hi - lo)) - double(k.one)));
    return vf + trunc_i(fmuls(t, i2f(vn - vf)));
}

// Appends a 32-bit value, least significant byte first.
void put32(Bytes& o, uint32_t v) { for (int i = 0; i < 4; i++) o.push_back(uint8_t(v >> (8 * i))); }
// Appends a 32-bit float.
void putf(Bytes& o, float f) { uint32_t u; std::memcpy(&u, &f, 4); put32(o, u); }

}  // namespace

// Reads every constant and table the crowd code uses from the game's program
// (main.dol), at their known addresses, and checks them. why says so when the
// program isn't the expected one.
bool read_constants(const Bytes& b, Constants& k, std::string& why) {
    const Dol dol(b);
    const uint8_t* j = dol.at(0x80862E30, 256);
    if (!j) { why = "main.dol has no crowd tables (not WWE '13 USA?)"; return false; }
    std::memcpy(k.jitter, j, 256);
    bool ok = true;
    for (int i = 0; i < 33 && ok; i++) ok = fl(dol, 0x808D7668 + 8 * i, k.atan[i][0]) && fl(dol, 0x808D766C + 8 * i, k.atan[i][1]);
    float s[27] = {};
    for (int i = 0; i < 27 && ok; i++) ok = fl(dol, 0x808E5AB0 + 4 * i, s[i]);
    if (!ok) { why = "main.dol has no crowd tables (not WWE '13 USA?)"; return false; }
    k.sp0[0] = s[0]; k.sp0[1] = s[1]; k.sp_add[0] = s[3]; k.sp_add[1] = s[4];
    for (int i = 0; i < 9; i++) k.L0[i] = s[5 + i];
    for (int i = 0; i < 12; i++) k.L1[i] = s[14 + i];
    const std::pair<float*, uint32_t> fs[] = {
        { &k.ten, 0x808EB32C }, { &k.quad_unit, 0x808EC7FC }, { &k.one, 0x808EC7D8 }, { &k.half, 0x808EC7E8 }, { &k.j_mul, 0x808EC800 },
        { &k.j_sub, 0x808EC804 }, { &k.stagger, 0x808EC808 }, { &k.quarter, 0x808ECA04 }, { &k.twopi, 0x808EB40C },
        { &k.ang_unit, 0x808EB414 }, { &k.turn256, 0x808F2918 }, { &k.at32, 0x808F364C }, { &k.at64, 0x808F3650 },
        { &k.at128, 0x808F365C }, { &k.rs_half, 0x808F3638 }, { &k.rs_three, 0x808F363C }, { &k.nz_half, 0x808EB2D0 },
        { &k.nz_three, 0x808EB2D8 }, { &k.ln_half, 0x808EB4B8 }, { &k.ln_three, 0x808EB4BC }, { &k.pct, 0x808EC7D4 }, { &k.c255, 0x808EC7D0 } };
    for (const auto& [p, a] : fs) ok = ok && fl(dol, a, *p);
    // (step 4: 80104C60's facing -- 806CC880's quarter turn (r2 - 0x9B0), 8000F3BC's pi, 2 pi, -pi (r2 - 0x7F94 ..))
    ok = ok && fl(dol, 0x808F28F0, k.face_q) && fl(dol, 0x808EB30C, k.wrap_pi) && fl(dol, 0x808EB310, k.wrap_2pi) && fl(dol, 0x808EB314, k.wrap_npi);
    for (int i = 0; i < 4 && ok; i++) ok = li(dol, 0x8010264C + 4 * uint32_t(i), k.shade[i]);
    if (!ok) { why = "main.dol isn't the expected program (WWE '13 USA)"; return false; }
    return true;
}

// Turns the next six groups of the crowd to face a point, moving the cursor
// on; after the last group it starts again from the first. This spreads the
// work over several updates, as the game does.
void face(const Constants& k, std::vector<std::vector<Member>>& groups, int& cursor, const double p[3]) {
    const int first = cursor;
    int last = first + 6;                                               // (80104D90: six groups an update; past the last, back to 0)
    if (last > GROUPS) { cursor = 0; last = GROUPS; }
    else cursor = last;
    for (int g = first; g < last && g < int(groups.size()); g++)
        for (Member& m : groups[size_t(g)]) {
            if (m.word & 0x80000000u) continue;                          // (culled by the last draw)
            const uint32_t v = facing(k, m, p);
            m.word = ((v << 19) & 0xFF000000u) | (m.word & 0x00FFFFFFu);
        }
}

// The direction, in 4096ths of a turn, in which a crowd member faces a point,
// computed step by step as the game does.
uint32_t facing(const Constants& k, const Member& m, const double p[3]) {
    const double dz = f32(double(p[2]) - m.z), dx = f32(double(p[0]) - m.x);       // 806CC880: the point less the member
    double a = fmuls(atan2_256(k, f32(-dz), dx), k.turn256);                       // 806CE084: the table atan2, in radians
    a = f32(double(k.face_q) + a);
    if (a > double(k.wrap_pi)) a = f32(a - double(k.wrap_2pi));                     // 8000F3BC
    else if (a < double(k.wrap_npi)) a = f32(a + double(k.wrap_2pi));
    return uint32_t(trunc_i(fmuls(f32(double(k.twopi) + a), k.ang_unit))) & 0xFFF;  // 800167D8
}

// The public form of shade_of().
int shade(const Constants& k, const Member& m) { return shade_of(k, m); }

// Reads a float from the game's program at an address.
bool dol_float(const Bytes& b, uint32_t addr, float& v) { return fl(Dol(b), addr, v); }
// Copies n bytes of the game's program from an address. Returns false if they
// aren't all there.
bool dol_bytes(const Bytes& b, uint32_t addr, size_t n, Bytes& out) {
    const Dol dol(b);
    const uint8_t* p = dol.at(addr, uint32_t(n));
    if (!p) return false;
    out.assign(p, p + n);
    return true;
}

// Finds a numbered part inside a stage of the arena pack, looking inside
// nested containers and unpacking compressed ones. why says so when the stage
// has no such part.
bool nested_part(const Bytes& bg, const std::string& stage, uint32_t want, Bytes& out, std::string& why) {
    bool found = false;
    auto unpack = [](const Bytes& raw) {
        if (raw.size() >= 4 && !std::memcmp(raw.data(), "BPE ", 4)) { Bytes d; if (!wwe13_arena::bpe_unpack(raw.data(), raw.size(), d)) d.clear(); return d; }
        return raw;
    };
    for (const auto& [off, size] : wwe13_arena::pack_entries(bg, "STG", stage)) {
        if (off >= bg.size()) continue;
        const Bytes st(bg.begin() + off, bg.begin() + std::min(bg.size(), off + size));
        for (const auto& [id, raw] : wwe13_arena::pach_parts(st)) {
            const Bytes d = unpack(raw);
            if (d.size() < 4 || std::memcmp(d.data(), "PACH", 4)) continue;
            for (const auto& [j, r2] : wwe13_arena::pach_parts(d))
                if (j == want) { out = unpack(r2); found = true; }
        }
    }
    if (!found) { why = "stage " + stage + " has no part " + std::to_string(want); return false; }
    return true;
}

// The text part that lists a stand level's seat quads.
bool stand_quads(const Bytes& bg, const std::string& stage, int level, Bytes& text, std::string& why) {
    return nested_part(bg, stage, uint32_t(21201 + 2 * level), text, why);
}

// Fills a stand with crowd members from its seat quads: places a member on
// each seat with the game's own jitter and shuffle, works out each row's
// facing and each member's shade, and splits the members among the groups.
// Fails if there are more members than the stands hold.
bool fill(const Constants& k, const Bytes& quad_text, int level, uint8_t jitter_start, uint8_t shuffle_start, Grid& out, std::string& why) {
    std::vector<std::array<double, 12>> rows;
    if (!quad_rows(quad_text, rows, why)) return false;
    out = Grid{};
    out.level = level; out.jitter_start = jitter_start; out.shuffle_start = shuffle_start;
    uint32_t jc = jitter_start;
    auto T = [&](double v) { return fmuls(k.ten, v); };                       // 8000BD04: x10
    const double sw0 = fmuls(k.ten, k.sp0[0]), sd0 = fmuls(k.ten, k.sp0[1]);  // (80105FD8 at start-up)
    const double sw1 = f32(sw0 + fmuls(k.ten, k.sp_add[0])), sd1 = f32(sd0 + fmuls(k.ten, k.sp_add[1]));
    std::vector<Member> members;
    for (const auto& q : rows) {
        std::array<V3, 4> c;
        for (int i = 0; i < 4; i++) c[size_t(i)] = scale({ q[size_t(3 * i)], f32(-q[size_t(3 * i + 2)]), q[size_t(3 * i + 1)] }, k.quad_unit);   // (x, -height, z) x10
        const uint32_t sec = uint32_t(out.sections.size());
        // 80118B2C: the section's centre and its reach (to the first corner)
        const V3 s = add(add(add(c[0], c[1]), c[2]), c[3]);
        const V3 ctr = { fmuls(s[0], k.quarter), fmuls(s[1], k.quarter), fmuls(s[2], k.quarter) };
        out.sections.push_back({ float(ctr[0]), float(ctr[1]), float(ctr[2]), float(dist(k, ctr, c[0])) });
        // the row's facing: 806CC938 atan2(-dz, dx) -> radians -> 800167D8's 4096ths
        const double dz = f32(c[1][2] - c[0][2]), dx = f32(c[1][0] - c[0][0]);
        const double a = fmuls(atan2_256(k, -dz, dx), k.turn256);
        const uint32_t yaw = uint32_t(trunc_i(fmuls(f32(double(k.twopi) + a), k.ang_unit))) & 0xFFF;
        // (the word's section byte: WWE '13's stages have fewer than 256 quads; the far crowd's quads past 255 share 255 --
        //  the section is only WWE '13's per-section cull, which the graphics card does here)
        const uint32_t word = ((yaw << 19) & 0xFF000000u) | (std::min(sec, 255u) << 8);
        const double z2 = c[2][2], y2 = c[2][1];
        double sw, sd;
        if (level == 0) {
            const float* L = k.L0; sw = sw0; sd = sd0;
            if (!(z2 >= T(L[0]))) {
                sd = T(L[1]); sw = T(L[2]);
                if (!(y2 >= T(L[3]))) { sd = T(L[4]); sw = T(L[5]); }
            } else if (!(y2 >= T(L[6]))) { sd = T(L[7]); sw = T(L[8]); }
        } else {
            const float* L = k.L1; sw = sw1; sd = sd1;
            if (!(z2 >= T(L[0]))) {
                sd = T(L[1]); sw = T(L[2]);
                if (!(y2 >= T(L[3]))) { sd = T(L[4]); sw = T(L[5]); }
            } else {
                if (!(y2 >= T(L[6]))) { sd = T(L[7]); sw = T(L[8]); }
                if (!(y2 >= T(L[9]))) { sd = T(L[10]); sw = T(L[11]); }
            }
        }
        const V3 col = scale(normalise(k, sub(c[1], c[0])), sw);
        const V3 row = scale(normalise(k, sub(c[2], c[0])), sd);
        const int top = trunc_i(f32(double(k.one) + f32(dist(k, c[0], c[1]) / sw)));
        const int rows_n = trunc_i(f32(double(k.one) + f32(dist(k, c[0], c[2]) / sd)));
        const int bot = trunc_i(f32(double(k.one) + f32(dist(k, c[2], c[3]) / sw)));
        for (int r = 0; r < rows_n; r++) {
            V3 p = c[0];
            for (int i = 0; i < r; i++) p = add(p, row);
            const double a1 = f32(fmuls(i2f(top), i2f(rows_n - r)) / i2f(rows_n));
            const double a2 = f32(fmuls(i2f(bot), i2f(r)) / i2f(rows_n));
            const int n = trunc_i(f32(double(k.half) + f32(a1 + a2)));
            for (int i = 0; i < n; i++) {
                V3 m = p;
                p = add(p, col);
                const int R = k.jitter[jc & 0xFF];                             // 80103DA8
                jc++;
                const double jf = f32(double(k.j_mul) * i2f(R) - double(k.j_sub));   // fmsubs
                m = add(m, scale(col, jf));
                if (r & 1) m = add(m, scale(col, k.stagger));
                members.push_back({ float(m[0]), float(m[1]), float(m[2]), word });
            }
        }
    }
    // (WWE '13's buffer holds MAX_MEMBERS; with the far crowd's quads (step 7.2) the stands hold more -- a vector here)
    if (members.size() > size_t(MAX_MEMBERS_FAR)) { why = "more stand members than the stands hold"; return false; }
    out.total = uint32_t(members.size());
    // the split: member i * 18 + g into group g, its shade ORed into the word's low byte; the rest (total % 18) dropped
    const size_t per = members.size() / GROUPS;
    out.groups.assign(GROUPS, std::vector<Member>(per));
    for (size_t i = 0; i < per; i++)
        for (int g = 0; g < GROUPS; g++) {
            Member m = members[i * GROUPS + size_t(g)];
            m.word |= uint32_t(shade_of(k, m)) & 0xFF;
            out.groups[size_t(g)][i] = m;
        }
    // the shuffle: per index, 18 swaps between two groups by 80017F88
    uint32_t rc = shuffle_start;
    for (size_t i = 0; i < per; i++)
        for (int s = 0; s < GROUPS; s++) {
            const int a = k.jitter[rc & 0xFF] % GROUPS; rc++;
            const int b = k.jitter[rc & 0xFF] % GROUPS; rc++;
            std::swap(out.groups[size_t(a)][i], out.groups[size_t(b)][i]);
        }
    return true;
}

// Dense bilinear stadium stand fill: tightens Wii-throttled horizontal/row spacing and interpolates
// row endpoints linearly between (c[0]->c[2]) and (c[1]->c[3]) so trapezoidal/curved stand sections
// pack cleanly edge-to-edge without dead-space wedges.
bool fill_dense(const Constants& k, const Bytes& quad_text, uint8_t jitter_start, uint8_t shuffle_start, Grid& out, std::string& why, bool skip_floor_quads) {
    std::vector<std::array<double, 12>> rows;
    if (!quad_rows(quad_text, rows, why)) return false;
    out = Grid{};
    out.level = 0; out.jitter_start = jitter_start; out.shuffle_start = shuffle_start;
    uint32_t jc = jitter_start;
    auto T = [&](double v) { return fmuls(k.ten, v); };
    const double sw0 = fmuls(k.ten, k.sp0[0]), sd0 = fmuls(k.ten, k.sp0[1]);
    std::vector<Member> members;
    members.reserve(14000);

    for (const auto& q : rows) {
        std::array<V3, 4> c;
        for (int i = 0; i < 4; i++) c[size_t(i)] = scale({ q[size_t(3 * i)], f32(-q[size_t(3 * i + 2)]), q[size_t(3 * i + 1)] }, k.quad_unit);
        if (skip_floor_quads && std::fabs(c[0][1]) < 5.0 && std::fabs(c[1][1]) < 5.0 && std::fabs(c[2][1]) < 5.0 && std::fabs(c[3][1]) < 5.0) {
            continue;
        }
        const uint32_t sec = uint32_t(out.sections.size());
        const V3 s = add(add(add(c[0], c[1]), c[2]), c[3]);
        const V3 ctr = { fmuls(s[0], k.quarter), fmuls(s[1], k.quarter), fmuls(s[2], k.quarter) };
        out.sections.push_back({ float(ctr[0]), float(ctr[1]), float(ctr[2]), float(dist(k, ctr, c[0])) });

        // Start from WWE '13's level-0 spacing, then tighten Wii-throttled upper/far spacing to realistic packed stadium density.
        const double z2 = c[2][2], y2 = c[2][1];
        const float* L = k.L0;
        double sw = sw0, sd = sd0;
        if (!(z2 >= T(L[0]))) {
            sd = T(L[1]); sw = T(L[2]);
            if (!(y2 >= T(L[3]))) { sd = T(L[4]); sw = T(L[5]); }
        } else if (!(y2 >= T(L[6]))) { sd = T(L[7]); sw = T(L[8]); }
        // Expand shoulder-to-shoulder seat width by +15% over dense pack so fans have natural lateral breathing room.
        sw = std::clamp(sw * 0.90, 55.0, 76.0);
        sd = std::clamp(sd * 0.84, 70.0, 98.0);

        const double left_len = dist(k, c[0], c[2]);
        const double right_len = dist(k, c[1], c[3]);
        const double depth_len = 0.5 * (left_len + right_len);
        const bool is_elevated = (std::fabs(c[0][1]) > 15.0 || std::fabs(c[1][1]) > 15.0 ||
                                  std::fabs(c[2][1]) > 15.0 || std::fabs(c[3][1]) > 15.0);
        // Pull elevated stand seats safely inside each quad's back wall (c[0]..c[1]), front ledge
        // (c[2]..c[3]), and lateral section borders so fans never sit flush against divider walls
        // or hang over balcony/riser edges.
        double t0 = 0.0, t1 = 1.0;
        if (is_elevated) {
            const double d_left_xz = std::hypot(c[2][0] - c[0][0], c[2][2] - c[0][2]);
            const double d_right_xz = std::hypot(c[3][0] - c[1][0], c[3][2] - c[1][2]);
            const double depth_xz = std::max(1.0, 0.5 * (d_left_xz + d_right_xz));
            t0 = std::min(0.40, 48.0 / depth_xz);
            t1 = std::max(t0, 1.0 - std::min(0.40, 44.0 / depth_xz));
        }
        const double eff_depth = depth_len * std::max(0.0, t1 - t0);
        const int rows_n = std::max(1, int(std::floor(eff_depth / sd + 1.0)));

        for (int r = 0; r < rows_n; r++) {
            const double tr = (rows_n > 1) ? (t0 + (t1 - t0) * (double(r) / double(rows_n - 1))) : (0.5 * (t0 + t1));
            const V3 Lpt = { c[0][0] + (c[2][0] - c[0][0]) * tr, c[0][1] + (c[2][1] - c[0][1]) * tr, c[0][2] + (c[2][2] - c[0][2]) * tr };
            const V3 Rpt = { c[1][0] + (c[3][0] - c[1][0]) * tr, c[1][1] + (c[3][1] - c[1][1]) * tr, c[1][2] + (c[3][2] - c[1][2]) * tr };
            const double row_w = dist(k, Lpt, Rpt);
            const double u_pad = is_elevated ? std::min(0.35, 32.0 / std::max(1.0, row_w)) : 0.02;
            const double u0 = u_pad, u1 = std::max(u0, 1.0 - u_pad);
            const double eff_w = row_w * std::max(0.0, u1 - u0);
            const int n = std::max(1, int(std::floor(eff_w / sw + 0.85)));
            for (int i = 0; i < n; i++) {
                if (members.size() >= size_t(MAX_MEMBERS_DENSE)) break;
                const int R = k.jitter[jc & 0xFF];
                jc++;
                // Subtle natural lateral jitter + half-stagger on odd rows, clamped cleanly inside [u0, u1].
                const double jitter_u = (double(R) / 255.0 - 0.5) * 0.24;
                const double stag = (r & 1) ? 0.35 : 0.0;
                double frac = (double(i) + 0.5 + jitter_u + stag) / double(n);
                frac = std::clamp(frac, 0.0, 1.0);
                const double u = u0 + (u1 - u0) * frac;
                const float mx = float(Lpt[0] + (Rpt[0] - Lpt[0]) * u);
                const float my = float(Lpt[1] + (Rpt[1] - Lpt[1]) * u);
                const float mz = float(Lpt[2] + (Rpt[2] - Lpt[2]) * u);
                // Store section & initial ring-facing yaw in word; shade ORed below.
                const double ring_pt[3] = { 0.0, double(my), 0.0 };
                Member tmp{ mx, my, mz, 0u };
                const uint32_t yaw12 = facing(k, tmp, ring_pt);
                const uint32_t word = ((yaw12 << 19) & 0x7F000000u) | (std::min(sec, 255u) << 8);
                members.push_back({ mx, my, mz, word });
            }
            if (members.size() >= size_t(MAX_MEMBERS_DENSE)) break;
        }
        if (members.size() >= size_t(MAX_MEMBERS_DENSE)) break;
    }

    out.total = uint32_t(members.size());
    const size_t per = members.size() / GROUPS;
    out.groups.assign(GROUPS, std::vector<Member>(per));
    for (size_t i = 0; i < per; i++)
        for (int g = 0; g < GROUPS; g++) {
            Member m = members[i * GROUPS + size_t(g)];
            m.word |= uint32_t(shade_of(k, m)) & 0xFF;
            out.groups[size_t(g)][i] = m;
        }
    uint32_t rc = shuffle_start;
    for (size_t i = 0; i < per; i++)
        for (int s = 0; s < GROUPS; s++) {
            const int a = k.jitter[rc & 0xFF] % GROUPS; rc++;
            const int b = k.jitter[rc & 0xFF] % GROUPS; rc++;
            std::swap(out.groups[size_t(a)][i], out.groups[size_t(b)][i]);
        }
    return true;
}

// Writes a filled stand as a "W13C" file.
Bytes write_w13c(const Grid& g) {
    Bytes o = { 'W', '1', '3', 'C' };
    const size_t per = g.groups.empty() ? 0 : g.groups[0].size();
    for (uint32_t v : { 1u, uint32_t(g.level), uint32_t(g.groups.size()), uint32_t(per), uint32_t(g.sections.size()), g.total,
                        uint32_t(g.jitter_start), uint32_t(g.shuffle_start) })
        put32(o, v);
    for (const Section& s : g.sections) { putf(o, s.cx); putf(o, s.cy); putf(o, s.cz); putf(o, s.radius); }
    for (const auto& grp : g.groups)
        for (const Member& m : grp) { putf(o, m.x); putf(o, m.y); putf(o, m.z); put32(o, m.word); }
    return o;
}

// Makes a stand's crowd file from the game's program and the arena pack in
// one step: reads the constants, finds the level's quads, fills the grid and
// writes it. Optionally reports how many members it holds.
bool make_grid_file(const Bytes& dol, const Bytes& bg, const std::string& stage, int level, uint8_t jitter_start, uint8_t shuffle_start,
                    Bytes& out, std::string& why, size_t* members) {
    Constants k;
    Bytes text;
    Grid g;
    if (!read_constants(dol, k, why) || !stand_quads(bg, stage, level, text, why) || !fill(k, text, level, jitter_start, shuffle_start, g, why))
        return false;
    out = write_w13c(g);
    if (members) *members = g.groups.size() * (g.groups.empty() ? 0 : g.groups[0].size());
    return true;
}

}  // namespace wwe13_crowd
