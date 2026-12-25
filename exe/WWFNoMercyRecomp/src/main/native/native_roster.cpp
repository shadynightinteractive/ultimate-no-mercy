// native_roster.cpp -- native Superstar Select page lookup, core roster getters, and save-image
// roster overrides migrated from mod/src/roster.c:
//   roster_ord_to_id    (func_8000AE38): map roster ordinal -> Superstar ID (stock/CAW/ext/folder)
//   roster_record       (func_8000B4B8): return costume record pointer (stock/CAW/ext/folder)
//   roster_moves        (func_8000B560): return moveset pointer (stock/CAW/ext/folder)
//   roster_page_of_fwd  (func_8000A6DC): find Superstar page/box scanning forward
//   roster_page_of_back (func_8000A758): find Superstar page/box scanning backward
//   roster_page_box     (func_8000A7D8): return page box pointer (or empty box 0x800459A0)
//   roster_stats_alloc  (func_800E4450): allocate/reset expanded per-ordinal menu stats table
//   roster_pages_to_save(func_800E3020): serialize stock 12 pages into save image
//   roster_save_one     (func_800E31C4): pack one Superstar into save image and write save
//   roster_pack_one     (func_800E3330): pack one Superstar into save image without writing
//   roster_copy_saved   (func_800E5A44): copy edit slot 83 saved data onto Superstar and save
//
// Registered in tools/lift/native_overrides.json ("tier": "native").
#include <atomic>
// Groups: share export and extension-roster helpers (extra built-in wrestlers and wrestler folders
// held in "seats"), record and moveset builders, Superstar Select page handling, photo widgets,
// removed-wrestler and rivals queries, moveset list hooks for menus and matches, and the per-frame
// roster upkeep.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <variant>
#include <vector>
#include "librecomp/helpers.hpp"
#include "native_direct_call.h"
#include "native_belts.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "nm_globals.h"
#include "librecomp/mods.hpp"
#include "librecomp/overlays.hpp"
#include "lift_bases.h"
#include "lifted_overrides.h"
#include "native_roster.h"
#include "../arcade_hd_overlay.h"
#include "../arcade_pack_logos.h"
#include "native_logic_rumble.h"
#include "native_logic_settings.h"
#include "native_caw.h"
#include "native_save.h"
#include "native_save_store.h"
#include "native_variants.h"
#include "nm_custom_groups.h"

extern "C" {
void func_800075DC(uint8_t* rdram, recomp_context* ctx);
void func_800E450C(uint8_t* rdram, recomp_context* ctx);
void func_8013CBAC(uint8_t* rdram, recomp_context* ctx);
}

namespace native {
void rom_unpack_moveset_slots_host(const u8* moves, s32 slots, P<s16> kind);
}

int arcade_removed_count_native();
uint16_t arcade_removed_get_native(int i);
void arcade_removal_text_native(const char* text);
void arcade_stock_note_native(int32_t i, int32_t what, int32_t c, int32_t a, uint32_t b);
int arcade_wrestler_has_slots_native(int32_t i);
int32_t arcade_wrestler_count_native();
int32_t arcade_wrestler_find_native(uint32_t id);
std::string arcade_wrestlers_sid_for_id(uint16_t id);
uint16_t arcade_wrestlers_id_for_sid(const std::string& sid);
const char* arcade_wrestler_group_name_native(int32_t i);
int64_t arcade_wrestler_source_order_native(int32_t i);
uint32_t arcade_wrestler_id_native(int32_t i);
size_t arcade_wrestler_get_native(int32_t i, uint8_t* dst, size_t cap);
void arcade_wrestlers_prefetch_select(const uint16_t* cur_ids, size_t cur_n,
                                      const uint16_t* adj_ids, size_t adj_n);
int32_t arcade_wrestler_slots_native(uint8_t* rdram, int32_t i, uint32_t dst);
int32_t arcade_stock_slots_native(uint8_t* rdram, int32_t i, uint32_t dst);
uint32_t arcade_wrestler_class_native(uint32_t id);
int32_t arcade_rivals_native(uint32_t a, uint32_t b);
void arcade_moves_note_native(uint32_t what, uint32_t id, uint32_t a, uint32_t b);
void arcade_seat_note_native(int32_t kind, int32_t seat, int32_t folder, int32_t other);
int32_t arcade_pages_pack_native(uint8_t* dst, int32_t maxlen);
const char* arcade_pages_group_native(int32_t page_idx);
std::string arcade_wrestlers_sid_for_id(uint16_t id);
void arcade_wrestlers_each_name(const std::function<void(const std::string&, int)>& use);
void arcade_wrestlers_each_id(const std::function<void(const std::string&, int)>& use);
bool arcade_wrestlers_identity(uint32_t id, std::string& person, std::string& sid, std::string& game);
s32 native_files_media_folder_video(u32 id);
const std::vector<uint16_t>& arcade_defaults_fallback_pool_native();

namespace native {
std::string universe_wrestler_display_name(const std::string& sid);
void movex_pre_direct(s32 slot, s32 late);
void movex_post_direct(u32 ids);
void movex_set_list_folder_direct(s32 f);
void files_animate_portraits_frame();
bool bigshow_is_on();
u32 bigshow_benoit_direct(u32* recs_out, u32* moves_out);
}

namespace {

constexpr u32 RDRAM_MIN      = nm::consts::Memory::kRdramMin;
constexpr u32 RDRAM_MAX      = nm::consts::Memory::kReadableEnd;  // 512 MB extended KSEG0 (arcade.h GAME_RAM_TOP)

constexpr u32 PAGE_STRIDE    = 0x38u;
constexpr u32 PAGE_COUNT     = 0x24u;
constexpr u32 PAGE_NAME      = 0x26u;
constexpr u32 SCREEN_STRIDE  = 0x138u;
constexpr u32 EMPTY_BOX_ADDR = nm::addr::empty_box_addr;
constexpr u32 ROSTER_TABLE   = nm::addr::roster_table;
constexpr u32 DUMMY_REC      = nm::addr::roster_dummy_costume_record;
constexpr u32 DUMMY_MOVES    = nm::addr::roster_dummy_moveset;
constexpr u32 REC_SIZE       = 0x4Eu;
constexpr u32 MOVES_SIZE     = 0xD8u;
constexpr u32 ORD_BENOIT     = 14u;
constexpr u16 ID_BENOIT_NEW  = 0x0205u;
constexpr u8  FOLDER_KEY_MARK0 = 0xF0u;
constexpr u8  FOLDER_KEY_MARK1 = 0x46u;
constexpr u8  FOLDER_KEY_LAST  = 0x80u;
constexpr u8  BUILTIN_KEY_ROW  = 0x80u;
constexpr u32 RTW_ID           = 0x00u;
constexpr u32 RTW_BASED_ON     = 0x02u;
constexpr u32 RTW_WEIGHT       = 0x04u;
constexpr u32 RTW_HEIGHT       = 0x06u;
constexpr u32 RTW_MUSIC        = 0x07u;
constexpr u32 RTW_VIDEO        = 0x08u;
constexpr u32 RTW_FLAGS        = 0x09u;
constexpr u32 RTW_NAME         = 0x0Bu;
constexpr u32 RTW_SHORT        = RTW_NAME + 0x15u;
constexpr u32 RTW_NICK         = RTW_SHORT + 0x0Bu;
constexpr u32 RTW_KEYS         = RTW_NICK + 0x11u;
constexpr u32 RTW_MOVES        = RTW_KEYS + 4u * 0x17u;
constexpr s32 WHOSE_UNKNOWN    = 0;
constexpr s32 WHOSE_GAME       = 1;
constexpr s32 WHOSE_ROW0       = 2;
constexpr s32 RV_N             = 256;
constexpr u32 STK_C_NAME       = 0x02u;
constexpr u32 STK_C_SHORT      = STK_C_NAME + 0x15u;
constexpr u32 STK_C_NICK       = STK_C_SHORT + 0x0Bu;
constexpr u32 STK_C_HEIGHT     = STK_C_NICK + 0x11u;
constexpr u32 STK_C_WEIGHT     = STK_C_HEIGHT + 1u;
constexpr u32 STK_C_MUSIC      = STK_C_WEIGHT + 2u;
constexpr u32 STK_C_VIDEO      = STK_C_MUSIC + 1u;
constexpr u32 STK_C_LOOKS      = STK_C_VIDEO + 1u;
constexpr u32 SAVE_PAGES     = 0x6C48u;
constexpr u32 SEL_PICKS      = nm::addr::select_picks;
constexpr u32 SEL_PICKS_N    = 50u;
constexpr u32 SEAT_MATCH_IDS = nm::addr::entrant_ids;
constexpr u32 SEAT_MATCH_IDS_N = 101u;
constexpr u32 TITLE_RECS     = nm::addr::title_records;
constexpr u32 SAVE_STORY     = static_cast<u32>(nm::field::SaveImage::story);
constexpr u32 SEAT_RECENT    = 300u;

struct RosterShare {
    u32 pages_tab_addr;
    u32 pages_n_addr;
    u32 ext_ord0;
    u32 n_stats;
    u32 ext_n;
    u32 ext_benoit;
    u32 ext_late0;
    u32 ext_all;
    u32 folder_max;
    u32 ext_rec_addr;
    u32 ext_moves_addr;
    u32 ext_builtin_ids_addr;
    u32 ext_rep_addr;
    u32 ext_mask_addr;
    u32 bs_on_addr;
    u32 benoit_built_addr;
    u32 folder_w_addr;
    u32 folder_n_addr;
    u32 seat_folder_addr;
    u32 seat_used_addr;
    u32 seat_tick_addr;
    u32 rtw_bytes;
    u32 jp_on_addr;
    u32 base_tab_addr;
    u32 rm_box_addr;
    u32 rm_boxes_addr;
    u32 rm_box_stride;
    u32 pages_built_addr;
    u32 ext_wrestlers_addr;
    u32 ext_late_addr;
    u32 ext_wrestler_stride;
    u32 ext_media_addr;
    u32 moveset_key_addr;
    u32 moveset_late0;
    u32 stock_w_addr;
    u32 stock_n_addr;
    u32 stock_of_ord_addr;
    u32 stock_of_ext_addr;
    u32 stock_exe_i_addr;
    u32 stock_twin_addr;
    u32 stock_said_addr;
    u32 stock_looks_said_addr;
    u32 stock_list_addr;
    u32 stock_photo_no_addr;
    u32 stock_built_moves_addr;
    u32 stk_bytes;
    u32 stk_costume;
    u32 stk_c_size;
    u32 stk_moves;
    u32 stock_app_of_field_addr;
    u32 ext_looks_key_addr;
    u32 parts_fields_addr;
    u32 stock_rom_rec_addr;
    u32 stock_model_a_addr;
    u32 stock_model_b_addr;
    u32 stock_un_a_addr;
    u32 stock_un_b_addr;
    u32 ext_built_addr;
    u32 folder_real_key_addr;
    u32 folder_whose_addr;
    u32 folder_list_addr;
    u32 ext_late_moveset_addr;
    u32 moveset_big_show;
    u32 stock_big_addr;
    u32 stock_photo_said_addr;
    u32 rv_id_addr;
    u32 rv_of_addr;
    u32 rv_n_addr;
    u32 ext_cap;
    u32 stk_c_photo_off;
    u32 folder_read_addr;
    u32 folder_total_addr;
    u32 staging_addr;
    u32 seat_busy_addr;
    u32 seat_probe_addr;
    u32 seats_taken_addr;
    u32 seats_given_back_addr;
    u32 seats_refused_addr;
    u32 seat_photo_dirty_addr;
    u32 max_pages;
    u32 nm_slot_wrestler_addr;
    u32 nm_slots_cap;
    u32 moveset_cells_addr;
    u32 moveset_ncells_addr;
    u32 movesets_n;
    u32 moveset_cells_stride;
    u32 list_buf_addr;
    u32 dbg_whose_addr;
    u32 dbg_moves_list_addr;
    u32 variant_qa_random_addr;
    u32 rm_id_addr;
    u32 rm_n_addr;
    u32 rm_qa_addr;
    u32 twin_list_addr;
    u32 twin_slots_addr;
    u32 twin_bits_addr;
    u32 twin_kind_addr;
    u32 sweep_bits_addr;
    u32 pages_flags_addr;
    u32 fn_arcade_rr_offer;
};

RosterShare g_share{};
std::atomic<bool> g_shared{false};
u8 g_rel_said[0x54][4]{};
bool g_stock_twin_photos_done = false;

constexpr u32 PAGE_LISTS      = nm::addr::page_lists;
constexpr s32 N_PAGES_STOCK   = 12;
constexpr s32 DEF_PAGES       = 13;
constexpr s32 WCW_PAGE        = 12;
constexpr s32 MAX_PAGES_CAP   = 32;
constexpr u8  PAGE_NO_RANDOM  = 1u;
constexpr u8  PAGE_CONT       = 0x80u;
constexpr s32 MAX_PACK_PAGES  = 128;
constexpr s32 PACK_MAX        = 8 + MAX_PACK_PAGES * 36;
constexpr s32 RING_W_STAGING  = 7;
constexpr s32 RING_W_ALL      = MAX_PAGES_CAP - 1;
constexpr s32 RM_BOXES_CAP    = 64;
constexpr u32 SELECT_PAGE_NAME_RDRAM  = 0x807F4000u; // 32 visible slots x 64 bytes in unused expansion RDRAM
constexpr u32 SELECT_PAGE_NAME_STRIDE = 64u;
constexpr s32 SELECT_PAGE_NAME_MAX_PX = 335;         // proportional font (0x8230) texel width budget for Superstar Select header (~same readability as 2P PRESS START)
constexpr u32 SELECT_PACK_NAME_RDRAM  = 0x807F4800u; // 64 bytes: Level-0 highlighted pack display name
constexpr u32 SELECT_PACK_COUNT_RDRAM = 0x807F4840u; // 32 bytes: Level-0 highlighted pack wrestler count label

struct LogicalPage {
    std::string base_name;
    std::string explicit_group;
    s32 part = 1;
    u8 flags = 0u;
    bool is_unlisted = false;
    bool is_custom_group = false;
    bool is_favorites = false;
    std::vector<u16> ids;
};

struct PackInfo {
    std::string name;
    bool is_mod = false;
    bool is_favorites = false;
    u8 section = 0u; // 0 = ROM/Game (and pinned Favorites at slot 0), 1 = Custom Group, 2 = Mod/Pack
    s32 first_logical = 0;
    s32 page_count = 0;
    s32 wrestler_count = 0;
    s32 level0_page = 0;
    s32 level0_slot = 0;
};

std::vector<LogicalPage> g_all_logical_pages;
std::vector<PackInfo> g_packs;

// Unbounded Creation Suite / Edit Stables select-box table (replaces the 12-entry RDRAM array at 0x80150508).
struct EditorSelectBox {
    s32 page_id = -1;
    s16 count = 0;
    s16 ids[9]{};
};
std::vector<EditorSelectBox> g_editor_boxes;
bool g_stable_layout_dirty = false;

// Snapshot of the 292 unpacked editor move slots so Edit Superstar can diff only the slots
// a player actually changed on imported wrestlers (preserving all other moves.json library anims).
struct EditorSlotSnap {
    u16 move = 0;
    u8 f2 = 0, f3 = 0, f4 = 0;
};
struct EditorProfileSnap {
    std::string name, short_name, nick;
    int height = 0, weight = 0, music = 0, video = 0;
};
u16 g_editor_active_sup = 0u;
s32 g_editor_active_cos = 0;
bool g_editor_snap_valid = false;
bool g_editor_prof_valid = false;
bool g_editor_cur_valid = false;
EditorSlotSnap g_editor_snap[292]{};
EditorSlotSnap g_editor_cur[292]{};
EditorProfileSnap g_editor_prof_snap{};

std::string editor_read_rdram_ascii(u32 addr, u32 max_len) {
    std::string out;
    out.reserve(max_len);
    for (u32 i = 0; i < max_len; ++i) {
        const char ch = static_cast<char>(nm::ref<u8>(addr + i));
        if (ch == '\0') break;
        out.push_back(ch);
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

inline bool is_game_ptr(u32 a);

EditorProfileSnap editor_read_profile(u32 rec_addr) {
    EditorProfileSnap p{};
    if (!is_game_ptr(rec_addr)) return p;
    p.name       = editor_read_rdram_ascii(rec_addr + static_cast<u32>(nm::field::RosterRecord::name), 20u);
    p.short_name = editor_read_rdram_ascii(rec_addr + static_cast<u32>(nm::field::RosterRecord::short_name), 10u);
    p.nick       = editor_read_rdram_ascii(rec_addr + static_cast<u32>(nm::field::RosterRecord::nickname), 16u);
    p.weight     = static_cast<int>(nm::ref<u16>(rec_addr + static_cast<u32>(nm::field::RosterRecord::weight)));
    p.height     = static_cast<int>(nm::ref<u8>(rec_addr + 0x4Au));
    p.music      = static_cast<int>(nm::ref<u8>(rec_addr + 0x4Bu));
    p.video      = static_cast<int>(nm::ref<u8>(rec_addr + static_cast<u32>(nm::field::RosterRecord::video)));
    return p;
}
s32 g_rom_pack_pages_n = 0;
s32 g_custom_pack_pages_n = 0;
s32 g_pack_pages_n = 0;
s32 g_sel_level = 1;          // 0 = Game/Pack Grid, 1 = Wrestler Grid
u64 g_select_prefetch_last_sig = 0u;
s32 g_sel_pack_page = 0;      // Current Level-0 pack grid page (0..=ROMs, next=Custom Groups, last=Mods)
s32 g_sel_active_pack = 0;    // Active PackInfo index while in Level 1
bool g_pack_ring_active = false;
s32 g_pack_ring_first = 0;
s32 g_pack_ring_count = 0;
bool g_pages_scoped_to_pack = false;
std::atomic<int> g_pack_select_opt{1};
bool g_gp_is_unlisted = false;
bool g_gp_is_custom_group = false;
bool g_gp_is_favorites = false;
std::string g_gp_explicit_group;

u8  g_jp_pack[PACK_MAX]{};
s32 g_jp_len = -1;
s32 g_json_cut = 0;
s32 g_ring_w = RING_W_STAGING;
s32 g_ring_half = RING_W_STAGING / 2;
s32 g_ring_on = 0;
s32 g_ring_total = 0;
s32 g_ring_page[MAX_PAGES_CAP]{};
s32 g_ring_shown = -1;
u16 g_gp_ids[9]{};
s32 g_gp_count = 0;
char g_gp_name[0x12]{};
std::string g_gp_base_name;
s32 g_gp_part = 1;
u8  g_gp_flags = 0u;
bool g_slot_has_ext_name[MAX_PAGES_CAP]{};
std::string g_slot_base_name[MAX_PAGES_CAP]{};
s32 g_slot_part[MAX_PAGES_CAP]{};
u16 g_fp_folder[MAX_PACK_PAGES * 9]{};
s32 g_fp_n = 0;
s32 g_gl_mode = 0;
s32 g_ring_want_k = -1;
s32 g_ring_slot_now = 0;
u8  g_rm_box_said[0x100]{};
bool g_rm_said_once = false;
u32 g_benoit_ver_built = 0u;
s32 g_bs_last = -1;
u16 g_rm_watch_last[32]{};
bool g_qa_seats_read = false;
s32 g_qa_seats_mode = 0;
s32 g_qa_seats_folder = 0;
s32 g_qa_seats_frames = 0;
bool g_qa_seats_done = false;

constexpr u32 MOVE_LISTS   = nm::addr::moveset_choice_tables;
constexpr u32 MATCH_LIST   = nm::addr::entrant_match_records;
constexpr u32 MATCH_IDS    = nm::addr::entrant_ids;
constexpr u32 MU_LAYOUTS   = nm::addr::moveset_slot_lists;
constexpr u32 MU_LISTS     = nm::addr::moveset_choice_tables;
constexpr u32 MU_RECIX     = nm::addr::match_setup_file_buffer;
constexpr u32 MU_FIXED     = nm::addr::mu_fixed;
constexpr u32 MU_DERIVED   = nm::addr::moveset_derived_table;
constexpr u32 MU_BITS16    = nm::addr::mu_bits16;
constexpr u32 MU_BITS32    = nm::addr::mu_bits32;
constexpr s32 MU_E         = 548;
constexpr s32 MU_BASE      = 292;
constexpr s32 ML_ENTRIES   = 292;
constexpr u32 ML_STRIDE    = 8u;
constexpr u8  ML_KEEP      = 0x80u;
constexpr s32 STOCK_LIST0  = 0x10000;
constexpr u32 MU_MOVE_BASE  = nm::addr::slot_moveset_move_ids;
constexpr u32 MU_RECIX_BASE = nm::addr::slot_move_variant_table;
constexpr u32 MU_NEXT_BASE  = nm::addr::slot_move_records;
constexpr u32 MU_REC_BASE   = nm::addr::slot_move_record_table;

constexpr s32 CLASS_WRESTLER  = 1;
constexpr s32 CLASS_WOMAN     = 2;
constexpr s32 CLASS_REFEREE   = 6;
constexpr s32 CLASS_ANNOUNCER = 5;
constexpr s32 CLASS_AUTHORITY = 8;
constexpr u16 ID_BENOIT       = 0x0201u;
constexpr s32 RM_MAX          = 0x100;

s32 g_cells_k = -1;
u16 g_cells_was[16]{};
u32 g_menu_moves = 0u;
s32 g_menu_list = -1;
u32 g_menu_slots = 0u;
u32 g_menu_abil = 0u;
s32 g_match_list = -1;
s32 g_match_slot = -1;
u32 g_match_bits = 0u;
u32 g_match_b38 = 0u;
u32 g_match_moves = 0u;
u16 g_match_b3c = 0u;
s32 g_twin_on = -1;
bool g_twin_ready = false;
bool g_sweeping = false;
bool g_swept = false;

// Reads an unsigned mod configuration value by key (number or boolean), or returns the fallback.
u32 roster_config_u32(const char* key, u32 fallback) {
    const recomp::config::ConfigValueVariant v = recomp::mods::get_mod_config_value("nomercy_arcade", key);
    if (const uint32_t* u = std::get_if<uint32_t>(&v)) return *u;
    if (const double* d = std::get_if<double>(&v)) return static_cast<u32>(static_cast<s32>(*d));
    if (const bool* b = std::get_if<bool>(&v)) return *b ? 1u : 0u;
    return fallback;
}

// True when the address lies inside the emulated game RAM window.
inline bool is_game_ptr(u32 a) { return a >= RDRAM_MIN && a < RDRAM_MAX; }

// Typed view of menu screen record idx in nm::addr::menu_records.
inline nm::view::MenuScreenView menu_screen_view(s32 idx) {
    return nm::view::MenuScreenView(nm::addr::menu_records + static_cast<u32>(idx) * SCREEN_STRIDE);
}

// Typed view of championship record idx in nm::addr::title_records.
inline nm::view::TitleRecordView title_record_view(u32 idx) {
    return nm::view::TitleRecordView(TITLE_RECS + 0x34u * idx);
}

// Pointer from the game's roster table for a stock ordinal and costume.
inline u32 table_struct(s32 ord, s32 c) {
    return nm::ref<u32>(ROSTER_TABLE + 16u * static_cast<u32>(ord) + 4u * static_cast<u32>(c));
}

// Puts wrestler folder f into seat s: records the folder and the current tick, and copies the folder's
// wrestler block into the seat's game RAM row.
inline void seat_fill_native(s32 s, s32 f) {
    nm::ref<u32>(g_share.seat_folder_addr + 4u * static_cast<u32>(s)) = static_cast<u32>(f);
    nm::ref<u32>(g_share.seat_used_addr + 4u * static_cast<u32>(s)) = nm::ref<u32>(g_share.seat_tick_addr);
    uint8_t buf[4096];
    const size_t n = arcade_wrestler_get_native(f, buf, sizeof(buf));
    const u32 dst = g_share.folder_w_addr + static_cast<u32>(s) * g_share.rtw_bytes;
    const size_t lim = n < g_share.rtw_bytes ? n : g_share.rtw_bytes;
    for (size_t i = 0; i < lim; i++) nm::ref<u8>(dst + static_cast<u32>(i)) = buf[i];
}

// Number of extension roster entries (built-ins plus seated folders). On first use it also counts the
// wrestler folders, decides whether there are more folders than seats ("staging") and fills the
// initial seats.
inline s32 ext_total_native() {
    if (is_game_ptr(g_share.folder_read_addr) && nm::ref<u32>(g_share.folder_read_addr) == 0u) {
        nm::ref<u32>(g_share.folder_read_addr) = 1u;
        const s32 n = arcade_wrestler_count_native();
        const s32 total = n > 0 ? n : 0;
        const s32 seats = static_cast<s32>(g_share.folder_max);
        const s32 stg = total > seats ? 1 : 0;
        nm::ref<u32>(g_share.folder_total_addr) = static_cast<u32>(total);
        nm::ref<u32>(g_share.staging_addr) = static_cast<u32>(stg);
        for (s32 s = 0; s < seats; s++) nm::ref<u32>(g_share.seat_folder_addr + 4u * static_cast<u32>(s)) = 0xFFFFFFFFu;
        const s32 fn0 = stg ? seats : total;
        nm::ref<u32>(g_share.folder_n_addr) = static_cast<u32>(fn0);
        for (s32 i = 0; i < fn0; i++) seat_fill_native(i, i);
        if (stg) arcade_seat_note_native(1, seats, total, 0);
    }
    s32 fn = nm::ref<s32>(g_share.folder_n_addr);
    if (fn < 0) fn = 0;
    if (static_cast<u32>(fn) > g_share.folder_max) fn = static_cast<s32>(g_share.folder_max);
    return static_cast<s32>(g_share.ext_all) + fn;
}

// True when extension entry k is switched on: a folder seat that is occupied, or a built-in that is
// not replaced and whose bit in the enable mask is set (the Benoit entry needs Big Show on and his
// record built).
inline bool ext_wanted_native(s32 k) {
    if (k >= static_cast<s32>(g_share.ext_all)) {
        const u32 seat = static_cast<u32>(k) - g_share.ext_all;
        return nm::ref<s32>(g_share.seat_folder_addr + 4u * seat) >= 0;
    }
    const s8 rep = nm::ref<s8>(g_share.ext_rep_addr + static_cast<u32>(k));
    if (rep > 0) return false;
    const u64 mask = (static_cast<u64>(static_cast<u32>(nm::ref<u32>(g_share.ext_mask_addr))) << 32) |
                     static_cast<u64>(static_cast<u32>(nm::ref<u32>(g_share.ext_mask_addr + 4u)));
    if (k >= static_cast<s32>(g_share.ext_late0)) {
        return (((mask >> 6) >> static_cast<u32>(k - static_cast<s32>(g_share.ext_late0))) & 1u) != 0u;
    }
    if (k == static_cast<s32>(g_share.ext_benoit)) {
        return nm::ref<u32>(g_share.bs_on_addr) != 0u && nm::ref<u32>(g_share.benoit_built_addr) != 0u;
    }
    return ((mask >> static_cast<u32>(k)) & 1u) != 0u;
}

// Extension index for a roster ordinal, or -1 if it is not a live extension entry; touching a folder
// seat refreshes its last-used tick.
inline s32 ext_index_native(s32 ord) {
    if (!g_shared.load(std::memory_order_acquire)) return -1;
    const u32 k = static_cast<u32>(ord - static_cast<s32>(g_share.ext_ord0));
    if (!(k < static_cast<u32>(ext_total_native()) && ext_wanted_native(static_cast<s32>(k)))) return -1;
    if (k >= g_share.ext_all) {
        const u32 seat = k - g_share.ext_all;
        nm::ref<u32>(g_share.seat_used_addr + 4u * seat) = nm::ref<u32>(g_share.seat_tick_addr);
    }
    return static_cast<s32>(k);
}

// Wrestler id of extension entry k: from the folder block for seats, else from the built-in id table.
inline u16 ext_id_native(s32 k) {
    if (k >= static_cast<s32>(g_share.ext_all)) {
        const u32 seat = static_cast<u32>(k) - g_share.ext_all;
        const u32 w = g_share.folder_w_addr + seat * g_share.rtw_bytes;
        return static_cast<u16>((static_cast<u32>(static_cast<u8>(nm::ref<u8>(w))) << 8) | static_cast<u8>(nm::ref<u8>(w + 1u)));
    }
    return nm::ref<u16>(g_share.ext_builtin_ids_addr + 2u * static_cast<u32>(k));
}

// Address of Superstar Select page p in the shared page table.
inline u32 page_addr(s32 p) {
    return g_share.pages_tab_addr + static_cast<u32>(p) * PAGE_STRIDE;
}

// Finds the page and box holding a wrestler id, scanning pages forward or backward. Returns (page <<
// 8) | box, or -1.
s32 page_of_impl(u32 id, bool back) {
    if (!g_shared.load(std::memory_order_acquire)) return -1;
    const s32 pages_n = nm::ref<s32>(g_share.pages_n_addr);
    const u16 want = static_cast<u16>(id);
    for (s32 k = 0; k < pages_n; k++) {
        const s32 p = back ? (pages_n - 1 - k) : k;
        const u32 pg = page_addr(p);
        const s32 cnt = static_cast<s32>(static_cast<u16>(nm::ref<u16>(pg + PAGE_COUNT)));
        for (s32 i = 0; i < cnt && i < 9; i++) {
            if (nm::ref<u16>(pg + 4u * static_cast<u32>(i)) == want) {
                return (p << 8) | i;
            }
        }
    }
    return -1;
}

// Packs one stock, built-in native-skeleton, or edit wrestler's four costume records (and moveset)
// into the save image / edit save buffer / wrestler.override.json; `write` also writes the save.
void save_one_impl(u32 id, bool write) {
    const s32 ord = native::roster_id_to_ord(id);
    if (ord >= static_cast<s32>(g_share.ext_ord0)) {
        const s32 k = ext_index_native(ord);
        if (write && k >= 0 && k < static_cast<s32>(g_share.ext_all) &&
            arcade_builtin_is_native_editable(static_cast<uint16_t>(id))) {
            // Built-in No Mercy Plus V3 / Benoit wrestlers (native No Mercy skeleton): persist full edits
            // (profile, 4 attires, extended caw_parts, moveset/params/style/allies) to wrestler.override.json.
            native::caw_sidecar_save(0);
            native::caw_save_builtin_override(id, ord, true);
            native::roster_clear_stock_moves_list(ord);
        } else if (write) {
            // Imported non-No-Mercy-skeleton wrestlers (Revenge, WM2000, VPW2, VPW64, World Tour, Mods,
            // plus non-NM built-in ports): persist packed moveset (Style/Params/Allies) to wrestler.override.json
            // and only player-modified move slots to moves.override.json so untouched library animations stay intact.
            const u32 mov_addr = native::roster_moves(ord);
            if (is_game_ptr(mov_addr)) {
                uint8_t moves216[MOVES_SIZE]{};
                for (u32 b = 0; b < MOVES_SIZE; b++) moves216[b] = nm::ref<u8>(mov_addr + b);
                std::vector<ArcadeMoveSlotPatch> patches;
                const u16 wid = static_cast<u16>(id & 0x0FFFu);
                if (g_editor_snap_valid && g_editor_cur_valid && g_editor_active_sup == wid) {
                    for (int s = 0; s < 292; s++) {
                        const auto& a = g_editor_snap[s];
                        const auto& b = g_editor_cur[s];
                        if (a.move != b.move || a.f2 != b.f2 || a.f3 != b.f3 || a.f4 != b.f4) {
                            patches.push_back(ArcadeMoveSlotPatch{
                                static_cast<uint16_t>(s), b.move, b.f2, b.f3, b.f4
                            });
                            g_editor_snap[s] = b;
                        }
                    }
                }
                ArcadeProfilePatch prof_patch{};
                bool has_prof_diff = false;
                if (g_editor_prof_valid && g_editor_active_sup == wid) {
                    const u32 rec_addr = static_cast<u32>(native::roster_record(ord, g_editor_active_cos & 3));
                    if (is_game_ptr(rec_addr)) {
                        const EditorProfileSnap cur_p = editor_read_profile(rec_addr);
                        if (cur_p.name != g_editor_prof_snap.name) { prof_patch.has_name = true; prof_patch.name = cur_p.name; has_prof_diff = true; }
                        if (cur_p.short_name != g_editor_prof_snap.short_name) { prof_patch.has_short_name = true; prof_patch.short_name = cur_p.short_name; has_prof_diff = true; }
                        if (cur_p.nick != g_editor_prof_snap.nick) { prof_patch.has_nick = true; prof_patch.nick = cur_p.nick; has_prof_diff = true; }
                        if (cur_p.height != g_editor_prof_snap.height) { prof_patch.has_height = true; prof_patch.height = cur_p.height; has_prof_diff = true; }
                        if (cur_p.weight != g_editor_prof_snap.weight) { prof_patch.has_weight = true; prof_patch.weight = cur_p.weight; has_prof_diff = true; }
                        if (cur_p.music != g_editor_prof_snap.music) { prof_patch.has_music = true; prof_patch.music = cur_p.music; has_prof_diff = true; }
                        if (cur_p.video != g_editor_prof_snap.video) { prof_patch.has_video = true; prof_patch.video = cur_p.video; has_prof_diff = true; }
                        if (has_prof_diff) g_editor_prof_snap = cur_p;
                    }
                }
                arcade_save_folder_moves_override(wid, moves216, patches, has_prof_diff ? &prof_patch : nullptr);
            }
        }
        return;
    }
    if (ord < 0x54) {
        const u32 dst = static_cast<u32>(nm::save_image()) + static_cast<u32>(ord * 0x114 - 0x114);
        for (s32 c = 0; c < 4; c++) {
            const u32 rec = static_cast<u32>(native::roster_record(ord, c));
            native::hooks_pack_record(dst + 0x44u * static_cast<u32>(c), rec);
        }
        if (ord >= 0x41) {
            const s32 ord2 = native::roster_id_to_ord(id);
            const u32 mov = native::roster_moves(ord2);
            native::hooks_pack_moves(static_cast<s32>(static_cast<u32>(nm::save_image()) + static_cast<u32>(ord * 0xDC + 0x2314)), mov);
        }
        if (write) {
            native::gameplay_save_write();
            native::caw_sidecar_save(0);                                       // [CAW-EXT S3]
            if (ord >= 0x41) {
                native::caw_sync_folders(0, true);
            } else if (ord >= 1) {
                // Stock No Mercy wrestler (ord 1..64): FlashRAM holds profile & 4 attires; persist edited
                // moveset/params/style/allies to wrestler.override.json so they survive restarts.
                native::caw_save_builtin_override(id, ord, false);
                native::roster_clear_stock_moves_list(ord);
            }
        }
    } else {
        const u32 buf = static_cast<u32>(nm::pak_buffer());
        const u32 dst = buf + static_cast<u32>(ord * 0x114 - 0x5A90);
        for (s32 c = 0; c < 4; c++) {
            const u32 rec = static_cast<u32>(native::roster_record(ord, c));
            native::hooks_pack_record(dst + 0x44u * static_cast<u32>(c), rec);
        }
        const s32 ord2 = native::roster_id_to_ord(id);
        const u32 mov = native::roster_moves(ord2);
        native::hooks_pack_moves(buf + static_cast<u32>(ord * 0xDC - 0x34C8), mov);
    }
}

// Export called by the mod with a table of 100 values; caches them once the key addresses validate and
// publishes the page table base.
void roster_bind_impl(const u32* tab) {
    RosterShare s{};
    s.pages_tab_addr         = tab[0];
    s.pages_n_addr           = tab[1];
    s.ext_ord0               = tab[2];
    s.n_stats                = tab[3];
    s.ext_n                  = tab[4];
    s.ext_benoit             = tab[5];
    s.ext_late0              = tab[6];
    s.ext_all                = tab[7];
    s.folder_max             = tab[8];
    s.ext_rec_addr           = tab[9];
    s.ext_moves_addr         = tab[10];
    s.ext_builtin_ids_addr   = tab[11];
    s.ext_rep_addr           = tab[12];
    s.ext_mask_addr          = tab[13];
    s.bs_on_addr             = tab[14];
    s.benoit_built_addr      = tab[15];
    s.folder_w_addr          = tab[16];
    s.folder_n_addr          = tab[17];
    s.seat_folder_addr       = tab[18];
    s.seat_used_addr         = tab[19];
    s.seat_tick_addr         = tab[20];
    s.rtw_bytes              = tab[21];
    s.jp_on_addr             = tab[22];
    s.base_tab_addr          = tab[23];
    s.rm_box_addr            = tab[24];
    s.rm_boxes_addr          = tab[25];
    s.rm_box_stride          = tab[26];
    s.pages_built_addr       = tab[27];
    s.ext_wrestlers_addr     = tab[28];
    s.ext_late_addr          = tab[29];
    s.ext_wrestler_stride    = tab[30];
    s.ext_media_addr         = tab[31];
    s.moveset_key_addr       = tab[32];
    s.moveset_late0          = tab[33];
    s.stock_w_addr           = tab[34];
    s.stock_n_addr           = tab[35];
    s.stock_of_ord_addr      = tab[36];
    s.stock_of_ext_addr      = tab[37];
    s.stock_exe_i_addr       = tab[38];
    s.stock_twin_addr        = tab[39];
    s.stock_said_addr        = tab[40];
    s.stock_looks_said_addr  = tab[41];
    s.stock_list_addr        = tab[42];
    s.stock_photo_no_addr    = tab[43];
    s.stock_built_moves_addr = tab[44];
    s.stk_bytes              = tab[45];
    s.stk_costume            = tab[46];
    s.stk_c_size             = tab[47];
    s.stk_moves              = tab[48];
    s.stock_app_of_field_addr = tab[49];
    s.ext_looks_key_addr     = tab[50];
    s.parts_fields_addr      = tab[51];
    s.stock_rom_rec_addr     = tab[52];
    s.stock_model_a_addr     = tab[53];
    s.stock_model_b_addr     = tab[54];
    s.stock_un_a_addr        = tab[55];
    s.stock_un_b_addr        = tab[56];
    s.ext_built_addr         = tab[57];
    s.folder_real_key_addr   = tab[58];
    s.folder_whose_addr      = tab[59];
    s.folder_list_addr       = tab[60];
    s.ext_late_moveset_addr  = tab[61];
    s.moveset_big_show       = tab[62];
    s.stock_big_addr         = tab[63];
    s.stock_photo_said_addr  = tab[64];
    s.rv_id_addr             = tab[65];
    s.rv_of_addr             = tab[66];
    s.rv_n_addr              = tab[67];
    s.ext_cap                = tab[68];
    s.stk_c_photo_off        = tab[69];
    s.folder_read_addr       = tab[70];
    s.folder_total_addr      = tab[71];
    s.staging_addr           = tab[72];
    s.seat_busy_addr         = tab[73];
    s.seat_probe_addr        = tab[74];
    s.seats_taken_addr       = tab[75];
    s.seats_given_back_addr  = tab[76];
    s.seats_refused_addr     = tab[77];
    s.seat_photo_dirty_addr  = tab[78];
    s.max_pages              = tab[79];
    s.nm_slot_wrestler_addr  = tab[80];
    s.nm_slots_cap           = tab[81];
    s.moveset_cells_addr     = tab[82];
    s.moveset_ncells_addr    = tab[83];
    s.movesets_n             = tab[84];
    s.moveset_cells_stride   = tab[85];
    s.list_buf_addr          = tab[86];
    s.dbg_whose_addr         = tab[87];
    s.dbg_moves_list_addr    = tab[88];
    s.variant_qa_random_addr = tab[89];
    s.rm_id_addr             = tab[90];
    s.rm_n_addr              = tab[91];
    s.rm_qa_addr             = tab[92];
    s.twin_list_addr         = tab[93];
    s.twin_slots_addr        = tab[94];
    s.twin_bits_addr         = tab[95];
    s.twin_kind_addr         = tab[96];
    s.sweep_bits_addr        = tab[97];
    s.pages_flags_addr       = tab[98];
    s.fn_arcade_rr_offer     = tab[99];
    if (!is_game_ptr(s.pages_tab_addr) || !is_game_ptr(s.pages_n_addr) ||
        !is_game_ptr(s.ext_rec_addr) || !is_game_ptr(s.ext_moves_addr) ||
        !is_game_ptr(s.ext_builtin_ids_addr) || !is_game_ptr(s.ext_rep_addr) ||
        !is_game_ptr(s.ext_mask_addr) || !is_game_ptr(s.bs_on_addr) ||
        !is_game_ptr(s.benoit_built_addr) || !is_game_ptr(s.folder_w_addr) ||
        !is_game_ptr(s.folder_n_addr) || !is_game_ptr(s.seat_folder_addr) ||
        !is_game_ptr(s.seat_used_addr) || !is_game_ptr(s.seat_tick_addr) ||
        !is_game_ptr(s.jp_on_addr) || !is_game_ptr(s.base_tab_addr) ||
        !is_game_ptr(s.rm_box_addr) || !is_game_ptr(s.rm_boxes_addr) ||
        !is_game_ptr(s.pages_built_addr) || !is_game_ptr(s.ext_wrestlers_addr) ||
        !is_game_ptr(s.moveset_key_addr) || !is_game_ptr(s.stock_w_addr) ||
        !is_game_ptr(s.ext_looks_key_addr)) {
        return;
    }
    if (!s.ext_ord0) s.ext_ord0 = 102u;
    if (!s.n_stats) s.n_stats = 256u;
    g_share = s;
    lift_bases.roster_pages_tab = s.pages_tab_addr;
    g_shared.store(true, std::memory_order_release);
}

// Puts the remembered boxes of removed wrestlers back onto save page p: each is re-inserted at its old
// position (or appended when `rest` is set) and marked as used.
void rm_boxes_back_native(s32 p, u32 sv, u32& n, bool rest) {
    const s32 count = nm::ref<s32>(g_share.rm_boxes_addr);
    const u32 stride = g_share.rm_box_stride;
    for (u32 b = 0; b < 9u; b++) {
        for (s32 k = 0; k < count; k++) {
            const u32 rec = g_share.rm_box_addr + static_cast<u32>(k) * stride;
            if (static_cast<s32>(static_cast<u8>(nm::ref<u8>(rec + 0u))) != p ||
                static_cast<u32>(static_cast<u8>(nm::ref<u8>(rec + 1u))) != b ||
                nm::ref<u8>(rec + 3u) != 0u) {
                continue;
            }
            if ((!rest && b > n) || n >= 9u) return;
            nm::ref<u8>(sv + 0xEu + n) = nm::ref<u8>(rec + 2u);
            n++;
            nm::ref<u8>(rec + 3u) = 1u;
        }
    }
}

// True when Big Show is on and the extension Benoit ordinal appears on one of the select pages.
bool benoit_swapped_native() {
    if (nm::ref<u32>(g_share.bs_on_addr) == 0u) return false;
    const u16 want = static_cast<u16>(g_share.ext_ord0 + g_share.ext_benoit);
    for (s32 p = 0; p < 13; p++) {
        const u32 pg = page_addr(p);
        const s32 cnt = static_cast<s32>(static_cast<u16>(nm::ref<u16>(pg + PAGE_COUNT)));
        for (s32 i = 0; i < 9 && i < cnt; i++) {
            if (nm::ref<u16>(pg + 4u * static_cast<u32>(i) + 2u) == want) return true;
        }
    }
    return false;
}

}  // namespace

namespace native {
void roster_ext_build_all_impl(void);
s32 seat_take_native(s32 f);
namespace {
void load_logical_page_into_slot_native(s32 j, s32 k);
bool box_ok_native(u16 id);
}
}

// Export wrapper: build every extension roster record and moveset.
static void roster_ext_build_all_export(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::roster_ext_build_all_impl();
}

// Export wrapper: give a wrestler folder a seat; returns the seat or -1.
static void roster_seat_take_export(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    const s32 f = _arg<0, s32>(rdram, ctx);
    _return<s32>(ctx, native::seat_take_native(f));
}

// Export wrapper: number of removed wrestlers.
static void roster_removed_n_export(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    _return<s32>(ctx, native::roster_removed_n());
}

// Export wrapper: removed-wrestler QA flags.
static void roster_removed_qa_export(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    _return<s32>(ctx, native::roster_removed_qa());
}

// Export wrapper: is this wrestler id removed?
static void roster_id_removed_export(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    _return<s32>(ctx, native::roster_id_removed(_arg<0, u32>(rdram, ctx)));
}

// Export wrapper: is this wrestler id available on the roster?
static void roster_id_on_export(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    _return<s32>(ctx, native::roster_id_on(_arg<0, u32>(rdram, ctx)));
}

// Export wrapper: nth stand-in for a removed wrestler.
static void roster_stand_in_export(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    _return<u32>(ctx, native::roster_stand_in(_arg<0, u32>(rdram, ctx), _arg<1, s32>(rdram, ctx)));
}

// Export wrapper: folder number behind a wrestler id.
static void roster_folder_number_export(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    _return<u32>(ctx, native::roster_folder_number(_arg<0, u32>(rdram, ctx)));
}

// Export wrapper: weight class of a wrestler id.
static void roster_class_export(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    _return<s32>(ctx, native::roster_class(static_cast<u16>(_arg<0, u32>(rdram, ctx))));
}

// Export wrapper: should this wrestler be left out of random draws?
static void roster_not_drawn_export(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    _return<s32>(ctx, native::roster_not_drawn(static_cast<u16>(_arg<0, u32>(rdram, ctx))));
}

// Export wrapper: are two wrestlers rivals?
static void roster_rivals_export(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    _return<s32>(ctx, native::roster_rivals(static_cast<u16>(_arg<0, u32>(rdram, ctx)),
                                            static_cast<u16>(_arg<1, u32>(rdram, ctx))));
}

// Export wrapper: folder index for a roster ordinal.
static void roster_folder_of_ord_export(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    _return<s32>(ctx, native::roster_folder_of_ord(_arg<0, u32>(rdram, ctx)));
}

// Export wrapper: roster ordinal for a folder index.
static void roster_ord_of_folder_export(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    _return<s32>(ctx, native::roster_ord_of_folder(_arg<0, s32>(rdram, ctx)));
}

// Export wrapper: wrestler id of the r-th folder.
static void roster_folder_id_at_export(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    _return<u32>(ctx, native::roster_folder_id_at(_arg<0, u32>(rdram, ctx)));
}

// Export wrapper: does this id belong to a wrestler folder?
static void roster_is_folder_id_export(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    _return<s32>(ctx, native::roster_is_folder_id(_arg<0, u32>(rdram, ctx)));
}

// Export wrapper: random roster ordinal.
static void roster_random_ord_export(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    _return<s32>(ctx, native::roster_random_ord(_arg<0, s32>(rdram, ctx)));
}

// Export wrapper: were the select pages loaded from the pages file?
static void roster_pages_from_file_export(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    _return<s32>(ctx, native::roster_pages_from_file());
}

// Export wrapper: copy the select boxes into the Rumble entrant list.
static void roster_boxes_to_rumble_export(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    _return<s32>(ctx, native::roster_boxes_to_rumble());
}

// Export wrapper: per-frame roster upkeep (64-bit enable mask in two halves, media flag).
static void roster_frame_export(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    const u32 hi = _arg<0, u32>(rdram, ctx);
    const u32 lo = _arg<1, u32>(rdram, ctx);
    const s32 media = _arg<2, s32>(rdram, ctx);
    native::roster_frame((static_cast<u64>(hi) << 32) | static_cast<u64>(lo), media);
}

// Export wrapper: per-frame roster menu upkeep.
static void roster_menus_frame_export(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::roster_menus_frame();
}

namespace native {
void bind_roster_share(const unsigned int* ptrs) {
    roster_bind_impl(ptrs);
}
}  // namespace native

// Registers all roster exports with the overlay system.
void arcade_roster_register_exports() {
    recomp::overlays::register_base_export("recomp_arcade_roster_ext_build_all", roster_ext_build_all_export);
    recomp::overlays::register_base_export("recomp_arcade_roster_seat_take", roster_seat_take_export);
    recomp::overlays::register_base_export("recomp_arcade_roster_removed_n", roster_removed_n_export);
    recomp::overlays::register_base_export("recomp_arcade_roster_removed_qa", roster_removed_qa_export);
    recomp::overlays::register_base_export("recomp_arcade_roster_id_removed", roster_id_removed_export);
    recomp::overlays::register_base_export("recomp_arcade_roster_id_on", roster_id_on_export);
    recomp::overlays::register_base_export("recomp_arcade_roster_stand_in", roster_stand_in_export);
    recomp::overlays::register_base_export("recomp_arcade_roster_folder_number", roster_folder_number_export);
    recomp::overlays::register_base_export("recomp_arcade_roster_class", roster_class_export);
    recomp::overlays::register_base_export("recomp_arcade_roster_not_drawn", roster_not_drawn_export);
    recomp::overlays::register_base_export("recomp_arcade_roster_rivals", roster_rivals_export);
    recomp::overlays::register_base_export("recomp_arcade_roster_folder_of_ord", roster_folder_of_ord_export);
    recomp::overlays::register_base_export("recomp_arcade_roster_ord_of_folder", roster_ord_of_folder_export);
    recomp::overlays::register_base_export("recomp_arcade_roster_folder_id_at", roster_folder_id_at_export);
    recomp::overlays::register_base_export("recomp_arcade_roster_is_folder_id", roster_is_folder_id_export);
    recomp::overlays::register_base_export("recomp_arcade_roster_random_ord", roster_random_ord_export);
    recomp::overlays::register_base_export("recomp_arcade_roster_pages_from_file", roster_pages_from_file_export);
    recomp::overlays::register_base_export("recomp_arcade_roster_boxes_to_rumble", roster_boxes_to_rumble_export);
    recomp::overlays::register_base_export("recomp_arcade_roster_frame", roster_frame_export);
    recomp::overlays::register_base_export("recomp_arcade_roster_menus_frame", roster_menus_frame_export);
}

namespace native {

// func_8000AE38 replacement: roster ordinal to wrestler id - edit wrestlers map to 0xB01.., stock
// ordinals read the game table, extension ordinals come from the extension list (0 if not live).
u32 roster_ord_to_id(s32 ord) {
    if (static_cast<u32>(ord - 0x54) < 0x12u) return static_cast<u32>(ord + 0xAAD);
    if (static_cast<u32>(ord - 1) < 0x53u) return nm::ref<u16>(table_struct(ord, 0));
    const s32 k = ext_index_native(ord);
    return k >= 0 ? static_cast<u32>(ext_id_native(k)) : 0u;
}

// func_8000B4B8 replacement: costume record pointer for an ordinal and costume (edit wrestler block,
// extension block or stock block; a dummy record when out of range).
s32 roster_record(s32 ord, s32 c) {
    const u32 caw = static_cast<u32>(nm::edit_records());
    if (static_cast<u32>(ord - 0x54) < 0x12u && caw != 0u) {
        return static_cast<s32>(caw + static_cast<u32>(((ord - 0x54) * 4 + (c & 3)) * REC_SIZE));
    }
    const s32 k = ext_index_native(ord);
    if (k >= 0) {
        return static_cast<s32>(g_share.ext_rec_addr + static_cast<u32>((k * 4 + (c & 3)) * REC_SIZE));
    }
    const u32 base = static_cast<u32>(nm::costume_records());
    if (ord < 1 || base == 0u || ord >= 0x55) return static_cast<s32>(DUMMY_REC);
    return static_cast<s32>(base + static_cast<u32>((ord * 4 + (c & 3)) * REC_SIZE));
}

// func_8000B560 replacement: moveset pointer for an ordinal (edit, extension or stock; a dummy moveset
// when out of range).
s32 roster_moves(s32 ord) {
    const u32 caw = static_cast<u32>(nm::edit_movesets());
    if (static_cast<u32>(ord - 0x54) < 0x12u && caw != 0u) {
        return static_cast<s32>(caw + static_cast<u32>((ord - 0x54) * MOVES_SIZE));
    }
    const s32 k = ext_index_native(ord);
    if (k >= 0) {
        return static_cast<s32>(g_share.ext_moves_addr + static_cast<u32>(k * MOVES_SIZE));
    }
    const u32 base = static_cast<u32>(nm::movesets());
    if (ord < 1 || base == 0u || ord >= 0x55) return static_cast<s32>(DUMMY_MOVES);
    return static_cast<s32>(base + static_cast<u32>(ord * MOVES_SIZE));
}

// func_8000A6DC replacement: page/box of a wrestler, scanning forward.
s32 roster_page_of_fwd(s32 id) {
    return page_of_impl(static_cast<u32>(id), false);
}

// func_8000A758 replacement: page/box of a wrestler, scanning backward.
s32 roster_page_of_back(s32 id) {
    return page_of_impl(static_cast<u32>(id), true);
}

// func_8000A7D8 replacement: pointer to box i of page p, or the game's empty box when out of range.
s32 roster_page_box(u32 p, s32 i) {
    if (!g_shared.load(std::memory_order_acquire)) return static_cast<s32>(EMPTY_BOX_ADDR);
    const u32 pages_n = nm::ref<u32>(g_share.pages_n_addr);
    if (p >= pages_n || i < 0 || i >= 9) return static_cast<s32>(EMPTY_BOX_ADDR);
    const u32 pg = page_addr(static_cast<s32>(p));
    if (i >= static_cast<s32>(static_cast<u16>(nm::ref<u16>(pg + PAGE_COUNT)))) return static_cast<s32>(EMPTY_BOX_ADDR);
    return static_cast<s32>(pg + 4u * static_cast<u32>(i));
}

// func_800E4450 replacement: allocates (once) the per-ordinal menu stats data and index tables sized
// for the extended roster, then resets the index to identity order.
void roster_stats_alloc(void) {
    const u32 n_stats = g_share.n_stats;
    if (static_cast<u32>(nm::superstar_extra_data_block()) == 0u) {
        const u32 data = native::mem_heap_alloc(n_stats * 10u).a;
        nm::superstar_extra_data_block() = static_cast<s32>(data);
        const u32 idx = native::mem_heap_alloc(n_stats).a;
        nm::superstar_side_table_b() = static_cast<s32>(idx);
    }
    native::util_empty_800E450C();
    const u32 idx_tab = static_cast<u32>(nm::superstar_side_table_b());
    for (u32 i = 0; i < n_stats; i++) {
        nm::ref<u8>(idx_tab + i) = static_cast<u8>(i);
    }
}

// func_800E3020 replacement: writes the twelve stock select pages into the save image - page names and
// stock ordinals only, undoing the Benoit/Big Show swap and putting removed wrestlers' boxes back in
// their old places.
void roster_pages_to_save(void) {
    if (!g_shared.load(std::memory_order_acquire)) return;
    u32 sv = static_cast<u32>(nm::save_image()) + SAVE_PAGES;
    native::mem_zero_bytes(sv, 0x114u);
    const s32 rm_cnt = nm::ref<s32>(g_share.rm_boxes_addr);
    const u32 rm_stride = g_share.rm_box_stride;
    for (s32 k = 0; k < rm_cnt; k++) {
        nm::ref<u8>(g_share.rm_box_addr + static_cast<u32>(k) * rm_stride + 3u) = 0u;
    }
    const bool jp_on = nm::ref<u32>(g_share.jp_on_addr) != 0u;
    const bool sw = !jp_on && benoit_swapped_native();
    const s32 ext_end = static_cast<s32>(g_share.ext_ord0) + ext_total_native();
    // One 0x17-byte save row per page: packed name, then up to nine stock ordinals.
    for (s32 p = 0; p < 12; p++, sv += 0x17u) {
        const u32 pg = jp_on ? (g_share.base_tab_addr + static_cast<u32>(p) * PAGE_STRIDE) : page_addr(p);
        native::tfs_pack_text_7bit(sv, P<u8>(pg + PAGE_NAME), 0x10u);
        u32 n = 0;
        for (u32 i = 0; i < 9u; i++) {
            if (!jp_on) rm_boxes_back_native(p, sv, n, false);
            u32 o = static_cast<u16>(nm::ref<u16>(pg + 4u * i + 2u)) & 0xFFu;
            if (sw && o == ORD_BENOIT) continue;
            if (sw && o == (g_share.ext_ord0 + g_share.ext_benoit)) o = ORD_BENOIT;
            if (o == 0u || (static_cast<s32>(o) >= static_cast<s32>(g_share.ext_ord0) && static_cast<s32>(o) < ext_end)) continue;
            if (n < 9u) {
                nm::ref<u8>(sv + 0xEu + n) = static_cast<u8>(o);
                n++;
            }
        }
        if (!jp_on) rm_boxes_back_native(p, sv, n, true);
    }
    // Persist user Edit Stables swaps/renames across ALL logical pages (including Revenge/WM2000/VPW2/Mods)
    // in <save>.career.json so they survive pack switching and restarts!
    if (g_stable_layout_dirty && !g_all_logical_pages.empty()) {
        auto& st = native::save_store();
        st.stable_pages.clear();
        for (const LogicalPage& lp : g_all_logical_pages) {
            if (lp.is_custom_group) continue;
            nm::save::StablePageEntry sp;
            sp.base_name = lp.base_name;
            sp.part = lp.part;
            for (u16 wid : lp.ids) {
                if (wid == 0u) continue;
                const std::string sid = arcade_wrestlers_sid_for_id(wid & 0x0FFFu);
                if (!sid.empty()) sp.wrestlers.push_back(sid);
            }
            st.stable_pages.push_back(std::move(sp));
        }
        st.dirty = true;
        native::save_store_flush();
        g_stable_layout_dirty = false;
    }
}

// func_800E31C4 replacement: pack one wrestler into the save image and write the save.
void roster_save_one(s32 id_arg) {
    save_one_impl(static_cast<u32>(id_arg), true);
}

// func_800E3330 replacement: pack one wrestler into the save image without writing (records only for
// ordinals below 0x41).
void roster_pack_one(s32 id_arg) {
    const u32 id = static_cast<u32>(id_arg);
    const s32 ord = native::roster_id_to_ord(id);
    if (ord >= 0x41) {
        save_one_impl(id, false);
        return;
    }
    const u32 dst = static_cast<u32>(nm::save_image()) + static_cast<u32>(ord * 0x114 - 0x114);
    for (s32 c = 0; c < 4; c++) {
        const u32 rec = static_cast<u32>(native::roster_record(ord, c));
        native::hooks_pack_record(dst + 0x44u * static_cast<u32>(c), rec);
    }
}

// func_800E5A44 replacement: copies the saved data held in edit slot 83 over a stock wrestler's save
// entry, rebuilds the roster from the save and saves him.
void roster_copy_saved(s32 id_arg) {
    const u32 id = static_cast<u32>(id_arg);
    const s32 ord = native::roster_id_to_ord(id);
    if (ord >= static_cast<s32>(g_share.ext_ord0)) return;
    u32 sv = static_cast<u32>(nm::save_image());
    native::mem_copy_memory(sv + static_cast<u32>(nm::field::SaveImage::edit_record), sv + static_cast<u32>(ord * 0x114 - 0x114), 0x114u);
    sv = static_cast<u32>(nm::save_image());
    native::mem_copy_memory(sv + static_cast<u32>(nm::field::SaveImage::edit_moveset), sv + static_cast<u32>(ord * 0xDC + 0x2314), 0xDCu);
    native::mem_zero_bytes(static_cast<s32>(static_cast<u32>(nm::save_image()) + static_cast<u32>(nm::field::SaveImage::edit_record)), 0x12u);
    native::tfs_rebuild_roster_from_save();
    native::roster_save_one(id);
}

// Puts the remembered boxes of removed wrestlers back onto save page p: each remembered box is
// re-inserted at its old position (or appended when `rest` is set) and marked as used.
void rm_boxes_back_native(s32 p, u32 sv, u32& n, bool rest) {
    const s32 count = nm::ref<s32>(g_share.rm_boxes_addr);
    const u32 stride = g_share.rm_box_stride;
    for (u32 b = 0; b < 9u; b++) {
        for (s32 k = 0; k < count; k++) {
            const u32 rec = g_share.rm_box_addr + static_cast<u32>(k) * stride;
            if (static_cast<s32>(static_cast<u8>(nm::ref<u8>(rec + 0u))) != p ||
                static_cast<u32>(static_cast<u8>(nm::ref<u8>(rec + 1u))) != b ||
                nm::ref<u8>(rec + 3u) != 0u) {
                continue;
            }
            if ((!rest && b > n) || n >= 9u) return;
            nm::ref<u8>(sv + 0xEu + n) = nm::ref<u8>(rec + 2u);
            n++;
            nm::ref<u8>(rec + 3u) = 1u;
        }
    }
}

// True when Big Show is on and the extension Benoit ordinal appears on one of the select pages.
bool benoit_swapped_native() {
    if (nm::ref<u32>(g_share.bs_on_addr) == 0u) return false;
    const u16 want = static_cast<u16>(g_share.ext_ord0 + g_share.ext_benoit);
    for (s32 p = 0; p < 13; p++) {
        const u32 pg = page_addr(p);
        const s32 cnt = static_cast<s32>(static_cast<u16>(nm::ref<u16>(pg + PAGE_COUNT)));
        for (s32 i = 0; i < 9 && i < cnt; i++) {
            if (nm::ref<u16>(pg + 4u * static_cast<u32>(i) + 2u) == want) return true;
        }
    }
    return false;
}

// Copies a zero-terminated string between game RAM addresses into a fixed-size field, zero-padding it.
inline void put_str_rdram(u32 dst, u32 src, s32 size) {
    s32 i = 0;
    for (; i < size - 1; i++) {
        const u8 ch = nm::ref<u8>(src + static_cast<u32>(i));
        if (!ch) break;
        nm::ref<u8>(dst + static_cast<u32>(i)) = ch;
    }
    for (; i < size; i++) nm::ref<u8>(dst + static_cast<u32>(i)) = 0u;
}

// Copies len bytes inside game RAM.
inline void copy_rdram(u32 dst, u32 src, u32 len) {
    for (u32 i = 0; i < len; i++) nm::ref<u8>(dst + i) = nm::ref<u8>(src + i);
}

// Address of the definition block of built-in extension wrestler k (late additions live in a second
// table).
inline u32 ext_w_addr(s32 k) {
    if (k >= static_cast<s32>(g_share.ext_late0)) {
        return g_share.ext_late_addr + static_cast<u32>(k - static_cast<s32>(g_share.ext_late0)) * g_share.ext_wrestler_stride;
    }
    return g_share.ext_wrestlers_addr + static_cast<u32>(k) * g_share.ext_wrestler_stride;
}

// Address of the stock moveset that belongs to built-in extension wrestler k.
inline u32 ext_moveset_addr(s32 k) {
    const u32 idx = (k >= static_cast<s32>(g_share.ext_late0))
        ? (g_share.moveset_late0 + static_cast<u32>(k - static_cast<s32>(g_share.ext_late0)))
        : static_cast<u32>(k);
    return g_share.moveset_key_addr + idx * MOVES_SIZE;
}

// Row of the stock-override table for a stock ordinal, or -1 if there is no table.
inline s32 stock_index_native(s32 ord) {
    if (ord <= 0 || ord >= 0x54) return -1;
    if (nm::ref<s32>(g_share.stock_n_addr) <= 0) return -1;
    return static_cast<s32>(static_cast<s8>(nm::ref<s8>(g_share.stock_of_ord_addr + static_cast<u32>(ord))));
}

// Row of the stock-override table for a built-in extension wrestler, or -1.
inline s32 stock_ext_row_native(s32 k) {
    if (k < 0 || k >= static_cast<s32>(g_share.ext_all) || k == static_cast<s32>(g_share.ext_benoit)) return -1;
    if (nm::ref<s32>(g_share.stock_n_addr) <= 0) return -1;
    return static_cast<s32>(static_cast<s8>(nm::ref<s8>(g_share.stock_of_ext_addr + static_cast<u32>(k))));
}

// True when a stock-override row carries its own moveset.
inline bool stock_has_moves_native(s32 sk) {
    const u32 row = g_share.stock_w_addr + static_cast<u32>(sk) * g_share.stk_bytes;
    return (static_cast<u8>(nm::ref<u8>(row + 3u)) & 1u) != 0u;
}

// Flag word of one costume of a stock-override row (which fields it overrides).
inline u32 stock_c_flags_native(s32 sk, s32 c) {
    const u32 s = g_share.stock_w_addr + static_cast<u32>(sk) * g_share.stk_bytes +
                  g_share.stk_costume + static_cast<u32>(c) * g_share.stk_c_size;
    return (static_cast<u32>(static_cast<u8>(nm::ref<u8>(s))) << 8) | static_cast<u8>(nm::ref<u8>(s + 1u));
}

// External index of a stock-override row, used when reporting.
inline s32 stock_exe_native(s32 sk) {
    return static_cast<s32>(static_cast<u8>(nm::ref<u8>(g_share.stock_exe_i_addr + static_cast<u32>(sk))));
}

// QA twin check for a stock override, once per row and costume: reports how many record bytes differ
// from the game's own record, whether the music changed, and how many model bytes differ when both
// looks are built.
void stock_twin_record_native(s32 sk, s32 c, u32 rec) {
    const u8 said = nm::ref<u8>(g_share.stock_said_addr + static_cast<u32>(sk));
    if (said & (1u << static_cast<u32>(c))) return;
    nm::ref<u8>(g_share.stock_said_addr + static_cast<u32>(sk)) = static_cast<u8>(said | (1u << static_cast<u32>(c)));
    const s32 exe_i = stock_exe_native(sk);
    s32 diff = 0, first = 0;
    for (u32 i = 0; i < REC_SIZE; i++) {
        if (nm::ref<u8>(rec + i) != nm::ref<u8>(g_share.stock_rom_rec_addr + i)) {
            if (!diff) first = static_cast<s32>(i);
            diff++;
        }
    }
    arcade_stock_note_native(exe_i, 1, c, diff, static_cast<u32>(first));
    arcade_stock_note_native(exe_i, 7, c,
                             nm::ref<u8>(rec + 0x4Bu) != nm::ref<u8>(g_share.stock_rom_rec_addr + 0x4Bu) ? 1 : 0,
                             static_cast<u32>(static_cast<u8>(nm::ref<u8>(rec + 0x4Bu))));
    native::parts_unpack(static_cast<s32>(g_share.stock_rom_rec_addr + static_cast<u32>(nm::field::RosterRecord::packed_looks)), P<void>(g_share.stock_un_a_addr));
    native::parts_unpack(rec + static_cast<u32>(nm::field::RosterRecord::packed_looks), P<void>(g_share.stock_un_b_addr));
    for (u32 i = 0; i < 0x270u; i++) {
        nm::ref<u8>(g_share.stock_model_a_addr + i) = 0u;
        nm::ref<u8>(g_share.stock_model_b_addr + i) = 0u;
    }
    native::parts_build_model(static_cast<s32>(g_share.stock_un_a_addr), P<void>(g_share.stock_model_a_addr));
    native::parts_build_model(static_cast<s32>(g_share.stock_un_b_addr), P<void>(g_share.stock_model_b_addr));
    diff = 0;
    for (u32 i = 0; i < 0x270u; i++) {
        if (nm::ref<u8>(g_share.stock_model_a_addr + i) != nm::ref<u8>(g_share.stock_model_b_addr + i)) diff++;
    }
    arcade_stock_note_native(exe_i, 3, c, diff, 0u);
}

// Applies a stock-override row to a costume record: names, looks (as a built-in marker when `numbers`
// is set, otherwise packed into the record), height, weight, music and video, then remembers the
// resulting photo number.
void stock_apply_how_native(s32 sk, s32 c, u32 rec, bool numbers) {
    const nm::view::RosterRecordView rec_view(rec);
    const u32 s = g_share.stock_w_addr + static_cast<u32>(sk) * g_share.stk_bytes +
                  g_share.stk_costume + static_cast<u32>(c) * g_share.stk_c_size;
    const u32 f = stock_c_flags_native(sk, c);
    if (f & 1u) put_str_rdram(rec + static_cast<u32>(nm::field::RosterRecord::name), s + STK_C_NAME, 0x15);
    if (f & 2u) put_str_rdram(rec + static_cast<u32>(nm::field::RosterRecord::short_name), s + STK_C_SHORT, 0x0B);
    if (f & 4u) put_str_rdram(rec + static_cast<u32>(nm::field::RosterRecord::nickname), s + STK_C_NICK, 0x11);
    u8 app_buf[0x28]{};
    u8 un_buf[0x40]{};
    const u32 looks_addr = rec + static_cast<u32>(nm::field::RosterRecord::packed_looks);
    // Looks: either leave a marker that the unpacker resolves later, or pack the 38 look values now
    // and check they round-trip.
    if ((f & 0x80u) && numbers) {
        for (u32 i = 0; i < 0x17u; i++) nm::ref<u8>(looks_addr + i) = 0u;
        nm::ref<u8>(looks_addr + 0u) = FOLDER_KEY_MARK0;
        nm::ref<u8>(looks_addr + 1u) = FOLDER_KEY_MARK1;
        nm::ref<u8>(looks_addr + 2u) = static_cast<u8>(BUILTIN_KEY_ROW | static_cast<u32>(sk));
        nm::ref<u8>(looks_addr + 3u) = static_cast<u8>(c);
        nm::ref<u8>(looks_addr + 0x16u) = FOLDER_KEY_LAST;
    } else if (f & 0x80u) {
        for (u32 i = 0; i < 38u; i++) {
            const u8 dst_off = nm::ref<u8>(g_share.stock_app_of_field_addr + i);
            app_buf[dst_off] = nm::ref<u8>(s + STK_C_LOOKS + i);
        }
        native::gea_pack_looks_into_record_host(static_cast<s32>(rec), app_buf);
        native::parts_unpack_host(static_cast<s32>(looks_addr), un_buf);
        const u8 lsaid = nm::ref<u8>(g_share.stock_looks_said_addr + static_cast<u32>(sk));
        if ((lsaid & (1u << static_cast<u32>(c))) == 0u) {
            for (u32 i = 0; i < 38u; i++) {
                const u8 off = nm::ref<u8>(g_share.parts_fields_addr + 2u * i);
                const u8 want = nm::ref<u8>(s + STK_C_LOOKS + i);
                if (un_buf[off] != want) {
                    nm::ref<u8>(g_share.stock_looks_said_addr + static_cast<u32>(sk)) =
                        static_cast<u8>(lsaid | (1u << static_cast<u32>(c)));
                    arcade_stock_note_native(stock_exe_native(sk), 5, c, static_cast<s32>(i), want);
                    break;
                }
            }
        }
    }
    if (f & 8u) nm::ref<u8>(rec + 0x4Au) = nm::ref<u8>(s + STK_C_HEIGHT);
    if (f & 0x10u) {
        const u16 wt = static_cast<u16>((static_cast<u32>(static_cast<u8>(nm::ref<u8>(s + STK_C_WEIGHT))) << 8) |
                                        static_cast<u8>(nm::ref<u8>(s + STK_C_WEIGHT + 1u)));
        rec_view.weight() = wt;
    }
    if (f & 0x20u) nm::ref<u8>(rec + 0x4Bu) = nm::ref<u8>(s + STK_C_MUSIC);
    if (f & 0x40u) rec_view.video() = nm::ref<u8>(s + STK_C_VIDEO);
    native::parts_unpack_host(static_cast<s32>(looks_addr), un_buf);
    nm::ref<u8>(g_share.stock_photo_no_addr + static_cast<u32>(sk * 4 + c)) =
        un_buf[nm::field::Looks::photo];
}

// Builds the costume record of built-in extension wrestler k from his definition block (names, looks
// key, weight, height, music, video), then applies any stock override.
void ext_build_native(s32 k, s32 c, u32 rec) {
    const nm::view::RosterRecordView rec_view(rec);
    const u32 w = ext_w_addr(k);
    put_str_rdram(rec + static_cast<u32>(nm::field::RosterRecord::name), nm::ref<u32>(w + 4u), 0x15);
    put_str_rdram(rec + static_cast<u32>(nm::field::RosterRecord::short_name), nm::ref<u32>(w + 8u), 0x0B);
    put_str_rdram(rec + static_cast<u32>(nm::field::RosterRecord::nickname), nm::ref<u32>(w + 12u), 0x11);
    const u32 key_row = static_cast<u32>(k >= static_cast<s32>(g_share.ext_late0) ? (k - 1) : k);
    const u32 key_addr = g_share.ext_looks_key_addr + (key_row * 4u + static_cast<u32>(c & 3)) * 0x17u;
    copy_rdram(rec + static_cast<u32>(nm::field::RosterRecord::packed_looks), key_addr, 0x17u);
    rec_view.weight() = nm::ref<u16>(w + 22u);
    nm::ref<u8>(rec + 0x4Au) = nm::ref<u8>(w + 20u);
    const u32 em = nm::ref<u32>(g_share.ext_media_addr) ? 1u : 0u;
    nm::ref<u8>(rec + 0x4Bu) = nm::ref<u8>(w + 16u + em);
    rec_view.video() = nm::ref<u8>(w + 18u + em);
    const s32 sk = stock_ext_row_native(k);
    if (sk >= 0) {
        const bool twin = nm::ref<u32>(g_share.stock_twin_addr) != 0u;
        if (twin) copy_rdram(g_share.stock_rom_rec_addr, rec, REC_SIZE);
        stock_apply_how_native(sk, c & 3, rec, true);
        if (twin) stock_twin_record_native(sk, c & 3, rec);
    }
}

// True when the wrestler id is on the arcade removed list.
inline bool id_is_removed_native(u32 id) {
    const int n = arcade_removed_count_native();
    for (int i = 0; i < n; i++) {
        if (arcade_removed_get_native(i) == static_cast<u16>(id)) return true;
    }
    return false;
}

// True when a roster box should count as removed (its id, or Benoit's box standing for id 0x0205 while
// Big Show is off).
inline bool box_removed_native(u16 id, s32 ord) {
    if (arcade_removed_count_native() <= 0) return false;
    if (id_is_removed_native(id)) return true;
    return (ord == static_cast<s32>(ORD_BENOIT) && nm::ref<u32>(g_share.bs_on_addr) == 0u)
        ? id_is_removed_native(ID_BENOIT_NEW)
        : false;
}

// Reads a 12-bit big-endian bit field at bit position pos.
inline u32 rel_get_native(u32 a, u32 pos) {
    u32 v = 0u;
    for (u32 i = 0; i < 12u; i++, pos++) {
        v = (v << 1) | ((static_cast<u8>(nm::ref<u8>(a + (pos >> 3))) >> (7u - (pos & 7u))) & 1u);
    }
    return v;
}

// Clears a 12-bit field at bit position pos.
inline void rel_clear_native(u32 a, u32 pos) {
    for (u32 i = 0; i < 12u; i++, pos++) {
        const u32 byte_addr = a + (pos >> 3);
        const u8 mask = static_cast<u8>(~(1u << (7u - (pos & 7u))));
        nm::ref<u8>(byte_addr) = static_cast<u8>(static_cast<u8>(nm::ref<u8>(byte_addr)) & mask);
    }
}

// Clears any of a wrestler's four relation entries in his moveset that name a removed wrestler,
// reporting each once.
void rm_relations_native(u32 id, u32 moves) {
    for (u32 k = 0; k < 4u; k++) {
        const u32 pos = 149u + 12u * k;
        const u32 r = rel_get_native(moves + 0xB8u, pos);
        if (!r) continue;
        const s32 r_ord = native::roster_id_to_ord(r);
        if (!box_removed_native(static_cast<u16>(r), r_ord)) continue;
        rel_clear_native(moves + 0xB8u, pos);
        const s32 o = native::roster_id_to_ord(id);
        if (o > 0 && o < 0x54 && !g_rel_said[o][k]) {
            g_rel_said[o][k] = 1u;
            char msg[200];
            snprintf(msg, sizeof msg,
                     "relations: @%04X taken out of @%04X's four ties (his run-ins and partners come from them): place %u",
                     unsigned(r), unsigned(id), unsigned(k + 1u));
            arcade_removal_text_native(msg);
        }
    }
}

// Builds one costume record for a wrestler id: extension wrestlers come from the extension tables,
// stock wrestlers from the game's roster table with any stock override applied on top.
void roster_build_record(s32 id_arg, s32 c, s32 rec_arg) {
    const u32 id = static_cast<u32>(id_arg);
    const u32 rec = static_cast<u32>(rec_arg);
    const s32 ord = id ? native::roster_id_to_ord(id) : 0;
    if (id == 0xC00u) {
        native::mem_zero_bytes(rec, 0x15u);
        return;
    }
    const bool shared = g_shared.load(std::memory_order_acquire);
    if (shared) {
        const s32 k = ext_index_native(ord);
        if (k == static_cast<s32>(g_share.ext_benoit) || k >= static_cast<s32>(g_share.ext_all)) {
            copy_rdram(rec, g_share.ext_rec_addr + static_cast<u32>((k * 4 + (c & 3)) * REC_SIZE), REC_SIZE);
            return;
        }
        if (k >= 0) {
            ext_build_native(k, c & 3, rec);
            return;
        }
    }
    // Stock wrestler: looks, names, height, weight, music and video from the game table.
    const nm::view::RosterRecordView rec_view(rec);
    const u32 s = table_struct(ord, c);
    native::gea_pack_looks_into_record(rec, P<void>(static_cast<u32>(nm::appearance_file()) + 0x26u * static_cast<u16>(nm::ref<u16>(s + 0xEu))));
    native::chs_names_into_record(rec, static_cast<u32>(static_cast<u16>(nm::ref<u16>(s + 0x10u))));
    nm::ref<u8>(rec + 0x4Au) = nm::ref<u8>(s + 6u);
    rec_view.weight() = nm::ref<u16>(s + 8u);
    nm::ref<u8>(rec + 0x4Bu) = nm::ref<u8>(s + 4u);
    rec_view.video() = nm::ref<u8>(s + 5u);
    if (shared) {
        const s32 sk = stock_index_native(ord);
        if (sk >= 0) {
            const bool twin = nm::ref<u32>(g_share.stock_twin_addr) != 0u;
            if (twin) copy_rdram(g_share.stock_rom_rec_addr, rec, REC_SIZE);
            stock_apply_how_native(sk, c & 3, rec, false);
            if (twin) stock_twin_record_native(sk, c & 3, rec);
        }
    }
}

namespace {

inline void put_str_host(u8* dst, u32 src, s32 size) {
    s32 i = 0;
    for (; i < size - 1; i++) {
        const u8 ch = nm::ref<u8>(src + static_cast<u32>(i));
        if (!ch) break;
        dst[i] = ch;
    }
    for (; i < size; i++) dst[i] = 0u;
}

inline void copy_rdram_to_host(u8* dst, u32 src, u32 len) {
    for (u32 i = 0; i < len; i++) dst[i] = nm::ref<u8>(src + i);
}

inline void copy_host_to_rdram(u32 dst, const u8* src, u32 len) {
    for (u32 i = 0; i < len; i++) nm::ref<u8>(dst + i) = src[i];
}

void unpack_host_packed_looks_via_rdram(const u8 packed[0x17], u32 stage_rdram, u8 un_buf[0x40]) {
    u8 saved[0x17];
    copy_rdram_to_host(saved, stage_rdram, 0x17u);
    copy_host_to_rdram(stage_rdram, packed, 0x17u);
    native::parts_unpack_host(static_cast<s32>(stage_rdram), un_buf);
    copy_host_to_rdram(stage_rdram, saved, 0x17u);
}

void pack_looks_into_record_host_buf(u8 out_record[REC_SIZE], const u8 app_buf[0x26]) {
    static constexpr struct { u8 off; u8 bits; } kPackFields[38] = {
        { 0x00, 5 }, { 0x01, 3 }, { 0x03, 7 }, { 0x04, 5 }, { 0x05, 5 },
        { 0x06, 7 }, { 0x07, 5 }, { 0x08, 5 }, { 0x09, 5 }, { 0x0A, 5 },
        { 0x0B, 5 }, { 0x0C, 4 }, { 0x0F, 7 }, { 0x12, 5 }, { 0x13, 3 },
        { 0x15, 6 }, { 0x18, 5 }, { 0x1B, 5 }, { 0x1E, 3 }, { 0x1F, 5 },
        { 0x21, 3 }, { 0x22, 5 }, { 0x24, 3 }, { 0x25, 5 }, { 0x27, 3 },
        { 0x28, 5 }, { 0x2A, 4 }, { 0x2B, 5 }, { 0x2D, 4 }, { 0x2E, 5 },
        { 0x30, 6 }, { 0x31, 5 }, { 0x32, 5 }, { 0x33, 5 }, { 0x36, 3 },
        { 0x37, 5 }, { 0x39, 5 }, { 0x3C, 7 },
    };
    u8 unpacked[0x40]{};
    unpacked[nm::field::Looks::body_type] = app_buf[nm::field::Appearance::body_type];
    unpacked[nm::field::Looks::skin] = app_buf[nm::field::Appearance::skin];
    unpacked[nm::field::Looks::ring_attire] = app_buf[nm::field::Appearance::ring_attire];
    unpacked[nm::field::Looks::ring_attire_colour_1] = app_buf[nm::field::Appearance::ring_attire_colour_1];
    unpacked[nm::field::Looks::ring_attire_colour_2] = app_buf[nm::field::Appearance::ring_attire_colour_2];
    unpacked[nm::field::Looks::upper_body] = app_buf[nm::field::Appearance::upper_body];
    unpacked[nm::field::Looks::upper_body_colour_1] = app_buf[nm::field::Appearance::upper_body_colour_1];
    unpacked[nm::field::Looks::upper_body_colour_2] = app_buf[nm::field::Appearance::upper_body_colour_2];
    unpacked[nm::field::Looks::entrance_attire] = app_buf[nm::field::Appearance::entrance_attire];
    unpacked[nm::field::Looks::entrance_attire_colour_1] = app_buf[nm::field::Appearance::entrance_attire_colour_1];
    unpacked[nm::field::Looks::entrance_attire_colour_2] = app_buf[nm::field::Appearance::entrance_attire_colour_2];
    unpacked[nm::field::Looks::head] = app_buf[nm::field::Appearance::head];
    unpacked[nm::field::Looks::face] = app_buf[nm::field::Appearance::face];
    unpacked[nm::field::Looks::hair] = app_buf[nm::field::Appearance::hair];
    unpacked[nm::field::Looks::hair_colour] = app_buf[nm::field::Appearance::hair_colour];
    unpacked[nm::field::Looks::front_hair] = app_buf[nm::field::Appearance::front_hair];
    unpacked[nm::field::Looks::facial_hair] = app_buf[nm::field::Appearance::facial_hair];
    unpacked[nm::field::Looks::mask] = app_buf[nm::field::Appearance::mask];
    unpacked[nm::field::Looks::gloves] = app_buf[nm::field::Appearance::gloves];
    unpacked[nm::field::Looks::gloves_colour] = app_buf[nm::field::Appearance::gloves_colour];
    unpacked[nm::field::Looks::left_elbow] = app_buf[nm::field::Appearance::left_elbow];
    unpacked[nm::field::Looks::left_elbow_colour] = app_buf[nm::field::Appearance::left_elbow_colour];
    unpacked[nm::field::Looks::right_elbow] = app_buf[nm::field::Appearance::right_elbow];
    unpacked[nm::field::Looks::right_elbow_colour] = app_buf[nm::field::Appearance::right_elbow_colour];
    unpacked[nm::field::Looks::wrist] = app_buf[nm::field::Appearance::wrist];
    unpacked[nm::field::Looks::wrist_colour] = app_buf[nm::field::Appearance::wrist_colour];
    unpacked[nm::field::Looks::left_knee] = app_buf[nm::field::Appearance::left_knee];
    unpacked[nm::field::Looks::left_knee_colour] = app_buf[nm::field::Appearance::left_knee_colour];
    unpacked[nm::field::Looks::right_knee] = app_buf[nm::field::Appearance::right_knee];
    unpacked[nm::field::Looks::right_knee_colour] = app_buf[nm::field::Appearance::right_knee_colour];
    unpacked[nm::field::Looks::boots] = app_buf[nm::field::Appearance::boots];
    unpacked[nm::field::Looks::boots_colour_1] = app_buf[nm::field::Appearance::boots_colour_1];
    unpacked[nm::field::Looks::boots_colour_2] = app_buf[nm::field::Appearance::boots_colour_2];
    unpacked[nm::field::Looks::tattoo] = app_buf[nm::field::Appearance::tattoo];
    unpacked[nm::field::Looks::hat] = app_buf[nm::field::Appearance::hat];
    unpacked[nm::field::Looks::hat_colour] = app_buf[nm::field::Appearance::hat_colour];
    unpacked[nm::field::Looks::weapon] = app_buf[nm::field::Appearance::weapon];
    unpacked[nm::field::Looks::photo] = app_buf[nm::field::Appearance::photo];

    u8* packed = out_record + static_cast<u32>(nm::field::RosterRecord::packed_looks);
    for (u32 i = 0; i < 0x17u; ++i) packed[i] = 0u;
    u16 byte = 0;
    u8 bit = 0;
    for (s32 i = 0; i < 38; ++i) {
        const s32 count = static_cast<s32>(kPackFields[i].bits);
        const s32 value = static_cast<s32>(static_cast<s8>(unpacked[kPackFields[i].off]));
        if (count != 0) {
            const u32 nbytes = static_cast<u32>(static_cast<s32>(bit) + count + 7) >> 3;
            if (0x17u >= static_cast<u32>(byte) + nbytes) {
                u32 v = static_cast<u32>(value) << (bit & 31u);
                for (u32 j = 0; j < nbytes; ++j) {
                    packed[byte + j] = static_cast<u8>(packed[byte + j] | (v & 0xFFu));
                    v >>= 8;
                }
                byte = static_cast<u16>(byte + (static_cast<u32>(static_cast<s32>(bit) + count) >> 3));
                bit = static_cast<u8>((static_cast<s32>(bit) + count) & 7);
            }
        }
    }
}

void names_into_record_host_buf(u8 out_record[REC_SIZE], s32 name_number) {
    const s32 nf = nm::names_file();
    const u32 off_at = static_cast<u32>(nf + name_number * 2);
    auto copy_zstr = [&](u32 dst_off, u32 zero_len, u16 str_off) {
        for (u32 i = 0; i < zero_len; ++i) out_record[dst_off + i] = 0u;
        const u32 src = static_cast<u32>(nf + static_cast<s32>(str_off));
        for (u32 k = 0;; ++k) {
            const u8 ch = nm::ref<u8>(src + k);
            if (dst_off + k < REC_SIZE) out_record[dst_off + k] = ch;
            if (ch == 0u) break;
        }
    };
    copy_zstr(0x00u, 0x15u, nm::view::PartPicTripleView(off_at).p0());
    copy_zstr(0x15u, 0x0Bu, nm::view::PartPicTripleView(off_at).p1());
    copy_zstr(0x20u, 0x11u, nm::view::PartPicTripleView(off_at).p2());
}

void stock_twin_record_host(s32 sk, s32 c, const u8 rec[REC_SIZE]) {
    const u8 said = nm::ref<u8>(g_share.stock_said_addr + static_cast<u32>(sk));
    if (said & (1u << static_cast<u32>(c))) return;
    nm::ref<u8>(g_share.stock_said_addr + static_cast<u32>(sk)) = static_cast<u8>(said | (1u << static_cast<u32>(c)));
    const s32 exe_i = stock_exe_native(sk);
    s32 diff = 0, first = 0;
    for (u32 i = 0; i < REC_SIZE; i++) {
        if (rec[i] != nm::ref<u8>(g_share.stock_rom_rec_addr + i)) {
            if (!diff) first = static_cast<s32>(i);
            diff++;
        }
    }
    arcade_stock_note_native(exe_i, 1, c, diff, static_cast<u32>(first));
    arcade_stock_note_native(exe_i, 7, c,
                             rec[0x4Bu] != nm::ref<u8>(g_share.stock_rom_rec_addr + 0x4Bu) ? 1 : 0,
                             static_cast<u32>(rec[0x4Bu]));
    native::parts_unpack(static_cast<s32>(g_share.stock_rom_rec_addr + static_cast<u32>(nm::field::RosterRecord::packed_looks)), P<void>(g_share.stock_un_a_addr));
    copy_host_to_rdram(g_share.stock_model_b_addr, rec + static_cast<u32>(nm::field::RosterRecord::packed_looks), 0x17u);
    native::parts_unpack(static_cast<s32>(g_share.stock_model_b_addr), P<void>(g_share.stock_un_b_addr));
    for (u32 i = 0; i < 0x270u; i++) {
        nm::ref<u8>(g_share.stock_model_a_addr + i) = 0u;
        nm::ref<u8>(g_share.stock_model_b_addr + i) = 0u;
    }
    native::parts_build_model(static_cast<s32>(g_share.stock_un_a_addr), P<void>(g_share.stock_model_a_addr));
    native::parts_build_model(static_cast<s32>(g_share.stock_un_b_addr), P<void>(g_share.stock_model_b_addr));
    diff = 0;
    for (u32 i = 0; i < 0x270u; i++) {
        if (nm::ref<u8>(g_share.stock_model_a_addr + i) != nm::ref<u8>(g_share.stock_model_b_addr + i)) diff++;
    }
    arcade_stock_note_native(exe_i, 3, c, diff, 0u);
}

void stock_apply_how_host(s32 sk, s32 c, u8 rec[REC_SIZE], bool numbers) {
    const u32 s = g_share.stock_w_addr + static_cast<u32>(sk) * g_share.stk_bytes +
                  g_share.stk_costume + static_cast<u32>(c) * g_share.stk_c_size;
    const u32 f = stock_c_flags_native(sk, c);
    if (f & 1u) put_str_host(rec + static_cast<u32>(nm::field::RosterRecord::name), s + STK_C_NAME, 0x15);
    if (f & 2u) put_str_host(rec + static_cast<u32>(nm::field::RosterRecord::short_name), s + STK_C_SHORT, 0x0B);
    if (f & 4u) put_str_host(rec + static_cast<u32>(nm::field::RosterRecord::nickname), s + STK_C_NICK, 0x11);
    u8 app_buf[0x28]{};
    u8 un_buf[0x40]{};
    u8* looks_ptr = rec + static_cast<u32>(nm::field::RosterRecord::packed_looks);
    if ((f & 0x80u) && numbers) {
        for (u32 i = 0; i < 0x17u; i++) looks_ptr[i] = 0u;
        looks_ptr[0u] = FOLDER_KEY_MARK0;
        looks_ptr[1u] = FOLDER_KEY_MARK1;
        looks_ptr[2u] = static_cast<u8>(BUILTIN_KEY_ROW | static_cast<u32>(sk));
        looks_ptr[3u] = static_cast<u8>(c);
        looks_ptr[0x16u] = FOLDER_KEY_LAST;
    } else if (f & 0x80u) {
        for (u32 i = 0; i < 38u; i++) {
            const u8 dst_off = nm::ref<u8>(g_share.stock_app_of_field_addr + i);
            app_buf[dst_off] = nm::ref<u8>(s + STK_C_LOOKS + i);
        }
        pack_looks_into_record_host_buf(rec, app_buf);
        unpack_host_packed_looks_via_rdram(looks_ptr, g_share.stock_un_b_addr, un_buf);
        const u8 lsaid = nm::ref<u8>(g_share.stock_looks_said_addr + static_cast<u32>(sk));
        if ((lsaid & (1u << static_cast<u32>(c))) == 0u) {
            for (u32 i = 0; i < 38u; i++) {
                const u8 off = nm::ref<u8>(g_share.parts_fields_addr + 2u * i);
                const u8 want = nm::ref<u8>(s + STK_C_LOOKS + i);
                if (un_buf[off] != want) {
                    nm::ref<u8>(g_share.stock_looks_said_addr + static_cast<u32>(sk)) =
                        static_cast<u8>(lsaid | (1u << static_cast<u32>(c)));
                    arcade_stock_note_native(stock_exe_native(sk), 5, c, static_cast<s32>(i), want);
                    break;
                }
            }
        }
    }
    if (f & 8u) rec[0x4Au] = nm::ref<u8>(s + STK_C_HEIGHT);
    if (f & 0x10u) {
        rec[0x48u] = nm::ref<u8>(s + STK_C_WEIGHT);
        rec[0x49u] = nm::ref<u8>(s + STK_C_WEIGHT + 1u);
    }
    if (f & 0x20u) rec[0x4Bu] = nm::ref<u8>(s + STK_C_MUSIC);
    if (f & 0x40u) rec[0x4Cu] = nm::ref<u8>(s + STK_C_VIDEO);
    unpack_host_packed_looks_via_rdram(looks_ptr, g_share.stock_un_b_addr, un_buf);
    nm::ref<u8>(g_share.stock_photo_no_addr + static_cast<u32>(sk * 4 + c)) =
        un_buf[nm::field::Looks::photo];
}

void ext_build_host(s32 k, s32 c, u8 rec[REC_SIZE]) {
    const u32 w = ext_w_addr(k);
    put_str_host(rec + static_cast<u32>(nm::field::RosterRecord::name), nm::ref<u32>(w + 4u), 0x15);
    put_str_host(rec + static_cast<u32>(nm::field::RosterRecord::short_name), nm::ref<u32>(w + 8u), 0x0B);
    put_str_host(rec + static_cast<u32>(nm::field::RosterRecord::nickname), nm::ref<u32>(w + 12u), 0x11);
    const u32 key_row = static_cast<u32>(k >= static_cast<s32>(g_share.ext_late0) ? (k - 1) : k);
    const u32 key_addr = g_share.ext_looks_key_addr + (key_row * 4u + static_cast<u32>(c & 3)) * 0x17u;
    copy_rdram_to_host(rec + static_cast<u32>(nm::field::RosterRecord::packed_looks), key_addr, 0x17u);
    const u16 wt = nm::ref<u16>(w + 22u);
    rec[0x48u] = static_cast<u8>(wt >> 8);
    rec[0x49u] = static_cast<u8>(wt & 0xFFu);
    rec[0x4Au] = nm::ref<u8>(w + 20u);
    const u32 em = nm::ref<u32>(g_share.ext_media_addr) ? 1u : 0u;
    rec[0x4Bu] = nm::ref<u8>(w + 16u + em);
    rec[0x4Cu] = nm::ref<u8>(w + 18u + em);
    const s32 sk = stock_ext_row_native(k);
    if (sk >= 0) {
        const bool twin = nm::ref<u32>(g_share.stock_twin_addr) != 0u;
        if (twin) copy_host_to_rdram(g_share.stock_rom_rec_addr, rec, REC_SIZE);
        stock_apply_how_host(sk, c & 3, rec, true);
        if (twin) stock_twin_record_host(sk, c & 3, rec);
    }
}

}  // namespace

// Host-buffer variant of roster_build_record: builds one 0x4E-byte costume record into out_record,
// preserving all extension, stock override, and twin-check hooks.
void roster_build_record_host(s32 id_arg, s32 c, u8 out_record[0x4E]) {
    const u32 id = static_cast<u32>(id_arg);
    const s32 ord = id ? native::roster_id_to_ord(id) : 0;
    if (id == 0xC00u) {
        for (u32 i = 0; i < 0x15u; i++) out_record[i] = 0u;
        return;
    }
    const bool shared = g_shared.load(std::memory_order_acquire);
    if (shared) {
        const s32 k = ext_index_native(ord);
        if (k == static_cast<s32>(g_share.ext_benoit) || k >= static_cast<s32>(g_share.ext_all)) {
            copy_rdram_to_host(out_record, g_share.ext_rec_addr + static_cast<u32>((k * 4 + (c & 3)) * REC_SIZE), REC_SIZE);
            return;
        }
        if (k >= 0) {
            ext_build_host(k, c & 3, out_record);
            return;
        }
    }
    const u32 s = table_struct(ord, c);
    u8 app_buf[0x26];
    const u32 app_src = static_cast<u32>(nm::appearance_file()) + 0x26u * static_cast<u16>(nm::ref<u16>(s + 0xEu));
    copy_rdram_to_host(app_buf, app_src, 0x26u);
    pack_looks_into_record_host_buf(out_record, app_buf);
    names_into_record_host_buf(out_record, static_cast<s32>(static_cast<u16>(nm::ref<u16>(s + 0x10u))));
    out_record[0x4Au] = nm::ref<u8>(s + 6u);
    const u16 wt = nm::ref<u16>(s + 8u);
    out_record[0x48u] = static_cast<u8>(wt >> 8);
    out_record[0x49u] = static_cast<u8>(wt & 0xFFu);
    out_record[0x4Bu] = nm::ref<u8>(s + 4u);
    out_record[0x4Cu] = nm::ref<u8>(s + 5u);
    if (shared) {
        const s32 sk = stock_index_native(ord);
        if (sk >= 0) {
            const bool twin = nm::ref<u32>(g_share.stock_twin_addr) != 0u;
            if (twin) copy_host_to_rdram(g_share.stock_rom_rec_addr, out_record, REC_SIZE);
            stock_apply_how_host(sk, c & 3, out_record, false);
            if (twin) stock_twin_record_host(sk, c & 3, out_record);
        }
    }
}

// Loads a wrestler's moveset into buf: extension wrestlers from the extension or override tables,
// stock wrestlers from their two move files with any override and the removed-relations fix applied.
void roster_load_moves(s32 id_arg, s32 buf_arg) {
    const u32 id = static_cast<u32>(id_arg);
    const u32 buf = static_cast<u32>(buf_arg);
    native::mem_zero_bytes(buf, static_cast<s32>(MOVES_SIZE));
    if (!id) return;
    const s32 ord = native::roster_id_to_ord(id);
    const bool shared = g_shared.load(std::memory_order_acquire);
    if (shared) {
        const s32 k = ext_index_native(ord);
        if (k >= 0) {
            if (k == static_cast<s32>(g_share.ext_benoit) || k >= static_cast<s32>(g_share.ext_all)) {
                copy_rdram(buf, g_share.ext_moves_addr + static_cast<u32>(k) * MOVES_SIZE, MOVES_SIZE);
            } else {
                const s32 sk = stock_ext_row_native(k);
                if (sk >= 0 && stock_has_moves_native(sk)) {
                    const u32 stk_m = g_share.stock_w_addr + static_cast<u32>(sk) * g_share.stk_bytes + g_share.stk_moves;
                    const bool twin = nm::ref<u32>(g_share.stock_twin_addr) != 0u;
                    const u8 said = nm::ref<u8>(g_share.stock_said_addr + static_cast<u32>(sk));
                    if (twin && (said & 0x10u) == 0u) {
                        const u32 orig_m = ext_moveset_addr(k);
                        s32 diff = 0;
                        for (u32 i = 0; i < MOVES_SIZE; i++) {
                            if (nm::ref<u8>(stk_m + i) != nm::ref<u8>(orig_m + i)) diff++;
                        }
                        nm::ref<u8>(g_share.stock_said_addr + static_cast<u32>(sk)) = static_cast<u8>(said | 0x10u);
                        arcade_stock_note_native(stock_exe_native(sk), 2, 0, diff, 0u);
                    }
                    copy_rdram(buf, stk_m, MOVES_SIZE);
                } else {
                    copy_rdram(buf, ext_moveset_addr(k), MOVES_SIZE);
                }
            }
            return;
        }
    }
    // Stock wrestler: read the two halves of the moveset from the game's files.
    const u32 s = table_struct(ord, 0);
    native::files_read_native(static_cast<s32>(static_cast<u16>(nm::ref<u16>(s + 0xAu))), static_cast<s32>(buf));
    native::files_read_native(static_cast<s32>(static_cast<u16>(nm::ref<u16>(s + 0xCu))), static_cast<s32>(buf + 0xB8u));
    if (shared) {
        const s32 sk = stock_index_native(ord);
        if (sk >= 0 && stock_has_moves_native(sk)) {
            const u32 m = g_share.stock_w_addr + static_cast<u32>(sk) * g_share.stk_bytes + g_share.stk_moves;
            s32 diff = 0;
            for (u32 i = 0; i < MOVES_SIZE; i++) {
                const u8 v = nm::ref<u8>(m + i);
                if (nm::ref<u8>(buf + i) != v) diff++;
                nm::ref<u8>(buf + i) = v;
            }
            const bool twin = nm::ref<u32>(g_share.stock_twin_addr) != 0u;
            const u8 said = nm::ref<u8>(g_share.stock_said_addr + static_cast<u32>(sk));
            if (twin && (said & 0x10u) == 0u) {
                nm::ref<u8>(g_share.stock_said_addr + static_cast<u32>(sk)) = static_cast<u8>(said | 0x10u);
                arcade_stock_note_native(stock_exe_native(sk), 2, 0, diff, 0u);
            }
        }
        if (arcade_removed_count_native() > 0) {
            rm_relations_native(id, buf);
        }
        if (sk >= 0 && nm::ref<u8>(g_share.stock_list_addr + static_cast<u32>(sk)) != 0u) {
            copy_rdram(g_share.stock_built_moves_addr + static_cast<u32>(sk) * MOVES_SIZE, buf, MOVES_SIZE);
        }
    }
}

// Reads a big-endian 16-bit field of the folder block behind extension entry k.
inline u16 folder_u16_native(s32 k, u32 off) {
    const u32 a = g_share.folder_w_addr + static_cast<u32>(k - static_cast<s32>(g_share.ext_all)) * g_share.rtw_bytes + off;
    return static_cast<u16>((static_cast<u32>(static_cast<u8>(nm::ref<u8>(a))) << 8) | static_cast<u8>(nm::ref<u8>(a + 1u)));
}

// Whose moves extension entry k uses: the game's own, a moveset row number, the folder's stored
// answer, or unknown when overridden.
inline s32 ext_whose_native(s32 k) {
    if (k == static_cast<s32>(g_share.ext_benoit)) return WHOSE_GAME;
    if (k >= static_cast<s32>(g_share.ext_all)) {
        return static_cast<s32>(static_cast<u8>(nm::ref<u8>(g_share.folder_whose_addr + static_cast<u32>(k - static_cast<s32>(g_share.ext_all)))));
    }
    const s32 sk = stock_ext_row_native(k);
    if (sk >= 0 && stock_has_moves_native(sk)) return WHOSE_UNKNOWN;
    if (k >= static_cast<s32>(g_share.ext_late0)) {
        return WHOSE_ROW0 + static_cast<s32>(static_cast<u8>(nm::ref<u8>(g_share.ext_late_moveset_addr + static_cast<u32>(k - static_cast<s32>(g_share.ext_late0)))));
    }
    return WHOSE_ROW0 + k;
}

// Works out whose moveset a moveset pointer is, from where it lives (extension block or stock block).
inline s32 moves_whose_native(u32 moves) {
    u32 off = moves - g_share.ext_moves_addr;
    if (off < g_share.ext_cap * MOVES_SIZE) {
        return (off % MOVES_SIZE) ? WHOSE_UNKNOWN : ext_whose_native(static_cast<s32>(off / MOVES_SIZE));
    }
    const u32 base = static_cast<u32>(nm::movesets());
    if (!is_game_ptr(base)) return WHOSE_UNKNOWN;
    off = moves - base;
    if (off >= 0x54u * MOVES_SIZE || (off % MOVES_SIZE) != 0u) return WHOSE_UNKNOWN;
    const s32 ord = static_cast<s32>(off / MOVES_SIZE);
    if (ord == static_cast<s32>(ORD_BENOIT) && nm::ref<u32>(g_share.bs_on_addr) != 0u) {
        const s32 sk = (nm::ref<s32>(g_share.stock_n_addr) > 0)
            ? static_cast<s32>(static_cast<s8>(nm::ref<s8>(g_share.stock_big_addr)))
            : -1;
        return (sk >= 0 && stock_has_moves_native(sk))
            ? WHOSE_UNKNOWN
            : (WHOSE_ROW0 + static_cast<s32>(g_share.moveset_big_show));
    }
    return (ord >= 1 && ord <= 64) ? WHOSE_GAME : WHOSE_UNKNOWN;
}

// Finishes a seated wrestler folder: builds its four costume records and moveset from the wrestler it
// is based on, then applies the folder's own names, looks, weight, height, music, video and moves.
void folder_finish_native(s32 k) {
    const s32 f = k - static_cast<s32>(g_share.ext_all);
    const u32 w = g_share.folder_w_addr + static_cast<u32>(f) * g_share.rtw_bytes;
    const u16 based_on = folder_u16_native(k, RTW_BASED_ON);
    const s32 base = native::roster_id_to_ord(static_cast<u32>(based_on));
    if (base <= 0) return;
    const bool from_rom = (base < 0x54 && static_cast<u32>(nm::costume_records()) == 0u &&
                           is_game_ptr(static_cast<u32>(nm::appearance_file())) &&
                           is_game_ptr(static_cast<u32>(nm::names_file())));
    const u8 flags = nm::ref<u8>(w + RTW_FLAGS);
    const u16 own_id = folder_u16_native(k, RTW_ID);
    const u16 wt = folder_u16_native(k, RTW_WEIGHT);
    const u8 ht = nm::ref<u8>(w + RTW_HEIGHT);
    const u8 mus = nm::ref<u8>(w + RTW_MUSIC);
    const u8 vid = nm::ref<u8>(w + RTW_VIDEO);
    const s32 own_vid = native_files_media_folder_video(static_cast<u32>(own_id));
    // Per costume: start from the base wrestler's record, then overlay the folder's fields; folders
    // with their own looks or photo get a folder marker in place of the looks key.
    for (s32 c = 0; c < 4; c++) {
        const u32 from = static_cast<u32>(roster_record(base, c));
        const u32 rec = g_share.ext_rec_addr + static_cast<u32>((k * 4 + c) * REC_SIZE);
        const nm::view::RosterRecordView rec_view(rec);
        const u32 looks_addr = rec + static_cast<u32>(nm::field::RosterRecord::packed_looks);
        if (from_rom) {
            roster_build_record(static_cast<s32>(based_on), c, static_cast<s32>(rec));
        } else {
            copy_rdram(rec, from, REC_SIZE);
        }
        if (nm::ref<u8>(w + RTW_NAME) != 0u) put_str_rdram(rec + static_cast<u32>(nm::field::RosterRecord::name), w + RTW_NAME, 0x15);
        if (nm::ref<u8>(w + RTW_SHORT) != 0u) put_str_rdram(rec + static_cast<u32>(nm::field::RosterRecord::short_name), w + RTW_SHORT, 0x0B);
        if (nm::ref<u8>(w + RTW_NICK) != 0u || (flags & 0x20u) != 0u) put_str_rdram(rec + static_cast<u32>(nm::field::RosterRecord::nickname), w + RTW_NICK, 0x11);
        if (flags & 1u) copy_rdram(looks_addr, w + RTW_KEYS + static_cast<u32>(c) * 0x17u, 0x17u);
        if (flags & 0x14u) {
            const u32 rkey = g_share.folder_real_key_addr + static_cast<u32>(f * 4 + c) * 0x17u;
            copy_rdram(rkey, looks_addr, 0x17u);
            for (u32 i = 0; i < 0x17u; i++) nm::ref<u8>(looks_addr + i) = 0u;
            nm::ref<u8>(looks_addr + 0u) = FOLDER_KEY_MARK0;
            nm::ref<u8>(looks_addr + 1u) = FOLDER_KEY_MARK1;
            nm::ref<u8>(looks_addr + 2u) = static_cast<u8>(f);
            nm::ref<u8>(looks_addr + 3u) = static_cast<u8>(c);
            nm::ref<u8>(looks_addr + 0x16u) = FOLDER_KEY_LAST;
        }
        if (wt != 0xFFFFu) rec_view.weight() = wt;
        if (ht != 0xFFu) nm::ref<u8>(rec + 0x4Au) = ht;
        // Never silently inherit based_on's entrance theme or pyro FX when a folder wrestler has no valid music slot.
        nm::ref<u8>(rec + 0x4Bu) = (mus != 0xFFu && mus != 0u && mus < 80u) ? mus : 19u;
        if (vid != 0xFFu) rec_view.video() = vid;
        if (own_vid >= 0) rec_view.video() = static_cast<u8>(own_vid);
    }
    // Moveset: the folder's own, or the base wrestler's.
    const u32 moves = static_cast<u32>(roster_moves(base));
    const u32 dst_m = g_share.ext_moves_addr + static_cast<u32>(k) * MOVES_SIZE;
    if (flags & 2u) {
        copy_rdram(dst_m, w + RTW_MOVES, MOVES_SIZE);
    } else if (from_rom) {
        roster_load_moves(static_cast<s32>(based_on), static_cast<s32>(dst_m));
    } else {
        copy_rdram(dst_m, moves, MOVES_SIZE);
    }
    // Strip unintended base/mod relations (run-in allies ai_word[0..2], manager/valet ai_word[3],
    // relation costumes ai_byte[0..3], and manager-present flag bit 212) from derived folder wrestlers
    // unless explicitly opted in via keep_relations (RTW_FLAGS bit 0x40).
    auto clear_ability_bits = [](u32 ab_base, u32 start_bit, u32 count) {
        for (u32 i = 0; i < count; i++) {
            const u32 pos = start_bit + i;
            const u32 byte_addr = ab_base + (pos >> 3);
            const u8 mask = static_cast<u8>(~(1u << (7u - (pos & 7u))));
            nm::ref<u8>(byte_addr) = static_cast<u8>(static_cast<u8>(nm::ref<u8>(byte_addr)) & mask);
        }
    };
    if ((flags & 0x40u) == 0u) {
        clear_ability_bits(dst_m + 0xB8u, 149u, 60u); // ai_word[0..3] (48 bits) + ai_byte[0..3] (12 bits)
        clear_ability_bits(dst_m + 0xB8u, 212u, 1u);  // flags bit 28 (0x10000000: manager/set-partner present)
    }
    // Clear inherited favourite weapon (bits 81..85) when moveset came from based_on or "weapon": null was set.
    if ((flags & 2u) == 0u || (flags & 0x80u) != 0u) {
        clear_ability_bits(dst_m + 0xB8u, 81u, 5u);
    }
    nm::ref<u8>(g_share.folder_whose_addr + static_cast<u32>(f)) =
        static_cast<u8>((flags & 2u) ? WHOSE_UNKNOWN : moves_whose_native(moves));
}

// Sets which folder's move list seat s should use: its own if it has move slots, else the nearest
// folder it is based on that has them (0 for none).
void folder_list_set_native(s32 s) {
    const s32 fn = nm::ref<s32>(g_share.folder_n_addr);
    const s32 f0 = (s >= 0 && s < fn) ? static_cast<s32>(nm::ref<s32>(g_share.seat_folder_addr + 4u * static_cast<u32>(s))) : -1;
    if (f0 < 0) {
        if (s >= 0 && s < fn) nm::ref<u32>(g_share.folder_list_addr + 4u * static_cast<u32>(s)) = 0u;
        return;
    }
    s32 fl = arcade_wrestler_has_slots_native(f0) ? (f0 + 1) : 0;
    s32 at = s;
    for (s32 depth = 0; !fl && depth < fn; depth++) {
        const u32 w = g_share.folder_w_addr + static_cast<u32>(at) * g_share.rtw_bytes;
        if (static_cast<u8>(nm::ref<u8>(w + RTW_FLAGS)) & 2u) break;
        const u16 bo = folder_u16_native(static_cast<s32>(g_share.ext_all) + at, RTW_BASED_ON);
        const s32 k = ext_index_native(native::roster_id_to_ord(static_cast<u32>(bo)));
        if (k < static_cast<s32>(g_share.ext_all)) break;
        at = k - static_cast<s32>(g_share.ext_all);
        const s32 fa = nm::ref<s32>(g_share.seat_folder_addr + 4u * static_cast<u32>(at));
        if (fa >= 0 && arcade_wrestler_has_slots_native(fa)) fl = fa + 1;
    }
    nm::ref<u32>(g_share.folder_list_addr + 4u * static_cast<u32>(s)) = static_cast<u32>(fl);
}

// Seat currently holding folder f, or -1.
static s32 seat_of_folder_native(s32 f) {
    const s32 fn = nm::ref<s32>(g_share.folder_n_addr);
    for (s32 s = 0; s < fn; s++) {
        if (nm::ref<s32>(g_share.seat_folder_addr + 4u * static_cast<u32>(s)) == f) return s;
    }
    return -1;
}

// Finds a seat for a new folder: an empty one if any, otherwise the least recently used seat that is
// not pinned by the select pages, current picks, match slots, title holders or the saved story.
static s32 seat_free_native() {
    const s32 fn = nm::ref<s32>(g_share.folder_n_addr);
    const s32 busy = nm::ref<s32>(g_share.seat_busy_addr);
    for (s32 s = 0; s < fn; s++) {
        if (nm::ref<s32>(g_share.seat_folder_addr + 4u * static_cast<u32>(s)) < 0 && s != busy) return s;
    }
    // Pin every seat that something on screen or in the save still refers to.
    u8 seat_pin[256]{};
    const auto pin_id = [&](u32 id) {
        id &= 0x0FFFu;
        if (!id) return;
        for (s32 s = 0; s < fn; s++) {
            if (nm::ref<s32>(g_share.seat_folder_addr + 4u * static_cast<u32>(s)) >= 0 &&
                folder_u16_native(static_cast<s32>(g_share.ext_all) + s, RTW_ID) == id) {
                if (s < 256) seat_pin[s] = 1u;
            }
        }
    };
    const auto pin_ord = [&](u32 o) {
        const u32 s = o - (g_share.ext_ord0 + g_share.ext_all);
        if (s < static_cast<u32>(fn) && s < 256u) seat_pin[s] = 1u;
    };
    if (busy >= 0 && busy < 256) seat_pin[busy] = 1u;
    if (static_cast<u32>(nm::costume_records()) != 0u) {
        const s32 pages_n = nm::ref<s32>(g_share.pages_n_addr);
        const s32 max_p = static_cast<s32>(g_share.max_pages);
        for (s32 p = 0; p < pages_n && p < max_p; p++) {
            const u32 pg = page_addr(p);
            const u32 cnt = nm::ref<u16>(pg + PAGE_COUNT);
            for (u32 i = 0; i < 9u && i < cnt; i++) pin_ord(nm::ref<u16>(pg + 4u * i + 2u));
        }
    }
    for (u32 i = 0; i < SEL_PICKS_N; i++) pin_id(nm::ref<u16>(SEL_PICKS + 12u * i));
    if (g_editor_active_sup != 0u) pin_id(g_editor_active_sup);
    for (u32 s = 0; s < g_share.nm_slots_cap; s++) pin_id(nm::ref<u32>(g_share.nm_slot_wrestler_addr + 4u * s));
    for (u32 i = 0; i < SEAT_MATCH_IDS_N; i++) pin_id(nm::ref<u16>(SEAT_MATCH_IDS + 2u * i));
    for (u32 t = 0; t < 7u; t++) {
        const nm::view::TitleRecordView title = title_record_view(t);
        pin_ord(title.holder());
        pin_ord(title.partner());
    }
    const u32 img = static_cast<u32>(nm::flash_save_image());
    if (is_game_ptr(img) && nm::view::SaveImageView(img).saved_progress_kind() != 0xFFu) {
        for (u32 i = 0; i < 16u; i++) {
            pin_ord(nm::ref<u8>(img + SAVE_STORY + 8u + 3u * i));
            pin_ord(nm::ref<u8>(img + SAVE_STORY + 9u + 3u * i));
        }
    }
    // Choose the least recently used unpinned seat; the first pass also skips recently used ones.
    const u32 tick = nm::ref<u32>(g_share.seat_tick_addr);
    for (s32 pass = 0; pass < 2; pass++) {
        s32 best = -1;
        u32 best_used = 0u;
        for (s32 s = 0; s < fn; s++) {
            if (s < 256 && seat_pin[s]) continue;
            const u32 used = nm::ref<u32>(g_share.seat_used_addr + 4u * static_cast<u32>(s));
            if (!pass && tick - used < SEAT_RECENT) continue;
            if (best < 0 || static_cast<s32>(used - best_used) < 0) {
                best = s;
                best_used = used;
            }
        }
        if (best >= 0) return best;
    }
    return -1;
}

// Gives folder f a seat (reusing its current one if seated) and, once the extension roster is built,
// builds its records and move list. Returns the seat or -1 when none can be freed.
s32 seat_take_native(s32 f) {
    if (!g_shared.load(std::memory_order_acquire)) return -1;
    ext_total_native();
    const s32 folder_total = nm::ref<s32>(g_share.folder_total_addr);
    if (f < 0 || f >= folder_total) return -1;
    s32 s = seat_of_folder_native(f);
    if (s >= 0) {
        nm::ref<u32>(g_share.seat_used_addr + 4u * static_cast<u32>(s)) = nm::ref<u32>(g_share.seat_tick_addr);
        return s;
    }
    s = seat_free_native();
    if (s < 0) {
        const u32 ref = nm::ref<u32>(g_share.seats_refused_addr);
        nm::ref<u32>(g_share.seats_refused_addr) = ref + 1u;
        if ((ref & 63u) == 0u) arcade_seat_note_native(3, -1, f, static_cast<s32>(ref + 1u));
        return -1;
    }
    const s32 was = nm::ref<s32>(g_share.seat_folder_addr + 4u * static_cast<u32>(s));
    if (was >= 0) nm::ref<u32>(g_share.seats_given_back_addr) += 1u;
    nm::ref<u32>(g_share.seats_taken_addr) += 1u;
    seat_fill_native(s, f);
    nm::ref<u8>(g_share.seat_photo_dirty_addr + static_cast<u32>(s)) = 1u;
    arcade_seat_note_native(2, s, f, was);
    if (nm::ref<u32>(g_share.ext_built_addr) != 0u) {
        if (static_cast<u32>(nm::costume_records()) == 0u) arcade_seat_note_native(4, s, f, 0);
        const s32 busy = nm::ref<s32>(g_share.seat_busy_addr);
        nm::ref<u32>(g_share.seat_busy_addr) = static_cast<u32>(s);
        folder_finish_native(static_cast<s32>(g_share.ext_all) + s);
        folder_list_set_native(s);
        nm::ref<u32>(g_share.seat_busy_addr) = static_cast<u32>(busy);
    }
    return s;
}

// Extension index of a wrestler id. In staging mode an unseated folder wrestler is given a seat on
// demand (or just reported as present when the seat probe is on).
static s32 ext_of_id_native(u32 id) {
    if (!g_shared.load(std::memory_order_acquire)) return -1;
    const s32 n = ext_total_native();
    for (s32 k = 0; k < n; k++) {
        if (ext_id_native(k) == id && ext_wanted_native(k)) {
            if (k >= static_cast<s32>(g_share.ext_all)) {
                const u32 seat = static_cast<u32>(k) - g_share.ext_all;
                nm::ref<u32>(g_share.seat_used_addr + 4u * seat) = nm::ref<u32>(g_share.seat_tick_addr);
            }
            return k;
        }
    }
    if (nm::ref<u32>(g_share.staging_addr) == 0u || !id || id >= 0x1000u) return -1;
    const s32 f = arcade_wrestler_find_native(id);
    if (f < 0) return -1;
    if (nm::ref<u32>(g_share.seat_probe_addr) != 0u) return static_cast<s32>(g_share.ext_all);
    const s32 s = seat_take_native(f);
    return s >= 0 ? static_cast<s32>(g_share.ext_all) + s : -1;
}

// Wrestler id to roster ordinal: edit ids map directly, stock ids are searched in the game table,
// everything else goes through the extension list (0 if unknown).
s32 roster_id_to_ord(s32 id_arg) {
    const u32 id = static_cast<u32>(id_arg);
    if ((id & 0xF00u) == 0xB00u) return static_cast<s32>(id) - 0xAAD;
    for (s32 o = 0; o < 0x54; o++) {
        if (nm::ref<u16>(table_struct(o, 0)) == id) return o;
    }
    const s32 k = ext_of_id_native(id);
    return k >= 0 ? static_cast<s32>(g_share.ext_ord0) + k : 0;
}

// Pre-seats an upcoming folder wrestler into a staging seat on the game thread once its metadata has
// already been warmed by the background prefetcher (making Royal Rumble Phase 5/9 seating zero-hitch).
void roster_preseat_id(u16 id) {
    if (!g_shared.load(std::memory_order_acquire) || !id || id >= 0x1000u) return;
    if ((id & 0xF00u) == 0xB00u) return;
    for (s32 o = 0; o < 0x54; o++) {
        if (nm::ref<u16>(table_struct(o, 0)) == id) return;
    }
    (void)ext_of_id_native(static_cast<u32>(id));
}

// Builds all extension roster data: records and movesets for every built-in extension wrestler, then
// every seated folder, their move lists, and the removed-relations fix.
void roster_ext_build_all_impl(void) {
    if (!g_shared.load(std::memory_order_acquire)) return;
    for (s32 k = 0; k < static_cast<s32>(g_share.ext_all); k++) {
        if (k == static_cast<s32>(g_share.ext_benoit)) continue;
        for (s32 c = 0; c < 4; c++) {
            ext_build_native(k, c, g_share.ext_rec_addr + static_cast<u32>((k * 4 + c) * REC_SIZE));
        }
        const u32 dst_m = g_share.ext_moves_addr + static_cast<u32>(k) * MOVES_SIZE;
        const s32 sk = stock_ext_row_native(k);
        if (sk >= 0 && stock_has_moves_native(sk)) {
            const u32 stk_m = g_share.stock_w_addr + static_cast<u32>(sk) * g_share.stk_bytes + g_share.stk_moves;
            const bool twin = nm::ref<u32>(g_share.stock_twin_addr) != 0u;
            const u8 said = nm::ref<u8>(g_share.stock_said_addr + static_cast<u32>(sk));
            if (twin && (said & 0x10u) == 0u) {
                const u32 orig_m = ext_moveset_addr(k);
                s32 diff = 0;
                for (u32 i = 0; i < MOVES_SIZE; i++) {
                    if (nm::ref<u8>(stk_m + i) != nm::ref<u8>(orig_m + i)) diff++;
                }
                nm::ref<u8>(g_share.stock_said_addr + static_cast<u32>(sk)) = static_cast<u8>(said | 0x10u);
                arcade_stock_note_native(stock_exe_native(sk), 2, 0, diff, 0u);
            }
            copy_rdram(dst_m, stk_m, MOVES_SIZE);
        } else {
            copy_rdram(dst_m, ext_moveset_addr(k), MOVES_SIZE);
        }
    }
    const s32 total = ext_total_native();
    for (s32 k = static_cast<s32>(g_share.ext_all); k < total; k++) {
        if (ext_wanted_native(k)) folder_finish_native(k);
    }
    const s32 fn = nm::ref<s32>(g_share.folder_n_addr);
    for (s32 s = 0; s < fn; s++) nm::ref<u32>(g_share.folder_list_addr + 4u * static_cast<u32>(s)) = 0u;
    for (s32 s = 0; s < fn; s++) folder_list_set_native(s);
    nm::ref<u32>(g_share.ext_built_addr) = 2u | static_cast<u32>(nm::ref<u32>(g_share.ext_media_addr));
    if (arcade_removed_count_native() > 0) {
        for (s32 k = 0; k < total; k++) {
            rm_relations_native(ext_id_native(k), g_share.ext_moves_addr + static_cast<u32>(k) * MOVES_SIZE);
        }
    }
}

// QA twin aid, run once: for every stock-override costume with its own looks, reads that photo's three
// picture files so their use is exercised and reported.
void stock_twin_photos_native(void) {
    const s32 sn = nm::ref<s32>(g_share.stock_n_addr);
    if (g_stock_twin_photos_done || sn <= 0 || nm::ref<u32>(g_share.stock_twin_addr) == 0u) return;
    g_stock_twin_photos_done = true;
    const u32 buf = native::mem_heap_alloc(2096u + 16u).a;
    if (!buf) return;
    for (s32 k = 0; k < sn; k++) {
        for (s32 c = 0; c < 4; c++) {
            if ((stock_c_flags_native(k, c) & 0x80u) == 0u) continue;
            const u32 base = g_share.stock_w_addr + static_cast<u32>(k) * g_share.stk_bytes +
                             g_share.stk_costume + static_cast<u32>(c) * g_share.stk_c_size;
            const u32 p = nm::ref<u8>(base + g_share.stk_c_photo_off);
            if (p >= 100u || nm::ref<u8>(g_share.stock_photo_said_addr + p) == 7u) continue;
            native::files_read_native(static_cast<s32>(0x45B3u + p), static_cast<s32>(buf));
            native::files_read_native(static_cast<s32>(0x4AADu + 2u * p), static_cast<s32>(buf));
            native::files_read_native(static_cast<s32>(0x4AAEu + 2u * p), static_cast<s32>(buf));
        }
    }
    native::mem_heap_free(buf);
}

// True for wrestler ids in the ranges that are left out of the rivals table.
inline bool rv_port_native(u16 id) {
    return (id >= 0x0105u && id <= 0x0119u) || (id >= 0x060Du && id <= 0x060Fu) ||
           id == 0x030Bu || id == 0x060Bu;
}

// Adds one wrestler to the rivals table (once): his id and the first three relation ids from his
// moveset.
void rv_add_native(u16 id, u32 moves) {
    s32 n = nm::ref<s32>(g_share.rv_n_addr);
    if (!id || id >= 0x1000u || rv_port_native(id) || n >= RV_N) return;
    for (s32 i = 0; i < n; i++) {
        if (nm::ref<u16>(g_share.rv_id_addr + 2u * static_cast<u32>(i)) == id) return;
    }
    nm::ref<u16>(g_share.rv_id_addr + 2u * static_cast<u32>(n)) = id;
    for (u32 k = 0; k < 3u; k++) {
        const u16 rel = static_cast<u16>(rel_get_native(moves + 0xB8u, 149u + 12u * k));
        nm::ref<u16>(g_share.rv_of_addr + 2u * static_cast<u32>(n * 3 + static_cast<s32>(k))) = rel;
    }
    nm::ref<u32>(g_share.rv_n_addr) = static_cast<u32>(n + 1);
}

// Rebuilds the rivals table from every stock wrestler's moveset and every built-in extension
// wrestler's moveset.
void rivals_fill_native() {
    nm::ref<u32>(g_share.rv_n_addr) = 0u;
    const u32 moves = static_cast<u32>(nm::movesets());
    if (moves) {
        for (s32 o = 1; o < 0x54; o++) {
            rv_add_native(static_cast<u16>(roster_ord_to_id(o)), moves + static_cast<u32>(o) * MOVES_SIZE);
        }
    }
    for (s32 k = 0; k < static_cast<s32>(g_share.ext_all); k++) {
        u32 m = g_share.ext_moves_addr + static_cast<u32>(k) * MOVES_SIZE;
        if (k != static_cast<s32>(g_share.ext_benoit)) {
            const s32 sk = stock_ext_row_native(k);
            m = (sk >= 0 && stock_has_moves_native(sk))
                ? (g_share.stock_w_addr + static_cast<u32>(sk) * g_share.stk_bytes + g_share.stk_moves)
                : ext_moveset_addr(k);
        }
        rv_add_native(ext_id_native(k), m);
    }
}

// Builds the whole roster: every stock ordinal's four costume records and moveset, then the extension
// roster, the QA photo pass and the rivals table.
void announce_cache_cole_looks(const u8 looks[0x17], u8 scale);
void roster_build_all(void) {
    native::menu_load_roster_files();
    const u32 recs = static_cast<u32>(nm::costume_records());
    const u32 moves = static_cast<u32>(nm::movesets());
    for (s32 o = 0; o < 0x54; o++) {
        const u32 id = roster_ord_to_id(o);
        for (s32 c = 0; c < 4; c++) {
            const u32 rec = recs + static_cast<u32>((o * 4 + c) * REC_SIZE);
            roster_build_record(static_cast<s32>(id), c, static_cast<s32>(rec));
            if (id == 0x0903u && c == 3) {
                u8 cole_looks[0x17]{};
                for (u32 i = 0; i < 0x17u; i++) cole_looks[i] = nm::ref<u8>(rec + 0x31u + i);
                const u8 cole_scale = static_cast<u8>(native::core_size_code_scale(nm::ref<u8>(rec + 0x4Au)));
                native::announce_cache_cole_looks(cole_looks, cole_scale);
            }
        }
        roster_load_moves(static_cast<s32>(id), static_cast<s32>(moves + static_cast<u32>(o * MOVES_SIZE)));
    }
    native::menu_free_roster_files();
    if (g_shared.load(std::memory_order_acquire)) {
        roster_ext_build_all_impl();
        stock_twin_photos_native();
        rivals_fill_native();
    }
}

// Photo number (0..255, unsigned) of a wrestler's costume, read from the unpacked looks of his roster
// record.
s32 roster_photo_unsigned(s32 id, s32 costume) {
    u8 unpacked_parts[0x40]{};
    const s32 rec = native::mn_superstar_roster_record(id, costume);
    native::parts_unpack_host(rec + nm::field::RosterRecord::packed_looks, unpacked_parts);
    return static_cast<s32>(unpacked_parts[nm::field::Looks::photo]);
}

// Same photo number, passed through the game's original range mask.
s32 roster_photo_clamp(s32 id, s32 costume) {
    const u32 p = static_cast<u32>(native::roster_photo_unsigned(id, costume)) & 0xFFu;
    return static_cast<s32>(p & static_cast<u32>(-static_cast<s32>(p < 0x100u)));
}

// Draws the Superstar Select name panel: the plate (style 3 for edit-wrestler ordinals, 4 otherwise)
// scaled by arg1, plus the flash overlay while the flash timer runs.
void roster_select_name_panel(P<s32> arg0, s32 arg1, s32 arg2) {
    u32 dl_cursor = static_cast<u32>(*arg0);
    if (nm::select_name_panel_flash_on() != 0) {
        s32 t = nm::select_name_panel_flash_timer() + 1;
        if (t >= 0x11) t = 0x10;
        nm::select_name_panel_flash_timer() = t;
    } else {
        nm::select_name_panel_flash_timer() = 0;
    }
    const s32 buf_idx = nm::menu_vertex_buffer_flip();
    nm::select_name_panel_vertex_index() = 0;
    nm::select_name_panel_vertex_buffer() = (buf_idx << 7) + nm::addr::select_name_panel_vertex_banks;
    const s32 ord1 = native::roster_id_to_ord(arg2);
    const s32 is_sup1 = (static_cast<u32>(ord1 - 0x41) >= 0x25u) ? 1 : 0;
    const s32 style = is_sup1 ? 4 : 3;
    const s32 w_half = (arg1 * 0xB6) / 255;
    const s32 h_half = (arg1 * 0x1C) / 255;
    native::htm_draw_tinted_picture_tiles_dl(dl_cursor, static_cast<s32>(nm::select_name_panel_vertex_buffer() + (nm::select_name_panel_vertex_index() * 0x10)), 0x459B, 1, 0xC0 - w_half, 0xC6 - h_half, w_half + 0xC0, h_half + 0xC6, style, 0x90);
    nm::select_name_panel_vertex_index() = nm::select_name_panel_vertex_index() + 4;
    const s32 ord2 = native::roster_id_to_ord(arg2);
    const s32 is_sup2 = (static_cast<u32>(ord2 - 0x41) >= 0x25u) ? 1 : 0;
    const s32 anim = nm::select_name_panel_flash_timer();
    if (static_cast<u32>(anim - 1) < 0xFu) {
        s32 alpha = 0xFF;
        if (anim >= 0xA) alpha = (0xF - anim) * 0x33;
        if (alpha >= 0x100) alpha = 0xFF;
        s32 step = nm::select_name_panel_flash_timer();
        if (step >= 0xB) step = 0xA;
        const s32 dx = (step * 0x4C) >> 1;
        const s32 dy = LIFT_TRUNC_W_D(nm::f64_48() - (static_cast<f64>(nm::select_name_panel_flash_timer()) * nm::f64_1p5_11())) / 2;
        native::htm_draw_tinted_picture_tiles_dl(dl_cursor, static_cast<s32>(nm::select_name_panel_vertex_buffer() + (nm::select_name_panel_vertex_index() * 0x10)), 0x459F, 9, 0x91 - dx, 0xC4 - dy, dx + 0x91, dy + 0xC4, is_sup2, static_cast<u8>(alpha & 0xFF));
    }
    *arg0 = static_cast<s32>(dl_cursor);
}

// Page table in use: the mod's shared one, or the game's own.
static inline u32 pages_tab_now() {
    return g_shared.load(std::memory_order_acquire) ? g_share.pages_tab_addr : nm::addr::roster_pages_table;
}

// Number of select pages in use (12 when nothing is shared).
static inline s32 pages_n_now() {
    if (!g_shared.load(std::memory_order_acquire)) return 12;
    const s32 n = nm::ref<s32>(g_share.pages_n_addr);
    return n > 0 ? n : 12;
}

// Steps the select screen one page back (negative) or forward, skipping pages with no selectable
// wrestler, and for single steps sets up the slide between the two select screens. Returns the screen
// to show.
s32 roster_select_step_page(s32 arg0) {
    s32 target_screen = nm::menu_screen();
    nm::select_slide_speed() = 0;
    if (native::roster_sel_in_pack_grid()) {
        if (g_pack_pages_n <= 1) {
            nm::select_shown_page() = 0;
            return target_screen;
        }
        const s32 step = (arg0 < 0) ? -1 : 1;
        g_sel_pack_page = (g_sel_pack_page + step + g_pack_pages_n) % g_pack_pages_n;
        nm::select_shown_page() = static_cast<s16>(g_sel_pack_page);
        if (arg0 == 1 || arg0 == -1) {
            nm::select_half_sliding() = 1;
            const s32 cur_screen = nm::menu_screen();
            nm::select_slide_offset() = static_cast<s16>(arg0 * 0x60);
            target_screen = (-(cur_screen == 0x1A) & 0x1B) | 0x1A;
            const nm::view::MenuScreenView target_rec = menu_screen_view(target_screen);
            const nm::view::MenuScreenView cur_rec = menu_screen_view(cur_screen);
            target_rec.x_offset() = 0;
            cur_rec.x_offset() = nm::select_slide_offset();
            target_rec.ease_step() = 0;
            target_rec.ease_value() = 0;
            cur_rec.ease_step() = 0;
            cur_rec.ease_value() = 0;
            native::awa_position_select_halves(1);
        }
        return target_screen;
    }
    const s32 pn = pages_n_now();
    if (pn <= 1) {
        nm::select_shown_page() = 0;
        nm::ref<s32>(nm::addr::current_roster_page_ptr) = static_cast<s32>(pages_tab_now());
        return target_screen;
    }
    s32 guard = 0;
    do {
        if (arg0 < 0) {
            const u32 p = static_cast<u32>(static_cast<u16>(nm::select_shown_page())) - 1u;
            nm::select_shown_page() = static_cast<s16>(p);
            if (p & 0x8000u) {
                nm::select_shown_page() = static_cast<s16>(pn - 1);
            }
        } else {
            const u32 p = static_cast<u32>(static_cast<u16>(nm::select_shown_page())) + 1u;
            nm::select_shown_page() = static_cast<s16>(p);
            if (static_cast<s32>(static_cast<s16>(p)) >= pn) {
                nm::select_shown_page() = 0;
            }
        }
        if (++guard > pn + 1) break;
    } while (native::otf_select_page_has_pick(static_cast<s32>(nm::select_shown_page())) == 0);
    nm::ref<s32>(nm::addr::current_roster_page_ptr) = static_cast<s32>((static_cast<s32>(nm::select_shown_page()) * 0x38) + static_cast<s32>(pages_tab_now()));
    if (arg0 == 1 || arg0 == -1) {
        nm::select_half_sliding() = 1;
        const s32 cur_screen = nm::menu_screen();
        nm::select_slide_offset() = static_cast<s16>(arg0 * 0x60);
        target_screen = (-(cur_screen == 0x1A) & 0x1B) | 0x1A;
        const nm::view::MenuScreenView target_rec = menu_screen_view(target_screen);
        const nm::view::MenuScreenView cur_rec = menu_screen_view(cur_screen);
        target_rec.x_offset() = 0;
        cur_rec.x_offset() = nm::select_slide_offset();
        target_rec.ease_step() = 0;
        target_rec.ease_value() = 0;
        cur_rec.ease_step() = 0;
        cur_rec.ease_value() = 0;
        native::awa_position_select_halves(1);
    }
    return target_screen;
}

void restore_flat_layout_native(void);

// Enters a select page: moves on to the first page that has a selectable wrestler, binds the page
// pointer (or the special page list in menu context 0xC), and optionally resets the picks or pre-picks
// the title holders.
void roster_select_init_page(s32 arg0, s32 arg1) {
    const s32 prev_scr = static_cast<s32>(static_cast<u16>(nm::menu_screen()));
    const bool from_outside = (static_cast<u32>(prev_scr - 0x1A) >= 2u) || (arg1 != 0);
    if (from_outside) {
        if (native::roster_sel_packs_enabled()) {
            g_sel_level = 0;
            g_sel_pack_page = 0;
            nm::select_shown_page() = 0;
            nm::select_cursor() = 0;
            nm::actor_mode_3() = -1;
            nm::actor_mode_2() = -1;
            nm::actor_mode_1() = -1;
            nm::actor_modes() = -1;
        } else {
            g_sel_level = 1;
            if (g_pages_scoped_to_pack) {
                restore_flat_layout_native();
            }
        }
    }
    if (!native::roster_sel_in_pack_grid()) {
        const s32 pn = pages_n_now();
        s32 guard = 0;
        for (;;) {
            if (native::otf_select_page_has_pick(static_cast<s32>(nm::select_shown_page())) == 0) {
                const s32 next = static_cast<s32>(static_cast<u16>(nm::select_shown_page())) + 1;
                nm::select_shown_page() = static_cast<s16>(next);
                if (static_cast<s32>(static_cast<s16>(next)) >= pn) {
                    nm::select_shown_page() = 0;
                }
                if (++guard > pn + 1) break;
                continue;
            }
            break;
        }
    }
    if (native::ovl_menu_context() == 0xC) {
        native::chs_fill_label_pairs_8015B828(arg0 - 0x1A);
        nm::ref<s32>(nm::addr::current_roster_page_ptr) = static_cast<s32>((arg0 * 0x38) + nm::addr::roster_select_page_table);
        nm::select_state() = 0x83;
    } else if (!native::roster_sel_in_pack_grid()) {
        nm::ref<s32>(nm::addr::current_roster_page_ptr) = static_cast<s32>((static_cast<s32>(nm::select_shown_page()) * 0x38) + static_cast<s32>(pages_tab_now()));
    }
    native::ssd_enter_select_page(arg0);
    g_select_prefetch_last_sig = 0u;
    if (static_cast<u32>(static_cast<s32>(static_cast<u16>(nm::menu_screen())) - 0x1A) >= 2u) {
        nm::select_half_sliding() = 0;
    }
    if (arg1 != 0) {
        s32 title_slot = nm::title_on_the_line();
        if (title_slot >= 0) {
            const bool title_is_tag = native::belts_index_is_tag(title_slot);
            if (nm::match_type() & static_cast<s32>(nm::consts::MatchType::kLayout4Picks)) {
                if (!title_is_tag || native::menus_is_large_tag_match()) {
                    nm::title_on_the_line() = -1;
                    title_slot = -1;
                }
            } else {
                if (title_is_tag) {
                    nm::title_on_the_line() = -1;
                }
                title_slot = nm::title_on_the_line();
            }
            native::belts_sync_active_from_title_index(title_slot);
        }
        native::eng_clear_picks();
        if (title_slot >= 0) {
            native::glc_pick_title_holders(1);
        }
    }
    native::awa_position_select_halves(nm::select_half_sliding());
}

// Toggles the page-name drop-down on the select screen: opening it lists every page that has a
// selectable wrestler and locks the other rows; closing it jumps to the chosen page and unlocks them.
void roster_select_page_list(s32 arg0) {
    if (native::roster_sel_in_pack_grid()) return;
    const nm::view::MenuScreenView screen_view = menu_screen_view(arg0);
    const nm::view::MenuRowView rows_view(screen_view.rows());
    const nm::view::MenuRowView list_row = rows_view[9];
    s32 sound_id = 0;
    if ((list_row.label()) & 0x80) {
        const s32 sel_state = nm::select_state();
        const s32 chosen_page = static_cast<s32>(static_cast<u16>(nm::ref<u16>(nm::addr::button_layout_rows + static_cast<u32>(list_row.word_7a() * 2))));
        nm::select_shown_page() = static_cast<s16>(chosen_page);
        nm::ref<s32>(nm::addr::current_roster_page_ptr) = static_cast<s32>((static_cast<s32>(static_cast<s16>(chosen_page)) * 0x38) + static_cast<s32>(pages_tab_now()));
        if (sel_state != 1) {
            list_row.flags() = static_cast<u16>(list_row.flags() | 8u);
        }
        list_row.label() = static_cast<u16>(static_cast<u16>(nm::select_shown_page()) + 0x32C0u);
        native::menu_start_row_slide(static_cast<s32>(list_row.addr()), 0, 0x10, 0xE0);
        screen_view.cursor() = list_row.word_78();
        native::caa_fill_select_page_rows(arg0);
        for (s32 i = 0; i < 0xD; i++) {
            if (i != 9) rows_view[i].flags() &= 0xFFFDu;
        }
        const s32 cur_row_idx = screen_view.cursor();
        screen_view.cursor() = static_cast<s16>(native::brc_nearest_selectable_row(cur_row_idx, static_cast<s32>(screen_view.addr())));
        sound_id = 0x40A;
    } else {
        if (nm::select_state() != 1) {
            list_row.flags() = static_cast<u16>(list_row.flags() & 0xFFF7u);
        }
        const s32 pn = pages_n_now();
        s32 page_idx = 0;
        u32 selected_entry = 0u;
        u32 entry_count = 0u;
        P<s16> page_entry_ptr = nm::ptr<s16>(nm::addr::button_layout_rows);
        list_row.label() = static_cast<u16>(list_row.label() | 0x80u);
        native::menu_start_row_slide(static_cast<s32>(list_row.addr()), 3, 0x10, 0xE0);
        do {
            if (page_idx == (list_row.label() & 0x1F)) {
                selected_entry = entry_count;
            }
            if (native::otf_select_page_has_pick(page_idx) != 0) {
                *page_entry_ptr = static_cast<s16>(page_idx);
                page_entry_ptr += 2;
                entry_count += 1u;
            }
            page_idx += 1;
        } while (page_idx < pn);
        const s32 half = static_cast<s32>(entry_count + (entry_count >> 0x1F)) >> 1;
        list_row.list_top() = static_cast<s16>(static_cast<s32>(entry_count) - half);
        list_row.list_count() = static_cast<s16>(half);
        const u32 saved_cursor = static_cast<u16>(screen_view.cursor());
        list_row.word_7a() = static_cast<s16>(selected_entry);
        list_row.word_7c() = static_cast<u16>(selected_entry);
        list_row.word_78() = static_cast<s16>(saved_cursor);
        screen_view.cursor() = 9;
        for (s32 i = 0; i < 0xD; i++) {
            if (i != 9) rows_view[i].flags() |= 2u;
        }
        sound_id = 0x413;
    }
    nm::menu_sound() = sound_id;
}

// Page editor: swaps the held wrestler's box with the box under the cursor (possibly on another page)
// and closes up any gaps on both pages. Operates on g_all_logical_pages when active (unbounded pages!).
void roster_page_editor_swap(P<void> arg0) {
    const s32 editor_superstar = nm::view::EditorStateView(arg0).superstar();
    const u16 held_id = static_cast<u16>(nm::select_held_id() & 0x7FFF);
    const s32 src_page_idx = nm::select_held_box_entry();
    const s32 dest_page_idx = native::editor_box_page_id(nm::select_box());
    const u16 want_b = static_cast<u16>(editor_superstar & -static_cast<s32>(~editor_superstar != 0) & 0x7FFF);

    if (!g_all_logical_pages.empty() &&
        src_page_idx >= 0 && src_page_idx < static_cast<s32>(g_all_logical_pages.size()) &&
        dest_page_idx >= 0 && dest_page_idx < static_cast<s32>(g_all_logical_pages.size())) {
        LogicalPage& pa = g_all_logical_pages[static_cast<size_t>(src_page_idx)];
        LogicalPage& pb = g_all_logical_pages[static_cast<size_t>(dest_page_idx)];
        auto it_a = std::find(pa.ids.begin(), pa.ids.end(), held_id);
        if (it_a != pa.ids.end()) {
            if (want_b == 0u) {
                // Move held wrestler into an empty slot on destination page (up to 9 per page).
                if (src_page_idx != dest_page_idx && pb.ids.size() < 9u) {
                    pa.ids.erase(it_a);
                    pb.ids.push_back(held_id);
                }
            } else {
                auto it_b = std::find(pb.ids.begin(), pb.ids.end(), want_b);
                if (it_b != pb.ids.end()) {
                    std::swap(*it_a, *it_b);
                }
            }
            // Refresh any visible page slots in pages_tab_now() that map to src_page_idx or dest_page_idx!
            const s32 pn = pages_n_now();
            if (g_ring_on) {
                for (s32 j = 0; j < g_ring_w && j < MAX_PAGES_CAP; j++) {
                    if (g_ring_page[j] == src_page_idx) load_logical_page_into_slot_native(j, src_page_idx);
                    else if (g_ring_page[j] == dest_page_idx) load_logical_page_into_slot_native(j, dest_page_idx);
                }
            } else {
                if (src_page_idx < pn) load_logical_page_into_slot_native(src_page_idx, src_page_idx);
                if (dest_page_idx < pn && dest_page_idx != src_page_idx) load_logical_page_into_slot_native(dest_page_idx, dest_page_idx);
            }
            // Recompute PackInfo wrestler counts so Pack Select stays accurate!
            for (PackInfo& pk : g_packs) {
                s32 wc = 0;
                for (s32 k = 0; k < pk.page_count; k++) {
                    const s32 gi = pk.first_logical + k;
                    if (gi >= 0 && gi < static_cast<s32>(g_all_logical_pages.size())) {
                        wc += static_cast<s32>(g_all_logical_pages[static_cast<size_t>(gi)].ids.size());
                    }
                }
                pk.wrestler_count = wc;
            }
            g_stable_layout_dirty = true;
        }
        return;
    }

    const u32 tab = pages_tab_now();
    const u32 pg_a = tab + static_cast<u32>(src_page_idx * 0x38);
    const u32 pg_b = tab + static_cast<u32>(dest_page_idx * 0x38);
    u32 box_a = 0u;
    for (u32 i = 0u; i < 9u; i++) {
        if (nm::ref<u16>(pg_a + 4u * i) == held_id) {
            box_a = pg_a + 4u * i;
            break;
        }
    }
    u32 box_b = 0u;
    for (u32 i = 0u; i < 9u; i++) {
        if (nm::ref<u16>(pg_b + 4u * i) == want_b) {
            box_b = pg_b + 4u * i;
            break;
        }
    }
    if (box_a != 0u && box_b != 0u) {
        u8 tmp[4];
        for (u32 k = 0u; k < 4u; k++) tmp[k] = nm::ref<u8>(box_a + k);
        for (u32 k = 0u; k < 4u; k++) nm::ref<u8>(box_a + k) = nm::ref<u8>(box_b + k);
        for (u32 k = 0u; k < 4u; k++) nm::ref<u8>(box_b + k) = tmp[k];
        auto compact_page = [](u32 pg) {
            u32 dst = 0u;
            for (u32 src = 0u; src < 9u; src++) {
                if (nm::ref<u16>(pg + 4u * src) != 0u) {
                    if (dst != src) {
                        for (u32 k = 0u; k < 4u; k++) nm::ref<u8>(pg + 4u * dst + k) = nm::ref<u8>(pg + 4u * src + k);
                    }
                    dst++;
                }
            }
            nm::ref<u16>(pg + PAGE_COUNT) = static_cast<u16>(dst);
            for (u32 i = dst; i < 9u; i++) {
                nm::ref<u16>(pg + 4u * i + 0u) = 0u;
                nm::ref<u16>(pg + 4u * i + 2u) = 0u;
            }
        };
        compact_page(pg_a);
        compact_page(pg_b);
    }
}

// Builds the superstars list for the records screen - every existing wrestler on the select pages, by
// ordinal - then sorts it by the stat column chosen in arg0. Returns the number listed.
s32 roster_superstars_list(s32 arg0) {
    const u32 tab = pages_tab_now();
    const s32 pn = pages_n_now();
    s32 stat_a = 0;
    s32 list_count = 0;
    s32 stat_b = 0;
    s32 sort_pass = 0;
    for (;;) {
        s32 outer_idx = list_count - 2;
        // Pass 0 collects the ordinals; later passes are bubble sorts on one stat field each.
        if (sort_pass == 0) {
            list_count = 0;
            for (s32 p = 0; p < pn; p++) {
                const u32 pg = tab + static_cast<u32>(p) * PAGE_STRIDE;
                const s32 cnt = static_cast<s32>(static_cast<u16>(nm::ref<u16>(pg + PAGE_COUNT)));
                for (s32 i = 0; i < cnt; i++) {
                    const s32 id = static_cast<s32>(native::mn_select_page_superstar(p, i));
                    if (native::core_superstar_exists(id) != 0) {
                        const s32 ord = static_cast<s32>(native::mn_select_box_ordinal(p, i));
                        nm::ref<u8>(static_cast<u32>(nm::superstar_side_table_b()) + static_cast<u32>(list_count)) = static_cast<u8>(ord);
                        list_count += 1;
                    }
                    const s32 cur_cnt = static_cast<s32>(static_cast<u16>(nm::ref<u16>(pg + PAGE_COUNT)));
                    if (i + 1 >= cur_cnt) break;
                }
            }
        } else if (outer_idx >= 0) {
            do {
                const u32 idx_base = static_cast<u32>(nm::superstar_side_table_b());
                const u32 stats_base = static_cast<u32>(nm::superstar_extra_data_block());
                u32 rec_a = stats_base + static_cast<u32>(static_cast<u8>(nm::ref<u8>(idx_base + static_cast<u32>(outer_idx)))) * 0xAu;
                s32 inner_idx = list_count - 1;
                while (outer_idx < inner_idx) {
                    const u32 ib = static_cast<u32>(nm::superstar_side_table_b());
                    const u32 sb = static_cast<u32>(nm::superstar_extra_data_block());
                    const u32 rec_b = sb + static_cast<u32>(static_cast<u8>(nm::ref<u8>(ib + static_cast<u32>(inner_idx)))) * 0xAu;
                    bool swap = false;
                    if (sort_pass != 2) {
                        if (sort_pass < 3) {
                            if (sort_pass == 1) {
                                stat_a = nm::ref<s16>(rec_a + 6u);
                                stat_b = nm::ref<s16>(rec_b + 6u);
                            }
                            swap = stat_a < stat_b;
                        } else {
                            if (sort_pass == 3) {
                                stat_a = nm::ref<s16>(rec_a + 8u);
                                stat_b = nm::ref<s16>(rec_b + 8u);
                            }
                            swap = stat_a < stat_b;
                        }
                    } else {
                        stat_a = nm::ref<s16>(rec_a + 0u);
                        stat_b = nm::ref<s16>(rec_b + 0u);
                        swap = stat_a < stat_b;
                    }
                    if (swap) {
                        const u32 ib2 = static_cast<u32>(nm::superstar_side_table_b());
                        const u8 a_v = nm::ref<u8>(ib2 + static_cast<u32>(outer_idx));
                        const u8 b_v = nm::ref<u8>(ib2 + static_cast<u32>(inner_idx));
                        stat_a = static_cast<s32>(b_v);
                        nm::ref<u8>(ib2 + static_cast<u32>(inner_idx)) = a_v;
                        nm::ref<u8>(ib2 + static_cast<u32>(outer_idx)) = b_v;
                        rec_a = static_cast<u32>(nm::superstar_extra_data_block()) + static_cast<u32>(b_v) * 0xAu;
                    }
                    inner_idx -= 1;
                }
                outer_idx -= 1;
            } while (outer_idx >= 0);
        }
        if (sort_pass != arg0) {
            sort_pass += 1;
            if (sort_pass < 4) continue;
        }
        return list_count;
    }
    return 0;
}

// File number of the full-colour photo texture for photo p (game range, then the two extension
// ranges).
inline u16 photo_tex_file(u32 p) {
    if (p < 100u) return static_cast<u16>(0x45B3u + p);
    if (static_cast<u32>(p + 0x45B3u) < 0x45B3u + 128u) return static_cast<u16>(0x4C03u + (p - 100u));
    return static_cast<u16>(0x7C00u + (p - 128u));
}

// File number of the CI4 menu photo; the argument is twice the photo number.
inline s32 photo_ci4_file(u32 two_p) {
    const u32 rd = two_p + 0x4AAEu;
    if (two_p < 200u) return static_cast<s32>(static_cast<s16>(rd));
    if (rd < 0x4AAEu + 256u) return static_cast<s32>(static_cast<s16>(two_p + 0x4C20u - 200u));
    return static_cast<s32>(static_cast<s16>(two_p + 0x7C81u - 256u));
}

// File number of the palette for photo_ci4_file's picture.
inline s32 photo_tlut_file(u32 two_p) {
    const u32 rd = two_p + 0x4AADu;
    if (two_p < 200u) return static_cast<s32>(static_cast<s16>(rd));
    if (rd < 0x4AADu + 256u) return static_cast<s32>(static_cast<s16>(two_p + 0x4C1Fu - 200u));
    return static_cast<s32>(static_cast<s16>(two_p + 0x7C80u - 256u));
}

// Host-buffer mirror of pmc_copy_superstar_list_name.
inline void roster_copy_superstar_list_name_host(s32 index, u8* out, size_t cap) {
    if (out == nullptr || cap == 0) return;
    const s32 data = native::qcs_load_page_text_file(0x4A55);
    const u8 count = nm::view::DataTableHeaderView(data).count_byte();
    if (index < 0) {
        out[0] = count;
        return;
    }
    if (index >= static_cast<s32>(count)) {
        native::eng_format_string_host(out, cap, static_cast<s32>(nm::addr::rom_label_error), 0, 0);
        return;
    }
    P<u8> p(static_cast<u32>(data + 9));
    for (s32 i = index; i != 0; --i) {
        p += 1;
        while (*p != 0) {
            p += 1;
        }
        p += 1;
    }
    out[0] = *p;
    u32 str = (p + 1).a;
    size_t k = 1;
    while (k + 1 < cap) {
        const u8 ch = *P<u8>(str++);
        out[k++] = ch;
        if (ch == 0) return;
    }
    out[cap - 1] = 0;
}

// Edit mode photo picker: highlights or un-highlights one grid tile; a highlighted tile also gets the
// cursor, a large preview of the photo (extended file numbering) and the name of who it belongs to.
void roster_caw_photo_preview(s32 arg0, s32 arg1, s32 arg2) {
    s32 flash_widget_id;

    if ((arg2 & 0xFF) != 0) {
        native::gwm_widget_set_scale(1, arg0, 1.25f, 1.25f, 0);
        native::gwm_menu_widget_command(1, arg0, 8, -1, 0, 0);
        native::gwm_menu_widget_command(1, arg0, 0xA, -0xBB8, 0, 0);
        native::gwm_menu_widget_command(1, arg0 + 0x19, 0, 0x80, 0, 0);
        native::gwm_menu_widget_command(1, 0x3A, 0x13, 3, 0, 1);
        native::gwm_menu_widget_command(1, 0x3A, 0xA, -0x1388, 0, 0);
        native::gwm_menu_widget_command(1, 0x3B, 0xA, -0xFA0, 0, 0);
        native::gwm_menu_widget_command(1, 0x3A, 2, ((arg0 % 5) * 0x1E) + 0x3C, ((arg0 / 5) * 0x1E) + 0x4B, 1);
        native::gwm_widget_set_scale(1, 0x3A, 1.0f, 1.0f, 1);
        native::gwm_menu_widget_command(1, static_cast<s32>(static_cast<u8>(nm::ref<u8>(nm::addr::ai_plan_65_66_f64_130))) + 0x32, 0, 0x80, 0, 0);
        native::gwm_menu_widget_command(1, static_cast<s32>(static_cast<u8>(nm::ref<u8>(nm::addr::ai_plan_65_66_f64_130))) + 0x35, 0, 0x80, 0, 0);
        const u32 two_p = static_cast<u32>(arg1 * 2);
        const u32 t0 = static_cast<u32>(static_cast<u8>(nm::ref<u8>(nm::addr::ai_plan_65_66_f64_130))) ^ 1u;
        nm::ref<u8>(nm::addr::ai_plan_65_66_f64_130) = static_cast<u8>(t0);
        native::gla_make_picture_widget(1, static_cast<s32>(t0) + 0x32, 0xFA, 0x87, 0x46, 0x46, static_cast<u16>(photo_ci4_file(two_p)), static_cast<u16>(photo_tlut_file(two_p)), -1, -1, 0x1000);
        native::gwm_menu_widget_command(1, static_cast<s32>(static_cast<u8>(nm::ref<u8>(nm::addr::ai_plan_65_66_f64_130))) + 0x32, 0, 0x8005, -0x7D0, 0);
        u8 name_buf[64]{};
        roster_copy_superstar_list_name_host(arg1, name_buf, sizeof(name_buf));
        native::gwm_make_text_widget_host(1, static_cast<s32>(static_cast<u8>(nm::ref<u8>(nm::addr::ai_plan_65_66_f64_130))) + 0x35, 0xFA, 0x5A, 0x10, 0x10, name_buf + 1, 5, -1, -1);
        flash_widget_id = static_cast<s32>(static_cast<u8>(nm::ref<u8>(nm::addr::ai_plan_65_66_f64_130))) + 0x35;
    } else {
        native::gwm_widget_set_scale(1, arg0, 1.0f, 1.0f, 0);
        native::gwm_menu_widget_command(1, arg0, 8, -0x505051, 0, 0);
        native::gwm_menu_widget_command(1, arg0, 0xA, -0x3E8, 0, 0);
        flash_widget_id = arg0 + 0x19;
    }
    native::gwm_menu_widget_command(1, flash_widget_id, 0, 0x8005, -0x7D0, 0);
}

// Edit mode photo picker grid: builds the 5x5 page of photo tiles with frames and returns how many
// were made, or hides all 25 tiles when arg2 is 0.
s32 roster_caw_photo_grid(s32 arg0, s32 arg1, s32 arg2) {
    if ((arg2 & 0xFF) != 0) {
        const s32 page = static_cast<s8>(arg0);
        const s32 page_base = page * 25;
        s32 count = 0;
        s32 y = 0x4B;
        for (s32 row = 0; row < 5; row++, y += 0x1E) {
            s32 x = 0x3C;
            for (s32 col = 0; col < 5; col++, x += 0x1E) {
                const s32 idx = row * 5 + col;
                const s32 p = nm::ref<s8>(static_cast<u32>(arg1 + page_base + idx));
                if (p != -1 && (idx + page_base) < 0x64) {
                    const u32 two_p = static_cast<u32>(p * 2);
                    native::gla_make_picture_widget(1, idx, x, y, 0x1C, 0x1C, static_cast<u16>(photo_ci4_file(two_p)), static_cast<u16>(photo_tlut_file(two_p)), -1, -1, 0x1000);
                    const s32 frame_idx = idx + 0x19;
                    native::gla_make_picture_widget(1, frame_idx, x, y, 0x1C, 0x1C, 0x4A94, 0x4A93, idx, -1, 0);
                    native::gwm_menu_widget_command(1, idx, 0xA, -0x3E8, 0, 0);
                    native::gwm_menu_widget_command(1, frame_idx, 0xA, -0x7D0, 0, 0);
                    native::gwm_menu_widget_command(1, idx, 8, -0x505051, 0, 0);
                    native::gwm_menu_widget_command(1, idx, 0x10, 0xA, 0, 1);
                    count += 1;
                }
            }
        }
        return count;
    }
    for (s32 i = 0; i < 0x19; i++) {
        native::gwm_menu_widget_command(1, i, 0xF, 5, 0, 1);
    }
    return 0;
}

// Story HUD pick panel: two frames, the current pick's photo (extended file numbering), the pulsing
// name plate and the "n of m" pick counter text.
void roster_story_hud_photo(P<P<s32>> arg0, s32 arg1) {
    u32 dl_cursor = nm::ref<u32>(static_cast<u32>(arg0));
    const nm::view::MenuScreenView scr = menu_screen_view(nm::menu_screen());
    const nm::view::MenuRowView slot_rec = nm::view::MenuRowView(scr.rows())[scr.cursor()];
    s32 s2 = arg1;
    for (u32 i = 0; i < 2u; i++, s2 += 0x40) {
        const nm::view::MenuFrameRectView rect(nm::addr::mode_panel_pair_frame_boxes + i * 0x10u);
        native::htm_draw_tinted_picture_tiles_dl(dl_cursor, s2, 0x459A, 3, rect.top(), rect.bottom(), rect.left(), rect.right(), 2, 0x80);
    }
    const u32 slot_kd = static_cast<u32>(static_cast<u16>(slot_rec.kind_data()));
    if ((slot_kd & 0xF000u) == 0xF000u) {
        std::string pname;
        bool is_mod = false;
        s32 wcnt = 0;
        if (native::roster_sel_pack_info(static_cast<s32>(slot_kd & 0x0FFFu), pname, is_mod, wcnt)) {
            const std::filesystem::path logo_p = arcade_pack_logo_path(pname, is_mod);
            if (!logo_p.empty()) {
                arcade_hd::OverlayCmd c;
                c.path = logo_p;
                c.x0 = float(nm::ref<s32>(nm::addr::mode_panel_pair_frame_texts));
                c.y0 = float(nm::ref<s32>(nm::addr::story_hud_photo_rect_x));
                c.x1 = float(nm::ref<s32>(nm::addr::story_hud_photo_rect_y));
                c.y1 = float(nm::ref<s32>(nm::addr::story_hud_photo_rect_z));
                c.alpha = 1.0f;
                c.rgb = 1.0f;
                c.flags = arcade_hd::NONE;
                nm::view::GfxView(dl_cursor).w0_u() = arcade_hd::G_EX_HD_OVERLAY;
                nm::view::GfxView(dl_cursor).w1_u() = arcade_view_queue_hd_overlay(c);
                dl_cursor += 8u;
            }
        }
    } else {
        const u32 photo = static_cast<u32>(native::roster_photo_unsigned(static_cast<s32>(slot_kd), static_cast<s32>(static_cast<u16>(slot_rec.label()) & 3u))) & 0xFFu;
        native::gea_draw_screen_picture_dl(dl_cursor, static_cast<s32>(photo_tex_file(photo)), nm::ref<s32>(nm::addr::mode_panel_pair_frame_texts), nm::ref<s32>(nm::addr::story_hud_photo_rect_x), nm::ref<s32>(nm::addr::story_hud_photo_rect_y), nm::ref<s32>(nm::addr::story_hud_photo_rect_z), 0xFF);
    }
    const s32 alpha = static_cast<s32>(static_cast<u32>(nm::mode_header_pulse() * 5 - 0x80) & 0xFFu);
    native::htm_draw_tinted_picture_tiles_dl(dl_cursor, s2, 0x459D, 0, nm::ref<s32>(nm::addr::select_card_frame_x0), nm::ref<s32>(nm::addr::select_card_frame_y0), nm::ref<s32>(nm::addr::select_card_frame_x1), nm::ref<s32>(nm::addr::select_card_frame_y1), 4, static_cast<u8>(alpha));
    native::gea_draw_screen_picture_dl(dl_cursor, 0x459C, nm::ref<s32>(nm::addr::select_card_frame_x0), nm::ref<s32>(nm::addr::select_card_frame_y0), nm::ref<s32>(nm::addr::select_card_frame_x1), nm::ref<s32>(nm::addr::select_card_frame_y1), 0xFF);
    const nm::view::GfxView gfx(dl_cursor);
    gfx[0].w0_u() = 0xE7000000u;
    gfx[0].w1_u() = 0u;
    gfx[1].w0_u() = nm::consts::Gbi::kSetEnvColor;
    gfx[1].w1_u() = 0xFFFFFF00u;
    gfx[2].w0_u() = 0xFA000000u;
    gfx[2].w1_u() = 0x91FF20FFu;
    dl_cursor = gfx.addr() + 3u * nm::consts::RecordSize::kGfx;
    const s32 a0_2 = nm::picks_wanted();
    s32 a1 = nm::picks_placed() + 1;
    if (a0_2 < a1) a1 = a0_2;
    native::ssd_draw_text_centred_scaled_dl(dl_cursor, a1, 0x16D, 0x82, 0xFF, 0x8030, 0x23, 0x10);
    native::ssd_draw_text_centred_scaled_dl(dl_cursor, static_cast<s32>(nm::addr::story_hud_photo_caption), 0x17E, 0x8C, 0xFF, 0x8030, 0x64, 0x64);
    native::ssd_draw_text_centred_scaled_dl(dl_cursor, static_cast<s32>(nm::picks_wanted()), 0x190, 0x91, 0xFF, 0x8030, 0x23, 0x10);
    nm::ref<u32>(static_cast<u32>(arg0)) = dl_cursor;
}

// Survival result screen: draws the wrestler's name and photo (extended file numbering), the time,
// rating, four bonus counts and the money earned.
void roster_survival_result_photo(P<P<void>> arg0) {
    const nm::view::GfxView gfx(static_cast<u32>(nm::ref<u32>(static_cast<u32>(arg0))));
    gfx[0].w0_u() = 0xE200001Cu;
    gfx[0].w1_u() = 0x00504240u;
    gfx[1].w0_u() = 0xFC5196A3u;
    gfx[1].w1_u() = 0x112CFE7Fu;
    gfx[2].w0_u() = 0xFA000000u;
    gfx[2].w1_u() = 0x000000FFu;
    u32 dl_cursor = gfx.addr() + 3u * nm::consts::RecordSize::kGfx;
    native::ssd_draw_text_centred_scaled_dl(dl_cursor, static_cast<s32>(nm::addr::surv_result_label_0), 0x82, 0x4B, 0xFF, 0x8030, 0x5A, 0x12);
    const s16 v0 = nm::result_time_minutes();
    const s32 s1 = static_cast<u16>(nm::match_slot_superstar_ids());
    const s32 s2 = nm::match_slot_costume_bytes();
    const s32 s7 = nm::result_time_seconds();
    const s32 fp = nm::match_bonus_count_1();
    const s32 s5 = static_cast<s16>(v0 / 60);
    const s32 bonus_count_2 = nm::match_bonus_count_2();
    const s32 bonus_count_3 = nm::match_bonus_count_3();
    const s32 s6 = static_cast<s16>(v0 % 60);
    const s32 bonus_count_4 = nm::match_bonus_count_4();
    const s32 name_ptr = native::menu_superstar_name(s1, s2);
    native::ssd_draw_text_centred_scaled_dl(dl_cursor, name_ptr, 0x8C, 0x6E, 0xFF, 0x8030, 0x8C, 0x12);
    const u32 photo = static_cast<u32>(native::roster_photo_unsigned(s1, s2)) & 0xFFu;
    native::gea_draw_screen_picture_dl(dl_cursor, static_cast<s32>(photo_tex_file(photo)), 0x69, 0x8C, 0xA5, 0xB4, 0xFF);
    native::ssd_draw_text_centred_scaled_dl(dl_cursor, static_cast<s32>(nm::addr::surv_result_label_1), 0xFA, 0x50, 0xFF, 0x30, 0x3C, 0xF);
    native::ssd_draw_text_centred_scaled_dl(dl_cursor, static_cast<s32>((s5 < 0xA) ? static_cast<s32>(nm::addr::roster_edit_panel_rect + static_cast<u32>(s5 * 3)) : s5), 0x140, 0x50, 0xFF, 0x30, 0x1E, 0xF);
    native::ssd_draw_text_centred_scaled_dl(dl_cursor, static_cast<s32>(nm::addr::roster_page_header_text), 0x14F, 0x50, 0xFF, 0x30, 0x14, 0xF);
    native::ssd_draw_text_centred_scaled_dl(dl_cursor, static_cast<s32>((s6 < 0xA) ? static_cast<s32>(nm::addr::roster_edit_panel_rect + static_cast<u32>(s6 * 3)) : s6), 0x15E, 0x50, 0xFF, 0x30, 0x1E, 0xF);
    native::ssd_draw_text_centred_scaled_dl(dl_cursor, static_cast<s32>(nm::addr::roster_page_header_text), 0x16D, 0x50, 0xFF, 0x30, 0x14, 0xF);
    native::ssd_draw_text_centred_scaled_dl(dl_cursor, static_cast<s32>((s7 < 0xA) ? static_cast<s32>(nm::addr::roster_edit_panel_rect + static_cast<u32>(s7 * 3)) : s7), 0x17C, 0x50, 0xFF, 0x30, 0x1E, 0xF);
    native::ssd_draw_text_centred_scaled_dl(dl_cursor, static_cast<s32>(nm::addr::surv_result_label_2), 0xFA, 0x5F, 0xFF, 0x30, 0x3C, 0xF);
    native::ssd_draw_text_centred_scaled_dl(dl_cursor, static_cast<s32>(nm::match_stats_rating()), 0x15E, 0x5F, 0xFF, 0x30, 0x3C, 0xF);
    native::ssd_draw_text_centred_scaled_dl(dl_cursor, static_cast<s32>(nm::addr::surv_result_label_3), 0xFA, 0x6E, 0xFF, 0x30, 0x3C, 0xF);
    native::ssd_draw_text_centred_scaled_dl(dl_cursor, fp, 0x15E, 0x6E, 0xFF, 0x30, 0x3C, 0xF);
    native::ssd_draw_text_centred_scaled_dl(dl_cursor, static_cast<s32>(nm::addr::surv_result_label_4), 0xFA, 0x7D, 0xFF, 0x30, 0x3C, 0xF);
    native::ssd_draw_text_centred_scaled_dl(dl_cursor, bonus_count_2, 0x15E, 0x7D, 0xFF, 0x30, 0x3C, 0xF);
    native::ssd_draw_text_centred_scaled_dl(dl_cursor, static_cast<s32>(nm::addr::surv_result_label_5), 0xFA, 0x8C, 0xFF, 0x30, 0x3C, 0xF);
    native::ssd_draw_text_centred_scaled_dl(dl_cursor, bonus_count_3, 0x15E, 0x8C, 0xFF, 0x30, 0x3C, 0xF);
    native::ssd_draw_text_centred_scaled_dl(dl_cursor, static_cast<s32>(nm::addr::surv_result_label_6), 0xFA, 0x9B, 0xFF, 0x30, 0x3C, 0xF);
    native::ssd_draw_text_centred_scaled_dl(dl_cursor, bonus_count_4, 0x15E, 0x9B, 0xFF, 0x30, 0x3C, 0xF);
    if (native::logic_shop_enabled()) {
        native::gea_draw_screen_picture_dl(dl_cursor, 0x1D9, 0xDC, 0xA0, 0x116, 0xBE, 0xFF);
        const s32 a0 = nm::view::MenuRowView(nm::match_stats_screen_rows()).choice();
        const s32 a1_4 = (a0 > 0)
            ? ((nm::match_stats_money() / 60) * (0x3D - a0))
            : static_cast<s32>(nm::match_stats_money());
        native::ssd_draw_text_centred_scaled_dl(dl_cursor, a1_4, 0x15E, 0xAF, 0xFF, 0x30, 0x3C, 0xF);
    }
    nm::ref<u32>(static_cast<u32>(arg0)) = dl_cursor;
}

// Page editor photo tile i of a 3x3 page: hides it when the page has fewer boxes, slides it out when
// arg5 bit 4 is set, otherwise builds the photo (blank and unknown pictures for empty or flagged
// boxes) with its frame; arg5 bits 1 and 2 add the show and slide-in commands.
void roster_edit_photo_tile(s32 arg0, s32 arg1, s32 arg2, s32 /*arg3*/, u8 arg4, s32 arg5) {
    const s32 photo_widget_base = (arg4 != 0) ? 3 : 0x15;
    const s32 frame_widget_base = (-(arg4 == 0) & 0x1E) | 0xC;
    if (arg0 == 0 && (arg5 & 4) == 0) {
        native::editor_box_ensure_seated(arg2, nm::select_held_id());
    }
    if (arg0 >= native::editor_box_entry_count(arg2)) {
        native::gwm_menu_widget_command(1, frame_widget_base + arg0, 0, 0x80, 0, 0);
        native::gwm_menu_widget_command(1, photo_widget_base + arg0, 0, 0x80, 0, 0);
        return;
    }

    const s32 pos_x = (((arg0 % 3) - 1) * 0x1D) + 0x58;
    const s32 pos_y = (((arg0 / 3) - 1) * 0x1D) + 0x80;
    if ((arg5 & 4) != 0) {
        const s32 s0 = photo_widget_base + arg0;
        const bool h1 = native::gwm_menu_widget_command(1, s0, 0x16, 0, 0, 0) != 0;
        native::gwm_menu_widget_command(1, s0, static_cast<s32>(h1 ? 0x12 : 0), static_cast<s32>(h1 ? 5 : 0x80), 0, 0);
        const s32 s0_2 = frame_widget_base + arg0;
        const bool h2 = native::gwm_menu_widget_command(1, s0_2, 0x16, 0, 0, 0) != 0;
        native::gwm_menu_widget_command(1, s0_2, static_cast<s32>(h2 ? 0x12 : 0), static_cast<s32>(h2 ? 5 : 0x80), 0, 0);
    } else {
        const s32 superstar_id = native::editor_box_entry_id(arg2, arg0);
        u16 ci4_file;
        u16 tlut_file;
        if (superstar_id == -1) {
            // Stock No Mercy empty-slot placeholder (ROM photo slot 0x64 -> 0x4B75/0x4B76),
            // bypassing extended-photo remapping for photo >= 100.
            tlut_file = 0x4B75u;
            ci4_file  = 0x4B76u;
        } else if ((superstar_id & 0x8000) != 0) {
            // Stock No Mercy uncreated CAW slot icon (ROM photo slot 0x65 -> 0x4B77/0x4B78),
            // not extended photo 101 (Jeff Jarrett).
            tlut_file = 0x4B77u;
            ci4_file  = 0x4B78u;
        } else {
            const u32 p = static_cast<u32>(native::roster_photo_unsigned(superstar_id, arg1)) & 0xFFu;
            const u32 two_p = ((p < 0x100u) ? p : 0u) * 2u;
            ci4_file  = static_cast<u16>(photo_ci4_file(two_p));
            tlut_file = static_cast<u16>(photo_tlut_file(two_p));
        }
        const s32 s1 = photo_widget_base + arg0;
        native::gla_make_picture_widget(1, s1, pos_x, pos_y, 0x1C, 0x1C, ci4_file, tlut_file, -1, -1, 0x1000);
        native::gwm_menu_widget_command(1, s1, 8, -0x505051, 0, 0);
        native::gwm_menu_widget_command(1, s1, 0xA, 0xC8, 0, 0);
        const s32 s1_2 = frame_widget_base + arg0;
        native::gla_make_picture_widget(1, s1_2, pos_x, pos_y, 0x1C, 0x1C, 0x4A94, 0x4A93, -1, -1, 0);
        native::gwm_menu_widget_command(1, s1_2, 0xA, 0x64, 0, 0);
        const s32 col = ((superstar_id & 0x7FFF) >= 0xA01) ? -0xDFA0 : -1;
        native::gwm_menu_widget_command(1, s1_2, 8, col, 0, 0);
        if ((arg5 & 2) != 0) {
            native::gwm_menu_widget_command(1, photo_widget_base + arg0, 0x10, 0xA, 0, 0);
            native::gwm_menu_widget_command(1, frame_widget_base + arg0, 0x10, 0xA, 0, 0);
        }
        if ((arg5 & 1) != 0) {
            native::gwm_menu_widget_command(1, photo_widget_base + arg0, 0, 0x8005, 0xC8, 0);
            native::gwm_menu_widget_command(1, frame_widget_base + arg0, 0, 0x8005, 0x64, 0);
        }
    }

    const s32 slide_frames = 5;
    s32 slide_dx = -((arg5 & 8) != 0) & 0x64;
    if ((arg5 & 0x10) != 0) slide_dx = -0x64;
    // Optional slide: move the photo and frame off to one side, or start them offset and slide them
    // into place.
    if (slide_dx != 0) {
        if ((arg5 & 4) != 0) {
            const f32 slide_x = static_cast<f32>((((arg0 % 3) - 1) * 0x1D) - (slide_dx - 0x58));
            const f32 slide_y = static_cast<f32>((((arg0 / 3) - 1) * 0x1D) + 0x80);
            native::gwm_widget_glide_to(1, photo_widget_base + arg0, slide_frames, slide_x, slide_y, 0);
            native::gwm_widget_glide_to(1, frame_widget_base + arg0, slide_frames, slide_x, slide_y, 0);
        }
        if ((arg5 & 2) != 0) {
            const s32 s1_3 = photo_widget_base + arg0;
            const f32 f20 = static_cast<f32>(slide_dx);
            const s32 a3_2 = arg0 / 3;
            const f32 slide_x = static_cast<f32>((((arg0 % 3) - 1) * 0x1D) + 0x58);
            const s32 a3_3 = a3_2 - 1;
            const f32 slide_y = static_cast<f32>((a3_3 * 0x1D) + 0x80);
            const s32 ix1 = static_cast<s32>(slide_x + f20);
            native::gwm_menu_widget_command(1, s1_3, 2, ix1, static_cast<s32>(slide_y), 0);
            const s32 s0_3 = frame_widget_base + arg0;
            const s32 ix2 = static_cast<s32>(slide_x + f20);
            native::gwm_menu_widget_command(1, s0_3, 2, ix2, static_cast<s32>(slide_y), 0);
            native::gwm_widget_glide_to(1, s1_3, slide_frames, slide_x, slide_y, 0);
            native::gwm_widget_glide_to(1, s0_3, slide_frames, slide_x, slide_y, 0);
        }
    }
}

// Page editor large photo: with arg0 == -1 builds the "empty" placeholder pair; otherwise hides the
// widgets that do not apply and builds the big photo (extended file numbering) of the wrestler in box
// arg0, at the row given by the editor mode, with optional show and slide-in commands from arg4.
void roster_edit_photo_big(s32 arg0, s32 arg1, s32 arg2, s32 arg3, s32 arg4, u8 arg5) {
    if (arg0 == -1) {
        native::gla_make_picture_widget(1, 0x34, 0x104, 0x8C, 0x28, 0x14, 0x4A90, 0x4A8F, arg0, arg0, 0x1001);
        native::gla_make_picture_widget(1, 0x35, 0x104, 0x8C, 0x38, 0x38, 0x4A9A, 0x4A99, 0x34, arg0, 0x1000);
        if ((arg4 & 2) != 0) {
            native::gwm_menu_widget_command(1, 0x34, 0x10, 0xA, 0, 1);
            native::gwm_menu_widget_command(1, 0x34, 0xA, -0x3E8, 0, 1);
        }
        if ((arg4 & 1) != 0) {
            native::gwm_menu_widget_command(1, 0x34, 0, 0x8005, -0x3E8, 1);
        }
        native::gwm_menu_widget_command(1, 0x2B, 0, 0x80, 0, 0);
        native::gwm_menu_widget_command(1, 0x2C, 0, 0x80, 0, 0);
        return;
    }

    const s32 s0_arg5 = arg5 & 0xFF;
    if (s0_arg5 == 1) {
        native::gwm_menu_widget_command(1, 0x34, 0, 0x80, 0, s0_arg5);
    }

    auto pick_slot = [&](u8 flag, bool a5_zero) -> s32 {
        if (a5_zero) {
            const s32 t = (-(static_cast<s32>(flag == 0))) & 0x29;
            return t | 0x28;
        }
        return (flag != 0) ? 0x2B : 0x2C;
    };

    const s32 slot1 = pick_slot(nm::ref<u8>(nm::addr::roster_edit_photo_slot_mask), s0_arg5 == 0);
    native::gwm_menu_widget_command(1, slot1, 0, 0x80, 0, 0);

    const s32 ok = (arg0 < native::editor_box_entry_count(arg2)) ? 1 : 0;
    if (ok == 0) return;

    const s32 slot2 = pick_slot(nm::ref<u8>(nm::addr::roster_edit_photo_slot_mask), arg5 == 0);
    native::gwm_menu_widget_command(1, slot2, 0, 0x80, 0, 0);

    const u8 prev_f = nm::ref<u8>(nm::addr::roster_edit_photo_slot_mask);
    const u8 next_f = prev_f ^ 1u;
    nm::ref<u8>(nm::addr::roster_edit_photo_slot_mask) = next_f;
    s32 slot3;
    if (arg5 == 0) {
        slot3 = ((-(static_cast<s32>(prev_f == 1u))) & 0x29) | 0x28;
    } else {
        slot3 = (next_f != 0u) ? 0x2B : 0x2C;
    }

    const s32 mode_delta = nm::select_mode() - 4;
    const s32 in_pair_mode = (static_cast<u32>(mode_delta) < 2u) ? 1 : 0;
    s32 pos_y = 0;
    bool draw = false;
    if (in_pair_mode != 0) {
        if (s0_arg5 == 0) { pos_y = 0x46; draw = true; }
        else if (s0_arg5 == 1) { pos_y = 0x8C; draw = true; }
    } else if (arg5 == 0) {
        pos_y = 0x78;
        draw = true;
    }
    if (!draw) return;

    const s32 superstar_id = native::editor_box_entry_id(arg2, arg0);
    if (superstar_id != -1 && (superstar_id & 0x8000) == 0) {
        const s32 fi = arcade_wrestler_find_native(static_cast<u32>(superstar_id & 0x7FFF));
        if (fi >= 0) (void)seat_take_native(fi);
    }
    u16 ci4_file;
    u16 tlut_file;
    if (superstar_id == -1) {
        // Stock No Mercy empty-slot placeholder (ROM photo slot 0x64 -> 0x4B75/0x4B76).
        tlut_file = 0x4B75u;
        ci4_file  = 0x4B76u;
    } else if ((superstar_id & 0x8000) != 0) {
        // Stock No Mercy uncreated CAW slot icon (ROM photo slot 0x65 -> 0x4B77/0x4B78),
        // not extended photo 101 (Jeff Jarrett).
        tlut_file = 0x4B77u;
        ci4_file  = 0x4B78u;
    } else {
        const u32 p = static_cast<u32>(native::roster_photo_unsigned(superstar_id, arg1)) & 0xFFu;
        const u32 two_p = ((p < 0x100u) ? p : 0u) * 2u;
        ci4_file  = static_cast<u16>(photo_ci4_file(two_p));
        tlut_file = static_cast<u16>(photo_tlut_file(two_p));
    }
    native::gla_make_picture_widget(1, slot3, 0x104, pos_y, 0x38, 0x38, ci4_file, tlut_file, -1, -1, 0x1000);
    if ((arg4 & 2) != 0) {
        native::gwm_menu_widget_command(1, slot3, 0x10, 0xA, 0, 0);
        native::gwm_menu_widget_command(1, slot3, 0xA, -0x3E8, 0, 0);
    }
    if ((arg4 & 1) != 0) {
        native::gwm_menu_widget_command(1, slot3, 0, 0x8005, -0x3E8, 0);
    }
}

// Fills the match field from the picks before the stock Rumble fill runs: four-man modes copy the four
// picks, team modes place picks by team size, and a Rumble with more than four entrants tops the
// entrant list up with random eligible wrestlers taken page by page.
void roster_rumble_fill_field(void) {
    u16 cand_ids[256]{};
    const s32 num_total = nm::mode_number();
    if (num_total == nm::consts::Slots::kStockSlotCount) {
        for (s32 i = 0; i < 4; i++) {
            native::wrs_put_pick_in_slot(i, i, 0);
            const u32 src = nm::addr::select_picks + static_cast<u32>(i) * 0xCu;
            nm::ref<u16>(nm::addr::entrant_ids + static_cast<u32>(i) * 2u) = nm::ref<u16>(src);
            nm::ref<u8>(nm::addr::entrant_costumes + static_cast<u32>(i)) = nm::ref<u8>(src + 2u);
        }
    } else if ((nm::match_type() & static_cast<s32>(nm::consts::MatchType::kNoWideRumbleFillMask)) != 0) {
        if (num_total > 0) {
            s32 i = 0;
            do {
                const u32 src = nm::addr::select_picks + static_cast<u32>(i) * 0xCu;
                nm::ref<u16>(nm::addr::entrant_ids + static_cast<u32>(i) * 2u) = nm::ref<u16>(src);
                nm::ref<u8>(nm::addr::entrant_costumes + static_cast<u32>(i)) = nm::ref<u8>(src + 2u);
                i += 1;
            } while (i < nm::mode_number());
        }
        s32 s2 = 0;
        for (s32 i = 0; i < 4; i++) {
            if ((static_cast<u32>(nm::match_type()) & nm::consts::MatchType::kMultiPlayLabel8524) != 0u) {
                native::wh_put_pick_in_slot_as(i, s2, static_cast<s32>(static_cast<u8>(nm::ref<u8>(nm::addr::select_pick_controller + static_cast<u32>(i) * 0xCu))));
                s2 += static_cast<s32>(static_cast<u8>(nm::ref<u8>(nm::addr::team_sizes + static_cast<u32>(i))));
            } else {
                native::wrs_put_pick_in_slot(i, i, 0);
            }
        }
    } else {
        for (s32 i = 0; i < 4; i++) {
            const u32 src = nm::addr::select_picks + static_cast<u32>(i) * 0xCu;
            nm::ref<u16>(nm::addr::entrant_ids + static_cast<u32>(i) * 2u) = nm::ref<u16>(src);
            nm::ref<u8>(nm::addr::entrant_costumes + static_cast<u32>(i)) = nm::ref<u8>(src + 2u);
            native::wrs_put_pick_in_slot(i, i, 0);
        }
        // Rumble top-up: for each select page in turn, shuffle its eligible wrestlers and add the
        // first one not already entered; stop when the field is full or a whole lap adds nobody.
        s32 filled = 4;
        s32 page = 0;
        s32 fill_mark = -1;
        const u32 tab = pages_tab_now();
        const s32 pn = pages_n_now();
        if (nm::mode_number() > 4) {
            do {
                const u32 pg = tab + static_cast<u32>(page) * PAGE_STRIDE;
                const s32 cnt0 = static_cast<s32>(static_cast<u16>(nm::ref<u16>(pg + PAGE_COUNT)));
                s32 cand_n = 0;
                if (cnt0 > 0) {
                    s32 j = 0;
                    do {
                        const s32 id = static_cast<s32>(native::mn_select_page_superstar(page, j));
                        if (native::wr_rumble_eligible(id) != 0 &&
                            id != static_cast<s32>(static_cast<u16>(nm::entrant_ids())) &&
                            id != static_cast<s32>(static_cast<u16>(nm::ref<u16>(nm::addr::rumble_field_exclude_id))) &&
                            id != static_cast<s32>(static_cast<u16>(nm::ref<u16>(nm::addr::entrant_ids_extra_slot))) &&
                            id != static_cast<s32>(static_cast<u16>(nm::ref<u16>(nm::addr::roster_selected_slot_id)))) {
                            cand_ids[cand_n] = static_cast<u16>(id);
                            cand_n += 1;
                        }
                        j += 1;
                    } while (j < static_cast<s32>(static_cast<u16>(nm::ref<u16>(pg + PAGE_COUNT))));
                }
                for (s32 s = 0; s < cand_n; s++) {
                    const s32 r1 = native::math_next_random() % cand_n;
                    const s32 r2 = native::math_next_random() % cand_n;
                    const u16 tmp = cand_ids[r1];
                    cand_ids[r1] = cand_ids[r2];
                    cand_ids[r2] = tmp;
                }
                for (s32 k = 0; k < cand_n; k++) {
                    const u16 cid = cand_ids[k];
                    s32 m = 0;
                    while (m < filled && nm::ref<u16>(nm::addr::entrant_ids + static_cast<u32>(m) * 2u) != cid) m += 1;
                    if (m == filled) {
                        nm::ref<u16>(nm::addr::entrant_ids + static_cast<u32>(filled) * 2u) = cid;
                        nm::ref<u8>(nm::addr::entrant_costumes + static_cast<u32>(filled)) =
                            static_cast<u8>(native::math_next_random() % 2);
                        filled += 1;
                        break;
                    }
                }
                page += 1;
                if (page >= pn) {
                    page = 0;
                    if (fill_mark == filled) {
                        nm::mode_number() = static_cast<s16>(filled);
                        break;
                    }
                    fill_mark = filled;
                }
            } while (filled < nm::mode_number());
        }
    }
    game::fill_rumble_slots_past_four();
}

// Moves the select-screen cursor on a 3x3 page for a D-pad direction (arg1), skipping boxes that are
// empty or whose wrestler has been picked four times, wrapping between rows and columns and, when
// moving right off the page, onto the next page that has a pick. Returns the new box index.
s32 roster_select_move_cursor(P<void> arg0, s32 arg1) {
    const nm::view::MenuScreenView screen(arg0);
    s32 cursor_idx = screen.cursor();
    auto slot_free = [&](s32 idx) -> bool {
        const nm::view::MenuRowView row = nm::view::MenuRowView(screen.rows())[idx];
        if ((row.flags() & 0xFu) != 0u) return false;
        const u16 kd = static_cast<u16>(row.kind_data());
        if ((kd & 0xF000u) == 0xF000u) return true;
        return native::core_superstar_picked_four_times(static_cast<s32>(kd)) == 0;
    };

    for (;;) {
        bool use_saved_v0 = false;
        s32 saved_v0 = 0;
        // Up: nearest free box in the rows above, wrapping to the bottom rows.
        if ((arg1 & 0x800) != 0) {
            if (cursor_idx < 3) {
                s32 s2 = 2;
                s32 s5 = 6;
                while (s2 >= 0) {
                    if (s2 != 0) {
                        const s32 cand = cursor_idx + s5;
                        s2 -= 1;
                        if (slot_free(cand)) { cursor_idx = cand; break; }
                    } else {
                        for (s32 s1 = 8; s1 >= 3; s1--) {
                            if (slot_free(s1)) { cursor_idx = s1; break; }
                        }
                        s2 -= 1;
                    }
                    s5 -= 3;
                }
            } else {
                for (s32 s2 = 1, s1 = 3; s2 < 3; s2++, s1 += 3) {
                    const s32 cand = cursor_idx - s1;
                    if (cand >= 0 && slot_free(cand)) { cursor_idx = cand; break; }
                }
                if (cursor_idx == screen.cursor()) {
                    if (cursor_idx >= 6) {
                        for (s32 i = 3; i < 6; i++) { if (slot_free(i)) { cursor_idx = i; break; } }
                        if (cursor_idx == screen.cursor()) {
                            for (s32 i = 0; i < 3; i++) { if (slot_free(i)) { cursor_idx = i; break; } }
                        }
                    } else if (cursor_idx >= 3) {
                        for (s32 i = 0; i < 3; i++) { if (slot_free(i)) { cursor_idx = i; break; } }
                        if (cursor_idx == screen.cursor()) {
                            for (s32 i = 6; i < 9; i++) { if (slot_free(i)) { cursor_idx = i; break; } }
                        }
                    }
                }
            }
        // Down: nearest free box in the rows below, wrapping to the top rows.
        } else if ((arg1 & 0x400) != 0) {
            if (cursor_idx >= 6) {
                const s32 top = cursor_idx % 3;
                if (slot_free(top)) {
                    cursor_idx = top;
                } else {
                    for (s32 row = 0; row < 2; row++) {
                        for (s32 col = 0; col < 3; col++) {
                            if (slot_free(row * 3 + col)) { cursor_idx = row * 3 + col; break; }
                        }
                        saved_v0 = screen.cursor();
                        if (cursor_idx != saved_v0) { use_saved_v0 = true; break; }
                    }
                }
            } else {
                for (s32 cand = cursor_idx + 3; cand >= cursor_idx; cand--) {
                    if ((cursor_idx / 3) < (cand / 3) && slot_free(cand)) { cursor_idx = cand; break; }
                }
                if (cursor_idx == screen.cursor()) {
                    if (cursor_idx < 3) {
                        if (slot_free(cursor_idx + 6)) {
                            cursor_idx += 6;
                        } else {
                            for (s32 i = 6; i < 9; i++) { if (slot_free(i)) { cursor_idx = i; break; } }
                        }
                    } else if (cursor_idx < 6) {
                        if (slot_free(cursor_idx - 3)) {
                            cursor_idx -= 3;
                        } else {
                            for (s32 i = 0; i < 3; i++) { if (slot_free(i)) { cursor_idx = i; break; } }
                        }
                    }
                }
            }
        // Left: previous box in the row (wraps within row when only 1 page exists).
        } else if ((arg1 & 0x200) != 0) {
            const s32 row_start = (cursor_idx / 3) * 3;
            if (cursor_idx != row_start) {
                cursor_idx -= 1;
            } else if (!native::roster_select_has_multiple_pages()) {
                s32 wrap = static_cast<s32>(screen.cursor());
                for (s32 col = 2; col >= 0; --col) {
                    if (slot_free(row_start + col)) { wrap = row_start + col; break; }
                }
                cursor_idx = wrap;
            } else {
                nm::select_cursor() = static_cast<s16>(cursor_idx + 2);
                cursor_idx = 0xA;
            }
        // Right: next free box in the row, else wrap within row (1-page) or advance page.
        } else if ((arg1 & 0x100) != 0) {
            const s32 row_start = (cursor_idx / 3) * 3;
            bool found = false;
            for (s32 col = cursor_idx % 3, off = 1; col < 2; col++, off++) {
                if (slot_free(cursor_idx + off)) { found = true; break; }
            }
            if (found) {
                cursor_idx += 1;
            } else if (!native::roster_select_has_multiple_pages()) {
                s32 wrap = static_cast<s32>(screen.cursor());
                for (s32 col = 0; col < 3; ++col) {
                    if (slot_free(row_start + col)) { wrap = row_start + col; break; }
                }
                cursor_idx = wrap;
            } else {
                nm::select_cursor() = static_cast<s16>(row_start);
                cursor_idx = 0xB;
                if (native::roster_sel_in_pack_grid()) {
                    const s32 np = (g_pack_pages_n > 0) ? ((g_sel_pack_page + 1) % g_pack_pages_n) : 0;
                    s32 cnt = 0;
                    for (const auto& pk : g_packs) {
                        if (pk.level0_page == np) cnt++;
                    }
                    if (cnt > 0 && (cnt - 1) < nm::select_cursor()) {
                        nm::select_cursor() = static_cast<s16>(((cnt - 1) / 3) * 3);
                    }
                } else if (native::ovl_menu_context() != 0xC) {
                    s32 p = nm::select_shown_page();
                    const s32 pn = pages_n_now();
                    if (pn > 1) {
                        s32 guard = 0;
                        do {
                            const s32 next_p = p + 1;
                            p = (next_p < pn) ? next_p : 0;
                            if (++guard > pn + 1) break;
                        } while (native::otf_select_page_has_pick(p) == 0);
                    }
                    const s32 last_box = native::otf_count_pickable_on_select_page(p);
                    if (last_box < nm::select_cursor()) {
                        nm::select_cursor() = static_cast<s16>((last_box / 3) * 3);
                    }
                }
            }
        }

        const s32 orig_s4 = use_saved_v0 ? saved_v0 : static_cast<s32>(screen.cursor());
        if (orig_s4 != cursor_idx && !slot_free(cursor_idx)) {
            continue;
        }
        break;
    }
    return cursor_idx;
}

// Handles the Back button for the current menu screen: pops the screen history, runs the leave action
// of the screen being left (first switch), then the re-entry action of the screen being returned to
// (second switch) - including un-picking the last wrestler on the select screens - and finally starts
// the transition.
s32 roster_select_back(P<void> arg0) {
    const nm::view::MenuScreenView cur_arg_screen(arg0);

    const s16 depth = nm::screen_history_count();
    if (depth > 0) nm::screen_history_count() = static_cast<s16>(depth - 1);
    const u16 packed = nm::ref<u16>(nm::addr::screen_history + static_cast<u32>(nm::screen_history_count() * 2));
    s32 target_screen = static_cast<s32>(packed & 0xFFu);
    const nm::view::MenuScreenView target_screen_view = menu_screen_view(target_screen);
    const u32 slot_idx = static_cast<u32>(packed) >> 8;
    target_screen_view.cursor() = static_cast<s16>(slot_idx);
    const nm::view::MenuRowView target_row_view = nm::view::MenuRowView(target_screen_view.rows())[static_cast<s32>(slot_idx)];

    const s32 sw1 = static_cast<s16>(static_cast<s32>(static_cast<u16>(nm::menu_screen())) - 0xB);
    s32 prev_picks_placed = 0;
    // Part 1: clean up after the screen being left.
    if (static_cast<u32>(sw1) < 0x1Bu) {
        switch (sw1) {
        case 6:
            native::chs_store_screen_17_19_options();
            break;
        case 20:
            if (nm::select_state() != 2) {
                native::awa_free_superstar_editor();
            }
            [[fallthrough]];
        case 21: {
            const nm::view::MenuRowView cur_rows(cur_arg_screen.rows());
            if (cur_rows[8].kind_data() != 0u) {
                nm::profile_page_cursor() = 8;
                native::glc_open_row_choice_list(0x20);
                nm::menu_sound() = 0x403;
                return 0x20;
            }
            native::menu_stop_profile_preview();
            [[fallthrough]];
        }
        case 22: {
            const s32 v = nm::select_state();
            if (v != 4 && v != 2) nm::select_state() = 1;
            [[fallthrough]];
        }
        case 15:
        case 16:
            nm::actor_mode_3() = -1;
            nm::actor_mode_2() = -1;
            nm::actor_mode_1() = -1;
            nm::actor_modes() = -1;
            break;
        case 14:
            if (target_screen != nm::menu_screen()) {
                nm::vs_card_moving() = 0;
                nm::actor_mode_3() = -1;
                nm::actor_mode_2() = -1;
                nm::actor_mode_1() = -1;
                nm::actor_modes() = -1;
            }
            break;
        case 0: {
            const nm::view::MenuRowView cur_rows(cur_arg_screen.rows());
            if (cur_rows[10].kind_data() == 0x800u) {
                const s32 idx = nm::title_on_the_line();
                nm::state::restore_title_from_rdram(static_cast<u32>(idx), nm::addr::title_record_backup);
                target_screen = native::sls_open_field_editor(0x5117);
            } else {
                nm::title_on_the_line() = -1;
            }
            break;
        }
        case 5: {
            const s32 st = nm::tournament_kind();
            if (st != 0) {
                if (st == 1) {
                    nm::tournament_kind() = 0;
                    target_screen = native::sls_open_field_editor(0x5118);
                }
            } else {
                const s32 cnt = nm::seeding_choice();
                if (cnt != 0) {
                    nm::seeding_choice() = cnt - 1;
                    target_screen = native::sls_open_field_editor(0x5119);
                }
            }
            break;
        }
        case 2: {
            const s32 cur = nm::menu_screen();
            const s32 f = static_cast<s32>(menu_screen_view(cur).moving() & 7u);
            if (f == 1) native::tfs_rebuild_roster_from_save();
            break;
        }
        default:
            break;
        }
    }

    const nm::view::MenuRowDefView target_def(target_row_view.def());
    nm::screen_changed() = 0;
    const s32 a0_4 = target_def.action();
    const u32 sw2_off = static_cast<u32>(target_screen - 2);
    s32 cur_screen = 0;
    bool need_v0_2 = true;
    // Part 2: set up the screen being returned to.
    if (sw2_off < 0x22u) {
        switch (target_screen) {
        case 2:
            native::otf_open_main_menu_page(2);
            break;
        // Select screens: take back the last pick, slide to its page if needed and put the cursor on
        // its box.
        case 26:
        case 27: {
            const s32 s55 = nm::title_on_the_line();
            target_row_view.wobble_phase() = 0xFF;
            target_row_view.slide_offset() = 0;
            s32 new_bd;
            bool cond = false;
            if (s55 >= 0) {
                const u32 scr = static_cast<u16>(nm::menu_screen());
                const s32 in_range = (static_cast<u32>(scr - 0x1Au) < 2u) ? 1 : 0;
                if (in_range == 0 && native::ovl_menu_context() != 3) {
                    const s32 fl = nm::match_type() & static_cast<s32>(nm::consts::MatchType::kRoyalRumble);
                    if (fl == 0) cond = true;
                }
            }
            if (cond) {
                const s32 n = nm::picks_wanted();
                nm::ref<u16>(nm::addr::select_picks + static_cast<u32>(n * 0xC)) = nm::consts::Slots::kEmptySuperstar;
                new_bd = ((nm::match_type() & static_cast<s32>(nm::consts::MatchType::kLayout4Picks)) != 0) ? 1 : (n - 2);
            } else {
                prev_picks_placed = nm::picks_placed();
                nm::ref<u16>(nm::addr::select_picks + static_cast<u32>(prev_picks_placed * 0xC)) = nm::consts::Slots::kEmptySuperstar;
                const u32 mt_back = static_cast<u32>(static_cast<s32>(nm::match_type()));
                if ((mt_back & (nm::consts::MatchType::kRoyalRumble | nm::consts::MatchType::kMultiPlayLabel8522)) ==
                    (nm::consts::MatchType::kRoyalRumble | nm::consts::MatchType::kMultiPlayLabel8522)) {
                    for (s32 k = prev_picks_placed + 1; k < 4; ++k) {
                        nm::ref<u16>(nm::addr::select_picks + static_cast<u32>(k * 0xC)) = nm::consts::Slots::kEmptySuperstar;
                    }
                }
                new_bd = prev_picks_placed - 1;
            }
            nm::picks_placed() = new_bd;
            const s32 scr = nm::menu_screen();
            if (scr == 0x1E) {
                nm::picks_placed() = 0;
            } else {
                const s32 in_sel = (static_cast<u32>((scr - 0x1A) & 0xFFFF) < 2u) ? 1 : 0;
                target_screen = 0x1A;
                if (in_sel != 0) {
                    const s32 cur_bd = nm::picks_placed();
                    if (native::chs_first_pick_of_team(cur_bd) != native::chs_first_pick_of_team(prev_picks_placed)) {
                        const s32 scr2 = nm::menu_screen();
                        nm::select_half_sliding() = 0;
                        target_screen = ((-(scr2 == 0x1A)) & 0x1B) | 0x1A;
                    } else {
                        const s32 bd2 = nm::picks_placed();
                        const s32 id2 = nm::ref<s16>(nm::addr::select_picks + static_cast<u32>(bd2 * 0xC));
                        native::roster_sel_prepare_for_wrestler(id2);
                        const s32 pg = native::mn_superstar_select_page(id2);
                        if (pg != nm::select_shown_page()) {
                            target_screen = native::qcs_start_select_half_slide(pg);
                        } else {
                            target_screen = nm::menu_screen();
                        }
                    }
                } else {
                    nm::select_screen_26_x() = 0;
                }
                const s32 bd3 = nm::picks_placed();
                const s32 id3 = nm::ref<s16>(nm::addr::select_picks + static_cast<u32>(bd3 * 0xC));
                native::roster_sel_prepare_for_wrestler(id3);
                const nm::view::MenuScreenView s2_2 = menu_screen_view(target_screen);
                const s32 pg3 = native::mn_superstar_select_page(id3);
                nm::select_shown_page() = static_cast<s16>(pg3);
                const s32 bd4 = nm::picks_placed();
                const s32 id4 = nm::ref<s16>(nm::addr::select_picks + static_cast<u32>(bd4 * 0xC));
                const s32 box3 = native::otf_offered_index_on_page(static_cast<s16>(pg3), id4);
                const s32 pg_cur = nm::select_shown_page();
                const s32 bd5 = nm::picks_placed();
                nm::select_cursor() = static_cast<s16>(box3);
                const u32 pg_ptr = pages_tab_now() + static_cast<u32>(pg_cur) * PAGE_STRIDE;
                nm::ref<u32>(nm::addr::current_roster_page_ptr) = pg_ptr;
                if (bd5 == 0) native::eng_clear_picks();
                else native::misc_negate_pick(bd5);
                native::ssd_enter_select_page(target_screen);
                const s32 s55_2 = nm::title_on_the_line();
                if (s55_2 >= 0) native::glc_pick_title_holders(0);
                native::awa_position_select_halves(nm::select_half_sliding());
                const u16 box_u = static_cast<u16>(nm::select_cursor());
                const s32 bd6 = nm::picks_placed();
                const nm::view::MenuRowView slots_rows(s2_2.rows());
                s2_2.cursor() = static_cast<s16>(box_u);
                const u16 slot_id = slots_rows[static_cast<s16>(box_u)].kind_data();
                slots_rows[9].kind_data() = slot_id;
                nm::select_current_team_first_pick() = native::chs_first_pick_of_team(bd6);
                nm::screen_changed() = 1;
            }
            break;
        }
        case 9:
            nm::picks_placed() = 0;
            break;
        case 16:
            if (a0_4 == 0x45C) {
                if (nm::tournament_kind() == 0x40) {
                    cur_screen = nm::menu_screen();
                    if (cur_screen == target_screen) {
                        native::caa_seeding_page_action(-0x45C);
                    } else {
                        need_v0_2 = false;
                    }
                }
            }
            break;
        case 25: {
            const s32 scr = nm::menu_screen();
            if (target_screen == scr) {
                native::gea_init_vs_card(1);
            } else if (scr != 0x19) {
                const s32 bd = nm::picks_placed();
                if (bd == 0) native::gce_set_up_match_slots(1);
            }
            break;
        }
        case 29:
            target_screen_view.moving() = 0u;
            break;
        case 33:
            if (a0_4 == 0x437) {
                native::caa_open_parts_page(0);
            } else if (a0_4 == 0x438) {
                native::maf_parts_page_action(-2);
            }
            break;
        case 34:
            native::cfg_moves_page_action(static_cast<s32>(-a0_4));
            break;
        case 35:
            native::htm_parameters_page_action(static_cast<s32>(-a0_4));
            break;
        case 8:
            if (nm::menu_screen() != 0x19) {
                native::ama_init_team_size_rows(0);
            }
            break;
        case 11: {
            const s32 scr = nm::menu_screen();
            if (scr == target_screen) {
                target_screen = native::gla_title_history_action(0xD);
            } else if (scr == 0xD) {
                nm::title_on_the_line() = -1;
            }
            cur_screen = nm::menu_screen();
            need_v0_2 = false;
            break;
        }
        default:
            break;
        }
    }
    if (need_v0_2) cur_screen = nm::menu_screen();
    if (target_screen != cur_screen) {
        const nm::view::MenuScreenView dst = menu_screen_view(target_screen);
        dst.ease_value() = 0x88u;
        dst.ease_step() = 0x10u;
    }
    return target_screen;
}

// Page editor: builds the editable copy of the select pages for mode arg1, then blanks boxes that
// should not be shown (no name, locked, or excluded ids), closes the gaps and copies the kept pages
int32_t editor_box_count() {
    return static_cast<int32_t>(g_editor_boxes.size());
}

int32_t editor_box_page_id(int32_t box_idx) {
    if (box_idx < 0 || box_idx >= static_cast<int32_t>(g_editor_boxes.size())) return -1;
    return g_editor_boxes[static_cast<size_t>(box_idx)].page_id;
}

int16_t editor_box_entry_count(int32_t box_idx) {
    if (box_idx < 0 || box_idx >= static_cast<int32_t>(g_editor_boxes.size())) return 0;
    return g_editor_boxes[static_cast<size_t>(box_idx)].count;
}

int16_t editor_box_entry_id(int32_t box_idx, int32_t slot) {
    if (box_idx < 0 || box_idx >= static_cast<int32_t>(g_editor_boxes.size())) return -1;
    if (slot < 0 || slot >= 9) return -1;
    return g_editor_boxes[static_cast<size_t>(box_idx)].ids[slot];
}

void editor_box_ensure_seated(int32_t box_idx, int32_t held_id) {
    if (held_id > 0 && (held_id & 0x8000) == 0) {
        const s32 hf = arcade_wrestler_find_native(static_cast<u32>(held_id & 0x7FFF));
        if (hf >= 0) (void)seat_take_native(hf);
    }
    if (box_idx < 0 || box_idx >= static_cast<int32_t>(g_editor_boxes.size())) return;
    const EditorSelectBox& b = g_editor_boxes[static_cast<size_t>(box_idx)];
    for (s32 i = 0; i < b.count && i < 9; i++) {
        const s16 id = b.ids[i];
        if (id == -1 || (id & 0x8000) != 0) continue;
        const s32 fi = arcade_wrestler_find_native(static_cast<u32>(id & 0x7FFF));
        if (fi >= 0) (void)seat_take_native(fi);
    }
}

void editor_box_page_title(int32_t page_id, char* out, size_t out_cap) {
    if (!out || out_cap == 0u) return;
    out[0] = '\0';
    if (!g_all_logical_pages.empty() && page_id >= 0 && page_id < static_cast<int32_t>(g_all_logical_pages.size())) {
        const LogicalPage& lp = g_all_logical_pages[static_cast<size_t>(page_id)];
        // Check if multiple pages share this base_name so we append the part number cleanly (e.g. "REVENGE 3").
        int same_base = 0;
        for (const LogicalPage& o : g_all_logical_pages) {
            if (!o.is_custom_group && o.base_name == lp.base_name) same_base++;
        }
        std::string title = lp.base_name;
        if (same_base > 1 || lp.part > 1) {
            title += " " + std::to_string(lp.part);
        }
        std::snprintf(out, out_cap, "%s", title.c_str());
        return;
    }
    if (page_id >= 0 && page_id < pages_n_now()) {
        const u32 name_ptr = pages_tab_now() + static_cast<u32>(page_id) * PAGE_STRIDE + PAGE_NAME;
        const s32 len = native::str_length(static_cast<s32>(name_ptr));
        const size_t copy_n = std::min<size_t>(static_cast<size_t>(std::max(0, len)), out_cap - 1u);
        for (size_t i = 0; i < copy_n; i++) out[i] = static_cast<char>(nm::ref<u8>(name_ptr + static_cast<u32>(i)));
        out[copy_n] = '\0';
    }
}

void roster_editor_moves_snapshot(int32_t sup_id, int32_t costume, uint32_t rec_addr, uint32_t slots_addr) {
    g_editor_active_sup = static_cast<u16>(sup_id & 0x0FFFu);
    g_editor_active_cos = costume & 3;
    g_editor_cur_valid = false;
    g_editor_prof_valid = is_game_ptr(rec_addr);
    if (g_editor_prof_valid) {
        g_editor_prof_snap = editor_read_profile(rec_addr);
    }
    if (!is_game_ptr(slots_addr)) { g_editor_snap_valid = false; return; }
    for (int e = 0; e < 292; e++) {
        const nm::view::MoveSlotEntryView entry(slots_addr + 6u * static_cast<u32>(e));
        g_editor_snap[e] = EditorSlotSnap{
            static_cast<u16>(static_cast<s16>(entry.move_id())),
            static_cast<u8>(static_cast<s8>(entry.flag_2()) & 1),
            static_cast<u8>(static_cast<s8>(entry.flag_3()) & 1),
            static_cast<u8>(static_cast<s8>(entry.flag_4()) & 1)
        };
    }
    g_editor_snap_valid = true;
}

void roster_editor_moves_capture(int32_t sup_id, uint32_t slots_addr) {
    const u16 wid = static_cast<u16>(sup_id & 0x0FFFu);
    if (!is_game_ptr(slots_addr) || g_editor_active_sup != wid) { g_editor_cur_valid = false; return; }
    for (int e = 0; e < 292; e++) {
        const nm::view::MoveSlotEntryView entry(slots_addr + 6u * static_cast<u32>(e));
        g_editor_cur[e] = EditorSlotSnap{
            static_cast<u16>(static_cast<s16>(entry.move_id())),
            static_cast<u8>(static_cast<s8>(entry.flag_2()) & 1),
            static_cast<u8>(static_cast<s8>(entry.flag_3()) & 1),
            static_cast<u8>(static_cast<s8>(entry.flag_4()) & 1)
        };
    }
    g_editor_cur_valid = true;
}

// Page editor builder: builds the unbounded native select-box list (all logical pages for Change
// Stable / Clone / Ally, native-editable pages for Edit Superstar, or CAW slots for mode 3),
// filters empty/locked/excluded boxes without thrashing folder seats, compacts, and mirrors the
// first 12 boxes into arg0 for legacy compatibility. Returns the number of pages kept.
s32 roster_page_editor_build(P<void> arg0, s32 arg1, s32 arg2) {
    const u32 a0 = static_cast<u32>(arg0);
    const u32 tab = pages_tab_now();

    const s32 mode = nm::select_mode();
    g_editor_boxes.clear();

    if (mode == 3) {
        s32 id = 0xA01;
        for (s32 cp = 0; cp < 2; cp++) {
            EditorSelectBox b{};
            b.page_id = -1;
            b.count = 9;
            for (s32 i = 0; i < 9; i++) b.ids[i] = static_cast<s16>(id++);
            g_editor_boxes.push_back(b);
        }
    } else if (mode == 6) {
        const s32 pg_idx = nm::ref<s32>(nm::addr::stable_select_page_index);
        EditorSelectBox b{};
        b.page_id = pg_idx;
        if (!g_all_logical_pages.empty() && pg_idx >= 0 && pg_idx < static_cast<s32>(g_all_logical_pages.size())) {
            const LogicalPage& lp = g_all_logical_pages[static_cast<size_t>(pg_idx)];
            b.count = static_cast<s16>(std::min<size_t>(lp.ids.size(), 9u));
            for (s32 i = 0; i < b.count; i++) b.ids[i] = static_cast<s16>(lp.ids[static_cast<size_t>(i)]);
        } else {
            const u32 pg = tab + static_cast<u32>(pg_idx) * PAGE_STRIDE;
            b.count = static_cast<s16>(nm::ref<u16>(pg + PAGE_COUNT));
            for (s32 i = 0; i < b.count && i < 9; i++) b.ids[i] = static_cast<s16>(nm::ref<u16>(pg + static_cast<u32>(i) * 4u));
        }
        g_editor_boxes.push_back(b);
    } else if (mode == 0) {
        // Edit Superstar: ALL physical stable pages (Stock, NM+, Revenge, WM2000, VPW2, VPW64, World Tour, Mods)
        // plus Original CAWs 1..18. Native-NM-skeleton wrestlers get full editing (mode 2); imported non-NM-skeleton
        // wrestlers get Moves / Fighting Style / Parameters / Allies editing with Appearance & Profile VIEW ONLY (mode 3).
        bool seen_id[0x1000]{};
        if (!g_all_logical_pages.empty()) {
            for (s32 k = 0; k < static_cast<s32>(g_all_logical_pages.size()); k++) {
                const LogicalPage& lp = g_all_logical_pages[static_cast<size_t>(k)];
                if (lp.is_custom_group || lp.is_favorites) continue;
                EditorSelectBox b{};
                b.page_id = k;
                s32 out_cnt = 0;
                for (u16 wid : lp.ids) {
                    if (out_cnt >= 9) break;
                    if (wid == 0u || wid >= 0x1000u || seen_id[wid]) continue;
                    seen_id[wid] = true;
                    b.ids[out_cnt++] = static_cast<s16>(wid);
                }
                if (out_cnt > 0 || k < 8) {
                    b.count = static_cast<s16>(out_cnt);
                    g_editor_boxes.push_back(b);
                }
            }
        } else {
            const s32 pn = pages_n_now();
            for (s32 p = 0; p < pn; p++) {
                EditorSelectBox b{};
                b.page_id = p;
                const u32 pg = tab + static_cast<u32>(p) * PAGE_STRIDE;
                const s16 cnt = static_cast<s16>(nm::ref<u16>(pg + PAGE_COUNT));
                s32 out_cnt = 0;
                for (s32 i = 0; i < cnt && out_cnt < 9; i++) {
                    const u16 wid = nm::ref<u16>(pg + static_cast<u32>(i) * 4u);
                    if (wid == 0u || wid >= 0x1000u || seen_id[wid]) continue;
                    seen_id[wid] = true;
                    b.ids[out_cnt++] = static_cast<s16>(wid);
                }
                b.count = static_cast<s16>(out_cnt);
                g_editor_boxes.push_back(b);
            }
        }
        std::vector<u16> extra_nm;
        for (u16 wid : arcade_editable_extra_builtin_ids()) {
            if (wid == 0u || wid >= 0x1000u || seen_id[wid]) continue;
            if (!native::roster_id_on(wid)) continue;
            if (native::roster_id_to_ord(wid) <= 0) continue;
            seen_id[wid] = true;
            extra_nm.push_back(wid);
            if (extra_nm.size() >= 18u) break;
        }
        for (size_t pg_off = 0; pg_off < extra_nm.size(); pg_off += 9u) {
            EditorSelectBox b{};
            b.page_id = (pg_off == 0u) ? -5 : -6; // "NO MERCY PLUS 1/2"
            s32 out_cnt = 0;
            for (size_t k = 0; k < 9u && pg_off + k < extra_nm.size(); k++) {
                b.ids[out_cnt++] = static_cast<s16>(extra_nm[pg_off + k]);
            }
            b.count = static_cast<s16>(out_cnt);
            g_editor_boxes.push_back(b);
        }
        for (s32 cp = 0; cp < 2; cp++) {
            EditorSelectBox b{};
            b.page_id = (cp == 0) ? -3 : -4; // "ORIGINAL 1/2"
            b.count = 9;
            for (s32 i = 0; i < 9; i++) b.ids[i] = static_cast<s16>(0x0A01 + cp * 9 + i);
            g_editor_boxes.push_back(b);
        }
    } else {
        // Change Stable (mode 5), Clone (mode 4), Ally (mode 1): include EVERY physical stable page
        // across ALL ROMs & Mods (no 12-page cap!), skipping virtual non-destructive Custom Groups & Favorites.
        if (!g_all_logical_pages.empty()) {
            for (s32 k = 0; k < static_cast<s32>(g_all_logical_pages.size()); k++) {
                const LogicalPage& lp = g_all_logical_pages[static_cast<size_t>(k)];
                if (lp.is_custom_group || lp.is_favorites) continue;
                EditorSelectBox b{};
                b.page_id = k;
                b.count = static_cast<s16>(std::min<size_t>(lp.ids.size(), 9u));
                for (s32 i = 0; i < b.count; i++) b.ids[i] = static_cast<s16>(lp.ids[static_cast<size_t>(i)]);
                g_editor_boxes.push_back(b);
            }
        } else {
            const s32 pn = pages_n_now();
            for (s32 p = 0; p < pn; p++) {
                EditorSelectBox b{};
                b.page_id = p;
                const u32 pg = tab + static_cast<u32>(p) * PAGE_STRIDE;
                b.count = static_cast<s16>(std::min<u16>(nm::ref<u16>(pg + PAGE_COUNT), 9u));
                for (s32 i = 0; i < b.count; i++) b.ids[i] = static_cast<s16>(nm::ref<u16>(pg + static_cast<u32>(i) * 4u));
                g_editor_boxes.push_back(b);
            }
        }
    }

    if ((arg2 & 0xFF) != 0) {
        for (EditorSelectBox& b : g_editor_boxes) {
            for (s32 i = b.count; i < 9; i++) b.ids[i] = static_cast<s16>(nm::consts::Slots::kEmptySuperstar);
            b.count = 9;
        }
    }

    const bool keep_locked = (arg1 & 0xFF) != 0;
    const s32 excl_a = nm::select_held_box();
    const s32 excl_b = nm::select_held_row();
    for (EditorSelectBox& b : g_editor_boxes) {
        for (s32 i = 0; i < b.count; i++) {
            s16 id = b.ids[i];
            if (id != -1) {
                const s32 fi = arcade_wrestler_find_native(static_cast<u32>(id & 0x7FFF));
                if (fi >= 0) {
                    // Folder wrestler: validate existence without forcing all 200+ folder wrestlers into seats at once!
                    if (!box_ok_native(static_cast<u16>(id & 0x7FFF))) {
                        b.ids[i] = static_cast<s16>(0xFFFEu);
                    }
                } else {
                    const s32 name = native::menu_superstar_name(static_cast<s32>(id), 0);
                    if (native::str_length(name) == 0) {
                        if (!keep_locked) b.ids[i] = static_cast<s16>(0xFFFEu);
                        else b.ids[i] = static_cast<s16>(static_cast<u16>(id) | 0x8000u);
                    }
                    if (b.ids[i] != -2 && (native::ovl_item_unlock_state(0, b.ids[i], 0) & 0xFF) == 0) {
                        b.ids[i] = static_cast<s16>(0xFFFEu);
                    }
                }
            }
            if ((excl_a != -1 || excl_b != excl_a) && b.ids[i] == excl_a && excl_b == -1) {
                b.ids[i] = static_cast<s16>(0xFFFEu);
            }
        }
        // Compact slots within this box
        s32 out_i = 0;
        for (s32 i = 0; i < b.count; i++) {
            if (b.ids[i] != -2) b.ids[out_i++] = b.ids[i];
        }
        b.count = static_cast<s16>(out_i);
    }

    // Compact empty boxes
    g_editor_boxes.erase(
        std::remove_if(g_editor_boxes.begin(), g_editor_boxes.end(),
                       [](const EditorSelectBox& b) { return b.count == 0; }),
        g_editor_boxes.end());

    // Mirror first 12 boxes into arg0 (0x80150508) strictly within stock bounds for legacy readers (e.g. native_caw QA).
    const s32 mirror_n = std::min<s32>(static_cast<s32>(g_editor_boxes.size()), 12);
    for (s32 p = 0; p < mirror_n; p++) {
        const u32 dst = a0 + static_cast<u32>(p * 0x16);
        const EditorSelectBox& b = g_editor_boxes[static_cast<size_t>(p)];
        nm::ref<u8>(dst + 0u) = static_cast<u8>(b.page_id & 0xFF);
        nm::ref<u16>(dst + 2u) = static_cast<u16>(b.count);
        for (s32 i = 0; i < b.count && i < 9; i++) {
            nm::ref<u16>(dst + 4u + static_cast<u32>(i * 2)) = static_cast<u16>(b.ids[i]);
        }
    }
    return static_cast<s16>(g_editor_boxes.size());
}

// Random button on the select screen: draws random roster ordinals until one is on a selectable page,
// not a current title holder, offered, has a free costume and is allowed by the select state; then
// moves the select screen to his page and box and lets the variant code choose among his variants.
// Returns the screen to show.
s32 roster_select_random(void) {
    const s32 orig_screen = nm::menu_screen();
    // If pressed on Level 0 (Pack Grid), enter the currently highlighted pack first so Random
    // selects a fighter cleanly inside that game/pack.
    if (native::roster_sel_in_pack_grid()) {
        const s32 cur_box = menu_screen_view(orig_screen).cursor();
        s32 p_idx = native::roster_sel_pack_at_slot(g_sel_pack_page, cur_box);
        if (p_idx < 0) p_idx = 0;
        native::roster_sel_enter_pack(p_idx);
    }
    const s32 pn = pages_n_now();
    s32 id = 0;
    s32 page = 0;
    if (native::roster_sel_packs_enabled() && g_sel_active_pack >= 0 && g_sel_active_pack < static_cast<s32>(g_packs.size())) {
        // Pick cleanly from the active pack's logical pages!
        const PackInfo& pk = g_packs[static_cast<size_t>(g_sel_active_pack)];
        std::vector<std::pair<s32, u16>> cands;
        for (s32 rel = 0; rel < pk.page_count; ++rel) {
            const s32 lk = pk.first_logical + rel;
            if (lk < 0 || lk >= static_cast<s32>(g_all_logical_pages.size())) continue;
            for (u16 wid : g_all_logical_pages[static_cast<size_t>(lk)].ids) {
                if (wid == 0u) continue;
                if (native::qcs_not_current_title_holder(wid) == 0) continue;
                if (native::lkd_superstar_offered(wid) == 0) continue;
                if (native::gta_first_free_costume(wid) < 0) continue;
                if (native::menu_select_state_allows_id(wid) == 0) continue;
                cands.push_back({ rel, wid });
            }
        }
        if (!cands.empty()) {
            const auto& pick = cands[static_cast<size_t>(static_cast<u32>(native::math_next_random()) % cands.size())];
            native::roster_sel_prepare_for_wrestler(static_cast<s32>(pick.second));
            id = static_cast<s32>(pick.second);
            page = native::mn_superstar_select_page(id);
            if (page < 0 || page >= pages_n_now()) page = 0;
        }
    }
    if (id == 0) {
        do {
            for (;;) {
                const s32 r = native::math_next_random();
                const s32 ord = g_shared.load(std::memory_order_acquire)
                    ? native::roster_random_ord(r)
                    : (r % 65);
                id = native::roster_ord_to_id(ord);
                if (id <= 0) continue;
                page = native::mn_superstar_select_page(id);
                if (page >= pn) continue;
                if (native::otf_select_page_has_pick(page) == 0) continue;
                if (native::qcs_not_current_title_holder(id) == 0) continue;
                if (native::lkd_superstar_offered(id) == 0) continue;
                if (native::gta_first_free_costume(id) < 0) continue;
                break;
            }
        } while (native::menu_select_state_allows_id(id) == 0);
    }

    const s32 box = native::otf_offered_index_on_page(page, id);
    const s32 cur_page = nm::select_shown_page();
    nm::select_cursor() = static_cast<s16>(box);
    s32 ret_scr;
    if (page != cur_page) {
        const s32 cur_scr = nm::menu_screen();
        const s32 next_scr = (-(cur_scr == 0x1A) & 0x1B) | 0x1A;
        menu_screen_view(cur_scr).x_offset() = 0;
        menu_screen_view(next_scr).x_offset() = 0;
        menu_screen_view(cur_scr).cursor() = 0xA;
        ret_scr = next_scr;
    } else {
        const s32 cur_scr = nm::menu_screen();
        menu_screen_view(cur_scr).cursor() = static_cast<s16>(box);
        ret_scr = orig_screen;
    }
    nm::select_half_sliding() = 0;
    nm::select_shown_page() = static_cast<s16>(page);
    native::variant_random_pick(static_cast<u32>(id), static_cast<u32>(page));
    return ret_scr;
}

void roster_build_pages_native(void);
void roster_pages_from_save_native(void);

// ---- Batch 43A: roster movesets, Big Show helpers, random draw, tags/rivals, removal & seats ----

namespace {

// Stock-override row used for Big Show, or -1.
inline s32 stock_big_row_native() {
    if (!g_shared.load(std::memory_order_acquire)) return -1;
    if (nm::ref<s32>(g_share.stock_n_addr) <= 0) return -1;
    return static_cast<s32>(static_cast<s8>(nm::ref<s8>(g_share.stock_big_addr)));
}

// True when two n-byte game RAM ranges are identical.
inline bool same_rdram(u32 a, u32 b, s32 n) {
    for (s32 i = 0; i < n; i++) {
        if (nm::ref<u8>(a + static_cast<u32>(i)) != nm::ref<u8>(b + static_cast<u32>(i))) return false;
    }
    return true;
}

// True when host byte buffer `a` and n-byte game RAM range `b` are identical.
inline bool same_host_rdram(const u8* a, u32 b, s32 n) {
    if (a == nullptr) return false;
    for (s32 i = 0; i < n; i++) {
        if (a[i] != static_cast<u8>(nm::ref<u8>(b + static_cast<u32>(i)))) return false;
    }
    return true;
}

// Copies the host-side removed-wrestler list into the shared game RAM table (once) together with the
// removal QA setting.
void rm_read_native() {
    if (!g_shared.load(std::memory_order_acquire) || !is_game_ptr(g_share.rm_n_addr)) return;
    if (nm::ref<s32>(g_share.rm_n_addr) >= 0) return;
    s32 rn = 0;
    const int n = arcade_removed_count_native();
    for (int i = 0; i < n && rn < RM_MAX; i++) {
        const int id = static_cast<int>(arcade_removed_get_native(i));
        if (id > 0 && id < 0x1000) {
            nm::ref<u16>(g_share.rm_id_addr + 2u * static_cast<u32>(rn++)) = static_cast<u16>(id);
        }
    }
    nm::ref<u32>(g_share.rm_n_addr) = static_cast<u32>(rn);
    nm::ref<u32>(g_share.rm_qa_addr) = roster_config_u32("qa_removal", 0u);
}

// Folder index for a wrestler id: the seat holding it when all folders are seated, otherwise the host
// folder lookup. -1 if none.
inline s32 folder_id_of_native(u32 id) {
    if (!id || id >= 0x1000u) return -1;
    if (nm::ref<u32>(g_share.staging_addr) == 0u) {
        const s32 fn = nm::ref<s32>(g_share.folder_n_addr);
        for (s32 s = 0; s < fn; s++) {
            if (folder_u16_native(static_cast<s32>(g_share.ext_all) + s, RTW_ID) == id) return s;
        }
        return -1;
    }
    return arcade_wrestler_find_native(id);
}

// Reduces a wrestler id to his variant family base.
inline u16 rv_man_native(u16 id) {
    const u16 b = static_cast<u16>(native::variant_base_of(id));
    return b ? b : id;
}

// True when wrestler a's entry in the rivals table names wrestler b (variants count as the same man).
bool rv_names_native(u16 a, u16 b) {
    if (!g_shared.load(std::memory_order_acquire)) return false;
    const s32 n = nm::ref<s32>(g_share.rv_n_addr);
    const u16 mb = rv_man_native(b);
    for (s32 i = 0; i < n; i++) {
        if (nm::ref<u16>(g_share.rv_id_addr + 2u * static_cast<u32>(i)) != a) continue;
        for (s32 k = 0; k < 3; k++) {
            const u16 r = nm::ref<u16>(g_share.rv_of_addr + 2u * static_cast<u32>(i * 3 + k));
            if (r && rv_man_native(r) == mb) return true;
        }
    }
    return false;
}

// Address of slot s, entry e in the match move-number table.
inline u32 mu_move_addr(s32 s, s32 e)  { return MU_MOVE_BASE  + static_cast<u32>(s) * (MU_E * 2u)  + 2u * static_cast<u32>(e); }
// Address of slot s, entry e in the match move record-index table.
inline u32 mu_recix_addr(s32 s, s32 e) { return MU_RECIX_BASE + static_cast<u32>(s) * (MU_E * 2u)  + 2u * static_cast<u32>(e); }
// Address of slot s, entry e in the match follow-up index table.
inline u32 mu_next_addr(s32 s, s32 e)  { return MU_NEXT_BASE  + static_cast<u32>(s) * MU_E         + static_cast<u32>(e); }
// Address of slot s, entry e's 36-byte move record.
inline u32 mu_rec_addr(s32 s, s32 e)   { return MU_REC_BASE   + static_cast<u32>(s) * (MU_E * 36u) + 36u * static_cast<u32>(e); }

// Move number of entry e in a move list buffer (big-endian).
inline u32 ml_move_rdram(u32 l, s32 e) {
    const u32 a = l + ML_STRIDE * static_cast<u32>(e);
    return (static_cast<u32>(static_cast<u8>(nm::ref<u8>(a))) << 8) | static_cast<u8>(nm::ref<u8>(a + 1u));
}
// Flag byte of entry e in a move list buffer.
inline u32 ml_flags_rdram(u32 l, s32 e) {
    return nm::ref<u8>(l + ML_STRIDE * static_cast<u32>(e) + 2u);
}
// True when the move list actually supplies entry e (the "keep the game's" flag is clear).
inline bool ml_given_rdram(u32 l, s32 e) {
    return (static_cast<u8>(nm::ref<u8>(l + ML_STRIDE * static_cast<u32>(e) + 2u)) & ML_KEEP) == 0u;
}

// Menu side of a folder move list: writes each supplied entry's move number and three flag bits into
// the menu's unpacked slot table, following the layout for this moveset kind.
void mu_menu_put_native(u32 l, u32 slots, u32 abil_out) {
    const s32 kind = nm::ref<s16>(abil_out);
    const u32 p0 = nm::ref<u32>(MU_LAYOUTS + 4u * static_cast<u32>(kind));
    if (!is_game_ptr(p0)) return;
    for (u32 p = p0; nm::ref<s16>(p) != -1; p += 10u) {
        const s32 e = nm::ref<s16>(p);
        if (e < 0 || e >= ML_ENTRIES || !ml_given_rdram(l, e)) continue;
        const nm::view::MoveSlotEntryView entry(slots + 6u * static_cast<u32>(e));
        const u32 f = ml_flags_rdram(l, e);
        entry.move_id() = static_cast<s16>(ml_move_rdram(l, e));
        entry.flag_2() = static_cast<s8>(f & 1u);
        entry.flag_3() = static_cast<s8>((f >> 1) & 1u);
        entry.flag_4() = static_cast<s8>((f >> 2) & 1u);
    }
}

// Sets one match move entry for slot s: move number, record index and a copy of the move's 36-byte
// record.
void mu_entry_native(s32 s, s32 e, s32 move, u32 recs) {
    nm::ref<u16>(mu_move_addr(s, e)) = static_cast<u16>(move);
    const s32 r = nm::ref<s16>(MU_RECIX + 2u * static_cast<u32>(move));
    nm::ref<u16>(mu_recix_addr(s, e)) = static_cast<u16>(r);
    const u32 from = recs + 36u * static_cast<u32>(r);
    const u32 to = mu_rec_addr(s, e);
    for (u32 b = 0; b < 36u; b += 4u) nm::ref<u32>(to + b) = nm::ref<u32>(from + b);
}

// True when entry e appears in a slot layout list.
bool mu_in_layout_native(u32 p, s32 e) {
    for (; nm::ref<s16>(p) != -1; p += 10u) {
        if (nm::ref<s16>(p) == e) return true;
    }
    return false;
}

// Rebuilds slot s's whole match move table from a move list: layout entries, fixed and derived
// entries, extra list entries, follow-up moves and the capability bits in the wrestler's bit block.
void mu_match_build_native(s32 s, u32 l, u32 bits) {
    const u32 recs = static_cast<u32>(nm::record_buffer());
    const nm::view::MatchInfoView mi(bits);
    u16 kept[ML_ENTRIES];
    u8 special[ML_ENTRIES];
    // Remember each entry's move and special flag (from the list when supplied, else what the game
    // unpacked).
    for (s32 e = 0; e < ML_ENTRIES; e++) {
        const bool given = ml_given_rdram(l, e);
        kept[e] = given ? static_cast<u16>(ml_move_rdram(l, e)) : static_cast<u16>(nm::ref<u16>(mu_move_addr(s, e)));
        special[e] = given
            ? static_cast<u8>(ml_flags_rdram(l, e) & 4u)
            : static_cast<u8>((static_cast<u32>(nm::view::MoveRecordView(mu_rec_addr(s, e)).flags()) & 0x8000u) ? 4u : 0u);
    }
    // Clear the slot's tables, then fill the layout entries.
    for (s32 e = 0; e < MU_E; e++) {
        const u32 r = mu_rec_addr(s, e);
        for (u32 b = 0; b < 0x1Bu; b++) nm::ref<u8>(r + b) = 0u;
        nm::view::MoveRecordView(r).flags() = 0;
        nm::ref<u8>(mu_next_addr(s, e)) = 0u;
        nm::ref<u16>(mu_move_addr(s, e)) = 0u;
        nm::ref<u16>(mu_recix_addr(s, e)) = 0u;
    }
    const u32 p0 = nm::ref<u32>(MU_LAYOUTS + ((static_cast<u32>(mi.ability_bits()) & 2u) ? 4u : 0u));
    for (u32 p = p0; nm::ref<s16>(p) != -1; p += 10u) {
        const s32 e = nm::ref<s16>(p);
        mu_entry_native(s, e, static_cast<s16>(kept[e]), recs);
        if (special[e]) nm::view::MoveRecordView(mu_rec_addr(s, e)).flags() |= 0x8000;
    }
    // Fixed entries come straight from game lists; derived entries are numbered from another entry's
    // move.
    for (u32 t = MU_FIXED; nm::ref<s16>(t) != -1; t += 6u) {
        const s32 list_idx = nm::ref<s16>(t + 2u);
        const s32 cell_idx = nm::ref<s16>(t + 4u);
        const u32 list = nm::ref<u32>(MU_LISTS + 4u * static_cast<u32>(list_idx));
        mu_entry_native(s, nm::ref<s16>(t),
                        nm::ref<s16>(list + 2u * static_cast<u32>(cell_idx)), recs);
    }
    for (u32 t = MU_DERIVED; nm::ref<s16>(t) != -1; t += 6u) {
        const s32 e = nm::ref<s16>(t);
        const s32 to = nm::ref<s16>(t + 2u);
        const s32 step = nm::ref<s16>(t + 4u);
        s32 m = nm::ref<s16>(mu_move_addr(s, e));
        if (to > 0) {
            mu_entry_native(s, to, m + step, recs);
            continue;
        }
        s32 k = to;
        s32 at = e;
        do {
            m += step;
            mu_entry_native(s, ++at, m, recs);
        } while (++k < 0);
    }
    // Supplied entries outside the layout, then follow-up records for moves that chain.
    for (s32 e = 0; e < ML_ENTRIES; e++) {
        if (!ml_given_rdram(l, e) || !ml_move_rdram(l, e) || mu_in_layout_native(p0, e)) continue;
        mu_entry_native(s, e, static_cast<s16>(ml_move_rdram(l, e)), recs);
        if (ml_flags_rdram(l, e) & 4u) {
            nm::view::MoveRecordView(mu_rec_addr(s, e)).flags() |= 0x8000;
        }
    }
    s32 n = 0;
    for (s32 e = 0; e < MU_BASE; e++) {
        if (!(static_cast<u32>(nm::view::MoveRecordView(mu_rec_addr(s, e)).flags()) & 0x1E00u)) continue;
        nm::ref<u8>(mu_next_addr(s, e)) = static_cast<u8>(n);
        mu_entry_native(s, MU_BASE + n, nm::ref<s16>(mu_move_addr(s, e)) + 1, recs);
        if (++n >= 256) break;
    }
    // Capability bits that depend on which entries ended up with a move.
    for (u32 t = MU_BITS16; nm::ref<s16>(t) != -1; t += 8u) {
        const s32 e = nm::ref<s16>(t);
        if (nm::ref<s16>(mu_move_addr(s, e)) != 0) {
            mi.special_move_bits() = static_cast<u16>(static_cast<u16>(mi.special_move_bits()) | nm::ref<u32>(t + 4u));
        }
    }
    for (u32 t = MU_BITS32; nm::ref<s16>(t) != -1; t += 8u) {
        const s32 e = nm::ref<s16>(t);
        if (nm::ref<s16>(mu_move_addr(s, e)) != 0) {
            mi.move_bits() = static_cast<s32>(static_cast<u32>(mi.move_bits()) | nm::ref<u32>(t + 4u));
        }
    }
    if (static_cast<u32>(nm::view::MoveRecordView(mu_rec_addr(s, 235)).flags()) & 0x08u) mi.move_bits() |= 1;
    if (static_cast<u32>(nm::view::MoveRecordView(mu_rec_addr(s, 265)).flags()) & 0x20u) mi.move_bits() |= 4;
    if (static_cast<u32>(nm::view::MoveRecordView(mu_rec_addr(s, 266)).flags()) & 0x20u) mi.move_bits() |= 8;
}

// Whose moveset a match slot is using, when the moveset pointer is a copy: compares it with the slot
// wrestler's own roster moveset.
s32 slot_whose_native(s32 slot, u32 moves) {
    if (slot < 0 || slot >= static_cast<s32>(g_share.nm_slots_cap)) return WHOSE_UNKNOWN;
    const u32 id = static_cast<u32>(nm::ref<u32>(g_share.nm_slot_wrestler_addr + 4u * static_cast<u32>(slot))) & 0xFFFFu;
    if (id == 0u || id >= 0x1000u) return WHOSE_UNKNOWN;
    const s32 ord = native::roster_id_to_ord(static_cast<s32>(id));
    if (ord <= 0) return WHOSE_UNKNOWN;
    const u32 his = static_cast<u32>(native::roster_moves(ord));
    if (his == moves || !is_game_ptr(his) || !same_rdram(moves, his, static_cast<s32>(MOVES_SIZE))) return WHOSE_UNKNOWN;
    return moves_whose_native(his);
}

// Patches the game's move lists with moveset row k's extra cells, remembering the old values.
void cells_put_native(s32 k) {
    if (k < 0 || static_cast<u32>(k) >= g_share.movesets_n) return;
    const s32 nc = static_cast<s32>(static_cast<u8>(nm::ref<u8>(g_share.moveset_ncells_addr + static_cast<u32>(k))));
    const u32 row = g_share.moveset_cells_addr + static_cast<u32>(k) * g_share.moveset_cells_stride * 4u;
    for (s32 i = 0; i < nc && i < 16; i++) {
        const u32 c = row + static_cast<u32>(i) * 4u;
        const u32 list = nm::ref<u8>(c + 0u);
        const u32 cell = nm::ref<u8>(c + 1u);
        const u16 move = nm::ref<u16>(c + 2u);
        const u32 at = nm::ref<u32>(MOVE_LISTS + 4u * list) + 2u * cell;
        g_cells_was[i] = nm::ref<u16>(at);
        nm::ref<u16>(at) = move;
    }
    g_cells_k = k;
}

// Before a moveset is unpacked: works out whose moves these are and, when they belong to an extension
// moveset row, switches that row's extra cells on.
void cells_on_native(u32 moves, s32 slot) {
    g_cells_k = -1;
    if (is_game_ptr(g_share.dbg_whose_addr)) {
        nm::ref<u32>(g_share.dbg_whose_addr + 0u) = 0u;
        nm::ref<u32>(g_share.dbg_whose_addr + 4u) = 0u;
    }
    if (!is_game_ptr(moves)) return;
    s32 how = 1;
    s32 w = moves_whose_native(moves);
    if (w == WHOSE_UNKNOWN && slot >= 0) {
        how = 2;
        w = slot_whose_native(slot, moves);
    }
    if (w == WHOSE_GAME) {
        if (is_game_ptr(g_share.dbg_whose_addr)) nm::ref<u32>(g_share.dbg_whose_addr + 0u) = static_cast<u32>(how);
        return;
    }
    if (w >= WHOSE_ROW0) {
        cells_put_native(w - WHOSE_ROW0);
        if (is_game_ptr(g_share.dbg_whose_addr)) {
            nm::ref<u32>(g_share.dbg_whose_addr + 0u) = static_cast<u32>(how);
            nm::ref<u32>(g_share.dbg_whose_addr + 4u) = static_cast<u32>(g_cells_k) + 1u;
        }
        return;
    }
    for (u32 k = 0; k < g_share.movesets_n; k++) {
        if (!same_rdram(moves, g_share.moveset_key_addr + k * MOVES_SIZE, 0xB8)) continue;
        cells_put_native(static_cast<s32>(k));
        if (is_game_ptr(g_share.dbg_whose_addr)) {
            nm::ref<u32>(g_share.dbg_whose_addr + 0u) = 3u;
            nm::ref<u32>(g_share.dbg_whose_addr + 4u) = k + 1u;
        }
        return;
    }
}

// Restores the move-list cells changed by cells_put_native.
void cells_off_native() {
    const s32 k = g_cells_k;
    if (k < 0 || static_cast<u32>(k) >= g_share.movesets_n) return;
    const s32 nc = static_cast<s32>(static_cast<u8>(nm::ref<u8>(g_share.moveset_ncells_addr + static_cast<u32>(k))));
    const u32 row = g_share.moveset_cells_addr + static_cast<u32>(k) * g_share.moveset_cells_stride * 4u;
    for (s32 i = nc - 1; i >= 0; i--) {
        if (i >= 16) continue;
        const u32 c = row + static_cast<u32>(i) * 4u;
        const u32 list = nm::ref<u8>(c + 0u);
        const u32 cell = nm::ref<u8>(c + 1u);
        const u32 at = nm::ref<u32>(MOVE_LISTS + 4u * list) + 2u * cell;
        nm::ref<u16>(at) = g_cells_was[i];
    }
    g_cells_k = -1;
}

// Wrestler id that a match moveset pointer belongs to (from the match list position, else the slot's
// wrestler).
u32 match_id_native(u32 moves, s32 slot) {
    const u32 off = moves - (MATCH_LIST + 4u);
    const u32 id = (off < 0x65u * 0x114u && (off % 0x114u) == 0u)
        ? (static_cast<u16>(nm::ref<u16>(MATCH_IDS + 2u * (off / 0x114u))) & 0x0FFFu)
        : 0u;
    if (id || slot < 0 || slot >= static_cast<s32>(g_share.nm_slots_cap)) return id;
    return static_cast<u32>(nm::ref<u32>(g_share.nm_slot_wrestler_addr + 4u * static_cast<u32>(slot))) & 0xFFFFu;
}

// Stock-override row whose move list should apply to this moveset, or -1: identifies the wrestler from
// where the moveset lives (or the slot), and requires that the moveset still equals the built one.
s32 stock_row_of_moves_native(u32 moves, s32 slot) {
    if (nm::ref<s32>(g_share.stock_n_addr) <= 0) return -1;
    s32 ord = -1;
    s32 k = -1;
    const u32 off = moves - g_share.ext_moves_addr;
    const u32 base = static_cast<u32>(nm::movesets());
    if (off < g_share.ext_cap * MOVES_SIZE) {
        if ((off % MOVES_SIZE) == 0u) k = static_cast<s32>(off / MOVES_SIZE);
    } else if (is_game_ptr(base) && moves - base < 0x54u * MOVES_SIZE) {
        if (((moves - base) % MOVES_SIZE) == 0u) ord = static_cast<s32>((moves - base) / MOVES_SIZE);
    } else if (slot >= 0 && slot < static_cast<s32>(g_share.nm_slots_cap)) {
        const u32 id = match_id_native(moves, slot);
        const s32 o = (id && id < 0x1000u) ? native::roster_id_to_ord(static_cast<s32>(id)) : 0;
        const s32 j = ext_index_native(o);
        if (j >= 0) k = j;
        else if (o > 0 && o < 0x54) ord = o;
    }
    s32 sk = -1;
    u32 built = 0u;
    if (k == static_cast<s32>(g_share.ext_benoit)) {
        sk = stock_index_native(static_cast<s32>(ORD_BENOIT));
        built = sk >= 0 ? (g_share.stock_built_moves_addr + static_cast<u32>(sk) * MOVES_SIZE) : 0u;
    } else if (k >= 0 && k < static_cast<s32>(g_share.ext_all)) {
        sk = stock_ext_row_native(k);
        built = g_share.ext_moves_addr + static_cast<u32>(k) * MOVES_SIZE;
    } else if (ord == static_cast<s32>(ORD_BENOIT) && nm::ref<u32>(g_share.bs_on_addr) != 0u) {
        sk = stock_big_row_native();
        built = native::roster_bigshow_moveset();
    } else if (ord > 0) {
        sk = stock_index_native(ord);
        built = sk >= 0 ? (g_share.stock_built_moves_addr + static_cast<u32>(sk) * MOVES_SIZE) : 0u;
    }
    if (sk < 0 || nm::ref<u8>(g_share.stock_list_addr + static_cast<u32>(sk)) == 0u || !built ||
        !same_rdram(moves, built, static_cast<s32>(MOVES_SIZE))) {
        return -1;
    }
    return sk;
}

// Loads the move list that applies to a moveset into the shared list buffer and returns its list
// number (a stock-override list or a folder list), or -1 when none applies.
s32 list_of_native(u32 moves, s32 slot) {
    if (!is_game_ptr(moves)) return -1;
    const s32 sk = stock_row_of_moves_native(moves, slot);
    if (sk >= 0) {
        return arcade_stock_slots_native(lift_rdram, stock_exe_native(sk), g_share.list_buf_addr)
            ? (STOCK_LIST0 + sk)
            : -1;
    }
    s32 k = -1;
    const u32 off = moves - g_share.ext_moves_addr;
    if (off < g_share.ext_cap * MOVES_SIZE) {
        if ((off % MOVES_SIZE) == 0u) k = static_cast<s32>(off / MOVES_SIZE);
    } else if (slot >= 0 && slot < static_cast<s32>(g_share.nm_slots_cap)) {
        const u32 id = match_id_native(moves, slot);
        const s32 j = (id && id < 0x1000u) ? ext_index_native(native::roster_id_to_ord(static_cast<s32>(id))) : -1;
        if (j >= 0 && same_rdram(moves, g_share.ext_moves_addr + static_cast<u32>(j) * MOVES_SIZE, static_cast<s32>(MOVES_SIZE))) {
            k = j;
        }
    }
    if (k < 0 || k >= ext_total_native() || k < static_cast<s32>(g_share.ext_all)) return -1;
    const s32 fl = nm::ref<s32>(g_share.folder_list_addr + 4u * static_cast<u32>(k - static_cast<s32>(g_share.ext_all)));
    if (!fl) return -1;
    const s32 f = fl - 1;
    return arcade_wrestler_slots_native(lift_rdram, f, g_share.list_buf_addr) ? f : -1;
}

// QA twin: unpacks a moveset with the game's own routine and converts the result into move-list form
// in the twin buffer.
void twin_list_of_native(u32 moves, s32 kind) {
    if (!is_game_ptr(g_share.twin_kind_addr) || !is_game_ptr(g_share.twin_slots_addr) || !is_game_ptr(g_share.twin_list_addr)) return;
    nm::ref<s16>(g_share.twin_kind_addr) = static_cast<s16>(kind);
    native::rom_unpack_moveset_slots(static_cast<s32>(moves), static_cast<s32>(g_share.twin_slots_addr), P<s16>(g_share.twin_kind_addr));
    for (s32 e = 0; e < ML_ENTRIES; e++) {
        const u32 m = g_share.twin_slots_addr + 6u * static_cast<u32>(e);
        const nm::view::MoveSlotEntryView entry(m);
        const u32 t = g_share.twin_list_addr + ML_STRIDE * static_cast<u32>(e);
        for (u32 b = 0; b < ML_STRIDE; b++) nm::ref<u8>(t + b) = 0u;
        nm::ref<u8>(t + 0u) = nm::ref<u8>(m + 0u);
        nm::ref<u8>(t + 1u) = nm::ref<u8>(m + 1u);
        const u8 fl = static_cast<u8>((static_cast<u8>(static_cast<s8>(entry.flag_2())) & 1u) |
                                      ((static_cast<u8>(static_cast<s8>(entry.flag_3())) & 1u) << 1) |
                                      ((static_cast<u8>(static_cast<s8>(entry.flag_4())) & 1u) << 2));
        nm::ref<u8>(t + 2u) = fl;
    }
}

// Whose moveset a match slot is using, when the moveset lives in a host buffer.
s32 slot_whose_host(s32 slot, const u8* moves) {
    if (moves == nullptr || slot < 0 || slot >= static_cast<s32>(g_share.nm_slots_cap)) return WHOSE_UNKNOWN;
    const u32 id = static_cast<u32>(nm::ref<u32>(g_share.nm_slot_wrestler_addr + 4u * static_cast<u32>(slot))) & 0xFFFFu;
    if (id == 0u || id >= 0x1000u) return WHOSE_UNKNOWN;
    const s32 ord = native::roster_id_to_ord(static_cast<s32>(id));
    if (ord <= 0) return WHOSE_UNKNOWN;
    const u32 his = static_cast<u32>(native::roster_moves(ord));
    if (!is_game_ptr(his) || !same_host_rdram(moves, his, static_cast<s32>(MOVES_SIZE))) return WHOSE_UNKNOWN;
    return moves_whose_native(his);
}

// Host-buffer twin of cells_on_native.
void cells_on_host(const u8* moves, s32 slot) {
    g_cells_k = -1;
    if (is_game_ptr(g_share.dbg_whose_addr)) {
        nm::ref<u32>(g_share.dbg_whose_addr + 0u) = 0u;
        nm::ref<u32>(g_share.dbg_whose_addr + 4u) = 0u;
    }
    if (moves == nullptr) return;
    s32 w = WHOSE_UNKNOWN;
    if (slot >= 0) {
        w = slot_whose_host(slot, moves);
    }
    if (w == WHOSE_GAME) {
        if (is_game_ptr(g_share.dbg_whose_addr)) nm::ref<u32>(g_share.dbg_whose_addr + 0u) = 2u;
        return;
    }
    if (w >= WHOSE_ROW0) {
        cells_put_native(w - WHOSE_ROW0);
        if (is_game_ptr(g_share.dbg_whose_addr)) {
            nm::ref<u32>(g_share.dbg_whose_addr + 0u) = 2u;
            nm::ref<u32>(g_share.dbg_whose_addr + 4u) = static_cast<u32>(g_cells_k) + 1u;
        }
        return;
    }
    for (u32 k = 0; k < g_share.movesets_n; k++) {
        if (!same_host_rdram(moves, g_share.moveset_key_addr + k * MOVES_SIZE, 0xB8)) continue;
        cells_put_native(static_cast<s32>(k));
        if (is_game_ptr(g_share.dbg_whose_addr)) {
            nm::ref<u32>(g_share.dbg_whose_addr + 0u) = 3u;
            nm::ref<u32>(g_share.dbg_whose_addr + 4u) = k + 1u;
        }
        return;
    }
}

// Host-buffer twin of stock_row_of_moves_native.
s32 stock_row_of_moves_host(const u8* moves, s32 slot) {
    if (moves == nullptr || nm::ref<s32>(g_share.stock_n_addr) <= 0) return -1;
    if (slot < 0 || slot >= static_cast<s32>(g_share.nm_slots_cap)) return -1;
    s32 ord = -1;
    s32 k = -1;
    const u32 id = match_id_native(0u, slot);
    const s32 o = (id && id < 0x1000u) ? native::roster_id_to_ord(static_cast<s32>(id)) : 0;
    const s32 j = ext_index_native(o);
    if (j >= 0) k = j;
    else if (o > 0 && o < 0x54) ord = o;
    s32 sk = -1;
    u32 built = 0u;
    if (k == static_cast<s32>(g_share.ext_benoit)) {
        sk = stock_index_native(static_cast<s32>(ORD_BENOIT));
        built = sk >= 0 ? (g_share.stock_built_moves_addr + static_cast<u32>(sk) * MOVES_SIZE) : 0u;
    } else if (k >= 0 && k < static_cast<s32>(g_share.ext_all)) {
        sk = stock_ext_row_native(k);
        built = g_share.ext_moves_addr + static_cast<u32>(k) * MOVES_SIZE;
    } else if (ord == static_cast<s32>(ORD_BENOIT) && nm::ref<u32>(g_share.bs_on_addr) != 0u) {
        sk = stock_big_row_native();
        built = native::roster_bigshow_moveset();
    } else if (ord > 0) {
        sk = stock_index_native(ord);
        built = sk >= 0 ? (g_share.stock_built_moves_addr + static_cast<u32>(sk) * MOVES_SIZE) : 0u;
    }
    if (sk < 0 || nm::ref<u8>(g_share.stock_list_addr + static_cast<u32>(sk)) == 0u || !built ||
        !same_host_rdram(moves, built, static_cast<s32>(MOVES_SIZE))) {
        return -1;
    }
    return sk;
}

// Host-buffer twin of list_of_native.
s32 list_of_host(const u8* moves, s32 slot) {
    if (moves == nullptr) return -1;
    const s32 sk = stock_row_of_moves_host(moves, slot);
    if (sk >= 0) {
        return arcade_stock_slots_native(lift_rdram, stock_exe_native(sk), g_share.list_buf_addr)
            ? (STOCK_LIST0 + sk)
            : -1;
    }
    s32 k = -1;
    if (slot >= 0 && slot < static_cast<s32>(g_share.nm_slots_cap)) {
        const u32 id = match_id_native(0u, slot);
        const s32 j = (id && id < 0x1000u) ? ext_index_native(native::roster_id_to_ord(static_cast<s32>(id))) : -1;
        if (j >= 0 && same_host_rdram(moves, g_share.ext_moves_addr + static_cast<u32>(j) * MOVES_SIZE, static_cast<s32>(MOVES_SIZE))) {
            k = j;
        }
    }
    if (k < 0 || k >= ext_total_native() || k < static_cast<s32>(g_share.ext_all)) return -1;
    const s32 fl = nm::ref<s32>(g_share.folder_list_addr + 4u * static_cast<u32>(k - static_cast<s32>(g_share.ext_all)));
    if (!fl) return -1;
    const s32 f = fl - 1;
    return arcade_wrestler_slots_native(lift_rdram, f, g_share.list_buf_addr) ? f : -1;
}

// Host-buffer twin of twin_list_of_native.
void twin_list_of_host(const u8* moves, s32 kind) {
    if (!is_game_ptr(g_share.twin_kind_addr) || !is_game_ptr(g_share.twin_slots_addr) || !is_game_ptr(g_share.twin_list_addr)) return;
    nm::ref<s16>(g_share.twin_kind_addr) = static_cast<s16>(kind);
    native::rom_unpack_moveset_slots_host(moves, static_cast<s32>(g_share.twin_slots_addr), P<s16>(g_share.twin_kind_addr));
    for (s32 e = 0; e < ML_ENTRIES; e++) {
        const u32 m = g_share.twin_slots_addr + 6u * static_cast<u32>(e);
        const nm::view::MoveSlotEntryView entry(m);
        const u32 t = g_share.twin_list_addr + ML_STRIDE * static_cast<u32>(e);
        for (u32 b = 0; b < ML_STRIDE; b++) nm::ref<u8>(t + b) = 0u;
        nm::ref<u8>(t + 0u) = nm::ref<u8>(m + 0u);
        nm::ref<u8>(t + 1u) = nm::ref<u8>(m + 1u);
        const u8 fl = static_cast<u8>((static_cast<u8>(static_cast<s8>(entry.flag_2())) & 1u) |
                                      ((static_cast<u8>(static_cast<s8>(entry.flag_3())) & 1u) << 1) |
                                      ((static_cast<u8>(static_cast<s8>(entry.flag_4())) & 1u) << 2));
        nm::ref<u8>(t + 2u) = fl;
    }
}

constexpr u32 kTwBase[4] = { MU_MOVE_BASE, MU_RECIX_BASE, MU_NEXT_BASE, MU_REC_BASE };
constexpr u32 kTwSize[4] = { MU_E * 2u, MU_E * 2u, MU_E, MU_E * 36u };
constexpr u32 kTwAt[4]   = { 0u, MU_E * 2u, MU_E * 4u, MU_E * 5u };

// QA twin: copies slot s's four match move tables to slot t.
void twin_copy_native(s32 s, s32 t) {
    for (int k = 0; k < 4; k++) {
        const u32 dst = kTwBase[k] + static_cast<u32>(t) * kTwSize[k];
        const u32 src = kTwBase[k] + static_cast<u32>(s) * kTwSize[k];
        for (u32 b = 0; b < kTwSize[k]; b++) nm::ref<u8>(dst + b) = nm::ref<u8>(src + b);
    }
}

// QA twin: counts the bytes that differ between two slots' match move tables (and bit blocks); returns
// (count << 16) | first offset.
u32 twin_differ_native(s32 s, s32 t, u32 bits_s, u32 bits_t) {
    u32 differ = 0u, first = 0xFFFFu;
    for (int k = 0; k < 4; k++) {
        const u32 a = kTwBase[k] + static_cast<u32>(s) * kTwSize[k];
        const u32 b_base = kTwBase[k] + static_cast<u32>(t) * kTwSize[k];
        for (u32 b = 0; b < kTwSize[k]; b++) {
            if (nm::ref<u8>(a + b) != nm::ref<u8>(b_base + b)) {
                if (!differ++) first = kTwAt[k] + b;
            }
        }
    }
    const nm::view::MatchInfoView mi_s(bits_s);
    const nm::view::MatchInfoView mi_t(bits_t);
    if (mi_s.move_bits() != mi_t.move_bits() ||
        mi_s.special_move_bits() != mi_t.special_move_bits()) {
        differ++;
        if (first == 0xFFFFu) first = 0xFFFEu;
    }
    return (differ << 16) | first;
}

// QA twin: rebuilds the just-unpacked slot's moves through the list path in the spare slot and reports
// any difference.
void moves_twin_native() {
    if (!is_game_ptr(g_share.twin_bits_addr) || !is_game_ptr(g_share.twin_list_addr)) return;
    const s32 s = g_match_slot;
    const s32 t = static_cast<s32>(g_share.nm_slots_cap) - 1;
    twin_copy_native(s, t);
    for (u32 b = 0; b < nm::consts::RecordSize::kMatchInfo; b++) nm::ref<u8>(g_share.twin_bits_addr + b) = nm::ref<u8>(g_match_bits + b);
    const nm::view::MatchInfoView twin_mi(g_share.twin_bits_addr);
    twin_mi.move_bits() = static_cast<s32>(g_match_b38);
    twin_mi.special_move_bits() = g_match_b3c;
    mu_match_build_native(t, g_share.twin_list_addr, g_share.twin_bits_addr);
    const s32 kind = nm::ref<s16>(g_share.twin_kind_addr);
    arcade_moves_note_native(1u, match_id_native(g_match_moves, s),
                             (static_cast<u32>(s) << 16) | static_cast<u32>(kind),
                             twin_differ_native(s, t, g_match_bits, g_share.twin_bits_addr));
}

// QA twin sweep, run once: for every wrestler without a custom list, unpacks his moves both ways for
// both moveset kinds and reports how many differ.
void moves_sweep_native() {
    if (!is_game_ptr(g_share.sweep_bits_addr) || !is_game_ptr(g_share.twin_list_addr)) return;
    const s32 t = static_cast<s32>(g_share.nm_slots_cap) - 1;
    const s32 g = t - 1;
    u32 n = 0u, bad = 0u;
    const s32 all = 0x54 + ext_total_native();
    for (s32 i = 1; i < all; i++) {
        const s32 k = i - 0x54;
        const u32 moves = k < 0 ? static_cast<u32>(native::roster_moves(i)) : (g_share.ext_moves_addr + static_cast<u32>(k) * MOVES_SIZE);
        if (k >= 0 && (!ext_wanted_native(k) ||
                       (k >= static_cast<s32>(g_share.ext_all) &&
                        nm::ref<u32>(g_share.folder_list_addr + 4u * static_cast<u32>(k - static_cast<s32>(g_share.ext_all))) != 0u))) {
            continue;
        }
        if (stock_row_of_moves_native(moves, -1) >= 0) continue;
        if (!is_game_ptr(moves)) continue;
        for (s32 kind = 0; kind < 2; kind++) {
            const u32 sb0 = g_share.sweep_bits_addr;
            const u32 sb1 = g_share.sweep_bits_addr + nm::consts::RecordSize::kMatchInfo;
            for (u32 b = 0; b < nm::consts::RecordSize::kMatchInfo; b++) {
                nm::ref<u8>(sb0 + b) = 0u;
                nm::ref<u8>(sb1 + b) = 0u;
            }
            nm::ref<u8>(sb0 + 0x37u) = static_cast<u8>(kind ? 2u : 0u);
            nm::ref<u8>(sb1 + 0x37u) = static_cast<u8>(kind ? 2u : 0u);
            g_sweeping = true;
            cells_on_native(moves, -1);
            twin_list_of_native(moves, kind);
            twin_copy_native(g, t);
            {
                native::hooks_match_moves_unpack(g, static_cast<s32>(moves), P<void>(sb0));
            }
            cells_off_native();
            g_sweeping = false;
            mu_match_build_native(t, g_share.twin_list_addr, sb1);
            const u32 d = twin_differ_native(g, t, sb0, sb1);
            n++;
            if (d >> 16) {
                bad++;
                arcade_moves_note_native(3u, k < 0 ? native::roster_ord_to_id(i) : static_cast<u32>(ext_id_native(k)),
                                         (static_cast<u32>(i) << 16) | static_cast<u32>(kind), d);
            }
        }
    }
    arcade_moves_note_native(4u, 0u, n, bad);
}

}  // namespace

// True when a roster ordinal lies in the extension range.
int roster_ord_is_new(int32_t ord) {
    const s32 ord0 = g_shared.load(std::memory_order_acquire) ? static_cast<s32>(g_share.ext_ord0) : 102;
    return ord >= ord0 ? 1 : 0;
}

// Number of removed wrestlers (from the shared table when available).
int roster_removed_n() {
    if (g_shared.load(std::memory_order_acquire) && is_game_ptr(g_share.rm_n_addr)) {
        rm_read_native();
        return static_cast<int>(static_cast<s32>(nm::ref<s32>(g_share.rm_n_addr)));
    }
    return arcade_removed_count_native();
}

// Removal QA flags (shared value, else the configuration setting).
int roster_removed_qa() {
    if (g_shared.load(std::memory_order_acquire) && is_game_ptr(g_share.rm_qa_addr)) {
        rm_read_native();
        return static_cast<int>(static_cast<s32>(nm::ref<s32>(g_share.rm_qa_addr)));
    }
    return static_cast<int>(roster_config_u32("qa_removal", 0u));
}

// 1 when the wrestler id is removed.
int roster_id_removed(uint32_t id) {
    if (g_shared.load(std::memory_order_acquire) && is_game_ptr(g_share.rm_n_addr)) {
        rm_read_native();
        const s32 rn = nm::ref<s32>(g_share.rm_n_addr);
        if (rn <= 0) return 0;
        const u16 want = static_cast<u16>(id);
        for (s32 k = 0; k < rn; k++) {
            if (nm::ref<u16>(g_share.rm_id_addr + 2u * static_cast<u32>(k)) == want) return 1;
        }
        return 0;
    }
    return id_is_removed_native(id) ? 1 : 0;
}

// 1 when the id resolves to a roster ordinal (looked up with the seat probe forced on) and is not
// removed.
int roster_id_on(uint32_t id) {
    if (!g_shared.load(std::memory_order_acquire) || !is_game_ptr(g_share.seat_probe_addr)) return 0;
    const u32 probe = nm::ref<u32>(g_share.seat_probe_addr);
    nm::ref<u32>(g_share.seat_probe_addr) = 1u;
    const s32 o = roster_id_to_ord(static_cast<s32>(id));
    nm::ref<u32>(g_share.seat_probe_addr) = probe;
    return (o > 0 && !roster_id_removed(id)) ? 1 : 0;
}

// Nth stand-in for a wrestler: the usable boxes after his own on the base select pages, wrapping
// through all twelve; 0 if there is none.
uint16_t roster_stand_in(uint32_t id, int nth) {
    // 1. Total-conversion defaults.json fallback_cast pool (if configured).
    const auto& fb = ::arcade_defaults_fallback_pool_native();
    if (!fb.empty()) {
        const u16 self = static_cast<u16>(id & 0x0FFFu);
        int rem = nth;
        for (uint16_t c : fb) {
            if (!c || c == self || roster_id_removed(c)) continue;
            if (rem-- == 0) return c;
        }
    }
    if (!g_shared.load(std::memory_order_acquire) || nm::ref<u32>(g_share.pages_built_addr) == 0u) return 0u;
    s32 o = roster_id_to_ord(static_cast<s32>(id));
    if (id == ID_BENOIT_NEW) o = static_cast<s32>(ORD_BENOIT);
    s32 p0 = -1, b0 = 0;
    for (s32 p = 0; p < 12 && p0 < 0; p++) {
        const u32 pg = g_share.base_tab_addr + static_cast<u32>(p) * PAGE_STRIDE;
        const s32 cnt = static_cast<s32>(static_cast<u16>(nm::ref<u16>(pg + PAGE_COUNT)));
        for (s32 i = 0; i < cnt && i < 9; i++) {
            if (static_cast<s32>(static_cast<u16>(nm::ref<u16>(pg + 4u * static_cast<u32>(i) + 2u))) == o) {
                p0 = p;
                b0 = i;
                break;
            }
        }
    }
    if (p0 < 0) { p0 = 0; b0 = -1; }
    // Pass 0 prefers stock boxes (co <= 64); pass 1 allows folder/total-conversion boxes (co > 64)
    // when all stock wrestlers are removed so stand-in lookup never silently fails.
    for (int pass = 0; pass < 2; pass++) {
        int rem = nth;
        for (s32 s = 0; s < 12; s++) {
            const u32 pg = g_share.base_tab_addr + static_cast<u32>((p0 + s) % 12) * PAGE_STRIDE;
            s32 n = static_cast<s32>(static_cast<u16>(nm::ref<u16>(pg + PAGE_COUNT)));
            if (n > 9) n = 9;
            for (s32 j = 0; j < n; j++) {
                const s32 i = (s == 0) ? ((b0 + 1 + j) % n) : j;
                const u16 c = nm::ref<u16>(pg + 4u * static_cast<u32>(i));
                const s32 co = static_cast<s32>(static_cast<u16>(nm::ref<u16>(pg + 4u * static_cast<u32>(i) + 2u)));
                if (!c || co == o || co <= 0 || (pass == 0 && co > 64) || box_removed_native(c, co)) continue;
                if (rem-- == 0) return c;
            }
        }
    }
    return 0u;
}

// Folder id for a wrestler id: Benoit's original id maps to 0x0205 while Big Show is off.
uint32_t roster_folder_number(uint32_t id) {
    const bool bs_on = g_shared.load(std::memory_order_acquire) && is_game_ptr(g_share.bs_on_addr) &&
                       nm::ref<u32>(g_share.bs_on_addr) != 0u;
    return ((id & 0x0FFFu) == ID_BENOIT && !bs_on) ? ((id & ~0x0FFFu) | ID_BENOIT_NEW) : id;
}

// Class of a wrestler (wrestler, woman, authority, referee, announcer): the folder's declared class if
// it has one, else derived from the id's group.
int roster_class(uint16_t id) {
    id &= 0x0FFFu;
    if (!id) return 0;
    const u32 c = arcade_wrestler_class_native(roster_folder_number(id));
    if (c >= static_cast<u32>(CLASS_WRESTLER) && c <= static_cast<u32>(CLASS_AUTHORITY)) return static_cast<int>(c);
    const u16 g = static_cast<u16>(id >> 8);
    if (g == 7u) return id == 0x0701u ? CLASS_WRESTLER : CLASS_WOMAN;
    if (g == 8u) return CLASS_WOMAN;
    if (id == 0x0901u || id == 0x0902u) return CLASS_AUTHORITY;
    if (id == 0x0903u) return CLASS_REFEREE;
    if (id == 0x0904u) return CLASS_ANNOUNCER;
    return CLASS_WRESTLER;
}

// Weight in lbs for a wrestler id (0 if unknown); safe to call without thrashing folder seats.
// WWF No Mercy stores RosterRecord::weight as (weight_lbs - 100) for 0..499 (0x1F4+ = Unknown/Special).
int roster_wrestler_weight_lbs(uint16_t id) {
    id &= 0x0FFFu;
    if (!id) return 0;
    const s32 ord = native::roster_id_to_ord(id);
    if (ord <= 0) return 0;
    u16 raw = 0x1F4u;
    const bool shared = g_shared.load(std::memory_order_acquire);
    if (shared) {
        const s32 k = ext_index_native(ord);
        if (k >= 0) {
            if (k == static_cast<s32>(g_share.ext_benoit) || k >= static_cast<s32>(g_share.ext_all)) {
                const u32 rec = g_share.ext_rec_addr + static_cast<u32>(k * 4 * REC_SIZE);
                raw = nm::ref<u16>(rec + static_cast<u32>(nm::field::RosterRecord::weight));
            } else {
                raw = nm::ref<u16>(ext_w_addr(k) + 22u);
            }
            return (raw < 0x1F4u) ? (static_cast<int>(raw) + 100) : 0;
        }
    }
    if (ord <= 0x40) {
        const u32 s = table_struct(ord, 0);
        raw = nm::ref<u16>(s + 8u);
        return (raw < 0x1F4u) ? (static_cast<int>(raw) + 100) : 0;
    }
    if (ord >= 0x41 && ord <= 0x52) {
        const u32 rec = static_cast<u32>(native::roster_record(ord, 0));
        raw = nm::ref<u16>(rec + static_cast<u32>(nm::field::RosterRecord::weight));
        return (raw < 0x1F4u) ? (static_cast<int>(raw) + 100) : 0;
    }
    return 0;
}

// 1 when a wrestler's class keeps him out of random draws (anything but wrestler or authority).
int roster_not_drawn(uint16_t id) {
    const int c = roster_class(id);
    return !(c == CLASS_WRESTLER || c == CLASS_AUTHORITY) ? 1 : 0;
}

// 1 when two wrestlers are rivals: declared so by their folders (which can also veto it), or named in
// each other's relation entries. Variants count as the same man and are never their own rival.
int roster_rivals(uint16_t a, uint16_t b) {
    a &= 0x0FFFu;
    b &= 0x0FFFu;
    if (!a || !b || rv_man_native(a) == rv_man_native(b)) return 0;
    const u16 xa[2] = { a, rv_man_native(a) };
    const u16 xb[2] = { b, rv_man_native(b) };
    bool not_them = false;
    for (int i = 0; i < 2; i++) {
        for (int j = 0; j < 2; j++) {
            if ((i && xa[1] == xa[0]) || (j && xb[1] == xb[0])) continue;
            const s32 r = arcade_rivals_native(roster_folder_number(xa[i]), roster_folder_number(xb[j]));
            if (r > 0) return 1;
            if (r < 0) not_them = true;
        }
    }
    if (not_them) return 0;
    for (int i = 0; i < 2; i++) {
        for (int j = 0; j < 2; j++) {
            if (rv_names_native(xa[i], xb[j]) || rv_names_native(xb[j], xa[i])) return 1;
        }
    }
    return 0;
}

// Folder index seated at a roster ordinal, or -1.
int roster_folder_of_ord(uint32_t ord) {
    if (!g_shared.load(std::memory_order_acquire)) return -1;
    ext_total_native();
    const u32 s = ord - (g_share.ext_ord0 + g_share.ext_all);
    const u32 fn = nm::ref<u32>(g_share.folder_n_addr);
    return s < fn ? static_cast<int>(static_cast<s32>(nm::ref<s32>(g_share.seat_folder_addr + 4u * s))) : -1;
}

// Roster ordinal for folder f (taking a seat for it when folders are staged); 0 on failure.
int32_t roster_ord_of_folder(int f) {
    if (!g_shared.load(std::memory_order_acquire)) return 0;
    ext_total_native();
    if (nm::ref<u32>(g_share.staging_addr) == 0u) {
        const s32 fn = nm::ref<s32>(g_share.folder_n_addr);
        return (f >= 0 && f < fn) ? static_cast<s32>(g_share.ext_ord0 + g_share.ext_all + static_cast<u32>(f)) : 0;
    }
    const s32 s = seat_take_native(f);
    return s >= 0 ? static_cast<s32>(g_share.ext_ord0 + g_share.ext_all + static_cast<u32>(s)) : 0;
}

// Wrestler id of folder (r modulo the folder count), or 0 when there are none.
uint16_t roster_folder_id_at(uint32_t r) {
    if (!g_shared.load(std::memory_order_acquire)) return 0u;
    ext_total_native();
    const u32 ft = nm::ref<u32>(g_share.folder_total_addr);
    if (!ft) return 0u;
    const s32 f = static_cast<s32>(r % ft);
    if (nm::ref<u32>(g_share.staging_addr) == 0u) {
        return folder_u16_native(static_cast<s32>(g_share.ext_all) + f, RTW_ID);
    }
    return static_cast<u16>(arcade_wrestler_id_native(f));
}

// 1 when the id belongs to a wrestler folder.
int roster_is_folder_id(uint32_t id) {
    if (!g_shared.load(std::memory_order_acquire)) return 0;
    ext_total_native();
    return folder_id_of_native(id) >= 0 ? 1 : 0;
}

// Maps a random number to a roster ordinal drawn evenly from the 65 stock entries, the live extension
// entries and (when staged) every folder, leaving out removed and hidden wrestlers. A QA override id
// wins when set.
int32_t roster_random_ord(int32_t r) {
    if (!g_shared.load(std::memory_order_acquire)) return r % 65;
    if (is_game_ptr(g_share.variant_qa_random_addr)) {
        const u16 qa_id = nm::ref<u16>(g_share.variant_qa_random_addr);
        if (qa_id) return roster_id_to_ord(static_cast<s32>(qa_id));
    }
    s32 on[256];
    s32 m = 0;
    const s32 n_ext = ext_total_native();
    const bool stg = nm::ref<u32>(g_share.staging_addr) != 0u;
    for (s32 k = 0; k < n_ext && m < 256; k++) {
        if (ext_wanted_native(k) && !(stg && k >= static_cast<s32>(g_share.ext_all))) {
            on[m++] = k;
        }
    }
    const s32 more = stg ? static_cast<s32>(nm::ref<s32>(g_share.folder_total_addr)) : 0;
    // With removals or hidden variants, draw only from the entries that are still allowed.
    if (roster_removed_n() > 0 || native::variants_any_hidden()) {
        s32 st[65];
        s32 ns = 0, mm = 0;
        for (s32 o = 0; o < 65; o++) {
            const u16 oid = static_cast<u16>(roster_ord_to_id(o));
            if (!o || (!box_removed_native(oid, o) && !native::variant_wrestler_hidden(oid))) {
                st[ns++] = o;
            }
        }
        for (s32 i = 0; i < m; i++) {
            const u16 eid = ext_id_native(on[i]);
            if (!roster_id_removed(eid) && !native::variant_wrestler_hidden(eid)) {
                on[mm++] = on[i];
            }
        }
        const s32 denom = ns + mm + more;
        s32 k = r % denom;
        if (k < 0) k += denom;
        if (k >= ns + mm) {
            const s32 f = k - ns - mm;
            const u32 fid = arcade_wrestler_id_native(f);
            if (roster_id_removed(fid) || native::variant_wrestler_hidden(static_cast<u16>(fid))) return 0;
            const s32 s = seat_take_native(f);
            return s >= 0 ? static_cast<s32>(g_share.ext_ord0 + g_share.ext_all + static_cast<u32>(s)) : 1;
        }
        return k >= ns ? (static_cast<s32>(g_share.ext_ord0) + on[k - ns]) : st[k];
    }
    const s32 n = 65 + m + more;
    s32 k = r % n;
    if (k < 0) k += n;
    if (k >= 65 + m) {
        const s32 s = seat_take_native(k - 65 - m);
        return s >= 0 ? static_cast<s32>(g_share.ext_ord0 + g_share.ext_all + static_cast<u32>(s)) : 1;
    }
    if (k >= 65) return static_cast<s32>(g_share.ext_ord0) + on[k - 65];
    return k;
}

// Applies the stock override for Big Show to one of his costume records (with the QA twin check when
// enabled).
void roster_bigshow_apply(int c, uint32_t rec) {
    const s32 sk = stock_big_row_native();
    if (sk < 0) return;
    const bool twin = nm::ref<u32>(g_share.stock_twin_addr) != 0u;
    if (twin) copy_rdram(g_share.stock_rom_rec_addr, rec, REC_SIZE);
    stock_apply_how_native(sk, c & 3, rec, false);
    if (twin) stock_twin_record_native(sk, c & 3, rec);
}

// Address of Big Show's overridden name for costume c, or 0 if the override has none.
uint32_t roster_bigshow_name(int c) {
    const s32 sk = stock_big_row_native();
    if (sk < 0 || (stock_c_flags_native(sk, c & 3) & 1u) == 0u) return 0u;
    return g_share.stock_w_addr + static_cast<u32>(sk) * g_share.stk_bytes +
           g_share.stk_costume + static_cast<u32>(c & 3) * g_share.stk_c_size + STK_C_NAME;
}

// Address of the moveset to use for Big Show: the override's own, else the built-in Big Show moveset
// row.
uint32_t roster_bigshow_moveset() {
    if (!g_shared.load(std::memory_order_acquire)) return 0u;
    const s32 sk = stock_big_row_native();
    if (sk >= 0 && stock_has_moves_native(sk)) {
        return g_share.stock_w_addr + static_cast<u32>(sk) * g_share.stk_bytes + g_share.stk_moves;
    }
    return g_share.moveset_key_addr + g_share.moveset_big_show * MOVES_SIZE;
}

// Returns true when `moves` points into the built-in Revenge port range (0x0105..0x0119,
// plus Bret Hart / Jim Neidhart 0x060D..0x060F) without a user folder moves.json override.
// Those built-in ports inherited WWF reference_ordinal walks/taunts (e.g. Randy Savage's
// reference_ordinal=9 Shawn Michaels HBK taunts) in unmapped taunt slots 224..235.
bool is_builtin_revenge_port_moves(u32 moves) {
    if (!g_shared.load(std::memory_order_acquire) || moves < g_share.ext_moves_addr) return false;
    const u32 off = moves - g_share.ext_moves_addr;
    if ((off % MOVES_SIZE) != 0u) return false;
    const s32 k = static_cast<s32>(off / MOVES_SIZE);
    if (k < 0 || k >= static_cast<s32>(g_share.ext_all)) return false;
    const u16 id = ext_id_native(k);
    const bool is_rev_port = (id >= 0x0105u && id <= 0x0119u) || (id >= 0x060Du && id <= 0x060Fu);
    if (!is_rev_port) return false;
    const s32 sk = stock_ext_row_native(k);
    if (sk >= 0 && stock_has_moves_native(sk)) return false;
    return true;
}

// Classifies leaked WWF signature taunts (verified from WWF No Mercy moves.tsv) so built-in
// Revenge ports never inherit their reference wrestler's signature taunts (e.g. HBK on Macho Man).
inline bool is_wwf_sig_stage_taunt(s32 m)    { return m >= 13010 && m <= 13280; }
inline bool is_wwf_sig_inring_taunt(s32 m)   { return m >= 13680 && m <= 13940; }
inline bool is_wwf_sig_standing_taunt(s32 m) { return (m >= 14160 && m <= 14860) || (m >= 15580 && m <= 15700); }
inline bool is_wwf_sig_duck_taunt(s32 m)     { return m >= 15790 && m <= 15880; }
inline bool is_wwf_sig_apron_taunt(s32 m)    { return m == 11300 || (m >= 11400 && m <= 11430); }

// Picks a clean standing taunt fallback for a built-in Revenge port slot, repeating the wrestler's
// own non-signature standing taunt (never borrowing Sting / Macho Man taunts onto another wrestler).
inline s32 clean_revenge_standing_taunt(s32 own_clean, int /*variant_idx*/) {
    return (own_clean > 0) ? own_clean : 15060;
}

// Menu hook before a moveset is unpacked: switches on the right extra cells and loads any custom move
// list.
void roster_moves_pre(uint32_t moves, uint32_t slots, uint32_t abil_out) {
    if (!g_shared.load(std::memory_order_acquire)) return;
    cells_on_native(moves, -1);
    g_menu_moves = moves;
    g_menu_list = list_of_native(moves, -1);
    g_menu_slots = slots;
    g_menu_abil = abil_out;
}

// Host-buffer overload of roster_moves_pre.
void roster_moves_pre_host(const u8* moves, uint32_t slots, uint32_t abil_out) {
    if (!g_shared.load(std::memory_order_acquire)) return;
    cells_on_host(moves, -1);
    g_menu_moves = 0u;
    g_menu_list = list_of_host(moves, -1);
    g_menu_slots = slots;
    g_menu_abil = abil_out;
}

// Menu hook after the unpack: restores the cells and writes the custom list's entries into the menu's
// slot table.
void roster_moves_post() {
    if (!g_shared.load(std::memory_order_acquire)) return;
    cells_off_native();
    if (g_menu_list >= 0) {
        mu_menu_put_native(g_share.list_buf_addr, g_menu_slots, g_menu_abil);
        if (is_game_ptr(g_share.dbg_moves_list_addr)) {
            nm::ref<u32>(g_share.dbg_moves_list_addr + 0u) += 1u;
            nm::ref<u32>(g_share.dbg_moves_list_addr + 8u) = static_cast<u32>(g_menu_list);
        }
    } else if (is_game_ptr(g_menu_slots) && is_builtin_revenge_port_moves(g_menu_moves)) {
        // Sanitize ALL leaked WWF reference_ordinal walks & signature taunts across slots 224..235
        // (stage, walk, in-ring, standing 1..3, special taunt, ducking/opp taunt, corner/apron taunts).
        auto slot_id = [&](u32 idx) -> s32 {
            return static_cast<s32>(nm::view::MoveSlotEntryView(g_menu_slots + 6u * idx).move_id());
        };
        auto set_slot_id = [&](u32 idx, s32 v) {
            nm::view::MoveSlotEntryView(g_menu_slots + 6u * idx).move_id() = static_cast<s16>(v);
        };
        if (is_wwf_sig_stage_taunt(slot_id(224u))) set_slot_id(224u, 13300);
        const s32 m225 = slot_id(225u);
        if (m225 != 16020 && m225 != 16030 && m225 != 16130) set_slot_id(225u, 16020);
        if (is_wwf_sig_inring_taunt(slot_id(226u))) set_slot_id(226u, 13950);

        s32 own_clean = 0;
        for (u32 idx : { 235u, 228u, 229u, 230u, 227u }) {
            const s32 m = slot_id(idx);
            if (m > 0 && m != 0xFFFF && !is_wwf_sig_standing_taunt(m) &&
                ((m >= 14870 && m <= 15530) || (m >= 15710 && m <= 15780) || (m >= 9410 && m <= 10040))) {
                own_clean = m;
                break;
            }
        }
        int vi = 0;
        for (u32 idx : { 227u, 228u, 229u, 230u, 235u }) {
            if (is_wwf_sig_standing_taunt(slot_id(idx))) {
                set_slot_id(idx, clean_revenge_standing_taunt(own_clean, vi++));
            }
        }
        if (is_wwf_sig_apron_taunt(slot_id(231u))) set_slot_id(231u, 11310);
        if (is_wwf_sig_duck_taunt(slot_id(232u)))  set_slot_id(232u, 15890);
        if (is_wwf_sig_apron_taunt(slot_id(233u))) set_slot_id(233u, 11320);
        if (is_wwf_sig_apron_taunt(slot_id(234u))) set_slot_id(234u, 11440);
    }
    g_menu_moves = 0u;
    g_menu_list = -1;
}

// Match hook before a slot's moveset is unpacked: switches on extra cells, loads any custom list,
// saves the bit-block words the rebuild needs and prepares the QA twin.
void roster_match_moves_pre(int32_t slot, uint32_t moves, uint32_t bits) {
    if (!g_shared.load(std::memory_order_acquire)) return;
    if (g_sweeping) return;
    cells_on_native(moves, slot);
    g_match_list = -1;
    g_twin_ready = false;
    g_match_slot = slot;
    g_match_bits = bits;
    g_match_moves = moves;
    const s32 twin_slot = static_cast<s32>(g_share.nm_slots_cap) - 1;
    if (slot >= 0 && slot < twin_slot && is_game_ptr(bits)) {
        const nm::view::MatchInfoView mi(bits);
        g_match_list = list_of_native(moves, slot);
        g_match_b38 = static_cast<u32>(mi.move_bits());
        g_match_b3c = mi.special_move_bits();
        if (g_twin_on < 0) g_twin_on = static_cast<s32>(roster_config_u32("qa_moves_twin", 0u));
        if (g_twin_on && g_match_list < 0) {
            twin_list_of_native(moves, (static_cast<u32>(mi.ability_bits()) & 2u) ? 1 : 0);
            g_twin_ready = true;
        }
    }
    const s32 late = (g_cells_k >= static_cast<s32>(g_share.moveset_late0))
        ? (g_cells_k - static_cast<s32>(g_share.moveset_late0))
        : -1;
    native::movex_pre_direct(slot, late);
}

// Host-buffer overload of roster_match_moves_pre.
void roster_match_moves_pre_host(int32_t slot, const u8* moves, uint32_t bits) {
    if (!g_shared.load(std::memory_order_acquire)) return;
    if (g_sweeping) return;
    cells_on_host(moves, slot);
    g_match_list = -1;
    g_twin_ready = false;
    g_match_slot = slot;
    g_match_bits = bits;
    g_match_moves = 0u;
    const s32 twin_slot = static_cast<s32>(g_share.nm_slots_cap) - 1;
    if (slot >= 0 && slot < twin_slot && is_game_ptr(bits)) {
        const nm::view::MatchInfoView mi(bits);
        g_match_list = list_of_host(moves, slot);
        g_match_b38 = static_cast<u32>(mi.move_bits());
        g_match_b3c = mi.special_move_bits();
        if (g_twin_on < 0) g_twin_on = static_cast<s32>(roster_config_u32("qa_moves_twin", 0u));
        if (g_twin_on && g_match_list < 0) {
            twin_list_of_host(moves, (static_cast<u32>(mi.ability_bits()) & 2u) ? 1 : 0);
            g_twin_ready = true;
        }
    }
    const s32 late = (g_cells_k >= static_cast<s32>(g_share.moveset_late0))
        ? (g_cells_k - static_cast<s32>(g_share.moveset_late0))
        : -1;
    native::movex_pre_direct(slot, late);
}

// Match hook after the unpack: restores the cells, rebuilds the slot's move tables from the custom
// list when there is one (or runs the QA twin comparison), then tells the move extension code which
// list was used.
void roster_match_moves_post() {
    if (!g_shared.load(std::memory_order_acquire)) return;
    if (g_sweeping) return;
    cells_off_native();
    u32 ids = 0u;
    if (g_match_list >= 0) {
        const nm::view::MatchInfoView mi(g_match_bits);
        ids = g_share.list_buf_addr;
        u32 changed = 0u;
        if (g_twin_on > 0) {
            const u32 p0 = nm::ref<u32>(MU_LAYOUTS + ((static_cast<u32>(mi.ability_bits()) & 2u) ? 4u : 0u));
            for (u32 p = p0; nm::ref<s16>(p) != -1; p += 10u) {
                const s32 e = nm::ref<s16>(p);
                if (ml_given_rdram(g_share.list_buf_addr, e) &&
                    nm::ref<u16>(mu_move_addr(g_match_slot, e)) != ml_move_rdram(g_share.list_buf_addr, e)) {
                    changed++;
                }
            }
        }
        mi.move_bits() = static_cast<s32>(g_match_b38);
        mi.special_move_bits() = g_match_b3c;
        mu_match_build_native(g_match_slot, g_share.list_buf_addr, g_match_bits);
        if (is_game_ptr(g_share.dbg_moves_list_addr)) {
            nm::ref<u32>(g_share.dbg_moves_list_addr + 4u) += 1u;
            nm::ref<u32>(g_share.dbg_moves_list_addr + 8u) = static_cast<u32>(g_match_list);
            nm::ref<u32>(g_share.dbg_moves_list_addr + 12u) = static_cast<u32>(g_match_slot);
        }
        if (g_twin_on > 0) {
            const u32 fl_id = (g_match_list >= STOCK_LIST0)
                ? (0xF000u | static_cast<u32>(g_match_list - STOCK_LIST0))
                : static_cast<u32>(g_match_list);
            arcade_moves_note_native(2u, match_id_native(g_match_moves, g_match_slot),
                                     (static_cast<u32>(g_match_slot) << 16) | fl_id, changed);
        }
        native::movex_set_list_folder_direct(g_match_list >= STOCK_LIST0 ? -1 : g_match_list);
    } else {
        if (g_match_slot >= 0 && is_builtin_revenge_port_moves(g_match_moves)) {
            // Sanitize ALL in-match taunt slots (0xE0..0xEB = 224..235) for built-in Revenge ports
            // so leaked reference_ordinal WWF signature taunts (e.g. HBK 14680/14690/14700/11400/15850
            // on Randy Savage) are replaced cleanly with the wrestler's own / generic taunts.
            const u32 recs = static_cast<u32>(nm::record_buffer());
            if (is_game_ptr(recs)) {
                auto slot_m = [&](s32 e) -> s32 { return static_cast<s32>(nm::ref<u16>(mu_move_addr(g_match_slot, e))); };
                auto replace_slot = [&](s32 e, s32 repl) {
                    const u16 prev_flags = nm::view::MoveRecordView(mu_rec_addr(g_match_slot, e)).flags();
                    mu_entry_native(g_match_slot, e, repl, recs);
                    if (prev_flags & 0x8000u) {
                        nm::view::MoveRecordView(mu_rec_addr(g_match_slot, e)).flags() |= 0x8000;
                    }
                };
                if (is_wwf_sig_stage_taunt(slot_m(224))) replace_slot(224, 13300);
                if (is_wwf_sig_inring_taunt(slot_m(226))) replace_slot(226, 13950);

                s32 own_clean = 0;
                for (s32 e : { 235, 228, 229, 230, 227 }) {
                    const s32 m = slot_m(e);
                    if (m > 0 && m != 0xFFFF && !is_wwf_sig_standing_taunt(m) &&
                        ((m >= 14870 && m <= 15530) || (m >= 15710 && m <= 15780) || (m >= 9410 && m <= 10040))) {
                        own_clean = m;
                        break;
                    }
                }
                int vi = 0;
                for (s32 e : { 227, 228, 229, 230, 235 }) {
                    if (is_wwf_sig_standing_taunt(slot_m(e))) {
                        replace_slot(e, clean_revenge_standing_taunt(own_clean, vi++));
                    }
                }
                if (is_wwf_sig_apron_taunt(slot_m(231))) replace_slot(231, 11310);
                if (is_wwf_sig_duck_taunt(slot_m(232)))  replace_slot(232, 15890);
                if (is_wwf_sig_apron_taunt(slot_m(233))) replace_slot(233, 11320);
                if (is_wwf_sig_apron_taunt(slot_m(234))) replace_slot(234, 11440);
            }
        }
        if (g_twin_ready) {
            moves_twin_native();
        }
    }
    g_match_list = -1;
    g_twin_ready = false;
    native::movex_post_direct(ids);
    if (g_twin_on > 0 && !g_swept) {
        g_swept = true;
        moves_sweep_native();
    }
}

// ---- Batch 43B: Superstar Select page layout engine, windowing & frame services ----

namespace {

// True when an ordinal lies in the live extension range.
inline bool ext_ord_native(s32 o) {
    return o >= static_cast<s32>(g_share.ext_ord0) &&
           o < static_cast<s32>(g_share.ext_ord0) + ext_total_native();
}

// Writes a page's name field (zero padded).
inline void page_name_set_native(u32 pg, const char* s) {
    for (u32 i = 0; i < 0x12u; i++) {
        nm::ref<u8>(pg + PAGE_NAME + i) = *s ? static_cast<u8>(*s++) : 0u;
    }
}

// True for the ids that belong on the extra "REVENGE" page.
inline bool wcw_id_native(u16 id) {
    return id == 0x060Du || id == 0x060Eu || id == 0x060Fu || (id >= 0x0105u && id <= 0x0119u);
}

// Names the extra page.
inline void wcw_page_native() {
    page_name_set_native(page_addr(WCW_PAGE), "REVENGE");
}

// Default per-page flags: pages 5-7, 10 and 11 are excluded from random selection.
inline void default_flags_native() {
    if (!is_game_ptr(g_share.pages_flags_addr)) return;
    for (s32 p = 0; p < MAX_PAGES_CAP; p++) {
        const u8 fl = ((p >= 5 && p <= 7) || p == 10 || p == 11) ? PAGE_NO_RANDOM : 0u;
        nm::ref<u8>(g_share.pages_flags_addr + static_cast<u32>(p)) = fl;
    }
}

// Removes box i from a page, closing the gap.
inline void box_remove_native(u32 pg, s32 i) {
    for (s32 j = i; j < 8; j++) {
        nm::ref<u32>(pg + 4u * static_cast<u32>(j)) = nm::ref<u32>(pg + 4u * static_cast<u32>(j + 1));
    }
    nm::ref<u32>(pg + 4u * 8u) = 0u;
    const u16 cnt = nm::ref<u16>(pg + PAGE_COUNT);
    if (cnt) nm::ref<u16>(pg + PAGE_COUNT) = static_cast<u16>(cnt - 1u);
}

// Appends a box (id, ordinal) to a page.
inline void box_put_native(u32 pg, u16 id, s32 o) {
    const u32 m = nm::ref<u16>(pg + PAGE_COUNT);
    nm::ref<u16>(pg + 4u * m) = id;
    nm::ref<u16>(pg + 4u * m + 2u) = static_cast<u16>(o);
    nm::ref<u16>(pg + PAGE_COUNT) = static_cast<u16>(m + 1u);
}

// Ordinal in box i of page p.
inline s32 box_at_native(s32 p, s32 i) {
    return static_cast<s32>(static_cast<u16>(nm::ref<u16>(page_addr(p) + 4u * static_cast<u32>(i) + 2u)));
}

// The wrestler who should occupy a box in place of `id` (his variant heir), or `id` itself.
inline u16 box_heir_native(u16 id) {
    const u16 e = native::variant_slot_heir(id);
    return e ? e : id;
}

// Maps the pages-file id 0x0205 back to Benoit's original id while Big Show is off.
inline u16 file_id_native(u16 id) {
    return (id == ID_BENOIT_NEW && !native::bigshow_is_on()) ? ID_BENOIT : id;
}

// True when a valid packed select-pages file is available (fetched from the host once).
bool jp_have_native() {
    if (g_jp_len < 0) {
        g_jp_len = arcade_pages_pack_native(g_jp_pack, PACK_MAX);
        if (g_jp_len < 8 || g_jp_pack[0] != 'P' || g_jp_pack[1] != 'G' ||
            g_jp_pack[2] != 1 || g_jp_pack[3] == 0) {
            g_jp_len = 0;
        }
    }
    return g_jp_len > 0;
}

// Page that holds wrestler 0x0009, if it has a free box and is not page not_p; otherwise -1.
s32 hbk_page_native(s32 not_p) {
    for (s32 p = 0; p < DEF_PAGES; p++) {
        const u32 pg = page_addr(p);
        const s32 cnt = static_cast<s32>(static_cast<u16>(nm::ref<u16>(pg + PAGE_COUNT)));
        for (s32 i = 0; i < 9 && i < cnt; i++) {
            if (nm::ref<u16>(pg + 4u * static_cast<u32>(i)) == 0x0009u) {
                return (cnt < 9 && p != not_p) ? p : -1;
            }
        }
    }
    return -1;
}

// (page << 8) | box of the box holding Benoit's stock ordinal, if it is still his original box;
// otherwise -1.
s32 bigshow_own_box_native() {
    for (s32 p = 0; p < DEF_PAGES; p++) {
        const u32 pg = page_addr(p);
        const s32 cnt = static_cast<s32>(static_cast<u16>(nm::ref<u16>(pg + PAGE_COUNT)));
        for (s32 i = 0; i < 9 && i < cnt; i++) {
            if (box_at_native(p, i) == static_cast<s32>(ORD_BENOIT)) {
                return (p < N_PAGES_STOCK &&
                        static_cast<s32>(static_cast<u16>(nm::ref<u16>(g_share.base_tab_addr + static_cast<u32>(p) * PAGE_STRIDE +
                                                     4u * static_cast<u32>(i) + 2u))) == static_cast<s32>(ORD_BENOIT))
                    ? ((p << 8) | i)
                    : -1;
            }
        }
    }
    return -1;
}

// With Big Show on: puts the extension Benoit into Benoit's original box and moves that box's occupant
// to the page found by hbk_page_native. False if that cannot be done.
bool benoit_into_own_box_native(u16 id, s32 k) {
    if (!native::bigshow_is_on()) return false;
    const s32 b = bigshow_own_box_native();
    const s32 hp = hbk_page_native(-1);
    if (b < 0 || hp < 0) return false;
    const u32 a = page_addr(b >> 8) + 4u * static_cast<u32>(b & 0xFF);
    const u32 t = nm::ref<u32>(a);
    nm::ref<u16>(a) = id;
    nm::ref<u16>(a + 2u) = static_cast<u16>(g_share.ext_ord0 + static_cast<u32>(k));
    const u32 hpg = page_addr(hp);
    const u32 m = nm::ref<u16>(hpg + PAGE_COUNT);
    nm::ref<u32>(hpg + 4u * m) = t;
    nm::ref<u16>(hpg + PAGE_COUNT) = static_cast<u16>(m + 1u);
    return true;
}

// With Big Show on: swaps the extension Benoit's box with the stock Benoit box so Big Show's occupant
// takes the extra spot (or moves to the page found by hbk_page_native).
void benoit_swap_native() {
    if (!native::bigshow_is_on()) return;
    s32 bp = -1, bi = 0, sp = -1, si = 0;
    const s32 ben_ord = static_cast<s32>(g_share.ext_ord0 + g_share.ext_benoit);
    for (s32 p = 0; p < DEF_PAGES; p++) {
        const u32 pg = page_addr(p);
        const s32 cnt = static_cast<s32>(static_cast<u16>(nm::ref<u16>(pg + PAGE_COUNT)));
        for (s32 i = 0; i < 9 && i < cnt; i++) {
            const s32 o = box_at_native(p, i);
            if (o == ben_ord && bp < 0) { bp = p; bi = i; }
            if (o == static_cast<s32>(ORD_BENOIT) && sp < 0) { sp = p; si = i; }
        }
    }
    if (bp < 0 || sp < 0 || sp >= N_PAGES_STOCK) return;
    if (static_cast<s32>(static_cast<u16>(nm::ref<u16>(g_share.base_tab_addr + static_cast<u32>(sp) * PAGE_STRIDE +
                                     4u * static_cast<u32>(si) + 2u))) != static_cast<s32>(ORD_BENOIT)) {
        return;
    }
    const u32 a = page_addr(sp) + 4u * static_cast<u32>(si);
    const u32 b = page_addr(bp) + 4u * static_cast<u32>(bi);
    const u32 t = nm::ref<u32>(a);
    const s32 hp = hbk_page_native(bp);
    nm::ref<u32>(a) = nm::ref<u32>(b);
    if (hp < 0) {
        nm::ref<u32>(b) = t;
        return;
    }
    box_remove_native(page_addr(bp), bi);
    const u32 hpg = page_addr(hp);
    const u32 m = nm::ref<u16>(hpg + PAGE_COUNT);
    nm::ref<u32>(hpg + 4u * m) = t;
    nm::ref<u16>(hpg + PAGE_COUNT) = static_cast<u16>(m + 1u);
}

// Takes removed or hidden stock wrestlers off the select pages, remembering each box so the save can
// keep it, and reports each removal once.
void rm_boxes_off_native() {
    if (native::roster_removed_n() <= 0 && !native::variants_any_hidden()) return;
    const s32 rn = nm::ref<s32>(g_share.rm_n_addr);
    for (s32 p = 0; p < N_PAGES_STOCK; p++) {
        const u32 pg = page_addr(p);
        for (s32 i = 8; i >= 0; i--) {
            if (i >= static_cast<s32>(static_cast<u16>(nm::ref<u16>(pg + PAGE_COUNT)))) continue;
            const u16 id = nm::ref<u16>(pg + 4u * static_cast<u32>(i));
            const s32 o = static_cast<s32>(static_cast<u16>(nm::ref<u16>(pg + 4u * static_cast<u32>(i) + 2u)));
            const s32 rbc = nm::ref<s32>(g_share.rm_boxes_addr);
            if (!id || o <= 0 || o >= 0x54 ||
                !(box_removed_native(id, o) || native::variant_wrestler_hidden(id)) ||
                rbc >= RM_BOXES_CAP) {
                continue;
            }
            box_remove_native(pg, i);
            const u32 rec = g_share.rm_box_addr + static_cast<u32>(rbc) * g_share.rm_box_stride;
            nm::ref<u8>(rec + 0u) = static_cast<u8>(p);
            nm::ref<u8>(rec + 1u) = static_cast<u8>(i);
            nm::ref<u8>(rec + 2u) = static_cast<u8>(o);
            nm::ref<u8>(rec + 3u) = 0u;
            nm::ref<u16>(rec + 4u) = id;
            nm::ref<u32>(g_share.rm_boxes_addr) = static_cast<u32>(rbc + 1);
            for (s32 k = 0; k < rn && k < RM_MAX; k++) {
                const u16 rid = nm::ref<u16>(g_share.rm_id_addr + 2u * static_cast<u32>(k));
                if ((rid == id || (o == static_cast<s32>(ORD_BENOIT) && rid == ID_BENOIT_NEW)) && !g_rm_box_said[k]) {
                    g_rm_box_said[k] = 1u;
                    char msg[240];
                    snprintf(msg, sizeof msg,
                             "pages: @%04X is off the Superstar Select (his box was page %d, box %d); the save keeps the box where it was",
                             unsigned(rid), int(p + 1), int(i + 1));
                    arcade_removal_text_native(msg);
                }
            }
        }
    }
}

// Default layout: drops extension boxes that are no longer wanted, then gives every wanted extension
// wrestler a free box (special ids go to the extra page first), and applies the Benoit swap and
// removals.
void place_ext_native(void) {
    for (s32 p = 0; p < DEF_PAGES; p++) {
        const u32 pg = page_addr(p);
        for (s32 i = 0; i < 9;) {
            const s32 o = static_cast<s32>(static_cast<u16>(nm::ref<u16>(pg + 4u * static_cast<u32>(i) + 2u)));
            const u16 bid = nm::ref<u16>(pg + 4u * static_cast<u32>(i));
            if (ext_ord_native(o) &&
                (!ext_wanted_native(o - static_cast<s32>(g_share.ext_ord0)) ||
                 native::variant_hidden(bid) ||
                 native::roster_id_removed(bid) ||
                 native::variant_wrestler_hidden(bid))) {
                box_remove_native(pg, i);
            } else {
                i++;
            }
        }
    }
    // Fill order for new boxes: pages 8 and 9 first, then 0..7.
    static constexpr s32 kOrder[10] = { 8, 9, 0, 1, 2, 3, 4, 5, 6, 7 };
    const s32 n_ext = ext_total_native();
    for (s32 k = 0; k < n_ext; k++) {
        if (!ext_wanted_native(k)) continue;
        const u16 id = ext_id_native(k);
        if (native::variant_hidden(id)) continue;
        if (native::variant_wrestler_hidden(id)) continue;
        if (native::roster_id_removed(id)) continue;
        bool there = false;
        for (s32 p = 0; p < DEF_PAGES && !there; p++) {
            const u32 pg = page_addr(p);
            for (s32 i = 0; i < 9; i++) {
                if (nm::ref<u16>(pg + 4u * static_cast<u32>(i)) == id) { there = true; break; }
            }
        }
        if (there) continue;
        if (k == static_cast<s32>(g_share.ext_benoit) && benoit_into_own_box_native(id, k)) continue;
        for (s32 j = wcw_id_native(id) ? -1 : 0; j < 10; j++) {
            const u32 pg = page_addr(j < 0 ? WCW_PAGE : kOrder[j]);
            s32 i = 0;
            while (i < 9 && nm::ref<u16>(pg + 4u * static_cast<u32>(i)) != 0u) i++;
            if (i == 9) continue;
            nm::ref<u16>(pg + 4u * static_cast<u32>(i)) = id;
            nm::ref<u16>(pg + 4u * static_cast<u32>(i) + 2u) = static_cast<u16>(g_share.ext_ord0 + static_cast<u32>(k));
            nm::ref<u16>(pg + PAGE_COUNT) += 1u;
            break;
        }
    }
    benoit_swap_native();
    rm_boxes_off_native();
}

// Roster ordinal to put in a box for a pages-file id (through his variant heir), or 0 when the
// wrestler is hidden, unknown or removed - removals are reported once.
s32 box_ord_native(u16 id) {
    const u16 e = native::variant_slot_heir(id);
    if (e) {
        const s32 o = native::roster_id_to_ord(static_cast<s32>(e));
        return (o > 0 && o <= 0xFF && !(o >= 0x54 && o < static_cast<s32>(g_share.ext_ord0))) ? o : 0;
    }
    if (native::variant_wrestler_hidden(id)) return 0;
    if (id == 0u || id >= 0x1000u || (id & 0xF00u) == 0xB00u || native::variant_hidden(id)) return 0;
    const s32 o = native::roster_id_to_ord(static_cast<s32>(id));
    if (o <= 0 || o > 0xFF || (o >= 0x54 && o < static_cast<s32>(g_share.ext_ord0))) return 0;
    if (box_removed_native(id, o)) {
        const s32 rn = native::roster_removed_n();
        for (s32 k = 0; k < rn && k < RM_MAX; k++) {
            const u16 rid = nm::ref<u16>(g_share.rm_id_addr + 2u * static_cast<u32>(k));
            if ((rid == id || (o == static_cast<s32>(ORD_BENOIT) && rid == ID_BENOIT_NEW)) && !g_rm_box_said[k]) {
                g_rm_box_said[k] = 1u;
                char msg[240];
                snprintf(msg, sizeof msg,
                         "pages: @%04X is off the Superstar Select (select_pages.json's pages close up; the save's pages are the game's twelve, kept as they were)",
                         unsigned(rid));
                arcade_removal_text_native(msg);
            }
        }
        return 0;
    }
    return o;
}

// Clears extended select-page display names for all visible page slots (used when falling back to stock/editable pages).
void clear_ext_page_names_native() {
    for (s32 i = 0; i < MAX_PAGES_CAP; i++) {
        g_slot_has_ext_name[i] = false;
        g_slot_base_name[i].clear();
        g_slot_part[i] = 1;
    }
}

// Sanitizes a mod/group name into uppercase ASCII supported by No Mercy's menu font (0x8230),
// converting underscores and unsupported/escape characters (# $ % @) into collapsed spaces.
std::string sanitize_page_group_name_native(const char* raw) {
    if (!raw || !*raw) return {};
    std::string out;
    bool prev_space = true;
    for (const unsigned char* p = reinterpret_cast<const unsigned char*>(raw); *p; ++p) {
        char c = static_cast<char>(*p);
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 32);
        const bool ok =
            (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
            c == '.' || c == '-' || c == '&' || c == '!' || c == '\'' ||
            c == '/' || c == '(' || c == ')' || c == ':' || c == '+' ||
            c == ',' || c == '?';
        if (ok) {
            out += c;
            prev_space = false;
        } else if (!prev_space) {
            out += ' ';
            prev_space = true;
        }
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

// Trims trailing spaces, dots, and dangling separators right before "..." so truncation reads cleanly
// while still cutting off as late as possible.
size_t trim_ellipsis_cut_native(const std::string& base, size_t cut) {
    auto strip_tail = [&]() {
        while (cut > 1 && (base[cut - 1] == ' ' || base[cut - 1] == '.')) cut--;
    };
    strip_tail();
    while (cut > 2 && base[cut - 2] == ' ') {
        const char c = base[cut - 1];
        if (c == '-' || c == '(' || c == '/' || c == '&' || c == ',' || c == ':' || c == '+') {
            cut -= 2;
            strip_tail();
        } else {
            break;
        }
    }
    if (cut > 1 && base[cut - 1] == '(') {
        cut--;
        strip_tail();
    }
    return cut;
}

// Formats " N" suffix for multi-page groups (part >= 2); empty for part <= 1.
size_t page_part_suffix_native(char* suf, size_t cap, s32 part) {
    if (part <= 1 || cap < 2) {
        if (cap > 0) suf[0] = '\0';
        return 0u;
    }
    const int n = snprintf(suf, cap, " %d", static_cast<int>(part));
    return (n > 0 && static_cast<size_t>(n) < cap) ? static_cast<size_t>(n) : 0u;
}

// Formats a page name into a fixed character budget (e.g. 17 chars for PAGE_NAME[0x12]),
// appending "..." as late as possible when truncated, followed by " N" on part >= 2.
void format_page_name_chars_native(char* out, size_t out_cap, const std::string& base, s32 part, size_t max_chars) {
    if (out_cap == 0) return;
    const size_t limit = std::min(max_chars, out_cap - 1u);
    char suf[16]{};
    const size_t suf_len = page_part_suffix_native(suf, sizeof(suf), part);
    std::string res;
    if (base.size() + suf_len <= limit) {
        res = base;
        res.append(suf, suf_len);
    } else if (limit > suf_len + 3u) {
        const size_t avail = limit - suf_len - 3u;
        const size_t cut = trim_ellipsis_cut_native(base, std::min(base.size(), avail));
        res.assign(base, 0, cut);
        res.append("...");
        res.append(suf, suf_len);
    } else if (limit > suf_len) {
        res.assign(base, 0, std::min(base.size(), limit - suf_len));
        res.append(suf, suf_len);
    } else {
        res.assign(suf, std::min(suf_len, limit));
    }
    const size_t n = std::min(res.size(), out_cap - 1u);
    for (size_t i = 0; i < n; i++) out[i] = res[i];
    for (size_t i = n; i < out_cap; i++) out[i] = '\0';
}

// Proportional font (style 0x8230) pixel width for one character, with a safe fallback if font 0x4477 isn't loaded yet.
s32 select_page_glyph_width_native(u8 ch) {
    const s32 probe_w = native::agm_character_pixel_width_char('W', 0x8230);
    if (probe_w > 6) {
        const s32 w = native::agm_character_pixel_width_char(ch, 0x8230);
        return w > 0 ? w : 6;
    }
    if (ch == ' ' || ch == '.' || ch == '\'' || ch == '!' || ch == ':' || ch == ',' || ch == '-' || ch == 'I' || ch == '1') {
        return 8;
    }
    if (ch == 'W' || ch == 'M') return 18;
    return 14;
}

// Formats a page name to fit within `max_px` texels of the proportional large menu font (0x8230),
// keeping as many characters as fit and appending "..." as late as possible when truncated (+ " N" on part >= 2).
void format_page_name_px_native(char* out, size_t out_cap, const std::string& base, s32 part, s32 max_px) {
    if (out_cap == 0) return;
    char suf[16]{};
    const size_t suf_len = page_part_suffix_native(suf, sizeof(suf), part);
    s32 suf_px = 0;
    for (size_t i = 0; i < suf_len; i++) suf_px += select_page_glyph_width_native(static_cast<u8>(suf[i]));
    s32 base_px = 0;
    for (unsigned char c : base) base_px += select_page_glyph_width_native(c);

    std::string res;
    if (base_px + suf_px <= max_px && base.size() + suf_len < out_cap) {
        res = base;
        res.append(suf, suf_len);
    } else {
        const s32 ell_px = select_page_glyph_width_native('.') * 3;
        const s32 budget = max_px - ell_px - suf_px;
        s32 acc_px = 0;
        size_t cut = 0;
        const size_t max_prefix = (out_cap > suf_len + 4u) ? (out_cap - suf_len - 4u) : 1u;
        while (cut < base.size() && cut < max_prefix) {
            const s32 cw = select_page_glyph_width_native(static_cast<u8>(base[cut]));
            if (cut > 0 && acc_px + cw > budget) break;
            acc_px += cw;
            cut++;
        }
        if (cut == 0 && !base.empty()) cut = 1;
        cut = trim_ellipsis_cut_native(base, cut);
        res.assign(base, 0, cut);
        res.append("...");
        res.append(suf, suf_len);
    }
    const size_t n = std::min(res.size(), out_cap - 1u);
    for (size_t i = 0; i < n; i++) out[i] = res[i];
    for (size_t i = n; i < out_cap; i++) out[i] = '\0';
}

// Writes both the 17-char PAGE_NAME field in roster_pages_table and the full base+part metadata for slot `slot`.
void set_slot_page_name_native(s32 slot, const std::string& base, s32 part) {
    char short_name[0x12]{};
    format_page_name_chars_native(short_name, sizeof(short_name), base, part, 17u);
    page_name_set_native(page_addr(slot), short_name);
    if (slot >= 0 && slot < MAX_PAGES_CAP) {
        g_slot_has_ext_name[slot] = true;
        g_slot_base_name[slot] = base;
        g_slot_part[slot] = part;
    }
}

// Page name for part N of a group: the base name, with " N" appended from the second part on (and "..." if over 17 chars).
void group_page_name_native(char* out, const char* base, s32 part) {
    format_page_name_chars_native(out, 18u, base ? std::string(base) : std::string(), part, 17u);
}

// Builds the select pages straight from the packed pages file: one or more pages per named group, each
// wrestler placed once, then per-mod pages (and "MORE" for unnamed leftovers) unless the file forbids it.
// False if nothing was placed.
bool json_layout_native(void) {
    u8 placed[256]{};
    g_json_cut = 0;
    clear_ext_page_names_native();
    for (u32 i = 0; i < static_cast<u32>(MAX_PAGES_CAP) * PAGE_STRIDE; i += 4u) {
        nm::ref<u32>(g_share.pages_tab_addr + i) = 0u;
    }
    if (is_game_ptr(g_share.pages_flags_addr)) {
        for (s32 p = 0; p < MAX_PAGES_CAP; p++) nm::ref<u8>(g_share.pages_flags_addr + static_cast<u32>(p)) = 0u;
    }
    s32 n = 0, at = 8;
    char base[17]{};
    u8 gflags = 0u;
    s32 part = 0;
    u32 pg = 0u;
    // Groups from the file; a group that overflows nine boxes continues on a numbered page.
    for (s32 k = 0; k < static_cast<s32>(g_jp_pack[3]) && at + 18 <= g_jp_len; k++) {
        const u8* h = g_jp_pack + at;
        const s32 cnt = h[17];
        at += 18;
        if (!(h[16] & PAGE_CONT) || k == 0) {
            for (s32 i = 0; i < 16; i++) base[i] = static_cast<char>(h[i]);
            base[16] = '\0';
            gflags = h[16] & PAGE_NO_RANDOM;
            part = 0;
            pg = 0u;
        }
        for (s32 i = 0; i < cnt && at + 2 <= g_jp_len; i++, at += 2) {
            const u16 id = file_id_native(static_cast<u16>((static_cast<u32>(g_jp_pack[at]) << 8) | g_jp_pack[at + 1]));
            const s32 o = box_ord_native(id);
            if (!o || placed[o]) continue;
            if (!pg || nm::ref<u16>(pg + PAGE_COUNT) >= 9u) {
                if (n >= MAX_PAGES_CAP) { g_json_cut = 1; continue; }
                pg = page_addr(n);
                set_slot_page_name_native(n, std::string(base), ++part);
                if (is_game_ptr(g_share.pages_flags_addr)) {
                    nm::ref<u8>(g_share.pages_flags_addr + static_cast<u32>(n)) = gflags;
                }
                n++;
            }
            placed[o] = 1u;
            box_put_native(pg, box_heir_native(id), o);
        }
    }
    // Leftovers: grouped by mod/source name (preserving first-seen order), with unnamed leftovers on "MORE" pages last.
    if (!(g_jp_pack[4] & 1u)) {
        struct UnlistedItem { u16 id; s32 ord; };
        struct UnlistedGroup { std::string name; std::vector<UnlistedItem> items; };
        std::vector<UnlistedGroup> groups;
        std::unordered_map<std::string, size_t> group_idx;
        std::vector<UnlistedItem> unnamed;

        const s32 all_boxes = N_PAGES_STOCK * 9 + ext_total_native();
        for (s32 src = 0; src < 2 * all_boxes; src++) {
            const bool caw_pass = src >= all_boxes;
            const s32 at_ = caw_pass ? (src - all_boxes) : src;
            u16 id = 0u;
            if (at_ < N_PAGES_STOCK * 9) {
                const u32 b = g_share.base_tab_addr + static_cast<u32>(at_ / 9) * PAGE_STRIDE;
                if ((at_ % 9) >= static_cast<s32>(static_cast<u16>(nm::ref<u16>(b + PAGE_COUNT)))) continue;
                id = nm::ref<u16>(b + 4u * static_cast<u32>(at_ % 9));
            } else {
                const s32 k = at_ - N_PAGES_STOCK * 9;
                if (!ext_wanted_native(k)) continue;
                id = ext_id_native(k);
            }
            if (((id & 0xF00u) == 0xA00u) != caw_pass) continue;
            const s32 o = box_ord_native(id);
            if (!o || placed[o]) continue;
            placed[o] = 1u;
            const u16 heir = box_heir_native(id);
            const s32 fi = folder_id_of_native(heir);
            const std::string gname = (fi >= 0) ? sanitize_page_group_name_native(arcade_wrestler_group_name_native(fi)) : std::string();
            if (gname.empty()) {
                unnamed.push_back({ heir, o });
            } else {
                auto it = group_idx.find(gname);
                if (it == group_idx.end()) {
                    group_idx[gname] = groups.size();
                    groups.push_back({ gname, { { heir, o } } });
                } else {
                    groups[it->second].items.push_back({ heir, o });
                }
            }
        }
        if (!unnamed.empty()) {
            groups.push_back({ "MORE", std::move(unnamed) });
        }
        // Item 9: Order each unlisted source/mod pack by authentic source-game slot order (deterministic fallback).
        for (UnlistedGroup& grp : groups) {
            std::stable_sort(grp.items.begin(), grp.items.end(), [](const UnlistedItem& a, const UnlistedItem& b) {
                const s32 fa = folder_id_of_native(a.id);
                const s32 fb = folder_id_of_native(b.id);
                const int64_t ka = (fa >= 0) ? arcade_wrestler_source_order_native(fa) : INT64_MAX;
                const int64_t kb = (fb >= 0) ? arcade_wrestler_source_order_native(fb) : INT64_MAX;
                return ka < kb;
            });
            u32 mpg = 0u;
            s32 gpart = 0;
            for (const UnlistedItem& item : grp.items) {
                if (!mpg || nm::ref<u16>(mpg + PAGE_COUNT) >= 9u) {
                    if (n >= MAX_PAGES_CAP) { g_json_cut = 1; break; }
                    mpg = page_addr(n);
                    if (is_game_ptr(g_share.pages_flags_addr)) {
                        nm::ref<u8>(g_share.pages_flags_addr + static_cast<u32>(n)) = PAGE_NO_RANDOM;
                    }
                    set_slot_page_name_native(n, grp.name, ++gpart);
                    n++;
                }
                box_put_native(mpg, item.id, item.ord);
            }
            if (g_json_cut) break;
        }
    }
    // Player Favorites (content/custom_groups.json["favorites"]): non-destructive quick-access pages.
    if (!g_json_cut) {
        const std::vector<u16> fav_raw = nm::custom_groups::resolve_favorite_ids();
        std::vector<u16> fav_ids;
        std::unordered_set<u16> fav_seen;
        for (u16 raw_id : fav_raw) {
            const s32 o = box_ord_native(raw_id);
            if (!o) continue;
            const u16 heir = box_heir_native(raw_id);
            if (!fav_seen.insert(heir).second) continue;
            fav_ids.push_back(heir);
        }
        u32 fpg = 0u;
        s32 fpart = 0;
        for (u16 heir : fav_ids) {
            const s32 o = box_ord_native(heir);
            if (!o) continue;
            if (!fpg || nm::ref<u16>(fpg + PAGE_COUNT) >= 9u) {
                if (n >= MAX_PAGES_CAP) { g_json_cut = 1; break; }
                fpg = page_addr(n);
                if (is_game_ptr(g_share.pages_flags_addr)) {
                    nm::ref<u8>(g_share.pages_flags_addr + static_cast<u32>(n)) = PAGE_NO_RANDOM;
                }
                set_slot_page_name_native(n, "FAVORITES", ++fpart);
                n++;
            }
            box_put_native(fpg, heir, o);
        }
    }
    // Player-created Custom Groups (content/custom_groups.json): non-destructive extra pages.
    if (!g_json_cut) {
        for (const nm::custom_groups::Group& cg : nm::custom_groups::list()) {
            const std::vector<u16> raw_ids = nm::custom_groups::resolve_ids(cg);
            std::vector<u16> ids;
            std::unordered_set<u16> grp_seen;
            for (u16 raw_id : raw_ids) {
                const s32 o = box_ord_native(raw_id);
                if (!o) continue;
                const u16 heir = box_heir_native(raw_id);
                if (!grp_seen.insert(heir).second) continue;
                ids.push_back(heir);
            }
            u32 mpg = 0u;
            s32 gpart = 0;
            for (u16 heir : ids) {
                const s32 o = box_ord_native(heir);
                if (!o) continue;
                if (!mpg || nm::ref<u16>(mpg + PAGE_COUNT) >= 9u) {
                    if (n >= MAX_PAGES_CAP) { g_json_cut = 1; break; }
                    mpg = page_addr(n);
                    if (is_game_ptr(g_share.pages_flags_addr)) {
                        nm::ref<u8>(g_share.pages_flags_addr + static_cast<u32>(n)) = PAGE_NO_RANDOM;
                    }
                    set_slot_page_name_native(n, cg.name, ++gpart);
                    n++;
                }
                box_put_native(mpg, heir, o);
            }
            if (g_json_cut) break;
        }
    }
    if (!n) return false;
    nm::ref<u32>(g_share.pages_n_addr) = static_cast<u32>(n);
    return true;
}

// True when a pages-file id can be given a box (a seated or findable folder wrestler that is not
// hidden, or anyone with a valid box ordinal).
bool box_ok_native(u16 id) {
    const u16 e = native::variant_slot_heir(id);
    if (e) return folder_id_of_native(e) >= 0 || box_ord_native(id) != 0;
    if (native::variant_wrestler_hidden(id)) return false;
    if (folder_id_of_native(id) >= 0) return !native::variant_hidden(id);
    return box_ord_native(id) != 0;
}

// Starts collecting a new page: clears the id list and stores its base name, part number, and flags.
void gp_start_native(const std::string& base, s32 part, u8 flags, bool is_unlisted = false,
                     const std::string& explicit_group = std::string(), bool is_custom_group = false,
                     bool is_favorites = false) {
    g_gp_count = 0;
    for (s32 i = 0; i < 9; i++) g_gp_ids[i] = 0u;
    g_gp_base_name = base;
    g_gp_part = part;
    format_page_name_chars_native(g_gp_name, sizeof(g_gp_name), base, part, 17u);
    g_gp_flags = flags;
    g_gp_is_unlisted = is_unlisted;
    g_gp_explicit_group = explicit_group;
    g_gp_is_custom_group = is_custom_group;
    g_gp_is_favorites = is_favorites;
}

// Adds an id to the page being collected.
void gp_put_native(u16 id) {
    if (g_gp_count < 9) g_gp_ids[g_gp_count++] = id;
}

// Writes the collected page into the visible page slot currently being filled, seating folder
// wrestlers as needed, and records which logical page that slot now shows.
void ring_put_native(s32 k) {
    const u32 pg = page_addr(g_ring_slot_now);
    for (u32 i = 0; i < PAGE_STRIDE; i += 4u) nm::ref<u32>(pg + i) = 0u;
    set_slot_page_name_native(g_ring_slot_now, g_gp_base_name, g_gp_part);
    for (s32 i = 0; i < g_gp_count; i++) {
        const u16 id = g_gp_ids[i];
        const s32 f = folder_id_of_native(id);
        s32 o = 0;
        if (f >= 0) {
            const s32 s = native::seat_take_native(f);
            if (s < 0) continue;
            o = static_cast<s32>(g_share.ext_ord0 + g_share.ext_all + static_cast<u32>(s));
        } else {
            o = box_ord_native(id);
        }
        if (!o) o = native::roster_id_to_ord(static_cast<s32>(id));
        box_put_native(pg, id, o);
    }
    if (is_game_ptr(g_share.pages_flags_addr)) {
        nm::ref<u8>(g_share.pages_flags_addr + static_cast<u32>(g_ring_slot_now)) = g_gp_flags;
    }
    g_ring_page[g_ring_slot_now] = k;
}

// Called for each finished logical page k: in ring mode writes it if it is the wanted one; in Rumble
// mode offers its wrestlers to the Rumble; in catalog mode (3) captures the logical page for Game/Pack Select.
void gl_emit_native(s32 k) {
    if (g_gl_mode == 1 && k == g_ring_want_k) {
        ring_put_native(k);
    } else if (g_gl_mode == 2) {
        for (s32 i = 0; i < g_gp_count; i++) {
            native::logic_rr_offer(static_cast<u16>(g_gp_ids[i]));
        }
    } else if (g_gl_mode == 3) {
        LogicalPage lp;
        lp.base_name = g_gp_base_name;
        lp.explicit_group = g_gp_explicit_group;
        lp.part = g_gp_part;
        lp.flags = g_gp_flags;
        lp.is_unlisted = g_gp_is_unlisted;
        lp.is_custom_group = g_gp_is_custom_group;
        lp.is_favorites = g_gp_is_favorites;
        lp.ids.reserve(static_cast<size_t>(g_gp_count));
        for (s32 i = 0; i < g_gp_count; i++) lp.ids.push_back(g_gp_ids[i]);
        g_all_logical_pages.push_back(std::move(lp));
    }
}

// Walks the pages file (and leftovers) as a stream of logical pages without storing them all, emitting
// each through gl_emit_native. Returns the number of logical pages.
s32 glayout_run_native(void) {
    u8 placed[256]{};
    std::unordered_set<u16> placed_folders;
    placed_folders.reserve(512u);
    g_fp_n = 0;
    s32 n = 0, at = 8;
    char base[17]{};
    std::string cur_explicit_group;
    u8 gflags = 0u;
    s32 part = 0, open = 0;
    for (s32 k = 0; k < static_cast<s32>(g_jp_pack[3]) && at + 18 <= g_jp_len; k++) {
        const u8* h = g_jp_pack + at;
        const s32 cnt = h[17];
        at += 18;
        if (!(h[16] & PAGE_CONT) || k == 0) {
            if (open && g_gp_count) { gl_emit_native(n); n++; }
            open = 0;
            for (s32 i = 0; i < 16; i++) base[i] = static_cast<char>(h[i]);
            base[16] = '\0';
            cur_explicit_group = arcade_pages_group_native(k);
            gflags = h[16] & PAGE_NO_RANDOM;
            part = 0;
        }
        for (s32 i = 0; i < cnt && at + 2 <= g_jp_len; i++, at += 2) {
            u16 id = file_id_native(static_cast<u16>((static_cast<u32>(g_jp_pack[at]) << 8) | g_jp_pack[at + 1]));
            if (!box_ok_native(id)) continue;
            const u16 raw = id;
            id = box_heir_native(raw);
            if (folder_id_of_native(id) >= 0) {
                if (!placed_folders.insert(id).second) continue;
            } else {
                const s32 o = box_ord_native(raw);
                if (placed[o]) continue;
                placed[o] = 1u;
            }
            if (open && g_gp_count >= 9) { gl_emit_native(n); n++; open = 0; }
            if (!open) { gp_start_native(std::string(base), ++part, gflags, false, cur_explicit_group, false); open = 1; }
            gp_put_native(id);
        }
    }
    if (open && g_gp_count) { gl_emit_native(n); n++; }
    if (!(g_jp_pack[4] & 1u)) {
        struct UnlistedGroup { std::string name; std::vector<u16> ids; };
        std::vector<UnlistedGroup> groups;
        std::unordered_map<std::string, size_t> group_idx;
        std::vector<u16> unnamed;

        const s32 base_n = N_PAGES_STOCK * 9;
        const s32 ft = nm::ref<s32>(g_share.folder_total_addr);
        const s32 all_boxes = base_n + static_cast<s32>(g_share.ext_all) + ft;
        for (s32 src = 0; src < 2 * all_boxes; src++) {
            const bool caw_pass = src >= all_boxes;
            const s32 at_ = caw_pass ? (src - all_boxes) : src;
            u16 id = 0u;
            if (at_ < base_n) {
                const u32 b = g_share.base_tab_addr + static_cast<u32>(at_ / 9) * PAGE_STRIDE;
                if ((at_ % 9) >= static_cast<s32>(static_cast<u16>(nm::ref<u16>(b + PAGE_COUNT)))) continue;
                id = nm::ref<u16>(b + 4u * static_cast<u32>(at_ % 9));
            } else if (at_ < base_n + static_cast<s32>(g_share.ext_all)) {
                const s32 k = at_ - base_n;
                if (!ext_wanted_native(k)) continue;
                id = ext_id_native(k);
            } else {
                id = static_cast<u16>(arcade_wrestler_id_native(at_ - base_n - static_cast<s32>(g_share.ext_all)));
            }
            if (((id & 0xF00u) == 0xA00u) != caw_pass) continue;
            if (!box_ok_native(id)) continue;
            const u16 raw = id;
            id = box_heir_native(raw);
            const s32 fi = folder_id_of_native(id);
            if (fi >= 0) {
                if (!placed_folders.insert(id).second) continue;
            } else {
                const s32 o = box_ord_native(raw);
                if (placed[o]) continue;
                placed[o] = 1u;
            }
            const std::string gname = (fi >= 0) ? sanitize_page_group_name_native(arcade_wrestler_group_name_native(fi)) : std::string();
            if (gname.empty()) {
                unnamed.push_back(id);
            } else {
                auto it = group_idx.find(gname);
                if (it == group_idx.end()) {
                    group_idx[gname] = groups.size();
                    groups.push_back({ gname, { id } });
                } else {
                    groups[it->second].ids.push_back(id);
                }
            }
        }
        if (!unnamed.empty()) {
            groups.push_back({ "MORE", std::move(unnamed) });
        }
        // Item 9: Order each unlisted source/mod pack by authentic source-game slot order (deterministic fallback).
        for (UnlistedGroup& grp : groups) {
            std::stable_sort(grp.ids.begin(), grp.ids.end(), [](u16 a, u16 b) {
                const s32 fa = folder_id_of_native(a);
                const s32 fb = folder_id_of_native(b);
                const int64_t ka = (fa >= 0) ? arcade_wrestler_source_order_native(fa) : INT64_MAX;
                const int64_t kb = (fb >= 0) ? arcade_wrestler_source_order_native(fb) : INT64_MAX;
                return ka < kb;
            });
            s32 gpart = 0, mopen = 0;
            for (const u16 id : grp.ids) {
                if (!mopen || g_gp_count >= 9) {
                    if (mopen) { gl_emit_native(n); n++; }
                    gp_start_native(grp.name, ++gpart, PAGE_NO_RANDOM, true, std::string(), false);
                    mopen = 1;
                }
                gp_put_native(id);
            }
            if (mopen && g_gp_count) { gl_emit_native(n); n++; }
        }
    }
    // Player Favorites + Custom Groups (content/custom_groups.json): non-destructive; skipped for Rumble draw (mode 2).
    if (g_gl_mode != 2) {
        const std::vector<u16> fav_raw = nm::custom_groups::resolve_favorite_ids();
        if (!fav_raw.empty()) {
            std::unordered_set<u16> fav_seen;
            s32 fpart = 0, fopen = 0;
            for (const u16 raw_id : fav_raw) {
                if (!box_ok_native(raw_id)) continue;
                const u16 id = box_heir_native(raw_id);
                if (!fav_seen.insert(id).second) continue;
                if (!fopen || g_gp_count >= 9) {
                    if (fopen) { gl_emit_native(n); n++; }
                    gp_start_native("FAVORITES", ++fpart, PAGE_NO_RANDOM, false, "FAVORITES", false, true);
                    fopen = 1;
                }
                gp_put_native(id);
            }
            if (fopen && g_gp_count) { gl_emit_native(n); n++; }
        }
        for (const nm::custom_groups::Group& cg : nm::custom_groups::list()) {
            const std::vector<u16> raw_ids = nm::custom_groups::resolve_ids(cg);
            std::unordered_set<u16> grp_seen;
            s32 gpart = 0, copen = 0;
            for (const u16 raw_id : raw_ids) {
                if (!box_ok_native(raw_id)) continue;
                const u16 id = box_heir_native(raw_id);
                if (!grp_seen.insert(id).second) continue;
                if (!copen || g_gp_count >= 9) {
                    if (copen) { gl_emit_native(n); n++; }
                    gp_start_native(cg.name, ++gpart, PAGE_NO_RANDOM, false, cg.name, true);
                    copen = 1;
                }
                gp_put_native(id);
            }
            if (copen && g_gp_count) { gl_emit_native(n); n++; }
        }
    }
    return n;
}

// Loads cached logical page k directly into visible page slot j (O(1) when catalog is built).
void load_logical_page_into_slot_native(s32 j, s32 k) {
    if (k < 0 || k >= static_cast<s32>(g_all_logical_pages.size())) return;
    const LogicalPage& lp = g_all_logical_pages[static_cast<size_t>(k)];
    g_ring_slot_now = j;
    g_gp_base_name = lp.base_name;
    g_gp_part = lp.part;
    g_gp_flags = lp.flags;
    g_gp_count = static_cast<s32>(std::min<size_t>(lp.ids.size(), 9u));
    for (s32 i = 0; i < 9; i++) g_gp_ids[i] = (i < g_gp_count) ? lp.ids[static_cast<size_t>(i)] : 0u;
    ring_put_native(k);
}

// Loads logical page k into visible page slot j.
void ring_get_native(s32 j, s32 k) {
    if (k >= 0 && k < static_cast<s32>(g_all_logical_pages.size())) {
        load_logical_page_into_slot_native(j, k);
        return;
    }
    g_ring_slot_now = j;
    g_ring_want_k = k;
    g_gl_mode = 1;
    glayout_run_native();
    g_gl_mode = 0;
}

// Which logical page visible slot j should hold when slot `shown` displays logical page g (a window
// centred on the shown page, scoped to the active pack when pack ring mode is active).
inline s32 ring_page_for_native(s32 j, s32 shown, s32 g) {
    const s32 d = (j - shown + g_ring_w + g_ring_half) % g_ring_w - g_ring_half;
    if (g_pack_ring_active && g_pack_ring_count > 0) {
        const s32 rel = g - g_pack_ring_first;
        const s32 nr = ((rel + d) % g_pack_ring_count + g_pack_ring_count) % g_pack_ring_count;
        return g_pack_ring_first + nr;
    }
    return ((g + d) % g_ring_total + g_ring_total) % g_ring_total;
}

std::string canonical_pack_display_name(const std::string& raw_base, const std::string& explicit_group,
                                        bool is_unlisted, bool is_custom_group) {
    if (is_custom_group) return raw_base;
    if (!explicit_group.empty()) return sanitize_page_group_name_native(explicit_group.c_str());
    if (is_unlisted) return raw_base;
    std::string up;
    up.reserve(raw_base.size());
    for (unsigned char c : raw_base) up.push_back(static_cast<char>(std::toupper(c)));
    if (up.rfind("SUPERSTARS", 0) == 0 || up == "LADIES" ||
        up.rfind("HIDDEN", 0) == 0 || up.rfind("EDIT", 0) == 0) {
        return "WWF NO MERCY";
    }
    if (up == "REVENGE") return "WCW/NWO REVENGE";
    if (up == "WM 2000") return "WRESTLEMANIA 2000";
    if (up == "NO MERCY PLUS") return "NO MERCY PLUS";
    if (up == "WORLD TOUR") return "WCW/NWO WORLD TOUR";
    if (up == "VPW 64") return "VPW 64";
    if (up == "VPW 2") return "VPW 2";
    if (up == "WWE 13") return "WWE '13";
    return raw_base;
}

void build_packs_catalog_native(void) {
    g_all_logical_pages.clear();
    g_packs.clear();
    g_rom_pack_pages_n = 0;
    g_custom_pack_pages_n = 0;
    g_pack_pages_n = 0;
    g_pack_ring_active = false;
    g_pack_ring_first = 0;
    g_pack_ring_count = 0;
    g_pages_scoped_to_pack = false;

    if (!jp_have_native()) return;
    g_gl_mode = 3;
    glayout_run_native();
    g_gl_mode = 0;

    // Stably group logical pages by (section, pack_name) so non-consecutive select_pages.json pages
    // sharing an explicit "group" are contiguous, and sections stay cleanly ordered:
    //   0 = Built-in / ROM Games ("SELECT GAME")
    //   1 = Player Custom Groups ("CUSTOM GROUPS")
    //   2 = Mods & Texture Packs ("MODS & PACKS")
    struct Bucket {
        u8 section = 0u;
        bool is_mod = false;
        bool is_favorites = false;
        std::string name;
        std::vector<LogicalPage> pages;
    };
    std::vector<Bucket> buckets;
    for (LogicalPage& lp : g_all_logical_pages) {
        const u8 sec = lp.is_favorites ? 0u : (lp.is_custom_group ? 1u : (lp.is_unlisted ? 2u : 0u));
        const std::string pname = lp.is_favorites ? std::string("FAVORITES")
            : canonical_pack_display_name(lp.base_name, lp.explicit_group, lp.is_unlisted, lp.is_custom_group);
        Bucket* found = nullptr;
        for (Bucket& bk : buckets) {
            if (bk.section == sec && bk.is_favorites == lp.is_favorites && bk.name == pname) { found = &bk; break; }
        }
        if (!found) {
            buckets.push_back(Bucket{ sec, lp.is_unlisted, lp.is_favorites, pname, {} });
            found = &buckets.back();
        }
        found->pages.push_back(std::move(lp));
    }
    std::stable_sort(buckets.begin(), buckets.end(), [](const Bucket& a, const Bucket& b) {
        const int ka = a.is_favorites ? -1 : static_cast<int>(a.section);
        const int kb = b.is_favorites ? -1 : static_cast<int>(b.section);
        return ka < kb;
    });

    g_all_logical_pages.clear();
    for (Bucket& bk : buckets) {
        PackInfo pk;
        pk.name = std::move(bk.name);
        pk.is_mod = bk.is_mod;
        pk.is_favorites = bk.is_favorites;
        pk.section = bk.section;
        pk.first_logical = static_cast<s32>(g_all_logical_pages.size());
        pk.page_count = static_cast<s32>(bk.pages.size());
        s32 wcnt = 0;
        for (LogicalPage& lp : bk.pages) {
            wcnt += static_cast<s32>(lp.ids.size());
            g_all_logical_pages.push_back(std::move(lp));
        }
        pk.wrestler_count = wcnt;
        g_packs.push_back(std::move(pk));
    }

    // Assign Level-0 pagination: each section starts on a fresh 9-slot grid page!
    s32 rom_idx = 0;
    for (auto& pk : g_packs) {
        if (pk.section == 0u) {
            pk.level0_page = rom_idx / 9;
            pk.level0_slot = rom_idx % 9;
            rom_idx++;
        }
    }
    g_rom_pack_pages_n = (rom_idx > 0) ? ((rom_idx + 8) / 9) : 0;

    s32 custom_idx = 0;
    for (auto& pk : g_packs) {
        if (pk.section == 1u) {
            pk.level0_page = g_rom_pack_pages_n + (custom_idx / 9);
            pk.level0_slot = custom_idx % 9;
            custom_idx++;
        }
    }
    g_custom_pack_pages_n = (custom_idx > 0) ? ((custom_idx + 8) / 9) : 0;

    s32 mod_idx = 0;
    for (auto& pk : g_packs) {
        if (pk.section == 2u) {
            pk.level0_page = g_rom_pack_pages_n + g_custom_pack_pages_n + (mod_idx / 9);
            pk.level0_slot = mod_idx % 9;
            mod_idx++;
        }
    }
    const s32 mod_pages = (mod_idx > 0) ? ((mod_idx + 8) / 9) : 0;
    g_pack_pages_n = g_rom_pack_pages_n + g_custom_pack_pages_n + mod_pages;

    // Apply user's persisted Edit Stables layout from <save>.career.json (matching by stable string ID!).
    const auto& saved_stables = native::save_store().stable_pages;
    if (!saved_stables.empty() && !g_all_logical_pages.empty()) {
        std::unordered_set<u16> assigned;
        std::vector<LogicalPage*> phys_pages;
        for (LogicalPage& lp : g_all_logical_pages) {
            if (!lp.is_custom_group && !lp.is_favorites) phys_pages.push_back(&lp);
        }
        std::unordered_map<u16, bool> available_ids;
        for (LogicalPage* lp : phys_pages) {
            for (u16 wid : lp->ids) available_ids[wid] = true;
        }
        std::vector<std::vector<u16>> new_ids(phys_pages.size());
        for (size_t i = 0; i < phys_pages.size(); i++) {
            const LogicalPage* lp = phys_pages[i];
            for (const auto& sp : saved_stables) {
                if (sp.base_name == lp->base_name && sp.part == lp->part) {
                    for (const std::string& sid : sp.wrestlers) {
                        const u16 wid = arcade_wrestlers_id_for_sid(sid);
                        if (wid != 0u && available_ids.count(wid) && assigned.insert(wid).second && new_ids[i].size() < 9u) {
                            new_ids[i].push_back(wid);
                        }
                    }
                    break;
                }
            }
        }
        // Keep any newly-added wrestlers (not in the saved layout) on their default page if space allows.
        for (size_t i = 0; i < phys_pages.size(); i++) {
            for (u16 wid : phys_pages[i]->ids) {
                if (!assigned.count(wid) && new_ids[i].size() < 9u) {
                    assigned.insert(wid);
                    new_ids[i].push_back(wid);
                }
            }
            phys_pages[i]->ids = std::move(new_ids[i]);
        }
        for (PackInfo& pk : g_packs) {
            if (pk.section == 1u || pk.is_favorites) continue;
            s32 wc = 0;
            for (s32 k = 0; k < pk.page_count; k++) {
                const s32 gi = pk.first_logical + k;
                if (gi >= 0 && gi < static_cast<s32>(g_all_logical_pages.size())) {
                    wc += static_cast<s32>(g_all_logical_pages[static_cast<size_t>(gi)].ids.size());
                }
            }
            pk.wrestler_count = wc;
        }
    }
}

void ring_fill_native(s32 shown, s32 g);

bool g_lazy_direct_pack = false;
s32 g_lazy_direct_first = 0;
s32 g_lazy_direct_count = 0;
u8 g_lazy_direct_loaded[MAX_PAGES_CAP]{};

// Ensures a direct-pack slot is seated (used on-demand if the player turns directly to an unseated
// page before the 1-page/frame background drip reaches it).
void ensure_lazy_direct_slot_native(s32 rel) {
    if (!g_lazy_direct_pack || rel < 0 || rel >= g_lazy_direct_count || rel >= MAX_PAGES_CAP) return;
    if (g_lazy_direct_loaded[rel]) return;
    load_logical_page_into_slot_native(rel, g_lazy_direct_first + rel);
    g_lazy_direct_loaded[rel] = 1u;
}

// Round 9 Item 14: Drip-feeds off-screen pages of the active pack at most 1 page/frame so entering
// ANY wrestler group (2..7+ pages) seats only the visible page synchronously (<5ms) instead of
// blocking the main thread for up to 63 off-screen folder wrestlers!
void lazy_pack_pages_step_native() {
    if (!g_lazy_direct_pack || native::roster_sel_in_pack_grid()) return;
    const s32 pn = g_lazy_direct_count;
    if (pn <= 1 || pn > MAX_PAGES_CAP) { g_lazy_direct_pack = false; return; }
    s32 shown = static_cast<s32>(nm::select_shown_page());
    if (shown < 0 || shown >= pn) shown = 0;
    if (!g_lazy_direct_loaded[shown]) {
        ensure_lazy_direct_slot_native(shown);
        return;
    }
    // Load the single nearest unloaded neighbor (shown+1, shown-1, shown+2, shown-2, ...) this frame.
    for (s32 dist = 1; dist < pn; ++dist) {
        const s32 fwd = (shown + dist) % pn;
        if (!g_lazy_direct_loaded[fwd]) {
            ensure_lazy_direct_slot_native(fwd);
            return;
        }
        const s32 bwd = (shown + pn - dist) % pn;
        if (!g_lazy_direct_loaded[bwd]) {
            ensure_lazy_direct_slot_native(bwd);
            return;
        }
    }
    g_lazy_direct_pack = false;
}

// Loads pack `pack_idx` into the visible page table (either directly when it fits, or via a scoped
// ring window strictly bounded to that pack's logical pages). Returns the visible slot showing
// `start_rel_page` within the pack.
s32 activate_pack_window_native(s32 pack_idx, s32 start_rel_page) {
    if (pack_idx < 0 || pack_idx >= static_cast<s32>(g_packs.size())) return 0;
    const PackInfo& pk = g_packs[static_cast<size_t>(pack_idx)];
    if (pk.page_count <= 0) return 0;
    if (start_rel_page < 0 || start_rel_page >= pk.page_count) start_rel_page = 0;

    const auto t0 = std::chrono::steady_clock::now();
    g_lazy_direct_pack = false;
    std::memset(g_lazy_direct_loaded, 0, sizeof(g_lazy_direct_loaded));
    clear_ext_page_names_native();
    for (u32 i = 0; i < static_cast<u32>(MAX_PAGES_CAP) * PAGE_STRIDE; i += 4u) {
        nm::ref<u32>(g_share.pages_tab_addr + i) = 0u;
    }
    if (is_game_ptr(g_share.pages_flags_addr)) {
        for (s32 p = 0; p < MAX_PAGES_CAP; p++) nm::ref<u8>(g_share.pages_flags_addr + static_cast<u32>(p)) = 0u;
    }
    for (s32 j = 0; j < MAX_PAGES_CAP; j++) g_ring_page[j] = -1;

    const bool stg = nm::ref<u32>(g_share.staging_addr) != 0u;
    const s32 max_direct = stg ? RING_W_STAGING : MAX_PAGES_CAP;
    g_sel_active_pack = pack_idx;
    g_pages_scoped_to_pack = true;

    if (pk.page_count <= max_direct) {
        g_ring_on = 0;
        g_pack_ring_active = false;
        g_pack_ring_first = pk.first_logical;
        g_pack_ring_count = pk.page_count;
        // Round 9 Item 14: Seat ONLY the initial visible page synchronously on group click;
        // lazy_pack_pages_step_native() seats remaining pages 1/frame off-click!
        load_logical_page_into_slot_native(start_rel_page, pk.first_logical + start_rel_page);
        g_lazy_direct_loaded[start_rel_page] = 1u;
        g_lazy_direct_first = pk.first_logical;
        g_lazy_direct_count = pk.page_count;
        g_lazy_direct_pack = (pk.page_count > 1);
        nm::ref<u32>(g_share.pages_n_addr) = static_cast<u32>(pk.page_count);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        std::fprintf(stderr, "[roster-perf] activate_pack_window direct pack=%d (%s) pages=%d sync_seated=1 elapsed=%.2fms\n",
                     pack_idx, pk.name.c_str(), pk.page_count, ms);
        return start_rel_page;
    }

    g_ring_w = stg ? RING_W_STAGING : RING_W_ALL;
    g_ring_half = g_ring_w / 2;
    g_ring_total = static_cast<s32>(g_all_logical_pages.size());
    g_pack_ring_active = true;
    g_pack_ring_first = pk.first_logical;
    g_pack_ring_count = pk.page_count;
    g_ring_on = 1;
    g_ring_shown = 0;
    nm::ref<u32>(g_share.pages_n_addr) = static_cast<u32>(g_ring_w);
    // Round 9 Item 14: Seat ONLY visible slot 0 synchronously on click; ring_follow_native()
    // drip-feeds neighbor slots (1, g_ring_w-1, ...) at 1 page/frame!
    const s32 base_g = pk.first_logical + start_rel_page;
    load_logical_page_into_slot_native(0, base_g);
    g_ring_page[0] = base_g;
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    std::fprintf(stderr, "[roster-perf] activate_pack_window ring pack=%d (%s) pages=%d sync_seated=1 elapsed=%.2fms\n",
                 pack_idx, pk.name.c_str(), pk.page_count, ms);
    return 0;
}

// Refills visible slot `shown` immediately and at most 1 off-screen neighbor per call so turning
// a page never freezes the main thread seating 4+ off-screen ring pages at once.
void ring_fill_native(s32 shown, s32 g) {
    if (shown >= 0 && shown < g_ring_w) {
        const s32 k0 = ring_page_for_native(shown, shown, g);
        if (g_ring_page[shown] != k0) {
            ring_get_native(shown, k0);
        }
    }
    for (s32 dist = 1; dist <= g_ring_half; ++dist) {
        const s32 j_fwd = (shown + dist) % g_ring_w;
        const s32 k_fwd = ring_page_for_native(j_fwd, shown, g);
        if (g_ring_page[j_fwd] != k_fwd) {
            ring_get_native(j_fwd, k_fwd);
            break;
        }
        const s32 j_bwd = (shown + g_ring_w - dist) % g_ring_w;
        const s32 k_bwd = ring_page_for_native(j_bwd, shown, g);
        if (g_ring_page[j_bwd] != k_bwd) {
            ring_get_native(j_bwd, k_bwd);
            break;
        }
    }
    g_ring_shown = shown;
}

// Windowed layout for rosters too big for the page table: counts the logical pages and either loads
// them all or keeps a moving window of them in the visible slots.
bool ring_layout_native(void) {
    g_gl_mode = 0;
    clear_ext_page_names_native();
    g_ring_total = glayout_run_native();
    if (!g_ring_total) return false;
    for (u32 i = 0; i < static_cast<u32>(MAX_PAGES_CAP) * PAGE_STRIDE; i += 4u) {
        nm::ref<u32>(g_share.pages_tab_addr + i) = 0u;
    }
    if (is_game_ptr(g_share.pages_flags_addr)) {
        for (s32 p = 0; p < MAX_PAGES_CAP; p++) nm::ref<u8>(g_share.pages_flags_addr + static_cast<u32>(p)) = 0u;
    }
    for (s32 j = 0; j < MAX_PAGES_CAP; j++) g_ring_page[j] = -1;
    const bool stg = nm::ref<u32>(g_share.staging_addr) != 0u;
    g_ring_w = stg ? RING_W_STAGING : RING_W_ALL;
    g_ring_half = g_ring_w / 2;
    if (g_ring_total <= g_ring_w) {
        for (s32 k = 0; k < g_ring_total; k++) ring_get_native(k, k);
        nm::ref<u32>(g_share.pages_n_addr) = static_cast<u32>(g_ring_total);
        g_ring_on = 0;
        return true;
    }
    nm::ref<u32>(g_share.pages_n_addr) = static_cast<u32>(g_ring_w);
    g_ring_on = 1;
    ring_fill_native(0, 0);
    arcade_seat_note_native(5, g_ring_w, g_ring_total, 0);
    return true;
}

// Keeps the window centred as the player moves between select pages.
void ring_follow_native(void) {
    if (!g_ring_on) return;
    const s32 shown = nm::select_shown_page();
    if (shown < 0 || shown >= g_ring_w) return;
    const s32 g = g_ring_page[shown];
    if (g < 0) return;
    // Run every frame so any off-screen ring neighbor slots drip-feed at 1/frame until full.
    ring_fill_native(shown, g);
}

// Default layout: the game's twelve base pages plus the extra page, default flags, and the extension
// wrestlers placed into free boxes.
void default_layout_native(void) {
    clear_ext_page_names_native();
    {
        native::mem_zero_bytes(static_cast<s32>(g_share.pages_tab_addr), static_cast<s32>(static_cast<u32>(MAX_PAGES_CAP) * PAGE_STRIDE));
    }
    for (u32 i = 0; i < static_cast<u32>(N_PAGES_STOCK) * PAGE_STRIDE; i += 4u) {
        nm::ref<u32>(g_share.pages_tab_addr + i) = nm::ref<u32>(g_share.base_tab_addr + i);
    }
    wcw_page_native();
    nm::ref<u32>(g_share.pages_n_addr) = static_cast<u32>(DEF_PAGES);
    default_flags_native();
    nm::ref<u32>(g_share.jp_on_addr) = 0u;
    nm::ref<u32>(g_share.rm_boxes_addr) = 0u;
    place_ext_native();
}

// Chooses and runs a layout (windowed pages file, plain pages file, or default), marks the pages
// built, and logs the QA page dump and removal notes.
void layout_native(void) {
    g_ring_on = 0;
    g_ring_shown = -1;
    ext_total_native();
    const bool stg = nm::ref<u32>(g_share.staging_addr) != 0u;
    if (stg && jp_have_native() && ring_layout_native()) {
        nm::ref<u32>(g_share.jp_on_addr) = 1u;
    } else if (jp_have_native() && json_layout_native()) {
        nm::ref<u32>(g_share.jp_on_addr) = 1u;
        if (g_json_cut) ring_layout_native();
    } else {
        default_layout_native();
    }
    build_packs_catalog_native();
    nm::ref<u32>(g_share.pages_built_addr) = 1u;
    const s32 pn = nm::ref<s32>(g_share.pages_n_addr);
    if (nm::select_shown_page() >= pn) nm::select_shown_page() = 0;
    if (native::roster_removed_qa() & 2) {
        for (s32 p = 0; p < pn; p++) {
            char msg[320];
            s32 len = snprintf(msg, sizeof msg, "qa pages %d:", int(p + 1));
            const u32 pg = page_addr(p);
            const s32 cnt = static_cast<s32>(static_cast<u16>(nm::ref<u16>(pg + PAGE_COUNT)));
            for (s32 i = 0; i < cnt && i < 9; i++) {
                const u16 bid = nm::ref<u16>(pg + 4u * static_cast<u32>(i));
                if (len < static_cast<s32>(sizeof(msg)) - 8) {
                    len += snprintf(msg + len, sizeof(msg) - static_cast<size_t>(len), " @%04X", unsigned(bid));
                }
            }
            arcade_removal_text_native(msg);
        }
    }
    const s32 rn = native::roster_removed_n();
    if (rn > 0 && !g_rm_said_once) {
        const u16 r0 = nm::ref<u16>(g_share.rm_id_addr);
        if (native::roster_stand_in(r0, 0)) {
            g_rm_said_once = true;
            for (s32 k = 0; k < rn && k < RM_MAX; k++) {
                const u16 rid = nm::ref<u16>(g_share.rm_id_addr + 2u * static_cast<u32>(k));
                if (!native::variants_removed_with(rid)) {
                    char msg[240];
                    snprintf(msg, sizeof msg, "variants: @%04X heads no family (variants.c): nothing else goes with him", unsigned(rid));
                    arcade_removal_text_native(msg);
                }
                const u16 st = native::roster_stand_in(rid, 0);
                char msg[240];
                snprintf(msg, sizeof msg, "stand-in: @%04X -> @%04X (the man after him on his select page), wherever something still asks for him",
                         unsigned(rid), unsigned(st));
                arcade_removal_text_native(msg);
            }
        }
    }
}

// Saves the current twelve stock pages as the base table.
void base_keep_native() {
    for (u32 i = 0; i < static_cast<u32>(N_PAGES_STOCK) * PAGE_STRIDE; i += 4u) {
        nm::ref<u32>(g_share.base_tab_addr + i) = nm::ref<u32>(g_share.pages_tab_addr + i);
    }
}

// Copies the saved Benoit records and moveset into the extension Benoit entry when the Big Show module
// has a new version of them.
void benoit_build_native() {
    u32 recs = 0u, moves = 0u;
    const u32 v = native::bigshow_benoit_direct(&recs, &moves);
    if (!v || v == g_benoit_ver_built) return;
    for (s32 c = 0; c < 4; c++) {
        copy_rdram(g_share.ext_rec_addr + static_cast<u32>((static_cast<s32>(g_share.ext_benoit) * 4 + c) * REC_SIZE),
                   recs + static_cast<u32>(c) * REC_SIZE, REC_SIZE);
    }
    copy_rdram(g_share.ext_moves_addr + g_share.ext_benoit * MOVES_SIZE, moves, MOVES_SIZE);
    g_benoit_ver_built = v;
    nm::ref<u32>(g_share.benoit_built_addr) = 1u;
}

// Staged folders: re-seats any select box whose folder wrestler has lost its seat and fixes the box's
// ordinal.
void seats_pages_heal_native(void) {
    const s32 pn = nm::ref<s32>(g_share.pages_n_addr);
    const u32 fn = nm::ref<u32>(g_share.folder_n_addr);
    const u32 seat_ord0 = g_share.ext_ord0 + g_share.ext_all;
    for (s32 p = 0; p < pn && p < MAX_PAGES_CAP; p++) {
        const u32 pg = page_addr(p);
        const u32 cnt = nm::ref<u16>(pg + PAGE_COUNT);
        for (u32 i = 0; i < 9u && i < cnt; i++) {
            const u32 e = pg + 4u * i;
            const u32 id = nm::ref<u16>(e);
            const u32 ord = nm::ref<u16>(e + 2u);
            const u32 s = ord - seat_ord0;
            if (s < fn && nm::ref<s32>(g_share.seat_folder_addr + 4u * s) >= 0 &&
                folder_u16_native(static_cast<s32>(g_share.ext_all + s), RTW_ID) == id) {
                continue;
            }
            if (s >= fn && ord < seat_ord0) continue;
            const s32 t = native::seat_take_native(arcade_wrestler_find_native(id));
            if (t >= 0) nm::ref<u16>(e + 2u) = static_cast<u16>(seat_ord0 + static_cast<u32>(t));
        }
    }
}

// During a match, warns once per slot change when a removed wrestler is in the match (and logs every
// slot for QA).
void rm_match_watch_native() {
    const u16 frames = nm::match_frames();
    if (frames == 0xFFFFu || frames < 30u) {
        if (frames == 0xFFFFu) {
            for (u32 s = 0; s < g_share.nm_slots_cap && s < 32u; s++) g_rm_watch_last[s] = 0u;
        }
        return;
    }
    s32 n = static_cast<s32>(static_cast<u8>(nm::hud_player_count()));
    if (n < 1 || n > static_cast<s32>(g_share.nm_slots_cap)) n = 4;
    const s32 rqa = native::roster_removed_qa();
    for (s32 s = 0; s < n && s < 32; s++) {
        const u16 id = static_cast<u16>(static_cast<u32>(nm::ref<u32>(g_share.nm_slot_wrestler_addr + 4u * static_cast<u32>(s))) & 0xFFFFu);
        if (id == g_rm_watch_last[s]) continue;
        g_rm_watch_last[s] = id;
        if (!id || id >= 0x1000u) continue;
        if (native::roster_id_removed(id)) {
            char msg[160];
            snprintf(msg, sizeof msg, "WARNING: @%04X is removed and is in the match (slot %d)", unsigned(id), int(s + 1));
            arcade_removal_text_native(msg);
        } else if (rqa & 2) {
            char msg[120];
            snprintf(msg, sizeof msg, "qa match slot %d: @%04X", int(s + 1), unsigned(id));
            arcade_removal_text_native(msg);
        }
    }
}

// QA seat test: after 200 frames optionally makes a folder wrestler a title holder and saves, then
// reports which folder holds each title.
void qa_seats_frame_native(void) {
    if (!g_qa_seats_read) {
        g_qa_seats_read = true;
        g_qa_seats_mode = static_cast<s32>(roster_config_u32("qa_seat_save", 0u));
        g_qa_seats_folder = static_cast<s32>(roster_config_u32("qa_seat_folder", 0u));
    }
    if (!native::save_sidecar_read()) return;
    if (!g_qa_seats_mode || g_qa_seats_done || ++g_qa_seats_frames < 200) return;
    g_qa_seats_done = true;
    if (g_qa_seats_mode == 1 && static_cast<u32>(nm::flash_save_image()) != 0u) {
        const s32 o = native::roster_ord_of_folder(g_qa_seats_folder);
        if (o > 0) {
            const nm::view::TitleRecordView title0 = title_record_view(0u);
            title0.holder() = static_cast<u8>(o);
            title0.holder_costume() = 0u;
            native::gameplay_save_write();
        }
    }
    for (s32 t = 0; t < 7; t++) {
        const u32 o = title_record_view(static_cast<u32>(t)).holder();
        arcade_seat_note_native(6, t, native::roster_folder_of_ord(o), static_cast<s32>(o));
    }
}

}  // namespace

// Builds the select pages from the game's page lists and names, keeps them as the base table and runs
// the layout.
void roster_build_pages_native(void) {
    if (!g_shared.load(std::memory_order_acquire)) return;
    native::mem_zero_bytes(static_cast<s32>(g_share.pages_tab_addr), static_cast<s32>(static_cast<u32>(MAX_PAGES_CAP) * PAGE_STRIDE));
    for (s32 p = 0; p < N_PAGES_STOCK; p++) {
        const u32 pg = page_addr(p);
        const u32 list = nm::ref<u32>(PAGE_LISTS + 8u * static_cast<u32>(p));
        native::ui_copy_names_string(static_cast<s32>(pg + PAGE_NAME), nm::ref<s32>(PAGE_LISTS + 8u * static_cast<u32>(p) + 4u));
        s32 i = 0;
        for (; i < 9; i++) {
            const u32 o = nm::ref<u8>(list + static_cast<u32>(i));
            if (!o) break;
            const u32 s = table_struct(static_cast<s32>(o), 0);
            nm::ref<u16>(pg + 4u * static_cast<u32>(i) + 2u) = nm::ref<u16>(s + 2u);
            nm::ref<u16>(pg + 4u * static_cast<u32>(i)) = nm::ref<u16>(s);
        }
        nm::ref<u16>(pg + PAGE_COUNT) = static_cast<u16>(i);
        for (; i < 9; i++) nm::ref<u32>(pg + 4u * static_cast<u32>(i)) = 0u;
    }
    const u32 names = static_cast<u32>(nm::names_file());
    for (u32 i = 0; i < 10u; i++) {
        const u32 n = nm::ref<u16>(nm::addr::roster_page_name_ids + 2u * i);
        native::str_copy(P<u8>(nm::addr::table80069798 + 17u * i), P<u8>(names + static_cast<u16>(nm::ref<u16>(names + 2u * n))));
    }
    base_keep_native();
    layout_native();
}

// Builds the select pages from the save image's twelve pages, keeps them as the base table, runs the
// layout and finishes the save's removal handling.
void roster_pages_from_save_native(void) {
    if (!g_shared.load(std::memory_order_acquire)) return;
    u32 sv = static_cast<u32>(nm::save_image()) + SAVE_PAGES;
    native::mem_zero_bytes(static_cast<s32>(g_share.pages_tab_addr), static_cast<s32>(static_cast<u32>(MAX_PAGES_CAP) * PAGE_STRIDE));
    for (s32 p = 0; p < N_PAGES_STOCK; p++, sv += 0x17u) {
        const u32 pg = page_addr(p);
        native::chs_unpack_text_7bit(P<s8>(pg + PAGE_NAME), sv, 0x10u);
        nm::ref<u16>(pg + PAGE_COUNT) = 0u;
        for (u32 i = 0; i < 9u; i++) {
            const u32 o = nm::ref<u8>(sv + 0xEu + i);
            const u32 e = pg + 4u * i;
            if (o) {
                nm::ref<u16>(e + 2u) = static_cast<u16>(o);
                nm::ref<u16>(e) = static_cast<u16>(roster_ord_to_id(static_cast<s32>(o)));
                nm::ref<u16>(pg + PAGE_COUNT) += 1u;
            } else {
                nm::ref<u32>(e) = 0u;
            }
        }
    }
    base_keep_native();
    layout_native();
    native::save_removal_report();
    native::save_sidecar_loaded();
    native::caw_sidecar_load();                                                // [CAW-EXT S4]
    native::caw_sync_folders(0, false);
}

// 1 when a pages file is in use.
int roster_pages_from_file() {
    return jp_have_native() ? 1 : 0;
}

// In windowed mode, offers every wrestler of every logical page to the Rumble; returns 1 if it did.
int roster_boxes_to_rumble(void) {
    if (!g_ring_on) return 0;
    g_gl_mode = 2;
    glayout_run_native();
    g_gl_mode = 0;
    return 1;
}

// Turns the seat probe on or off (lookups then report folder wrestlers without seating them).
void roster_probe(int on) {
    if (!g_shared.load(std::memory_order_acquire) || !is_game_ptr(g_share.seat_probe_addr)) return;
    nm::ref<u32>(g_share.seat_probe_addr) = on ? 1u : 0u;
}

// Per-frame roster upkeep: advances the seat clock, applies the extension enable mask and media
// setting, rebuilds extension data and re-lays the pages when something changed (including the Big
// Show toggle), and runs the removal watchers.
void roster_frame(uint64_t mask, int media) {
    if (!g_shared.load(std::memory_order_acquire)) return;
    nm::ref<u32>(g_share.seat_tick_addr) += 1u;
    native::files_animate_portraits_frame();
    native::save_sidecar_frame();
    qa_seats_frame_native();
    u64 was = (static_cast<u64>(static_cast<u32>(nm::ref<u32>(g_share.ext_mask_addr))) << 32) |
              static_cast<u64>(static_cast<u32>(nm::ref<u32>(g_share.ext_mask_addr + 4u)));
    nm::ref<u32>(g_share.ext_mask_addr) = static_cast<u32>(mask >> 32);
    nm::ref<u32>(g_share.ext_mask_addr + 4u) = static_cast<u32>(mask);
    nm::ref<u32>(g_share.ext_media_addr) = static_cast<u32>(media);
    const u32 ext_late_n = g_share.ext_all - g_share.ext_late0;
    const u64 ext_mask_all = 0xFull | (((static_cast<u64>(1) << ext_late_n) - 1u) << 6);
    if ((mask & ext_mask_all) && (nm::ref<u32>(g_share.ext_built_addr) != static_cast<u32>(2 | media))) {
        roster_ext_build_all_impl();
    }
    {
        const s32 bs = native::bigshow_is_on() ? 1 : 0;
        if (bs) {
            const u32 b = nm::ref<u32>(g_share.benoit_built_addr);
            benoit_build_native();
            if (nm::ref<u32>(g_share.benoit_built_addr) && !b) was = ~mask;
        }
        if (bs != g_bs_last) {
            if (g_bs_last >= 0) was = ~mask;
            g_bs_last = bs;
        }
    }
    if (was != mask && nm::ref<u32>(g_share.pages_built_addr) != 0u) {
        if (nm::ref<u32>(g_share.jp_on_addr) != 0u) layout_native();
        else place_ext_native();
    }
    if (roster_removed_n() > 0 || (roster_removed_qa() & 2)) rm_match_watch_native();
    if (roster_removed_n() > 0 || roster_removed_qa() > 0 || native::save_vacate_due()) {
        native::save_removal_frame();
    }
}

// Schedules background page-ahead prefetching for the currently visible Superstar Select page
// (and its immediate prev/next neighbor pages, or the highlighted pack's first two pages while
// browsing the Level-0 pack grid). Only notifies the worker when the visible page set changes.
static void select_prefetch_frame_native() {
    uint16_t cur[9]{};
    size_t cur_n = 0;
    uint16_t adj[18]{};
    size_t adj_n = 0;
    u64 sig = 14695981039346656037ull;
    auto mix = [&](u64 v) {
        sig ^= v;
        sig *= 1099511628211ull;
    };

    if (native::roster_sel_in_pack_grid()) {
        const s32 scr = static_cast<s32>(static_cast<u16>(nm::menu_screen()));
        s32 cur_box = 0;
        if (scr == 0x1A || scr == 0x1B) {
            cur_box = menu_screen_view(scr).cursor();
        }
        s32 p_idx = native::roster_sel_pack_at_slot(g_sel_pack_page, cur_box);
        if (p_idx < 0 && !g_packs.empty()) p_idx = 0;
        if (p_idx < 0 || p_idx >= static_cast<s32>(g_packs.size())) return;
        const PackInfo& pk = g_packs[static_cast<size_t>(p_idx)];
        mix(0x5041434Bull);
        mix(static_cast<u64>(p_idx));
        auto push_logical = [&](s32 lp_idx, uint16_t* dst, size_t& cnt, size_t cap) {
            if (lp_idx < 0 || lp_idx >= static_cast<s32>(g_all_logical_pages.size())) return;
            for (u16 wid : g_all_logical_pages[static_cast<size_t>(lp_idx)].ids) {
                const u16 id = static_cast<u16>(wid & 0x0FFFu);
                if (id == 0u || cnt >= cap) continue;
                dst[cnt++] = id;
                mix(id);
            }
        };
        // Highlighted pack's page 0 gets top priority (`cur`); page 0 of immediate neighbor packs
        // on the same Level-0 grid page fills `adj` so moving D-pad + pressing A is instant!
        if (pk.page_count > 0) push_logical(pk.first_logical, cur, cur_n, 9u);
        for (s32 delta : { 1, -1, 3, -3 }) {
            const s32 nb = cur_box + delta;
            if (nb < 0 || nb >= 9) continue;
            const s32 np = native::roster_sel_pack_at_slot(g_sel_pack_page, nb);
            if (np >= 0 && np != p_idx && np < static_cast<s32>(g_packs.size()) && g_packs[static_cast<size_t>(np)].page_count > 0) {
                push_logical(g_packs[static_cast<size_t>(np)].first_logical, adj, adj_n, 18u);
            }
        }
        if (adj_n < 18u && pk.page_count > 1) push_logical(pk.first_logical + 1, adj, adj_n, 18u);
    } else {
        const s32 pn = pages_n_now();
        if (pn <= 0) return;
        s32 shown = static_cast<s32>(nm::select_shown_page());
        if (shown < 0 || shown >= pn) shown = 0;
        const u32 tab = pages_tab_now();
        mix(0x50414745ull);

        auto read_slot_ids = [&](s32 slot, uint16_t* dst, size_t& cnt, size_t cap, s32 priority_box) {
            if (slot < 0 || slot >= pn) return;
            const u32 pg = tab + static_cast<u32>(slot) * PAGE_STRIDE;
            const s32 pcnt = std::min<s32>(9, static_cast<s32>(static_cast<u16>(nm::ref<u16>(pg + PAGE_COUNT))));
            // Mix IDs in stable slot order so moving the cursor within the same page never restarts prefetch.
            for (s32 i = 0; i < pcnt; ++i) {
                const u16 id = static_cast<u16>(nm::ref<u16>(pg + 4u * static_cast<u32>(i)) & 0x0FFFu);
                if (id != 0u) mix(id);
            }
            if (priority_box >= 0 && priority_box < pcnt && cnt < cap) {
                const u16 pid = static_cast<u16>(nm::ref<u16>(pg + 4u * static_cast<u32>(priority_box)) & 0x0FFFu);
                if (pid != 0u) dst[cnt++] = pid;
            }
            for (s32 i = 0; i < pcnt && cnt < cap; ++i) {
                if (i == priority_box) continue;
                const u16 id = static_cast<u16>(nm::ref<u16>(pg + 4u * static_cast<u32>(i)) & 0x0FFFu);
                if (id != 0u) dst[cnt++] = id;
            }
        };

        const s32 scr = static_cast<s32>(static_cast<u16>(nm::menu_screen()));
        const s32 prio_box = (scr == 0x1A || scr == 0x1B) ? static_cast<s32>(menu_screen_view(scr).cursor()) : -1;
        read_slot_ids(shown, cur, cur_n, 9u, prio_box);
        if (pn > 1) {
            const s32 next_p = (shown + 1) % pn;
            read_slot_ids(next_p, adj, adj_n, 18u, -1);
            if (pn > 2) {
                const s32 prev_p = (shown + pn - 1) % pn;
                read_slot_ids(prev_p, adj, adj_n, 18u, -1);
            }
        }
    }

    if ((cur_n > 0u || adj_n > 0u) && sig != g_select_prefetch_last_sig) {
        g_select_prefetch_last_sig = sig;
        arcade_wrestlers_prefetch_select(cur, cur_n, adj, adj_n);
    }
}

// Per-frame menu upkeep: heals staged seats on the pages, follows the page window, and for re-used
// seats clears the menu stats and releases the old photo sprites.
void roster_menus_frame(void) {
    native::caw_frame();                                                       // [CAW-EXT T1]
    native::files_animate_portraits_frame();
    if (!g_shared.load(std::memory_order_acquire)) return;
    if (nm::ref<u32>(g_share.pages_built_addr) == 0u || static_cast<u32>(nm::costume_records()) == 0u) return;
    ext_total_native();
    const bool stg = nm::ref<u32>(g_share.staging_addr) != 0u;
    if (stg) seats_pages_heal_native();
    lazy_pack_pages_step_native();
    ring_follow_native();
    select_prefetch_frame_native();
    if (!stg) return;
    const s32 fn = nm::ref<s32>(g_share.folder_n_addr);
    const u32 seat_ord0 = g_share.ext_ord0 + g_share.ext_all;
    for (s32 s = 0; s < fn; s++) {
        if (nm::ref<u8>(g_share.seat_photo_dirty_addr + static_cast<u32>(s)) == 0u) continue;
        nm::ref<u8>(g_share.seat_photo_dirty_addr + static_cast<u32>(s)) = 0u;
        const u32 stats = static_cast<u32>(nm::superstar_extra_data_block());
        if (is_game_ptr(stats)) {
            for (u32 i = 0; i < 10u; i++) {
                nm::ref<u8>(stats + 10u * (seat_ord0 + static_cast<u32>(s)) + i) = 0u;
            }
        }
        const s32 p = 255 - s;
        const u32 tex = 0x7C00u + static_cast<u32>(p - 128);
        const u32 tlut = 0x7C80u + 2u * static_cast<u32>(p - 128);
        native::ui_release_sprite_file(tex);
        native::ui_release_sprite_file(tlut);
        native::ui_release_sprite_file(tlut + 1u);
    }
}

}  // namespace native

// True once the roster share has been set up.
bool native_roster_is_shared() { return g_shared.load(std::memory_order_acquire); }
// Address of the base (stock) page table.
u32 native_roster_base_tab_addr() { return g_share.base_tab_addr; }
// Address of the "pages built" flag.
u32 native_roster_pages_built_addr() { return g_share.pages_built_addr; }
// Address of the roster module's Big Show toggle.
u32 native_roster_bs_on_addr() { return g_share.bs_on_addr; }

namespace native {
// 1 when there are more wrestler folders than seats.
int roster_staging_direct() {
    if (!g_shared.load(std::memory_order_acquire)) return 0;
    ext_total_native();
    return nm::ref<u32>(g_share.staging_addr) != 0u ? 1 : 0;
}
// Address of the page table currently in use.
uint32_t roster_pages_tab_addr() { return pages_tab_now(); }

// RDRAM address of the Superstar Select page title string for visible slot `slot`.
// When select_pages / mod-grouped pages are active, formats the full mod/group name against the live
// proportional menu font (0x8230) so long mod titles cut off as late as possible with "...".
int32_t roster_select_page_name_addr(int32_t slot) {
    if (native::roster_sel_in_pack_grid()) {
        const s32 pp = (slot >= 0 && slot < g_pack_pages_n) ? slot : g_sel_pack_page;
        char buf[SELECT_PAGE_NAME_STRIDE]{};
        if (pp < g_rom_pack_pages_n) {
            if (g_rom_pack_pages_n > 1) snprintf(buf, sizeof(buf), "SELECT GAME %d", pp + 1);
            else snprintf(buf, sizeof(buf), "SELECT GAME");
        } else if (pp < g_rom_pack_pages_n + g_custom_pack_pages_n) {
            const s32 cp = pp - g_rom_pack_pages_n;
            if (g_custom_pack_pages_n > 1) snprintf(buf, sizeof(buf), "CUSTOM GROUPS %d", cp + 1);
            else snprintf(buf, sizeof(buf), "CUSTOM GROUPS");
        } else {
            const s32 mp = pp - g_rom_pack_pages_n - g_custom_pack_pages_n;
            const s32 mod_pages = g_pack_pages_n - g_rom_pack_pages_n - g_custom_pack_pages_n;
            if (mod_pages > 1) snprintf(buf, sizeof(buf), "MODS & PACKS %d", mp + 1);
            else snprintf(buf, sizeof(buf), "MODS & PACKS");
        }
        const u32 dst = SELECT_PAGE_NAME_RDRAM + static_cast<u32>(pp & 31) * SELECT_PAGE_NAME_STRIDE;
        for (u32 i = 0; i < SELECT_PAGE_NAME_STRIDE; i++) {
            nm::ref<u8>(dst + i) = static_cast<u8>(buf[i]);
            if (buf[i] == '\0') break;
        }
        return static_cast<s32>(dst);
    }
    const u32 tab_name = pages_tab_now() + PAGE_NAME;
    const s32 fallback = static_cast<s32>((slot * static_cast<s32>(PAGE_STRIDE)) + static_cast<s32>(tab_name));
    if (!g_shared.load(std::memory_order_acquire)) return fallback;
    if (slot < 0 || slot >= MAX_PAGES_CAP) return fallback;
    if (nm::ref<u32>(g_share.jp_on_addr) == 0u) return fallback;
    if (!g_slot_has_ext_name[slot] || g_slot_base_name[slot].empty()) return fallback;
    char buf[SELECT_PAGE_NAME_STRIDE]{};
    format_page_name_px_native(buf, sizeof(buf), g_slot_base_name[slot], g_slot_part[slot], SELECT_PAGE_NAME_MAX_PX);
    const u32 dst = SELECT_PAGE_NAME_RDRAM + static_cast<u32>(slot) * SELECT_PAGE_NAME_STRIDE;
    for (u32 i = 0; i < SELECT_PAGE_NAME_STRIDE; i++) {
        nm::ref<u8>(dst + i) = static_cast<u8>(buf[i]);
        if (buf[i] == '\0') break;
    }
    return static_cast<s32>(dst);
}
void roster_ext_builtin_range(int32_t& ord0, int32_t& ord_end) {
    if (!g_shared.load(std::memory_order_acquire)) { ord0 = ord_end = 0; return; }
    ord0 = static_cast<int32_t>(g_share.ext_ord0);
    ord_end = static_cast<int32_t>(g_share.ext_ord0 + g_share.ext_all);
}
void roster_clear_stock_moves_list(int32_t ord) {
    if (!g_shared.load(std::memory_order_acquire)) return;
    s32 sk = -1;
    const s32 k = ext_index_native(ord);
    if (k == static_cast<s32>(g_share.ext_benoit)) {
        sk = stock_index_native(static_cast<s32>(ORD_BENOIT));
    } else if (k >= 0 && k < static_cast<s32>(g_share.ext_all)) {
        sk = stock_ext_row_native(k);
    } else if (ord == static_cast<s32>(ORD_BENOIT) && nm::ref<u32>(g_share.bs_on_addr) != 0u) {
        sk = stock_big_row_native();
    } else if (ord > 0 && ord < 0x54) {
        sk = stock_index_native(ord);
    }
    if (sk >= 0 && is_game_ptr(g_share.stock_list_addr)) {
        nm::ref<u8>(g_share.stock_list_addr + static_cast<u32>(sk)) = 0u;
    }
}

// ---- Native 2-level Game/Pack -> Wrestler Select on Superstar Select (Screens 26/27) ----
bool roster_sel_packs_enabled() {
    if (g_pack_select_opt.load(std::memory_order_acquire) == 0) return false;
    if (g_packs.size() <= 1u) return false;
    if (native::ovl_menu_context() == 0xC) return false;
    const s32 st = nm::select_state();
    if (st == 1 || st == 0x80 || st == 0x83) return false;
    return true;
}

void restore_flat_layout_native(void) {
    g_pack_ring_active = false;
    g_pack_ring_first = 0;
    g_pack_ring_count = 0;
    g_pages_scoped_to_pack = false;
    g_sel_level = 1;
    if (!g_shared.load(std::memory_order_acquire) || g_all_logical_pages.empty()) return;

    clear_ext_page_names_native();
    for (u32 i = 0; i < static_cast<u32>(MAX_PAGES_CAP) * PAGE_STRIDE; i += 4u) {
        nm::ref<u32>(g_share.pages_tab_addr + i) = 0u;
    }
    if (is_game_ptr(g_share.pages_flags_addr)) {
        for (s32 p = 0; p < MAX_PAGES_CAP; p++) nm::ref<u8>(g_share.pages_flags_addr + static_cast<u32>(p)) = 0u;
    }
    for (s32 j = 0; j < MAX_PAGES_CAP; j++) g_ring_page[j] = -1;

    const bool stg = nm::ref<u32>(g_share.staging_addr) != 0u;
    const s32 total = static_cast<s32>(g_all_logical_pages.size());
    g_ring_total = total;
    g_ring_w = stg ? RING_W_STAGING : RING_W_ALL;
    g_ring_half = g_ring_w / 2;
    if (total <= g_ring_w) {
        for (s32 k = 0; k < total; ++k) load_logical_page_into_slot_native(k, k);
        nm::ref<u32>(g_share.pages_n_addr) = static_cast<u32>(total);
        g_ring_on = 0;
    } else {
        nm::ref<u32>(g_share.pages_n_addr) = static_cast<u32>(g_ring_w);
        g_ring_on = 1;
        ring_fill_native(0, 0);
    }
    nm::select_shown_page() = 0;
    nm::ref<s32>(nm::addr::current_roster_page_ptr) = static_cast<s32>(pages_tab_now());
}

void roster_set_pack_select(int on) {
    const int nv = on ? 1 : 0;
    g_pack_select_opt.store(nv, std::memory_order_release);
    if (!nv) {
        if (g_shared.load(std::memory_order_acquire) && nm::ref<u32>(g_share.pages_built_addr) != 0u) {
            restore_flat_layout_native();
        } else {
            g_pack_ring_active = false;
            g_pages_scoped_to_pack = false;
            g_sel_level = 1;
        }
    }
}

void roster_rebuild_packs() {
    nm::custom_groups::reload();
    if (!g_shared.load(std::memory_order_acquire) || nm::ref<u32>(g_share.pages_built_addr) == 0u) return;
    layout_native();
    g_sel_active_pack = 0;
    g_sel_pack_page = 0;
    g_sel_level = roster_sel_packs_enabled() ? 0 : 1;
}

void roster_picker_catalog(std::vector<std::string>& out_packs,
                           std::vector<RosterPickerEntry>& out_entries) {
    out_packs.clear();
    out_entries.clear();
    if (g_packs.empty() && g_shared.load(std::memory_order_acquire) && jp_have_native()) {
        build_packs_catalog_native();
    }
    std::unordered_map<int, std::string> names_by_id;
    arcade_wrestlers_each_name([&](const std::string& nm_str, int id) {
        if (id <= 0 || nm_str.empty()) return;
        auto it = names_by_id.find(id);
        if (it == names_by_id.end() || nm_str.size() > it->second.size()) {
            names_by_id[id] = nm_str;
        }
    });
    std::unordered_set<u16> seen_ids;
    for (const PackInfo& pk : g_packs) {
        if (pk.section == 1u || pk.is_favorites) continue;  // skip Favorites & Custom Groups; pick from real Games & Mods
        bool pack_added = false;
        for (s32 rel = 0; rel < pk.page_count; ++rel) {
            const s32 lk = pk.first_logical + rel;
            if (lk < 0 || lk >= static_cast<s32>(g_all_logical_pages.size())) continue;
            for (u16 wid : g_all_logical_pages[static_cast<size_t>(lk)].ids) {
                if (wid == 0u || !seen_ids.insert(wid).second) continue;
                // Check arcade_wrestler_find_native first so known folder wrestlers are verified
                // in O(1) without calling core_superstar_exists (which seats each wrestler into RDRAM
                // and causes 600+ seat-18 thrashes / multi-minute freezes when opening Roster Groups).
                if (arcade_wrestler_find_native(static_cast<u32>(wid & 0x7FFFu)) < 0) {
                    if (native::core_superstar_exists(static_cast<s32>(wid)) == 0) continue;
                    const s32 nm_ptr = native::menu_superstar_name(static_cast<s32>(wid), 0);
                    if (native::str_length(nm_ptr) == 0) continue;
                }
                std::string sid = arcade_wrestlers_sid_for_id(wid);
                if (sid.empty()) continue;
                for (char& c : sid) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                std::string dname;
                auto nit = names_by_id.find(static_cast<int>(wid));
                if (nit != names_by_id.end() && !nit->second.empty()) {
                    dname = nit->second;
                } else {
                    dname = native::universe_wrestler_display_name(sid);
                }
                if (!pack_added) {
                    out_packs.push_back(pk.name);
                    pack_added = true;
                }
                out_entries.push_back(RosterPickerEntry{ wid, std::move(sid), std::move(dname), pk.name });
            }
        }
    }
}

std::vector<CareerRosterGroup> roster_career_groups() {
    std::vector<CareerRosterGroup> out;
    nm::custom_groups::ensure_loaded();
    if (g_packs.empty() && g_shared.load(std::memory_order_acquire) && jp_have_native()) {
        build_packs_catalog_native();
    }
    auto to_low = [](std::string s) {
        for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return s;
    };
    if (!g_packs.empty()) {
        for (const PackInfo& pk : g_packs) {
            CareerRosterGroup g;
            g.name = pk.name;
            g.section = pk.section;
            std::unordered_set<std::string> seen;
            for (s32 rel = 0; rel < pk.page_count; ++rel) {
                const s32 lk = pk.first_logical + rel;
                if (lk < 0 || lk >= static_cast<s32>(g_all_logical_pages.size())) continue;
                for (u16 wid : g_all_logical_pages[static_cast<size_t>(lk)].ids) {
                    if (wid == 0u) continue;
                    // Skip empty / uncreated CAW slots (0x0A01..0x0A12) and non-existent stock IDs.
                    // Check arcade_wrestler_find_native first so known folder wrestlers are verified
                    // in O(1) without calling core_superstar_exists (which seats each wrestler into RDRAM).
                    if (arcade_wrestler_find_native(static_cast<u32>(wid & 0x7FFFu)) < 0) {
                        if (native::core_superstar_exists(static_cast<s32>(wid)) == 0) continue;
                        const s32 nm_ptr = native::menu_superstar_name(static_cast<s32>(wid), 0);
                        if (native::str_length(nm_ptr) == 0) continue;
                    }
                    // Exclude non-wrestler support classes (valets, managers, announcers, referees, officials) from default career groups.
                    const int cls = native::roster_class(wid);
                    if (cls >= 3 && cls <= 7) continue;
                    std::string sid = to_low(arcade_wrestlers_sid_for_id(wid));
                    if (sid.empty() || !seen.insert(sid).second) continue;
                    g.sids.push_back(std::move(sid));
                }
            }
            if (!g.sids.empty()) out.push_back(std::move(g));
        }
        return out;
    }

    // Fallback when select pages have not been built yet: group live wrestlers by source game + custom groups.
    std::unordered_map<std::string, size_t> idx_by_name;
    arcade_wrestlers_each_id([&](const std::string& raw_sid, int id) {
        if (raw_sid.empty() || id <= 0) return;
        if (arcade_wrestler_find_native(static_cast<u32>(id & 0x7FFF)) < 0) {
            if (native::core_superstar_exists(static_cast<s32>(id)) == 0) return;
            const s32 nm_ptr = native::menu_superstar_name(static_cast<s32>(id), 0);
            if (native::str_length(nm_ptr) == 0) return;
        }
        const int cls = native::roster_class(static_cast<uint16_t>(id));
        if (cls >= 3 && cls <= 7) return;
        std::string person, s_out, game;
        arcade_wrestlers_identity(static_cast<uint32_t>(id), person, s_out, game);
        std::string gname = game.empty() ? "WWF NO MERCY" : sanitize_page_group_name_native(game.c_str());
        std::string up = gname;
        for (char& c : up) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        if (up.find("NO MERCY") != std::string::npos && up.find("PLUS") == std::string::npos) gname = "WWF NO MERCY";
        else if (up.find("REVENGE") != std::string::npos) gname = "WCW/NWO REVENGE";
        else if (up.find("2000") != std::string::npos || up.find("WM2") != std::string::npos) gname = "WRESTLEMANIA 2000";
        else if (up.find("VPW 2") != std::string::npos || up.find("VPW2") != std::string::npos) gname = "VPW 2";
        else if (up.find("VPW 64") != std::string::npos || up.find("VPW64") != std::string::npos) gname = "VPW 64";
        else if (up.find("WORLD TOUR") != std::string::npos) gname = "WCW/NWO WORLD TOUR";
        const std::string sid = to_low(raw_sid);
        auto it = idx_by_name.find(gname);
        if (it == idx_by_name.end()) {
            idx_by_name[gname] = out.size();
            const bool is_builtin = (gname == "WWF NO MERCY" || gname == "WRESTLEMANIA 2000" ||
                                     gname == "WCW/NWO REVENGE" || gname == "WCW/NWO WORLD TOUR" ||
                                     gname == "VPW 64" || gname == "VPW 2" || gname == "NO MERCY PLUS");
            out.push_back(CareerRosterGroup{ gname, is_builtin ? uint8_t(0) : uint8_t(2), { sid } });
        } else {
            auto& v = out[it->second].sids;
            if (std::find(v.begin(), v.end(), sid) == v.end()) v.push_back(sid);
        }
    });
    {
        const auto fav_sids = nm::custom_groups::favorite_sids();
        if (!fav_sids.empty()) {
            CareerRosterGroup fg;
            fg.name = "FAVORITES";
            fg.section = 1u;
            for (const auto& s : fav_sids) {
                const std::string low = to_low(s);
                if (arcade_wrestlers_id_for_sid(low) != 0) fg.sids.push_back(low);
            }
            if (!fg.sids.empty()) out.push_back(std::move(fg));
        }
    }
    for (const auto& cg : nm::custom_groups::list()) {
        CareerRosterGroup g;
        g.name = cg.name;
        g.section = 1u;
        for (const auto& s : cg.wrestlers) {
            const std::string low = to_low(s);
            if (arcade_wrestlers_id_for_sid(low) != 0) g.sids.push_back(low);
        }
        if (!g.sids.empty()) out.push_back(std::move(g));
    }
    return out;
}

bool roster_sel_in_pack_grid() {
    return roster_sel_packs_enabled() && g_sel_level == 0;
}

bool roster_sel_in_pack_wrestlers() {
    return roster_sel_packs_enabled() && g_sel_level == 1;
}

bool roster_select_has_multiple_pages() {
    if (roster_sel_in_pack_grid()) {
        return g_pack_pages_n > 1;
    }
    if (native::ovl_menu_context() == 0xC) {
        return true; // Edit 1 / Edit 2 CAW pages
    }
    return pages_n_now() > 1;
}

int32_t roster_sel_pack_count() {
    return static_cast<int32_t>(g_packs.size());
}

int32_t roster_sel_pack_page_count() {
    return g_pack_pages_n;
}

int32_t roster_sel_pack_page_now() {
    return g_sel_pack_page;
}

int32_t roster_sel_pack_at_slot(int32_t pack_page, int32_t slot) {
    if (slot < 0 || slot >= 9) return -1;
    for (s32 i = 0; i < static_cast<s32>(g_packs.size()); ++i) {
        if (g_packs[static_cast<size_t>(i)].level0_page == pack_page &&
            g_packs[static_cast<size_t>(i)].level0_slot == slot) {
            return i;
        }
    }
    return -1;
}

int32_t roster_sel_enter_pack(int32_t pack_idx) {
    if (pack_idx < 0 || pack_idx >= static_cast<s32>(g_packs.size())) pack_idx = 0;
    const s32 shown_slot = activate_pack_window_native(pack_idx, 0);
    g_sel_level = 1;
    nm::select_shown_page() = static_cast<s16>(shown_slot);
    nm::select_cursor() = 0;
    nm::ref<s32>(nm::addr::current_roster_page_ptr) =
        static_cast<s32>((shown_slot * static_cast<s32>(PAGE_STRIDE)) + static_cast<s32>(pages_tab_now()));

    const s32 cur_screen = nm::menu_screen();
    const s32 target_screen = (cur_screen == 0x1A) ? 0x1B : 0x1A;
    nm::select_slide_speed() = 0;
    nm::select_half_sliding() = 1;
    nm::select_slide_offset() = 0x60;
    const nm::view::MenuScreenView target_rec = menu_screen_view(target_screen);
    const nm::view::MenuScreenView cur_rec = menu_screen_view(cur_screen);
    target_rec.x_offset() = 0;
    cur_rec.x_offset() = nm::select_slide_offset();
    // QA-13: Superstar Select halves animate via select_slide_offset (not ease_value). Clearing
    // ease_value/ease_step and snapping row alpha eliminates the ~0.9s empty-room preview pause
    // in both Classic and Enhanced renderers!
    target_rec.ease_step() = 0;
    target_rec.ease_value() = 0;
    cur_rec.ease_step() = 0;
    cur_rec.ease_value() = 0;
    {
        const u32 rows_a = static_cast<P<void>>(target_rec.rows()).a;
        if (is_game_ptr(rows_a)) {
            const nm::view::MenuRowView tr(rows_a);
            for (s32 ri = 0; ri < 12; ++ri) {
                tr[ri].alpha() = 0xFFu;
            }
        }
    }
    *(P<s32>)nm::addr::menu_loop_flag = 5;
    nm::screen_changed() = 1;
    nm::actor_mode_3() = -1;
    nm::actor_mode_2() = -1;
    nm::actor_mode_1() = -1;
    nm::actor_modes() = -1;
    native::awa_position_select_halves(1);
    return target_screen;
}

int32_t roster_sel_exit_to_pack_grid() {
    g_sel_level = 0;
    s32 p_page = 0;
    s32 p_slot = 0;
    if (g_sel_active_pack >= 0 && g_sel_active_pack < static_cast<s32>(g_packs.size())) {
        p_page = g_packs[static_cast<size_t>(g_sel_active_pack)].level0_page;
        p_slot = g_packs[static_cast<size_t>(g_sel_active_pack)].level0_slot;
    }
    g_sel_pack_page = p_page;
    nm::select_shown_page() = static_cast<s16>(p_page);
    nm::select_cursor() = static_cast<s16>(p_slot);

    const s32 cur_screen = nm::menu_screen();
    const s32 target_screen = (cur_screen == 0x1A) ? 0x1B : 0x1A;
    nm::select_slide_speed() = 0;
    nm::select_half_sliding() = 1;
    nm::select_slide_offset() = -0x60;
    const nm::view::MenuScreenView target_rec = menu_screen_view(target_screen);
    const nm::view::MenuScreenView cur_rec = menu_screen_view(cur_screen);
    target_rec.x_offset() = 0;
    cur_rec.x_offset() = nm::select_slide_offset();
    target_rec.ease_step() = 0;
    target_rec.ease_value() = 0;
    cur_rec.ease_step() = 0;
    cur_rec.ease_value() = 0;
    nm::screen_changed() = 1;
    nm::actor_mode_3() = -1;
    nm::actor_mode_2() = -1;
    nm::actor_mode_1() = -1;
    nm::actor_modes() = -1;
    nm::menu_sound() = 0x403;
    native::awa_position_select_halves(1);
    return target_screen;
}

int32_t roster_sel_reset_to_pack_grid_for_next_pick(int32_t suggested_screen) {
    if (!roster_sel_packs_enabled()) return suggested_screen;
    g_sel_level = 0;
    s32 p_page = 0;
    s32 p_slot = 0;
    if (g_sel_active_pack >= 0 && g_sel_active_pack < static_cast<s32>(g_packs.size())) {
        p_page = g_packs[static_cast<size_t>(g_sel_active_pack)].level0_page;
        p_slot = g_packs[static_cast<size_t>(g_sel_active_pack)].level0_slot;
    }
    g_sel_pack_page = p_page;
    nm::select_shown_page() = static_cast<s16>(p_page);
    nm::select_cursor() = static_cast<s16>(p_slot);
    nm::actor_mode_3() = -1;
    nm::actor_mode_2() = -1;
    nm::actor_mode_1() = -1;
    nm::actor_modes() = -1;
    const s32 cur_screen = nm::menu_screen();
    s32 target = suggested_screen;
    if (target == cur_screen) {
        target = (cur_screen == 0x1A) ? 0x1B : 0x1A;
    }
    nm::select_half_sliding() = 0;
    nm::screen_changed() = 1;
    return target;
}

void roster_sel_prepare_for_wrestler(int32_t superstar_id) {
    if (!roster_sel_packs_enabled()) return;
    const u16 want = static_cast<u16>(superstar_id);
    for (s32 pi = 0; pi < static_cast<s32>(g_packs.size()); ++pi) {
        const PackInfo& pk = g_packs[static_cast<size_t>(pi)];
        for (s32 rel = 0; rel < pk.page_count; ++rel) {
            const s32 lk = pk.first_logical + rel;
            if (lk < 0 || lk >= static_cast<s32>(g_all_logical_pages.size())) continue;
            for (u16 wid : g_all_logical_pages[static_cast<size_t>(lk)].ids) {
                if (wid == want) {
                    const s32 shown_slot = activate_pack_window_native(pi, rel);
                    g_sel_level = 1;
                    nm::select_shown_page() = static_cast<s16>(shown_slot);
                    nm::ref<s32>(nm::addr::current_roster_page_ptr) =
                        static_cast<s32>((shown_slot * static_cast<s32>(PAGE_STRIDE)) + static_cast<s32>(pages_tab_now()));
                    return;
                }
            }
        }
    }
}

bool roster_sel_pack_info(int32_t pack_idx, std::string& out_name, bool& out_is_mod, int32_t& out_wrestler_count) {
    if (pack_idx < 0 || pack_idx >= static_cast<s32>(g_packs.size())) return false;
    const PackInfo& pk = g_packs[static_cast<size_t>(pack_idx)];
    out_name = pk.name;
    out_is_mod = pk.is_mod;
    out_wrestler_count = pk.wrestler_count;
    return true;
}

int32_t roster_sel_pack_name_rdram(int32_t pack_idx) {
    char buf[64]{};
    if (pack_idx >= 0 && pack_idx < static_cast<s32>(g_packs.size())) {
        const std::string& raw = g_packs[static_cast<size_t>(pack_idx)].name;
        size_t o = 0;
        for (char c : raw) {
            if (o + 1 >= sizeof(buf)) break;
            buf[o++] = (c == '_') ? ' ' : static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        }
        buf[o] = '\0';
    }
    for (u32 i = 0; i < sizeof(buf); ++i) {
        nm::ref<u8>(SELECT_PACK_NAME_RDRAM + i) = static_cast<u8>(buf[i]);
        if (buf[i] == '\0') break;
    }
    return static_cast<s32>(SELECT_PACK_NAME_RDRAM);
}

int32_t roster_sel_pack_count_rdram(int32_t pack_idx) {
    char buf[32]{};
    if (pack_idx >= 0 && pack_idx < static_cast<s32>(g_packs.size())) {
        const s32 cnt = g_packs[static_cast<size_t>(pack_idx)].wrestler_count;
        snprintf(buf, sizeof(buf), "%d WRESTLERS", cnt);
    }
    for (u32 i = 0; i < sizeof(buf); ++i) {
        nm::ref<u8>(SELECT_PACK_COUNT_RDRAM + i) = static_cast<u8>(buf[i]);
        if (buf[i] == '\0') break;
    }
    return static_cast<s32>(SELECT_PACK_COUNT_RDRAM);
}

int32_t roster_sel_fav_prompt_rdram(bool is_fav) {
    const char* txt = is_fav ? "* Z: FAVORITED" : "Z: FAVORITE";
    for (u32 i = 0; i < 31u; ++i) {
        nm::ref<u8>(SELECT_PACK_COUNT_RDRAM + i) = static_cast<u8>(txt[i]);
        if (txt[i] == '\0') break;
    }
    nm::ref<u8>(SELECT_PACK_COUNT_RDRAM + 31u) = 0u;
    return static_cast<s32>(SELECT_PACK_COUNT_RDRAM);
}

bool roster_sel_toggle_favorite(uint16_t raw_id, int32_t* next_screen_out) {
    const u16 wid = static_cast<u16>(raw_id & 0x0FFFu);
    if (wid == 0u) return false;
    const bool now_fav = nm::custom_groups::toggle_favorite_id(wid);
    if (!g_shared.load(std::memory_order_acquire) || nm::ref<u32>(g_share.pages_built_addr) == 0u) {
        return now_fav;
    }
    if (roster_sel_packs_enabled() && g_sel_level == 1 &&
        g_sel_active_pack >= 0 && g_sel_active_pack < static_cast<s32>(g_packs.size())) {
        const PackInfo old_pk = g_packs[static_cast<size_t>(g_sel_active_pack)];
        const s32 old_shown = nm::select_shown_page();
        const s32 old_rel = (g_ring_on && old_shown >= 0 && old_shown < MAX_PAGES_CAP && g_ring_page[old_shown] >= old_pk.first_logical)
            ? (g_ring_page[old_shown] - old_pk.first_logical)
            : std::clamp(old_shown, 0, std::max(0, old_pk.page_count - 1));
        const s32 old_first = old_pk.first_logical;

        build_packs_catalog_native();

        s32 new_pi = -1;
        for (s32 i = 0; i < static_cast<s32>(g_packs.size()); ++i) {
            if (g_packs[static_cast<size_t>(i)].name == old_pk.name &&
                g_packs[static_cast<size_t>(i)].is_favorites == old_pk.is_favorites) {
                new_pi = i;
                break;
            }
        }
        if (new_pi < 0) {
            // The player was inside FAVORITES and just unfavorited the last wrestler.
            const s32 exit_scr = roster_sel_exit_to_pack_grid();
            if (next_screen_out) *next_screen_out = exit_scr;
        } else if (old_pk.is_favorites) {
            const PackInfo& npk = g_packs[static_cast<size_t>(new_pi)];
            const s32 target_rel = std::clamp(old_rel, 0, std::max(0, npk.page_count - 1));
            const s32 shown_slot = activate_pack_window_native(new_pi, target_rel);
            nm::select_shown_page() = static_cast<s16>(shown_slot);
            nm::ref<s32>(nm::addr::current_roster_page_ptr) =
                static_cast<s32>((shown_slot * static_cast<s32>(PAGE_STRIDE)) + static_cast<s32>(pages_tab_now()));
            const u32 pg = page_addr(shown_slot);
            const s32 cnt = static_cast<s32>(static_cast<u16>(nm::ref<u16>(pg + PAGE_COUNT)));
            if (cnt > 0 && nm::select_cursor() >= cnt && nm::select_cursor() < 9) {
                nm::select_cursor() = static_cast<s16>(cnt - 1);
            }
            nm::actor_modes() = -1;
            nm::actor_mode_1() = -1;
        } else {
            // Normal pack: just shift pack indices in-place without reloading visible slots!
            const PackInfo& npk = g_packs[static_cast<size_t>(new_pi)];
            const s32 delta = npk.first_logical - old_first;
            g_sel_active_pack = new_pi;
            g_pack_ring_first = npk.first_logical;
            g_pack_ring_count = npk.page_count;
            if (g_ring_on) {
                g_ring_total = static_cast<s32>(g_all_logical_pages.size());
                g_pack_ring_active = true;
                for (s32 j = 0; j < MAX_PAGES_CAP; ++j) {
                    if (g_ring_page[j] >= 0) g_ring_page[j] += delta;
                }
            }
        }
    }
    return now_fav;
}
}  // namespace native
