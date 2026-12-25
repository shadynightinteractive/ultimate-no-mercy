// native_movex.cpp -- native animation lookup, metadata, and streaming overrides migrated from
// mod/src/movex.c (8 hot per-frame / per-move functions):
//   1. movex_anim    (func_80130878): resolves wrestler move animation file (custom/library or stock).
//   2. anim_frames   (func_80011A54): animation frame count from header (stock or library/folder).
//   3. anim_speed    (func_80011A78): animation playback speed scalar from header.
//   4. anim_endpose  (func_80011AC0): animation end pose kind from header.
//   5. anim_pose_now (func_80011AE8): active player's current pose kind at current frame.
//   6. anim_details  (func_80011BD8): unpacks animation header & record into player details (+ floor guard).
//   7. anim_recpart  (func_80011D30): pointer to sound/event tail (+0x14) of animation record.
//   8. anim_stream   (func_80011340): streams 0x62-byte animation chunks from ROM, wmport pack, or folder moves.
//
// Calls directly into arcade_wrestlers.cpp (anim_meta / anim_read) and arcade_packs.cpp (PACK_WMPORT),
// eliminating per-frame MIPS trampolines on the animation hot path while preserving all movex chain
// logic and shared RDRAM buffers (mx_file, mx_n, mx_any, own_meta) initialized once via movex_share.
// Registered in tools/lift/native_overrides.json ("tier": "native").
#include <atomic>
#include <cstdint>
#include "librecomp/helpers.hpp"
#include "librecomp/overlays.hpp"
#include "lifted_overrides.h"
#include "native_rom_direct.h"
#include "native_direct_call.h"
#include "native_hiac_anim.h"
#include "../crowd_brawl_layout.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_globals.h"
#include "nm_views.h"

void arcade_view_crowd_recoil(float nm_gx, float nm_gz, float dir_gx, float dir_gz, float strength);

extern "C" {
void osCartRomInit_recomp(uint8_t* rdram, recomp_context* ctx); // osCartRomInit() -> handle
void osEPiStartDma_recomp(uint8_t* rdram, recomp_context* ctx); // osEPiStartDma(handle, mb, dir) -> s32
void osRecvMesg_recomp(uint8_t* rdram, recomp_context* ctx);    // osRecvMesg(q, msg, block) -> s32
void osSendMesg_recomp(uint8_t* rdram, recomp_context* ctx);    // osSendMesg(q, msg, block) -> s32
}

// Direct C++ entrypoints in arcade_wrestlers.cpp and arcade_packs.cpp.
int arcade_anim_meta_native(uint8_t* rdram, uint32_t file, uint32_t dst);
void arcade_anim_read_native(uint8_t* rdram, uint32_t rom, uint32_t dst, uint32_t len);
uint32_t arcade_packs_address(uint8_t* rdram, int32_t which);
int32_t arcade_wrestler_edit_native(uint8_t* rdram, int32_t i, int32_t k, uint32_t dst);
void arcade_moves_note_native(uint32_t what, uint32_t id, uint32_t a, uint32_t b);
uint32_t arcade_move_lib_n_native();
uint32_t arcade_move_lib_stamp_native();
bool arcade_wrestler_slot_is_overridden(uint16_t id, uint16_t slot);
int32_t arcade_move_own_native(uint8_t* rdram, uint32_t id, uint32_t out);
void arcade_movex_where_native(uint32_t files, uint32_t se, uint32_t players, uint32_t ps);
void arcade_wrestler_movement_clear_native(int32_t slot);
bool arcade_wrestler_movement_lease_native(uint8_t* rdram, int32_t slot, uint32_t superstar_id,
                                           uint16_t* out_stance, uint16_t* out_walk_base,
                                           uint8_t* out_walk_n, uint16_t* out_run);

namespace {

constexpr int MAX_SLOTS         = nm::consts::Slots::kMaxWideSlots;
constexpr int MX_E              = 548;
constexpr int MX_BASE           = 292;
constexpr int PACK_WMPORT       = 1;

constexpr u32 RDRAM_MIN         = nm::consts::Memory::kRdramMin;
constexpr u32 RDRAM_MAX         = nm::consts::Memory::kReadableEnd;  // 512 MB extended KSEG0 (arcade.h GAME_RAM_TOP)

// Game RAM addresses (32-slot six-man engine, mod/src/six_addrs.h)
constexpr u32 WRESTLER_BASE     = nm::addr::wrestler_records;  // SIXA_80159990
constexpr u32 WRESTLER_STRIDE   = nm::consts::RecordSize::kWrestler;
static_assert(nm::view::WrestlerView::kStride == WRESTLER_STRIDE,
              "WrestlerView stride must match RecordSize::kWrestler");
constexpr u32 ANIM_PLAYERS_BASE = 0x804B0000u;  // SIXA_80069F20 (stride 192 bytes)
constexpr u32 MX_MOVES          = nm::addr::slot_moveset_move_ids;  // SIXA_8008FA70
constexpr u32 MX_RECIX          = nm::addr::slot_move_variant_table;  // SIXA_8009FF90
constexpr u32 MX_NEXT           = nm::addr::slot_move_records;  // SIXA_800A5720
constexpr u32 MX_RECS           = nm::addr::slot_move_record_table;  // SIXA_800AA090
constexpr u32 NM_ANIMS          = nm::addr::match_move_id_table;  // s16[move]: attacker animation file - 0x3322
constexpr u32 NM_RECIX          = nm::addr::match_setup_file_buffer;  // s16[move]: record index (file 0x1F1)
constexpr u32 MX_DERIVED        = nm::addr::moveset_derived_table;
constexpr s32 AH_FILE0          = 0x2DD9;
constexpr s32 AH_FILES_N        = 0x169B;
constexpr s32 LATE_HOGAN        = 13;
constexpr u16 LEGDROP_MOVE      = 7980u;
constexpr s16 CHAIN_WAIT        = 600;
constexpr s8  CHAIN_TRIES       = 20;

constexpr u32 ANIM_OWN_ROM      = 0x60000000u;
constexpr u32 ANIM_OWN_ROM_SIZE = 0x1E000000u;
constexpr u32 ANIM_ROM          = 0x7E000000u;
constexpr u32 ANIM_ROM_SIZE     = 0x01000000u;

struct MovexShare {
    u32 mx_file_addr;        // u16[32][548]
    u32 mx_n_addr;           // u8[32][548]
    u32 mx_any_addr;         // u8[32]
    u32 own_meta_addr;       // u8[8][40]
    u32 jk_file_addr;        // u32*
    u32 dbg_jk_sounds_addr;  // u32*
    u32 dbg_place_kept_addr; // u32*
    u32 dbg_as_addr;         // u32[8]
    s32 qa_place_keep_off;   // config qa_place_keep_off
    u32 move_hand_addr;      // LibMove[MOVELIB_HAND_N] (8 bytes each)
    u32 movelib_hand_n;
    u32 movelib_n;
    u32 movelib_stamp;
    u32 movelib_nash_jk;
    u32 port_moves_addr;     // PortMove[] (6 bytes each)
    u32 port_moves_at_addr;  // u16[PORT_LATE_N + 1]
    s32 port_late_n;
    u32 dbg_movex_addr;      // u32[4]
    u32 dbg_chain_addr;      // u32[4]
    u32 list_folder_addr;    // s32* (movex_list_folder)
    s32 qa_moves_twin;
    u32 own_row_addr;        // u16[4] RDRAM scratch
    u32 edit_buf_addr;       // u8[84] RDRAM scratch
    s32 movex_enabled;
};

struct LibMoveNative {
    u16 file;
    u16 then_file;
    u16 ground;
    u8 n;
    u8 then_n;
};

MovexShare g_share{};
std::atomic<bool> g_shared{false};
std::atomic<u32> g_own_meta_n{0};

s16 g_legdrop_entry[MAX_SLOTS]{};
s32 g_mx_next_n[MAX_SLOTS]{};
s32 g_mx_slot = -1;
s32 g_mx_set = -1;
s16 g_chain_from[MAX_SLOTS]{};
s16 g_chain_to[MAX_SLOTS]{};
s16 g_chain_wait[MAX_SLOTS]{};
s8  g_chain_man[MAX_SLOTS]{};
s8  g_chain_on[MAX_SLOTS]{};
s8  g_chain_tries[MAX_SLOTS]{};
s32 g_lib_checked = 0;
bool g_movex_where_said = false;
u16 g_slot_stance[MAX_SLOTS]{};
u16 g_slot_walk_base[MAX_SLOTS]{};
u8  g_slot_walk_n[MAX_SLOTS]{};
u16 g_slot_run[MAX_SLOTS]{};

// Address of the move id for moveset entry `e` of slot `s`.
inline u32 moves16_addr(s32 s, s32 e) { return MX_MOVES + static_cast<u32>(s) * (MX_E * 2u) + 2u * static_cast<u32>(e); }
// Address of the record index for moveset entry `e` of slot `s`.
inline u32 recix16_addr(s32 s, s32 e) { return MX_RECIX + static_cast<u32>(s) * (MX_E * 2u) + 2u * static_cast<u32>(e); }
// Address of the byte linking base entry `e` to its continuation entry (offset past MX_BASE).
inline u32 next8_addr(s32 s, s32 e)   { return MX_NEXT + static_cast<u32>(s) * MX_E + static_cast<u32>(e); }
// Address of the 36-byte move record for entry `e` of slot `s`.
inline u32 rec_addr(s32 s, s32 e)     { return MX_RECS + static_cast<u32>(s) * (MX_E * 36u) + 36u * static_cast<u32>(e); }
// Typed view of the 36-byte move record for entry `e` of slot `s`.
inline nm::view::MoveRecordView rec_of(s32 s, s32 e) { return nm::view::MoveRecordView(rec_addr(s, e)); }
// Flags word (+0x20) of that move record.
inline u32 rec_flags_at(s32 s, s32 e) { return static_cast<u32>(static_cast<s32>(rec_of(s, e).flags())); }
// Typed view of wrestler record `i`.
inline nm::view::WrestlerView wrestler_of(s32 i) { return nm::view::WrestlerView(WRESTLER_BASE)[i]; }
// Current slot count from the HUD player count, falling back to 4 if out of range.
inline s32 nm_slots_now() {
    const s32 n = static_cast<s32>(static_cast<u8>(nm::hud_player_count()));
    return (n < 1 || n > MAX_SLOTS) ? nm::consts::Slots::kStockSlotCount : n;
}

// True if `a` lies inside the (extended) guest RAM range.
inline bool is_game_ptr(u32 a) { return a >= RDRAM_MIN && a < RDRAM_MAX; }

// For a non-stock animation file, fetches its 40-byte metadata into one of eight rotating
// scratch rows and returns that row's address; returns 0 for stock files or on failure.
u32 own_meta_of(s32 file) {
    if (file >= AH_FILE0 && file < AH_FILE0 + AH_FILES_N) return 0u;
    if (!g_shared.load(std::memory_order_acquire) || !is_game_ptr(g_share.own_meta_addr)) return 0u;
    const u32 idx = g_own_meta_n.fetch_add(1u, std::memory_order_relaxed) & 7u;
    const u32 m = g_share.own_meta_addr + idx * 40u;
    return arcade_anim_meta_native(lift_rdram, static_cast<u32>(file), m) ? m : 0u;
}

// Address of the 4-byte animation header for `file` (custom metadata row or stock table).
u32 anim_hdr(s32 file) {
    const u32 m = own_meta_of(file);
    if (m) return m;
    return static_cast<u32>(static_cast<s32>(nm::anim_headers())) + 4u * static_cast<u32>(file - AH_FILE0);
}

// Address of the 36-byte animation record for `file` (custom row + 4, or stock table).
u32 anim_rec(s32 file) {
    const u32 m = own_meta_of(file);
    if (m) return m + 4u;
    return static_cast<u32>(static_cast<s32>(nm::anim_records())) + 36u * static_cast<u32>(file - AH_FILE0);
}

// True if record address `r` points into the custom metadata scratch rows.
bool is_own_record(u32 r) {
    if (!g_shared.load(std::memory_order_acquire) || !is_game_ptr(g_share.own_meta_addr)) return false;
    return r >= g_share.own_meta_addr && r < g_share.own_meta_addr + 8u * 40u;
}

// Floor guard for custom animations: when `out` is a wrestler's animation-details block and
// that wrestler stands outside the ring (area bit 4 only), clears a ring-relative placement
// level (1, 3 or 7) so the move plays where the wrestler is. Counts each correction.
void keep_place(u32 out) {
    constexpr u32 kAnimDetailsOff = static_cast<u32>(nm::field::Wrestler::anim_record);
    if (out < WRESTLER_BASE + kAnimDetailsOff) return;
    const u32 o = out - kAnimDetailsOff - WRESTLER_BASE;
    if (o % WRESTLER_STRIDE != 0u) return;
    if (o / WRESTLER_STRIDE >= static_cast<u32>(MAX_SLOTS)) return;
    if (g_share.qa_place_keep_off != 0) return;

    const nm::view::WrestlerView w(out - kAnimDetailsOff);
    const u16 area = w.area_bits();
    const u8 lv = w.end_level();
    if ((area & nm::consts::WrestlerFlags::AreaBits::kBit2) == 0u ||
        (area & nm::consts::WrestlerFlags::AreaBits::kSideAMask) != 0u ||
        (lv != 1u && lv != 3u && lv != 7u)) {
        return;
    }
    w.end_level() = 0u;
    if (is_game_ptr(g_share.dbg_place_kept_addr)) {
        nm::ref<u32>(g_share.dbg_place_kept_addr) += 1u;
    }
}

// Custom animation file assigned to entry `e` of slot `s` (0 = stock).
inline u16 mx_file_get(s32 s, s32 e) {
    return nm::ref<u16>(g_share.mx_file_addr + (static_cast<u32>(s) * MX_E + static_cast<u32>(e)) * 2u);
}
// Stores the custom animation file for an entry.
inline void mx_file_set(s32 s, s32 e, u16 v) {
    nm::ref<u16>(g_share.mx_file_addr + (static_cast<u32>(s) * MX_E + static_cast<u32>(e)) * 2u) = v;
}
// Stores how many consecutive files (participants) the custom animation spans.
inline void mx_n_set(s32 s, s32 e, u8 v) {
    nm::ref<u8>(g_share.mx_n_addr + static_cast<u32>(s) * MX_E + static_cast<u32>(e)) = v;
}
// Assigns custom file `f` to an entry unless one is already set; the participant count is
// clamped to 2..255 and the slot is flagged as having custom animations.
inline void put_file_native(s32 s, s32 e, u16 f, u32 n) {
    if (!f || e < 0 || e >= MX_E || mx_file_get(s, e)) return;
    mx_file_set(s, e, f);
    mx_n_set(s, e, static_cast<u8>(n < 2u ? 2u : (n > 255u ? 255u : n)));
    nm::ref<u8>(g_share.mx_any_addr + static_cast<u32>(s)) = 1u;
}

// Gives base entry `e` a continuation entry (reusing its existing link if `old_goes`, else
// allocating the next free one) and, if `move` is non-zero, fills it with move + 1 and that
// move's record. Returns the continuation entry index or -1.
s32 mx_set_cont_native(s32 s, s32 e, u32 move, bool old_goes, u32 buf) {
    if (e < 0 || e >= MX_BASE) return -1;
    s32 k;
    if (old_goes) {
        k = static_cast<s32>(static_cast<u8>(nm::ref<u8>(next8_addr(s, e))));
    } else {
        if (g_mx_next_n[s] >= 256 || MX_BASE + g_mx_next_n[s] >= MX_E) return -1;
        k = g_mx_next_n[s]++;
        nm::ref<u8>(next8_addr(s, e)) = static_cast<u8>(k);
    }
    const s32 c = MX_BASE + k;
    if (c < MX_BASE || c >= MX_E) return -1;
    if (move) {
        const u32 m1 = move + 1u;
        const s32 r1 = static_cast<s32>(static_cast<s16>(nm::ref<s16>(NM_RECIX + 2u * m1)));
        nm::ref<u16>(moves16_addr(s, c)) = static_cast<u16>(m1);
        nm::ref<u16>(recix16_addr(s, c)) = static_cast<u16>(r1);
        if (r1 >= 0) {
            for (u32 b = 0; b < 36u; b += 4u) {
                nm::ref<u32>(rec_addr(s, c) + b) = nm::ref<u32>(buf + 36u * static_cast<u32>(r1) + b);
            }
        }
    }
    return c;
}

// Replaces the move in entry `e` with `move`: copies its record from `buf`, keeps the old
// special flag, and sets up a continuation entry when the new record chains into one.
void mx_replace_move_native(s32 s, s32 e, u32 move, u32 buf) {
    const bool old_goes = (e >= 0 && e < MX_BASE) && ((rec_flags_at(s, e) & 0x1E00u) != 0u);
    const u32 special = rec_flags_at(s, e) & 0x8000u;
    const s32 r = static_cast<s32>(static_cast<s16>(nm::ref<s16>(NM_RECIX + 2u * move)));
    nm::ref<u16>(moves16_addr(s, e)) = static_cast<u16>(move);
    nm::ref<u16>(recix16_addr(s, e)) = static_cast<u16>(r);
    for (u32 b = 0; b < 36u; b += 4u) {
        nm::ref<u32>(rec_addr(s, e) + b) = nm::ref<u32>(buf + 36u * static_cast<u32>(r) + b);
    }
    rec_of(s, e).flags() |= static_cast<s32>(special);
    if (e >= 0 && e < MX_BASE && (rec_flags_at(s, e) & 0x1E00u)) {
        mx_set_cont_native(s, e, move, old_goes, buf);
    }
}

// Applies a library move to an entry: optional stock move replacement, a ground follow-up
// chain for moves without a continuation, and the custom animation files for the entry and
// its continuation.
void lib_put_native(s32 s, s32 e, const LibMoveNative& x, u32 move, u32 buf) {
    if (move) mx_replace_move_native(s, e, move, buf);
    if (x.ground && !(rec_flags_at(s, e) & 0x1E00u)) {
        rec_of(s, e).reach() = 0;
        g_chain_from[s] = static_cast<s16>(e);
        g_chain_to[s] = static_cast<s16>(x.ground);
    }
    put_file_native(s, e, x.file, x.n);
    const bool has_cont_flags = (rec_flags_at(s, e) & 0x1E00u) != 0u;
    if (x.then_file && has_cont_flags) {
        put_file_native(s, MX_BASE + static_cast<s32>(static_cast<u8>(nm::ref<u8>(next8_addr(s, e)))),
                        x.then_file, x.then_n ? static_cast<u32>(x.then_n) : 8u);
    } else if (x.file && !x.then_file && has_cont_flags) {
        std::fprintf(stderr, "[movex] WARNING: slot %d entry %d (move %u) has 0x1E00 continuation flags but custom move has no then_file\n",
                     s, e, move);
    }
    if (is_game_ptr(g_share.dbg_movex_addr)) {
        nm::ref<u32>(g_share.dbg_movex_addr + 8u) += 1u;
    }
}

// One-time check that the host move library matches the count and stamp the mod was built
// with; reports a mismatch once and returns false from then on.
bool lib_ok_native() {
    if (!g_lib_checked) {
        const u32 n = arcade_move_lib_n_native();
        const u32 st = arcade_move_lib_stamp_native();
        g_lib_checked = (n == g_share.movelib_n && st == g_share.movelib_stamp) ? 1 : -1;
        if (g_lib_checked < 0) arcade_moves_note_native(7u, st, g_share.movelib_n, n);
    }
    return g_lib_checked > 0;
}

// Looks up library move `id`: hand-written entries come from the shared table, others from
// the host library (after the consistency check). Returns false if the id is unknown.
bool lib_get_native(u32 id, LibMoveNative& x) {
    if (id && id <= g_share.movelib_hand_n && is_game_ptr(g_share.move_hand_addr)) {
        const u32 p = g_share.move_hand_addr + (id - 1u) * 8u;
        x.file      = nm::ref<u16>(p + 0u);
        x.then_file = nm::ref<u16>(p + 2u);
        x.ground    = nm::ref<u16>(p + 4u);
        x.n         = nm::ref<u8>(p + 6u);
        x.then_n    = nm::ref<u8>(p + 7u);
        return true;
    }
    if (!id || !lib_ok_native()) return false;
    // First host lookup: tell the host side where the file table and animation players live.
    if (!g_movex_where_said) {
        g_movex_where_said = true;
        arcade_movex_where_native(g_share.mx_file_addr, (static_cast<u32>(MAX_SLOTS) << 16) | MX_E,
                                  ANIM_PLAYERS_BASE, (static_cast<u32>(MAX_SLOTS) << 16) | 192u);
    }
    if (!is_game_ptr(g_share.own_row_addr)) return false;
    if (!arcade_move_own_native(lift_rdram, id, g_share.own_row_addr)) return false;
    const u16 w0 = nm::ref<u16>(g_share.own_row_addr + 0u);
    const u16 w1 = nm::ref<u16>(g_share.own_row_addr + 2u);
    const u16 w2 = nm::ref<u16>(g_share.own_row_addr + 4u);
    const u16 w3 = nm::ref<u16>(g_share.own_row_addr + 6u);
    x.file = w0;
    x.then_file = w1;
    x.ground = w2;
    x.n = static_cast<u8>(w3 & 0xFFu);
    x.then_n = static_cast<u8>(w3 >> 8);
    if (id == g_share.movelib_nash_jk && x.file && is_game_ptr(g_share.jk_file_addr)) {
        nm::ref<u32>(g_share.jk_file_addr) = static_cast<u32>(x.file) + 1u;
    }
    return true;
}

// Fetches library move `id` and, if found, applies it to entry `e`; returns the move data.
LibMoveNative lib_on_native(s32 s, s32 e, u32 id, u32 move, u32 buf) {
    LibMoveNative x{};
    if (lib_get_native(id, x)) lib_put_native(s, e, x, move, buf);
    return x;
}

// QA note: flags a custom move that has no follow-up file although its entry chains onward.
void hold_check_native(s32 s, s32 e, u32 id, const LibMoveNative& x) {
    if (x.file && !x.then_file && (rec_flags_at(s, e) & 0x1E00u)) {
        arcade_moves_note_native(10u, id, (static_cast<u32>(s) << 16) | static_cast<u32>(e),
                                 static_cast<u32>(static_cast<u16>(nm::ref<u16>(moves16_addr(s, e)))));
    }
}

// Applies per-wrestler move edits from folder `f`. Phase 0 performs stock move replacements;
// phase 1 patches record bytes, adds extra entries and marks specials, handling
// continuation-record edits (use == 2) in a second pass.
void edits_put_native(s32 s, s32 f, u32 buf, s32 note, s32 phase) {
    const s32 n = (f >= 0) ? arcade_wrestler_edit_native(lift_rdram, f, 0, 0u) : 0;
    if (n <= 0 || !is_game_ptr(g_share.edit_buf_addr)) return;
    const u32 eb = g_share.edit_buf_addr;
    for (s32 pass = 0; pass < (phase == 1 ? 2 : 1); pass++) {
        for (s32 k = 0; k < n; k++) {
            arcade_wrestler_edit_native(lift_rdram, f, k, eb);
            // Decode the big-endian edit row: entry, use, move and library id.
            const u32 entry = (static_cast<u32>(static_cast<u8>(nm::ref<u8>(eb + 0u))) << 8) |
                              static_cast<u32>(static_cast<u8>(nm::ref<u8>(eb + 1u)));
            const u32 use   = (static_cast<u32>(static_cast<u8>(nm::ref<u8>(eb + 2u))) << 8) |
                              static_cast<u32>(static_cast<u8>(nm::ref<u8>(eb + 3u)));
            const u32 move  = (static_cast<u32>(static_cast<u8>(nm::ref<u8>(eb + 4u))) << 8) |
                              static_cast<u32>(static_cast<u8>(nm::ref<u8>(eb + 5u)));
            const u32 id    = (static_cast<u32>(static_cast<u8>(nm::ref<u8>(eb + 8u))) << 24) |
                              (static_cast<u32>(static_cast<u8>(nm::ref<u8>(eb + 9u))) << 16) |
                              (static_cast<u32>(static_cast<u8>(nm::ref<u8>(eb + 10u))) << 8) |
                              static_cast<u32>(static_cast<u8>(nm::ref<u8>(eb + 11u)));
            s32 e = static_cast<s32>(entry);
            // Plain move replacement in a base entry (phase 0 only).
            if (entry < static_cast<u32>(MX_BASE) && move) {
                if (phase != 0) continue;
                mx_replace_move_native(s, e, move, buf);
                if (note > 0) arcade_moves_note_native(11u, id, (static_cast<u32>(s) << 16) | static_cast<u32>(e), (2u << 16) | move);
                continue;
            }
            if (phase != 1) continue;
            if ((use == 2u) != (pass == 1)) continue;
            // use == 2: patch the masked bytes of the entry's continuation record.
            if (entry < static_cast<u32>(MX_BASE) && use == 2u) {
                if (!(rec_flags_at(s, e) & 0x1E00u)) continue;
                const s32 ce = MX_BASE + static_cast<s32>(static_cast<u8>(nm::ref<u8>(next8_addr(s, e))));
                if (ce < MX_BASE || ce >= MX_E) continue;
                for (u32 b = 0; b < 36u; b++) {
                    if (nm::ref<u8>(eb + 12u + b) != 0u) nm::ref<u8>(rec_addr(s, ce) + b) = nm::ref<u8>(eb + 48u + b);
                }
                if (note > 0) {
                    arcade_moves_note_native(11u, id, (static_cast<u32>(s) << 16) | static_cast<u32>(ce),
                                             (3u << 16) | static_cast<u32>(static_cast<u16>(nm::ref<u16>(moves16_addr(s, ce)))));
                }
                continue;
            }
            // Entry past the base range: allocate a new extra entry and fill it from the move record.
            if (entry >= static_cast<u32>(MX_BASE)) {
                if (g_mx_next_n[s] >= 256 || MX_BASE + g_mx_next_n[s] >= MX_E || !move) continue;
                e = MX_BASE + g_mx_next_n[s]++;
                const s32 r = static_cast<s32>(static_cast<s16>(nm::ref<s16>(NM_RECIX + 2u * move)));
                nm::ref<u16>(moves16_addr(s, e)) = static_cast<u16>(move);
                nm::ref<u16>(recix16_addr(s, e)) = static_cast<u16>(r);
                for (u32 b = 0; b < 36u; b += 4u) {
                    nm::ref<u32>(rec_addr(s, e) + b) = nm::ref<u32>(buf + 36u * static_cast<u32>(r) + b);
                }
                if (id) lib_on_native(s, e, id, 0u, buf);
            }
            // Patch masked record bytes, mark as special if requested, add a continuation if now needed.
            const bool old_goes = (e >= 0 && e < MX_BASE) && ((rec_flags_at(s, e) & 0x1E00u) != 0u);
            for (u32 b = 0; b < 36u; b++) {
                if (nm::ref<u8>(eb + 12u + b) != 0u) nm::ref<u8>(rec_addr(s, e) + b) = nm::ref<u8>(eb + 48u + b);
            }
            if (nm::ref<u8>(eb + 6u) != 0u) rec_of(s, e).flags() |= 0x8000;
            if (e >= 0 && e < MX_BASE && !old_goes && (rec_flags_at(s, e) & 0x1E00u)) {
                const u32 cur_m = static_cast<u16>(nm::ref<u16>(moves16_addr(s, e)));
                if (cur_m && static_cast<s16>(nm::ref<s16>(NM_RECIX + 2u * (cur_m + 1u))) > 0) {
                    mx_set_cont_native(s, e, cur_m, false, buf);
                }
            }
            if (use == 1u) g_legdrop_entry[s] = static_cast<s16>(e);
            if (note > 0) {
                arcade_moves_note_native(11u, id, (static_cast<u32>(s) << 16) | static_cast<u32>(e),
                                         (use << 16) | static_cast<u32>(static_cast<u16>(nm::ref<u16>(moves16_addr(s, e)))));
            }
        }
    }
}

// Called before the game builds a slot's moveset: remembers the slot and late-wrestler set
// and clears all custom animation state for that slot.
void movex_pre_impl(s32 slot, s32 late) {
    g_mx_slot = slot;
    g_mx_set = late;
    if (slot >= 0 && slot < MAX_SLOTS) {
        g_slot_stance[slot] = 0u;
        g_slot_walk_base[slot] = 0u;
        g_slot_walk_n[slot] = 0u;
        g_slot_run[slot] = 0u;
        arcade_wrestler_movement_clear_native(slot);
    }
    if (slot < 0 || slot >= MAX_SLOTS || !g_shared.load(std::memory_order_acquire)) return;
    if (!g_movex_where_said && is_game_ptr(g_share.mx_file_addr)) {
        g_movex_where_said = true;
        arcade_movex_where_native(g_share.mx_file_addr, (static_cast<u32>(MAX_SLOTS) << 16) | static_cast<u32>(MX_E),
                                  ANIM_PLAYERS_BASE, (static_cast<u32>(MAX_SLOTS) << 16) | 192u);
    }
    g_legdrop_entry[slot] = 0;
    g_chain_from[slot] = 0;
    g_chain_to[slot] = 0;
    for (s32 e = 0; e < MX_E; e++) {
        mx_file_set(slot, e, 0u);
        mx_n_set(slot, e, 0u);
    }
    nm::ref<u8>(g_share.mx_any_addr + static_cast<u32>(slot)) = 0u;
    g_mx_next_n[slot] = 0;
}

// Called after the moveset is built: applies custom moves to the remembered slot, either
// from the per-entry library ids at `ids` or from the ported move list for a late wrestler.
void movex_post_impl(u32 ids) {
    const s32 s = g_mx_slot;
    const s32 set = g_mx_set;
    g_mx_slot = -1;
    g_mx_set = -1;
    if (!g_shared.load(std::memory_order_acquire) || !g_share.movex_enabled) return;
    if (s < 0 || s >= MAX_SLOTS) return;
    u32 slot_wrestler_sid = 0u;
    // Lease any custom per-wrestler stance/walk/run animations for this slot regardless of whether
    // the wrestler also overrides move slots via moves.json.
    {
        u32 sid = 0u;
        const s16 msid = nm::ptr<s16>(nm::addr::model_slot_superstars)[s];
        if (msid > 0) sid = static_cast<u32>(msid) & 0x0FFFu;
        if (sid == 0u) {
            const u16 wsid = wrestler_of(s).superstar();
            if (wsid > 0u) sid = static_cast<u32>(wsid) & 0x0FFFu;
        }
        slot_wrestler_sid = sid;
        if (sid == 0u && s < 4) {
            const s32 m4 = nm::ptr<s32>(nm::addr::match_slot_superstars)[s];
            if (m4 > 0) sid = static_cast<u32>(m4) & 0x0FFFu;
        }
        if (sid != 0u) {
            arcade_wrestler_movement_lease_native(lift_rdram, s, sid,
                                                  &g_slot_stance[s], &g_slot_walk_base[s],
                                                  &g_slot_walk_n[s], &g_slot_run[s]);
        }
    }
    if (!ids && set < 0) return;
    const u32 buf = static_cast<u32>(static_cast<s32>(nm::record_buffer()));
    if (!buf) return;
    // Count the continuation entries the game already allocated.
    s32 next = 0;
    for (s32 e = 0; e < MX_BASE; e++) {
        if (!(rec_flags_at(s, e) & 0x1E00u)) continue;
        const s32 k = static_cast<s32>(static_cast<u8>(nm::ref<u8>(next8_addr(s, e)))) + 1;
        if (k > next) next = k;
    }
    if (next > 256) next = 256;
    g_mx_next_n[s] = next;
    // Ignore an id block that is entirely zero.
    if (ids && set >= 0) {
        u8 any = 0u;
        for (s32 e = 0; e < MX_BASE && !any; e++) {
            const u32 p = ids + static_cast<u32>(8 * e + 4);
            any = static_cast<u8>(static_cast<u8>(nm::ref<u8>(p)) |
                                  static_cast<u8>(nm::ref<u8>(p + 1u)) |
                                  static_cast<u8>(nm::ref<u8>(p + 2u)) |
                                  static_cast<u8>(nm::ref<u8>(p + 3u)));
        }
        if (!any) ids = 0u;
    }
    // Library-id path: folder edits (phase 0), every entry's library move, then edits (phase 1).
    if (ids) {
        const s32 note = g_share.qa_moves_twin;
        const s32 list_folder = is_game_ptr(g_share.list_folder_addr) ? static_cast<s32>(nm::ref<s32>(g_share.list_folder_addr)) : -1;
        edits_put_native(s, list_folder, buf, note, 0);
        for (s32 e = 0; e < MX_BASE; e++) {
            const u32 p = ids + static_cast<u32>(8 * e + 4);
            const u32 id = (static_cast<u32>(static_cast<u8>(nm::ref<u8>(p))) << 24) |
                           (static_cast<u32>(static_cast<u8>(nm::ref<u8>(p + 1u))) << 16) |
                           (static_cast<u32>(static_cast<u8>(nm::ref<u8>(p + 2u))) << 8) |
                           static_cast<u32>(static_cast<u8>(nm::ref<u8>(p + 3u)));
            if (!id) continue;
            const LibMoveNative x = lib_on_native(s, e, id, 0u, buf);
            if (note > 0) hold_check_native(s, e, id, x);
            if (note > 0) {
                arcade_moves_note_native(8u, id, (static_cast<u32>(s) << 16) | static_cast<u32>(e),
                                         (static_cast<u32>(mx_file_get(s, e)) << 16) |
                                         static_cast<u32>(static_cast<u16>(nm::ref<u16>(moves16_addr(s, e)))));
            }
        }
        edits_put_native(s, list_folder, buf, note, 1);
        if (is_game_ptr(g_share.list_folder_addr)) nm::ref<s32>(g_share.list_folder_addr) = -1;
        if (is_game_ptr(g_share.dbg_movex_addr)) {
            nm::ref<u32>(g_share.dbg_movex_addr + 0u) = static_cast<u32>(s);
            nm::ref<u32>(g_share.dbg_movex_addr + 4u) = static_cast<u32>(-2);
            nm::ref<u32>(g_share.dbg_movex_addr + 12u) = static_cast<u32>(g_mx_next_n[s]);
        }
        return;
    }
    // Ported late-wrestler path: apply that wrestler's rows from the port move table.
    if (set < g_share.port_late_n && is_game_ptr(g_share.port_moves_at_addr) && is_game_ptr(g_share.port_moves_addr)) {
        const u16 lo = nm::ref<u16>(g_share.port_moves_at_addr + 2u * static_cast<u32>(set));
        const u16 hi = nm::ref<u16>(g_share.port_moves_at_addr + 2u * static_cast<u32>(set + 1));
        for (u16 i = lo; i < hi; i++) {
            const u32 pm = g_share.port_moves_addr + 6u * static_cast<u32>(i);
            const u16 pm_entry = nm::ref<u16>(pm + 0u);
            if (slot_wrestler_sid != 0u && arcade_wrestler_slot_is_overridden(static_cast<uint16_t>(slot_wrestler_sid), pm_entry)) {
                continue;
            }
            lib_on_native(s, static_cast<s32>(pm_entry),
                          static_cast<u16>(nm::ref<u16>(pm + 2u)),
                          static_cast<u16>(nm::ref<u16>(pm + 4u)), buf);
        }
    }
    if (is_game_ptr(g_share.dbg_movex_addr)) {
        nm::ref<u32>(g_share.dbg_movex_addr + 0u) = static_cast<u32>(s);
        nm::ref<u32>(g_share.dbg_movex_addr + 4u) = static_cast<u32>(set);
        nm::ref<u32>(g_share.dbg_movex_addr + 12u) = static_cast<u32>(g_mx_next_n[s]);
    }
    // One late wrestler also gets a dedicated leg-drop entry with adjusted record bytes.
    if (set == LATE_HOGAN && g_mx_next_n[s] < 256 && MX_BASE + g_mx_next_n[s] < MX_E) {
        const s32 c = MX_BASE + g_mx_next_n[s]++;
        const s32 r = static_cast<s32>(static_cast<s16>(nm::ref<s16>(NM_RECIX + 2u * static_cast<u32>(LEGDROP_MOVE))));
        nm::ref<u16>(moves16_addr(s, c)) = LEGDROP_MOVE;
        nm::ref<u16>(recix16_addr(s, c)) = static_cast<u16>(r);
        for (u32 b = 0; b < 36u; b += 4u) {
            nm::ref<u32>(rec_addr(s, c) + b) = nm::ref<u32>(buf + 36u * static_cast<u32>(r) + b);
        }
        const nm::view::MoveRecordView rec = rec_of(s, c);
        rec.b6() = 40u;
        rec.byte_7() = 0;
        rec.at<u8>(0x08) = 0xF1u;
        rec.at<u8>(0x12) = 5u;
        rec.at<u8>(0x13) = 2u;
        rec.flags() |= 0x8000;
        g_legdrop_entry[s] = static_cast<s16>(c);
    }
}

// Move-pick hook. While a ground chain is armed for the owner, redirects the next eligible
// pick to the chained move; when the chain's source move is picked, starts the wait window
// and marks the victim (flag 0x200). Returns the entry to use.
s32 movex_chain_pick_impl(u32 w_addr, s32 owner, s32 entry) {
    const nm::view::WrestlerView w(w_addr);
    const s32 i = static_cast<s32>(static_cast<s16>(w.slot()));
    if (i < 0 || i >= MAX_SLOTS || owner != i) return entry;
    // Chain armed: fire it, or cancel when the state or the picked entry no longer fits.
    if (g_chain_on[i]) {
        if (w.state() != 70) {
            g_chain_on[i] = 0;
        } else if (entry == 240 || entry == g_chain_to[i]) {
            g_chain_on[i] = 0;
            if (is_game_ptr(g_share.dbg_chain_addr)) nm::ref<u32>(g_share.dbg_chain_addr + 8u) += 1u;
            return g_chain_to[i];
        } else if (entry == 155 || entry == 156 || entry == 158 || (entry >= 236 && entry <= 250)) {
            g_chain_on[i] = 0;
        }
    }
    // Source move picked: arm the wait on the current target.
    if (g_chain_from[i] && entry == g_chain_from[i]) {
        const s32 m = w.target_slot();
        if (m >= 0 && m < nm_slots_now() && m != i) {
            g_chain_wait[i] = CHAIN_WAIT;
            g_chain_man[i] = static_cast<s8>(m);
            g_chain_tries[i] = 0;
            if (is_game_ptr(g_share.dbg_chain_addr)) nm::ref<u32>(g_share.dbg_chain_addr + 0u) += 1u;
            wrestler_of(m).flags_8c() |= 0x200u;
        }
    }
    return entry;
}

// Per-frame chain service: once the attacker is free again, tries to start the ground
// grapple on the marked victim; gives up after the wait or retry limit and clears the mark.
void movex_chain_step_impl(void) {
    const s32 ns = nm_slots_now();
    for (s32 i = 0; i < ns; i++) {
        if (g_chain_wait[i] <= 0) continue;
        const nm::view::WrestlerView w = wrestler_of(i);
        const s32 st = w.state();
        const nm::view::WrestlerView v = wrestler_of(g_chain_man[i]);
        if (static_cast<s16>(w.move_index()) != g_chain_from[i] || --g_chain_wait[i] <= 0) {
            v.flags_8c() &= static_cast<u16>(~0x200u);
            g_chain_wait[i] = 0;
            if (is_game_ptr(g_share.dbg_chain_addr)) nm::ref<u32>(g_share.dbg_chain_addr + 12u) += 1u;
            continue;
        }
        if (st != static_cast<s32>(nm::consts::WrestlerStateId::kIdle) && st != 2) continue;
        if (native::glc_start_ground_grapple(w.addr(), v.addr(), 0x8000u)) {
            v.flags_8c() &= static_cast<u16>(~0x200u);
            g_chain_wait[i] = 0;
            g_chain_on[i] = 1;
            if (is_game_ptr(g_share.dbg_chain_addr)) nm::ref<u32>(g_share.dbg_chain_addr + 4u) += 1u;
        } else if (++g_chain_tries[i] >= CHAIN_TRIES) {
            v.flags_8c() &= static_cast<u16>(~0x200u);
            g_chain_wait[i] = 0;
            if (is_game_ptr(g_share.dbg_chain_addr)) nm::ref<u32>(g_share.dbg_chain_addr + 12u) += 1u;
        }
    }
}

// QA helper: returns the k-th distinct library-driven entry (below 140) of a late
// wrestler's ported move list, or -1.
s32 movex_qa_entry_impl(s32 late, s32 k) {
    if (!g_shared.load(std::memory_order_acquire) || late < 0 || late >= g_share.port_late_n) return -1;
    s32 e[32]{};
    s32 n = 0;
    const u16 lo = nm::ref<u16>(g_share.port_moves_at_addr + 2u * static_cast<u32>(late));
    const u16 hi = nm::ref<u16>(g_share.port_moves_at_addr + 2u * static_cast<u32>(late + 1));
    for (u16 i = lo; i < hi && n < 32; i++) {
        const u32 pm = g_share.port_moves_addr + 6u * static_cast<u32>(i);
        const u16 entry = nm::ref<u16>(pm + 0u);
        const u16 id = nm::ref<u16>(pm + 2u);
        if (id <= g_share.movelib_hand_n || entry >= 140u) continue;
        bool seen = false;
        for (u16 j = lo; j < i && !seen; j++) {
            seen = (nm::ref<u16>(g_share.port_moves_addr + 6u * static_cast<u32>(j) + 2u) == id);
        }
        if (!seen) e[n++] = static_cast<s32>(entry);
    }
    return n ? e[(k < 0 ? 0 : k) % n] : -1;
}

// QA helper: writes to guest memory the base entries whose chain reaches a hold-flagged
// record (optionally only specials); returns how many were written.
s32 movex_qa_subs_impl(s32 s, u32 out_addr, s32 max, s32 specials) {
    s32 n = 0;
    if (s < 0 || s >= MAX_SLOTS) return 0;
    for (s32 e = 0; e < MX_BASE && n < max; e++) {
        const u16 mv = nm::ref<u16>(moves16_addr(s, e));
        if (mv == 0u || mv == 0xFFFFu) continue;
        s32 c = e;
        bool hold = false;
        for (s32 k = 0; k < 4 && !hold; k++) {
            const u32 f = rec_flags_at(s, c);
            hold = ((f & 0x0400u) != 0u);
            if (!(f & 0x1E00u) && c == g_chain_from[s] && g_chain_to[s]) { c = g_chain_to[s]; continue; }
            if (!(f & 0x1E00u)) break;
            c = MX_BASE + static_cast<s32>(static_cast<u8>(nm::ref<u8>(next8_addr(s, c))));
        }
        if (hold && (!specials || (rec_flags_at(s, e) & 0x8000u))) {
            nm::ref<u16>(out_addr + 2u * static_cast<u32>(n++)) = static_cast<u16>(e);
        }
    }
    return n;
}

// QA helper: writes the base entries of slot `s` that have a custom animation file.
s32 movex_qa_own_impl(s32 s, u32 out_addr, s32 max) {
    s32 n = 0;
    if (!g_shared.load(std::memory_order_acquire) || s < 0 || s >= MAX_SLOTS) return 0;
    if (!nm::ref<u8>(g_share.mx_any_addr + static_cast<u32>(s))) return 0;
    for (s32 e = 0; e < MX_BASE && n < max; e++) {
        if (mx_file_get(s, e)) nm::ref<u16>(out_addr + 2u * static_cast<u32>(n++)) = static_cast<u16>(e);
    }
    return n;
}

// Finds entry `e` in the moveset layout table and copies its four list ids to `l`.
bool layout_lists_native(s32 e, s16 l[4]) {
    u32 p = static_cast<P<s16>>(nm::moveset_slot_lists()).a;
    if (!is_game_ptr(p)) return false;
    for (s32 i = 0; i < 400; i++, p += 10u) {
        const s16 s = nm::ref<s16>(p);
        if (s == -1) break;
        if (s != e) continue;
        for (u32 k = 0; k < 4u; k++) l[k] = nm::ref<s16>(p + 2u + 2u * k);
        return true;
    }
    return false;
}

// Maps a derived moveset entry back to its base entry using the derived table.
s32 qa_base_of_native(s32 e) {
    for (u32 t = MX_DERIVED; static_cast<s16>(nm::ref<s16>(t)) != -1; t += 6u) {
        const s32 b = static_cast<s32>(static_cast<s16>(nm::ref<s16>(t)));
        const s32 to = static_cast<s32>(static_cast<s16>(nm::ref<s16>(t + 2u)));
        if (to > 0 ? (e == to) : (e > b && e <= b + (to < -1 ? -to : 1))) return b;
    }
    return e;
}

// QA helper: returns 1 if two entries share any layout list, i.e. occupy the same slot kind.
s32 movex_qa_same_place_impl(s32 a, s32 b) {
    s16 la[4]{}, lb[4]{};
    a = qa_base_of_native(a);
    b = qa_base_of_native(b);
    if (!layout_lists_native(a, la) || !layout_lists_native(b, lb)) return 0;
    for (s32 i = 0; i < 4; i++) {
        for (s32 j = 0; j < 4; j++) {
            if (la[i] && la[i] == lb[j]) return 1;
        }
    }
    return 0;
}

// Export called once at startup: copies the guest-side table addresses and options into
// g_share and marks them available.
void movex_bind_impl(const u32* ptrs) {
    g_share.mx_file_addr        = ptrs[0];
    g_share.mx_n_addr           = ptrs[1];
    g_share.mx_any_addr         = ptrs[2];
    g_share.own_meta_addr       = ptrs[3];
    g_share.jk_file_addr        = ptrs[4];
    g_share.dbg_jk_sounds_addr  = ptrs[5];
    g_share.dbg_place_kept_addr = ptrs[6];
    g_share.dbg_as_addr         = ptrs[7];
    g_share.qa_place_keep_off   = static_cast<s32>(ptrs[8]);
    g_share.move_hand_addr      = ptrs[9];
    g_share.movelib_hand_n      = ptrs[10];
    g_share.movelib_n           = ptrs[11];
    g_share.movelib_stamp       = ptrs[12];
    g_share.movelib_nash_jk     = ptrs[13];
    g_share.port_moves_addr     = ptrs[14];
    g_share.port_moves_at_addr  = ptrs[15];
    g_share.port_late_n         = static_cast<s32>(ptrs[16]);
    g_share.dbg_movex_addr      = ptrs[17];
    g_share.dbg_chain_addr      = ptrs[18];
    g_share.list_folder_addr    = ptrs[19];
    g_share.qa_moves_twin       = static_cast<s32>(ptrs[20]);
    g_share.own_row_addr        = ptrs[21];
    g_share.edit_buf_addr       = ptrs[22];
    g_share.movex_enabled       = static_cast<s32>(ptrs[23]);
    g_shared.store(true, std::memory_order_release);
}

// Export shim for movex_pre_impl.
void movex_pre_export(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    movex_pre_impl(_arg<0, s32>(rdram, ctx), _arg<1, s32>(rdram, ctx));
}
// Export shim for movex_post_impl.
void movex_post_export(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    movex_post_impl(_arg<0, u32>(rdram, ctx));
}
// Export shim for movex_chain_pick_impl.
void movex_chain_pick_export(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    _return<s32>(ctx, movex_chain_pick_impl(_arg<0, u32>(rdram, ctx), _arg<1, s32>(rdram, ctx), _arg<2, s32>(rdram, ctx)));
}
// Export shim for movex_chain_step_impl.
void movex_chain_step_export(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    movex_chain_step_impl();
}
// Export: returns the slot's dedicated leg-drop entry (0 if none or slot out of range).
void movex_legdrop_entry_export(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    const s32 s = _arg<0, s32>(rdram, ctx);
    _return<s32>(ctx, (s >= 0 && s < MAX_SLOTS) ? static_cast<s32>(g_legdrop_entry[s]) : 0);
}
// Export shim for movex_qa_entry_impl.
void movex_qa_entry_export(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    _return<s32>(ctx, movex_qa_entry_impl(_arg<0, s32>(rdram, ctx), _arg<1, s32>(rdram, ctx)));
}
// Export shim for movex_qa_subs_impl.
void movex_qa_subs_export(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    _return<s32>(ctx, movex_qa_subs_impl(_arg<0, s32>(rdram, ctx), _arg<1, u32>(rdram, ctx), _arg<2, s32>(rdram, ctx), _arg<3, s32>(rdram, ctx)));
}
// Export shim for movex_qa_own_impl.
void movex_qa_own_export(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    _return<s32>(ctx, movex_qa_own_impl(_arg<0, s32>(rdram, ctx), _arg<1, u32>(rdram, ctx), _arg<2, s32>(rdram, ctx)));
}
// Export shim for movex_qa_same_place_impl.
void movex_qa_same_place_export(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    _return<s32>(ctx, movex_qa_same_place_impl(_arg<0, s32>(rdram, ctx), _arg<1, s32>(rdram, ctx)));
}

}  // namespace

namespace native {
void bind_movex_share(const unsigned int* ptrs) {
    movex_bind_impl(ptrs);
}
// Direct native entry to the per-frame chain service.
void movex_chain_step_direct(void) {
    movex_chain_step_impl();
}
}  // namespace native

// Registers all movex exports with the recomp overlay table.
void arcade_movex_register_exports() {
    recomp::overlays::register_base_export("recomp_arcade_movex_pre", movex_pre_export);
    recomp::overlays::register_base_export("recomp_arcade_movex_post", movex_post_export);
    recomp::overlays::register_base_export("recomp_arcade_movex_chain_pick", movex_chain_pick_export);
    recomp::overlays::register_base_export("recomp_arcade_movex_chain_step", movex_chain_step_export);
    recomp::overlays::register_base_export("recomp_arcade_movex_legdrop_entry", movex_legdrop_entry_export);
    recomp::overlays::register_base_export("recomp_arcade_movex_qa_entry", movex_qa_entry_export);
    recomp::overlays::register_base_export("recomp_arcade_movex_qa_subs", movex_qa_subs_export);
    recomp::overlays::register_base_export("recomp_arcade_movex_qa_own", movex_qa_own_export);
    recomp::overlays::register_base_export("recomp_arcade_movex_qa_same_place", movex_qa_same_place_export);
}

namespace native {

// Direct native entry to movex_pre_impl.
void movex_pre_direct(s32 slot, s32 late) {
    movex_pre_impl(slot, late);
}

// Direct native entry to movex_post_impl.
void movex_post_direct(u32 ids) {
    movex_post_impl(ids);
}

// Sets the wrestler folder whose move edits the next movex_post should apply.
void movex_set_list_folder_direct(s32 f) {
    if (g_shared.load(std::memory_order_acquire) && is_game_ptr(g_share.list_folder_addr)) {
        nm::ref<s32>(g_share.list_folder_addr) = f;
    }
}

// Direct native entry to the move-pick hook.
s32 movex_chain_pick_direct(u32 w, s32 owner, s32 entry) {
    return movex_chain_pick_impl(w, owner, entry);
}

// Returns the slot's dedicated leg-drop entry (0 if none or slot out of range).
s32 movex_legdrop_entry_direct(s32 s) {
    return (s >= 0 && s < MAX_SLOTS) ? static_cast<s32>(g_legdrop_entry[s]) : 0;
}

// Direct native entry to movex_qa_entry_impl.
s32 movex_qa_entry_direct(s32 late, s32 k) {
    return movex_qa_entry_impl(late, k);
}

// Host-buffer version of movex_qa_subs_impl: lists hold-reaching entries into `out`.
s32 movex_qa_subs_direct(s32 s, s16* out, s32 max, s32 specials) {
    s32 n = 0;
    if (s < 0 || s >= MAX_SLOTS) return 0;
    for (s32 e = 0; e < MX_BASE && n < max; e++) {
        const u16 mv = nm::ref<u16>(moves16_addr(s, e));
        if (mv == 0u || mv == 0xFFFFu) continue;
        s32 c = e;
        bool hold = false;
        for (s32 k = 0; k < 4 && !hold; k++) {
            const u32 f = rec_flags_at(s, c);
            hold = ((f & 0x0400u) != 0u);
            if (!(f & 0x1E00u) && c == g_chain_from[s] && g_chain_to[s]) { c = g_chain_to[s]; continue; }
            if (!(f & 0x1E00u)) break;
            c = MX_BASE + static_cast<s32>(static_cast<u8>(nm::ref<u8>(next8_addr(s, c))));
        }
        if (hold && (!specials || (rec_flags_at(s, e) & 0x8000u))) {
            out[n++] = static_cast<s16>(e);
        }
    }
    return n;
}

// Host-buffer version of movex_qa_own_impl: lists entries with custom animation files.
s32 movex_qa_own_direct(s32 s, s16* out, s32 max) {
    s32 n = 0;
    if (!g_shared.load(std::memory_order_acquire) || s < 0 || s >= MAX_SLOTS) return 0;
    if (!nm::ref<u8>(g_share.mx_any_addr + static_cast<u32>(s))) return 0;
    for (s32 e = 0; e < MX_BASE && n < max; e++) {
        if (mx_file_get(s, e)) out[n++] = static_cast<s16>(e);
    }
    return n;
}

// Direct native entry to movex_qa_same_place_impl.
s32 movex_qa_same_place_direct(s32 a, s32 b) {
    return movex_qa_same_place_impl(a, b);
}

// Resolves the animation file for participant `who` of the wrestler's current move: the
// owner's custom file if one is assigned and covers `who`, otherwise the stock table file.
s32 movex_anim(P<void> w_ptr, s32 who) {
    const nm::view::WrestlerView w(w_ptr);
    const s32 o = static_cast<s32>(static_cast<s8>(w.move_owner()));
    if (o >= 0 && o < MAX_SLOTS && g_shared.load(std::memory_order_acquire) &&
        nm::ref<u8>(g_share.mx_any_addr + static_cast<u32>(o)) != 0u) {
        const s32 e = static_cast<s32>(static_cast<s16>(w.move_index()));
        if (e >= 0 && e < MX_E) {
            const u32 idx = static_cast<u32>(o) * static_cast<u32>(MX_E) + static_cast<u32>(e);
            const u16 f = nm::ref<u16>(g_share.mx_file_addr + idx * 2u);
            const u8 n = nm::ref<u8>(g_share.mx_n_addr + idx);
            if (f != 0u && who >= 0 && who < static_cast<s32>(n)) {
                return static_cast<s32>(f) + who;
            }
        }
    }
    const s32 mv = static_cast<s32>(static_cast<s16>(w.move()));
    return static_cast<s32>(static_cast<s16>(nm::ptr<s16>(NM_ANIMS)[mv])) + 0x3322 + who;
}

// Frame count of an animation, from header word 1.
s32 movex_anim_frames(s32 file) {
    return static_cast<s32>(static_cast<s16>(nm::ref<s16>(anim_hdr(static_cast<s16>(file)) + 2u)));
}

// Playback speed of an animation: low 10 header bits scaled by 0.3515625.
f32 movex_anim_speed(s32 file) {
    return static_cast<f32>(static_cast<s32>(static_cast<u16>(nm::ref<u16>(anim_hdr(static_cast<s16>(file)))) & 0x3FFu)) * 0.3515625f;
}

// End-pose kind of an animation: top 6 bits of header word 0.
u32 movex_anim_endpose(s32 file) {
    return static_cast<u32>(static_cast<u16>(nm::ref<u16>(anim_hdr(static_cast<s16>(file)))) >> 10);
}

// Pose kind of animation player `n` right now: the record's late pose once the current
// frame has reached its switch frame, otherwise the starting pose.
u32 movex_anim_pose_now(s32 n) {
    const u32 p = ANIM_PLAYERS_BASE + 192u * static_cast<u32>(static_cast<s32>(static_cast<s16>(n)));
    const u32 r = anim_rec(static_cast<s16>(nm::ref<s16>(p + 4u)));
    const s32 at = static_cast<s32>(static_cast<u8>(nm::ref<u8>(r + 0xDu)));
    if (at != 0 && !(static_cast<s16>(nm::ref<s16>(p + 6u)) < at)) {
        return static_cast<u32>(static_cast<u8>(nm::ref<u8>(r + 0xEu)));
    }
    return static_cast<u32>(static_cast<u8>(nm::ref<u8>(r)) >> 4);
}

// Unpacks the header and record of `file` into the 0x1B-byte details block at `out_ptr`;
// custom animations additionally get the outside-the-ring placement guard.
void movex_anim_details(P<void> out_ptr, s32 file) {
    file = static_cast<s16>(file);
    if (file < AH_FILE0) return;
    const u32 out = out_ptr.a;
    const u32 h = anim_hdr(file);
    const u32 r = anim_rec(file);

    const u32 w0 = (static_cast<u32>(static_cast<u16>(nm::ref<u16>(h))) & 0x3FFu) << 2;
    const u8 b4 = static_cast<u8>(static_cast<u16>(nm::ref<u16>(h + 2u)));
    const u8 b5 = static_cast<u8>(static_cast<u8>(nm::ref<u8>(r + 1u)) >> 7);
    const u8 b6 = static_cast<u8>(static_cast<u8>(nm::ref<u8>(r)) & 0xFu);
    const u8 b7 = static_cast<u8>(static_cast<u16>(nm::ref<u16>(h)) >> 10);
    const u8 b8 = nm::ref<u8>(r + 3u);
    const u8 b9 = nm::ref<u8>(r + 4u);
    const u8 ba = nm::ref<u8>(r + 0x12u);
    const u8 bb = nm::ref<u8>(r + 0x13u);
    u8 bk[8];
    for (u32 k = 0; k < 8; k++) bk[k] = nm::ref<u8>(r + 5u + k);
    const u8 b14 = nm::ref<u8>(r + 0x11u);
    const u8 b15 = nm::ref<u8>(r + 0x10u);
    const u8 b16 = nm::ref<u8>(r + 2u);
    const u8 b17 = static_cast<u8>(static_cast<u8>(nm::ref<u8>(r)) >> 4);
    const u8 b18 = nm::ref<u8>(r + 0xDu);
    const u8 b19 = nm::ref<u8>(r + 0xEu);
    const u8 b1a = nm::ref<u8>(r + 0xFu);

    if (auto* w = nm::state::wrestler_at(out - 0x2E8u)) {
        u8 eff_b4 = b4;
        const u8 hiac_f = native::hiac_anim_frame_count(native::hiac_anim_slot_kind(w->slot), static_cast<u32>(file & 0xFFFF));
        const bool is_hiac_synth = (hiac_f != 0u);
        if (is_hiac_synth) eff_b4 = hiac_f;
        w->anim_rec[0] = static_cast<u8>(w0 >> 24);
        w->anim_rec[1] = static_cast<u8>((w0 >> 16) & 0xFFu);
        w->anim_rec[2] = static_cast<u8>((w0 >> 8) & 0xFFu);
        w->anim_rec[3] = static_cast<u8>(w0 & 0xFFu);
        w->anim_rec[4] = eff_b4;
        w->anim_rec[5] = is_hiac_synth ? 0u : b5; // never inherit loop/event metadata from carrier file
        w->anim_rec[6] = b6;
        w->anim_rec[7] = b7;
        w->anim_rec[8] = is_hiac_synth ? 0u : b8;
        w->anim_rec[9] = is_hiac_synth ? 0u : b9;
        w->anim_rec[0xA] = is_hiac_synth ? 0u : ba;
        w->anim_rec[0xB] = is_hiac_synth ? 0u : bb;
        for (u32 k = 0; k < 8; k++) w->anim_rec[0xC + k] = is_hiac_synth ? 0u : bk[k];
        w->anim_rec[0x14] = is_hiac_synth ? 0u : b14;
        w->anim_rec[0x15] = is_hiac_synth ? 0u : b15;
        w->anim_rec[0x16] = b16;
        w->anim_rec[0x17] = b17;
        w->anim_rec[0x18] = is_hiac_synth ? 0u : b18;
        w->anim_rec[0x19] = is_hiac_synth ? 0u : b19;
        w->file_frames = static_cast<s16>((static_cast<u16>(is_hiac_synth ? eff_b4 : b1a) << 8) | (static_cast<u16>(w->file_frames) & 0xFFu));
        if (is_own_record(r)) {
            keep_place(out);
        }
        return;
    }

    nm::ref<u32>(out) = w0;
    nm::ref<u8>(out + 4u) = b4;
    nm::ref<u8>(out + 7u) = b7;
    nm::ref<u8>(out + 5u) = b5;
    nm::ref<u8>(out + 6u) = b6;
    nm::ref<u8>(out + 8u) = b8;
    nm::ref<u8>(out + 9u) = b9;
    nm::ref<u8>(out + 0xAu) = ba;
    nm::ref<u8>(out + 0xBu) = bb;
    for (u32 k = 0; k < 8; k++) {
        nm::ref<u8>(out + 0xCu + k) = bk[k];
    }
    nm::ref<u8>(out + 0x14u) = b14;
    nm::ref<u8>(out + 0x15u) = b15;
    nm::ref<u8>(out + 0x16u) = b16;
    nm::ref<u8>(out + 0x17u) = b17;
    nm::ref<u8>(out + 0x18u) = b18;
    nm::ref<u8>(out + 0x19u) = b19;
    nm::ref<u8>(out + 0x1Au) = b1a;

    if (is_own_record(r)) {
        keep_place(out);
    }
    nm::state::on_rdram_write_range(out, 0x1Bu);
}

void movex_anim_details_native(nm::AnimDetails& out, s32 file) {
    file = static_cast<s16>(file);
    if (file < AH_FILE0) return;
    const u32 h = anim_hdr(file);
    const u32 r = anim_rec(file);

    out.w0 = (static_cast<u32>(static_cast<u16>(nm::ref<u16>(h))) & 0x3FFu) << 2;
    out.b[0x00] = static_cast<u8>(static_cast<u16>(nm::ref<u16>(h + 2u)));           // +0x04
    out.b[0x01] = static_cast<u8>(static_cast<u8>(nm::ref<u8>(r + 1u)) >> 7);        // +0x05
    out.b[0x02] = static_cast<u8>(static_cast<u8>(nm::ref<u8>(r)) & 0xFu);           // +0x06
    out.b[0x03] = static_cast<u8>(static_cast<u16>(nm::ref<u16>(h)) >> 10);          // +0x07
    out.b[0x04] = nm::ref<u8>(r + 3u);                                               // +0x08
    out.b[0x05] = nm::ref<u8>(r + 4u);                                               // +0x09
    out.b[0x06] = nm::ref<u8>(r + 0x12u);                                            // +0x0A
    out.b[0x07] = nm::ref<u8>(r + 0x13u);                                            // +0x0B
    for (u32 k = 0; k < 8u; k++) out.b[0x08u + k] = nm::ref<u8>(r + 5u + k);         // +0x0C..+0x13
    out.b[0x10] = nm::ref<u8>(r + 0x11u);                                            // +0x14
    out.b[0x11] = nm::ref<u8>(r + 0x10u);                                            // +0x15
    out.b[0x12] = nm::ref<u8>(r + 2u);                                               // +0x16
    out.b[0x13] = static_cast<u8>(static_cast<u8>(nm::ref<u8>(r)) >> 4);             // +0x17
    out.b[0x14] = nm::ref<u8>(r + 0xDu);                                             // +0x18
    out.b[0x15] = nm::ref<u8>(r + 0xEu);                                             // +0x19
    out.b[0x16] = nm::ref<u8>(r + 0xFu);                                             // +0x1A
}

// Returns the address of the sound/event tail (+0x14) of the animation record; also counts
// uses of the tracked custom file for diagnostics.
s32 movex_anim_recpart(s32 file) {
    if (g_shared.load(std::memory_order_acquire) && is_game_ptr(g_share.jk_file_addr)) {
        const u32 jk = nm::ref<u32>(g_share.jk_file_addr);
        if (jk != 0u && static_cast<s16>(file) == static_cast<s16>(jk) && is_game_ptr(g_share.dbg_jk_sounds_addr)) {
            nm::ref<u32>(g_share.dbg_jk_sounds_addr) += 1u;
        }
    }
    return static_cast<s32>(anim_rec(static_cast<s16>(file)) + 0x14u);
}

// Streams the next chunk (up to 0x62 bytes) of player `n`'s animation into its alternate
// buffer. Custom and ported animations are copied by the host and completed with a
// message; stock data goes through a cartridge DMA. Waits for the previous chunk first.
void movex_anim_stream(s32 n, s32 pri) {
    const u32 p = ANIM_PLAYERS_BASE + 192u * static_cast<u32>(static_cast<s32>(static_cast<s16>(n)));
    const s32 left = nm::ref<s32>(p + 0x14u);
    if (left == 0) return;

    const u32 b = nm::ref<u8>(p + 2u);
    const s32 len = left < 0x62 ? left : 0x62;
    const u32 buf = nm::ref<u32>(p + 8u + 4u * b);
    native::rom_os_inval_dcache(buf, static_cast<u32>(len));

    // Fill in the I/O message for this buffer.
    const u32 m = p + 0x88u + 24u * b;
    const u32 q = p + 0x58u + 24u * b;
    const u32 rom = nm::ref<u32>(p + 0x10u);
    nm::ref<u32>(m + 4u) = q;
    nm::ref<u8>(m + 2u) = static_cast<u8>(pri);
    nm::ref<u32>(m + 0xCu) = rom;
    nm::ref<u32>(m + 0x10u) = static_cast<u32>(len);
    nm::ref<u32>(m + 8u) = buf;

    // Diagnostics: record the request.
    const bool has_dbg = g_shared.load(std::memory_order_acquire) && is_game_ptr(g_share.dbg_as_addr);
    if (has_dbg) {
        const u32 d = g_share.dbg_as_addr;
        nm::ref<u32>(d + 0u) += 1u;
        nm::ref<u32>(d + 4u) = static_cast<u32>(n);
        nm::ref<u32>(d + 8u) = rom;
        nm::ref<u32>(d + 12u) = static_cast<u32>(left);
        nm::ref<u32>(d + 16u) = b;
        nm::ref<u32>(d + 20u) = static_cast<u32>(static_cast<u8>(nm::ref<u8>(p + 3u)));
    }

    // Host-served sources: built-in synthesized animations (e.g. table-to-table leap),
    // custom folder data, or the ported pack image.
    if (native::table_leap_read_chunk(rom, buf, static_cast<u32>(len))) {
        native::os_send_mesg(q, m, 0);
    } else {
    const bool own = rom >= ANIM_OWN_ROM && rom < ANIM_OWN_ROM + ANIM_OWN_ROM_SIZE;
    const bool wmport = !own && rom >= ANIM_ROM && rom < ANIM_ROM + ANIM_ROM_SIZE;
    if (own || wmport) {
        if (has_dbg) {
            const u32 d = g_share.dbg_as_addr;
            nm::ref<u32>(d + 24u) += 1u;
            nm::ref<u32>(d + 28u) = rom;
        }
        if (own) {
            arcade_anim_read_native(lift_rdram, rom, buf, static_cast<u32>(len));
        } else {
            const u32 base = arcade_packs_address(lift_rdram, PACK_WMPORT);
            const u32 src = base + (rom - ANIM_ROM);
            for (u32 i = 0; i < static_cast<u32>(len); i++) {
                nm::ref<u8>(buf + i) = nm::ref<u8>(src + i);
            }
        }
        native::os_send_mesg(q, m, 0);
    // Stock ROM: retry the DMA until it is accepted.
    } else {
        while (native::os_epi_start_dma(native::os_cart_rom_init(), m, 0) != 0) {
        }
    }
    }

    // Wait for the previous read, then flip buffers and advance the stream position.
    if (nm::ref<u8>(p + 3u) != 0u) {
        native::os_recv_mesg(p + 0x58u + 24u * (b ^ 1u), 0u, 1);
    }
    nm::ref<u8>(p + 2u) = static_cast<u8>(b ^ 1u);
    nm::ref<u8>(p + 3u) = 1u;
    nm::ref<u32>(p + 0x10u) = rom + static_cast<u32>(len);
    nm::ref<s32>(p + 0x14u) -= len;
}

// Synthesized same-height table-to-table running leap animation derived cleanly in C++
// from stock 0x32DB (15 keyframes x 98 bytes, 1474 bytes total). Rewriting only Bone 1's
// 11-bit signed Y field automatically shifts all delta-encoded child root bones (2, 3, 7,
// 12, 14, 19) so the entire 19-bone skeleton arcs over the center gap at table height and
// lands back at exact standing pelvis height (y = 90) with stock landing crouch & 0.0 pop.
namespace {
constexpr u32 kTableLeapAnimRom = 0x7DF00000u;
constexpr u32 kTableLeapAnimSize = 1474u;
constexpr u32 kTableLeapKeyframes = 15u;
constexpr u32 kTableLeapKfBytes = 98u;
bool g_table_leap_slots[nm::consts::Slots::kMaxWideSlots] = {};
u8 g_table_leap_anim[kTableLeapAnimSize] = {};
bool g_table_leap_built = false;

// Native In-Crowd Fighting synthesized animations:
// - kVault (from 0x32DB, 15 kf = 1474B): floor-to-floor athletic vault clearing the 105u barricade (148u forward).
// - kFlip  (from 0x2F70, 22 kf = 2160B): floor-to-floor clothesline flip backwards over the 105u barricade (152u back) into lying down.
constexpr u32 kCrowdVaultAnimRom  = 0x7DF10000u;
constexpr u32 kCrowdVaultAnimSize = 1474u;
constexpr u32 kCrowdVaultKf       = 15u;
constexpr u32 kCrowdFlipAnimRom       = 0x7DF20000u;
constexpr u32 kCrowdFlipAnimSize      = 2160u;
constexpr u32 kCrowdFlipKf            = 22u;
// - kThrowBackVictim (from 0x2EDC, 31 kf = 3042B): seamless floor-to-floor throw from crowd back over the 105u barricade to ringside.
constexpr u32 kCrowdThrowBackAnimRom  = 0x7DF30000u;
constexpr u32 kCrowdThrowBackAnimSize = 3042u;
constexpr u32 kCrowdThrowBackKf       = 31u;
u8 g_crowd_vault_anim[kCrowdVaultAnimSize] = {};
u8 g_crowd_flip_anim[kCrowdFlipAnimSize] = {};
u8 g_crowd_throwback_anim[kCrowdThrowBackAnimSize] = {};
bool g_crowd_vault_built = false;
bool g_crowd_flip_built = false;
bool g_crowd_throwback_built = false;
native::CrowdAnimKind g_crowd_anim_kind[nm::consts::Slots::kMaxWideSlots] = {};
u32 g_crowd_anim_wall[nm::consts::Slots::kMaxWideSlots] = {};
u32 g_crowd_groggy_wall[nm::consts::Slots::kMaxWideSlots] = {};
u32 g_crowd_groggy_until[nm::consts::Slots::kMaxWideSlots] = {};
u32 g_crowd_groggy_tick = 0u;
u32 g_crowd_runhit_until[nm::consts::Slots::kMaxWideSlots] = {};
bool g_crowd_side[nm::consts::Slots::kMaxWideSlots] = {};
u32 g_crowd_wall_recoil_until[nm::consts::Slots::kMaxWideSlots] = {};
u32 g_crowd_last_match_frames = 0xFFFFu;

void crowd_side_sync_match() {
    const u32 now = static_cast<u32>(static_cast<u16>(nm::match_frames()));
    if (now == 0xFFFFu || now <= 1u || (g_crowd_last_match_frames != 0xFFFFu && now < g_crowd_last_match_frames)) {
        for (s32 i = 0; i < nm::consts::Slots::kMaxWideSlots; ++i) {
            g_crowd_side[i] = false;
            g_crowd_wall_recoil_until[i] = 0u;
        }
    }
    g_crowd_last_match_frames = now;
}

bool rewrite_bone1_yz(u8* buf, u32 nkf, const s32* ys, const s32* zs) {
    for (u32 kf = 0; kf < nkf; ++kf) {
        const u32 off = 4u + kf * kTableLeapKfBytes;
        const u32 w = (static_cast<u32>(buf[off + 0u]) << 24)
                    | (static_cast<u32>(buf[off + 1u]) << 16)
                    | (static_cast<u32>(buf[off + 2u]) << 8)
                    |  static_cast<u32>(buf[off + 3u]);
        if ((w & 0xC0000000u) != 0x80000000u) return false;
        const u32 v = (static_cast<u32>(buf[off + 4u]) << 24)
                    | (static_cast<u32>(buf[off + 5u]) << 16)
                    | (static_cast<u32>(buf[off + 6u]) << 8)
                    |  static_cast<u32>(buf[off + 7u]);
        const s32 ny = ys[kf];
        const u32 ye = (ny < 0) ? (0x400u | (static_cast<u32>(-ny) & 0x3FFu)) : (static_cast<u32>(ny) & 0x3FFu);
        const s32 nz = zs[kf];
        const u32 ze = (nz < 0) ? (0x200u | (static_cast<u32>(-nz) & 0x1FFu)) : (static_cast<u32>(nz) & 0x1FFu);
        const u32 nv = (v & 0x7FFu) | ((ye & 0x7FFu) << 11) | ((ze & 0x3FFu) << 22);
        buf[off + 4u] = static_cast<u8>((nv >> 24) & 0xFFu);
        buf[off + 5u] = static_cast<u8>((nv >> 16) & 0xFFu);
        buf[off + 6u] = static_cast<u8>((nv >> 8) & 0xFFu);
        buf[off + 7u] = static_cast<u8>(nv & 0xFFu);
    }
    return true;
}
}  // namespace

void table_leap_set_slot(s32 slot, bool active) {
    if (slot >= 0 && slot < nm::consts::Slots::kMaxWideSlots) {
        g_table_leap_slots[slot] = active;
    }
}

bool table_leap_slot_active(s32 slot) {
    if (slot < 0 || slot >= nm::consts::Slots::kMaxWideSlots) return false;
    if (!g_table_leap_slots[slot]) return false;
    // Defensive guard: only active while the wrestler is actually in state 154 (0x9A).
    const auto w = nm::view::WrestlerView(nm::addr::wrestler_records)[slot];
    if (w.state() != 0x9A) {
        g_table_leap_slots[slot] = false;
        return false;
    }
    return true;
}

u32 table_leap_ensure_anim_rom(u32* out_size) {
    if (!g_table_leap_built) {
        const nm::FileInfo fi = native::files_read_host(0x32DB, g_table_leap_anim, sizeof(g_table_leap_anim));
        if (fi.size != static_cast<s32>(kTableLeapAnimSize)) {
            return 0u;
        }
        // Smooth athletic arc from standing on source table (y=90) -> apex over gap (y=122)
        // -> touchdown (y=91) -> exact stock landing crouch (-10,-12,-15,-11,-5,0 around 90) -> standing (y=90),
        // with forward Z travel extended from 184u (-6..-190) to 236u (-6..-242) so takeoff from the 50u wall
        // probe (-105..-65) lands dead-center on the opposite announce table (+120..+170) with zero gap drop.
        static constexpr s32 kTargetBone1Y[kTableLeapKeyframes] = {
            90, 88, 86, 100, 114, 122, 118, 104, 91, 80, 78, 75, 79, 85, 90
        };
        static constexpr s32 kTargetBone1Z[kTableLeapKeyframes] = {
            -6, -42, -76, -106, -134, -160, -186, -206, -224, -236, -239, -241, -241, -242, -242
        };
        for (u32 kf = 0; kf < kTableLeapKeyframes; ++kf) {
            const u32 off = 4u + kf * kTableLeapKfBytes;
            const u32 w = (static_cast<u32>(g_table_leap_anim[off + 0u]) << 24)
                        | (static_cast<u32>(g_table_leap_anim[off + 1u]) << 16)
                        | (static_cast<u32>(g_table_leap_anim[off + 2u]) << 8)
                        |  static_cast<u32>(g_table_leap_anim[off + 3u]);
            // Verify Bone 1 is ABS position (bit 31 set, bit 30 clear).
            if ((w & 0xC0000000u) != 0x80000000u) {
                return 0u;
            }
            const u32 v = (static_cast<u32>(g_table_leap_anim[off + 4u]) << 24)
                        | (static_cast<u32>(g_table_leap_anim[off + 5u]) << 16)
                        | (static_cast<u32>(g_table_leap_anim[off + 6u]) << 8)
                        |  static_cast<u32>(g_table_leap_anim[off + 7u]);
            const s32 new_y = kTargetBone1Y[kf];
            const u32 y_enc = (new_y < 0)
                ? (0x400u | (static_cast<u32>(-new_y) & 0x3FFu))
                : (static_cast<u32>(new_y) & 0x3FFu);
            const s32 new_z = kTargetBone1Z[kf];
            const u32 z_enc = (new_z < 0)
                ? (0x200u | (static_cast<u32>(-new_z) & 0x1FFu))
                : (static_cast<u32>(new_z) & 0x1FFu);
            const u32 new_v = (v & 0x7FFu) | ((y_enc & 0x7FFu) << 11) | ((z_enc & 0x3FFu) << 22);
            g_table_leap_anim[off + 4u] = static_cast<u8>((new_v >> 24) & 0xFFu);
            g_table_leap_anim[off + 5u] = static_cast<u8>((new_v >> 16) & 0xFFu);
            g_table_leap_anim[off + 6u] = static_cast<u8>((new_v >> 8) & 0xFFu);
            g_table_leap_anim[off + 7u] = static_cast<u8>(new_v & 0xFFu);
        }
        g_table_leap_built = true;
    }
    if (out_size) *out_size = kTableLeapAnimSize;
    return kTableLeapAnimRom;
}

bool table_leap_read_chunk(u32 rom, u32 dst_buf, u32 len) {
    auto copy_from = [&](u32 base_rom, const u8* src, u32 size, bool built) -> bool {
        if (!built || rom < base_rom || rom >= base_rom + size) return false;
        const u32 off = rom - base_rom;
        const u32 avail = size - off;
        const u32 n = (len < avail) ? len : avail;
        for (u32 i = 0; i < n; ++i) nm::ref<u8>(dst_buf + i) = src[off + i];
        return true;
    };
    if (copy_from(kTableLeapAnimRom, g_table_leap_anim, kTableLeapAnimSize, g_table_leap_built)) return true;
    if (copy_from(kCrowdVaultAnimRom, g_crowd_vault_anim, kCrowdVaultAnimSize, g_crowd_vault_built)) return true;
    if (copy_from(kCrowdFlipAnimRom, g_crowd_flip_anim, kCrowdFlipAnimSize, g_crowd_flip_built)) return true;
    if (copy_from(kCrowdThrowBackAnimRom, g_crowd_throwback_anim, kCrowdThrowBackAnimSize, g_crowd_throwback_built)) return true;
    if (native::hiac_anim_read_chunk(rom, dst_buf, len)) return true;
    return false;
}

void crowd_anim_set_slot(s32 slot, CrowdAnimKind kind) {
    if (slot >= 0 && slot < nm::consts::Slots::kMaxWideSlots) {
        g_crowd_anim_kind[slot] = kind;
        if (kind == CrowdAnimKind::kNone) g_crowd_anim_wall[slot] = 0u;
    }
}

CrowdAnimKind crowd_anim_slot_kind(s32 slot) {
    if (slot < 0 || slot >= nm::consts::Slots::kMaxWideSlots) return CrowdAnimKind::kNone;
    const CrowdAnimKind k = g_crowd_anim_kind[slot];
    if (k == CrowdAnimKind::kNone) return k;
    const auto w = nm::view::WrestlerView(nm::addr::wrestler_records)[slot];
    const s32 st = w.state();
    if (crowd_anim_is_vault(k) && st != 0x9A) {
        g_crowd_anim_kind[slot] = CrowdAnimKind::kNone;
        g_crowd_anim_wall[slot] = 0u;
        return CrowdAnimKind::kNone;
    }
    if (k == CrowdAnimKind::kFlip && st != 0x70) {
        g_crowd_anim_kind[slot] = CrowdAnimKind::kNone;
        g_crowd_anim_wall[slot] = 0u;
        return CrowdAnimKind::kNone;
    }
    if (k == CrowdAnimKind::kThrowBackAttacker && st != 0xD) {
        g_crowd_anim_kind[slot] = CrowdAnimKind::kNone;
        g_crowd_anim_wall[slot] = 0u;
        return CrowdAnimKind::kNone;
    }
    if (k == CrowdAnimKind::kThrowBackVictim && st != 0xE) {
        g_crowd_anim_kind[slot] = CrowdAnimKind::kNone;
        g_crowd_anim_wall[slot] = 0u;
        return CrowdAnimKind::kNone;
    }
    return k;
}

u32 crowd_anim_slot_wall(s32 slot) {
    if (slot < 0 || slot >= nm::consts::Slots::kMaxWideSlots) return 0u;
    return g_crowd_anim_wall[slot];
}

bool crowd_slot_on_crowd_side(s32 slot) {
    crowd_side_sync_match();
    if (slot < 0 || slot >= nm::consts::Slots::kMaxWideSlots) return false;
    const auto w = nm::view::WrestlerView(nm::addr::wrestler_records)[slot];
    const u16 ab = static_cast<u16>(w.area_bits());
    if ((ab & 1u) != 0u || (ab & 4u) == 0u) {
        g_crowd_side[slot] = false;
        return false;
    }
    return g_crowd_side[slot];
}

void crowd_slot_set_crowd_side(s32 slot, bool on_crowd) {
    crowd_side_sync_match();
    if (slot >= 0 && slot < nm::consts::Slots::kMaxWideSlots) {
        g_crowd_side[slot] = on_crowd;
    }
}

static bool crowd_is_non_competitor(const nm::view::WrestlerView& w) {
    const u8 cf = static_cast<u8>(w.control_flags());
    // Managers/valets (kManager) and guest referees (kBit04) never enter the crowd.
    if ((cf & nm::consts::WrestlerFlags::ControlFlags::kManager) != 0u ||
        (cf & nm::consts::WrestlerFlags::ControlFlags::kBit04) != 0u) {
        return true;
    }
    // Run-in / interference wrestlers CAN follow fighters into the crowd (even though kInPlay is clear for run-ins).
    const bool is_run_in = (cf & nm::consts::WrestlerFlags::ControlFlags::kRunIn) != 0u ||
                           (static_cast<u8>(w.run_in_bits()) & nm::consts::WrestlerFlags::RunInBits::kRunIn) != 0u;
    if (is_run_in) return false;
    // Waiting/apron tag partners or eliminated non-active slots stay out of the crowd.
    return (cf & nm::consts::WrestlerFlags::ControlFlags::kInPlay) == 0u;
}

static bool crowd_same_team(const nm::view::WrestlerView& a, const nm::view::WrestlerView& b) {
    const u32 mf = static_cast<u32>(nm::match_flags());
    if ((mf & (nm::consts::MatchFlags::kTeamLow | nm::consts::MatchFlags::kTeamHigh)) == 0u) return false;
    const u8 cf_a = static_cast<u8>(a.control_flags());
    const u8 cf_b = static_cast<u8>(b.control_flags());
    return (cf_a & nm::consts::WrestlerFlags::ControlFlags::kSideSelect) ==
           (cf_b & nm::consts::WrestlerFlags::ControlFlags::kSideSelect);
}

bool crowd_any_other_in_crowd(s32 self_slot) {
    crowd_side_sync_match();
    s32 n_slots = static_cast<s32>(static_cast<u8>(nm::hud_player_count()));
    if (n_slots < 2) n_slots = 4;
    if (n_slots > nm::consts::Slots::kMaxWideSlots) n_slots = nm::consts::Slots::kMaxWideSlots;
    for (s32 s = 0; s < n_slots; ++s) {
        if (s == self_slot) continue;
        const auto w = nm::view::WrestlerView(nm::addr::wrestler_records)[s];
        if (w.state() == 0) continue;
        if (crowd_is_non_competitor(w)) continue;
        if (crowd_anim_slot_kind(s) == CrowdAnimKind::kFlip) return true;
        if (crowd_slot_on_crowd_side(s)) return true;
        const u16 ab = static_cast<u16>(w.area_bits());
        if ((ab & 4u) != 0u && (ab & 1u) == 0u && crowd_brawl::is_in_crowd_area(w.x(), w.z())) {
            g_crowd_side[s] = true;
            return true;
        }
    }
    return false;
}

u32 crowd_anim_ensure_rom(CrowdAnimKind kind, u32* out_size) {
    if (kind == CrowdAnimKind::kVault) {
        if (!g_crowd_vault_built) {
            const nm::FileInfo fi = native::files_read_host(0x32DB, g_crowd_vault_anim, sizeof(g_crowd_vault_anim));
            if (fi.size != static_cast<s32>(kCrowdVaultAnimSize)) return 0u;
            static constexpr s32 kVaultY[kCrowdVaultKf] = {
                90, 84, 118, 162, 188, 196, 186, 156, 116, 84, 78, 75, 79, 85, 90
            };
            static constexpr s32 kVaultZ[kCrowdVaultKf] = {
                -6, -18, -36, -58, -80, -102, -120, -134, -144, -150, -152, -153, -154, -154, -154
            };
            if (!rewrite_bone1_yz(g_crowd_vault_anim, kCrowdVaultKf, kVaultY, kVaultZ)) return 0u;
            g_crowd_vault_built = true;
        }
        if (out_size) *out_size = kCrowdVaultAnimSize;
        return kCrowdVaultAnimRom;
    }
    if (kind == CrowdAnimKind::kFlip) {
        if (!g_crowd_flip_built) {
            const nm::FileInfo fi = native::files_read_host(0x2F70, g_crowd_flip_anim, sizeof(g_crowd_flip_anim));
            if (fi.size != static_cast<s32>(kCrowdFlipAnimSize)) return 0u;
            static constexpr s32 kFlipY[kCrowdFlipKf] = {
                92, 110, 134, 160, 178, 182, 174, 158, 136, 110, 82, 54, 30, 18, 26, 32, 24, 18, 16, 18, 18, 18
            };
            static constexpr s32 kFlipZ[kCrowdFlipKf] = {
                3, 10, 18, 26, 36, 48, 62, 76, 90, 104, 118, 130, 139, 145, 149, 152, 154, 155, 155, 155, 155, 155
            };
            if (!rewrite_bone1_yz(g_crowd_flip_anim, kCrowdFlipKf, kFlipY, kFlipZ)) return 0u;
            g_crowd_flip_built = true;
        }
        if (out_size) *out_size = kCrowdFlipAnimSize;
        return kCrowdFlipAnimRom;
    }
    if (kind == CrowdAnimKind::kThrowBackVictim) {
        if (!g_crowd_throwback_built) {
            const nm::FileInfo fi = native::files_read_host(0x2EDC, g_crowd_throwback_anim, sizeof(g_crowd_throwback_anim));
            if (fi.size != static_cast<s32>(kCrowdThrowBackAnimSize)) return 0u;
            // Exact stock lock-up (kf 0..9, Y=82..87), seamless heave clearing the 105u barricade (kf 10..18, Y->188),
            // smooth tumble onto ringside floor at y=0 (kf 19..24, Y->16), and natural mat bounce (kf 25..30, Y=18).
            static constexpr s32 kThrowBackY[kCrowdThrowBackKf] = {
                82, 83, 84, 85, 86, 86, 87, 87, 86, 85,
                92, 110, 134, 158, 176, 186, 188, 180, 162, 136,
                104, 72, 44, 24, 16, 22, 26, 20, 17, 18, 18
            };
            static constexpr s32 kThrowBackZ[kCrowdThrowBackKf] = {
                -1, -4, 4, 12, 21, 24, 23, 21, 14, 5,
                -10, -28, -48, -70, -92, -114, -136, -156, -172, -184,
                -194, -200, -204, -208, -210, -212, -212, -213, -214, -214, -214
            };
            if (!rewrite_bone1_yz(g_crowd_throwback_anim, kCrowdThrowBackKf, kThrowBackY, kThrowBackZ)) return 0u;
            g_crowd_throwback_built = true;
        }
        if (out_size) *out_size = kCrowdThrowBackAnimSize;
        return kCrowdThrowBackAnimRom;
    }
    return 0u;
}

void crowd_groggy_mark(s32 slot, u32 wall_addr) {
    if (slot < 0 || slot >= nm::consts::Slots::kMaxWideSlots) return;
    g_crowd_groggy_wall[slot] = wall_addr;
    // Use match_frames (30 Hz) as monotonic window (~135 frames = 4.5s)
    const u32 now = static_cast<u32>(static_cast<u16>(nm::match_frames()));
    g_crowd_groggy_tick = now;
    g_crowd_groggy_until[slot] = now + 135u;
}

bool crowd_groggy_active(s32 slot, u32* out_wall) {
    if (slot < 0 || slot >= nm::consts::Slots::kMaxWideSlots) return false;
    const u32 w = g_crowd_groggy_wall[slot];
    if (!w) return false;
    const u32 now = static_cast<u32>(static_cast<u16>(nm::match_frames()));
    if (now == 0xFFFFu || static_cast<s32>(g_crowd_groggy_until[slot] - now) <= 0) {
        g_crowd_groggy_wall[slot] = 0u;
        return false;
    }
    if (out_wall) *out_wall = w;
    return true;
}

void crowd_groggy_clear(s32 slot) {
    if (slot >= 0 && slot < nm::consts::Slots::kMaxWideSlots) {
        g_crowd_groggy_wall[slot] = 0u;
        g_crowd_groggy_until[slot] = 0u;
    }
}

static bool crowd_attacker_is_topple_strike(u32 attacker_rec) {
    if (!attacker_rec) return false;
    const s32 st = nm::view::WrestlerView(attacker_rec).state();
    // Running strikes (7 = running strike, 8 = running weapon strike, 26 = running corner attack)
    // AND standing hard strikes (0x23 = 35 standing strong strike Hold-B, 0x27 = 39 strong weapon strike).
    return st == 7 || st == 8 || st == 26 || st == 0x23 || st == 0x27;
}

void crowd_running_hit_mark(s32 slot, u32 attacker_rec) {
    if (slot < 0 || slot >= nm::consts::Slots::kMaxWideSlots) return;
    if (crowd_attacker_is_topple_strike(attacker_rec)) {
        const u32 now = static_cast<u32>(static_cast<u16>(nm::match_frames()));
        g_crowd_runhit_until[slot] = now + 18u;
    } else {
        g_crowd_runhit_until[slot] = 0u;
    }
}

bool crowd_running_hit_recent(s32 slot, u32 attacker_rec) {
    if (crowd_attacker_is_topple_strike(attacker_rec)) return true;
    if (slot < 0 || slot >= nm::consts::Slots::kMaxWideSlots) return false;
    if (g_crowd_runhit_until[slot] == 0u) return false;
    const u32 now = static_cast<u32>(static_cast<u16>(nm::match_frames()));
    if (now == 0xFFFFu || static_cast<s32>(g_crowd_runhit_until[slot] - now) <= 0) {
        g_crowd_runhit_until[slot] = 0u;
        return false;
    }
    return true;
}

void crowd_notify_recoil(f32 /*nm_gx*/, f32 /*nm_gz*/, f32 /*dir_gx*/, f32 /*dir_gz*/, f32 /*strength*/) {
    // Audience recoil disabled; wrestlers still stumble cleanly at crowd edges.
}

void crowd_recoil_from_wall_hit(s32 /*slot*/, f32 /*nm_gx*/, f32 /*nm_gz*/, f32 /*dir_gx*/, f32 /*dir_gz*/, f32 /*strength*/) {
    // Audience recoil disabled.
}

bool crowd_try_start_barricade_vault(P<void> step, u32 wall_addr) {
    if (!native::arena_crowd_brawl_active() || wall_addr == 0u) return false;
    const auto wr = nm::view::WallRecordView::from(wall_addr);
    const u16 wfl = static_cast<u16>(wr.flags());
    if ((wfl & crowd_brawl::kWallBarricadeVault) == 0u) return false;
    const u32 w = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    const auto wv = nm::view::WrestlerView(w);
    if ((static_cast<u16>(wv.area_bits()) & 4u) == 0u || (static_cast<u16>(wv.area_bits()) & 1u) != 0u) return false;
    const s32 slot = static_cast<s32>(wv.slot());
    if (slot < 0 || slot >= nm::consts::Slots::kMaxWideSlots) return false;
    // Crossing from ringside INTO the crowd is gated until an opponent/another wrestler has been sent
    // over the rail first (so players cannot accidentally hop into the crowd at any time); anyone
    // already in the crowd can always climb back over to ringside via the outer barricade face.
    // Managers, valets, and ringside non-competitors NEVER follow wrestlers into the crowd.
    const bool returning_to_ringside = (wfl & crowd_brawl::kWallBarricadeOuter) != 0u;
    if (!returning_to_ringside && crowd_is_non_competitor(wv)) {
        return false;
    }
    if (!returning_to_ringside && !crowd_any_other_in_crowd(slot)) {
        return false;
    }
    // Drop a held ladder before vaulting (same rule as announce-table climb); keep chairs/bats!
    if ((static_cast<s32>(wv.held_flags()) & 1) != 0) {
        const s32 obj_off = wv.ladder() * 0xB4;
        const s32 obj_kind = nm::view::MatchObjectView(nm::addr::match_objects + static_cast<u32>(obj_off)).kind();
        if (obj_kind == 0x19) native::cfg_release_held_object(static_cast<s32>(w), 0);
    }
    // Prevent a CPU from accidentally vaulting AWAY from its opponent when both are on the same side of the rail,
    // and prevent a same-team CPU partner from following their partner into the crowd.
    const bool is_cpu = (slot < 4) ? (nm::ref<s32>(nm::addr::match_slot_controllers + static_cast<u32>(slot) * 4u) <= 0) : true;
    if (is_cpu) {
        const u32 tgt = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        if (tgt != 0u) {
            const auto tv = nm::view::WrestlerView(tgt);
            const bool s_crowd = crowd_slot_on_crowd_side(slot) || crowd_brawl::is_in_crowd_area(wv.x(), wv.z());
            const bool o_crowd = crowd_slot_on_crowd_side(static_cast<s32>(tv.slot())) || crowd_brawl::is_in_crowd_area(tv.x(), tv.z());
            const bool count_panic = s_crowd && (static_cast<s8>(nm::count_out_kind()) != 0) &&
                                     (static_cast<s16>(nm::count_out_number()) >= 5);
            if (!returning_to_ringside && crowd_same_team(wv, tv)) return false;
            if (s_crowd == o_crowd && !count_panic) return false;
        }
    }
    const s32 prev_state = static_cast<s32>(wv.state());
    const bool running_approach = (prev_state == 3 || prev_state == 4);
    wv.nearest_wall() = P<void>(wall_addr);
    g_crowd_anim_wall[slot] = wall_addr;
    native::wh_change_state(static_cast<s32>(w), 0x9A);
    g_crowd_anim_kind[slot] = running_approach ? CrowdAnimKind::kVaultRun : CrowdAnimKind::kVault;
    return true;
}

bool crowd_try_clothesline_over_barricade(u32 victim_rec, u32 wall_addr) {
    if (!native::arena_crowd_brawl_active() || victim_rec == 0u || wall_addr == 0u) return false;
    const auto wr = nm::view::WallRecordView::from(wall_addr);
    const u16 fl = static_cast<u16>(wr.flags());
    if ((fl & crowd_brawl::kWallBarricadeVault) == 0u || (fl & crowd_brawl::kWallBarricadeOuter) != 0u) return false;
    const auto wv = nm::view::WrestlerView(victim_rec);
    if ((static_cast<u16>(wv.area_bits()) & 4u) == 0u || (static_cast<u16>(wv.area_bits()) & 1u) != 0u) return false;
    const s32 slot = static_cast<s32>(wv.slot());
    if (slot < 0 || slot >= nm::consts::Slots::kMaxWideSlots) return false;
    crowd_groggy_clear(slot);
    g_crowd_runhit_until[slot] = 0u;
    wv.nearest_wall() = P<void>(wall_addr);
    g_crowd_anim_wall[slot] = wall_addr;
    native::wh_change_state(static_cast<s32>(victim_rec), 0x70);
    g_crowd_anim_kind[slot] = CrowdAnimKind::kFlip;
    return true;
}

bool movex_chain_forces_feet(s32 slot) {
    return slot >= 0 && slot < MAX_SLOTS && g_chain_on[slot] != 0 && g_chain_to[slot] == 157;
}

u16 movex_slot_stance(s32 slot) {
    return (slot >= 0 && slot < MAX_SLOTS) ? g_slot_stance[slot] : 0u;
}

u16 movex_slot_walk(s32 slot, s32 dir) {
    if (slot < 0 || slot >= MAX_SLOTS || g_slot_walk_base[slot] == 0u || g_slot_walk_n[slot] == 0u) return 0u;
    if (g_slot_walk_n[slot] == 6u && dir >= 0 && dir < 6) {
        return static_cast<u16>(g_slot_walk_base[slot] + static_cast<u16>(dir));
    }
    return g_slot_walk_base[slot];
}

s32 movex_slot_walk_dir(s32 slot, s32 anim_file) {
    if (slot < 0 || slot >= MAX_SLOTS || g_slot_walk_base[slot] == 0u || g_slot_walk_n[slot] == 0u) return -1;
    const s32 rel = anim_file - static_cast<s32>(g_slot_walk_base[slot]);
    if (rel >= 0 && rel < static_cast<s32>(g_slot_walk_n[slot])) {
        return (g_slot_walk_n[slot] == 6u) ? rel : 0;
    }
    return -1;
}

u16 movex_slot_run(s32 slot) {
    return (slot >= 0 && slot < MAX_SLOTS) ? g_slot_run[slot] : 0u;
}

}  // namespace native
