// native_arena_rt.cpp -- native runtime for arena data blocks, walls/stage/close-scene selection,
// RAW IS WAR fist screen animation, two-level ARENA select page, and ring collision QA.
// Migrated from mod/src/arena.c, mod/src/arena_ring.c, and mod/src/arena_entrance.c.
//
// All generated ROM/arena data tables stay in nomercy_arcade.nrm and are read directly from RDRAM
// through pointers shared once via recomp_arcade_arena_rt_share. Zero ROM data embedded here.
#include <atomic>
#include <cstdint>
#include <vector>
#include "librecomp/helpers.hpp"
#include "librecomp/overlays.hpp"
#include "lifted_overrides.h"
#include "native_belts.h"
#include "../arcade_hd_overlay.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_globals.h"
#include "nm_views.h"

int32_t arcade_choice_count_native();
int32_t arcade_choice_there_native(int32_t a);
int32_t arcade_choice_venue_native(int32_t a);
int32_t arcade_choice_plays_as_native(int32_t a);
int32_t arcade_choice_label_native(int32_t a);
int32_t arcade_choice_game_native(int32_t a);
int32_t arcade_choice_preview_native(int32_t a);
void arcade_choice_choose_native(int32_t a);
int32_t arcade_choice_picked_native();
int32_t arcade_choice_current_native(uint8_t venue_byte);
void arcade_choice_frame_native(uint8_t* rdram);
bool arcade_choice_has_backdrop_native(int32_t a);
uint32_t arcade_choice_backdrop_file0_native();
int32_t arcade_arena_group_count_native();
uint32_t arcade_arena_group_label_file_native(int32_t group_idx);
std::vector<int32_t> arcade_arena_group_members_native(int32_t group_idx, const std::vector<int32_t>& playable_all);
int32_t arcade_arena_group_find_for_choice_native(int32_t choice, const std::vector<int32_t>& playable_all);
bool arcade_arena_is_favorites_group_native(int32_t group_idx);
bool arcade_arena_is_favorite_native(int32_t choice);
bool arcade_arena_toggle_favorite_native(int32_t choice);

void native_arena_walls_told(u32 table);
u32 native_arena_wall_in_play(s32 which);
void native_arena_build_told(u32 table);
u32 native_ringstage_take(u32 maps, s32 venue, s32 arcade);

namespace {

constexpr u32 RDRAM_MIN         = nm::consts::Memory::kRdramMin;
constexpr u32 RDRAM_MAX         = nm::consts::Memory::kReadableEnd;

constexpr u32 G_LISTS           = 0x80050000u;
constexpr u32 O_TRUSS_PAL       = 0x78Cu;
constexpr u32 BLOCK_SIZE        = 0x2890u;
constexpr u32 F1500             = 0x44BB8000u;
constexpr u32 LOOK_N            = 32u;

// Arena data block offsets (arena_ring.c, arena_entrance.c, arena.c)
constexpr u32 O_RING_A          = 0x040u;
constexpr u32 O_FLOOR           = 0x064u;
constexpr u32 O_BARRICADE       = 0x070u;
constexpr u32 O_BARR_PAL        = 0x084u;
constexpr u32 O_CORNER          = 0x0A0u;
constexpr u32 O_STANDS          = 0x0F8u;
constexpr u32 O_STANDS_PAL      = 0x118u;
constexpr u32 O_UPPER           = 0x160u;
constexpr u32 O_UPPER_PAL       = 0x188u;
constexpr u32 O_UPPER_N         = 0x1B0u;
constexpr u32 O_G1              = 0x1BCu;
constexpr u32 O_G1_PALS         = 0x1D4u;
constexpr u32 O_G2              = 0x1DCu;
constexpr u32 O_G2_PALS         = 0x218u;
constexpr u32 O_G3              = 0x220u;
constexpr u32 O_G3_PALS         = 0x2A4u;
constexpr u32 O_G4              = 0x2ACu;
constexpr u32 O_G4_PALS         = 0x330u;
constexpr u32 O_CLOSE_PLACE     = 0x690u;
constexpr u32 O_TRUSS           = 0x780u;
constexpr u32 O_APRON           = 0x7B4u;
constexpr u32 O_APRON_CAGE      = 0x7C4u;
constexpr u32 O_APRON_PAL       = 0x7D4u;
constexpr u32 O_CLOSE_MESH_A    = 0x2280u;
constexpr u32 O_CLOSE_MESH_B    = 0x22BCu;
constexpr u32 O_CLOSE_PAL       = 0x22F8u;
constexpr u32 O_CLOSE_N         = 0x2334u;
constexpr u32 O_CLOSE_EXTRA     = 0x2354u;
constexpr u32 O_CLOSE_EXTRA_PAL = 0x2390u;
constexpr u32 O_CLOSE_EXTRA_N   = 0x23CCu;
constexpr u32 O_CLOSE_EXTRA_OFF = 0x23ECu;
constexpr u32 O_ROPE_SET        = 0x2854u;
constexpr u32 O_ROPE_R          = 0x2860u;

// Versus ARENA page (ovl_c screen 5)
constexpr u32 kMenuRowDefStride      = 0x16u;
constexpr s32 PG_ROWS_N              = 10;
constexpr u16 GAME_LABEL0            = 0x462Bu;
constexpr u16 GAME_BACKDROP_WM       = 0x47A5u;
constexpr u32 FOLDER_LABEL_FILE0       = 0x7000u;
constexpr u32 CAT_LABEL_FILE0          = 0x70E9u;
constexpr s32 ARENA_CATS_MAX           = 9;
constexpr u32 FOLDER_PREVIEW_FILE0     = 0x7100u;
constexpr u32 LEGACY_FOLDER_MAX        = 233u;
constexpr u32 WIDE_FOLDER_LABEL_FILE0  = 0x10000u;
constexpr u32 WIDE_FOLDER_PREVIEW_FILE0 = 0x12000u;

constexpr u16 BTN_A     = 0x8000u;
constexpr u16 BTN_B     = 0x4000u;
constexpr u16 BTN_Z     = 0x2000u;
constexpr u16 BTN_START = 0x1000u;
constexpr u16 BTN_DU    = 0x0800u;
constexpr u16 BTN_DD    = 0x0400u;
constexpr u16 BTN_L     = 0x0020u;
constexpr u16 BTN_R     = 0x0010u;

constexpr u32 kGameZoneFix[8] = {
    nm::addr::arena_zone_fix0_default, nm::addr::arena_zone_fix1_default, nm::addr::arena_zone_fix2_default, nm::addr::arena_zone_fix3_default,
    nm::addr::arena_zone_fix4_default, nm::addr::arena_zone_fix5_default, nm::addr::arena_zone_fix6_default, nm::addr::arena_zone_fix7_default
};

constexpr struct { u16 o; u8 size; } kCloseEntries[] = {
    { 0x2280, 4 }, { 0x22BC, 4 }, { 0x22F8, 4 }, { 0x2334, 2 }, { 0x2354, 4 }, { 0x2390, 4 }, { 0x23CC, 2 },
    { 0x24A0, 4 }, { 0x24DC, 4 }, { 0x2518, 2 }, { 0x2538, 4 }, { 0x2574, 4 }, { 0x25B0, 2 }, { 0x2684, 4 },
    { 0x26C0, 4 }, { 0x26FC, 4 }, { 0x2738, 2 }, { 0x2758, 4 }, { 0x2790, 4 }, { 0x27CC, 2 }, { 0x27EC, 4 }, { 0x2828, 1 }
};

struct ArenaRtShare {
    u32 arena_lists_addr;
    u32 arena_close_addr;
    u32 arena_set_mesh_addr;
    u32 arena_set_pal_addr;
    u32 arena_set_z_addr;
    u32 arena_set_n_addr;
    u32 arena_set_built_addr;
    u32 arena_no_table_addr;
    u32 arena_set_parts_addr;
    u32 arena_zone_q_addr;
    u32 arena_floor_zones_addr;
    u32 arena_zone_look_addr;
    u32 look_list_addr;
    u32 arena_zone_top_addr;
    u32 arena_zone_t28_addr;
    u32 arena_zone_t30_addr;
    u32 arena_zone_aisle_addr;
    u32 arena_zone_plane_addr;
    u32 arena_rec_top_addr;
    u32 arena_brk_at_addr;
    u32 arena_brk_val_addr;
    u32 arena_brk_zone_addr;
    u32 brk_dummy_addr;
    u32 arena_zone_fix_addr;
    u32 dbg_arena_builds_addr;
    u32 arena_font_tab_addr;
    u32 arena_close_tab_addr;
    u32 arena_table_addr;
    u32 arena_fx_tab_addr;
    u32 arena_vs_ptrs_addr;
    u32 arena_vs_a_addr;
    u32 arena_vs_b_addr;
    u32 arena_arrive_addr;
    u32 walls_vars_addr;
    u32 build_vars_addr;
    u32 ringstage_maps_addr;
    u32 xfont10_addr;
    u32 xclose30_addr;
    u32 xvs_ptr10_addr;
    u32 xvs_own_addr;
    u32 xvs_a70_addr;
    u32 xvs_b70_addr;
    u32 xblock_addr;
    u32 gclose5_addr;
    u32 xarena_n;
    u32 xarena_base;
    u32 xarena_page_order_addr;
    u32 xarena_truss_pal_addr;
    u32 xarena_label_file_addr;
    u32 xarena_preview_file_addr;
    u32 xarena_backdrop_file_addr;
    u32 xraw_set_mesh_addr;
    u32 xraw_set_pal_addr;
    u32 xraw_set_n;
    u32 xraw_fist_l;
    u32 xraw_fist_r;
    u32 xraw_fist_tex_addr;
    u32 xraw_fist_pal_addr;
    u32 xstage_n_count;
    u32 xstage_mesh_addr;
    u32 xstage_pal_addr;
    u32 xstage_n_addr;
    u32 xstage5_close_mesh_addr;
    u32 xstage5_close_pal_addr;
    u32 xstage5_close_n;
    u32 xarena_font_addr;
    u32 xarena_close_bytes_addr;
    u32 xtable_block_addr;
    u32 xfx_tab_addr;
    u32 xvs_struct_addr;
    u32 xvs_rows_a_addr;
    u32 xvs_rows_b_addr;
    u32 xwalls_n;
    u32 xwalls_addr;
    // arena_ring.c
    u32 xring_n;
    u32 xring_logo_addr;
    u32 xring_apron_mesh_addr;
    u32 xring_apron_mesh_cage_addr;
    u32 xring_apron_pal_addr;
    u32 xring_floor_mesh_addr;
    u32 xring_floor_pal_addr;
    u32 xring_barricade_mesh_addr;
    u32 xring_barricade_pal_addr;
    u32 xring_corner_mesh_addr;
    u32 xring_corner_pal_addr;
    u32 xring_stands_mesh_addr;
    u32 xring_stands_pal_a_addr;
    u32 xring_g1_mesh_addr;
    u32 xring_g1_pal_a_addr;
    u32 xring_g1_pal_b_addr;
    u32 xring_g2_mesh_addr;
    u32 xring_g2_pal_a_addr;
    u32 xring_g2_pal_b_addr;
    u32 xring_g3_mesh_addr;
    u32 xring_g3_pal_a_addr;
    u32 xring_g3_pal_b_addr;
    u32 xring_g4_mesh_addr;
    u32 xring_g4_pal_a_addr;
    u32 xring_g4_pal_b_addr;
    u32 xring_upper_mesh_addr;
    u32 xring_upper_pal_addr;
    u32 xring_truss_mesh_addr;
    u32 xring_rope_rgb_addr;
    u32 xring_table_addr;
    u32 xring_set_n_addr;
    u32 xring_set_mesh_addr;
    u32 xring_set_pal_addr;
    u32 xring_set_stride;
    // arena_entrance.c
    u32 xclose_mesh_addr;
    u32 xclose_pal_addr;
    u32 xclose_n_addr;
    u32 xclose_place_addr;
    u32 xclose_stride;
    // stock preview table
    u32 game_preview0_addr;
};

ArenaRtShare g_share{};
std::atomic<bool> g_shared{false};

// Native runtime state (previously static in arena.c)
bool g_build_told = false;
bool g_xtabs_made = false;
bool g_gclose5_made = false;
s32 g_tabs_last_a = -2;
s32 g_tabs_last_cnt = -1;
u8 g_xblock_made[64]{};
s8 g_fist_was[2] = { -1, -1 };

// Two-level ARENA page state (native dynamic vectors — no 256-arena or 9-category cap)
std::vector<s32> g_pg_all;
s32 g_pg_all_n = 0;
std::vector<s32> g_pg_cats;
std::vector<s32> g_pg_cat_preview;
s32 g_pg_cat_n = 0;
s32 g_pg_cat_cur = 0;
std::vector<s32> g_pg_list;
s32 g_pg_n = 0;
s32 g_pg_top = 0;
s32 g_pg_in = 0;
s32 g_pg_cur_prev = 0;
s32 g_pg_level = 0;
s32 g_pg_cat = 0;
s32 g_pg_confirm = -1;
s32 g_pg_memory = -1;
s32 g_pg_enter_pending = 0;
s32 g_pg_back_pending = 0;
s32 g_pg_fav_pending = 0;
s32 g_pg_keep_arena = 0;
u16 g_pg_held[4]{};
bool g_pg_row_tables_active = false;
s32 g_pg_row_label_files[PG_ROWS_N]{};
s32 g_pg_row_preview_files[PG_ROWS_N][6]{};
s32 g_pg_row_choice[PG_ROWS_N]{};

// True if p lies in the guest RAM range.
inline bool is_game_ptr(u32 p) { return p >= RDRAM_MIN && p < RDRAM_MAX; }

// Index of the arena choice currently in effect for the match venue byte.
inline s32 arena_current_native() {
    return arcade_choice_current_native(nm::match_venue());
}

// Tells the arena build code where its shared variables live, once, after the share table has arrived.
inline void ensure_build_told() {
    if (!g_build_told && g_shared.load(std::memory_order_acquire)) {
        native_arena_build_told(g_share.build_vars_addr);
        g_build_told = true;
    }
}

// Copies `count` 16-bit words from guest address src_addr into the block at dst_b + off.
void copy_hwords(u32 dst_b, u32 off, u32 src_addr, s32 count) {
    const P<u16> dst = nm::ptr<u16>(dst_b + off);
    const P<u16> src = nm::ptr<u16>(src_addr);
    for (s32 i = 0; i < count; i++) {
        dst[i] = src[i];
    }
}

// Fills the ring part of arena data block b for added arena k from the shared ring tables: ring logo,
// apron, floor, barricade, corner posts, stands, the four crowd groups, truss, upper tier and rope colours.
void arena_ring_fill_native(u32 b, s32 k) {
    if (k < 0 || static_cast<u32>(k) >= g_share.xring_n) return;
    const u32 ku = static_cast<u32>(k);
    const u32 logo = g_share.xring_logo_addr + 6u * ku;
    nm::ref<u16>(b + O_RING_A) = nm::ref<u16>(logo);
    nm::ref<u16>(b + O_RING_A + 4u) = nm::ref<u16>(logo + 2u);
    nm::ref<u16>(b + O_RING_A + 8u) = nm::ref<u16>(logo + 4u);
    copy_hwords(b, O_APRON, g_share.xring_apron_mesh_addr + 16u * ku, 8);
    copy_hwords(b, O_APRON_CAGE, g_share.xring_apron_mesh_cage_addr + 16u * ku, 8);
    copy_hwords(b, O_FLOOR, g_share.xring_floor_mesh_addr + 8u * ku, 4);
    copy_hwords(b, O_FLOOR + 8u, g_share.xring_floor_pal_addr + 4u * ku, 2);
    copy_hwords(b, O_BARRICADE, g_share.xring_barricade_mesh_addr + 20u * ku, 10);
    copy_hwords(b, O_BARR_PAL, g_share.xring_barricade_pal_addr + 20u * ku, 10);
    copy_hwords(b, O_CORNER, g_share.xring_corner_mesh_addr + 12u * ku, 3);
    copy_hwords(b, O_CORNER + 8u, g_share.xring_corner_mesh_addr + 12u * ku + 6u, 3);
    copy_hwords(b, O_CORNER + 0x10u, g_share.xring_corner_pal_addr + 6u * ku, 3);
    copy_hwords(b, O_STANDS, g_share.xring_stands_mesh_addr + 30u * ku, 15);
    copy_hwords(b, O_STANDS_PAL, g_share.xring_stands_pal_a_addr + 30u * ku, 15);
    copy_hwords(b, O_G1, g_share.xring_g1_mesh_addr + 6u * ku, 3);
    nm::ref<u32>(b + O_G1_PALS) = g_share.xring_g1_pal_a_addr + 6u * ku;
    nm::ref<u32>(b + O_G1_PALS + 4u) = g_share.xring_g1_pal_b_addr + 6u * ku;
    copy_hwords(b, O_G2, g_share.xring_g2_mesh_addr + 18u * ku, 9);
    nm::ref<u32>(b + O_G2_PALS) = g_share.xring_g2_pal_a_addr + 18u * ku;
    nm::ref<u32>(b + O_G2_PALS + 4u) = g_share.xring_g2_pal_b_addr + 18u * ku;
    copy_hwords(b, O_G3, g_share.xring_g3_mesh_addr + 44u * ku, 22);
    nm::ref<u32>(b + O_G3_PALS) = g_share.xring_g3_pal_a_addr + 44u * ku;
    nm::ref<u32>(b + O_G3_PALS + 4u) = g_share.xring_g3_pal_b_addr + 44u * ku;
    copy_hwords(b, O_G4, g_share.xring_g4_mesh_addr + 44u * ku, 22);
    nm::ref<u32>(b + O_G4_PALS) = g_share.xring_g4_pal_a_addr + 44u * ku;
    nm::ref<u32>(b + O_G4_PALS + 4u) = g_share.xring_g4_pal_b_addr + 44u * ku;
    copy_hwords(b, O_TRUSS, g_share.xring_truss_mesh_addr + 10u * ku, 5);
    // These per-variation slots all point at the same data for an added arena.
    for (u32 v = 0; v < 10u; v++) {
        nm::ref<u32>(b + O_APRON_PAL + 4u * v) = g_share.xring_apron_pal_addr + 16u * ku;
        nm::ref<u32>(b + O_UPPER + 4u * v) = g_share.xring_upper_mesh_addr + 2u * ku;
        nm::ref<u32>(b + O_UPPER_PAL + 4u * v) = g_share.xring_upper_pal_addr + 2u * ku;
        nm::ref<u8>(b + O_UPPER_N + v) = 1u;
        nm::ref<u8>(b + O_ROPE_SET + v) = 0u;
    }
    // The same rope colour is used for all three strands of each rope.
    for (u32 c = 0; c < 3u; c++) {
        for (u32 s = 0; s < 3u; s++) {
            for (u32 i = 0; i < 4u; i++) {
                const u8 val = nm::ref<u8>(g_share.xring_rope_rgb_addr + 12u * ku + 4u * c + i);
                nm::ref<u8>(b + O_ROPE_R + 12u * c + 4u * s + i) = val;
            }
        }
    }
}

// Fills the close-scene (entrance) part of block b for added arena k: all ten variation slots get
// that arena's close mesh, palette, piece count and placement.
void arena_entrance_fill_native(u32 b, s32 k) {
    if (k < 0 || static_cast<u32>(k) >= g_share.xarena_n) return;
    const u32 ku = static_cast<u32>(k);
    const u32 mesh_ptr = g_share.xclose_mesh_addr + ku * g_share.xclose_stride;
    const u32 pal_ptr = g_share.xclose_pal_addr + ku * g_share.xclose_stride;
    const u16 cn = nm::ref<u16>(g_share.xclose_n_addr + 2u * ku);
    for (u32 i = 0; i < 10u; i++) {
        nm::ref<u32>(b + O_CLOSE_MESH_A + 4u * i) = mesh_ptr;
        nm::ref<u32>(b + O_CLOSE_MESH_B + 4u * i) = mesh_ptr;
        nm::ref<u32>(b + O_CLOSE_PAL + 4u * i) = pal_ptr;
        nm::ref<u16>(b + O_CLOSE_N + 2u * i) = cn;
        for (u32 c = 0; c < 4u; c++) {
            nm::ref<u32>(b + O_CLOSE_PLACE + 16u * i + 4u * c) =
                nm::ref<u32>(g_share.xclose_place_addr + 16u * ku + 4u * c);
        }
    }
}

// Returns the data block of added arena k, filling it on first use (ring, entrance and truss palette).
u32 block_native(s32 k) {
    const u32 ku = static_cast<u32>(k);
    const u32 b = g_share.xblock_addr + ku * BLOCK_SIZE;
    if (ku < 64u && !g_xblock_made[ku]) {
        arena_ring_fill_native(b, k);
        arena_entrance_fill_native(b, k);
        const u32 truss_pal = g_share.xarena_truss_pal_addr + 10u * ku;
        for (u32 v = 0; v < 10u; v++) {
            nm::ref<u32>(b + O_TRUSS_PAL + 4u * v) = truss_pal;
        }
        g_xblock_made[ku] = 1u;
    }
    return b;
}

// Builds the per-arena lookup tables for the added arenas once (font, close-scene bytes, versus-screen
// pieces and rows, each repeated for ten variations), then points the game's table pointers at the
// current arena's copies, or back at the stock tables for a stock arena.
void arena_tabs_native() {
    if (!g_shared.load(std::memory_order_acquire)) return;
    if (!g_xtabs_made) {
        const u32 xn = g_share.xarena_n;
        for (u32 k = 0; k < xn; k++) {
            const u16 font_k = nm::ref<u16>(g_share.xarena_font_addr + 2u * k);
            const u32 vs_own_k = g_share.xvs_own_addr + 0x24u * k;
            for (u32 v = 0; v < 10u; v++) {
                nm::ref<u16>(g_share.xfont10_addr + (10u * k + v) * 2u) = font_k;
                for (u32 c = 0; c < 3u; c++) {
                    nm::ref<u8>(g_share.xclose30_addr + 30u * k + 3u * v + c) =
                        nm::ref<u8>(g_share.xarena_close_bytes_addr + 3u * k + c);
                }
                nm::ref<u32>(g_share.xvs_ptr10_addr + (10u * k + v) * 4u) = vs_own_k;
                for (u32 r = 0; r < 7u; r++) {
                    nm::ref<u32>(g_share.xvs_a70_addr + (70u * k + 10u * r + v) * 4u) =
                        nm::ref<u32>(g_share.xvs_rows_a_addr + 4u * r);
                    nm::ref<u32>(g_share.xvs_b70_addr + (70u * k + 10u * r + v) * 4u) =
                        nm::ref<u32>(g_share.xvs_rows_b_addr + 4u * r);
                }
            }
            for (u32 b = 0; b < 0x24u; b++) {
                nm::ref<u8>(vs_own_k + b) = nm::ref<u8>(g_share.xvs_struct_addr + b);
            }
        }
        g_xtabs_made = true;
    }
    // Point the game's table pointers at the current arena's data (added arenas are choices 10 and up).
    const s32 a = arena_current_native();
    const s32 cnt = arcade_choice_count_native();
    const bool is_added = (a >= 10 && a < cnt);
    const u32 want_font = is_added ? (g_share.xfont10_addr + 20u * static_cast<u32>(a - 10)) : nm::addr::font_table_base;
    if (a == g_tabs_last_a && cnt == g_tabs_last_cnt &&
        static_cast<u32>(nm::ref<u32>(g_share.arena_font_tab_addr)) == want_font) {
        return;
    }
    g_tabs_last_a = a;
    g_tabs_last_cnt = cnt;
    if (is_added) {
        const u32 k = static_cast<u32>(a - 10);
        nm::ref<u32>(g_share.arena_font_tab_addr) = want_font;
        nm::ref<u32>(g_share.arena_close_tab_addr) = g_share.xclose30_addr + 30u * k;
        nm::ref<u32>(g_share.arena_fx_tab_addr) = nm::ref<u32>(g_share.xfx_tab_addr + 4u * k);
        nm::ref<u32>(g_share.arena_vs_ptrs_addr) = g_share.xvs_ptr10_addr + 40u * k;
        nm::ref<u32>(g_share.arena_vs_a_addr) = g_share.xvs_a70_addr + 280u * k;
        nm::ref<u32>(g_share.arena_vs_b_addr) = g_share.xvs_b70_addr + 280u * k;
    } else {
        nm::ref<u32>(g_share.arena_font_tab_addr) = want_font;
        nm::ref<u32>(g_share.arena_close_tab_addr) = nm::addr::arena_close_scene_table;
        nm::ref<u32>(g_share.arena_fx_tab_addr) = nm::addr::arena_effect_sets;
        nm::ref<u32>(g_share.arena_vs_ptrs_addr) = nm::addr::arena_vs_pieces;
        nm::ref<u32>(g_share.arena_vs_a_addr) = nm::addr::arena_vs_table_a;
        nm::ref<u32>(g_share.arena_vs_b_addr) = nm::addr::arena_vs_table_b;
    }
}

// Installs the wall/zone data of arena a: zone tables, fix-ups, limits and the breakable-wall link,
// then builds the de-duplicated list of zone look-ups and tells the walls code about the change.
void walls_take_native(s32 a) {
    if (a < 0 || static_cast<u32>(a) >= g_share.xwalls_n) return;
    const u32 w = nm::ref<u32>(g_share.xwalls_addr + 4u * static_cast<u32>(a));
    if (!is_game_ptr(w)) return;
    nm::ref<u32>(g_share.arena_zone_q_addr) = w;
    nm::ref<u32>(g_share.arena_floor_zones_addr) = nm::ref<u32>(w + 16u);
    for (u32 i = 0; i < 8u; i++) {
        nm::ref<u32>(g_share.arena_zone_fix_addr + 4u * i) = nm::ref<u32>(w + 20u + 4u * i);
    }
    nm::ref<u32>(g_share.arena_zone_top_addr) = nm::ref<u32>(w + 52u);
    nm::ref<u32>(g_share.arena_zone_t28_addr) = nm::ref<u32>(w + 56u);
    nm::ref<u32>(g_share.arena_zone_t30_addr) = nm::ref<u32>(w + 60u);
    nm::ref<u32>(g_share.arena_zone_aisle_addr) = nm::ref<u32>(w + 64u);
    nm::ref<u32>(g_share.arena_zone_plane_addr) = nm::ref<u32>(w + 68u);
    nm::ref<u32>(g_share.arena_rec_top_addr) = nm::ref<u32>(w + 72u);
    // Breakable wall: patch its link slot and zone span, and publish where they are.
    const u32 brk_at = nm::ref<u32>(w + 76u);
    const u32 linked = nm::ref<u32>(w + 80u);
    const u32 brk_val = nm::ref<u32>(w + 84u);
    const u32 brk_zone = nm::ref<u32>(w + 88u);
    const u32 brk_span = nm::ref<u32>(w + 92u);
    if (is_game_ptr(brk_at)) nm::ref<u32>(brk_at) = linked;
    if (brk_zone) nm::ref<u32>(brk_zone) = brk_span;
    nm::ref<u32>(g_share.arena_brk_at_addr) = brk_at;
    nm::ref<u32>(g_share.arena_brk_val_addr) = brk_val;
    nm::ref<u32>(g_share.arena_brk_zone_addr) = brk_zone ? brk_zone : g_share.brk_dummy_addr;

    // Gather the unique entries of the up-to-four look-up lists into one zero-terminated list.
    u32 n = 0;
    for (u32 q = 0; q < 4u; q++) {
        u32 l = nm::ref<u32>(w + 4u * q);
        if (!is_game_ptr(l)) continue;
        while (n < LOOK_N - 1u) {
            const u32 sp = nm::ref<u32>(l);
            if (!sp) break;
            u32 k = 0;
            while (k < n && static_cast<u32>(nm::ref<u32>(g_share.look_list_addr + 4u * k)) != sp) k++;
            if (k == n) nm::ref<u32>(g_share.look_list_addr + 4u * n++) = sp;
            l += 4u;
        }
    }
    nm::ref<u32>(g_share.look_list_addr + 4u * n) = 0u;
    nm::ref<u32>(g_share.arena_zone_look_addr) = n ? g_share.look_list_addr : 0u;
    native_arena_walls_told(g_share.walls_vars_addr);
}

// Selects all arena data for venue v when an arena is built: the data block, the table block,
// the stage set meshes, and the walls. Added arenas (choice 10+, played on the extended base venue)
// use their own block; stock venues use the game's lists, with RAW and replaced stages overridden.
void arena_take_native(s32 v) {
    const s32 a = arena_current_native();
    const s32 k = (a >= 10 && v == static_cast<s32>(g_share.xarena_base)) ? (a - 10) : -1;
    nm::ref<u32>(g_share.dbg_arena_builds_addr) += 1u;
    ensure_build_told();
    const u32 arrive = native_ringstage_take(g_share.ringstage_maps_addr, v, a >= 10 ? a - 10 : -1);
    nm::ref<u32>(g_share.arena_arrive_addr) = arrive;
    // Added arena: its own block, table, stage set and walls.
    if (k >= 0 && static_cast<u32>(k) < g_share.xarena_n) {
        const u32 ku = static_cast<u32>(k);
        nm::ref<u32>(g_share.arena_lists_addr) = block_native(k);
        nm::ref<u32>(g_share.arena_table_addr) = g_share.xtable_block_addr + (10u + ku) * 0x100u;
        u32 m = 0, p = 0;
        s32 set_n = 0;
        if (ku < g_share.xring_n) {
            m = g_share.xring_set_mesh_addr + ku * g_share.xring_set_stride;
            p = g_share.xring_set_pal_addr + ku * g_share.xring_set_stride;
            set_n = static_cast<s32>(static_cast<s16>(nm::ref<s16>(g_share.xring_set_n_addr + 2u * ku)));
        }
        nm::ref<u32>(g_share.arena_set_n_addr) = static_cast<u32>(set_n);
        nm::ref<u32>(g_share.arena_set_mesh_addr) = m;
        nm::ref<u32>(g_share.arena_set_pal_addr) = p;
        nm::ref<u32>(g_share.arena_set_z_addr) = 0u;
        const bool has_table = (ku < g_share.xring_n) && (static_cast<u8>(nm::ref<u8>(g_share.xring_table_addr + ku)) != 0u);
        nm::ref<u32>(g_share.arena_no_table_addr) = has_table ? 0u : 1u;
        walls_take_native(10 + k);
        return;
    }
    // Stock venue: the game's lists, with shared wall data for venues 0-9 and the game defaults otherwise.
    nm::ref<u32>(g_share.arena_lists_addr) = G_LISTS;
    nm::ref<u32>(g_share.arena_table_addr) = (v >= 0 && v < 10) ? (g_share.xtable_block_addr + static_cast<u32>(v) * 0x100u) : G_LISTS;
    nm::ref<u32>(g_share.arena_set_z_addr) = F1500;
    nm::ref<u32>(g_share.arena_no_table_addr) = 0u;
    if (v >= 0 && v < 10) {
        walls_take_native(v);
    } else {
        nm::ref<u32>(g_share.arena_zone_q_addr) = 0u;
        nm::ref<u32>(g_share.arena_floor_zones_addr) = 0u;
        nm::ref<u32>(g_share.arena_zone_look_addr) = 0u;
        for (u32 i = 0; i < 8u; i++) nm::ref<u32>(g_share.arena_zone_fix_addr + 4u * i) = kGameZoneFix[i];
        nm::ref<u32>(g_share.arena_zone_top_addr) = nm::addr::arena_zone_top_default;
        nm::ref<u32>(g_share.arena_zone_t28_addr) = nm::addr::arena_zone_t28_default;
        nm::ref<u32>(g_share.arena_zone_t30_addr) = nm::addr::arena_zone_t30_default;
        nm::ref<u32>(g_share.arena_zone_aisle_addr) = nm::addr::arena_zone_aisle_default;
        nm::ref<u32>(g_share.arena_zone_plane_addr) = nm::addr::arena_zone_plane_default;
        nm::ref<u32>(g_share.arena_rec_top_addr) = nm::addr::arena_rec_top_default;
        nm::ref<u32>(g_share.arena_brk_at_addr) = nm::addr::arena_brk_wall_slot;
        nm::ref<u32>(g_share.arena_brk_val_addr) = nm::addr::arena_brk_wall_value;
        nm::ref<u32>(g_share.arena_brk_zone_addr) = nm::addr::arena_brk_zone_default;
        native_arena_walls_told(g_share.walls_vars_addr);
    }
    // Stage set: the RAW set for venue 0, a replacement stage if one exists for this venue, else the game's own.
    if (v == 0) {
        nm::ref<u32>(g_share.arena_set_mesh_addr) = g_share.xraw_set_mesh_addr;
        nm::ref<u32>(g_share.arena_set_pal_addr) = g_share.xraw_set_pal_addr;
        nm::ref<u32>(g_share.arena_set_n_addr) = g_share.xraw_set_n;
    } else if (v > 0 && static_cast<u32>(v) < g_share.xstage_n_count &&
               static_cast<u32>(nm::ref<u32>(g_share.xstage_mesh_addr + 4u * static_cast<u32>(v))) != 0u) {
        const u32 vu = static_cast<u32>(v);
        nm::ref<u32>(g_share.arena_set_mesh_addr) = nm::ref<u32>(g_share.xstage_mesh_addr + 4u * vu);
        nm::ref<u32>(g_share.arena_set_pal_addr) = nm::ref<u32>(g_share.xstage_pal_addr + 4u * vu);
        nm::ref<u32>(g_share.arena_set_n_addr) = static_cast<u32>(static_cast<s32>(static_cast<s16>(nm::ref<s16>(g_share.xstage_n_addr + 2u * vu))));
    } else {
        const u32 vv = static_cast<u32>(v & 0xFF);
        nm::ref<u32>(g_share.arena_set_mesh_addr) = nm::ref<u32>(nm::addr::set_meshes + 4u * vv);
        nm::ref<u32>(g_share.arena_set_pal_addr) = nm::ref<u32>(nm::addr::set_pals + 4u * vv);
        nm::ref<u32>(g_share.arena_set_n_addr) = static_cast<u32>(static_cast<s32>(static_cast<s16>(nm::ref<s16>(nm::addr::set_count + 2u * vv))));
    }
}

// Returns a private copy of the game's close-scene lists for venue 5 with the replacement close
// meshes patched in; built once. Returns 0 for other venues or when no replacement exists.
u32 game_close_block_native(s32 v) {
    if (v != 5 || !g_share.xstage5_close_n || !g_share.gclose5_addr) return 0u;
    const u32 b = g_share.gclose5_addr;
    constexpr u32 i = 5u;
    if (!g_gclose5_made) {
        for (const auto& e : kCloseEntries) {
            const u32 o = e.o + static_cast<u32>(e.size) * i;
            for (u32 c = 0; c < e.size; c++) {
                nm::ref<u8>(b + o + c) = nm::ref<u8>(G_LISTS + o + c);
            }
        }
        for (u32 c = 0; c < 16u; c++) {
            nm::ref<u8>(b + 0x690u + 16u * i + c) = nm::ref<u8>(G_LISTS + 0x690u + 16u * i + c);
        }
        nm::ref<u32>(b + O_CLOSE_EXTRA + 4u * i) = g_share.xstage5_close_mesh_addr;
        nm::ref<u32>(b + O_CLOSE_EXTRA_PAL + 4u * i) = g_share.xstage5_close_pal_addr;
        nm::ref<u16>(b + O_CLOSE_EXTRA_N + 2u * i) = static_cast<u16>(g_share.xstage5_close_n);
        for (u32 c = 0; c < 3u; c++) {
            nm::ref<u32>(b + O_CLOSE_EXTRA_OFF + 12u * i + 4u * c) = 0u;
        }
        g_gclose5_made = true;
    }
    return b;
}

// Selects the close-scene data for scene s (venue + 10): an added arena's block, the patched
// venue-5 copy, or the game's own lists.
void arena_scene_native(s32 s) {
    const s32 a = arena_current_native();
    const s32 k = (a >= 10 && s - 10 == static_cast<s32>(g_share.xarena_base)) ? (a - 10) : -1;
    const u32 g = (a < 10 && s - 10 == a && static_cast<u8>(nm::match_venue()) == static_cast<u8>(a)) ? game_close_block_native(a) : 0u;
    const u32 close = (k >= 0 && static_cast<u32>(k) < g_share.xarena_n) ? block_native(k) : (g ? g : G_LISTS);
    nm::ref<u32>(g_share.arena_close_addr) = close;
}

// Scans a 0x34-byte set part for a pointer whose target begins with the word `first`; returns it or 0.
u32 fist_part_field_native(u32 part, u32 first) {
    for (u32 o = 0; o < nm::consts::RecordSize::kModelPart; o += 4u) {
        const u32 p = nm::ref<u32>(part + o);
        if (is_game_ptr(p) && !(p & 3u) && static_cast<u32>(nm::ref<u32>(p)) == first) return p;
    }
    return 0u;
}

// Animates the two fists on the RAW IS WAR stage screen: follows the game's own animation lists to
// find the current frame of each fist and copies that frame's texture and palette into the stage part.
// Only runs for the RAW arena once the stage set has been built far enough.
void arena_raw_anim_impl() {
    if (!g_shared.load(std::memory_order_acquire)) return;
    if (arena_current_native() != 0 ||
        static_cast<u32>(nm::ref<u32>(g_share.arena_set_mesh_addr)) != g_share.xraw_set_mesh_addr ||
        static_cast<s32>(nm::ref<s32>(g_share.arena_set_built_addr)) <= static_cast<s32>(g_share.xraw_fist_r)) {
        g_fist_was[0] = g_fist_was[1] = -1;
        return;
    }
    u32 rate = nm::ref<u8>(nm::addr::arena_raw_anim_rate);
    const u32 t = static_cast<u32>(static_cast<s32>(nm::vi_count())) / 2u;
    if (!rate) rate = 4u;
    constexpr u32 lists[2] = { nm::addr::arena_raw_anim_list_0, nm::addr::arena_raw_anim_list_1 };
    constexpr u32 counts[2] = { nm::addr::arena_list_count_a, nm::addr::arena_list_count_b };
    constexpr u16 base[2] = { 0xE44u, 0xE4Cu };
    const u32 idx[2] = { g_share.xraw_fist_l, g_share.xraw_fist_r };
    // For each fist: read the current frame id from the game's list (16-bit, else 32-bit entries),
    // map it to one of the fist frames, and copy the texture and palette if the frame changed.
    for (u32 s = 0; s < 2u; s++) {
        const u32 n = nm::ref<u16>(counts[s]);
        u32 l = nm::ref<u32>(lists[s]);
        if (!n || n > 32u || !is_game_ptr(l)) continue;
        l = nm::ref<u32>(l);
        if (!is_game_ptr(l)) continue;
        u32 id = nm::ref<u16>(l + 2u * ((t / rate) % n));
        if (id < base[s] || id >= static_cast<u32>(base[s]) + 8u) {
            id = nm::ref<u32>(l + 4u * ((t / rate) % n));
        }
        if (id < base[s] || id >= static_cast<u32>(base[s]) + 8u) continue;
        const s32 k = static_cast<s32>(id - base[s]) / 2 + (s ? 4 : 0);
        if (g_fist_was[s] == static_cast<s8>(k)) continue;
        const u32 part = g_share.arena_set_parts_addr + nm::consts::RecordSize::kModelPart * idx[s];
        const u32 tex = fist_part_field_native(part, 0x1F3F0010u);
        const u32 pal = fist_part_field_native(part, 0xFFFF0843u);
        if (!tex || !pal) continue;
        const u32 tex_src = g_share.xraw_fist_tex_addr + static_cast<u32>(k) * 1032u;
        const u32 pal_src = g_share.xraw_fist_pal_addr + static_cast<u32>(k) * 32u;
        for (u32 b = 0; b < 1032u; b++) nm::ref<u8>(tex + b) = nm::ref<u8>(tex_src + b);
        for (u32 b = 0; b < 32u; b++) nm::ref<u8>(pal + b) = nm::ref<u8>(pal_src + b);
        g_fist_was[s] = static_cast<s8>(k);
    }
}

// Makes arena choice `a` current and refreshes the table pointers.
void arena_choose_impl(s32 a) {
    arcade_choice_choose_native(a);
    arena_tabs_native();
}

// Per-frame arena upkeep: runs the choice module's frame and refreshes the table pointers.
void arena_frame_impl(uint8_t* rdram) {
    ensure_build_told();
    arcade_choice_frame_native(rdram);
    arena_tabs_native();
}

// ---- Two-level ARENA page -----------------------------------------------------------------
// Returns the label picture file for arena choice a: a stock label for stock bases, the added
// arena's label, or a folder arena's own label (legacy 16-bit for < 233, wide 32-bit for >= 233).
s32 arena_label_file_native(s32 a) {
    const s32 base = arcade_choice_plays_as_native(a);
    s32 label = (base < 10)
        ? static_cast<s32>(GAME_LABEL0 + static_cast<u32>(base))
        : static_cast<s32>(nm::ref<u16>(g_share.xarena_label_file_addr + 2u * static_cast<u32>(base - 10)));
    const s32 folder0 = 10 + static_cast<s32>(g_share.xarena_n);
    if (a >= folder0 && arcade_choice_label_native(a)) {
        const u32 fi = static_cast<u32>(a - folder0);
        label = (fi < LEGACY_FOLDER_MAX)
            ? static_cast<s32>(FOLDER_LABEL_FILE0 + fi)
            : static_cast<s32>(WIDE_FOLDER_LABEL_FILE0 + fi);
    }
    return label;
}

// Returns the first preview picture file for arena choice a, chosen the same way as the label.
s32 arena_preview_file_native(s32 a) {
    const s32 base = arcade_choice_plays_as_native(a);
    s32 prev = (base < 10)
        ? static_cast<s32>(nm::ref<u16>(g_share.game_preview0_addr + 2u * static_cast<u32>(base)))
        : static_cast<s32>(nm::ref<u16>(g_share.xarena_preview_file_addr + 2u * static_cast<u32>(base - 10)));
    const s32 folder0 = 10 + static_cast<s32>(g_share.xarena_n);
    if (a >= folder0 && arcade_choice_preview_native(a)) {
        const u32 fi = static_cast<u32>(a - folder0);
        prev = (fi < LEGACY_FOLDER_MAX)
            ? static_cast<s32>(FOLDER_PREVIEW_FILE0 + 6u * fi)
            : static_cast<s32>(WIDE_FOLDER_PREVIEW_FILE0 + 6u * fi);
    }
    return prev;
}

// Returns a typed view of row definition `idx` in the ARENA page's menu definition table.
inline nm::view::MenuRowDefView pg_row_def(s32 idx) {
    return nm::view::MenuRowDefView(nm::addr::pg_defs + kMenuRowDefStride * static_cast<u32>(idx));
}

// Rewrites the up/down links of the ten menu rows. When the page is ours, wrapping stops at the
// last used row for short lists, and long lists wrap only at the true top and bottom.
void pg_links_native(bool ours) {
    for (s32 r = 0; r < PG_ROWS_N; r++) {
        const nm::view::MenuRowDefView def = pg_row_def(r);
        def.up() = static_cast<u8>((r + PG_ROWS_N - 1) % PG_ROWS_N);
        def.down() = static_cast<u8>((r + 1) % PG_ROWS_N);
    }
    if (!ours || g_pg_n <= 0) return;
    if (g_pg_n <= PG_ROWS_N) {
        const s32 last = g_pg_n - 1;
        pg_row_def(0).up() = static_cast<u8>(last);
        pg_row_def(last).down() = 0u;
    } else {
        pg_row_def(0).up() = static_cast<u8>(g_pg_top > 0 ? 0 : PG_ROWS_N - 1);
        pg_row_def(PG_ROWS_N - 1).down() =
            static_cast<u8>(g_pg_top + PG_ROWS_N < g_pg_n ? PG_ROWS_N - 1 : 0);
    }
}

// Fills the page's label and preview file tables for the ten visible rows: category rows at the
// top level, arena rows inside a category, or the stock tables when the page is not ours.
void pg_tables_native(bool ours) {
    g_pg_row_tables_active = ours;
    const P<u16> label_files = nm::ptr<u16>(nm::addr::arena_row_pictures);
    for (s32 s = 0; s < PG_ROWS_N; s++) {
        s32 label, prev, row_choice = s;
        if (ours && g_pg_top + s < g_pg_n) {
            if (g_pg_level == 0) {
                const s32 c = g_pg_list[static_cast<size_t>(g_pg_top + s)];
                label = static_cast<s32>(arcade_arena_group_label_file_native(c));
                row_choice = g_pg_cat_preview[static_cast<size_t>(g_pg_top + s)];
                prev = arena_preview_file_native(row_choice);
            } else {
                const s32 a = g_pg_list[static_cast<size_t>(g_pg_top + s)];
                label = arena_label_file_native(a);
                row_choice = a;
                prev = arena_preview_file_native(a);
            }
        } else {
            label = static_cast<s32>(GAME_LABEL0 + static_cast<u32>(s));
            row_choice = s;
            prev = static_cast<s32>(nm::ref<u16>(g_share.game_preview0_addr + 2u * static_cast<u32>(s)));
        }
        g_pg_row_choice[s] = row_choice;
        g_pg_row_label_files[s] = label;
        label_files[s] = static_cast<u16>(label < 0x10000 ? label : static_cast<s32>(GAME_LABEL0 + static_cast<u32>(s)));
        for (u32 k = 0; k < 6u; k++) {
            g_pg_row_preview_files[s][k] = prev + static_cast<s32>(k);
            nm::ref<u16>(nm::addr::arena_row_texts + 12u * static_cast<u32>(s) + 2u * k) =
                static_cast<u16>((prev + static_cast<s32>(k)) < 0x10000 ? (prev + static_cast<s32>(k)) : 0);
        }
    }
    // Prefetch HD preview PNGs for all visible rows + ±2 neighbors on the background decode worker
    // whenever the category/scroll window changes so arena scrolling is completely hitch-free.
    static s32 s_pf_lvl = -1, s_pf_cat = -1, s_pf_top = -1, s_pf_n = -1;
    if (ours && (s_pf_lvl != g_pg_level || s_pf_cat != g_pg_cat || s_pf_top != g_pg_top || s_pf_n != g_pg_n)) {
        s_pf_lvl = g_pg_level; s_pf_cat = g_pg_cat; s_pf_top = g_pg_top; s_pf_n = g_pg_n;
        const s32 i0 = std::max<s32>(0, g_pg_top - 2);
        const s32 i1 = std::min<s32>(g_pg_n, g_pg_top + PG_ROWS_N + 2);
        for (s32 idx = i0; idx < i1; ++idx) {
            const s32 ch = (g_pg_level == 0) ? g_pg_cat_preview[static_cast<size_t>(idx)] : g_pg_list[static_cast<size_t>(idx)];
            const std::filesystem::path hp = arcade_choice_hd_preview_path(ch);
            if (!hp.empty()) arcade_view_prefetch_hd_overlay(hp);
        }
    }
}

// Instantaneous transition when switching between Arena categories and arenas (matching
// native_roster.cpp's zero-lockout page switch): keeps rows opaque and ease cleared so
// navigation and input respond on the very next frame with zero 533 ms fade lockout.
void pg_fade_in_native(u32 rows) {
    const nm::view::MenuRowView row_list(rows);
    for (u32 s = 0; s < static_cast<u32>(PG_ROWS_N); s++) {
        row_list[s].alpha() = 0xFFu;
        row_list[s].fade_step_59() = 0u;
    }
    const nm::view::MenuScreenView scr5(nm::addr::menu_records + 5u * nm::view::MenuScreenView::kStride);
    scr5.ease_value() = 0u;
    scr5.ease_step() = 0u;
}

void pg_rebuild_cats_native() {
    const s32 prev_cat = (g_pg_cat_cur >= 0 && g_pg_cat_cur < g_pg_cat_n)
                             ? g_pg_cats[static_cast<size_t>(g_pg_cat_cur)]
                             : -1;
    g_pg_cats.clear();
    g_pg_cat_preview.clear();
    const s32 group_total = arcade_arena_group_count_native();
    for (s32 c = 0; c < group_total; c++) {
        const auto members = arcade_arena_group_members_native(c, g_pg_all);
        if (!members.empty()) {
            g_pg_cats.push_back(c);
            g_pg_cat_preview.push_back(members[0]);
        }
    }
    g_pg_cat_n = static_cast<s32>(g_pg_cats.size());
    if (prev_cat >= 0) {
        g_pg_cat_cur = 0;
        for (s32 i = 0; i < g_pg_cat_n; i++) {
            if (g_pg_cats[static_cast<size_t>(i)] == prev_cat) { g_pg_cat_cur = i; break; }
        }
    } else if (g_pg_cat_cur >= g_pg_cat_n) {
        g_pg_cat_cur = (g_pg_cat_n > 0) ? (g_pg_cat_n - 1) : 0;
    }
}

// Shows the current list with entry `at` selected: sets the scroll position, enables the used
// rows and disables the rest, places the cursor and refreshes links and tables.
void pg_apply_rows_native(u32 rows, s32 at) {
    if (g_pg_n <= 0) return;
    if (at < 0 || at >= g_pg_n) at = 0;
    g_pg_top = (at >= PG_ROWS_N) ? (at - (PG_ROWS_N - 1)) : 0;
    const nm::view::MenuRowView row_list(rows);
    for (u32 s = 0; s < static_cast<u32>(PG_ROWS_N); s++) {
        const nm::view::MenuRowView row = row_list[s];
        if (static_cast<s32>(s) < g_pg_n) {
            row.label() = static_cast<u16>(0x6500u + s);
            row.flags() &= static_cast<u16>(0xFFF0u);
        } else {
            row.flags() |= static_cast<u16>(1u);
        }
    }
    nm::page_cursor() = static_cast<s16>(at - g_pg_top);
    g_pg_cur_prev = at - g_pg_top;
    pg_links_native(true);
    pg_tables_native(true);
}

// Switches the page to the category list, with category row `at` selected.
void pg_show_cats_native(u32 rows, s32 at) {
    g_pg_level = 0;
    g_pg_list.clear();
    for (s32 i = 0; i < g_pg_cat_n; i++) g_pg_list.push_back(g_pg_cats[static_cast<size_t>(i)]);
    g_pg_n = static_cast<s32>(g_pg_list.size());
    pg_apply_rows_native(rows, at);
}

// Switches the page to the arenas of category/group `cat`, selecting the remembered or current arena.
void pg_show_arenas_native(u32 rows, s32 cat) {
    g_pg_level = 1;
    g_pg_cat = cat;
    g_pg_list = arcade_arena_group_members_native(cat, g_pg_all);
    g_pg_n = static_cast<s32>(g_pg_list.size());
    const s8 mem = nm::page_memory();
    const s32 want = (g_pg_memory >= 0) ? g_pg_memory : (mem >= 0 ? static_cast<s32>(mem) : static_cast<s32>(static_cast<u8>(nm::select_arena())));
    s32 at = 0;
    for (s32 i = 0; i < g_pg_n; i++) {
        if (g_pg_list[static_cast<size_t>(i)] == want) { at = i; break; }
    }
    pg_apply_rows_native(rows, at);
}

// Per-frame driver of the two-level ARENA select page. Keeps the backdrop in step with the picked
// arena, applies a confirmed or kept selection, builds the lists when the page opens, handles
// entering and leaving a category, and scrolls long lists.
void arena_page_frame_impl(s32 menus_on, s32 on_page) {
    if (!g_shared.load(std::memory_order_acquire)) return;
    if (!menus_on) {
        g_pg_in = 0; g_pg_level = 0; g_pg_enter_pending = 0; g_pg_back_pending = 0; g_pg_fav_pending = 0; g_pg_keep_arena = 0;
        return;
    }
    // Backdrop follows the picked arena (all 10 stock venue slots 13..22 in vs_backdrop_files).
    static constexpr u16 kStockBackdrops[10] = {
        0x468Du, 0x46B5u, 0x46DDu, 0x4705u, 0x472Du,
        0x4755u, 0x477Du, 0x47A5u, 0x47CDu, 0x47F5u
    };
    for (u32 v = 0; v < 10u; ++v) {
        nm::ref<u16>(nm::addr::vs_backdrop_files + 2u * (13u + v)) = kStockBackdrops[v];
    }
    const s32 picked = arcade_choice_picked_native();
    static s32 s_last_backdrop_picked = -2;
    static bool s_last_backdrop_has_own = false;
    if (picked != s_last_backdrop_picked) {
        s_last_backdrop_picked = picked;
        s_last_backdrop_has_own = (picked >= 10) && arcade_choice_has_backdrop_native(picked);
        // Invalidate cached VS backdrop tile slots so switching between custom arenas never shows stale tiles.
        for (u32 j = 0; j < 40u; ++j) {
            nm::ref<s32>(nm::addr::vs_backdrop_tile_files + j * 0x10u) = -1;
        }
    }
    if (picked >= 10) {
        const s32 ven = arcade_choice_venue_native(picked);
        if (ven >= 0 && ven < 10) {
            const s32 pa = arcade_choice_plays_as_native(picked);
            if (s_last_backdrop_has_own) {
                nm::ref<u16>(nm::addr::vs_backdrop_files + 2u * (13u + static_cast<u32>(ven))) =
                    static_cast<u16>(arcade_choice_backdrop_file0_native());
            } else if (pa >= 10) {
                nm::ref<u16>(nm::addr::vs_backdrop_files + 2u * (13u + static_cast<u32>(ven))) =
                    static_cast<u16>(nm::ref<u16>(g_share.xarena_backdrop_file_addr + 2u * static_cast<u32>(pa - 10)));
            }
        }
    }
    // A row was confirmed last poll: write the venue everywhere the page's row number was stored and choose the arena.
    if (g_pg_confirm >= 0) {
        const s32 s = g_pg_confirm;
        g_pg_confirm = -1;
        if (g_pg_level == 1 && g_pg_top + s < g_pg_n) {
            const s32 a = g_pg_list[g_pg_top + s];
            const u8 v = static_cast<u8>(arcade_choice_venue_native(a));
            nm::select_arena() = v;
            nm::page_memory() = static_cast<s8>(v);
            if (static_cast<u8>(nm::match_venue()) == static_cast<u8>(s)) nm::match_venue() = v;
            if (static_cast<u8>(nm::venue()) == static_cast<u8>(s)) nm::venue() = v;
            arena_choose_impl(a);
            g_pg_memory = a;
        }
    }
    // The page was left with L/R: restore the remembered arena.
    if (g_pg_keep_arena) {
        g_pg_keep_arena = 0;
        const s32 a = (g_pg_memory >= 0) ? g_pg_memory : 0;
        const u8 v = static_cast<u8>(arcade_choice_venue_native(a));
        nm::select_arena() = v;
        nm::page_memory() = static_cast<s8>(v);
        if (g_pg_memory >= 0) arena_choose_impl(a);
    }
    // Off the page: put the stock tables and links back.
    if (!on_page) {
        if (g_pg_in) {
            pg_tables_native(false);
            pg_links_native(false);
            g_pg_in = 0; g_pg_level = 0; g_pg_enter_pending = 0; g_pg_back_pending = 0; g_pg_fav_pending = 0;
        }
        return;
    }
    const u32 rows = static_cast<u32>(static_cast<s32>(nm::page_rows()));
    if (!is_game_ptr(rows)) return;
    // Page just opened: collect all unlocked stock No Mercy arenas directly from unlock state
    // (avoiding stale row disable bits left over from a smaller category list on a previous visit),
    // then the installed added arenas in page order and the folder arenas.
    if (!g_pg_in) {
        g_pg_all.clear();
        for (s32 j = 0; j < PG_ROWS_N; j++) {
            if ((native::ovl_item_unlock_state(7, j, 0) & 0xFF) != 0) {
                g_pg_all.push_back(j);
            }
        }
        for (u32 k = 0; k < g_share.xarena_n; k++) {
            const s32 ord_k = static_cast<s32>(static_cast<u8>(nm::ref<u8>(g_share.xarena_page_order_addr + k)));
            if (arcade_choice_there_native(10 + ord_k)) g_pg_all.push_back(10 + ord_k);
        }
        const s32 total = arcade_choice_count_native();
        for (s32 a = 10 + static_cast<s32>(g_share.xarena_n); a < total; a++) {
            if (arcade_choice_there_native(a)) g_pg_all.push_back(a);
        }
        g_pg_all_n = static_cast<s32>(g_pg_all.size());
        if (g_pg_memory >= 0 && !arcade_choice_there_native(g_pg_memory)) g_pg_memory = -1;
        g_pg_cats.clear();
        g_pg_cat_preview.clear();
        const s32 group_total = arcade_arena_group_count_native();
        for (s32 c = 0; c < group_total; c++) {
            const auto members = arcade_arena_group_members_native(c, g_pg_all);
            if (!members.empty()) {
                g_pg_cats.push_back(c);
                g_pg_cat_preview.push_back(members[0]);
            }
        }
        g_pg_cat_n = static_cast<s32>(g_pg_cats.size());
        const s8 mem = nm::page_memory();
        const s32 want = (g_pg_memory >= 0) ? g_pg_memory : (mem >= 0 ? static_cast<s32>(mem) : static_cast<s32>(static_cast<u8>(nm::select_arena())));
        const s32 want_cat = arcade_arena_group_find_for_choice_native(want, g_pg_all);
        g_pg_cat_cur = 0;
        for (s32 i = 0; i < g_pg_cat_n; i++) {
            if (g_pg_cats[static_cast<size_t>(i)] == want_cat) { g_pg_cat_cur = i; break; }
        }
        g_pg_enter_pending = 0; g_pg_back_pending = 0; g_pg_fav_pending = 0; g_pg_keep_arena = 0;
        for (s32 i = 0; i < 4; i++) g_pg_held[i] = 0xFFFFu;
        if (g_pg_cat_n > 1) pg_show_cats_native(rows, g_pg_cat_cur);
        else pg_show_arenas_native(rows, g_pg_cat_n > 0 ? g_pg_cats[0] : 0);
        g_pg_in = 1;
        return;
    }
    // Enter a category / go back to the category list, as queued by the pad filter.
    if (g_pg_enter_pending) {
        g_pg_enter_pending = 0;
        if (g_pg_level == 0) {
            const s32 idx = g_pg_top + static_cast<s32>(static_cast<s16>(nm::page_cursor()));
            if (idx >= 0 && idx < g_pg_cat_n) {
                g_pg_cat_cur = idx;
                pg_show_arenas_native(rows, g_pg_cats[static_cast<size_t>(idx)]);
                pg_fade_in_native(rows);
                native::aud_play_menu_sound(0x402);
                return;
            }
        }
    }
    if (g_pg_back_pending) {
        g_pg_back_pending = 0;
        if (g_pg_level == 1 && g_pg_cat_n > 1) {
            pg_rebuild_cats_native();
            pg_show_cats_native(rows, g_pg_cat_cur);
            pg_fade_in_native(rows);
            native::aud_play_menu_sound(0x403);
            return;
        }
    }
    if (g_pg_fav_pending) {
        g_pg_fav_pending = 0;
        if (g_pg_level == 1 && g_pg_n > 0) {
            const s32 idx = g_pg_top + static_cast<s32>(static_cast<s16>(nm::page_cursor()));
            if (idx >= 0 && idx < g_pg_n) {
                const s32 choice = g_pg_list[static_cast<size_t>(idx)];
                const bool now_fav = arcade_arena_toggle_favorite_native(choice);
                native::aud_play_menu_sound(now_fav ? 0x402 : 0x403);
                pg_rebuild_cats_native();
                if (arcade_arena_is_favorites_group_native(g_pg_cat)) {
                    g_pg_list = arcade_arena_group_members_native(g_pg_cat, g_pg_all);
                    g_pg_n = static_cast<s32>(g_pg_list.size());
                    if (g_pg_n <= 0) {
                        pg_show_cats_native(rows, 0);
                        pg_fade_in_native(rows);
                        return;
                    }
                    const s32 next_at = (idx < g_pg_n) ? idx : (g_pg_n - 1);
                    pg_apply_rows_native(rows, next_at);
                    return;
                }
            }
        }
    }
    // Scroll a long list when the cursor wraps or pushes against the top or bottom row.
    const s32 cur = static_cast<s16>(nm::page_cursor());
    const u16 pr = nm::pad_repeat();
    if (g_pg_n > PG_ROWS_N) {
        if (g_pg_cur_prev == PG_ROWS_N - 1 && cur == 0) g_pg_top = 0;
        else if (g_pg_cur_prev == 0 && cur == PG_ROWS_N - 1) g_pg_top = g_pg_n - PG_ROWS_N;
        else if (cur == PG_ROWS_N - 1 && g_pg_cur_prev == cur && (pr & BTN_DD) && g_pg_top + PG_ROWS_N < g_pg_n) { g_pg_top++; native::aud_play_menu_sound(0x401); }
        else if (cur == 0 && g_pg_cur_prev == cur && (pr & BTN_DU) && g_pg_top > 0) { g_pg_top--; native::aud_play_menu_sound(0x401); }
    }
    pg_links_native(true);
    g_pg_cur_prev = cur;
    pg_tables_native(true);
}

// Filters the menu's held (ob) and pressed (oe) button words for up to four ports while the page
// is open: buttons swallowed earlier stay hidden until released, A/START on a category is turned
// into "enter", B inside a category into "back", and confirm or L/R presses are noted for the frame driver.
void arena_page_pad_host(u16* ob_arr, u16* oe_arr, s32 ports) {
    if (!g_pg_in || !ob_arr || !oe_arr) return;
    const s32 n = ports < 4 ? ports : 4;
    for (s32 i = 0; i < n; i++) {
        u16 ob = ob_arr[i];
        u16 oe = oe_arr[i];
        g_pg_held[i] &= ob;
        ob &= static_cast<u16>(~g_pg_held[i]);
        oe &= static_cast<u16>(~g_pg_held[i]);
        ob_arr[i] = ob;
        oe_arr[i] = oe;
    }
    u16 pr = 0;
    for (s32 i = 0; i < n; i++) pr |= oe_arr[i];
    // Wait until the page slide-in finishes before accepting category enter/back/favorite so an early
    // press during Screen 5's entry transition never restarts the ease animation mid-flight.
    const nm::view::MenuScreenView scr5(nm::addr::menu_records + 5u * nm::view::MenuScreenView::kStride);
    const bool easing = (static_cast<s16>(scr5.ease_value()) != 0) || (static_cast<s16>(scr5.ease_step()) != 0);
    // Category level: A/START enters the category (and is hidden from the menu); L/R keeps the current arena.
    if (g_pg_level == 0) {
        if (!easing && (pr & (BTN_A | BTN_START))) {
            g_pg_enter_pending = 1;
            for (s32 i = 0; i < n; i++) {
                const u16 ob = ob_arr[i];
                const u16 oe = oe_arr[i];
                g_pg_held[i] |= static_cast<u16>(ob & (BTN_A | BTN_START));
                ob_arr[i] = static_cast<u16>(ob & ~(BTN_A | BTN_START));
                oe_arr[i] = static_cast<u16>(oe & ~(BTN_A | BTN_START));
            }
            nm::pad_pressed() &= static_cast<u16>(~(BTN_A | BTN_START));
        } else if (!easing && (pr & (BTN_L | BTN_R))) {
            g_pg_keep_arena = 1;
        }
    } else {
        // Arena level: B returns to the categories; A/START/R confirms the row under the cursor; L keeps the arena.
        if (!easing && (pr & BTN_B) && g_pg_cat_n > 1) {
            g_pg_back_pending = 1;
            for (s32 i = 0; i < n; i++) {
                const u16 ob = ob_arr[i];
                const u16 oe = oe_arr[i];
                g_pg_held[i] |= static_cast<u16>(ob & BTN_B);
                ob_arr[i] = static_cast<u16>(ob & ~BTN_B);
                oe_arr[i] = static_cast<u16>(oe & ~BTN_B);
            }
            nm::pad_pressed() &= static_cast<u16>(~BTN_B);
        } else if (!easing && (pr & BTN_Z)) {
            g_pg_fav_pending = 1;
            for (s32 i = 0; i < n; i++) {
                const u16 ob = ob_arr[i];
                const u16 oe = oe_arr[i];
                g_pg_held[i] |= static_cast<u16>(ob & BTN_Z);
                ob_arr[i] = static_cast<u16>(ob & ~BTN_Z);
                oe_arr[i] = static_cast<u16>(oe & ~BTN_Z);
            }
            nm::pad_pressed() &= static_cast<u16>(~BTN_Z);
        } else if (!easing && (pr & (BTN_A | BTN_START | BTN_R))) {
            g_pg_confirm = static_cast<s16>(nm::page_cursor());
        } else if (!easing && (pr & BTN_L)) {
            g_pg_keep_arena = 1;
        }
    }
}

// Guest-memory wrapper around arena_page_pad_host for button arrays stored in guest RAM.
void arena_page_pad_impl(u32 ob_addr, u32 oe_addr, s32 ports) {
    if (!g_pg_in || !is_game_ptr(ob_addr) || !is_game_ptr(oe_addr)) return;
    const s32 n = ports < 4 ? ports : 4;
    u16 ob_arr[4]{}, oe_arr[4]{};
    const P<u16> ob_ptr = nm::ptr<u16>(ob_addr);
    const P<u16> oe_ptr = nm::ptr<u16>(oe_addr);
    for (s32 i = 0; i < n; i++) {
        ob_arr[i] = ob_ptr[i];
        oe_arr[i] = oe_ptr[i];
    }
    arena_page_pad_host(ob_arr, oe_arr, n);
    for (s32 i = 0; i < n; i++) {
        ob_ptr[i] = ob_arr[i];
        oe_ptr[i] = oe_arr[i];
    }
}

// Writes ring collision QA words at q: the current arena, whether custom walls are in play and the
// stage parts built; during a match also the lowest Z of the first zone list's quads and their count.
void arena_ring_qa_impl(u32 q) {
    if (!g_shared.load(std::memory_order_acquire)) return;
    const s32 set_built = nm::ref<s32>(g_share.arena_set_built_addr);
    const u32 zone_q = native_arena_wall_in_play(0 /* ARENA_WALL_Q */);
    nm::ref<u32>(q) = 0u;
    nm::ref<u32>(q + 4u) = 0u;
    nm::ref<u32>(q + 8u) = static_cast<u32>(arena_current_native()) | (zone_q ? (1u << 8) : 0u) |
                           (static_cast<u32>(set_built & 0xFFFF) << 16);
    // Only in a match (modes -2 and -6): walk the first zone list, tracking the smallest Z overall and for ids 24/16 and 14.
    const s32 mode = nm::front_end_mode();
    if (mode != -2 && mode != -6) return;
    const u32 zl = zone_q ? static_cast<u32>(nm::ref<u32>(zone_q + 8u)) : static_cast<u32>(nm::ref<u32>(nm::addr::ring_zone_table + 8u));
    if (!is_game_ptr(zl)) return;
    const u32 sp = nm::ref<u32>(zl);
    if (sp < RDRAM_MIN) return;
    const nm::view::QuadSpanView span(sp);
    u32 r = static_cast<u32>(static_cast<s32>(span.start()));
    const u32 last = static_cast<u32>(static_cast<s32>(span.end()));
    s32 n = 0;
    s16 zmin = 0x7FFF, z24 = 0x7FFF, z14 = 0x7FFF;
    for (; n < 40 && r >= RDRAM_MIN; n++) {
        const nm::view::WallRecordView wall(r);
        s16 m = 0x7FFF;
        const u16 id = wall.wall_number();
        for (u32 c = 0; c < 4u; c++) {
            const s16 rz = nm::view::Vec3sView(r + c * 6u).z();
            if (rz < m) m = rz;
        }
        if (m < zmin) zmin = m;
        if ((id == 24u || id == 16u) && m < z24) z24 = m;
        if (id == 14u && m < z14) z14 = m;
        if (r == last) { n++; break; }
        r = static_cast<u32>(static_cast<s32>(wall.next()));
    }
    nm::ref<u32>(q) = static_cast<u32>(static_cast<u16>(z24)) | (static_cast<u32>(static_cast<u16>(z14)) << 16);
    nm::ref<u32>(q + 4u) = static_cast<u32>(static_cast<u16>(zmin)) | (static_cast<u32>(n) << 16);
}

// ---- RECOMP_IMPORT exports ----------------------------------------------------------------
// Export: receives the mod's share table of 114 addresses and counts; accepted only if the key
// pointers lie in guest RAM.
void arena_rt_bind_impl(const u32* ptrs) {
    ArenaRtShare s{};
    auto R = [ptrs](u32 idx) -> u32 { return ptrs[idx]; };
    s.arena_lists_addr          = R(0);
    s.arena_close_addr          = R(1);
    s.arena_set_mesh_addr       = R(2);
    s.arena_set_pal_addr        = R(3);
    s.arena_set_z_addr          = R(4);
    s.arena_set_n_addr          = R(5);
    s.arena_set_built_addr      = R(6);
    s.arena_no_table_addr       = R(7);
    s.arena_set_parts_addr      = R(8);
    s.arena_zone_q_addr         = R(9);
    s.arena_floor_zones_addr    = R(10);
    s.arena_zone_look_addr      = R(11);
    s.look_list_addr            = R(12);
    s.arena_zone_top_addr       = R(13);
    s.arena_zone_t28_addr       = R(14);
    s.arena_zone_t30_addr       = R(15);
    s.arena_zone_aisle_addr     = R(16);
    s.arena_zone_plane_addr     = R(17);
    s.arena_rec_top_addr        = R(18);
    s.arena_brk_at_addr         = R(19);
    s.arena_brk_val_addr        = R(20);
    s.arena_brk_zone_addr       = R(21);
    s.brk_dummy_addr            = R(22);
    s.arena_zone_fix_addr       = R(23);
    s.dbg_arena_builds_addr     = R(24);
    s.arena_font_tab_addr       = R(25);
    s.arena_close_tab_addr      = R(26);
    s.arena_table_addr          = R(27);
    s.arena_fx_tab_addr         = R(28);
    s.arena_vs_ptrs_addr        = R(29);
    s.arena_vs_a_addr           = R(30);
    s.arena_vs_b_addr           = R(31);
    s.arena_arrive_addr         = R(32);
    s.walls_vars_addr           = R(33);
    s.build_vars_addr           = R(34);
    s.ringstage_maps_addr       = R(35);
    s.xfont10_addr              = R(36);
    s.xclose30_addr             = R(37);
    s.xvs_ptr10_addr            = R(38);
    s.xvs_own_addr              = R(39);
    s.xvs_a70_addr              = R(40);
    s.xvs_b70_addr              = R(41);
    s.xblock_addr               = R(42);
    s.gclose5_addr              = R(43);
    s.xarena_n                  = R(44);
    s.xarena_base               = R(45);
    s.xarena_page_order_addr    = R(46);
    s.xarena_truss_pal_addr     = R(47);
    s.xarena_label_file_addr    = R(48);
    s.xarena_preview_file_addr  = R(49);
    s.xarena_backdrop_file_addr = R(50);
    s.xraw_set_mesh_addr        = R(51);
    s.xraw_set_pal_addr         = R(52);
    s.xraw_set_n                = R(53);
    s.xraw_fist_l               = R(54);
    s.xraw_fist_r               = R(55);
    s.xraw_fist_tex_addr        = R(56);
    s.xraw_fist_pal_addr        = R(57);
    s.xstage_n_count            = R(58);
    s.xstage_mesh_addr          = R(59);
    s.xstage_pal_addr           = R(60);
    s.xstage_n_addr             = R(61);
    s.xstage5_close_mesh_addr   = R(62);
    s.xstage5_close_pal_addr    = R(63);
    s.xstage5_close_n           = R(64);
    s.xarena_font_addr          = R(65);
    s.xarena_close_bytes_addr   = R(66);
    s.xtable_block_addr         = R(67);
    s.xfx_tab_addr              = R(68);
    s.xvs_struct_addr           = R(69);
    s.xvs_rows_a_addr           = R(70);
    s.xvs_rows_b_addr           = R(71);
    s.xwalls_n                  = R(72);
    s.xwalls_addr               = R(73);
    s.xring_n                   = R(74);
    s.xring_logo_addr           = R(75);
    s.xring_apron_mesh_addr     = R(76);
    s.xring_apron_mesh_cage_addr = R(77);
    s.xring_apron_pal_addr      = R(78);
    s.xring_floor_mesh_addr     = R(79);
    s.xring_floor_pal_addr      = R(80);
    s.xring_barricade_mesh_addr = R(81);
    s.xring_barricade_pal_addr  = R(82);
    s.xring_corner_mesh_addr    = R(83);
    s.xring_corner_pal_addr     = R(84);
    s.xring_stands_mesh_addr    = R(85);
    s.xring_stands_pal_a_addr   = R(86);
    s.xring_g1_mesh_addr        = R(87);
    s.xring_g1_pal_a_addr       = R(88);
    s.xring_g1_pal_b_addr       = R(89);
    s.xring_g2_mesh_addr        = R(90);
    s.xring_g2_pal_a_addr       = R(91);
    s.xring_g2_pal_b_addr       = R(92);
    s.xring_g3_mesh_addr        = R(93);
    s.xring_g3_pal_a_addr       = R(94);
    s.xring_g3_pal_b_addr       = R(95);
    s.xring_g4_mesh_addr        = R(96);
    s.xring_g4_pal_a_addr       = R(97);
    s.xring_g4_pal_b_addr       = R(98);
    s.xring_upper_mesh_addr     = R(99);
    s.xring_upper_pal_addr      = R(100);
    s.xring_truss_mesh_addr     = R(101);
    s.xring_rope_rgb_addr       = R(102);
    s.xring_table_addr          = R(103);
    s.xring_set_n_addr          = R(104);
    s.xring_set_mesh_addr       = R(105);
    s.xring_set_pal_addr        = R(106);
    s.xring_set_stride          = R(107);
    s.xclose_mesh_addr          = R(108);
    s.xclose_pal_addr           = R(109);
    s.xclose_n_addr             = R(110);
    s.xclose_place_addr         = R(111);
    s.xclose_stride             = R(112);
    s.game_preview0_addr        = R(113);
    if (!is_game_ptr(s.arena_lists_addr) || !is_game_ptr(s.xblock_addr) || !is_game_ptr(s.build_vars_addr)) return;
    g_share = s;
    g_tabs_last_a = -2;
    g_tabs_last_cnt = -1;
    g_shared.store(true, std::memory_order_release);
    ensure_build_told();
}

// Export: animates the RAW IS WAR fists.
void arena_raw_anim_export(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    lift_set_rdram(rdram);
    arena_raw_anim_impl();
}

// Export: chooses arena `a` (argument 0).
void arena_choose_export(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    arena_choose_impl(_arg<0, s32>(rdram, ctx));
}

// Export: per-frame arena upkeep.
void arena_frame_export(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    lift_set_rdram(rdram);
    arena_frame_impl(rdram);
}

// Export: ARENA page frame driver (menus on, on page).
void arena_page_frame_export(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    arena_page_frame_impl(_arg<0, s32>(rdram, ctx), _arg<1, s32>(rdram, ctx));
}

// Export: ARENA page pad filter over guest button arrays.
void arena_page_pad_export(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    arena_page_pad_impl(_arg<0, u32>(rdram, ctx), _arg<1, u32>(rdram, ctx), _arg<2, s32>(rdram, ctx));
}

// Export: 1 while the page shows a category's arenas and there is a category list to go back to.
void arena_page_in_sub_export(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    _return<s32>(ctx, (g_pg_in && g_pg_level == 1 && g_pg_cat_n > 1) ? 1 : 0);
}

// Export: 1 while the page shows arenas rather than categories.
void arena_page_at_arenas_export(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    _return<s32>(ctx, (g_pg_in && g_pg_level == 1) ? 1 : 0);
}

// Export: writes the ring QA words to the guest address in argument 0.
void arena_ring_qa_export(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    arena_ring_qa_impl(_arg<0, u32>(rdram, ctx));
}

}  // namespace

namespace native {

// Wide 32-bit file ID lookups for the ARENA page's 10 visible rows (falls back to RDRAM u16 tables).
s32 arena_row_label_file(s32 idx) {
    if (g_pg_row_tables_active && idx >= 0 && idx < PG_ROWS_N) {
        return g_pg_row_label_files[idx];
    }
    return static_cast<s32>(*P<u16>(nm::addr::arena_row_pictures + static_cast<u32>(idx * 2)));
}

s32 arena_row_preview_file(s32 arena_idx, s32 tile) {
    if (g_pg_row_tables_active && arena_idx >= 0 && arena_idx < PG_ROWS_N && tile >= 0 && tile < 6) {
        return g_pg_row_preview_files[arena_idx][tile];
    }
    return static_cast<s32>(*P<u16>(nm::addr::arena_row_texts + static_cast<u32>(((arena_idx * 6) + tile) * 2)));
}

s32 arena_row_preview_choice(s32 arena_idx) {
    if (g_pg_row_tables_active && arena_idx >= 0 && arena_idx < PG_ROWS_N) {
        return g_pg_row_choice[arena_idx];
    }
    return arena_idx;
}

bool arena_page_is_arena_level() {
    return g_pg_in != 0 && g_pg_level == 1 && g_pg_n > 0;
}

s32 arena_page_selected_choice() {
    if (!g_pg_in || g_pg_level != 1 || g_pg_n <= 0) return -1;
    const s32 idx = g_pg_top + static_cast<s32>(static_cast<s16>(nm::page_cursor()));
    if (idx < 0 || idx >= g_pg_n) return -1;
    return g_pg_list[static_cast<size_t>(idx)];
}

// Direct native arena choice; ignored until the share table has arrived.
void arena_choose_direct(int32_t a) {
    if (!g_shared.load(std::memory_order_acquire)) return;
    arena_choose_impl(a);
}

// Direct native RAW fist animation.
void arena_raw_anim_direct() {
    if (!g_shared.load(std::memory_order_acquire)) return;
    arena_raw_anim_impl();
}

// Direct native per-frame arena upkeep.
void arena_frame_direct() {
    if (!g_shared.load(std::memory_order_acquire)) return;
    arena_frame_impl(lift_rdram);
}

// Direct native ARENA page frame driver.
void arena_page_frame_direct(int menus_on, int on_page) {
    if (!g_shared.load(std::memory_order_acquire)) return;
    arena_page_frame_impl(menus_on, on_page);
}

// Direct native ARENA page pad filter over host button arrays.
void arena_page_pad_direct(uint16_t* ob, uint16_t* oe, int ports) {
    if (!g_shared.load(std::memory_order_acquire)) return;
    arena_page_pad_host(ob, oe, ports);
}

// 1 while the page shows a category's arenas and there is a category list to go back to.
int arena_page_in_sub_direct() {
    return (g_pg_in && g_pg_level == 1 && g_pg_cat_n > 1) ? 1 : 0;
}

// 1 while the page shows arenas rather than categories.
int arena_page_at_arenas_direct() {
    return (g_pg_in && g_pg_level == 1) ? 1 : 0;
}

// Direct native ring QA dump.
void arena_ring_qa_direct(uint32_t q) {
    if (!g_shared.load(std::memory_order_acquire)) return;
    arena_ring_qa_impl(q);
}

// Hook for an arena build: venues 10 and up (except 30) select close-scene data, others select the full arena.
void arena_on_build(s32 venue) {
    if (!g_shared.load(std::memory_order_acquire)) return;
    const s16 v = static_cast<s16>(venue);
    if (v >= nm::consts::Area::kFirstBackstageArea && v != nm::consts::Area::kPracticeVenue) arena_scene_native(v);
    else arena_take_native(v);
}

// Hook for a scene change: scenes 10 and up select close-scene data, others select the full arena.
void arena_on_scene(s32 scene) {
    if (!g_shared.load(std::memory_order_acquire)) return;
    const s16 s = static_cast<s16>(scene);
    if (s >= nm::consts::Area::kFirstBackstageArea) arena_scene_native(s);
    else arena_take_native(s);
}

void bind_arena_rt_share(const unsigned int* ptrs) {
    arena_rt_bind_impl(ptrs);
}

}  // namespace native

// Registers the arena runtime exports so the mod can call them by name.
void arcade_arena_rt_register_exports() {
    recomp::overlays::register_base_export("recomp_arcade_arena_raw_anim", arena_raw_anim_export);
    recomp::overlays::register_base_export("recomp_arcade_arena_choose", arena_choose_export);
    recomp::overlays::register_base_export("recomp_arcade_arena_frame", arena_frame_export);
    recomp::overlays::register_base_export("recomp_arcade_arena_page_frame", arena_page_frame_export);
    recomp::overlays::register_base_export("recomp_arcade_arena_page_pad", arena_page_pad_export);
    recomp::overlays::register_base_export("recomp_arcade_arena_page_in_sub", arena_page_in_sub_export);
    recomp::overlays::register_base_export("recomp_arcade_arena_page_at_arenas", arena_page_at_arenas_export);
    recomp::overlays::register_base_export("recomp_arcade_arena_ring_qa", arena_ring_qa_export);
}
