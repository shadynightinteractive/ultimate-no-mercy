// [wwe13crowd step 4, 2026-11-30] See wwe13_stands.h.
#include "wwe13_stands.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <sstream>
#include <tuple>
#include "wwe13_arena.h"
#include "wwe13_body.h"
#include "wwe13_crowd.h"
#include "wwe13_excite.h"
#include "wwe13_motion.h"
#include "wwe13_ringside.h"
#include "../crowd_brawl_layout.h"
#include "../stock_crowd_layout.h"

namespace wwe13_stands {
namespace {
using Bytes = std::vector<uint8_t>;

// ---- the file: "W13D", u32 version, then chunks (char tag[4], u32 bytes, the bytes), little-endian -------------------------
void put32(Bytes& o, uint32_t v) { for (int i = 0; i < 4; i++) o.push_back(uint8_t(v >> (8 * i))); }
// Appends a 32-bit float.
void putf(Bytes& o, float f) { uint32_t u; std::memcpy(&u, &f, 4); put32(o, u); }
// Appends raw bytes.
void putb(Bytes& o, const void* p, size_t n) { const uint8_t* q = static_cast<const uint8_t*>(p); o.insert(o.end(), q, q + n); }
// Appends a string as its length followed by its characters.
void puts_(Bytes& o, const std::string& s) { put32(o, uint32_t(s.size())); putb(o, s.data(), s.size()); }
// Appends a chunk: a four-character tag, the size, then the bytes.
void chunk(Bytes& o, const char* tag, const Bytes& b) { putb(o, tag, 4); put32(o, uint32_t(b.size())); putb(o, b.data(), b.size()); }

struct Rd {
    const Bytes& d; size_t p = 0; bool ok = true;
    explicit Rd(const Bytes& b) : d(b) {}
    bool take(void* q, size_t n) { if (!ok || p + n > d.size()) { ok = false; return false; } std::memcpy(q, d.data() + p, n); p += n; return true; }
    uint32_t u32() { uint32_t v = 0; take(&v, 4); return v; }
    float f() { float v = 0; take(&v, 4); return v; }
    std::string s() { const uint32_t n = u32(); if (!ok || p + n > d.size()) { ok = false; return {}; } std::string r(reinterpret_cast<const char*>(d.data() + p), n); p += n; return r; }
    Bytes bytes(size_t n) { if (!ok || p + n > d.size()) { ok = false; return {}; } Bytes r(d.begin() + std::ptrdiff_t(p), d.begin() + std::ptrdiff_t(p + n)); p += n; return r; }
};

// The impostor camera's numbers, from main.dol (80105B00's target record, 806F8DF8 / 806F8F0C's frustum)
struct Impostor { float fov, near_, far_, k065, k0945, k12, k3, k025, off_y, off_z, ten, tint; std::array<int16_t, 8> card{}, card_uv{}; };
// Reads from the game's program the camera WWE '13 uses to draw a crowd body
// into its small picture (field of view, near and far, offsets) and the card
// that picture is drawn on (its corners and texture coordinates).
bool read_impostor(const Bytes& dol, Impostor& m, std::string& why) {
    const std::pair<float*, uint32_t> fs[] = {
        { &m.fov, 0x808EC834 },     // 80105BBC: the targets' field of view (r2 - 0x6A6C)
        { &m.far_, 0x808EC830 },    // 80105BB8: far
        { &m.near_, 0x808EC7D8 },   // 80105BA4: near
        { &m.k065, 0x808F2C4C },    // 806F8F54: the half height's share of the view angle
        { &m.k0945, 0x808F2C50 },   // 806F8FE8: the width's trim
        { &m.k12, 0x808F2C48 },     // 806F8E2C: widescreen, the view angle x
        { &m.k3, 0x808F2C54 }, { &m.k025, 0x808F2C58 },     // 806F9000: widescreen, the height x 3 x 0.25
        { &m.off_y, 0x808E5BA8 }, { &m.off_z, 0x808E5BAC },  // 80105C24 / 80105C30: the camera's place (r13 - 0x66D8 / - 0x66D4), x10
        { &m.ten, 0x808EB32C },                              // 8000BD04's x10
        { &m.tint, 0x808EC81C } };                           // 8010436C: the cards' tint at full (r2 - 0x6A84)
    for (const auto& [p, a] : fs)
        if (!wwe13_crowd::dol_float(dol, a, *p)) { why = "main.dol has no crowd camera (not WWE '13 USA?)"; return false; }
    // 80104304's card: its four corners (table 0x80876360, s16 x y) and their texture places (0x80876370, s16 s t: 256 the
    // whole target), drawn as a strip of four
    Bytes c, u;
    if (!wwe13_crowd::dol_bytes(dol, 0x80876360, 16, c) || !wwe13_crowd::dol_bytes(dol, 0x80876370, 16, u)) { why = "main.dol has no crowd card"; return false; }
    for (size_t i = 0; i < 8; i++) { m.card[i] = int16_t(c[2 * i] << 8 | c[2 * i + 1]); m.card_uv[i] = int16_t(u[2 * i] << 8 | u[2 * i + 1]); }
    return true;
}
// Writes the impostor camera and card to the file.
void put_impostor(Bytes& o, const Impostor& m) {
    for (float v : { m.fov, m.near_, m.far_, m.k065, m.k0945, m.k12, m.k3, m.k025, m.off_y, m.off_z, m.ten, m.tint }) putf(o, v);
    for (int16_t v : m.card) put32(o, uint32_t(int32_t(v)));
    for (int16_t v : m.card_uv) put32(o, uint32_t(int32_t(v)));
}
// Reads the impostor camera and card back, in the order put_impostor writes
// them.
void get_impostor(Rd& r, Impostor& m) {
    for (float* v : { &m.fov, &m.near_, &m.far_, &m.k065, &m.k0945, &m.k12, &m.k3, &m.k025, &m.off_y, &m.off_z, &m.ten, &m.tint }) *v = r.f();
    for (int16_t& v : m.card) v = int16_t(int32_t(r.u32()));
    for (int16_t& v : m.card_uv) v = int16_t(int32_t(r.u32()));
}

// ---- the cards' tint: the stage's light model (wwe13crowd, the stands' brightness, 2026-11-30) --------------------------------
// 80104304 tints each card by the global colour, light slot 7 of WWE '13's light block 0x809704B0 (its lfs at 8010434C reads
// +0xB0: slots 4..7 keep their colours at +0x80 + 0x10 x (slot - 4), 807737B0). A match's slots 4..7 are its stage's light model
// (the stage's part 30000, loaded as the CMOL light object): 80741254 gives slot k the model's light motion named 44496 + k (its
// addis / addi at 80741284 / 8074128C), and 80773458 copies the motion's colour output into the block each update. Measured in
// WWE '13 (Dolphin): Raw '98's and WrestleMania XV's matches read slot 7 = node 44503's colour, (64, 64, 64) / 255. WWE '13's
// entrances play their own light motions over the same slots (pac/evt/evtmot.pac); No Mercy's entrance runs in ours, so the
// match's light is the one taken.
// The model (big-endian): u32, u32 its motions' bytes, u32 the node table, u32 the motions; nodes of 0x28 (u16, u16 the
// children (the root's), name[0x20], u32), the root first; then one motion record of 0x28 per child, in the children's order
// (+0x24: its YANM's offset from the motions). A YANM: "YANM", u32 size, u16 0x0400, u16 tracks, u32 8, the tracks from +0x10
// (u8 kind, u24 size, u32 id, (u32 offset from +8, u32 count) pairs); the light's colour track (kind 1, id 0x72F8C451): one pair,
// then u32 0 and the colour r g b (floats). Its keys (u32 value, u32 frame) are all of value 0 in every stage's model: the colour
// stands. A colour that moves isn't ported: the maker refuses it.
uint32_t be32(const Bytes& b, size_t o) { return o + 4 <= b.size() ? uint32_t(b[o]) << 24 | uint32_t(b[o + 1]) << 16 | uint32_t(b[o + 2]) << 8 | b[o + 3] : 0; }
// Reads a big-endian 32-bit float.
float bef(const Bytes& b, size_t o) { const uint32_t u = be32(b, o); float f; std::memcpy(&f, &u, 4); return f; }
// Finds a numbered top-level part of a stage in the arena pack, unpacked if
// it is compressed. why says so when the stage has no such part.
bool top_part(const Bytes& bg, const std::string& stage, uint32_t want, Bytes& out, std::string& why) {
    for (const auto& [off, size] : wwe13_arena::pack_entries(bg, "STG", stage)) {
        if (off >= bg.size()) continue;
        const Bytes st(bg.begin() + std::ptrdiff_t(off), bg.begin() + std::ptrdiff_t(std::min(bg.size(), off + size)));
        for (const auto& [id, raw] : wwe13_arena::pach_parts(st)) {
            if (id != want) continue;
            // A compressed part is unpacked; one that won't unpack counts as
            // not found.
            if (raw.size() >= 4 && !std::memcmp(raw.data(), "BPE ", 4)) { if (!wwe13_arena::bpe_unpack(raw.data(), raw.size(), out)) out.clear(); }
            else out = raw;
            if (!out.empty()) return true;
        }
    }
    why = "stage " + stage + " has no part " + std::to_string(want);
    return false;
}
struct Light { float rgb[3] = { 1, 1, 1 }; float play = 0, full = 0; int slot = 0; uint32_t node = 0; };
// Reads the light that tints the crowd's cards: which light slot the game's
// code reads (checked against the instruction itself), the constants of the
// tint, and that light's colour from the stage's light model. A light whose
// colour changes over time is refused.
bool read_light(const Bytes& dol, const Bytes& bg, const std::string& stage, Light& L, std::string& why) {
    Bytes w;
    // the slot the tint reads (8010434C: lfs f2, d(r7), r7 the light block) and the motions' names (80741284 addis r29, r30, hi;
    // 8074128C addi r29, r29, lo: slot k's motion is named k + (hi << 16) + lo)
    if (!wwe13_crowd::dol_bytes(dol, 0x8010434C, 4, w) || (be32(w, 0) & 0xFFFF0000u) != 0xC0470000u) { why = "main.dol's card tint isn't WWE '13's"; return false; }
    const int d = int(int16_t(be32(w, 0) & 0xFFFF));
    if (d < 0x80 || d >= 0xC0 || d % 0x10) { why = "the card tint's light isn't one of slots 4..7"; return false; }
    L.slot = 4 + (d - 0x80) / 0x10;
    Bytes a, b;
    if (!wwe13_crowd::dol_bytes(dol, 0x80741284, 4, a) || !wwe13_crowd::dol_bytes(dol, 0x8074128C, 4, b) ||
        (be32(a, 0) & 0xFFFF0000u) != 0x3FBE0000u || (be32(b, 0) & 0xFFFF0000u) != 0x3BBD0000u) { why = "main.dol's light motions aren't named as WWE '13 names them"; return false; }
    L.node = uint32_t(L.slot + (int(int16_t(be32(a, 0) & 0xFFFF)) << 16) + int(int16_t(be32(b, 0) & 0xFFFF)));
    // 80104D18 (in play: 0x808E5AB8 = 128) and 8010436C (the tint at full, 256)
    if (!wwe13_crowd::dol_float(dol, 0x808EC7F4, L.play) || !wwe13_crowd::dol_float(dol, 0x808EC81C, L.full)) { why = "main.dol has no card tint"; return false; }
    Bytes m;
    if (!top_part(bg, stage, 30000, m, why)) return false;
    const std::string name = std::to_string(L.node);
    const uint32_t dir = be32(m, 8), mot = be32(m, 12);
    const uint32_t n = size_t(dir) + 4 <= m.size() ? uint32_t(m[dir + 2]) << 8 | m[dir + 3] : 0;
    for (uint32_t i = 0; i < n; i++) {
        const size_t nd = size_t(dir) + 0x28 * (1 + size_t(i));
        if (nd + 0x28 > m.size()) break;
        const char* nm = reinterpret_cast<const char*>(m.data() + nd + 4);
        if (std::string(nm, strnlen(nm, 0x20)) != name) continue;
        const size_t y = size_t(mot) + be32(m, size_t(dir) + 0x28 * (size_t(n) + 1) + 0x28 * size_t(i) + 0x24);
        if (y + 0x10 > m.size() || std::memcmp(m.data() + y, "YANM", 4)) break;
        const uint32_t tracks = uint32_t(m[y + 10]) << 8 | m[y + 11];
        size_t t = y + 0x10;
        for (uint32_t k = 0; k < tracks && t + 8 <= m.size(); k++) {
            const uint32_t size = be32(m, t) & 0xFFFFFFu;
            if (be32(m, t + 4) == 0x72F8C451u && m[t] == 1 && size == 0x20 && t + 0x20 <= m.size()) {
                const size_t keys = y + 8 + be32(m, t + 8), count = be32(m, t + 12);
                if (keys + 8 * count > m.size()) break;
                for (size_t q = 0; q < count; q++)
                    if (be32(m, keys + 8 * q)) { why = "stage " + stage + "'s light " + name + " changes its colour: not ported"; return false; }
                for (int c = 0; c < 3; c++) L.rgb[c] = bef(m, t + 0x14 + 4 * size_t(c));
                return true;
            }
            if (!size) break;
            t += size;
        }
        break;
    }
    why = "stage " + stage + "'s light model has no colour for its light " + name;
    return false;
}

// Serialises the motion key format for the file.
Bytes ser_format(const wwe13_motion::Format& f) {
    Bytes o; putb(o, f.types.data(), f.types.size());
    for (int v : { f.w_root, f.w_rot, f.w_y, f.w_x }) put32(o, uint32_t(v));
    return o;
}
// Reads the motion key format back.
void de_format(Rd& r, wwe13_motion::Format& f) { r.take(f.types.data(), f.types.size()); f.w_root = int(r.u32()); f.w_rot = int(r.u32()); f.w_y = int(r.u32()); f.w_x = int(r.u32()); }
// Serialises the motion player's tables for the file.
Bytes ser_play(const wwe13_motion::PlayTables& t) {
    Bytes o;
    for (float v : t.sin_k) putf(o, v);
    for (float v : t.cos_k) putf(o, v);
    for (const auto& b : t.base) for (float v : b) putf(o, v);
    for (const auto& n : t.names) puts_(o, n);
    putf(o, t.unit); putf(o, t.to_rad); putf(o, t.to_idx);
    put32(o, uint32_t(t.tab.size())); for (float v : t.tab) putf(o, v);
    put32(o, uint32_t(t.atan.size())); for (float v : t.atan) putf(o, v);
    return o;
}
// Reads the motion player's tables back, in the order ser_play writes them.
void de_play(Rd& r, wwe13_motion::PlayTables& t) {
    for (float& v : t.sin_k) v = r.f();
    for (float& v : t.cos_k) v = r.f();
    for (auto& b : t.base) for (float& v : b) v = r.f();
    for (auto& n : t.names) n = r.s();
    t.unit = r.f(); t.to_rad = r.f(); t.to_idx = r.f();
    t.tab.resize(std::min<uint32_t>(r.u32(), 1u << 16)); for (float& v : t.tab) v = r.f();
    t.atan.resize(std::min<uint32_t>(r.u32(), 1u << 16)); for (float& v : t.atan) v = r.f();
}
// Serialises the crowd excitement tables for the file.
Bytes ser_excite(const wwe13_excite::Tables& t) {
    Bytes o;
    for (int v : t.thr_a) put32(o, uint32_t(v));
    for (int v : t.thr_b) put32(o, uint32_t(v));
    putb(o, t.level.data(), t.level.size());
    put32(o, uint32_t(t.cats.size())); putb(o, t.cats.data(), t.cats.size());
    putb(o, t.crowd.data(), t.crowd.size()); putb(o, t.seed.data(), t.seed.size());
    return o;
}
// Reads the crowd excitement tables back.
void de_excite(Rd& r, wwe13_excite::Tables& t) {
    for (int& v : t.thr_a) v = int(r.u32());
    for (int& v : t.thr_b) v = int(r.u32());
    r.take(t.level.data(), t.level.size());
    t.cats = r.bytes(std::min<uint32_t>(r.u32(), 4096u));
    r.take(t.crowd.data(), t.crowd.size()); r.take(t.seed.data(), t.seed.size());
}
// A file name up to its first dot.
std::string stem(const std::string& n) { const size_t d = n.find('.'); return d == std::string::npos ? n : n.substr(0, d); }

// the running counters (wwe13_stands.h): WWE '13's 0x808EAE81 (the fill's jitter index) and 0x808EAE80 (80017F88's)
uint8_t g_jitter = 0, g_running = 0;
// [step 12] the C library's rand() state (WWE '13's [r13 - 0x4068], MSL's: 1 at power-on), for the signs' choice; it runs for as
// long as the game does
uint32_t g_crand = 1;
}  // namespace

// ---- the file, read ------------------------------------------------------------------------------------------------------
struct Data {
    double scale = 1.0;
    wwe13_crowd::Constants k{};
    Bytes quads;
    wwe13_motion::Format fmt;
    wwe13_motion::PlayTables play;
    wwe13_excite::Tables ex;
    Impostor cam{};
    Light light;
    std::array<int, 3> tint{};      // the cards' tint in play, r g b (80104360-8010438C)
    std::array<wwe13_body::Body, BODIES> bodies;
    std::array<std::vector<Stands::Tri>, BODIES> tris;
    std::array<std::vector<Stands::Corner>, BODIES> corners;       // (the ringside draw's shared points: tris' distinct corners)
    std::array<std::vector<uint32_t>, BODIES> corner_tris;
    std::vector<wwe13_ringside::Group> ring;                       // (the seat file as read, 80119928; empty: none)
    std::vector<FloorChair> halftime_chairs;                       // (Halftime Heat floor chair coordinates for RAW '98 experiment)
    bool has_barricade = false;                                    // (arena.json has curved "barricade" -> carve in-crowd fighting walkway)
    std::array<wwe13_arena::Picture, TARGETS> pics;
    Bytes bank;
    std::vector<wwe13_motion::Motion> motions;
    std::map<std::tuple<int, int, int>, const wwe13_motion::Motion*> by;
    // running
    std::unique_ptr<wwe13_excite::Excite> run;
    std::vector<std::unique_ptr<wwe13_motion::Player>> players;
    std::vector<std::unique_ptr<wwe13_motion::Player>> non_sign_players;
};

// Makes the stands file ("W13D") for a stage from the game's program and
// packs: the filled seat grid, the crowd's bodies and their pictures, the
// decoded motions, the excitement tables, the impostor camera, the light and
// the ringside seats. A summary of what went in can be returned.
bool make_file(const Bytes& dol, const Bytes& bg, const Bytes& m2, const Bytes& audience, const std::string& stage, double scale,
               Bytes& out, std::string& why, std::string* summary, const std::string& far_rows) {
    out.clear();
    wwe13_crowd::Constants k{};
    Bytes quads;
    if (!wwe13_crowd::read_constants(dol, k, why) || !wwe13_crowd::stand_quads(bg, stage, 0, quads, why)) return false;
    if (!far_rows.empty()) {                       // (step 7.2: the far crowd's quads after the stage's own, a line between)
        quads.push_back('\n');
        quads.insert(quads.end(), far_rows.begin(), far_rows.end());
    }
    wwe13_crowd::Grid g;
    if (!wwe13_crowd::fill(k, quads, 0, 0, 0, g, why)) return false;          // (the quads fill as WWE '13 fills them)
    wwe13_motion::Format f;
    wwe13_motion::PlayTables pt;
    Bytes bank;
    std::vector<wwe13_motion::Entry> ents;
    size_t data_at = 0;
    if (!wwe13_motion::audience_format(dol, f, why) || !wwe13_motion::play_tables(dol, pt, why) || !wwe13_motion::bank_from_pac(m2, bank, why) ||
        !wwe13_motion::read_bank(bank, ents, data_at, why)) return false;
    for (const auto& e : ents) { wwe13_motion::Motion m; if (!wwe13_motion::decode(bank, data_at, e, f, m, why)) return false; }
    wwe13_excite::Tables t;
    if (!wwe13_excite::read_tables(dol, audience, t, why)) return false;
    Impostor cam{};
    if (!read_impostor(dol, cam, why)) return false;
    Light light;
    if (!read_light(dol, bg, stage, light, why)) return false;
    // (the ringside fans: the stage's seat file, part 21100, as it is -- read by 80119928's port at load; a stage without one has
    //  no ringside fans, as in WWE '13)
    Bytes seats;
    std::vector<wwe13_ringside::Group> ring;
    std::string seat_why;
    if (wwe13_ringside::seat_file(bg, stage, seats, seat_why) && !wwe13_ringside::parse(seats, ring, why)) return false;
    size_t fans = 0;
    for (int g = 0; g < wwe13_ringside::DRAWN && g < int(ring.size()); g++)
        for (const auto& m : ring[size_t(g)].members) fans += m.y != wwe13_ringside::EMPTY_Y;
    std::map<std::string, wwe13_arena::Picture> pics0, pics;
    if (!wwe13_arena::stage_pictures(bg, stage, pics0, why)) return false;
    for (auto& [n, p] : pics0) if (!pics.count(stem(n))) pics[stem(n)] = std::move(p);
    Bytes bodies, pictures;
    put32(bodies, BODIES);
    put32(pictures, TARGETS);
    size_t verts = 0, tris = 0;
    for (int i = 0; i < BODIES; i++) {
        Bytes raw;
        wwe13_body::Body b;
        if (!wwe13_crowd::nested_part(bg, stage, uint32_t(20000 + i), raw, why) || !wwe13_body::read(raw, b, why)) return false;
        if (b.meshes.empty() || b.textures.empty() || b.textures[0].empty()) { why = "audience body " + std::to_string(20000 + i) + " has no mesh or picture"; return false; }
        verts += b.meshes[0].vertices.size(); tris += b.meshes[0].tris.size();
        put32(bodies, uint32_t(raw.size())); putb(bodies, raw.data(), raw.size());
        const std::string base = stem(b.textures[0]).substr(0, stem(b.textures[0]).size() - 1);
        for (const char v : { 'a', 'b', 'c' }) {                        // (80104C40: the picture variant bound by name)
            const auto it = pics.find(base + v);
            if (it == pics.end()) { why = "stage " + stage + " has no picture " + base + v; return false; }
            puts_(pictures, it->first); put32(pictures, it->second.w); put32(pictures, it->second.h);
            putb(pictures, it->second.rgba.data(), it->second.rgba.size());
        }
    }
    Bytes head; putf(head, float(scale)); puts_(head, stage);
    Bytes cons; putb(cons, &k, sizeof k);
    Bytes camb; put_impostor(camb, cam);
    Bytes lite; put32(lite, uint32_t(light.slot)); put32(lite, light.node);
    for (float v : { light.rgb[0], light.rgb[1], light.rgb[2], light.play, light.full }) putf(lite, v);
    out = { 'W', '1', '3', 'D' };
    put32(out, FILE_VERSION);
    chunk(out, "HEAD", head);
    chunk(out, "KONS", cons);
    chunk(out, "QUAD", quads);
    chunk(out, "FORM", ser_format(f));
    chunk(out, "PLAY", ser_play(pt));
    chunk(out, "EXCT", ser_excite(t));
    chunk(out, "CAMR", camb);
    chunk(out, "LITE", lite);
    chunk(out, "BODY", bodies);
    chunk(out, "PICS", pictures);
    chunk(out, "MOTB", bank);
    if (!seats.empty()) chunk(out, "SEAT", seats);
    if (summary) {
        std::ostringstream s;
        s << g.total << " seats in " << g.sections.size() << " sections, " << BODIES << " audience bodies (" << verts << " points, " << tris
          << " triangles), " << ents.size() << " motions, its light " << light.node << " (" << light.rgb[0] * 255.0f << ", "
          << light.rgb[1] * 255.0f << ", " << light.rgb[2] * 255.0f << ")";
        if (!seats.empty()) s << ", " << fans << " ringside fans";
        else s << ", no ringside fans (" << seat_why << ")";
        *summary = s.str();
    }
    return true;
}

Stands::Stands() = default;
Stands::~Stands() = default;

// Loads a stands file, checking its version and that each chunk is present
// and complete for this build. why says what was wrong.
bool Stands::load(const std::filesystem::path& path, std::string& why, bool stock_shell, int stock_venue) {
    data_.reset(); live_ = false; groups_.clear(); dense_groups_.clear(); raw_groups_.clear(); raw_dense_groups_.clear(); mesh_fitted_ = false; floor_chairs_.clear(); ring_.clear();
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) { why = "can't open it"; return false; }
    const std::streampos end_pos = in.tellg();
    if (end_pos < 0) { why = "can't read it"; return false; }
    Bytes all(static_cast<size_t>(end_pos));
    in.seekg(0, std::ios::beg);
    if (!all.empty() && !in.read(reinterpret_cast<char*>(all.data()), static_cast<std::streamsize>(all.size()))) {
        why = "can't read it";
        return false;
    }
    Rd r(all);
    char magic[4] = {};
    r.take(magic, 4);
    if (!r.ok || std::memcmp(magic, "W13D", 4) || r.u32() != FILE_VERSION) { why = "not a stands file of this version"; return false; }
    auto d = std::make_unique<Data>();
    std::map<std::string, Bytes> ch;
    while (r.ok && r.p + 8 <= all.size()) {
        char tag[4]; r.take(tag, 4);
        const uint32_t n = r.u32();
        Bytes b = r.bytes(n);
        if (r.ok) ch[std::string(tag, 4)] = std::move(b);
    }
    for (const char* t : { "HEAD", "KONS", "QUAD", "FORM", "PLAY", "EXCT", "CAMR", "LITE", "BODY", "PICS", "MOTB" })
        if (!ch.count(t)) { why = std::string("it has no ") + t; return false; }
    { Rd h(ch["HEAD"]); d->scale = h.f(); (void)h.s(); }
    if (ch["KONS"].size() != sizeof d->k) { why = "its constants aren't this build's"; return false; }
    std::memcpy(&d->k, ch["KONS"].data(), sizeof d->k);
    d->quads = ch["QUAD"];
    { Rd x(ch["FORM"]); de_format(x, d->fmt); }
    { Rd x(ch["PLAY"]); de_play(x, d->play); if (!x.ok) { why = "its playback tables are short"; return false; } }
    { Rd x(ch["EXCT"]); de_excite(x, d->ex); if (!x.ok) { why = "its chooser tables are short"; return false; } }
    { Rd x(ch["CAMR"]); get_impostor(x, d->cam); if (!x.ok) { why = "its camera is short"; return false; } }
    {
        Rd x(ch["LITE"]);
        d->light.slot = int(x.u32()); d->light.node = x.u32();
        for (float* v : { &d->light.rgb[0], &d->light.rgb[1], &d->light.rgb[2], &d->light.play, &d->light.full }) *v = x.f();
        if (!x.ok) { why = "its light is short"; return false; }
        // 80104360-8010438C: tint = full - (1 - colour) x 0x808E5AB8 (fsubs; fnmsubs: the product exact, one rounding to single),
        // cut to an integer (fctiwz)
        for (int c = 0; c < 3; c++) {
            const float a = 1.0f - d->light.rgb[c];
            const float t = float(double(d->light.full) - double(a) * double(d->light.play));
            d->tint[size_t(c)] = int(t);
        }
    }
    {
        Rd x(ch["BODY"]);
        if (x.u32() != BODIES) { why = "it hasn't six bodies"; return false; }
        for (int i = 0; i < BODIES; i++) {
            const Bytes raw = x.bytes(x.u32());
            if (!x.ok || !wwe13_body::read(raw, d->bodies[size_t(i)], why) || d->bodies[size_t(i)].meshes.empty()) { why = "body " + std::to_string(i) + ": " + why; return false; }
            const wwe13_body::Mesh& m = d->bodies[size_t(i)].meshes[0];
            for (const wwe13_body::Tri& t : m.tris) {
                Tri o{};
                bool ok = true;
                for (int c = 0; c < 3; c++) {
                    const int vi = t.v[size_t(c)][0], ui = t.v[size_t(c)][1];
                    if (vi < 0 || size_t(vi) >= m.vertices.size() || ui < 0 || size_t(ui) >= m.uvs.size()) { ok = false; break; }
                    o.v[c] = vi; o.s[c] = float(m.uvs[size_t(ui)][0]); o.t[c] = float(m.uvs[size_t(ui)][1]);
                }
                if (ok) d->tris[size_t(i)].push_back(o);
            }
            // (the ringside draw's points: each distinct corner once)
            std::map<std::tuple<int, float, float>, uint32_t> at;
            for (const Tri& t : d->tris[size_t(i)])
                for (int c = 0; c < 3; c++) {
                    const auto key = std::make_tuple(t.v[c], t.s[c], t.t[c]);
                    auto it = at.find(key);
                    if (it == at.end()) { it = at.emplace(key, uint32_t(d->corners[size_t(i)].size())).first; d->corners[size_t(i)].push_back({ t.v[c], t.s[c], t.t[c] }); }
                    d->corner_tris[size_t(i)].push_back(it->second);
                }
        }
    }
    {
        Rd x(ch["PICS"]);
        if (x.u32() != TARGETS) { why = "it hasn't 18 pictures"; return false; }
        for (int i = 0; i < TARGETS; i++) {
            (void)x.s();
            auto& p = d->pics[size_t(i)];
            p.w = x.u32(); p.h = x.u32();
            if (!x.ok || p.w == 0 || p.h == 0 || p.w > 1024 || p.h > 1024) { why = "a picture's size"; return false; }
            p.rgba = x.bytes(size_t(p.w) * p.h * 4);
        }
        if (!x.ok) { why = "its pictures are short"; return false; }
    }
    if (ch.count("SEAT") && !wwe13_ringside::parse(ch["SEAT"], d->ring, why)) { why = "its seat file: " + why; return false; }
    d->bank = ch["MOTB"];
    // Detect whether this arena has a curved WWE '13 barricade (arena.json "barricade") so floor seats
    // inside the native in-crowd fighting walkway are cleanly carved to match native_arena_walls.cpp.
    const bool is_wwe13_arena = (path.parent_path().parent_path().filename() == "wwe13_arenas");
    {
        if (stock_shell) {
            // Stock No Mercy arenas keep No Mercy's original square guardrail (no WWE '13 curved barricade
            // diagonal walkway carving).
            d->has_barricade = false;
        } else if (is_wwe13_arena) {
            d->has_barricade = true;
        } else {
            std::ifstream aj(path.parent_path() / "arena.json");
            if (aj) {
                std::string txt((std::istreambuf_iterator<char>(aj)), std::istreambuf_iterator<char>());
                if (txt.find("\"barricade\"") != std::string::npos) d->has_barricade = true;
            }
        }
    }
    // Stock No Mercy arenas with 3D crowd: populate floor seats 1:1 from stock_crowd_layout.h so 3D fans
    // sit right behind No Mercy's original square guardrail (|X|=530, Z=-690, Z=+530) and extend back
    // along both sides of the entrance ramp all the way to each venue's stage front.
    const std::string parent_fn = path.parent_path().filename().string();
    if (stock_shell && d->scale > 1e-4) {
        const double k_s = d->scale;
        const auto spots = stock_crowd::build_spots(stock_venue);
        d->halftime_chairs.reserve(spots.size());
        for (const auto& sp : spots) {
            const float cx = float(-double(sp.nmx) / k_s);
            const float cz = float( double(sp.nmz) / k_s);
            const float wfx = -sp.fx;
            const float wfz =  sp.fz;
            const float yaw = std::atan2(-wfx, -wfz);
            d->halftime_chairs.push_back({ cx, 0.0f, cz, yaw, 0u, sp.is_front, sp.allow_sign });
        }
    } else if (is_wwe13_arena && parent_fn != "halftime_heat_wwe13" && parent_fn != "tribute_to_the_troops_wwe12" && d->scale > 1e-4) {
        const std::filesystem::path hh_arena = path.parent_path().parent_path() / "halftime_heat_wwe13" / "arena.w13";
        std::ifstream hf(hh_arena, std::ios::binary);
        if (hf) {
            auto hread = [&](void* dst, size_t n) { return bool(hf.read(reinterpret_cast<char*>(dst), std::streamsize(n))); };
            char hmagic[4] = {};
            uint32_t hh[5] = {};
            if (hread(hmagic, 4) && std::memcmp(hmagic, "W13A", 4) == 0 && hread(hh, sizeof hh) && hh[0] >= 1 && hh[0] <= 5) {
                const uint32_t hver = hh[0], ntex = hh[1], nv = hh[2], ni = hh[3], nd = hh[4];
                bool hok = true;
                std::vector<uint32_t> htex_w(ntex, 0u);
                for (uint32_t ti = 0; hok && ti < ntex; ++ti) {
                    uint32_t wh[2] = {};
                    if (!hread(wh, 8) || wh[0] > 2048 || wh[1] > 2048) { hok = false; break; }
                    htex_w[ti] = wh[0];
                    hf.seekg(std::streamoff(uint64_t(wh[0]) * uint64_t(wh[1]) * 4u), std::ios::cur);
                    hok = bool(hf);
                }
                struct Hv { float x, y, z, u, v; };
                std::vector<Hv> hverts;
                std::vector<uint32_t> hidx;
                struct Hd { uint32_t tex, first, count, piece; };
                std::vector<Hd> hdraws;
                if (hok && nv > 0 && nv < 500000 && ni < 1000000 && nd < 4096) {
                    hverts.resize(nv);
                    const size_t stride = (hver >= 3) ? 36u : 24u;
                    std::vector<uint8_t> vbuf(size_t(nv) * stride);
                    hok = hread(vbuf.data(), vbuf.size());
                    if (hok) {
                        for (uint32_t vi = 0; vi < nv; ++vi) {
                            const uint8_t* q = vbuf.data() + size_t(vi) * stride;
                            std::memcpy(&hverts[vi].x, q + 0, 4);
                            std::memcpy(&hverts[vi].y, q + 4, 4);
                            std::memcpy(&hverts[vi].z, q + 8, 4);
                            std::memcpy(&hverts[vi].u, q + 12, 4);
                            std::memcpy(&hverts[vi].v, q + 16, 4);
                        }
                    }
                    hidx.resize(ni);
                    hok = hok && hread(hidx.data(), size_t(ni) * 4u);
                    const size_t dstride = (hver >= 5) ? 24u : (hver >= 2) ? 20u : 16u;
                    hdraws.reserve(nd);
                    for (uint32_t di = 0; hok && di < nd; ++di) {
                        uint32_t dd[6] = {};
                        hok = hread(dd, dstride);
                        if (hok && uint64_t(dd[1]) + dd[2] <= ni) hdraws.push_back({ dd[0], dd[1], dd[2], dd[4] });
                    }
                }
                if (hok) {
                    const double k_s = d->scale;
                    for (const Hd& dr : hdraws) {
                        if (dr.piece != 0 || dr.count < 120 || (dr.count % 6) != 0) continue;
                        float y_lo = 1e30f, y_hi = -1e30f, x_lo = 1e30f, x_hi = -1e30f;
                        for (uint32_t k = 0; k < dr.count; ++k) {
                            const Hv& vt = hverts[hidx[dr.first + k]];
                            y_lo = std::min(y_lo, vt.y); y_hi = std::max(y_hi, vt.y);
                            x_lo = std::min(x_lo, vt.x); x_hi = std::max(x_hi, vt.x);
                        }
                        // Horizontal floor seat-pan strips sit flat at Y=38.0 NM across the full floor width (|x_hi| > 1200).
                        // Strict Y [37.5, 38.5] + width > 1200 cleanly excludes ramp railing ledge draw[67] (Y=35.6).
                        if (y_lo < 37.5f || y_hi > 38.5f || (y_hi - y_lo) > 1.0f) continue;
                        if (x_lo < -1700.0f || x_hi > 1700.0f || x_hi < 1200.0f) continue;
                        // 128x64 ringside/ramp chair textures place the chair in u=[0.02..0.58] (center u=0.30) with
                        // transparent aisle spacing in [0.58..1.00]; 64x64 far-floor textures fill [0..1] (center 0.50).
                        const float u_center = (dr.tex < htex_w.size() && htex_w[dr.tex] >= 128u) ? 0.30f : 0.50f;
                        const uint32_t nquads = dr.count / 6u;
                        for (uint32_t qi = 0; qi < nquads; ++qi) {
                            std::vector<Hv> uniq;
                            uniq.reserve(4);
                            for (uint32_t k = 0; k < 6u; ++k) {
                                const Hv& vt = hverts[hidx[dr.first + qi * 6u + k]];
                                bool dup = false;
                                for (const Hv& u : uniq) {
                                    if (std::fabs(vt.x - u.x) < 0.05f && std::fabs(vt.z - u.z) < 0.05f) { dup = true; break; }
                                }
                                if (!dup) uniq.push_back(vt);
                            }
                            if (uniq.size() < 3) continue;
                            float u_min = 1e30f, u_max = -1e30f;
                            for (const Hv& u : uniq) { u_min = std::min(u_min, u.u); u_max = std::max(u_max, u.u); }
                            const float du = u_max - u_min;
                            if (du < 0.25f) continue;
                            float ax = 0, az = 0, bx = 0, bz = 0;
                            int na = 0, nb = 0;
                            for (const Hv& u : uniq) {
                                if (std::fabs(u.u - u_min) < 0.08f) { ax += u.x; az += u.z; na++; }
                                if (std::fabs(u.u - u_max) < 0.08f) { bx += u.x; bz += u.z; nb++; }
                            }
                            if (na == 0 || nb == 0) continue;
                            ax /= float(na); az /= float(na);
                            bx /= float(nb); bz /= float(nb);
                            // Convert strip endpoints from NM space to W13 space (X negated, Y=0 floor, Z preserved).
                            const float wax = float(-double(ax) / k_s), waz = float(double(az) / k_s);
                            const float wbx = float(-double(bx) / k_s), wbz = float(double(bz) / k_s);
                            const float dx = wbx - wax, dz = wbz - waz;
                            const float slen = std::sqrt(dx * dx + dz * dz);
                            if (slen < 10.0f) continue;
                            // Perpendicular to the row pointing inward toward ring centre (0, 0).
                            float fx = -dz / slen, fz = dx / slen;
                            const float midx = 0.5f * (wax + wbx), midz = 0.5f * (waz + wbz);
                            if (fx * (-midx) + fz * (-midz) < 0.0f) { fx = -fx; fz = -fz; }
                            const float yaw = std::atan2(-fx, -fz);
                            const int k_start = int(std::floor(u_min));
                            const int k_end   = int(std::ceil(u_max));
                            for (int ki = k_start; ki <= k_end; ++ki) {
                                const float uc = float(ki) + u_center;
                                if (uc < u_min + 0.08f || uc > u_max - 0.08f) continue;
                                const float t = (uc - u_min) / du;
                                // Anchor each fan dead-center on the drawn folding chair seat pan; arcade_view applies
                                // the smooth seated (+19) vs standing (+35) forward clearance offset along (fx, fz).
                                const float cx = wax + dx * t;
                                const float cz = waz + dz * t;
                                const float nmx = float(-double(cx) * k_s);
                                const float nmz = float(double(cz) * k_s);
                                // Keep front rows 1..7 intact right behind the straight barricades; remove only the
                                // single outermost back side row (Row 8, |x| >= 1406) to widen the concourse aisle
                                // between the floor audience and the concrete lower-bowl half-wall.
                                if (std::fabs(nmx) >= 1406.0f && nmz >= -860.0f && nmz <= 860.0f) continue;
                                // In Enhanced Stock Arenas, trim floor fans directly in front of No Mercy's own
                                // stock entrance stages (whose front edges start at Z = 1470..2410).
                                if (stock_shell && nmz > 1340.0f && std::fabs(nmx) < 1240.0f) continue;
                                const bool ring_front = (std::fabs(nmx) <= 960.0f && nmz >= -1140.0f && nmz <= 920.0f);
                                const bool ramp_front = (nmz > 840.0f && nmz <= 1160.0f && std::fabs(nmx) <= 780.0f);
                                const bool is_front = ring_front || ramp_front;
                                d->halftime_chairs.push_back({ cx, 0.0f, cz, yaw, 0u, is_front });
                            }
                        }
                    }
                }
            }
        }
    }
    std::vector<wwe13_motion::Entry> ents;
    size_t data_at = 0;
    if (!wwe13_motion::read_bank(d->bank, ents, data_at, why)) return false;
    d->motions.resize(ents.size());
    for (size_t i = 0; i < ents.size(); i++) {
        if (!wwe13_motion::decode(d->bank, data_at, ents[i], d->fmt, d->motions[i], why)) return false;
        d->by[{ ents[i].id, ents[i].sub, ents[i].a }] = &d->motions[i];
    }
    data_ = std::move(d);
    find_hands();
    return true;
}

// [step 12] the crowd's signs
bool Stands::load_signs(const std::filesystem::path& p, std::string& why) {
    if (p.empty()) { signs_.clear(); find_hands(); return true; }
    const bool ok = signs_.load(p, why);
    find_hands();
    men_fresh_ = !men_.empty();                     // (another arena's signs: chosen again for the men known)
    return ok;
}
// (801030E4: each body's bone of the sign's name, -1 none)
void Stands::find_hands() {
    hand_bone_.fill(-1);
    if (!data_ || !signs_.ok()) return;
    for (int i = 0; i < BODIES; i++) {
        const auto& bones = data_->bodies[size_t(i)].bones;
        for (size_t b = 0; b < bones.size(); b++) if (bones[b].name == signs_.bone()) { hand_bone_[size_t(i)] = int(b); break; }
    }
}
// Tells the stands who is in the match, for choosing signs. The choice is
// made once per match: a stage load always counts as a new match, and
// otherwise the same wrestlers in the same slots keep the choice already
// made.
void Stands::set_men(const std::vector<wwe13_signs::Man>& men, bool partial, bool stage_load) {
    // (the same men as chosen for -- the match's slots before its set-up, then the match as set up: one choice a match.
    //  A stage load is a new match: chosen again at its stands' build, as WWE '13 chooses at each stage load -- with the men
    //  alone deciding, a rematch of the same men on the same arena kept the last match's signs)
    if (stage_load) { men_ = men; men_fresh_ = true; return; }
    auto same = [](const wwe13_signs::Man& a, const wwe13_signs::Man& b) { return a.slot == b.slot && a.sid == b.sid; };
    bool known = signs_.chosen() && men_.size() >= men.size() && (partial || men_.size() == men.size());
    for (size_t i = 0; known && i < men.size(); i++) known = same(men[i], men_[i]);
    if (known) return;
    men_ = men;
    men_fresh_ = true;
    if (live_) pick_signs();
}
// 80107560 (once a match: the men's, the pool's draws)
void Stands::pick_signs() {
    if (!data_ || !signs_.ok() || !men_fresh_) return;
    men_fresh_ = false;
    const uint32_t c0 = g_crand, r0 = g_running;
    signs_.choose(men_, g_crand, g_running, data_->k.jitter);
    if (trace) {
        std::string m;
        for (const auto& x : men_) m += " [" + std::to_string(x.slot) + " " + x.person + " " + x.sid + " " + x.game + "]";
        trace("signs " + std::to_string(c0) + " " + std::to_string(r0) + m + " -> " + signs_.state());
    }
}
// Brings up the signs for the wrestler in a slot (and traces the result when
// tracing is on).
void Stands::sign_focus(int slot) {
    if (!signs_.chosen()) return;
    signs_.focus(slot);
    if (trace) trace("sign focus " + std::to_string(slot) + " -> " + signs_.state());
}
// Whether a crowd body is holding a sign up at the moment, going by the
// motion it is playing.
bool Stands::holding(int body) const {
    if (!live_ || !data_ || !data_->run || !signs_.chosen() || body < 0 || body >= BODIES || hand_bone_[size_t(body)] < 0) return false;
    const int id = data_->run->body[size_t(body)].id;
    return id % 10 == 6 || id % 10 == 7;
}
// Whether a crowd body is currently playing a seated motion (14001/14002/14006).
bool Stands::sitting(int body) const {
    if (!live_ || !data_ || !data_->run || body < 0 || body >= BODIES) return false;
    const int id = data_->run->body[size_t(body)].id;
    return id == 14001 || id == 14002 || id == 14006;
}
// Rouses any seated ringside/floor groups into their matching standing motion (e.g. during entrances or ramp/crowd brawls).
void Stands::encourage_standing() {
    if (!live_ || !data_ || !data_->run) return;
    Data& d = *data_;
    auto to_stand = [](int id) -> int {
        if (id == 14001) return 14003;
        if (id == 14002) return 14004;
        if (id == 14006) return 14007;
        return 0;
    };
    for (int i = 0; i < BODIES; ++i) {
        auto& b = d.run->body[size_t(i)];
        auto& c = d.run->ctl[size_t(i)];
        if (const int si = to_stand(c.idle)) c.idle = si;
        if (const int ss = to_stand(c.saved)) c.saved = ss;
        const int target = to_stand(b.id);
        if (!target) continue;
        auto it = d.by.find({ target, b.sub, 0 });
        if (it == d.by.end()) it = d.by.find({ target, 0, 0 });
        if (it != d.by.end() && it->second) {
            b.id = target;
            b.motion = it->second;
            if (d.run->on_set) d.run->on_set(i);
        }
    }
}
// Stateful entrance/ramp/crowd standing override: stands fans while action is on the ramp/stage/crowd
// or during entrances, and cleanly restores the heat-driven seated/engaged mix once action returns to the ring.
void Stands::set_action_standing(bool active, bool is_entrance) {
    if (!live_ || !data_ || !data_->run) {
        action_standing_ = false;
        action_was_entrance_ = false;
        return;
    }
    if (active) {
        action_standing_ = true;
        if (is_entrance) action_was_entrance_ = true;
        encourage_standing();
    } else if (action_standing_) {
        action_standing_ = false;
        if (action_was_entrance_) {
            action_was_entrance_ = false;
            cheer_.match_start();
        }
        // Re-apply the active broadcast heat tier immediately so bodies forced to 14003/14004/14007
        // settle back down into their seats rather than staying locked standing for the entire match.
        data_->run->heat_level(cheer_.heat_tier(), true);
    }
}
// The colour a sign is drawn in for a member, with the stands' light applied.
std::array<uint8_t, 3> Stands::sign_colour(uint32_t word) const { return signs_.colour(word, data_->light.rgb, data_->light.play); }
// The current state of the C-library random generator the stands reproduce,
// for tests.
uint32_t Stands::c_rand_state() { return g_crand; }

// The stands loaded (801034C8 at the stage's load; here at every build of the arena's crowd): the seats filled from the running
// counters, split and shuffled; then the match's crowd started (80113DA8), its seed from the running counter.
void Stands::built() {
    if (!data_) return;
    Data& d = *data_;
    wwe13_crowd::Grid g;
    std::string why;
    live_ = false;
    if (!wwe13_crowd::fill(d.k, d.quads, 0, g_jitter, g_running, g, why)) { groups_.clear(); return; }
    const size_t per = g.groups.empty() ? 0 : g.groups[0].size();
    g_jitter = uint8_t(g_jitter + g.total);                                       // (80103DA8: one a member)
    g_running = uint8_t(g_running + per * wwe13_crowd::GROUPS * 2);              // (the shuffle: two a swap)
    groups_.assign(g.groups.size(), {});
    const double carve_s = d.scale;
    auto seat_in_crowd_path = [&](float x, float y, float z) -> bool {
        if (!d.has_barricade || std::fabs(y) > 12.0f) return false;
        const float nmx = float(-double(x) * carve_s);
        const float nmz = float(double(z) * carve_s);
        return crowd_brawl::in_walkway(nmx, nmz);
    };
    for (size_t i = 0; i < g.groups.size(); i++)
        for (const auto& m : g.groups[i])
            if (!seat_in_crowd_path(m.x, m.y, m.z)) groups_[i].push_back({ m.x, m.y, m.z, m.word });
    // Also build dense bilinear stand seats (used when 3D instanced AKI stands are active, instant toggle with zero reload).
    // When Halftime Heat floor seating is active (RAW '98 experiment), skip flat Y==0 floor quads and populate
    // both ringside front rows AND back floor rows 1:1 from Halftime Heat's exact folding-chair layout!
    const bool use_hh_floor = !d.halftime_chairs.empty();
    dense_groups_.clear();
    floor_chairs_.clear();
    {
        wwe13_crowd::Grid dg;
        std::string dwhy;
        if (wwe13_crowd::fill_dense(d.k, d.quads, g_jitter, g_running, dg, dwhy, use_hh_floor)) {
            dense_groups_.assign(dg.groups.size(), {});
            for (size_t i = 0; i < dg.groups.size(); i++)
                for (const auto& m : dg.groups[i])
                    if (!seat_in_crowd_path(m.x, m.y, m.z)) dense_groups_[i].push_back({ m.x, m.y, m.z, m.word });
        }
    }
    facing_at_ = 0;
    if (use_hh_floor) {
        constexpr float TWO_PI = 6.28318530718f;
        auto pack_chair_word = [&](float x, float y, float z, float yaw) -> uint32_t {
            float yn = std::fmod(yaw, TWO_PI);
            if (yn < 0.0f) yn += TWO_PI;
            const uint32_t ang7 = uint32_t(std::lround(yn * (128.0f / TWO_PI))) & 0x7Fu;
            const int sh = wwe13_crowd::shade(d.k, wwe13_crowd::Member{ x, y, z, 0u });
            const uint32_t u = uint32_t(sh) & 0xFFu;
            return (ang7 << 24) | (u << 16) | (u << 8) | u;
        };
        floor_chairs_ = d.halftime_chairs;
        ring_.assign(wwe13_ringside::DRAWN, wwe13_ringside::Group{});
        if (dense_groups_.size() < size_t(TARGETS)) dense_groups_.resize(size_t(TARGETS));
        std::vector<size_t> front_idx, back_idx;
        front_idx.reserve(floor_chairs_.size());
        back_idx.reserve(floor_chairs_.size());
        for (size_t i = 0; i < floor_chairs_.size(); ++i) {
            FloorChair& fc = floor_chairs_[i];
            fc.word = pack_chair_word(fc.x, fc.y, fc.z, fc.yaw);
            if (fc.is_front) front_idx.push_back(i);
            else back_idx.push_back(i);
        }
        // Interleave front-row floor chairs across all 6 ringside motion groups & seed stock wrestler sign slots 0..15.
        for (size_t k = 0; k < front_idx.size(); ++k) {
            const FloorChair& fc = floor_chairs_[front_idx[k]];
            const size_t g = k % size_t(wwe13_ringside::DRAWN);
            ring_[g].members.push_back(wwe13_crowd::Member{ fc.x, fc.y, fc.z, fc.word });
            ring_[g].signs.push_back(0xFFu);
            ring_[g].no_sign.push_back(fc.allow_sign ? 0u : 1u);
        }
        for (size_t g = 0; g < ring_.size(); ++g) {
            ring_[g].n = int((ring_[g].members.size() + 2u) / 3u);
        }
        // Assign all 16 stock wrestler sign slots evenly along the closest eligible (barricade-clear) front rows.
        std::vector<std::tuple<float, int, size_t>> front_rank;
        for (int g = 0; g < wwe13_ringside::DRAWN; ++g) {
            const auto& G = ring_[size_t(g)];
            for (size_t i = 0; i < G.members.size(); ++i) {
                if (i < G.no_sign.size() && G.no_sign[i] != 0u) continue;
                const auto& m = G.members[i];
                const float r2 = m.x * m.x + m.z * m.z;
                front_rank.push_back({ r2, g, i });
            }
        }
        std::sort(front_rank.begin(), front_rank.end(), [](const auto& a, const auto& b) { return std::get<0>(a) < std::get<0>(b); });
        const size_t n_front_cand = std::min<size_t>(front_rank.size(), 96u);
        if (n_front_cand > 0) {
            for (int sl = 0; sl < wwe13_signs::SLOTS; ++sl) {
                const size_t pick = (size_t(sl) * n_front_cand) / size_t(wwe13_signs::SLOTS);
                const int g = std::get<1>(front_rank[pick]);
                const size_t idx = std::get<2>(front_rank[pick]);
                ring_[size_t(g)].signs[idx] = uint8_t(sl);
            }
        }
        // Place all remaining Halftime Heat floor chairs into dense_groups_ (interleaved across all 18 groups, zero jitter).
        for (size_t k = 0; k < back_idx.size(); ++k) {
            const FloorChair& fc = floor_chairs_[back_idx[k]];
            const size_t og = k % size_t(TARGETS);
            dense_groups_[og].push_back(Seat{ fc.x, fc.y, fc.z, fc.word });
        }
        fprintf(stderr, "[stands] Halftime Heat floor seating active: %zu chairs (%zu front ringside + %zu floor rows)\n",
                floor_chairs_.size(), front_idx.size(), back_idx.size());
        fflush(stderr);
    } else {
    // the ringside fans, seated again as at each stage load (80119928's groups) and turned to the ring's centre (80102F58). (A
    // match's point to face -- 8011A9D8, 80104C60's turn -- isn't set in ours: WWE '13's match keeps the centre; its entrance
    // presentation's entrant isn't No Mercy's entrance.)
    ring_ = d.ring;
    wwe13_ringside::setup(d.k, ring_);
    // Expand ringside shoulder-to-shoulder spacing by +15% along each contiguous row while keeping
    // outer row endpoints pinned inside the barricade/aisle boundaries (both folding chairs & fans align).
    {
        struct SeatRef { int g; size_t i; float along; float perp; bool has_sign; };
        std::map<std::pair<int, int>, std::vector<SeatRef>> rows_map;
        for (int g = 0; g < wwe13_ringside::DRAWN && g < int(ring_.size()); ++g) {
            auto& G = ring_[size_t(g)];
            for (size_t i = 0; i < G.members.size(); ++i) {
                const auto& m = G.members[i];
                if (m.y == wwe13_ringside::EMPTY_Y || (m.word & 0x80000000u)) continue;
                const uint32_t ang = (m.word >> 24) & 0x7Fu;
                const float yaw = float(int8_t(uint8_t(ang)) << 9) * (6.2831853f / 65536.0f);
                const bool horiz = (std::fabs(std::cos(yaw)) >= std::fabs(std::sin(yaw)));
                const float along = horiz ? m.x : m.z;
                const float perp = horiz ? m.z : m.x;
                const int bucket = int(std::round(perp / 18.0f));
                const bool hs = (i < G.signs.size() && G.signs[i] < wwe13_signs::SLOTS);
                rows_map[{ horiz ? 1 : 0, bucket }].push_back({ g, i, along, perp, hs });
            }
        }
        bool changed = false;
        for (auto& [key, seats] : rows_map) {
            const bool horiz = (key.first != 0);
            std::sort(seats.begin(), seats.end(), [](const SeatRef& a, const SeatRef& b) { return a.along < b.along; });
            size_t run0 = 0;
            while (run0 < seats.size()) {
                size_t run1 = run0 + 1;
                while (run1 < seats.size() && (seats[run1].along - seats[run1 - 1].along) <= 92.0f) run1++;
                const size_t M = run1 - run0;
                if (M >= 3) {
                    const float p_min = seats[run0].along;
                    const float p_max = seats[run1 - 1].along;
                    const float span = p_max - p_min;
                    const float cur_step = span / float(M - 1);
                    if (cur_step > 15.0f && cur_step < 66.0f) {
                        const float want_step = cur_step * 1.15f;
                        const size_t K = std::max<size_t>(2u, std::min<size_t>(M, size_t(std::round(span / want_step)) + 1u));
                        if (K < M) {
                            const size_t drop = M - K;
                            std::vector<uint8_t> keep(M, 1u);
                            size_t dropped = 0;
                            for (size_t d_i = 0; d_i < drop; ++d_i) {
                                size_t target = (d_i * M + M / 2u) / drop;
                                if (target == 0) target = 1;
                                if (target >= M - 1) target = M - 2;
                                // Prefer dropping a non-sign interior seat near target
                                size_t pick = M;
                                for (size_t rad = 0; rad < M && pick == M; ++rad) {
                                    for (int sgn : { 0, -1, 1 }) {
                                        if (rad == 0 && sgn != 0) continue;
                                        if (rad > 0 && sgn == 0) continue;
                                        const int cand = int(target) + sgn * int(rad);
                                        if (cand <= 0 || cand >= int(M) - 1) continue;
                                        if (keep[size_t(cand)] && !seats[run0 + size_t(cand)].has_sign) { pick = size_t(cand); break; }
                                    }
                                }
                                if (pick < M) { keep[pick] = 0u; dropped++; }
                            }
                            if (dropped > 0) {
                                std::vector<SeatRef> kept;
                                kept.reserve(M - dropped);
                                for (size_t k_i = 0; k_i < M; ++k_i) {
                                    const SeatRef& sr = seats[run0 + k_i];
                                    if (keep[k_i]) kept.push_back(sr);
                                    else ring_[size_t(sr.g)].members[sr.i].y = wwe13_ringside::EMPTY_Y;
                                }
                                if (kept.size() >= 2) {
                                    for (size_t k_i = 0; k_i < kept.size(); ++k_i) {
                                        const float t = float(k_i) / float(kept.size() - 1);
                                        const float np = p_min + span * t;
                                        auto& m = ring_[size_t(kept[k_i].g)].members[kept[k_i].i];
                                        if (horiz) m.x = np; else m.z = np;
                                    }
                                }
                                changed = true;
                            }
                        }
                    }
                }
                run0 = run1;
            }
        }
        if (changed) wwe13_ringside::setup(d.k, ring_);
    }
    // Carve ringside floor seats inside the in-crowd fighting walkway (for non-Halftime-Heat WWE '13 barricade arenas)
    // and relocate any displaced sign slots onto the closest surviving front-row seats.
    if (d.has_barricade) {
        std::vector<uint8_t> displaced_signs;
        for (int g = 0; g < wwe13_ringside::DRAWN && g < int(ring_.size()); ++g) {
            auto& G = ring_[size_t(g)];
            for (size_t i = 0; i < G.members.size(); ++i) {
                auto& m = G.members[i];
                if (m.y == wwe13_ringside::EMPTY_Y) continue;
                if (seat_in_crowd_path(m.x, m.y, m.z)) {
                    m.y = wwe13_ringside::EMPTY_Y;
                    if (i < G.signs.size() && G.signs[i] < wwe13_signs::SLOTS) {
                        displaced_signs.push_back(G.signs[i]);
                        G.signs[i] = 0xFFu;
                    }
                }
            }
        }
        if (!displaced_signs.empty()) {
            std::vector<std::tuple<float, int, size_t>> cands;
            for (int g = 0; g < wwe13_ringside::DRAWN && g < int(ring_.size()); ++g) {
                const auto& G = ring_[size_t(g)];
                for (size_t i = 0; i < G.members.size(); ++i) {
                    const auto& m = G.members[i];
                    if (m.y == wwe13_ringside::EMPTY_Y || (m.word & 0x80000000u)) continue;
                    if (i < G.signs.size() && G.signs[i] < wwe13_signs::SLOTS) continue;
                    cands.push_back({ m.x * m.x + m.z * m.z, g, i });
                }
            }
            std::sort(cands.begin(), cands.end(), [](const auto& a, const auto& b) { return std::get<0>(a) < std::get<0>(b); });
            const size_t lim = std::min(cands.size(), size_t(96u));
            for (size_t k = 0; k < displaced_signs.size() && lim > 0; ++k) {
                const size_t pick = (k * lim) / displaced_signs.size();
                const int g = std::get<1>(cands[pick]);
                const size_t idx = std::get<2>(cands[pick]);
                if (idx < ring_[size_t(g)].signs.size()) ring_[size_t(g)].signs[idx] = displaced_signs[k];
            }
        }
    }
    }
    raw_groups_ = groups_;
    raw_dense_groups_ = dense_groups_;
    mesh_fitted_ = false;
    d.players.clear();
    d.non_sign_players.clear();
    for (int i = 0; i < BODIES; i++) {
        d.players.push_back(std::make_unique<wwe13_motion::Player>(d.play, d.fmt, d.bodies[size_t(i)].bones));
        d.non_sign_players.push_back(std::make_unique<wwe13_motion::Player>(d.play, d.fmt, d.bodies[size_t(i)].bones));
    }
    d.run = std::make_unique<wwe13_excite::Excite>(d.ex, [&d](int id, int sub, int a) -> const wwe13_motion::Motion* {
        const auto it = d.by.find({ id, sub, a });
        return it == d.by.end() ? nullptr : it->second;
    });
    d.run->on_set = [&d](int i) {
        const auto& b = d.run->body[size_t(i)];
        d.players[size_t(i)]->play(b.motion, 0.0f);
        // Companion non-sign motion player: whenever a group enters a sign-holding motion (14006 seated / 14007 standing),
        // non-sign fans play the matching seated/standing cheer motion (14002/14004) so they NEVER hold empty air.
        const wwe13_motion::Motion* ns_mot = b.motion;
        if (b.id % 10 == 6 || b.id % 10 == 7) {
            const int alt_id = (b.id % 10 == 6) ? 14002 : 14004;
            const int fb_id  = (b.id % 10 == 6) ? 14001 : 14003;
            auto it = d.by.find({ alt_id, b.sub, 0 });
            if (it == d.by.end()) it = d.by.find({ alt_id, 0, 0 });
            if (it == d.by.end()) it = d.by.find({ fb_id, b.sub, 0 });
            if (it == d.by.end()) it = d.by.find({ fb_id, 0, 0 });
            if (it != d.by.end() && it->second) ns_mot = it->second;
        }
        d.non_sign_players[size_t(i)]->play(ns_mot, 0.0f);
    };
    // Track which groups have sign holders so Excite::heat_level() places sign motions (14006/14007)
    // only on sign-bearing groups when excitement calls for signs (0 groups at Calm, up to 4 at Peak).
    uint8_t smask = 0;
    for (int g = 0; g < BODIES && g < int(ring_.size()); g++)
        for (uint8_t s : ring_[size_t(g)].signs)
            if (s != 0xFF) { smask |= uint8_t(1u << g); break; }
    d.run->sign_mask = smask;
    d.run->min_sign_groups = 0;
    // (the sides' values -- 801146A8 / 8011474C, the excitement level's inputs, the match's wrestlers' in WWE '13: every man's
    //  the same for now, wwe13_cheer::NEUTRAL_STAR -- step 5)
    const int a = wwe13_cheer::NEUTRAL_STAR, b = wwe13_cheer::NEUTRAL_STAR;
    if (trace) trace("start " + std::to_string(int(g_running)) + " sides " + std::to_string(a) + " " + std::to_string(b) + " signs " + std::to_string(int(smask)));
    g_running = uint8_t(d.run->start(g_running, a, b));
    d.run->heat_level(0, true);
    cheer_.reset();
    action_standing_ = false;
    action_was_entrance_ = false;
    salute_wave_ticks_ = 0;
    trace_sets();
    live_ = true;
    hist_head_ = 0;
    sign_w_.fill(0.0f);
    for (int i = 0; i < BODIES; ++i) {
        const float sw = sitting(i) ? 1.0f : 0.0f;
        sit_w_[size_t(i)] = sw;
        hold_hist_[size_t(i)].fill(0u);
        sign_w_hist_[size_t(i)].fill(0.0f);
        sit_w_hist_[size_t(i)].fill(sw);
    }
    // Pre-roll 48 frames of motion history (< 0.5 ms) so all 48 desynced phases are staggered from frame 1.
    for (int pre = 0; pre < MOTION_HIST; ++pre) {
        if (pre > 0) {
            for (auto& p : d.players) p->update();
            for (auto& p : d.non_sign_players) p->update();
            d.run->bodies();
        }
        pose_all();
    }
    pick_signs();                                   // [step 12] (the men known first: now)
}

// (QA: every motion set since the last, then forgotten; the proofs' record of them is not kept while the game runs)
void Stands::trace_sets() {
    Data& d = *data_;
    if (trace)
        for (const auto& s : d.run->sets) trace("set " + std::to_string(s.tick) + " " + std::to_string(s.body) + " " + std::to_string(s.id) + " " + std::to_string(s.sub));
    d.run->sets.clear(); d.run->plays.clear();
}

// One game update (30 a second, as WWE '13's): each body's motion block (80104C60 -> 80102778), then the chooser -- its count of
// the blocks played and its exhibition update (80115098), which sets a body's next motion from frame 0.
void Stands::update() {
    if (!live_ || !data_) return;
    Data& d = *data_;
    for (auto& p : d.players) p->update();
    for (auto& p : d.non_sign_players) p->update();
    d.run->bodies();
    d.run->update();
    if (salute_wave_ticks_ > 0) salute_wave_ticks_--;
    for (const wwe13_cheer::Call& c : cheer_.due()) {        // (step 5: the match's calls, after the manager's update, as WWE '13's)
        if (c.op == wwe13_cheer::REACTION) d.run->reaction(c.a, c.b, c.c);
        else if (c.op == wwe13_cheer::BURST) d.run->burst(c.a);
        else if (c.op == wwe13_cheer::LEVEL) d.run->crowd_level(c.a);
        else if (c.op == wwe13_cheer::HEAT) d.run->heat_level(c.a, c.b != 0);
        else if (c.op == wwe13_cheer::SALUTE) {
            d.run->salute_pop();
            salute_wave_ticks_ = 48;
        }
        if (trace) trace("call " + std::to_string(d.run->tick) + " " + std::to_string(c.op) + " " + std::to_string(c.a) + " " + std::to_string(c.b) + " " + std::to_string(c.c));
    }
    trace_sets();
    pose_all();
}

// Poses all the crowd bodies from their motion players and skins their
// vertices.
void Stands::pose_all() {
    Data& d = *data_;
    hist_head_ = (hist_head_ + 1) % MOTION_HIST;
    std::vector<wwe13_motion::Mat> world, skin, ns_world, ns_skin;
    for (int i = 0; i < BODIES; i++) {
        d.players[size_t(i)]->pose(world, skin);
        skin_mats_[size_t(i)] = skin;
        skin_hist_[size_t(i)][size_t(hist_head_)] = skin;
        if (size_t(i) < d.non_sign_players.size() && d.non_sign_players[size_t(i)]) {
            d.non_sign_players[size_t(i)]->pose(ns_world, ns_skin);
            non_sign_skin_mats_[size_t(i)] = ns_skin;
            non_sign_skin_hist_[size_t(i)][size_t(hist_head_)] = ns_skin;
        } else {
            non_sign_skin_mats_[size_t(i)] = skin;
            non_sign_skin_hist_[size_t(i)][size_t(hist_head_)] = skin;
        }
        if (hand_bone_[size_t(i)] >= 0 && size_t(hand_bone_[size_t(i)]) < world.size()) hand_[size_t(i)] = world[size_t(hand_bone_[size_t(i)])];
        hand_hist_[size_t(i)][size_t(hist_head_)] = hand_[size_t(i)];
        const bool is_hold = holding(i);
        hold_hist_[size_t(i)][size_t(hist_head_)] = is_hold ? 1u : 0u;
        // Smooth sign lift (~0.28s) and lower (~0.48s) weight so signs never blink/clip out in mid-air.
        if (is_hold) sign_w_[size_t(i)] = std::min(1.0f, sign_w_[size_t(i)] + 0.12f);
        else sign_w_[size_t(i)] = std::max(0.0f, sign_w_[size_t(i)] - 0.07f);
        sign_w_hist_[size_t(i)][size_t(hist_head_)] = sign_w_[size_t(i)];
        // Smooth sit-to-stand weight (~0.33s) so floor fans step cleanly forward in front of folding chairs when standing.
        if (sitting(i)) sit_w_[size_t(i)] = std::min(1.0f, sit_w_[size_t(i)] + 0.10f);
        else sit_w_[size_t(i)] = std::max(0.0f, sit_w_[size_t(i)] - 0.10f);
        sit_w_hist_[size_t(i)][size_t(hist_head_)] = sit_w_[size_t(i)];
        std::vector<wwe13_body::Matrix> mats(skin.size());
        for (size_t j = 0; j < skin.size(); j++) for (size_t e = 0; e < 16; e++) mats[j][e] = double(skin[j][e]);
        const auto p = wwe13_body::skin(d.bodies[size_t(i)].meshes[0], mats);
        auto& o = posed_[size_t(i)];
        o.resize(p.size());
        for (size_t j = 0; j < p.size(); j++) o[j] = { float(p[j][0]), float(p[j][1]), float(p[j][2]) };
    }
}

int Stands::phase_lag(int phase) const {
    static constexpr int kLag[MOTION_PHASES] = { 0, 5, 11, 17, 23, 29, 35, 42 };
    static constexpr int kSaluteLag[MOTION_PHASES] = { 0, 1, 3, 5, 7, 9, 11, 14 };
    const int p = std::clamp(phase, 0, MOTION_PHASES - 1);
    if (salute_wave_ticks_ <= 0) return kLag[p];
    // Hold tight ripple wave for first ~1.0s then ease smoothly back to normal desynced stagger.
    const float w = std::min(1.0f, float(salute_wave_ticks_) / 18.0f);
    return int(std::lround(float(kLag[p]) * (1.0f - w) + float(kSaluteLag[p]) * w));
}

const std::vector<wwe13_motion::Mat>& Stands::skin_mats_phase(int body, int phase) const {
    const int b = std::clamp(body, 0, BODIES - 1);
    const int slot = (hist_head_ - phase_lag(phase) + MOTION_HIST * 4) % MOTION_HIST;
    const auto& v = skin_hist_[size_t(b)][size_t(slot)];
    return v.empty() ? skin_mats_[size_t(b)] : v;
}

const std::vector<wwe13_motion::Mat>& Stands::non_sign_skin_mats_phase(int body, int phase) const {
    const int b = std::clamp(body, 0, BODIES - 1);
    const int slot = (hist_head_ - phase_lag(phase) + MOTION_HIST * 4) % MOTION_HIST;
    const auto& v = non_sign_skin_hist_[size_t(b)][size_t(slot)];
    return v.empty() ? non_sign_skin_mats_[size_t(b)] : v;
}

const wwe13_motion::Mat& Stands::hand_phase(int body, int phase) const {
    const int b = std::clamp(body, 0, BODIES - 1);
    const int slot = (hist_head_ - phase_lag(phase) + MOTION_HIST * 4) % MOTION_HIST;
    return hand_hist_[size_t(b)][size_t(slot)];
}

const wwe13_motion::Mat& Stands::hand_prev_phase(int body, int phase) const {
    const int b = std::clamp(body, 0, BODIES - 1);
    const int slot = (hist_head_ - phase_lag(phase) - 1 + MOTION_HIST * 4) % MOTION_HIST;
    return hand_hist_[size_t(b)][size_t(slot)];
}

bool Stands::holding_phase(int body, int phase) const {
    if (!live_ || !data_ || !signs_.chosen() || body < 0 || body >= BODIES || hand_bone_[size_t(body)] < 0) return false;
    const int slot = (hist_head_ - phase_lag(phase) + MOTION_HIST * 4) % MOTION_HIST;
    return hold_hist_[size_t(body)][size_t(slot)] != 0u;
}

float Stands::sign_weight_phase(int body, int phase) const {
    if (!live_ || !data_ || !signs_.chosen() || body < 0 || body >= BODIES || hand_bone_[size_t(body)] < 0) return 0.0f;
    const int slot = (hist_head_ - phase_lag(phase) + MOTION_HIST * 4) % MOTION_HIST;
    return sign_w_hist_[size_t(body)][size_t(slot)];
}

float Stands::sit_weight_phase(int body, int phase) const {
    if (!live_ || !data_ || body < 0 || body >= BODIES) return 0.0f;
    const int slot = (hist_head_ - phase_lag(phase) + MOTION_HIST * 4) % MOTION_HIST;
    return sit_w_hist_[size_t(body)][size_t(slot)];
}

// Turns the crowd to face the camera's position, converted into WWE '13's
// coordinates.
void Stands::face(const float eye[3]) {
    if (!live_ || !data_) return;
    // (the camera's place in WWE '13's units: No Mercy's world is WWE '13's turned half about z and scaled)
    const double s = data_->scale, pt[3] = { -double(eye[0]) / s, -double(eye[1]) / s, double(eye[2]) / s };
    std::vector<std::vector<wwe13_crowd::Member>> g(groups_.size());
    for (size_t i = 0; i < groups_.size(); i++) for (const Seat& m : groups_[i]) g[i].push_back({ m.x, m.y, m.z, m.word });
    wwe13_crowd::face(data_->k, g, facing_at_, pt);
    for (size_t i = 0; i < groups_.size(); i++) for (size_t j = 0; j < groups_[i].size(); j++) groups_[i][j].word = g[i][j].word;
}

// The scale between WWE '13's units and the game's; 1 when nothing is loaded.
double Stands::scale() const { return data_ ? data_->scale : 1.0; }
// The triangles of a crowd body.
const std::vector<Stands::Tri>& Stands::triangles(int body) const { return data_->tris[size_t(body)]; }
// The RGBA pixels of crowd picture t.
const std::vector<uint8_t>& Stands::picture(int t) const { return data_->pics[size_t(t)].rgba; }
// The width of crowd picture t.
uint32_t Stands::picture_w(int t) const { return data_->pics[size_t(t)].w; }
// The height of crowd picture t.
uint32_t Stands::picture_h(int t) const { return data_->pics[size_t(t)].h; }
// 806F8DF8 / 806F8F0C for a 64 x 128 target: top = near x tan(0.65 x fov) (fov x 1.2 on a widescreen picture), right = top x w / h
// x 0.945, then on a widescreen picture top x 3 x 0.25. (Its PAL rule, 80006CA0 == 4: top x 0.909, isn't this game's.)
float Stands::impostor_top(bool wide) const {
    const Impostor& c = data_->cam;
    const float fov = wide ? c.fov * c.k12 : c.fov;
    float top = c.near_ * std::tan(c.k065 * fov);
    if (wide) top = c.k3 * top * c.k025;
    return top;
}
// The half-width of the impostor camera's view at its near plane; "wide" uses
// the widened field of view.
float Stands::impostor_right(bool wide) const {
    const Impostor& c = data_->cam;
    const float fov = wide ? c.fov * c.k12 : c.fov;
    const float top = c.near_ * std::tan(c.k065 * fov);
    return top * float(TW) / float(TH) * c.k0945;
}
// The impostor camera's near distance.
float Stands::impostor_near() const { return data_->cam.near_; }
// The impostor camera's far distance.
float Stands::impostor_far() const { return data_->cam.far_; }
// Where the impostor camera stands.
std::array<float, 3> Stands::impostor_eye() const { const Impostor& c = data_->cam; return { 0.0f, c.ten * c.off_y, c.ten * c.off_z }; }
// 80104304: a card's corner k (0..3, the strip's order) in WWE '13's units and its texture place (0..1 of the target)
void Stands::card(int k, float& x, float& y, float& s, float& t) const {
    const Impostor& c = data_->cam;
    x = float(c.card[size_t(2 * k)]); y = float(c.card[size_t(2 * k + 1)]);
    s = float(c.card_uv[size_t(2 * k)]) / 256.0f; t = float(c.card_uv[size_t(2 * k + 1)]) / 256.0f;
}
// 80104304's colour: the member's shade x the tint >> 8, each channel, then 80102B58 doubles each channel, at most 255. The tint
// is from the stage's light slot 7 with 0x808E5AB8 at its value in play (Data::tint; read_light above).
std::array<uint8_t, 3> Stands::card_colour(uint32_t word) const {
    std::array<uint8_t, 3> o{};
    for (int c = 0; c < 3; c++) {
        const int v = int((word & 0xFFu) * uint32_t(data_->tint[size_t(c)])) >> 8 & 0xFF;
        o[size_t(c)] = uint8_t(std::min(255, v * 2));
    }
    return o;
}
// 80104950 (the ringside draw, r9 0): each channel the word's byte (r g b: bits 0-7, 8-15, 16-23) x the tint >> 8; 80102B58
// doubles each, at most 255.
std::array<uint8_t, 3> Stands::ringside_colour(uint32_t word) const {
    std::array<uint8_t, 3> o{};
    for (int c = 0; c < 3; c++) {
        const int v = int(((word >> (8 * c)) & 0xFFu) * uint32_t(data_->tint[size_t(c)])) >> 8 & 0xFF;
        o[size_t(c)] = uint8_t(std::min(255, v * 2));
    }
    return o;
}
// The corners (vertex and texture coordinate pairs) of a crowd body.
const std::vector<Stands::Corner>& Stands::corners(int body) const { return data_->corners[size_t(body)]; }
// The triangle list over a crowd body's corners.
const std::vector<uint32_t>& Stands::corner_tris(int body) const { return data_->corner_tris[size_t(body)]; }
// [akicrowd]
const std::vector<wwe13_body::Bone>& Stands::bones(int body) const { return data_->bodies[size_t(body)].bones; }
std::vector<wwe13_motion::Mat> Stands::bind(int body) const {
    return wwe13_motion::Player(data_->play, data_->fmt, data_->bodies[size_t(body)].bones).binds();
}
void Stands::body_height(int body, float& foot_y, float& head_y) const {
    foot_y = -1e30f; head_y = 1e30f;
    for (const wwe13_body::Vertex& v : data_->bodies[size_t(body)].meshes[0].vertices) {
        if (v.bones.empty()) continue;
        foot_y = std::max(foot_y, float(v.p[1])); head_y = std::min(head_y, float(v.p[1]));
    }
}
// The stands' two random counters, for tests.
void Stands::counters(uint32_t& jitter, uint32_t& running) { jitter = g_jitter; running = g_running; }
// Each body's current motion as text, or "not running".
std::string Stands::state() const {
    if (!data_ || !data_->run) return "not running";
    std::ostringstream s;
    for (int i = 0; i < BODIES; i++) s << (i ? ", " : "") << data_->run->body[size_t(i)].id << "/" << data_->run->body[size_t(i)].sub;
    return s.str();
}

void Stands::fit_to_arena_mesh(const std::vector<MeshTri>& tris) {
    if (!data_ || tris.empty()) return;
    Data& d = *data_;
    if (raw_groups_.empty() && !groups_.empty()) raw_groups_ = groups_;
    if (raw_dense_groups_.empty() && !dense_groups_.empty()) raw_dense_groups_ = dense_groups_;

    struct FTri { float p[3][3]; float hmin, hmax; };
    struct WSeg { float x0, z0, x1, z1, hmin, hmax; };

    std::vector<FTri> floors, ceils;
    std::vector<WSeg> walls;
    std::vector<MeshTri> flat_suites;
    floors.reserve(tris.size() / 2u);
    ceils.reserve(tris.size() / 3u);
    walls.reserve(tris.size() / 2u);

    int sloped_mid = 0;
    for (const MeshTri& t : tris) {
        const float* a = t.p[0];
        const float* b = t.p[1];
        const float* c = t.p[2];
        const float ux = b[0] - a[0], uy = b[1] - a[1], uz = b[2] - a[2];
        const float vx = c[0] - a[0], vy = c[1] - a[1], vz = c[2] - a[2];
        const float nx = uy * vz - uz * vy;
        const float ny = uz * vx - ux * vz;
        const float nz = ux * vy - uy * vx;
        const float len = std::sqrt(nx * nx + ny * ny + nz * nz);
        if (len < 1e-3f) continue;
        const float any = std::fabs(ny) / len;
        const float hmin = std::min({ a[1], b[1], c[1] });
        const float hmax = std::max({ a[1], b[1], c[1] });
        const float cx = (a[0] + b[0] + c[0]) * (1.0f / 3.0f);
        const float ch = (a[1] + b[1] + c[1]) * (1.0f / 3.0f);
        const float cz = (a[2] + b[2] + c[2]) * (1.0f / 3.0f);
        const float R = std::hypot(cx, cz);

        if (any >= 0.30f) {
            FTri ft{};
            std::memcpy(ft.p, t.p, sizeof ft.p);
            ft.hmin = hmin; ft.hmax = hmax;
            floors.push_back(ft);
            if (any >= 0.55f) ceils.push_back(ft);
            if (any > 0.98f && R > 4500.0f && ch > 1350.0f && ch < 1400.0f && (hmax - hmin) < 5.0f) {
                flat_suites.push_back(t);
            }
            if (any > 0.35f && any < 0.95f && R > 5200.0f && ch > 1280.0f && ch < 1650.0f && (hmax - hmin) > 40.0f) {
                sloped_mid++;
            }
        } else if ((hmax - hmin) >= 18.0f) {
            // Project vertical/steep wall triangle onto its longest XZ segment.
            const float* p0 = a; const float* p1 = b;
            float best_d = (b[0] - a[0]) * (b[0] - a[0]) + (b[2] - a[2]) * (b[2] - a[2]);
            const float d1 = (c[0] - b[0]) * (c[0] - b[0]) + (c[2] - b[2]) * (c[2] - b[2]);
            if (d1 > best_d) { best_d = d1; p0 = b; p1 = c; }
            const float d2 = (a[0] - c[0]) * (a[0] - c[0]) + (a[2] - c[2]) * (a[2] - c[2]);
            if (d2 > best_d) { best_d = d2; p0 = c; p1 = a; }
            if (best_d > 1.0f) {
                walls.push_back({ p0[0], p0[2], p1[0], p1[2], hmin, hmax });
            }
        }
    }

    // Fast flat 2D XZ spatial grid (128x128 over [-12800, +12800], cell = 200u).
    constexpr int GN = 128;
    constexpr float GMIN = -12800.0f;
    constexpr float INV_CELL = 1.0f / 200.0f;
    auto cell_i = [](float v) -> int {
        return std::clamp(int(std::floor((v - GMIN) * INV_CELL)), 0, GN - 1);
    };
    std::vector<std::vector<uint32_t>> fgrid(size_t(GN * GN));
    std::vector<std::vector<uint32_t>> cgrid(size_t(GN * GN));
    std::vector<std::vector<uint32_t>> wgrid(size_t(GN * GN));

    for (uint32_t i = 0; i < uint32_t(floors.size()); ++i) {
        const auto& t = floors[i];
        const int x0 = cell_i(std::min({ t.p[0][0], t.p[1][0], t.p[2][0] }));
        const int x1 = cell_i(std::max({ t.p[0][0], t.p[1][0], t.p[2][0] }));
        const int z0 = cell_i(std::min({ t.p[0][2], t.p[1][2], t.p[2][2] }));
        const int z1 = cell_i(std::max({ t.p[0][2], t.p[1][2], t.p[2][2] }));
        for (int gx = x0; gx <= x1; ++gx)
            for (int gz = z0; gz <= z1; ++gz)
                fgrid[size_t(gz * GN + gx)].push_back(i);
    }
    for (uint32_t i = 0; i < uint32_t(ceils.size()); ++i) {
        const auto& t = ceils[i];
        const int x0 = cell_i(std::min({ t.p[0][0], t.p[1][0], t.p[2][0] }));
        const int x1 = cell_i(std::max({ t.p[0][0], t.p[1][0], t.p[2][0] }));
        const int z0 = cell_i(std::min({ t.p[0][2], t.p[1][2], t.p[2][2] }));
        const int z1 = cell_i(std::max({ t.p[0][2], t.p[1][2], t.p[2][2] }));
        for (int gx = x0; gx <= x1; ++gx)
            for (int gz = z0; gz <= z1; ++gz)
                cgrid[size_t(gz * GN + gx)].push_back(i);
    }
    for (uint32_t i = 0; i < uint32_t(walls.size()); ++i) {
        const auto& w = walls[i];
        const int x0 = cell_i(std::min(w.x0, w.x1));
        const int x1 = cell_i(std::max(w.x0, w.x1));
        const int z0 = cell_i(std::min(w.z0, w.z1));
        const int z1 = cell_i(std::max(w.z0, w.z1));
        for (int gx = x0; gx <= x1; ++gx)
            for (int gz = z0; gz <= z1; ++gz)
                wgrid[size_t(gz * GN + gx)].push_back(i);
    }

    auto pt_in_tri_xz = [](float px, float pz, const FTri& t, float& out_h) -> bool {
        const float* a = t.p[0]; const float* b = t.p[1]; const float* c = t.p[2];
        const float v0x = c[0] - a[0], v0z = c[2] - a[2];
        const float v1x = b[0] - a[0], v1z = b[2] - a[2];
        const float v2x = px - a[0],   v2z = pz - a[2];
        const float d00 = v0x * v0x + v0z * v0z;
        const float d01 = v0x * v1x + v0z * v1z;
        const float d02 = v0x * v2x + v0z * v2z;
        const float d11 = v1x * v1x + v1z * v1z;
        const float d12 = v1x * v2x + v1z * v2z;
        const float den = d00 * d11 - d01 * d01;
        if (std::fabs(den) < 1e-5f) return false;
        const float inv = 1.0f / den;
        const float u = (d11 * d02 - d01 * d12) * inv;
        const float v = (d00 * d12 - d01 * d02) * inv;
        if (u >= -0.002f && v >= -0.002f && (u + v) <= 1.002f) {
            out_h = a[1] + u * (c[1] - a[1]) + v * (b[1] - a[1]);
            return true;
        }
        return false;
    };

    auto query_floor = [&](float px, float pz, float h_ref, float lo_off, float hi_off, float& out_h) -> bool {
        const int gx = cell_i(px), gz = cell_i(pz);
        const auto& cell = fgrid[size_t(gz * GN + gx)];
        float best_d = 1e9f;
        bool found = false;
        const float h_lo = h_ref - lo_off, h_hi = h_ref + hi_off;
        for (uint32_t ti : cell) {
            const FTri& t = floors[ti];
            if (t.hmax < h_lo || t.hmin > h_hi) continue;
            float hy = 0.0f;
            if (pt_in_tri_xz(px, pz, t, hy) && hy >= h_lo && hy <= h_hi) {
                const float dist = std::fabs(hy - h_ref);
                if (dist < best_d) { best_d = dist; out_h = hy; found = true; }
            }
        }
        return found;
    };

    auto has_ceiling = [&](float px, float pz, float h_lo, float h_hi) -> bool {
        const int gx = cell_i(px), gz = cell_i(pz);
        for (uint32_t ti : cgrid[size_t(gz * GN + gx)]) {
            const FTri& t = ceils[ti];
            if (t.hmax < h_lo || t.hmin > h_hi) continue;
            float hy = 0.0f;
            if (pt_in_tri_xz(px, pz, t, hy) && hy >= h_lo && hy <= h_hi) return true;
        }
        return false;
    };

    auto seg_hits_wall = [&](float x0, float z0, float x1, float z1, float h_lo, float h_hi, float& out_t) -> bool {
        const int gx0 = cell_i(std::min(x0, x1)), gx1 = cell_i(std::max(x0, x1));
        const int gz0 = cell_i(std::min(z0, z1)), gz1 = cell_i(std::max(z0, z1));
        const float dx = x1 - x0, dz = z1 - z0;
        float best_t = 2.0f;
        for (int gx = gx0; gx <= gx1; ++gx) {
            for (int gz = gz0; gz <= gz1; ++gz) {
                for (uint32_t wi : wgrid[size_t(gz * GN + gx)]) {
                    const WSeg& w = walls[wi];
                    if (w.hmax < h_lo || w.hmin > h_hi) continue;
                    const float ex = w.x1 - w.x0, ez = w.z1 - w.z0;
                    const float denom = dx * ez - dz * ex;
                    if (std::fabs(denom) < 1e-5f) continue;
                    const float qx = w.x0 - x0, qz = w.z0 - z0;
                    const float t = (qx * ez - qz * ex) / denom;
                    const float u = (qx * dz - qz * dx) / denom;
                    if (t >= 0.0f && t <= 1.0f && u >= -0.02f && u <= 1.02f) {
                        if (t < best_t) best_t = t;
                    }
                }
            }
        }
        if (best_t <= 1.0f) { out_t = best_t; return true; }
        return false;
    };

    const bool is_flat_suites = (flat_suites.size() >= 12u && sloped_mid == 0);

    // Pre-build 2-row VIP luxury box seats strictly inside each flat luxury box compartment.
    std::vector<Seat> box_seats;
    if (is_flat_suites) {
        std::vector<uint8_t> used(flat_suites.size(), 0u);
        auto same_xz = [](const float* a, const float* b) {
            return std::fabs(a[0] - b[0]) < 2.0f && std::fabs(a[2] - b[2]) < 2.0f;
        };
        for (size_t i = 0; i < flat_suites.size(); ++i) {
            if (used[i]) continue;
            for (size_t j = i + 1; j < flat_suites.size(); ++j) {
                if (used[j]) continue;
                int shared = 0;
                for (int a = 0; a < 3; ++a)
                    for (int b = 0; b < 3; ++b)
                        if (same_xz(flat_suites[i].p[a], flat_suites[j].p[b])) shared++;
                if (shared != 2) continue;
                used[i] = used[j] = 1u;
                std::vector<std::array<float, 3>> pts;
                pts.reserve(4);
                for (int a = 0; a < 3; ++a) pts.push_back({ flat_suites[i].p[a][0], flat_suites[i].p[a][1], flat_suites[i].p[a][2] });
                for (int b = 0; b < 3; ++b) {
                    bool dup = false;
                    for (const auto& q : pts) if (same_xz(q.data(), flat_suites[j].p[b])) { dup = true; break; }
                    if (!dup) pts.push_back({ flat_suites[j].p[b][0], flat_suites[j].p[b][1], flat_suites[j].p[b][2] });
                }
                if (pts.size() != 4u) break;
                std::sort(pts.begin(), pts.end(), [](const auto& a, const auto& b) {
                    return (a[0] * a[0] + a[2] * a[2]) < (b[0] * b[0] + b[2] * b[2]);
                });
                auto in0 = pts[0], in1 = pts[1], out0 = pts[2], out1 = pts[3];
                const float d00 = std::hypot(out0[0] - in0[0], out0[2] - in0[2]);
                const float d01 = std::hypot(out1[0] - in0[0], out1[2] - in0[2]);
                if (d00 > d01) std::swap(out0, out1);
                const float qmx = 0.25f * (in0[0] + in1[0] + out0[0] + out1[0]);
                const float qmz = 0.25f * (in0[2] + in1[2] + out0[2] + out1[2]);
                // Skip the luxury-box bay directly behind the entrance stage & Titantron.
                if (qmz > 5200.0f && std::fabs(qmx) < 3200.0f) break;

                const float floor_h = 0.25f * (in0[1] + in1[1] + out0[1] + out1[1]);
                const float depth = std::max(1.0f, 0.5f * (std::hypot(out0[0] - in0[0], out0[2] - in0[2]) +
                                                           std::hypot(out1[0] - in1[0], out1[2] - in1[2])));
                // Two neat VIP box rows strictly behind the front parapet and well in front of the interior box back wall:
                // Row 1: 135u behind parapet at floor_h + 20 (chest/head look cleanly over parapet, knees well behind wall).
                // Row 2: 275u behind parapet at floor_h + 75 (tiered box row seeing cleanly over Row 1, well under ceiling).
                constexpr float kRows[2][2] = { { 135.0f, 20.0f }, { 275.0f, 75.0f } };
                for (int ri = 0; ri < 2; ++ri) {
                    const float t = std::clamp(kRows[ri][0] / depth, 0.05f, 0.45f);
                    const float h_seat = floor_h + kRows[ri][1];
                    const float Lx = in0[0] + (out0[0] - in0[0]) * t;
                    const float Lz = in0[2] + (out0[2] - in0[2]) * t;
                    const float Rx = in1[0] + (out1[0] - in1[0]) * t;
                    const float Rz = in1[2] + (out1[2] - in1[2]) * t;
                    const float rw = std::hypot(Rx - Lx, Rz - Lz);
                    if (rw < 80.0f) continue;
                    const float tx = (Rx - Lx) / rw, tz = (Rz - Lz) / rw;
                    const int n = std::max(1, int(rw / 88.0f));
                    for (int k = 0; k < n; ++k) {
                        const float u = (float(k) + 0.5f) / float(n);
                        const float px = Lx + (Rx - Lx) * u;
                        const float pz = Lz + (Rz - Lz) * u;
                        float dummy_t = 0.0f;
                        // Respect every real 3D interior box divider wall and vertical window mullion.
                        if (seg_hits_wall(px - 46.0f * tx, pz - 46.0f * tz, px + 46.0f * tx, pz + 46.0f * tz,
                                          h_seat + 20.0f, h_seat + 135.0f, dummy_t)) continue;
                        const float R = std::hypot(px, pz);
                        if (R < 1.0f) continue;
                        const float fx = -px / R, fz = -pz / R;
                        if (seg_hits_wall(px - 44.0f * fx, pz - 44.0f * fz, px + 44.0f * fx, pz + 44.0f * fz,
                                          h_seat + 20.0f, h_seat + 135.0f, dummy_t)) continue;
                        if (has_ceiling(px, pz, h_seat + 25.0f, h_seat + 145.0f)) continue;
                        const double ring_pt[3] = { 0.0, double(-h_seat), 0.0 };
                        wwe13_crowd::Member tmp{ px, -h_seat, pz, 0u };
                        const uint32_t yaw12 = wwe13_crowd::facing(d.k, tmp, ring_pt);
                        const uint32_t sh = uint32_t(wwe13_crowd::shade(d.k, tmp)) & 0xFFu;
                        const uint32_t word = ((yaw12 << 19) & 0x7F000000u) | (255u << 8) | sh;
                        box_seats.push_back({ px, -h_seat, pz, word });
                    }
                }
                break;
            }
        }
    }

    size_t st_in = 0, st_kept = 0, st_nudged = 0, st_nofloor = 0, st_ledge = 0, st_wall = 0, st_ceil = 0;
    auto fit_list = [&](const std::vector<std::vector<Seat>>& src, std::vector<std::vector<Seat>>& dst, bool record_stats) {
        dst.assign(src.size(), {});
        for (size_t g = 0; g < src.size(); ++g) {
            dst[g].reserve(src[g].size());
            for (const Seat& m : src[g]) {
                // Preserve flat floor/ringside chairs untouched (already fit to floor layout & barricade).
                if (std::fabs(m.y) <= 15.0f) {
                    dst[g].push_back(m);
                    continue;
                }
                if (record_stats) st_in++;
                const float mh = -m.y;
                if (is_flat_suites && mh >= 1150.0f && mh <= 1740.0f) continue;

                const float R = std::hypot(m.x, m.z);
                if (R < 1.0f) continue;
                const float fx = -m.x / R, fz = -m.z / R;

                float fy = 0.0f;
                if (!query_floor(m.x, m.z, mh, 135.0f, 95.0f, fy)) {
                    if (record_stats) st_nofloor++;
                    continue;
                }

                float nx = m.x, ny = fy, nz = m.z;
                float tb = 0.0f;
                bool back_blocked = seg_hits_wall(nx, nz, nx - 48.0f * fx, nz - 48.0f * fz, ny + 55.0f, ny + 135.0f, tb);
                if (!back_blocked) {
                    float back_h = 0.0f;
                    if (query_floor(nx - 34.0f * fx, nz - 34.0f * fz, ny, 45.0f, 120.0f, back_h) && back_h > ny + 44.0f) {
                        back_blocked = true;
                        tb = 0.55f;
                    }
                }
                if (back_blocked) {
                    const float shift = std::clamp(52.0f - tb * 48.0f, 14.0f, 46.0f);
                    const float tx = nx + shift * fx, tz = nz + shift * fz;
                    float ty = 0.0f;
                    float tb2 = 0.0f;
                    float back_h2 = 0.0f;
                    const bool ok_flr = query_floor(tx, tz, ny, 45.0f, 45.0f, ty);
                    const bool bad_w2 = ok_flr && seg_hits_wall(tx, tz, tx - 48.0f * fx, tz - 48.0f * fz, ty + 55.0f, ty + 135.0f, tb2);
                    const bool bad_s2 = ok_flr && query_floor(tx - 34.0f * fx, tz - 34.0f * fz, ty, 45.0f, 120.0f, back_h2) && (back_h2 > ty + 44.0f);
                    if (!ok_flr || bad_w2 || bad_s2) {
                        if (record_stats) st_wall++;
                        continue;
                    }
                    nx = tx; ny = ty; nz = tz;
                    if (record_stats) st_nudged++;
                }

                float tf = 0.0f;
                if (seg_hits_wall(nx, nz, nx + 30.0f * fx, nz + 30.0f * fz, ny + 20.0f, ny + 115.0f, tf)) {
                    if (record_stats) st_wall++;
                    continue;
                }
                float f_ahead = 0.0f;
                const bool has_front_floor = query_floor(nx + 46.0f * fx, nz + 46.0f * fz, ny, 95.0f, 45.0f, f_ahead);
                const bool has_front_parapet = !has_front_floor && seg_hits_wall(nx, nz, nx + 54.0f * fx, nz + 54.0f * fz, ny - 10.0f, ny + 95.0f, tf);
                if (!has_front_floor && !has_front_parapet) {
                    if (record_stats) st_ledge++;
                    continue;
                }
                if (has_ceiling(nx, nz, ny + 25.0f, ny + 145.0f)) {
                    if (record_stats) st_ceil++;
                    continue;
                }

                Seat out = m;
                out.x = nx;
                out.y = -(ny + 4.0f);
                out.z = nz;
                dst[g].push_back(out);
                if (record_stats) st_kept++;
            }
        }
        if (is_flat_suites && !box_seats.empty() && !dst.empty()) {
            for (size_t k = 0; k < box_seats.size(); ++k) {
                dst[k % dst.size()].push_back(box_seats[k]);
            }
        }
    };

    fit_list(raw_dense_groups_, dense_groups_, true);
    fit_list(raw_groups_, groups_, false);
    mesh_fitted_ = true;

    fprintf(stderr, "[stands] mesh-fit: %zu -> %zu elevated seats (+%zu VIP box seats, %zu nudged; dropped: nofloor=%zu ledge=%zu wall=%zu ceil=%zu; flat_suites=%d)\n",
            st_in, st_kept, box_seats.size(), st_nudged, st_nofloor, st_ledge, st_wall, st_ceil, is_flat_suites ? 1 : 0);
    fflush(stderr);
}

}  // namespace wwe13_stands
