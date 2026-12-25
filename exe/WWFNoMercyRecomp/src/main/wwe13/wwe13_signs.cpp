// [wwe13crowd step 12, 2026-12-02] See wwe13_signs.h. Its developer twin is tools/wwe13/signs.py (the file byte for byte, the
// choice slot for slot); test/wwe13_signs_test.cpp runs this code for it.
#include "wwe13_signs.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>
#include <set>
#include <sstream>
#include "wwe13_arena.h"
#include "wwe13_crowd.h"

namespace wwe13_signs {
namespace {
using Bytes = std::vector<uint8_t>;
using json = nlohmann::json;

// Appends a 32-bit value, least significant byte first.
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
// Reads a big-endian 32-bit value, or 0 if it would run past the data.
uint32_t be32(const Bytes& b, size_t o) { return o + 4 <= b.size() ? uint32_t(b[o]) << 24 | uint32_t(b[o + 1]) << 16 | uint32_t(b[o + 2]) << 8 | b[o + 3] : 0; }

// main.dol's code: an instruction's word, its top 16 bits checked (its opcode and registers), its immediate returned
struct Code {
    const Bytes& dol; bool ok = true;
    uint32_t word(uint32_t a) { Bytes w; if (!wwe13_crowd::dol_bytes(dol, a, 4, w)) { ok = false; return 0; } return be32(w, 0); }
    int32_t imm(uint32_t a, uint32_t top) { const uint32_t w = word(a); if (w >> 16 != top) { ok = false; return 0; } return int32_t(int16_t(w & 0xFFFF)); }
    void is(uint32_t a, uint32_t w) { if (word(a) != w) ok = false; }
    uint32_t pair(uint32_t lis, uint32_t lis_top, uint32_t addi, uint32_t addi_top) {      // (lis rX, hi; addi rY, rX, lo)
        const int32_t hi = imm(lis, lis_top), lo = imm(addi, addi_top);
        return uint32_t(hi) * 0x10000u + uint32_t(lo);
    }
};
constexpr uint32_t SDA2 = 0x808F32A0u;       // (r2 of WWE '13 USA: the small data its lfs reads, -0x6AC8 = 1.0 ...)

// the file's numbers
struct Rules {
    uint32_t stage_lo = 0, stage_hi = 0, stage_no = 0, pool_at = 0;
    std::array<uint32_t, SLOTS> pool{};
    uint32_t k_default = 0, n_a = 0, k_a = 0, n_b = 0, k_b = 0, max_men = 0, slot_mul = 0, slot_mod = 0;
};
// Reads the rules for the crowd's signs from the game's program by checking
// the instructions at their known addresses and taking their constants: which
// stages are Attitude Era ones, where the sign pools are, how many signs a
// wrestler gets by the number of wrestlers, and which slot a wrestler's sign
// goes to. Fails if the code isn't the expected one.
bool read_rules(const Bytes& dol, const std::string& stage, Rules& r, std::string& why) {
    Code c{ dol };
    // 8013E7D4 -> 8013E7F8: an Attitude Era stage is 0x1C..0x31 (cmpwi r3, lo; blt; cmpwi r3, hi; bgt)
    r.stage_lo = uint32_t(c.imm(0x8013E7F8, 0x2C03)); c.is(0x8013E7FC, 0x41800014);
    r.stage_hi = uint32_t(c.imm(0x8013E800, 0x2C03)); c.is(0x8013E804, 0x4181000C);
    // 80107228: the modern pool (lis r5 / addi r5, r5) and the Attitude Era one (lis r3 / addi r3, r3), 8 pairs of words each
    // (li r0, 8), a pool entry's sign = entry x 10 + 1 (mulli r3, r0, 10; addi r0, r3, 1)
    const uint32_t modern = c.pair(0x80107230, 0x3CA0, 0x8010723C, 0x38A5), attitude = c.pair(0x80107278, 0x3C60, 0x80107280, 0x3863);
    c.is(0x80107238, 0x38000008); c.is(0x8010727C, 0x38000008); c.is(0x8010726C, 0x48037569);
    c.is(0x80107350, 0x1C60000A); c.is(0x80107354, 0x38030001);
    // 80107560: k signs a man: li r23, 4; with five men (cmpwi r30, 5) li r23, 3; six (cmpwi r30, 6) li r23, 2; men at most six
    r.k_default = uint32_t(c.imm(0x801076B0, 0x3AE0));
    r.n_a = uint32_t(c.imm(0x801076DC, 0x2C1E)); r.k_a = uint32_t(c.imm(0x801076E4, 0x3AE0));
    r.n_b = uint32_t(c.imm(0x801076EC, 0x2C1E)); r.k_b = uint32_t(c.imm(0x801076F4, 0x3AE0));
    r.max_men = uint32_t(c.imm(0x8010769C, 0x2C1E));
    // 8032126C: the slot a man's sign goes to, (slot x 4) % 16 (slwi r4, r3, 2; srawi r0, r4, 4 .. slwi r0, r0, 4; subf)
    c.is(0x80321328, 0x5464103A); c.is(0x80321330, 0x7C802670); c.is(0x80321340, 0x54002036);
    r.slot_mul = 4; r.slot_mod = 16;
    if (!c.ok) { why = "main.dol's sign code isn't WWE '13 USA's"; return false; }
    char* end = nullptr;
    r.stage_no = uint32_t(std::strtoul(stage.c_str(), &end, 10));
    if (stage.empty() || !end || *end) { why = "stage " + stage + " has no number"; return false; }
    r.pool_at = r.stage_no >= r.stage_lo && r.stage_no <= r.stage_hi ? attitude : modern;
    Bytes p;
    if (!wwe13_crowd::dol_bytes(dol, r.pool_at, 4 * SLOTS, p)) { why = "main.dol has no sign pool"; return false; }
    for (int i = 0; i < SLOTS; i++) r.pool[size_t(i)] = be32(p, 4 * size_t(i));
    return true;
}
}  // namespace

// A name reduced to a key for matching: an "auto:" prefix dropped, then only
// letters and digits, in lower case.
std::string key_of(const std::string& s) {
    std::string t = s;
    if (t.compare(0, 5, "auto:") == 0) t = t.substr(5);
    std::string o;
    for (char ch : t) if (std::isalnum(uint8_t(ch))) o.push_back(char(std::tolower(uint8_t(ch))));
    return o;
}

// ---- the file, read --------------------------------------------------------------------------------------------------------
struct Entry { int id = 0; bool names = false, pool = false; std::string pool_name; std::vector<std::string> who; int from = 0, to = 0; };   // (pool: one of a pool's signs)
struct Data {
    std::string stage;
    Rules rules;
    std::string bone;
    float one = 1.0f, k256 = 0.0f;
    Board board;
    std::map<std::string, int> game_years, version_years;
    std::vector<Entry> entries;                 // (every sign the file has, in the recipe's order: the stage's pool, the named)
    std::map<int, size_t> entry_of;
    std::vector<wwe13_arena::Picture> pics;     // (one an entry, the same order)
};

namespace {
// the recipe's signs, in its order: its superstars' then its pools' (every field checked)
bool recipe_entries(const json& j, std::vector<Entry>& out, std::map<std::string, int>& games, std::map<std::string, int>& versions, std::string& why) {
    out.clear(); games.clear(); versions.clear();
    if (!j.is_object() || j.value("version", 0) != 1 || !j.contains("superstars") || !j["superstars"].is_array() || !j.contains("pools") || !j["pools"].is_array()) {
        why = "signs.json isn't a version 1 recipe"; return false;
    }
    for (const char* k : { "game_years", "version_years" }) {
        if (!j.contains(k) || !j[k].is_object()) { why = std::string("signs.json has no ") + k; return false; }
        for (const auto& [n, y] : j[k].items()) { if (!y.is_number_integer()) { why = std::string("signs.json ") + k + ": " + n; return false; } (k[0] == 'g' ? games : versions)[n] = y.get<int>(); }
    }
    std::set<int> seen;
    for (const char* group : { "superstars", "pools" })
        for (const json& s : j[group]) {
            if (!s.is_object() || !s.contains("signs") || !s["signs"].is_array()) { why = std::string("signs.json: a ") + group + " entry without signs"; return false; }
            const std::string pname = (group[0] == 'p') ? s.value("pool", std::string()) : std::string();
            for (const json& x : s["signs"]) {
                Entry e;
                e.pool = group[0] == 'p';
                e.pool_name = pname;
                if (!x.is_object() || !x.contains("id") || !x["id"].is_number_integer()) { why = "signs.json: a sign without its number"; return false; }
                e.id = x["id"].get<int>();
                if (!seen.insert(e.id).second) { why = "signs.json: sign " + std::to_string(e.id) + " twice"; return false; }
                if (x.contains("who")) {
                    const json& w = x["who"];
                    const json& y = x.value("years", json());
                    if (!w.is_array() || !y.is_array() || y.size() != 2 || !y[0].is_number_integer() || !y[1].is_number_integer()) { why = "signs.json: sign " + std::to_string(e.id) + "'s who / years"; return false; }
                    e.names = true;
                    for (const json& k : w) { if (!k.is_string()) { why = "signs.json: sign " + std::to_string(e.id) + "'s who"; return false; } e.who.push_back(k.get<std::string>()); }
                    e.from = y[0].get<int>(); e.to = y[1].get<int>();
                }
                out.push_back(std::move(e));
            }
        }
    return true;
}
// the sign pictures: audience.pac AUDE/BORD, its PACH's part 0, a PACH of texture lists by sign number
bool sign_pictures(const Bytes& audience, std::map<uint32_t, wwe13_arena::Picture>& out, std::string& why) {
    out.clear();
    auto unpack = [](const Bytes& raw, Bytes& o) {
        if (raw.size() >= 4 && !std::memcmp(raw.data(), "BPE ", 4)) return wwe13_arena::bpe_unpack(raw.data(), raw.size(), o);
        o = raw; return true;
    };
    for (const auto& [off, size] : wwe13_arena::pack_entries(audience, "AUDE", "BORD")) {
        if (off >= audience.size()) continue;
        const Bytes b(audience.begin() + std::ptrdiff_t(off), audience.begin() + std::ptrdiff_t(std::min(audience.size(), off + size)));
        for (const auto& [id, raw] : wwe13_arena::pach_parts(b)) {
            Bytes inner;
            if (id != 0 || !unpack(raw, inner)) continue;
            for (const auto& [sid, r2] : wwe13_arena::pach_parts(inner)) {
                Bytes tl;
                std::map<std::string, wwe13_arena::Picture> pics;
                if (!unpack(r2, tl) || !wwe13_arena::texlist_pictures(tl, pics) || pics.empty()) continue;
                out[sid] = std::move(pics.begin()->second);       // (each list holds one picture, "no01")
            }
        }
    }
    if (out.empty()) { why = "audience.pac has no sign pictures"; return false; }
    return true;
}
}  // namespace

// Makes the signs file for a stage: the rules, the bone of the hand that
// holds a sign, the sign board's shape from the stage's audience part, the
// draw constants, and the recipe's list of signs with their pictures. A
// Reconstructs era-accurate WWF Attitude Scratch on Attitude crowd sign 5091 ("[WW] ATTITUDE" -> "[WWF] ATTITUDE")
// using the same native No Mercy 0x0077 scratch emblem (no (R)) across all 22 Attitude Era stages (0028..0049).
void apply_wwf_sign_logos(const std::string& stage, const wwe13_arena::WwfLogos* logos,
                          std::map<uint32_t, wwe13_arena::Picture>& pics) {
    if (!wwe13_arena::is_attitude_era_stage(stage) || !logos) return;
    const auto& src = logos->scratch;
    if (src.w == 0 || src.h == 0 || src.rgba.size() < size_t(src.w) * src.h * 4u) return;
    auto it = pics.find(5091u);
    if (it == pics.end() || it->second.w != 64 || it->second.h != 32) return;
    const wwe13_arena::Picture& orig = it->second;

    // Sample clean off-white posterboard tone from top-left corner (x=0..4, y=0..4).
    int sr = 0, sg = 0, sb = 0, cnt = 0;
    for (int y = 0; y < 5; ++y)
        for (int x = 0; x < 5; ++x) {
            const uint8_t* p = &orig.rgba[4u * (size_t(y) * 64u + size_t(x))];
            sr += p[0]; sg += p[1]; sb += p[2]; ++cnt;
        }
    const uint8_t bg_r = uint8_t(sr / cnt), bg_g = uint8_t(sg / cnt), bg_b = uint8_t(sb / cnt);

    constexpr int W = 128, H = 64;
    wwe13_arena::Picture out;
    out.w = W; out.h = H;
    out.rgba.resize(size_t(W) * size_t(H) * 4u, 255);
    for (int i = 0; i < W * H; ++i) {
        out.rgba[4u * size_t(i) + 0] = bg_r;
        out.rgba[4u * size_t(i) + 1] = bg_g;
        out.rgba[4u * size_t(i) + 2] = bg_b;
        out.rgba[4u * size_t(i) + 3] = 255;
    }

    // Single-pass Catmull-Rom cubic composite of WWF Attitude Scratch in dark charcoal ink + deep crimson underline.
    // Sign board world shape is ~2:1 wide (matching 128x64), so 66x60 in 128x64 displays at ~1.1:1 true proportions.
    const int sw = int(src.w), sh = int(src.h);
    const int dst_w = 66, dst_h = 60, dx0 = (W - dst_w) / 2, dy0 = 2;
    auto cubic_w = [](float t) -> float {
        t = std::fabs(t);
        if (t < 1.0f) return 1.5f * t * t * t - 2.5f * t * t + 1.0f;
        if (t < 2.0f) return -0.5f * t * t * t + 2.5f * t * t - 4.0f * t + 2.0f;
        return 0.0f;
    };
    for (int y = dy0; y < dy0 + dst_h; ++y) {
        const float sy = ((float(y - dy0) + 0.5f) / float(dst_h)) * float(sh) - 0.5f;
        const int iy = int(std::floor(sy));
        for (int x = dx0; x < dx0 + dst_w; ++x) {
            const float sx = ((float(x - dx0) + 0.5f) / float(dst_w)) * float(sw) - 0.5f;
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
                    pr += w * float(q[0]) * qa; pg += w * float(q[1]) * qa; pb += w * float(q[2]) * qa; pa += w * qa;
                }
            }
            const float a = std::clamp(pa, 0.0f, 1.0f);
            if (a <= 0.005f) continue;
            const float denom = std::max(pa, 1e-4f);
            float lr = std::clamp(pr / denom, 0.0f, 255.0f);
            float lg = std::clamp(pg / denom, 0.0f, 255.0f);
            float lb = std::clamp(pb / denom, 0.0f, 255.0f);
            const bool is_red = (lr > lg + 40.0f && lr > lb + 35.0f);
            if (!is_red) { lr = 48.0f; lg = 48.0f; lb = 52.0f; }
            uint8_t* d = &out.rgba[4u * (size_t(y) * size_t(W) + size_t(x))];
            d[0] = uint8_t(std::clamp(int(std::lround(d[0] * (1.0f - a) + lr * a)), 0, 255));
            d[1] = uint8_t(std::clamp(int(std::lround(d[1] * (1.0f - a) + lg * a)), 0, 255));
            d[2] = uint8_t(std::clamp(int(std::lround(d[2] * (1.0f - a) + lb * a)), 0, 255));
        }
    }

    // Preserve WWE '13's own "ATTITUDE" lettering band (source y=16..22, x=10..56) cleanly across the lower middle.
    for (int y = 32; y < 46; ++y) {
        const float fy = std::clamp(((float(y) + 0.5f) / float(H)) * 32.0f - 0.5f, 15.5f, 22.0f);
        const int y0 = int(std::floor(fy)), y1 = std::min(y0 + 1, 22);
        const float ty = fy - float(y0);
        for (int x = 20; x < 112; ++x) {
            const float fx = std::clamp(((float(x) + 0.5f) / float(W)) * 64.0f - 0.5f, 0.0f, 63.0f);
            const int x0 = int(std::floor(fx)), x1 = std::min(x0 + 1, 63);
            const float tx = fx - float(x0);
            const uint8_t* p00 = &orig.rgba[4u * (size_t(y0) * 64u + size_t(x0))];
            const uint8_t* p10 = &orig.rgba[4u * (size_t(y0) * 64u + size_t(x1))];
            const uint8_t* p01 = &orig.rgba[4u * (size_t(y1) * 64u + size_t(x0))];
            const uint8_t* p11 = &orig.rgba[4u * (size_t(y1) * 64u + size_t(x1))];
            float c[3];
            for (int ch = 0; ch < 3; ++ch) {
                const float top = float(p00[ch]) * (1.0f - tx) + float(p10[ch]) * tx;
                const float bot = float(p01[ch]) * (1.0f - tx) + float(p11[ch]) * tx;
                c[ch] = top * (1.0f - ty) + bot * ty;
            }
            const float luma = 0.299f * c[0] + 0.587f * c[1] + 0.114f * c[2];
            const bool is_red_orig = (c[0] > c[1] + 30.0f && c[0] > c[2] + 30.0f);
            if (is_red_orig) continue;
            // Ink opacity relative to light posterboard (~208): stamp crisp ATTITUDE letters with soft light halo.
            const float ink = std::clamp((190.0f - luma) / 135.0f, 0.0f, 1.0f);
            if (ink <= 0.08f) continue;
            uint8_t* d = &out.rgba[4u * (size_t(y) * size_t(W) + size_t(x))];
            d[0] = uint8_t(std::clamp(int(std::lround(d[0] * (1.0f - ink) + 28.0f * ink)), 0, 255));
            d[1] = uint8_t(std::clamp(int(std::lround(d[1] * (1.0f - ink) + 28.0f * ink)), 0, 255));
            d[2] = uint8_t(std::clamp(int(std::lround(d[2] * (1.0f - ink) + 30.0f * ink)), 0, 255));
        }
    }
    it->second = std::move(out);
}

// summary of what went in can be returned.
bool make_file(const Bytes& dol, const Bytes& bg, const Bytes& audience, const std::string& stage, const json& recipe, Bytes& out,
               std::string& why, std::string* summary, const wwe13_arena::WwfLogos* wwf_logos,
               const ExtraSigns* extra) {
    out.clear();
    Rules r;
    if (!read_rules(dol, stage, r, why)) return false;
    // the hand's bone (801030D8 lis r25 / 801030FC addi r4, r25: its name, looked up in each body by 801030E4's call)
    Code c{ dol };
    const uint32_t bone_at = c.pair(0x801030D8, 0x3F20, 0x801030FC, 0x3899);
    // the board (80101C3C: part (lis r24, 1) + (addi r0, r24, -0x63C0) of the stage's audience part) and the draw's constants
    // (80102C04 lfs f5, -0x6AC8(r2): 1; 80102C28 lfs f2, -0x6AB0(r2): 1 / 256)
    const uint32_t board_id = uint32_t(c.imm(0x80101CAC, 0x3F00)) * 0x10000u + uint32_t(c.imm(0x80101CB4, 0x3818));
    const uint32_t one_at = SDA2 + uint32_t(c.imm(0x80102C04, 0xC0A2)), k_at = SDA2 + uint32_t(c.imm(0x80102C28, 0xC042));
    if (!c.ok) { why = "main.dol's sign draw isn't WWE '13 USA's"; return false; }
    Bytes bn;
    if (!wwe13_crowd::dol_bytes(dol, bone_at, 16, bn)) { why = "main.dol has no sign bone"; return false; }
    const std::string bone(reinterpret_cast<const char*>(bn.data()), strnlen(reinterpret_cast<const char*>(bn.data()), 16));
    float one = 0, k256 = 0;
    if (bone.empty() || !wwe13_crowd::dol_float(dol, one_at, one) || !wwe13_crowd::dol_float(dol, k_at, k256)) { why = "main.dol has no sign constants"; return false; }
    Bytes part;
    std::vector<std::array<float, 3>> points;
    std::vector<wwe13_arena::RigidTri> tris;
    if (!wwe13_crowd::nested_part(bg, stage, board_id, part, why)) return false;
    if (!wwe13_arena::rigid_triangles(part, points, tris)) { why = "stage " + stage + "'s sign board isn't a model"; return false; }
    // the recipe's signs this stage can hold: its pool's 16 (the recipe's word on each, else generic) and every sign naming one
    // of ours; each with its picture
    std::vector<Entry> all;
    std::map<std::string, int> games, versions;
    if (!recipe_entries(recipe, all, games, versions, why)) return false;
    std::map<uint32_t, wwe13_arena::Picture> pics;
    if (!sign_pictures(audience, pics, why)) return false;
    apply_wwf_sign_logos(stage, wwf_logos, pics);

    const std::string era = (extra && !extra->era_override.empty())
        ? extra->era_override
        : ((r.stage_no >= r.stage_lo && r.stage_no <= r.stage_hi) ? "attitude" : "modern");
    const bool is_attitude = (era == "attitude");
    const bool is_wcw = (era == "wcw");

    std::set<int> pool;
    if (!is_wcw) {
        for (uint32_t p : r.pool) pool.insert(int(p * 10 + 1));
    }
    std::vector<Entry> keep;
    std::set<int> kept_ids;
    size_t pool_kept = 0;
    for (const Entry& e : all) {
        if (!is_wcw && pool.count(e.id)) {
            if (kept_ids.insert(e.id).second) { keep.push_back(e); pool_kept++; }
        } else if (!e.pool && e.names && !e.who.empty()) {
            if (kept_ids.insert(e.id).second) keep.push_back(e);
        } else if (e.pool && !is_wcw) {
            // Attitude Era arenas strictly use Attitude Era pool signs; modern arenas include both modern & Attitude Era pools.
            const bool allow = is_attitude ? (e.pool_name == "attitude")
                                           : (e.pool_name == "modern" || e.pool_name == "attitude");
            if (allow && kept_ids.insert(e.id).second) {
                keep.push_back(e);
                pool_kept++;
            }
        }
    }
    for (int p : pool) {
        if (kept_ids.insert(p).second) { Entry e; e.id = p; e.pool = true; keep.push_back(e); pool_kept++; }
    }

    // Optional extra sign source (e.g. WWE '12 pac/audience.pac + assets/wwe12/signs.json) with strict era filtering.
    size_t extra_added = 0;
    if (extra && extra->audience && !extra->audience->empty() && extra->recipe && extra->recipe->is_object()) {
        std::map<uint32_t, wwe13_arena::Picture> ep;
        std::string ewhy;
        if (sign_pictures(*extra->audience, ep, ewhy)) {
            const int id_off = extra->recipe->value("id_offset", 10000);
            const auto& ej = *extra->recipe;
            auto add_extra_pic = [&](int raw_id, int out_id) -> bool {
                const auto it = ep.find(uint32_t(raw_id));
                if (it == ep.end()) return false;
                pics[uint32_t(out_id)] = it->second;
                return true;
            };
            // 1) Era-filtered pool signs from extra source
            std::vector<uint32_t> wcw_primary_pool;
            if (ej.contains("pools") && ej["pools"].is_object()) {
                const std::string want_pool = is_wcw ? "wcw" : (is_attitude ? "attitude" : "modern");
                if (ej["pools"].contains(want_pool) && ej["pools"][want_pool].is_array()) {
                    for (const auto& sg : ej["pools"][want_pool]) {
                        if (!sg.is_object() || !sg.contains("id") || !sg["id"].is_number_integer()) continue;
                        const int raw_id = sg["id"].get<int>();
                        const int out_id = raw_id + id_off;
                        if (!add_extra_pic(raw_id, out_id)) continue;
                        if (is_wcw && wcw_primary_pool.size() < size_t(SLOTS) && (out_id % 10) == 1) {
                            wcw_primary_pool.push_back(uint32_t((out_id - 1) / 10));
                        }
                        if (kept_ids.insert(out_id).second) {
                            Entry e;
                            e.id = out_id;
                            e.pool = true;
                            e.pool_name = want_pool;
                            keep.push_back(std::move(e));
                            pool_kept++;
                            extra_added++;
                        }
                    }
                }
            }
            if (is_wcw && !wcw_primary_pool.empty()) {
                for (size_t i = 0; i < size_t(SLOTS); ++i) {
                    r.pool[i] = wcw_primary_pool[i % wcw_primary_pool.size()];
                }
            }
            // 2) Wrestler-specific superstar signs from extra source (always gated per-match by who + years)
            if (ej.contains("superstars") && ej["superstars"].is_array()) {
                for (const auto& sup : ej["superstars"]) {
                    if (!sup.is_object() || !sup.contains("signs") || !sup["signs"].is_array()) continue;
                    for (const auto& sg : sup["signs"]) {
                        if (!sg.is_object() || !sg.contains("id") || !sg["id"].is_number_integer()) continue;
                        if (!sg.contains("who") || !sg["who"].is_array() || sg["who"].empty()) continue;
                        const int raw_id = sg["id"].get<int>();
                        const int out_id = raw_id + id_off;
                        if (!add_extra_pic(raw_id, out_id)) continue;
                        if (!kept_ids.insert(out_id).second) continue;
                        Entry e;
                        e.id = out_id;
                        e.names = true;
                        e.pool = false;
                        for (const auto& w : sg["who"]) {
                            if (w.is_string()) {
                                const std::string k = key_of(w.get<std::string>());
                                if (!k.empty()) e.who.push_back(k);
                            }
                        }
                        if (sg.contains("years") && sg["years"].is_array() && sg["years"].size() == 2) {
                            e.from = sg["years"][0].get<int>();
                            e.to = sg["years"][1].get<int>();
                        }
                        if (!e.who.empty()) {
                            keep.push_back(std::move(e));
                            extra_added++;
                        }
                    }
                }
            }
        }
    }

    for (const Entry& e : keep) if (!pics.count(uint32_t(e.id))) { why = "audience.pac has no sign " + std::to_string(e.id); return false; }
    Bytes head; puts_(head, stage);
    Bytes rule;
    for (uint32_t v : { r.stage_lo, r.stage_hi, r.stage_no, r.pool_at }) put32(rule, v);
    for (uint32_t v : r.pool) put32(rule, v);
    for (uint32_t v : { r.k_default, r.n_a, r.k_a, r.n_b, r.k_b, r.max_men, r.slot_mul, r.slot_mod }) put32(rule, v);
    Bytes boneb; puts_(boneb, bone);
    Bytes colr; putf(colr, one); putf(colr, k256);
    Bytes bord;
    put32(bord, uint32_t(points.size()));
    for (const auto& p : points) for (float v : p) putf(bord, v);
    put32(bord, uint32_t(tris.size()));
    for (const auto& t : tris) {
        for (int v : t.v) put32(bord, uint32_t(v));
        for (double v : t.s) putf(bord, float(v));
        for (double v : t.t) putf(bord, float(v));
    }
    Bytes year;
    put32(year, uint32_t(games.size())); for (const auto& [n, y] : games) { puts_(year, n); put32(year, uint32_t(y)); }
    put32(year, uint32_t(versions.size())); for (const auto& [n, y] : versions) { puts_(year, n); put32(year, uint32_t(y)); }
    Bytes sign, pictures;
    put32(sign, uint32_t(keep.size()));
    put32(pictures, uint32_t(keep.size()));
    size_t named = 0;
    for (const Entry& e : keep) {
        put32(sign, uint32_t(e.id)); put32(sign, (e.names ? 1u : 0u) | (e.pool ? 2u : 0u)); put32(sign, uint32_t(e.from)); put32(sign, uint32_t(e.to));
        put32(sign, uint32_t(e.who.size())); for (const std::string& w : e.who) puts_(sign, w);
        named += e.names && !e.pool;
        const wwe13_arena::Picture& p = pics.at(uint32_t(e.id));
        put32(pictures, uint32_t(e.id)); put32(pictures, p.w); put32(pictures, p.h); putb(pictures, p.rgba.data(), p.rgba.size());
    }
    out = { 'W', '1', '3', 'G' };
    put32(out, FILE_VERSION);
    chunk(out, "HEAD", head);
    chunk(out, "RULE", rule);
    chunk(out, "BONE", boneb);
    chunk(out, "COLR", colr);
    chunk(out, "BORD", bord);
    chunk(out, "YEAR", year);
    chunk(out, "SIGN", sign);
    chunk(out, "PICS", pictures);
    if (summary) {
        std::ostringstream s;
        s << keep.size() << " sign pictures (" << named << " naming a wrestler, "
          << (is_wcw ? "WCW" : (is_attitude ? "Attitude Era" : "modern + Attitude Era"))
          << " pool of " << pool_kept;
        if (extra_added) s << ", +" << extra_added << " from WWE '12";
        s << "), held in the hand (" << bone << ")";
        *summary = s.str();
    }
    return true;
}

Signs::Signs() = default;
Signs::~Signs() = default;

// Forgets the loaded signs and everything chosen from them.
void Signs::clear() { data_.reset(); chosen_ = false; records_.clear(); loaded_.fill(0); shown_.fill(0); expanded_shown_.clear(); pool_count_ = SLOTS; }

// Loads a signs file ("W13G"), checking its version and that every chunk it
// needs is there and complete. why says what was wrong.
bool Signs::load(const std::filesystem::path& path, std::string& why) {
    data_.reset(); chosen_ = false; records_.clear(); loaded_.fill(0); shown_.fill(0); expanded_shown_.clear(); pool_count_ = SLOTS;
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
    if (!r.ok || std::memcmp(magic, "W13G", 4) || r.u32() != FILE_VERSION) { why = "not a signs file of this version"; return false; }
    std::map<std::string, Bytes> ch;
    while (r.ok && r.p + 8 <= all.size()) {
        char tag[4]; r.take(tag, 4);
        const uint32_t n = r.u32();
        Bytes b = r.bytes(n);
        if (r.ok) ch[std::string(tag, 4)] = std::move(b);
    }
    for (const char* t : { "HEAD", "RULE", "BONE", "COLR", "BORD", "YEAR", "SIGN", "PICS" })
        if (!ch.count(t)) { why = std::string("it has no ") + t; return false; }
    auto d = std::make_unique<Data>();
    { Rd x(ch["HEAD"]); d->stage = x.s(); }
    {
        Rd x(ch["RULE"]);
        Rules& u = d->rules;
        for (uint32_t* v : { &u.stage_lo, &u.stage_hi, &u.stage_no, &u.pool_at }) *v = x.u32();
        for (uint32_t& v : u.pool) v = x.u32();
        for (uint32_t* v : { &u.k_default, &u.n_a, &u.k_a, &u.n_b, &u.k_b, &u.max_men, &u.slot_mul, &u.slot_mod }) *v = x.u32();
        if (!x.ok || !u.slot_mod || u.max_men > 9) { why = "its rules are short"; return false; }
    }
    { Rd x(ch["BONE"]); d->bone = x.s(); }
    { Rd x(ch["COLR"]); d->one = x.f(); d->k256 = x.f(); if (!x.ok) { why = "its colour is short"; return false; } }
    {
        Rd x(ch["BORD"]);
        const uint32_t np = x.u32();
        if (np > 256) { why = "its board is too big"; return false; }
        d->board.points.resize(np);
        for (auto& p : d->board.points) for (float& v : p) v = x.f();
        const uint32_t nt = x.u32();
        if (nt > 256) { why = "its board is too big"; return false; }
        d->board.tris.resize(nt);
        for (auto& t : d->board.tris) {
            for (int& v : t.v) { v = int(x.u32()); if (v < 0 || uint32_t(v) >= np) x.ok = false; }
            for (float& v : t.s) v = x.f();
            for (float& v : t.t) v = x.f();
        }
        if (!x.ok) { why = "its board is short"; return false; }
    }
    {
        Rd x(ch["YEAR"]);
        for (auto* m : { &d->game_years, &d->version_years }) {
            const uint32_t n = x.u32();
            for (uint32_t i = 0; i < n && x.ok && i < 4096; i++) { const std::string k = x.s(); (*m)[k] = int(x.u32()); }
        }
        if (!x.ok) { why = "its years are short"; return false; }
    }
    {
        Rd x(ch["SIGN"]), q(ch["PICS"]);
        const uint32_t n = x.u32();
        if (n > 4096 || q.u32() != n) { why = "its signs and pictures differ"; return false; }
        for (uint32_t i = 0; i < n && x.ok && q.ok; i++) {
            Entry e;
            e.id = int(x.u32());
            const uint32_t fl = x.u32();
            e.names = fl & 1u; e.pool = fl & 2u; e.from = int(x.u32()); e.to = int(x.u32());
            const uint32_t nw = x.u32();
            for (uint32_t k = 0; k < nw && k < 64 && x.ok; k++) e.who.push_back(x.s());
            wwe13_arena::Picture p;
            if (int(q.u32()) != e.id) { why = "its pictures aren't its signs'"; return false; }
            p.w = q.u32(); p.h = q.u32();
            if (!q.ok || !p.w || !p.h || p.w > 256 || p.h > 256) { why = "a picture's size"; return false; }
            p.rgba = q.bytes(size_t(p.w) * p.h * 4);
            d->entry_of[e.id] = d->entries.size();
            d->entries.push_back(std::move(e));
            d->pics.push_back(std::move(p));
        }
        if (!x.ok || !q.ok) { why = "its signs are short"; return false; }
    }
    data_ = std::move(d);
    int pc = 0;
    for (const Entry& e : data_->entries) if (e.pool) pc++;
    pool_count_ = std::clamp(pc, SLOTS, MAX_SLOTS);
    return true;
}

namespace {
// (DESIGN, the recipe's rule) a version's year: by his string ID, else by his game; 0 none known
int year_of(const Data& d, const Man& m) {
    const auto v = d.version_years.find(m.sid);
    if (v != d.version_years.end()) return v->second;
    const auto g = d.game_years.find(m.game);
    return g != d.game_years.end() ? g->second : 0;
}
// Whether a sign's entry names a wrestler: the year of his era must fall
// within the entry's years, and one of the entry's names must match his,
// compared as keys.
bool names_man(const Data& d, const Entry& e, const Man& m) {
    const int y = year_of(d, m);
    if (!y || y < e.from || y > e.to) return false;
    const std::string k = key_of(m.person);
    for (const std::string& w : e.who) if (!k.empty() && key_of(w) == k) return true;
    return false;
}
// the C library's rand() (MSL: next = next x 1103515245 + 12345, (next >> 16) & 0x7FFF; 8060B4C0)
int c_rand(uint32_t& next) { next = next * 1103515245u + 12345u; return int((next >> 16) & 0x7FFFu); }
}  // namespace

// Chooses the signs for a match, as WWE '13 does with its own random draws:
// each wrestler's order of his signs, then his signs from the ones the recipe
// lets him hold, then the remaining slots from the shuffled pool. A sign
// taken for one wrestler isn't taken again for another.
void Signs::choose(const std::vector<Man>& men_in, uint32_t& crand, uint8_t& running, const uint8_t table[256]) {
    chosen_ = false; records_.clear(); loaded_.fill(0); shown_.fill(0); expanded_shown_.clear();
    if (!data_) return;
    const Data& d = *data_;
    const Rules& r = d.rules;
    std::vector<Man> men(men_in.begin(), men_in.begin() + std::ptrdiff_t(std::min<size_t>(men_in.size(), r.max_men)));
    // 80107560's first pass: each man's order of his four, 0..3 with five swaps of two draws (801078B8: rand() % 256, then % 4)
    std::vector<std::array<int, RECORD>> order(men.size());
    for (auto& o : order) {
        for (int i = 0; i < RECORD; i++) o[size_t(i)] = i;
        for (int s = 0; s < 5; s++) {
            const int a = (c_rand(crand) % 256) % 4;
            const int b = (c_rand(crand) % 256) % 4;
            std::swap(o[size_t(a)], o[size_t(b)]);
        }
    }
    const size_t n = men.size();
    const uint32_t k = n == r.n_a ? r.k_a : n == r.n_b ? r.k_b : r.k_default;
    // the second pass: each man's k signs in his order, from his record (WWE '13: the superstar record's four). (DESIGN) His
    // record: the signs the recipe lets him hold, up to four -- the WWE '13 superstar's set most of whose signs fit him first
    // (ties: the recipe's order), then the next; a sign already taken for another man isn't taken twice
    std::vector<int> ids;
    for (size_t i = 0; i < n; i++) {
        std::vector<std::pair<int, std::vector<int>>> sets;                  // (each set's fitting signs, in the recipe's order)
        for (const Entry& e : d.entries) {
            if (e.pool || !e.names || !names_man(d, e, men[i])) continue;
            if (sets.empty() || sets.back().first != e.id / 10) sets.push_back({ e.id / 10, {} });
            sets.back().second.push_back(e.id);
        }
        std::stable_sort(sets.begin(), sets.end(), [](const auto& a, const auto& b) { return a.second.size() > b.second.size(); });
        std::vector<int> rec;
        for (const auto& st : sets) for (int id : st.second) if (rec.size() < size_t(RECORD)) rec.push_back(id);
        records_.push_back({ men[i].slot, rec });
        for (uint32_t j = 0; j < k && j < uint32_t(RECORD); j++) {
            const int at = order[i][j];
            if (size_t(at) < rec.size() && std::find(ids.begin(), ids.end(), rec[size_t(at)]) == ids.end()) ids.push_back(rec[size_t(at)]);
        }
    }
    // 80107228: the pool shuffled (16 swaps, the running counter's draws), the rest of the slots from it
    std::array<uint32_t, SLOTS> pool = r.pool;
    for (int i = 0; i < SLOTS; i++) std::swap(pool[size_t(i)], pool[size_t(table[running++] & 0x0F)]);
    // (every pool sign, as WWE '13 has them: one naming someone shows in any match -- the owner's answer 2026-12-02, "Generic
    //  pool is fine"; before, such a sign was left out unless he was in the match)
    std::vector<int> rest;
    for (uint32_t p : pool) {
        const int id = int(p * 10 + 1);
        if (d.entry_of.count(id)) rest.push_back(id);
    }
    for (int i = 0; i < SLOTS; i++) {
        if (size_t(i) < ids.size()) loaded_[size_t(i)] = ids[size_t(i)];
        else if (!rest.empty()) loaded_[size_t(i)] = rest[(size_t(i) - ids.size()) % rest.size()];
    }
    shown_ = loaded_;                           // (80107380: each slot shows its own)
    // Build expanded match sign pool: slots 0..15 mirror loaded_ (and live focus() swaps),
    // followed by every additional era-appropriate pool sign from the disc shuffled per match.
    expanded_shown_.assign(loaded_.begin(), loaded_.end());
    std::set<int> used(expanded_shown_.begin(), expanded_shown_.end());
    std::vector<int> extras;
    for (const Entry& e : d.entries) {
        if (e.pool && !used.count(e.id)) {
            extras.push_back(e.id);
            used.insert(e.id);
        }
    }
    uint32_t erng = crand ^ (uint32_t(running) * 2654435761u) ^ 0x9E3779B9u;
    for (size_t i = extras.size(); i > 1; --i) {
        const size_t j = size_t(c_rand(erng)) % i;
        std::swap(extras[i - 1], extras[j]);
    }
    for (int id : extras) {
        if (int(expanded_shown_.size()) >= MAX_SLOTS) break;
        expanded_shown_.push_back(id);
    }
    chosen_ = true;
}

int Signs::expanded_count() const {
    if (chosen_ && !expanded_shown_.empty()) return int(expanded_shown_.size());
    return std::clamp(pool_count_, SLOTS, MAX_SLOTS);
}

int Signs::shown_expanded(int slot) const {
    if (slot < 0) return 0;
    if (slot < SLOTS) return shown_[size_t(slot)];
    if (!expanded_shown_.empty()) return expanded_shown_[size_t(slot) % expanded_shown_.size()];
    return shown_[size_t(slot % SLOTS)];
}

// Brings up the signs of the wrestler in a slot: his slot on the board is
// worked out by the rules, and of his chosen signs the last one that is
// loaded is the one shown there.
void Signs::focus(int slot) {
    if (!data_ || !chosen_) return;
    const Rules& r = data_->rules;
    for (const auto& [s, rec] : records_) {
        if (s != slot) continue;
        // The board slot this wrestler's sign goes to, by the game's own
        // rule.
        const int at = int((uint32_t(slot) * r.slot_mul) % r.slot_mod);
        if (at < 0 || at >= SLOTS) return;
        for (int id : rec)                      // (each of his four tried in order: the last loaded one stays)
            if (std::find(loaded_.begin(), loaded_.end(), id) != loaded_.end()) shown_[size_t(at)] = id;
        return;
    }
}

// The sign board's shape. Only valid once a file is loaded.
const Board& Signs::board() const { return data_->board; }
// The name of the hand bone a sign is held by.
const std::string& Signs::bone() const { return data_->bone; }
// 80102BD4: per channel (the word's byte 0 red, 1 green, 2 blue) byte x f, f = 1 - (1 - light) x (play x 1/256) -- fsubs, fmuls,
// fnmsubs (the product exact, one rounding to single) -- the product a single (fmuls), cut (fctiwz); then 80102B58 doubles, at
// most 255
std::array<uint8_t, 3> Signs::colour(uint32_t word, const float light[3], float play) const {
    std::array<uint8_t, 3> o{};
    const Data& d = *data_;
    const float k = play * d.k256;
    for (int c = 0; c < 3; c++) {
        const float a = d.one - light[c];
        const float f = float(double(d.one) - double(a) * double(k));
        const float v = float((word >> (8 * c)) & 0xFFu) * f;
        o[size_t(c)] = uint8_t(std::min(255, int(v) * 2));
    }
    return o;
}
// How many sign pictures the file has.
int Signs::pictures() const { return data_ ? int(data_->pics.size()) : 0; }
// The picture index of a sign number, or -1 if there is none.
int Signs::picture_of(int sign) const {
    if (!data_) return -1;
    const auto e = data_->entry_of.find(sign);
    return e == data_->entry_of.end() ? -1 : int(e->second);
}
// The ID of picture i.
int Signs::picture_id(int i) const { return data_->entries[size_t(i)].id; }
// The width of picture i.
uint32_t Signs::picture_w(int i) const { return data_->pics[size_t(i)].w; }
// The height of picture i.
uint32_t Signs::picture_h(int i) const { return data_->pics[size_t(i)].h; }
// The RGBA pixels of picture i.
const std::vector<uint8_t>& Signs::picture(int i) const { return data_->pics[size_t(i)].rgba; }
// Where a point of the sign board ends up: carried by the hand bone's matrix,
// turned about the vertical axis by the member's facing (packed in his word),
// then moved to his place.
std::array<float, 3> held_point(const std::array<float, 3>& p, const std::array<float, 16>& b, float x, float y, float z, uint32_t word) {
    const float q0 = p[0] * b[0] + p[1] * b[4] + p[2] * b[8] + b[12];
    const float q1 = p[0] * b[1] + p[1] * b[5] + p[2] * b[9] + b[13];
    const float q2 = p[0] * b[2] + p[1] * b[6] + p[2] * b[10] + b[14];
    const float a = float(((word >> 24) & 0x7Fu) << 9) * (6.2831853f / 65536.0f);     // (806CD47C's turn about y, as the fan's)
    const float c = float(std::cos(double(a))), s = float(std::sin(double(a)));   // (each the double's, rounded once: the twin's)
    return { q0 * c + q2 * s + x, q1 + y, -q0 * s + q2 * c + z };
}
// The shown state of every slot as text, for tests and traces.
std::string Signs::state() const {
    std::ostringstream s;
    for (int i = 0; i < SLOTS; i++) s << (i ? " " : "") << shown_[size_t(i)];
    return s.str();
}

}  // namespace wwe13_signs
