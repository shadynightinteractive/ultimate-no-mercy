// ri_revmoves.cpp (phase3 p3folders / p3wmmoves, 2026-11-19): a never-ported Revenge man's moveset (ri_revmoves.h).
//
// The order of things is aki_import.py's: --all makes his moves.json and packed moveset (port_rev_moveset, pack_plain,
// moves_json, own_slots, no_struggle, win_pose, band_abilities), then --refresh reads them back and runs its own pass over them
// (own_slots, no_struggle, win_pose again -- a second pass usually changes nothing, but it is run, as the Python runs it --
// and the band abilities by the folder's weight, which for a man Revenge gives no weight is No Mercy's non-wrestlers' code).
#include "ri_revmoves.h"
#include "ri_images.h"
#include "ri_json.h"
#include "ri_mips.h"
#include "ri_movelib.h"
#include <algorithm>
#include <climits>
#include <cmath>
#include <map>
#include <set>

namespace ri {

namespace {

constexpr int NONE = INT_MIN;
constexpr uint32_t BUF_M = 0x80780000, BUF_P = 0x80780100, BUF_S = 0x80781000, BUF_A = 0x80782000;
constexpr uint32_t VAN_UNPACK = 0x80005EFC, VAN_PACK = 0x80005EC0;
constexpr int CARRIER = 16250;                       // (fixes2.py: the Back Body Flip, a strong grapple that ends)
constexpr int NM_LADY_STANCE = 4;                    // (fixes2.py: Revenge's women stand as No Mercy's non-wrestling women)
constexpr int NM_WOMAN = 15, NM_WOMAN_WEIGHT = 500, NM_STAFF_WEIGHT = 501;   // (handlers\revenge\body.py)
enum RevMoveKind { MK_END = 0, MK_PIN = 1, MK_SUB = 2, MK_HOLD = 3, MK_CARRY_ROPE = 4, MK_CARRY_CORNER = 5 };
// What kind of move a record is, from its flag bits: a carry to the corner or
// the ropes, a pin, a submission, a hold, or an ordinary move.
RevMoveKind rev_kind_of(const Bytes& recs, int c) {
    if (c < 0 || 24 * (size_t)c + 20 > recs.size()) return MK_END;
    uint32_t fl = be32(recs, 24 * (size_t)c + 16) >> 8;
    if (fl & 0x0400) return MK_CARRY_CORNER;
    if (fl & 0x0200) return MK_CARRY_ROPE;
    if (fl & 0x0080) return MK_PIN;
    if (fl & 0x0100) return (fl & 0x0020) ? MK_SUB : MK_HOLD;
    return MK_END;
}
// Revenge's 5-hit Standing Striking Combination records (b0 == 0x1F, stored at codes 33/38/43/48/53
// for the 8 martial-arts/combo wrestlers) are standing strikes with delayed hit reactions and 1-person
// whiffs/parries, NOT front grapple throws.
bool is_rev_combo_strike(const Bytes& recs, int c) {
    return c >= 0 && 24 * (size_t)c < recs.size() && recs[24 * (size_t)c] == 0x1Fu;
}
const std::map<int, int> NM_CODE_LBS = { { 500, 220 }, { 501, 240 }, { 502, 400 }, { 503, 220 } };

struct Slot { int m, f2, f3, f4; bool operator==(const Slot& o) const { return m == o.m && f2 == o.f2 && f3 == o.f3 && f4 == o.f4; } };
// a moves.json slot: a No Mercy move number, or a library ID ("revenge:<pair>@<move>")
struct JSlot { std::string id; int m, f2, f3, f4; };
// The number of the move a slot is played on: the number in its ID after the
// "@", or the slot's own number when it has no ID.
int played_on(const JSlot& s) {                      // (fixes2.py's `int(v.split("@")[1].split("/")[0])`, or the number)
    if (s.id.empty()) return s.m;
    size_t a = s.id.find('@');
    if (a == std::string::npos) return NONE;
    std::string t = s.id.substr(a + 1); t = t.substr(0, t.find('/'));
    return std::stoi(t);
}
// A slot as text: its ID, or its number when it has none.
std::string slot_text(const JSlot& s) { return s.id.empty() ? std::to_string(s.m) : s.id; }   // (Python's "%s")

// ---- the texts (aki_import.py) ------------------------------------------------------------------------------------------
const char* const MOVES_ABOUT =
    "his moveset, slot by slot, as the handler mapped Revenge's list (gen/mkroster.py port_rev_moveset): [move, flag, "
    "flag, flag] per slot 0-291 -- a slot that plays his own Revenge move names it in the built-in Revenge library "
    "(\"revenge:<attacker file>_<defender file>@<the No Mercy move it's played on>\": %d of his slots); abilities 0-54";
const char* const OWN_ABOUT =
    "; 2026-11-14: %d slots that had kept the reference's move (The Rock's / Kane's) have his own Revenge move of the "
    "slot's kind instead, the No Mercy move whose animation is his byte for byte (handlers\\revenge\\fixes2.py); %d "
    "kept it: no move of his is of the slot's kind";
// Changed for new features (Ultimate No Mercy) -- stylefb, 2026-11-30 (format 6): aki_import.py STYLE_ABOUT
const char* const STYLE_ABOUT =
    "; 2026-11-30: %d where no move of his fits have the move of the No Mercy man nearest his style there, %d taunt "
    "slots no taunt of his fits the taunt most of those No Mercy men hold there, %d no such man fills No Mercy's "
    "generic move (a created wrestler's special, or the commonest of the slot's kind) -- never a move only one No "
    "Mercy man has, nor a man's special (fixes2.style_rank / specific / generic)";
const char* const SLAM_ABOUT =
    "; %d strong grapple slots that had No Mercy's 960, the slam a man struggles through, play his own Revenge slam "
    "on the Back Body Flip (16250), a slam that ends -- his Revenge pair from the library (fixes2.no_struggle)";
const char* const ABIL_WHY =
    "abilities No Mercy's neutral ones for the %s band (handlers\\revenge\\nm_band_abilities.json: the value most of No Mercy's "
    "own men of that band have, the weight class with them), his allies his own -- not his reference's (The Rock's / "
    "Kane's) block; Revenge's own ability file isn't mapped yet (2026-11-15)";
const char* const WIN_WHY =
    "winning taunt (slot 235): %s was a turnbuckle taunt (No Mercy has it only in slot 232) -- played where the winner stands "
    "he climbed an invisible corner; now his own standing taunt, %s (his slot 228's) (2026-11-15)";

// Bytes as lower-case hexadecimal text.
std::string hex_of(const Bytes& b) {
    static const char* H = "0123456789abcdef";
    std::string s; for (uint8_t c : b) { s += H[c >> 4]; s += H[c & 15]; }
    return s;
}
// Hexadecimal text as bytes.
Bytes from_hex(const std::string& h) { Bytes b; for (size_t i = 0; i + 1 < h.size(); i += 2) b.push_back((uint8_t)std::stoul(h.substr(i, 2), nullptr, 16)); return b; }
// Reads a JSON file, keeping the order of its keys.
ojson read_json(const fs::path& p) { Bytes t = read_file(p); return ojson::parse(std::string(t.begin(), t.end())); }

}  // namespace

struct RevMoves::Impl {
    Roms& R;
    const RomFiles *N = nullptr, *RV = nullptr;
    std::unique_ptr<Emu> EV;                          // No Mercy at its Superstar Select (mkroster.py EV)
    std::vector<Bytes> van_sets;
    std::map<int, std::pair<std::vector<Slot>, std::vector<int>>> van_cache;
    std::map<int, std::set<int>> CAN;                 // (mkroster.py CAN: the moves each slot's lists hold)
    std::map<int, std::set<int>> lists;               // (stylefb: each layout slot's value lists but list 0 -- fixes2 _style)
    std::map<int, std::vector<int>> CAN_kind;
    std::vector<int> NM1;
    std::map<int, std::set<int>> pool;                // (revmoves.slot_pool(CAN))
    std::vector<int> t;                               // (revlib.tables: Revenge's code -> list place, 279)
    std::vector<std::array<int, 3>> derived;          // (revlib.derived_table: (entry, n, step))
    std::set<int> derived_entries;
    std::vector<std::pair<int, std::vector<int>>> groups;   // (fixes2 _context "groups", dict order)
    std::map<int, std::optional<std::string>> first;  // (fixes2 _context "first": pool move -> its animation's body hash)
    std::map<int, int> pos;                           // (frozen: slot -> its place in a Revenge list)
    std::map<int, std::map<int, int>> picks;          // (frozen: moveset file -> {slot: move})
    std::map<std::string, std::map<int, std::string>> lib_ids;    // (library_ids.json)
    std::map<std::string, std::map<int, std::string>> lib_ids_f1; // (revdive2: library_ids_format1.json, format 1's rows)
    std::map<std::string, std::map<int, std::string>> lib_ids_f3; // (revreview: library_ids_format3.json, formats 2-3's rows)
    std::map<std::string, std::map<int, std::string>> lib_ids_f4; // (revreview holds and pins: library_ids_format4.json, format 4's)
    std::optional<RevMovesetPiece> man_with(const RevManInfo& info, const std::map<int, std::string>* lib, int fmt);
    std::map<std::string, ojson> rec_from_rom;        // (records_damage.json)
    ojson bands;                                      // (nm_band_abilities.json "bands")
    std::map<int, int> B0;                            // (revanims.byte0_table)
    std::map<std::pair<Bytes, Bytes>, std::string> movelib_pairs;      // (fixes2.library_ids: non-hold pairs, block == 0xFFFFFFFF)
    std::map<std::pair<Bytes, Bytes>, std::string> movelib_pairs_cont; // (fmt >= 15: continuation-bearing pairs, block != 0xFFFFFFFF)
    std::map<std::tuple<Bytes, Bytes, Bytes>, std::string> movelib_pairs_cont_exact; // (pa, pd, first cont anim) -> exact ~xxxx ID
    std::set<std::string> movelib_has_cont;                            // IDs in movelib_revenge.bin that carry a continuation block
    std::map<int, std::set<int>> taunt_slots;
    std::map<int, std::set<int>> taunt_f68;           // exact file 0x68 move lists for taunt slots 224..235 (no (1<<w) overrun)
    std::map<std::string, std::vector<int>> nm_taunt_by_hash;  // anim body hash -> NM moves in taunt_f68
    std::map<uint32_t, std::optional<std::string>> revh_cache, nmh_cache;

    std::vector<int> f68_list(int idx) const {
        const Bytes& f = (*N)(0x68);
        int n = (int)be16(f, 0);
        if (idx < 0 || idx >= n) return {};
        int off = (int)be16(f, 2 + 4 * (size_t)idx);
        int cnt = (int)be16(f, 4 + 4 * (size_t)idx);
        size_t hdr = 2 + 4 * (size_t)n;
        std::vector<int> out;
        out.reserve((size_t)cnt);
        for (int k = 0; k < cnt; k++) out.push_back((int)be16(f, hdr + 2 * (size_t)(off + k)));
        return out;
    }

    Impl(Roms& r) : R(r) {}

    // ---- No Mercy's moveset code (as ri_wmmoves: mkroster.py unpack / pack on EV) ---------------------------------------
    std::pair<std::vector<Slot>, std::vector<int>> nm_unpack(const uint8_t* moves, const uint8_t* params) {
        Emu& E = *EV;
        E.wbytes(BUF_M, moves, 0xB8); E.wbytes(BUF_P, params, 0x20);
        E.wbytes(BUF_S, Bytes(0x800)); E.wbytes(BUF_A, Bytes(0x80));
        E.call(VAN_UNPACK, { BUF_M, BUF_S, BUF_P, BUF_A });
        std::vector<Slot> s; std::vector<int> a;
        for (int i = 0; i < 292; i++) { uint32_t p = BUF_S + 6 * i; s.push_back({ E.r16(p), E.r8(p + 2), E.r8(p + 3), E.r8(p + 4) }); }
        for (int i = 0; i < 55; i++) a.push_back(sx16(E.r16(BUF_A + 2 * i)));
        return { s, a };
    }
    Bytes nm_pack(const std::vector<Slot>& slots, const std::vector<int>& ab) {
        Emu& E = *EV;
        E.wbytes(BUF_S, Bytes(0x800)); E.wbytes(BUF_A, Bytes(0x80)); E.wbytes(BUF_M, Bytes(0xB8)); E.wbytes(BUF_P, Bytes(0x20));
        for (size_t i = 0; i < slots.size(); i++) {
            uint32_t p = BUF_S + 6 * (uint32_t)i;
            E.w16(p, slots[i].m); E.w8(p + 2, slots[i].f2); E.w8(p + 3, slots[i].f3); E.w8(p + 4, slots[i].f4);
        }
        for (size_t i = 0; i < ab.size(); i++) E.w16(BUF_A + 2 * (uint32_t)i, ab[i] & 0xFFFF);
        E.call(VAN_PACK, { BUF_S, BUF_M, BUF_A, BUF_P });
        Bytes o = E.rbytes(BUF_M, 0xB8), p = E.rbytes(BUF_P, 0x20);
        o.insert(o.end(), p.begin(), p.end());
        return o;
    }
    const std::pair<std::vector<Slot>, std::vector<int>>& van_unpacked(int o) {
        auto it = van_cache.find(o);
        if (it != van_cache.end()) return it->second;
        if (o < 0 || o >= (int)van_sets.size() || van_sets[o].empty()) fail("revmoves: No Mercy has no moveset at ordinal %d", o);
        return van_cache[o] = nm_unpack(van_sets[o].data(), van_sets[o].data() + 0xB8);
    }
    int ord_id(int o) { return EV->r16(EV->r32(0x80047124 + 16 * o)); }     // (aki_import.py ord_id: his game number)
    bool in_can(int i, int v) const { auto it = CAN.find(i); return it != CAN.end() && it->second.count(v); }

    // ---- the files' body hashes (revmoves.py _body_hash: md5 of the bytes past the first, a file over 8 bytes) ------------
    static std::optional<std::string> body_hash(const Bytes* d) {
        if (!d || d->size() <= 8) return std::nullopt;
        return md5_hex(d->data() + 1, d->size() - 1);
    }
    const std::optional<std::string>& revh(uint32_t a) {
        auto it = revh_cache.find(a);
        if (it != revh_cache.end()) return it->second;
        return revh_cache[a] = a ? body_hash(RV->get(a)) : std::nullopt;
    }
    const std::optional<std::string>& nmhash(uint32_t f) {
        auto it = nmh_cache.find(f);
        if (it != nmh_cache.end()) return it->second;
        return nmh_cache[f] = body_hash(N->get(f));
    }
    std::vector<int> revlist(int f) {                 // (revmoves.revlist: his file f + 2, 763 u16)
        const Bytes& d = (*RV)(f + 2);
        if (d.size() != 2 * 763) fail("revmoves: Revenge's list file 0x%X isn't 763 entries", f + 2);
        std::vector<int> o; for (int i = 0; i < 763; i++) o.push_back(be16(d, 2 * i));
        return o;
    }
    static int at(const std::vector<int>& v, long i) {
        if (i < 0) i += (long)v.size();
        if (i < 0 || i >= (long)v.size()) fail("revmoves: list index %ld out of range", i);
        return v[(size_t)i];
    }

    // ---- revlib.py Anims (no_struggle): Revenge's animation files as No Mercy plays them ----------------------------------
    bool an_ok(int f) {
        const Bytes* d = RV->get(f);
        if (!d || d->empty()) fail("revmoves: Revenge file 0x%X has no bytes", f);
        return B0.count((*d)[0]) > 0;
    }
    Bytes an_bytes(int f) { Bytes d = (*RV)(f); d[0] = (uint8_t)B0.at(d[0]); return d; }

    // ---- set up -----------------------------------------------------------------------------------------------------------
    void init(const fs::path& ri_data, const fs::path& rev_dir) {
        N = R.files("nomercy"); RV = R.files("revenge");
        auto nrom = R.rom("nomercy");
        if (!N || !RV || !nrom) fail("revmoves: the No Mercy and Revenge ROMs are needed");
        // No Mercy at its Select (mkroster.py): the image, the rig's hook out of the unpack taken away, its lists, movesets
        Bytes van = make_image("van_sel", ri_data / "loadmaps", R);
        put_be32(&van[0x5EFC], 0x27BDFFE0); put_be32(&van[0x5F00], 0xAFB00010);
        EV = std::make_unique<Emu>(van);
        Emu& E = *EV;
        std::vector<std::pair<int, std::vector<int>>> layout;
        for (uint32_t p = E.r32(0x800442DC); sx16(E.r16(p)) != -1; p += 10) {
            std::vector<int> cs; for (int i = 0; i < 4; i++) cs.push_back(sx16(E.r16(p + 2 + 2 * i)));
            layout.push_back({ sx16(E.r16(p)), cs });
        }
        int ncat = 0; for (auto& [s, cs] : layout) for (int c : cs) ncat = std::max(ncat, c + 1);
        std::vector<std::vector<int>> vals;
        for (int c = 0; c < ncat; c++) {
            int w = sx16(E.r16(0x800442E4 + 2 * c)); uint32_t tb = E.r32(0x80045500 + 4 * c);
            std::vector<int> v; for (int k = 0; k < (1 << w); k++) v.push_back(E.r16(tb + 2 * k));
            vals.push_back(v);
        }
        for (auto& [s, cs] : layout) {
            std::set<int> S; for (int c : cs) S.insert(vals[c].begin(), vals[c].end());
            CAN[s] = S;
            for (int c : cs) if (c != 0) lists[s].insert(c);      // (stylefb: a slot's value lists, list 0 left out)
        }
        uint32_t vm = E.r32(0x80047E94);
        for (int o = 0; o < 84; o++) van_sets.push_back(o == 14 ? Bytes() : E.rbytes(vm + o * 0xD8, 0xD8));
        // NM1 (file 0x1F0), the slots' pool (revmoves.slot_pool), each pool move's animation hash (fixes2 _context first)
        const Bytes& f1 = (*N)(0x1F0);
        for (size_t o = 0; o + 1 < f1.size(); o += 2) NM1.push_back(sx16(be16(f1, o)));
        for (int s = 0; s < 292; s++) {
            std::set<int> p;
            if (CAN.count(s)) { for (int v : CAN[s]) if (v != 0 && v != 0xFFFF) p.insert(v); }
            else for (int o = 0; o < 84; o++) {
                if (van_sets[o].empty()) continue;
                int v = van_unpacked(o).first[s].m;
                if (v != 0 && v != 0xFFFF) p.insert(v);
            }
            pool[s] = p;
        }
        // Exact ROM file 0x68 lists for taunt slots 224..235 (eliminates van_sel (1<<w) power-of-2 table overruns
        // that previously leaked ground attacks like 11720 / 11610 into standing taunt slots 227..230, 235).
        {
            static const std::pair<int, std::vector<int>> kTauntCats[] = {
                { 224, { 114 } }, { 225, { 122 } }, { 226, { 115, 73 } },
                { 227, { 116, 74 } }, { 228, { 116, 74 } }, { 229, { 116, 74 } }, { 230, { 116, 74 } },
                { 231, { 118, 76 } }, { 232, { 119, 77 } }, { 233, { 78 } }, { 234, { 79, 121 } },
                { 235, { 116, 74 } },
            };
            std::set<int> all_taunt_moves;
            for (const auto& [ts, cats] : kTauntCats) {
                std::set<int> valid;
                for (int c : cats) {
                    for (int v : f68_list(c)) {
                        if (v == 0 || v == 0xFFFF) continue;
                        if (ts == 224 && v == 12990) continue;  // 12990 = NONE stage taunt
                        valid.insert(v);
                        all_taunt_moves.insert(v);
                    }
                }
                taunt_f68[ts] = valid;
                CAN[ts] = valid;
                pool[ts] = valid;
            }
            for (int m : all_taunt_moves) {
                if (m >= 0 && m < (int)NM1.size() && NM1[m] > 0) {
                    const auto& h = nmhash((uint32_t)NM1[m] + 0x3322u);
                    if (h) nm_taunt_by_hash[*h].push_back(m);
                }
            }
        }
        for (auto& [s, ms] : pool)
            for (int m : ms) if (m >= 0 && m < (int)NM1.size() && NM1[m] > 0) first[m] = nmhash(NM1[m] + 0x3322);
        // where No Mercy's movesets hold each taunt (fixes2.win_pose)
        for (int o = 0; o < 84; o++) {
            if (van_sets[o].empty()) continue;
            auto& s = van_unpacked(o).first;
            for (int k = 224; k < 236; k++) if (s[k].m != 0 && s[k].m != 0xFFFF) taunt_slots[s[k].m].insert(k);
        }
        // revlib.tables: Revenge in a match, its code -> list place table (0x80030570)
        Bytes bm = make_image("rev_bm", ri_data / "loadmaps", R);
        for (int i = 0; i < 279; i++) t.push_back(sx16(be16(bm, 0x30570 + 2 * i)));
        // revlib.derived_table (from the No Mercy ROM): only the entries with to <= 0
        {
            Bytes start;
            for (int e : { 5, 10, 15 }) for (int x : { e, -4, 2 }) { start.push_back((uint8_t)((x >> 8) & 0xFF)); start.push_back((uint8_t)(x & 0xFF)); }
            const Bytes& rom = *nrom;
            auto it = std::search(rom.begin(), rom.end(), start.begin(), start.end());
            if (it == rom.end()) fail("revlib: the derived entries' table isn't in the No Mercy ROM");
            for (size_t a = it - rom.begin();; a += 6) {
                int e = sx16(be16(rom, a)), to = sx16(be16(rom, a + 2)), step = sx16(be16(rom, a + 4));
                if (e == -1) break;
                if (to <= 0) derived.push_back({ e, std::max(1, -to), step });
            }
        }
        for (auto& [e, n, st] : derived) {
            std::vector<int> kids; for (int k = 1; k <= n; k++) { derived_entries.insert(e + k); kids.push_back(e + k); }
            bool found = false;
            for (auto& g : groups) if (g.first == e) { g.second = kids; found = true; }
            if (!found) groups.push_back({ e, kids });
        }
        // revanims.byte0_table: Revenge's first byte -> No Mercy's, over the animations both games have
        {
            std::map<Bytes, OrderedCounter<int>> nm;
            for (uint32_t f = 0x3322; f < 0x4400; f++) {
                const Bytes* d = N->get(f);
                if (d && d->size() > 8) nm[Bytes(d->begin() + 1, d->end())].add((*d)[0]);
            }
            std::map<int, OrderedCounter<int>> m;
            for (uint32_t f = 0x110B; f < 0x1D00; f++) {
                const Bytes* d = RV->get(f);
                if (!d || d->size() <= 8) continue;
                auto it = nm.find(Bytes(d->begin() + 1, d->end()));
                if (it == nm.end()) continue;
                for (auto& [b, c] : it->second.items) m[(*d)[0]].add(b, c);
            }
            for (auto& [a, c] : m) B0[a] = c.most();
        }
        // fixes2.library_ids: the library's pair moves without a hold, by their two animations' bytes (the first ID wins)
        {
            Bytes b = movelib_revenge(R, rev_dir / "library_index.json");
            auto u32 = [&](size_t a) { return (uint32_t)b[a] | (uint32_t)b[a + 1] << 8 | (uint32_t)b[a + 2] << 16 | (uint32_t)b[a + 3] << 24; };
            if (b.size() < 32 || std::string(b.begin(), b.begin() + 8) != "NMMOVLIB" || u32(8) != 1) fail("revmoves: movelib_revenge.bin isn't one");
            uint32_t n = u32(12), na = u32(16), sbytes = u32(24);
            size_t mv = 32, an = 32 + 16 * (size_t)n, st = an + 44 * (size_t)na, da = st + sbytes;
            auto anim = [&](uint32_t k) { size_t o = da + u32(an + 44 * k); return Bytes(b.begin() + o, b.begin() + o + u32(an + 44 * k + 4)); };
            for (uint32_t i = 0; i < n; i++) {
                size_t a = mv + 16 * i;
                uint32_t name = u32(a), pair = u32(a + 8), block = u32(a + 12);
                if (pair == 0xFFFFFFFF) continue;
                size_t s = st + name, e = s; while (b[e]) e++;
                // (2026-11-20, revmoves2: by each animation's bytes after the first -- the library's first byte is the No Mercy
                // twin's where it has one, ri_movelib.cpp xref; fixes2.py the same)
                Bytes pa = anim(pair), pd = anim(pair + 1);
                auto key = std::make_pair(Bytes(pa.begin() + 1, pa.end()), Bytes(pd.begin() + 1, pd.end()));
                std::string id(b.begin() + s, b.begin() + e);
                if (block == 0xFFFFFFFF) {
                    movelib_pairs.emplace(std::move(key), std::move(id));
                } else {
                    movelib_has_cont.insert(id);
                    movelib_pairs_cont.emplace(key, id);
                    Bytes cb = anim(block);
                    if (cb.size() > 1) {
                        movelib_pairs_cont_exact.emplace(
                            std::make_tuple(std::move(key.first), std::move(key.second), Bytes(cb.begin() + 1, cb.end())),
                            std::move(id));
                    }
                }
            }
        }
        // our data
        ojson fz = read_json(ri_data / "frozen" / "rev_moveset_picks.json");
        for (auto& [s, v] : fz["positions"].items()) pos[std::stoi(s)] = v[0].get<int>();
        for (auto& [f, m] : fz["picks"].items()) { auto& d = picks[(int)std::stoul(f, nullptr, 16)]; for (auto& [s, v] : m.items()) d[std::stoi(s)] = v.get<int>(); }
        // Also load rev_port_picks.json for the 18 built-in Revenge ports (only for files not already in rev_moveset_picks.json).
        {
            Bytes ppb;
            if (read_file_if(ri_data / "frozen" / "rev_port_picks.json", ppb)) {
                ojson pp = ojson::parse(std::string(ppb.begin(), ppb.end()));
                if (pp.contains("picks") && pp["picks"].is_object()) {
                    for (auto& [f, m] : pp["picks"].items()) {
                        int fi = (int)std::stoul(f, nullptr, 16);
                        if (picks.count(fi)) continue;
                        auto& d = picks[fi];
                        for (auto& [s, v] : m.items()) d[std::stoi(s)] = v[0].get<int>();
                    }
                }
            }
        }
        ojson li = read_json(rev_dir / "library_ids.json");
        for (auto& [sid, m] : li.items()) {
            if (sid == "about") continue;
            auto& d = lib_ids[sid]; for (auto& [s, v] : m["ids"].items()) d[std::stoi(s)] = v.get<std::string>();
        }
        // Changed for new features (Ultimate No Mercy) -- revdive2, 2026-11-29: the importer's format 1, the rows library_ids.json
        // had before revdive (library_ids_format1.json): laid over it, each man's moves.json as an importer of format 1 made it
        ojson l1 = read_json(rev_dir / "library_ids_format1.json");
        for (auto& [sid, m] : l1.items()) {
            if (sid == "about") continue;
            auto& d = lib_ids_f1[sid]; for (auto& [s, v] : m["ids"].items()) d[std::stoi(s)] = v.get<std::string>();
        }
        // Changed for new features (Ultimate No Mercy) -- revreview, 2026-11-29: the importer's formats 2 and 3, the rows
        // library_ids.json had before revreview (library_ids_format3.json, entries 131 / 133 / 135 / 137): laid over it, each
        // man's moves.json as an importer of format 3 made it; with format 1's rows over those, as format 1 made it
        // Changed for new features (Ultimate No Mercy) -- revreview (holds and pins), 2026-11-29: the importer's format 4, the
        // rows library_ids.json had before the hold / pin carrier rule (library_ids_format4.json): laid under formats 4, 3 and 1
        ojson l4 = read_json(rev_dir / "library_ids_format4.json");
        for (auto& [sid, m] : l4.items()) {
            if (sid == "about") continue;
            auto& d = lib_ids_f4[sid]; for (auto& [s, v] : m["ids"].items()) d[std::stoi(s)] = v.get<std::string>();
        }
        ojson l3 = read_json(rev_dir / "library_ids_format3.json");
        for (auto& [sid, m] : l3.items()) {
            if (sid == "about") continue;
            auto& d = lib_ids_f3[sid]; for (auto& [s, v] : m["ids"].items()) d[std::stoi(s)] = v.get<std::string>();
        }
        ojson rd =read_json(ri_data / "frozen" / "records_damage.json");
        for (auto& [sid, v] : rd.items()) rec_from_rom[sid] = v;
        bands = read_json(rev_dir / "nm_band_abilities.json")["bands"];
    }

    // ---- revenge\game.py pack_plain -----------------------------------------------------------------------------------
    std::pair<Bytes, int> pack_plain(const std::vector<Slot>& slots, const std::vector<int>& ab, int ref) {
        auto rslots = van_unpacked(ref).first;
        std::vector<Slot> fixed;
        for (int i = 0; i < (int)slots.size(); i++) { Slot s = slots[i]; if (CAN.count(i) && !CAN[i].count(s.m)) s.m = rslots[i].m; fixed.push_back(s); }
        Bytes packed;
        for (int k = 0; k < 4; k++) {
            packed = nm_pack(fixed, ab);
            auto back = nm_unpack(packed.data(), packed.data() + 0xB8).first;
            std::vector<int> bad; for (int i = 0; i < 292; i++) if (!(back[i] == fixed[i])) bad.push_back(i);
            if (bad.empty()) break;
            for (int i : bad) fixed[i] = rslots[i];
        }
        int n = 0; for (size_t i = 0; i < fixed.size(); i++) n += !(fixed[i] == slots[i]);
        return { packed, n };
    }
    // fixes2.py repack_abilities: the moves' bytes as they are, the abilities packed again (checked by the game's unpacking)
    std::string repack_abilities(const std::string& hex, const std::vector<int>& ab) {
        Bytes b = from_hex(hex);
        auto un = nm_unpack(b.data(), b.data() + 0xB8);
        Bytes nb(b.begin(), b.begin() + 0xB8), pk = nm_pack(un.first, ab);
        nb.insert(nb.end(), pk.begin() + 0xB8, pk.end());
        auto back = nm_unpack(nb.data(), nb.data() + 0xB8);
        if (back.second != ab || !(back.first == un.first)) fail("revmoves: the packing changes his abilities");
        return hex_of(nb);
    }

    // ---- gen/mkroster.py port_rev_moveset (no overrides, no allies: a never-ported man), predict from the frozen picks -----
    int resolve_rev_cap(int slot, int rev_q, int rev_file, const std::vector<int>& rl) {
        if (rev_q < 0 || rev_q >= (int)rl.size() || !rl[rev_q]) return 0;
        const auto h = revh((uint32_t)rl[rev_q] + 0x110B);
        if (h) {
            auto ps = pool.find(slot);
            if (ps != pool.end()) {
                for (int m : ps->second) {
                    if (CAN.count(slot) && !in_can(slot, m)) continue;
                    auto fi = first.find(m);
                    if (fi != first.end() && fi->second && *fi->second == *h) return m;
                }
            }
        }
        auto pk = picks.find(rev_file);
        if (pk != picks.end()) {
            auto p = pk->second.find(slot);
            if (p != pk->second.end() && (!CAN.count(slot) || in_can(slot, p->second))) return p->second;
        }
        return 0;
    }
    int rev_code_for_slot(int s) const {
        auto it = pos.find(s);
        if (it == pos.end()) return -1;
        int j = it->second, c = -1;
        for (int i = 0; i < 239; i++) if (t[i] <= j) c = i;
        return (c >= 0 && j == t[c]) ? c : -1;
    }
    void port_rev_moveset(int rev_file, int ref, std::vector<Slot>& out, std::vector<int>& ab, int fmt = 6) {
        auto& [rslots, rab] = van_unpacked(ref);
        auto pk = picks.find(rev_file);
        if (pk == picks.end()) fail("revmoves: moveset file 0x%X isn't in rev_moveset_picks.json (revmoves_freeze.py write)", rev_file);
        const Bytes& rev_recs = (*RV)(rev_file + 1);
        out = rslots;
        for (int i = 0; i < 292; i++) {
            int v = rslots[i].m;
            const bool skip_combo = fmt >= 8 && i >= 5 && i <= 60 && (i % 5) == 0 &&
                                    is_rev_combo_strike(rev_recs, rev_code_for_slot(i));
            if (!skip_combo && pos.count(i) && v != 0 && v != 0xFFFF) {
                auto p = pk->second.find(i);
                if (p != pk->second.end()) {
                    int cand = p->second;
                    // Format >= 7: enforce CAN[i] so standing strikes never leak into front grapple slots 25..60.
                    if (fmt < 7 || !CAN.count(i) || in_can(i, cand)) v = cand;
                }
            }
            if (v == 0xFFFF && CAN.count(i) && !CAN[i].count(0xFFFF)) v = 0;
            out[i] = { v, rslots[i].f2, rslots[i].f3, rslots[i].f4 };
        }
        if (fmt >= 7) {
            // Map Revenge's 64-byte ability file (w56 special_move_bits, w60 move_bits) directly to all 13
            // capability slots (springboards, outside dives, top-rope specials) instead of inheriting ref's 0s.
            const Bytes& abf = (*RV)(rev_file);
            if (abf.size() >= 64) {
                const uint32_t w56 = be32(abf, 56);
                const uint16_t w60 = (uint16_t)be16(abf, 60);
                const std::vector<int> rl = revlist(rev_file);
                auto none_for = [&](int s) -> int {
                    if (!CAN.count(s) || in_can(s, 0)) return 0;
                    if (in_can(s, 0xFFFF)) return 0xFFFF;
                    return rslots[s].m;
                };
                if (w56 & 0x00002000u) {
                    int m = resolve_rev_cap(257, t[210], rev_file, rl);
                    out[257] = m ? Slot{ m, 0, 0, 1 } : Slot{ none_for(257), 0, 0, 0 };
                } else {
                    out[257] = { none_for(257), 0, 0, 0 };
                }
                if (w56 & 0x00040000u) {
                    int q262 = rl[t[215]] ? t[215] : t[213];
                    int m = resolve_rev_cap(262, q262, rev_file, rl);
                    out[262] = m ? Slot{ m, 0, 0, 1 } : Slot{ none_for(262), 0, 0, 0 };
                } else {
                    out[262] = { none_for(262), 0, 0, 0 };
                }
                if (w56 & 0x00080000u) {
                    int m = resolve_rev_cap(275, t[228], rev_file, rl);
                    out[275] = { m ? m : none_for(275), 0, 0, 0 };
                } else {
                    out[275] = { none_for(275), 0, 0, 0 };
                }
                static const struct { int slot; uint16_t bit; int code; } CAPS[] = {
                    { 267, 0x8000u, 220 }, { 268, 0x0004u, 221 }, { 269, 0x0008u, 222 }, { 270, 0x0040u, 223 },
                    { 271, 0x0010u, 224 }, { 272, 0x0020u, 225 }, { 273, 0x0200u, 226 }, { 274, 0x0200u, 227 },
                    { 278, 0x0100u, 231 }, { 281, 0x0200u, 234 },
                };
                for (const auto& cap : CAPS) {
                    if (w60 & cap.bit) {
                        int m = resolve_rev_cap(cap.slot, t[cap.code], rev_file, rl);
                        out[cap.slot] = { m ? m : none_for(cap.slot), 0, 0, 0 };
                    } else {
                        out[cap.slot] = { none_for(cap.slot), 0, 0, 0 };
                    }
                }
            }
        }
        ab = rab;
        for (int j = 31; j < 35; j++) ab[j] = 0;
    }

    // ---- fixes2.py _his: his Revenge list's animations, their content -> [(code, list place)] -----------------------------
    std::map<std::optional<std::string>, std::vector<std::pair<int, int>>> his_anims(int rev_file) {
        std::vector<int> rl = revlist(rev_file);
        std::map<std::optional<std::string>, std::vector<std::pair<int, int>>> his;
        for (size_t code = 0; code + 1 < t.size(); code++)
            for (int q = t[code]; q < t[code + 1]; q++) {
                int v = at(rl, q);
                if (v) his[revh(v + 0x110B)].push_back({ (int)code, q });
            }
        return his;
    }

    // ---- (stylefb, 2026-11-30: format 6) fixes2.py: where no move of his fits the slot -------------------------------------
    // The rule for each of an imported man's slots that still has the reference's move: (1) his own Revenge move at that place
    // of his list; (2) else another move of his own, only if it fits the slot -- No Mercy's roster holds that move at that slot
    // (its home), or, for a move no roster man holds anywhere, its start is within START_FITS of a roster move there; a
    // standing strike keeps the neighbouring-strike borrow (no test: pose_slot); (3) else the move the No Mercy man nearest his
    // style holds there (style_rank), never one specific to another wrestler (specific); (4) a taunt (224-235) is his own
    // Revenge taunt from any place of his list where No Mercy plays it at that slot (or nowhere: its home test, no start test)
    // -- never another wrestler's -- and a taunt slot no taunt of his can fill takes
    // the taunt most of the No Mercy men of his group hold there (common: slot 225's walk, GENERIC 01, for the men). A slot
    // none of his group's men can fill with a move not specific takes the game's generic move there (generic) -- never the
    // reference's specific move.
    static constexpr long START_FITS = 8000;          // (gen/revanims.py rev_block's bound)
    static bool is_taunt(int s) { return s >= 224 && s < 236; }
    long start_dist(int a, int b) {                    // (both men's first keys apart: rev_block's metric)
        auto k0 = [&](uint32_t f) { const Bytes& d = (*N)(f); return Bytes(d.begin() + 4, d.begin() + 4 + 0x62); };
        auto kd = [](const Bytes& x, const Bytes& y) { long v = 0; for (size_t i = 0; i < x.size(); i++) v += std::abs((int)x[i] - (int)y[i]); return v; };
        uint32_t fa = NM1[a] + 0x3322, fb = NM1[b] + 0x3322;
        return kd(k0(fa), k0(fb)) + kd(k0(fa + 1), k0(fb + 1));
    }
    // whether No Mercy's move m starts from a grapple or a ground position: its record names no hit part (bytes 0x0D-0x0F
    // all 1), or it is a strike at a man on the mat (byte 0x18 set). A standing strike is not: two standing strikes' first
    // keys are 7000-12000 apart, so the metric can't tell a neighbouring strike from a wrong one
    bool pose_slot(int m) {
        int ri = sx16(be16((*N)(0x1F1), 2 * (size_t)m));
        const Bytes& r = (*N)(0x1EF);
        size_t a = 36 * (size_t)ri;
        return (r[a + 0x0D] == 1 && r[a + 0x0E] == 1 && r[a + 0x0F] == 1) || r[a + 0x18] != 0;
    }
    enum Group { MAN, WOMAN, STAFF };
    // whom he is compared with (fixes2.style_group): a woman with No Mercy's women (ID groups 0x07 / 0x08); a Revenge manager
    // or valet (its groups 8 / 9) with No Mercy's men who don't wrestle (ID group 0x09); a wrestler with No Mercy's other men
    static Group style_group(uint32_t code, bool woman) { return woman ? WOMAN : ((code >> 8) == 8 || (code >> 8) == 9 ? STAFF : MAN); }
    struct Style {
        bool made = false;
        std::vector<int> roster;                       // (ordinals 1-64 with a moveset)
        std::map<int, std::pair<Group, std::string>> rec;   // (his group, his weight band)
        std::map<int, std::set<int>> holders, at_slot; // (a move -> the roster men holding it; a slot -> the roster's moves there)
        std::map<int, std::set<int>> has;              // (a man -> his moves in the feature slots)
        std::set<int> U;
        std::map<int, long long> W2, B;
        std::set<int> special;                         // (the special slots: more than half the roster marks them special)
        std::map<int, std::map<int, int>> caw;          // (a slot -> the created-wrestler defaults' moves there, counted)
    } st;
    std::set<int> feats(int rev_file) {                // (fixes2._style feats: the roster's moves whose animation is his)
        auto his = his_anims(rev_file);
        std::set<int> out;
        for (int m : st.U) {
            auto f = first.find(m);
            if (f == first.end() || !f->second) continue;
            if (his.count(f->second)) out.insert(m);
        }
        return out;
    }
    void style_init(const std::vector<int>& population) {
        if (st.made) return;
        st.made = true;
        for (int o = 1; o < 65; o++) if (o < (int)van_sets.size() && !van_sets[o].empty()) st.roster.push_back(o);
        for (int o : st.roster) {
            uint32_t p = EV->r32(0x80047124 + 16 * o);
            int g = EV->r16(p) >> 8, w = EV->r16(p + 8);
            int lbs = w == 503 ? 220 : (w == 502 ? 400 : w + 100);      // (the roster record's weight: lbs - 100, two codes)
            st.rec[o] = { g == 7 || g == 8 ? WOMAN : (g == 9 ? STAFF : MAN), band_of(lbs, false) };
            const auto& sl = van_unpacked(o).first;
            for (int s = 0; s < 292; s++) {
                if (derived_entries.count(s)) continue;
                int m = sl[s].m;
                if (m == 0 || m == 0xFFFF) continue;
                st.holders[m].insert(o); st.at_slot[s].insert(m);
                if (!is_taunt(s)) { st.has[o].insert(m); st.U.insert(m); }
            }
        }
        // the population: No Mercy's roster and the men this import makes; integer weights W = round(1000 ln(n / df))
        std::map<int, long long> df;
        for (int o : st.roster) for (int m : st.has[o]) df[m]++;
        for (int f : population) for (int m : feats(f)) df[m]++;
        double n = (double)(st.roster.size() + population.size());
        for (int m : st.U) { long long w = (long long)std::floor(1000.0 * std::log(n / (double)df[m]) + 0.5); st.W2[m] = w * w; }
        for (int o : st.roster) { long long b = 0; for (int m : st.has[o]) b += st.W2[m]; st.B[o] = b; }
        // the special slots: those more than half the roster's movesets mark special (the slot's first flag) -- 70 / 72, the
        // front special every man has (Mankind's Mandible Claw there unmarked), and 279 / 280
        for (int s = 0; s < 292; s++) {
            if (derived_entries.count(s)) continue;
            size_t n = 0; for (int o : st.roster) n += van_unpacked(o).first[s].f2 != 0;
            if (2 * n > st.roster.size()) st.special.insert(s);
        }
        // No Mercy's created-wrestler default moveset: the Create-a-Wrestler slots, ordinals 65-82 (IDs 0xA01-0xA12, mod
        // src/roster.c) -- all 18 the game's one moveset (the table at 0x80047E94, moveset file 652), nobody's own
        for (int o = 65; o < 83; o++) {
            if (o >= (int)van_sets.size() || van_sets[o].empty()) continue;
            const auto& sl = van_unpacked(o).first;
            for (int s = 0; s < 292; s++) if (!derived_entries.count(s)) st.caw[s][sl[s].m]++;
        }
    }
    // fixes2.py generic: a slot no man of his group can fill with a move not specific -- in a special slot the created-wrestler
    // default's move; else the move most often held in the slot's kind (every slot sharing a value list with it) across the
    // roster, specific to none of its holders there and of the slot's list. Ties: held more often, then the lower move
    int generic(int s) {
        auto ps = pool.find(s);
        auto best_of = [](const std::map<int, int>& n) { int b = NONE, bn = 0; for (auto& [m, k] : n) if (k > bn) { b = m; bn = k; } return b; };
        if (st.special.count(s)) {
            std::map<int, int> n;
            for (auto& [m, k] : st.caw[s]) if (m != 0 && m != 0xFFFF && ps != pool.end() && ps->second.count(m)) n[m] = k;
            if (!n.empty()) return best_of(n);
        }
        std::map<int, int> n;
        auto ls = lists.find(s);
        if (ls == lists.end()) return NONE;
        for (auto& [x, lx] : lists) {
            bool share = false; for (int c : lx) share = share || ls->second.count(c);
            if (!share) continue;
            for (int o : st.roster) {
                int m = van_unpacked(o).first[x].m;
                if (m == 0 || m == 0xFFFF || ps == pool.end() || !ps->second.count(m) || specific(o, x, m)) continue;
                n[m]++;
            }
        }
        return n.empty() ? NONE : best_of(n);
    }
    // the No Mercy men of his group, nearest his style first: A^2 / B (A his and the man's shared moves' weights, B the
    // man's), compared exactly; then a man of his weight band; then the lower ordinal
    std::vector<int> style_rank(int rev_file, Group group, const std::string& band) {
        std::set<int> mine = feats(rev_file);
        struct C { long long A, B; bool band; int o; };
        std::vector<C> cs;
        for (int o : st.roster) {
            if (st.rec[o].first != group) continue;
            long long A = 0; for (int m : mine) if (st.has[o].count(m)) A += st.W2[m];
            cs.push_back({ A, st.B[o], st.rec[o].second == band, o });
        }
        typedef unsigned __int128 u128;
        std::sort(cs.begin(), cs.end(), [](const C& x, const C& y) {
            u128 a = (u128)x.A * (u128)x.A * (u128)y.B, b = (u128)y.A * (u128)y.A * (u128)x.B;
            if (a != b) return a > b;
            if (x.band != y.band) return x.band;
            return x.o < y.o;
        });
        std::vector<int> r; for (auto& c : cs) r.push_back(c.o);
        return r;
    }
    // whether roster man o's move m at slot s is specific to him: a move only one No Mercy man has, or one his moveset marks
    // his special there (the slot's first flag), or any move in a special slot
    bool specific(int o, int s, int m) {
        auto h = st.holders.find(m);
        return h == st.holders.end() || h->second.size() <= 1 || van_unpacked(o).first[s].f2 != 0 || st.special.count(s);
    }
    // the move most of these roster men hold at slot s, of the slot's list and specific to none of them (ties: the lower)
    int common(int s, const std::vector<int>& men) {
        std::map<int, int> n;
        auto ps = pool.find(s);
        for (int o : men) {
            int m = van_unpacked(o).first[s].m;
            if (m == 0 || m == 0xFFFF || ps == pool.end() || !ps->second.count(m) || specific(o, s, m)) continue;
            n[m]++;
        }
        int best = NONE, bn = 0;
        for (auto& [m, k] : n) if (k > bn) { best = m; bn = k; }      // (ascending moves: the lower wins a tie)
        return best;
    }
    struct OwnResult { int changed = 0, left = 0, style = 0, common = 0, generic = 0; };

    // ---- fixes2.py own_slots ---------------------------------------------------------------------------------------------
    // Changed for new features (Ultimate No Mercy) -- stylefb, 2026-11-30: fmt, the importer's format -- 6 and later the
    // rule above (group, band: his style group and weight band); before 6 a move of his from any place of his list
    OwnResult own_slots(std::vector<JSlot>& out, int rev_file, int ref_ord, int fmt, Group group, const std::string& band,
                        const std::vector<int>* population) {
        const auto& ref = van_unpacked(ref_ord).first;
        const Bytes& rev_recs = (*RV)(rev_file + 1);
        auto his = his_anims(rev_file);
        if (fmt >= 6) style_init(population ? *population : std::vector<int>());
        std::optional<std::vector<int>> rank;
        OwnResult r;
        for (int s = 0; s < (int)out.size(); s++) {
            if (fmt >= 10 && is_taunt(s)) continue;  // format >= 10 resolves taunts authentically from rl[350..358] alone
            const JSlot& o = out[s];
            if (!o.id.empty() || o.m == 0 || o.m == 0xFFFF || o.m != ref[s].m || derived_entries.count(s)) continue;
            bool lib = false;
            for (auto& g : groups) if (g.first == s) for (int d : g.second) lib = lib || !out[d].id.empty();
            if (lib) continue;
            const int m0 = o.m;
            // (the fit test: a grapple or ground slot's; a taunt's -- its home only: a turnbuckle taunt copied to a standing
            //  slot climbs a turnbuckle that isn't there)
            const bool test = fmt >= 6 && (is_taunt(s) || pose_slot(m0));
            std::vector<std::array<int, 4>> cand;
            auto ps = pool.find(s);
            if (ps != pool.end())
                for (int m : ps->second) {
                    auto h = first.find(m);
                    if (h == first.end() || !h->second) continue;
                    auto hs = his.find(h->second);
                    if (hs == his.end()) continue;
                    for (auto& [code, q] : hs->second) {
                        if (fmt >= 8 && s >= 5 && s <= 64 && is_rev_combo_strike(rev_recs, code)) continue;
                        auto pp = pos.find(s);
                        const bool own = pp != pos.end() && pp->second == q;
                        // (stylefb) another place's move of his only when it fits the slot: its home is the slot; a move the
                        // roster holds elsewhere only doesn't fit; one it holds nowhere by its start. Konnan's face-down head
                        // camel clutch (No Mercy's 11670, at home in 238) had gone into his face-up head slot 236
                        if (!own && test && !st.at_slot[s].count(m)) {
                            auto hm = st.holders.find(m);
                            if (hm != st.holders.end() && !hm->second.empty()) continue;
                            if (is_taunt(s)) { cand.push_back({ 1, q == t[code] ? 0 : 1, m, code }); continue; }
                            long best = START_FITS;
                            for (int x : st.at_slot[s]) best = std::min(best, start_dist(m, x));
                            if (best >= START_FITS) continue;
                        }
                        cand.push_back({ own ? 0 : 1, q == t[code] ? 0 : 1, m, code });
                    }
                }
            const bool fg_dedup = (fmt >= 9 && s >= 5 && s <= 60 && (s % 5) == 0);
            std::set<int> used_fg;
            if (fg_dedup) {
                for (int j = 5; j <= 60; j += 5) {
                    if (j == s) continue;
                    // For later slots not yet processed by own_slots, only count moves that aren't still the raw reference default.
                    if (j > s && out[j].id.empty() && out[j].m == ref[j].m) continue;
                    const int jm = played_on(out[j]);
                    if (jm != NONE && jm != 0 && jm != 0xFFFF) used_fg.insert(jm);
                }
            }
            if (!cand.empty()) {
                if (fg_dedup) {
                    bool same_unused = false;
                    std::vector<std::array<int, 4>> fresh_cand;
                    for (auto& c : cand) {
                        if (used_fg.count(c[2])) continue;
                        if (c[2] == m0) same_unused = true;
                        fresh_cand.push_back(c);
                    }
                    if (same_unused) continue;
                    if (!fresh_cand.empty()) {
                        std::sort(fresh_cand.begin(), fresh_cand.end());
                        if (fresh_cand[0][2] != m0) { out[s].m = fresh_cand[0][2]; r.changed++; }
                        continue;
                    }
                    // Every matching move of his is already used in another front grapple slot; fall through
                    // to style_rank to pick a distinct grapple throw of his style instead of duplicating.
                } else {
                    bool same = false; for (auto& c : cand) same = same || c[2] == m0;
                    if (same) continue;                // (the reference's move is his own too: his Revenge animation)
                    std::sort(cand.begin(), cand.end());
                    if (cand[0][2] != m0) { out[s].m = cand[0][2]; r.changed++; }
                    continue;
                }
            }
            r.left++;
            if (fmt < 6) continue;
            int m = NONE; bool style = false;
            if (!is_taunt(s)) {                        // (3) the nearest man's, of his group, specific to none
                if (!rank) rank = style_rank(rev_file, group, band);
                for (int o2 : *rank) {
                    int v = van_unpacked(o2).first[s].m;
                    if (v != 0 && v != 0xFFFF && ps != pool.end() && ps->second.count(v) && !specific(o2, s, v)) {
                        if (fg_dedup && used_fg.count(v)) continue;
                        m = v; style = true; break;
                    }
                }
                if (m == NONE && fg_dedup) {
                    // Secondary pass across other strong-grapple slots of style-ranked peers if slot s had only dupes.
                    for (int o2 : *rank) {
                        const auto& oslots = van_unpacked(o2).first;
                        for (int alt_s : { 45, 55, 60, 50, 25, 30, 35, 40 }) {
                            int v = oslots[alt_s].m;
                            if (v != 0 && v != 0xFFFF && !used_fg.count(v) && ps != pool.end() && ps->second.count(v) && !specific(o2, alt_s, v)) {
                                m = v; style = true; break;
                            }
                        }
                        if (m != NONE) break;
                    }
                }
            }
            else {                                     // (4) a taunt no taunt of his fits: his group's commonest there
                std::vector<int> grp;
                for (int o2 : st.roster) if (st.rec[o2].first == group) grp.push_back(o2);
                m = common(s, grp);
            }
            bool gen = false;
            if (m == NONE && !is_taunt(s)) { m = generic(s); gen = m != NONE; }   // (none of his group's: the game's generic)
            if (m == NONE || m == m0) continue;
            out[s].m = m;
            if (style) r.style++; else if (gen) r.generic++; else r.common++;
        }
        return r;
    }

    // ---- fixes2.py no_struggle -------------------------------------------------------------------------------------------
    RevMoveKind nm_kind_of(int m) {
        const Bytes& ix = (*N)(0x1F1);
        const Bytes& rec = (*N)(0x1EF);
        if (m < 0 || 2 * (size_t)m + 2 > ix.size()) return MK_END;
        int ri = sx16(be16(ix, 2 * (size_t)m));
        if (ri < 0) return MK_END;
        uint32_t f = be32(rec, 36 * (size_t)ri + 0x20);
        if (f & 0x1000) return MK_CARRY_CORNER;
        if (f & 0x0800) return MK_CARRY_ROPE;
        if (f & 0x0200) return MK_PIN;
        if (f & 0x0400) {
            int ri1 = (2 * (size_t)(m + 1) + 2 <= ix.size()) ? sx16(be16(ix, 2 * (size_t)(m + 1))) : -1;
            return (ri1 >= 0 && (be32(rec, 36 * (size_t)ri1 + 0x20) & 0x0080)) ? MK_SUB : MK_HOLD;
        }
        return MK_END;
    }
    int no_struggle(std::vector<JSlot>& out, int rev_file, int fmt = 6) {
        std::vector<int> rl = revlist(rev_file);
        const Bytes& recs = (*RV)(rev_file + 1);
        int changed = 0;
        for (auto& [s, kids] : groups) {
            int on = played_on(out[s]);
            if (on == NONE || on < 960 || on >= 970 || !pos.count(s)) continue;
            bool lib = false; for (int d : kids) lib = lib || !out[d].id.empty();
            if (lib) continue;
            int j = pos[s];
            // (RC-8) Only swap 960->16250 when the Revenge move AND its derived variants are actually END!
            int c = -1;
            for (int i = 0; i < 239; i++) if (t[i] <= j) c = i;
            if (c >= 0 && j == t[c]) {
                if (fmt >= 8 && is_rev_combo_strike(recs, c)) continue;
                bool non_end = rev_kind_of(recs, c) != MK_END;
                for (size_t k = 1; !non_end && k <= kids.size() && c + (int)k < 239; k++)
                    if (rev_kind_of(recs, c + (int)k) != MK_END) non_end = true;
                if (non_end) continue;
            }
            if (!(at(rl, j) && at(rl, j + 1))) continue;
            int fa = rl[j] + 0x110B, fd = rl[j + 1] + 0x110B;
            if (!(an_ok(fa) && an_ok(fd))) continue;
            Bytes ba = an_bytes(fa), bd = an_bytes(fd);
            auto it = movelib_pairs.find({ Bytes(ba.begin() + 1, ba.end()), Bytes(bd.begin() + 1, bd.end()) });
            if (it == movelib_pairs.end() || it->second.empty()) continue;
            out[s].id = strf("%s@%d", it->second.c_str(), CARRIER);
            changed++;
        }
        return changed;
    }

    // Authentic Revenge taunt resolver (format >= 10): maps slots 224..235 strictly from Revenge's own
    // taunt block rl[350..358] (never scanning combat/grapple-reversal entries rl[0..349, 359..762]).
    // Where a Revenge taunt has no exact standing/apron/corner No Mercy twin (e.g. DDP's 0x1D36 Self High Five,
    // DDP's 0x1D98 apron taunt, Dean Malenko's 0x1D40, Curt Hennig / Sick Boy 0x1D5B), emits "revtaunt:<hex>@<carrier>"
    // from content\movelib_revenge_taunts.bin. Extra No Mercy standing slots cleanly repeat the wrestler's own taunts.
    void resolve_rev_taunts(std::vector<JSlot>& js, int rev_file, bool woman, int fmt) {
        const std::vector<int> rl = revlist(rev_file);
        const Bytes& RT = (*RV)(0x020F);
        const uint32_t r_end = 0x0E39u + (uint32_t)(RT.size() / 36);
        auto rev_af = [&](int q) -> uint32_t {
            if (q < 0 || q >= (int)rl.size() || !rl[q]) return 0u;
            const uint32_t af = (uint32_t)rl[q] + 0x110Bu;
            if (af < 0x0E39u || af >= r_end) return 0u;
            const Bytes* ad = RV->get(af);
            return (ad && ad->size() > 8) ? af : 0u;
        };
        auto twin_in = [&](uint32_t af, int slot) -> int {
            if (!af) return NONE;
            const auto& h = revh(af);
            if (!h) return NONE;
            auto it = nm_taunt_by_hash.find(*h);
            if (it == nm_taunt_by_hash.end()) return NONE;
            const auto& valid = taunt_f68[slot];
            int best = NONE;
            for (int m : it->second) {
                if (!valid.count(m)) continue;
                if (best == NONE) best = m;
                // Prefer generic/WCW Taunt numbers over named WWF signature slots if both share identical anim bytes
                const bool m_gen = (m >= 9410 && m <= 11290) || (m >= 11310 && m <= 11390) || (m >= 11440 && m <= 11490) ||
                                   (m >= 13290 && m <= 13660) || (m >= 13950 && m <= 14150) || (m >= 14870 && m <= 15530) ||
                                   (m >= 15710 && m <= 15780) || (m >= 15890 && m <= 16010);
                const bool b_gen = (best >= 9410 && best <= 11290) || (best >= 11310 && best <= 11390) || (best >= 11440 && best <= 11490) ||
                                   (best >= 13290 && best <= 13660) || (best >= 13950 && best <= 14150) || (best >= 14870 && best <= 15530) ||
                                   (best >= 15710 && best <= 15780) || (best >= 15890 && best <= 16010);
                if (m_gen && !b_gen) best = m;
            }
            return best;
        };
        auto set_plain = [&](int slot, int m) {
            js[slot].id.clear();
            js[slot].m = m;
            js[slot].f2 = 0; js[slot].f3 = 0; js[slot].f4 = 0;
        };
        auto set_lib = [&](int slot, uint32_t af, int carrier) {
            js[slot].id = strf("revtaunt:%04x@%d", af, carrier);
            js[slot].m = carrier;
            js[slot].f2 = 0; js[slot].f3 = 0; js[slot].f4 = 0;
        };

        // 224 (Stage Taunt): rl[350] exact f68[114] twin, else rl[352], else clean neutral (native_entrance_taunt plays own main taunt)
        int m224 = twin_in(rev_af(350), 224);
        if (m224 == NONE) m224 = twin_in(rev_af(352), 224);
        set_plain(224, m224 != NONE ? m224 : (woman ? 13310 : 13300));

        // 225 (Walk): clean generic walk
        set_plain(225, woman ? 16130 : 16020);

        // 226 (Ring Entrance Taunt): rl[351] exact f68[115+73] twin, else revtaunt:<af351> (fmt >= 11), else rl[352]/rl[353] / neutral
        const uint32_t af351 = rev_af(351);
        int m226 = twin_in(af351, 226);
        if (m226 != NONE) {
            set_plain(226, m226);
        } else if (fmt >= 11 && af351) {
            set_lib(226, af351, woman ? 14150 : 13950);
        } else {
            m226 = twin_in(rev_af(352), 226);
            if (m226 == NONE) m226 = twin_in(rev_af(353), 226);
            set_plain(226, m226 != NONE ? m226 : (woman ? 14150 : 13950));
        }

        // Standing taunts (227, 228, 229, 230) & Winning taunt (235): strictly from rl[352], rl[353], rl[358]
        // Find the wrestler's own valid standing twin (if any) to serve as the clean packed carrier for any revtaunt lib entries.
        const uint32_t af352 = rev_af(352), af353 = rev_af(353), af358 = rev_af(358);
        const int t352 = twin_in(af352, 227);
        const int t353 = twin_in(af353, 228);
        const int t358 = twin_in(af358, 230);
        const int own_carrier = (t352 != NONE) ? t352 : (t353 != NONE) ? t353 : (t358 != NONE) ? t358 : (woman ? 14840 : 15060);

        struct StandPick { int m = NONE; uint32_t af = 0u; bool valid() const { return m != NONE || af != 0u; } };
        auto make_stand = [&](uint32_t af, int tw) -> StandPick {
            if (tw != NONE) return { tw, 0u };
            // Avoid ducking/turnbuckle/corner-only anims from accidentally entering standing slots
            if (af && twin_in(af, 232) == NONE && twin_in(af, 233) == NONE && twin_in(af, 234) == NONE) return { NONE, af };
            return {};
        };
        StandPick p1 = make_stand(af352, t352);
        StandPick p2 = make_stand(af353, t353);
        StandPick p3 = make_stand(af358, t358);
        if (!p1.valid()) p1 = p2.valid() ? p2 : p3;
        if (!p2.valid()) p2 = p1.valid() ? p1 : p3;
        if (!p3.valid()) p3 = p2.valid() ? p2 : p1;
        if (!p1.valid()) { p1 = p2 = p3 = { own_carrier, 0u }; }

        auto apply_stand = [&](int slot, const StandPick& pk) {
            if (pk.m != NONE) set_plain(slot, pk.m);
            else if (pk.af) set_lib(slot, pk.af, own_carrier);
            else set_plain(slot, own_carrier);
        };
        apply_stand(227, p1);
        apply_stand(228, p2);
        apply_stand(229, p1);
        apply_stand(230, p3);
        apply_stand(235, p3);

        // 231 (Apron Taunt): rl[354]
        const uint32_t af354 = rev_af(354);
        const int m231 = twin_in(af354, 231);
        if (m231 != NONE) set_plain(231, m231);
        else if (af354) set_lib(231, af354, 11090);
        else set_plain(231, 11090);

        // 232 (Ducking Taunt): rl[355]
        const uint32_t af355 = rev_af(355);
        const int m232 = twin_in(af355, 232);
        if (m232 != NONE) set_plain(232, m232);
        else if (af355) set_lib(232, af355, 11240);
        else set_plain(232, 11240);

        // 233 (Corner Taunt): rl[356]
        const uint32_t af356 = rev_af(356);
        const int m233 = twin_in(af356, 233);
        if (m233 != NONE) set_plain(233, m233);
        else if (af356) set_lib(233, af356, 11310);
        else set_plain(233, 11310);

        // 234 (Turnbuckle Taunt): rl[357]
        const uint32_t af357 = rev_af(357);
        const int m234 = twin_in(af357, 234);
        if (m234 != NONE) set_plain(234, m234);
        else if (af357) set_lib(234, af357, 11440);
        else set_plain(234, 11440);
    }

    // Format >= 11: resolve verified Revenge slot-map corrections directly from Revenge's ROM list + records:
    //   72 -> code 60 (stolen front special), 75/76 -> code 62 (back weak 3/4), 119/124 -> codes 101/106 (front TB step 1),
    //   128 -> code 110 else 105 (front TB special), 130..137 -> codes 111..118 (back TB weak/strong + step 1s),
    //   153 -> code 132 (Test of Strength), 156 -> code 198 & 158 -> code 202 (ground face-down specials),
    //   222 -> code 185 (Pin save Kick/Stomp).
    void resolve_rev_slot_fixes(std::vector<JSlot>& js, int rev_file, const Bytes& rev_recs, bool full_lib_pass) {
        const std::vector<int> rl = revlist(rev_file);
        auto nm_pair_matches = [&](int m, const Bytes& ba, const Bytes& bd) -> bool {
            if (m <= 0 || m >= (int)NM1.size() || NM1[m] <= 0) return false;
            const Bytes* na = N->get((uint32_t)NM1[m] + 0x3322u);
            const Bytes* nd = N->get((uint32_t)NM1[m] + 0x3323u);
            if (!na || na->size() <= 8 || !nd || nd->size() <= 8) return false;
            return (na->size() - 1 == ba.size() && std::memcmp(na->data() + 1, ba.data(), ba.size()) == 0) &&
                   (nd->size() - 1 == bd.size() && std::memcmp(nd->data() + 1, bd.data(), bd.size()) == 0);
        };
        auto apply_pair = [&](int slot, int rev_code, int parent_slot, bool set_special, int copy_flags_from, bool keep_flags = false) -> bool {
            if (rev_code < 0 || rev_code + 1 >= (int)t.size()) return false;
            const int j = t[rev_code];
            if (j < 0 || j + 1 >= (int)rl.size() || !rl[j] || !rl[j + 1]) return false;
            const uint32_t fa = (uint32_t)rl[j] + 0x110Bu, fd = (uint32_t)rl[j + 1] + 0x110Bu;
            const Bytes* da = RV->get(fa);
            const Bytes* dd = RV->get(fd);
            if (!da || da->size() <= 8 || !dd || dd->size() <= 8) return false;
            Bytes ba(da->begin() + 1, da->end()), bd(dd->begin() + 1, dd->end());
            const RevMoveKind rk = rev_kind_of(rev_recs, rev_code);

            auto set_flags = [&]() {
                if (copy_flags_from >= 0 && copy_flags_from < (int)js.size()) {
                    js[slot].f2 = js[copy_flags_from].f2;
                    js[slot].f3 = js[copy_flags_from].f3;
                    js[slot].f4 = js[copy_flags_from].f4;
                } else if (set_special) {
                    js[slot].f2 = 0; js[slot].f3 = 0; js[slot].f4 = 1;
                } else if (parent_slot < 0 && !keep_flags) {
                    js[slot].f2 = 0; js[slot].f3 = 0; js[slot].f4 = 0;
                }
            };

            if (parent_slot < 0) {
                int twin = NONE;
                if (auto ps = pool.find(slot); ps != pool.end()) {
                    for (int m : ps->second) {
                        if (CAN.count(slot) && !in_can(slot, m)) continue;
                        if (nm_kind_of(m) == rk && nm_pair_matches(m, ba, bd)) { twin = m; break; }
                    }
                    if (twin == NONE) {
                        for (int m : ps->second) {
                            if (CAN.count(slot) && !in_can(slot, m)) continue;
                            if (nm_pair_matches(m, ba, bd)) { twin = m; break; }
                        }
                    }
                }
                if (twin != NONE) {
                    js[slot].id.clear();
                    js[slot].m = twin;
                    set_flags();
                    return true;
                }
            } else {
                const int pm = played_on(js[parent_slot]);
                if (pm != NONE && nm_pair_matches(pm + 2, ba, bd)) {
                    js[slot].id.clear();
                    js[slot].m = 0;
                    return true;
                }
            }

            std::string lib_id;
            const auto key = std::make_pair(ba, bd);
            if (rk == MK_END) {
                // Non-hold moves MUST resolve to a hold-less (block == 0xFFFFFFFF) entry only.
                if (auto it = movelib_pairs.find(key); it != movelib_pairs.end()) lib_id = it->second;
            } else {
                // Hold/Pin/Carry moves MUST resolve to a continuation-bearing (~xxxx, block != 0xFFFFFFFF) entry!
                // First try matching the exact 8-file continuation animation from Revenge's list (rl[j+2]),
                // then fall back to the pair's continuation entry — NEVER a hold-less entry!
                if (j + 2 < (int)rl.size() && rl[j + 2]) {
                    if (const Bytes* dc = RV->get((uint32_t)rl[j + 2] + 0x110Bu); dc && dc->size() > 8) {
                        Bytes bc(dc->begin() + 1, dc->end());
                        if (auto it = movelib_pairs_cont_exact.find(std::make_tuple(ba, bd, bc));
                            it != movelib_pairs_cont_exact.end()) {
                            lib_id = it->second;
                        }
                    }
                }
                if (lib_id.empty()) {
                    if (auto it = movelib_pairs_cont.find(key); it != movelib_pairs_cont.end()) lib_id = it->second;
                }
            }
            if (lib_id.empty()) return false;

            int carrier = NONE;
            if (parent_slot < 0) {
                const int cur = played_on(js[slot]);
                auto ok_base = [&](int m) {
                    if (m <= 0 || m == 0xFFFF) return false;
                    if (CAN.count(slot) && !in_can(slot, m)) return false;
                    if (rk == MK_END && m >= 960 && m < 970) return false;
                    return nm_kind_of(m) == rk;
                };
                if (cur != NONE && ok_base(cur)) carrier = cur;
                if (carrier == NONE) {
                    if (auto ps = pool.find(slot); ps != pool.end()) {
                        for (int m : ps->second) if (ok_base(m)) { carrier = m; break; }
                        if (carrier == NONE && rk == MK_END && in_can(slot, CARRIER)) carrier = CARRIER;
                        if (carrier == NONE && rk == MK_END) {
                            for (int m : ps->second) {
                                if ((!CAN.count(slot) || in_can(slot, m)) && nm_kind_of(m) == MK_END) { carrier = m; break; }
                            }
                        }
                    }
                }
                if (carrier == NONE) return false;
                js[slot].id = strf("%s@%d", lib_id.c_str(), carrier);
                js[slot].m = carrier;
                set_flags();
                return true;
            } else {
                const int pm = played_on(js[parent_slot]);
                auto ok_step = [&](int s_m) {
                    return s_m > 0 && s_m < (int)NM1.size() && NM1[s_m] > 0 && nm_kind_of(s_m) == rk;
                };
                if (pm != NONE && ok_step(pm + 2)) carrier = pm + 2;
                if (carrier == NONE) {
                    if (auto ps = pool.find(parent_slot); ps != pool.end()) {
                        for (int b : ps->second) if (ok_step(b + 2)) { carrier = b + 2; break; }
                    }
                }
                // Never assign PIN carrier 3742 (flags=0x402300) to an MK_END derived step!
                if (carrier == NONE) carrier = (rk == MK_PIN) ? 3742 : 4182;
                if (!ok_step(carrier)) return false;
                js[slot].id = strf("%s@%d", lib_id.c_str(), carrier);
                js[slot].m = 0;
                return true;
            }
        };

        if (full_lib_pass) {
            // Built-in Revenge ports (no static library_ids.json entry): resolve all base + derived Revenge
            // pair slots directly from RV against exact No Mercy twins or movelib_revenge.bin!
            static const std::set<int> kExplicit = {
                72, 75, 76, 119, 124, 128, 130, 131, 132, 133, 134, 135, 136, 137, 153, 156, 158, 222
            };
            for (const auto& [s, q] : pos) {
                if (is_taunt(s) || derived_entries.count(s) || kExplicit.count(s)) continue;
                // Preserve c58 -> c200 ground chain (Sting / Bret Hart Scorpion Death Drop -> Sharpshooter)
                if (s == 70 && js[70].id == "revenge:slam_sharpshooter@1880") continue;
                const int c = rev_code_for_slot(s);
                if (c < 0 || c + 1 >= (int)t.size() || t[c + 1] - t[c] < 2) continue;
                if (s >= 5 && s <= 60 && (s % 5) == 0 && is_rev_combo_strike(rev_recs, c)) continue;
                if (s == 35 && pos.count(45) && pos[35] == pos[45]) continue;
                const bool is_spec_ground = (s == 155 || s == 157);
                apply_pair(s, c, -1, is_spec_ground, -1, !is_spec_ground);
            }
            for (const auto& [e_head, kids] : groups) {
                if (e_head == 118 || e_head == 123 || e_head == 130 || e_head == 132 || e_head == 134 || e_head == 136) continue;
                const int c = rev_code_for_slot(e_head);
                if (c < 0 || (e_head >= 5 && e_head <= 60 && is_rev_combo_strike(rev_recs, c))) continue;
                if (e_head == 35 && pos.count(45) && pos[35] == pos[45]) continue;
                for (size_t k = 0; k < kids.size(); k++) {
                    const int d = kids[k];
                    if (kExplicit.count(d)) continue;
                    const int dc = c + (int)k + 1;
                    if (dc < 0 || dc + 1 >= (int)t.size() || t[dc + 1] - t[dc] < 2) continue;
                    apply_pair(d, dc, e_head, false, -1, true);
                }
            }
        }

        apply_pair(72, 60, -1, false, 70);
        apply_pair(75, 62, -1, false, -1);
        apply_pair(76, 62, -1, false, -1);
        apply_pair(119, 101, 118, false, -1);
        apply_pair(124, 106, 123, false, -1);
        if (!apply_pair(128, 110, -1, true, -1)) apply_pair(128, 105, -1, true, -1);
        apply_pair(130, 111, -1, false, -1);
        apply_pair(131, 112, 130, false, -1);
        apply_pair(132, 113, -1, false, -1);
        apply_pair(133, 114, 132, false, -1);
        apply_pair(134, 115, -1, false, -1);
        apply_pair(135, 116, 134, false, -1);
        apply_pair(136, 117, -1, false, -1);
        apply_pair(137, 118, 136, false, -1);
        apply_pair(153, 132, -1, false, -1);
        apply_pair(156, 198, -1, true, -1);
        apply_pair(158, 202, -1, true, -1);

        // Slot 222 (Pin save): Revenge code 185 (t[185] = 348, 1-person strike)
        if (185 < (int)t.size()) {
            const int j222 = t[185];
            if (j222 >= 0 && j222 < (int)rl.size() && rl[j222]) {
                const auto& h = revh((uint32_t)rl[j222] + 0x110Bu);
                if (h) {
                    if (auto ps = pool.find(222); ps != pool.end()) {
                        for (int m : ps->second) {
                            if (CAN.count(222) && !in_can(222, m)) continue;
                            auto fi = first.find(m);
                            if (fi != first.end() && fi->second && *fi->second == *h) {
                                js[222].id.clear();
                                js[222].m = m;
                                js[222].f2 = 0; js[222].f3 = 0; js[222].f4 = 0;
                                break;
                            }
                        }
                    }
                }
            }
        }
    }

    // ---- fixes2.py win_pose ----------------------------------------------------------------------------------------------
    std::optional<std::pair<std::string, std::string>> win_pose(std::vector<JSlot>& out) {
        JSlot& w = out[235];
        int m = w.id.empty() ? w.m : NONE;
        if (!w.id.empty() && w.id.find('@') != std::string::npos) m = played_on(w);
        auto ts = taunt_slots.find(m);
        if (m == NONE || ts == taunt_slots.end() || ts->second != std::set<int>{ 232 }) return std::nullopt;
        for (int s : { 228, 229, 230 }) {
            JSlot& o = out[s];
            if (!o.id.empty() || (o.m != 0 && o.m != 0xFFFF)) {
                std::string old = slot_text(w);
                w.id = o.id; w.m = o.m;
                return std::make_pair(old, slot_text(o));
            }
        }
        return std::nullopt;
    }

    // ---- fixes2.py band_of / band_abilities ------------------------------------------------------------------------------
    static std::string band_of(std::optional<int> lbs, bool woman) {
        if (woman) return "woman";
        if (!lbs) return "heavy";
        return *lbs < 231 ? "light" : (*lbs >= 400 ? "super" : "heavy");
    }
    std::vector<int> band_abilities(std::optional<int> lbs, bool woman, const std::vector<int>& allies, int rev_file = -1, int fmt = 6) {
        std::string b = band_of(lbs, woman);
        std::vector<int> ab = bands[b]["abilities"].get<std::vector<int>>();
        if (b == "woman") ab[1] = NM_LADY_STANCE;
        if (fmt >= 7 && rev_file >= 0) {
            const Bytes& abf = (*RV)(rev_file);
            if (abf.size() >= 64) {
                const uint16_t w62 = (uint16_t)be16(abf, 62);
                if (w62 & 0x2000u) ab[8] = 1;       // high-flyer jump-over-rope ring entry
                else if (w62 & 0x4000u) ab[8] = 2;  // giant step-over-rope ring entry
                if (!woman && (w62 & 0x0001u)) ab[1] = 2;  // Martial Arts stance
            }
        }
        for (int k = 0; k < 4; k++) ab[31 + k] = k < (int)allies.size() ? allies[k] : 0;
        return ab;
    }
};

RevMoves::RevMoves(Roms& R, const fs::path& ri_data_dir, const fs::path& rev_handler_dir) : p_(std::make_unique<Impl>(R)) {
    p_->init(ri_data_dir, rev_handler_dir);
}
RevMoves::~RevMoves() = default;

// Makes one Revenge wrestler's moveset, and with it his moves as each older
// format of the importer made them, so that folders written by those formats
// can be recognised as the importer's own.
std::optional<RevMovesetPiece> RevMoves::man(const RevManInfo& info) {
    Impl& I = *p_;
    auto li = I.lib_ids.find(info.sid);
    auto out = I.man_with(info, li != I.lib_ids.end() ? &li->second : nullptr, 11);
    // (revdive2, 2026-11-29) and his moves.json as the importer of each older format made it, when that differs (aki_import.py
    // --format n): (revreview) format 3 -- formats 2 and 3 made the same folders -- with library_ids_format3.json's rows laid
    // over the index; format 1 with library_ids_format1.json's over those too
    // (revreview holds and pins, 2026-11-29) format 4 with library_ids_format4.json's rows laid over the index; formats 3 and
    // 1 with those under theirs
    // (stylefb, 2026-11-30) format 5 -- own_slots taking a move of his from any place, no style fallback -- with the index as
    // it is; formats 4, 3 and 1 own_slots the same way
    if (out) {
        std::map<int, std::string> lib = li != I.lib_ids.end() ? li->second : std::map<int, std::string>();
        auto rec_older = [&](int fm, const std::optional<RevMovesetPiece>& o) {
            if (!o) return;
            if (o->moves_json && o->moves_json != out->moves_json) out->older[fm]["moves.json"] = *o->moves_json;
            if (o->moveset && o->moveset != out->moveset) out->older_moveset[fm] = *o->moveset;
        };
        auto o10 = I.man_with(info, li != I.lib_ids.end() ? &lib : nullptr, 10);
        rec_older(10, o10);
        auto o9 = I.man_with(info, li != I.lib_ids.end() ? &lib : nullptr, 9);
        rec_older(9, o9);
        auto o8 = I.man_with(info, li != I.lib_ids.end() ? &lib : nullptr, 8);
        rec_older(8, o8);
        auto o7 = I.man_with(info, li != I.lib_ids.end() ? &lib : nullptr, 7);
        rec_older(7, o7);
        auto o6 = I.man_with(info, li != I.lib_ids.end() ? &lib : nullptr, 6);
        rec_older(6, o6);
        auto o5 = I.man_with(info, li != I.lib_ids.end() ? &lib : nullptr, 5);
        rec_older(5, o5);
        auto l4 = I.lib_ids_f4.find(info.sid);
        if (l4 != I.lib_ids_f4.end()) for (auto& [s, id] : l4->second) lib[s] = id;
        auto o4 = l4 != I.lib_ids_f4.end() ? I.man_with(info, &lib, 5) : o5;
        rec_older(4, o4);
        auto l3 = I.lib_ids_f3.find(info.sid);
        if (l3 != I.lib_ids_f3.end()) for (auto& [s, id] : l3->second) lib[s] = id;
        auto o3 = l3 != I.lib_ids_f3.end() ? I.man_with(info, &lib, 5) : o4;
        rec_older(3, o3);
        auto l1 = I.lib_ids_f1.find(info.sid);
        if (l1 != I.lib_ids_f1.end()) {
            for (auto& [s, id] : l1->second) lib[s] = id;
            auto o1 = I.man_with(info, &lib, 5);
            rec_older(1, o1);
        }
    }
    return out;
}

// Makes one wrestler's moveset under a given format: reads his moveset file,
// maps each of Revenge's slots to a No Mercy slot and move (his own library
// moves where he has them, otherwise a fallback by his style and weight), and
// fills in his abilities and records. Returns nothing for a wrestler with no
// moveset file.
std::optional<RevMovesetPiece> RevMoves::Impl::man_with(const RevManInfo& info, const std::map<int, std::string>* lib, int fmt) {
    Impl& I = *this;
    const RevRecord& e = *info.e;
    if (!e.moveset_file) return std::nullopt;
    int f = *e.moveset_file, ref = info.reference_ordinal;
    bool woman = info.body_type == NM_WOMAN;
    RevMovesetPiece out;
    // ======== aki_import.py revenge --all ========
    std::vector<Slot> slots; std::vector<int> ab;
    I.port_rev_moveset(f, ref, slots, ab, fmt);
    auto [packed, fell] = I.pack_plain(slots, ab, ref);
    (void)fell;                                       // (the report's only: wrestler.json has no "moveset_fallbacks" here)
    std::string moveset = hex_of(packed);
    // moves_json: his slots, the library IDs (library_ids.json), his abilities, the records (--records)
    std::vector<JSlot> js;
    for (auto& s : slots) js.push_back({ "", s.m, s.f2, s.f3, s.f4 });
    size_t n_ids = 0;
    if (lib) { n_ids = lib->size(); for (auto& [s, id] : *lib) if (s >= 0 && s < (int)js.size()) js[s].id = id; }
    // (RC-9) Ground chain c58 -> c200 (e.g. Chris Jericho & Dean Malenko): generalized from Revenge's f+1 link byte
    const Bytes& rev_recs = (*I.RV)(f + 1);
    if (24 * 58 + 16 <= rev_recs.size() && (be32(rev_recs, 24 * 58 + 12) & 0xFF) == 200 &&
        js[70].id.empty() && js[70].m == 1880)
        js[70].id = "revenge:slam_sharpshooter@1880";
    std::set<int> cleared_slots;
    if (fmt >= 7) {
        const auto& rslots = I.van_unpacked(ref).first;
        // Top-rope lying special (slot 262) when Revenge's special dive is a library move (e.g. Ultimo Dragon 1bc5_1bc6,
        // Han Zo Mon / AKI Man 1be3_1be4): copy the matching library ID from slot 261 or 264 and mark f4 = 1.
        const Bytes& abf = (*I.RV)(f);
        if (abf.size() >= 64 && (be32(abf, 56) & 0x00040000u) && js[262].id.empty() && js[262].m == 0) {
            const std::vector<int> rl = I.revlist(f);
            const int v215 = rl[I.t[215]];
            if (v215) {
                if (I.pos.count(261) && v215 == rl[I.pos[261]] && !js[261].id.empty()) { js[262].id = js[261].id; js[262].f4 = 1; }
                else if (I.pos.count(264) && v215 == rl[I.pos[264]] && !js[264].id.empty()) { js[262].id = js[264].id; js[262].f4 = 1; }
            }
        }
        // Format >= 8: reject Revenge's 5-hit Standing Striking Combination records (b0 == 0x1F, e.g. Ultimo Dragon,
        // AKI Man, Glacier, Han Zo Mon, Kanyon, Kim Chee, Shogun, Yugi Nagata) from front grapple slots 5..64 so
        // own_slots / style fallback assigns real grapple throws instead of standing strikes with whiff/parry continuations.
        if (fmt >= 8) {
            for (int s = 5; s <= 60; s += 5) {
                if (!is_rev_combo_strike(rev_recs, I.rev_code_for_slot(s))) continue;
                js[s].id.clear();
                js[s].m = rslots[s].m;
                cleared_slots.insert(s);
                for (int k = 1; k <= 4; k++) {
                    js[s + k].id.clear();
                    js[s + k].m = 0;
                    cleared_slots.insert(s + k);
                }
            }
        }
        // Fix duplicate pos[35] == pos[45] on 0x1F Striking Combination wrestlers (slot 35 = Strong Up+A grapple,
        // slot 45 = Strong B grapple strike): compare base library ID (before '@') and clear slot 35 + derived 36..39
        // so own_slots assigns a distinct grapple throw with no orphaned combo continuations.
        auto base_id = [](const std::string& s) -> std::string {
            size_t a = s.find('@');
            return a == std::string::npos ? s : s.substr(0, a);
        };
        if (I.pos.count(35) && I.pos.count(45) && I.pos[35] == I.pos[45] &&
            !js[35].id.empty() && base_id(js[35].id) == base_id(js[45].id)) {
            js[35].id.clear();
            js[35].m = rslots[35].m;
            cleared_slots.insert(35);
            for (int k = 1; k <= 4; k++) {
                js[35 + k].id.clear();
                js[35 + k].m = 0;
                cleared_slots.insert(35 + k);
            }
        }
        // Enforce CAN[s] on every slot's library carrier "@<on>" (and derived front-grapple standing-strike leaks)
        // so standing strikes (4750..7299 / 16200..16219) never leak into front grapple slots (25..64 in fmt 7, 5..64 in fmt 8+).
        const int derived_guard_lo = (fmt >= 8) ? 5 : 25;
        auto rewrite_carrier = [](std::string& id, int new_on) {
            size_t a = id.find('@');
            if (a != std::string::npos) id = id.substr(0, a) + "@" + std::to_string(new_on);
        };
        for (int s = 0; s < (int)js.size(); s++) {
            if (js[s].id.empty()) continue;
            const int on = played_on(js[s]);
            if (on == NONE) continue;
            if (I.CAN.count(s) && !I.in_can(s, on)) {
                int repl = NONE;
                if (I.in_can(s, CARRIER)) repl = CARRIER;
                else if (rslots[s].m != 0 && rslots[s].m != 0xFFFF && I.in_can(s, rslots[s].m)) repl = rslots[s].m;
                else {
                    for (int cand : I.CAN[s]) if (cand != 0 && cand != 0xFFFF) { repl = cand; break; }
                }
                if (repl != NONE) rewrite_carrier(js[s].id, repl);
            } else if (I.derived_entries.count(s) && s >= derived_guard_lo && s <= 64 &&
                       ((on >= 4750 && on <= 7299) || (on >= 16200 && on <= 16219))) {
                const int step_off = s % 5;
                if (step_off >= 1 && step_off <= 3) rewrite_carrier(js[s].id, 410 + 2 * step_off);
                else if (fmt >= 8 && step_off == 4) { js[s].id.clear(); js[s].m = 0; cleared_slots.insert(s); }
            }
        }
    }
    std::string about = strf(MOVES_ABOUT, (int)n_ids);
    std::vector<int> abil = ab;
    std::optional<ojson> records;
    auto rr = I.rec_from_rom.find(info.sid);
    if (rr != I.rec_from_rom.end()) {
        ojson r = ojson::object();
        for (auto& [slot, rec] : rr->second.items()) {
            try {
                if (cleared_slots.count(std::stoi(slot))) continue;
            } catch (...) {}
            if (!r.contains(slot)) r[slot] = rec;
        }
        if (!r.empty()) records = r;
    }
    // (stylefb) his style group and weight band (aki_import.py style_of)
    const Impl::Group group = Impl::style_group(e.code, woman);
    const std::string band = Impl::band_of(e.weight ? std::optional<int>(*e.weight + 100) : std::nullopt, woman);
    auto own_about = [](const Impl::OwnResult& r) {       // (aki_import.py own_about)
        std::string t = strf(OWN_ABOUT, r.changed, r.left);
        if (r.style || r.common || r.generic) t += strf(STYLE_ABOUT, r.style, r.common, r.generic);
        return t;
    };
    Impl::OwnResult own = I.own_slots(js, f, ref, fmt, group, band, info.population);
    if (fmt >= 10) I.resolve_rev_taunts(js, f, woman, fmt);
    // (RC-10) slot 246: when Revenge's code 198 is SUB and the fallback picked a non-SUB move (e.g. 12060 PIN), use a SUB move of pool[246]
    if (js[246].id.empty() && I.pos.count(246)) {
        int j246 = I.pos[246], c246 = -1;
        for (int i = 0; i < 239; i++) if (I.t[i] <= j246) c246 = i;
        if (c246 >= 0 && j246 == I.t[c246] && rev_kind_of(rev_recs, c246) == MK_SUB && I.nm_kind_of(js[246].m) != MK_SUB) {
            auto ps = I.pool.find(246);
            if (ps != I.pool.end()) {
                for (int cand : ps->second) if (I.nm_kind_of(cand) == MK_SUB) { js[246].m = cand; break; }
            }
        }
    }
    int n_slams = I.no_struggle(js, f, fmt);
    about += own_about(own) + (n_slams ? strf(SLAM_ABOUT, n_slams) : std::string());
    if (auto wp = I.win_pose(js)) out.win_pose = strf(WIN_WHY, wp->first.c_str(), wp->second.c_str());
    std::optional<int> lbs = e.weight ? std::optional<int>(*e.weight + 100) : std::nullopt;
    std::vector<int> ab2 = I.band_abilities(lbs, woman, std::vector<int>(ab.begin() + 31, ab.begin() + 35), f, fmt);
    moveset = I.repack_abilities(moveset, ab2); abil = ab2;
    out.abilities = strf(ABIL_WHY, Impl::band_of(lbs, woman).c_str());
    // ======== aki_import.py revenge --refresh (his folder's moves.json and wrestler.json read back) ========
    int bid = I.ord_id(ref);                           // (his "based_on": "0x%04X" of his reference's game number)
    int ref2 = bid == 0x0004 ? 4 : (bid == 0x0702 ? 51 : 1);
    Impl::OwnResult own2 = I.own_slots(js, f, ref2, fmt, group, band, info.population);
    int n_slams2 = I.no_struggle(js, f);
    if (own2.changed || own2.style || own2.common || own2.generic || n_slams2 || about.find("; 2026-11-14:") == std::string::npos)
        about = about.substr(0, about.find("; 2026-11-14:")) + own_about(own2) + (n_slams2 ? strf(SLAM_ABOUT, n_slams2) : std::string());
    if (auto wp = I.win_pose(js)) out.win_pose = strf(WIN_WHY, wp->first.c_str(), wp->second.c_str());
    {
        // the folder's weight: a woman's / a non-wrestler's No Mercy code, else his Revenge weight (lbs - 100)
        int weight = woman ? NM_WOMAN_WEIGHT : (!e.weight ? NM_STAFF_WEIGHT : *e.weight);
        auto c = NM_CODE_LBS.find(weight);
        std::optional<int> elbs = c != NM_CODE_LBS.end() ? c->second : std::min(weight, 499) + 100;
        Bytes b = from_hex(moveset);
        std::vector<int> old = I.nm_unpack(b.data(), b.data() + 0xB8).second;
        std::vector<int> ab3 = I.band_abilities(elbs, woman, std::vector<int>(old.begin() + 31, old.begin() + 35), f, fmt);
        if (ab3 != old) {
            moveset = I.repack_abilities(moveset, ab3);
            if (!abil.empty()) abil = ab3;
            out.abilities = strf(ABIL_WHY, Impl::band_of(elbs, woman).c_str());
        }
    }
    if (fmt >= 11) I.resolve_rev_slot_fixes(js, f, rev_recs, lib == nullptr);
    // Invariant guard (Round 8 Item #3): ensure no library move with a continuation block is played on an MK_END carrier
    // (e.g. Juventud Guerrera revenge:15f8_15f9@2550 -> PIN carrier 2890), and no hold-less library move is played on a 0x1E00 carrier!
    for (int s = 0; s < (int)js.size(); s++) {
        if (js[s].id.empty()) continue;
        const size_t at_pos = js[s].id.find('@');
        if (at_pos == std::string::npos) continue;
        const std::string base_id = js[s].id.substr(0, at_pos);
        if (base_id == "revenge:slam_sharpshooter") continue;
        const int cur_c = played_on(js[s]);
        if (cur_c == NONE) continue;
        const bool has_c = (I.movelib_has_cont.count(base_id) > 0);
        const RevMoveKind ck = I.nm_kind_of(cur_c);
        if (has_c && ck == MK_END) {
            int fix_c = NONE;
            if (base_id == "revenge:15f8_15f9") fix_c = 2890;
            if (fix_c == NONE) {
                if (auto ps = I.pool.find(s); ps != I.pool.end()) {
                    for (int m : ps->second) {
                        if ((!I.CAN.count(s) || I.in_can(s, m)) && I.nm_kind_of(m) != MK_END) { fix_c = m; break; }
                    }
                }
            }
            if (fix_c != NONE) {
                js[s].id = strf("%s@%d", base_id.c_str(), fix_c);
                js[s].m = fix_c;
            }
        }
    }
    if (fmt >= 10) {
        // Ensure packed fallback moveset in wrestler.json also holds the clean resolved taunts (and fmt >= 11 slot fixes)
        Bytes b = from_hex(moveset);
        auto un = I.nm_unpack(b.data(), b.data() + 0xB8);
        for (int s = 224; s < 236; s++) {
            const int m = played_on(js[s]);
            if (m != NONE && m != 0 && m != 0xFFFF && I.taunt_f68[s].count(m)) {
                un.first[s] = { m, js[s].f2, js[s].f3, js[s].f4 };
            }
        }
        if (fmt >= 11) {
            for (int s : { 72, 75, 76, 128, 130, 132, 134, 136, 153, 156, 158, 222 }) {
                const int m = played_on(js[s]);
                if (m != NONE && m != 0 && m != 0xFFFF && (!I.CAN.count(s) || I.in_can(s, m))) {
                    un.first[s] = { m, js[s].f2, js[s].f3, js[s].f4 };
                }
            }
        }
        moveset = hex_of(I.pack_plain(un.first, un.second, ref).first);
    }
    // moves.json as the refresh writes it (json.dump: one line)
    ojson j = ojson::object();
    j["about"] = about;
    ojson sl = ojson::array();
    for (auto& s : js) {
        ojson a = ojson::array();
        if (s.id.empty()) a.push_back(s.m); else a.push_back(s.id);
        a.push_back(s.f2); a.push_back(s.f3); a.push_back(s.f4);
        sl.push_back(a);
    }
    j["slots"] = sl;
    j["abilities"] = abil;
    if (records) j["records"] = *records;
    out.moves_json = py_dumps(j);
    out.moveset = moveset;
    return out;
}

}  // namespace ri
