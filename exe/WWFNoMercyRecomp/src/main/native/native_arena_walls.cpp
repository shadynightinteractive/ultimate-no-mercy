// native_arena_walls.cpp -- each arena's own walls (the collision of the match overlay, ovl_e), taken natively (wwe13 step 3,
// 2026-11-29). The mod's MIPS edits of the collision functions are gone (mod/gen/patches.py); those functions run the game's
// own code, converted and proved, reading the arena's walls the way the game's own code reads data:
//   - through lift_bases (tools/lift/table_bases.py, native_overrides.json "bases"; each transform proved identical at the
//     defaults and tested; the functions released from the originals tier, lifted_origtier.inc): the zone lists the code
//     names by address (the announce table's top, planes, the aisle, the far plane, the table top's record, the table
//     break's relink, func_80140FD4's eight fixed lists), and the ring's zone table 0x8014D290 (func_8012CB8C, 8012D58C) --
//     the arena's own copy of that table, made here from the game's (the ROM's ovl_e: 19 rows of four quadrant lists), its
//     row 0 the arena's own quadrant lists;
//   - in two functions of ours, whole native overrides (our own copies of their converted text, changed where the table row
//     was read; proved play-identical by lockstep parity): the CPU's look ahead (func_8012D82C: row 0 of 0x8014DA2C, the arena's
//     look list) and the floor zones (func_8012DDD8: row 0 of 0x8014DA6C, the arena's floor zones).
// Which walls are in play is this file's to say ("in play" below): the set mod/src/arena.c keeps for the arena it built (it
// tells the exe where its variables are each time they change: recomp_arcade_arena_walls), or -- for a folder arena with its
// own barricade ("walls" in its arena.json: Raw '98 as the game makes it from the player's own WWE '13 disc) -- that arena's
// OWN copies of those records, spans and lists, made here from the set it is based on (its records' corners moved by the
// three maps of docs/WWE13.md step 3), in a block of game memory of the exe's own; nothing of the based-on arena's is
// changed. The mod's remaining readers ask for the walls in play too (recomp_arcade_arena_wall; mod src/arena.c
// arena_wall_in_play), and the ring-and-stage walk reads them natively (native_ringstage.cpp).
//
// Reader's map of this file:
//   - InPlay / var(): the set of wall lists currently used by the match collision code
//   - make_zone_table(): the arena's private copy of the ring zone table
//   - WallMaps / Copier: deep-copy the wall records, spans and lists of the based-on arena
//     while stretching their corners to a folder arena's own barricade size
//   - splice_barricade() / splice_walk(): replace parts of that copy with a curved
//     barricade and with the arena's own entrance walk, props and raised floors
//   - walls_look_ahead() / floor_zone_at(): the two collision routines overridden natively
// Terms: a "record" is one 0x30-byte wall quad (four s16 corners, a unit normal at +0x18,
// id/flags/kind at +0x24..0x28, next-record link at +0x2C); a "span" is a {first, last}
// pair of records walked through the links; a "list" is a zero-terminated array of spans.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include "native_hiac.h"
#include <cstring>
#include <map>
#include <string>
#include <vector>
#include "json/json.hpp"
#include "native_direct_call.h"
#include "../crowd_brawl_layout.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "nm_globals.h"
#include "librecomp/game.hpp"
#include "librecomp/helpers.hpp"
#include "librecomp/overlays.hpp"
#include "lifted_overrides.h"
#include "lift_bases.h"

bool arcade_arenas_walls_in_play(int16_t w[6]);            // (arcade_arenas.cpp: the folder arena in play's own barricade)
bool arcade_arenas_no_stage();                             // (arcade_arenas.cpp: ring-only arena with closed +z barricade)
bool arcade_arenas_outdoor_active();                       // (arcade_arenas.cpp: outdoor arena e.g. Tribute to the Troops)
std::vector<std::array<int, 4>> arcade_arenas_crowd_props(); // (arcade_arenas.cpp: optional arena.json["crowd_props"])
bool arcade_arenas_no_table();                             // (arcade_arenas.cpp: no announce table on -z barricade)
bool arcade_arenas_no_steps();                             // (arcade_arenas.cpp: no steel ring steps at corners)
bool arena_without_table();                                // (native_arena_copies.cpp: built-in or folder no-table arena)
const nlohmann::json* arcade_arenas_walk_in_play();         // (arcade_arenas.cpp: its own walk, wwe13/wwe13_walk.h; null none)
const nlohmann::json* arcade_arenas_barricade_in_play();    // (arcade_arenas.cpp: its own curved barricade polyline; null none)
bool arcade_arenas_classic_wwe13_active();                  // (arcade_arenas.cpp: classic No Mercy square barricade & 2D crowd in WWE '13 arena)
uint32_t arcade_packs_native_block(uint32_t bytes);         // (arcade_packs.cpp: game memory of the exe's own)

namespace {

// arena.c's walls_vars[]: the address of each variable, in this order, then the table's word count
enum { WALL_Q, WALL_LOOK, WALL_TOP, WALL_T28, WALL_T30, WALL_AISLE, WALL_PLANE, WALL_REC_TOP, WALL_BRK_VAL, WALL_BRK_AT,
       WALL_BRK_ZONE, WALL_FLOOR, WALL_FIX, WALL_COUNT };
constexpr u32 ZONE_TABLE = nm::addr::ring_zone_table, ZONE_ROWS = 19;   // the ring's zone table: 16 bytes a row, 19 rows (the ROM's ovl_e)
constexpr u32 OVL_E_RAM = nm::addr::overlay_e_vram, OVL_E_ROM = 0x144BE0u;   // the match overlay, where it runs and where it is in the ROM
// Stock ovl_e ring-apron spans with steps (G_APRON_Q) and the 12 contiguous step-less apron records (ids 29..40).
constexpr u32 kGameApronSpans[4] = { 0x80147AB8u, 0x80147AC0u, 0x80147AC8u, 0x80147AD0u };
constexpr u32 kGameSteplessRecBase = 0x801475A0u;
// Wall record layout: size of one 0x30-byte wall quad record.
constexpr u32 REC_SIZE = 0x30u;
// Safety cap on how many links a span walk may follow.
constexpr int SPAN_STEPS = 4096;
u32 vars = 0;                             // arena.c's table, 0 until it is first told
// QA logging is on when the WCW_QA_STATE environment variable exists; `told` counts updates.
const bool qa = std::getenv("WCW_QA_STATE") != nullptr;
unsigned told = 0;

// The walls in play: v[k] for each WALL_ but WALL_FIX; fix[8] the eight fixed lists; fix_at the array they are in.
struct InPlay {
    u32 v[WALL_COUNT] = {};
    u32 fix[8] = {};
    u32 fix_at = 0;
    bool own = false;
    u32 t2_zone_top = 0;
    u32 t2_zone_t28 = 0;
    u32 t2_rec_top = 0;
    u32 t2_brk_at = 0;
    u32 t2_brk_val = 0;
    u32 t2_brk_zone = 0;
    u32 t2_floor_slot = 0;
    bool hiac_walls_active = false;
    u32 hiac_door_rec_in = 0;
    u32 hiac_door_rec_out = 0;
    u32 hiac_breach_rec_in = 0;
    u32 hiac_breach_rec_out = 0;
    u32 hiac_breach_left_rec_in = 0;
    u32 hiac_breach_left_rec_out = 0;
    u32 hiac_px_panel_rec_in = 0;
    u32 hiac_px_panel_rec_out = 0;
    u32 hiac_nx_panel_rec_in = 0;
    u32 hiac_nx_panel_rec_out = 0;
    u32 hiac_hole_recs[4][4] = {};
    native::HiacDims hiac_dims{};
    bool crowd_brawl_active = false;
    f32 ramp_z0 = 620.0f;
    f32 ramp_half_x = 265.0f;
    std::vector<std::pair<f32, f32>> bar_poly_in;
    std::vector<std::pair<f32, f32>> bar_poly_out;
} play;

// Reads wall variable `k` through the mod's table of variable addresses (0 before the
// table has been supplied).
u32 var(int k) { return vars ? static_cast<u32>(nm::ref<u32>(nm::ref<u32>(vars + 4u * (u32)k))) : 0u; }

// ---- the arena's own zone table: the game's, from the ROM, its row 0 the arena's quadrant lists -------------------------------
u32 zone_copy = 0;                        // its place (the exe's block); 0 until made
// Builds (or refreshes) the arena's copy of the 19-row ring zone table straight from the
// ROM image, then overwrites row 0 with the quadrant lists that are in play.
void make_zone_table() {
    if (!zone_copy) zone_copy = arcade_packs_native_block(ZONE_ROWS * 16u);
    const std::span<const uint8_t> rom = recomp::get_rom();
    const u32 at = OVL_E_ROM + (ZONE_TABLE - OVL_E_RAM);
    if (rom.size() < at + ZONE_ROWS * 16u) { std::fprintf(stderr, "[arena walls] the ROM has no zone table at 0x%X\n", at); return; }
    for (u32 k = 0; k < ZONE_ROWS * 4u; k++) {
        const uint8_t* b = rom.data() + at + 4u * k;
        nm::ref<u32>(zone_copy + 4u * k) = (u32)b[0] << 24 | (u32)b[1] << 16 | (u32)b[2] << 8 | b[3];
    }
    const u32 q = play.v[WALL_Q];
    if (q) for (u32 k = 0; k < 4; k++) nm::ref<u32>(zone_copy + 4u * k) = nm::ref<u32>(q + 4u * k);   // (row 0: the ring venues')
}

// (QA: once, with the match overlay in: the copy's rows 1..18 are the overlay's own, row 0 the arena's lists in play)
void check_zone_table() {
    static bool done = false;
    if (done) return;
    done = true;
    u32 same = 0, row0 = 0;
    for (u32 k = 4; k < ZONE_ROWS * 4u; k++) same += static_cast<u32>(nm::ref<u32>(zone_copy + 4u * k)) == static_cast<u32>(nm::ref<u32>(ZONE_TABLE + 4u * k));
    for (u32 k = 0; k < 4; k++)
        row0 += static_cast<u32>(nm::ref<u32>(zone_copy + 4u * k)) == (play.v[WALL_Q] ? static_cast<u32>(nm::ref<u32>(play.v[WALL_Q] + 4u * k)) : static_cast<u32>(nm::ref<u32>(ZONE_TABLE + 4u * k)));
    std::fprintf(stderr, "[arena walls] the arena's zone table at %08X: rows 1..%u the overlay's in %u of %u words, row 0 the arena's in %u of 4\n",
                 zone_copy, ZONE_ROWS - 1, same, (ZONE_ROWS - 1) * 4u, row0);
}

// ---- a folder arena's own barricade (docs/WWE13.md step 3) -----------------------------------------------------------------------
u32 own_block = 0, own_used = 0;
constexpr u32 OWN_BYTES = 0x30000u;
// Bump-allocates `bytes` (rounded up to 16) from the arena's private block of game
// memory. Returns 0 when the block is full.
u32 own_take(u32 bytes) {
    if (!own_block) own_block = arcade_packs_native_block(OWN_BYTES);
    bytes = (bytes + 15u) & ~15u;
    if (own_used + bytes > OWN_BYTES) return 0;
    const u32 at = own_block + own_used;
    own_used += bytes;
    return at;
}
int map_span(int a, int lo, int from, int to) {      // (|a|: lo..from onto lo..to, beyond moved to - from)
    if (a <= lo) return a;
    if (a <= from) return lo + (int)((long long)(a - lo) * (to - lo) / (from - lo));
    return a + (to - from);
}
// The three stretch maps for a folder arena's barricade: x from/to, +z from/to and
// -z from/to, plus optional aisle and announce-table adjustments.
struct WallMaps {
    int xf, xt, pf, pt, mf, mt;
    int af = 0, at = 0;      // (wwe13scale: with the arena's own walk, the aisle's opening x +-af onto its own +-at, the barricade
                             //  beside it to 455 between; the ring inside 455 never)
    int table_dz = 0;        // -z shift for announce table walls when -z barricade expands (-(mt - mf))
    int table_dx = 0;        // collision X shift for main announce table (screen-left: kTable1ColX)
    // Maps a wall corner's x. Near the aisle opening (z beyond 455) the aisle half-width
    // is remapped instead; far up the ramp (z beyond 1500) x is left alone.
    int x(int x, int z) const {
        const int ax = x < 0 ? -x : x;
        if (af > 0 && z > 455 && ax < 455) {
            const int a = ax <= af ? ax * at / af : at + (int)((long long)(ax - af) * (455 - at) / (455 - af));
            return x < 0 ? -a : a;
        }
        if (z > 1500) return x;
        int a = map_span(ax, xf - 75, xf, xt); return x < 0 ? -a : a;
    }
    // Maps a wall corner's z: the -z side and the +z side use their own spans, and the
    // stretch fades back to nothing by z = 1500.
    int z(int z) const {
        if (z < 0) return -map_span(-z, mf - 75, mf, mt);
        const int lo = pf - 75;
        if (z <= pf) return map_span(z, lo, pf, pt);
        if (z <= 1500) return pt + (int)((long long)(z - pf) * (1500 - pt) / (1500 - pf));
        return z;
    }
};
// Returns 0..3 when `s` is one of the four stock ring-apron spans (G_APRON_Q), else -1.
int game_apron_span_index(u32 s) {
    for (int q = 0; q < 4; ++q) {
        if (s == kGameApronSpans[q]) return q;
    }
    return -1;
}

// The copies: every record, span and list the set in play reaches (the based-on arena's, in the mod's memory, and the game's
// own the set shares, in the overlay) gets a copy of its own, its records' corners moved; nothing they are copied from changes.
struct Copier {
    WallMaps wm;
    bool no_steps = false;
    u32 stepless_apron[4] = {};
    std::map<u32, u32> rec, span, list;
    u32 moved = 0;
    bool ok = true;
    // True for a word-aligned address in the memory range where the mod's wall data lives;
    // only such addresses are copied, anything else is shared as-is.
    static bool mods(u32 a) { return a >= nm::consts::Memory::kRdramMin && a < 0x81800000u && !(a & 3u); }
    // Returns the private copy of wall record `r` (made on first request) with its corners
    // run through the stretch maps and its normal recomputed if any corner moved.
    u32 record(u32 r) {
        if (!mods(r)) return r;
        auto it = rec.find(r);
        if (it != rec.end()) return it->second;
        const u32 c = own_take(REC_SIZE);
        if (!c) { ok = false; return r; }
        rec[r] = c;
        const auto src_rec = nm::view::WallRecordView::from(r);
        const auto dst_rec = nm::view::WallRecordView::from(c);
        for (u32 k = 0; k < REC_SIZE; k += 4) nm::ref<u32>(c + k) = nm::ref<u32>(r + k);
        // Read the four corners; announce-table records get fixed X/Z shifts instead of the barricade stretch map.
        s16 cr[12], m[12];
        bool changed = false;
        const u16 rid = src_rec.wall_number();
        const bool is_tbl_z = wm.table_dz != 0 && (rid == 25u || rid == 26u || rid == 27u || (rid >= 78u && rid <= 82u) || rid == 85u || rid == 86u);
        const bool is_tbl_x = wm.table_dx != 0 && (rid == 25u || rid == 26u || rid == 27u || (rid >= 78u && rid <= 84u));
        for (u32 k = 0; k < 12; k++) cr[k] = nm::ref<s16>(r + 2u * k);
        for (u32 p = 0; p < 4; p++) {
            int mx = is_tbl_x ? (cr[3 * p] + wm.table_dx) : wm.x(cr[3 * p], cr[3 * p + 2]);
            int mz = wm.z(cr[3 * p + 2]);
            if (is_tbl_z && (cr[3 * p + 2] == -455 || cr[3 * p + 2] == -600)) mz = cr[3 * p + 2] + wm.table_dz;
            m[3 * p] = (s16)mx; m[3 * p + 1] = cr[3 * p + 1]; m[3 * p + 2] = (s16)mz;
            changed |= m[3 * p] != cr[3 * p] || m[3 * p + 2] != cr[3 * p + 2];
        }
        if (changed) {
            moved++;
            for (u32 k = 0; k < 12; k++) nm::ref<s16>(c + 2u * k) = m[k];
            // (the normal from the moved corners, as gen/arenas_walls.py unit_normal; turned the old one's way)
            const float ax = float(m[3] - m[0]), ay = float(m[4] - m[1]), az = float(m[5] - m[2]);
            const float bx = float(m[6] - m[0]), by = float(m[7] - m[1]), bz = float(m[8] - m[2]);
            float nx = ay * bz - az * by, ny = az * bx - ax * bz, nz = ax * by - ay * bx;
            const float l = std::sqrt(nx * nx + ny * ny + nz * nz);
            if (l > 0.0f) {
                nx /= l; ny /= l; nz /= l;
                const float ox = src_rec.normal_x(), oy = src_rec.normal_y(), oz = src_rec.normal_z();
                if (nx * ox + ny * oy + nz * oz < 0.0f) { nx = -nx; ny = -ny; nz = -nz; }
                dst_rec.normal_x() = nx; dst_rec.normal_y() = ny; dst_rec.normal_z() = nz;
            }
        }
        return c;
    }
    // (each copy's chain word: the next record's copy -- every record a span walks to is copied, so only a span's last record
    //  can keep the word it had, which no walk follows past it)
    void link() {
        for (const auto& [from, to] : rec) {
            const auto it = rec.find(static_cast<u32>(nm::view::WallLinkRecView::from(from).next_u()));
            if (it != rec.end()) nm::view::WallLinkRecView::from(to).next_u() = it->second;
        }
    }
    // Returns the private copy of span `s`, copying its first/last records and every record
    // the link walk between them reaches. Stock ring-apron spans (G_APRON_Q) are never stretched
    // by WallMaps (ring apron is inside +-378 < 455): when the arena has no steps they map to
    // the step-less apron spans, and when it has steps they stay live ROM spans so step-pickup
    // relinking (otf_relink_walls_for_broken_object) removes step collision cleanly.
    u32 spn(u32 s) {
        const int aq = game_apron_span_index(s);
        if (aq >= 0) return no_steps ? stepless_apron[aq] : s;
        if (!mods(s)) return s;
        auto it = span.find(s);
        if (it != span.end()) return it->second;
        const u32 c = own_take(8);
        if (!c) { ok = false; return s; }
        span[s] = c;
        const auto src_span = nm::view::U32PairView::from(s);
        const u32 first = src_span.first(), last = src_span.second();
        if (!mods(first) || !mods(last)) {
            std::fprintf(stderr, "[arena walls] a span at %08X has invalid record endpoints (%08X, %08X)\n", s, first, last);
            ok = false;
            return s;
        }
        const auto dst_span = nm::view::U32PairView::from(c);
        dst_span.first() = record(first);
        dst_span.second() = record(last);
        u32 r = first;                                  // (every record the game's walk from first to last reaches)
        for (int k = 0; k < SPAN_STEPS && mods(r) && r != last; k++) { record(r); r = nm::view::WallLinkRecView::from(r).next_u(); }
        if (r != last) { std::fprintf(stderr, "[arena walls] a span at %08X doesn't reach its last record\n", s); ok = false; }
        return c;
    }
    // Returns the private copy of the zero-terminated span list `l` (each span copied too).
    u32 lst(u32 l) {
        if (!mods(l)) return l;
        auto it = list.find(l);
        if (it != list.end()) return it->second;
        u32 n = 0;
        while (n < 256 && nm::ref<u32>(l + 4u * n) != 0u) n++;
        const u32 c = own_take(4u * (n + 1));
        if (!c) { ok = false; return l; }
        list[l] = c;
        list_n[l] = n + 1;
        for (u32 k = 0; k < n; k++) nm::ref<u32>(c + 4u * k) = spn(nm::ref<u32>(l + 4u * k));
        nm::ref<u32>(c + 4u * n) = 0u;
        return c;
    }
    std::map<u32, u32> list_n;     // (each list copied: its words, the 0 too)
    u32 inside(u32 a) const {      // (an address inside something copied: the same place in its copy; 0 when none)
        for (const auto& [from, to] : rec) if (a >= from && a < from + REC_SIZE) return to + (a - from);
        for (const auto& [from, to] : span) if (a >= from && a < from + 8u) return to + (a - from);
        for (const auto& [from, to] : list) if (a >= from && a < from + 4u * list_n.at(from)) return to + (a - from);
        return 0;
    }
};

// ---- (wwe13scale 2026-11-30) a folder arena's own walk, made from its own pieces (wwe13/wwe13_walk.h) -------------------------
// The based-on arena's set (gen/arenas_walls.py arena_set, ringstage) holds its own stage's walk: the path from the aisle's mouth
// round its stage (records 21 .. 11 between the barricade's 20 and 12), its props (closed loops, their spans in the quadrant-0
// lists: zq0 after its barricade and apron, fix0 / fix4 after the floor, the skirt or apron and the barricade), and its raised
// ground (the floor ring 55 .. 56, 55 the aisle's floor to the first strip). In the arena's own copies, those are the arena's
// own walk's, made here as arena_set makes them from a walk (rs_wall, rs_floors' records); nothing of the based-on stage's walk
// is reached any more. Read by the game's collision code as every arena's (the zone lists in play).
// Allocates a new wall record from four corners (12 values), computes its unit normal
// from the first three corners, and stores id, flags and kind. Returns 0 if out of room.
u32 put_rec(const int c[12], u16 id, u16 fl, u16 kind) {
    const u32 r = own_take(REC_SIZE);
    if (!r) return 0;
    const auto rec = nm::view::WallRecordView::from(r);
    for (u32 k = 0; k < REC_SIZE; k += 4) nm::ref<u32>(r + k) = 0u;
    for (u32 k = 0; k < 12; k++) nm::ref<s16>(r + 2u * k) = static_cast<s16>(c[k]);
    // (the normal from the corners, gen/arenas_walls.py unit_normal)
    const double ax = c[3] - c[0], ay = c[4] - c[1], az = c[5] - c[2], bx = c[6] - c[0], by = c[7] - c[1], bz = c[8] - c[2];
    double n[3] = { ay * bz - az * by, az * bx - ax * bz, ax * by - ay * bx };
    const double l = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    rec.normal_x() = l > 0 ? float(n[0] / l) : 0.0f;
    rec.normal_y() = l > 0 ? float(n[1] / l) : 0.0f;
    rec.normal_z() = l > 0 ? float(n[2] / l) : 0.0f;
    rec.wall_number() = id; rec.kind() = fl; rec.flags() = kind;
    return r;
}
// a wall along a-b, the walkable side on its right (rs_wall): both X and Z push direction bits when present (matching stock NM diagonal corners)
u32 put_wall(int ax, int az, int bx, int bz, u16 id, u16 cls, u16 kind, int top_y = 1000) {
    const float dx = float(bx - ax), dz = float(bz - az);
    const float l = std::sqrt(dx * dx + dz * dz);
    const float nx = l > 0.0f ? dz / l : 0.0f, nz = l > 0.0f ? -dx / l : 0.0f;
    u16 d = 0u;
    if (nx < -0.05f) d |= 0x0100u; else if (nx > 0.05f) d |= 0x0200u;
    if (nz >  0.05f) d |= 0x0400u; else if (nz < -0.05f) d |= 0x0800u;
    const int c[12] = { ax, top_y, az, bx, top_y, bz, bx, 0, bz, ax, 0, az };
    return put_rec(c, id, u16(d | cls), kind);
}
// Finds the copied record whose id field equals `id` (0 if there is none).
u32 copy_of_id(const Copier& c, u16 id) {
    for (const auto& [from, to] : c.rec) if (nm::view::WallRecordView::from(to).wall_number() == id) return to;
    return 0;
}
u32 list_with(u32 old, u32 keep, const std::vector<u32>& add) {      // (a list: the first `keep` spans of old, then add, then 0)
    const u32 l = own_take(4u * (keep + (u32)add.size() + 1u));
    if (!l) return 0;
    u32 n = 0;
    for (; n < keep; n++) nm::ref<u32>(l + 4u * n) = nm::ref<u32>(old + 4u * n);
    for (u32 s : add) nm::ref<u32>(l + 4u * n++) = s;
    nm::ref<u32>(l + 4u * n) = 0u;
    return l;
}
u32 list_append(u32 old, const std::vector<u32>& add) {
    if (add.empty()) return old;
    u32 keep = 0;
    while (old && keep < 128 && nm::ref<u32>(old + 4u * keep) != 0u) keep++;
    return list_with(old, keep, add);
}
// Rewrites a record as an upright wall from (ax, az) to (bx, bz) of height `top_y`,
// recomputes its normal AND updates rec.kind() push-direction bits (0x0100..0x0800) so
// dynamically activated walls (e.g. broken HIAC roof-hole loops) push wrestlers properly!
void set_rec_xz(u32 r, int ax, int az, int bx, int bz, int top_y = 100) {
    const auto rec = nm::view::WallRecordView::from(r);
    const int c[12] = { ax, top_y, az, bx, top_y, bz, bx, 0, bz, ax, 0, az };
    for (u32 k = 0; k < 12; k++) nm::ref<s16>(r + 2u * k) = static_cast<s16>(c[k]);
    const double vx = c[3] - c[0], vy = c[4] - c[1], vz = c[5] - c[2], wx = c[6] - c[0], wy = c[7] - c[1], wz = c[8] - c[2];
    double n[3] = { vy * wz - vz * wy, vz * wx - vx * wz, vx * wy - vy * wx };
    const double l = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    const float nx = l > 0 ? float(n[0] / l) : 0.0f;
    const float ny = l > 0 ? float(n[1] / l) : 0.0f;
    const float nz = l > 0 ? float(n[2] / l) : 0.0f;
    rec.normal_x() = nx;
    rec.normal_y() = ny;
    rec.normal_z() = nz;
    u16 dir_bits = 0u;
    if (nx < -0.05f) dir_bits |= 0x0100u; else if (nx > 0.05f) dir_bits |= 0x0200u;
    if (nz >  0.05f) dir_bits |= 0x0400u; else if (nz < -0.05f) dir_bits |= 0x0800u;
    rec.kind() = static_cast<u16>((static_cast<u16>(rec.kind()) & 0xF0FFu) | dir_bits);
}
// Clones a copied wall record shifted in X by `dx` with a new wall ID.
u32 clone_rec_shift_x(u32 src, int dx, u16 new_id) {
    if (!src) return 0u;
    const u32 dst = own_take(REC_SIZE);
    if (!dst) return 0u;
    for (u32 i = 0; i < REC_SIZE; i += 4u) nm::ref<u32>(dst + i) = nm::ref<u32>(src + i);
    for (int k = 0; k < 4; k++) {
        const s16 x = nm::ref<s16>(dst + static_cast<u32>(k * 6));
        nm::ref<s16>(dst + static_cast<u32>(k * 6)) = static_cast<s16>(x + dx);
    }
    nm::view::WallRecordView::from(dst).wall_number() = new_id;
    nm::view::WallLinkRecView::from(dst).next_u() = 0u;
    return dst;
}

// Splices dual announce tables (screen-right blank Table 2 + walkable center gap + screen-left main Table 1)
// across the -Z back barricade between r15 (at bax, baz) and r17 (at bbx, bbz). Both tables are independently
// climbable, walkable, and breakable: breaking Table 1 relinks t_gap.next -> r16 (r16.next = r28), while
// breaking Table 2 relinks r24.next -> t2_brk_wall (t2_brk_wall.next = t_gap).
bool splice_dual_tables(Copier& c, InPlay& o, u32 r15, u32 r16, u32 r17, int bax, int baz, int bbx, int bbz, std::string& why) {
    const u32 r24 = copy_of_id(c, 24), r25 = copy_of_id(c, 25), r26 = copy_of_id(c, 26);
    const u32 r27 = copy_of_id(c, 27), r28 = copy_of_id(c, 28);
    if (!r15 || !r16 || !r17 || !r24 || !r25 || !r26 || !r27 || !r28) return true;
    const int hw = nm::consts::AnnounceTables::kColHalfWidth;
    const int t1_col_x = nm::consts::AnnounceTables::kTable1ColX;
    const int t2_col_x = native::hiac_table2_col_x();
    const int t1_lo = t1_col_x - hw;  // -278 (screen-left outer edge)
    const int t1_hi = t1_col_x + hw;  // -52  (screen-left inner gap edge)
    const int t2_lo = t2_col_x - hw;  // +52 normal / -33 HIAC (screen-right inner gap edge)
    const int t2_hi = t2_col_x + hw;  // +278 normal / +193 HIAC (screen-right outer edge)
    const int front_z = -455 + c.wm.table_dz;
    if (bax <= t2_hi + 20 || bbx >= t1_lo - 20) {
        why = "back barricade too narrow for dual tables";
        return false;
    }
    const u32 t2_right    = put_wall(t2_hi, baz, t2_hi, front_z, 970, 0x0008, 0x01D9, 100);
    const u32 t2_front    = put_wall(t2_hi, front_z, t2_lo, front_z, 971, 0x0008, 0x01D9, 100);
    const u32 t2_left     = put_wall(t2_lo, front_z, t2_lo, baz, 972, 0x0008, 0x01D9, 100);
    const u32 t2_brk_wall = put_wall(t2_hi, baz, t2_lo, baz, 974, 0x0008, 0x1121, 100);
    const u32 t_gap       = put_wall(t2_lo, baz, t1_hi, bbz, 973, 0x0008, 0x1121, 100);
    if (!t2_right || !t2_front || !t2_left || !t2_brk_wall || !t_gap) {
        why = "no room for dual tables";
        return false;
    }
    // Mirror r25/r26/r27 exact kind & flags so Table 2 behaves 100% identically to Table 1 on climb, run-climb, whip, and impact.
    {
        const auto copy_kf = [](u32 dst, u32 src) {
            const auto d = nm::view::WallRecordView::from(dst);
            const auto s = nm::view::WallRecordView::from(src);
            d.kind() = s.kind();
            d.flags() = s.flags();
        };
        copy_kf(t2_right, r25);
        copy_kf(t2_front, r26);
        copy_kf(t2_left,  r27);
    }
    set_rec_xz(r24, bax, baz, t2_hi, baz, 100);
    set_rec_xz(r25, t1_hi, baz, t1_hi, front_z, 100);
    set_rec_xz(r26, t1_hi, front_z, t1_lo, front_z, 100);
    set_rec_xz(r27, t1_lo, front_z, t1_lo, bbz, 100);
    set_rec_xz(r28, t1_lo, bbz, bbx, bbz, 100);
    set_rec_xz(r16, t1_hi, baz, t1_lo, bbz, 100);

    nm::view::WallLinkRecView::from(r15).next_u() = r24;
    nm::view::WallLinkRecView::from(r24).next_u() = t2_right;
    nm::view::WallLinkRecView::from(t2_right).next_u() = t2_front;
    nm::view::WallLinkRecView::from(t2_front).next_u() = t2_left;
    nm::view::WallLinkRecView::from(t2_left).next_u() = t_gap;
    nm::view::WallLinkRecView::from(t2_brk_wall).next_u() = t_gap;
    nm::view::WallLinkRecView::from(t_gap).next_u() = r25;
    nm::view::WallLinkRecView::from(r25).next_u() = r26;
    nm::view::WallLinkRecView::from(r26).next_u() = r27;
    nm::view::WallLinkRecView::from(r27).next_u() = r28;
    nm::view::WallLinkRecView::from(r28).next_u() = r17;
    nm::view::WallLinkRecView::from(r16).next_u() = r28;

    o.v[WALL_BRK_AT]  = t_gap + static_cast<u32>(nm::field::WallRecord::next);
    o.v[WALL_BRK_VAL] = r16;
    o.t2_brk_at       = r24 + static_cast<u32>(nm::field::WallRecord::next);
    o.t2_brk_val      = t2_brk_wall;

    // Clone Table 1's top boundary walls (78..81), top floor quad (82), and side transition planes (83..84)
    // shifted onto Table 2's active center (normal +330 / HIAC +245) so climbing, walking, diving, and slamming work identically.
    const int dx_t2 = t2_col_x - t1_col_x;
    const u32 r78 = copy_of_id(c, 78), r79 = copy_of_id(c, 79), r80 = copy_of_id(c, 80), r81 = copy_of_id(c, 81);
    const u32 r83 = copy_of_id(c, 83), r84 = copy_of_id(c, 84);
    if (r78 && r79 && r80 && r81 && o.v[WALL_REC_TOP]) {
        const u32 t2_78 = clone_rec_shift_x(r78, dx_t2, 978);
        const u32 t2_79 = clone_rec_shift_x(r79, dx_t2, 979);
        const u32 t2_80 = clone_rec_shift_x(r80, dx_t2, 980);
        const u32 t2_81 = clone_rec_shift_x(r81, dx_t2, 981);
        const u32 t2_82 = clone_rec_shift_x(o.v[WALL_REC_TOP], dx_t2, 982);
        const u32 t2_top4 = own_take(8);
        const u32 t2_top_sp = own_take(8);
        const u32 t2_ztop = own_take(8);
        if (t2_78 && t2_79 && t2_80 && t2_81 && t2_82 && t2_top4 && t2_top_sp && t2_ztop) {
            nm::view::WallLinkRecView::from(t2_78).next_u() = t2_79;
            nm::view::WallLinkRecView::from(t2_79).next_u() = t2_80;
            nm::view::WallLinkRecView::from(t2_80).next_u() = t2_81;
            nm::view::WallLinkRecView::from(t2_81).next_u() = t2_78;
            nm::view::WallLinkRecView::from(t2_82).next_u() = t2_82;
            nm::view::U32PairView::from(t2_top4).first() = t2_78;
            nm::view::U32PairView::from(t2_top4).second() = t2_81;
            nm::view::U32PairView::from(t2_top_sp).first() = t2_82;
            nm::view::U32PairView::from(t2_top_sp).second() = t2_82;
            nm::ref<u32>(t2_ztop + 0u) = t2_top4;
            nm::ref<u32>(t2_ztop + 4u) = 0u;
            o.t2_zone_top = t2_ztop;
            o.t2_rec_top  = t2_82;

            if (o.t2_floor_slot) {
                const u32 t2_toplist = own_take(16);
                if (t2_toplist) {
                    u32 floor_sp = 0u;
                    if (o.v[WALL_FLOOR]) {
                        const u32 t1_tl = nm::ref<u32>(o.v[WALL_FLOOR] + 4u);
                        if (t1_tl) floor_sp = nm::ref<u32>(t1_tl + 4u);
                    }
                    nm::ref<u32>(t2_toplist + 0u)  = t2_top_sp;
                    nm::ref<u32>(t2_toplist + 4u)  = floor_sp ? floor_sp : t2_top4;
                    nm::ref<u32>(t2_toplist + 8u)  = floor_sp ? t2_top4 : 0u;
                    nm::ref<u32>(t2_toplist + 12u) = 0u;
                    nm::ref<u32>(o.t2_floor_slot + 0u) = t2_top_sp;
                    for (u32 k = 1; k < 5; k++) nm::ref<u32>(o.t2_floor_slot + 4u * k) = t2_toplist;
                    o.t2_brk_zone = o.t2_floor_slot;
                }
            }
        }
    }
    if (r83 && r84) {
        const u32 t2_83 = clone_rec_shift_x(r83, dx_t2, 983);
        const u32 t2_84 = clone_rec_shift_x(r84, dx_t2, 984);
        const u32 t2_sp28 = own_take(8);
        const u32 t2_zt28 = own_take(8);
        if (t2_83 && t2_84 && t2_sp28 && t2_zt28) {
            nm::view::WallLinkRecView::from(t2_83).next_u() = t2_84;
            nm::view::WallLinkRecView::from(t2_84).next_u() = t2_83;
            nm::view::U32PairView::from(t2_sp28).first() = t2_83;
            nm::view::U32PairView::from(t2_sp28).second() = t2_84;
            nm::ref<u32>(t2_zt28 + 0u) = t2_sp28;
            nm::ref<u32>(t2_zt28 + 4u) = 0u;
            o.t2_zone_t28 = t2_zt28;
        }
    }
    return true;
}

// Build curved barricade XWallRecs from arena.json "barricade", replacing bar0..bar3 spans in-place while preserving
// special IDs (12/20 aisle mouth, 14/18 side runs, 15/16/17 -z alcove & table break) and announce table 24..28 linkage.
bool splice_barricade(Copier& c, InPlay& o, const nlohmann::json& bar, u32& out_r12, u32& out_r20, std::string& why) {
    // Validate the polyline and find the segments that run down the +x and -x sides.
    if (!o.v[WALL_Q]) { why = "no quadrant lists"; return false; }
    const auto& segs = bar["segs"];
    const int back = bar.value("back", -1);
    if (!segs.is_array() || segs.size() < 8 || back <= 1 || back + 1 >= int(segs.size())) { why = "bad barricade polyline"; return false; }
    const size_t N = segs.size();
    int idx14 = -1, idx18 = -1;
    for (size_t i = 0; i < N; i++) {
        const int ax = segs[i][0], az = segs[i][1], bx = segs[i][2], bz = segs[i][3];
        if (idx14 < 0 && ax >= 400 && bx >= 400 && az > 0 && bz < 0) idx14 = int(i);
        if (idx18 < 0 && ax <= -400 && bx <= -400 && az < 0 && bz > 0) idx18 = int(i);
    }
    if (idx14 <= 0 || idx18 <= back || idx18 + 1 >= int(N)) { why = "missing +x/-x side runs"; return false; }
    // One wall record per segment. Segments at key positions take the game's well-known
    // ids so id-based special cases keep working; the rest get ids from 900 up.
    // Mark ONLY the 4 rounded barricade corners (NE: 1..idx14-1, SE: idx14+1..back-2, SW: back+2..idx18-1, NW: idx18+1..N-2)
    // with kWallBarricadeVault so C-Up vaulting and strong-grapple Irish whip / running-strike topple-over work strictly
    // at the 4 rounded corners while front-row fans remain right up against all straight barricade sides.
    const bool no_table = arena_without_table();
    const bool no_stage = arcade_arenas_no_stage();
    auto is_rounded_corner = [&](int idx) -> bool {
        return (idx >= 1 && idx < idx14) ||
               (idx > idx14 && idx <= back - 2) ||
               (idx >= back + 2 && idx < idx18) ||
               (idx > idx18 && idx <= int(N) - 2);
    };
    std::vector<u32> recs(N, 0u);
    for (size_t i = 0; i < N; i++) {
        const int ax = segs[i][0], az = segs[i][1], bx = segs[i][2], bz = segs[i][3];
        u16 id = u16(900 + i);
        if (i == 0) id = 12;
        else if (i + 1 == N) id = 20;
        else if (int(i) == idx14) id = 14;
        else if (int(i) == idx18) id = 18;
        else if (int(i) == back - 1) id = 15;
        else if (int(i) == back) id = 16;
        else if (int(i) == back + 1) id = 17;
        const bool vaultable = !native::hiac_in_stock_arena() && is_rounded_corner(int(i));
        const u16 wflags = vaultable ? u16(0x1121u | crowd_brawl::kWallBarricadeVault) : u16(0x1121u);
        const u32 r = put_wall(ax, az, bx, bz, id, 0x0008, wflags, 100);
        if (!r) { why = "no room"; return false; }
        recs[i] = r;
    }
    for (size_t i = 0; i + 1 < N; i++) nm::view::WallLinkRecView::from(recs[i]).next_u() = recs[i + 1];
    // Splice dual announce tables (blank screen-right Table 2 + walkable center gap + main Table 1) across the -z back wall
    if (!no_table) {
        const int bax = segs[size_t(back)][0], baz = segs[size_t(back)][1];
        const int bbx = segs[size_t(back)][2], bbz = segs[size_t(back)][3];
        if (!splice_dual_tables(c, o, recs[size_t(back - 1)], recs[size_t(back)], recs[size_t(back + 1)], bax, baz, bbx, bbz, why)) {
            return false;
        }
    }
    // Keep based-on stage chain (21..11) hooked up between new 20 and 12 (unless ring-only no_stage; splice_walk overwrites if walk present)
    const u32 r11 = copy_of_id(c, 11), r21 = copy_of_id(c, 21);
    if (!no_stage && r21 && r11) {
        nm::view::WallLinkRecView::from(recs[N - 1]).next_u() = r21;
        nm::view::WallLinkRecView::from(r11).next_u() = recs[0];
    } else {
        nm::view::WallLinkRecView::from(recs[N - 1]).next_u() = recs[0];
    }
    // Update the 4 copied bar0..bar3 spans in-place (shared by zq0..3, fix0..7, floor_zones, and look)
    const u32 span_first[4] = { recs[size_t(idx18 + 1)], recs[1], recs[size_t(idx14)], recs[size_t(back + 1)] };
    const u32 span_last[4]  = { recs[size_t(idx14 - 1)], recs[size_t(back - 1)], recs[size_t(idx18)], recs[N - 1] };
    for (u32 q = 0; q < 4; q++) {
        const u32 ql = nm::ref<u32>(o.v[WALL_Q] + 4u * q);
        const u32 sp = ql ? static_cast<u32>(nm::ref<u32>(ql)) : 0u;
        if (!sp) { why = "missing bar span"; return false; }
        const auto span_view = nm::view::U32PairView::from(sp);
        span_view.first() = span_first[q];
        span_view.second() = span_last[q];
    }
    out_r12 = recs[0];
    out_r20 = recs[N - 1];
    std::fprintf(stderr, "[arena walls] curved barricade: %zu segments (back=%d, idx14=%d, idx18=%d)\n", N, back, idx14, idx18);
    return true;
}
// Does an axis-aligned XZ box expanded by +-60 overlap quadrant q (func_8012EC28: q0 +z, q1 +x, q2 -z, q3 -x)?
// The box grown by 60 units is tested against the quadrant's wedge (the region where
// that axis dominates), using the box's nearest distance to the other axis.
bool box_in_quad(int xmin, int xmax, int zmin, int zmax, int q) {
    const int x0 = xmin - 60, x1 = xmax + 60, z0 = zmin - 60, z1 = zmax + 60;
    const int min_ax = (x0 <= 0 && x1 >= 0) ? 0 : std::min(std::abs(x0), std::abs(x1));
    const int min_az = (z0 <= 0 && z1 >= 0) ? 0 : std::min(std::abs(z0), std::abs(z1));
    if (q == 0) return z1 >= min_ax;
    if (q == 1) return x1 >= min_az;
    if (q == 2) return -z0 >= min_ax;
    return -x0 >= min_az;
}
// Replaces the based-on arena's stage walk with the folder arena's own: the wall path
// round the stage (between barricade records 20 and 12), prop loops, raised floor strips
// and the CPU look list. Returns false with a reason in `why` on bad data or no room.
bool splice_walk(Copier& c, InPlay& o, const nlohmann::json& w, u32 r12_in, u32 r20_in, std::string& why) {
    const u32 r12 = r12_in ? r12_in : copy_of_id(c, 12), r20 = r20_in ? r20_in : copy_of_id(c, 20);
    const u32 r55 = copy_of_id(c, 55), r56 = copy_of_id(c, 56);
    if (!r12 || !r20 || !r55 || !r56 || !o.v[WALL_Q] || !o.v[WALL_FLOOR]) { why = "the based-on set has no barricade ends or floor"; return false; }
    const int mouth = w.value("mouth_z", 530), aisle = w.value("aisle_x", 140), floor_end = w.value("floor_end", 800);
    // the path, from the barricade's 20 round the stage to its 12
    const auto& path = w["path"];
    if (!path.is_array() || path.size() < 2) { why = "no path"; return false; }
    std::vector<u32> pr;
    u16 next_id = 600;
    // Path wall kind: 2 = a door (uses the walk's door id), 1 = crash wall, else plain wall.
    // The first and last path walls take ids 21 and 11 like the original stage chain.
    for (size_t j = 0; j < path.size(); j++) {
        const auto& p = path[j];
        const int kind = p[4];
        u16 id = kind == 2 ? u16(w.value("door_id", 0)) : next_id;
        if (kind != 2) next_id++;
        if (j == 0) id = 21;
        if (j + 1 == path.size()) id = 11;
        const u32 r = kind == 2 ? put_wall(p[0], p[1], p[2], p[3], id, 0x2000, 0x0200)
                    : kind == 1 ? put_wall(p[0], p[1], p[2], p[3], id, 0x0008, 0x0001)
                                : put_wall(p[0], p[1], p[2], p[3], id, 0x2000, 0x0400);
        if (!r) { why = "no room"; return false; }
        pr.push_back(r);
    }
    nm::view::WallLinkRecView::from(r20).next_u() = pr.front();
    for (size_t j = 0; j + 1 < pr.size(); j++) nm::view::WallLinkRecView::from(pr[j]).next_u() = pr[j + 1];
    nm::view::WallLinkRecView::from(pr.back()).next_u() = r12;
    // the props: each a closed loop of crash walls (kind 0x0001, no weapon-pull 0x0020), spliced into every quadrant its +-60u bbox overlaps
    std::vector<u32> prop_spans;
    std::vector<u32> q_props[4];
    for (const auto& lp : w["props"]) {
        std::vector<u32> rr;
        int xmin = 32767, xmax = -32768, zmin = 32767, zmax = -32768;
        for (const auto& p : lp) {
            const int ax = p[0], az = p[1], bx = p[2], bz = p[3];
            xmin = std::min({ xmin, ax, bx }); xmax = std::max({ xmax, ax, bx });
            zmin = std::min({ zmin, az, bz }); zmax = std::max({ zmax, az, bz });
            const u32 r = put_wall(ax, az, bx, bz, next_id++, 0x0008, 0x0001);
            if (!r) { why = "no room"; return false; }
            rr.push_back(r);
        }
        if (rr.empty()) continue;
        for (size_t j = 0; j < rr.size(); j++) nm::view::WallLinkRecView::from(rr[j]).next_u() = rr[(j + 1) % rr.size()];
        const u32 s = own_take(8);
        if (!s) { why = "no room"; return false; }
        const auto span_view = nm::view::U32PairView::from(s);
        span_view.first() = rr.front(); span_view.second() = rr.back();
        prop_spans.push_back(s);
        for (int q = 0; q < 4; q++) if (box_in_quad(xmin, xmax, zmin, zmax, q)) q_props[q].push_back(s);
    }
    // the floor: 55 the aisle's own (the mouth to the first raised strip by the middle), then the raised ground, then 56.
    // Guard floor_end < mouth (e.g. elevated hanamichi starting at the ring apron) so r55 never emits an inverted quad.
    {
        const int r55_end = (floor_end > mouth) ? floor_end : mouth;
        const int c55[12] = { -aisle, 0, r55_end, aisle, 0, r55_end, aisle, 0, mouth, -aisle, 0, mouth };
        for (u32 k = 0; k < 12; k++) nm::ref<s16>(r55 + 2u * k) = static_cast<s16>(c55[k]);
        u32 last = r55;
        const auto rec55 = nm::view::WallRecordView::from(r55);
        const u16 fl55 = rec55.kind(), kind55 = rec55.flags();
        for (const auto& f : w["floors"]) {
            const int x0 = f[0], x1 = f[1], z0 = f[2], z1 = f[3], y0 = f[4], y1 = f[5];
            const int c[12] = { x0, y1, z1, x1, y1, z1, x1, y0, z0, x0, y0, z0 };
            const u32 r = put_rec(c, next_id++, fl55, kind55);
            if (!r) { why = "no room"; return false; }
            nm::view::WallLinkRecView::from(last).next_u() = r; last = r;
        }
        nm::view::WallLinkRecView::from(last).next_u() = r56;
    }
    // Splice each quadrant's prop spans into zq[q], fix[q], fix[4+q], and WALL_FLOOR entries
    for (u32 q = 0; q < 4; q++) {
        const u32 old_q = nm::ref<u32>(o.v[WALL_Q] + 4u * q), old_f = o.fix[q], old_f4 = o.fix[4u + q];
        const u32 nq = list_with(old_q, 2, q_props[q]), nf = list_with(old_f, 3, q_props[q]), nf4 = list_with(old_f4, 3, q_props[q]);
        if (!nq || !nf || !nf4) { why = "no room"; return false; }
        nm::ref<u32>(o.v[WALL_Q] + 4u * q) = nq;
        o.fix[q] = nf; o.fix[4u + q] = nf4;
        for (u32 e = o.v[WALL_FLOOR]; nm::ref<u32>(e) != 0u || nm::ref<u32>(e + 4u) != 0u; e += 20u)
            for (u32 k = 1; k < 5; k++) if (nm::ref<u32>(e + 4u * k) == old_f) nm::ref<u32>(e + 4u * k) = nf;
    }
    if (o.fix_at) for (u32 k = 0; k < 8; k++) nm::ref<u32>(o.fix_at + 4u * k) = o.fix[k];
    // the CPU's look list: each span of the four quadrant lists once (arena.c walls_take)
    std::vector<u32> look;
    for (u32 q = 0; q < 4; q++)
        for (u32 l = nm::ref<u32>(o.v[WALL_Q] + 4u * q), s; l && (s = nm::ref<u32>(l)) != 0; l += 4u)
            if (std::find(look.begin(), look.end(), s) == look.end()) look.push_back(s);
    o.v[WALL_LOOK] = list_with(0, 0, look);
    if (!o.v[WALL_LOOK]) { why = "no room"; return false; }
    std::fprintf(stderr, "[arena walls] the arena's own walk: %zu walls round its stage, %zu props (q0=%zu q1=%zu q2=%zu q3=%zu), %zu raised floors\n",
                 pr.size(), prop_spans.size(), q_props[0].size(), q_props[1].size(), q_props[2].size(), q_props[3].size(), w["floors"].size());
    return true;
}

// Builds the 12 step-less apron wall records (ids 29..40, read directly from ovl_e in ROM)
// linked into the step-less apron cycle and returns its four quadrant spans (matching
// mod/gen/arenas_walls.py apr0..apr3).
bool make_stepless_apron(u32 out_spans[4]) {
    const std::span<const uint8_t> rom = recomp::get_rom();
    const u32 base_off = OVL_E_ROM + (kGameSteplessRecBase - OVL_E_RAM);
    if (rom.size() < base_off + 12u * REC_SIZE) return false;
    u32 recs[12] = {};
    for (u32 idx = 0; idx < 12u; ++idx) {
        const uint8_t* p = rom.data() + base_off + idx * REC_SIZE;
        auto be16 = [&](u32 o) -> u16 { return static_cast<u16>((u16(p[o]) << 8) | u16(p[o + 1u])); };
        int corners[12];
        for (u32 k = 0; k < 12u; ++k) corners[k] = static_cast<s16>(be16(2u * k));
        const u16 id = be16(0x24u);
        const u16 fl = be16(0x26u);
        const u16 kind = be16(0x28u);
        const u32 r = put_rec(corners, id, fl, kind);
        if (!r) return false;
        recs[idx] = r;
    }
    static constexpr int kCycle[12] = { 31, 29, 30, 34, 32, 33, 37, 35, 36, 40, 38, 39 };
    for (int i = 0; i < 12; ++i) {
        nm::view::WallLinkRecView::from(recs[kCycle[i] - 29]).next_u() = recs[kCycle[(i + 1) % 12] - 29];
    }
    static constexpr int kSpanEnds[4][2] = { { 38, 37 }, { 31, 37 }, { 32, 38 }, { 37, 31 } };
    for (int q = 0; q < 4; ++q) {
        const u32 s = own_take(8);
        if (!s) return false;
        const auto sv = nm::view::U32PairView::from(s);
        sv.first() = recs[kSpanEnds[q][0] - 29];
        sv.second() = recs[kSpanEnds[q][1] - 29];
        out_spans[q] = s;
    }
    return true;
}

// The folder arena's own set, from the set arena.c keeps for the arena it is based on (already in `play`).
void make_own(const int16_t w[6]) {
    // Step 1: deep-copy every list, span and record reachable from the set in play.
    own_used = 0;
    u32 floor_from = 0, floor_to = 0, floor_bytes = 0;
    const nlohmann::json* walk = arcade_arenas_walk_in_play();
    const bool no_table = arena_without_table();
    const bool no_steps = arcade_arenas_no_steps() || native::hiac_in_stock_arena();
    Copier c{ WallMaps{ w[0], w[1], w[2], w[3], w[4], w[5] } };
    if (no_steps) {
        if (!make_stepless_apron(c.stepless_apron)) {
            std::fprintf(stderr, "[arena walls] failed to build step-less apron spans\n");
            return;
        }
        c.no_steps = true;
    }
    if (!no_table) {
        c.wm.table_dx = nm::consts::AnnounceTables::kTable1ColX;
        if (w[4] > 75 && w[5] > w[4]) c.wm.table_dz = -(w[5] - w[4]);
    }
    if (walk) {
        c.wm.af = 140;
        c.wm.at = arcade_arenas_classic_wwe13_active() ? 140 : walk->value("aisle_x", 140);
    } else if (arcade_arenas_barricade_in_play() != nullptr) {
        c.wm.af = 140; c.wm.at = 200;                             // (Enhanced Stock Arenas: widen aisle mouth to meet WWE '13's +-200 curved barricade)
    }
    InPlay o = play;
    o.t2_zone_top = o.t2_zone_t28 = o.t2_rec_top = o.t2_brk_at = o.t2_brk_val = o.t2_brk_zone = o.t2_floor_slot = 0u;
    if (play.v[WALL_Q]) {                                    // (the four quadrant lists: an array of its own)
        const u32 q = own_take(16);
        for (u32 k = 0; k < 4 && q; k++) nm::ref<u32>(q + 4u * k) = c.lst(nm::ref<u32>(play.v[WALL_Q] + 4u * k));
        o.v[WALL_Q] = q;
    }
    for (int k : { WALL_LOOK, WALL_TOP, WALL_T28, WALL_T30, WALL_AISLE, WALL_PLANE }) o.v[k] = c.lst(play.v[k]);
    for (u32 k = 0; k < 8; k++) o.fix[k] = c.lst(play.fix[k]);
    o.fix_at = own_take(32);
    for (u32 k = 0; k < 8 && o.fix_at; k++) nm::ref<u32>(o.fix_at + 4u * k) = o.fix[k];
    if (play.v[WALL_FLOOR]) {        // (the floor zones: {span, four lists} entries, to one with no span and no first list, as
        std::vector<u32> kept;       //  func_8012DDD8 walks them; drop announce-table top entry when no_table)
        u32 n_src = 0;
        for (u32 e = play.v[WALL_FLOOR]; n_src < 256 && (nm::ref<u32>(e) != 0u || nm::ref<u32>(e + 4u) != 0u); e += 20u, n_src++) {
            if (no_table) {
                const u32 sp = nm::ref<u32>(e);
                const u32 first_rec = Copier::mods(sp) ? static_cast<u32>(nm::view::U32PairView::from(sp).first()) : 0u;
                if (Copier::mods(first_rec) && nm::view::WallRecordView::from(first_rec).wall_number() == 82u) continue;
            }
            kept.push_back(e);
        }
        const u32 n = static_cast<u32>(kept.size());
        const bool reserve_t2 = !no_table;
        const u32 total_entries = n + (reserve_t2 ? 1u : 0u);
        const u32 f = own_take(20u * (total_entries + 1u));
        u32 out_e = 0u;
        for (u32 e = 0; e < n && f; e++) {
            const u32 from = kept[e];
            const u32 dst_e = f + 20u * out_e;
            const u32 sp_copy = c.spn(nm::ref<u32>(from));
            nm::ref<u32>(dst_e) = sp_copy;
            for (u32 k = 1; k < 5; k++) nm::ref<u32>(dst_e + 4u * k) = c.lst(nm::ref<u32>(from + 4u * k));
            out_e++;
            if (c.ok && reserve_t2 && !o.t2_floor_slot && sp_copy) {
                const bool sp_valid = (own_block && sp_copy >= own_block && sp_copy < own_block + OWN_BYTES) || Copier::mods(sp_copy);
                const u32 first_rec = sp_valid ? static_cast<u32>(nm::view::U32PairView::from(sp_copy).first()) : 0u;
                const bool rec_valid = (own_block && first_rec >= own_block && first_rec < own_block + OWN_BYTES) || Copier::mods(first_rec);
                if (rec_valid && nm::view::WallRecordView::from(first_rec).wall_number() == 82u) {
                    o.t2_floor_slot = f + 20u * out_e;
                    nm::ref<u32>(o.t2_floor_slot + 0u) = 0u;
                    nm::ref<u32>(o.t2_floor_slot + 4u) = 1u;
                    for (u32 k = 2; k < 5; k++) nm::ref<u32>(o.t2_floor_slot + 4u * k) = 0u;
                    out_e++;
                }
            }
        }
        for (u32 k = 0; k < 5 && f; k++) nm::ref<u32>(f + 20u * out_e + 4u * k) = 0u;
        o.v[WALL_FLOOR] = f;
        floor_from = play.v[WALL_FLOOR]; floor_to = f; floor_bytes = 20u * (n + 1u);
    }
    // Step 2: copy the two table records and fix up the links between copied records.
    o.v[WALL_REC_TOP] = c.record(play.v[WALL_REC_TOP]);
    o.v[WALL_BRK_VAL] = c.record(play.v[WALL_BRK_VAL]);
    c.link();
    // (the table break's two words -- the record it relinks, the floor zone word it clears -- the same words of the copies)
    for (int k : { WALL_BRK_AT, WALL_BRK_ZONE }) {
        if (no_table) { o.v[k] = 0u; continue; }
        const u32 a = play.v[k];
        u32 to = c.inside(a);
        if (!to && floor_to && a >= floor_from && a < floor_from + floor_bytes) to = floor_to + (a - floor_from);
        if (to) o.v[k] = to;
        else if (a >= nm::consts::Memory::kRdramMin && a < 0x81800000u && k == WALL_BRK_AT)
            { std::fprintf(stderr, "[arena walls] the table break's record word %08X is in nothing copied\n", a); c.ok = false; }
        else if (qa) std::fprintf(stderr, "[arena walls] the table break's word %d (%08X) is the arena's own, not a wall's\n", k, a);
    }
    // Step 3: optional curved barricade and own walk; commit only if everything fit.
    o.own = true;
    std::string why;
    u32 bar_r12 = 0, bar_r20 = 0;
    const nlohmann::json* bar = arcade_arenas_barricade_in_play();
    if (c.ok && bar && !splice_barricade(c, o, *bar, bar_r12, bar_r20, why)) {
        std::fprintf(stderr, "[arena walls] curved barricade not made: %s\n", why.c_str());
        bar_r12 = bar_r20 = 0;
    }
    // Without a custom barricade polyline: bypass announce table when no_table, or splice dual announce tables across the straight -z back wall.
    if (c.ok && !bar) {
        if (no_table) {
            const u32 r15 = copy_of_id(c, 15), r16 = copy_of_id(c, 16);
            if (r15 && r16) nm::view::WallLinkRecView::from(r15).next_u() = r16;
        } else {
            const u32 r15 = copy_of_id(c, 15), r16 = copy_of_id(c, 16), r17 = copy_of_id(c, 17);
            const u32 r24 = copy_of_id(c, 24), r28 = copy_of_id(c, 28);
            if (r15 && r16 && r17 && r24 && r28) {
                const int bax = static_cast<s16>(nm::ref<s16>(r24 + 0u));
                const int baz = static_cast<s16>(nm::ref<s16>(r24 + 4u));
                const int bbx = static_cast<s16>(nm::ref<s16>(r28 + 6u));
                const int bbz = static_cast<s16>(nm::ref<s16>(r28 + 10u));
                if (!splice_dual_tables(c, o, r15, r16, r17, bax, baz, bbx, bbz, why)) {
                    std::fprintf(stderr, "[arena walls] dual tables not made: %s\n", why.c_str());
                }
            }
        }
    }
    if (c.ok && walk && !splice_walk(c, o, *walk, bar_r12, bar_r20, why)) { std::fprintf(stderr, "[arena walls] the arena's own walk not made: %s\n", why.c_str()); c.ok = false; }
    // Step 4: Native In-Crowd Fighting walkway (double-sided outer barricade face + outer arena perimeter +
    // floor fan-cluster forcefield boxes + expanded y=0 crowd floor quad) for WWE '13 curved-barricade arenas.
    // Disabled during Hell in a Cell so crowd-brawl outer boxes never interfere with HIAC exterior/roof gameplay.
    if (c.ok && bar && bar_r12 && bar_r20 && !native::hiac_in_stock_arena()) {
        const auto& segs = (*bar)["segs"];
        const int back = bar->value("back", -1);
        const size_t N = segs.is_array() ? segs.size() : 0u;
        if (N >= 8 && back > 1 && back + 1 < int(N) && o.v[WALL_Q]) {
            std::vector<u32> crowd_q[4];
            auto add_span_loop = [&](const std::vector<u32>& rr, int xmin, int xmax, int zmin, int zmax) -> bool {
                if (rr.empty()) return true;
                for (size_t j = 0; j + 1 < rr.size(); ++j) nm::view::WallLinkRecView::from(rr[j]).next_u() = rr[j + 1];
                nm::view::WallLinkRecView::from(rr.back()).next_u() = rr.front();
                const u32 sp = own_take(8);
                if (!sp) return false;
                const auto sv = nm::view::U32PairView::from(sp);
                sv.first() = rr.front();
                sv.second() = rr.back();
                for (int q = 0; q < 4; ++q) {
                    if (box_in_quad(xmin, xmax, zmin, zmax, q)) crowd_q[q].push_back(sp);
                }
                return true;
            };

            // 4a. Watertight outer barricade face (reversed winding -> normal points OUT into the crowd).
            // Compute mitered outward vertices from inner polyline P[0..N].
            std::vector<float> px(N + 1), pz(N + 1), onx(N), onz(N), othick(N);
            for (size_t i = 0; i < N; ++i) {
                px[i] = float(int(segs[i][0]));
                pz[i] = float(int(segs[i][1]));
                const float bx = float(int(segs[i][2])), bz = float(int(segs[i][3]));
                if (i + 1 == N) { px[N] = bx; pz[N] = bz; }
                const float dx = bx - px[i], dz = bz - pz[i];
                const float l = std::sqrt(dx * dx + dz * dz);
                // Inner normal is (dz/l, -dx/l); outward normal is (-dz/l, +dx/l).
                onx[i] = (l > 1e-3f) ? (-dz / l) : 0.0f;
                onz[i] = (l > 1e-3f) ? ( dx / l) : 0.0f;
                const bool is_north_front = (pz[i] >= 620.0f && bz >= 620.0f);
                othick[i] = float(is_north_front ? crowd_brawl::kBarricadeThickNorth : crowd_brawl::kBarricadeThickSide);
            }
            std::vector<int> ox(N + 1), oz(N + 1);
            for (size_t k = 0; k <= N; ++k) {
                if (k == 0) {
                    ox[k] = std::max(crowd_brawl::kRampFlankX, int(std::lround(px[0] + onx[0] * othick[0])));
                    oz[k] = int(std::lround(pz[0] + onz[0] * othick[0]));
                } else if (k == N) {
                    ox[k] = std::min(-crowd_brawl::kRampFlankX, int(std::lround(px[N] + onx[N - 1] * othick[N - 1])));
                    oz[k] = int(std::lround(pz[N] + onz[N - 1] * othick[N - 1]));
                } else {
                    const float n0x = onx[k - 1], n0z = onz[k - 1], t0 = othick[k - 1];
                    const float n1x = onx[k],     n1z = onz[k],     t1 = othick[k];
                    const float det = n0x * n1z - n0z * n1x;
                    float dx_off = 0.0f, dz_off = 0.0f;
                    if (std::fabs(det) > 0.15f) {
                        // Exact intersection of the two offset lines: n0 . d = t0, n1 . d = t1
                        dx_off = (t0 * n1z - t1 * n0z) / det;
                        dz_off = (n0x * t1 - n1x * t0) / det;
                        const float max_t = std::max(t0, t1) * 1.45f;
                        const float dlen = std::sqrt(dx_off * dx_off + dz_off * dz_off);
                        if (dlen > max_t) { dx_off *= max_t / dlen; dz_off *= max_t / dlen; }
                    } else {
                        const float avg_t = 0.5f * (t0 + t1);
                        dx_off = 0.5f * (n0x + n1x) * avg_t;
                        dz_off = 0.5f * (n0z + n1z) * avg_t;
                    }
                    ox[k] = int(std::lround(px[k] + dx_off));
                    oz[k] = int(std::lround(pz[k] + dz_off));
                }
            }
            // Locate the +X / -X straight barricade runs so outer_bar marks ONLY the 4 rounded corners as vaultable.
            int idx14 = -1, idx18 = -1;
            for (size_t i = 0; i < N; ++i) {
                const int sax = segs[i][0], saz = segs[i][1], sbx = segs[i][2], sbz = segs[i][3];
                if (idx14 < 0 && sax >= 400 && sbx >= 400 && saz > 0 && sbz < 0) idx14 = int(i);
                if (idx18 < 0 && sax <= -400 && sbx <= -400 && saz < 0 && sbz > 0) idx18 = int(i);
            }
            auto is_rounded_corner = [&](int idx) -> bool {
                if (idx14 <= 0 || idx18 <= back) return false;
                return (idx >= 1 && idx < idx14) ||
                       (idx > idx14 && idx <= back - 2) ||
                       (idx >= back + 2 && idx < idx18) ||
                       (idx > idx18 && idx <= int(N) - 2);
            };
            std::vector<u32> outer_bar;
            int ob_xmin = 32767, ob_xmax = -32768, ob_zmin = 32767, ob_zmax = -32768;
            bool crowd_ok = true;
            // Reversed order N-1 -> 0 so each segment runs (ox[i+1], oz[i+1]) -> (ox[i], oz[i]) with normal pointing OUT.
            for (int i = int(N) - 1; i >= 0 && crowd_ok; --i) {
                const int ax = ox[size_t(i) + 1u], az = oz[size_t(i) + 1u];
                const int bx = ox[size_t(i)],      bz = oz[size_t(i)];
                if (ax == bx && az == bz) continue;
                const bool vaultable = is_rounded_corner(i);
                const u16 wflags = vaultable
                    ? u16(0x1101u | crowd_brawl::kWallBarricadeVault | crowd_brawl::kWallBarricadeOuter)
                    : u16(0x1101u | crowd_brawl::kWallBarricadeOuter);
                const u32 r = put_wall(ax, az, bx, bz, u16(930 + i), 0x0008, wflags, 100);
                if (!r) { crowd_ok = false; break; }
                outer_bar.push_back(r);
                ob_xmin = std::min({ ob_xmin, ax, bx }); ob_xmax = std::max({ ob_xmax, ax, bx });
                ob_zmin = std::min({ ob_zmin, az, bz }); ob_zmax = std::max({ ob_zmax, az, bz });
            }
            if (crowd_ok) crowd_ok = add_span_loop(outer_bar, ob_xmin, ob_xmax, ob_zmin, ob_zmax);

            // 4b. Solid lower-bowl concrete half-walls (flags = 0x0001 -> solid collision & wall crash on Irish whip!)
            //     AND crowd-section forcefields (flags = kWallCrowdPeople -> stop before impact + stumble + fans recoil!).
            //     Front rows stay completely intact right behind the straight +-X and +Z barricades; wrestlers fight
            //     in the 4 natural corner openings and travel around the intact seating sections via the natural
            //     diagonal inter-section aisles, East/West outer concourses, and South behind-tables corridor.
            u16 next_cid = 950;
            struct SegSpec { int ax, az, bx, bz; u16 flags; };
            auto make_poly_span = [&](const std::vector<SegSpec>& seg_list) -> bool {
                std::vector<u32> rr;
                int xmin = 32767, xmax = -32768, zmin = 32767, zmax = -32768;
                for (const auto& s : seg_list) {
                    const u32 r = put_wall(s.ax, s.az, s.bx, s.bz, next_cid++, 0x0008, s.flags, 1000);
                    if (!r) return false;
                    rr.push_back(r);
                    xmin = std::min({ xmin, s.ax, s.bx }); xmax = std::max({ xmax, s.ax, s.bx });
                    zmin = std::min({ zmin, s.az, s.bz }); zmax = std::max({ zmax, s.az, s.bz });
                }
                return add_span_loop(rr, xmin, xmax, zmin, zmax);
            };
            using namespace crowd_brawl;
            constexpr u16 kSolid = 0x0101u;  // Solid collision (0x1) + close-range barricade head slam (0x100)
            constexpr u16 kCrowd = crowd_brawl::kWallCrowdPeople;
            // East outer perimeter: NE +Z crowd diagonal edge -> East solid half-wall -> South-East crowd edge
            if (crowd_ok) {
                crowd_ok = make_poly_span({
                    {  468,        695,           545,        745,           kCrowd }, // Seals straight +Z front row at NE corner
                    {  545,        745,           695,        845,           kCrowd }, // +Z East seating diagonal edge
                    {  695,        845,           945,        945,           kCrowd },
                    {  945,        945,          1195,       1045,           kCrowd },
                    { 1195,       1045,          1465,       kOuterNorthZ,   kCrowd },
                    { 1465,       kOuterNorthZ,  kHalfWallX, kOuterNorthZ,   kCrowd }, // Meets East solid half-wall
                    { kHalfWallX, kOuterNorthZ,  kHalfWallX, kOuterSouthZ,   kSolid }, // EAST SOLID HALF-WALL TO STANDS!
                    { kHalfWallX, kOuterSouthZ,  1440,      -1065,           kCrowd }, // South-East seating edge
                    { 1440,      -1065,          1200,       kSouthRow1Z,    kCrowd },
                    { 1200,       kSouthRow1Z,      0,       kSouthRow1Z,    kCrowd }, // South-East front-row crowd
                });
            }
            // West outer perimeter: South-West crowd edge -> West solid half-wall -> NW +Z crowd diagonal edge
            if (crowd_ok) {
                crowd_ok = make_poly_span({
                    {     0,       kSouthRow1Z,  -1200,       kSouthRow1Z,   kCrowd }, // South-West front-row crowd
                    { -1200,       kSouthRow1Z,  -1440,      -1065,          kCrowd },
                    { -1440,      -1065,         -kHalfWallX, kOuterSouthZ,  kCrowd },
                    { -kHalfWallX, kOuterSouthZ, -kHalfWallX, kOuterNorthZ,  kSolid }, // WEST SOLID HALF-WALL TO STANDS!
                    { -kHalfWallX, kOuterNorthZ, -1465,       kOuterNorthZ,  kCrowd },
                    { -1465,       kOuterNorthZ, -1195,       1045,          kCrowd },
                    { -1195,       1045,          -945,        945,          kCrowd },
                    {  -945,        945,          -695,        845,          kCrowd },
                    {  -695,        845,          -545,        745,          kCrowd },
                    {  -545,        745,          -468,        695,          kCrowd }, // Seals straight +Z front row at NW corner
                });
            }
            // 4c. East (+X) and West (-X) intact floor-seating section forcefields (Rows 1..8, normals pointing OUTWARD).
            //     Front edge meets the outer straight barricade at (|x|=661, z=+-500) so straight front rows are
            //     blocked by people, while NE/SE/NW/SW rounded corners open cleanly into the natural inter-section aisles!
            if (crowd_ok) {
                crowd_ok = make_poly_span({
                    {  661,          500,  661,         -500, kCrowd }, // Front row behind straight +X barricade
                    {  661,         -500,  745,         -690, kCrowd }, // SE corner opening edge
                    {  745,         -690, 1045,         -838, kCrowd }, // SE aisle north edge
                    { 1045,         -838, 1355,         -815, kCrowd },
                    { 1355,         -815, kConcourseInX,-785, kCrowd }, // SE outer concourse turn (clears Row 7 back edge)
                    { kConcourseInX,-785, kConcourseInX, 815, kCrowd }, // East outer concourse inner edge (~159u to half-wall!)
                    { kConcourseInX, 815, 1355,          895, kCrowd }, // NE outer concourse turn
                    { 1355,          895, 1045,          835, kCrowd }, // NE diagonal aisle south edge
                    { 1045,          835,  745,          690, kCrowd },
                    {  745,          690,  661,          500, kCrowd }, // NE corner opening edge
                });
            }
            if (crowd_ok) {
                crowd_ok = make_poly_span({
                    {  -661,         -500,  -661,          500, kCrowd }, // Front row behind straight -X barricade
                    {  -661,          500,  -745,          690, kCrowd }, // NW corner opening edge
                    {  -745,          690, -1045,          835, kCrowd }, // NW diagonal aisle south edge
                    { -1045,          835, -1355,          895, kCrowd },
                    { -1355,          895, -kConcourseInX, 815, kCrowd }, // NW outer concourse turn
                    { -kConcourseInX, 815, -kConcourseInX,-785, kCrowd }, // West outer concourse inner edge (~159u to half-wall!)
                    { -kConcourseInX,-785, -1355,         -815, kCrowd }, // SW outer concourse turn
                    { -1355,         -815, -1045,         -838, kCrowd }, // SW aisle north edge
                    { -1045,         -838,  -745,         -690, kCrowd },
                    {  -745,         -690,  -661,         -500, kCrowd }, // SW corner opening edge
                });
            }
            // 4c2. Solid environmental prop collision in playable crowd areas (outward-facing closed loops):
            //      - Custom arena.json["crowd_props"] boxes if provided;
            //      - Recurring WWE '13 indoor lower-left production/timekeeper crate (X=[-652,-532], Z=[-927,-804]);
            //      - Outdoor Tribute to the Troops corner vehicles/crates (clamped safely to keep aisles open!).
            {
                std::vector<std::array<int, 4>> prop_boxes = arcade_arenas_crowd_props();
                if (prop_boxes.empty()) {
                    if (arcade_arenas_outdoor_active()) {
                        // Tribute to the Troops (WWE '12) corner vehicles & supply crates along outer concourse corners
                        prop_boxes.push_back({  1163,  1560, -1080,  -740 });
                        prop_boxes.push_back({ -1560, -1163, -1080,  -740 });
                        prop_boxes.push_back({  1366,  1560,   981,  1120 });
                        prop_boxes.push_back({ -1560, -1366,   981,  1120 });
                    } else {
                        // Recurring WWE '13 lower-left production/timekeeper crate outside SW barricade corner
                        prop_boxes.push_back({  -652,  -532,  -927,  -804 });
                    }
                }
                for (const auto& b : prop_boxes) {
                    if (!crowd_ok) break;
                    const int x0 = std::min(b[0], b[1]), x1 = std::max(b[0], b[1]);
                    const int z0 = std::min(b[2], b[3]), z1 = std::max(b[2], b[3]);
                    if (x1 - x0 < 16 || z1 - z0 < 16) continue;
                    // Outward-facing CCW loop in (x, z) so put_wall normal (dz/l, -dx/l) points OUTWARD from solid prop!
                    crowd_ok = make_poly_span({
                        { x0, z1, x0, z0, kSolid },
                        { x0, z0, x1, z0, kSolid },
                        { x1, z0, x1, z1, kSolid },
                        { x1, z1, x0, z1, kSolid },
                    });
                }
            }
            // 4d. Splice crowd-brawl spans into all 4 quadrant lists, fix[0..7], WALL_FLOOR, and rebuild WALL_LOOK.
            for (u32 q = 0; q < 4 && crowd_ok; ++q) {
                if (crowd_q[q].empty()) continue;
                const u32 old_q = nm::ref<u32>(o.v[WALL_Q] + 4u * q);
                const u32 old_f = o.fix[q], old_f4 = o.fix[4u + q];
                const u32 nq = list_append(old_q, crowd_q[q]);
                const u32 nf = list_append(old_f, crowd_q[q]);
                const u32 nf4 = list_append(old_f4, crowd_q[q]);
                if (!nq || !nf || !nf4) { crowd_ok = false; break; }
                nm::ref<u32>(o.v[WALL_Q] + 4u * q) = nq;
                o.fix[q] = nf;
                o.fix[4u + q] = nf4;
                if (o.v[WALL_FLOOR]) {
                    for (u32 e = o.v[WALL_FLOOR]; nm::ref<u32>(e) != 0u || nm::ref<u32>(e + 4u) != 0u; e += 20u) {
                        for (u32 k = 1; k < 5; ++k) {
                            if (nm::ref<u32>(e + 4u * k) == old_f) nm::ref<u32>(e + 4u * k) = nf;
                        }
                    }
                }
            }
            if (crowd_ok && o.fix_at) {
                for (u32 k = 0; k < 8; ++k) nm::ref<u32>(o.fix_at + 4u * k) = o.fix[k];
            }
            // 4e. Append flat y=0 crowd floor quad after r56 in WALL_FLOOR so floor_zone_at_vec works everywhere in the crowd.
            if (crowd_ok && o.v[WALL_FLOOR]) {
                const u32 r56 = copy_of_id(c, 56);
                if (r56) {
                    const auto rec56 = nm::view::WallRecordView::from(r56);
                    const int cf[12] = { -1650, 0, 1350, 1650, 0, 1350, 1650, 0, -1250, -1650, 0, -1250 };
                    const u32 r_cf = put_rec(cf, next_cid++, rec56.kind(), rec56.flags());
                    if (r_cf) {
                        nm::view::WallLinkRecView::from(r_cf).next_u() = nm::view::WallLinkRecView::from(r56).next_u();
                        nm::view::WallLinkRecView::from(r56).next_u() = r_cf;
                        for (u32 e = o.v[WALL_FLOOR]; nm::ref<u32>(e) != 0u || nm::ref<u32>(e + 4u) != 0u; e += 20u) {
                            const u32 sp = nm::ref<u32>(e);
                            if (sp && nm::view::U32PairView::from(sp).second() == r56) {
                                nm::view::U32PairView::from(sp).second() = r_cf;
                                break;
                            }
                        }
                    }
                }
            }
            // 4f. Rebuild WALL_LOOK from the updated 4 quadrant lists.
            if (crowd_ok) {
                std::vector<u32> look;
                for (u32 q = 0; q < 4; ++q) {
                    for (u32 l = nm::ref<u32>(o.v[WALL_Q] + 4u * q), s; l && (s = nm::ref<u32>(l)) != 0u; l += 4u) {
                        if (std::find(look.begin(), look.end(), s) == look.end()) look.push_back(s);
                    }
                }
                const u32 nlook = list_with(0, 0, look);
                if (nlook) {
                    o.v[WALL_LOOK] = nlook;
                    o.crowd_brawl_active = true;
                    o.bar_poly_in.clear();
                    o.bar_poly_out.clear();
                    o.bar_poly_in.reserve(N + 1u);
                    o.bar_poly_out.reserve(N + 1u);
                    for (size_t k = 0; k <= N; ++k) {
                        o.bar_poly_in.emplace_back(px[k], pz[k]);
                        o.bar_poly_out.emplace_back(static_cast<f32>(ox[k]), static_cast<f32>(oz[k]));
                    }
                    std::fprintf(stderr, "[arena walls] in-crowd fighting walkway active: %zu outer barricade + forcefields (q0=%zu q1=%zu q2=%zu q3=%zu)\n",
                                 outer_bar.size(), crowd_q[0].size(), crowd_q[1].size(), crowd_q[2].size(), crowd_q[3].size());
                } else {
                    crowd_ok = false;
                }
            }
            if (!crowd_ok) {
                std::fprintf(stderr, "[arena walls] in-crowd fighting walkway skipped: out of wall memory\n");
            }
        }
    } else if (c.ok && !bar && !native::hiac_in_stock_arena() && arcade_arenas_stock_shell_active() && o.v[WALL_Q]) {
        // Extend WWE '13 native In-Crowd Fighting to classic WWF No Mercy arenas ONLY when the
        // optional 3D crowd/stadium shell is active (and never during Hell in a Cell or stock 2D crowd mode).
        // Stock No Mercy's 4 beveled corners (IDs 13, 15, 17, 19) are only 75x75u (106u wide), much narrower
        // than WWE '13's ~240u rounded corners. Split ~85-90u corner-approach sub-segments off the ends of
        // straight rails 12, 14, 18, 20, 24, 28 directly adjacent to 13/15/17/19 so Strong Irish Whip into
        // any of the 4 corner barricades catches just as reliably as WWE '13/'12 while keeping the center
        // straight rails (where Row 0 front-row fans sit right behind the guardrail) non-vaultable!
        static constexpr int kInPts[10][2] = {
            {  140,  530 }, {  455,  530 }, {  530,  455 }, {  530, -615 }, {  455, -690 },
            { -455, -690 }, { -530, -615 }, { -530,  455 }, { -455,  530 }, { -140,  530 }
        };
        // Mitered outward crowd-side barricade vertices (~34u thickness, matching stock guardrail depth)
        // split along the exact same 4 corner vault zones so vaulting back to ringside matches 1:1.
        struct OuterSeg { int ax, az, bx, bz; bool vault; };
        static constexpr OuterSeg kOutSegs[17] = {
            // Reversed clockwise (from NW ramp end -> SW -> SE -> NE ramp end) so normals point OUT into crowd.
            { -185,  564, -370,  564, false }, // NW straight (behind Row 0)
            { -370,  564, -469,  564, true  }, // NW corner approach (north)
            { -469,  564, -564,  469, true  }, // NW bevel
            { -564,  469, -564,  365, true  }, // NW corner approach (west)
            { -564,  365, -564, -525, false }, // West straight (behind Row 0)
            { -564, -525, -564, -629, true  }, // SW corner approach (west)
            { -564, -629, -469, -724, true  }, // SW bevel
            { -469, -724, -365, -724, true  }, // SW corner approach (south)
            { -365, -724,  365, -724, false }, // South straight (behind dual announce tables)
            {  365, -724,  469, -724, true  }, // SE corner approach (south)
            {  469, -724,  564, -629, true  }, // SE bevel
            {  564, -629,  564, -525, true  }, // SE corner approach (east)
            {  564, -525,  564,  365, false }, // East straight (behind Row 0)
            {  564,  365,  564,  469, true  }, // NE corner approach (east)
            {  564,  469,  469,  564, true  }, // NE bevel
            {  469,  564,  370,  564, true  }, // NE corner approach (north)
            {  370,  564,  185,  564, false }, // NE straight (behind Row 0)
        };
        static constexpr u16 kInnerVaultFlags = static_cast<u16>(0x1121u | crowd_brawl::kWallBarricadeVault);
        u16 next_cid = 600u;

        // Tag stock's 4 beveled corner inner records (13, 15, 17, 19) with 0x1121 | kWallBarricadeVault.
        for (int cid : { 13, 15, 17, 19 }) {
            if (const u32 r = copy_of_id(c, cid)) {
                auto rv = nm::view::WallRecordView::from(r);
                rv.flags() = static_cast<u16>(static_cast<u16>(rv.flags()) | kInnerVaultFlags);
            }
        }
        // Split ~85-90u corner-approach vault segments adjacent to 13, 15, 17, 19 directly inside the existing
        // linked chain (keeping all quadrant span first/last pointers and dual-table break links 100% intact!).
        {
            const u32 r12 = copy_of_id(c, 12), r13 = copy_of_id(c, 13), r14 = copy_of_id(c, 14);
            const u32 r15 = copy_of_id(c, 15), r17 = copy_of_id(c, 17), r18 = copy_of_id(c, 18);
            const u32 r19 = copy_of_id(c, 19), r20 = copy_of_id(c, 20);
            const u32 r24 = copy_of_id(c, 24), r28 = copy_of_id(c, 28);
            // NE north approach: r12 (140,530)->(370,530) -> r12_ne (370,530)->(455,530) -> r13
            if (r12 && r13 && nm::view::WallLinkRecView::from(r12).next_u() == r13) {
                if (const u32 seg = put_wall(370, 530, 455, 530, next_cid++, 0x0008u, kInnerVaultFlags, 100)) {
                    set_rec_xz(r12, 140, 530, 370, 530, 100);
                    nm::view::WallLinkRecView::from(r12).next_u() = seg;
                    nm::view::WallLinkRecView::from(seg).next_u() = r13;
                }
            }
            // NE/SE east approaches: r13 -> r14_ne (530,455)->(530,365) -> r14 (530,365)->(530,-525) -> r14_se (530,-525)->(530,-615) -> r15
            if (r13 && r14 && r15 &&
                nm::view::WallLinkRecView::from(r13).next_u() == r14 &&
                nm::view::WallLinkRecView::from(r14).next_u() == r15) {
                const u32 s_ne = put_wall(530, 455, 530, 365, next_cid++, 0x0008u, kInnerVaultFlags, 100);
                const u32 s_se = put_wall(530, -525, 530, -615, next_cid++, 0x0008u, kInnerVaultFlags, 100);
                if (s_ne && s_se) {
                    set_rec_xz(r14, 530, 365, 530, -525, 100);
                    nm::view::WallLinkRecView::from(r13).next_u()  = s_ne;
                    nm::view::WallLinkRecView::from(s_ne).next_u() = r14;
                    nm::view::WallLinkRecView::from(r14).next_u()  = s_se;
                    nm::view::WallLinkRecView::from(s_se).next_u() = r15;
                }
            }
            // SE south approach: r15 -> r24_se (455,-690)->(365,-690) -> r24 (365,-690)->(278,-690) (preserves t2_brk_at = &r24.next!)
            if (r15 && r24 && nm::view::WallLinkRecView::from(r15).next_u() == r24) {
                const int r24_bx = static_cast<s16>(nm::ref<s16>(r24 + 6u));
                const int r24_bz = static_cast<s16>(nm::ref<s16>(r24 + 10u));
                if (r24_bx < 340) {
                    if (const u32 seg = put_wall(455, -690, 365, -690, next_cid++, 0x0008u, kInnerVaultFlags, 100)) {
                        set_rec_xz(r24, 365, -690, r24_bx, r24_bz, 100);
                        nm::view::WallLinkRecView::from(r15).next_u() = seg;
                        nm::view::WallLinkRecView::from(seg).next_u() = r24;
                    }
                }
            }
            // SW south approach: r28 (-278,-690)->(-365,-690) -> r28_sw (-365,-690)->(-455,-690) -> r17 (preserves r16.next = r28!)
            if (r28 && r17 && nm::view::WallLinkRecView::from(r28).next_u() == r17) {
                const int r28_ax = static_cast<s16>(nm::ref<s16>(r28 + 0u));
                const int r28_az = static_cast<s16>(nm::ref<s16>(r28 + 4u));
                if (r28_ax > -340) {
                    if (const u32 seg = put_wall(-365, -690, -455, -690, next_cid++, 0x0008u, kInnerVaultFlags, 100)) {
                        set_rec_xz(r28, r28_ax, r28_az, -365, -690, 100);
                        nm::view::WallLinkRecView::from(r28).next_u() = seg;
                        nm::view::WallLinkRecView::from(seg).next_u() = r17;
                    }
                }
            }
            // SW/NW west approaches: r17 -> r18_sw (-530,-615)->(-530,-525) -> r18 (-530,-525)->(-530,365) -> r18_nw (-530,365)->(-530,455) -> r19
            if (r17 && r18 && r19 &&
                nm::view::WallLinkRecView::from(r17).next_u() == r18 &&
                nm::view::WallLinkRecView::from(r18).next_u() == r19) {
                const u32 s_sw = put_wall(-530, -615, -530, -525, next_cid++, 0x0008u, kInnerVaultFlags, 100);
                const u32 s_nw = put_wall(-530, 365, -530, 455, next_cid++, 0x0008u, kInnerVaultFlags, 100);
                if (s_sw && s_nw) {
                    set_rec_xz(r18, -530, -525, -530, 365, 100);
                    nm::view::WallLinkRecView::from(r17).next_u()  = s_sw;
                    nm::view::WallLinkRecView::from(s_sw).next_u() = r18;
                    nm::view::WallLinkRecView::from(r18).next_u()  = s_nw;
                    nm::view::WallLinkRecView::from(s_nw).next_u() = r19;
                }
            }
            // NW north approach: r19 -> r20_nw (-455,530)->(-370,530) -> r20 (-370,530)->(-140,530)
            if (r19 && r20 && nm::view::WallLinkRecView::from(r19).next_u() == r20) {
                if (const u32 seg = put_wall(-455, 530, -370, 530, next_cid++, 0x0008u, kInnerVaultFlags, 100)) {
                    set_rec_xz(r20, -370, 530, -140, 530, 100);
                    nm::view::WallLinkRecView::from(r19).next_u() = seg;
                    nm::view::WallLinkRecView::from(seg).next_u() = r20;
                }
            }
        }
        std::vector<u32> crowd_q[4];
        auto add_span_loop = [&](const std::vector<u32>& rr, int xmin, int xmax, int zmin, int zmax) -> bool {
            if (rr.empty()) return true;
            for (size_t j = 0; j + 1 < rr.size(); ++j) nm::view::WallLinkRecView::from(rr[j]).next_u() = rr[j + 1];
            nm::view::WallLinkRecView::from(rr.back()).next_u() = rr.front();
            const u32 sp = own_take(8);
            if (!sp) return false;
            const auto sv = nm::view::U32PairView::from(sp);
            sv.first() = rr.front();
            sv.second() = rr.back();
            for (int q = 0; q < 4; ++q) {
                if (box_in_quad(xmin, xmax, zmin, zmax, q)) crowd_q[q].push_back(sp);
            }
            return true;
        };
        constexpr u16 kCrowd = static_cast<u16>(0x0001u | crowd_brawl::kWallCrowdPeople);
        constexpr u16 kSolid = 0x0101u;
        constexpr u16 kOuterStraight = static_cast<u16>(0x1101u | crowd_brawl::kWallBarricadeOuter);
        constexpr u16 kOuterVault    = static_cast<u16>(0x1101u | crowd_brawl::kWallBarricadeOuter | crowd_brawl::kWallBarricadeVault);
        struct PolyEdge { int ax, az, bx, bz; u16 fl; };
        auto make_poly_span = [&](const std::vector<PolyEdge>& edges) -> bool {
            std::vector<u32> recs;
            recs.reserve(edges.size());
            int xmin = 99999, xmax = -99999, zmin = 99999, zmax = -99999;
            for (const auto& e : edges) {
                const u32 r = put_wall(e.ax, e.az, e.bx, e.bz, next_cid++, 0x0008u, e.fl, 100);
                if (!r) return false;
                recs.push_back(r);
                xmin = std::min({ xmin, e.ax, e.bx }); xmax = std::max({ xmax, e.ax, e.bx });
                zmin = std::min({ zmin, e.az, e.bz }); zmax = std::max({ zmax, e.az, e.bz });
            }
            return add_span_loop(recs, xmin, xmax, zmin, zmax);
        };

        // 1. Reversed-winding crowd-side outer barricade face (matching the 4 expanded corner vault zones 1:1)
        std::vector<u32> outer_bar;
        int ob_x0 = 99999, ob_x1 = -99999, ob_z0 = 99999, ob_z1 = -99999;
        bool crowd_ok = true;
        for (const auto& seg : kOutSegs) {
            const u16 fl = seg.vault ? kOuterVault : kOuterStraight;
            const u32 r = put_wall(seg.ax, seg.az, seg.bx, seg.bz, next_cid++, 0x0008u, fl, 100);
            if (!r) { crowd_ok = false; break; }
            outer_bar.push_back(r);
            ob_x0 = std::min({ ob_x0, seg.ax, seg.bx }); ob_x1 = std::max({ ob_x1, seg.ax, seg.bx });
            ob_z0 = std::min({ ob_z0, seg.az, seg.bz }); ob_z1 = std::max({ ob_z1, seg.az, seg.bz });
        }
        if (crowd_ok) crowd_ok = add_span_loop(outer_bar, ob_x0, ob_x1, ob_z0, ob_z1);

        // 2. Outer arena perimeter (solid East/West lower-bowl half-walls at +-1555 + North/South crowd forcefields
        //    + ramp-flank seals at +-185 so crowd wrestlers stay inside the walkable concourse & corner aisles).
        if (crowd_ok) {
            constexpr int kHW = crowd_brawl::kHalfWallX;
            crowd_ok = make_poly_span({
                {  185,   564,   185,  1120, kSolid }, // East ramp flank seal
                {  185,  1120,  kHW,   1120, kCrowd }, // North-East outer crowd limit
                {  kHW,  1120,  kHW,   -920, kSolid }, // Solid East lower-bowl padded divider wall
                {  kHW,  -920, -kHW,   -920, kCrowd }, // South outer crowd limit (leaves Z in [-855,-725] behind-tables corridor!)
                { -kHW,  -920, -kHW,   1120, kSolid }, // Solid West lower-bowl padded divider wall
                { -kHW,  1120,  -185,  1120, kCrowd }, // North-West outer crowd limit
                { -185,  1120,  -185,   564, kSolid }, // West ramp flank seal
                { -185,   564,   185,   564, kSolid }, // Ramp entrance cap
            });
        }
        // 3. East (+X) and West (-X) intact seating-block forcefields (aligned 1:1 with QA-17 stock_crowd_layout.h!)
        if (crowd_ok) {
            crowd_ok = make_poly_span({
                {  585,  395,   585, -555, kCrowd },
                {  585, -555,  1325, -770, kCrowd },
                { 1325, -770,  1325,  710, kCrowd },
                { 1325,  710,   585,  395, kCrowd },
            });
        }
        if (crowd_ok) {
            crowd_ok = make_poly_span({
                { -585, -555,  -585,  395, kCrowd },
                { -585,  395, -1325,  710, kCrowd },
                {-1325,  710, -1325, -770, kCrowd },
                {-1325, -770,  -585, -555, kCrowd },
            });
        }
        // 4. North (+Z) left & right front seating-block forcefields (behind straight +Z rails, leaving NE/NW corner aisles wide open!)
        if (crowd_ok) {
            crowd_ok = make_poly_span({
                {  210,  585,   430,  585, kCrowd },
                {  430,  585,  1040, 1080, kCrowd },
                { 1040, 1080,   210, 1080, kCrowd },
                {  210, 1080,   210,  585, kCrowd },
            });
        }
        if (crowd_ok) {
            crowd_ok = make_poly_span({
                { -430,  585,  -210,  585, kCrowd },
                { -210,  585,  -210, 1080, kCrowd },
                { -210, 1080, -1040, 1080, kCrowd },
                {-1040, 1080,  -430,  585, kCrowd },
            });
        }
        // 5. Splice into WALL_Q / fix[0..7] / WALL_FLOOR, append y=0 crowd floor quad, rebuild WALL_LOOK!
        for (u32 q = 0; q < 4 && crowd_ok; ++q) {
            if (crowd_q[q].empty()) continue;
            const u32 old_q = nm::ref<u32>(o.v[WALL_Q] + 4u * q);
            const u32 old_f = o.fix[q], old_f4 = o.fix[4u + q];
            const u32 nq = list_append(old_q, crowd_q[q]);
            const u32 nf = list_append(old_f, crowd_q[q]);
            const u32 nf4 = list_append(old_f4, crowd_q[q]);
            if (!nq || !nf || !nf4) { crowd_ok = false; break; }
            nm::ref<u32>(o.v[WALL_Q] + 4u * q) = nq;
            o.fix[q] = nf;
            o.fix[4u + q] = nf4;
            if (o.v[WALL_FLOOR]) {
                for (u32 e = o.v[WALL_FLOOR]; nm::ref<u32>(e) != 0u || nm::ref<u32>(e + 4u) != 0u; e += 20u) {
                    for (u32 k = 1; k < 5; ++k) {
                        if (nm::ref<u32>(e + 4u * k) == old_f) nm::ref<u32>(e + 4u * k) = nf;
                    }
                }
            }
        }
        if (crowd_ok && o.fix_at) {
            for (u32 k = 0; k < 8; ++k) nm::ref<u32>(o.fix_at + 4u * k) = o.fix[k];
        }
        if (crowd_ok && o.v[WALL_FLOOR]) {
            const u32 r56 = copy_of_id(c, 56);
            if (r56) {
                const auto rec56 = nm::view::WallRecordView::from(r56);
                const int cf[12] = { -1650, 0, 1250, 1650, 0, 1250, 1650, 0, -1050, -1650, 0, -1050 };
                const u32 r_cf = put_rec(cf, next_cid++, rec56.kind(), rec56.flags());
                if (r_cf) {
                    nm::view::WallLinkRecView::from(r_cf).next_u() = nm::view::WallLinkRecView::from(r56).next_u();
                    nm::view::WallLinkRecView::from(r56).next_u() = r_cf;
                    for (u32 e = o.v[WALL_FLOOR]; nm::ref<u32>(e) != 0u || nm::ref<u32>(e + 4u) != 0u; e += 20u) {
                        const u32 sp = nm::ref<u32>(e);
                        if (sp && nm::view::U32PairView::from(sp).second() == r56) {
                            nm::view::U32PairView::from(sp).second() = r_cf;
                            break;
                        }
                    }
                }
            }
        }
        if (crowd_ok) {
            std::vector<u32> look;
            for (u32 q = 0; q < 4; ++q) {
                for (u32 l = nm::ref<u32>(o.v[WALL_Q] + 4u * q), s; l && (s = nm::ref<u32>(l)) != 0u; l += 4u) {
                    if (std::find(look.begin(), look.end(), s) == look.end()) look.push_back(s);
                }
            }
            const u32 nlook = list_with(0, 0, look);
            if (nlook) {
                o.v[WALL_LOOK] = nlook;
                o.crowd_brawl_active = true;
                o.ramp_z0 = 525.0f;
                o.ramp_half_x = 185.0f;
                o.bar_poly_in.clear();
                o.bar_poly_out.clear();
                for (int k = 0; k < 10; ++k) {
                    o.bar_poly_in.emplace_back(static_cast<f32>(kInPts[k][0]), static_cast<f32>(kInPts[k][1]));
                }
                static constexpr int kOutPoly[10][2] = {
                    {  185,  564 }, {  469,  564 }, {  564,  469 }, {  564, -629 }, {  469, -724 },
                    { -469, -724 }, { -564, -629 }, { -564,  469 }, { -469,  564 }, { -185,  564 }
                };
                for (int k = 0; k < 10; ++k) {
                    o.bar_poly_out.emplace_back(static_cast<f32>(kOutPoly[k][0]), static_cast<f32>(kOutPoly[k][1]));
                }
                std::fprintf(stderr, "[arena walls] classic 3D-crowd fighting active (4 expanded corner vault zones + corner aisles + concourse)\n");
            }
        }
    }
    if (native::hiac_in_stock_arena() && c.ok) {
        // Build arena-specific Hell in a Cell perimeter walls using dynamic dimensions from hiac_get_dims():
        //   - No Mercy arenas: expanded +-430 X / +-415 Z (150u left/right inside alley, 135u front/back)
        //   - WWE '13 arenas:  larger +-475 X / +-460 Z / Y=510 fitting expanded +-627/-855 barricades
        //   - Commentary-table-side (-Z) corner OMG! breakable bay (X in [breach_x0, breach_x1])
        //   - Roof-perimeter soft containment loop (IDs 916..919, cls=0, flags=0 -> stops walking/running cleanly
        //     with ZERO invisible-wall head slams or whip bounces!)
        //   - 4 dynamic roof-hole containment loops (IDs 920..935, 4 panels x 4 edges -> enabled dynamically
        //     when panel_hp[pid] == 0 so wrestlers can NEVER walk across empty broken holes!)
        native::HiacDims hd{};
        native::hiac_get_dims(&hd);
        o.hiac_dims = hd;
        const int kInW    = static_cast<int>(std::lround(hd.in_w));
        const int kInD    = static_cast<int>(std::lround(hd.in_d));
        const int kInDP   = static_cast<int>(std::lround(hd.in_d_pos));
        const int kOutW   = static_cast<int>(std::lround(hd.out_w));
        const int kOutD   = static_cast<int>(std::lround(hd.out_d));
        const int kOutDP  = static_cast<int>(std::lround(hd.out_d_pos));
        const int kRoofW  = static_cast<int>(std::lround(hd.roof_w));
        const int kRoofD  = static_cast<int>(std::lround(hd.roof_d));
        const int kRoofDP = static_cast<int>(std::lround(hd.roof_d_pos));
        const int kDX0    = static_cast<int>(std::lround(hd.door_x0));
        const int kDX1    = static_cast<int>(std::lround(hd.door_x1));
        const int kBX0    = static_cast<int>(std::lround(hd.breach_x0));
        const int kBX1    = static_cast<int>(std::lround(hd.breach_x1));
        const int kSZ0    = static_cast<int>(std::lround(hd.side_panel_z0));
        const int kSZ1    = static_cast<int>(std::lround(hd.side_panel_z1));
        const int kTopY   = static_cast<int>(std::lround(hd.roof_y));
        constexpr u16 kCellCls   = 0x0008u;
        constexpr u16 kCellFlags = 0x0101u;
        // Soft containment flags (0x0000) for roof edges & roof holes: otf_push_out_of_walls_worker still
        // enforces clean positional containment so wrestlers stop safely at edges and cannot walk over holes,
        // while stock wall-crash / head-slam / Irish-whip rebound routines NEVER fire against empty air!
        constexpr u16 kRoofCls   = 0x0000u;
        constexpr u16 kRoofFlags = 0x0000u;

        auto make_loop_span = [&](const std::vector<u32>& recs) -> u32 {
            if (recs.empty()) return 0u;
            for (size_t i = 0; i + 1 < recs.size(); ++i) {
                nm::view::WallLinkRecView::from(recs[i]).next_u() = recs[i + 1];
            }
            nm::view::WallLinkRecView::from(recs.back()).next_u() = recs.front();
            const u32 sp = own_take(8u);
            if (!sp) return 0u;
            nm::view::U32PairView::from(sp).first()  = recs.front();
            nm::view::U32PairView::from(sp).second() = recs.back();
            return sp;
        };

        std::vector<u32> in_recs, out_recs, roof_recs;
        auto push_in = [&](int ax, int az, int bx, int bz, u16 wid) -> u32 {
            const u32 r = put_wall(ax, az, bx, bz, wid, kCellCls, kCellFlags, kTopY);
            if (r) in_recs.push_back(r);
            return r;
        };
        auto push_out = [&](int ax, int az, int bx, int bz, u16 wid) -> u32 {
            const u32 r = put_wall(ax, az, bx, bz, wid, kCellCls, kCellFlags, kTopY);
            if (r) out_recs.push_back(r);
            return r;
        };
        auto push_roof = [&](int ax, int az, int bx, int bz, u16 wid) -> u32 {
            const u32 r = put_wall(ax, az, bx, bz, wid, kRoofCls, kRoofFlags, 260);
            if (r) roof_recs.push_back(r);
            return r;
        };

        // Inner Cell loop (clockwise from (-kInW, +kInDP) -> normals point INWARD).
        // Round 9 Item 3: Retain ONLY ramp-facing +Z Door (side 0) and announce-table-facing -Z
        // full-bay Breakable Panel (side 2). Left (-X) and right (+X) crowd-facing walls are solid!
        push_in(-kInW,  kInDP, kDX0,  kInDP, native::kHiacWallIdBase + 0u);  // +Z inner left
        o.hiac_door_rec_in = push_in(kDX0, kInDP, kDX1, kInDP, native::kHiacWallIdDoorIn); // +Z inner Door
        push_in(kDX1,  kInDP,  kInW,  kInDP, native::kHiacWallIdBase + 1u);  // +Z inner right
        push_in( kInW,  kInDP,  kInW, -kInD, native::kHiacWallIdSideInBase + 0u); // +X inner solid wall
        o.hiac_px_panel_rec_in = 0u;
        const int kInBX1 = std::min(kInW, kBX1);
        if (kInW > kInBX1 + 4) {
            push_in( kInW, -kInD, kInBX1, -kInD, native::kHiacWallIdBase + 3u);
        }
        o.hiac_breach_rec_in = push_in(kInBX1, -kInD, kBX0, -kInD, native::kHiacWallIdBreachIn); // -Z inner RIGHT OMG! Breach
        push_in(kBX0, -kInD, -kBX0, -kInD, native::kHiacWallIdBase + 5u);  // -Z inner solid center (behind Tables 1 & 2)
        o.hiac_breach_left_rec_in = push_in(-kBX0, -kInD, -kInBX1, -kInD, native::kHiacWallIdBreachLeftIn); // -Z inner LEFT OMG! Breach
        if (kInW > kInBX1 + 4) {
            push_in(-kInBX1, -kInD, -kInW, -kInD, native::kHiacWallIdBase + 2u);
        }
        push_in(-kInW, -kInD, -kInW,  kInDP, native::kHiacWallIdSideInBase + 3u); // -X inner solid wall
        o.hiac_nx_panel_rec_in = 0u;

        // Outer Cell loop (counter-clockwise from (+kOutW, +kOutDP) -> normals point OUTWARD).
        push_out( kOutW,  kOutDP, kDX1,  kOutDP, native::kHiacWallIdOuterBase + 0u); // +Z outer right
        o.hiac_door_rec_out = push_out(kDX1, kOutDP, kDX0, kOutDP, native::kHiacWallIdDoorOut); // +Z outer Door
        push_out( kDX0,  kOutDP, -kOutW,  kOutDP, native::kHiacWallIdOuterBase + 1u); // +Z outer left
        push_out(-kOutW,  kOutDP, -kOutW, -kOutD, native::kHiacWallIdSideOutBase + 3u); // -X outer solid wall
        o.hiac_nx_panel_rec_out = 0u;
        const int kOutBX1 = std::min(kOutW, kBX1);
        if (kOutW > kOutBX1 + 4) {
            push_out(-kOutW, -kOutD, -kOutBX1, -kOutD, native::kHiacWallIdOuterBase + 2u);
        }
        o.hiac_breach_left_rec_out = push_out(-kOutBX1, -kOutD, -kBX0, -kOutD, native::kHiacWallIdBreachLeftOut); // -Z outer LEFT OMG! Breach
        push_out(-kBX0, -kOutD,  kBX0, -kOutD, native::kHiacWallIdOuterBase + 3u); // -Z outer solid center (behind Tables 1 & 2)
        o.hiac_breach_rec_out = push_out(kBX0, -kOutD, kOutBX1, -kOutD, native::kHiacWallIdBreachOut); // -Z outer RIGHT OMG! Breach
        if (kOutW > kOutBX1 + 4) {
            push_out(kOutBX1, -kOutD,  kOutW, -kOutD, native::kHiacWallIdOuterBase + 5u);
        }
        push_out( kOutW, -kOutD,  kOutW,  kOutDP, native::kHiacWallIdSideOutBase + 0u); // +X outer solid wall
        o.hiac_px_panel_rec_out = 0u;

        // Roof-perimeter soft containment loop (clockwise -> normals point INWARD, IDs 1116..1119).
        push_roof(-kRoofW,  kRoofDP,  kRoofW,  kRoofDP, native::kHiacWallIdRoofBase + 0u); // +Z roof rim
        push_roof( kRoofW,  kRoofDP,  kRoofW, -kRoofD,  native::kHiacWallIdRoofBase + 1u); // +X roof rim
        push_roof( kRoofW, -kRoofD,  -kRoofW, -kRoofD,  native::kHiacWallIdRoofBase + 2u); // -Z roof rim
        push_roof(-kRoofW, -kRoofD,  -kRoofW,  kRoofDP, native::kHiacWallIdRoofBase + 3u); // -X roof rim

        // 4 dynamic roof-hole exclusion loops (CCW -> normals point OUTWARD from each broken panel, IDs 920..935).
        // Start parked off-map (-9999) while intact; activated live by arena_hiac_set_panel_broken(pid, true).
        std::vector<u32> hole_spans;
        bool holes_ok = true;
        for (int pid = 0; pid < 4; ++pid) {
            std::vector<u32> hr;
            const u16 base_id = static_cast<u16>(native::kHiacWallIdHoleBase + pid * 4);
            for (int e = 0; e < 4; ++e) {
                const u32 r = put_wall(-9999, -9999, -9999, -9999, static_cast<u16>(base_id + e), kRoofCls, kRoofFlags, 0);
                o.hiac_hole_recs[pid][e] = r;
                if (r) hr.push_back(r);
            }
            const u32 sp_h = (hr.size() == 4u) ? make_loop_span(hr) : 0u;
            if (sp_h) hole_spans.push_back(sp_h);
            else holes_ok = false;
        }

        const u32 sp_in   = (in_recs.size()   >= 7u) ? make_loop_span(in_recs)   : 0u;
        const u32 sp_out  = (out_recs.size()  >= 7u) ? make_loop_span(out_recs)  : 0u;
        const u32 sp_roof = (roof_recs.size() == 4u) ? make_loop_span(roof_recs) : 0u;
        std::vector<u32> hiac_spans;
        if (sp_in && sp_out && sp_roof && holes_ok) {
            hiac_spans.push_back(sp_in);
            hiac_spans.push_back(sp_out);
            hiac_spans.push_back(sp_roof);
            for (u32 sh : hole_spans) hiac_spans.push_back(sh);
        }

        bool hiac_ok = (hiac_spans.size() == 7u && o.hiac_door_rec_in != 0u && o.hiac_door_rec_out != 0u &&
                        o.hiac_breach_rec_in != 0u && o.hiac_breach_rec_out != 0u &&
                        o.hiac_breach_left_rec_in != 0u && o.hiac_breach_left_rec_out != 0u);
        for (u32 q = 0; q < 4 && hiac_ok; ++q) {
            const u32 old_q = nm::ref<u32>(o.v[WALL_Q] + 4u * q);
            const u32 old_f = o.fix[q], old_f4 = o.fix[4u + q];
            const u32 nq = list_append(old_q, hiac_spans);
            const u32 nf = list_append(old_f, hiac_spans);
            const u32 nf4 = list_append(old_f4, hiac_spans);
            if (!nq || !nf || !nf4) { hiac_ok = false; break; }
            nm::ref<u32>(o.v[WALL_Q] + 4u * q) = nq;
            o.fix[q] = nf;
            o.fix[4u + q] = nf4;
            if (o.v[WALL_FLOOR]) {
                for (u32 e = o.v[WALL_FLOOR]; nm::ref<u32>(e) != 0u || nm::ref<u32>(e + 4u) != 0u; e += 20u) {
                    for (u32 k = 1; k < 5; ++k) {
                        if (nm::ref<u32>(e + 4u * k) == old_f) nm::ref<u32>(e + 4u * k) = nf;
                    }
                }
            }
        }
        if (hiac_ok && o.fix_at) {
            for (u32 k = 0; k < 8; ++k) nm::ref<u32>(o.fix_at + 4u * k) = o.fix[k];
        }
        if (hiac_ok) {
            std::vector<u32> look;
            for (u32 q = 0; q < 4; ++q) {
                for (u32 l = nm::ref<u32>(o.v[WALL_Q] + 4u * q), s; l && (s = nm::ref<u32>(l)) != 0u; l += 4u) {
                    if (std::find(look.begin(), look.end(), s) == look.end()) look.push_back(s);
                }
            }
            const u32 nlook = list_with(0, 0, look);
            if (nlook) {
                o.v[WALL_LOOK] = nlook;
                o.hiac_walls_active = true;
                std::fprintf(stderr, "[arena walls] Hell in a Cell loops built (%dx%d, Y=%d: +Z door X=%d..%d, -Z commentary OMG breach X=%d..%d, 4 dynamic roof holes)\n",
                             kInW, kInD, kTopY, kDX0, kDX1, kBX0, kBX1);
            }
        }
    }
    if (!c.ok) { std::fprintf(stderr, "[arena walls] the arena's own walls don't fit %u bytes: its barricade not made\n", OWN_BYTES); return; }
    play = o;
    std::fprintf(stderr, "[arena walls] the arena's own barricade: x %d -> %d, +z %d -> %d, -z %d -> %d: %zu records, %zu spans, %zu lists "
                 "of its own (%u bytes%s)\n", w[0], w[1], w[2], w[3], w[4], w[5], c.rec.size(), c.span.size(), c.list.size(), own_used,
                 c.no_steps ? ", step-less apron" : "");
}

// Publishes the walls in play to the lifted collision code (lift_bases) and refreshes
// the arena's zone table copy.
void set_bases() {
    lift_bases.arena_zone_top = play.v[WALL_TOP];
    lift_bases.arena_zone_t28 = play.v[WALL_T28];
    lift_bases.arena_zone_t30 = play.v[WALL_T30];
    lift_bases.arena_zone_aisle = play.v[WALL_AISLE];
    lift_bases.arena_zone_plane = play.v[WALL_PLANE];
    lift_bases.arena_rec_top = play.v[WALL_REC_TOP];
    lift_bases.arena_brk_val = play.v[WALL_BRK_VAL];
    lift_bases.arena_brk_at = play.v[WALL_BRK_AT];
    lift_bases.arena_brk_zone = play.v[WALL_BRK_ZONE];
    lift_bases.arena_zone_fix0 = play.fix[0]; lift_bases.arena_zone_fix1 = play.fix[1];
    lift_bases.arena_zone_fix2 = play.fix[2]; lift_bases.arena_zone_fix3 = play.fix[3];
    lift_bases.arena_zone_fix4 = play.fix[4]; lift_bases.arena_zone_fix5 = play.fix[5];
    lift_bases.arena_zone_fix6 = play.fix[6]; lift_bases.arena_zone_fix7 = play.fix[7];
    make_zone_table();
    if (zone_copy) lift_bases.arena_zone_table = zone_copy;
}

// recomp_arcade_arena_walls(table): arena.c's variables' addresses (WALL_COUNT of them), then the table's word count
void arena_walls_told_impl(uint8_t* rdram, uint32_t table) {
    if (!lift_rdram) lift_rdram = rdram;
    const u32 table_words = nm::ref<u32>(table + 4u * WALL_COUNT);
    if (table_words != WALL_COUNT + 1u) {
        std::fprintf(stderr, "[arena walls] arena.c's table at %08X says %u words, not %d: ignored\n", table,
                     table_words, WALL_COUNT + 1);
        return;
    }
    vars = table;
    told++;
    InPlay p;
    for (int k = 0; k < WALL_COUNT; k++) if (k != WALL_FIX) p.v[k] = var(k);
    p.fix_at = nm::ref<u32>(vars + 4u * WALL_FIX);
    for (u32 k = 0; k < 8; k++) p.fix[k] = nm::ref<u32>(p.fix_at + 4u * k);
    play = p;
    // Guard against pre-match calls before the match collision overlay (ovl_e) has loaded its wall records.
    auto wall_quads_loaded = [&]() -> bool {
        if (!play.v[WALL_Q]) return false;
        const u32 q0 = nm::ref<u32>(play.v[WALL_Q]);
        if (!Copier::mods(q0)) return false;
        const u32 sp0 = nm::ref<u32>(q0);
        if (!Copier::mods(sp0)) return false;
        const auto sv = nm::view::U32PairView::from(sp0);
        return Copier::mods(sv.first()) && Copier::mods(sv.second());
    };
    int16_t w[6];
    if (arcade_arenas_walls_in_play(w) && w[0] > 75 && w[2] > 75 && w[4] > 75) {
        if (native::hiac_in_stock_arena()) {
            // Ensure even compact / ring-only arenas have at least stock NM outer bounds (530/690)
            // so the smaller stock-NM Hell in a Cell (430x415) always has a clean walkable outside alley.
            for (int i = 0; i < 4; ++i) if (w[i] < 530) w[i] = 530;
            for (int i = 4; i < 6; ++i) if (w[i] < 690) w[i] = 690;
        }
        if (wall_quads_loaded()) make_own(w);
    } else if (native::hiac_in_stock_arena() && wall_quads_loaded()) {
        // QA-06: Preserve exact stock visual barricade boundaries (+-530 X, +530 +Z, -690 -Z)
        // so wrestlers can NEVER clip through the visual barricade into the crowd!
        // The +-385 Cell sits comfortably inside with 100u inside alley and 138u outside alley.
        const int16_t hiac_w[6] = { 530, 530, 530, 530, 690, 690 };
        make_own(hiac_w);
    } else if (wall_quads_loaded() && (!arena_without_table() || arcade_arenas_no_steps() || arcade_arenas_no_table() || arcade_arenas_stock_shell_active())) {
        const int16_t identity_w[6] = { 530, 530, 530, 530, 690, 690 };
        make_own(identity_w);
    }
    set_bases();
    if (qa)
        std::fprintf(stderr, "[arena walls] told %u: q %08X look %08X top %08X floor %08X fix %08X rec %08X brk %08X <- %08X, %08X%s\n", told,
                     play.v[WALL_Q], play.v[WALL_LOOK], play.v[WALL_TOP], play.v[WALL_FLOOR], play.fix_at, play.v[WALL_REC_TOP],
                     play.v[WALL_BRK_AT], play.v[WALL_BRK_VAL], play.v[WALL_BRK_ZONE], play.own ? " (the arena's own)" : "");
}

// Export wrapper: the mod passes the address of its wall-variable table.
void arena_walls_export(uint8_t* rdram, recomp_context* ctx) {
    arena_walls_told_impl(rdram, _arg<0, uint32_t>(rdram, ctx));
}

// Returns wall word `k` of the set in play (for WALL_FIX, the address of the array of
// eight fixed lists); 0 for an unknown index.
u32 arena_wall_in_play_impl(s32 k) {
    return k == WALL_FIX ? play.fix_at : (k >= 0 && k < WALL_COUNT ? play.v[k] : 0u);
}

// Export wrapper returning arena_wall_in_play_impl(k) to the mod.
void arena_wall_export(uint8_t* rdram, recomp_context* ctx) {
    _return<uint32_t>(ctx, arena_wall_in_play_impl(_arg<0, int32_t>(rdram, ctx)));
}

// (wwe13scale 2026-11-30) the folder arena in play's own walk map for the ring-and-stage walk (native_ringstage.cpp take: an
// XrsArena, gen/arenas_walls.py write_ringstage's layout -- s16 x0, z0, w, h; the cells (u8 height / 2, 255 not walkable); s16
// front, own_y, ax, az, qx, qz, crowd_z, crowd_y), made from its own walk in a block of the exe's own; 0 when the arena in play
// has none (the based-on arena's map, `based`, as ever). own_y is 1: native::ringstage_floor_height gives state 163 (Rumble
// entrants and run-ins) this walk map's height directly, so rs::lift() does not double-lift them.
u32 rs_block = 0;
constexpr u32 RS_BYTES = 0x10000u, RS_HEAD = 32u;
// Builds the folder arena's own walk map (header + height cells) from its walk's grid
// and returns its address, or 0 to keep using the based-on arena's map.
u32 own_walk_map(u32 based) {
    const nlohmann::json* w = arcade_arenas_walk_in_play();
    if (!w || !based) return 0u;
    const auto& g = (*w)["grid"];
    const int gw = g.value("w", 0), gh = g.value("h", 0);
    if (gw <= 0 || gh <= 0 || !g["cells"].is_array() || g["cells"].size() != size_t(gw) * size_t(gh) || RS_HEAD + u32(gw * gh) > RS_BYTES) {
        std::fprintf(stderr, "[arena walls] the arena's own walk map is not whole: the based-on arena's map\n");
        return 0u;
    }
    if (!rs_block) rs_block = arcade_packs_native_block(RS_BYTES);
    const u32 m = rs_block, cells = rs_block + RS_HEAD;
    auto h = [&](u32 off, int v) { nm::ref<s16>(m + off) = static_cast<s16>(v); };
    h(0, g.value("x0", 0)); h(2, g.value("z0", 0)); h(4, gw); h(6, gh);
    nm::ref<u32>(m + 8u) = cells;
    h(12, w->value("front", 0)); h(14, 1);
    h(16, (*w)["arrive"][0].get<int>()); h(18, (*w)["arrive"][1].get<int>());
    h(20, (*w)["crash_test"][0].get<int>()); h(22, (*w)["crash_test"][1].get<int>());
    h(24, w->value("crowd_z", 0)); h(26, w->value("crowd_y", 0));
    u32 k = 0;
    for (const auto& v : g["cells"]) nm::ref<u8>(cells + k++) = static_cast<u8>(v.get<int>());
    if (qa) std::fprintf(stderr, "[arena walls] the arena's own walk map at %08X: %dx%d from %d,%d, front %d, arrival %d,%d\n", m, gw, gh,
                         g.value("x0", 0), g.value("z0", 0), w->value("front", 0), (*w)["arrive"][0].get<int>(), (*w)["arrive"][1].get<int>());
    return m;
}

// (abi.py's float register mirror: the original's writes of f0, kept in the context as it writes them)
struct OutF0 {
    uint32_t& bits;
    const OutF0& operator=(f32 value) const { bits = __builtin_bit_cast(uint32_t, value); return *this; }
};

}  // namespace

// Native entry: same as the mod export, for callers inside the executable.
void native_arena_walls_told(u32 table) {
    arena_walls_told_impl(lift_rdram, table);
}

// Native entry: returns word `which` of the walls in play.
u32 native_arena_wall_in_play(s32 which) {
    return arena_wall_in_play_impl(which);
}

namespace native {

// func_8012D82C, the CPU's look ahead for a wall on its way: our own copy of its converted text (tools/lift candidates,
// the proved original), the one change at its row of 0x8014DA2C: row 0 (the ring venues') is the arena's look list in play.
s32 walls_look_ahead_vec(P<void> arg0, s32 arg1, f32* out_dist, s32* out_wall) {
    if (qa && zone_copy) check_zone_table();
    nm::Vec3f ray_start{0.0f, 0.0f, 0.0f};
    f32 hit_dist = 0.0f;
    f32 best_dist;
    s32 hit_found;
    s32 zone_idx;
    s32 match_area_id;
    s32 wall_quad;
    s32 best_wall;
    s32 found_wall;
    s32 area_row;
    s32 wrestler_area_bits;
    P<P<void>> wall_list_cursor;
    P<void> wall_chain;

    // Pick the ray start: wrestlers with area bit 2 use their own position (with flag 0x800,
    // one axis is taken from the body position instead, chosen by zone index); everyone
    // else uses the body position. A constant height offset is added to the wrestler's y.
    const auto wrestler = nm::view::WrestlerView::from(arg0);
    if (native::hiac_skip_stock_walls(arg0.a)) return 0;
    if (wrestler.area_bits() & 2) {
        ray_start.x = wrestler.x();
        ray_start.y = (f32) ((f64) wrestler.y() + static_cast<f64>(nm::ref<f64>(nm::addr::f64_wall_ray_y_offset_a)));
        ray_start.z = wrestler.z();
        if (wrestler.flags_8a() & 0x800) {
            zone_idx = wrestler.zone_index();
            if (zone_idx == 0 || zone_idx == 2) {
                ray_start.x = wrestler.body_x();
            } else if (zone_idx == 1 || zone_idx == 3) {
                ray_start.z = wrestler.body_z();
            }
        }
    } else {
        ray_start.x = wrestler.body_x();
        ray_start.y = (f32) ((f64) wrestler.y() + static_cast<f64>(nm::ref<f64>(nm::addr::f64_wall_ray_y_offset_b)));
        ray_start.z = wrestler.body_z();
    }
    // Ray end = start + the movement vector in arg1.
    const nm::Vec3f ray_end = native::math_vec3_add_native(ray_start, native::math_read_vec3(static_cast<u32>(arg1)));
    // Choose the wall list for the wrestler's current area.
    wrestler_area_bits = wrestler.area_bits();
    if (wrestler_area_bits & nm::consts::WrestlerFlags::AreaBits::kBit0) {
        wall_list_cursor = nm::ptr<P<void>>(nm::addr::arena_ring_wall_list);
    } else if (wrestler_area_bits & 2) {
        wall_list_cursor = nm::ref<P<P<void>>>(nm::addr::wall_list_by_zone_a + static_cast<u32>(wrestler.zone_index() * 4));
    } else if (wrestler_area_bits & nm::consts::WrestlerFlags::AreaBits::kBit2) {
        match_area_id = nm::match_area();
        area_row = 0;
        if (match_area_id >= nm::consts::Area::kFirstBackstageArea) {
            area_row = match_area_id - 9;
        }
        // (the change: row 0, the ring venues', is the arena's look list in play -- the game's own row when there is none)
        if (area_row == 0 && play.v[WALL_LOOK] != 0) wall_list_cursor = P<P<void>>(play.v[WALL_LOOK]);
        else wall_list_cursor = nm::ref<P<P<void>>>(nm::addr::wall_list_by_area + static_cast<u32>(area_row * 4));
    } else if (wrestler_area_bits & 0x40) {
        const u32 t2_top = (wrestler.x() >= 0.0f) ? play.t2_zone_top : 0u;
        wall_list_cursor = P<P<void>>(t2_top ? t2_top : LIFT_BASE(arena_zone_top, nm::addr::arena_zone_top_default, nm::addr::arena_zone_top_default));
    } else if (wrestler_area_bits & 0x80) {
        wall_list_cursor = nm::ptr<P<void>>(nm::addr::arena_backstage_wall_list_a);
    } else if (wrestler_area_bits & 0x100) {
        wall_list_cursor = nm::ptr<P<void>>(nm::addr::arena_backstage_wall_list_b);
    } else if (wrestler_area_bits & 0x400) {
        wall_list_cursor = nm::ref<P<P<void>>>(nm::addr::wall_list_by_zone_b + static_cast<u32>(wrestler.zone_index() * 4));
    } else {
        wall_list_cursor = nm::ptr<P<void>>(nm::addr::arena_backstage_wall_list_c);
    }
    // Test the ray against every wall of every span in the list and keep the nearest hit.
    const bool hiac_filter = native::hiac_is_active();
    const s32 hiac_slot = static_cast<s32>(wrestler.slot());
    wall_chain = *wall_list_cursor;
    best_dist = 10000.0f;
    best_wall = 0;
    if (wall_chain != NULL) {
        do {
            const auto span_view = nm::view::QuadSpanView::from(wall_chain);
            wall_quad = span_view.start();
            for (;;) {
                const bool skip_hiac = hiac_filter &&
                    native::hiac_should_skip_wall(hiac_slot, nm::view::WallRecordView(wall_quad).wall_number());
                if (!skip_hiac) {
                    hit_found = native::maf_segment_hits_wall_quad_native(ray_start, ray_end, P<void>(wall_quad), nullptr, &hit_dist, 0);
                    if ((hit_found != 0) && (hit_dist < best_dist)) {
                        best_dist = hit_dist;
                        best_wall = wall_quad;
                    }
                }
                if (wall_quad != span_view.end()) {
                    wall_quad = nm::view::WallRecordView(wall_quad).next();
                    continue;
                }
                break;
            }
            wall_list_cursor += 4;
            wall_chain = *wall_list_cursor;
        } while (wall_chain != NULL);
    }
    // Report the nearest wall and its distance through the optional out pointers.
    found_wall = 0;
    if (best_wall != 0) {
        if (out_dist != nullptr) {
            *out_dist = best_dist;
        }
        if (out_wall != nullptr) {
            *out_wall = best_wall;
        }
        found_wall = 1;
    }
    return found_wall;
}

// Tests whether a 3D segment in ringside space hits any active ringside wall/barricade quad
// in the current ring arena's look list (row 0). Used by apron knock-off (State 0x70) to check
// whether a barricade actually sits at the stock +-530 crash distance before playing 0x326D.
bool walls_segment_hits_ringside(nm::Vec3f ray_start, nm::Vec3f ray_end) {
    if (nm::match_area() >= nm::consts::Area::kFirstBackstageArea) return false;
    P<P<void>> wall_list_cursor = (play.v[WALL_LOOK] != 0)
        ? P<P<void>>(play.v[WALL_LOOK])
        : nm::ref<P<P<void>>>(nm::addr::wall_list_by_area);
    P<void> wall_chain = *wall_list_cursor;
    while (wall_chain != NULL) {
        const auto span_view = nm::view::QuadSpanView::from(wall_chain);
        s32 wall_quad = span_view.start();
        for (;;) {
            f32 hit_dist = 0.0f;
            if (native::maf_segment_hits_wall_quad_native(ray_start, ray_end, P<void>(wall_quad), nullptr, &hit_dist, 0) != 0) {
                return true;
            }
            if (wall_quad == span_view.end()) break;
            wall_quad = nm::view::WallRecordView(wall_quad).next();
        }
        wall_list_cursor += 4;
        wall_chain = *wall_list_cursor;
    }
    return false;
}

s32 walls_look_ahead(P<void> arg0, s32 arg1, P<f32> arg2, P<s32> arg3) {
    f32 dist = 0.0f;
    s32 wall = 0;
    const s32 found = walls_look_ahead_vec(arg0, arg1, (arg2 != NULL) ? &dist : nullptr, (arg3 != NULL) ? &wall : nullptr);
    if (found != 0) {
        if (arg2 != NULL) {
            *arg2 = dist;
        }
        if (arg3 != NULL) {
            *arg3 = wall;
        }
    }
    return found;
}

// func_8012DDD8, the floor zone under a point: our own copy of its converted text (tools/lift candidates_orig.json; its
// original tested on 200,000 inputs with no difference, one instruction not reached), the one change at its row of 0x8014DA6C:
// row 0 (the ring venues') is the arena's floor zones in play.
f32 floor_zone_at_vec(f32 x, f32 z, s32* out_zone) {
    f32 floor_height;
    P<s32> quad_chain;
    s32 match_area_id;
    s32 hit_found;
    s32 quadrant_idx;
    s32 zone_table_base;
    s32 floor_quad;
    s32 zone_entry = 0;
    s32 hit_floor_quad;
    s32 area_row;

    // Build a vertical probe through (x, z): from y = +10000 down to y = -10000.
    match_area_id = nm::match_area();
    nm::Vec3f probe_top{x, 10000.0f, z};
    const nm::Vec3f probe_bot{x, -10000.0f, z};
    // Venue row: ring venues (area below 10) share row 0, later areas have their own row.
    if (match_area_id < nm::consts::Area::kFirstBackstageArea) {
        area_row = 0;
    } else {
        area_row = match_area_id - 9;
    }
    // (the change: row 0, the ring venues', is the arena's floor zones in play -- the game's own row when there are none)
    if (area_row == 0 && play.v[WALL_FLOOR] != 0) zone_table_base = (s32)play.v[WALL_FLOOR];
    else zone_table_base = nm::ref<s32>(nm::addr::floor_zone_table_by_area + static_cast<u32>(area_row * 4));
    // Walk the 20-byte zone entries {floor span, four lists}; stop at the first whose floor
    // quad the probe passes through.
    hit_floor_quad = 0;
    if (zone_table_base != 0) {
        zone_entry = zone_table_base;
        for (;;) {
            quad_chain = P<s32>(nm::view::Quad4iView(zone_entry).w0());
            if (quad_chain == NULL) {
                if (nm::view::Quad4iView(zone_entry).w1() == 0) {
                    break;
                }
                quad_chain = P<s32>(nm::view::Quad4iView(zone_entry).w0());
                if (quad_chain == NULL) {
                    zone_entry += 0x14;
                    continue;
                }
            }
            floor_quad = nm::view::QuadSpanView(quad_chain).start();
            for (;;) {
                hit_found = native::maf_segment_hits_wall_quad_native(probe_top, probe_bot, P<void>(floor_quad), nullptr, nullptr, 0);
                if (hit_found != 0) {
                    hit_floor_quad = floor_quad;
                } else if (floor_quad != nm::view::QuadSpanView(nm::view::Quad4iView(zone_entry).w0()).end()) {
                    floor_quad = nm::view::WallRecordView(floor_quad).next();
                    continue;
                }
                break;
            }
            if (hit_floor_quad == 0) {
                zone_entry += 0x14;
                continue;
            }
            break;
        }
    }
    // Hit: hand back the entry's list for the quadrant the point lies in.
    if (hit_floor_quad != 0) {
        if (out_zone != nullptr) {
            quadrant_idx = native::math_quadrant_of_vector_native(probe_top);
            *out_zone = nm::ref<s32>(static_cast<u32>((quadrant_idx * 4) + zone_entry) + 4u);
        }
        probe_top.y = 0.0f;
        const nm::Vec3f quad_origin = native::math_short_vec_to_float_native(P<void>(hit_floor_quad));
        const nm::Vec3f quad_normal = native::math_read_vec3(static_cast<u32>(hit_floor_quad) + nm::field::WallRecord::normal_x);
        floor_height = native::misc_abs_float(native::core_projection_along_native(quad_origin, quad_normal, probe_top));
        return floor_height;
    }
    if (out_zone != nullptr) {
        *out_zone = 0;
    }
    return 0.0f;
}

f32 floor_zone_at(f32 arg0, f32 arg1, P<s32> arg2) {
    s32 zone = 0;
    const f32 h = floor_zone_at_vec(arg0, arg1, (arg2 != NULL) ? &zone : nullptr);
    if (arg2 != NULL) {
        *arg2 = zone;
    }
    return h;
}

u32 arena_table2_zone_top(void) { return play.t2_zone_top; }
u32 arena_table2_zone_t28(void) { return play.t2_zone_t28; }
u32 arena_table2_rec_top(void)  { return play.t2_rec_top; }
void arena_table2_relink_broken(void) {
    if (play.t2_brk_at && play.t2_brk_val) {
        nm::ref<u32>(play.t2_brk_at) = play.t2_brk_val;
    }
    if (play.t2_brk_zone) {
        nm::ref<u32>(play.t2_brk_zone) = 0u;
    }
}

bool arena_crowd_brawl_active(void) {
    return play.crowd_brawl_active;
}

static bool point_in_poly_xz(f32 x, f32 z, const std::vector<std::pair<f32, f32>>& poly) {
    const size_t n = poly.size();
    if (n < 3u) return false;
    bool inside = false;
    for (size_t i = 0; i < n; ++i) {
        const f32 x1 = poly[i].first, z1 = poly[i].second;
        const f32 x2 = poly[(i + 1u) % n].first, z2 = poly[(i + 1u) % n].second;
        if ((z1 > z) != (z2 > z)) {
            const f32 x_int = x1 + (z - z1) * (x2 - x1) / (z2 - z1);
            if (x < x_int) inside = !inside;
        }
    }
    return inside;
}

bool arena_point_on_wrong_side_of_barricade(f32 x, f32 z, bool w_on_crowd) {
    if (!play.crowd_brawl_active) return false;
    if (w_on_crowd) {
        // Crowd wrestlers belong OUTSIDE the outer barricade polygon; inside it means they tunneled across.
        return point_in_poly_xz(x, z, play.bar_poly_out);
    }
    // Ringside wrestlers belong INSIDE the inner barricade polygon (or on the entrance ramp/stage).
    if (z >= play.ramp_z0 && std::fabs(x) <= play.ramp_half_x) return false;
    return !point_in_poly_xz(x, z, play.bar_poly_in);
}

bool arena_find_nearby_vault_barricade(f32 wx, f32 wz, f32 fx, f32 fz, f32 max_dist,
                                       u32* out_wall, f32* out_nx, f32* out_nz) {
    if (!play.crowd_brawl_active || !play.v[WALL_LOOK]) return false;
    u32 best_wall = 0u;
    f32 best_d2 = max_dist * max_dist;
    f32 best_nx = 0.0f, best_nz = 0.0f;
    const bool check_facing = (fx * fx + fz * fz > 0.25f);
    for (u32 l = play.v[WALL_LOOK], sp; l && (sp = nm::ref<u32>(l)) != 0u; l += 4u) {
        const nm::view::QuadSpanView span(sp);
        u32 r = static_cast<u32>(static_cast<s32>(span.start()));
        const u32 last = static_cast<u32>(static_cast<s32>(span.end()));
        for (int n = 0; r && n < 512; ++n) {
            const nm::view::WallRecordView wr(r);
            if ((static_cast<u16>(wr.flags()) & crowd_brawl::kWallBarricadeVault) != 0u) {
                const f32 ax = static_cast<f32>(static_cast<s16>(nm::ref<s16>(r + 0u)));
                const f32 az = static_cast<f32>(static_cast<s16>(nm::ref<s16>(r + 4u)));
                const f32 bx = static_cast<f32>(static_cast<s16>(nm::ref<s16>(r + 6u)));
                const f32 bz = static_cast<f32>(static_cast<s16>(nm::ref<s16>(r + 10u)));
                const f32 nx = wr.normal_x(), nz = wr.normal_z();
                const f32 side = (wx - ax) * nx + (wz - az) * nz;
                if (side >= -10.0f && side <= max_dist) {
                    const f32 dx = bx - ax, dz = bz - az;
                    const f32 dd = dx * dx + dz * dz;
                    if (dd > 1.0f) {
                        f32 t = ((wx - ax) * dx + (wz - az) * dz) / dd;
                        if (t < 0.0f) t = 0.0f; else if (t > 1.0f) t = 1.0f;
                        const f32 px = ax + dx * t, pz = az + dz * t;
                        const f32 d2 = (wx - px) * (wx - px) + (wz - pz) * (wz - pz);
                        // Facing toward the wall means dot(facing, -normal) > 0.25 (within ~75 deg of straight-on).
                        const bool facing_ok = !check_facing || ((fx * (-nx) + fz * (-nz)) > 0.25f);
                        if (facing_ok && d2 < best_d2) {
                            best_d2 = d2;
                            best_wall = r;
                            best_nx = nx;
                            best_nz = nz;
                        }
                    }
                }
            }
            if (r == last) break;
            r = static_cast<u32>(static_cast<s32>(wr.next()));
        }
    }
    if (!best_wall) return false;
    if (out_wall) *out_wall = best_wall;
    if (out_nx) *out_nx = best_nx;
    if (out_nz) *out_nz = best_nz;
    return true;
}

bool arena_find_barricade_portal_toward(f32 sx, f32 sz, f32 tx, f32 tz, bool from_crowd,
                                        f32* out_x, f32* out_z, f32* out_nx, f32* out_nz) {
    if (!play.crowd_brawl_active || !play.v[WALL_LOOK]) return false;
    f32 best_score = 1e30f;
    f32 best_px = 0.0f, best_pz = 0.0f, best_nx = 0.0f, best_nz = 0.0f;
    bool found = false;
    for (u32 l = play.v[WALL_LOOK], sp; l && (sp = nm::ref<u32>(l)) != 0u; l += 4u) {
        const nm::view::QuadSpanView span(sp);
        u32 r = static_cast<u32>(static_cast<s32>(span.start()));
        const u32 last = static_cast<u32>(static_cast<s32>(span.end()));
        for (int n = 0; r && n < 512; ++n) {
            const nm::view::WallRecordView wr(r);
            const u16 fl = static_cast<u16>(wr.flags());
            if ((fl & crowd_brawl::kWallBarricadeVault) != 0u) {
                const bool is_outer = (fl & crowd_brawl::kWallBarricadeOuter) != 0u;
                if (is_outer == from_crowd) {
                    const f32 ax = static_cast<f32>(static_cast<s16>(nm::ref<s16>(r + 0u)));
                    const f32 az = static_cast<f32>(static_cast<s16>(nm::ref<s16>(r + 4u)));
                    const f32 bx = static_cast<f32>(static_cast<s16>(nm::ref<s16>(r + 6u)));
                    const f32 bz = static_cast<f32>(static_cast<s16>(nm::ref<s16>(r + 10u)));
                    const f32 dx = bx - ax, dz = bz - az;
                    const f32 dd = dx * dx + dz * dz;
                    if (dd > 100.0f) {
                        // Pick point on segment closest to the midpoint of CPU and target (clamped away from segment ends).
                        const f32 mx = 0.5f * (sx + tx), mz = 0.5f * (sz + tz);
                        f32 t = ((mx - ax) * dx + (mz - az) * dz) / dd;
                        if (t < 0.15f) t = 0.15f; else if (t > 0.85f) t = 0.85f;
                        const f32 px = ax + dx * t, pz = az + dz * t;
                        const f32 nx = wr.normal_x(), nz = wr.normal_z();
                        // Stand ~28u on the walkable side of the barricade segment.
                        const f32 wx = px + nx * 28.0f, wz = pz + nz * 28.0f;
                        const f32 d1 = std::sqrt((wx - sx) * (wx - sx) + (wz - sz) * (wz - sz));
                        const f32 d2 = std::sqrt((tx - px) * (tx - px) + (tz - pz) * (tz - pz));
                        const f32 score = d1 + d2;
                        if (score < best_score) {
                            best_score = score;
                            best_px = wx; best_pz = wz;
                            best_nx = nx; best_nz = nz;
                            found = true;
                        }
                    }
                }
            }
            if (r == last) break;
            r = static_cast<u32>(static_cast<s32>(wr.next()));
        }
    }
    if (!found) return false;
    if (out_x) *out_x = best_px;
    if (out_z) *out_z = best_pz;
    if (out_nx) *out_nx = best_nx;
    if (out_nz) *out_nz = best_nz;
    return true;
}

void arena_hiac_set_door_open(bool open) {
    if (!play.hiac_walls_active) return;
    const int kInDP  = static_cast<int>(std::lround(play.hiac_dims.in_d_pos));
    const int kOutDP = static_cast<int>(std::lround(play.hiac_dims.out_d_pos));
    const int kDX0   = static_cast<int>(std::lround(play.hiac_dims.door_x0));
    const int kDX1   = static_cast<int>(std::lround(play.hiac_dims.door_x1));
    const int kTopY  = static_cast<int>(std::lround(play.hiac_dims.roof_y));
    if (play.hiac_door_rec_in) {
        if (open) set_rec_xz(play.hiac_door_rec_in, -9999, -9999, -9999, -9999, 0);
        else      set_rec_xz(play.hiac_door_rec_in, kDX0, kInDP, kDX1, kInDP, kTopY);
    }
    if (play.hiac_door_rec_out) {
        if (open) set_rec_xz(play.hiac_door_rec_out, -9999, -9999, -9999, -9999, 0);
        else      set_rec_xz(play.hiac_door_rec_out, kDX1, kOutDP, kDX0, kOutDP, kTopY);
    }
}

void arena_hiac_set_breach_open(bool open) {
    if (!play.hiac_walls_active) return;
    const int kInW  = static_cast<int>(std::lround(play.hiac_dims.in_w));
    const int kOutW = static_cast<int>(std::lround(play.hiac_dims.out_w));
    const int kInD  = static_cast<int>(std::lround(play.hiac_dims.in_d));
    const int kOutD = static_cast<int>(std::lround(play.hiac_dims.out_d));
    const int kBX0  = static_cast<int>(std::lround(play.hiac_dims.breach_x0));
    const int kInBX1  = std::min(kInW, static_cast<int>(std::lround(play.hiac_dims.breach_x1)));
    const int kOutBX1 = std::min(kOutW, static_cast<int>(std::lround(play.hiac_dims.breach_x1)));
    const int kTopY = static_cast<int>(std::lround(play.hiac_dims.roof_y));
    if (play.hiac_breach_rec_in) {
        if (open) set_rec_xz(play.hiac_breach_rec_in, -9999, -9999, -9999, -9999, 0);
        else      set_rec_xz(play.hiac_breach_rec_in, kInBX1, -kInD, kBX0, -kInD, kTopY);
    }
    if (play.hiac_breach_rec_out) {
        if (open) set_rec_xz(play.hiac_breach_rec_out, -9999, -9999, -9999, -9999, 0);
        else      set_rec_xz(play.hiac_breach_rec_out, kBX0, -kOutD, kOutBX1, -kOutD, kTopY);
    }
}

void arena_hiac_set_breach_left_open(bool open) {
    if (!play.hiac_walls_active) return;
    const int kInW  = static_cast<int>(std::lround(play.hiac_dims.in_w));
    const int kOutW = static_cast<int>(std::lround(play.hiac_dims.out_w));
    const int kInD  = static_cast<int>(std::lround(play.hiac_dims.in_d));
    const int kOutD = static_cast<int>(std::lround(play.hiac_dims.out_d));
    const int kBX0  = static_cast<int>(std::lround(play.hiac_dims.breach_x0));
    const int kInBX1  = std::min(kInW, static_cast<int>(std::lround(play.hiac_dims.breach_x1)));
    const int kOutBX1 = std::min(kOutW, static_cast<int>(std::lround(play.hiac_dims.breach_x1)));
    const int kTopY = static_cast<int>(std::lround(play.hiac_dims.roof_y));
    if (play.hiac_breach_left_rec_in) {
        if (open) set_rec_xz(play.hiac_breach_left_rec_in, -9999, -9999, -9999, -9999, 0);
        else      set_rec_xz(play.hiac_breach_left_rec_in, -kBX0, -kInD, -kInBX1, -kInD, kTopY);
    }
    if (play.hiac_breach_left_rec_out) {
        if (open) set_rec_xz(play.hiac_breach_left_rec_out, -9999, -9999, -9999, -9999, 0);
        else      set_rec_xz(play.hiac_breach_left_rec_out, -kOutBX1, -kOutD, -kBX0, -kOutD, kTopY);
    }
}

void arena_hiac_set_side_panel_open(int side, bool open) {
    if (!play.hiac_walls_active) return;
    if (side == 0) { arena_hiac_set_door_open(open); return; }
    if (side == 2) { arena_hiac_set_breach_open(open); return; }
    if (side == 4) { arena_hiac_set_breach_left_open(open); return; }
    // Left (-X, side 3) and right (+X, side 1) crowd-facing breakable panels are disabled.
}

void arena_hiac_set_panel_broken(int panel_id, bool broken) {
    if (!play.hiac_walls_active || panel_id < 0 || panel_id >= 4) return;
    const int phw = static_cast<int>(std::lround(play.hiac_dims.panel_half_w));
    const int phd = static_cast<int>(std::lround(play.hiac_dims.panel_half_d));
    const int phd_pos = static_cast<int>(std::lround(
        (play.hiac_dims.panel_half_d_pos > 50.0f) ? play.hiac_dims.panel_half_d_pos : play.hiac_dims.panel_half_d));
    const int ix = (panel_id & 1);
    const int iz = (panel_id >> 1);
    const int x0 = ix ? 4 : -phw + 4;
    const int x1 = ix ? phw - 4 : -4;
    const int z0 = iz ? 4 : -phd + 4;
    const int z1 = iz ? phd_pos - 4 : -4;
    // Counter-clockwise loop around the broken roof hole -> normals point OUTWARD (keep walking wrestlers out!).
    if (broken) {
        set_rec_xz(play.hiac_hole_recs[panel_id][0], x1, z1, x0, z1, 260); // +Z side of hole
        set_rec_xz(play.hiac_hole_recs[panel_id][1], x0, z1, x0, z0, 260); // -X side of hole
        set_rec_xz(play.hiac_hole_recs[panel_id][2], x0, z0, x1, z0, 260); // -Z side of hole
        set_rec_xz(play.hiac_hole_recs[panel_id][3], x1, z0, x1, z1, 260); // +X side of hole
    } else {
        for (int e = 0; e < 4; ++e) {
            set_rec_xz(play.hiac_hole_recs[panel_id][e], -9999, -9999, -9999, -9999, 0);
        }
    }
}

}  // namespace native

// Registers the two wall exports under their mod-visible names.
void native_arena_walls_register_exports() {
    recomp::overlays::register_base_export("recomp_arcade_arena_walls", arena_walls_export);
    recomp::overlays::register_base_export("recomp_arcade_arena_wall", arena_wall_export);
}

// (wwe13crowd step 10 S3) for native_ringstage.cpp: a folder arena's own walk map, and the walls in play's word `which`
// Thin wrappers used by the ring-and-stage code.
u32 arena_own_walk_map(u32 based) { return own_walk_map(based); }
u32 arena_walls_in_play(int which) { return which == WALL_FIX ? play.fix_at : (which >= 0 && which < WALL_COUNT ? play.v[which] : 0u); }
