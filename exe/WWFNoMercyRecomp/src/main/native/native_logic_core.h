// native_logic_core.h -- shared declarations for the native arcade core, controller hook,
// routing, attract/title/continue loop, and QA benches/drivers migrated from mod/src/logic.c.
#pragma once

#include <cstdint>
#include "recomp.h"

namespace native {

// Public C++ entry points called directly by native_input.cpp, native_logic_settings.cpp,
// native_tron.cpp, and the mod hook shims.
void logic_set_goal(int g, int wait);
void logic_start_game_over();
void logic_pad_hook();
int32_t logic_entrant_video(void);
void logic_frame(uint32_t task);
void logic_demo_setup_done(void);
void logic_qa_demo_flags();

// Internal shared bridge between native_logic_core.cpp and native_logic_qa.cpp.
namespace logic_core_detail {

// One name per shared state word, in groups; g_core_ptrs is indexed by these.
enum CIdx : int {
    // Core arcade/game state
    C_PHASE = 0,
    C_PHASE_FRAMES,
    C_FRAME_NO,
    C_CREDITS,
    C_BOOTED,
    C_LAST_VI,
    C_CREDIT_FLASH,
    C_ACTIVE,
    C_PORT_PLAYER,
    C_GAME_MODE,
    C_CHALLENGER_FRAMES,
    C_CONT_PLAYER,
    C_CONT_FRAMES,
    C_LOST_PENDING,
    C_SLOT_OWNER,
    C_MATCH_ARMED,
    C_MATCH_LOST,
    C_GOAL,
    C_GOAL_FRAMES,
    C_GOAL_WAIT,
    C_LEAVE_ASKED,
    C_LEAVE_ASKED_AT,
    C_BANNER_PAUSED,
    C_LEAVE_FAST,
    C_SFX_PENDING,
    C_SCR_PREV,
    C_SCR_STABLE,
    C_CARD_CONFIRMED,
    C_CARD_TALLY,
    C_DBG_NO_CARD_SKIP,
    C_DBG_NO_RULES_SKIP,
    C_DBG_RULES_WAIT,
    C_DBG_NO_LOAD_ROUTE,
    C_OP_OPEN,
    C_OP_PAUSED,
    C_QUIET_OVER,
    C_REG_GOAL,
    C_REG_PRESSED,
    C_TITLE_SEEN,
    C_MENU_IDLE_FRAMES,
    // Settings read by core & QA
    C_SETTINGS_LOADED,
    C_FREE_PLAY,
    C_CONTINUE_SECS,
    C_ATTRACT_DEMOS,
    C_TITANTRON,
    C_SELFTEST,
    C_SELFTEST_DONE,
    C_COIN_SOUND,
    C_COMM_ON,
    C_COMM_VOLUME,
    C_COMM_TALK,
    C_COMM_LINES,
    C_COMM_SPLICE,
    C_MENU_IDLE_SECS,
    C_RR_CONT_ON,
    C_SHORT_MENUS,
    C_SPLASH_ON,
    C_ATTRACT_ON,
    C_ARC_CONTROLS,
    C_MODE_NEXT,
    C_MODE_MIGRATED,
    C_MODE_SV_SEEN,
    C_CTL_MIGRATED,
    C_DBG_CTL_LOADED,
    C_DBG_CTL_SAVED,
    C_DBG_CTL_SAVES,
    C_MENU_PAGE,
    C_MENU_SEL,
    C_MENU_TOP,
    C_QA_PIC_WALK,
    // Operator wizard / bind & input latches
    C_WIZ_PLAYER,
    C_WIZ_STEP,
    C_WIZ_SUB,
    C_WIZ_STARTS,
    C_WIZ_RESULT,
    C_BIND_ON,
    C_BIND_DRAIN,
    C_BIND_LAST,
    C_BIND_BEGINS,
    C_BIND_SETS,
    C_PAD_PREV,
    C_PAD_LATCH,
    C_PAD_STICK,
    C_KEY_LATCH,
    // Menu / Story / Rumble shared state
    C_LIST_ON,
    C_LIST_TOP,
    C_LIST_PICK_PENDING,
    C_LIST_BACK_PENDING,
    C_LIST_WHY,
    C_CUSTOM_LAUNCH,
    C_CUSTOM_OPEN_PENDING,
    C_SP_CUSTOM,
    C_SP_VERSUS,
    C_VS_OPEN_PENDING,
    C_VS_BACK_PENDING,
    C_VS_CURSOR_PENDING,
    C_SV_OPEN_PENDING,
    C_SV_SETUP,
    C_SV_MENU,
    C_LJ_MENU,
    C_MP_LJ_ROW,
    C_MP_SV_ROW,
    C_LJ_ROW_SHOWN,
    C_SV_ROW_SHOWN,
    C_SV_MC,
    C_SV_MP,
    C_LJ_MC,
    C_LJ_MP,
    C_DBG_LJ_NAV,
    C_DBG_LJ_REG,
    C_DBG_SV_REG,
    C_DBG_SV_NAV,
    C_RR_MODE,
    C_RR_OPEN_PENDING,
    C_RR_REBUILD,
    C_RR_NUM_OFFSET,
    C_RR_PLAYER_OUT,
    C_REG_CONT,
    C_RR_RESTORE_DUE,
    C_RR_WALK_IN,
    C_RR_BACK_SLOT,
    C_GM_ON,
    C_GM_LIVE,
    C_NP_ROWS_UP,
    // Single-player challenge, inject & says
    C_SP_KIND,
    C_SP_BELT,
    C_SP_PICK,
    C_SP_COSTUME,
    C_CHALLENGE_ON,
    C_CHALLENGE_PLAYED,
    C_CHALLENGER,
    C_CHALLENGE_OLD,
    C_RESUME_PENDING,
    C_INJECT_BITS,
    C_INJECT_FRAMES,
    C_SAYS,
    C_N_SAYS,
    C_QA_PRESS_START_OK,
    C_QA_PS_SHOWN,
    C_DBG_SEL_SCREEN,
    C_DBG_SEL_ITEM,
    C_DBG_SEL_ACTION,
    C_DBG_SEL_RESULT,
    C_DBG_KEEP_VOICE,
    C_DBG_NO_PLAYERS,
    C_DBG_DEMO_VENUE,
    // Debug & QA state from logic.c
    C_DBG_SFX,
    C_DBG_INJECT,
    C_DBG_INJECT_FRAMES,
    C_DBG_PASSIVE,
    C_DBG_POWER_FILLS,
    C_DBG_MENU_IDLE,
    C_DBG_LEAVE_RETRIES,
    C_DBG_MENU_CAM,
    C_DBG_OP_DONE,
    C_DBG_STORY_TEX,
    C_DBG_NUMBER_SETUPS,
    C_DBG_RUMBLE_RULES_DEFAULT,
    C_DBG_BACK_IN,
    C_DBG_RR_NEXT,
    C_DBG_RR_KEPT_OUT,
    C_DBG_LEGDROPS,
    C_QA_PUT_OUTS,
    C_SP_CAUGHT,
    C_QA_ON,
    C_QA_W,
    C_QA_C,
    C_QA_ARENA,
    C_QA_ARENA2,
    C_QA_CTL,
    C_QA_SPECIAL,
    C_QA_MATCHES,
    C_QA_DEMO_SET,
    C_QA_RULES,
    C_QA_SETUP_FLAGS,
    C_QA_CAMPROBE,
    C_QA_WALLS,
    C_QA_RINGSTAGE,
    C_QA_FSLOT,
    C_QA_FSUB,
    C_QA_ANIMCOLS,
    C_QA_OVER_WAIT,
    C_QA_FORCED,
    C_QA_LAST_ENTRY,
    C_QA_BS,
    C_QA_BS_TRIES,
    C_QA_BS_GRABS,
    C_QA_BS_HELD,
    C_QA_STORY,
    C_QA_VERSUS,
    C_QA_VERSUS_P2,
    C_QA_VARIANT,
    C_QV_TOUR,
    C_QV_RANDOM,
    C_QA_TABLE,
    C_QA_HEADGRAB,
    C_QA_PSPECIAL,
    C_QA_P2,
    C_QA_P2_AFTER_OP,
    C_QA_RR_OUT,
    C_QA_RR_OUT_AFTER,
    C_QA_RR_RING,
    C_QA_RR_RING_FIRST,
    C_QA_RR_CREDITS,
    C_QA_EXTRAS,
    C_QA_EXTRAS_RULE,
    C_QA_EXTRAS_WAIT,
    C_QA_LUMBERJACKS,
    C_QA_LJ_W,
    C_QA_LJ_MENU,
    C_QA_LJ_WALK,
    C_QA_LJ_P1,
    C_QA_SURVIVOR,
    C_QA_SV_ELIM,
    C_QA_SV_P1,
    C_QA_SV_MENU,
    C_QA_SV_RULES_CO,
    C_QA_SV_SIZE,
    C_QA_SV_MASK,
    C_QA_M7_WALK,
    C_QA_M7_KEY,
    C_QA_M7_ROW,
    C_QA_SAMEPERSON,
    C_QA_TL_STATE,
    C_QA_APRON,
    C_QA_GR_P1,
    C_QA_GR_TAUNT,
    C_QA_GR_WORDS,
    C_QA_WATCH,
    C_QA_MODES,
    C_QA_CTLMODE,
    C_QA_CTLMAP,
    C_QA_REG,
    C_QA_REG_RIGHT,
    C_QA_REG_PLAYER,
    C_QA_REG_ORDER,
    C_QA_OUT_P,
    C_QA_ST_OWN,
    C_QA_ST_RESULT,
    C_QA_ST_NO,
    C_QA_ST_P1,
    C_QA_ST_ROW,
    C_QA_OP,
    C_QA_OP_AT,
    C_QA_BIND_ROW,
    C_QA_CAM_FROM,
    C_QA_CAM,
    C_QA_STAGE,
    C_QA_DONE,
    C_DBG_QA_ST_LOST,
    // External tables, ROM texture ptrs, string pool & cross-module debug counters
    C_ROSTER_ID,
    C_ROSTER_PAGES_TAB,
    C_ROSTER_PAGES_N,
    C_ROSTER_PAGES_FLAGS,
    C_HDR_EXHIBITION,
    C_HDR_VERSUS,
    C_HDR_BYTES,
    C_STR_POOL,
    C_LJ_LIVE,
    C_DBG_PAL_WM,
    C_DBG_PAL_ROOM,
    C_DBG_PAL_CALLS,
    C_DBG_SV_BOXES,
    C_DBG_SV_PANEL_CALLS,
    C_DBG_SV_PANEL_LAST,
    C_DBG_SV_RULES_QA,
    C_DBG_TL_CALLS,
    C_DBG_TL_DROPPED,
    C_DBG_TL_PARTNER,
    C_DBG_TRON,
    C_DBG_ZFILL,
    C_DBG_JK_SOUNDS,
    C_DBG_STORY_BRANCH,
    C_COUNT
};

// A word per CIdx, and whether they have been set up.
extern uint32_t g_core_ptrs[C_COUNT];
extern bool g_core_ready;

// Shared host-only pad/QA state between core & QA translation units.
extern uint16_t g_qa_pad_bits[2];
extern int g_qa_pad_frames[2];
extern int8_t g_qa_stick_x;
extern int g_qa_stick_frames;
extern int g_qv_p2_start;
extern int g_pick_wait;
extern int g_pick_steps;
extern uint32_t g_dbg_pick_presses;

// Pad presses made for the game (inject_press, qa_pad, qa_pad2) and the select screen's hover and auto-pick.
void inject_press(uint16_t bits);
void qa_pad(uint16_t bits);
void qa_pad2(uint16_t bits);
uint16_t sel_hover();
int auto_pick_c(uint16_t want, int want_c, int pl);
int auto_pick(uint16_t want);
// The phase set, and questions about where the game is (title, intro, menus, select, match).
void set_phase(int p);
int list_count();
int title_loaded();
int in_menus();
int on_title();
int intro_running();
int match_running();
int menus_loading();
int is_select(int16_t scr);
int is_main_page(int16_t scr);
int exh_is_exhibition();
int exh_rows_in();

// QA entry points implemented in native_logic_qa.cpp:
void qa_demo_setup(void);
void qa_hook_demo_flags();
void qa_state(void);
void qa_rumble(void);
void qa_st_force_frame();
void qa_st_card_frame();
void qa_story_frame();
void qa_versus_frame(void);
void qa_regular_frame();
void qa_frame();

}  // namespace logic_core_detail
}  // namespace native

// Registers this file's exports with the runtime (the calls the mod imports).
void arcade_logic_core_register_exports();
