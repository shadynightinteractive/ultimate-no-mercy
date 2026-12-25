// native_menus.cpp: the menu system's native overrides (menus, docs/MENUS.md sections 2.5 and 7).
//
// The functions the menu system takes over, each at its converted function's extern "C" entry (tools/lift/
// native_overrides.json, native_overrides.py apply). A stock row, and a stock page, are handed to the converted original,
// game::orig::<name>, unchanged: the game's own behaviour, the proved conversion. The menu system's own pages, kinds and
// pictures (arcade_menus.cpp, from menus\menus.json) are run here:
//   build_menu_rows (func_801067B4)          Multi Play's rows of ours: its page's definitions, the game's seven then ours,
//                                            in the mod's block (the game's page table entry pointed at them), before the
//                                            game builds every page's rows from that table.
//   init_exhibition_page (func_8012D720)     a MATCH page of ours: its rows' labels on the screen's first rows, the rest
//                                            hidden; a stock page with rows of ours after the game's (Arcade's Versus).
//   set_match_type_from_row (func_8012D918)  a match type of ours: its kind's set-up bits and count.
//   confirm_menu_item (func_80110C20)        a setting row: A / Start give its next value, L / R nothing (it has nothing to
//                                            confirm), B the game's; a match type of ours: the mode asked for (the mailbox),
//                                            then the game's own confirm; Multi Play's rows of ours: the page asked for.
//   confirm_match_setup_item (func_80110788) the L / R tabs: the game's (its set_match_type_from_row call is ours above).
//   move_menu_cursor (func_8010BE34)         LEFT / RIGHT on a setting row: its value; on a page of ours a column has no
//                                            row beside it.
//   draw_menu_row (func_80106B14)            a picture label of ours: the game's picture-row drawing, natively, with the
//                                            file and variant from the menu system's own table.
// Nothing of the game's is lent: our rows have labels of their own (0x8531 on), the game's tables stay as the ROM has them.
// Each override counts that it was reached (the QA state's nat_menus / nat_calls).
#include <cstdio>
#include <cstring>
#include <span>
#include <string>
#include <vector>
#include "lifted_overrides.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "native_hiac.h"
#include "nm_globals.h"
#include "nm_views.h"
#include "native_direct_call.h"
#include "lift_mem.h"
#include "librecomp/game.hpp"
#include "../arcade_menus.h"
#include "native_belts.h"
#include "native_slots.h"
#include "native_title.h"
#include "nm_career_ui.h"
#include "nm_vfile_ranges.h"
#include "native_logic_menus.h"
#include "native_story_rt.h"
#include "nm_groups_ui.h"

namespace {
using menus::Kind;
using menus::Page;
using menus::Request;

// ---- the game's memory ---------------------------------------------------------------------------------------------
constexpr u32 PAGE_TABLE = nm::addr::menu_screen_row_definitions;           // { defs, u8 count } a screen
constexpr u32 PICTURE_TABLE = nm::addr::menu_row_picture_table;             // { u16 file, u16 variant } a picture label (0x8500 .. 0x8530)
constexpr u32 VARIANT_QUADS = nm::addr::variant_quads;                      // a picture variant's quads
constexpr u32 KIND_TABLE = nm::addr::exhibition_match_type_labels, ROW_LISTS = nm::addr::exhibition_rows_context_0;
constexpr s16 MATCH_SCREEN = static_cast<s16>(nm::consts::MenuScreenId::kMatchType);
constexpr u32 SCREEN_SIZE = 0x138u;
constexpr u32 MATCH_RECORD = nm::addr::menu_records + static_cast<u32>(MATCH_SCREEN) * SCREEN_SIZE;
constexpr u32 ROW = nm::consts::RecordSize::kMenuRow, DEF = 0x16u;
constexpr int MATCH_ROWS = static_cast<int>(nm::consts::kMatchTypePageLastRow);
constexpr u32 MATCH_DEFS = nm::addr::match_defs;                            // the ROM's: seventeen rows
constexpr u32 MULTI_PLAY_DEFS = nm::addr::multi_play_mode_defs;             // the ROM's: seven rows
constexpr int MULTI_PLAY_STOCK = 7, MULTI_PLAY_LADDER = 5;
constexpr u32 SINGLE_PLAY_SCREEN = 3u;                                       // Single Play (Championship / Survival / Career Mode / Custom Stories)
constexpr u16 LABEL_CAREER = 0x85FEu;                                        // dedicated custom label ID for Career Mode row
constexpr u16 FILE_LABEL_CAREER = static_cast<u16>(nm::vfile::kMenuLabelCareer);
constexpr u16 LABEL_CUSTOM_STORIES = 0x85FCu;                                // dedicated custom label ID for Custom Stories row
constexpr u16 FILE_LABEL_CUSTOM_STORIES = static_cast<u16>(nm::vfile::kMenuLabelCustomStories);
constexpr u32 SINGLE_PLAY_DEFS_RDRAM = 0x807F4A80u;                          // dedicated expansion RDRAM copy of Single Play row defs
constexpr u32 COMMISSIONER_SCREEN = 4u;                                      // Commissioner (SmackDown Mall / Options / Data / Roster Groups)
constexpr u16 LABEL_ROSTER_GROUPS = 0x85FDu;                                 // dedicated custom label ID for Roster Groups row
constexpr u16 FILE_LABEL_ROSTER_GROUPS = static_cast<u16>(nm::vfile::kMenuLabelGroups);
constexpr u32 COMM_DEFS_RDRAM = 0x807F4900u;                                 // unused expansion RDRAM copy of Commissioner row defs (max 16 rows)
constexpr u16 ACTION_EXHIBITION = 0x0402u;     // Multi Play's Exhibition row: context 0, the MATCH page
constexpr u32 OVL_C_ROM = 0xAE390u, OVL_C_VRAM = nm::addr::overlay_c_vram;   // ovl_c in the ROM (Rev 1): its data as loaded

// Returns a typed view of menu screen record `idx` in `nm::addr::menu_records`.
inline nm::view::MenuScreenView menu_record(u32 idx) {
    return nm::view::MenuScreenView(nm::addr::menu_records + idx * SCREEN_SIZE);
}
// Returns a typed view of the MATCH page's menu screen record (screen 7).
inline nm::view::MenuScreenView match_record() {
    return nm::view::MenuScreenView(MATCH_RECORD);
}

// ---- the mod's block (recomp_arcade_menus_share; mod/src/logic.c menus_block) ---------------------------------------
// The mod writes +0x00 .. +0x1F (F2's settings, the mode) when an overlay is loaded and every frame; the exe the rest.
enum : u32 {
    MB_MAGIC = 0x00, MB_MODE = 0x04,                        // 'MNU1'; bit 0 Arcade
    MB_F2_SV_SIZE = 0x08, MB_F2_SV_PICK = 0x0C, MB_F2_SV_PICK_B = 0x10, MB_F2_LJ_COUNT = 0x14, MB_F2_LJ_PICK = 0x18, MB_F2_LJ_VARIANT = 0x1C,
    MB_SEQ = 0x20, MB_REQUEST = 0x24, MB_F2 = 0x28,         // the request: a new one each time seq changes
    MB_SV_SIZE = 0x2C, MB_SV_PICKS = 0x30, MB_LJ_COUNT = 0x34, MB_LJ_PICK = 0x38, MB_LJ_VARIANT = 0x3C,
    MB_ASKED = 0x40, MB_UP = 0x44, MB_MP_FIRST = 0x48,      // (for the mod's QA drivers: the page asked for / up, Multi Play's first row of ours)
    MB_NOW_SV_SIZE = 0x50, MB_NOW_SV_PICKS = 0x54, MB_NOW_LJ_COUNT = 0x58, MB_NOW_LJ_PICK = 0x5C,   // (the settings as they are now)
    MB_DEFS = 0x80,                                          // Multi Play's definitions (16 at most)
};
constexpr u32 MAGIC = 0x4D4E5531u;  // 'MNU1'

// ---- the QA state (N64 0x807F3000, the mod's qa_state; +0x2D0 .. +0x2E4 the menu system's) -------------------------
constexpr u32 QA = nm::addr::qa_state;
constexpr u32 QA_NAT_MENUS = QA + 0x2D0u;   // bit k: override k reached at least once since the start
constexpr u32 QA_NAT_CALLS = QA + 0x2D4u;   // calls of them all
constexpr u32 QA_TABLES = QA + 0x2D8u;      // the stock tables against the ROM: bytes different (most seen) | checks << 16 | 1 << 31 compared
constexpr u32 QA_STATE = QA + 0x2DCu;       // the menu system's state (state_word)
constexpr u32 QA_DRAWN = QA + 0x2E0u;       // picture rows of ours drawn
constexpr u32 QA_WRONG = QA + 0x2E4u;       // frames a row was drawn on a page it is not on: ours on a page of ours | ours on a stock page << 16
enum : u32 { R_INIT_PAGE, R_MATCH_TYPE, R_CONFIRM, R_CONFIRM_SETUP, R_CURSOR, R_DRAW_ROW, R_BUILD_ROWS };
// Records that native menu override `k` was reached and increments the total override call counter in QA RAM.
inline void reached(u32 k) {
    nm::ref<u32>(QA_NAT_MENUS) |= (1u << k);
    nm::ref<u32>(QA_NAT_CALLS) += 1u;
}

// ---- the menu system's state ----------------------------------------------------------------------------------------
struct State {
    int asked = -1;               // the page of ours asked for (Multi Play's row of ours confirmed), -1 none
    int up = -1;                  // the page screen 7 was last built as, -1 a stock page
    int base = 0;                 // its stock rows (a base-stock page): ours come after them
    std::vector<int> value;       // a setting's value (by kind)
    u16 expect[MATCH_ROWS] = {};  // the label each of screen 7's rows of ours has
    int mp_first = -1;            // Multi Play's first row of ours, -1 none
    int mp_total = 0;             // Multi Play's total row count placed at MB_DEFS
    int sp_career_row = -1;       // Single Play's Career Mode row index, -1 none
    int sp_stories_row = -1;      // Single Play's Custom Stories row index, -1 none
    int cm_groups_row = -1;       // Commissioner's Roster Groups row index, -1 none
    bool tag_from_exh = false;    // true when tag_match options page was opened from Exhibition -> Tag Team
    int mp_link_down = 0, mp_link_up = 0;   // (the two of the game's rows whose links go to ours: its bottom row's DOWN, its top row's UP)
    Request request = Request::none;
    u32 seq = 0;
    u32 tables_worst = 0, tables_checks = 0;
    u32 drawn = 0, wrong_ours = 0, wrong_stock = 0;
} S;

// Returns the N64 address of the mod's shared menu mailbox block if its 'MNU1' magic header is valid, or 0 otherwise.
u32 block() { const u32 b = arcade_menus_block(); return b && nm::ref<u32>(b + MB_MAGIC) == MAGIC ? b : 0; }
// Returns true when the mod's shared menu block reports that Arcade mode is currently active.
bool arcade() { const u32 b = block(); return b && (nm::ref<u32>(b + MB_MODE) & 1u); }
// Returns the menu-model mode bitmask (Arcade or Regular) corresponding to the active game mode.
u8 mode_bit() { return arcade() ? menus::MODE_ARCADE : menus::MODE_REGULAR; }
// Shorthand accessor for the loaded JSON-backed native menu model.
const menus::Model& M() { return menus::model(); }
// Reads the current WWF No Mercy menu screen ID from RDRAM.
s16 screen() { return nm::menu_screen(); }

// a page's code for the mod's QA drivers: 1 a Survivor Series page, 2 a Lumberjack page (its first match type's request), 3 a
// stock page with rows of ours after the game's (Arcade's Versus)
u32 page_code(int p) {
    if (p < 0 || p >= (int)M().pages.size()) return 0;
    const Page& pg = M().pages[(size_t)p];
    if (pg.base_stock) return 3;
    for (int k : pg.rows) if (M().kinds[(size_t)k].request != Request::none) return (u32)M().kinds[(size_t)k].request;
    return 0;
}

// Returns a mutable reference to the selected option index for menu kind `k`, resizing storage as needed.
int& value_of(int k) {
    if (S.value.size() < M().kinds.size()) S.value.resize(M().kinds.size(), 0);
    return S.value[(size_t)k];
}
// F2's value for a setting (the mod's block), as the setting's value index
int f2_value(const Kind& k) {
    if (k.default_val >= 0) {
        return k.default_val < 0 ? 0 : (k.default_val >= k.values ? k.values - 1 : k.default_val);
    }
    const u32 b = block();
    const std::string& d = k.default_f2;
    const u32 off = d == "survivor_size" ? MB_F2_SV_SIZE : d == "survivor_team1_pick" ? MB_F2_SV_PICK : d == "survivor_team2_pick" ? MB_F2_SV_PICK_B :
                    d == "lumberjack_count" ? MB_F2_LJ_COUNT : d == "lumberjack_pick" ? MB_F2_LJ_PICK : 0;
    if (!b || !off) return 0;
    const int v = static_cast<int>(static_cast<s32>(nm::ref<s32>(b + off))) - (k.numeric ? k.min : 0);
    return v < 0 ? 0 : v >= k.values ? k.values - 1 : v;
}
// a setting's value as the mode reads it: the number, or the choice (0 random, 1 select)
int setting_number(int k) { const Kind& K = M().kinds[(size_t)k]; return (K.numeric ? K.min : 0) + value_of(k); }

// the asked page's settings, by what they are (their F2 setting or kind ID)
struct Settings { int sv_size = 4, sv_picks = 0, lj_count = 12, lj_pick = 0; };
// Collects the current Survivor Series, Regular Multi-Man Tag, and Lumberjack setting values from all setting rows on the requested page.
Settings page_settings() {
    Settings s;
    if (S.asked < 0) return s;
    for (int k : M().pages[(size_t)S.asked].rows) {
        const Kind& K = M().kinds[(size_t)k];
        const std::string& d = K.default_f2;
        if (d == "survivor_size" || K.id == "tag.size") s.sv_size = setting_number(k);
        if (d == "survivor_team1_pick" || K.id == "tag.team1_pick") s.sv_picks |= setting_number(k) & 1;
        if (d == "survivor_team2_pick" || K.id == "tag.team2_pick") s.sv_picks |= (setting_number(k) & 1) << 1;
        if (d == "lumberjack_count") s.lj_count = setting_number(k);
        if (d == "lumberjack_pick") s.lj_pick = setting_number(k) & 1;
    }
    return s;
}

// Packs the active custom menu state, cursor position, mode settings, and QA telemetry into QA RAM and the mod mailbox.
void state_word() {
    const u32 b = block();
    const Settings s = page_settings();
    const u32 cur = screen() == MATCH_SCREEN
        ? (static_cast<u32>(static_cast<u16>(static_cast<s16>(match_record().cursor()))) & 0xFu)
        : 0xFu;
    const u32 w = page_code(S.asked) | page_code(S.up) << 2 | (u32)S.request << 4 | (u32)(s.sv_size & 0xF) << 8 | (u32)(s.sv_picks & 3) << 12 |
                  (u32)(s.lj_count & 0x3F) << 16 | (u32)(s.lj_pick & 1) << 22 | (u32)(b != 0) << 25 | (u32)M().loaded << 26 |
                  (u32)(S.mp_first >= 0) << 27 | cur << 28;
    nm::ref<u32>(QA_STATE) = w;
    nm::ref<u32>(QA_DRAWN) = S.drawn;
    nm::ref<u32>(QA_WRONG) = (S.wrong_ours & 0xFFFFu) | S.wrong_stock << 16;
    if (b) {
        nm::ref<u32>(b + MB_ASKED) = page_code(S.asked); nm::ref<u32>(b + MB_UP) = page_code(S.up);
        nm::ref<u32>(b + MB_MP_FIRST) = (u32)S.mp_first;
        nm::ref<u32>(b + MB_NOW_SV_SIZE) = (u32)s.sv_size; nm::ref<u32>(b + MB_NOW_SV_PICKS) = (u32)s.sv_picks;
        nm::ref<u32>(b + MB_NOW_LJ_COUNT) = (u32)s.lj_count; nm::ref<u32>(b + MB_NOW_LJ_PICK) = (u32)s.lj_pick;
    }
}

// ---- the mode asked for: the mailbox the mod arms Survivor Series / Lumberjack from (teams.c, lumberjack.c) ----------
// Writes a special-match launch request (Survivor Series or Lumberjack) and its settings to the shared mod mailbox.
void send_request(Request r, const Kind* K) {
    native::hiac_set_armed(r == Request::hell_in_a_cell);
    const u32 b = block();
    const Settings s = page_settings();
    // Regular Tag Team with 2-on-2 runs 100% stock (no wide-slot request needed).
    if (r == Request::tag_team && s.sv_size <= 2) r = Request::none;
    if (r == Request::hell_in_a_cell) r = Request::none; // HIAC is tracked natively in native_hiac.cpp
    if (r == Request::survivor || (r == Request::tag_team && s.sv_size > 2)) {
        // Round 9 Item 16: ordinary 2-man tag championships are disabled for 3v3 / 4v4+ matches.
        nm::title_on_the_line() = -1;
        nm::remembered_title() = -1;
        native::belts_sync_active_from_title_index(-1);
    }
    if (!b || (r == Request::none && S.request == Request::none)) return;
    S.request = r;
    const bool f2 = K && ((r == Request::survivor && K->survivor_f2) || (r == Request::lumberjack && K->lumberjack_variant < 0));
    const int lv = K && K->lumberjack_variant > 0 ? K->lumberjack_variant : 0;
    nm::ref<u32>(b + MB_REQUEST) = (u32)r; nm::ref<u32>(b + MB_F2) = f2 ? 1u : 0u;
    nm::ref<u32>(b + MB_SV_SIZE) = (u32)s.sv_size; nm::ref<u32>(b + MB_SV_PICKS) = (u32)s.sv_picks;
    nm::ref<u32>(b + MB_LJ_COUNT) = (u32)s.lj_count; nm::ref<u32>(b + MB_LJ_PICK) = (u32)s.lj_pick; nm::ref<u32>(b + MB_LJ_VARIANT) = (u32)lv;
    nm::ref<u32>(b + MB_SEQ) = ++S.seq;
}

// Selects custom menu page `p` to open next and seeds its setting rows from the current F2 defaults.
void ask_page(int p) {
    if (p != S.asked && p >= 0)
        for (int k : M().pages[(size_t)p].rows)
            if (M().kinds[(size_t)k].setting()) value_of(k) = f2_value(M().kinds[(size_t)k]);   // (its settings from F2's, each time it is asked for anew)
    S.asked = p;
}

// a stock row confirmed on a main page, Multi Play or a MATCH page: what of ours it ends
void stock_confirmed(s16 scr) {
    if (scr == 0 || scr == 2 || scr == 3 || scr == 4 || scr == 22) { S.asked = -1; S.tag_from_exh = false; send_request(Request::none, nullptr); }
    else if (scr == MATCH_SCREEN) send_request(Request::none, nullptr);
}

// ---- the stock tables against the ROM (proof 3.1: they stay as the ROM has them) --------------------------------------
// Compares stock menu tables in RDRAM against the Rev 1 ROM overlay data and logs any unexpected diffs into QA RAM.
void check_tables() {
    const std::span<const uint8_t> rom = recomp::get_rom();
    auto rom_at = [&](u32 a) -> int { const size_t o = OVL_C_ROM + (a - OVL_C_VRAM); return o < rom.size() ? rom[o] : -1; };
    if (rom_at(KIND_TABLE) != 0x85 || rom_at(KIND_TABLE + 1) != 0x1C) return;   // (not the ROM this knows)
    u32 diff = 0;
    u32 first[4] = {}; int firsts = 0;
    auto cmp = [&](u32 a, u32 n, u32 skip_from = 0, u32 skip_to = 0) {
        for (u32 i = 0; i < n; i++)
            if (!(a + i >= skip_from && a + i < skip_to) && static_cast<u8>(nm::ref<u8>(a + i)) != (u8)rom_at(a + i)) { diff++; if (firsts < 4) first[firsts++] = a + i; }
    };
    cmp(KIND_TABLE, 22u * 4u);
    cmp(ROW_LISTS, 0x40u);
    // the picture table, less the two entries Arcade's championship list lends for good (phase 3 of docs/MENUS.md, not a
    // match-selection page): 0x8517's (its Custom Story row) and, in Arcade, 0x852D's (its Versus row, champ_versus_defs)
    const u32 skip_2d = arcade() ? PICTURE_TABLE + 4u * 0x2Du : 0u;
    cmp(PICTURE_TABLE, 0x2Du * 4u, PICTURE_TABLE + 4u * 0x17u, PICTURE_TABLE + 4u * 0x18u);
    cmp(PICTURE_TABLE + 4u * 0x2Du, 4u * 4u, skip_2d, skip_2d ? skip_2d + 4u : 0u);
    cmp(MULTI_PLAY_DEFS, (u32)MULTI_PLAY_STOCK * DEF);
    cmp(MATCH_DEFS, (u32)MATCH_ROWS * DEF);
    cmp(PAGE_TABLE + 8u * 7u, 8u);
    if (S.mp_first >= 0) {
        // Multi Play's entry is ours: the game's seven definitions first, as the ROM has them but for the two links that go
        // to our rows (the bottom row's DOWN, the top row's UP)
        const u32 b = block();
        for (u32 i = 0; b && i < (u32)MULTI_PLAY_STOCK * DEF; i++) {
            if (i == DEF * (u32)S.mp_link_down + 7u || i == DEF * (u32)S.mp_link_up + 6u) continue;
            if (static_cast<u8>(nm::ref<u8>(b + MB_DEFS + i)) != (u8)rom_at(MULTI_PLAY_DEFS + i)) { diff++; if (firsts < 4) first[firsts++] = b + MB_DEFS + i; }
        }
    } else cmp(PAGE_TABLE + 8u * 2u, 8u);
    S.tables_checks++;
    if (diff > S.tables_worst) S.tables_worst = diff;
    nm::ref<u32>(QA_TABLES) = (S.tables_worst & 0xFFFFu) | (S.tables_checks & 0x7FFFu) << 16 | 1u << 31;
    static u32 said = 0;
    if (diff && diff != said) {
        said = diff;
        fprintf(stderr, "[menus] the stock menu tables differ from the ROM's in %u bytes (first at", diff);
        for (int i = 0; i < firsts; i++) fprintf(stderr, " 0x%08X: 0x%02X, the ROM's 0x%02X", first[i], static_cast<u8>(nm::ref<u8>(first[i])), (u8)rom_at(first[i]));
        fprintf(stderr, ")\n");
    }
}

// ---- Multi Play's rows of ours ---------------------------------------------------------------------------------------
// Copies the 7 stock Multi Play row definitions into the mod's block, appends custom mode rows beneath Ironman Match,
// and redirects Multi Play's page table entry to the extended row list.
void install_multi_play() {
    S.mp_first = -1;
    S.mp_total = 0;
    const u32 b = block();
    if (!b || !M().loaded || arcade() || arcade_menus_block_size() < MB_DEFS + 16u * DEF) return;
    const Page* page = nullptr;
    for (const Page& p : M().pages) if (p.screen == menus::Screen::multi_play && p.base_stock && (p.modes & menus::MODE_REGULAR)) page = &p;
    if (!page || page->rows.empty()) return;
    const nm::view::PageEntryView entry(PAGE_TABLE + 8u * 2u);
    const int n = static_cast<int>(static_cast<u8>(entry.count()));
    const u32 entry_defs = static_cast<P<void>>(entry.defs()).a;
    if (entry_defs != MULTI_PLAY_DEFS || n != MULTI_PLAY_STOCK) {
        fprintf(stderr, "[menus] Multi Play's page is not the ROM's (definitions at 0x%08X, %d rows): its rows of ours left out\n", entry_defs, n);
        return;
    }
    const int ours = (int)page->rows.size();
    if (n + ours > 16) return;
    const u32 d0 = b + MB_DEFS;
    for (u32 i = 0; i < (u32)n * DEF; i++) nm::ref<u8>(d0 + i) = nm::ref<u8>(MULTI_PLAY_DEFS + i);
    // the column goes on under its bottom row (Ironman Match), as far apart as its rows are; DOWN from the bottom row to the
    // first of ours and from the last of ours round to the top, UP the other way; a column has no row beside it
    const int bottom = n - 1;
    const nm::view::MenuRowDefView bd(d0 + DEF * (u32)bottom);
    const nm::view::MenuRowDefView prev_bd(d0 + DEF * (u32)(bottom - 1));
    const s16 step = static_cast<s16>(static_cast<s16>(bd.y()) - static_cast<s16>(prev_bd.y()));
    const u8 top = bd.down();
    for (int r = 0; r < ours; r++) {
        const int at = n + r;
        const nm::view::MenuRowDefView d(d0 + DEF * (u32)at);
        for (u32 i = 0; i < DEF; i++) nm::ref<u8>(d.addr() + i) = nm::ref<u8>(bd.addr() + i);
        d.y() = static_cast<s16>(static_cast<s16>(bd.y()) + step * (r + 1));
        d.up() = (u8)(at - 1);
        d.down() = r == ours - 1 ? top : (u8)(at + 1);
        d.left() = (u8)at;
        d.right() = (u8)at;
        d.label() = M().kinds[(size_t)page->rows[(size_t)r]].label;
        d.help_text() = 0u;                          // (no help text of its own in phase 1)
        d.action() = static_cast<s16>(ACTION_EXHIBITION);  // (the MATCH page in context 0, the game's own way)
    }
    bd.down() = (u8)n;
    nm::view::MenuRowDefView(d0 + DEF * top).up() = (u8)(n + ours - 1);
    S.mp_link_down = bottom; S.mp_link_up = top;
    entry.defs() = P<void>(d0);
    entry.count() = (u8)(n + ours);
    S.mp_first = n;
    S.mp_total = n + ours;
}

// Copies Single Play's stock row definitions (Championship, Survival) into dedicated expansion
// RDRAM (SINGLE_PLAY_DEFS_RDRAM), appends "Career Mode" (row 2) and "Custom Stories" (row 3)
// with stock style 0x05 (matching Championship's 80x20 quad), and redirects Screen 3's page table.
void install_single_play() {
    S.sp_career_row = -1;
    S.sp_stories_row = -1;
    const nm::view::PageEntryView entry(PAGE_TABLE + 8u * SINGLE_PLAY_SCREEN);
    const int n = static_cast<int>(static_cast<u8>(entry.count()));
    const u32 orig_defs = static_cast<P<void>>(entry.defs()).a;
    if (n < 2 || n > 8 || !orig_defs) return;
    const u32 d0 = SINGLE_PLAY_DEFS_RDRAM;
    if (orig_defs == d0) {
        S.sp_career_row = n - 2;
        S.sp_stories_row = n - 1;
        return;
    }
    for (u32 i = 0; i < static_cast<u32>(n) * DEF; i++) {
        nm::ref<u8>(d0 + i) = nm::ref<u8>(orig_defs + i);
    }
    const int bottom = n - 1;
    const nm::view::MenuRowDefView row0(d0); // Championship (style 0x05 = 80x20)
    const nm::view::MenuRowDefView bd(d0 + DEF * static_cast<u32>(bottom));
    const nm::view::MenuRowDefView prev_bd(d0 + DEF * static_cast<u32>(bottom - 1));
    const s16 step = static_cast<s16>(static_cast<s16>(bd.y()) - static_cast<s16>(prev_bd.y()));
    const u8 top = bd.down();

    // Row n: Career Mode
    const nm::view::MenuRowDefView d_career(d0 + DEF * static_cast<u32>(n));
    for (u32 i = 0; i < DEF; i++) nm::ref<u8>(d_career.addr() + i) = nm::ref<u8>(row0.addr() + i);
    d_career.x() = bd.x();
    d_career.y() = static_cast<s16>(static_cast<s16>(bd.y()) + step);
    d_career.up() = static_cast<u8>(bottom);
    d_career.down() = static_cast<u8>(n + 1);
    d_career.left() = static_cast<u8>(n);
    d_career.right() = static_cast<u8>(n);
    d_career.label() = LABEL_CAREER;
    d_career.help_text() = 0u;
    d_career.action() = -1;

    // Row n+1: Custom Stories (QA-15: sibling of Championship, Survival, Career Mode)
    const nm::view::MenuRowDefView d_stories(d0 + DEF * static_cast<u32>(n + 1));
    for (u32 i = 0; i < DEF; i++) nm::ref<u8>(d_stories.addr() + i) = nm::ref<u8>(row0.addr() + i);
    d_stories.x() = bd.x();
    d_stories.y() = static_cast<s16>(static_cast<s16>(bd.y()) + step * 2);
    d_stories.up() = static_cast<u8>(n);
    d_stories.down() = top;
    d_stories.left() = static_cast<u8>(n + 1);
    d_stories.right() = static_cast<u8>(n + 1);
    d_stories.label() = LABEL_CUSTOM_STORIES;
    d_stories.help_text() = 0u;
    d_stories.action() = -1;

    bd.down() = static_cast<u8>(n);
    nm::view::MenuRowDefView(d0 + DEF * top).up() = static_cast<u8>(n + 1);
    entry.defs() = P<void>(d0);
    entry.count() = static_cast<u8>(n + 2);
    S.sp_career_row = n;
    S.sp_stories_row = n + 1;
}

// Copies Commissioner's stock row definitions (Screen 4: SmackDown Mall, Options, Data, ...)
// into dedicated expansion RDRAM (COMM_DEFS_RDRAM), appends our "Roster Groups" row cleanly at
// the bottom of the column with stock style 0x05 (matching SmackDown Mall's 80x20 quad).
void install_commissioner() {
    S.cm_groups_row = -1;
    const nm::view::PageEntryView entry(PAGE_TABLE + 8u * COMMISSIONER_SCREEN);
    const int n = static_cast<int>(static_cast<u8>(entry.count()));
    const u32 orig_defs = static_cast<P<void>>(entry.defs()).a;
    if (n < 2 || n > 12 || !orig_defs) return;
    const u32 d0 = COMM_DEFS_RDRAM;
    if (orig_defs == d0) {
        S.cm_groups_row = n - 1;
        return;
    }
    for (u32 i = 0; i < static_cast<u32>(n) * DEF; i++) {
        nm::ref<u8>(d0 + i) = nm::ref<u8>(orig_defs + i);
    }
    const int bottom = n - 1;
    const nm::view::MenuRowDefView row0(d0); // SmackDown Mall (style 0x05 = 80x20)
    const nm::view::MenuRowDefView bd(d0 + DEF * static_cast<u32>(bottom));
    const nm::view::MenuRowDefView prev_bd(d0 + DEF * static_cast<u32>(bottom - 1));
    const s16 step = static_cast<s16>(static_cast<s16>(bd.y()) - static_cast<s16>(prev_bd.y()));
    const u8 top = bd.down();
    const nm::view::MenuRowDefView d(d0 + DEF * static_cast<u32>(n));
    for (u32 i = 0; i < DEF; i++) nm::ref<u8>(d.addr() + i) = nm::ref<u8>(row0.addr() + i);
    d.x() = bd.x();
    d.y() = static_cast<s16>(static_cast<s16>(bd.y()) + step);
    d.up() = static_cast<u8>(bottom);
    d.down() = top;
    d.left() = static_cast<u8>(n);
    d.right() = static_cast<u8>(n);
    d.label() = LABEL_ROSTER_GROUPS;
    d.help_text() = 0u;
    d.action() = -1;
    bd.down() = static_cast<u8>(n);
    nm::view::MenuRowDefView(d0 + DEF * top).up() = static_cast<u8>(n);
    entry.defs() = P<void>(d0);
    entry.count() = static_cast<u8>(n + 1);
    S.cm_groups_row = n;
}

// ---- a MATCH page of ours --------------------------------------------------------------------------------------------
// Resolves which custom MATCH page index applies to the given menu context and game mode, or -1 for a stock page.
int match_page_for(int context) {
    const u8 m = mode_bit();
    if (S.asked >= 0) {
        const Page& p = M().pages[(size_t)S.asked];
        if (p.screen == menus::Screen::match && !p.stock_only && p.context == context && (p.modes & m)) return S.asked;
    }
    for (size_t i = 0; i < M().pages.size(); i++) {
        const Page& p = M().pages[i];
        if (p.screen == menus::Screen::match && p.base_stock && p.context == context && (p.modes & m)) return (int)i;
    }
    return -1;
}
// Returns the picture-label ID for menu kind `k`, offset by its current option index for setting rows.
u16 row_label(int k) { const Kind& K = M().kinds[(size_t)k]; return (u16)(K.label + (K.setting() ? value_of(k) : 0)); }

// Populates screen 7's row records for custom MATCH page `p` (either appending after stock rows or replacing them),
// lays out each row's screen coordinates, hides unused rows, and restores or clamps the menu cursor.
void build_match_page(int p, int context) {
    const Page& page = M().pages[(size_t)p];
    const nm::view::MenuScreenView match_rec = match_record();
    const nm::view::MenuRowView rows(static_cast<P<void>>(match_rec.rows()));
    int base = 0;
    if (page.base_stock) {
        native::orig_init_exhibition_page();
        while (base < MATCH_ROWS && !(rows[base].flags() & 1u)) base++;
    } else {
        nm::match_type() = static_cast<s32>(static_cast<u32>(static_cast<s32>(nm::match_type())) & ~nm::consts::MatchType::kSelectionMask);   // (as the game's own set-up)
    }
    const int n = base + (int)page.rows.size() > MATCH_ROWS ? MATCH_ROWS - base : (int)page.rows.size();
    // the column's place: the screen's definitions' first two rows (its own spacing), every row of ours in it
    const nm::view::PageEntryView page_entry(static_cast<P<void>>(match_rec.page_entry()));
    const u32 defs = static_cast<P<void>>(page_entry.defs()).a;
    const nm::view::MenuRowDefView def0(defs);
    const nm::view::MenuRowDefView def1(defs + DEF);
    const float y0 = (float)(s16)def0.y(), dy = (float)((s16)def1.y() - (s16)def0.y());
    for (int i = 0; i < MATCH_ROWS; i++) S.expect[i] = 0;
    for (int i = 0; i < n; i++) {
        const int at = base + i, k = page.rows[(size_t)i];
        const nm::view::MenuRowView r = rows[at];
        r.label() = row_label(k);
        r.help_text() = 0u;
        if (context != 2) r.x() = 0.0f;
        else if (at < 6) r.x() = -85.0f;
        r.y() = y0 + dy * (float)at;
        r.flags() = (u16)(r.flags() & 0xFFF0u);
        S.expect[at] = row_label(k);
    }
    for (int at = base + n; at < MATCH_ROWS; at++) {
        const nm::view::MenuRowView r = rows[at];
        r.flags() = (u16)(r.flags() | 1u);
    }
    const int total = base + n;
    const s8 remembered = nm::remembered_choices();
    s16 cursor = match_rec.cursor();
    if (!page.base_stock) cursor = remembered >= 0 && remembered < total ? remembered : 0;
    else if (cursor >= total) cursor = 0;
    // Preserve Hell in a Cell selection if the player tabbed around Arena/Rules/Title and came back to Match!
    if (native::hiac_is_armed()) {
        for (int i = 0; i < n; ++i) {
            const int k = page.rows[(size_t)i];
            if (M().kinds[(size_t)k].request == Request::hell_in_a_cell) {
                cursor = static_cast<s16>(base + i);
                break;
            }
        }
    }
    match_rec.cursor() = cursor;
    S.up = p; S.base = base;
}

// The row of ours under screen 7's cursor, or -1
int cursor_kind(int* value, u32* row_at = nullptr) {
    const nm::view::MenuScreenView match_rec = match_record();
    const nm::view::MenuRowView rows(static_cast<P<void>>(match_rec.rows()));
    const s16 c = match_rec.cursor();
    if (!M().loaded || c < 0 || c >= MATCH_ROWS) return -1;
    const nm::view::MenuRowView r = rows[c];
    if (row_at) *row_at = r.addr();
    return menus::kind_of_label(r.label(), value);
}

// Wraps and saves a new option index `v` for setting kind `k`, updates the row's displayed picture label,
// and triggers the menu option-change sound effect.
void set_value(u32 row, int k, int v) {
    const Kind& K = M().kinds[(size_t)k];
    v = ((v % K.values) + K.values) % K.values;   // (round: past the last value to the first, as the game's option rows)
    value_of(k) = v;
    const nm::view::MenuRowView r(row);
    r.label() = row_label(k);
    const u32 rows_base = static_cast<P<void>>(match_record().rows()).a;
    const s32 idx = (s32)((row - rows_base) / ROW);
    if (idx >= 0 && idx < MATCH_ROWS) S.expect[idx] = row_label(k);
    nm::menu_sound() = 0x404;                     // (the menus' option sound, as a value row's change)
}

// The meaning of a match type of ours: set-up bits and count (F2's Lumberjack type: one on one, triple threat, tornado tag)
void match_of(const Kind& K, u32& bits, int& count) {
    bits = K.bits; count = K.count;
    if (K.match_f2_lumberjack) {
        const u32 b = block();
        const int v = b ? static_cast<int>(static_cast<u32>(nm::ref<u32>(b + MB_F2_LJ_VARIANT))) : 0;
        static const u32 vb[3] = {
            nm::consts::MatchType::kLayout2Picks,
            nm::consts::MatchType::kLayout3PicksA,
            nm::consts::MatchType::kLayout4Picks,
        };
        static const int vc[3] = { 2, 3, 4 };
        bits = vb[v < 0 || v > 2 ? 0 : v]; count = vc[v < 0 || v > 2 ? 0 : v];
    }
}

// ---- the picture row of ours: the game's picture-row drawing (draw_superstar_row_photo's picture path, func_80123588:
// the frame and glow when lit, the label's quad with its wobble), with the file and variant from the menu system's table.
// From the converted text (lifted_changed.inc draw_superstar_row_photo_mod_copy: its first part, block_73 and its end).
void draw_picture_row(u32 list_ref, u32 row, u16 file, u16 variant) {
    const nm::view::MenuRowView r(row);
    const nm::view::GfxCursorView list_cur(list_ref);
    u32 dl = static_cast<P<void>>(list_cur.next()).a;
    s32 lit;
    const u32 alpha = static_cast<u8>(r.alpha());
    if (r.unlit() != 0u) {
        lit = 0;
        const nm::view::GfxView g(dl);
        if (r.flags() & 8u) native::ui_write_grey_prim_colour(g.ptr(), 0x80, (s32)(alpha >> 1));
        else { g.w0_u() = 0xFA000000u; g.w1_u() = alpha; }
        dl += 8u;
    } else {
        lit = 1;
        if (screen() != 1) {
            list_cur.next() = P<void>(dl);
            native::maf_draw_pulsing_row_frame(P<P<void>>((s32)list_ref), (s32)row, P<void>((s32)nm::superstar_photo_row_frame_rect()));
            dl = static_cast<P<void>>(list_cur.next()).a;
        }
        const nm::view::GfxView g(dl);
        g.w0_u() = 0xFA000000u; g.w1_u() = alpha | 0x6FFF00u;
        dl += 8u;
    }
    const s32 phase = (s32)(s16)r.wobble_phase();
    const s32 p3 = phase - 3;
    const s32 p4 = p3 - 1;
    const s32 wx0 = -static_cast<s32>(nm::ref<s32>(nm::addr::wobble_table + (u32)((phase & 0xF) * 4)));
    const s32 wx1 = static_cast<s32>(nm::ref<s32>(nm::addr::wobble_table + (u32)((p3 & 0xF) * 4)));
    const s32 wy0 = -static_cast<s32>(nm::ref<s32>(nm::addr::wobble_table + (u32)((p4 & 0xF) * 4)));
    const s32 wy1 = static_cast<s32>(nm::ref<s32>(nm::addr::wobble_table + (u32)(((p4 - 3) & 0xF) * 4)));
    {
        const nm::view::GfxView g(dl);
        g.w0_u() = 0xFC5196A3u; g.w1_u() = 0x112CFE7Fu;
        dl += 8u;
    }
    const s32 picture = native::gta_load_menu_picture_block_dl(dl, (s32)file);
    const u32 quads = variant
        ? static_cast<u32>(nm::ref<u32>(VARIANT_QUADS + 4u * variant))
        : static_cast<P<void>>(nm::view::RowStyleView(static_cast<P<void>>(r.style())).points()).a;
    // Inline htm_draw_label_quad (corner_mode = 1, first_idx = 0) using host wobble offsets.
    {
        const s32 vtx_cur = nm::menu_vertex_cursor();
        nm::view::GfxView(dl).w0() = 0x01004008;
        nm::view::GfxView(dl).w1() = native::os_virtual_to_physical(vtx_cur);
        dl += 8u;
        const s32 growth = (lit == 1) ? 2 : 0;
        const f64 d3 = nm::f64_3_3();
        const f64 gd = static_cast<f64>(growth);
        s16 px[2], py[2];
        u16 ps[2], pt[2];
        for (s32 k = 0; k < 2; ++k) {
            const u32 paddr = quads + static_cast<u32>(k * 8);
            const s32 sx = static_cast<s32>(nm::view::VertexView(paddr).x());
            const s32 sy = static_cast<s32>(nm::view::VertexView(paddr).y());
            if (k == 0) {
                px[0] = static_cast<s16>(static_cast<s32>(static_cast<f64>(sx) - gd * d3));
                py[0] = static_cast<s16>(static_cast<s32>(static_cast<f64>(sy) - gd));
            } else {
                px[1] = static_cast<s16>(static_cast<s32>(static_cast<f64>(sx) + gd * d3));
                py[1] = static_cast<s16>(static_cast<s32>(static_cast<f64>(sy) + gd));
            }
            ps[k] = static_cast<u16>(nm::view::VertexView(paddr).z());
            pt[k] = nm::view::VertexView(paddr).flag();
        }
        const s32 vtx_cur2 = nm::menu_vertex_cursor();
        nm::menu_vertex_cursor() = vtx_cur2 + 0x10;
        const s32 x0 = static_cast<s32>(px[0]) + wx0;
        const s32 y0 = static_cast<s32>(py[0]) + wy0;
        const s32 x1 = static_cast<s32>(px[1]) + wx1;
        const s32 y1 = static_cast<s32>(py[1]) + wy1;
        s32 s0, t0, s1, t1;
        if (picture != 0) {
            s0 = 0;
            t0 = 0;
            s1 = static_cast<s32>(nm::view::PictureFileView(static_cast<u32>(picture)).width());
            t1 = static_cast<s32>(nm::view::PictureFileView(static_cast<u32>(picture)).height());
        } else {
            s0 = static_cast<s32>(static_cast<s16>(ps[0])) >> 5;
            t0 = static_cast<s32>(static_cast<s16>(pt[0])) >> 5;
            s1 = static_cast<s32>(static_cast<s16>(ps[1])) >> 5;
            t1 = static_cast<s32>(static_cast<s16>(pt[1])) >> 5;
        }
        native::awa_fill_quad_vertices(vtx_cur2, x0, y0, x1, y1, s0, t0, s1, t1);
        nm::menu_vertex_cursor() = nm::menu_vertex_cursor() + 0x30;
    }
    const nm::view::GfxView g(dl);
    g[0].w0_u() = 0x07000206u; g[0].w1_u() = 0x604u;
    g[1].w0_u() = 0xE7000000u; g[1].w1_u() = 0u;
    list_cur.next() = g[2].ptr();
}
}  // namespace

namespace native {

// Native override of build_menu_rows (func_801067B4, ovl_c): installs custom Multi Play rows before building
// every menu page's rows from the page table, then verifies stock ROM table integrity.
void menus_build_rows(void) {
    reached(R_BUILD_ROWS);
    install_multi_play();
    install_single_play();
    install_commissioner();
    native::orig_build_menu_rows();
    check_tables();
    state_word();
}

// Native override of init_exhibition_page (func_8012D720): populates screen 7 (the MATCH page) with a custom
// page for the current menu context when one applies, or delegates to the stock exhibition page builder.
void menus_init_match_page(void) {
    reached(R_INIT_PAGE);
    const int context = native::ovl_menu_context();
    const int p = M().loaded ? match_page_for(context) : -1;
    if (p < 0) {
        S.up = -1; S.base = 0;
        for (auto& e : S.expect) e = 0;
        native::orig_init_exhibition_page();
    } else build_match_page(p, context);
    check_tables();
    state_word();
}

// Native override of set_match_type_from_row (func_8012D918): writes custom match-type setup bits and
// participant count when the cursor rests on a custom match row, or delegates to the stock handler.
void menus_set_match_type(void) {
    reached(R_MATCH_TYPE);
    const int k = cursor_kind(nullptr);
    if (k < 0 || !M().kinds[(size_t)k].match) { native::orig_set_match_type_from_row(); return; }
    u32 bits; int count;
    match_of(M().kinds[(size_t)k], bits, count);
    nm::match_type() = static_cast<s32>(bits);
    nm::picks_wanted() = static_cast<s16>(count);
}

// Native override of confirm_menu_item (func_80110C20): handles A/Start, B, and L/R tab presses on custom
// setting rows, page-opener rows, stock-action shortcuts, and custom match types while delegating stock rows.
s32 menus_confirm_item(s32 arg0, P<void> menu_row) {
    reached(R_CONFIRM);
    const nm::view::MenuRowView row(menu_row);
    struct Said {   // (the log: a confirm, B or tab that changed the screen, and the row it was on)
        s16 from; u16 label, pad;
        ~Said() { const s16 to = screen(); if (to != from) fprintf(stderr, "[menus] screen %d -> %d: a press 0x%04X on a row labelled 0x%04X\n", from, to, pad, label); }
    } said{ screen(), row.label(), nm::pad_pressed() };
    const u16 pressed = nm::pad_pressed(), held = (u16)(pressed | nm::pad_repeat());
    const bool ab = (pressed & 0x9000u) != 0, back = (held & 0x4000u) != 0, tab = (held & 0x30u) != 0;
    const s16 scr = screen();
    // Single Play -> Career Mode row: open multi-career selector (list saved careers + New Career Mode).
    if (row.label() == LABEL_CAREER) {
        if (ab) {
            nm::menu_sound() = 0x402;
            native::career_hub_open(true, true);
            state_word();
            return nm::consts::kNoNextScreen;
        }
        if (back || tab) {
            const s32 res = native::orig_confirm_menu_item(arg0, menu_row);
            state_word();
            return res;
        }
        return nm::consts::kNoNextScreen;
    }
    // Single Play -> Custom Stories row (QA-15): open Custom Stories directly without exposing Championship belts.
    if (row.label() == LABEL_CUSTOM_STORIES) {
        if (ab) {
            if (native::story_count_direct() <= 0) native::story_rescan_direct();
            if (native::story_count_direct() > 0) {
                // Run Single Play Row 0 ("Championship")'s stock action so the game switches
                // the top banner/header cleanly into Single Play (hiding Multi Play's exhibition tabs)
                // before opening the Custom Stories list on Screen 22 (QA-15).
                const nm::view::MenuScreenView sp_rec = menu_record(SINGLE_PLAY_SCREEN);
                const nm::view::MenuRowView sp_rows(static_cast<P<void>>(sp_rec.rows()));
                const nm::view::MenuRowDefView row0_def(static_cast<P<void>>(sp_rows[0].def()));
                const s32 act = static_cast<s32>(static_cast<s16>(row0_def.action()));
                if (act >= 0) {
                    native::hooks_menu_action(act, static_cast<s32>(sp_rec.addr()), static_cast<s32>(sp_rows[0].addr()));
                }
                nm::menu_sound() = 0x402;
                nm::screen_changed() = 1;
                native::logic_menu_change(22);
                native::logic_list_open_from_single_play();
            } else {
                nm::menu_sound() = 0x403;
            }
            state_word();
            return nm::consts::kNoNextScreen;
        }
        if (back || tab) {
            const s32 res = native::orig_confirm_menu_item(arg0, menu_row);
            state_word();
            return res;
        }
        return nm::consts::kNoNextScreen;
    }
    // Commissioner -> Roster Groups row: open authentic No Mercy Custom Roster Groups organizer!
    if (row.label() == LABEL_ROSTER_GROUPS) {
        if (ab) {
            nm::menu_sound() = 0x402;
            native::groups_ui_open(true);
            state_word();
            return nm::consts::kNoNextScreen;
        }
        if (back || tab) {
            const s32 res = native::orig_confirm_menu_item(arg0, menu_row);
            state_word();
            return res;
        }
        return nm::consts::kNoNextScreen;
    }
    int value = 0;
    const int k = M().loaded ? menus::kind_of_label(row.label(), &value) : -1;
    if (k < 0) {
        // Exhibition -> Tag Team Match (0x851D): pressing A opens the native Tag Team options page
        // (Teams: 2 on 2 .. 8 on 8, Team 1/2 Select or Random, regular 1-pinfall tag rules!).
        // Also matches when S.up points to the "exhibition" page (e.g. when Hell in a Cell is appended).
        // Start (quick-start) and L/R (tabs) continue straight through stock 2v2 cleanly.
        const bool on_exhibition = (S.up < 0) ||
            (S.up < static_cast<int>(M().pages.size()) && M().pages[static_cast<size_t>(S.up)].id == "exhibition");
        if (scr == MATCH_SCREEN && on_exhibition && !arcade() && native::ovl_menu_context() == 0 &&
            row.label() == 0x851Du && (pressed & 0x8000u) != 0u) {
            const int tp = menus::page_index("tag_match");
            if (tp >= 0) {
                ask_page(tp);
                S.tag_from_exh = true;
                send_request(Request::none, nullptr);
                native::menus_init_match_page();
                match_record().cursor() = 0;
                match_record().ease_value() = 0x88u;
                match_record().ease_step() = 0x10u;
                {
                    const nm::view::MenuRowView mr(static_cast<P<void>>(match_record().rows()));
                    for (s32 ri = 0; ri < 16; ++ri) {
                        mr[ri].alpha() = 1u;
                        mr[ri].fade_step_59() = 0x10u;
                        mr[ri].slide_offset() = 0;
                    }
                }
                nm::menu_sound() = 0x402;
                nm::screen_changed() = 1;
                state_word();
                return MATCH_SCREEN;
            }
        }
        const s16 action = nm::view::MenuRowDefView(static_cast<P<void>>(row.def())).action();
        if (action >= 0 && (ab || (!back && tab && scr == MATCH_SCREEN))) stock_confirmed(scr);   // (what the game acts on: a row with an action)
        // (the title's own confirm, bracketed: its Start's Rumble Pak notice is not made, and the action's answer is the
        //  screen the notice led to -- native_title.cpp)
        if (scr == 0) native::title_confirm_begin();
        s32 res = native::orig_confirm_menu_item(arg0, menu_row);
        if (scr == 0) {
            if (const s32 next = native::title_confirm_end(); next >= 0) res = next;
        }
        state_word();
        return res;
    }
    const Kind& K = M().kinds[(size_t)k];
    // (the menus' loop returns the screen to go to: -1 when nothing was confirmed)
    s32 res = nm::consts::kNoNextScreen;
    // Pressing B on the Tag Team options page returns cleanly to Exhibition (with cursor on Tag Team).
    if (back && scr == MATCH_SCREEN && S.tag_from_exh) {
        S.asked = -1;
        S.tag_from_exh = false;
        send_request(Request::none, nullptr);
        native::menus_init_match_page();
        match_record().cursor() = 1;
        match_record().ease_value() = 0x88u;
        match_record().ease_step() = 0x10u;
        {
            const nm::view::MenuRowView mr(static_cast<P<void>>(match_record().rows()));
            for (s32 ri = 0; ri < 16; ++ri) {
                mr[ri].alpha() = 1u;
                mr[ri].fade_step_59() = 0x10u;
                mr[ri].slide_offset() = 0;
            }
        }
        nm::menu_sound() = 0x403;
        nm::screen_changed() = 1;
        state_word();
        return MATCH_SCREEN;
    }
    if (K.setting()) {
        // a setting: A / Start its next value; B back, as on any row; L / R nothing (a setting is never a match type)
        if (ab) set_value(row.addr(), k, value + 1);
        else if (back) res = native::orig_confirm_menu_item(arg0, menu_row);
    } else if (!K.opens.empty()) {
        // Multi Play's row of ours: its page asked for, then the game's own confirm (its definition's action: the MATCH page)
        if (ab) { S.tag_from_exh = false; ask_page(K.opens_page); send_request(Request::none, nullptr); }
        res = native::orig_confirm_menu_item(arg0, menu_row);
    } else if (K.action) {
        // a stock action (Arcade's Ladder Match: Multi Play's Ladder Match action, Ladder Match's own MATCH page); L / R
        // nothing (no match type to take to the next tab)
        if (ab) {
            send_request(Request::none, nullptr);
            const nm::view::MenuScreenView mp = menu_record(2u);
            const nm::view::MenuRowView mp_rows(static_cast<P<void>>(mp.rows()));
            const s32 next = native::hooks_menu_action((s32)K.action, (s32)mp.addr(), (s32)mp_rows[MULTI_PLAY_LADDER].addr());
            nm::screen_changed() = 1;
            if (next == MATCH_SCREEN || screen() == MATCH_SCREEN) {   // (the same screen: its page built again, as Ladder Match's)
                native::menus_init_match_page();
                match_record().cursor() = 0;
                match_record().ease_value() = 0x88u;
                match_record().ease_step() = 0x10u;
                const nm::view::MenuRowView mr(static_cast<P<void>>(match_record().rows()));
                for (s32 ri = 0; ri < 16; ++ri) {
                    mr[ri].alpha() = 1u;
                    mr[ri].fade_step_59() = 0x10u;
                    mr[ri].slide_offset() = 0;
                }
            }
            if (static_cast<s32>(nm::menu_sound()) < 0) nm::menu_sound() = 0x402;
            res = (s32)screen();   // (the screen it is on now: the loop changes nothing more)
        } else if (back) res = native::orig_confirm_menu_item(arg0, menu_row);
    } else {
        // a match type of ours: A / Start / L / R all confirm it -- the mode asked for, then the game's own confirm, whose
        // set_match_type_from_row gives it its kind's meaning
        if (ab || (!back && tab)) send_request(K.request, &K);
        res = native::orig_confirm_menu_item(arg0, menu_row);
    }
    state_word();
    return res;
}

// Native override of confirm_match_setup_item (func_80110788): records override reachability and delegates
// match-setup tab/item confirmation to the stock handler (which calls our overridden set_match_type_from_row).
s32 menus_confirm_match_setup(P<void> record, s32 pressed) {
    reached(R_CONFIRM_SETUP);
    return native::orig_confirm_match_setup_item(record, pressed);
}

// Native override of move_menu_cursor (func_8010BE34): intercepts LEFT/RIGHT input on single-column custom
// MATCH pages to cycle setting row values in place, delegating all other cursor movement to the stock handler.
u32 menus_move_cursor(P<void> menu, s32 direction) {
    reached(R_CURSOR);
    // Scrollable Screen 12 (BELT) list when imported AKI titles push the list past 8 visible rows.
    const u32 title_record_addr = nm::addr::menu_records + 12u * 0x138u;
    if ((u32)menu.a == title_record_addr && screen() == 12 && (direction & 0xC00)) {
        const nm::view::MenuScreenView title_rec(title_record_addr);
        int cur = static_cast<int>(static_cast<s16>(title_rec.cursor()));
        const u32 rows_base = static_cast<P<void>>(title_rec.rows()).a;
        if (native::belts_title_page_try_scroll(direction, cur, rows_base)) {
            title_rec.cursor() = static_cast<s16>(cur);
            nm::menu_cursor_direction() = (direction & 0x800) ? 0x800 : 0x400;
            // QA-12: Route imported championship scroll through stock cursor-move SFX (0x401) + row bounce!
            native::aud_play_menu_sound(0x401);
            native::menu_start_row_slide(static_cast<s32>(rows_base + static_cast<u32>(cur) * ROW), 6, 0x90, 0x60);
            return static_cast<u32>(cur);
        }
    }
    if ((u32)menu.a == MATCH_RECORD && S.up >= 0 && (direction & 0x300) && !(direction & 0xC00) && screen() == MATCH_SCREEN) {
        const s16 c = match_record().cursor();
        nm::menu_cursor_direction() = (direction & 0x200) ? 0x200 : 0x100;
        int value = 0; u32 row = 0;
        const int k = cursor_kind(&value, &row);
        if (k >= 0 && M().kinds[(size_t)k].setting()) { set_value(row, k, value + ((direction & 0x200) ? -1 : 1)); state_word(); }
        return (u32)(s32)c;   // (a page of ours is one column: no row beside any of its rows)
    }
    return native::orig_move_menu_cursor(menu, direction);
}

// Native override of draw_menu_row (func_80106B14): renders custom picture-label rows directly via
// draw_picture_row while tracking QA page-mismatch telemetry, and delegates stock rows to the original drawer.
void menus_draw_row(s32 display_list, P<void> row, s32 arg2, s32 arg3) {
    reached(R_DRAW_ROW);
    {   // (the log: every change of screen the menus' rows saw, and the pad then)
        static s16 last = -1;
        const s16 now = screen();
        if (now != last) {
            fprintf(stderr, "[menus] screen %d -> %d (pad 0x%04X, held 0x%04X; screen 7's cursor %d; ours up %d)\n", last, now,
                    static_cast<u16>(nm::pad_pressed()), static_cast<u16>(nm::pad_repeat()), static_cast<s16>(match_record().cursor()), S.up);
            last = now;
        }
    }
    if (native::career_hub_is_open() || native::groups_ui_is_open()) {
        const nm::view::GfxCursorView dl_in(display_list);
        const nm::view::GfxView g(static_cast<P<void>>(dl_in.next()));
        g.w0_u() = 0xDF000000u; g.w1_u() = 0u;
        dl_in.next() = g[1].ptr();
        return;
    }
    const nm::view::MenuRowView r(row);
    const u16 label = r.label();
    if (label == LABEL_CAREER || label == LABEL_CUSTOM_STORIES || label == LABEL_ROSTER_GROUPS) {
        S.drawn++;
        const nm::view::GfxCursorView dl_in(display_list);
        const u16 pic_file = (label == LABEL_CAREER) ? FILE_LABEL_CAREER
                           : (label == LABEL_CUSTOM_STORIES ? FILE_LABEL_CUSTOM_STORIES : FILE_LABEL_ROSTER_GROUPS);
        // QA-10 / QA-16: variant = 0u uses the row's own stock RowStyle (0x05 = 80x20), matching stock rows 1:1.
        draw_picture_row(static_cast<u32>(display_list), r.addr(), pic_file, 0u);
        const nm::view::GfxView g(static_cast<P<void>>(dl_in.next()));
        g.w0_u() = 0xDF000000u; g.w1_u() = 0u;
        dl_in.next() = g[1].ptr();
        return;
    }
    if (label >= native::kImportedBeltLabelBase && label < native::kImportedBeltLabelBase + 32u) {
        const int32_t title_idx = native::kImportedBeltBase + static_cast<int32_t>(label - native::kImportedBeltLabelBase);
        const u16 pic_file = native::belts_row_label_file_for_index(title_idx);
        const nm::view::GfxCursorView dl_in(display_list);
        if (pic_file != 0u) {
            S.drawn++;
            // QA-11: variant = 0u matches stock Screen 12 belt rows' exact RowStyle quad (80x20).
            draw_picture_row(static_cast<u32>(display_list), r.addr(), pic_file, 0u);
        }
        const nm::view::GfxView g(static_cast<P<void>>(dl_in.next()));
        g.w0_u() = 0xDF000000u; g.w1_u() = 0u;
        dl_in.next() = g[1].ptr();
        return;
    }
    int value = 0;
    const int k = (label & 0xFF00u) == 0x8500u && M().loaded ? menus::kind_of_label(label, &value) : -1;
    // (QA: a row of screen 7 drawn on a page it is not on -- not its own on a page of ours, or a label of ours on a stock page)
    const u32 rows7 = static_cast<P<void>>(match_record().rows()).a;
    if (screen() == MATCH_SCREEN && r.addr() >= rows7 && r.addr() < rows7 + ROW * (u32)MATCH_ROWS && !(r.flags() & 0xFu) && r.alpha()) {
        const int i = (int)((r.addr() - rows7) / ROW);
        if (S.up >= 0 && i >= S.base && label != S.expect[i]) S.wrong_ours++;
        if (S.up < 0 && k >= 0) S.wrong_stock++;
    }
    if (k < 0) { native::orig_draw_menu_row(display_list, row, arg2, arg3); return; }
    const Kind& K = M().kinds[(size_t)k];
    S.drawn++;
    // as the game's dispatcher does for a picture row: the drawer, then the end of the row's list (not the row's own list)
    const nm::view::GfxCursorView dl_in(display_list);
    draw_picture_row(static_cast<u32>(display_list), r.addr(), (u16)(K.file + (K.setting() ? value : 0)), K.variant);
    const nm::view::GfxView g(static_cast<P<void>>(dl_in.next()));
    g.w0_u() = 0xDF000000u; g.w1_u() = 0u;
    dl_in.next() = g[1].ptr();
    if ((S.drawn & 63u) == 1u) state_word();
}

bool menus_is_large_tag_match() {
    if ((nm::match_type() & 2) == 0) return false;
    if (native::survivor_armed_direct() != 0) return true;
    if (S.request == Request::survivor || S.request == Request::tag_team) return true;
    if (native::slots_is_live() && native::slots_competitors() > 4) return true;
    return false;
}

}  // namespace native
