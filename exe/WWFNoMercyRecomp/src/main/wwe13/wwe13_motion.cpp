// [wwe13crowd 2026-11-30] See wwe13_motion.h; each step is tools/wwe13/motion.py's, in the same order.
#include "wwe13_motion.h"

#include <cmath>
#include <cstring>
#include "wwe13_arena.h"

namespace wwe13_motion {

namespace {

using Bytes = std::vector<uint8_t>;

struct Dol {                                                           // (as wwe13_crowd's: the program's sections)
    const Bytes& d;
    uint32_t off[18], addr[18], size[18];
    explicit Dol(const Bytes& b) : d(b) {
        for (int i = 0; i < 18; i++) { off[i] = be(4 * size_t(i)); addr[i] = be(0x48 + 4 * size_t(i)); size[i] = be(0x90 + 4 * size_t(i)); }
    }
    uint32_t be(size_t p) const { return p + 4 <= d.size() ? uint32_t(d[p]) << 24 | uint32_t(d[p + 1]) << 16 | uint32_t(d[p + 2]) << 8 | d[p + 3] : 0; }
    const uint8_t* at(uint32_t a, uint32_t n) const {
        for (int i = 0; i < 18; i++)
            if (size[i] && addr[i] <= a && a + n <= addr[i] + size[i] && size_t(off[i]) + (a - addr[i]) + n <= d.size()) return d.data() + off[i] + (a - addr[i]);
        return nullptr;
    }
};
// Reads the immediate value of a "load immediate" instruction at an address
// in the game's program. Returns false if the instruction there is something
// else.
bool li(const Dol& dol, uint32_t a, int& v) {                          // the immediate of "li rD, imm" at a
    const uint8_t* p = dol.at(a, 4);
    if (!p) return false;
    const uint32_t w = uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
    if (w >> 26 != 14 || ((w >> 16) & 31)) return false;
    v = int16_t(uint16_t(w & 0xFFFF));
    return true;
}
// Reads a little-endian 32-bit value.
uint32_t le32(const Bytes& b, size_t p) { return uint32_t(b[p]) | uint32_t(b[p + 1]) << 8 | uint32_t(b[p + 2]) << 16 | uint32_t(b[p + 3]) << 24; }

// 8073DFF0: n bits of a little-endian bit stream at bit pos (three bytes read, as the game reads them).
uint32_t bits(const uint8_t* s, size_t len, uint32_t& pos, int n) {
    const size_t q = pos >> 3;
    const uint32_t w = (q < len ? s[q] : 0u) | (q + 1 < len ? uint32_t(s[q + 1]) : 0u) << 8 | (q + 2 < len ? uint32_t(s[q + 2]) : 0u) << 16;
    const uint32_t v = (w >> (pos & 7)) & ((1u << n) - 1);
    pos += uint32_t(n);
    return v;
}
// Unpacks an angle from a packed key value: shifted, offset, and kept to 16
// bits.
int angle(uint32_t v, int shift, int minus) { return int((v << shift) - uint32_t(minus)) & 0xFFFF; }

}  // namespace

// Reads from the game's program how the audience's motion keys are packed
// (which slots, their shifts and offsets), and checks that it is the layout
// this reader was written for.
bool audience_format(const Bytes& b, Format& f, std::string& why) {
    const Dol dol(b);
    const uint8_t* t = dol.at(0x808D5610, SLOTS);
    int w[3];
    if (!t || !li(dol, 0x8073D9E4, w[0]) || !li(dol, 0x8073D9E8, w[1]) || !li(dol, 0x8073D9EC, w[2])) {
        why = "main.dol has no motion tables (not WWE '13 USA?)";
        return false;
    }
    // 8073D9B4, not small: +0x5C (the root) = +0x60 (a turn) = the first, +0x64 (a packed y) the second, +0x68 (a packed x) the third
    f.w_root = w[0]; f.w_rot = w[0]; f.w_y = w[1]; f.w_x = w[2];
    if (f.w_root < 2 || f.w_root > 16 || f.w_rot < 3 || f.w_rot > 16 || f.w_y < 2 || f.w_y > 16 || f.w_x < 1 || f.w_x > 15) {
        why = "main.dol's motion widths aren't the expected program's";
        return false;
    }
    for (int j = 0; j < SLOTS; j++) f.types[size_t(j)] = (j == 15 || j == 19) ? uint8_t(0x0E) : t[j];   // 8073AE48, mode 3
    return true;
}

// Reads a motion bank's table of entries. The table ends with an entry whose
// ID is 0x7FFF, and the data follows it. Fails if the data isn't a "YMKs"
// bank or has no end entry.
bool read_bank(const Bytes& b, std::vector<Entry>& out, size_t& data_at, std::string& why) {
    out.clear();
    if (b.size() < 0x124 || std::memcmp(b.data(), "YMKs", 4)) { why = "not a YMKs motion bank"; return false; }
    for (size_t o = 0x114; o + 16 <= b.size(); o += 16) {               // the table (80736148 searches it by key)
        Entry e;
        e.a = b[o]; e.sub = b[o + 1]; e.id = b[o + 2] | b[o + 3] << 8; e.off = le32(b, o + 4); e.frames = le32(b, o + 8);
        if (e.id == 0x7FFF) { data_at = o + 16; return true; }          // the end entry; the data follows the table
        out.push_back(e);
    }
    why = "the bank's table has no end";
    return false;
}

// Decodes one motion from the bank into its keys and commands, block by
// block. Every way the data can run past its end is reported with the
// motion's ID.
bool decode(const Bytes& b, size_t data_at, const Entry& e, const Format& f, Motion& out, std::string& why) {
    out = Motion{};
    out.entry = e;
    const std::string mn = "motion " + std::to_string(e.id) + "/" + std::to_string(e.sub);
    size_t p = data_at + e.off;
    for (uint32_t idx = 0; idx <= e.frames;) {
        if (p >= b.size()) { why = mn + " runs past the bank"; return false; }
        const uint8_t c = b[p];
        if (c < 0x60) { idx += c; p++; continue; }                     // 80736260: skipped indexes
        size_t n = c - 0x60u;
        if (c == 0x60) {                                               // (in a match: one length byte)
            if (p + 1 >= b.size()) { why = mn + ": a block past the bank"; return false; }
            n = b[++p];
        }
        if (p + 1 + n > b.size()) { why = mn + ": a block past the bank"; return false; }
        const uint8_t* s = b.data() + p + 1;
        size_t size = n;
        if (size && s[0] < 0x20) {                                     // 8073DB08: the block's command list (s[0] + 1
            const size_t skip = size_t(s[0]) + 2;                      // bytes) the pose decoder skips
            if (skip > size) { why = mn + ": a short block"; return false; }
            // 807334E8 walks it by the bank's own command-length table (+0x10): the crowd acts on 7 (a play counted,
            // 80735E58) and 1 n (play on from block n at once, 807348C8 -> 8073A574, 8073C9B8 -> 8073C714)
            for (size_t c = 1; c < skip;) {
                const int L = 0x10 + s[c] < int(b.size()) ? int(b[0x10 + s[c]]) : 0;
                if (L <= 0) break;
                if (s[c] == 7) out.cmds.push_back({ int(idx), 7, 0 });
                else if (s[c] == 1) out.cmds.push_back({ int(idx), 1, c + 1 < skip ? int(s[c + 1]) : 0 });
                c += size_t(L);
            }
            s += skip; size -= skip;
        }
        for (size_t at = 0; at + 1 < size;) {                          // 8073E738's loop (mode 1: 8073E034)
            const uint8_t cmd = s[at];
            Key k;
            k.index = int(idx);
            int hb, cnt;
            bool root;
            if (cmd & 0x80) { hb = 8; k.mask = 0x1FFFFF; cnt = (cmd & 0x7F) + 1; root = true; }
            else if (cmd & 0x40) {
                if (at + 3 >= size) { why = mn + ": a short command"; return false; }
                const uint8_t b3 = s[at + 3];
                hb = 32; k.mask = s[at + 1] | uint32_t(s[at + 2]) << 8 | uint32_t(b3 & 0x1F) << 16;
                cnt = ((b3 & 0xC0) | (cmd & 0x3F)) + 1; root = (b3 >> 5) & 1;
            } else if (cmd & 0x20) {
                if (at + 1 >= size) { why = mn + ": a short command"; return false; }
                hb = 16; k.mask = 1u << (cmd & 0x1F); cnt = s[at + 1] + 1; root = false;
            } else {
                why = mn + ": command " + std::to_string(cmd) + " isn't the audience's";
                return false;
            }
            k.frames = cnt * 2;
            const uint8_t* q = s + at;
            const size_t ql = size - at;
            uint32_t pos = uint32_t(hb);
            if (root) {
                k.has_root = true;
                const int half = (1 << f.w_root) / 2 - 1;
                for (int i = 0; i < 3; i++) {
                    int v = int(bits(q, ql, pos, f.w_root));
                    if (v > half) v -= 1 << f.w_root;
                    k.root[size_t(i)] = v;
                }
            }
            const int R = f.w_rot;
            for (int j = 0; j < SLOTS; j++) {
                if (!(k.mask >> j & 1)) continue;
                std::array<int, 3> a{ 0, 0, 0 };
                switch (f.types[size_t(j)]) {
                case 0x0E: {                                           // (8073CBB8 keeps each as a byte)
                    const int x = angle(bits(q, ql, pos, f.w_x), 15 - f.w_x, 0x4000);
                    const int y = angle(bits(q, ql, pos, f.w_y - 1), 16 - f.w_y, 0x4000);
                    a = { 0, x & 0xFF00, y & 0xFF00 };
                    break;
                }
                case 0x0A: a = { 0, angle(bits(q, ql, pos, f.w_x), 15 - f.w_x, 0x4000) & 0xFF00, 0 }; break;
                case 3: {
                    const int x = angle(bits(q, ql, pos, R), 16 - R, 0);
                    a = { x, angle(bits(q, ql, pos, R - 1), 16 - R, 0), 0 };
                    break;
                }
                case 6: {
                    const int y = angle(bits(q, ql, pos, R - 2), 16 - R, 0x2000);
                    a = { 0, y, angle(bits(q, ql, pos, R - 2), 16 - R, 0x2000) };
                    break;
                }
                case 2: a = { 0, angle(bits(q, ql, pos, R - 1), 16 - R, 0x8000), 0 }; break;
                case 4: a = { 0, 0, angle(bits(q, ql, pos, R), 16 - R, 0) }; break;
                default:
                    for (int i = 0; i < 3; i++) a[size_t(i)] = angle(bits(q, ql, pos, R), 16 - R, 0);
                }
                k.slots.push_back({ j, a });
            }
            at += (pos + 7) / 8;
            out.keys.push_back(std::move(k));
        }
        p += n + 1;
        idx++;
    }
    return true;
}

// Takes the motion bank out of the motion pack (its MOT/M3DA entry).
bool bank_from_pac(const Bytes& pac, Bytes& bank, std::string& why) {
    const auto es = wwe13_arena::pack_entries(pac, "MOT", "M3DA");
    if (es.empty() || es[0].first + es[0].second > pac.size()) { why = "m2.pac has no MOT/M3DA"; return false; }
    bank.assign(pac.begin() + std::ptrdiff_t(es[0].first), pac.begin() + std::ptrdiff_t(es[0].first + es[0].second));
    return true;
}

// A motion as JSON, for the tools and tests.
nlohmann::json to_json(const Motion& m) {
    using nlohmann::json;
    json keys = json::array();
    for (const Key& k : m.keys) {
        json sl = json::array();
        for (const auto& [j, a] : k.slots) sl.push_back({ j, a });
        json o = { { "index", k.index }, { "frames", k.frames }, { "mask", k.mask }, { "slots", sl } };
        if (k.has_root) o["root"] = k.root;
        keys.push_back(o);
    }
    json cmds = json::array();
    for (const auto& c : m.cmds) cmds.push_back(c);
    return { { "id", m.entry.id }, { "sub", m.entry.sub }, { "a", m.entry.a }, { "frames", m.entry.frames }, { "keys", keys },
             { "cmds", cmds } };
}

// ---------------------------------------------------------------------------------------------------------------------
// Playback (motion.py's Player, step for step). Every value is a float; a product of two floats is exact in a double, so
// "fmadd" (fmadds / ps_madds) is the double a x c + b rounded once more to a float, as the Wii's emulator computes it.

namespace {

const float PI = 3.14159265358979f, PI2 = 6.28318530717959f, NPI = -3.14159265358979f;
// a * c + b rounded once to single precision, as the console's fused
// multiply-add does.
float fmadd(float a, float c, float b) { return float(double(a) * double(c) + double(b)); }
// a * c - b rounded once to single precision.
float fmsub(float a, float c, float b) { return float(double(a) * double(c) - double(b)); }
// -(a * c - b) rounded once to single precision.
float fnmsub(float a, float c, float b) { return float(-(double(a) * double(c) - double(b))); }
const Mat IDENT{ 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };

// Reads a big-endian 32-bit float.
float bef(const uint8_t* p) {
    const uint32_t w = uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
    float f;
    std::memcpy(&f, &w, 4);
    return f;
}

// Sine and cosine together by the game's own six-term series, using its table
// of coefficients, so results match the original.
void sincos(const PlayTables& T, float x, float& s, float& c) {     // 806CCE6C: the paired series
    const float x2 = x * x;
    float ts = x, tc = 1.0f;
    s = x; c = 1.0f;
    for (size_t k = 0; k < 6; k++) {
        ts = ts * x2; tc = tc * x2;
        s = fmadd(ts, T.sin_k[k], s); c = fmadd(tc, T.cos_k[k], c);
    }
}
// Brings an angle back into -pi..pi with one turn's correction.
float wrap1(float x) { return x > PI ? x - PI2 : x < NPI ? x + PI2 : x; }      // 8000AFE0 / 8000F3BC
// Brings an angle back into -pi..pi with one turn's correction, and clamps
// the result to that range.
float wrap2(float x) {                                                          // 806CCDA0 / 806CCF38 / 806CD000
    if (x > PI) { x = x - PI2; return x < NPI ? NPI : x; }
    if (x < NPI) { x = PI2 + x; return x > PI ? PI : x; }
    return x;
}
// A rotation matrix about one axis (0 x, 1 y, 2 z) by an angle.
Mat rot(const PlayTables& T, int axis, float a) {
    float s, c;
    sincos(T, wrap2(a), s, c);
    if (axis == 0) return { 1, 0, 0, 0, 0, c, s, 0, 0, -s, c, 0, 0, 0, 0, 1 };
    if (axis == 1) return { c, 0, -s, 0, 0, 1, 0, 0, s, 0, c, 0, 0, 0, 0, 1 };
    return { c, s, 0, 0, -s, c, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
}
// The rotation matrix for turns about x, then y, then z, from their sines and
// cosines.
Mat euler_xyz(float sx, float cx, float sy, float cy, float sz, float cz) {   // 806CD2E0 / 806CD638: Rx Ry Rz
    return { cz * cy, sz * cy, -sy, 0,
             fmadd(cz * sy, sx, -sz * cx), fmadd(sz * sy, sx, cz * cx), sx * cy, 0,
             fmadd(cz * sy, cx, sz * sx), fmadd(sz * sy, cx, -cz * sx), cx * cy, 0,
             0, 0, 0, 1 };
}
// The rotation matrix for three angles (x, y, z), each wrapped first.
Mat xyz(const PlayTables& T, const float* v) {                                  // 806CD21C
    float s[3], c[3];
    for (int k = 0; k < 3; k++) sincos(T, wrap1(v[k]), s[k], c[k]);
    return euler_xyz(s[0], c[0], s[1], c[1], s[2], c[2]);
}
// The product of two 4x4 matrices, b applied before a, accumulated with fused
// multiply-adds as the console does.
Mat mul(const Mat& b, const Mat& a) {                                           // 800477EC: b . a
    Mat o;
    for (size_t i = 0; i < 4; i++)
        for (size_t j = 0; j < 4; j++) {
            float r = b[4 * i] * a[j];
            for (size_t k = 1; k < 4; k++) r = fmadd(b[4 * i + k], a[4 * k + j], r);
            o[4 * i + j] = r;
        }
    return o;
}
using Vec = std::array<float, 4>;
// A row vector times a 4x4 matrix.
Vec vmul(const Vec& v, const Mat& m) {                                          // 8001B568: v . m
    Vec o;
    for (size_t j = 0; j < 4; j++) o[j] = fmadd(v[3], m[12 + j], fmadd(v[2], m[8 + j], fmadd(v[1], m[4 + j], v[0] * m[j])));
    return o;
}
// The transpose of a 4x4 matrix.
Mat transpose(const Mat& m) {                                                   // 8008DC80
    Mat o;
    for (size_t j = 0; j < 16; j++) o[j] = m[4 * (j % 4) + j / 4];
    return o;
}
// Sine from the game's lookup table, interpolated between entries; the sign
// follows the angle.
float tsin(const PlayTables& T, float x) {                                      // 806CE0DC -> 80778710: the table sine
    const float v = T.to_idx * x;
    float a = std::fabs(v);
    while (a > 65536.0f) a = a - 65536.0f;
    const int i = int(a);
    const size_t e = 4 * size_t(i & 0xFF);
    const float r = T.tab[e] + (a - float(i)) * T.tab[e + 2];
    return v < 0.0f ? -r : r;
}
// Cosine from the game's lookup table, interpolated between entries.
float tcos(const PlayTables& T, float x) {                                      // 806CE0EC -> 80778780
    float a = std::fabs(T.to_idx * x);
    while (a > 65536.0f) a = a - 65536.0f;
    const int i = int(a);
    const size_t e = 4 * size_t(i & 0xFF);
    return T.tab[e + 1] + (a - float(i)) * T.tab[e + 3];
}
// The game's own atan2 by table, in radians.
float tatan2(const PlayTables& T, float y, float x) {                           // 806CE084 -> 80778950: the table atan2
    if (x == 0.0f && y == 0.0f) return 0.0f;
    float n, d, base;
    bool sub;
    if (x >= 0.0f) {
        if (y >= 0.0f) {
            if (x >= y) { n = y; d = x; base = 0; sub = false; } else { n = x; d = y; base = 64; sub = true; }
        } else if (x >= -y) { n = -y; d = x; base = 0; sub = true; } else { n = x; d = -y; base = -64; sub = false; }
    } else {
        if (y >= 0.0f) {
            if (-x >= y) { n = y; d = -x; base = 128; sub = true; } else { n = -x; d = y; base = 64; sub = false; }
        } else if (-x >= -y) { n = -y; d = -x; base = -128; sub = false; } else { n = -x; d = -y; base = -64; sub = true; }
    }
    const float v = (n / d) * 32.0f;
    const int i = int(v);
    const float t = T.atan[2 * size_t(i)] + (v - float(i)) * T.atan[2 * size_t(i) + 1];
    return T.to_rad * (sub ? base - t : base + t);
}
// The rotation matrix of a full-turn slot's key: three packed 16-bit angles,
// through the table sine and cosine.
Mat target_matrix(const PlayTables& T, const std::array<int, 3>& a) {          // 806CD56C: a full-turn slot's key
    float s[3], c[3];
    for (size_t k = 0; k < 3; k++) {
        const float x = (PI * float(a[k])) / 32768.0f;
        s[k] = tsin(T, x); c[k] = tcos(T, x);
    }
    return euler_xyz(s[0], c[0], s[1], c[1], s[2], c[2]);
}
// 806CCBA8: the inverse of a 3x4 matrix by its cofactors, the Wii's own sequence of float operations register for
// register (generated from its code by the research tooling; false when the determinant is 0).
bool inverse(const Mat& m, Mat& o) {
    float f0, f1, f2, f3, f4, f5, f6, f7, f8, f9, f10, f11, f12, f13, f24, f25, f26, f27, f28, f29, f30, f31;
    f8 = m[4];
    f2 = m[9];
    f9 = m[1];
    f0 = f8 * f2;
    f29 = m[2];
    f6 = m[5];
    f7 = f9 * f8;
    f11 = m[0];
    f4 = m[8];
    f1 = f11 * f6;
    f24 = m[10];
    f0 = f29 * f0;
    f10 = m[6];
    f3 = f4 * f9;
    f27 = 0.0f;
    f0 = fmadd(f24, f1, f0);
    f5 = f29 * f6;
    f1 = f11 * f10;
    f0 = fmadd(f10, f3, f0);
    f0 = fnmsub(f4, f5, f0);
    f0 = fnmsub(f24, f7, f0);
    f12 = fnmsub(f2, f1, f0);
    if (f27 == f12) return false;
    f26 = 1.0f;
    f25 = f10 * f2;
    f28 = f29 * f4;
    o[3] = f27;
    f12 = f26 / f12;
    f30 = m[13];
    o[7] = f27;
    f31 = m[12];
    f13 = m[14];
    f0 = f29 * f2;
    o[11] = f27;
    f1 = f10 * f4;
    o[15] = f26;
    f29 = f29 * f8;
    f27 = fnmsub(f9, f24, f0);
    f26 = fnmsub(f8, f24, f1);
    f25 = fmsub(f6, f24, f25);
    f9 = fmsub(f9, f10, f5);
    f5 = fnmsub(f11, f10, f29);
    f1 = f12 * f25;
    f10 = f12 * f9;
    f9 = f12 * f5;
    o[0] = f1;
    f0 = f12 * f26;
    f28 = fmsub(f11, f24, f28);
    o[2] = f10;
    f5 = f6 * f4;
    f4 = fnmsub(f11, f2, f3);
    o[4] = f0;
    f27 = f12 * f27;
    f29 = f12 * f28;
    o[6] = f9;
    f3 = fmsub(f11, f6, f7);
    f2 = fmsub(f8, f2, f5);
    o[1] = f27;
    f6 = f12 * f4;
    f5 = f12 * f3;
    o[5] = f29;
    f7 = f12 * f2;
    f1 = -f1;
    o[9] = f6;
    f0 = f0 * f30;
    f3 = -f27;
    o[8] = f7;
    f2 = f29 * f30;
    f4 = fmsub(f1, f31, f0);
    o[10] = f5;
    f1 = -f10;
    f0 = f9 * f30;
    f2 = fmsub(f3, f31, f2);
    f3 = fnmsub(f7, f13, f4);
    f0 = fmsub(f1, f31, f0);
    f1 = fnmsub(f6, f13, f2);
    o[12] = f3;
    f0 = fnmsub(f5, f13, f0);
    o[13] = f1;
    o[14] = f0;
    return true;
}

// Sets a slot's next rotation key and how many frames the blend to it takes.
// For the slot type that blends a full turn, the start's axes are first
// expressed relative to the key.
void key_turn(const PlayTables& T, Slot& s, const std::array<int, 3>& a, int frames) {   // 8073CBB8 + 8073CE20
    s.tgt = { 0, 0, 0, 1 };
    s.el = 0; s.fr = float(frames);
    if (s.type == 7) {                       // the start's axes seen from the key: the blend's three parameters
        const Mat m90 = s.mcur;
        s.mtgt = target_matrix(T, a);
        const Mat mt = transpose(s.mtgt);
        Vec u = vmul(vmul({ 1, 0, 0, 0 }, m90), mt);
        Vec q = vmul(vmul({ 0, 0, -1, 0 }, m90), mt);
        const float e = -0.0001f;
        float p0, p1;
        if (u[1] >= e && u[2] >= e && u[1] <= -e && u[2] <= -e) {
            p0 = 0; p1 = u[0] < 0.0f ? PI : 0.0f;
        } else {
            p0 = tatan2(T, u[1], -u[2]);
            const Mat m = rot(T, 0, -p0);
            u = vmul(u, m); q = vmul(q, m);
            p1 = tatan2(T, -u[2], u[0]);
            q = vmul(q, rot(T, 1, -p1));
        }
        s.tgt = { p0, p1, wrap1(p0 + tatan2(T, q[1], -q[2])), 1 };
        return;
    }
    for (size_t k = 0; k < 3; k++) {         // each turned axis: the key, and the start the short way round
        if (!(s.type >> k & 1)) continue;
        s.tgt[k] = float(int16_t(uint16_t(a[k]))) * T.unit;
        s.start[k] = s.cur[k];
        if (s.start[k] < s.tgt[k]) {
            if (s.tgt[k] - s.start[k] > PI) s.start[k] = s.start[k] + PI2;
        } else if (s.start[k] - s.tgt[k] > PI) {
            s.start[k] = s.start[k] - PI2;
        }
    }
}
// Sets a slot's next position key: the blend starts from where the slot is
// now, and the raw values are scaled to the game's units.
void key_place(Slot& s, const std::array<int, 3>& raw) {                        // 8073DBD0 + 8073DF6C (x 0.02, x 10)
    s.rstart = { s.rcur[0], s.rcur[1], s.rcur[2], 1 };
    s.el2 = 0;
    for (size_t k = 0; k < 3; k++) s.rtgt[k] = (float(raw[k]) * 0.02f) * 10.0f;
    s.rtgt[3] = 1;
}
// The matrix of a full-turn slot part-way through its blend: the key's turn
// taken back by the remaining weight w.
Mat blend_full(const PlayTables& T, Slot& s, float w) {                         // 8073B2E0: the key turned back by w
    if (w < 0.01f) w = 0.011f;
    s.cur = { s.tgt[0], w * s.tgt[1], fmsub(w, s.tgt[2], s.tgt[0]), s.cur[3] };
    Mat m = rot(T, 0, wrap1(s.cur[0]));
    m = mul(rot(T, 1, wrap1(s.cur[1])), m);
    m = mul(rot(T, 0, wrap1(s.cur[2])), m);
    s.mcur = mul(m, s.mtgt);
    return s.mcur;
}
// Moves one axis of a slot part of the way from its start to its target; w is
// the share still to go.
void lerp_axis(Slot& s, size_t k, float w) { s.cur[k] = fnmsub(w, s.tgt[k] - s.start[k], s.tgt[k]); }
// A slot's rotation matrix at blend weight w, by the slot's type: one axis,
// two, or all three. Below a small weight the slot snaps to its target.
Mat blend_turn(const PlayTables& T, Slot& s, float w) {                         // 8073B494
    const bool snap = w < 0.01f;
    if (snap) s.cur = s.tgt;
    const int t = s.type;
    if (t == 2 || t == 0x0A || t == 4) {
        const size_t k = t != 4 ? 1 : 2;
        if (!snap) lerp_axis(s, k, w);
        s.cur[k] = wrap1(s.cur[k]);
        return rot(T, int(k), s.cur[k]);
    }
    if (t == 6 || t == 0x0E) {
        if (!snap) { lerp_axis(s, 1, w); lerp_axis(s, 2, w); }
        s.cur[1] = wrap1(s.cur[1]); s.cur[2] = wrap1(s.cur[2]);
        return mul(rot(T, 1, wrap1(s.cur[1])), rot(T, 2, wrap1(s.cur[2])));     // 806CD364: Ry . Rz
    }
    if (t == 3) {
        if (!snap) { lerp_axis(s, 0, w); lerp_axis(s, 1, w); }
        return xyz(T, s.cur.data());
    }
    if (!snap) {                                                                // 806CC958: start x w + key x (1 - w)
        const float v = 1.0f - w;
        for (size_t k = 0; k < 4; k++) s.cur[k] = fmadd(s.start[k], w, s.tgt[k] * v);
    }
    return xyz(T, s.cur.data());
}

}  // namespace

// Reads the tables and constants the motion player needs from the game's
// program: the sine table, the atan table, the bone names and the unit
// conversions. A few known values are checked to make sure it is the expected
// program.
bool play_tables(const Bytes& b, PlayTables& t, std::string& why) {
    const Dol dol(b);
    why = "main.dol isn't the expected program";
    const uint8_t* co = dol.at(0x80864FE0, 48);
    const uint8_t* ba = dol.at(0x808D5630, 16 * PLAY_SLOTS);
    const uint8_t* un = dol.at(0x808F32A0 - 0x7B04, 4);
    const uint8_t* tb = dol.at(0x8086B3A8, 4096);
    const uint8_t* at = dol.at(0x808D7668, 264);
    const uint8_t* kk = dol.at(0x808F32A0 - 0x988, 8);
    if (!co || !ba || !un || !tb || !at || !kk) return false;
    for (size_t k = 0; k < 6; k++) { t.sin_k[k] = bef(co + 8 * k); t.cos_k[k] = bef(co + 8 * k + 4); }
    for (size_t j = 0; j < size_t(PLAY_SLOTS); j++) {
        for (size_t k = 0; k < 3; k++) t.base[j][k] = bef(ba + 16 * j + 4 * k);
        const uint8_t* p = dol.at(0x808D5780 + 4 * uint32_t(j), 4);
        if (!p) return false;
        const uint8_t* s = dol.at(uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3], 16);
        if (!s) return false;
        size_t n = 0;
        while (n < 16 && s[n]) n++;
        t.names[j].assign(reinterpret_cast<const char*>(s), n);
    }
    t.unit = bef(un); t.to_rad = bef(kk); t.to_idx = bef(kk + 4);
    t.tab.resize(1024); t.atan.resize(66);
    for (size_t k = 0; k < 1024; k++) t.tab[k] = bef(tb + 4 * k);
    for (size_t k = 0; k < 66; k++) t.atan[k] = bef(at + 4 * k);
    if (t.names[0] != "root" || std::fabs(t.unit - 9.58738e-05f) > 1e-9f || std::fabs(t.to_idx - 40.7437f) > 1e-4f) return false;
    why.clear();
    return true;
}

Player::Player(const PlayTables& t, const Format& f, const std::vector<wwe13_body::Bone>& bones) : t_(t), bones_(bones) {
    for (size_t j = 0; j < size_t(PLAY_SLOTS); j++) {
        slots[j].type = f.types[j];
        slots[j].mcur = IDENT; slots[j].mtgt = IDENT;
        bone_[j] = -1;                                                          // slot -> the body's bone by name (8001CDC0)
        for (size_t b = 0; b < bones.size(); b++)
            if (bones[b].name == t.names[j]) { bone_[j] = int(b); break; }
        base_[j] = bone_[j] >= 0 ? xyz(t, t.base[j].data()) : IDENT;           // 8073A9A8
    }
    std::vector<Mat> world;                                                     // 806F9E8C: the binds and their inverses
    for (const auto& b : bones) {
        const float r[3] = { float(b.r[0]), float(b.r[1]), float(b.r[2]) };
        Mat m = xyz(t, r);                                                      // 806CD9DC
        m[12] = float(b.t[0]); m[13] = float(b.t[1]); m[14] = float(b.t[2]); m[15] = 1;
        local_.push_back(m);
        world.push_back(b.parent < 0 ? m : mul(m, world[size_t(b.parent)]));
        Mat iv = IDENT;
        inverse(world.back(), iv);
        inv_.push_back(iv);
    }
    bind_ = std::move(world);                                                   // [akicrowd]
}

// Starts playing a motion from a frame (or stops, with no motion).
void Player::play(const Motion* m, float frame) {
    motion_ = m; frame_ = frame;
    blocks_.assign(m ? size_t(m->entry.frames) + 1 : 0, {});
    cmds_.assign(blocks_.size(), {});
    if (m) {
        for (const Key& k : m->keys)
            if (k.index >= 0 && size_t(k.index) < blocks_.size()) blocks_[size_t(k.index)].push_back(&k);
        for (const auto& c : m->cmds)
            if (c[0] >= 0 && size_t(c[0]) < cmds_.size()) cmds_[size_t(c[0])].push_back({ c[1], c[2] });
    }
}

// Advances the motion by one step. Keys are read on every other frame; when
// one is due its rotation and position keys and commands are applied to the
// slots. Returns 1 when keys were read, 0 on an in-between frame, and -1 past
// the motion's end.
int Player::step_keys(float step) {                                             // 8073C5CC (the audience: one call)
    const int fi = int(frame_);
    if (fi & 1) { frame_ = frame_ + 1.0f; return 0; }
    const int idx = fi >> 1;
    if (!motion_ || uint32_t(idx) >= motion_->entry.frames) return -1;           // 80736260: past the end
    frame_ = fmadd(speed_, step, frame_);
    int idx2 = idx;
    for (int guard = 0; guard < 8; guard++) {                                  // the block's commands first (807334E8)
        int jump = -1;
        for (const auto& [c, a] : cmds_[size_t(idx2)]) {
            if (c == 7) plays++;                                               // 80735E58: the body's play count (+0x160)
            else { jump = a; break; }                                          // 807348C8: frame 2n, the block at once
        }
        if (jump < 0 || size_t(jump) >= blocks_.size()) break;
        idx2 = jump;
        frame_ = fmadd(speed_, step, float(2 * jump));
    }
    for (const Key* k : blocks_[size_t(idx2)]) {
        if (k->has_root) { key_place(slots[0], k->root); slots[0].fr2 = float(k->frames); }
        for (const auto& [j, a] : k->slots)
            if (j < PLAY_SLOTS) key_turn(t_, slots[size_t(j)], a, k->frames);
    }
    return 1;
}

// Advances every slot's blend by a step and rebuilds the local matrices of
// the pose.
void Player::step_pose(float step) {                                            // 8073B8AC
    if (snap_count_ > 0) { snap_count_--; snap_ = 1; }
    std::array<Mat, PLAY_SLOTS> tmp{};
    for (size_t j = 0; j < size_t(PLAY_SLOTS); j++) {
        Slot& s = slots[j];
        if (bone_[j] < 0) continue;
        s.el = fmadd(speed_, step, s.el);
        float t = s.fr == 0.0f ? 0.0f : s.el / s.fr;
        if (t > 1.0f) t = 1.0f;
        if (s.fr == 1.0f && t < 1.0f) t = 0.0f;
        if (snap_) t = 1.0f;
        const float w = 1.0f - t;
        tmp[j] = s.type == 7 ? blend_full(t_, s, w) : blend_turn(t_, s, w);
        if (j == 0 || s.fr2 != 0.0f) {
            if (snap_) s.el2 = 0;                                               // (8073BB10: the audience's +0x714 is set)
            s.el2 = fmadd(speed_, step, s.el2);
            const float e = (s.fr2 == 1.0f && s.el2 < 1.0f) ? 0.0f : s.el2;
            if (s.el2 >= s.fr2) {
                s.rcur = s.rtgt;
            } else if (s.el2 < s.fr2) {
                const float u = e / s.fr2, v = 1.0f - u;
                for (size_t k = 0; k < 4; k++) s.rcur[k] = fmadd(s.rtgt[k], u, s.rstart[k] * v);
            }
            if (snap_) { s.rcur = s.rtgt; s.rstart = s.rtgt; }
        }
    }
    snap_ = 0;
    for (size_t j = 0; j < size_t(PLAY_SLOTS); j++) {
        const int b = bone_[j];
        if (b < 0) continue;
        const Mat m = mul(tmp[j], base_[j]);
        Mat& l = local_[size_t(b)];
        for (size_t k = 0; k < 12; k++) l[k] = m[k];
        if (j == 0 || slots[j].fr2 != 0.0f) { l[12] = slots[j].rcur[0]; l[13] = slots[j].rcur[1]; l[14] = slots[j].rcur[2]; l[15] = 1; }
    }
}

// One update of the player: steps the keys, then the pose. When the motion
// runs past its end it begins again, and 1 is returned for that update.
int Player::update(float step) {
    const int r = step_keys(step);
    if (r == -1) { frame_ = 0.0f; step_keys(step); }                            // the motion begins again
    step_pose(step);
    return r == -1 ? 1 : 0;
}

// The pose as matrices: each bone's world matrix (its local one times its
// parent's world) and its skinning matrix (the inverse bind matrix times the
// world).
void Player::pose(std::vector<Mat>& world, std::vector<Mat>& skin) const {     // world = local . parent's, skin = inv . world
    world.resize(bones_.size()); skin.resize(bones_.size());
    for (size_t i = 0; i < bones_.size(); i++) {
        world[i] = bones_[i].parent < 0 ? local_[i] : mul(local_[i], world[size_t(bones_[i].parent)]);
        skin[i] = mul(inv_[i], world[i]);
    }
}

}  // namespace wwe13_motion
