// ri_movelib.cpp (phase3, 2026-11-19): the move libraries (ri_movelib.h). movelib_revenge: movelib_rev.py line for line.
#include "ri_movelib.h"
#include "json/json.hpp"
#include <map>
#include <set>

namespace ri {

// (gen/revanims.py's constants)
static const uint32_t REV_RECS = 0x020F, REV_REC0 = 0xE39;
static const uint32_t NM_RECS = 0x2BF, NM_REC0 = 0x2DD9, NM_RECN = 0x169B;
static const int FRAME_AT[] = { 15, 16, 18, 20, 22, 24, 26, 28, 30, 32 };
static const int SOUND_AT[] = { 20, 22, 24, 26, 28, 30 };
// (ours: Nash's jackknife's thud, play test 2026-10-30) record file -> {frame byte: sound}
static const std::map<uint32_t, std::map<uint8_t, uint8_t>> REC_SOUND = { { 0x1545, { { 0x8D, 0x1D } } } };

// The data without its first byte.
static Bytes tail1(const Bytes& d) { return Bytes(d.begin() + 1, d.end()); }

// An animation's first byte differs between the games for the same motion (an index of another table): Revenge's value ->
// No Mercy's, the most usual one over the animations both games have (No Mercy 0x3322.. vs Revenge 0x110B..).
std::map<uint8_t, uint8_t> byte0_table(const RomFiles& NM, const RomFiles& RV) {
    std::map<Bytes, OrderedCounter<uint8_t>> nm;
    for (uint32_t f = 0x3322; f < 0x4400; f++) {
        const Bytes& d = NM(f);
        if (d.size() > 8) nm[tail1(d)].add(d[0]);
    }
    std::map<uint8_t, OrderedCounter<uint8_t>> m;
    for (uint32_t f = 0x110B; f < 0x1D00; f++) {
        const Bytes& d = RV(f);
        if (d.size() <= 8) continue;
        auto it = nm.find(tail1(d));
        if (it == nm.end()) continue;
        for (auto& [b, c] : it->second.items) m[d[0]].add(b, c);
    }
    std::map<uint8_t, uint8_t> out;
    for (auto& [a, c] : m) out[a] = c.most();
    return out;
}

// A Revenge move record (36 bytes, file 0x20F) as No Mercy's (file 0x2BF): byte by byte through the most usual mapping
// over the moves both games have, frame bytes kept, sounds mapped where both name the same frame.
Bytes RecConv::rec(uint32_t f) const {
    const uint8_t* rr = &RT[36 * (f - REV_REC0)];
    Bytes out(36);
    for (int k = 0; k < 36; k++) { auto it = conv[k].find(rr[k]); out[k] = it == conv[k].end() ? rr[k] : it->second; }
    for (int k : FRAME_AT) out[k] = rr[k];
    for (int a : SOUND_AT) { auto it = snd.find(rr[a + 1]); out[a + 1] = it == snd.end() ? rr[a + 1] : it->second; }
    auto rs = REC_SOUND.find(f);
    if (rs != REC_SOUND.end())
        for (auto& [fr, s] : rs->second)
            for (int a : SOUND_AT) if (rr[a] == fr) out[a + 1] = s;
    return out;
}
// Builds the converter of animation records from Revenge to No Mercy: over
// the animations both games share, learns how Revenge's record values
// correspond to No Mercy's.
RecConv rec_conv(const RomFiles& NM, const RomFiles& RV) {
    RecConv R; R.RT = RV(REV_RECS);
    const Bytes& NT = NM(NM_RECS);
    std::map<Bytes, std::vector<uint32_t>> rv;
    for (uint32_t f = REV_REC0; f < REV_REC0 + R.RT.size() / 36; f++) {
        const Bytes& d = RV(f);
        if (d.size() > 8) rv[tail1(d)].push_back(f);
    }
    std::vector<std::map<uint8_t, OrderedCounter<uint8_t>>> m(36);
    std::map<uint8_t, OrderedCounter<uint8_t>> sm;
    for (uint32_t f = NM_REC0; f < NM_REC0 + NM_RECN; f++) {
        const Bytes& d = NM(f);
        if (d.size() <= 8) continue;
        auto it = rv.find(tail1(d));
        if (it == rv.end()) continue;
        const uint8_t* nr = &NT[36 * (f - NM_REC0)];
        for (uint32_t r : it->second) {
            const uint8_t* rr = &R.RT[36 * (r - REV_REC0)];
            for (int k = 0; k < 36; k++) m[k][rr[k]].add(nr[k]);
            for (int a : SOUND_AT) if (nr[a] && nr[a] == rr[a]) sm[rr[a + 1]].add(nr[a + 1]);
        }
    }
    R.conv.resize(36);
    for (int k = 0; k < 36; k++) for (auto& [v, c] : m[k]) R.conv[k][v] = c.most();
    for (auto& [v, c] : sm) R.snd[v] = c.most();
    return R;
}

int rev_sync_delayed_fd(const RomFiles& RV, uint32_t fa, uint32_t fd, Bytes& dd, Bytes& recD) {
    const Bytes& RT = RV(REV_RECS);
    if (fa < REV_REC0 || fd < REV_REC0 || fa == fd) return 0;
    const size_t oa = 36 * (size_t)(fa - REV_REC0), od = 36 * (size_t)(fd - REV_REC0);
    if (oa + 36 > RT.size() || od + 36 > RT.size()) return 0;
    const uint8_t* rA = &RT[oa];
    const uint8_t* rD = &RT[od];
    if (rA[0] != 0xC0) return 0;
    const int W = (int)rA[3];
    if (W <= 0 || W >= 40) return 0;
    const Bytes& da_raw = RV(fa);
    const Bytes& dd_raw = RV(fd);
    if (da_raw.size() < 4 + 0x62 || dd_raw.size() < 4 + 0x62 || dd.size() < 4 + 0x62 || recD.size() != 36) return 0;
    const int wa = (int)be16(da_raw, 2);
    const int wd = (int)be16(dd, 2);
    if (W >= wa) return 0;
    int min_sfx = 999;
    for (int a : SOUND_AT) {
        if (rD[a] != 0 || rD[a + 1] != 0) min_sfx = std::min(min_sfx, (int)rD[a]);
    }
    const int dk = dd_raw[0] >> 2;
    const bool delayed = (min_sfx <= 2) ||
                         (std::abs(wa - wd) >= 5 && min_sfx < 30) ||
                         (dk == 0 && wd < wa && std::abs((wd + W) - wa) <= 5);
    if (!delayed) return 0;
    const int P = (W + 1) / 2;
    const int shift = 2 * P;
    const int new_wd = std::min(0xFFFF, wd + shift);
    Bytes pad;
    pad.reserve(dd.size() + (size_t)P * 0x62);
    pad.insert(pad.end(), dd.begin(), dd.begin() + 4);
    put_be16(&pad[2], (uint16_t)new_wd);
    for (int k = 0; k < P; k++) pad.insert(pad.end(), dd.begin() + 4, dd.begin() + 4 + 0x62);
    pad.insert(pad.end(), dd.begin() + 4, dd.end());
    dd.swap(pad);
    for (int k : FRAME_AT) {
        if (recD[k] != 0 && recD[k] != 0xFF) recD[k] = (uint8_t)std::min(254, (int)recD[k] + shift);
    }
    return P;
}

// (2026-11-20, revmoves2) The cross-reference and the measured rules (movelib_rev.py xref / anim_conv, line for line).
// An animation's header word: the end pose's kind << 10 | a turn (byte 0 = kind << 2 | the turn's top two bits); its record
// (36 bytes): byte 0 = the pose kind the camera reads << 4 | the end level (1 / 3 / 7 the mat, 2 the floor), then windows,
// frames, sounds. KIND_SEEN: Revenge's kind 15 is in no file both games have (0x1BCC, No Mercy's dive 12430's third role, is
// its 0x40CD but for byte 0: kind 30).
static const std::map<int, int> KIND_SEEN = { { 15, 30 } };

// {Revenge animation file: its No Mercy twin} -- the file with the same bytes but the first; of several, the one whose record
// agrees with Revenge's own in the most bytes, the lowest number among equals. From the ROMs at every first start.
// (ringfall, 2026-11-28) Of several, first those whose record ends where Revenge's own does (byte 0's low half, the end level:
// the games number it alike -- 3,041 of the 3,108 twins agree), then the most bytes, the lowest number. No Mercy plays one
// motion in several files, each with a record of its own for its use, and the end level is the use's: Revenge's 0x1272 (the
// man's side of a Suplex's variant, revenge:126e_1272, 25 Revenge imports' entry 17) has four, 0x3317 / 0x331B / 0x33C6 /
// 0x422B, and the most bytes alone took 0x3317 (a tie with 0x331B, the lower number) -- whose record ends at 7, the climb into
// the ring's (set_place_from_end_level: place bit 0x20, the ring's bit cleared). A player's report on 0.86.0: the man that move
// was done to lay in the ring with neither the ring's bit nor the floor's, and ended up under the ring. Revenge's own record
// ends by place (0), as No Mercy's own move there (16584: 0x33B7 / 0x33B8) does; 0x33C6 is that. Of the library's animations
// it changes that one and seven no Superstar's moveset plays (revenge:193d_193e, 1966_1968's man, 1ca5_1ca6 and two copies:
// 0 -> 1, Revenge's own); the rules learned from the twins come out the same. movelib_rev.py the same.
static bool is_zero_rec(const uint8_t* r, size_t n) {
    for (size_t i = 0; i < n; i++) if (r[i] != 0) return false;
    return true;
}

// Matches Revenge's animation files to No Mercy's where the two are the same
// animation, and returns the map from Revenge file to No Mercy file. Where
// several No Mercy records fit, the one agreeing on the end level, then the
// loop flag, then the most bytes is taken.
static std::map<uint32_t, uint32_t> xref(const RomFiles& NM, const RomFiles& RV) {
    std::map<Bytes, std::vector<uint32_t>> T;
    for (uint32_t g = NM_REC0; g < NM_REC0 + NM_RECN; g++) {
        const Bytes& d = NM(g);
        if (d.size() > 8) T[tail1(d)].push_back(g);
    }
    const Bytes& RT = RV(REV_RECS); const Bytes& NT = NM(NM_RECS);
    std::map<uint32_t, uint32_t> X;
    for (uint32_t f = REV_REC0; f < REV_REC0 + RT.size() / 36; f++) {
        const Bytes& d = RV(f);
        if (d.size() <= 8) continue;
        auto it = T.find(tail1(d));
        if (it == T.end()) continue;
        const uint8_t* rr = &RT[36 * (f - REV_REC0)];
        const bool src_nz = !is_zero_rec(rr, 36);
        int best = -1; uint32_t bg = 0;
        for (uint32_t g : it->second) {
            const uint8_t* nr = &NT[36 * (g - NM_REC0)];
            // Skip orphaned all-zero No Mercy 0x2BF records when source has metadata (e.g. pin/hold loops).
            if (src_nz && is_zero_rec(nr, 36)) continue;
            // Prioritize end level (byte 0 low nibble), then loop flag (byte 1 bit 7), then full byte agreement.
            int s = ((nr[0] & 15) == (rr[0] & 15) ? 1000 : 0) + ((nr[1] & 0x80) == (rr[1] & 0x80) ? 500 : 0);
            for (int k = 0; k < 36; k++) s += nr[k] == rr[k];
            if (s > best) { best = s; bg = g; }
        }
        if (best >= 0) X[f] = bg;
    }
    return X;
}

// Revenge animation file f as No Mercy plays it: its twin's own bytes and record where it has one, else converted by the
// rules measured on the twins (one pair a Revenge file, in file order): the end pose of the class Revenge's kind's No Mercy
// kind is of, the kind of the No Mercy animation of that class whose last key pose is nearest the file's own, the turn bits
// kept; the record's end level kept, the rest of its byte 0 and bytes 1 .. 35 by the No Mercy value of Revenge's (where the
// twins have it), the frames kept, the sounds by their own mapping, REC_SOUND.
// What the game makes of end pose k: L lying (20-47), R rising (4), C the corner (7, 8, 10), S standing (0-19 but those),
// X a link pose (48 and up). (2026-11-29, revreview) The game reads an end pose in two places: state_after_animation (the
// classes above: 48 and up stand him up) and roll_move_aftermath (20 and up is lying: a daze, state 46, gets him up with the
// getting-up table 0x8014DA98's file for the pose -- files for 20-49 only; 50 and up have 0, and the file lookup loops for
// good on file 0). No Mercy's own link poses end only moves that go on or have no daze (all 166 of its moves that end in
// one: record byte 0x0A 0). A Revenge file converted to one -- code 23's pair (revenge:1342_1343: Revenge's standing kind 0,
// its last key that of No Mercy's 1070 tie-up, kind 52), on a move that ends with a daze (1310) -- froze the game when the
// daze came up. So the link poses are a class of their own: a converted file of Revenge's standing kinds gets a standing
// kind. movelib_rev.py pose_class the same.
// G = go-behind pose (kind 6): continue_move aborts into rear grapple tie-up (0x51/0x52) whenever end_pose == 6 && stage_link == 0,
// so keep kind 6 isolated from standing class 'S' so ordinary standing moves never convert to end_pose 6.
static char pose_class(int k) { return k >= 48 ? 'X' : k >= 20 ? 'L' : k == 6 ? 'G' : k == 4 ? 'R' : (k == 7 || k == 8 || k == 10) ? 'C' : 'S'; }
static const size_t KEY = 0x62;   // (an animation: its 4-byte header, then its key poses, 0x62 bytes each)
// The last key frame of an animation file, or null if it has none.
static const uint8_t* last_key(const Bytes& d) {
    size_t n = d.size() >= 4 ? (d.size() - 4) / KEY : 0;
    return n ? &d[4 + KEY * (n - 1)] : nullptr;
}
struct AnimConv {
    const RomFiles *NM, *RV;
    std::map<uint32_t, uint32_t> X;
    std::map<int, int> KIND, HI;
    std::vector<std::map<int, int>> conv;
    std::map<int, int> snd;
    struct Cand { uint32_t g; int kind; char cls; const uint8_t* key; };
    std::vector<Cand> cands;              // (No Mercy's animations: the last key pose's nearest -- movelib_rev.py nearest_kind)
    AnimConv(const RomFiles& nm, const RomFiles& rv) : NM(&nm), RV(&rv), X(xref(nm, rv)), conv(36) {
        for (uint32_t g = NM_REC0; g < NM_REC0 + NM_RECN; g++) {
            const Bytes& d = nm(g);
            if (const uint8_t* kk = last_key(d)) cands.push_back({ g, d[0] >> 2, pose_class(d[0] >> 2), kk });
        }
        const Bytes& RT = rv(REV_RECS); const Bytes& NT = nm(NM_RECS);
        std::map<int, OrderedCounter<int>> kind, hi, sm;
        std::vector<std::map<int, OrderedCounter<int>>> m(36);
        for (auto& [f, g] : X) {
            const uint8_t* rr = &RT[36 * (f - REV_REC0)]; const uint8_t* nr = &NT[36 * (g - NM_REC0)];
            kind[rv(f)[0] >> 2].add(nm(g)[0] >> 2);
            hi[rr[0] >> 4].add(nr[0] >> 4);
            for (int k = 1; k < 36; k++) m[k][rr[k]].add(nr[k]);
            for (int a : SOUND_AT) if (nr[a] && nr[a] == rr[a]) sm[rr[a + 1]].add(nr[a + 1]);
        }
        for (auto& [k, c] : kind) KIND[k] = c.most();
        for (auto& [v, c] : hi) HI[v] = c.most();
        for (int k = 1; k < 36; k++) for (auto& [v, c] : m[k]) conv[k][v] = c.most();
        for (auto& [v, c] : sm) snd[v] = c.most();
    }
    std::pair<Bytes, Bytes> operator()(uint32_t f) const {
        const Bytes& NT = (*NM)(NM_RECS);
        auto x = X.find(f);
        if (x != X.end()) {
            const uint8_t* nr = &NT[36 * (x->second - NM_REC0)];
            return { (*NM)(x->second), Bytes(nr, nr + 36) };
        }
        Bytes d = (*RV)(f);
        int k = d[0] >> 2;
        auto ki = KIND.find(k);
        auto ks = KIND_SEEN.find(k);
        if (ki == KIND.end() && ks == KIND_SEEN.end()) fail("movelib: Revenge file 0x%X: end-pose kind %d is in no file both games have", f, k);
        int km = ki != KIND.end() ? ki->second : ks->second, nk = -1;
        if (const uint8_t* kk = last_key(d)) {
            long best = -1;
            for (auto& c : cands) {
                if (c.cls != pose_class(km)) continue;
                long s = 0; for (size_t i = 0; i < KEY; i++) s += std::abs((int)c.key[i] - (int)kk[i]);
                if (best < 0 || s < best) { best = s; nk = c.kind; }
            }
        }
        d[0] = (uint8_t)((nk < 0 ? km : nk) << 2 | (d[0] & 3));
        const Bytes& RT = (*RV)(REV_RECS);
        const uint8_t* rr = &RT[36 * (f - REV_REC0)];
        Bytes out(36);
        auto h = HI.find(rr[0] >> 4);
        out[0] = (uint8_t)((h == HI.end() ? rr[0] >> 4 : h->second) << 4 | (rr[0] & 15));
        for (int k2 = 1; k2 < 36; k2++) { auto c = conv[k2].find(rr[k2]); out[k2] = (uint8_t)(c == conv[k2].end() ? rr[k2] : c->second); }
        for (int k2 : FRAME_AT) out[k2] = rr[k2];
        for (int a : SOUND_AT) { auto s = snd.find(rr[a + 1]); out[a + 1] = (uint8_t)(s == snd.end() ? rr[a + 1] : s->second); }
        auto rs = REC_SOUND.find(f);
        if (rs != REC_SOUND.end())
            for (auto& [fr, s] : rs->second)
                for (int a : SOUND_AT) if (rr[a] == fr) out[a + 1] = s;
        return { d, out };
    }
};

// Parses a hexadecimal number.
static uint32_t hexnum(const std::string& s) { return (uint32_t)std::stoul(s, nullptr, 16); }
// Appends a little-endian 32-bit value.
static void le32(Bytes& b, uint32_t v) { for (int i = 0; i < 4; i++) b.push_back((uint8_t)(v >> (8 * i))); }
// Appends a little-endian 16-bit value.
static void le16(Bytes& b, uint32_t v) { b.push_back((uint8_t)v); b.push_back((uint8_t)(v >> 8)); }

// Makes the move library of Revenge's moves (movelib_revenge.bin) from the
// two ROMs and the library index: each move's animations converted to No
// Mercy's form, identical ones stored once, with the tables that number them.
// Without the Revenge ROM the result is empty and the game plays without the
// library. The notes inside explain how the header byte and the layout are
// settled.
Bytes movelib_revenge(Roms& R, const fs::path& index_path) {
    const RomFiles* NMp = R.files("nomercy");
    const RomFiles* RVp = R.files("revenge");
    if (!NMp || !RVp) return {};                     // (no Revenge ROM: no library -- the game plays without it)
    const RomFiles &NM = *NMp, &RV = *RVp;
    auto B0 = byte0_table(NM, RV);
    RecConv REC = rec_conv(NM, RV);
    struct Anim { Bytes b, rec; bool operator<(const Anim& o) const { return b != o.b ? b < o.b : rec < o.rec; } };
    // (2026-11-20, revmoves) The first byte is the header's top byte: the end pose's kind (bits 2-7) and the speed's top two
    // bits (0-1). Over the animations both games have the speed bits are always kept and each kind maps to one of No
    // Mercy's: a value no shared animation has (a move's later roles: Ultimo Dragon's dive's 0x1BC7 0x3D, AKI Man's 0x1BE5
    // 0x3C / 0x1BE6 0x41) gets its kind's No Mercy kind (the most usual over the table) and keeps its speed bits; Revenge's kind
    // 15 is in no shared animation -- No Mercy's is 30 (KIND_SEEN: Revenge's 0x1BCA..0x1BCE is No Mercy's dive 12430 role
    // for role, four of the five byte for byte; its third, 0x1BCC kind 15, is No Mercy's 0x40CD kind 30). movelib_rev.py the same.
    // (2026-11-20, revmoves2) The layout -- which files share one copy, the pairs' and blocks' numbers, so the moves table and
    // the stamp (the mod's move_lib.h has it) -- stays the one these converted files made (each copy's key); what is written
    // for a copy is the cross-reference's (AnimConv), the first file's. movelib_rev.py the same.
    std::map<int, OrderedCounter<int>> kinds;
    for (auto& [a, b] : B0) kinds[a >> 2].add(b >> 2);
    AnimConv CONV(NM, RV);
    std::map<Anim, std::pair<Bytes, Bytes>> content;
    auto anim = [&](uint32_t f) {
        Bytes d = RV(f);
        auto it = B0.find(d[0]);
        if (it != B0.end()) d[0] = it->second;
        else {
            auto k = kinds.find(d[0] >> 2);
            auto s = KIND_SEEN.find(d[0] >> 2);
            if (k != kinds.end()) d[0] = (uint8_t)(k->second.most() << 2 | (d[0] & 3));
            else if (s != KIND_SEEN.end()) d[0] = (uint8_t)(s->second << 2 | (d[0] & 3));
            else fail("movelib: Revenge file 0x%X's first byte has no No Mercy value", f);
        }
        Anim key{ d, REC.rec(f) };
        if (!content.count(key)) content.emplace(key, CONV(f));
        return key;
    };
    Bytes t = read_file(index_path);
    auto lib = nlohmann::ordered_json::parse(std::string(t.begin(), t.end()));
    std::map<Anim, uint32_t> anim_ix;
    std::vector<Anim> anims;
    auto anim_of = [&](const Anim& a) {
        auto it = anim_ix.find(a);
        if (it != anim_ix.end()) return it->second;
        anim_ix[a] = (uint32_t)anims.size(); anims.push_back(a);
        return (uint32_t)anims.size() - 1;
    };
    struct Row { const nlohmann::ordered_json* x; uint32_t pair, block; };
    std::vector<Row> rows;
    std::set<Anim> synced_fd;
    for (auto& x : lib) {
        if (!x.contains("fa")) { rows.push_back({ &x, 0xFFFFFFFF, 0xFFFFFFFF }); continue; }
        const uint32_t fa_id = hexnum(x["fa"].get<std::string>());
        const uint32_t fd_id = hexnum(x["fd"].get<std::string>());
        Anim pa = anim(fa_id), pd = anim(fd_id);
        if (!synced_fd.count(pd)) {
            auto& dpair = content.at(pd);
            rev_sync_delayed_fd(RV, fa_id, fd_id, dpair.first, dpair.second);
            synced_fd.insert(pd);
        }
        std::vector<Anim> bk;
        if (x.contains("cont") && !x["cont"].empty()) for (auto& f : x["cont"]) bk.push_back(anim(hexnum(f.get<std::string>())));
        uint32_t pair_ix = anim_of(pa); anim_of(pd);
        if (anim_ix[pd] != pair_ix + 1) { pair_ix = (uint32_t)anims.size(); anims.push_back(pa); anims.push_back(pd); }
        uint32_t block_ix = 0xFFFFFFFF;
        if (!bk.empty()) {
            block_ix = (uint32_t)anims.size();
            std::vector<int64_t> ix;
            bool all = true;
            for (auto& a : bk) { auto it = anim_ix.find(a); if (it == anim_ix.end()) { all = false; ix.push_back(-1); } else ix.push_back(it->second); }
            bool run = all;
            for (size_t i = 0; run && i < ix.size(); i++) if (ix[i] != ix[0] + (int64_t)i) run = false;
            if (run && ix.size() == bk.size()) block_ix = (uint32_t)ix[0];
            else for (auto& a : bk) anims.push_back(a);
        }
        rows.push_back({ &x, pair_ix, block_ix });
    }
    // (2026-11-20, revmoves) A move's roles after its pair (the index's "fx": a double team's man, a turnbuckle dive's
    // landings and miss -- No Mercy asks the move for them, file + 2 ..): fresh copies after every other animation, in a
    // row, named in the extension after the data (movelib_rev.py the same). The moves, IDs and stamp don't change.
    struct More { uint32_t row, first, n; };
    std::vector<More> more;
    for (size_t i = 0; i < rows.size(); i++) {
        const auto& x = *rows[i].x;
        if (!x.contains("fx") || x["fx"].empty() || rows[i].pair == 0xFFFFFFFF) continue;
        More m{ (uint32_t)i, (uint32_t)anims.size(), (uint32_t)x["fx"].size() };
        for (auto& f : x["fx"]) anims.push_back(anim(hexnum(f.get<std::string>())));
        more.push_back(m);
    }
    Bytes strings, data, mv, an;
    for (auto& r : rows) {
        uint32_t off = (uint32_t)strings.size();
        std::string id = (*r.x)["id"].get<std::string>();
        strings.insert(strings.end(), id.begin(), id.end()); strings.push_back(0);
        le32(mv, off); le16(mv, (*r.x)["base"].get<uint32_t>()); le16(mv, r.x->contains("ground") ? (*r.x)["ground"].get<uint32_t>() : 0);
        le32(mv, r.pair); le32(mv, r.block);
    }
    for (auto& key : anims) {
        const auto& [b, rec] = content.at(key);
        if (rec.size() != 36) fail("movelib: a record isn't 36 bytes");
        le32(an, (uint32_t)data.size()); le32(an, (uint32_t)b.size());
        an.insert(an.end(), rec.begin(), rec.end());
        data.insert(data.end(), b.begin(), b.end());
        data.resize(data.size() + ((8 - b.size() % 8) % 8), 0);
    }
    Bytes ms = mv; ms.insert(ms.end(), strings.begin(), strings.end());
    uint32_t stamp = (uint32_t)std::stoul(md5_hex(ms).substr(0, 8), nullptr, 16);
    Bytes out = { 'N', 'M', 'M', 'O', 'V', 'L', 'I', 'B' };
    for (uint32_t v : { 1u, (uint32_t)rows.size(), (uint32_t)anims.size(), stamp, (uint32_t)strings.size(), (uint32_t)data.size() }) le32(out, v);
    for (auto* p : { &mv, &an, &strings, &data }) out.insert(out.end(), p->begin(), p->end());
    if (!more.empty()) {                             // (2026-11-20, revmoves: the extension)
        for (char c : std::string("NMLIBX01")) out.push_back((uint8_t)c);
        le32(out, (uint32_t)more.size());
        for (auto& m : more) { le32(out, m.row); le32(out, m.first); le32(out, m.n); }
    }
    std::vector<std::pair<uint32_t, uint32_t>> shrt;
    for (size_t i = 0; i < rows.size(); i++) {
        const auto& x = *rows[i].x;
        if (x.contains("cont") && !x["cont"].empty() && x["cont"].size() != 8)
            shrt.push_back({ (uint32_t)i, (uint32_t)x["cont"].size() });
    }
    if (!shrt.empty()) {
        for (char c : std::string("NMLIBX02")) out.push_back((uint8_t)c);
        le32(out, (uint32_t)shrt.size());
        for (auto& [r, n] : shrt) { le32(out, r); le32(out, n); }
    }
    return out;
}

// ---- (worldtour, 2026-12-01) World Tour's animations as No Mercy plays them: movelib_wt.py Conv, line for line -------------
static uint32_t numv(const nlohmann::ordered_json& v) { return v.is_string() ? (uint32_t)std::stoul(v.get<std::string>(), nullptr, 16) : v.get<uint32_t>(); }
// aligned bytes equal: 0-12, and World Tour's 16-31 against No Mercy's 20-35
static int wt_agree(const uint8_t* wr, const uint8_t* nr) {
    int s = 0;
    for (int k = 0; k < 13; k++) s += wr[k] == nr[k];
    for (int k = 16; k < 32; k++) s += wr[k] == nr[k + 4];
    return s;
}
// (World Tour sound, No Mercy sound) at each frame where each record has exactly one sound
static std::vector<std::pair<int, int>> wt_sound_pairs(const uint8_t* wr, const uint8_t* nr) {
    std::vector<std::pair<int, int>> ws, ns, out;
    for (int a = 16; a < 32; a += 2) if (wr[a + 1] && wr[a + 1] < 0xBE) ws.push_back({ wr[a], wr[a + 1] });
    for (int a = 20; a < 36; a += 2) if (nr[a + 1] && nr[a + 1] < 0xAA) ns.push_back({ nr[a], nr[a + 1] });
    std::set<int> frames; for (auto& w : ws) frames.insert(w.first);
    for (int fr : frames) {
        std::vector<int> a, b;
        for (auto& w : ws) if (w.first == fr) a.push_back(w.second);
        for (auto& n : ns) if (n.first == fr) b.push_back(n.second);
        if (a.size() == 1 && b.size() == 1) out.push_back({ a[0], b[0] });
    }
    return out;
}

WtAnimConv::WtAnimConv(const RomFiles& NM, const RomFiles& WT, const fs::path& moves_json, const std::string& game) : NM_(&NM), WT_(&WT) {
    Bytes jt = read_file(moves_json);
    auto D = nlohmann::ordered_json::parse(std::string(jt.begin(), jt.end()));
    const std::string gkey = D.contains(game) ? game : (D.contains("worldtour") ? "worldtour" : "vpw64");
    auto& w = D[gkey]; auto& n = D["nomercy"]; auto& r = D["rules"];
    W0_ = numv(w["anim_first"]); WRB_ = w["anim_record_bytes"].get<uint32_t>();
    WR_ = &WT(numv(w["anim_records_file"]));
    N0_ = numv(n["anim_first"]); NN_ = numv(n["anim_count"]);
    NR_ = &NM(numv(n["anim_records_file"]));
    for (auto& k : r["record_bytes"]["map"]) map_bytes_.push_back(k.get<int>());
    for (auto& [k, v] : r["nm_only_bytes"]["values"].items()) neutral_[std::stoi(k)] = v.get<int>();
    if (!r["hand_pose"]["event"].is_null()) hand_ = std::make_pair(r["hand_pose"]["event"][0].get<int>(), r["hand_pose"]["event"][1].get<int>());
    std::map<Bytes, std::vector<uint32_t>> T;
    for (uint32_t g = N0_; g < N0_ + NN_; g++) {
        const Bytes* d = NM.get(g);
        if (d && d->size() > 8) T[tail1(*d)].push_back(g);
    }
    const uint32_t W1 = W0_ + (uint32_t)(WR_->size() / WRB_);
    for (uint32_t f = W0_; f < W1; f++) {
        const Bytes* d = WT.get(f);
        if (!d || d->size() <= 8) continue;
        auto it = T.find(tail1(*d));
        if (it == T.end()) continue;
        const uint8_t* wr = wrec(f);
        const bool src_nz = !is_zero_rec(wr, WRB_);
        int best = -1; uint32_t bg = 0;
        for (uint32_t g : it->second) {
            const uint8_t* nr = nrec(g);
            if (src_nz && is_zero_rec(nr, 36)) continue;
            int s = ((nr[0] & 15) == (wr[0] & 15) ? 1000 : 0) + ((nr[1] & 0x80) == (wr[1] & 0x80) ? 500 : 0) + wt_agree(wr, nr);
            if (s > best) { best = s; bg = g; }
        }
        if (best >= 0) X_[f] = bg;
    }
    std::map<int, OrderedCounter<int>> kind, hi, snd;
    std::map<int, std::map<int, OrderedCounter<int>>> m;
    for (auto& [f, g] : X_) {
        const uint8_t *wr = wrec(f), *nr = nrec(g);
        kind[WT(f)[0] >> 2].add(NM(g)[0] >> 2);
        hi[wr[0] >> 4].add(nr[0] >> 4);
        for (int k : map_bytes_) m[k][wr[k]].add(nr[k]);
        for (auto& [a, b] : wt_sound_pairs(wr, nr)) snd[a].add(b);
    }
    for (auto& [k, c] : kind) KIND_[k] = c.most();
    for (auto& [k, c] : hi) HI_[k] = c.most();
    for (int k : map_bytes_) for (auto& [v, c] : m[k]) BMAP_[k][v] = c.most();
    for (int k : map_bytes_) BMAP_[k];                    // (a byte with no twin values: an empty map, every value kept)
    for (auto& [k, c] : snd) SND_[k] = c.most();
    for (uint32_t g = N0_; g < N0_ + NN_; g++) {
        const Bytes* d = NM.get(g);
        if (!d) continue;
        if (const uint8_t* kk = last_key(*d)) cands_.push_back({ g, (*d)[0] >> 2, pose_class((*d)[0] >> 2), kk });
    }
}
// the kind of the No Mercy animation whose last key is nearest kk, of class cls (0: any but link/go-behind poses); -1 none
int WtAnimConv::nearest(const uint8_t* kk, char cls) const {
    long best = -1; int k = -1;
    for (auto& c : cands_) {
        if (cls ? c.cls != cls : (c.cls == 'X' || c.cls == 'G')) continue;
        long s = 0; for (size_t i = 0; i < KEY; i++) s += std::abs((int)c.key[i] - (int)kk[i]);
        if (best < 0 || s < best) { best = s; k = c.kind; }
    }
    return k;
}
// Converts a World Tour animation's record to No Mercy's 36-byte form through
// the conversion tables.
Bytes WtAnimConv::record(uint32_t f) const {
    const uint8_t* wr = wrec(f);
    Bytes out(36);
    auto h = HI_.find(wr[0] >> 4);
    out[0] = (uint8_t)((h == HI_.end() ? wr[0] >> 4 : h->second) << 4 | (wr[0] & 15));
    for (int k = 1; k < 13; k++) {
        auto b = BMAP_.find(k);
        if (b == BMAP_.end()) { out[k] = wr[k]; continue; }
        auto v = b->second.find(wr[k]);
        out[k] = (uint8_t)(v == b->second.end() ? wr[k] : v->second);
    }
    for (auto& [k, v] : neutral_) out[k] = (uint8_t)v;
    for (int i = 0; i < 8; i++) {
        int fr = wr[16 + 2 * i], c = wr[17 + 2 * i], nc;
        if (c == 0) nc = 0;
        else if (c < 0xBE) { auto s = SND_.find(c); nc = s == SND_.end() ? 0 : s->second; }
        else if (c < 0xC8) nc = 0;
        else nc = c;
        bool keep = nc || c == 0;
        out[20 + 2 * i] = (uint8_t)(keep ? fr : 0); out[21 + 2 * i] = (uint8_t)(keep ? nc : 0);
    }
    if (hand_ && out[34] == 0 && out[35] == 0) { out[34] = (uint8_t)hand_->first; out[35] = (uint8_t)hand_->second; }
    return out;
}
// Converts one World Tour animation file: returns its data and record in No
// Mercy's form. An animation that No Mercy already has is given as No Mercy's
// own; a file number with the top bit set asks for a variant made from its
// base file.
std::pair<Bytes, Bytes> WtAnimConv::operator()(uint32_t f) const {
    if (f & 0x80000000u) {
        auto [base_b, base_r] = (*this)(f & 0x7FFFFFFFu);
        (void)base_r;
        Bytes db(4 + KEY, 0);
        db[0] = 0x04; db[1] = 0x00; db[2] = 0x00; db[3] = 0x01;
        if (base_b.size() >= 4 + KEY) std::copy(base_b.begin() + 4, base_b.begin() + 4 + KEY, db.begin() + 4);
        Bytes dr(36, 0);
        dr[8] = 0xFF; dr[10] = 0xFF; dr[17] = 0xFF;
        return { db, dr };
    }
    auto x = X_.find(f);
    if (x != X_.end()) { const uint8_t* nr = nrec(x->second); return { (*NM_)(x->second), Bytes(nr, nr + 36) }; }
    Bytes d = (*WT_)(f);
    int k = d[0] >> 2;
    const uint8_t* kk = last_key(d);
    auto km = KIND_.find(k);
    int nk;
    if (km != KIND_.end()) {
        nk = kk ? nearest(kk, pose_class(km->second)) : -1;
        if (nk < 0) nk = km->second;
    } else {
        if (!kk) fail("movelib: World Tour's end-pose kind %d (file 0x%X) is in no twin and the file has no key pose", k, f);
        nk = nearest(kk, 0);
    }
    d[0] = (uint8_t)(nk << 2 | (d[0] & 3));
    return { d, record(f) };
}

// Packs a move library from its rows: converts each animation through "conv",
// stores identical ones once, and writes the header, the rows and the
// animation data.
Bytes movelib_bytes(const std::vector<LibRow>& rows, const std::function<std::pair<Bytes, Bytes>(uint32_t)>& conv) {
    typedef std::pair<Bytes, Bytes> Anim;
    std::map<uint32_t, Anim> content;
    auto anim = [&](uint32_t f) -> const Anim& {
        auto it = content.find(f);
        if (it == content.end()) it = content.emplace(f, conv(f)).first;
        return it->second;
    };
    std::map<Anim, uint32_t> anim_ix;
    std::vector<Anim> anims;
    auto anim_of = [&](const Anim& a) {
        auto it = anim_ix.find(a);
        if (it != anim_ix.end()) return it->second;
        anim_ix[a] = (uint32_t)anims.size(); anims.push_back(a);
        return (uint32_t)anims.size() - 1;
    };
    struct Placed { uint32_t pair, block; };
    std::vector<Placed> placed;
    for (auto& x : rows) {
        Anim pa = anim(x.fa), pd = anim(x.fd);
        uint32_t pair_ix = anim_of(pa); anim_of(pd);
        if (anim_ix[pd] != pair_ix + 1) { pair_ix = (uint32_t)anims.size(); anims.push_back(pa); anims.push_back(pd); }
        uint32_t block_ix = 0xFFFFFFFF;
        if (!x.cont.empty()) {
            std::vector<Anim> bk; for (uint32_t f : x.cont) bk.push_back(anim(f));
            bool run = true; int64_t first = -1;
            for (size_t i = 0; i < bk.size() && run; i++) {
                auto it = anim_ix.find(bk[i]);
                if (it == anim_ix.end()) { run = false; break; }
                if (i == 0) first = it->second; else if ((int64_t)it->second != first + (int64_t)i) run = false;
            }
            if (run) block_ix = (uint32_t)first;
            else { block_ix = (uint32_t)anims.size(); for (auto& a : bk) anims.push_back(a); }
        }
        placed.push_back({ pair_ix, block_ix });
    }
    struct More { uint32_t row, first, n; };
    std::vector<More> more;
    for (size_t i = 0; i < rows.size(); i++) {
        if (rows[i].fx.empty()) continue;
        more.push_back({ (uint32_t)i, (uint32_t)anims.size(), (uint32_t)rows[i].fx.size() });
        for (uint32_t f : rows[i].fx) anims.push_back(anim(f));
    }
    Bytes strings, data, mv, an;
    for (size_t i = 0; i < rows.size(); i++) {
        uint32_t off = (uint32_t)strings.size();
        strings.insert(strings.end(), rows[i].id.begin(), rows[i].id.end()); strings.push_back(0);
        le32(mv, off); le16(mv, rows[i].base); le16(mv, rows[i].ground); le32(mv, placed[i].pair); le32(mv, placed[i].block);
    }
    for (auto& [b, rec] : anims) {
        le32(an, (uint32_t)data.size()); le32(an, (uint32_t)b.size());
        an.insert(an.end(), rec.begin(), rec.end());
        data.insert(data.end(), b.begin(), b.end());
        data.resize(data.size() + ((8 - b.size() % 8) % 8), 0);
    }
    Bytes ms = mv; ms.insert(ms.end(), strings.begin(), strings.end());
    uint32_t stamp = (uint32_t)std::stoul(md5_hex(ms).substr(0, 8), nullptr, 16);
    Bytes out = { 'N', 'M', 'M', 'O', 'V', 'L', 'I', 'B' };
    for (uint32_t v : { 1u, (uint32_t)rows.size(), (uint32_t)anims.size(), stamp, (uint32_t)strings.size(), (uint32_t)data.size() }) le32(out, v);
    for (auto* p : { &mv, &an, &strings, &data }) out.insert(out.end(), p->begin(), p->end());
    if (!more.empty()) {
        for (char c : std::string("NMLIBX01")) out.push_back((uint8_t)c);
        le32(out, (uint32_t)more.size());
        for (auto& m : more) { le32(out, m.row); le32(out, m.first); le32(out, m.n); }
    }
    // (a block that isn't 8 long -- a carry's 4: the walk's loop pair and the drop's -- named with its length: "NMLIBX02")
    std::vector<std::pair<uint32_t, uint32_t>> shrt;
    for (size_t i = 0; i < rows.size(); i++) if (!rows[i].cont.empty() && rows[i].cont.size() != 8) shrt.push_back({ (uint32_t)i, (uint32_t)rows[i].cont.size() });
    if (!shrt.empty()) {
        for (char c : std::string("NMLIBX02")) out.push_back((uint8_t)c);
        le32(out, (uint32_t)shrt.size());
        for (auto& [r, n] : shrt) { le32(out, r); le32(out, n); }
    }
    return out;
}

// Dedicated 1-person Revenge taunt move library (content\movelib_revenge_taunts.bin).
// Collects every unique Revenge animation file in rl[351..358] across all 70 Revenge wrestlers
// (52 folder wrestlers + 18 built-in ports), converts via AnimConv, normalizes end-pose byte0
// & anim record for standing/apron/corner taunt safety, and packs as "revtaunt:<hex>".
Bytes movelib_revenge_taunts(Roms& R, const fs::path& ri_data_dir) {
    const RomFiles* NMp = R.files("nomercy");
    const RomFiles* RVp = R.files("revenge");
    if (!NMp || !RVp) return {};
    const RomFiles &NM = *NMp, &RV = *RVp;

    std::set<int> rev_files;
    for (const char* fz_name : { "rev_moveset_picks.json", "rev_port_picks.json" }) {
        const fs::path fp = ri_data_dir / "frozen" / fz_name;
        Bytes tb;
        if (!read_file_if(fp, tb)) continue;
        auto j = nlohmann::ordered_json::parse(std::string(tb.begin(), tb.end()));
        if (!j.contains("picks") || !j["picks"].is_object()) continue;
        for (auto& [fhex, _] : j["picks"].items()) {
            try { rev_files.insert((int)std::stoul(fhex, nullptr, 16)); } catch (...) {}
        }
    }
    if (rev_files.empty()) return {};

    // Collect every unique Revenge taunt animation file in rl[351..358] and track its primary usage role.
    // role: 0 = standing/win/special (351,352,353,358), 1 = apron (354), 2 = corner (356), 3 = duck/tb (355,357)
    std::map<uint32_t, int> anim_role;
    const Bytes& RT = RV(REV_RECS);
    const uint32_t r_end = REV_REC0 + (uint32_t)(RT.size() / 36);
    for (int f : rev_files) {
        const Bytes* ld = RV.get((uint32_t)(f + 2));
        if (!ld || ld->size() < 2 * 763) continue;
        auto add_q = [&](int q, int role) {
            const uint16_t v = be16(*ld, 2 * (size_t)q);
            if (!v) return;
            const uint32_t af = (uint32_t)v + 0x110Bu;
            if (af < REV_REC0 || af >= r_end) return;
            const Bytes* ad = RV.get(af);
            if (!ad || ad->size() <= 8) return;
            auto it = anim_role.find(af);
            if (it == anim_role.end() || role < it->second) anim_role[af] = role;
        };
        for (int q : { 352, 353, 358, 351 }) add_q(q, 0);
        add_q(354, 1);
        add_q(356, 2);
        add_q(355, 3);
        add_q(357, 3);
    }
    if (anim_role.empty()) return {};

    AnimConv CONV(NM, RV);
    std::vector<LibRow> rows;
    rows.reserve(anim_role.size());
    for (const auto& [af, role] : anim_role) {
        LibRow r;
        r.id = strf("revtaunt:%04x", af);
        r.base = (role == 1) ? 11090u : (role == 2) ? 11310u : (role == 3) ? 11240u : 15060u;
        r.ground = 0;
        r.fa = af;
        r.fd = af;
        rows.push_back(std::move(r));
    }

    return movelib_bytes(rows, [&](uint32_t af) -> std::pair<Bytes, Bytes> {
        auto res = CONV(af);
        const int role = anim_role.count(af) ? anim_role.at(af) : 0;
        if (!res.first.empty() && res.second.size() == 36) {
            if (role == 2) {
                // Corner taunt: standing corner pose kind 9 (0x24..0x27), anim record byte 0 = 4.
                if ((res.first[0] >> 2) != 9) res.first[0] = (uint8_t)((9u << 2) | (res.first[0] & 3u));
                res.second[0] = 0x04;
                res.second[1] = 0x00;
            } else {
                // Standing / apron / ducking / turnbuckle taunt: always end in standing pose (kind 1 = 0x04..0x07),
                // never a stage/link pose (>= 20, e.g. 0xC8 kind 50) that could lock or mis-orient in-match.
                const int k = res.first[0] >> 2;
                if (k >= 20 || k == 6 || k == 4 || k == 7 || k == 8 || k == 10)
                    res.first[0] = (uint8_t)(0x04u | (res.first[0] & 3u));
                res.second[0] = 0x00;
                res.second[1] = 0x00;
            }
        }
        return res;
    });
}

}  // namespace ri
