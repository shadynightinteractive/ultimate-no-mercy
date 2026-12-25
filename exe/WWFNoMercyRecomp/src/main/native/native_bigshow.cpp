// native_bigshow.cpp -- native Story Mode Big Show / removed-wrestler table remapper and
// Story Mode Royal Rumble entrant builder migrated from mod/src/bigshow.c and hooks_recomp.c:
//   bigshow_story_rumble (func_800EE3EC): build Story Mode Royal Rumble entrant list
//
// Registered in tools/lift/native_overrides.json ("tier": "native").
// Groups: removed-wrestler and stand-in lookups, the Story Mode table remapper with its undo log, the
// Big Show record/moveset swap over Benoit's roster box (per-frame and around save packing), and the
// mod-facing exports plus native:: entry points.
#include <atomic>
#include <cstdio>
#include <cstdint>
#include <string>
#include <vector>
#include "librecomp/helpers.hpp"
#include "native_direct_call.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "nm_globals.h"
#include "librecomp/overlays.hpp"
#include "lifted_overrides.h"
#include "native_roster.h"

int arcade_removed_count_native();
uint16_t arcade_removed_get_native(int i);
void arcade_removal_text_native(const char* text);
const std::vector<uint16_t>& arcade_defaults_fallback_pool_native();
const std::vector<uint16_t>& arcade_defaults_run_in_pool_native();

bool native_roster_is_shared();
u32 native_roster_base_tab_addr();
u32 native_roster_pages_built_addr();
u32 native_roster_bs_on_addr();

namespace {

constexpr u32 RDRAM_MIN      = nm::consts::Memory::kRdramMin;
constexpr u32 RDRAM_MAX      = nm::consts::Memory::kReadableEnd;

constexpr u32 ST_CAST        = nm::addr::story_cast_parts;
constexpr u32 ST_CAST_N      = 666u;
constexpr u32 ST_RIVALS      = nm::addr::belt_challenger_casts;
constexpr u32 ST_RUMBLES     = nm::addr::st_rumbles;
constexpr u32 ST_POOLS       = nm::addr::story_free_pick_pools;
constexpr u32 ST_POOLS_N     = 5u;
constexpr u32 UNDO_MAX       = 1024u;

constexpr u16 ID_BENOIT      = 0x0201u;
constexpr u16 ID_BENOIT_NEW  = 0x0205u;
constexpr u16 ID_RICHARDS    = 0x0005u;
constexpr u16 ID_SHAMROCK    = 0x0308u;
constexpr s32 ORD_BENOIT     = 14;
constexpr s32 N_PAGES        = 12;
constexpr u32 PAGE_STRIDE    = 0x38u;
constexpr u32 PAGE_COUNT     = 0x24u;

constexpr u32 REC_SIZE        = 0x4Eu;
constexpr u32 MOVES_SIZE      = 0xD8u;
constexpr u32 LOOK_SIZE       = 0x26u;
constexpr u32 REC_HEIGHT      = 0x4Au;
constexpr u32 REC_MUSIC       = 0x4Bu;
constexpr u16 BS_WEIGHT       = 500u;
constexpr u8  BS_HEIGHT       = 28u;
constexpr u8  MUSIC_BIG_SHOW  = 2u;
constexpr u8  VIDEO_BIG_SHOW  = 5u;
constexpr char kBigShowName[] = "BIG SHOW";

struct BigShowShare {
    u32 bs_on_addr;
    u32 dbg_bs_story_addr;
    u32 bs_look_addr;
    u32 benoit_rec_addr;
    u32 benoit_moves_addr;
    u32 have_rec_addr;
    u32 have_moves_addr;
    u32 benoit_ver_addr;
    u32 dbg_bs_applied_addr;
    u32 dbg_bs_restored_addr;
    u32 dbg_bs_packs_addr;
    u32 dbg_bs_pack_calls_addr;
    u32 fn_roster_bs_name;
    u32 fn_roster_bs_apply;
    u32 fn_roster_bs_moveset;
};

BigShowShare g_share{};
std::atomic<bool> g_shared{false};

u32 g_swap_at = 0;
s32 g_swap_size = 0;
u8  g_swap_keep[MOVES_SIZE]{};

struct UndoEntry {
    u32 at;
    u16 was;
    u16 now;
};

UndoEntry g_undo[UNDO_MAX]{};
s32 g_n_undo = 0;
s32 g_cur_mode = 1;
u32 g_sum_left = 0;
s32 g_left_mode = -1;
u16 g_rm_said[8]{};
bool g_rm_summary_said = false;

// True when the address lies inside the emulated game RAM window.
inline bool is_game_ptr(u32 a) { return a >= RDRAM_MIN && a < RDRAM_MAX; }
// True when the pointer lies inside the overlay address window that holds the story lists.
inline bool is_ovl_ptr(u32 p) { return p >= 0x800D0000u && p < 0x80110000u; }

// Reads the Big Show toggle from this module's shared flag, falling back to the roster module's copy;
// false if neither is shared.
inline bool bs_is_on() {
    if (g_shared.load(std::memory_order_acquire) && is_game_ptr(g_share.bs_on_addr)) {
        return nm::ref<u32>(g_share.bs_on_addr) != 0u;
    }
    if (native_roster_is_shared()) {
        const u32 a = native_roster_bs_on_addr();
        if (is_game_ptr(a)) return nm::ref<u32>(a) != 0u;
    }
    return false;
}

// True when the wrestler id is on the arcade removed list.
inline bool id_is_removed(u32 id) {
    const int n = arcade_removed_count_native();
    if (n <= 0) return false;
    for (int k = 0; k < n; k++) {
        if (arcade_removed_get_native(k) == static_cast<u16>(id)) return true;
    }
    return false;
}

// True when a roster box should be treated as removed: its id is on the list, or it is Benoit's box
// with Big Show off and the replacement id 0x0205 is removed.
inline bool box_is_removed(u16 id, s32 ord) {
    if (arcade_removed_count_native() <= 0) return false;
    if (id_is_removed(id)) return true;
    return (ord == ORD_BENOIT && !bs_is_on()) ? id_is_removed(ID_BENOIT_NEW) : false;
}

// Current story remap mode as bits: 1 always, 2 when Big Show is on, 4 when any wrestler is removed.
inline s32 story_mode_native() {
    return (bs_is_on() ? 2 : 0) | 1 | (arcade_removed_count_native() > 0 ? 4 : 0);
}

// Maps one story cast id for the given mode. With Big Show on, Richards' id becomes Benoit's and
// Benoit's becomes 0x0205 (or Shamrock's when bit 1 is clear); with both bits clear Benoit's becomes
// Shamrock's.
inline u16 story_map_native(u16 id, s32 mode) {
    if (mode & 2) {
        if (id == ID_RICHARDS) return ID_BENOIT;
        if (id == ID_BENOIT) return (mode & 1) ? ID_BENOIT_NEW : ID_SHAMROCK;
    } else if (!(mode & 1) && id == ID_BENOIT) {
        return ID_SHAMROCK;
    }
    return id;
}

// The id that currently stands in for Benoit's original id in the story tables.
inline u32 bigshow_stand_in_native() {
    return static_cast<u32>(story_map_native(ID_BENOIT, story_mode_native()));
}

// Rewrites one 16-bit story-table entry through story_map_native (top four flag bits kept) and records
// the change in the undo log.
inline void remap_entry(u32 at) {
    const u16 v = nm::ref<u16>(at);
    const u16 w = static_cast<u16>((v & 0xF000u) | story_map_native(static_cast<u16>(v & 0x0FFFu), g_cur_mode));
    if (w == v || g_n_undo >= static_cast<s32>(UNDO_MAX)) return;
    nm::ref<u16>(at) = w;
    g_undo[g_n_undo].at = at;
    g_undo[g_n_undo].was = v;
    g_undo[g_n_undo].now = w;
    g_n_undo++;
}

// Picks the nth stand-in for a wrestler: finds his box on the built roster pages, then walks the boxes
// after it (wrapping through all 12 pages), skipping empty, same-ordinal, out-of-range and removed
// boxes. Returns the stand-in id, or 0 if none.
u16 roster_stand_in_from_pool(u32 id, s32 nth, const std::vector<uint16_t>& pool) {
    const u16 self = static_cast<u16>(id & 0x0FFFu);
    for (uint16_t c : pool) {
        if (!c || c == self || id_is_removed(c)) continue;
        if (nth-- == 0) return c;
    }
    return 0u;
}

u16 roster_stand_in_native(u32 id, s32 nth) {
    // 1. Total-conversion defaults.json fallback_cast pool (if configured).
    const auto& fb = arcade_defaults_fallback_pool_native();
    if (!fb.empty()) {
        if (const u16 picked = roster_stand_in_from_pool(id, nth, fb)) return picked;
    }
    if (!native_roster_is_shared()) return 0u;
    const u32 pb_addr = native_roster_pages_built_addr();
    const u32 base_addr = native_roster_base_tab_addr();
    if (!is_game_ptr(pb_addr) || !is_game_ptr(base_addr)) return 0u;
    if (nm::ref<u32>(pb_addr) == 0u) return 0u;
    s32 o = native::roster_id_to_ord(id);
    if (id == ID_BENOIT_NEW) o = ORD_BENOIT;
    // Locate the page and box that hold this wrestler's roster ordinal.
    s32 p0 = -1;
    s32 b0 = 0;
    for (s32 p = 0; p < N_PAGES && p0 < 0; p++) {
        const u32 pg = base_addr + static_cast<u32>(p) * PAGE_STRIDE;
        const s32 cnt = static_cast<s32>(static_cast<u16>(nm::ref<u16>(pg + PAGE_COUNT)));
        for (s32 i = 0; i < cnt && i < 9; i++) {
            if (static_cast<s32>(static_cast<u16>(nm::ref<u16>(pg + 4u * static_cast<u32>(i) + 2u))) == o) {
                p0 = p;
                b0 = i;
                break;
            }
        }
    }
    if (p0 < 0) {
        p0 = 0;
        b0 = -1;
    }
    // Walk forward from the box after his, page by page: pass 0 prefers stock boxes (co <= 64),
    // pass 1 allows folder/total-conversion boxes (co > 64) when all stock boxes are removed.
    for (int pass = 0; pass < 2; pass++) {
        s32 rem = nth;
        for (s32 s = 0; s < N_PAGES; s++) {
            const u32 pg = base_addr + static_cast<u32>((p0 + s) % N_PAGES) * PAGE_STRIDE;
            s32 n = static_cast<s32>(static_cast<u16>(nm::ref<u16>(pg + PAGE_COUNT)));
            if (n > 9) n = 9;
            for (s32 j = 0; j < n; j++) {
                const s32 i = (s == 0) ? ((b0 + 1 + j) % n) : j;
                const u16 c = nm::ref<u16>(pg + 4u * static_cast<u32>(i));
                const s32 co = static_cast<s32>(static_cast<u16>(nm::ref<u16>(pg + 4u * static_cast<u32>(i) + 2u)));
                if (!c || co == o || co <= 0 || (pass == 0 && co > 64) || box_is_removed(c, co)) continue;
                if (rem-- == 0) return c;
            }
        }
    }
    return 0u;
}

// If the entry at `at` names a removed wrestler, replaces him with a stand-in not already present in
// the same group (n entries at `group`), logs the undo and announces the first swap for each removed
// id. Returns 1 if the entry changed.
s32 rm_put_entry(u32 at, u32 group, u32 n, bool use_run_in_pool = false) {
    const u16 v = nm::ref<u16>(at);
    const u16 id = static_cast<u16>(v & 0x0FFFu);
    if ((v & 0x8000u) || !id || !id_is_removed(id) || g_n_undo >= static_cast<s32>(UNDO_MAX)) return 0;
    u16 s = 0u;
    const auto& rpool = arcade_defaults_run_in_pool_native();
    auto pick_nth = [&](s32 nth) -> u16 {
        if (use_run_in_pool && !rpool.empty()) {
            const u16 c = roster_stand_in_from_pool(id, nth, rpool);
            if (c) return c;
        }
        return roster_stand_in_native(id, nth);
    };
    // Try successive stand-ins until one is not already cast in this group.
    for (s32 nth = 0; nth < 16 && !s; nth++) {
        const u16 c = pick_nth(nth);
        if (!c) break;
        bool there = false;
        for (u32 i = 0; i < n; i++) {
            if ((static_cast<u16>(nm::ref<u16>(group + 2u * i)) & 0x0FFFu) == c) {
                there = true;
                break;
            }
        }
        if (!there) s = c;
    }
    if (!s) s = pick_nth(0);
    if (!s) return 0;
    const u16 w = static_cast<u16>((v & 0xF000u) | s);
    nm::ref<u16>(at) = w;
    g_undo[g_n_undo].at = at;
    g_undo[g_n_undo].was = v;
    g_undo[g_n_undo].now = w;
    g_n_undo++;
    // Report the substitution once per removed wrestler (up to eight are remembered).
    for (int k = 0; k < 8; k++) {
        if (g_rm_said[k] == id) break;
        if (!g_rm_said[k]) {
            g_rm_said[k] = id;
            char buf[200];
            snprintf(buf, sizeof buf,
                     "Story Mode: @%04X is removed: his parts in the game's own stories go to stand-ins (first @%04X)",
                     unsigned(id), unsigned(s));
            arcade_removal_text_native(buf);
            break;
        }
    }
    return 1;
}

// Gives every removed wrestler's place a stand-in across the story cast table, both Rumble lists, the
// free-pick pools and the belt challenger trios, then reports the total once.
void rm_story_tables_native(void) {
    s32 n = 0;
    for (u32 i = 0; i < ST_CAST_N; i++) {
        for (u32 k = 0; k < 5u; k++) {
            n += rm_put_entry(ST_CAST + i * 12u + k * 2u, ST_CAST + i * 12u, 5u);
        }
    }
    for (u32 r = 0; r < 2u; r++) {
        const u32 list = nm::ref<u32>(ST_RUMBLES + 4u * r);
        const u32 m = nm::ref<u8>(ST_RUMBLES + 8u + r);
        if (!is_ovl_ptr(list)) continue;
        for (u32 i = 1; i < m; i++) {
            if (nm::ref<u16>(list + 2u * i) != 0x8002u) {
                n += rm_put_entry(list + 2u * i, list, m);
            }
        }
    }
    for (u32 p = 0; p < ST_POOLS_N; p++) {
        const u32 list = nm::ref<u32>(ST_POOLS + 4u * p);
        if (!is_ovl_ptr(list)) continue;
        u32 m = 0;
        while (m < 64u && nm::ref<u16>(list + 2u * m) != 0u) m++;
        for (u32 i = 0; i < m; i++) {
            n += rm_put_entry(list + 2u * i, list, m, true);
        }
    }
    for (u32 i = 0; i < 8u * 3u; i++) {
        n += rm_put_entry(ST_RIVALS + 2u * i, ST_RIVALS + 2u * (i - (i % 3u)), 3u);
    }
    if (!g_rm_summary_said) {
        g_rm_summary_said = true;
        char buf[128];
        snprintf(buf, sizeof buf, "Story Mode's tables: %d places of removed men given to stand-ins", int(n));
        arcade_removal_text_native(buf);
    }
}

// Rolling hash of the story cast and belt challenger tables, used to tell whether they still carry
// this module's edits.
u32 tables_sum_native() {
    u32 h = 0;
    for (u32 i = 0; i < ST_CAST_N * 12u; i += 4u) h = h * 31u + static_cast<u32>(nm::ref<u32>(ST_CAST + i));
    for (u32 i = 0; i < 8u * 3u * 2u; i += 4u) h = h * 31u + static_cast<u32>(nm::ref<u32>(ST_RIVALS + i));
    return h;
}

// Brings the story tables in line with the current remap mode: does nothing if our edits are intact
// and the mode is unchanged, otherwise undoes the old edits (when still ours) and applies the new
// mapping.
void story_tables_impl(void) {
    const s32 mode = story_mode_native();
    const u32 h = tables_sum_native();
    const bool ours = (g_left_mode >= 0 && h == g_sum_left);
    if (ours && mode == g_left_mode) return;
    // Tables still hold our last edits but the mode changed: roll them back in reverse order.
    if (ours) {
        for (s32 i = g_n_undo - 1; i >= 0; i--) {
            if (nm::ref<u16>(g_undo[i].at) == g_undo[i].now) {
                nm::ref<u16>(g_undo[i].at) = g_undo[i].was;
            }
        }
    }
    g_n_undo = 0;
    g_cur_mode = mode;
    // Mode 1 is the game's own cast; any other mode remaps the cast, Rumble lists, pools and
    // challenger tables.
    if (mode != 1) {
        for (u32 i = 0; i < ST_CAST_N; i++) {
            for (u32 k = 0; k < 5u; k++) {
                const u32 at = ST_CAST + i * 12u + k * 2u;
                if ((static_cast<u16>(nm::ref<u16>(at)) & 0x8000u) == 0u) remap_entry(at);
            }
        }
        for (u32 r = 0; r < 2u; r++) {
            const u32 list = nm::ref<u32>(ST_RUMBLES + 4u * r);
            const u32 n = nm::ref<u8>(ST_RUMBLES + 8u + r);
            if (!is_ovl_ptr(list)) continue;
            for (u32 i = 1; i < n; i++) {
                if (nm::ref<u16>(list + 2u * i) != 0x8002u) remap_entry(list + 2u * i);
            }
        }
        for (u32 p = 0; p < ST_POOLS_N; p++) {
            const u32 list = nm::ref<u32>(ST_POOLS + 4u * p);
            if (!is_ovl_ptr(list)) continue;
            for (u32 i = 0; i < 64u && nm::ref<u16>(list + 2u * i) != 0u; i++) {
                remap_entry(list + 2u * i);
            }
        }
        for (u32 i = 0; i < 8u * 3u; i++) remap_entry(ST_RIVALS + 2u * i);
        if (mode & 4) rm_story_tables_native();
        if (g_shared.load(std::memory_order_acquire) && is_game_ptr(g_share.dbg_bs_story_addr)) {
            nm::ref<u32>(g_share.dbg_bs_story_addr) += 1u;
        }
    }
    // Remember the result so the next call can recognise its own work.
    g_sum_left = tables_sum_native();
    g_left_mode = mode;
}

// Copies n bytes inside game RAM.
inline void copy_bytes_rdram(u32 dst, u32 src, u32 n) {
    for (u32 i = 0; i < n; i++) nm::ref<u8>(dst + i) = nm::ref<u8>(src + i);
}

// True when two n-byte game RAM ranges are identical.
inline bool same_bytes_rdram(u32 a, u32 b, u32 n) {
    for (u32 i = 0; i < n; i++) if (nm::ref<u8>(a + i) != nm::ref<u8>(b + i)) return false;
    return true;
}

// Writes a C string into a fixed-size game RAM field, zero-padding the remainder.
inline void put_str_rdram(u32 dst, const char* s, u32 size) {
    u32 i = 0;
    for (; s[i] && i + 1u < size; i++) nm::ref<u8>(dst + i) = static_cast<u8>(s[i]);
    for (; i < size; i++) nm::ref<u8>(dst + i) = 0u;
}

// Address of costume record c (0..3) in Benoit's roster box, or 0 if the record base is not valid.
inline u32 rec_addr_native(s32 c) {
    const u32 base = static_cast<u32>(static_cast<s32>(nm::costume_records()));
    return is_game_ptr(base) ? base + static_cast<u32>((ORD_BENOIT * 4 + c) * static_cast<s32>(REC_SIZE)) : 0u;
}

// Address of the moveset for Benoit's roster box, or 0 if the moveset base is not valid.
inline u32 moves_addr_native() {
    const u32 base = static_cast<u32>(static_cast<s32>(nm::movesets()));
    return is_game_ptr(base) ? base + static_cast<u32>(ORD_BENOIT * static_cast<s32>(MOVES_SIZE)) : 0u;
}

// True when the record's name is Big Show's for costume c (the roster-supplied name if there is one,
// else the built-in "BIG SHOW").
bool is_big_show_c_native(u32 rec, s32 c) {
    const u32 name_addr = nm::view::RosterRecordView::from(rec).field_ptr<u8>(nm::field::RosterRecord::name).a;
    const u32 n = native::roster_bigshow_name(c);
    if (!n) {
        for (u32 i = 0; i < sizeof(kBigShowName); i++) {
            if (nm::ref<u8>(name_addr + i) != static_cast<u8>(kBigShowName[i])) return false;
        }
        return true;
    }
    u32 len = 0u;
    while (len < 0x14u && nm::ref<u8>(n + len) != 0u) len++;
    for (u32 i = 0; i < len; i++) {
        if (nm::ref<u8>(name_addr + i) != nm::ref<u8>(n + i)) return false;
    }
    return nm::ref<u8>(name_addr + len) == 0u;
}

// Same check for a record address alone: works out which of the four costumes it is, defaulting to
// costume 0.
bool is_big_show_native(u32 rec) {
    for (s32 c = 0; c < 4; c++) {
        if (rec == rec_addr_native(c)) return is_big_show_c_native(rec, c);
    }
    return is_big_show_c_native(rec, 0);
}

// Turns a costume record into Big Show's: name, short name, blank nickname, packed looks, weight,
// height, music and video, then the roster's own per-costume fix-up.
void build_record_native(u32 rec, s32 c) {
    const auto view = nm::view::RosterRecordView::from(rec);
    put_str_rdram(view.field_ptr<u8>(nm::field::RosterRecord::name).a, kBigShowName, 0x15u);
    put_str_rdram(view.field_ptr<u8>(nm::field::RosterRecord::short_name).a, kBigShowName, 0x0Bu);
    put_str_rdram(view.field_ptr<u8>(nm::field::RosterRecord::nickname).a, "", 0x11u);
    native::gea_pack_looks_into_record(rec, P<void>(g_share.bs_look_addr + static_cast<u32>(c) * LOOK_SIZE));
    view.weight() = static_cast<u16>(BS_WEIGHT - 100u);
    view.at<u8>(REC_HEIGHT) = BS_HEIGHT;
    view.at<u8>(REC_MUSIC) = MUSIC_BIG_SHOW;
    view.video() = VIDEO_BIG_SHOW;
    native::roster_bigshow_apply(c, rec);
}

// Per-frame Big Show swap. Stores the toggle, then converts Benoit's four costume records and moveset
// to Big Show's when on (saving the originals first) and puts the saved ones back when off.
void bigshow_frame_impl(s32 on) {
    if (!g_shared.load(std::memory_order_acquire)) return;
    nm::ref<u32>(g_share.bs_on_addr) = static_cast<u32>(on);
    const u32 m = moves_addr_native();
    if (!rec_addr_native(0) || !m) return;
    bool rebuilt = false;
    s32 have_rec = static_cast<s32>(static_cast<u32>(nm::ref<u32>(g_share.have_rec_addr)));
    u32 benoit_ver = nm::ref<u32>(g_share.benoit_ver_addr);
    // Records: save and rebuild each costume when switching on, restore the saved copy when switching
    // off.
    for (s32 c = 0; c < 4; c++) {
        const u32 r = rec_addr_native(c);
        const bool bs = is_big_show_c_native(r, c);
        const u32 br = g_share.benoit_rec_addr + static_cast<u32>(c) * REC_SIZE;
        if (on && !bs) {
            copy_bytes_rdram(br, r, REC_SIZE);
            have_rec |= (1 << c);
            benoit_ver++;
            nm::ref<u32>(g_share.have_rec_addr) = static_cast<u32>(have_rec);
            nm::ref<u32>(g_share.benoit_ver_addr) = benoit_ver;
            build_record_native(r, c);
            rebuilt = true;
        } else if (!on && bs && (have_rec & (1 << c))) {
            copy_bytes_rdram(r, br, REC_SIZE);
            nm::ref<u32>(g_share.dbg_bs_restored_addr) += 1u;
        }
    }
    // Moveset: after a rebuild, save Benoit's moves (if not already Big Show's) and copy Big Show's
    // in; when off, copy the saved moves back.
    const u32 bs_moves = native::roster_bigshow_moveset();
    const s32 have_moves = static_cast<s32>(static_cast<u32>(nm::ref<u32>(g_share.have_moves_addr)));
    if (rebuilt && is_game_ptr(bs_moves)) {
        if (!same_bytes_rdram(m, bs_moves, MOVES_SIZE)) {
            copy_bytes_rdram(g_share.benoit_moves_addr, m, MOVES_SIZE);
            nm::ref<u32>(g_share.have_moves_addr) = 1u;
            nm::ref<u32>(g_share.benoit_ver_addr) += 1u;
        }
        copy_bytes_rdram(m, bs_moves, MOVES_SIZE);
        nm::ref<u32>(g_share.dbg_bs_applied_addr) += 1u;
    } else if (!on && have_moves && is_game_ptr(bs_moves) && same_bytes_rdram(m, bs_moves, MOVES_SIZE)) {
        copy_bytes_rdram(m, g_share.benoit_moves_addr, MOVES_SIZE);
    }
}

// Called before the game packs a costume record (moves == 0) or a moveset for saving. If `src` is one
// that Big Show currently occupies, temporarily puts the saved Benoit data back and keeps the Big Show
// bytes for bigshow_pack_post_impl.
void bigshow_pack_pre_impl(s32 moves, u32 src) {
    g_swap_at = 0u;
    if (!g_shared.load(std::memory_order_acquire)) return;
    if (is_game_ptr(g_share.dbg_bs_pack_calls_addr)) {
        nm::ref<u32>(g_share.dbg_bs_pack_calls_addr) += 1u;
    }
    const u32 r0 = rec_addr_native(0);
    const u32 m = moves_addr_native();
    if (!r0 || !m) return;
    const s32 have_rec = static_cast<s32>(static_cast<u32>(nm::ref<u32>(g_share.have_rec_addr)));
    const s32 have_moves = static_cast<s32>(static_cast<u32>(nm::ref<u32>(g_share.have_moves_addr)));
    if (!moves) {
        for (s32 c = 0; c < 4; c++) {
            const u32 r = rec_addr_native(c);
            if (src != r || !(have_rec & (1 << c)) || !is_big_show_native(r)) continue;
            for (u32 i = 0; i < REC_SIZE; i++) g_swap_keep[i] = nm::ref<u8>(r + i);
            copy_bytes_rdram(r, g_share.benoit_rec_addr + static_cast<u32>(c) * REC_SIZE, REC_SIZE);
            g_swap_at = r;
            g_swap_size = static_cast<s32>(REC_SIZE);
        }
    } else if (src == m && have_moves && is_big_show_native(r0)) {
        for (u32 i = 0; i < MOVES_SIZE; i++) g_swap_keep[i] = nm::ref<u8>(m + i);
        copy_bytes_rdram(m, g_share.benoit_moves_addr, MOVES_SIZE);
        g_swap_at = m;
        g_swap_size = static_cast<s32>(MOVES_SIZE);
    }
    if (g_swap_at && is_game_ptr(g_share.dbg_bs_packs_addr)) {
        nm::ref<u32>(g_share.dbg_bs_packs_addr) += 1u;
    }
}

// Undoes bigshow_pack_pre_impl's temporary swap by writing the kept bytes back.
void bigshow_pack_post_impl() {
    if (!g_swap_at) return;
    for (s32 i = 0; i < g_swap_size; i++) nm::ref<u8>(g_swap_at + static_cast<u32>(i)) = g_swap_keep[i];
    g_swap_at = 0u;
}

// Export called by the mod with a pointer table; caches the shared addresses once the two key ones
// validate.
void bigshow_bind_impl(const u32* ptrs) {
    BigShowShare s{};
    s.bs_on_addr             = ptrs[0];
    s.dbg_bs_story_addr      = ptrs[1];
    s.bs_look_addr           = ptrs[2];
    s.benoit_rec_addr        = ptrs[3];
    s.benoit_moves_addr      = ptrs[4];
    s.have_rec_addr          = ptrs[5];
    s.have_moves_addr        = ptrs[6];
    s.benoit_ver_addr        = ptrs[7];
    s.dbg_bs_applied_addr    = ptrs[8];
    s.dbg_bs_restored_addr   = ptrs[9];
    s.dbg_bs_packs_addr      = ptrs[10];
    s.dbg_bs_pack_calls_addr = ptrs[11];
    s.fn_roster_bs_name      = ptrs[12];
    s.fn_roster_bs_apply     = ptrs[13];
    s.fn_roster_bs_moveset   = ptrs[14];
    if (!is_game_ptr(s.bs_on_addr) || !is_game_ptr(s.dbg_bs_story_addr)) return;
    g_share = s;
    g_shared.store(true, std::memory_order_release);
}

// Export wrapper: bind RDRAM, then refresh the story tables.
void bigshow_story_tables_export(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    story_tables_impl();
}

// Export wrapper: bind RDRAM, then run the per-frame swap with the toggle from argument 0.
void bigshow_frame_export(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    bigshow_frame_impl(_arg<0, s32>(rdram, ctx));
}

// Export wrapper: bind RDRAM, then run the pre-pack swap (moves flag, source address).
void bigshow_pack_pre_export(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    bigshow_pack_pre_impl(_arg<0, s32>(rdram, ctx), _arg<1, u32>(rdram, ctx));
}

// Export wrapper: bind RDRAM, then undo the pre-pack swap.
void bigshow_pack_post_export(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    lift_set_rdram(rdram);
    bigshow_pack_post_impl();
}

}  // namespace

namespace native {
void bind_bigshow_share(const unsigned int* ptrs) {
    bigshow_bind_impl(ptrs);
}
// Direct native entry for the per-frame Big Show swap.
void bigshow_frame_direct(int32_t on) {
    bigshow_frame_impl(on);
}
}  // namespace native

// Registers this module's exports with the overlay system.
void arcade_bigshow_register_exports() {
    recomp::overlays::register_base_export("recomp_arcade_bigshow_story_tables", bigshow_story_tables_export);
    recomp::overlays::register_base_export("recomp_arcade_bigshow_frame", bigshow_frame_export);
    recomp::overlays::register_base_export("recomp_arcade_bigshow_pack_pre", bigshow_pack_pre_export);
    recomp::overlays::register_base_export("recomp_arcade_bigshow_pack_post", bigshow_pack_post_export);
}

// Public wrapper around roster_stand_in_native for other native modules.
u16 native_bigshow_roster_stand_in(u32 id, s32 nth) {
    return roster_stand_in_native(id, nth);
}

namespace native {

// Public query: is the Big Show toggle on?
bool bigshow_is_on() {
    return bs_is_on();
}

// Hands out the addresses of the saved Benoit records and moveset and returns their version counter;
// returns 0 until all four records and the moveset have been saved.
u32 bigshow_benoit_direct(u32* recs_out, u32* moves_out) {
    if (!g_shared.load(std::memory_order_acquire)) return 0u;
    if (nm::ref<u32>(g_share.have_rec_addr) != 0xFu || nm::ref<u32>(g_share.have_moves_addr) == 0u) return 0u;
    if (recs_out) *recs_out = g_share.benoit_rec_addr;
    if (moves_out) *moves_out = g_share.benoit_moves_addr;
    return nm::ref<u32>(g_share.benoit_ver_addr);
}

// Direct native entry: refresh the story tables.
void bigshow_story_tables(void) {
    story_tables_impl();
}

// Direct native entry: pre-pack swap.
void bigshow_pack_pre(s32 moves, u32 src) {
    bigshow_pack_pre_impl(moves, src);
}

// Direct native entry: post-pack restore.
void bigshow_pack_post() {
    bigshow_pack_post_impl();
}

// func_800EE3EC replacement: builds the Story Mode Royal Rumble entrant list `list` into the match
// slots and returns the entrant count. Slot 0 gets the story lead; the champion's entry is replaced by
// the current Benoit stand-in, 0x8002 brings in the partner, and a later entry equal to the story
// participant becomes id 0x0204.
u32 bigshow_story_rumble(s32 list) {
    story_tables_impl();
    const u32 entrants = nm::ref<u32>(ST_RUMBLES + 4u * static_cast<u32>(list));
    const s32 n = static_cast<s32>(static_cast<u8>(nm::ref<u8>(ST_RUMBLES + 8u + static_cast<u32>(list))));
    const u32 node = static_cast<u32>(static_cast<s32>(nm::story_node_now()));
    native::ama_put_story_cast_in_slot(0, 0x8000u, 1, static_cast<u32>(static_cast<u8>(nm::ref<u8>(node + 0xBu))), 0u);
    bool partner_in = false;
    for (s32 i = 1; i < n; i++) {
        const u16 e = nm::ref<u16>(entrants + 2u * static_cast<u32>(i));
        const u32 id = e & 0x0FFFu;
        u32 who = 0u;
        if (id == nm::story_champion()) {
            who = bigshow_stand_in_native();
        } else if (partner_in && id == nm::story_participant()) {
            who = 0x0204u;
        } else if (e == 0x8002u) {
            who = 0x8002u;
            partner_in = true;
        } else {
            who = e & 0x3FFFu;
        }
        native::ama_put_story_cast_in_slot(i, who, 0, static_cast<u32>(e) >> 14, 0u);
    }
    return static_cast<u32>(n);
}

}  // namespace native
