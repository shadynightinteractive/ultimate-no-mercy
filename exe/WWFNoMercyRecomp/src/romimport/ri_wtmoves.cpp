// ri_wtmoves.cpp (worldtour, 2026-12-01): World Tour's men's movesets and their library (ri_wtmoves.h) -- tools\romimport\
// wtmoves.py line for line.
#include "ri_wtmoves.h"
#include "ri_images.h"
#include "ri_mips.h"
#include "ri_models.h"
#include "ri_movelib.h"
#include "ri_vpw2import.h"
#include "ri_wtimport.h"
#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <unordered_map>

namespace ri {

namespace {

constexpr uint32_t BUF_M = 0x80780000, BUF_P = 0x80780100, BUF_S = 0x80781000, BUF_A = 0x80782000;
constexpr uint32_t VAN_UNPACK = 0x80005EFC, VAN_PACK = 0x80005EC0;
constexpr long START_FITS = 8000;                    // (gen/revanims.py rev_block's bound: fixes2.py)
constexpr int NM_LADY_STANCE = 4;
constexpr int STRUGGLE_FROM = 960, STRUGGLE_TO = 970;   // (fixes2.py no_struggle: No Mercy's slam a man struggles through, its steps)
constexpr int CARRIER = 16250;                         // (fixes2.py no_struggle: No Mercy's Back Body Flip, a slam that ends)
constexpr uint32_t GOES_ON = 0x1E00;                   // (wtmoves.py: a move record's word +0x20 & 0x1E00 -- it goes on)
constexpr long HOLD_FIT = 8000;                        // (gen/revanims.py hold_end's bound)
// (wtmoves.py: a carry -- World Tour's slot record & 0x3000, with 0x2000 to a corner, its block's 4 files; No Mercy's move record
//  & 0x1800, 0x1000 to a corner, carry_kind)
constexpr uint32_t WT_CARRY = 0x3000, WT_CORNER = 0x2000, NM_ROPE = 0x800, NM_CORNER = 0x1000;
constexpr int CARRY_FILES = 4;
constexpr uint32_t DUMMY_BIT = 0x80000000u;
enum MoveKind { MK_END = 0, MK_PIN = 1, MK_SUB = 2, MK_HOLD = 3, MK_CARRY_ROPE = 4, MK_CARRY_CORNER = 5 };
// Which kind of carry a move's flags say it is: to the corner, to the ropes,
// or neither.
uint32_t carry_kind(uint32_t fl) { return (fl & NM_CORNER) ? NM_CORNER : (fl & NM_ROPE) ? NM_ROPE : 0; }
constexpr size_t KEY = 0x62;                           // (an animation's key, after its 4-byte header)
constexpr const char* ENDS_ABOUT =
    "; %d slots played on another No Mercy move of the slot's lists so the move ends as his %s move does: his "
    "hold on a move whose continuation starts where his hold's loop starts, a move that ends on the move that ends "
    "nearest it by pose -- Revenge's rule (mod NOTES.md: a made-over move's continuation and its ending stand-in)";
// wtmoves.py keys: an animation's keys (pointers into its bytes), KEY bytes each
std::vector<const uint8_t*> keys_of(const Bytes& d) {
    std::vector<const uint8_t*> k;
    for (size_t i = 0; d.size() >= 4 && i < (d.size() - 4) / KEY; i++) k.push_back(d.data() + 4 + KEY * i);
    return k;
}
constexpr const char* SLAM_ABOUT =
    "; %d strong grapple slots that had No Mercy's 960, the slam a man struggles through, play his own %s "
    "pair there on the Back Body Flip (16250), a slam that ends, and their variants on its own (16252, 16254) -- "
    "Revenge's rule (fixes2.no_struggle)";
constexpr int NONE = INT_MIN;
enum Group { MAN, WOMAN, STAFF };

struct Slot { int m, f2, f3, f4; bool operator==(const Slot& o) const { return m == o.m && f2 == o.f2 && f3 == o.f3 && f4 == o.f4; } };
// Whether a slot is one of the taunts.
bool is_taunt(int s) { return s >= 224 && s < 236; }
// A wrestler's weight band for choosing fallback moves: woman, light (under
// 231 lbs), super (400 and over) or heavy (also when the weight isn't known).
std::string band_of(std::optional<int> lbs, bool woman) {
    if (woman) return "woman";
    if (!lbs) return "heavy";
    return *lbs < 231 ? "light" : (*lbs >= 400 ? "super" : "heavy");
}
// Bytes as lower-case hexadecimal text.
std::string hex_of(const Bytes& b) {
    static const char* H = "0123456789abcdef";
    std::string s; for (uint8_t c : b) { s += H[c >> 4]; s += H[c & 15]; }
    return s;
}
// Reads a JSON file, keeping the order of its keys.
ojson read_json(const fs::path& p) { Bytes t = read_file(p); return ojson::parse(std::string(t.begin(), t.end())); }
// A number from a JSON value that is either a number or a hexadecimal string.
uint32_t numv(const ojson& v) { return v.is_string() ? (uint32_t)std::stoul(v.get<std::string>(), nullptr, 16) : v.get<uint32_t>(); }
// How far apart two key frames are: the sum of the absolute differences of
// their bytes.
long key_dist(const uint8_t* a, const uint8_t* b, size_t n) { long s = 0; for (size_t i = 0; i < n; i++) s += std::abs((int)a[i] - (int)b[i]); return s; }

// ---- wtmoves.py NoMercy: No Mercy at its select screen (ROM-only image) ---------------------------------------------------
struct NoMercy {
    const RomFiles* N = nullptr;
    std::unique_ptr<Emu> E;
    std::map<int, std::set<int>> CAN, lists, pool;
    std::vector<Bytes> sets;
    std::map<int, std::pair<std::vector<Slot>, std::vector<int>>> cache;
    std::vector<int> NM1;
    std::vector<std::array<int, 3>> derived;
    std::set<int> derived_entries;
    std::map<int, std::array<int, 3>> derived_parent;
    bool abk_made = false;
    std::vector<int> abk[6];
    std::map<int, std::set<int>> taunt_slots;
    std::map<uint32_t, std::optional<Bytes>> bodies;
    std::vector<int> stage_taunts, walks, ring_taunts;
    std::set<int> stage_taunt_set, walk_set, ring_taunt_set;
    std::map<Bytes, int> stage_by_body, ring_by_body;
    std::map<int, std::set<int>> taunt_f68;
    std::map<Bytes, std::vector<int>> taunt_by_body;
    int walk_man = 0, walk_woman = 0;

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

    NoMercy(Roms& R, const fs::path& maps) {
        N = R.files("nomercy");
        auto nrom = R.rom("nomercy");
        Bytes img = make_image("van_sel", maps, R);
        put_be32(&img[0x5EFC], 0x27BDFFE0); put_be32(&img[0x5F00], 0xAFB00010);
        E = std::make_unique<Emu>(img);
        std::vector<std::pair<int, std::vector<int>>> layout;
        for (uint32_t p = E->r32(0x800442DC); sx16(E->r16(p)) != -1; p += 10) {
            std::vector<int> cs; for (int i = 0; i < 4; i++) cs.push_back(sx16(E->r16(p + 2 + 2 * i)));
            layout.push_back({ sx16(E->r16(p)), cs });
        }
        int ncat = 0; for (auto& [s, cs] : layout) for (int c : cs) ncat = std::max(ncat, c + 1);
        std::vector<std::vector<int>> vals;
        for (int c = 0; c < ncat; c++) {
            int w = sx16(E->r16(0x800442E4 + 2 * c)); uint32_t tb = E->r32(0x80045500 + 4 * c);
            std::vector<int> v; for (int k = 0; k < (1 << w); k++) v.push_back(E->r16(tb + 2 * k));
            vals.push_back(v);
        }
        for (auto& [s, cs] : layout) {
            auto& S = CAN[s]; auto& L = lists[s];
            for (int c : cs) { S.insert(vals[c].begin(), vals[c].end()); if (c != 0) L.insert(c); }
        }
        uint32_t vm = E->r32(0x80047E94);
        for (int o = 0; o < 84; o++) sets.push_back(o == 14 ? Bytes() : E->rbytes(vm + o * 0xD8, 0xD8));
        const Bytes& f1 = (*N)(0x1F0);
        for (size_t o = 0; o + 1 < f1.size(); o += 2) NM1.push_back(sx16(be16(f1, o)));
        for (int s = 0; s < 292; s++) {
            std::set<int> p;
            if (CAN.count(s)) { for (int v : CAN[s]) if (v != 0 && v != 0xFFFF) p.insert(v); }
            else for (int o = 0; o < 84; o++) {
                if (sets[o].empty()) continue;
                int v = unpacked(o).first[s].m;
                if (v != 0 && v != 0xFFFF) p.insert(v);
            }
            pool[s] = p;
        }
        // Seed MU_FIXED ground submission counter slots (237, 241, 243) from file 0x68
        // so 1997-engine ground counters (WT/VPW64 codes 160, 164, 165) can bind to their
        // authentic No Mercy carriers (11720, 11950, 11960) via moves.json overrides.
        {
            static const std::pair<int, int> kFixedGroundCounters[] = { { 237, 82 }, { 241, 86 }, { 243, 87 } };
            for (const auto& [fs, lidx] : kFixedGroundCounters) {
                auto lst = f68_list(lidx);
                if (lst.size() > 1 && lst[1] != 0 && lst[1] != 0xFFFF) pool[fs].insert(lst[1]);
            }
        }
        Bytes start;
        for (int e : { 5, 10, 15 }) for (int x : { e, -4, 2 }) { start.push_back((uint8_t)((x >> 8) & 0xFF)); start.push_back((uint8_t)(x & 0xFF)); }
        auto it = std::search(nrom->begin(), nrom->end(), start.begin(), start.end());
        if (it == nrom->end()) fail("wtmoves: the derived entries' table isn't in the No Mercy ROM");
        for (size_t a = it - nrom->begin();; a += 6) {
            int e = sx16(be16(*nrom, a)), to = sx16(be16(*nrom, a + 2)), st = sx16(be16(*nrom, a + 4));
            if (e == -1) break;
            if (to <= 0) derived.push_back({ e, std::max(1, -to), st });
        }
        for (auto& [e, n, st] : derived) for (int k = 1; k <= n; k++) { derived_entries.insert(e + k); derived_parent[e + k] = { e, k, st }; }
        for (int o = 0; o < 84; o++) {
            if (sets[o].empty()) continue;
            for (int k = 224; k < 236; k++) { int m = unpacked(o).first[k].m; if (m != 0 && m != 0xFFFF) taunt_slots[m].insert(k); }
        }
        // Exact file 0x68 move lists for entrance slots (read dynamically from ROM; avoids van_sel power-of-2 table overruns)
        std::vector<int> l114_nz;
        for (int m : f68_list(114)) if (m != 0 && m != 0xFFFF) l114_nz.push_back(m);
        if (l114_nz.size() > 1) stage_taunts.assign(l114_nz.begin() + 1, l114_nz.end());
        stage_taunt_set.insert(stage_taunts.begin(), stage_taunts.end());
        for (int m : stage_taunts) if (has_anim(m) && att(m)) stage_by_body.emplace(*att(m), m);
        for (int m : f68_list(122)) if (m != 0 && m != 0xFFFF) walks.push_back(m);
        walk_set.insert(walks.begin(), walks.end());
        if (!walks.empty()) { walk_man = walks.front(); walk_woman = walks.back(); }
        for (int idx : { 115, 73 })
            for (int m : f68_list(idx)) if (m != 0 && m != 0xFFFF) ring_taunt_set.insert(m);
        ring_taunts.assign(ring_taunt_set.begin(), ring_taunt_set.end());
        for (int m : ring_taunts) if (has_anim(m) && att(m)) ring_by_body.emplace(*att(m), m);
        // Exact file 0x68 lists for ALL taunt slots 224..235 (eliminates van_sel (1<<w) power-of-2 overruns
        // across World Tour, VPW64, and VPW2).
        {
            static const std::pair<int, std::vector<int>> kTauntCats[] = {
                { 224, { 114 } }, { 225, { 122 } }, { 226, { 115, 73 } },
                { 227, { 116, 74 } }, { 228, { 116, 74 } }, { 229, { 116, 74 } }, { 230, { 116, 74 } },
                { 231, { 118, 76 } }, { 232, { 119, 77 } }, { 233, { 78 } }, { 234, { 79, 121 } },
                { 235, { 116, 74 } },
            };
            std::set<int> all_tm;
            for (const auto& [ts, cats] : kTauntCats) {
                std::set<int> valid;
                for (int c : cats) {
                    for (int v : f68_list(c)) {
                        if (v == 0 || v == 0xFFFF) continue;
                        if (ts == 224 && v == 12990) continue;
                        valid.insert(v);
                        all_tm.insert(v);
                    }
                }
                taunt_f68[ts] = valid;
                CAN[ts] = valid;
                pool[ts] = valid;
            }
            for (int m : all_tm) {
                if (has_anim(m) && att(m)) taunt_by_body[*att(m)].push_back(m);
            }
        }
    }
    std::pair<std::vector<Slot>, std::vector<int>> unpack(const Bytes& packed) {
        E->wbytes(BUF_M, packed.data(), 0xB8); E->wbytes(BUF_P, packed.data() + 0xB8, 0x20);
        E->wbytes(BUF_S, Bytes(0x800)); E->wbytes(BUF_A, Bytes(0x80));
        E->call(VAN_UNPACK, { BUF_M, BUF_S, BUF_P, BUF_A });
        std::vector<Slot> s; std::vector<int> a;
        for (int i = 0; i < 292; i++) { uint32_t p = BUF_S + 6 * i; s.push_back({ E->r16(p), E->r8(p + 2), E->r8(p + 3), E->r8(p + 4) }); }
        for (int i = 0; i < 55; i++) a.push_back(sx16(E->r16(BUF_A + 2 * i)));
        return { s, a };
    }
    Bytes pack(const std::vector<Slot>& slots, const std::vector<int>& ab) {
        E->wbytes(BUF_S, Bytes(0x800)); E->wbytes(BUF_A, Bytes(0x80)); E->wbytes(BUF_M, Bytes(0xB8)); E->wbytes(BUF_P, Bytes(0x20));
        for (size_t i = 0; i < slots.size(); i++) {
            uint32_t p = BUF_S + 6 * (uint32_t)i;
            E->w16(p, slots[i].m); E->w8(p + 2, slots[i].f2); E->w8(p + 3, slots[i].f3); E->w8(p + 4, slots[i].f4);
        }
        for (size_t i = 0; i < ab.size(); i++) E->w16(BUF_A + 2 * (uint32_t)i, ab[i] & 0xFFFF);
        E->call(VAN_PACK, { BUF_S, BUF_M, BUF_A, BUF_P });
        Bytes o = E->rbytes(BUF_M, 0xB8), p = E->rbytes(BUF_P, 0x20);
        o.insert(o.end(), p.begin(), p.end());
        return o;
    }
    const std::pair<std::vector<Slot>, std::vector<int>>& unpacked(int o) {
        auto it = cache.find(o);
        if (it != cache.end()) return it->second;
        return cache[o] = unpack(sets[o]);
    }
    const std::optional<Bytes>& body(uint32_t f) {
        auto it = bodies.find(f);
        if (it != bodies.end()) return it->second;
        const Bytes* d = N->get(f);
        return bodies[f] = (d && d->size() > 8) ? std::optional<Bytes>(Bytes(d->begin() + 1, d->end())) : std::nullopt;
    }
    bool has_anim(int m) const { return m >= 0 && m < (int)NM1.size() && NM1[m] > 0; }
    // move m's attacker / defender animation past byte 0 (has_anim first)
    const std::optional<Bytes>& att(int m) { return body((uint32_t)(NM1[m] + 0x3322)); }
    const std::optional<Bytes>& def(int m) { return body((uint32_t)(NM1[m] + 0x3323)); }
    bool has_record(int m) const { return m >= 0 && 2 * (size_t)m + 2 <= (*N)(0x1F1).size(); }
    bool pose_slot(int m) {
        int ri = sx16(be16((*N)(0x1F1), 2 * (size_t)m));
        const Bytes& r = (*N)(0x1EF);
        size_t a = 36 * (size_t)ri;
        return (r[a + 0x0D] == 1 && r[a + 0x0E] == 1 && r[a + 0x0F] == 1) || r[a + 0x18] != 0;
    }
    // wtmoves.py flags: move m's record word +0x20; 0 for no record
    uint32_t flags(int m) const {
        if (!has_record(m)) return 0;
        int ri = sx16(be16((*N)(0x1F1), 2 * (size_t)m));
        return ri >= 0 ? be32((*N)(0x1EF), 36 * (size_t)ri + 0x20) : 0;
    }
    // wtmoves.py stage_link: move m's record +4 (s16: the moveset entry it chains into when it ends; 0 for none)
    int stage_link(int m) const {
        if (!has_record(m)) return 0;
        int ri = sx16(be16((*N)(0x1F1), 2 * (size_t)m));
        return ri >= 0 ? sx16(be16((*N)(0x1EF), 36 * (size_t)ri + 4)) : 0;
    }
    MoveKind nm_kind(int m) const {
        uint32_t fl = flags(m);
        if (fl & 0x1000u) return MK_CARRY_CORNER;
        if (fl & 0x0800u) return MK_CARRY_ROPE;
        if (fl & 0x0200u) return MK_PIN;
        if (fl & 0x0400u) return (flags(m + 1) & 0x0080u) ? MK_SUB : MK_HOLD;
        return MK_END;
    }
    bool nm_rope_break(int m) const {
        return (flags(m) & 0x0400u) != 0 && (flags(m + 1) & 0x0100u) != 0;
    }
    const std::vector<int>& all_by_kind(MoveKind k) {
        if (!abk_made) {
            abk_made = true;
            for (int m = 0; m < (int)NM1.size(); m++) {
                if (NM1[m] <= 0 || !has_record(m)) continue;
                MoveKind mk = nm_kind(m);
                std::vector<const uint8_t*> a, d;
                if (mk == MK_END) {
                    if (stage_link(m) == 0 && move_keys(m, a, d)) abk[MK_END].push_back(m);
                } else {
                    if (move_keys(m + 1, a, d)) abk[mk].push_back(m);
                }
            }
        }
        return abk[k];
    }
    // wtmoves.py move_keys: move m's attacker and defender animations' keys (false: none)
    bool move_keys(int m, std::vector<const uint8_t*>& a, std::vector<const uint8_t*>& d) const {
        if (m < 0 || m >= (int)NM1.size() || NM1[m] <= 0) return false;
        const Bytes* fa = N->get((uint32_t)(NM1[m] + 0x3322));
        const Bytes* fd = N->get((uint32_t)(NM1[m] + 0x3323));
        if (!fa || !fd || fa->size() <= 4 + KEY || fd->size() <= 4 + KEY) return false;
        a = keys_of(*fa); d = keys_of(*fd);
        return true;
    }
    long start_dist(int a, int b) {
        uint32_t fa = NM1[a] + 0x3322, fb = NM1[b] + 0x3322;
        return key_dist(&(*N)(fa)[4], &(*N)(fb)[4], 0x62) + key_dist(&(*N)(fa + 1)[4], &(*N)(fb + 1)[4], 0x62);
    }
};

// ---- wtmoves.py Style ---------------------------------------------------------------------------------------------------
struct Style {
    NoMercy& N;
    std::vector<int> roster;
    std::map<int, std::pair<Group, std::string>> rec;
    std::map<int, std::set<int>> holders, at_slot, has;
    std::set<int> U;
    std::map<int, Bytes> first;
    std::map<int, long long> W2, B;
    std::set<int> special;
    std::map<int, std::map<int, int>> caw;
    explicit Style(NoMercy& n) : N(n) {
        for (int o = 1; o < 65; o++) if (!N.sets[o].empty()) roster.push_back(o);
        for (int o : roster) {
            uint32_t p = N.E->r32(0x80047124 + 16 * o);
            int g = N.E->r16(p) >> 8, w = N.E->r16(p + 8);
            int lbs = w == 503 ? 220 : (w == 502 ? 400 : w + 100);
            rec[o] = { (g == 7 || g == 8) ? WOMAN : (g == 9 ? STAFF : MAN), band_of(lbs, false) };
            const auto& sl = N.unpacked(o).first;
            for (int s = 0; s < 292; s++) {
                if (N.derived_entries.count(s)) continue;
                int m = sl[s].m;
                if (m == 0 || m == 0xFFFF) continue;
                holders[m].insert(o); at_slot[s].insert(m);
                if (!is_taunt(s)) { has[o].insert(m); U.insert(m); }
            }
        }
        for (int m : U) if (N.has_anim(m) && N.att(m)) first[m] = *N.att(m);
    }
    std::set<int> feats(const std::set<Bytes>& bodies) const {
        std::set<int> out;
        for (auto& [m, b] : first) if (bodies.count(b)) out.insert(m);
        return out;
    }
    void population(const std::vector<std::set<int>>& men) {
        std::map<int, long long> df;
        for (int o : roster) for (int m : has[o]) df[m]++;
        for (auto& f : men) for (int m : f) df[m]++;
        double n = (double)(roster.size() + men.size());
        for (int m : U) { long long w = (long long)std::floor(1000.0 * std::log(n / (double)df[m]) + 0.5); W2[m] = w * w; }
        for (int o : roster) { long long b = 0; for (int m : has[o]) b += W2[m]; B[o] = b; }
        for (int s = 0; s < 292; s++) {
            if (N.derived_entries.count(s)) continue;
            size_t k = 0; for (int o : roster) k += N.unpacked(o).first[s].f2 != 0;
            if (2 * k > roster.size()) special.insert(s);
        }
        for (int o = 65; o < 83; o++) {
            if (N.sets[o].empty()) continue;
            const auto& sl = N.unpacked(o).first;
            for (int s = 0; s < 292; s++) if (!N.derived_entries.count(s)) caw[s][sl[s].m]++;
        }
    }
    std::vector<int> rank(const std::set<int>& feats, Group group, const std::string& band) {
        struct C { long long A, B; bool band; int o; };
        std::vector<C> cs;
        for (int o : roster) {
            if (rec[o].first != group) continue;
            long long A = 0; for (int m : feats) if (has[o].count(m)) A += W2[m];
            cs.push_back({ A, B[o], rec[o].second == band, o });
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
    bool specific(int o, int s, int m) {
        auto h = holders.find(m);
        return h == holders.end() || h->second.size() <= 1 || N.unpacked(o).first[s].f2 != 0 || special.count(s);
    }
    static int best_of(const std::map<int, int>& n) { int b = NONE, bn = 0; for (auto& [m, k] : n) if (k > bn) { b = m; bn = k; } return b; }
    int common(int s, const std::vector<int>& men) {
        std::map<int, int> n;
        for (int o : men) {
            int m = N.unpacked(o).first[s].m;
            if (m == 0 || m == 0xFFFF || !N.pool[s].count(m) || specific(o, s, m)) continue;
            n[m]++;
        }
        return best_of(n);
    }
    int generic(int s) {
        if (special.count(s)) {
            std::map<int, int> n;
            for (auto& [m, k] : caw[s]) if (m != 0 && m != 0xFFFF && N.pool[s].count(m)) n[m] = k;
            if (!n.empty()) return best_of(n);
        }
        auto ls = N.lists.find(s);
        if (ls == N.lists.end()) return NONE;
        std::map<int, int> n;
        for (auto& [x, lx] : N.lists) {
            bool share = false; for (int c : lx) share = share || ls->second.count(c);
            if (!share) continue;
            for (int o : roster) {
                int m = N.unpacked(o).first[x].m;
                if (m == 0 || m == 0xFFFF || !N.pool[s].count(m) || specific(o, x, m)) continue;
                n[m]++;
            }
        }
        return best_of(n);
    }
};

struct Pair { uint32_t fa, fd; std::vector<uint32_t> cont, fx; MoveKind kind = MK_END; bool rope_break = false; };
struct SlotPick { Pair p; int at = 0; int in_place = 0; };

}  // namespace

// Makes the movesets and move library for a game of AKI's 1997 engine (World
// Tour or VPW64): reads the game's moveset tables and its code-to-list table,
// classifies each move, matches its animations to Revenge's and No Mercy's
// where they are the same, and maps every wrestler's slots onto No Mercy's,
// with fallbacks by style and weight band where there is no match. Returns
// nothing if a needed ROM isn't present; "only" limits the work to the named
// wrestlers.
static std::optional<WtMovesResult> aki97_moves(Roms& R, const std::string& game, const fs::path& gdir, const fs::path& wtdir,
                                                const fs::path& revdir, const fs::path& maps, const std::set<std::string>& only) {
    const RomFiles* WF = R.files(game);
    auto wrom = R.rom(game);
    if (!WF || !R.files("nomercy") || !wrom) return std::nullopt;
    const bool is_vpw64 = game == "vpw64";
    const char* title = is_vpw64 ? "Virtual Pro Wrestling 64" : "World Tour";
    ojson D = read_json(gdir / "moves.json");
    const ojson& w = D[game];
    NoMercy N(R, maps);
    WtAnimConv conv(*N.N, *WF, gdir / "moves.json", game);
    std::map<int, std::pair<int, int>> nm_slots;
    const ojson nmj = read_json(wtdir / "nm_slots.json");
    for (auto& [k, v] : nmj["slots"].items()) nm_slots[std::stoi(k)] = { v[0].get<int>(), v[1].get<int>() };
    ojson bands = read_json(revdir / "nm_band_abilities.json")["bands"];
    // 1997-engine: the moveset table, the code-to-list table
    const int64_t ovl = (int64_t)numv(w["overlay_b_rom"]) - (int64_t)numv(w["overlay_b_ram"]);
    auto o32 = [&](uint32_t a) { return be32(*wrom, (size_t)(ovl + a)); };
    auto o16 = [&](uint32_t a) { return be16(*wrom, (size_t)(ovl + a)); };
    const int nslots = w["slots"].get<int>(), nlist = w["list_entries"].get<int>();
    std::vector<int> t;
    for (int i = 0; i < nslots; i++) t.push_back(sx16(o16(numv(w["code_to_list"]) + 2 * i)));
    t.push_back(nlist);
    auto run = [&](int s) { return t[s + 1] - t[s]; };
    const uint32_t lb = numv(w["list_base"]);
    const uint32_t m_pin = is_vpw64 ? 0x0100u : 0x0400u;
    const uint32_t m_hold = is_vpw64 ? 0x0200u : 0x0800u;
    const uint32_t m_sub = is_vpw64 ? 0x0040u : 0x0100u;
    const uint32_t m_rb = is_vpw64 ? 0x0080u : 0x0200u;
    const uint32_t m_cr = is_vpw64 ? 0x0400u : 0x1000u;
    const uint32_t m_cc = is_vpw64 ? 0x0800u : 0x2000u;
    auto src_kind = [&](uint32_t fl) -> MoveKind {
        if (fl & m_cc) return MK_CARRY_CORNER;
        if (fl & m_cr) return MK_CARRY_ROPE;
        if (fl & m_pin) return MK_PIN;
        if (fl & m_hold) return (fl & m_sub) ? MK_SUB : MK_HOLD;
        return MK_END;
    };
    auto src_rb = [&](uint32_t fl) -> bool { return (fl & m_hold) != 0 && (fl & m_rb) != 0; };
    const int hb = w["hold_block_slot"].get<int>(), rofs = w["records_file_offset"].get<int>(), lofs = w["list_file_offset"].get<int>();
    auto wtf = [&](int v) { return (uint32_t)v + lb; };
    struct Man { WtRecord e; uint32_t f; std::vector<int> L; const Bytes* recs; std::set<Bytes> bodies; };
    std::vector<Man> men;
    const std::vector<WtRecord> ros = is_vpw64 ? vpw64_roster(*wrom, gdir / "aliases.json") : wt_roster(*wrom);
    for (const WtRecord& e : ros) {
        Man m{ e, o16(o32(numv(w["moveset_table"]) + 4 * e.group) + 2 * (e.row - 1)), {}, nullptr, {} };
        const Bytes& l = (*WF)(m.f + lofs);
        for (int i = 0; i < nlist; i++) m.L.push_back(be16(l, 2 * (size_t)i));
        m.recs = &(*WF)(m.f + rofs);
        for (int v : m.L) {
            if (!v) continue;
            const Bytes* d = WF->get(wtf(v));
            if (d && d->size() > 8) m.bodies.insert(Bytes(d->begin() + 1, d->end()));
        }
        men.push_back(std::move(m));
    }
    Style st(N);
    { std::vector<std::set<int>> fs; for (auto& m : men) fs.push_back(st.feats(m.bodies)); st.population(fs); }
    std::map<std::pair<Bytes, Bytes>, std::vector<int>> twin_move;
    for (int m = 0; m < (int)N.NM1.size(); m++) {
        if (!N.has_anim(m)) continue;
        const auto &a = N.att(m), &d = N.def(m);
        if (a && d) twin_move[{ *a, *d }].push_back(m);
    }
    WtMovesResult res;
    std::vector<LibRow> rows;
    std::map<std::tuple<uint32_t, uint32_t, std::vector<uint32_t>, std::vector<uint32_t>>, size_t> row_of;
    std::map<uint32_t, size_t> strike_row_of;
    std::map<uint32_t, int> taunt_anim_role;  // 1-person taunt anim file -> role (0=stand, 1=apron, 2=corner, 3=duck/tb)
    std::set<uint32_t> strike_anims;          // 1-person strike anim files (never pose-flattened like taunts)
    const uint32_t w_anim0 = numv(w["anim_first"]);
    const uint32_t w_rec_bytes = w["anim_record_bytes"].get<uint32_t>();
    const Bytes& w_anim_recs = (*WF)(numv(w["anim_records_file"]));
    const uint32_t w_anim1 = w_anim0 + (uint32_t)(w_anim_recs.size() / w_rec_bytes);
    for (Man& M : men) {
        const WtRecord& e = M.e;
        if (!only.empty() && !only.count(e.sid)) continue;
        const bool woman = e.woman;
        const Group group = woman ? WOMAN : MAN;
        std::optional<int> lbs = e.weight ? std::optional<int>(*e.weight + 100) : std::nullopt;
        const std::string band = band_of(lbs, woman);
        std::vector<int> rank = st.rank(st.feats(M.bodies), group, band);
        if (rank.empty()) fail("wtmoves: no No Mercy man of %s's group", e.sid.c_str());
        const std::vector<Slot> top = N.unpacked(rank[0]).first;
        auto fallback = [&](int s, std::optional<MoveKind> want_kind = std::nullopt) -> std::pair<int, const char*> {
            if (want_kind && !is_taunt(s)) {
                for (int o : rank) {
                    int v = N.unpacked(o).first[s].m;
                    if (v != 0 && v != 0xFFFF && N.pool[s].count(v) && N.nm_kind(v) == *want_kind && !st.specific(o, s, v))
                        return { v, "style" };
                }
                for (int m : N.pool[s]) if (N.nm_kind(m) == *want_kind) return { m, "generic" };
            }
            if (!is_taunt(s)) {
                for (int o : rank) {
                    int v = N.unpacked(o).first[s].m;
                    if (v != 0 && v != 0xFFFF && N.pool[s].count(v) && !st.specific(o, s, v)) return { v, "style" };
                }
            } else {
                std::vector<int> grp; for (int o : st.roster) if (st.rec[o].first == group) grp.push_back(o);
                int v = st.common(s, grp);
                if (v != NONE) return { v, "common" };
            }
            if (!is_taunt(s)) { int v = st.generic(s); if (v != NONE) return { v, "generic" }; }
            return { NONE, nullptr };
        };
        auto slot_want_kind = [&](int s) -> std::optional<MoveKind> {
            auto ns = nm_slots.find(s);
            if (ns == nm_slots.end()) return std::nullopt;
            const uint32_t fl = be32(*M.recs, 24 * (size_t)ns->second.first + 16) >> 8;
            MoveKind k = src_kind(fl);
            return k != MK_END ? std::optional<MoveKind>(k) : std::nullopt;
        };
        auto own_pair = [&](int s) -> std::optional<Pair> {
            auto ns = nm_slots.find(s);
            if (ns == nm_slots.end()) return std::nullopt;
            int ws = ns->second.first, off = ns->second.second;
            int j = t[ws] + off, n = run(ws);
            if (off > 0 && n == 3) return std::nullopt;  // never slice 2nd/3rd actors of a 3-person double team
            if (n < 2 || off + 2 > n || !M.L[j] || !M.L[j + 1]) return std::nullopt;
            Pair p{ wtf(M.L[j]), wtf(M.L[j + 1]), {}, {} };
            if (off == 0) for (int k = j + 2; k < t[ws] + n; k++) { if (!M.L[k]) return std::nullopt; p.fx.push_back(wtf(M.L[k])); }
            uint32_t h = be32(*M.recs, 24 * (size_t)ws + 8) >> 26;
            const uint32_t fl = be32(*M.recs, 24 * (size_t)ws + 16) >> 8;
            p.kind = src_kind(fl);
            p.rope_break = src_rb(fl);
            if (p.kind != MK_END) {        // (RC-1: read block 0 too, never `if (h)`)
                int hs = hb + (int)h;
                if (hs < nslots && run(hs) == 8) {
                    if (p.kind == MK_CARRY_ROPE || p.kind == MK_CARRY_CORNER) {
                        bool all = true;
                        for (int k = 0; all && k < CARRY_FILES; k++) all = M.L[t[hs] + k] != 0;
                        if (all) for (int k = 0; k < CARRY_FILES; k++) p.cont.push_back(wtf(M.L[t[hs] + k]));
                    } else if (p.kind == MK_PIN || p.kind == MK_SUB) {
                        bool all = true;
                        for (int k = 0; all && k < 8; k++) all = M.L[t[hs] + k] != 0;
                        if (all) for (int k = 0; k < 8; k++) p.cont.push_back(wtf(M.L[t[hs] + k]));
                    } else if (p.kind == MK_HOLD) {   // (RC-2: accept 4/6/8-file non-sub hold blocks, 102B dummy for NULLs)
                        bool ok4 = true;
                        for (int k = 0; ok4 && k < 4; k++) ok4 = M.L[t[hs] + k] != 0;
                        if (ok4) for (int k = 0; k < 8; k++) {
                            int v = M.L[t[hs] + k];
                            p.cont.push_back(v ? wtf(v) : (DUMMY_BIT | wtf(M.L[t[hs] + (k & 1)])));
                        }
                    }
                }
                if (p.cont.empty()) { p.kind = MK_END; p.rope_break = false; }
            }
            return p;
        };
        auto own_single = [&](int s) -> int {
            auto ns = nm_slots.find(s);
            if (ns == nm_slots.end()) return NONE;
            int ws = ns->second.first, off = ns->second.second;
            if (run(ws) != 1 || !M.L[t[ws] + off]) return NONE;
            const Bytes* d = WF->get(wtf(M.L[t[ws] + off]));
            if (!d || d->size() <= 8) return NONE;
            Bytes b(d->begin() + 1, d->end());
            const std::set<int>& cands = (s == 226) ? N.ring_taunt_set : N.pool[s];
            for (int m : cands) if (N.has_anim(m) && N.att(m) && *N.att(m) == b) return m;
            return NONE;
        };
        auto own_other = [&](int s, int m0) -> int {
            if (!is_taunt(s) && !N.has_record(m0)) return NONE;
            const bool test = is_taunt(s) || N.pose_slot(m0);
            const std::set<int>& cands = (s == 226) ? N.ring_taunt_set : N.pool[s];
            for (int m : cands) {
                if (!N.has_anim(m) || !N.att(m) || !M.bodies.count(*N.att(m))) continue;
                if (test && !st.at_slot[s].count(m)) {
                    auto h = st.holders.find(m);
                    if (h != st.holders.end() && !h->second.empty()) continue;
                    if (!is_taunt(s)) {
                        long best = START_FITS;
                        for (int x : st.at_slot[s]) if (N.has_anim(x)) best = std::min(best, N.start_dist(m, x));
                        if (best >= START_FITS) continue;
                    }
                }
                return m;
            }
            return NONE;
        };
        auto twin_of = [&](const Pair& p) -> const std::vector<int>* {
            auto it = twin_move.find({ Bytes((*WF)(p.fa).begin() + 1, (*WF)(p.fa).end()), Bytes((*WF)(p.fd).begin() + 1, (*WF)(p.fd).end()) });
            return it == twin_move.end() ? nullptr : &it->second;
        };
        std::vector<Slot> slots = top;
        std::map<int, std::string> why;
        std::map<int, SlotPick> ids;
        struct StrikeLibPick { uint32_t af = 0; int carrier = NONE; int b0 = 0, b1 = 0, b2 = 0, bpa = 0, bpd = 0, rk = 0; };
        std::map<int, StrikeLibPick> strike_lib_picks;
        std::map<int, std::pair<uint32_t, int>> taunt_lib_picks;  // slot 227..235 -> (src_af, carrier)
        std::map<int, int> derived_step_of;
        for (const auto& [e_, n_, st_] : N.derived) derived_step_of[e_] = st_;
        const Bytes& nm_f1f1 = (*N.N)(0x1F1);
        const Bytes& nm_f1ef = (*N.N)(0x1EF);
        for (int s = 0; s < 292; s++) {
            if (N.derived_entries.count(s)) continue;
            if (is_taunt(s)) continue;  // resolved cleanly from the wrestler's own taunt codes 145..153 below
            const int m0 = top[s].m;
            if (auto p = own_pair(s)) {
                const std::vector<int>* cand = twin_of(*p);
                int at = NONE;
                if (cand) {
                    for (int m : *cand) if (N.pool[s].count(m) && N.nm_kind(m) == p->kind) { at = m; break; }
                    if (at == NONE) for (int m : *cand) if (N.pool[s].count(m)) { at = m; break; }
                }
                if (at == NONE) at = fallback(s, p->kind).first;
                if (at != NONE) {
                    ids[s] = { *p, at, 0 }; why[s] = "own";
                    if (N.CAN.count(s) && N.pool[s].count(at)) slots[s].m = at;
                    else if (N.CAN.count(s)) { int v = fallback(s, p->kind).first; if (v != NONE) slots[s].m = v; }
                    continue;
                }
            }
            int m = own_single(s);
            if (m != NONE) { slots[s].m = m; why[s] = "own"; continue; }
            // Export non-twin 1-person strikes/dives to movelib_worldtour / movelib_vpw64 onto a
            // hitbox-, body-part-, and hit-reaction-matched No Mercy carrier in N.pool[s].
            if (auto ns = nm_slots.find(s); ns != nm_slots.end() && !N.pool[s].empty()) {
                const int ws = ns->second.first, off = ns->second.second;
                if (run(ws) == 1 && M.L[t[ws] + off] != 0) {
                    const uint32_t af = wtf(M.L[t[ws] + off]);
                    const Bytes* d = WF->get(af);
                    if (d && d->size() > 8 && af >= w_anim0 && af < w_anim1) {
                        const uint32_t w1 = be32(*M.recs, 24 * (size_t)ws + 4);
                        const uint32_t w2 = be32(*M.recs, 24 * (size_t)ws + 8);
                        const uint32_t w3 = be32(*M.recs, 24 * (size_t)ws + 12);
                        const int b0 = (int)(w2 & 0x1Fu), b1 = (int)((w2 >> 5) & 0x1Fu), b2 = (int)((w2 >> 10) & 0x1Fu);
                        const int bpa = (int)((w1 >> 6) & 7u), bpd = (int)((w1 >> 9) & 7u);
                        const int rk = (int)((w3 >> 22) & 7u);
                        const int style_fb = fallback(s).first;
                        const auto dst_it = derived_step_of.find(s);
                        const int dst_step = (dst_it != derived_step_of.end()) ? dst_it->second : 0;
                        int best_c = NONE, best_sc = -1000000;
                        for (int c : N.pool[s]) {
                            if (c == 0 || c == 0xFFFF || !N.has_anim(c) || !N.has_record(c)) continue;
                            if (N.CAN.count(s) && !N.CAN[s].count(c)) continue;
                            // Round 8 Item #3: 1-person strikes have no continuation block and MUST NEVER
                            // be placed on a 0x1E00 hold/pin carrier (e.g. slot 244 Sleeper Hold @12030/@11970)!
                            if (N.nm_kind(c) != MK_END || N.stage_link(c) != 0) continue;
                            const int ri = sx16(be16(nm_f1f1, 2 * (size_t)c));
                            if (ri < 0 || 36 * (size_t)ri + 36 > nm_f1ef.size()) continue;
                            const uint8_t* nr = nm_f1ef.data() + 36 * (size_t)ri;
                            int sc = 0;
                            if (b0 != 0) {
                                if (nr[13] == b0) sc += 4;
                                if (nr[14] == b1) sc += 3;
                                if (nr[15] == b2) sc += 2;
                            }
                            if (nr[11] == bpa) sc += 3;
                            if (nr[12] == bpd) sc += 3;
                            if (nr[17] == rk) sc += 5;
                            if (c == style_fb) sc += 2;
                            if (dst_step != 0 && N.has_anim(c + dst_step)) sc += 2;
                            if (sc > best_sc) { best_sc = sc; best_c = c; }
                        }
                        if (best_c != NONE) {
                            strike_lib_picks[s] = { af, best_c, b0, b1, b2, bpa, bpd, rk };
                            strike_anims.insert(af);
                            slots[s].m = best_c;
                            why[s] = "own";
                            continue;
                        }
                    }
                }
            }
            if (m0 == 0 || m0 == 0xFFFF) { why[s] = "empty"; continue; }
            m = own_other(s, m0);
            if (m != NONE) { slots[s].m = m; why[s] = "own (another place)"; continue; }
            auto [v, how] = fallback(s, slot_want_kind(s));
            if (v != NONE) { slots[s].m = v; why[s] = how; }
            else why[s] = "nearest man's";
        }
        // Authentic World Tour / VPW64 taunts (slots 224..235) strictly from the wrestler's own taunt codes 145..153:
        //   145 = Ducking (232), 146 = Entrance Pose, 147 = Standing Taunt 1, 148 = Standing Taunt 2,
        //   149 = Corner (233), 150 = Apron (231), 151 = Special/3rd Taunt, 153 = Turnbuckle (234).
        // Never inherits WWF reference/nearest-man signature taunts (Val Venis, Angle, DX, Cactus, Undertaker, etc.).
        // Where a 1997-engine taunt has no exact No Mercy twin, exports the wrestler's actual animation into
        // movelib_worldtour.bin / movelib_vpw64.bin and repeats their own taunts across extra No Mercy slots.
        {
            auto code_af = [&](int c) -> uint32_t {
                if (c < 0 || c >= nslots || run(c) != 1) return 0u;
                const int v = M.L[t[c]];
                if (!v) return 0u;
                const uint32_t af = wtf(v);
                if (af < w_anim0 || af >= w_anim1) return 0u;
                const Bytes* ad = WF->get(af);
                return (ad && ad->size() > 8) ? af : 0u;
            };
            auto code_ar0 = [&](uint32_t af) -> uint8_t {
                return (af >= w_anim0 && af < w_anim1) ? w_anim_recs[w_rec_bytes * (size_t)(af - w_anim0)] : 0u;
            };
            auto twin_in = [&](uint32_t af, int slot) -> int {
                if (!af) return NONE;
                const Bytes* ad = WF->get(af);
                if (!ad || ad->size() <= 8) return NONE;
                auto it = N.taunt_by_body.find(Bytes(ad->begin() + 1, ad->end()));
                if (it == N.taunt_by_body.end()) return NONE;
                const auto& valid = N.taunt_f68[slot];
                int best = NONE;
                for (int m : it->second) {
                    if (!valid.count(m)) continue;
                    if (best == NONE) best = m;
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
            auto set_plain = [&](int slot, int m, const char* how) {
                slots[slot] = { m, 0, 0, 0 };
                why[slot] = how;
            };
            auto set_tlib = [&](int slot, uint32_t af, int carrier, int role) {
                slots[slot] = { carrier, 0, 0, 0 };
                taunt_lib_picks[slot] = { af, carrier };
                auto it = taunt_anim_role.find(af);
                if (it == taunt_anim_role.end() || role < it->second) taunt_anim_role[af] = role;
                why[slot] = "own";
            };

            // 225 (Walk)
            set_plain(225, woman ? N.walk_woman : N.walk_man, "common");

            // Standing taunts (227, 228, 229, 230) & Winning taunt (235): strictly from codes 147, 148, 151
            const uint32_t af147 = code_af(147);
            const uint32_t af148 = code_af(148);
            uint32_t af151 = code_af(151);
            if (af151 && (code_ar0(af151) & 0xC0u) == 0xC0u) af151 = 0u;  // skip victory-camera 0xC0 poses in standing slots
            const int t147 = twin_in(af147, 227);
            const int t148 = twin_in(af148, 228);
            const int t151 = twin_in(af151, 230);
            const int own_carrier = (t148 != NONE) ? t148 : (t147 != NONE) ? t147 : (t151 != NONE) ? t151 : (woman ? 14840 : 15060);

            struct StandPick { int m = NONE; uint32_t af = 0u; bool valid() const { return m != NONE || af != 0u; } };
            StandPick p1 = (t147 != NONE) ? StandPick{ t147, 0u } : StandPick{ NONE, af147 };
            StandPick p2 = (t148 != NONE) ? StandPick{ t148, 0u } : StandPick{ NONE, af148 };
            StandPick p3 = (t151 != NONE) ? StandPick{ t151, 0u } : StandPick{ NONE, af151 };
            if (!p1.valid()) p1 = p2.valid() ? p2 : p3;
            if (!p2.valid()) p2 = p1.valid() ? p1 : p3;
            if (!p3.valid()) p3 = p2.valid() ? p2 : p1;
            if (!p1.valid()) { p1 = p2 = p3 = { own_carrier, 0u }; }

            auto apply_stand = [&](int slot, const StandPick& pk) {
                if (pk.m != NONE) set_plain(slot, pk.m, "own");
                else if (pk.af) set_tlib(slot, pk.af, own_carrier, 0);
                else set_plain(slot, own_carrier, "common");
            };
            apply_stand(227, p1);
            apply_stand(228, p2);
            apply_stand(229, p1);
            apply_stand(230, p3);
            apply_stand(235, p2);

            // 231 (Apron): code 150
            const uint32_t af150 = code_af(150);
            const int m231 = twin_in(af150, 231);
            if (m231 != NONE) set_plain(231, m231, "own");
            else if (af150) set_tlib(231, af150, 11090, 1);
            else set_plain(231, 11090, "common");

            // 232 (Ducking): code 145
            const uint32_t af145 = code_af(145);
            const int m232 = twin_in(af145, 232);
            if (m232 != NONE) set_plain(232, m232, "own");
            else if (af145) set_tlib(232, af145, 11240, 3);
            else set_plain(232, 11240, "common");

            // 233 (Corner): code 149
            const uint32_t af149 = code_af(149);
            const int m233 = twin_in(af149, 233);
            if (m233 != NONE) set_plain(233, m233, "own");
            else if (af149) set_tlib(233, af149, 11310, 2);
            else set_plain(233, 11310, "common");

            // 234 (Turnbuckle): code 153
            const uint32_t af153 = code_af(153);
            const int m234 = twin_in(af153, 234);
            if (m234 != NONE) set_plain(234, m234, "own");
            else if (af153) set_tlib(234, af153, 11440, 3);
            else set_plain(234, 11440, "common");

            // 226 (Ring Entrance Taunt): strictly file 0x68 lists 115 + 73 (never a library move)
            const uint32_t af146 = code_af(146);
            int m226 = twin_in(af146, 226);
            if (m226 == NONE) m226 = twin_in(af148, 226);
            if (m226 == NONE) m226 = twin_in(af147, 226);
            set_plain(226, m226 != NONE ? m226 : (woman ? 14150 : 13950), m226 != NONE ? "own" : "common");

            // 224 (Stage Taunt): strictly file 0x68 list-114 (never 12990 NONE; generic 13300/13310 substituted at runtime by native_entrance_taunt)
            int m224 = twin_in(af146, 224);
            if (m224 == NONE) m224 = twin_in(af148, 224);
            if (m224 == NONE) m224 = twin_in(af147, 224);
            set_plain(224, m224 != NONE ? m224 : (woman ? 13310 : 13300), m224 != NONE ? "own" : "common");
        }
        std::vector<int> ab = bands[band]["abilities"].get<std::vector<int>>();
        if (band == "woman") ab[1] = NM_LADY_STANCE;
        for (int k = 31; k < 35; k++) ab[k] = 0;
        std::vector<Slot> fixed;
        for (int i = 0; i < 292; i++) { Slot s = slots[i]; if (N.CAN.count(i) && !N.CAN[i].count(s.m)) s.m = top[i].m; fixed.push_back(s); }
        Bytes packed;
        std::pair<std::vector<Slot>, std::vector<int>> back;
        for (int k = 0; k < 4; k++) {
            packed = N.pack(fixed, ab);
            back = N.unpack(packed);
            std::vector<int> bad; for (int i = 0; i < 292; i++) if (!(back.first[i] == fixed[i])) bad.push_back(i);
            if (bad.empty()) break;
            for (int i : bad) fixed[i] = top[i];
        }
        std::vector<Slot> fin = back.first;
        // the derived entries (a grapple's variants e + k): his pair at the step's place, on the move the game derives there
        for (auto& [e_, n_, st_] : N.derived)
            for (int k = 1; k <= n_; k++) {
                int s = e_ + k;
                auto p = own_pair(s);
                if (!p || fin[e_].m == 0 || fin[e_].m == 0xFFFF) continue;
                int at = fin[e_].m + st_ * k;
                if (!N.has_anim(at)) at = -1;
                ids[s] = { *p, at, 0 }; why[s] = "own";
            }
        int slams = 0;
        {
            std::vector<std::pair<int, std::pair<int, int>>> groups;
            for (auto& [e_, n_, st_] : N.derived) {
                bool found = false;
                for (auto& g : groups) if (g.first == e_) { g.second = { n_, st_ }; found = true; }
                if (!found) groups.push_back({ e_, { n_, st_ } });
            }
            for (auto& [s, ns] : groups) {
                auto it = ids.find(s);
                const int on = it != ids.end() ? it->second.at : fin[s].m;
                if (on < STRUGGLE_FROM || on >= STRUGGLE_TO) continue;
                auto p = own_pair(s);
                if (!p || p->kind != MK_END) continue;
                ids[s] = { *p, CARRIER, 0 }; why[s] = "own"; slams++;
                for (int k = 1; k <= ns.first; k++) {
                    const int d = s + k;
                    auto dt = ids.find(d);
                    if (dt == ids.end()) continue;
                    const int at = CARRIER + ns.second * k;
                    dt->second.at = N.has_anim(at) ? at : -1;
                    dt->second.in_place = 0;
                }
            }
        }
        // Exact 6-way MoveKind carrier resolution (RC-3 / RC-10 / RT-1 / RT-3)
        int endings = 0;
        {
            std::map<uint32_t, Bytes> kc;
            auto pk = [&](uint32_t f) { auto it = kc.find(f); if (it == kc.end()) it = kc.emplace(f, conv(f).first).first; return keys_of(it->second); };
            auto kd = [](const uint8_t* a, const uint8_t* b) { return key_dist(a, b, KEY); };
            using CScore = std::tuple<int, long, int>;
            auto cscore = [&](int m, const std::vector<const uint8_t*>& B0, const std::vector<const uint8_t*>& B1, MoveKind kind, bool rb) -> std::optional<CScore> {
                if (N.nm_kind(m) != kind) return std::nullopt;
                std::vector<const uint8_t*> a, d;
                if (!N.move_keys(m + 1, a, d)) return std::nullopt;
                int rb_pen = ((kind == MK_SUB || kind == MK_HOLD) && N.nm_rope_break(m) != rb) ? 1 : 0;
                return CScore{ rb_pen, kd(B0[0], a[0]) + kd(B1[0], d[0]), m };
            };
            auto slot_cands = [&](int s) -> std::vector<int> {
                if (!N.derived_entries.count(s)) {
                    auto ip = N.pool.find(s);
                    return ip == N.pool.end() ? std::vector<int>{} : std::vector<int>(ip->second.begin(), ip->second.end());
                }
                auto dp = N.derived_parent.find(s);
                if (dp == N.derived_parent.end()) return {};
                int e_ = dp->second[0], k_ = dp->second[1], st_ = dp->second[2];
                std::set<int> u;
                auto ip = N.pool.find(e_);
                if (ip != N.pool.end())
                    for (int b : ip->second) {
                        int cand = b + st_ * k_;
                        if (N.has_anim(cand) && N.has_record(cand)) u.insert(cand);
                    }
                return std::vector<int>(u.begin(), u.end());
            };
            auto ending = [&](int s, Pair p, int at) -> std::optional<SlotPick> {
                const auto A = pk(p.fa), D = pk(p.fd);
                const bool is_head = !N.derived_entries.count(s);
                const std::vector<int> cands = slot_cands(s);
                if (p.kind != MK_END && !p.cont.empty()) {
                    const auto B0 = pk(p.cont[0]), B1 = pk(p.cont[1]);
                    if (at >= 0 && (!is_head || N.pool[s].count(at))) {
                        auto sc0 = cscore(at, B0, B1, p.kind, p.rope_break);
                        if (sc0 && std::get<0>(*sc0) == 0) return SlotPick{ p, at, 0 };
                    }
                    std::optional<CScore> best;
                    for (int m : cands) { auto sc = cscore(m, B0, B1, p.kind, p.rope_break); if (sc && (!best || *sc < *best)) best = sc; }
                    if (best) return SlotPick{ p, std::get<2>(*best), 0 };
                    if (const auto* tw = twin_of(p)) {
                        for (int m : *tw) { auto sc = cscore(m, B0, B1, p.kind, p.rope_break); if (sc && (!best || *sc < *best)) best = sc; }
                        if (best) return is_head ? SlotPick{ p, fin[s].m, std::get<2>(*best) } : SlotPick{ p, std::get<2>(*best), 0 };
                    }
                    for (int m : N.all_by_kind(p.kind)) {
                        auto sc = cscore(m, B0, B1, p.kind, p.rope_break);
                        if (!sc) continue;
                        std::vector<const uint8_t*> ma, md;
                        long mdist = N.move_keys(m, ma, md) ? (kd(A[0], ma[0]) + kd(D[0], md[0])) : 0;
                        CScore sc2{ std::get<0>(*sc), std::get<1>(*sc) + mdist, std::get<2>(*sc) };
                        if (!best || sc2 < *best) best = sc2;
                    }
                    if (best) return is_head ? SlotPick{ p, fin[s].m, std::get<2>(*best) } : SlotPick{ p, std::get<2>(*best), 0 };
                    return std::nullopt;
                }
                uint32_t wt_link = 0;
                {
                    auto ns = nm_slots.find(s);
                    if (ns != nm_slots.end() && ns->second.second == 0)
                        wt_link = be32(*M.recs, 24 * (size_t)ns->second.first + 12) & 0xFFu;
                }
                const bool bad_kind = at < 0 || !N.has_anim(at) || N.nm_kind(at) != MK_END;
                const bool bad_link = wt_link == 0 && at >= 0 && N.stage_link(at) != 0;
                if (bad_kind || bad_link) {
                    auto end_best = [&](const std::vector<int>& ms) -> std::optional<std::pair<long, int>> {
                        std::optional<std::pair<long, int>> best;
                        for (int m : ms) {
                            if (N.nm_kind(m) != MK_END || (wt_link == 0 && N.stage_link(m) != 0)) continue;
                            std::vector<const uint8_t*> ma, md;
                            if (!N.move_keys(m, ma, md)) continue;
                            long v = kd(A[0], ma[0]) + kd(D[0], md[0]) + kd(A.back(), ma.back()) + kd(D.back(), md.back());
                            auto cur = std::make_pair(v, m);
                            if (!best || cur < *best) best = cur;
                        }
                        return best;
                    };
                    if (auto b = end_best(cands)) return SlotPick{ p, b->second, 0 };
                    if (auto b = end_best(N.all_by_kind(MK_END)))
                        return is_head ? SlotPick{ p, fin[s].m, b->second } : SlotPick{ p, b->second, 0 };
                    return std::nullopt;
                }
                return SlotPick{ p, at, 0 };
            };
            std::map<int, std::optional<int>> changed_at;
            std::vector<int> heads; for (auto& [s, sp] : ids) if (!N.derived_entries.count(s)) heads.push_back(s);
            for (int s : heads) {
                const Pair p = ids[s].p; const int at = ids[s].at;
                auto r = ending(s, p, at);
                if (!r) { ids.erase(s); why.erase(s); changed_at[s] = std::nullopt; endings++; continue; }
                if (r->at != at || r->in_place != 0 || r->p.cont != p.cont) { changed_at[s] = r->at; endings++; }
                ids[s] = *r;
            }
            for (auto& [e_, n_, st_] : N.derived)
                for (int k = 1; k <= n_; k++) {
                    const int d = e_ + k;
                    auto it = ids.find(d);
                    if (it == ids.end()) continue;
                    const Pair p = it->second.p; int at = it->second.at;
                    auto ch = changed_at.find(e_);
                    if (ch != changed_at.end()) {
                        at = ch->second ? *ch->second + st_ * k : -1;
                        if (!N.has_anim(at)) at = -1;
                    }
                    auto r = ending(d, p, at);
                    if (!r) { ids.erase(d); why.erase(d); continue; }
                    ids[d] = *r;
                }
        }
        std::vector<std::string> txt(292);
        std::map<std::string, ojson> recs_out;
        for (auto& [s, sp] : ids) {
            const Pair& p = sp.p;
            const int eff = sp.in_place ? sp.in_place : sp.at;
            auto key = std::make_tuple(p.fa, p.fd, p.cont, p.fx);
            auto it = row_of.find(key);
            if (it == row_of.end()) {
                std::string base_id = strf("%s:%04x_%04x", game.c_str(), p.fa, p.fd);
                int k = 0; for (auto& r : rows) k += r.fa == p.fa && r.fd == p.fd;
                LibRow r; r.id = k == 0 ? base_id : strf("%s~%d", base_id.c_str(), k + 1);
                r.base = (uint32_t)eff; r.fa = p.fa; r.fd = p.fd; r.cont = p.cont; r.fx = p.fx;
                it = row_of.emplace(key, rows.size()).first;
                rows.push_back(r);
            }
            txt[s] = sp.in_place ? strf("%s@%d/%d", rows[it->second].id.c_str(), sp.at, sp.in_place)
                                 : strf("%s@%d", rows[it->second].id.c_str(), sp.at);
            if ((p.kind == MK_SUB || p.kind == MK_HOLD) && N.nm_rope_break(eff) != p.rope_break) {
                uint32_t f1 = N.flags(eff + 1);
                int b22 = (int)((f1 >> 8) & 0xFFu);
                b22 = p.rope_break ? (b22 | 1) : (b22 & ~1);
                ojson ro = ojson::object(); ro["34"] = b22;
                recs_out["c" + std::to_string(s)] = std::move(ro);
            }
        }
        // Emit 1-person strike/dive library moves ("<game>:s<hex>@<carrier>") into movelib_worldtour / movelib_vpw64
        for (const auto& [s, sp] : strike_lib_picks) {
            const int carrier = (fin[s].m != 0 && fin[s].m != 0xFFFF) ? fin[s].m : sp.carrier;
            if (carrier == NONE || carrier == 0 || carrier == 0xFFFF) continue;
            auto it = strike_row_of.find(sp.af);
            if (it == strike_row_of.end()) {
                LibRow r;
                r.id = strf("%s:s%04x", game.c_str(), sp.af);
                r.base = (uint32_t)carrier;
                r.fa = sp.af;
                r.fd = sp.af;
                it = strike_row_of.emplace(sp.af, rows.size()).first;
                rows.push_back(std::move(r));
            }
            txt[s] = strf("%s@%d", rows[it->second].id.c_str(), carrier);
            if (N.has_record(carrier)) {
                const int ri = sx16(be16(nm_f1f1, 2 * (size_t)carrier));
                if (ri >= 0 && 36 * (size_t)ri + 36 <= nm_f1ef.size()) {
                    const uint8_t* nr = nm_f1ef.data() + 36 * (size_t)ri;
                    ojson ro = ojson::object();
                    if (sp.bpa != nr[11]) ro["11"] = sp.bpa;
                    if (sp.bpd != nr[12]) ro["12"] = sp.bpd;
                    if (sp.b0 != 0) {
                        if (sp.b0 != nr[13]) ro["13"] = sp.b0;
                        if (sp.b1 != nr[14]) ro["14"] = sp.b1;
                        if (sp.b2 != nr[15]) ro["15"] = sp.b2;
                    }
                    if (sp.rk != nr[17]) ro["17"] = sp.rk;
                    if (!ro.empty()) recs_out[std::to_string(s)] = std::move(ro);
                }
            }
        }
        // Emit 1-person taunt library moves ("<game>:t<hex>@<carrier>") into movelib_worldtour / movelib_vpw64
        for (const auto& [s, tc] : taunt_lib_picks) {
            const uint32_t af = tc.first;
            const int carrier = tc.second;
            auto key = std::make_tuple(af, af, std::vector<uint32_t>{}, std::vector<uint32_t>{});
            auto it = row_of.find(key);
            if (it == row_of.end()) {
                LibRow r;
                r.id = strf("%s:t%04x", game.c_str(), af);
                r.base = (uint32_t)carrier;
                r.fa = af;
                r.fd = af;
                it = row_of.emplace(key, rows.size()).first;
                rows.push_back(std::move(r));
            }
            txt[s] = strf("%s@%d", rows[it->second].id.c_str(), carrier);
        }
        std::string win;
        {
            auto ts = N.taunt_slots.find(fin[235].m);
            if (txt[235].empty() && ts != N.taunt_slots.end() && ts->second == std::set<int>{ 232 })
                for (int s : { 228, 229, 230 })
                    if (!txt[s].empty() || (fin[s].m != 0 && fin[s].m != 0xFFFF)) {
                        win = strf("; winning taunt (slot 235) %d, a turnbuckle taunt, made his standing taunt %s", fin[235].m,
                                   txt[s].empty() ? std::to_string(fin[s].m).c_str() : txt[s].c_str());
                        fin[235].m = fin[s].m; txt[235] = txt[s];
                        break;
                    }
        }
        std::map<std::string, int> cnt;
        for (auto& [s, y] : why) cnt[y]++;
        int own = 0; for (auto& [k, v] : cnt) if (k.rfind("own", 0) == 0) own += v;
        if (own == 0) fail("wtmoves: %s has no move of his own", e.sid.c_str());
        std::string about = strf(
            "his moveset, slot by slot, from %s's (tools\\romimport\\wtmoves.py): [move, flag, flag, flag] per slot "
            "0-291 -- %d slots play his own %s move (%d of them the library's \"%s:<attacker file>_<defender "
            "file>@<the No Mercy move it is played on>\"), %d where no move of his fits have the move of the No Mercy man "
            "nearest his style there, %d taunt slots the taunt most of No Mercy's men of his group hold there, %d the "
            "game's generic move -- never a move only one No Mercy man has, nor a man's special; flags those of the No "
            "Mercy man nearest his style (ordinal %d); abilities No Mercy's neutral ones for the %s band (handlers\\revenge\\"
            "nm_band_abilities.json)", title, own, title, (int)ids.size(), game.c_str(), cnt["style"], cnt["common"], cnt["generic"], rank[0], band.c_str());
        if (slams) about += strf(SLAM_ABOUT, slams, title);
        if (endings) about += strf(ENDS_ABOUT, endings, title);
        about += win;
        ojson mj = ojson::object();
        mj["about"] = about;
        ojson sl = ojson::array();
        for (int s = 0; s < 292; s++) {
            ojson a = ojson::array();
            if (txt[s].empty()) a.push_back(fin[s].m); else a.push_back(txt[s]);
            a.push_back(fin[s].f2); a.push_back(fin[s].f3); a.push_back(fin[s].f4);
            sl.push_back(a);
        }
        mj["slots"] = sl;
        mj["abilities"] = back.second;
        if (!recs_out.empty()) {
            ojson ro = ojson::object();
            for (auto& [k, v] : recs_out) ro[k] = v;
            mj["records"] = ro;
        }
        WtManMoves out;
        out.moves_json = py_dumps(mj);
        out.moveset = hex_of(packed);
        out.abilities = back.second;
        out.nearest = rank[0];
        ojson c = ojson::object();
        c["own"] = own; c["library"] = (int)ids.size(); c["style"] = cnt["style"]; c["common"] = cnt["common"];
        c["generic"] = cnt["generic"]; c["empty"] = cnt["empty"]; c["nearest"] = cnt["nearest man's"];
        out.counts = c;
        res.men.push_back({ e.sid, out });
    }
    res.library = movelib_bytes(rows, [&](uint32_t f) -> std::pair<Bytes, Bytes> {
        auto out = conv(f);
        auto it = taunt_anim_role.find(f);
        if (it != taunt_anim_role.end() && !strike_anims.count(f) && !out.first.empty() && out.second.size() == 36) {
            if (it->second == 2) {
                if ((out.first[0] >> 2) != 9) out.first[0] = (uint8_t)((9u << 2) | (out.first[0] & 3u));
                out.second[0] = 0x04;
                out.second[1] = 0x00;
            } else {
                const int k = out.first[0] >> 2;
                if (k >= 20 || k == 6 || k == 4 || k == 7 || k == 8 || k == 10)
                    out.first[0] = (uint8_t)(0x04u | (out.first[0] & 3u));
                out.second[0] = 0x00;
                out.second[1] = 0x00;
            }
        }
        return out;
    });
    res.library_moves = rows.size();
    return res;
}

// World Tour's movesets and move library.
std::optional<WtMovesResult> wt_moves(Roms& R, const fs::path& wtdir, const fs::path& revdir, const fs::path& maps,
                                      const std::set<std::string>& only) {
    return aki97_moves(R, "worldtour", wtdir, wtdir, revdir, maps, only);
}

// Virtual Pro Wrestling 64's movesets and move library, which builds on World
// Tour's tables.
std::optional<WtMovesResult> vpw64_moves(Roms& R, const fs::path& vpw64dir, const fs::path& wtdir, const fs::path& revdir,
                                         const fs::path& maps, const std::set<std::string>& only) {
    return aki97_moves(R, "vpw64", vpw64dir, wtdir, revdir, maps, only);
}

// ---- Virtual Pro Wrestling 2 (Japan, NA2J, 98 wrestlers): tools\romimport\vpw2moves.py twin ---------------------------------
namespace {

constexpr uint32_t VPW2_ANIM0 = 0x1A90, VPW2_ANIM_END = 0x3323, VPW2_ANIM_BASE = 0x2056;
constexpr uint32_t VPW2_ANIM_RECS = 0x34B, VPW2_MOVE_RECS = 0x277;
constexpr size_t VPW2_REC_BYTES = 32;
constexpr uint32_t VPW2_MV_TO_ANIM = 0x278, VPW2_MV_TO_REC = 0x279;
constexpr uint32_t VPW2_UNPACK_AB = 0x80006608, VPW2_UNPACK_MV = 0x8000632C;
constexpr uint32_t VPW2_LAYOUT_PTR = 0x8003D924;
constexpr uint32_t VPW2_MALLOC_FN = 0x80000898, VPW2_FREE_FN = 0x80000A00;
constexpr uint32_t VPW2_FILE_INFO_FN = 0x80003DC4, VPW2_FILE_READ_FN = 0x80003E88;
constexpr uint32_t VPW2_RET0_A_FN = 0x8002B020, VPW2_RET0_B_FN = 0x8002B090;
constexpr uint32_t VPW2_MOVE_TABLES_INIT_FN = 0x800FDD2C, VPW2_INIT_HEAP0 = 0x80600000;
constexpr uint32_t VPW2_BUF_M = 0x80780000, VPW2_BUF_P = 0x80780200, VPW2_BUF_S = 0x80781000, VPW2_BUF_A = 0x80783000;

constexpr uint32_t NM_ANIM0 = 0x2DD9, NM_ANIM_N = 0x169B, NM_ANIM_RECS = 0x2BF, NM_MOVE_RECS = 0x1EF;
constexpr int VPW2_FRAME_AT[] = { 15, 16, 18, 20, 22, 24, 26, 28, 30, 32 };
constexpr int VPW2_SOUND_AT[] = { 20, 22, 24, 26, 28, 30 };
constexpr int VPW2_AMAP[14][2] = {
    { 39, 35 }, { 40, 36 }, { 42, 37 }, { 43, 38 }, { 44, 39 }, { 45, 40 }, { 46, 41 },
    { 47, 42 }, { 49, 44 }, { 50, 45 }, { 51, 46 }, { 52, 47 }, { 53, 48 }, { 54, 49 }
};

// Where one of No Mercy's slots is in Virtual Pro Wrestling 2's order.
int vpw2_slot_map(int s) {
    switch (s) {
        case 86: return 86; case 90: return 88; case 94: return 90; case 98: return 92; case 102: return 94;
        case 248: return 157; case 250: return 158;
        default: return s;
    }
}
// The reverse of vpw2_slot_map.
int vpw2_slot_inv(int s) {
    switch (s) {
        case 86: return 86; case 88: return 90; case 90: return 94; case 92: return 98; case 94: return 102;
        case 157: return 248; case 158: return 250;
        default: return s;
    }
}
// Whether a slot has no counterpart between the two games and is left out of
// the mapping.
bool vpw2_slot_skip(int s) {
    if (s == 65 || s == 171 || s == 284) return true;
    if (s >= 86 && s < 104 && s != 86 && s != 90 && s != 94 && s != 98 && s != 102) return true;
    return false;
}

struct DerivedMap {
    std::vector<int> order;
    std::map<int, std::vector<std::array<int, 3>>> by_head;
};
// Builds Virtual Pro Wrestling 2's table of derived moves from its ROM,
// located by searching for the table's known opening values.
DerivedMap vpw2_derived_table(const Bytes& rom) {
    Bytes start;
    for (int e : { 5, 10, 15 })
        for (int x : { e, -4, 2 }) { start.push_back((uint8_t)((x >> 8) & 0xFF)); start.push_back((uint8_t)(x & 0xFF)); }
    auto it = std::search(rom.begin(), rom.end(), start.begin(), start.end());
    if (it == rom.end()) fail("vpw2moves: derived entries table not found");
    DerivedMap out;
    for (size_t a = (size_t)(it - rom.begin());; a += 6) {
        int e = sx16(be16(rom, a)), to = sx16(be16(rom, a + 2)), st = sx16(be16(rom, a + 4));
        if (e == -1) break;
        int n = to <= 0 ? std::max(1, -to) : -to;
        if (n > 0) {
            if (!out.by_head.count(e)) out.order.push_back(e);
            std::vector<std::array<int, 3>> v;
            for (int k = 1; k <= n; k++) v.push_back({ e + k, k, st });
            out.by_head[e] = std::move(v);
        }
    }
    return out;
}

struct Vpw2Anims {
    const RomFiles *NF, *VF;
    const Bytes *nrec, *vrec;
    std::map<uint32_t, uint32_t> nm_of, tail_of;
    std::map<uint32_t, std::vector<uint32_t>> same_motion;
    std::map<uint8_t, uint8_t> conv[36], snd, b0;
    std::map<uint32_t, std::pair<Bytes, Bytes>> cache;

    Vpw2Anims(const RomFiles& nf, const RomFiles& vf) : NF(&nf), VF(&vf), nrec(&nf(NM_ANIM_RECS)), vrec(&vf(VPW2_ANIM_RECS)) {
        std::unordered_map<std::string, uint32_t> nm_by, nm_tail;
        std::unordered_map<std::string, std::vector<uint32_t>> all_by, all_tail;
        for (uint32_t g = NM_ANIM0; g < NM_ANIM0 + NM_ANIM_N; g++) {
            const Bytes* d = NF->get(g);
            if (!d) continue;
            std::string h = md5_hex(*d);
            nm_by.emplace(h, g);
            all_by[h].push_back(g);
            if (d->size() > 8) {
                std::string t((const char*)d->data() + 1, d->size() - 1);
                nm_tail.emplace(t, g);
                all_tail[t].push_back(g);
            }
        }
        for (uint32_t f = VPW2_ANIM0; f < VPW2_ANIM_END; f++) {
            const Bytes* b = VF->get(f);
            if (!b || b->size() <= 8) continue;
            std::string h = md5_hex(*b);
            auto ih = nm_by.find(h);
            if (ih != nm_by.end()) {
                nm_of[f] = ih->second;
                same_motion[f] = all_by[h];
            } else {
                std::string t((const char*)b->data() + 1, b->size() - 1);
                auto it = nm_tail.find(t);
                if (it != nm_tail.end()) {
                    tail_of[f] = it->second;
                    same_motion[f] = all_tail[t];
                }
            }
        }
        std::map<uint8_t, OrderedCounter<uint8_t>> m[36], sm, bz;
        for (auto& [f, g] : nm_of) {
            const uint8_t* vr = va_rec(f);
            const uint8_t* nr = na_rec(g);
            for (int k = 0; k < 36; k++) m[k][vr[k]].add(nr[k]);
            for (int a : VPW2_SOUND_AT)
                if (nr[a] && nr[a] == vr[a]) sm[vr[a + 1]].add(nr[a + 1]);
            bz[(*VF)(f)[0]].add((*NF)(g)[0]);
        }
        for (int k = 0; k < 36; k++)
            for (auto& [v, c] : m[k]) conv[k][v] = c.most();
        for (auto& [v, c] : sm) snd[v] = c.most();
        for (auto& [v, c] : bz) b0[v] = c.most();
    }

    bool ok(uint32_t f) const {
        if (f < VPW2_ANIM0 || f >= VPW2_ANIM_END) return false;
        const Bytes* b = VF->get(f);
        return b && b->size() > 8;
    }
    const uint8_t* va_rec(uint32_t f) const { return vrec->data() + 36 * (size_t)(f - VPW2_ANIM0); }
    const uint8_t* na_rec(uint32_t g) const { return nrec->data() + 36 * (size_t)(g - NM_ANIM0); }
    uint32_t twin_of(uint32_t f) const {
        auto it = nm_of.find(f);
        if (it != nm_of.end()) return it->second;
        auto it2 = tail_of.find(f);
        return it2 != tail_of.end() ? it2->second : 0;
    }
    const std::pair<Bytes, Bytes>& operator()(uint32_t f) {
        auto it = cache.find(f);
        if (it != cache.end()) return it->second;
        uint32_t g = twin_of(f);
        if (g != 0) {
            auto is_zero_36 = [](const uint8_t* p) {
                for (int k = 0; k < 36; k++) if (p[k] != 0) return false;
                return true;
            };
            const uint8_t* vr = va_rec(f);
            const bool src_nz = !is_zero_36(vr);
            int best = -1; uint32_t bg = 0;
            auto score_cand = [&](uint32_t h) {
                const uint8_t* nr = na_rec(h);
                if (src_nz && is_zero_36(nr)) return;
                int s = ((nr[0] & 15) == (vr[0] & 15) ? 1000 : 0) + ((nr[1] & 0x80) == (vr[1] & 0x80) ? 500 : 0);
                for (int k = 0; k < 36; k++) s += nr[k] == vr[k];
                if (s > best) { best = s; bg = h; }
            };
            auto sm = same_motion.find(f);
            if (sm != same_motion.end() && !sm->second.empty()) {
                for (uint32_t h : sm->second) score_cand(h);
            } else {
                score_cand(g);
            }
            if (best >= 0) {
                const uint8_t* nr = na_rec(bg);
                return cache.emplace(f, std::make_pair((*NF)(bg), Bytes(nr, nr + 36))).first->second;
            }
        }
        Bytes d = (*VF)(f);
        auto ib = b0.find(d[0]);
        if (ib != b0.end()) d[0] = ib->second;
        if ((d[0] >> 2) >= 48) d[0] = d[0] & 3;
        const uint8_t* vr = va_rec(f);
        Bytes rec(36);
        for (int k = 0; k < 36; k++) {
            auto ic = conv[k].find(vr[k]);
            rec[k] = ic != conv[k].end() ? ic->second : vr[k];
        }
        for (int k : VPW2_FRAME_AT) rec[k] = vr[k];
        for (int a : VPW2_SOUND_AT) {
            auto is = snd.find(vr[a + 1]);
            rec[a + 1] = is != snd.end() ? is->second : vr[a + 1];
        }
        return cache.emplace(f, std::make_pair(std::move(d), std::move(rec))).first->second;
    }
};

}  // namespace

// Makes the movesets and move library for Virtual Pro Wrestling 2: reads both
// games' move records, classifies each move by its flags, matches moves to No
// Mercy's where they are the same, and maps every wrestler's slots, with
// fallbacks where there is no match. Returns nothing if a needed ROM isn't
// present.
std::optional<WtMovesResult> vpw2_moves(Roms& R, const fs::path& vpw2dir, const fs::path& maps,
                                        const std::set<std::string>& only) {
    auto vrom = R.rom("vpw2");
    auto nrom = R.rom("nomercy");
    const RomFiles* VF = R.files("vpw2");
    const RomFiles* NF = R.files("nomercy");
    if (!vrom || !nrom || !VF || !NF) return std::nullopt;

    NoMercy N(R, maps);
    Vpw2Anims AN(*NF, *VF);

    auto read_s16 = [](const Bytes& b) {
        std::vector<int> v;
        v.reserve(b.size() / 2);
        for (size_t o = 0; o + 1 < b.size(); o += 2) v.push_back(sx16(be16(b, o)));
        return v;
    };
    const std::vector<int> V1 = read_s16((*VF)(VPW2_MV_TO_ANIM));
    const std::vector<int> V2 = read_s16((*VF)(VPW2_MV_TO_REC));
    const Bytes& VREC = (*VF)(VPW2_MOVE_RECS);
    const std::vector<int>& NM1 = N.NM1;
    const std::vector<int> NM2 = read_s16((*NF)(0x1F1));
    const Bytes& NREC = (*NF)(NM_MOVE_RECS);

    auto v_rec = [&](int m) -> const uint8_t* {
        int r = (0 <= m && m < (int)V2.size()) ? V2[m] : 0;
        return (r > 0 && VPW2_REC_BYTES * (size_t)r + VPW2_REC_BYTES <= VREC.size()) ? VREC.data() + VPW2_REC_BYTES * (size_t)r : nullptr;
    };
    auto nm_rec = [&](int m) -> const uint8_t* {
        int r = (0 <= m && m < (int)NM2.size()) ? NM2[m] : 0;
        return (r > 0 && 36 * (size_t)r + 36 <= NREC.size()) ? NREC.data() + 36 * (size_t)r : nullptr;
    };
    auto v_flags = [&](int m) -> uint32_t {
        const uint8_t* r = v_rec(m);
        return r ? be32(r + 0x1C) : 0;
    };
    auto v_kind = [&](int b) -> MoveKind {
        uint32_t f = v_flags(b);
        if (f & 0x1000) return MK_CARRY_CORNER;
        if (f & 0x0800) return MK_CARRY_ROPE;
        if (f & 0x0200) return MK_PIN;
        if (f & 0x0400) return (b + 1 < (int)V1.size() && v_rec(b + 1) && (v_flags(b + 1) & 0x0080)) ? MK_SUB : MK_HOLD;
        return MK_END;
    };
    auto v_rb = [&](int b) -> bool {
        return b + 1 < (int)V1.size() && v_rec(b + 1) && (v_flags(b + 1) & 0x0100) != 0;
    };
    auto v_shape = [&](int b) -> std::pair<MoveKind, bool> {
        MoveKind k0 = v_kind(b);
        bool g1 = k0 != MK_END && b + 1 < (int)V1.size() && V1[b + 1] > 0 && (v_flags(b + 1) & GOES_ON) != 0;
        return { k0, g1 };
    };
    auto nm_shape = [&](int m) -> std::pair<MoveKind, bool> {
        MoveKind k0 = N.nm_kind(m);
        return { k0, k0 != MK_END && (N.flags(m + 1) & GOES_ON) != 0 };
    };

    std::map<std::array<int, 10>, std::vector<int>> nm_index10;
    for (int m = 0; m + 9 < (int)NM1.size(); m += 10) {
        std::array<int, 10> k;
        for (int i = 0; i < 10; i++) k[i] = NM1[m + i];
        nm_index10[k].push_back(m);
    }

    std::map<int, std::optional<int>> nm_anim_cache;
    auto v_nm_anim = [&](int v) -> std::optional<int> {
        if (v <= 0) return v;
        auto it = nm_anim_cache.find(v);
        if (it != nm_anim_cache.end()) return it->second;
        uint32_t g = AN.twin_of((uint32_t)v + VPW2_ANIM_BASE);
        std::optional<int> r = g != 0 ? std::optional<int>((int)g - 0x3322) : std::nullopt;
        return nm_anim_cache[v] = r;
    };
    auto nm_move = [&](int m) -> std::vector<int> {
        int base = m - m % 10;
        if (base + 10 > (int)V1.size()) return {};
        std::array<int, 10> t;
        bool any_nz = false;
        for (int i = 0; i < 10; i++) {
            auto x = v_nm_anim(V1[base + i]);
            if (!x) return {};
            if (*x > 0) any_nz = true;
            t[i] = *x;
        }
        if (!any_nz) return {};
        auto it = nm_index10.find(t);
        if (it == nm_index10.end()) return {};
        std::vector<int> r;
        int off = m % 10;
        for (int x : it->second) r.push_back(x + off);
        return r;
    };
    auto same_steps = [&](int b, int v) -> int {
        int vb = v - v % 10, n = 0;
        for (int k = 0; k < 10; k++) {
            if (b + k >= (int)V1.size() || vb + k < 0 || vb + k >= (int)NM1.size()) break;
            auto x = v_nm_anim(V1[b + k]);
            int y = NM1[vb + k];
            if (x && *x == y && *x > 0) n++;
        }
        return n;
    };

    // Learn record_map (bytes 0..0x11) from matched moves
    std::vector<std::pair<int, int>> P_rec;
    for (int b = 0; b + 9 < (int)V1.size(); b += 10) {
        auto c = nm_move(b);
        if (c.empty()) continue;
        for (int k = 0; k < 10; k++)
            if (V1[b + k] > 0 && v_rec(b + k) && nm_rec(c[0] + k)) P_rec.push_back({ b + k, c[0] + k });
    }
    struct RecRule { bool identity = false; std::map<uint8_t, uint8_t> table; };
    RecRule recmap[0x12];
    for (int k = 0; k < 0x12; k++) {
        size_t eq = 0;
        for (auto& [a, b_] : P_rec) if (v_rec(a)[k] == nm_rec(b_)[k]) eq++;
        if ((double)eq >= 0.99 * (double)P_rec.size()) {
            recmap[k].identity = true;
            continue;
        }
        std::map<uint8_t, OrderedCounter<uint8_t>> by;
        for (auto& [a, b_] : P_rec) by[v_rec(a)[k]].add(nm_rec(b_)[k]);
        for (auto& [val, cnt] : by) {
            long tot = 0, top_n = 0;
            uint8_t top_v = 0;
            for (auto& it : cnt.items) {
                tot += it.second;
                if (it.second > top_n) { top_n = it.second; top_v = it.first; }
            }
            if (tot >= 4 && (double)top_n >= 0.9 * (double)tot) recmap[k].table[val] = top_v;
        }
    }
    auto rec_diff = [&](int vm, int nm_m) -> ojson {
        const uint8_t* a = v_rec(vm);
        const uint8_t* b_ = nm_rec(nm_m);
        ojson out_r = ojson::object();
        if (!a || !b_) return out_r;
        for (int k = 0; k < 0x12; k++) {
            uint8_t val = 0;
            if (recmap[k].identity) val = a[k];
            else {
                auto it = recmap[k].table.find(a[k]);
                if (it == recmap[k].table.end()) continue;
                val = it->second;
            }
            if (val != b_[k]) out_r[std::to_string(k)] = (int)val;
        }
        return out_r;
    };

    // Init VPW2 moveset unpacker (MOVE_TABLES_INIT once) + read active slot sets for layout[0..2]
    Emu E(vpw2_base_image(*vrom));
    uint32_t heap = VPW2_INIT_HEAP0;
    E.hooks[VPW2_MALLOC_FN] = [&heap](Emu& e) { uint32_t n = (e.r[4] + 15) & ~15u; e.r[2] = heap; heap += n; return true; };
    E.hooks[VPW2_FREE_FN] = [](Emu&) { return true; };
    E.hooks[VPW2_FILE_INFO_FN] = [VF](Emu& e) {
        const Bytes* d = VF->get(e.r[5] & 0xFFFF);
        e.w32(e.r[4] + 8, d ? (uint32_t)d->size() : 0u);
        e.r[2] = e.r[4]; return true;
    };
    E.hooks[VPW2_FILE_READ_FN] = [VF](Emu& e) {
        const Bytes& d = (*VF)(e.r[5] & 0xFFFF);
        e.w32(e.r[4] + 8, (uint32_t)d.size()); e.wbytes(e.r[6], d); e.r[2] = e.r[4]; return true;
    };
    auto ret0 = [](Emu& e) { e.r[2] = 0; return true; };
    E.hooks[VPW2_RET0_A_FN] = ret0;
    E.hooks[VPW2_RET0_B_FN] = ret0;
    E.call(VPW2_MOVE_TABLES_INIT_FN, {}, {}, 0x807FF000, 50'000'000);

    std::set<int> lay_slots[3];
    for (int li = 0; li < 3; li++) {
        uint32_t p = E.r32(VPW2_LAYOUT_PTR + 4 * (uint32_t)li);
        while (sx16(E.r16(p)) != -1) {
            int s0 = sx16(E.r16(p));
            if (!vpw2_slot_skip(s0)) lay_slots[li].insert(vpw2_slot_map(s0));
            p += 10;
        }
    }

    // Unpack all 98 VPW2 wrestlers
    struct Vpw2Man { Vpw2Record e; std::vector<Slot> wslots; std::vector<int> wab; std::set<Bytes> bodies; };
    std::vector<Vpw2Man> men;
    for (const Vpw2Record& e : vpw2_roster(*vrom, *VF, vpw2dir / "aliases.json")) {
        E.wbytes(VPW2_BUF_M, (*VF)(e.moves_file));
        E.wbytes(VPW2_BUF_P, (*VF)(e.abilities_file));
        E.wbytes(VPW2_BUF_S, Bytes(0x800));
        E.wbytes(VPW2_BUF_A, Bytes(0x100));
        E.call(VPW2_UNPACK_AB, { VPW2_BUF_P, VPW2_BUF_A }, {}, 0x807FF000, 1'000'000);
        E.call(VPW2_UNPACK_MV, { VPW2_BUF_M, VPW2_BUF_S, VPW2_BUF_A }, {}, 0x807FF000, 1'000'000);
        Vpw2Man m;
        m.e = e;
        m.wslots.reserve(292);
        for (int i = 0; i < 292; i++) {
            uint32_t p = VPW2_BUF_S + 6 * (uint32_t)i;
            m.wslots.push_back({ E.r16(p), E.r8(p + 2), E.r8(p + 3), E.r8(p + 4) });
        }
        m.wab.reserve(50);
        for (int j = 0; j < 50; j++) m.wab.push_back(sx16(E.r16(VPW2_BUF_A + 2 * (uint32_t)j)));
        for (const Slot& sl : m.wslots) {
            if (sl.m != 0 && sl.m != 0xFFFF && sl.m < (int)V1.size() && V1[sl.m] > 0) {
                const Bytes* d = VF->get((uint32_t)V1[sl.m] + VPW2_ANIM_BASE);
                if (d && d->size() > 8) m.bodies.insert(Bytes(d->begin() + 1, d->end()));
            }
        }
        men.push_back(std::move(m));
    }

    Style st(N);
    { std::vector<std::set<int>> fs; for (auto& m : men) fs.push_back(st.feats(m.bodies)); st.population(fs); }

    const DerivedMap nm_steps = vpw2_derived_table(*nrom);
    const DerivedMap vp_steps = vpw2_derived_table(*vrom);

    // Parse VPW2's match-build fixed-entry table (19 entries starting with {154, 35, 1},
    // indexing VPW2 move-list file 0x61). Supplies authentic moves such as 129 -> 4300 and
    // 139 -> 4500 for MMA layout[2] fighters whose layout omits those slots.
    std::map<int, int> vpw2_fixed;
    {
        const Bytes pat = { 0x00, 0x9A, 0x00, 0x23, 0x00, 0x01 };
        auto it = std::search(vrom->begin(), vrom->end(), pat.begin(), pat.end());
        if (it != vrom->end()) {
            const Bytes& f61 = (*VF)(0x61);
            const int n61 = (int)be16(f61, 0);
            const size_t hdr61 = 2 + 4 * (size_t)n61;
            for (size_t a = (size_t)(it - vrom->begin()); a + 6 <= vrom->size(); a += 6) {
                int fe = sx16(be16(*vrom, a));
                int flist = sx16(be16(*vrom, a + 2));
                int fcell = sx16(be16(*vrom, a + 4));
                if (fe == -1) break;
                if (flist >= 0 && flist < n61) {
                    int off = (int)be16(f61, 2 + 4 * (size_t)flist);
                    int cnt = (int)be16(f61, 4 + 4 * (size_t)flist);
                    if (fcell >= 0 && fcell < cnt) {
                        int mv = (int)be16(f61, hdr61 + 2 * (size_t)(off + fcell));
                        if (mv != 0 && mv != 0xFFFF) vpw2_fixed[fe] = mv;
                    }
                }
            }
        }
    }

    struct Vpw2LibRow {
        std::string id;
        int b = 0;
        uint32_t fa = 0, fd = 0;
        std::vector<uint32_t> cont, fx;
        MoveKind sh0 = MK_END;
        bool sh1 = false, rb = false;
        OrderedCounter<int> use;
        uint32_t base = 0, ground = 0;
    };
    std::vector<Vpw2LibRow> lib_rows;
    std::map<std::vector<std::pair<Bytes, Bytes>>, size_t> by_key;
    std::map<int, int> of_base;  // b -> index into lib_rows, or -1 for None
    std::map<uint32_t, int> vpw2_taunt_lib;     // 1-person VPW2 taunt anim file -> index into lib_rows
    std::map<uint32_t, int> vpw2_taunt_role;    // anim file -> role (0=stand, 1=apron, 2=corner, 3=duck/tb)

    auto pk = [&](uint32_t f) { return keys_of(AN(f).first); };
    auto kd = [](const uint8_t* a, const uint8_t* b) { return key_dist(a, b, KEY); };
    auto cfit = [&](int m, const std::vector<const uint8_t*>& B0, const std::vector<const uint8_t*>& B1, MoveKind kind) -> std::optional<long> {
        if (N.nm_kind(m) != kind) return std::nullopt;
        std::vector<const uint8_t*> a, d;
        if (!N.move_keys(m + 1, a, d)) return std::nullopt;
        return kd(B0[0], a[0]) + kd(B1[0], d[0]);
    };
    auto rb_patch_byte = [&](int on, bool want_rb) -> int {
        uint32_t f1 = N.flags(on + 1);
        int b22 = (int)((f1 >> 8) & 0xFFu);
        return want_rb ? (b22 | 0x01) : (b22 & ~0x01);
    };
    auto lib_move = [&](int b) -> int {
        auto it = of_base.find(b);
        if (it != of_base.end()) return it->second;
        int v0 = (0 <= b && b < (int)V1.size()) ? V1[b] : 0;
        uint32_t fa = (uint32_t)v0 + VPW2_ANIM_BASE;
        if (v0 <= 0 || !AN.ok(fa) || !AN.ok(fa + 1)) {
            of_base[b] = -1;
            return -1;
        }
        auto [k0, go1] = v_shape(b);
        bool rb = (k0 == MK_SUB || k0 == MK_HOLD) ? v_rb(b) : false;
        std::vector<uint32_t> cont;
        if (k0 != MK_END && b + 1 < (int)V1.size() && V1[b + 1] > 0) {
            uint32_t f1 = (uint32_t)V1[b + 1] + VPW2_ANIM_BASE;
            int n_need = (k0 == MK_CARRY_ROPE || k0 == MK_CARRY_CORNER) ? CARRY_FILES : 8;
            bool ok_all = true;
            for (int k = 0; k < n_need && ok_all; k++) ok_all = AN.ok(f1 + (uint32_t)k);
            if (ok_all) for (int k = 0; k < n_need; k++) cont.push_back(f1 + (uint32_t)k);
        }
        std::vector<std::pair<Bytes, Bytes>> key;
        key.reserve(2 + cont.size());
        key.push_back(AN(fa));
        key.push_back(AN(fa + 1));
        for (uint32_t c : cont) key.push_back(AN(c));
        auto ik = by_key.find(key);
        if (ik != by_key.end()) {
            of_base[b] = (int)ik->second;
            return (int)ik->second;
        }
        Vpw2LibRow row;
        row.id = strf("vpw2:%d", b);
        row.b = b; row.fa = fa; row.fd = fa + 1;
        row.cont = std::move(cont);
        row.sh0 = !row.cont.empty() ? k0 : MK_END;
        row.sh1 = !row.cont.empty() ? go1 : false;
        row.rb = !row.cont.empty() ? rb : false;
        int idx = (int)lib_rows.size();
        lib_rows.push_back(std::move(row));
        by_key.emplace(std::move(key), (size_t)idx);
        of_base[b] = idx;
        return idx;
    };
    auto nm_plays = [&](const Vpw2LibRow& x, int v) -> bool {
        if (v < 0 || v >= (int)NM1.size() || NM1[v] <= 0) return false;
        uint32_t f = (uint32_t)NM1[v] + 0x3322;
        if (AN.twin_of(x.fa) != f || AN.twin_of(x.fd) != f + 1) return false;
        if (x.cont.empty()) return true;
        if (v + 1 >= (int)NM1.size() || NM1[v + 1] <= 0) return false;
        uint32_t g = (uint32_t)NM1[v + 1] + 0x3322;
        for (size_t k = 0; k < x.cont.size(); k++)
            if (AN.twin_of(x.cont[k]) != g + (uint32_t)k) return false;
        return true;
    };
    auto n_can_moves = [&](int i) -> size_t {
        auto it = N.CAN.find(i);
        if (it == N.CAN.end()) return 0;
        size_t n = 0;
        for (int x : it->second) if (x != 0 && x != 0xFFFF) n++;
        return n;
    };
    auto fits_pool = [&](int i, int v) -> bool {
        auto it = N.pool.find(i);
        return it != N.pool.end() && it->second.count(v) != 0;
    };

    WtMovesResult res;
    for (const Vpw2Man& M : men) {
        const Vpw2Record& e = M.e;
        if (!only.empty() && !only.count(e.sid)) continue;
        std::optional<int> lbs = e.weight ? std::optional<int>(*e.weight + 100) : std::nullopt;
        const std::string band = band_of(lbs, false);
        std::vector<int> rank = st.rank(st.feats(M.bodies), MAN, band);
        if (rank.empty()) fail("vpw2moves: no No Mercy man for %s", e.sid.c_str());
        const auto& [top, rab] = N.unpacked(rank[0]);
        int li = (M.wab[0] >= 0 && M.wab[0] < 3) ? M.wab[0] : 0;
        const std::set<int>& active_lay = lay_slots[li];

        auto fallback = [&](int s) -> std::pair<int, std::string> {
            if (!is_taunt(s)) {
                for (int o : rank) {
                    int v = N.unpacked(o).first[s].m;
                    if (v != 0 && v != 0xFFFF && N.pool[s].count(v) && !st.specific(o, s, v)) return { v, "style" };
                }
            } else {
                std::vector<int> grp;
                for (int o : st.roster) if (st.rec[o].first == MAN) grp.push_back(o);
                int v = st.common(s, grp);
                if (v != NONE) return { v, "common" };
            }
            if (!is_taunt(s)) {
                int v = st.generic(s);
                if (v != NONE) return { v, "generic" };
            }
            return { top[s].m, "nearest" };
        };

        std::map<int, Slot> vp_at;
        for (int i0 = 0; i0 < 292; i0++) {
            if (vpw2_slot_skip(i0)) continue;
            vp_at[vpw2_slot_map(i0)] = M.wslots[i0];
        }

        std::vector<Slot> slots = top;
        std::vector<std::string> txt(292);
        std::map<int, ojson> recs_out;
        std::map<int, ojson> cont_recs;
        std::map<int, std::string> why;

        for (int i = 0; i < 292; i++) {
            if (N.derived_entries.count(i)) continue;
            if (i == 224) continue;             // resolved after main taunt slots (228, 227, 229, 230, 226)
            if (i == 225) {                     // entrance walk: valid file 0x68 list-122 plain walk (never library / bypass)
                slots[225].m = N.walk_man;
                why[225] = "common";
                continue;
            }
            if (i == 226) {                     // ring entrance taunt: strictly file 0x68 lists 115 + 73 (never library / bypass)
                int picked = NONE;
                if (active_lay.count(226) && vp_at.count(226) && vp_at[226].m != 0 && vp_at[226].m != 0xFFFF) {
                    int vm226 = vp_at[226].m;
                    for (int x : nm_move(vm226)) if (N.ring_taunt_set.count(x)) { picked = x; break; }
                    if (picked == NONE && 0 <= vm226 && vm226 < (int)V1.size() && V1[vm226] > 0) {
                        const Bytes* d226 = VF->get((uint32_t)V1[vm226] + VPW2_ANIM_BASE);
                        if (d226 && d226->size() > 8) {
                            auto rb = N.ring_by_body.find(Bytes(d226->begin() + 1, d226->end()));
                            if (rb != N.ring_by_body.end()) picked = rb->second;
                        }
                    }
                }
                if (picked != NONE) {
                    slots[226].m = picked;
                    why[226] = "twin";
                } else {
                    std::vector<int> grp; for (int o : st.roster) if (st.rec[o].first == MAN) grp.push_back(o);
                    int v = st.common(226, grp);
                    if (v == NONE || !N.ring_taunt_set.count(v)) {
                        v = N.ring_taunts[0];
                        for (int o : rank) {
                            int cand = N.unpacked(o).first[226].m;
                            if (N.ring_taunt_set.count(cand)) { v = cand; break; }
                        }
                    }
                    slots[226].m = v;
                    why[226] = "common";
                }
                continue;
            }
            Slot sl{};
            bool has_src = active_lay.count(i) && vp_at.count(i);
            if (has_src) {
                sl = vp_at[i];
            } else if (auto it_fx = vpw2_fixed.find(vpw2_slot_inv(i)); it_fx != vpw2_fixed.end() && N.CAN.count(i)) {
                sl = { it_fx->second, 0, 0, 0 };
                has_src = true;
            }
            if (!has_src) {
                if (n_can_moves(i) == 1) {
                    why[i] = "engine";
                    continue;
                }
                auto [v, how] = fallback(i);
                slots[i].m = v;
                why[i] = how;
                continue;
            }
            int m = sl.m;
            if (m == 0 || m == 0xFFFF) {
                if (m == 0xFFFF && N.CAN.count(i) && !N.CAN[i].count(0xFFFF)) m = 0;
                if (N.CAN.count(i) && N.CAN[i].count(m)) {
                    slots[i] = { m, sl.f2, sl.f3, sl.f4 };
                    why[i] = "empty";
                } else {
                    auto [v, how] = fallback(i);
                    slots[i].m = v;
                    why[i] = how;
                }
                continue;
            }

            // 1. Exact No Mercy 10-step twin (RC-11: enforce exact 6-way MoveKind)
            int b = m - m % 10;
            std::vector<int> cands = nm_move(m);
            int picked = NONE;
            auto sh_v = v_shape(b);
            bool rb_v = (sh_v.first == MK_SUB || sh_v.first == MK_HOLD) ? v_rb(b) : false;
            std::vector<int> in_pool;
            for (int x : cands) if (fits_pool(i, x) && nm_shape(x) == sh_v) in_pool.push_back(x);
            if (!in_pool.empty()) {
                std::sort(in_pool.begin(), in_pool.end(), [&](int x, int y) {
                    int cx = (N.CAN.count(i) && N.CAN[i].count(x)) ? 0 : 1;
                    int cy = (N.CAN.count(i) && N.CAN[i].count(y)) ? 0 : 1;
                    if (cx != cy) return cx < cy;
                    int rx = ((sh_v.first != MK_SUB && sh_v.first != MK_HOLD) || N.nm_rope_break(x) == rb_v) ? 0 : 1;
                    int ry = ((sh_v.first != MK_SUB && sh_v.first != MK_HOLD) || N.nm_rope_break(y) == rb_v) ? 0 : 1;
                    if (rx != ry) return rx < ry;
                    return x < y;
                });
                picked = in_pool[0];
            } else if (!cands.empty() && v_rec(m) && !is_taunt(i)) {
                const uint8_t* vr = v_rec(m);
                for (int x : cands) {
                    const uint8_t* nr = nm_rec(x);
                    if (nr && nr[3] == vr[3] && nm_shape(x) == sh_v) {
                        picked = x;
                        break;
                    }
                }
            }
            if (picked != NONE) {
                slots[i] = { picked, sl.f2, sl.f3, sl.f4 };
                why[i] = "twin";
                ojson rd = rec_diff(m, picked);
                if (!rd.empty()) recs_out[i] = std::move(rd);
                if ((sh_v.first == MK_SUB || sh_v.first == MK_HOLD) && N.nm_rope_break(picked) != rb_v) {
                    ojson crj = ojson::object(); crj["34"] = rb_patch_byte(picked, rb_v);
                    cont_recs[i] = std::move(crj);
                }
                continue;
            }
            // 1b. For taunt slots 227..235 whose VPW2 animation's No Mercy twin is only in f68[70]/f68[73] (0 spirit)
            // or is VPW2-unique, emit a clean 1-person library taunt ("vpw2:t<hex>@<carrier>") on a valid f68 carrier.
            if (is_taunt(i) && 0 <= m && m < (int)V1.size() && V1[m] > 0) {
                const uint32_t fa = (uint32_t)V1[m] + VPW2_ANIM_BASE;
                if (AN.ok(fa)) {
                    // First check body-hash twin directly in taunt_f68[i] (catches single-step twins even if 10-step differs)
                    const Bytes* vd = VF->get(fa);
                    int body_twin = NONE;
                    if (vd && vd->size() > 8) {
                        auto bt = N.taunt_by_body.find(Bytes(vd->begin() + 1, vd->end()));
                        if (bt != N.taunt_by_body.end()) {
                            for (int cand : bt->second) if (N.taunt_f68[i].count(cand)) { body_twin = cand; break; }
                        }
                    }
                    if (body_twin != NONE) {
                        slots[i] = { body_twin, 0, 0, 0 };
                        why[i] = "twin";
                        continue;
                    }
                    const int role = (i == 231) ? 1 : (i == 233) ? 2 : (i == 232 || i == 234) ? 3 : 0;
                    const int carrier = (i == 231) ? 11090 : (i == 232) ? 11240 : (i == 233) ? 11310 : (i == 234) ? 11440 : 15060;
                    auto itl = vpw2_taunt_lib.find(fa);
                    int li_idx = -1;
                    if (itl == vpw2_taunt_lib.end()) {
                        Vpw2LibRow row;
                        row.id = strf("vpw2:t%04x", fa);
                        row.b = b; row.fa = fa; row.fd = fa;
                        row.sh0 = MK_END; row.sh1 = false; row.rb = false;
                        li_idx = (int)lib_rows.size();
                        lib_rows.push_back(std::move(row));
                        vpw2_taunt_lib[fa] = li_idx;
                    } else {
                        li_idx = itl->second;
                    }
                    auto itr = vpw2_taunt_role.find(fa);
                    if (itr == vpw2_taunt_role.end() || role < itr->second) vpw2_taunt_role[fa] = role;
                    slots[i] = { carrier, 0, 0, 0 };
                    txt[i] = strf("%s@%d", lib_rows[li_idx].id.c_str(), carrier);
                    lib_rows[li_idx].use.add(carrier);
                    why[i] = "library";
                    continue;
                }
            }

            // 2. Library move ("vpw2:<b>@<on>" or "@<base>/<on>" via RT-1 if pool lacks exact MoveKind)
            int xi = (m % 10 == 0) ? lib_move(b) : -1;
            if (xi >= 0) {
                Vpw2LibRow& x = lib_rows[xi];
                auto want = std::make_pair(x.sh0, x.sh1);
                std::vector<const uint8_t*> B0, B1;
                if (!x.cont.empty()) { B0 = pk(x.cont[0]); B1 = pk(x.cont[1]); }
                auto A = pk(x.fa), D = pk(x.fd);
                using Score = std::tuple<int, int, int, long, int>;
                auto pick_from = [&](const auto& cands_list) -> int {
                    std::optional<std::pair<Score, int>> best;
                    for (int cand : cands_list) {
                        if (cand < 0 || cand >= (int)NM1.size() || NM1[cand] <= 0 || !nm_rec(cand)) continue;
                        if (nm_shape(cand) != want) continue;
                        long pose_pen = 0;
                        if (!x.cont.empty()) {
                            auto cd = cfit(cand, B0, B1, want.first);
                            if (!cd) continue;
                            pose_pen = *cd;
                        } else {
                            std::vector<const uint8_t*> ma, md;
                            if (!N.move_keys(cand, ma, md)) continue;
                            pose_pen = kd(A[0], ma[0]) + kd(D[0], md[0]) + kd(A.back(), ma.back()) + kd(D.back(), md.back());
                        }
                        int rb_pen = ((want.first == MK_SUB || want.first == MK_HOLD) && N.nm_rope_break(cand) != x.rb) ? 1 : 0;
                        int in_can = (N.CAN.count(i) && N.CAN[i].count(cand)) ? 1 : 0;
                        Score sc{ same_steps(b, cand), -rb_pen, in_can, -pose_pen, -cand };
                        if (!best || sc > best->first) best = { sc, cand };
                    }
                    return best ? best->second : NONE;
                };
                int on = NONE;
                auto ip = N.pool.find(i);
                if (ip != N.pool.end()) on = pick_from(ip->second);
                bool used_global = false;
                if (on == NONE && want.first != MK_END) {
                    on = pick_from(N.all_by_kind(want.first));
                    used_global = (on != NONE);
                }
                if (on != NONE) {
                    if (used_global) {
                        int base_m = top[i].m;
                        if (N.CAN.count(i) && !N.CAN[i].count(base_m))
                            for (int c_ : N.CAN[i]) if (c_ != 0 && c_ != 0xFFFF) { base_m = c_; break; }
                        slots[i] = { base_m, sl.f2, sl.f3, sl.f4 };
                        txt[i] = strf("%s@%d/%d", x.id.c_str(), base_m, on);
                        x.use.add(on);
                        why[i] = "library";
                    } else {
                        slots[i] = { on, sl.f2, sl.f3, sl.f4 };
                        if (nm_plays(x, on)) {
                            why[i] = "twin";
                        } else {
                            txt[i] = strf("%s@%d", x.id.c_str(), on);
                            x.use.add(on);
                            why[i] = "library";
                        }
                    }
                    ojson rd = rec_diff(m, on);
                    if (!rd.empty()) recs_out[i] = std::move(rd);
                    if ((want.first == MK_SUB || want.first == MK_HOLD) && N.nm_rope_break(on) != x.rb) {
                        ojson crj = ojson::object(); crj["34"] = rb_patch_byte(on, x.rb);
                        cont_recs[i] = std::move(crj);
                    }
                    continue;
                }
            }

            // 3. Style fallback
            auto [v, how] = fallback(i);
            slots[i].m = v;
            why[i] = how;
        }
        // Standing/winning taunt safety for VPW2: if any slot in 227..230, 235 fell back to common/nearest,
        // repeat the wrestler's own matched standing taunt instead of inheriting another wrestler's taunt.
        {
            int own_s = -1;
            for (int ts : { 227, 228, 229, 230, 235 }) {
                if (why.count(ts) && (why[ts] == "twin" || why[ts] == "library")) { own_s = ts; break; }
            }
            for (int ts : { 227, 228, 229, 230, 235 }) {
                if (why.count(ts) && (why[ts] == "twin" || why[ts] == "library")) continue;
                if (own_s >= 0) {
                    slots[ts] = slots[own_s];
                    txt[ts] = txt[own_s];
                    why[ts] = why[own_s];
                } else {
                    slots[ts] = { 15060, 0, 0, 0 };
                    txt[ts].clear();
                    why[ts] = "common";
                }
            }
        }

        // Slot 224 (Stage Taunt): perform main taunt on stage via a valid file 0x68 list-114 move (13000..13660, never 12990 NONE)
        {
            int stage_m = NONE;
            std::string stage_why;
            for (int ts : { 228, 227, 229, 230, 226 }) {
                const bool ts_own = why.count(ts) && (why[ts] == "twin" || why[ts] == "library");
                if (txt[ts].empty() && N.stage_taunt_set.count(slots[ts].m)) {
                    stage_m = slots[ts].m; stage_why = ts_own ? "twin" : "common";
                    break;
                }
                std::optional<Bytes> b_att;
                if (!txt[ts].empty()) {
                    size_t cpos = txt[ts].find(':'), apos = txt[ts].find('@');
                    if (cpos != std::string::npos && apos != std::string::npos && apos > cpos + 1) {
                        int vb = std::stoi(txt[ts].substr(cpos + 1, apos - cpos - 1));
                        if (0 <= vb && vb < (int)V1.size() && V1[vb] > 0) {
                            const Bytes* d_att = VF->get((uint32_t)V1[vb] + VPW2_ANIM_BASE);
                            if (d_att && d_att->size() > 8) b_att = Bytes(d_att->begin() + 1, d_att->end());
                        }
                    }
                } else if (N.has_anim(slots[ts].m) && N.att(slots[ts].m)) {
                    b_att = *N.att(slots[ts].m);
                }
                if (b_att) {
                    auto sb = N.stage_by_body.find(*b_att);
                    if (sb != N.stage_by_body.end()) {
                        stage_m = sb->second; stage_why = ts_own ? "twin" : "common";
                        break;
                    }
                }
            }
            if (stage_m == NONE && active_lay.count(224) && vp_at.count(224) && vp_at[224].m != 0 && vp_at[224].m != 0xFFFF) {
                int vm224 = vp_at[224].m;
                for (int x : nm_move(vm224)) if (N.stage_taunt_set.count(x)) { stage_m = x; stage_why = "twin"; break; }
                if (stage_m == NONE && 0 <= vm224 && vm224 < (int)V1.size() && V1[vm224] > 0) {
                    const Bytes* d224 = VF->get((uint32_t)V1[vm224] + VPW2_ANIM_BASE);
                    if (d224 && d224->size() > 8) {
                        auto sb = N.stage_by_body.find(Bytes(d224->begin() + 1, d224->end()));
                        if (sb != N.stage_by_body.end()) { stage_m = sb->second; stage_why = "twin"; }
                    }
                }
            }
            if (stage_m == NONE) {
                for (int o : rank) {
                    int v = N.unpacked(o).first[224].m;
                    if (N.stage_taunt_set.count(v) && !st.specific(o, 224, v)) {
                        stage_m = v; stage_why = "style";
                        break;
                    }
                }
            }
            if (stage_m == NONE) {
                std::map<int, int> n224;
                for (int o : st.roster) {
                    if (st.rec[o].first != MAN) continue;
                    int v = N.unpacked(o).first[224].m;
                    if (N.stage_taunt_set.count(v) && !st.specific(o, 224, v)) n224[v]++;
                }
                int best_m = Style::best_of(n224);
                stage_m = (best_m != NONE) ? best_m : N.stage_taunts[0];
                stage_why = "common";
            }
            slots[224].m = stage_m;
            why[224] = stage_why;
        }

        // Abilities: WM2000/VPW2 50 -> No Mercy 55
        std::vector<int> ab = rab;
        for (int j = 0; j < 31; j++) ab[j] = M.wab[j];
        ab[18] = 3; ab[19] = 0;
        for (int j = 31; j < 39; j++) ab[j] = 0;
        for (auto& p : VPW2_AMAP) ab[p[0]] = M.wab[p[1]];
        ab[41] = 0; ab[48] = 0;
        ab[0] = rab[0]; ab[2] = rab[2];

        // Pack moveset + round-trip check
        std::vector<Slot> fixed;
        fixed.reserve(292);
        for (int i = 0; i < 292; i++) {
            Slot s = slots[i];
            if (N.CAN.count(i) && !N.CAN[i].count(s.m)) s.m = top[i].m;
            fixed.push_back(s);
        }
        Bytes packed;
        std::pair<std::vector<Slot>, std::vector<int>> back;
        for (int k = 0; k < 4; k++) {
            packed = N.pack(fixed, ab);
            back = N.unpack(packed);
            std::vector<int> bad_s, bad_a;
            for (int i = 0; i < 292; i++) if (!(back.first[i] == fixed[i])) bad_s.push_back(i);
            for (int j = 0; j < 55; j++) if (back.second[j] != ab[j]) bad_a.push_back(j);
            if (bad_s.empty() && bad_a.empty()) break;
            for (int i : bad_s) fixed[i] = top[i];
            for (int j : bad_a) ab[j] = rab[j];
        }
        std::vector<Slot> fin = back.first;
        for (int i = 0; i < 292; i++)
            if (!N.derived_entries.count(i)) fin[i] = slots[i];

        // Derived entries (grapple variants e + k): RC-12 exact MoveKind carrier lookup (pool step -> global via RT-1)
        for (int e_head : nm_steps.order) {
            if (!active_lay.count(e_head) || !vp_at.count(e_head)) continue;
            int m = vp_at[e_head].m;
            int v = fin[e_head].m;
            if (m == 0 || m == 0xFFFF || v == 0 || v == 0xFFFF) continue;
            std::map<int, int> wsteps;
            auto iv = vp_steps.by_head.find(vpw2_slot_inv(e_head));
            if (iv != vp_steps.by_head.end())
                for (auto& arr : iv->second) wsteps[arr[1]] = arr[2];
            for (auto& arr : nm_steps.by_head.at(e_head)) {
                int d = arr[0], k = arr[1], st_ = arr[2];
                auto iw = wsteps.find(k);
                if (iw == wsteps.end()) continue;
                int nv = v + st_ * k;
                int wv = m + iw->second * k;
                if (wv < 0 || wv >= (int)V1.size() || V1[wv] <= 0) continue;
                int xi = lib_move(wv);
                if (xi < 0) continue;
                Vpw2LibRow& x = lib_rows[xi];
                auto want = std::make_pair(x.sh0, x.sh1);
                std::vector<const uint8_t*> B0, B1;
                if (!x.cont.empty()) { B0 = pk(x.cont[0]); B1 = pk(x.cont[1]); }
                auto A = pk(x.fa), D = pk(x.fd);
                bool nv_ok = (nv >= 0 && nv < (int)NM1.size() && NM1[nv] > 0 && nm_rec(nv) != nullptr &&
                              nm_shape(nv) == want && (x.cont.empty() || cfit(nv, B0, B1, want.first).has_value()));
                int on = nv_ok ? nv : NONE;
                if (on == NONE) {
                    using DScore = std::tuple<int, int, int, long, int>;
                    std::optional<std::pair<DScore, int>> best_d;
                    auto ip = N.pool.find(e_head);
                    if (ip != N.pool.end()) {
                        for (int b_cand : ip->second) {
                            int s_cand = b_cand + st_ * k;
                            if (s_cand < 0 || s_cand >= (int)NM1.size() || NM1[s_cand] <= 0 || !nm_rec(s_cand)) continue;
                            if (nm_shape(s_cand) != want) continue;
                            long pose_pen = 0;
                            if (!x.cont.empty()) {
                                auto cd = cfit(s_cand, B0, B1, want.first);
                                if (!cd) continue;
                                pose_pen = *cd;
                            } else {
                                std::vector<const uint8_t*> ma, md;
                                if (!N.move_keys(s_cand, ma, md)) continue;
                                pose_pen = kd(A[0], ma[0]) + kd(D[0], md[0]) + kd(A.back(), ma.back()) + kd(D.back(), md.back());
                            }
                            int rb_pen = ((want.first == MK_SUB || want.first == MK_HOLD) && N.nm_rope_break(s_cand) != x.rb) ? 1 : 0;
                            int in_can = (N.CAN.count(e_head) && N.CAN[e_head].count(b_cand)) ? 1 : 0;
                            DScore sc{ same_steps(m - m % 10, b_cand), -rb_pen, in_can, -pose_pen, -s_cand };
                            if (!best_d || sc > best_d->first) best_d = { sc, s_cand };
                        }
                    }
                    if (best_d) on = best_d->second;
                }
                if (on == NONE && want.first != MK_END) {
                    using GScore = std::tuple<int, long, int>;
                    std::optional<std::pair<GScore, int>> best_g;
                    for (int s_cand : N.all_by_kind(want.first)) {
                        if (s_cand < 0 || s_cand >= (int)NM1.size() || NM1[s_cand] <= 0 || !nm_rec(s_cand)) continue;
                        if (nm_shape(s_cand) != want) continue;
                        auto cd = cfit(s_cand, B0, B1, want.first);
                        if (!cd) continue;
                        int rb_pen = ((want.first == MK_SUB || want.first == MK_HOLD) && N.nm_rope_break(s_cand) != x.rb) ? 1 : 0;
                        GScore sc{ -rb_pen, -*cd, -s_cand };
                        if (!best_g || sc > best_g->first) best_g = { sc, s_cand };
                    }
                    if (best_g) on = best_g->second;
                }
                if (on == NONE) continue;
                fin[d].m = on;
                if (on != nv || !nm_plays(x, on)) {
                    txt[d] = strf("%s@%d", x.id.c_str(), on);
                    x.use.add(on);
                    why[d] = "library";
                }
                ojson rd = rec_diff(wv, on);
                if (!rd.empty()) recs_out[d] = std::move(rd);
                if ((want.first == MK_SUB || want.first == MK_HOLD) && N.nm_rope_break(on) != x.rb) {
                    ojson crj = ojson::object(); crj["34"] = rb_patch_byte(on, x.rb);
                    cont_recs[d] = std::move(crj);
                }
            }
        }

        // Winning taunt (slot 235): turnbuckle-only -> standing taunt
        std::string win;
        {
            int w_m = fin[235].m;
            if (!txt[235].empty()) {
                size_t atp = txt[235].find('@');
                if (atp != std::string::npos) w_m = std::stoi(txt[235].substr(atp + 1));
            }
            auto ts = N.taunt_slots.find(w_m);
            if (ts != N.taunt_slots.end() && ts->second == std::set<int>{ 232 }) {
                for (int s : { 228, 229, 230 }) {
                    if (!txt[s].empty() || (fin[s].m != 0 && fin[s].m != 0xFFFF)) {
                        std::string old_s = !txt[235].empty() ? txt[235] : std::to_string(fin[235].m);
                        std::string new_s = !txt[s].empty() ? txt[s] : std::to_string(fin[s].m);
                        win = strf("; winning taunt (slot 235) %s, a turnbuckle taunt, made his standing taunt %s",
                                   old_s.c_str(), new_s.c_str());
                        fin[235].m = fin[s].m;
                        txt[235] = txt[s];
                        break;
                    }
                }
            }
        }

        std::map<std::string, int> cnt;
        for (auto& [s, y] : why) cnt[y]++;
        int own = cnt["twin"] + cnt["library"];
        if (own == 0) fail("vpw2moves: %s has no move of his own", e.sid.c_str());
        std::string about = strf(
            "his moveset, slot by slot, from Virtual Pro Wrestling 2's (tools\\romimport\\vpw2moves.py): "
            "[move, flag, flag, flag] per slot 0-291 -- %d slots play his own Virtual Pro Wrestling 2 move "
            "(%d exact No Mercy twins, %d in movelib_vpw2.bin as \"vpw2:<move>@<No Mercy move>\"), "
            "%d style fallbacks, %d taunt fallbacks, %d generic; nearest No Mercy style ordinal %d; "
            "\"records\": Virtual Pro Wrestling 2's own record values where they differ",
            own, cnt["twin"], cnt["library"], cnt["style"], cnt["common"], cnt["generic"], rank[0]);
        about += win;

        ojson mj = ojson::object();
        mj["about"] = about;
        ojson sl = ojson::array();
        for (int s = 0; s < 292; s++) {
            ojson a = ojson::array();
            if (txt[s].empty()) a.push_back(fin[s].m); else a.push_back(txt[s]);
            a.push_back(fin[s].f2); a.push_back(fin[s].f3); a.push_back(fin[s].f4);
            sl.push_back(a);
        }
        mj["slots"] = sl;
        mj["abilities"] = back.second;
        if (!recs_out.empty() || !cont_recs.empty()) {
            ojson ro = ojson::object();
            for (auto& [k, v] : recs_out) ro[std::to_string(k)] = v;
            for (auto& [k, v] : cont_recs) ro["c" + std::to_string(k)] = v;
            mj["records"] = ro;
        }
        WtManMoves out;
        out.moves_json = py_dumps(mj);
        out.moveset = hex_of(packed);
        out.abilities = back.second;
        out.nearest = rank[0];
        ojson c = ojson::object();
        c["own"] = own; c["twin"] = cnt["twin"]; c["library"] = cnt["library"];
        c["style"] = cnt["style"]; c["common"] = cnt["common"]; c["generic"] = cnt["generic"];
        c["empty"] = cnt["empty"]; c["engine"] = cnt["engine"]; c["nearest"] = cnt["nearest"];
        out.counts = c;
        res.men.push_back({ e.sid, out });
    }

    // Finalize library rows: keep only rows actually used, assign base = most common @on, add double-team 3rd role
    std::vector<LibRow> final_rows;
    for (Vpw2LibRow& x : lib_rows) {
        if (x.use.items.empty()) continue;
        x.base = (uint32_t)x.use.most();
        bool dt = false;
        for (int s : { 163, 164, 165 }) {
            auto ic = N.CAN.find(s);
            if (ic != N.CAN.end() && ic->second.count((int)x.base)) { dt = true; break; }
        }
        if (dt && AN.ok(x.fa + 2)) {
            int nm_b = (int)x.base;
            if (0 <= nm_b && nm_b < (int)NM1.size() && NM1[nm_b] > 0 && NF->get((uint32_t)NM1[nm_b] + 0x3322 + 2))
                x.fx.push_back(x.fa + 2);
        }
        LibRow r;
        r.id = x.id; r.base = x.base; r.ground = x.ground;
        r.fa = x.fa; r.fd = x.fd; r.cont = x.cont; r.fx = x.fx;
        final_rows.push_back(std::move(r));
    }

    res.library = movelib_bytes(final_rows, [&](uint32_t f) -> std::pair<Bytes, Bytes> {
        auto out = AN(f);
        auto it = vpw2_taunt_role.find(f);
        if (it != vpw2_taunt_role.end() && !out.first.empty() && out.second.size() == 36) {
            if (it->second == 2) {
                if ((out.first[0] >> 2) != 9) out.first[0] = (uint8_t)((9u << 2) | (out.first[0] & 3u));
                out.second[0] = 0x04;
                out.second[1] = 0x00;
            } else {
                const int k = out.first[0] >> 2;
                if (k >= 20 || k == 6 || k == 4 || k == 7 || k == 8 || k == 10)
                    out.first[0] = (uint8_t)(0x04u | (out.first[0] & 3u));
                out.second[0] = 0x00;
                out.second[1] = 0x00;
            }
        }
        return out;
    });
    res.library_moves = final_rows.size();
    return res;
}

}  // namespace ri
