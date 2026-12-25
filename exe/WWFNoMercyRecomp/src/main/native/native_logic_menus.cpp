// native_logic_menus.cpp -- native menu routing helpers, Custom Story list, overlay/menu-system
// services, match step pace, and CPU/sprite/preset hooks migrated from mod/src/logic.c.
//
// Overview:
//   - Menu navigation: change screen, choose a row action, confirm the highlighted row.
//   - Championship-page extensions: Royal Rumble, Survival, Custom Story and Versus rows are
//     grafted onto the page by rewriting the game's row definitions and label table.
//   - Custom Story list: a paged list of story titles (or an error explanation) shown in place of
//     the championship rows, with text labels rendered into guest textures.
//   - Shared menus block, per-frame survivor/lumberjack arming, demo label removal, unlocks,
//     story-card skipping, extra match steps for arcade speed, QA sprite probes and CPU hooks.
// M_* slots are guest addresses supplied by exp_menus_share and accessed through M()/rS32()/wS32().
#include "native_logic_menus.h"
#include "native_hiac.h"
#include "native_direct_call.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_globals.h"
#include "nm_views.h"

#include <cstdint>
#include <cstdio>
#include <cstring>

#include "librecomp/helpers.hpp"
#include "librecomp/overlays.hpp"
#include "lifted_overrides.h"
#include "native_logic_rt.h"
#include "native_logic_rumble.h"
#include "native_logic_settings.h"
#include "native_slots.h"
#include "native_story_rt.h"

void arcade_menus_share_native(uint32_t at, uint32_t bytes);

extern "C" {
void func_80114514(uint8_t* rdram, recomp_context* ctx);
}

namespace native {
void movex_chain_step_direct(void);
void gameplay_set_fast_getup_direct(int on);
void gameplay_rumble_ai_direct(int32_t slot, bool enabled);
s32 hooks_sprite_request(s32 text, s32 x, s32 y, s32 key, s32 flags);
}  // namespace native

namespace {

// True when p lies inside the game's RDRAM address range.
inline bool game_ptr(u32 p) { return p >= nm::consts::Memory::kRdramMin && p < nm::consts::Memory::kReadableEnd; }

static_assert(nm::view::MenuRowView::kStride == nm::consts::RecordSize::kMenuRow);

constexpr u32 SIG_TITLE           = 0x27BDFFB8u;
constexpr u32 NM_MENU_STRIDE      = 0x138u;
constexpr s32 SEQ_LOAD_PAGE       = 0x71;
constexpr s32 SFX_MENU_CONFIRM    = 0x402;

constexpr int SCR_TITLE           = 0;
constexpr int SCR_MULTIPLAY       = 2;
constexpr int SCR_EXHIBITION      = static_cast<int>(nm::consts::MenuScreenId::kMatchType);
constexpr int SCR_CHAMPIONSHIP    = 22;
constexpr int SCR_STORY_CARD      = 23;
constexpr int SCR_SELECT          = 26;
constexpr int SCR_SELECT_2        = 27;
constexpr int SCR_MATCH           = static_cast<int>(nm::consts::MenuScreenId::kEntrance);

constexpr int ATTRACT             = 0;
constexpr int PLAY                = 1;
constexpr int GM_STORY            = 1;
constexpr int G_NONE              = 0;
constexpr int G_VERSUS            = 2;

constexpr u16 BTN_A               = 0x8000u;

constexpr u32 CHAMP_FREE_ROW      = 7u;
constexpr u32 CHAMP_FREE_DEF      = nm::addr::champ_free_mode_def;
constexpr u16 LABEL_GBC           = 0x8517u;
constexpr u16 LABEL_ROYAL_RUMBLE  = 0x8502u;
constexpr u16 ACT_GBC             = 0x0428u;

constexpr u32 CHAMP_SURV_ROW      = 9u;
constexpr u32 CHAMP_SURV_DEF      = nm::addr::champ_survival_mode_def;
constexpr u32 CHAMP_TAG_DEF       = nm::addr::champ_tag_def;
constexpr u16 LABEL_COMPLETE      = 0x8519u;
constexpr u16 LABEL_SURVIVAL      = 0x850Au;

constexpr u32 CHAMP_CUSTOM_ROW    = 8u;
constexpr u32 CHAMP_CUSTOM_DEF    = nm::addr::champ_custom_mode_def;
constexpr u32 CHAMP_WORLD_DEF     = nm::addr::champ_world_def;
constexpr u32 CHAMP_WOMENS_DEF    = nm::addr::champ_womens_def;
constexpr u32 CHAMP_HARDCORE_DEF  = nm::addr::champ_hardcore_def;
constexpr u16 LABEL_BELT          = 0x8518u;
constexpr u16 LABEL_CUSTOM        = 0x8517u;
constexpr u16 LABEL_CUSTOM_REG    = 0x852Fu;

constexpr u16 FILE_LABEL_CUSTOM   = 0x4C57u;
constexpr u16 FILE_LABEL_VERSUS   = 0x4C58u;
constexpr u32 FILE_STORY_LABEL0   = 0x4E00u;
constexpr int STORY_LABELS_N      = 32;
constexpr int LIST_ROWS           = 8;
constexpr u16 LIST_LABEL0         = 0x8525u;
constexpr u32 STORY_TEXT_STYLE    = 0x8001u; // 22px proportional menu font (0x4477), no 6-pass heavy halo

constexpr int LIST_PAGE_ROWS_MAX  = 11;

constexpr u8  CHAMP_ROWS_ROM      = 10u;
constexpr u32 CHAMP_VERSUS_ROW    = 10u;
constexpr u32 CHAMP_VERSUS_DEF    = nm::addr::fighting_style_row_label_texts;
constexpr u32 CARD_DEFS_BYTES     = 3u * 0x16u;
constexpr u16 LABEL_VERSUS        = 0x852Du;

constexpr u32 MENUS_BLOCK_BYTES   = 0x200u;

constexpr u32 NM_FLAG_ATTRACT     = nm::consts::MatchFlags::kBit2000000;

constexpr u32 NM_UNLOCK_BYTES     = 25u;

constexpr u32 SPR_PRESS_START     = 0x1000000Fu;
constexpr u32 SPR_CENTER          = 0x0C00u;
constexpr u32 SPR_FADE_NONE       = 0x0001u;

constexpr s32 RULES_SLOT_RUMBLE   = 13;
constexpr u8  rr_rules_default[12] = { 0x0D, 0x00, 0x00, 0x01, 0x01, 0x01, 0x01, 0x01, 0x00, 0x00, 0x00, 0x00 };

constexpr int CARD_SKIP           = 0;
constexpr int CARD_PRESS_A        = 1;
constexpr int CARD_PLAYER         = 2;

// Shared RDRAM addresses table (must match logic_menus_share() in mod/src/logic.c!)
enum MIdx : u32 {
    M_DBG_NO_LOAD_ROUTE = 0,
    M_SFX_PENDING,
    M_LIST_ON,
    M_LIST_TOP,
    M_LIST_PICK_PENDING,
    M_LIST_BACK_PENDING,
    M_LIST_WHY,
    M_CUSTOM_STORY,
    M_CUSTOM_LAUNCH,
    M_SP_CUSTOM,
    M_STORY_TEX,
    M_STORY_TEX_OK,
    M_LABEL_CUSTOM_STORY,
    M_LABEL_SURVIVOR,
    M_LABEL_LJ_COUNT,
    M_DBG_LIST_LABEL,
    M_CARD_DEFS,
    M_DBG_PASSIVE,
    M_MENUS_BLOCK,
    M_SV_SIZE,
    M_SV_PICK,
    M_SV_PICK_B,
    M_LJ_COUNT,
    M_LJ_PICK,
    M_LJ_VARIANT,
    M_FAST_GETUP,
    M_SV_MENU,
    M_LJ_MENU,
    M_MP_LJ_ROW,
    M_MP_SV_ROW,
    M_LJ_ROW_SHOWN,
    M_SV_ROW_SHOWN,
    M_SV_MC,
    M_SV_MP,
    M_LJ_MC,
    M_LJ_MP,
    M_DBG_LJ_REG,
    M_DBG_SV_REG,
    M_UNLOCK_ALL,
    M_CARD_CONFIRMED,
    M_SCR_STABLE,
    M_CARD_TALLY,
    M_DBG_CARD_NEXT,
    M_INJECT_BITS,
    M_INJECT_FRAMES,
    M_ARCADE_SPEED,
    M_SPEED_BOOST,
    M_DBG_MATCH_STEPS,
    M_DBG_MATCH_EXTRA,
    M_GOAL,
    M_LEAVE_FAST,
    M_GOAL_WAIT,
    M_SHORT_MENUS,
    M_PHASE,
    M_GAME_MODE,
    M_CONT_PLAYER,
    M_FRAME_NO,
    M_QA_MODES,
    M_QA_PRESS_START_OK,
    M_QA_PS_SHOWN,
    M_SAYS,
    M_N_SAYS,
    M_QA_ON,
    M_QA_RULES,
    M_DBG_RUMBLE_RULES_DEFAULT,
    M_DBG_NO_RUMBLE_AI,
    M_SCRATCH,
    M_COUNT
};

u32 g_ptrs[M_COUNT]{};
bool g_ready = false;

// Guest address stored in shared-menu slot i.
inline u32 M(MIdx i) { return g_ptrs[i]; }
// Read the signed 32-bit shared variable in slot i.
inline s32 rS32(MIdx i) { return static_cast<s32>(nm::ref<s32>(g_ptrs[i])); }
// Write the signed 32-bit shared variable in slot i.
inline void wS32(MIdx i, s32 v) { nm::ref<s32>(g_ptrs[i]) = v; }
// Read the unsigned 32-bit shared variable in slot i.
inline u32 rU32(MIdx i) { return static_cast<u32>(nm::ref<u32>(g_ptrs[i])); }
// Write the unsigned 32-bit shared variable in slot i.
inline void wU32(MIdx i, u32 v) { nm::ref<u32>(g_ptrs[i]) = v; }

// Host-only scratch state for menu helpers & hooks
u16 g_custom_lend_was[2]{};
int g_custom_lent = 0;
u8  g_story_tried[STORY_LABELS_N]{};
int g_story_slot_entry[LIST_ROWS]{ -1, -1, -1, -1, -1, -1, -1, -1 };
int g_story_slot_why[LIST_ROWS]{ -2, -2, -2, -2, -2, -2, -2, -2 };
int g_why_n = 0;
char g_why_line[8][26]{};
u16 g_list_was_label[LIST_PAGE_ROWS_MAX]{};
u16 g_list_was_flags[LIST_PAGE_ROWS_MAX]{};
u16 g_list_saved[LIST_ROWS][2]{};
int g_list_saved_ok = 0;
u8  g_list_was_cursor = 0;
int g_exh_fix_frames = 0;
u32 g_menus_seq_seen = 0;
int g_menus_armed_sv = 0;
int g_menus_armed_lj = 0;
int g_fast_getup_sent = -1;
int g_step_acc = 0;
int g_step_extra = 0;
u32 g_page_last = 0;
int g_page_frames = 0;
u32 g_qa_ps_req = 0, g_qa_ps_draws = 0, g_qa_ps_alpha = 0, g_qa_ps_frame = 0;
u32 g_qa_ps_cmin = 0xFFFFFFFFu, g_qa_ps_cmax = 0;
u32 g_qa_preset_dst = 0;
s32 g_rules_preset_e = 0;
s32 g_cpu_slot = -1;

// Typed view of the menu record for a front-end screen.
inline nm::view::MenuScreenView menu_record(int screen) {
    return nm::view::MenuScreenView(nm::addr::menu_records + static_cast<u32>(screen) * NM_MENU_STRIDE);
}
// Typed view of the picture-table entry (file, variant) for a row label id (indexed by its low byte).
inline nm::view::U16PairView label_entry(u32 l) {
    return nm::view::U16PairView(nm::addr::menu_row_picture_table + 4u * (l & 0xFFu));
}
// Typed view of the row-definition table entry (definitions pointer, row count) for a screen.
inline nm::view::PageEntryView page_entry(int s) {
    return nm::view::PageEntryView(nm::addr::menu_screen_row_definitions + 8u * static_cast<u32>(s));
}
// Address at offset o inside the shared menus block.
inline u32 MB(u32 o) { return M(M_MENUS_BLOCK) + o; }

// 1 when the title/menu overlay code is loaded (signature word check).
inline int title_loaded() { return static_cast<u32>(nm::ref<u32>(nm::addr::title_screen_sig_addr)) == SIG_TITLE ? 1 : 0; }
// 1 when the front-end menus are active (title code loaded and game mode 0).
inline int in_menus() { return title_loaded() && static_cast<s32>(nm::front_end_mode()) == 0 ? 1 : 0; }
// 1 for either wrestler-select screen.
inline int is_select(int scr) { return (scr == SCR_SELECT || scr == SCR_SELECT_2) ? 1 : 0; }

// 1 while the front end is in its load-page sequence steps (unless the debug bypass is set).
inline int menus_loading() {
    if (rS32(M_DBG_NO_LOAD_ROUTE)) return 0;
    const s32 st = static_cast<s32>(nm::front_end_sequence());
    return (st == SEQ_LOAD_PAGE || st == SEQ_LOAD_PAGE + 1) ? 1 : 0;
}

// Queue a button press on the shared menu pad for the next three pad polls.
inline void inject_press(u16 bits) {
    nm::ref<u16>(M(M_INJECT_BITS)) = bits;
    wS32(M_INJECT_FRAMES, 3);
}

// ---- Menu change / confirm / choose ----

// Switch the front end to screen `next`. Screens that need assets go through the game's
// load-page sequence; otherwise the target page's own initialiser is run and the screen id set.
void menu_change_impl(int next) {
    if (!g_ready) return;
    const s16 cur = static_cast<s16>(nm::menu_screen());
    if (next < 0 || next == cur) return;
    // Heavy pages (story card, versus card, select screens, ...) are opened via the loader sequence.
    if (!rS32(M_DBG_NO_LOAD_ROUTE) && static_cast<s16>(nm::screen_changed()) != 0 &&
        (next == 8 || next == 23 || next == 25 || next == 26 || next == 27)) {
        if (next == 25) { native::gea_init_vs_card(1); }
        if (next == 26 || next == 27) { native::roster_select_init_page(next, 1); }
        nm::page_to_open() = static_cast<s16>(next);
        nm::front_end_sequence() = SEQ_LOAD_PAGE;
        if (rS32(M_SFX_PENDING) < 0) wS32(M_SFX_PENDING, SFX_MENU_CONFIRM);
        return;
    }
    // Light pages: run the per-screen initialiser the game would have run, then switch directly.
    const nm::view::MenuScreenView rec_cur = menu_record(cur);
    const nm::view::MenuScreenView rec_next = menu_record(next);
    if (static_cast<s16>(nm::screen_changed()) != 0 && static_cast<u32>(next - 2) < 0x29u) {
        switch (next) {
        case 2: case 3: case 4:
            native::otf_open_main_menu_page(next);
            nm::screen_history_count() = 0;
            break;
        case 7: native::menus_init_match_page(); break;
        case 5:
            native::lkd_build_arena_rows();
            rec_cur.moving() = 0u;
            nm::ref<u32>(nm::addr::frontend_screen_bone_state) = 0u;
            break;
        case 14: native::gta_init_menu_screen_14(); break;
        case 26: case 27: native::roster_select_init_page(next, 0); break;
        case 17: {
            native::maf_init_menu_screen_17();
            const u32 v = static_cast<u8>(nm::sound_mode_option());
            nm::ref<u32>(nm::addr::menu_sound_state) = v;
            native::sh_set_stereo(static_cast<s32>(v == 0 ? 1 : 0));
            break;
        }
        case 37: {
            const nm::view::MenuRowView row3 = nm::view::MenuRowView(rec_next.rows())[3];
            if (static_cast<s16>(nm::card_matches_in_use()) == 0) row3.flags() = static_cast<u16>(static_cast<u16>(row3.flags()) | 1u);
            else row3.flags() = static_cast<u16>(static_cast<u16>(row3.flags()) & 0xFFF0u);
            break;
        }
        case 21: native::caa_init_rules_page(); break;
        case 20: native::ctrl_init_button_layout_page(); break;
        case 33: native::gea_init_parts_page(); break;
        case 34: native::lkd_init_moves_page(); break;
        case 25:
            native::gea_init_vs_card(1);
            nm::save_screen_kind() = 0;
            break;
        case 22: native::hfs_init_championship_list(); break;
        case 42: nm::view::MenuScreenView(nm::addr::menu_records)[42].cursor() = 0; break;
        default: break;
        }
    }
    nm::menu_screen() = static_cast<s16>(next);
}

// Run a menu action on a specific row of a screen through the game's own action handler, then
// follow the screen change it returns. Returns the next screen id, or -1 if the page has no rows.
int menu_choose_impl(int screen, int item_index, int action) {
    if (!g_ready) return -1;
    const nm::view::MenuScreenView rec = menu_record(screen);
    nm::view::MenuRowView rows(rec.rows());
    if (!game_ptr(rows.addr())) {
        if (screen >= 2 && screen <= 4) { native::otf_open_main_menu_page(screen); }
        rows = nm::view::MenuRowView(rec.rows());
        if (!game_ptr(rows.addr())) return -1;
    }
    const u32 item = rows[item_index].addr();
    const s32 next = native::hooks_menu_action(action, static_cast<s32>(rec.addr()), static_cast<s32>(item));
    nm::screen_changed() = 1;
    if (next >= 0 && next < 0x40) menu_change_impl(next);
    return next;
}

// Confirm a row as if the player pressed A on it: index < 0 means the current cursor row. The
// row's own action id is read from its definition. Returns the next screen or -1.
int menu_confirm_impl(int screen, int index) {
    if (!g_ready) return -1;
    const nm::view::MenuScreenView rec = menu_record(screen);
    const nm::view::MenuRowView rows(rec.rows());
    if (!game_ptr(rows.addr())) return -1;
    const int cursor = index < 0 ? static_cast<int>(static_cast<u8>(static_cast<s16>(rec.cursor()))) : index;
    const nm::view::MenuRowDefView def(rows[cursor].def());
    if (!game_ptr(def.addr())) return -1;
    return menu_choose_impl(screen, cursor, static_cast<int>(static_cast<u16>(static_cast<s16>(def.action()))));
}

// Find the row on `screen` whose definition carries `action` (first 16 rows) and choose it.
// Returns the next screen or -1 if no such row exists.
int menu_choose_action_impl(int screen, int action) {
    if (!g_ready) return -1;
    const nm::view::MenuRowView rows(menu_record(screen).rows());
    if (!game_ptr(rows.addr())) return -1;
    for (int i = 0; i < 16; i++) {
        const nm::view::MenuRowDefView def(rows[i].def());
        if (!game_ptr(def.addr())) return -1;
        if (static_cast<u16>(static_cast<s16>(def.action())) == static_cast<u16>(action)) {
            return menu_choose_impl(screen, i, action);
        }
    }
    return -1;
}

// ---- Exhibition tabs & Championship list extensions ----

// Arcade mode: scan the exhibition tab table for the "BELT" tab (value 12) and move it off-screen
// by setting its position word to 0x400.
void tabs_without_belt_impl() {
    if (!native::logic_nm_arcade() || !title_loaded()) return;
    for (u32 a = nm::addr::nm_tab_table; a < nm::addr::nm_tab_table_end; a += 4u) {
        if (static_cast<u32>(nm::ref<u32>(a)) != 0x42454C54u || static_cast<u8>(nm::ref<u8>(a + 4u)) != 0u) continue;
        if (static_cast<s32>(nm::ref<s32>(a + 0x24u)) != 12) continue;
        nm::ref<s32>(a + 0x20u) = 0x400;
    }
}

// Turn the championship page's free-mode row into "Royal Rumble": relabel its definition and the
// live row, and make the row visible if the game had hidden it. Skipped while the story list is up.
void champ_rumble_slot_impl() {
    if (!g_ready) return;
    if (!native::logic_nm_arcade() || !in_menus() || static_cast<s16>(nm::menu_screen()) != SCR_CHAMPIONSHIP || rS32(M_LIST_ON)) return;
    const nm::view::MenuRowDefView d(CHAMP_FREE_DEF);
    if (static_cast<u16>(d.label()) == LABEL_GBC) d.label() = LABEL_ROYAL_RUMBLE;
    if (static_cast<u16>(d.label()) != LABEL_ROYAL_RUMBLE) return;
    const nm::view::MenuRowView rows(menu_record(SCR_CHAMPIONSHIP).rows());
    if (!game_ptr(rows.addr())) return;
    const nm::view::MenuRowView row = rows[CHAMP_FREE_ROW];
    if (static_cast<P<void>>(row.def()).a != d.addr()) return;
    row.label() = LABEL_ROYAL_RUMBLE;
    if (static_cast<u8>(row.flags_hi())) {
        row.flags_hi() = 0u;
        row.alpha() = 0xFFu;
        row.unlit() = 0x80u;
    }
}

// Rewrite the unused "complete" row definition into a Survival row (position, cursor links, label,
// action) and link the neighbouring rows' up/down navigation to it. Arcade mode only.
void champ_survival_defs_impl() {
    if (!native::logic_nm_arcade() || !title_loaded()) return;
    const nm::view::MenuRowDefView d(CHAMP_SURV_DEF);
    const nm::view::MenuRowDefView free_def(CHAMP_FREE_DEF);
    const nm::view::MenuRowDefView tag_def(CHAMP_TAG_DEF);
    const u16 free_lbl = static_cast<u16>(free_def.label());
    if (static_cast<u16>(d.label()) != LABEL_COMPLETE ||
        (free_lbl != LABEL_GBC && free_lbl != LABEL_ROYAL_RUMBLE)) return;
    d.x() = 0x46;
    d.y() = 0x30;
    d.up() = 7u;
    d.down() = 1u;
    d.left() = 6u;
    d.right() = 6u;
    d.label() = LABEL_SURVIVAL;
    d.style() = 0x12u;
    d.action() = static_cast<s16>(ACT_GBC);
    free_def.down() = static_cast<u8>(CHAMP_SURV_ROW);
    tag_def.up() = static_cast<u8>(CHAMP_SURV_ROW);
}

// Regular (non-arcade) game: turn the spare belt row definition into the Custom Story row placed
// below the women's title row, and link the adjacent rows to it. Needs at least one story.
void champ_custom_defs_regular_impl() {
    if (!g_ready || !title_loaded() || rS32(M_CUSTOM_STORY) <= 0 || native::story_count_direct() <= 0) return;
    const nm::view::MenuRowDefView d(CHAMP_CUSTOM_DEF);
    const nm::view::MenuRowDefView womens_def(CHAMP_WOMENS_DEF);
    const nm::view::MenuRowDefView hardcore_def(CHAMP_HARDCORE_DEF);
    const nm::view::MenuRowDefView world_def(CHAMP_WORLD_DEF);
    if (static_cast<u16>(d.label()) != LABEL_BELT) return;
    d.x() = static_cast<s16>(womens_def.x());
    d.y() = static_cast<s16>(static_cast<s16>(womens_def.y()) +
        (static_cast<s16>(womens_def.y()) - static_cast<s16>(hardcore_def.y())));
    d.up() = 6u;
    d.down() = 0u;
    d.left() = static_cast<u8>(CHAMP_CUSTOM_ROW);
    d.right() = static_cast<u8>(CHAMP_CUSTOM_ROW);
    d.label() = LABEL_CUSTOM_REG;
    d.style() = static_cast<u8>(womens_def.style());
    d.action() = static_cast<s16>(ACT_GBC);
    womens_def.down() = static_cast<u8>(CHAMP_CUSTOM_ROW);
    world_def.up() = static_cast<u8>(CHAMP_CUSTOM_ROW);
}

// QA-15: In Regular mode Championship (Screen 22) is restored as the pure stock standalone mode;
// Custom Stories lives directly under Single Play (Row 4) without mutating Championship row defs
// or lending PICTURE_TABLE[0x2F]. Arcade mode keeps its existing Championship Custom Story row.
void custom_label_lend_impl() {
    if (!native::logic_nm_arcade()) {
        if (g_custom_lent) {
            if (title_loaded()) {
                const nm::view::U16PairView custom_lbl = label_entry(LABEL_CUSTOM_REG);
                custom_lbl.first() = g_custom_lend_was[0];
                custom_lbl.second() = g_custom_lend_was[1];
            }
            g_custom_lent = 0;
        }
        return;
    }
}

// Install the Custom Story row definition on Screen 22 (Arcade mode only; Regular mode keeps
// Championship 100% stock standalone and puts Custom Stories as a sibling item under Single Play).
void champ_custom_defs_impl() {
    if (!g_ready || !title_loaded()) return;
    if (!native::logic_nm_arcade()) return;
    if (rS32(M_CUSTOM_STORY) <= 0 || native::story_count_direct() <= 0) return;
    const nm::view::MenuRowDefView d(CHAMP_CUSTOM_DEF);
    const nm::view::MenuRowDefView surv_def(CHAMP_SURV_DEF);
    const nm::view::MenuRowDefView womens_def(CHAMP_WOMENS_DEF);
    const nm::view::MenuRowDefView hardcore_def(CHAMP_HARDCORE_DEF);
    const nm::view::MenuRowDefView world_def(CHAMP_WORLD_DEF);
    if (static_cast<u16>(d.label()) != LABEL_BELT ||
        static_cast<u16>(surv_def.label()) != LABEL_SURVIVAL) return;
    d.x() = static_cast<s16>(womens_def.x());
    d.y() = static_cast<s16>(static_cast<s16>(womens_def.y()) +
        (static_cast<s16>(womens_def.y()) - static_cast<s16>(hardcore_def.y())));
    d.up() = 6u;
    d.down() = 0u;
    d.left() = static_cast<u8>(CHAMP_SURV_ROW);
    d.right() = static_cast<u8>(CHAMP_SURV_ROW);
    d.label() = LABEL_CUSTOM;
    d.style() = static_cast<u8>(womens_def.style());
    d.action() = static_cast<s16>(ACT_GBC);
    const nm::view::U16PairView custom_lbl = label_entry(LABEL_CUSTOM);
    custom_lbl.first() = FILE_LABEL_CUSTOM;
    custom_lbl.second() = static_cast<u16>(label_entry(0x8516u).second());
    womens_def.down() = static_cast<u8>(CHAMP_CUSTOM_ROW);
    world_def.up() = static_cast<u8>(CHAMP_CUSTOM_ROW);
    surv_def.left() = static_cast<u8>(CHAMP_CUSTOM_ROW);
    surv_def.right() = static_cast<u8>(CHAMP_CUSTOM_ROW);
}

// 1 when the Custom Story row is installed for the current mode, enabled, and stories exist.
int custom_row_on_impl() {
    if (!g_ready || !native::logic_nm_arcade()) return 0;
    return (static_cast<u16>(nm::view::MenuRowDefView(CHAMP_CUSTOM_DEF).label()) == LABEL_CUSTOM &&
            rS32(M_CUSTOM_STORY) > 0 && native::story_count_direct() > 0) ? 1 : 0;
}

bool g_list_from_single_play = false;

// ---- Custom Story list UI ----

// Text for list entry i: a story title normally, or a line of the error explanation when the
// list is showing why a story cannot start.
const char* list_text(int i) {
    if (rS32(M_LIST_WHY) < 0) return native::story_title_direct(i);
    return (i >= 0 && i < g_why_n) ? g_why_line[i] : "";
}

// Number of list entries: explanation lines when showing an error, else the story count.
int list_count() {
    return rS32(M_LIST_WHY) >= 0 ? g_why_n : native::story_count_direct();
}

// Word-wrap an error message into at most six lines of 24 characters, followed by the diagnostic log path.
void why_split(const char* e) {
    g_why_n = 0;
    int p = 0, n = 0;
    while (e[n]) n++;
    while (p < n && g_why_n < 6) {
        while (p < n && e[p] == ' ') p++;
        if (p >= n) break;
        int q = (p + 24 < n) ? (p + 24) : n;
        if (q < n) {
            int b = q;
            while (b > p && e[b] != ' ') b--;
            if (b > p) q = b;
        }
        int k = 0;
        for (int j = p; j < q && k < 25; j++) g_why_line[g_why_n][k++] = e[j];
        g_why_line[g_why_n][k] = 0;
        g_why_n++;
        p = q;
    }
    if (p < n && g_why_n == 6) {
        int k = 0;
        while (g_why_line[5][k]) k++;
        if (k > 21) k = 21;
        g_why_line[5][k++] = '.';
        g_why_line[5][k++] = '.';
        g_why_line[5][k++] = '.';
        g_why_line[5][k] = 0;
    }
    if (g_why_n > 0 && g_why_n <= 6) {
        std::snprintf(g_why_line[g_why_n++], 26, "SEE LOG: stories/");
        std::snprintf(g_why_line[g_why_n++], 26, "story_diagnostics.log");
    }
}

// Build the label texture for visible row slot `slot` (0..LIST_ROWS-1) displaying list entry `entry_idx`
// (unbounded). Recycles the visible row texture slots so any number of custom stories render cleanly.
void storylist_make(int slot, int entry_idx) {
    if (!g_ready || slot < 0 || slot >= LIST_ROWS || slot >= STORY_LABELS_N) return;
    const P<u8> tex_ok = nm::ptr<u8>(M(M_STORY_TEX_OK));
    const int cur_why = rS32(M_LIST_WHY);
    if (static_cast<u8>(tex_ok[slot]) && g_story_slot_entry[slot] == entry_idx && g_story_slot_why[slot] == cur_why) return;
    // Release any previously cached sprite texture for this visible row slot before rebuilding.
    if (g_story_slot_entry[slot] != -1 || g_story_tried[slot]) {
        native::ui_release_sprite_file(static_cast<s32>(FILE_STORY_LABEL0 + static_cast<u32>(slot)));
    }
    const u32 t = M(M_STORY_TEX) + static_cast<u32>(slot) * 2096u;
    const char* txt = list_text(entry_idx);
    if (!native::logic_label_text_render(t, txt)) {
        g_story_tried[slot] = 1;
        tex_ok[slot] = 0u;
        g_story_slot_entry[slot] = -1;
        return;
    }
    tex_ok[slot] = 1u;
    g_story_tried[slot] = 0;
    g_story_slot_entry[slot] = entry_idx;
    g_story_slot_why[slot] = cur_why;
}

// Reset the visible-row label cache so every visible row rebuilds cleanly on next draw.
void storylist_invalidate_slots() {
    const P<u8> tex_ok = nm::ptr<u8>(M(M_STORY_TEX_OK));
    for (int k = 0; k < STORY_LABELS_N; k++) tex_ok[k] = 0u;
    for (int k = 0; k < LIST_ROWS; k++) {
        g_story_slot_entry[k] = -1;
        g_story_slot_why[k] = -2;
    }
}

// Row count of the championship page (from the page table), capped at the list maximum.
int champ_rows() {
    const int n = static_cast<int>(static_cast<u8>(page_entry(SCR_CHAMPIONSHIP).count()));
    return n > LIST_PAGE_ROWS_MAX ? LIST_PAGE_ROWS_MAX : n;
}

// Guest pointer to the championship page's live row items, or 0 if not valid.
u32 champ_items() {
    const u32 items = static_cast<P<void>>(menu_record(SCR_CHAMPIONSHIP).rows()).a;
    return game_ptr(items) ? items : 0u;
}

// Fill the championship rows with the visible window of the list: each used row gets a list
// label mapped to that entry's texture file and is shown; unused rows are hidden.
void list_rows_impl(void) {
    if (!g_ready) return;
    const u32 items = champ_items();
    if (!items) return;
    const nm::view::MenuRowView rows(items);
    const int ltop = rS32(M_LIST_TOP);
    int n = list_count() - ltop;
    if (n > LIST_ROWS) n = LIST_ROWS;
    const int page_rows = champ_rows();
    const int dbg_ll = rS32(M_DBG_LIST_LABEL);
    for (int k = 0; k < page_rows; k++) {
        const nm::view::MenuRowView row = rows[k];
        if (k < n) {
            const int i = ltop + k;
            storylist_make(k, i);
            const nm::view::U16PairView lbl = label_entry(LIST_LABEL0 + static_cast<u32>(k));
            lbl.first() = static_cast<u16>(FILE_STORY_LABEL0 + static_cast<u32>(k));
            lbl.second() = 0u; // QA-16: match stock Championship row variant (0 -> RowStyle 80x20)
            row.label() = (dbg_ll == 1) ? static_cast<u16>(0x8510u) : static_cast<u16>(LIST_LABEL0 + k);
            row.flags() = static_cast<u16>(static_cast<u16>(row.flags()) & 0xFFF0u);
        } else {
            row.flags() = static_cast<u16>(static_cast<u16>(row.flags()) | 1u);
        }
    }
}

// Reset the fade value of every championship row so the page fades in again.
void list_fade_in_impl() {
    const u32 items = champ_items();
    if (!items) return;
    const nm::view::MenuRowView rows(items);
    const int page_rows = champ_rows();
    for (int k = 0; k < page_rows; k++) {
        rows[k].alpha() = 0u;
        rows[k].fade_step_59() = 0u;
    }
    const nm::view::MenuScreenView ch = menu_record(SCR_CHAMPIONSHIP);
    ch.ease_value() = 0x88u;
    ch.ease_step() = 0x10u;
}

// Close the story list: clear list/error state and restore the rows' labels and flags and the
// label-table entries saved when it was opened.
void list_close_impl() {
    if (!g_ready || !rS32(M_LIST_ON)) return;
    wS32(M_LIST_ON, 0);
    if (rS32(M_LIST_WHY) >= 0) {
        wS32(M_LIST_WHY, -1);
        storylist_invalidate_slots();
    }
    const u32 items = champ_items();
    const int page_rows = champ_rows();
    if (items) {
        const nm::view::MenuRowView rows(items);
        for (int k = 0; k < page_rows; k++) {
            const nm::view::MenuRowView row = rows[k];
            row.label() = g_list_was_label[k];
            row.flags() = g_list_was_flags[k];
        }
    }
    if (g_list_saved_ok) {
        for (int k = 0; k < LIST_ROWS; k++) {
            const nm::view::U16PairView lbl = label_entry(LIST_LABEL0 + static_cast<u32>(k));
            lbl.first() = g_list_saved[k][0];
            lbl.second() = g_list_saved[k][1];
        }
    }
    g_list_saved_ok = 0;
}

// Open the story list on the championship page: rescan stories, save the rows and label
// entries it will overwrite, show the first page and put the cursor on the first row.
void list_open_impl(void) {
    if (!g_ready) return;
    native::story_rescan_direct();
    storylist_invalidate_slots();
    const u32 items = champ_items();
    if (native::story_count_direct() <= 0 || !items) return;
    const nm::view::MenuRowView rows(items);
    const int page_rows = champ_rows();
    for (int k = 0; k < page_rows; k++) {
        const nm::view::MenuRowView row = rows[k];
        g_list_was_label[k] = static_cast<u16>(row.label());
        g_list_was_flags[k] = static_cast<u16>(row.flags());
    }
    for (int k = 0; k < LIST_ROWS; k++) {
        const nm::view::U16PairView lbl = label_entry(LIST_LABEL0 + static_cast<u32>(k));
        g_list_saved[k][0] = static_cast<u16>(lbl.first());
        g_list_saved[k][1] = static_cast<u16>(lbl.second());
    }
    g_list_saved_ok = 1;
    const nm::view::MenuScreenView champ_rec = menu_record(SCR_CHAMPIONSHIP);
    g_list_was_cursor = static_cast<u8>(static_cast<s16>(champ_rec.cursor()));
    wS32(M_LIST_TOP, 0);
    wS32(M_LIST_ON, 1);
    list_rows_impl();
    list_fade_in_impl();
    champ_rec.cursor() = 0;
    if (rS32(M_SFX_PENDING) < 0) wS32(M_SFX_PENDING, SFX_MENU_CONFIRM);
}

// Switch the list between story titles and the explanation of why story i cannot start
// (i < 0 returns to the titles, restoring the page and cursor the player came from).
// All label textures are invalidated and released so they are rebuilt with the new text.
void why_show_impl(int i) {
    char e[384]{};
    const int was = rS32(M_LIST_WHY);
    if (i >= 0) {
        native::story_error_direct(i, e, static_cast<int>(sizeof(e)));
        if (!e[0]) std::snprintf(e, sizeof(e), "Story could not be loaded (pack too large or invalid).");
        why_split(e);
        if (!g_why_n) return;
    }
    wS32(M_LIST_WHY, i);
    storylist_invalidate_slots();
    for (int k = 0; k < LIST_ROWS; k++) {
        native::ui_release_sprite_file(static_cast<s32>(FILE_STORY_LABEL0 + static_cast<u32>(k)));
    }
    const int ltop = i >= 0 ? 0 : (was / LIST_ROWS) * LIST_ROWS;
    wS32(M_LIST_TOP, ltop);
    list_rows_impl();
    list_fade_in_impl();
    menu_record(SCR_CHAMPIONSHIP).cursor() = static_cast<s16>(i >= 0 ? 0 : (was - ltop));
}

void list_open_from_single_play_impl(void) {
    if (!g_ready) return;
    g_list_from_single_play = true;
    list_open_impl();
}

// Back out of the list: leave the explanation view first, otherwise close the list.
// When opened from Single Play -> Custom Stories (QA-15), return directly to Single Play
// (Screen 3, cursor on Row 3 "Custom Stories") instead of exposing the Championship belt list.
void list_back_impl(void) {
    if (!g_ready) return;
    if (rS32(M_LIST_WHY) >= 0) { why_show_impl(-1); return; }
    const bool to_sp = g_list_from_single_play;
    g_list_from_single_play = false;
    list_close_impl();
    if (to_sp) {
        nm::menu_sound() = 0x403;
        nm::screen_changed() = 1;
        menu_change_impl(3);
        menu_record(3u).cursor() = 3; // Single Play row 3 = Custom Stories
        return;
    }
    list_fade_in_impl();
    menu_record(SCR_CHAMPIONSHIP).cursor() = static_cast<s16>(g_list_was_cursor);
}

// Player picked list entry i. Dismisses an explanation, shows one if the story is not
// startable (belt 7), otherwise starts the story and confirms its belt row to launch it.
void custom_open_impl(int i) {
    if (!g_ready) return;
    if (rS32(M_LIST_WHY) >= 0) { why_show_impl(-1); return; }
    const int belt = native::story_belt_direct(i);
    if (belt == 7) { why_show_impl(i); return; }
    if (!native::story_start_builtin_direct(i)) { why_show_impl(i); return; }
    wS32(M_SP_CUSTOM, 1);
    list_close_impl();
    menu_record(SCR_CHAMPIONSHIP).cursor() = static_cast<s16>(belt);
    menu_confirm_impl(SCR_CHAMPIONSHIP, belt);
    wS32(M_CUSTOM_LAUNCH, 1);
}

// Per-frame Custom Story upkeep: refresh or close the list, act on pending back/pick
// requests, and cancel a launch that has not left the championship page after 400 frames.
void custom_frame_impl(void) {
    if (!g_ready) return;
    if (rS32(M_LIST_ON)) {
        const s16 sc = in_menus() ? static_cast<s16>(nm::menu_screen()) : static_cast<s16>(-1);
        if (sc == SCR_CHAMPIONSHIP) list_rows_impl();
        else if (!menus_loading()) list_close_impl();
    }
    if (rS32(M_LIST_BACK_PENDING)) { wS32(M_LIST_BACK_PENDING, 0); list_back_impl(); }
    const int pick = rS32(M_LIST_PICK_PENDING);
    if (pick >= 0) { wS32(M_LIST_PICK_PENDING, -1); custom_open_impl(pick); }
    int launch = rS32(M_CUSTOM_LAUNCH);
    if (!launch) return;
    const s16 scr = in_menus() ? static_cast<s16>(nm::menu_screen()) : static_cast<s16>(-1);
    if (scr != SCR_CHAMPIONSHIP) { wS32(M_CUSTOM_LAUNCH, 0); return; }
    if (++launch > 400) {
        wS32(M_CUSTOM_LAUNCH, 0);
        native::story_stop_direct();
        wS32(M_SP_CUSTOM, 0);
    } else {
        wS32(M_CUSTOM_LAUNCH, launch);
    }
}

// ---- Single-player Versus row ----

// Arcade mode: add an eleventh "Versus" row to the championship page. The row definition
// slot it takes over held the story-card definitions, which are first copied to a private
// buffer and the story-card page repointed there.
void champ_versus_defs_impl() {
    if (!g_ready || !native::logic_nm_arcade() || !title_loaded()) return;
    const nm::view::PageEntryView card_page = page_entry(SCR_STORY_CARD);
    const nm::view::PageEntryView champ_page = page_entry(SCR_CHAMPIONSHIP);
    const nm::view::MenuRowDefView surv_def(CHAMP_SURV_DEF);
    if (static_cast<P<void>>(card_page.defs()).a != CHAMP_VERSUS_DEF ||
        static_cast<u8>(champ_page.count()) != CHAMP_ROWS_ROM) return;
    if (static_cast<u16>(surv_def.label()) != LABEL_SURVIVAL) return;
    const u32 cdefs = M(M_CARD_DEFS);
    const P<u8> cdefs_p = nm::ptr<u8>(cdefs);
    const P<u8> vs_bytes = nm::ptr<u8>(CHAMP_VERSUS_DEF);
    for (s32 k = 0; k < static_cast<s32>(CARD_DEFS_BYTES); k++) cdefs_p[k] = static_cast<u8>(vs_bytes[k]);
    card_page.defs() = P<void>(cdefs);
    const P<u8> surv_bytes = nm::ptr<u8>(CHAMP_SURV_DEF);
    for (s32 k = 0; k < 0x16; k++) vs_bytes[k] = static_cast<u8>(surv_bytes[k]);
    const nm::view::MenuRowDefView d(CHAMP_VERSUS_DEF);
    const nm::view::MenuRowDefView free_def(CHAMP_FREE_DEF);
    const nm::view::MenuRowDefView womens_def(CHAMP_WOMENS_DEF);
    const nm::view::MenuRowDefView tag_def(CHAMP_TAG_DEF);
    d.y() = static_cast<s16>(static_cast<s16>(surv_def.y()) +
        (static_cast<s16>(surv_def.y()) - static_cast<s16>(free_def.y())));
    d.up() = static_cast<u8>(CHAMP_SURV_ROW);
    d.down() = 1u;
    d.left() = 6u;
    d.right() = 6u;
    d.label() = LABEL_VERSUS;
    d.style() = static_cast<u8>(womens_def.style());
    d.action() = static_cast<s16>(ACT_GBC);
    const nm::view::U16PairView vs_lbl = label_entry(LABEL_VERSUS);
    vs_lbl.first() = FILE_LABEL_VERSUS;
    vs_lbl.second() = static_cast<u16>(label_entry(0x8516u).second());
    surv_def.down() = static_cast<u8>(CHAMP_VERSUS_ROW);
    tag_def.up() = static_cast<u8>(CHAMP_VERSUS_ROW);
    champ_page.count() = static_cast<u8>(CHAMP_ROWS_ROM + 1u);
}

// 1 when the Versus row is installed on the championship page.
int champ_versus_on_impl() {
    return (title_loaded() &&
            static_cast<u8>(page_entry(SCR_CHAMPIONSHIP).count()) > CHAMP_VERSUS_ROW &&
            static_cast<u16>(nm::view::MenuRowDefView(CHAMP_VERSUS_DEF).label()) == LABEL_VERSUS) ? 1 : 0;
}

// Point the Versus row's up/down links at the Custom Story row when present, else row 6.
void versus_links_impl() {
    if (!native::logic_nm_arcade() || !champ_versus_on_impl()) return;
    const u8 to = custom_row_on_impl() ? static_cast<u8>(CHAMP_CUSTOM_ROW) : 6u;
    const nm::view::MenuRowDefView vs_def(CHAMP_VERSUS_DEF);
    vs_def.left() = to;
    vs_def.right() = to;
}

// ---- Menu system share & per-frame ----

// Publish survivor/lumberjack menu settings in the shared menus block (tag 'MNU1'). With
// `tell`, also hands the block to the host; the fast get-up option is sent when it changes.
void menus_share_impl(int tell) {
    if (!g_ready) return;
    nm::ref<u32>(MB(0x00u)) = 0x4D4E5531u;
    nm::ref<u32>(MB(0x04u)) = native::logic_nm_arcade() ? 1u : 0u;
    nm::ref<u32>(MB(0x08u)) = static_cast<u32>(rS32(M_SV_SIZE));
    nm::ref<u32>(MB(0x0Cu)) = static_cast<u32>(rS32(M_SV_PICK));
    nm::ref<u32>(MB(0x10u)) = static_cast<u32>(rS32(M_SV_PICK_B));
    nm::ref<u32>(MB(0x14u)) = static_cast<u32>(rS32(M_LJ_COUNT));
    nm::ref<u32>(MB(0x18u)) = static_cast<u32>(rS32(M_LJ_PICK));
    nm::ref<u32>(MB(0x1Cu)) = static_cast<u32>(rS32(M_LJ_VARIANT));
    if (tell) arcade_menus_share_native(M(M_MENUS_BLOCK), MENUS_BLOCK_BYTES);
    const int fg = rS32(M_FAST_GETUP);
    if (tell || fg != g_fast_getup_sent) {
        g_fast_getup_sent = fg;
        native::gameplay_set_fast_getup_direct(fg);
    }
}

// Called when the menu overlay has been (re)loaded: reinstall the extra championship rows for
// the current mode, republish the menus block, and let the slots, number-page and story
// systems patch the fresh overlay.
void overlay_loaded_impl(void) {
    if (!g_ready) return;
    native::slots_after_direct();
    const int passive = rS32(M_DBG_PASSIVE);
    if (!passive && native::logic_nm_arcade()) {
        champ_survival_defs_impl();
        champ_custom_defs_impl();
        champ_versus_defs_impl();
        versus_links_impl();
    }
    menus_share_impl(1);
    if (!passive) native::logic_number_page_defs();
    native::story_install_direct();
}

// 1 when at least one of the six exhibition rows is visible.
int exh_rows_in() {
    const nm::view::MenuRowView rows(menu_record(SCR_EXHIBITION).rows());
    if (!game_ptr(rows.addr())) return 0;
    for (u32 i = 0; i < 6u; i++) if (static_cast<u8>(rows[i].flags_hi()) == 0u) return 1;
    return 0;
}

// Arcade mode: if the exhibition page has had no visible rows for ten frames, rebuild it
// with the game's page initialiser and reset the cursor.
void exh_rows_fix_impl(void) {
    if (!g_ready || !native::logic_nm_arcade()) return;
    if (!in_menus() || static_cast<s16>(nm::menu_screen()) != SCR_EXHIBITION || menus_loading() || exh_rows_in()) {
        g_exh_fix_frames = 0;
        return;
    }
    if (++g_exh_fix_frames < 10) return;
    {
        native::menus_init_match_page();
    }
    menu_record(SCR_EXHIBITION).cursor() = 0;
    g_exh_fix_frames = 0;
}

// Per-frame menu services: process arming requests from the menus block for the Survivor
// and Lumberjack match types, adjust how many wrestler picks the select screen asks for,
// mirror menu state into shared variables, and pack debug status words.
void menus_frame_impl(void) {
    if (!g_ready) return;
    menus_share_impl(0);
    // A new request sequence number: arm or disarm the special match types.
    const u32 seq = static_cast<u32>(nm::ref<u32>(MB(0x20u)));
    if (seq != g_menus_seq_seen) {
        g_menus_seq_seen = seq;
        const int req = static_cast<int>(static_cast<u32>(nm::ref<u32>(MB(0x24u))));
        const int f2  = static_cast<int>(static_cast<u32>(nm::ref<u32>(MB(0x28u))));
        if (req != 1 && req != 3 && g_menus_armed_sv) { if (native::survivor_armed_direct()) native::survivor_arm_direct(0); g_menus_armed_sv = 0; }
        if (req != 2 && g_menus_armed_lj) { if (native::lumberjack_armed_direct()) native::lumberjack_arm_direct(0); g_menus_armed_lj = 0; }
        if (req == 1) {
            native::survivor_arm_direct(1);
            g_menus_armed_sv = 1;
            if (!f2) native::survivor_menu_set_direct(static_cast<int>(static_cast<u32>(nm::ref<u32>(MB(0x2Cu)))), static_cast<int>(static_cast<u32>(nm::ref<u32>(MB(0x30u)))));
        }
        if (req == 3) {
            // Regular multi-man Tag Team (one fall, elim = 0; 3v3 .. 8v8)!
            native::survivor_arm_direct(2);
            g_menus_armed_sv = 1;
            native::survivor_menu_set_direct(static_cast<int>(static_cast<u32>(nm::ref<u32>(MB(0x2Cu)))), static_cast<int>(static_cast<u32>(nm::ref<u32>(MB(0x30u)))));
        }
        if (req == 2) {
            native::lumberjack_arm_direct(1);
            g_menus_armed_lj = 1;
            if (!f2) native::lumberjack_menu_set_direct(static_cast<int>(static_cast<u32>(nm::ref<u32>(MB(0x34u)))), static_cast<int>(static_cast<u32>(nm::ref<u32>(MB(0x38u)))), static_cast<int>(static_cast<u32>(nm::ref<u32>(MB(0x3Cu)))));
        }
    }
    // Back on a top-level page: nothing special stays armed.
    const int scr = in_menus() ? static_cast<int>(static_cast<s16>(nm::menu_screen())) : -1;
    if (scr == SCR_MULTIPLAY || scr == SCR_TITLE || scr == SCR_CHAMPIONSHIP) {
        if (native::survivor_armed_direct()) native::survivor_arm_direct(0);
        if (native::lumberjack_armed_direct()) native::lumberjack_arm_direct(0);
        native::hiac_set_armed(false);
        g_menus_armed_sv = 0;
        g_menus_armed_lj = 0;
    }
    // On the select screen, replace the game's pick count with the special match's count.
    {
        const int want = native::lumberjack_select_picks_direct();
        if (want && in_menus() && is_select(scr) && !menus_loading() &&
            static_cast<s16>(nm::picks_wanted()) == native::lumberjack_competitors_direct()) {
            nm::picks_wanted() = static_cast<s16>(want);
        }
    }
    {
        const int want = native::survivor_select_picks_direct();
        if (want && in_menus() && is_select(scr) && !menus_loading() &&
            static_cast<s16>(nm::picks_wanted()) == 4) {
            nm::picks_wanted() = static_cast<s16>(want);
        }
        if (!menus_loading()) native::survivor_select_step_direct(in_menus() && is_select(scr) ? 1 : 0, scr);
    }

    // Mirror which special menu is asked for / shown and where its rows sit.
    const u32 asked = static_cast<u32>(nm::ref<u32>(MB(0x40u)));
    const u32 up    = static_cast<u32>(nm::ref<u32>(MB(0x44u)));
    const s32 first = static_cast<s32>(static_cast<u32>(nm::ref<u32>(MB(0x48u))));
    const int lj_m = (asked == 2u) ? 1 : 0;
    const int sv_m = (asked == 1u) ? 1 : 0;
    const int mp_lj = first > 0 ? first : -1;
    const int mp_sv = first > 0 ? first + 1 : -1;
    const int row_shown = (up == 3u && scr == SCR_EXHIBITION) ? 1 : 0;
    wS32(M_LJ_MENU, lj_m);
    wS32(M_SV_MENU, sv_m);
    wS32(M_MP_LJ_ROW, mp_lj);
    wS32(M_MP_SV_ROW, mp_sv);
    wS32(M_LJ_ROW_SHOWN, row_shown);
    wS32(M_SV_ROW_SHOWN, row_shown);
    if (asked) {
        wS32(M_SV_MC, static_cast<s32>(static_cast<u32>(nm::ref<u32>(MB(0x50u)))));
        wS32(M_SV_MP, static_cast<s32>(static_cast<u32>(nm::ref<u32>(MB(0x54u)))));
        wS32(M_LJ_MC, static_cast<s32>(static_cast<u32>(nm::ref<u32>(MB(0x58u)))));
        wS32(M_LJ_MP, static_cast<s32>(static_cast<u32>(nm::ref<u32>(MB(0x5Cu)))));
    }
    // Assemble the lumberjack and survivor debug registers from the state gathered above.
    const int page7 = (scr == SCR_EXHIBITION && !menus_loading()) ? 1 : 0;
    const u32 wrong = static_cast<u32>(nm::ref<u32>(nm::addr::qa_state + 0x2E4u)) != 0u ? 1u : 0u;
    const u32 mp_cur = (scr == SCR_MULTIPLAY) ? (static_cast<u32>(static_cast<u8>(static_cast<s16>(menu_record(SCR_MULTIPLAY).cursor()))) & 0xFu) : 0xFu;
    const u32 pg_cur = page7 ? (static_cast<u32>(static_cast<u8>(static_cast<s16>(menu_record(SCR_EXHIBITION).cursor()))) & 0xFu) : 0xFu;
    int lj_pics = 0;
    const P<u8> sv_pic_p = nm::ptr<u8>(M(M_LABEL_SURVIVOR));
    const int sv_pic = (static_cast<u8>(sv_pic_p[100]) != 0u || static_cast<u8>(sv_pic_p[600]) != 0u) ? 1 : 0;
    const P<u8> lj_cnt_p = nm::ptr<u8>(M(M_LABEL_LJ_COUNT));
    for (s32 k = 48; k < 2096 && !lj_pics; k++) lj_pics = static_cast<u8>(lj_cnt_p[k]) != 0u ? 1 : 0;

    const int lj_mc = rS32(M_LJ_MC), lj_mp = rS32(M_LJ_MP);
    const int sv_mc = rS32(M_SV_MC), sv_mp = rS32(M_SV_MP);
    wU32(M_DBG_LJ_REG,
         static_cast<u32>(mp_lj & 0xF) |
         (static_cast<u32>(lj_m & 1) << 4) |
         (static_cast<u32>(page7 && up == 2u) << 5) |
         (wrong << 6) |
         (static_cast<u32>(lj_pics) << 7) |
         (static_cast<u32>(lj_mc & 0x3F) << 8) |
         (static_cast<u32>(lj_mp & 1) << 14) |
         (mp_cur << 16) |
         ((page7 && up == 2u ? pg_cur : 0xFu) << 20) |
         (static_cast<u32>(native::lumberjack_armed_direct() & 1) << 24) |
         (static_cast<u32>(first > 0) << 25));
    wU32(M_DBG_SV_REG,
         static_cast<u32>(mp_sv & 0xF) |
         (static_cast<u32>(sv_m & 1) << 4) |
         (static_cast<u32>(page7 && up == 1u) << 5) |
         (wrong << 6) |
         (static_cast<u32>(sv_pic) << 7) |
         (static_cast<u32>(sv_mc & 0xF) << 8) |
         (static_cast<u32>(sv_mp & 1) << 12) |
         (static_cast<u32>(native::survivor_armed_direct() & 1) << 13) |
         (static_cast<u32>(first > 0) << 14) |
         ((page7 && up == 1u ? pg_cur : 0xFu) << 16) |
         (mp_cur << 20));
}

// ---- Demo label, unlocks, story card skip ----

// Remove the HUD's demo label during an attract-mode match: find the label quad in its
// display list and replace the list with an end-of-list command.
void demo_label_off_impl() {
    if (!native::logic_nm_arcade()) return;
    if (static_cast<s32>(nm::front_end_mode()) != -6 || !(static_cast<u32>(static_cast<s32>(nm::match_flags())) & NM_FLAG_ATTRACT)) return;
    if (static_cast<u32>(static_cast<s32>(nm::hud_panel_picture_files_alt())) != 0x038E038Cu || static_cast<u16>(nm::match_frames()) == 0xFFFFu) return;
    const nm::view::ModelPartView part(nm::addr::hud_top_left_quad_part);
    const u32 quad = static_cast<u32>(static_cast<s32>(part.block()));
    const u32 list = static_cast<u32>(static_cast<s32>(part.triangle_commands()));
    if (!game_ptr(quad) || !game_ptr(list)) return;
    const nm::view::GfxView dl(list);
    if (static_cast<u32>(dl[0].w0_u()) == 0xDF000000u) return;
    int found = 0;
    for (int i = 0; i < 8; i++) {
        const u32 w0 = static_cast<u32>(dl[i].w0_u());
        const u32 w1 = static_cast<u32>(dl[i].w1_u());
        if ((w0 >> 24) == 0x01u && (w1 & 0xFFFFFFu) == (quad & 0xFFFFFFu)) found = 1;
    }
    if (!found) return;
    dl[0].w0_u() = 0xDF000000u;
    dl[0].w1_u() = 0u;
}

// With the unlock-all setting on, set every unlock flag byte in memory and, while in the
// menus, in the loaded save image as well.
void unlock_everything_impl() {
    if (!g_ready || !rS32(M_UNLOCK_ALL)) return;
    const P<u8> unlocks = nm::ptr<u8>(nm::addr::flag_bits);
    for (s32 i = 0; i < static_cast<s32>(NM_UNLOCK_BYTES); i++) unlocks[i] = 0xFFu;
    if (!in_menus()) return;
    const u32 img = static_cast<u32>(static_cast<s32>(nm::flash_save_image()));
    if (game_ptr(img)) {
        const P<u8> save_unlocks = nm::view::SaveImageView(img).field_ptr<u8>(nm::field::SaveImage::settings);
        for (s32 i = 0; i < static_cast<s32>(NM_UNLOCK_BYTES); i++) save_unlocks[i] = 0xFFu;
    }
    // S_UNLOCK_ALL exposes all 7 Exhibition belts immediately; if a fresh save has all 7 belts
    // still vacant (0), seed default champions once so players don't start with 7 empty belts.
    static bool s_seeded_unlock_titles = false;
    if (!s_seeded_unlock_titles && game_ptr(img)) {
        s_seeded_unlock_titles = true;
        native::gea_load_titles_from_save();
        bool any_holder = false;
        for (s32 t = 0; t < 7; ++t) {
            const u32 rec = nm::addr::title_records + static_cast<u32>(t * 0x34);
            if (static_cast<u8>(nm::view::TitleRecordView(rec).holder()) != 0u) {
                any_holder = true;
                break;
            }
        }
        if (!any_holder) {
            native::glc_fill_default_title_holders(1);
        }
    }
}

// Classify what the story card page is waiting for: CARD_PLAYER (a real choice), CARD_PRESS_A
// (an A press advances it) or CARD_SKIP (can be confirmed automatically). Based on story phase.
int story_card_waits_impl() {
    const u16 ph = static_cast<u16>(nm::story_phase());
    const bool money_on = native::logic_story_money_enabled() != 0;
    if (native::story_active_direct()) return (money_on && ph == 7u) ? CARD_PRESS_A : CARD_SKIP;
    if (ph == 6u) return CARD_PLAYER;
    if (!money_on && (ph == 7u || ph == 8u || ph == 11u)) return CARD_SKIP;
    return (ph == 7u || ph == 10u || ph == 11u) ? CARD_PRESS_A : CARD_SKIP;
}

// Short-menu handling of the story card: leave real choices alone, tap A periodically when a
// press is expected, otherwise confirm the card once and jump the sequence past it.
void story_card_skip_impl(s16 scr, s32 step) {
    if (!g_ready) return;
    if (step == 0x29 || step == 0x6D) return;
    const int w = story_card_waits_impl();
    const int cc = rS32(M_CARD_CONFIRMED);
    const int ss = rS32(M_SCR_STABLE);
    if (!cc && ss >= 4 && w == CARD_PLAYER) {
        return;
    } else if (!cc && ss >= 4 && w == CARD_PRESS_A) {
        if (rS32(M_INJECT_FRAMES) == 0) {
            const int ct = rS32(M_CARD_TALLY) + 1;
            wS32(M_CARD_TALLY, ct);
            if (ct % 20 == 0) inject_press(BTN_A);
        }
    } else if (!cc && ss >= 4) {
        wS32(M_DBG_CARD_NEXT, menu_confirm_impl(scr, 0));
        wS32(M_CARD_CONFIRMED, 1);
        if (step != 44) nm::front_end_sequence() = 41;
        nm::front_end_mode() = -8;
        nm::return_screen() = SCR_STORY_CARD;
        nm::ref<u32>(nm::addr::story_card_skip_flag) = 0u;
        wS32(M_SCR_STABLE, 0);
    }
}

// ---- Match step pace ----

// 1 while a match is actively being played: match mode, in its running state, no scene
// overlay, not finished and not paused.
int match_on() {
    const s32 m = static_cast<s32>(nm::front_end_mode());
    return ((m == -2 || m == -6) &&
            static_cast<s32>(nm::match_phase_counter()) == static_cast<s32>(nm::consts::MatchPhase::kLive) &&
            !(static_cast<u32>(static_cast<s32>(nm::scene_word())) & 2u) &&
            static_cast<s8>(nm::match_done()) == 0 &&
            static_cast<s16>(nm::match_paused()) == 0) ? 1 : 0;
}

// Hook run once per match step. Steps add-on systems, then, with arcade speed on, accumulates
// the speed boost and runs one extra game match step whenever it reaches 100%. Pad edge words
// are cleared around the extra step so a press is not seen twice.
void match_step_impl() {
    if (!g_ready) return;
    if (match_on()) native::movex_chain_step_direct();
    if (native::slots_is_live()) native::slots_step_direct();
    native::apron_audit_step_direct();
    native::teams_taunt_measure_direct();
    if (g_step_extra) return;
    if (!match_on()) { g_step_acc = 0; return; }
    wU32(M_DBG_MATCH_STEPS, rU32(M_DBG_MATCH_STEPS) + 1u);
    if (!rS32(M_ARCADE_SPEED)) { g_step_acc = 0; return; }
    g_step_acc += rS32(M_SPEED_BOOST);
    if (g_step_acc < 100) return;
    g_step_acc -= 100;
    // Save and clear the pad edge words, run the extra step, then restore them.
    u16 edges[4][2]{};
    for (u32 i = 0; i < 4u; i++) {
        const nm::view::ControllerRecordView pad(nm::addr::controller_records + 0xCu * i);
        edges[i][0] = static_cast<u16>(pad.stick_x_u());
        pad.stick_x_u() = 0u;
        edges[i][1] = static_cast<u16>(static_cast<s16>(pad.stick_y()));
        pad.stick_y() = 0;
    }
    g_step_extra = 1;
    wU32(M_DBG_MATCH_EXTRA, rU32(M_DBG_MATCH_EXTRA) + 1u);
    {
        native::hooks_match_step();
    }
    g_step_extra = 0;
    for (u32 i = 0; i < 4u; i++) {
        const nm::view::ControllerRecordView pad(nm::addr::controller_records + 0xCu * i);
        pad.stick_x_u() = edges[i][0];
        pad.stick_y() = static_cast<s16>(edges[i][1]);
    }
}

// ---- Story page wait, menu sprites, QA sprite & rules preset hooks ----

// Decide whether a story page should advance by itself: immediately for a fast versus exit,
// otherwise after 330 consecutive frames on the page when short menus apply. Returns 1 to advance.
int story_page_impl() {
    if (!g_ready || rS32(M_DBG_PASSIVE)) return 0;
    if (static_cast<s32>(nm::front_end_mode()) == 0 && static_cast<s16>(nm::menu_screen()) == SCR_MATCH) return 0;
    if (native::logic_nm_arcade()) {
        if (rS32(M_GOAL) == G_VERSUS && rS32(M_LEAVE_FAST) && rS32(M_GOAL_WAIT) <= 0) return 1;
        if (!rS32(M_SHORT_MENUS)) return 0;
        if (rS32(M_PHASE) != PLAY || rS32(M_GAME_MODE) != GM_STORY || rS32(M_CONT_PLAYER) >= 0 || rS32(M_GOAL) != G_NONE) return 0;
    } else if (!rS32(M_SHORT_MENUS)) {
        return 0;
    }
    const u32 fno = rU32(M_FRAME_NO);
    if (fno - g_page_last > 6u) g_page_frames = 0;
    g_page_last = fno;
    if (++g_page_frames < 330) return 0;
    g_page_frames = 0;
    return 1;
}

// Hide every active sprite-fade entry that shows sprite `id` by zeroing its fade state.
void sprite_hide(u32 id) {
    const u32 t = static_cast<u32>(static_cast<s32>(nm::sprite_fades()));
    if (!game_ptr(t)) return;
    for (int i = 0; i < 0x60; i++) {
        const u32 e = t + static_cast<u32>(i) * 12u;
        const u32 req = static_cast<u32>(nm::ref<u32>(e));
        if (!game_ptr(req)) continue;
        if (static_cast<u32>(static_cast<s32>(nm::view::TextRequestView(req).word_8())) != id) continue;
        nm::ref<s16>(e + 4u) = 0;
        nm::ref<u32>(e + 8u) = 0u;
    }
}

// QA probe: count requests for the PRESS START sprite.
void qa_sprite_request_impl(u32 id) {
    if (!g_ready) return;
    if (rS32(M_QA_MODES) && (id == 0xFu || id == SPR_PRESS_START)) g_qa_ps_req++;
}

// QA probe: count draws of the PRESS START sprite and track its peak alpha and the range of
// the blink counter while it is drawn.
void qa_sprite_draw_impl(u32 req, s32 alpha) {
    if (!g_ready) return;
    if (!rS32(M_QA_MODES) || !game_ptr(req) || static_cast<u32>(static_cast<s32>(nm::view::TextRequestView(req).word_8())) != SPR_PRESS_START) return;
    g_qa_ps_draws++;
    if (static_cast<u32>(alpha) > g_qa_ps_alpha) g_qa_ps_alpha = static_cast<u32>(alpha) & 0xFFu;
    const u32 c = static_cast<u32>(static_cast<s32>(nm::blink_prompt_counter()));
    if (c < g_qa_ps_cmin) g_qa_ps_cmin = c;
    if (c > g_qa_ps_cmax) g_qa_ps_cmax = c;
}

// QA probe, once per second: summarise sprite-cache free slots, the title picture's cache
// state and the PRESS START draw statistics into a shared word, then reset the counters.
void qa_press_start_second_impl() {
    if (!g_ready || !rS32(M_QA_MODES)) return;
    const u32 fno = rU32(M_FRAME_NO);
    if (fno - g_qa_ps_frame < 60u) return;
    g_qa_ps_frame = fno;
    u32 free_n = 0, pic = 0;
    for (u32 e = nm::addr::sprite_cache_entries; e < nm::addr::sprite_cache_entries + 128u * 0x10u; e += 0x10u) {
        const nm::view::SpriteCacheEntryView entry(e);
        const u32 id = static_cast<u32>(static_cast<s32>(entry.file()));
        if (id == 0xFFFFFFFFu) {
            free_n++;
        } else if (id == 0x458Bu) {
            const u32 uses = static_cast<u32>(static_cast<s32>(entry.keep()));
            pic = 1u |
                  ((static_cast<u32>(static_cast<s32>(entry.flags())) & 1u) << 1) |
                  ((static_cast<P<void>>(entry.picture()).a != 0u ? 1u : 0u) << 2) |
                  ((uses > 31u ? 31u : uses) << 3);
        }
    }
    wU32(M_QA_PS_SHOWN, (free_n & 0xFFu) | (pic << 8) | ((g_qa_ps_draws & 0xFFu) << 16) | ((g_qa_ps_cmax & 0xFFu) << 24));
    wS32(M_QA_PRESS_START_OK, 1);
    g_qa_ps_req = 0;
    g_qa_ps_draws = 0;
    g_qa_ps_alpha = 0;
    g_qa_ps_cmin = 0xFFFFFFFFu;
    g_qa_ps_cmax = 0;
}

// Arcade title overlay: hide the game's own PRESS START sprite during attract, and submit
// the queued "says" text entries as centred sprites on the title screen.
void menu_sprites_impl(void) {
    if (!g_ready) return;
    if (rS32(M_DBG_PASSIVE) || !native::logic_nm_arcade()) return;
    if (!title_loaded() || static_cast<s32>(nm::front_end_mode()) != 0) return;
    if (rS32(M_PHASE) == ATTRACT && static_cast<s16>(nm::menu_screen()) == SCR_TITLE) {
        sprite_hide(SPR_PRESS_START);
    }
    if (static_cast<s16>(nm::menu_screen()) == SCR_TITLE) {
        const int n = rS32(M_N_SAYS);
        const u32 base = M(M_SAYS);
        for (int i = 0; i < n; i++) {
            const u32 e = base + static_cast<u32>(i) * 12u;
            const u32 s_ptr = static_cast<u32>(nm::ref<u32>(e + 0u));
            const u32 style = static_cast<u32>(nm::ref<u32>(e + 4u));
            const s16 x     = static_cast<s16>(nm::ref<s16>(e + 8u));
            const s16 y     = static_cast<s16>(nm::ref<s16>(e + 10u));
            (void)native::hooks_sprite_request(static_cast<s32>(s_ptr), x, y,
                static_cast<s32>(style), static_cast<s32>(SPR_CENTER | SPR_FADE_NONE));
        }
    }
}

// Before the game loads a rules preset: remember the preset index and destination, and give
// the survivor rules code its pre-load hook.
void qa_preset_pre_impl(s32 e, u32 dst) {
    g_qa_preset_dst = dst;
    g_rules_preset_e = e;
    native::survivor_rules_load_pre_direct(e, dst);
}

// After a rules preset load: Royal Rumble presets loaded into a private buffer get fixed
// default rules; under QA, the live rules rows are overwritten with the requested preset.
void qa_preset_post_impl() {
    native::survivor_rules_load_post_direct();
    if (!g_ready) return;
    if (g_rules_preset_e == RULES_SLOT_RUMBLE &&
        (g_qa_preset_dst | nm::consts::Memory::kRdramBase) != nm::addr::rules_page_choices &&
        game_ptr(g_qa_preset_dst)) {
        const P<u8> dst_p = nm::ptr<u8>(g_qa_preset_dst);
        for (s32 i = 0; i < 12; i++) dst_p[i] = rr_rules_default[i];
        wU32(M_DBG_RUMBLE_RULES_DEFAULT, rU32(M_DBG_RUMBLE_RULES_DEFAULT) + 1u);
        return;
    }
    const int qa_rules = rS32(M_QA_RULES);
    if (rS32(M_QA_ON) != 1 || qa_rules <= 0 ||
        (g_qa_preset_dst | nm::consts::Memory::kRdramBase) != nm::addr::rules_page_choices) return;
    const P<u8> dst_p = nm::ptr<u8>(nm::addr::rules_page_choices);
    const P<u8> src_p = nm::ptr<u8>(nm::addr::rules_presets + 12u * static_cast<u32>(qa_rules));
    for (s32 i = 0; i < 12; i++) {
        dst_p[i] = static_cast<u8>(src_p[i]);
    }
}

// ---- CPU pre/post & sv_plan0_done ----

// Before a CPU wrestler's AI runs: remember the slot and call the team-AI and Rumble exit pre hooks.
void cpu_pre_impl(s32 slot) {
    g_cpu_slot = slot;
    native::teams_cpu_pre_direct(slot);
    native::logic_rr_exit_cpu_pre(slot);
}

// After a CPU wrestler's AI ran: either substitute scripted QA inputs in the AI record or apply
// the Rumble AI switch, then run the slot, dodge, taunt and apron add-on hooks for that slot.
void cpu_post_impl(void) {
    const u32 ai = static_cast<P<void>>(nm::ai_record_now()).a;
    u16 h = 0, pr = 0;
    if (game_ptr(ai) && native::logic_qa_table_input(g_cpu_slot, &h, &pr)) {
        const nm::view::AiRecordView ai_view(ai);
        ai_view.buttons_held() = h;
        ai_view.buttons_pressed() = pr;
    } else {
        const int no_ai = (g_ready && M(M_DBG_NO_RUMBLE_AI)) ? rS32(M_DBG_NO_RUMBLE_AI) : 0;
        native::gameplay_rumble_ai_direct(g_cpu_slot, !no_ai && native::logic_rumble_ai_on() != 0);
    }
    native::logic_rr_exit_cpu_post(g_cpu_slot);
    if (native::slots_is_live()) native::slots_cpu_direct(g_cpu_slot);
    native::teams_dodge_direct(g_cpu_slot, 0);
    native::teams_dodge_watch_direct(g_cpu_slot);
    native::teams_taunt_note_direct(g_cpu_slot);
    native::apron_audit_cpu_direct(g_cpu_slot);
}

// Team-AI dodge hook for the remembered CPU slot once its first plan has completed.
void sv_plan0_done_impl(void) {
    native::teams_dodge_direct(g_cpu_slot, 1);
}

// ---- RECOMP_IMPORT Export Handlers ----

// Export: receive the table of shared-variable addresses (arg0 points at M_COUNT words).
void menus_bind_impl(const u32* sp) {
    for (u32 i = 0; i < M_COUNT; i++) g_ptrs[i] = sp[i];
    g_ready = true;
}

// Export wrapper: change to screen arg0.
void exp_menu_change(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); menu_change_impl(_arg<0, s32>(rdram, ctx)); }
// Export wrapper: choose (screen, row, action); returns the next screen.
void exp_menu_choose(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    _return<s32>(ctx, menu_choose_impl(_arg<0, s32>(rdram, ctx), _arg<1, s32>(rdram, ctx), _arg<2, s32>(rdram, ctx)));
}
// Export wrapper: confirm (screen, row index or -1 for the cursor); returns the next screen.
void exp_menu_confirm(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    _return<s32>(ctx, menu_confirm_impl(_arg<0, s32>(rdram, ctx), _arg<1, s32>(rdram, ctx)));
}
// Export wrapper: choose the row on a screen that carries the given action.
void exp_menu_choose_action(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    _return<s32>(ctx, menu_choose_action_impl(_arg<0, s32>(rdram, ctx), _arg<1, s32>(rdram, ctx)));
}
// Export wrapper: hide the belt tab.
void exp_tabs_without_belt(uint8_t* rdram, recomp_context*) { lift_set_rdram(rdram); tabs_without_belt_impl(); }
// Export wrapper: maintain the Royal Rumble row.
void exp_champ_rumble_slot(uint8_t* rdram, recomp_context*) { lift_set_rdram(rdram); champ_rumble_slot_impl(); }
// Export wrapper: install the Survival row definition.
void exp_champ_survival_defs(uint8_t* rdram, recomp_context*) { lift_set_rdram(rdram); champ_survival_defs_impl(); }
// Export wrapper: install the Custom Story row definition.
void exp_champ_custom_defs(uint8_t* rdram, recomp_context*) { lift_set_rdram(rdram); champ_custom_defs_impl(); }
// Export wrapper: lend/restore the Custom Story label entry.
void exp_custom_label_lend(uint8_t* rdram, recomp_context*) { lift_set_rdram(rdram); custom_label_lend_impl(); }
// Export wrapper: returns whether the Custom Story row is available.
void exp_custom_row_on(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); _return<s32>(ctx, custom_row_on_impl()); }
// Export wrapper: refresh the story list rows.
void exp_list_rows(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); list_rows_impl(); }
// Export wrapper: restart the championship rows' fade-in.
void exp_list_fade_in(uint8_t* rdram, recomp_context*) { lift_set_rdram(rdram); list_fade_in_impl(); }
// Export wrapper: close the story list.
void exp_list_close(uint8_t* rdram, recomp_context*) { lift_set_rdram(rdram); list_close_impl(); }
// Export wrapper: open the story list.
void exp_list_open(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); list_open_impl(); }
// Export wrapper: back out of the story list.
void exp_list_back(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); list_back_impl(); }
// Export wrapper: open list entry arg0.
void exp_custom_open(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); custom_open_impl(_arg<0, s32>(rdram, ctx)); }
// Export wrapper: per-frame Custom Story upkeep.
void exp_custom_frame(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); custom_frame_impl(); }
// Export wrapper: install the Versus row.
void exp_champ_versus_defs(uint8_t* rdram, recomp_context*) { lift_set_rdram(rdram); champ_versus_defs_impl(); }
// Export wrapper: returns whether the Versus row is installed.
void exp_champ_versus_on(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); _return<s32>(ctx, champ_versus_on_impl()); }
// Export wrapper: fix the Versus row's navigation links.
void exp_versus_links(uint8_t* rdram, recomp_context*) { lift_set_rdram(rdram); versus_links_impl(); }
// Export wrapper: menu overlay (re)loaded notification.
void exp_overlay_loaded(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); overlay_loaded_impl(); }
// Export wrapper: repair an empty exhibition page.
void exp_exh_rows_fix(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); exh_rows_fix_impl(); }
// Export wrapper: publish the menus block (arg0 = also tell the host).
void exp_menus_block_share(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); menus_share_impl(_arg<0, s32>(rdram, ctx)); }
// Export wrapper: per-frame menu services.
void exp_menus_frame(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); menus_frame_impl(); }
// Export wrapper: remove the demo HUD label.
void exp_demo_label_off(uint8_t* rdram, recomp_context*) { lift_set_rdram(rdram); demo_label_off_impl(); }
// Export wrapper: apply unlock-all.
void exp_unlock_everything(uint8_t* rdram, recomp_context*) { lift_set_rdram(rdram); unlock_everything_impl(); }
// Export wrapper: returns what the story card is waiting for.
void exp_story_card_waits(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); _return<s32>(ctx, story_card_waits_impl()); }
// Export wrapper: story-card skip step (screen, sequence step).
void exp_story_card_skip(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    story_card_skip_impl(static_cast<s16>(_arg<0, s32>(rdram, ctx)), _arg<1, s32>(rdram, ctx));
}
// Export wrapper: once-per-second PRESS START QA summary.
void exp_qa_press_start_second(uint8_t* rdram, recomp_context*) { lift_set_rdram(rdram); qa_press_start_second_impl(); }

}  // namespace

namespace native {

// Public native:: entry points -- thin forwards to the *_impl functions above.
// Change the front-end screen.
void logic_menu_change(int next) { menu_change_impl(next); }
// Choose a row action on a screen; returns the next screen or -1.
int logic_menu_choose(int screen, int item_index, int action) { return menu_choose_impl(screen, item_index, action); }
// Confirm a row (index < 0 = cursor row); returns the next screen or -1.
int logic_menu_confirm(int screen, int index) { return menu_confirm_impl(screen, index); }
// Choose the row carrying `action`; returns the next screen or -1.
int logic_menu_choose_action(int screen, int action) { return menu_choose_action_impl(screen, action); }

// Hide the belt tab in arcade mode.
void logic_tabs_without_belt() { tabs_without_belt_impl(); }
// Maintain the Royal Rumble row on the championship page.
void logic_champ_rumble_slot() { champ_rumble_slot_impl(); }
// Install the Survival row definition.
void logic_champ_survival_defs() { champ_survival_defs_impl(); }
// Install the Custom Story row definition.
void logic_champ_custom_defs() { champ_custom_defs_impl(); }
// Lend/restore the Custom Story label entry (regular game).
void logic_custom_label_lend() { custom_label_lend_impl(); }
// 1 when the Custom Story row is available.
int logic_custom_row_on() { return custom_row_on_impl(); }
// Refresh the story list rows.
void logic_list_rows(void) { list_rows_impl(); }
// Restart the championship rows' fade-in.
void logic_list_fade_in() { list_fade_in_impl(); }
// Close the story list.
void logic_list_close() { list_close_impl(); }
// Open the story list.
void logic_list_open(void) { list_open_impl(); }
// Open the story list directly from Single Play -> Custom Stories (B returns directly to Single Play).
void logic_list_open_from_single_play(void) { list_open_from_single_play_impl(); }
// Back out of the story list or its explanation view.
void logic_list_back(void) { list_back_impl(); }
// Open list entry i (start the story or explain why it cannot start).
void logic_custom_open(int i) { custom_open_impl(i); }
// Per-frame Custom Story upkeep.
void logic_custom_frame(void) { custom_frame_impl(); }
// Install the Versus row on the championship page.
void logic_champ_versus_defs() { champ_versus_defs_impl(); }
// 1 when the Versus row is installed.
int logic_champ_versus_on() { return champ_versus_on_impl(); }
// Fix the Versus row's navigation links.
void logic_versus_links() { versus_links_impl(); }

// Menu overlay (re)loaded: reinstall patches and republish shared state.
void logic_overlay_loaded(void) { overlay_loaded_impl(); }
// Repair an exhibition page that came up with no rows.
void logic_exh_rows_fix(void) { exh_rows_fix_impl(); }
// Publish the shared menus block; tell != 0 also notifies the host.
void logic_menus_share(int tell) { menus_share_impl(tell); }
// Per-frame menu services.
void logic_menus_frame(void) { menus_frame_impl(); }
// Remove the demo label from the attract-match HUD.
void logic_demo_label_off() { demo_label_off_impl(); }
// Apply the unlock-all setting.
void logic_unlock_everything() { unlock_everything_impl(); }
// What the story card page is waiting for (CARD_* value).
int logic_story_card_waits() { return story_card_waits_impl(); }
// Short-menu story-card skip step.
void logic_story_card_skip(int16_t scr, int32_t step) { story_card_skip_impl(scr, step); }

// Per-match-step hook, including arcade-speed extra steps.
void logic_match_step() { match_step_impl(); }
// 1 when a story page should advance automatically.
int logic_story_page() { return story_page_impl(); }
// QA probe: note a sprite request.
void logic_qa_sprite_request(uint32_t id) { qa_sprite_request_impl(id); }
// QA probe: note a sprite draw and its alpha.
void logic_qa_sprite_draw(uint32_t req, int32_t alpha) { qa_sprite_draw_impl(req, alpha); }
// QA probe: once-per-second PRESS START summary.
void logic_qa_press_start_second() { qa_press_start_second_impl(); }
// Arcade title sprites: hide PRESS START, draw queued text.
void logic_menu_sprites(void) { menu_sprites_impl(); }
// Hook before a rules preset load.
void logic_qa_preset_pre(int32_t e, uint32_t dst) { qa_preset_pre_impl(e, dst); }
// Hook after a rules preset load.
void logic_qa_preset_post() { qa_preset_post_impl(); }

// Hook before a CPU wrestler's AI update for `slot`.
void logic_cpu_pre(int32_t slot) { cpu_pre_impl(slot); }
// Hook after the CPU wrestler's AI update.
void logic_cpu_post(void) { cpu_post_impl(); }
// Hook when the CPU's first plan step is done.
void logic_sv_plan0_done(void) { sv_plan0_done_impl(); }
void bind_logic_menus_share(const unsigned int* ptrs) { menus_bind_impl(ptrs); }

}  // namespace native

// Register the guest-callable exports of this file with the recompiled overlay runtime.
void arcade_logic_menus_register_exports() {
    recomp::overlays::register_base_export("recomp_arcade_logic_menu_change", exp_menu_change);
    recomp::overlays::register_base_export("recomp_arcade_logic_menu_choose", exp_menu_choose);
    recomp::overlays::register_base_export("recomp_arcade_logic_menu_confirm", exp_menu_confirm);
    recomp::overlays::register_base_export("recomp_arcade_logic_menu_choose_action", exp_menu_choose_action);
    recomp::overlays::register_base_export("recomp_arcade_logic_tabs_without_belt", exp_tabs_without_belt);
    recomp::overlays::register_base_export("recomp_arcade_logic_champ_rumble_slot", exp_champ_rumble_slot);
    recomp::overlays::register_base_export("recomp_arcade_logic_champ_survival_defs", exp_champ_survival_defs);
    recomp::overlays::register_base_export("recomp_arcade_logic_champ_custom_defs", exp_champ_custom_defs);
    recomp::overlays::register_base_export("recomp_arcade_logic_custom_label_lend", exp_custom_label_lend);
    recomp::overlays::register_base_export("recomp_arcade_logic_custom_row_on", exp_custom_row_on);
    recomp::overlays::register_base_export("recomp_arcade_logic_list_rows", exp_list_rows);
    recomp::overlays::register_base_export("recomp_arcade_logic_list_fade_in", exp_list_fade_in);
    recomp::overlays::register_base_export("recomp_arcade_logic_list_close", exp_list_close);
    recomp::overlays::register_base_export("recomp_arcade_logic_list_open", exp_list_open);
    recomp::overlays::register_base_export("recomp_arcade_logic_list_back", exp_list_back);
    recomp::overlays::register_base_export("recomp_arcade_logic_custom_open", exp_custom_open);
    recomp::overlays::register_base_export("recomp_arcade_logic_custom_frame", exp_custom_frame);
    recomp::overlays::register_base_export("recomp_arcade_logic_champ_versus_defs", exp_champ_versus_defs);
    recomp::overlays::register_base_export("recomp_arcade_logic_champ_versus_on", exp_champ_versus_on);
    recomp::overlays::register_base_export("recomp_arcade_logic_versus_links", exp_versus_links);
    recomp::overlays::register_base_export("recomp_arcade_logic_overlay_loaded", exp_overlay_loaded);
    recomp::overlays::register_base_export("recomp_arcade_logic_exh_rows_fix", exp_exh_rows_fix);
    recomp::overlays::register_base_export("recomp_arcade_logic_menus_block_share", exp_menus_block_share);
    recomp::overlays::register_base_export("recomp_arcade_logic_menus_frame", exp_menus_frame);
    recomp::overlays::register_base_export("recomp_arcade_logic_demo_label_off", exp_demo_label_off);
    recomp::overlays::register_base_export("recomp_arcade_logic_unlock_everything", exp_unlock_everything);
    recomp::overlays::register_base_export("recomp_arcade_logic_story_card_waits", exp_story_card_waits);
    recomp::overlays::register_base_export("recomp_arcade_logic_story_card_skip", exp_story_card_skip);
    recomp::overlays::register_base_export("recomp_arcade_logic_qa_press_start_second", exp_qa_press_start_second);
}
