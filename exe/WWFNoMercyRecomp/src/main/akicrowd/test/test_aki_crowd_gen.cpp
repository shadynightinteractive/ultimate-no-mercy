// test_aki_crowd_gen -- the ROM-built AKI ringside crowd's unit tests (aki_crowd_gen, aki_crowd_rig).
//
// Builds alone (no game, no ROM):
//   g++ -std=c++20 -O1 -I src/akicrowd test/test_aki_crowd_gen.cpp src/akicrowd/aki_crowd_gen.cpp src/akicrowd/aki_crowd_rig.cpp -o test_aki_crowd_gen
//   ./test_aki_crowd_gen                 (0: every check passed)
//   ./test_aki_crowd_gen --obj folder    (also writes the 18 fans as .obj / .tga, and fan 0.0 with its arms up, to look at)
//
// The ROM here is a made-up one (FakeRom): a blocky person in the AKI formats exactly as ri_akimodel.cpp reads them -- mesh
// headers with scale and offsets, 8-byte points of both kinds, CI4 and CI8 pictures with palette rows, repeated / mirrored /
// held pictures, faces whose RGBA5551 alpha bit is clear -- with a roster of 64 x 4 stock costumes. So what is proved here
// is this code against that format and against WWE '13's skeleton; that the real ROM's Create-a-Wrestler parts lie as the
// format's reading says is proved in the game (docs/AKI_CROWD_INTEGRATION.md, "Checking it on the real ROM").
//
// What is checked (the task's five, and what they rest on):
//   1 T-pose bounds        every fan inside its skeleton's height, soles on +93, the head's top on -93, arms out along x
//   2 weights              two bones a point, shares n / 4096 summing to exactly 1.0, never on a collar or an unnamed bone
//   3 stock faces          no fan wears a face any stock costume wears -- also when the configured list is wrong for the ROM
//   4 r_te                 the right hand's wrist ring centred on r_te at bind and in every pose; the left on l_te
//   5 atlas                one 256 x 256 RGBA atlas a fan, every alpha 255, no picture over another, mirrored / repeated /
//                          held pictures laid out right, too many pictures halved to fit with the head's last
//   + seams                the points two parts share stay one point in every pose (no cracks at shoulder or collar)
//   + the rest             both rest poses a ROM model may have (arms down, arms out), a model facing the other way, a
//                          body with its bones in another order, the pool file, the same seed giving the same crowd
#include "aki_crowd_gen.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>

using namespace aki_crowd;

namespace {

int g_checks = 0, g_fails = 0;
#define CHECK(c) do { g_checks++; if (!(c)) { g_fails++; std::printf("  FAILED %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)
#define CHECK_MSG(c, ...) do { g_checks++; if (!(c)) { g_fails++; std::printf("  FAILED %s:%d: %s -- ", __FILE__, __LINE__, #c); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)
void section(const char* name) { std::printf("%s\n", name); }

// ---- a made-up ROM in the AKI formats ------------------------------------------------------------------------------------------
struct MeshB {
    std::vector<std::array<int, 3>> v;
    std::vector<std::array<int, 2>> st;
    std::vector<std::array<int, 3>> t;
};
struct Ring { std::array<std::array<int, 3>, 4> c; };
Ring ring_y(int cx, int y, int cz, int hx, int hz) { return { { { { cx - hx, y, cz - hz }, { cx + hx, y, cz - hz }, { cx + hx, y, cz + hz }, { cx - hx, y, cz + hz } } } }; }
Ring ring_x(int x, int cy, int cz, int hy, int hz) { return { { { { x, cy - hy, cz - hz }, { x, cy + hy, cz - hz }, { x, cy + hy, cz + hz }, { x, cy - hy, cz + hz } } } }; }
struct Uv { int s0 = 0, s1 = 32, t0 = 0, t1 = 32; };
// A tube through the rings (its picture's s across each ring, t along the tube), with a flat end if asked.
void tube(MeshB& m, const std::vector<Ring>& rings, const Uv& uv, bool cap_first, bool cap_last) {
    const int base = int(m.v.size()), n = int(rings.size());
    for (int r = 0; r < n; r++)
        for (int c = 0; c < 4; c++) {
            m.v.push_back(rings[size_t(r)].c[size_t(c)]);
            m.st.push_back({ (c == 0 || c == 3) ? uv.s0 : uv.s1, uv.t0 + (uv.t1 - uv.t0) * r / std::max(1, n - 1) });
        }
    for (int r = 0; r + 1 < n; r++)
        for (int c = 0; c < 4; c++) {
            const int a = base + 4 * r + c, b = base + 4 * r + (c + 1) % 4, d = a + 4, e = b + 4;
            m.t.push_back({ a, b, e }); m.t.push_back({ a, e, d });
        }
    auto cap = [&](int r) { const int a = base + 4 * r; m.t.push_back({ a, a + 1, a + 2 }); m.t.push_back({ a, a + 2, a + 3 }); };
    if (cap_first) cap(0);
    if (cap_last) cap(n - 1);
}
// A flat four-cornered patch of its own points (a socket where a limb joins, the face).
void patch(MeshB& m, const Ring& r, const Uv& uv) { tube(m, { r }, uv, true, false); }

Bytes encode_mesh(const MeshB& m, bool alt, int hu) {
    int lo[3] = { 1 << 30, 1 << 30, 1 << 30 }, hi[3] = { -(1 << 30), -(1 << 30), -(1 << 30) };
    bool even = true;
    for (const auto& v : m.v) for (int k = 0; k < 3; k++) { lo[k] = std::min(lo[k], v[size_t(k)]); hi[k] = std::max(hi[k], v[size_t(k)]); even = even && v[size_t(k)] % 2 == 0; }
    const int sc = even ? 2 : 1;
    Bytes b(8, 0);
    b[0] = uint8_t((alt ? 0x80 : 0) | (sc - 1)); b[1] = uint8_t(m.v.size()); b[2] = uint8_t(m.t.size());
    int off[3];
    for (int k = 0; k < 3; k++) { off[k] = int(std::lround(double(lo[k] + hi[k]) / 2.0 / sc / 16.0)); b[size_t(4 + k)] = uint8_t(off[k] & 0xFF); }
    b[7] = uint8_t(hu & 0xF0);
    if (m.v.size() > 127 || m.t.size() > 255) { std::printf("the made-up mesh is too big\n"); std::exit(2); }
    for (size_t i = 0; i < m.v.size(); i++) {
        uint8_t q[8] = {};
        for (int k = 0; k < 3; k++) {
            const int c = m.v[i][size_t(k)] / sc - off[k] * 16;
            if (c < -128 || c > 127) { std::printf("the made-up mesh doesn't fit its bytes\n"); std::exit(2); }
            q[k] = uint8_t(c & 0xFF);
        }
        if (alt) { q[4] = uint8_t(m.st[i][0] >> 8); q[5] = uint8_t(m.st[i][0]); q[6] = uint8_t(m.st[i][1] >> 8); q[7] = uint8_t(m.st[i][1]); }
        else { q[3] = uint8_t(m.st[i][0] - (hu & 0xF0)); q[4] = uint8_t(m.st[i][1]); q[6] = 127; }
        b.insert(b.end(), q, q + 8);
    }
    for (const auto& t : m.t) for (int i : t) b.push_back(uint8_t(i));
    if (b.size() & 1) b.push_back(0);
    return b;
}
// A picture: its texel (x, y)'s palette index from f.
template <class F> Bytes encode_tex(int w, int h, bool ci8, int wrap_s, int wrap_t, F f) {
    Bytes b(8, 0);
    b[0] = uint8_t(w - 1); b[1] = uint8_t(h - 1); b[2] = ci8 ? 1 : 0; b[4] = uint8_t(wrap_s == 2 ? 2 : wrap_s); b[5] = uint8_t(wrap_t == 2 ? 2 : wrap_t);
    if (ci8) { for (int i = 0; i < w * h; i++) b.push_back(uint8_t(f(i % w, i / w))); }
    else for (int i = 0; i < w * h; i += 2) b.push_back(uint8_t(f(i % w, i / w) << 4 | f((i + 1) % w, (i + 1) / w)));
    return b;
}
uint16_t c5551(int r, int g, int b, int a) { return uint16_t((r & 31) << 11 | (g & 31) << 6 | (b & 31) << 1 | (a & 1)); }
void put16(Bytes& b, uint16_t v) { b.push_back(uint8_t(v >> 8)); b.push_back(uint8_t(v)); }
// A palette of rows x 16 colours from f(row, index).
template <class F> Bytes encode_pal(int rows, F f) { Bytes b; for (int r = 0; r < rows; r++) for (int i = 0; i < 16; i++) put16(b, f(r, i)); return b; }
uint8_t c8(int c5) { return uint8_t((c5 & 31) << 3 | (c5 & 31) >> 2); }

// File numbers of the made-up ROM.
enum : uint32_t { F_MESH = 0x1000, F_HAND_MEN_PAL = 0x296D, F_HAND_MEN = 0x296E, F_HAND_WOMEN_PAL = 0x2A95, F_HAND_WOMEN = 0x2A96,
                  F_FACE = 0x3000, F_UPPER = 0x4000, F_TROUSERS_MIRROR = 0x5000, F_TROUSERS = 0x5400, F_SKIN_PAL = 0x6000, F_SKIN = 0x6001,
                  F_HEAD_SKIN = 0x6003, F_HAIR = 0x7000, F_SHOE = 0x7800 };
const int BODY_WIDTH_PCT[12] = { 100, 104, 108, 112, 116, 120, 124, 128, /* women */ 96, 90, 78, 86 };    // (10: the slimmest woman)
constexpr int BODIES_IN_ROM = 12, FACES_IN_ROM = 0x76;

// The numbering of the parts the project's code doesn't name, two ways: the crowd must not depend on it.
struct Numbering { int stomach, chest, thigh[2], shin[2], foot[2], upper[2]; };     // [0] right, [1] left
const Numbering NUMBERING_A = { 2, 3, { 6, 13 }, { 7, 14 }, { 8, 19 }, { 12, 15 } };
const Numbering NUMBERING_B = { 3, 2, { 13, 6 }, { 14, 7 }, { 19, 8 }, { 15, 12 } };

struct FakeOptions {
    bool arms_out = false;           // the model's rest pose: arms down (false) or a T (true)
    bool faces_minus_z = false;      // the model turned half about y: its right at +x, its face toward -z
    Numbering numbering = NUMBERING_A;
    std::vector<int> stock_extra_faces;      // faces a stock costume wears on top of the usual (a ROM the configured list is wrong for)
    int broken_face = -1;            // a face whose model won't build
    bool women = true;               // the roster has women
};

class FakeRom final : public Source {
public:
    explicit FakeRom(const FakeOptions& options) : opt_(options) {
        for (int body = 0; body < BODIES_IN_ROM; body++) person(body);
        // pictures. The skin's: 8 palette rows, a tone each.
        files_[F_SKIN_PAL] = encode_pal(8, [](int r, int i) { return c5551(10 + 2 * r, 6 + 2 * r + i % 2, 4 + r, 1); });
        files_[F_SKIN] = encode_tex(32, 32, false, 0, 0, [](int x, int y) { return (x + y) % 2; });
        files_[F_HEAD_SKIN] = encode_tex(64, 64, false, 0, 0, [](int x, int y) { return (x / 8 + y / 8) % 2; });
        for (uint32_t pal : { uint32_t(F_HAND_MEN_PAL), uint32_t(F_HAND_WOMEN_PAL) }) files_[pal] = files_[F_SKIN_PAL];
        for (uint32_t pic : { uint32_t(F_HAND_MEN), uint32_t(F_HAND_WOMEN) }) files_[pic] = files_[F_SKIN];
        // every face: one flat colour that says which face and which skin row, its alpha bit CLEAR (PACK_README lesson 4)
        for (int f = 0; f < FACES_IN_ROM; f++) {
            files_[F_FACE + 2 * uint32_t(f)] = encode_pal(8, [f](int r, int) { return c5551(f & 31, f >> 5, r, 0); });
            files_[F_FACE + 2 * uint32_t(f) + 1] = encode_tex(32, 32, false, 0, 0, [](int, int) { return 1; });
        }
        for (int u = 0; u < 128; u++) {        // shirts: 64 x 64 at 8 bits, 256 colours
            Bytes pal;
            for (int i = 0; i < 256; i++) put16(pal, c5551(u & 31, (u >> 2) + i % 3, i & 31, 1));
            files_[F_UPPER + 2 * uint32_t(u)] = pal;
            files_[F_UPPER + 2 * uint32_t(u) + 1] = encode_tex(64, 64, true, 0, 0, [](int x, int y) { return 16 + (x * 3 + y * 5) % 200; });
        }
        for (int t = 0; t < 128; t++) {        // trousers: one mirrored across, one repeated
            const Bytes pal = encode_pal(8, [t](int, int i) { return c5551(t & 31, 3, 12 + i, 1); });
            files_[F_TROUSERS_MIRROR + 2 * uint32_t(t)] = pal; files_[F_TROUSERS + 2 * uint32_t(t)] = pal;
            files_[F_TROUSERS_MIRROR + 2 * uint32_t(t) + 1] = encode_tex(32, 32, false, 1, 0, [](int x, int) { return x / 2; });
            files_[F_TROUSERS + 2 * uint32_t(t) + 1] = encode_tex(32, 32, false, 0, 0, [](int, int y) { return y / 2; });
        }
        for (int h = 0; h < 32; h++) {          // hair: held at its edges
            files_[F_HAIR + 2 * uint32_t(h)] = encode_pal(8, [h](int, int i) { return c5551(h, h / 2, i, 1); });
            files_[F_HAIR + 2 * uint32_t(h) + 1] = encode_tex(32, 32, false, 2, 2, [](int x, int y) { return (x + y) % 16; });
        }
        for (int s = 0; s < 8; s++) {
            files_[F_SHOE + 2 * uint32_t(s)] = encode_pal(8, [s](int, int i) { return c5551(4 * s, i, i, 1); });
            files_[F_SHOE + 2 * uint32_t(s) + 1] = encode_tex(32, 32, false, 0, 0, [](int x, int) { return x % 16; });
        }
        // the roster: 64 ordinals x 4 costumes. The men wear every face up to 95 but PACK_README's Create-a-Wrestler-only
        // ones; the women 96..106; so the faces no stock costume wears are PACK_README's and 107..117.
        const GenConfig def;
        std::vector<int> men_faces;
        for (int f = 0; f < 96; f++) if (std::find(def.male_faces.begin(), def.male_faces.end(), uint8_t(f)) == def.male_faces.end()) men_faces.push_back(f);
        for (int o = 0; o < 64; o++)
            for (int c = 0; c < 4; c++) {
                Looks k;
                const bool woman = opt_.women && o >= 53;
                k[BODY] = uint8_t(woman ? 8 + o % 2 : o % 8);
                k[SKIN] = uint8_t(1 + o % 5);
                k[HEAD] = uint8_t(woman ? 10 + o % 2 : o % 3);
                k[FACE] = uint8_t(woman ? 96 + (o - 53) : men_faces[size_t(o * 4 + c) % men_faces.size()]);
                k[HAIR] = uint8_t(woman ? 20 + o % 4 : o % 6); k[FRONT_HAIR] = uint8_t(o % 2); k[HAIR_C] = uint8_t(o % 4);
                k[FACIAL_HAIR] = uint8_t(!woman && o % 4 == 0 ? 1 + o % 3 : 0);
                k[UPPER] = uint8_t((o + 7 * c) % 120); k[RING] = uint8_t((o + 3 * c) % 100); k[BOOTS] = uint8_t(o % 7 == 0 ? 5 : woman ? 3 : 2);
                stock_.push_back(k);
            }
        for (size_t i = 0; i < opt_.stock_extra_faces.size(); i++) stock_[17 + 9 * i][FACE] = uint8_t(opt_.stock_extra_faces[i]);
    }
    const Bytes* file(uint32_t n) const override { const auto it = files_.find(n); return it == files_.end() ? nullptr : &it->second; }
    bool build_model(const Looks& k, Bytes& desc, std::string& why) const override {
        builds++;
        if (k[BODY] >= BODIES_IN_ROM) { why = "no such body type"; return false; }
        if (k[FACE] >= FACES_IN_ROM || int(k[FACE]) == opt_.broken_face) { why = "no such face"; return false; }
        if (k[UPPER] >= 128 || k[RING] >= 128 || k[HAIR] >= 32 || k[BOOTS] >= 8 || k[SKIN] >= 8) { why = "no such part"; return false; }
        desc.assign(DESC_SIZE, 0);
        const bool woman = k[BODY] >= 8;
        const Numbering& N = opt_.numbering;
        auto set = [&](int part, uint32_t pic, uint32_t pal) {
            const size_t o = size_t(part <= 20 ? 8 * part : 0xA8 + 8 * (part - 21));
            const uint32_t mesh = F_MESH + uint32_t(k[BODY]) * 0x40u + uint32_t(part);
            desc[o] = uint8_t(mesh >> 8); desc[o + 1] = uint8_t(mesh); desc[o + 2] = uint8_t(pic >> 8); desc[o + 3] = uint8_t(pic); desc[o + 4] = uint8_t(pal >> 8); desc[o + 5] = uint8_t(pal);
        };
        const uint32_t up = F_UPPER + 2u * k[UPPER], tm = F_TROUSERS_MIRROR + 2u * k[RING], tr = F_TROUSERS + 2u * k[RING], hand = woman ? F_HAND_WOMEN : F_HAND_MEN;
        set(1, tr + 1, tr); set(N.stomach, up + 1, up); set(N.chest, up + 1, up); set(5, F_HEAD_SKIN, F_SKIN_PAL);
        for (int s = 0; s < 2; s++) {
            set(N.thigh[s], tm + 1, tm); set(N.shin[s], tr + 1, tr); set(N.foot[s], F_SHOE + 2u * k[BOOTS] + 1, F_SHOE + 2u * k[BOOTS]);
            set(N.upper[s], up + 1, up);
            set(s ? 16 : 11, F_SKIN, F_SKIN_PAL); set(s ? 17 : 9, hand, hand - 1); set(s ? 18 : 10, hand, hand - 1);
        }
        set(20, F_FACE + 2u * k[FACE] + 1, F_FACE + 2u * k[FACE]);
        set(21, F_HAIR + 2u * k[HAIR] + 1, F_HAIR + 2u * k[HAIR]);
        desc[0x255] = k[SKIN];                 // the skin's palette row
        return true;
    }
    bool stock_appearances(std::vector<Looks>& out, std::string&) const override { out = stock_; return true; }
    uint64_t fingerprint() const override { return 0xFA4Eull + (opt_.arms_out ? 1 : 0) + (opt_.faces_minus_z ? 2 : 0) + uint64_t(opt_.broken_face + 1) * 16 + opt_.stock_extra_faces.size() * 4096; }
    const std::vector<Looks>& stock() const { return stock_; }
    mutable int builds = 0;

private:
    // One body type's parts: a blocky standing person, 180 units tall, in the AKI model's space (y up; its right at -x
    // and its face toward +z, or the other way round when faces_minus_z).
    void person(int body) {
        const Numbering& N = opt_.numbering;
        const int pct = BODY_WIDTH_PCT[body];
        auto W = [pct](int x) { return int(std::lround(x * pct / 100.0)); };
        std::map<int, MeshB> m;
        const Uv one{ 0, 32, 0, 32 }, shirt{ 0, 64, 0, 64 };
        // the trunk
        tube(m[1], { ring_y(0, 88, 0, W(15), 8), ring_y(0, 104, 0, W(14), 7) }, one, true, false);
        tube(m[N.stomach], { ring_y(0, 104, 0, W(14), 7), ring_y(0, 124, 0, W(15), 8) }, shirt, false, false);
        tube(m[N.chest], { ring_y(0, 124, 0, W(15), 8), ring_y(0, 150, 0, W(17), 8) }, shirt, false, true);
        patch(m[N.chest], ring_y(0, 150, 0, 4, 4), shirt);                                  // the collar: the neck's ring
        // the head (its own neck), the face's pass, the hair
        tube(m[5], { ring_y(0, 150, 0, 4, 4), ring_y(0, 156, 0, 4, 4), ring_y(0, 156, 0, 8, 8), ring_y(0, 180, 0, 8, 8) }, Uv{ 0, 64, 0, 64 }, false, true);
        patch(m[20], Ring{ { { { -6, 160, 9 }, { 6, 160, 9 }, { 6, 174, 9 }, { -6, 174, 9 } } } }, one);
        tube(m[21], { ring_y(0, 176, 0, 9, 9), ring_y(0, 184, 0, 8, 8) }, Uv{ 0, 48, 0, 48 }, false, true);      // (past its held picture's edge)
        for (int s = 0; s < 2; s++) {
            const int sg = s ? 1 : -1;
            // the leg
            const int lx = sg * W(9);
            tube(m[N.thigh[s]], { ring_y(lx, 92, 0, 6, 6), ring_y(lx, 70, 0, 6, 6), ring_y(lx, 48, 0, 5, 5) }, Uv{ 0, 64, 0, 32 }, false, false);     // (mirrored: two laps)
            tube(m[N.shin[s]], { ring_y(lx, 48, 0, 5, 5), ring_y(lx, 28, 0, 5, 5), ring_y(lx, 8, 0, 4, 4) }, Uv{ 0, 32, 0, 64 }, false, false);       // (repeated: two laps)
            tube(m[N.foot[s]], { ring_y(lx, 8, 5, 4, 10), ring_y(lx, 0, 5, 4, 10) }, one, true, true);
            patch(m[1], ring_y(lx, 92, 0, 6, 6), one);                                      // the hip's socket: the thigh's ring
            // the arm: hanging, or out to the side
            std::vector<Ring> up, fore, palm, fingers;
            if (!opt_.arms_out) {
                const int ax = sg * (W(17) + 4);
                up = { ring_y(ax, 148, 0, 4, 4), ring_y(ax, 134, 0, 4, 4), ring_y(ax, 120, 0, 3, 3) };
                fore = { ring_y(ax, 120, 0, 3, 3), ring_y(ax, 106, 0, 3, 3), ring_y(ax, 94, 0, 3, 3) };
                palm = { ring_y(ax, 94, 0, 3, 3), ring_y(ax, 86, 0, 3, 2) };
                fingers = { ring_y(ax, 86, 0, 3, 2), ring_y(ax, 78, 0, 2, 2) };
            } else {
                const int x0 = sg * W(17);
                up = { ring_x(x0, 146, 0, 4, 4), ring_x(x0 + sg * 14, 146, 0, 4, 4), ring_x(x0 + sg * 28, 146, 0, 3, 3) };
                fore = { ring_x(x0 + sg * 28, 146, 0, 3, 3), ring_x(x0 + sg * 42, 146, 0, 3, 3), ring_x(x0 + sg * 54, 146, 0, 3, 3) };
                palm = { ring_x(x0 + sg * 54, 146, 0, 3, 3), ring_x(x0 + sg * 62, 146, 0, 2, 3) };
                fingers = { ring_x(x0 + sg * 62, 146, 0, 2, 3), ring_x(x0 + sg * 70, 146, 0, 2, 2) };
            }
            tube(m[N.upper[s]], up, Uv{ 16, 48, 0, 64 }, false, false);
            tube(m[s ? PART_L_FOREARM : PART_R_FOREARM], fore, one, false, false);
            tube(m[s ? PART_L_PALM : PART_R_PALM], palm, one, false, false);
            tube(m[s ? PART_L_FINGERS : PART_R_FINGERS], fingers, one, false, true);
            patch(m[N.chest], up[0], shirt);                                                // the shoulder's socket: the arm's ring
        }
        for (auto& [k, mesh] : m) {
            if (opt_.faces_minus_z) for (auto& v : mesh.v) { v[0] = -v[0]; v[2] = -v[2]; }      // (a half turn about y)
            const bool foot = k == N.foot[0] || k == N.foot[1], sleeve = k == N.upper[0] || k == N.upper[1];
            files_[F_MESH + uint32_t(body) * 0x40u + uint32_t(k)] = encode_mesh(mesh, foot, sleeve ? 0x10 : 0);     // (feet: 16-bit picture places; sleeves: high bits)
        }
    }
    FakeOptions opt_;
    std::map<uint32_t, Bytes> files_;
    std::vector<Looks> stock_;
};

// ---- skeletons and poses ---------------------------------------------------------------------------------------------------------
std::array<Skeleton, GROUPS> reference_skeletons() { std::array<Skeleton, GROUPS> s; s.fill(Skeleton::reference()); return s; }
// A body unlike body 0: its bones in another order, an unnamed bone among them, a little bigger and standing elsewhere.
Skeleton other_body() {
    const Skeleton r = Skeleton::reference();
    std::vector<RigBone> b;
    b.push_back({ "prop", -1, { 0, 0, 0 } });
    std::map<std::string, int> at;
    for (int i = NAMED_BONES - 1; i >= 0; i--) { at[r.bones[size_t(i)].name] = int(b.size()); b.push_back(r.bones[size_t(i)]); }
    for (size_t i = 1; i < b.size(); i++) {
        const int p = r.bones[size_t(NAMED_BONES - int(i))].parent;
        b[i].parent = p < 0 ? -1 : at[r.bones[size_t(p)].name];
        for (size_t k = 0; k < 3; k++) b[i].bind[k] = b[i].bind[k] * 1.04f + (k == 0 ? 0.0f : k == 1 ? 2.0f : -1.5f);
    }
    Skeleton s; std::string why;
    if (!Skeleton::make(b, 93.0f * 1.04f + 2.0f, -93.0f * 1.04f + 2.0f, s, why)) { std::printf("other_body: %s\n", why.c_str()); std::exit(2); }
    return s;
}

// Row-vector 4x4s, as wwe13_motion's (the translation in the last row).
Mat4 ident() { return { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 }; }
Mat4 mul(const Mat4& b, const Mat4& a) { Mat4 o{}; for (size_t i = 0; i < 4; i++) for (size_t j = 0; j < 4; j++) for (size_t k = 0; k < 4; k++) o[4 * i + j] += b[4 * i + k] * a[4 * k + j]; return o; }
Mat4 translate(const Vec3& t) { Mat4 m = ident(); m[12] = t[0]; m[13] = t[1]; m[14] = t[2]; return m; }
Mat4 rotate(int axis, float a) {
    const float c = std::cos(a), s = std::sin(a);
    if (axis == 0) return { 1, 0, 0, 0, 0, c, s, 0, 0, -s, c, 0, 0, 0, 0, 1 };
    if (axis == 1) return { c, 0, -s, 0, 0, 1, 0, 0, s, 0, c, 0, 0, 0, 0, 1 };
    return { c, s, 0, 0, -s, c, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
}
struct Turn { Bone bone; int axis; float angle; };
// A pose as wwe13_motion::Player::pose gives it: world = local . parent's world, skin = the bind's inverse . world.
void pose(const Skeleton& sk, const std::vector<Turn>& turns, std::vector<Mat4>& world, std::vector<Mat4>& skinm) {
    const size_t n = sk.bones.size();
    world.assign(n, ident()); skinm.assign(n, ident());
    std::vector<bool> done(n, false);
    for (size_t pass = 0; pass < n; pass++)
        for (size_t i = 0; i < n; i++) {
            const int p = sk.bones[i].parent;
            if (done[i] || (p >= 0 && !done[size_t(p)])) continue;
            Mat4 local = ident();
            for (const Turn& t : turns) if (sk.at[size_t(t.bone)] == int(i)) local = mul(rotate(t.axis, t.angle), local);
            const Vec3 from = p < 0 ? Vec3{ 0, 0, 0 } : sk.bones[size_t(p)].bind;
            local = mul(local, translate({ sk.bones[i].bind[0] - from[0], sk.bones[i].bind[1] - from[1], sk.bones[i].bind[2] - from[2] }));
            world[i] = p < 0 ? local : mul(local, world[size_t(p)]);
            skinm[i] = mul(translate({ -sk.bones[i].bind[0], -sk.bones[i].bind[1], -sk.bones[i].bind[2] }), world[i]);
            done[i] = true;
        }
}
// (y is down and the right arm lies along -x: a turn about z by +a lifts the right arm, by -a the left)
const std::vector<std::vector<Turn>> POSES = {
    {},                                                                                       // the bind pose
    { { R_NINOUDE, 2, 1.40f }, { L_NINOUDE, 2, -1.40f }, { R_KOTE, 2, 0.5f }, { L_KOTE, 2, -0.5f } },      // both arms up: holding a sign high
    { { R_NINOUDE, 2, -1.35f }, { L_NINOUDE, 2, 1.35f } },                                    // both arms hanging
    { { R_NINOUDE, 2, 1.2f }, { R_KOTE, 1, 0.9f }, { R_TE, 0, 0.6f }, { L_NINOUDE, 2, 1.3f }, { KOSHI, 0, 0.35f }, { KUBI, 0, -0.3f }, { ATAMA, 1, 0.5f } },   // pumping a fist, leaning
    { { KOSHI, 0, 0.6f }, { MUNE, 0, 0.3f }, { R_MOMO, 0, -0.4f }, { R_SUNE, 0, 0.7f }, { L_NINOUDE, 2, -1.5f }, { R_NINOUDE, 0, 0.8f }, { R_SAKOTSU, 2, 0.3f } },   // over the guardrail
};
float dist(const Vec3& a, const Vec3& b) { return std::sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2])); }
Vec3 centre(const std::vector<Vec3>& p, const std::vector<uint32_t>& of) { Vec3 c{ 0, 0, 0 }; for (uint32_t i : of) for (size_t k = 0; k < 3; k++) c[k] += p[i][k] / float(of.size()); return c; }

// ---- the checks -------------------------------------------------------------------------------------------------------------------
void check_fan(const Archetype& f, const Skeleton& sk, const char* what) {
    const RigMesh& m = f.mesh;
    const float tall = sk.foot_y - sk.head_y, unit = tall / 186.0f;
    // 1 the T-pose's bounds
    CHECK_MSG(std::fabs(m.hi[1] - sk.foot_y) < 0.05f * unit, "%s: soles at %g, the floor at %g", what, m.hi[1], sk.foot_y);
    CHECK_MSG(std::fabs(m.skull_top - sk.head_y) < 0.05f * unit, "%s: head top %g, the body's %g", what, m.skull_top, sk.head_y);
    CHECK_MSG(m.lo[1] >= sk.head_y - 8.0f * unit, "%s: stands %g above the head's top", what, sk.head_y - m.lo[1]);
    CHECK_MSG(m.lo[0] > sk.pos(R_TE)[0] - 22.0f * unit && m.lo[0] < sk.pos(R_TE)[0] - 5.0f * unit, "%s: right fingertips at x %g", what, m.lo[0]);
    CHECK_MSG(m.hi[0] < sk.pos(L_TE)[0] + 22.0f * unit && m.hi[0] > sk.pos(L_TE)[0] + 5.0f * unit, "%s: left fingertips at x %g", what, m.hi[0]);
    CHECK_MSG(m.lo[2] > -30.0f * unit && m.hi[2] < 30.0f * unit, "%s: z %g .. %g", what, m.lo[2], m.hi[2]);
    Vec3 face{ 0, 0, 0 }; int face_n = 0;
    for (const RigVertex& v : m.v) {
        // arms out along x at the shoulders' height, legs under the hips
        if (v.seg == Seg::HandR || v.seg == Seg::ForearmR) CHECK(v.p[0] < sk.pos(R_KOTE)[0] + 2.0f * unit && std::fabs(v.p[1] - sk.pos(R_KOTE)[1]) < 9.0f * unit);
        if (v.seg == Seg::HandL || v.seg == Seg::ForearmL) CHECK(v.p[0] > sk.pos(L_KOTE)[0] - 2.0f * unit && std::fabs(v.p[1] - sk.pos(L_KOTE)[1]) < 9.0f * unit);
        if (v.seg == Seg::ShinR || v.seg == Seg::FootR) CHECK(v.p[1] > sk.pos(R_SUNE)[1] - 1.0f * unit && v.p[0] < 0);
        if (v.seg == Seg::ShinL || v.seg == Seg::FootL) CHECK(v.p[1] > sk.pos(L_SUNE)[1] - 1.0f * unit && v.p[0] > 0);
        if (v.seg == Seg::Head) CHECK(v.p[1] < sk.pos(KUBI)[1] + 1.0f * unit);
        if (v.part == 20) { for (size_t k = 0; k < 3; k++) face[k] += v.p[k]; face_n++; }
        // 2 the weights
        CHECK(v.w1 <= WEIGHT_ONE);
        CHECK(weight0(v) + weight1(v) == 1.0f);
        CHECK(weight0(v) >= 0.0f && weight1(v) >= 0.0f);
        for (uint8_t b : v.bone) {
            CHECK(size_t(b) < sk.bones.size());
            bool carries = false;
            for (int n = 0; n < NAMED_BONES; n++) carries = carries || (n != R_SAKOTSU && n != L_SAKOTSU && sk.at[size_t(n)] == int(b));
            CHECK_MSG(carries, "%s: a point on bone %d (%s)", what, int(b), size_t(b) < sk.bones.size() ? sk.bones[b].name.c_str() : "?");
        }
        CHECK(v.u >= 0.0f && v.u <= 1.0f && v.v >= 0.0f && v.v <= 1.0f);
        CHECK(std::fabs(std::sqrt(v.n[0] * v.n[0] + v.n[1] * v.n[1] + v.n[2] * v.n[2]) - 1.0f) < 1e-3f);
        CHECK(v.shade >= 150);
    }
    CHECK(face_n > 0);
    if (face_n) CHECK_MSG(face[2] / float(face_n) < sk.pos(ATAMA)[2] - 5.0f * unit, "%s: the face isn't at the front (-z): z %g", what, face[2] / float(face_n));
    // every bone that carries points has some
    for (int n = 0; n < NAMED_BONES; n++) {
        if (n == R_SAKOTSU || n == L_SAKOTSU) continue;
        bool any = false;
        for (const RigVertex& v : m.v) any = any || v.bone[0] == sk.at[size_t(n)] || (v.w1 && v.bone[1] == sk.at[size_t(n)]);
        CHECK_MSG(any, "%s: no point on %s", what, bone_name(Bone(n)));
    }
    // a hand's points past its wrist's blend are the hand bone's alone
    for (const RigVertex& v : m.v) {
        if (v.seg == Seg::HandR && v.p[0] < sk.pos(R_TE)[0] - 6.0f * unit) CHECK(v.w1 == 0 && v.bone[0] == sk.at[R_TE]);
        if (v.seg == Seg::HandL && v.p[0] > sk.pos(L_TE)[0] + 6.0f * unit) CHECK(v.w1 == 0 && v.bone[0] == sk.at[L_TE]);
    }
    CHECK(m.idx.size() % 3 == 0 && !m.idx.empty());
    for (uint32_t i : m.idx) CHECK(i < m.v.size());
    CHECK_MSG(m.welded >= 40, "%s: only %d seam points", what, m.welded);
    CHECK_MSG(m.weld_fixed == 0, "%s: %d seam points had different weights", what, m.weld_fixed);
    // 4 r_te, and the seams, bound and posed
    std::vector<Mat4> world, skinm;
    std::vector<Vec3> p;
    for (size_t n = 0; n < POSES.size(); n++) {
        pose(sk, POSES[n], world, skinm);
        skin(m, skinm.data(), skinm.size(), p);
        const Vec3 r_te{ world[size_t(sk.at[R_TE])][12], world[size_t(sk.at[R_TE])][13], world[size_t(sk.at[R_TE])][14] };
        const Vec3 l_te{ world[size_t(sk.at[L_TE])][12], world[size_t(sk.at[L_TE])][13], world[size_t(sk.at[L_TE])][14] };
        CHECK(m.wrist_r.size() >= 4 && m.wrist_l.size() >= 4);
        CHECK_MSG(dist(centre(p, m.wrist_r), r_te) < 0.05f * unit, "%s pose %zu: right wrist %g from r_te", what, n, dist(centre(p, m.wrist_r), r_te));
        CHECK_MSG(dist(centre(p, m.wrist_l), l_te) < 0.05f * unit, "%s pose %zu: left wrist %g from l_te", what, n, dist(centre(p, m.wrist_l), l_te));
        if (n == 1) CHECK_MSG(r_te[1] < sk.pos(ATAMA)[1] && l_te[1] < sk.pos(ATAMA)[1], "%s: the arms-up pose doesn't lift the hands above the head (%g)", what, r_te[1]);
        if (n == 2) CHECK(r_te[1] > sk.pos(KOSHI)[1] && l_te[1] > sk.pos(KOSHI)[1]);
        float gap = 0;
        for (size_t i = 0; i < m.v.size(); i++) gap = std::max(gap, dist(p[i], p[m.seam_of[i]]));
        CHECK_MSG(gap < 1e-3f, "%s pose %zu: a seam opens by %g", what, n, gap);
        if (n == 0) for (size_t i = 0; i < m.v.size(); i++) CHECK(dist(p[i], m.v[i].p) < 1e-3f);      // (the bind pose skins to itself)
        // no triangle torn: an edge at most a few times its bound length
        float worst = 0;
        for (size_t t = 0; t + 2 < m.idx.size(); t += 3)
            for (size_t e = 0; e < 3; e++) {
                const uint32_t a = m.idx[t + e], b = m.idx[t + (e + 1) % 3];
                const float bound = dist(m.v[a].p, m.v[b].p);
                if (bound > 1.0f * unit) worst = std::max(worst, dist(p[a], p[b]) / bound);
            }
        CHECK_MSG(worst < 2.5f, "%s pose %zu: an edge stretched %g times", what, n, worst);
    }
    // 5 the atlas
    CHECK(f.atlas.size() == size_t(ATLAS) * ATLAS * 4);
    bool opaque = true;
    for (size_t i = 3; i < f.atlas.size(); i += 4) opaque = opaque && f.atlas[i] == 255;
    CHECK_MSG(opaque, "%s: the atlas has a see-through texel", what);
    for (size_t a = 0; a < f.tiles.size(); a++) {
        const Tile& t = f.tiles[a];
        CHECK(t.x >= 1 && t.y >= 1 && t.x + t.w + 1 <= ATLAS && t.y + t.h + 1 <= ATLAS && t.w > 0 && t.h > 0);
        for (size_t b = a + 1; b < f.tiles.size(); b++) {
            const Tile& o = f.tiles[b];
            CHECK_MSG(t.x + t.w + 1 <= o.x - 1 || o.x + o.w + 1 <= t.x - 1 || t.y + t.h + 1 <= o.y - 1 || o.y + o.h + 1 <= t.y - 1, "%s: pictures %zu and %zu overlap", what, a, b);
        }
    }
    for (size_t t = 0; t + 2 < m.idx.size(); t += 3) {       // a triangle's three corners in one picture
        bool in_one = false;
        for (const Tile& tl : f.tiles) {
            bool all = true;
            for (size_t e = 0; e < 3; e++) {
                const float x = m.v[m.idx[t + e]].u * ATLAS, y = m.v[m.idx[t + e]].v * ATLAS;
                all = all && x >= float(tl.x) - 1e-3f && x <= float(tl.x + tl.w) + 1e-3f && y >= float(tl.y) - 1e-3f && y <= float(tl.y + tl.h) + 1e-3f;
            }
            in_one = in_one || all;
        }
        CHECK_MSG(in_one, "%s: triangle %zu spans two pictures", what, t / 3);
    }
}

void write_obj(const std::string& path, const RigMesh& m, const std::vector<Vec3>& p) {
    std::ofstream o(path);
    for (size_t i = 0; i < p.size(); i++) o << "v " << p[i][0] << " " << -p[i][1] << " " << -p[i][2] << "\nvt " << m.v[i].u << " " << 1.0f - m.v[i].v << "\n";
    for (size_t t = 0; t + 2 < m.idx.size(); t += 3) o << "f " << m.idx[t] + 1 << "/" << m.idx[t] + 1 << " " << m.idx[t + 1] + 1 << "/" << m.idx[t + 1] + 1 << " " << m.idx[t + 2] + 1 << "/" << m.idx[t + 2] + 1 << "\n";
}

}  // namespace

int main(int argc, char** argv) {
    std::string obj_dir;
    for (int i = 1; i + 1 < argc; i++) if (!std::strcmp(argv[i], "--obj")) obj_dir = argv[i + 1];
    const GenConfig cfg;
    std::string why, report;

    section("the skeleton: PACK_README's body 0 table");
    {
        const Skeleton s = Skeleton::reference();
        CHECK(s.bones.size() == size_t(NAMED_BONES) && NAMED_BONES == 17 && README_RIG_BONES == 18);
        CHECK(s.pos(R_TE) == (Vec3{ -74.71f, -60.11f, 2.79f }) && s.pos(L_TE) == (Vec3{ 74.66f, -60.08f, 2.86f }));
        CHECK(s.pos(R_KOTE) == (Vec3{ -47.84f, -58.37f, 3.71f }) && s.pos(R_NINOUDE) == (Vec3{ -19.60f, -58.86f, 2.79f }));
        CHECK(s.pos(KUBI) == (Vec3{ 0.01f, -66.04f, 0.83f }) && s.pos(ATAMA) == (Vec3{ 0.01f, -71.20f, 0.83f }) && s.pos(MUNE) == (Vec3{ 0.01f, -40.21f, 0.0f }));
        CHECK(s.pos(R_SUNE) == (Vec3{ -12.07f, 50.51f, 0.0f }) && s.pos(L_MOMO) == (Vec3{ 11.33f, -1.21f, 0.0f }) && s.pos(KOSHI) == (Vec3{ 0.0f, -14.70f, 0.0f }));
        CHECK(s.foot_y == 93.0f && s.head_y == -93.0f && s.foot_y - s.head_y == 186.0f);
        CHECK(std::string(bone_name(R_TE)) == "r_te" && s.bones[size_t(s.at[R_TE])].name == "r_te");
        Skeleton bad;
        std::vector<RigBone> missing = s.bones; missing.pop_back();
        CHECK(!Skeleton::make(missing, 93, -93, bad, why) && why.find("atama") != std::string::npos);
        std::vector<RigBone> upside = s.bones; for (RigBone& b : upside) b.bind[1] = -b.bind[1];
        CHECK(!Skeleton::make(upside, 93, -93, bad, why));
    }

    section("the model's parts as the ROM has them (extract_parts)");
    const FakeRom rom{ FakeOptions{} };
    {
        Looks k; k[BODY] = 0; k[SKIN] = 3; k[FACE] = 83; k[UPPER] = 38; k[RING] = 20; k[HAIR] = 4; k[BOOTS] = 2;
        Bytes desc; std::vector<RawPart> raw;
        CHECK(rom.build_model(k, desc, why) && extract_parts(rom, desc, raw, why));
        CHECK_MSG(raw.size() == 20, "%zu parts", raw.size());
        CHECK(!is_female(desc));
        Looks kw = k; kw[BODY] = 9;
        Bytes dw; CHECK(rom.build_model(kw, dw, why) && is_female(dw));
        float lo = 1e30f, hi = -1e30f;
        for (const RawPart& p : raw) {
            for (const Vec3& v : p.pos) { lo = std::min(lo, v[1]); hi = std::max(hi, v[1]); }
            CHECK(p.rgba.size() == size_t(p.tw) * p.th * 4 && p.st.size() == p.pos.size() && !p.tris.empty());
            for (size_t i = 3; i < p.rgba.size(); i += 4) CHECK(p.rgba[i] == 255);
            if (p.k == 20) {                                  // the face: its palette's alpha bit is clear, its colour kept, skin row 3
                CHECK(p.tw == 32 && p.th == 32);
                CHECK(p.rgba[0] == c8(83 & 31) && p.rgba[1] == c8(83 >> 5) && p.rgba[2] == c8(3) && p.rgba[3] == 255);
            }
            if (p.k == 11) CHECK(p.rgba[0] == c8(10 + 2 * 3) && p.rgba[1] == c8(6 + 2 * 3) && p.rgba[2] == c8(4 + 3));      // (the forearm's skin: palette row 3)
            if (p.k == NUMBERING_A.chest) CHECK(p.tw == 64 && p.th == 64 && p.rgba[0] == c8(38 & 31) && p.rgba[2] == c8(16));      // (8 bits a texel)
            if (p.k == NUMBERING_A.thigh[0]) CHECK(p.wrap_s == 1 && p.wrap_t == 0);
            if (p.k == 21) CHECK(p.wrap_s == 2 && p.wrap_t == 2);
            if (p.k == NUMBERING_A.upper[0]) { float s0 = 1e9f, s1 = -1e9f; for (const auto& st : p.st) { s0 = std::min(s0, st[0]); s1 = std::max(s1, st[0]); } CHECK(s0 == 16.0f && s1 == 48.0f); }   // (the high bits)
            if (p.k == NUMBERING_A.foot[0]) { float t1 = -1e9f; for (const auto& st : p.st) t1 = std::max(t1, st[1]); CHECK(t1 == 32.0f); }      // (16-bit picture places)
        }
        CHECK(lo == 0.0f && hi == 184.0f);
        Bytes cut(desc.begin(), desc.begin() + 0x100);
        CHECK(!extract_parts(rom, cut, raw, why));
        CHECK(k.unpacked().size() == size_t(LOOKS_SIZE) && k.unpacked()[0x0F] == 83 && k.unpacked()[0x06] == 38 && k.unpacked()[0x03] == 20 && k.unpacked()[0x01] == 3);
    }

    section("the atlas (pack_atlas)");
    {
        // a mirrored picture laid out two laps across, a held one once, the same picture once for two parts
        auto part = [](int k, int w, int h, int ws, int wt, float s1, float t1, uint64_t id) {
            RawPart p; p.k = k; p.tw = w; p.th = h; p.wrap_s = ws; p.wrap_t = wt; p.tex_id = id;
            p.rgba.resize(size_t(w) * h * 4, 255);
            for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { p.rgba[(size_t(y) * w + x) * 4] = uint8_t(10 * x + k); p.rgba[(size_t(y) * w + x) * 4 + 1] = uint8_t(10 * y); }
            p.pos = { { 0, 0, 0 }, { 1, 0, 0 }, { 0, 1, 0 } }; p.st = { { 0, 0 }, { s1, 0 }, { 0, t1 } }; p.tris = { { 0, 1, 2 } };
            return p;
        };
        std::vector<RawPart> raw = { part(6, 4, 2, 1, 0, 8, 2, 111), part(7, 4, 2, 2, 2, 9, 5, 222), part(8, 4, 2, 0, 0, 4, 6, 333), part(13, 4, 2, 1, 0, 8, 2, 111) };
        raw[3].rgba = raw[0].rgba;
        std::vector<SrcPart> parts; std::vector<uint8_t> atlas; std::vector<Tile> tiles;
        CHECK(pack_atlas(raw, parts, atlas, tiles, why));
        CHECK_MSG(tiles.size() == 3, "%zu pictures", tiles.size());
        auto at = [&](float u, float v, int dx) { return atlas[(size_t(std::lround(v * ATLAS)) * ATLAS + size_t(std::lround(u * ATLAS)) + size_t(dx)) * 4]; };
        // mirrored: texels 0 1 2 3 then 3 2 1 0 (red 10 x + 6)
        for (int x = 0; x < 8; x++) CHECK(at(parts[0].uv[0][0], parts[0].uv[0][1], x) == uint8_t(10 * (x < 4 ? x : 7 - x) + 6));
        CHECK(std::fabs((parts[0].uv[1][0] - parts[0].uv[0][0]) * ATLAS - 8.0f) < 1e-3f);
        CHECK(parts[3].uv[0] == parts[0].uv[0] && parts[3].uv[1] == parts[0].uv[1]);                 // (the same picture: the same place)
        // held: one lap, a point past its edge put on the edge
        CHECK(std::fabs((parts[1].uv[1][0] - parts[1].uv[0][0]) * ATLAS - 4.0f) < 1e-3f && std::fabs((parts[1].uv[2][1] - parts[1].uv[0][1]) * ATLAS - 2.0f) < 1e-3f);
        // repeated down: three laps
        CHECK(std::fabs((parts[2].uv[2][1] - parts[2].uv[0][1]) * ATLAS - 6.0f) < 1e-3f);
        for (int y = 0; y < 6; y++) CHECK(atlas[((size_t(std::lround(parts[2].uv[0][1] * ATLAS)) + size_t(y)) * ATLAS + size_t(std::lround(parts[2].uv[0][0] * ATLAS))) * 4 + 1] == uint8_t(10 * (y % 2)));
        // the gutter: a picture's own edge texel again
        CHECK(atlas[(size_t(tiles[0].y) * ATLAS + size_t(tiles[0].x - 1)) * 4] == atlas[(size_t(tiles[0].y) * ATLAS + size_t(tiles[0].x)) * 4]);
        for (size_t i = 3; i < atlas.size(); i += 4) CHECK(atlas[i] == 255);

        // too many pictures for one atlas: halved until they fit, the head's and the face's last
        std::vector<RawPart> many;
        for (int i = 0; i < 22; i++) many.push_back(part(i == 0 ? 5 : i == 1 ? 20 : i < 20 ? i : i + 2, 64, 64, 0, 0, 64, 64, 1000 + uint64_t(i)));
        CHECK(pack_atlas(many, parts, atlas, tiles, why));
        CHECK(tiles.size() == 22);
        int halved = 0;
        for (const Tile& t : tiles) halved += t.shrunk > 0;
        CHECK_MSG(halved > 0 && tiles[0].shrunk == 0 && tiles[1].shrunk == 0 && tiles[0].w == 64, "%d halved, the head's %d times", halved, tiles[0].shrunk);
        for (size_t i = 0; i < many.size(); i++) CHECK(std::fabs((parts[i].uv[1][0] - parts[i].uv[0][0]) * ATLAS - float(tiles[i].w)) < 1e-3f);
        std::vector<RawPart> huge;
        for (int i = 0; i < 27; i++) huge.push_back(part(1 + i, 256, 256, 0, 0, 256, 256, 5000 + uint64_t(i)));
        CHECK(pack_atlas(huge, parts, atlas, tiles, why));                                            // (each down to fit)
    }

    section("the roster's audit");
    {
        Audit A;
        CHECK(audit(rom, cfg, A, why));
        CHECK(A.stock_costumes == 256);
        CHECK(A.male_faces == cfg.male_faces && A.dropped_faces.empty());
        CHECK(A.female_faces_audited && A.female_faces == (std::vector<uint8_t>{ 107, 108, 109, 110, 111, 112, 113, 114, 115, 116, 117 }));
        for (const Looks& k : rom.stock()) { CHECK(A.stock_faces.count(k[FACE]) == 1); }
        for (uint8_t f : A.male_faces) CHECK(!A.stock_faces.count(f));
        for (uint8_t f : A.female_faces) CHECK(!A.stock_faces.count(f));
        CHECK(A.male_body == 0);
        CHECK_MSG(A.female_body == 10, "the women's body %d", A.female_body);                       // (the slimmest; not on the roster: found by building)
        CHECK(A.female_bodies == (std::set<uint8_t>{ 8, 9 }));
        CHECK(A.boots == 2);
        CHECK(!A.heads[0].empty() && !A.heads[1].empty() && A.heads[1][0] >= 10 && A.heads[0][0] <= 2);
        CHECK(A.text().find("107") != std::string::npos);
    }

    section("the 18 fans (generate), on PACK_README's skeleton");
    const std::array<Skeleton, GROUPS> ref = reference_skeletons();
    Pool pool;
    {
        const bool ok = generate(rom, cfg, ref, pool, why, &report);
        CHECK_MSG(ok, "%s", why.c_str());
        if (!ok) { std::printf("%s", report.c_str()); return 1; }
        CHECK(validate(pool, ref, nullptr, why));
        std::set<uint8_t> stock_faces, worn[2];
        for (const Looks& k : rom.stock()) stock_faces.insert(k[FACE]);
        int women = 0;
        for (int a = 0; a < ARCHETYPES; a++) {
            const Archetype& f = pool.fans[size_t(a)];
            char what[32]; std::snprintf(what, sizeof what, "fan %d.%d", a / VARIANTS, a % VARIANTS);
            CHECK(f.group == a / VARIANTS && f.variant == a % VARIANTS && &pool.fan(f.group, f.variant) == &f);      // (w13s_tex_[g * 3 + pic], 1 : 1)
            // 3 no stock wrestler's face
            CHECK_MSG(!stock_faces.count(f.looks[FACE]), "%s wears stock face %d", what, int(f.looks[FACE]));
            const bool woman = f.sex == Sex::Female;
            women += woman;
            CHECK(woman ? f.looks[FACE] >= 107 : std::find(cfg.male_faces.begin(), cfg.male_faces.end(), f.looks[FACE]) != cfg.male_faces.end());
            CHECK_MSG(worn[woman].insert(f.looks[FACE]).second, "%s shares its face %d", what, int(f.looks[FACE]));
            CHECK(f.looks[BODY] == (woman ? 10 : 0));
            CHECK(f.looks[UPPER] == 38 || f.looks[UPPER] == 28);
            CHECK(f.looks[RING] == 20 || f.looks[RING] == 56);
            CHECK(f.looks[MASK] == 0 && f.looks[HAT] == 0 && f.looks[WEAPON] == 0 && f.looks[GLOVES] == 0 && f.looks[ENTR] == 0);
            CHECK(!woman || f.looks[FACIAL_HAIR] == 0);
            check_fan(f, ref[size_t(f.group)], what);
            // the face's picture in the atlas: the face's own colour, opaque
            for (const RigVertex& v : f.mesh.v)
                if (v.part == 20) {
                    const size_t x = std::min<size_t>(ATLAS - 1, size_t(v.u * ATLAS)), y = std::min<size_t>(ATLAS - 1, size_t(v.v * ATLAS));
                    const uint8_t* t = &f.atlas[(y * ATLAS + x) * 4];
                    CHECK_MSG(t[0] == c8(f.looks[FACE] & 31) && t[1] == c8(f.looks[FACE] >> 5) && t[2] == c8(f.looks[SKIN]) && t[3] == 255, "%s: its face's texel %d %d %d %d", what, t[0], t[1], t[2], t[3]);
                }
        }
        CHECK_MSG(women == GROUPS, "%d women", women);                                              // (one of each group's three)
        for (int g = 0; g < GROUPS; g++) CHECK((pool.fan(g, 0).sex == Sex::Female) + (pool.fan(g, 1).sex == Sex::Female) + (pool.fan(g, 2).sex == Sex::Female) == 1);
        std::set<uint8_t> skins, hairs;
        for (const Archetype& f : pool.fans) { skins.insert(f.looks[SKIN]); hairs.insert(f.looks[HAIR]); }
        CHECK(skins.size() >= 3 && hairs.size() >= 4);                                               // (varied skin tones and hair)
        CHECK(report.find("fan 5.2") != std::string::npos);
        // the skinning is wwe13_body::skin's sum, in doubles
        std::vector<Mat4> world, skinm; std::vector<Vec3> p;
        pose(ref[0], POSES[3], world, skinm);
        skin(pool.fans[0].mesh, skinm.data(), skinm.size(), p);
        for (size_t i = 0; i < p.size(); i++) {
            const RigVertex& v = pool.fans[0].mesh.v[i];
            double o[3] = { 0, 0, 0 };
            const double w[2] = { 1.0 - double(v.w1) / 4096.0, double(v.w1) / 4096.0 };
            for (int b = 0; b < 2; b++) { const Mat4& M = skinm[v.bone[b]]; for (size_t c = 0; c < 3; c++) o[c] += w[b] * (double(v.p[0]) * M[c] + double(v.p[1]) * M[4 + c] + double(v.p[2]) * M[8 + c] + M[12 + c]); }
            CHECK(std::fabs(o[0] - p[i][0]) < 1e-3 && std::fabs(o[1] - p[i][1]) < 1e-3 && std::fabs(o[2] - p[i][2]) < 1e-3);
        }
        if (!obj_dir.empty()) {
            CHECK(dump(pool, obj_dir, why));
            pose(ref[0], POSES[1], world, skinm); skin(pool.fans[0].mesh, skinm.data(), skinm.size(), p);
            write_obj(obj_dir + "/fan_0_0_arms_up.obj", pool.fans[0].mesh, p);
        }
    }

    section("the same seed and ROM: the same crowd; the pool file");
    {
        Pool again;
        CHECK(generate(rom, cfg, ref, again, why));
        CHECK(again.key == pool.key);
        const std::filesystem::path a = std::filesystem::temp_directory_path() / "aki_crowd_test_a.akic", b = std::filesystem::temp_directory_path() / "aki_crowd_test_b.akic";
        CHECK(save(pool, a, why) && save(again, b, why));
        auto bytes = [](const std::filesystem::path& p) { std::ifstream in(p, std::ios::binary); return Bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>()); };
        const Bytes fa = bytes(a);
        CHECK(!fa.empty() && fa == bytes(b));
        Pool back;
        CHECK(load(a, back, why) && back.key == pool.key && validate(back, ref, nullptr, why));
        CHECK(save(back, b, why) && bytes(b) == fa);
        for (int i = 0; i < ARCHETYPES; i++) CHECK(back.fans[size_t(i)].looks == pool.fans[size_t(i)].looks && back.fans[size_t(i)].atlas == pool.fans[size_t(i)].atlas);
        Bytes cut(fa.begin(), fa.begin() + std::ptrdiff_t(fa.size() / 2));
        { std::ofstream o(b, std::ios::binary | std::ios::trunc); o.write(reinterpret_cast<const char*>(cut.data()), std::streamsize(cut.size())); }
        CHECK(!load(b, back, why));
        GenConfig other = cfg; other.seed = 7;
        Pool p7;
        CHECK(generate(rom, other, ref, p7, why) && p7.key != pool.key);
        bool differs = false;
        for (int i = 0; i < ARCHETYPES; i++) differs = differs || !(p7.fans[size_t(i)].looks == pool.fans[size_t(i)].looks);
        CHECK(differs);
        std::filesystem::remove(a); std::filesystem::remove(b);
        // the pool to look at: 18 x (obj, mtl, tga)
        const std::filesystem::path d = std::filesystem::temp_directory_path() / "aki_crowd_test_dump";
        CHECK(dump(pool, d, why));
        CHECK(std::filesystem::file_size(d / "fan_5_2.tga") == 18u + size_t(ATLAS) * ATLAS * 4 && std::filesystem::file_size(d / "fan_0_0.obj") > 1000);
        std::filesystem::remove_all(d);
    }

    section("a ROM the configured faces are wrong for: none of its stock faces worn");
    {
        FakeOptions o; o.stock_extra_faces = { 83, 110, 3 }; o.broken_face = 43;
        const FakeRom bad(o);
        Audit A;
        CHECK(audit(bad, cfg, A, why));
        CHECK(A.dropped_faces == (std::vector<uint8_t>{ 3, 83 }));
        Pool p;
        CHECK_MSG(generate(bad, cfg, ref, p, why, &report), "%s", why.c_str());
        std::set<uint8_t> stock_faces;
        for (const Looks& k : bad.stock()) stock_faces.insert(k[FACE]);
        CHECK(stock_faces.count(83) && stock_faces.count(110) && stock_faces.count(3));
        for (const Archetype& f : p.fans) CHECK(!stock_faces.count(f.looks[FACE]) && f.looks[FACE] != 83 && f.looks[FACE] != 110 && f.looks[FACE] != 3 && f.looks[FACE] != 43);
        CHECK(report.find("no such face") != std::string::npos);                                     // (the face that won't build: drawn again)
        CHECK(validate(p, ref, &stock_faces, why));
        Pool tampered = p; tampered.fans[4].looks[FACE] = 83;
        CHECK(!validate(tampered, ref, &stock_faces, why) && why.find("stock face 83") != std::string::npos);
        // every configured face a stock one: no crowd (the game keeps WWE '13's own)
        FakeOptions all; for (uint8_t f : cfg.male_faces) all.stock_extra_faces.push_back(f);
        CHECK(!generate(FakeRom(all), cfg, ref, p, why));
        // a roster with no women: an all-male crowd
        FakeOptions men; men.women = false;
        GenConfig only_men = cfg; only_men.female_faces = { 200 };
        CHECK(generate(FakeRom(men), only_men, ref, p, why));
        for (const Archetype& f : p.fans) CHECK(f.sex == Sex::Male);
    }

    section("the other rest pose (arms out), the model facing the other way, another numbering, another body");
    {
        std::array<Skeleton, GROUPS> mixed = ref;
        mixed[3] = other_body();
        CHECK(mixed[3].bones.size() == 18 && mixed[3].at[R_TE] != ref[0].at[R_TE]);
        FakeOptions variants[3];
        variants[0].arms_out = true;
        variants[1].faces_minus_z = true; variants[1].numbering = NUMBERING_B;
        variants[2].arms_out = true; variants[2].faces_minus_z = true; variants[2].numbering = NUMBERING_B;
        for (const FakeOptions& o : variants) {
            Pool p;
            const bool ok = generate(FakeRom(o), cfg, mixed, p, why, &report);
            CHECK_MSG(ok, "%s", why.c_str());
            if (!ok) continue;
            CHECK(validate(p, mixed, nullptr, why));
            for (const Archetype& f : p.fans) {
                char what[48]; std::snprintf(what, sizeof what, "%s%s fan %d.%d", o.arms_out ? "arms-out" : "arms-down", o.faces_minus_z ? " turned" : "", f.group, f.variant);
                check_fan(f, mixed[size_t(f.group)], what);
            }
            // the same person whichever way the ROM's model rests or faces: bound, the same height and reach
            CHECK(std::fabs(p.fans[0].mesh.lo[0] - pool.fans[0].mesh.lo[0]) < 1.5f && std::fabs(p.fans[0].mesh.hi[1] - pool.fans[0].mesh.hi[1]) < 0.01f);
        }
        Pool wrong;
        CHECK(!validate(pool, mixed, nullptr, why));                                                   // (a pool bound to another body is not this body's)
        (void)wrong;
    }

    section("what the rig refuses (the game then keeps WWE '13's own fans)");
    {
        Looks k; k[FACE] = 83; k[UPPER] = 38; k[RING] = 20; k[BOOTS] = 2;
        Bytes desc; std::vector<RawPart> raw; std::vector<SrcPart> parts; std::vector<uint8_t> atlas; std::vector<Tile> tiles;
        CHECK(rom.build_model(k, desc, why) && extract_parts(rom, desc, raw, why) && pack_atlas(raw, parts, atlas, tiles, why));
        RigMesh m;
        CHECK(assemble(parts, ref[0], RigConfig{}, m, why));
        std::vector<SrcPart> c = parts;
        CHECK(classify(c, why));
        std::map<int, Seg> seg;
        for (const SrcPart& p : c) seg[p.k] = p.seg;
        CHECK(seg[1] == Seg::Pelvis && seg[2] == Seg::Torso && seg[3] == Seg::Torso && seg[5] == Seg::Head && seg[20] == Seg::Head && seg[21] == Seg::Head);
        CHECK(seg[6] == Seg::ThighR && seg[7] == Seg::ShinR && seg[8] == Seg::FootR && seg[13] == Seg::ThighL && seg[14] == Seg::ShinL && seg[19] == Seg::FootL);
        CHECK(seg[12] == Seg::UpperArmR && seg[15] == Seg::UpperArmL && seg[PART_R_FOREARM] == Seg::ForearmR && seg[PART_R_PALM] == Seg::HandR && seg[PART_R_FINGERS] == Seg::HandR && seg[PART_L_FINGERS] == Seg::HandL);
        // parts each about their own joint (not one shared space): refused, not guessed
        std::vector<SrcPart> heap = parts;
        for (SrcPart& p : heap) { Vec3 mid{ 0, 0, 0 }; for (const Vec3& v : p.pos) for (size_t i = 0; i < 3; i++) mid[i] += v[i] / float(p.pos.size()); for (Vec3& v : p.pos) for (size_t i = 0; i < 3; i++) v[i] -= mid[i]; }
        CHECK(!assemble(heap, ref[0], RigConfig{}, m, why) && why.find("shared space") != std::string::npos);
        std::vector<SrcPart> no_arm;
        for (const SrcPart& p : parts) if (p.k != 11) no_arm.push_back(p);
        CHECK(!assemble(no_arm, ref[0], RigConfig{}, m, why) && why.find("part 11") != std::string::npos);
        std::vector<SrcPart> no_leg;
        for (const SrcPart& p : parts) if (p.k != 7 && p.k != 8) no_leg.push_back(p);
        CHECK(!assemble(no_leg, ref[0], RigConfig{}, m, why));
        std::vector<SrcPart> bad_tri = parts; bad_tri[0].tris[0][0] = 9999;
        CHECK(!assemble(bad_tri, ref[0], RigConfig{}, m, why));
        // a point three parts share (both thighs and the pelvis, between the legs): the pelvis's bone alone, and still one point posed
        std::vector<SrcPart> crotch = parts;
        for (SrcPart& p : crotch)
            if (p.k == 1 || p.k == 6 || p.k == 13) for (Vec3& v : p.pos) if (v[1] == 92.0f && std::fabs(v[0]) == 3.0f) v[0] = 0.0f;
        RigMesh cm;
        CHECK(assemble(crotch, ref[0], RigConfig{}, cm, why));
        CHECK_MSG(cm.weld_fixed > 0, "%d settled", cm.weld_fixed);
        int shared = 0;
        for (const RigVertex& v : cm.v) if ((v.seg == Seg::ThighR || v.seg == Seg::ThighL) && std::fabs(v.p[0]) < 1.0f && v.p[1] < 0.0f) { shared++; CHECK(v.w1 == 0 && v.bone[0] == ref[0].at[ROOT]); }
        CHECK(shared == 4);
        for (const auto& turns : POSES) {
            std::vector<Mat4> world, skinm; std::vector<Vec3> q;
            pose(ref[0], turns, world, skinm); skin(cm, skinm.data(), skinm.size(), q);
            for (size_t i = 0; i < q.size(); i++) CHECK(dist(q[i], q[cm.seam_of[i]]) < 1e-3f);
        }
        // a face pass lying exactly on two of the head's own triangles: those two left out (no two surfaces at one depth)
        std::vector<SrcPart> overlay = parts;
        size_t all_tris = 0;
        {
            SrcPart *head = nullptr, *face = nullptr;
            for (SrcPart& p : overlay) { if (p.k == 5) head = &p; if (p.k == 20) face = &p; }
            face->pos.clear(); face->uv.clear(); face->tris = { { 0, 1, 2 }, { 3, 4, 5 } };
            for (size_t n = 0; n < 2; n++) for (uint16_t i : head->tris[head->tris.size() - 1 - n]) { face->pos.push_back(head->pos[i]); face->uv.push_back({ 0.5f, 0.5f }); }
            for (const SrcPart& p : overlay) all_tris += p.tris.size();
        }
        RigMesh om;
        CHECK(assemble(overlay, ref[0], RigConfig{}, om, why));
        CHECK_MSG(om.hidden == 2 && om.idx.size() == 3 * (all_tris - 2), "%d hidden, %zu of %zu triangles", om.hidden, om.idx.size() / 3, all_tris);
        CHECK(m.hidden == 0);
        // the slim proportions are the trunk's and the arms' thickness, never a length
        RigConfig wide; wide.prop.torso_xz = 1.0f; wide.prop.arm_cross = 1.0f;
        RigMesh fat, slim;
        CHECK(assemble(parts, ref[0], wide, fat, why) && assemble(parts, ref[0], RigConfig{}, slim, why));
        CHECK(std::fabs(fat.hi[1] - slim.hi[1]) < 1e-3f && std::fabs(fat.skull_top - slim.skull_top) < 1e-3f);
        float fat_z = 0, slim_z = 0;
        for (size_t i = 0; i < fat.v.size(); i++) if (fat.v[i].seg == Seg::Torso) { fat_z = std::max(fat_z, std::fabs(fat.v[i].p[2])); slim_z = std::max(slim_z, std::fabs(slim.v[i].p[2])); }
        CHECK_MSG(slim_z < fat_z * 0.9f && slim_z > fat_z * 0.8f, "the chest's depth %g slim, %g not", slim_z, fat_z);
    }

    std::printf("%d checks, %d failed\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
