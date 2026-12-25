// native_logic_settings.cpp -- native settings persistence, migration, roster service,
// and F2 operator menu migrated from mod/src/logic.c.
//
// Overview: this file owns the operator-facing configuration of the game.
//   - Settings: load / save / factory-reset of every option through the mod config store,
//     plus one-time migration between settings versions and the REGULAR / ARCADE mode latch.
//   - Roster service: per-frame switches for the optional wrestlers and theme/video media.
//   - F2 operator menu: page tables, navigation, the controller mapping wizard, manual key
//     binding, the input test page and all of the menu drawing.
//   - Export handlers and the native:: wrappers that expose the above to the mod and host.
#include "native_logic_settings.h"
#include "native_qa_cli.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <variant>

#include "librecomp/helpers.hpp"
#include "librecomp/mods.hpp"
#ifdef near
#undef near
#endif
#ifdef far
#undef far
#endif
#include "librecomp/overlays.hpp"
#include "lifted_overrides.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_globals.h"
#include "nm_views.h"
#include "native_draw.h"
#include "native_hiac.h"
#include "native_targeting.h"
#include "native_weapons.h"
#include "native_logic_core.h"
#include "native_roster.h"
#include "native_slots.h"
#include "native_story_rt.h"

void arcade_host_set_native(int volume, int rumble, int deadzone);
void arcade_view_set_picture_native(uint32_t v);
int arcade_view_window_mode();
int arcade_wwe13_disc_present_native();
int32_t arcade_choice_count_native();
int32_t arcade_choice_game_native(int32_t a);
const char* arcade_choice_display_name_native(int32_t choice);
uint32_t arcade_choice_default_comm_mask_native(int32_t choice);
int32_t arcade_choice_json_comm_mask_native(int32_t choice);
bool arcade_choice_set_json_comm_mask_native(int32_t choice, int32_t mask);
void arcade_choice_reload_comm_json_native();
void arcade_set_wwe13_modern_arenas_native(int on);
void arcade_set_wwe13_stock_arenas_native(int on);
void arcade_set_wwe13_classic_arenas_native(int on);
void arcade_view_set_ringside_style_native(int style);
void arcade_view_set_stands_crowd_native(int mode);
void arcade_audio_set_48k_native(int on);
void arcade_sfx_set_enabled(int on);
void arcade_sfx_set_stereo_pan(int on);
void arcade_arenas_set_hd_overlays_native(int on);
void arcade_view_set_smooth_normals_native(int on);
void arcade_view_set_atmosphere_native(int on);
void arcade_view_set_hd_sprites_native(int on);
void arcade_view_flush_texpacks_native();
void arcade_texpacks_set_enabled(int on);
int arcade_key_down_native(int scancode);
int arcade_pad_name_native(int player, char* buf, int len);
uint32_t arcade_pad_buttons_native(int player);
int arcade_pad_learn_start_native(int player);
int arcade_pad_learn_read_native(int player, char* buf, int len);
int arcade_pad_learn_apply_native(int player, const char (*elements)[16]);
void arcade_pad_swap_native();
void arcade_pad_cycle_native(int player, int dir);
void arcade_quit_native();
int arcade_bind_name_native(int set, int row, char* buf, int len);
int arcade_bind_start_native(int set, int row);
int arcade_bind_poll_native();
void arcade_bind_clear_native(int set, int row);
int arcade_bind_stick_native(int set, int which);
void arcade_bind_reset_native(int set);

namespace native {
void bigshow_frame_direct(int32_t on);
void media_frame_direct(int32_t on, int32_t bs, int32_t media, uint32_t late);
}  // namespace native

namespace {

constexpr int NM_SLOTS_CAP       = nm::consts::Slots::kMaxWideSlots;
constexpr int SETTINGS_VERSION   = 6;
constexpr int MODE_REGULAR       = 0;
constexpr int MODE_ARCADE        = 1;
constexpr int COIN_SOUNDS        = 4;
constexpr int ROSTER_OPTS        = 42;
constexpr int ROSTER_BANKS_N     = 6;
constexpr int ROSTER_LATE_N      = 35;
constexpr u64 ROSTER_EXT_JARRETT = 0x40ull;

enum {
    RO_BIG_SHOW, RO_MEDIA, RO_EXT0, RO_BENOIT = RO_EXT0 + 4, RO_JARRETT, RO_DROZ, RO_MIDEON, RO_MEANIE,
    RO_PETEGAS, RO_RODNEY, RO_JOEYABS, RO_TAKER99, RO_RAVEN, RO_REGAL, RO_TIGER, RO_BRET, RO_NEIDHART,
    RO_HOGAN, RO_NASH, RO_HALL, RO_SAVAGE, RO_HENNIG, RO_GIANT, RO_STING, RO_LUGER, RO_GOLDBERG, RO_RSTEINER,
    RO_SSTEINER, RO_BOOKER, RO_STEVIE, RO_REY, RO_PIPER, RO_BISCHOFF,
    RO_BRET_B, RO_SAVAGE_B, RO_SSTEINER_B, RO_BOOKER_B, RO_STEVIE_B, RO_REY_B
};
constexpr int RO_BANK0 = RO_BRET_B;
constexpr u32 EXTRAS_REVENGE = 1u, EXTRAS_WM2000 = 2u, EXTRAS_NMPLUS = 4u, EXTRAS_ALL = 15u;

constexpr u8 ro_bank_base[ROSTER_BANKS_N] = { RO_BRET, RO_SAVAGE, RO_SSTEINER, RO_BOOKER, RO_STEVIE, RO_REY };
constexpr u8 roster_opt_def_media = 1u;

constexpr int ATTRACT = 0, PLAY = 1;
constexpr int GM_STORY = 1, GM_VERSUS = 2;
constexpr int G_NONE = 0, G_STORY = 1, G_VERSUS = 2;
constexpr int SP_NONE = 0;

constexpr int SCR_TITLE = 0, SCR_MULTIPLAY = 2, SCR_SINGLEPLAY = 3, SCR_COMMISSIONER = 4;
constexpr int SCR_MATCH = static_cast<int>(nm::consts::MenuScreenId::kEntrance);
constexpr u32 SIG_TITLE          = 0x27BDFFB8u;
constexpr u8  CONTEXT_CHAMPIONSHIP = static_cast<u8>(nm::consts::MenuContext::kMultiEntrantList);

constexpr u16 BTN_A     = 0x8000u;
constexpr u16 BTN_B     = 0x4000u;
constexpr u16 BTN_Z     = 0x2000u;
constexpr u16 BTN_START = 0x1000u;
constexpr u16 BTN_DU    = 0x0800u;
constexpr u16 BTN_DD    = 0x0400u;
constexpr u16 BTN_DL    = 0x0200u;
constexpr u16 BTN_DR    = 0x0100u;
constexpr u16 BTN_L     = 0x0020u;
constexpr u16 BTN_R     = 0x0010u;
constexpr u16 BTN_CU    = 0x0008u;
constexpr u16 BTN_CD    = 0x0004u;
constexpr u16 BTN_CL    = 0x0002u;
constexpr u16 BTN_CR    = 0x0001u;

constexpr int SC_1 = 30, SC_2 = 31, SC_5 = 34, SC_6 = 35, SC_F2 = 59, SC_F4 = 61;
constexpr int SC_RIGHT = 79, SC_LEFT = 80, SC_DOWN = 81, SC_UP = 82, SC_RETURN = 40;
constexpr int SC_ESC = 41, SC_BACKSPACE = 42, SC_SPACE = 44, SC_DELETE = 76;

constexpr s16 coin_sfx[] = { -1, 149, 132, 156, 142 };

enum { MI_VAL, MI_PAGE, MI_ACT, MI_INFO_PAD, MI_BIND };
enum {
    ACT_SAVE_EXIT, ACT_EXIT, ACT_DEFAULTS, ACT_QUIT, ACT_BACK, ACT_PADSETUP1, ACT_PADSETUP2,
    ACT_QUIT_MATCH, ACT_RESET, ACT_BIND_RESET, ACT_PADSETUP3, ACT_PADSETUP4,
    ACT_WEAPONS_ALL_ON, ACT_WEAPONS_ALL_OFF, ACT_WEAPONS_DEFAULTS,
    ACT_WEAPONS_GRP_ON, ACT_WEAPONS_GRP_OFF,
    ACT_COMM_GAME_BASE = 100,
    ACT_COMM_ARENA_BASE = 200,
    ACT_COMM_GAME_RESET = 500
};
enum {
    PG_MAIN, PG_GAME, PG_COIN, PG_RUMBLE, PG_WRESTLERS, PG_CONTROLS, PG_TEST, PG_COMM, PG_PICTURE, PG_SOUND,
    PG_KEYS, PG_PADKEYS, PG_P1KEYS, PG_P2KEYS, PG_P3KEYS, PG_P4KEYS, PG_LUMBERJACK, PG_SURVIVOR, PG_TARGETING,
    PG_WEAPONS, PG_WEAPONS_NM, PG_WEAPONS_NM_ALT, PG_WEAPONS_REVENGE, PG_WEAPONS_WM2000, PG_WEAPONS_MODS,
    PG_COMM_DEFAULT, PG_COMM_GAMES, PG_COMM_ARENA_LIST, PG_COMM_ARENA_EDIT,
    PG_COUNT
};
enum { VF_PLAIN, VF_SEC, VF_SPEED };

// One row of an operator menu page: label, row type (MI_*), value format (VF_*), the RDRAM
// address of the s32 it edits (or host_ptr for pure-native host settings), its range/step,
// optional value names, and a page/action argument.
struct MI {
    const char* label;
    u8 type, fmt;
    u32 p_addr;
    s16 min, max, step;
    const char* const* names;
    s16 arg;
    s32* host_ptr = nullptr;
    const char* tip = nullptr;
    const char* tip2 = nullptr;
};

constexpr const char* const off_on[]            = { "OFF", "ON" };
constexpr const char* const coin_sound_names[]  = { "OFF", "1", "2", "3", "4" };
constexpr const char* const comm_talk_names[]   = { "LIGHT", "NORMAL", "HEAVY", "NONSTOP" };
constexpr const char* const pic_window_names[]  = { "WINDOW", "FULL SCREEN" };
constexpr const char* const pic_shape_names[]   = { "4:3", "16:9", "16:10", "ULTRA WIDE", "3:4", "9:16" };
constexpr const char* const pic_limit_names[]   = { "THE SCREEN'S", "NO LIMIT" };
constexpr const char* const pic_crt_names[]     = { "OFF", "SCANLINES", "FULL" };
constexpr const char* const pic_graphics_names[] = { "CLASSIC", "ENHANCED" };
constexpr const char* const control_names[]     = { "N64", "6-BUTTON" };
constexpr const char* const mode_names[]        = { "REGULAR", "ARCADE" };
constexpr const char* const lj_pick_names[]     = { "RANDOM", "SELECT" };
constexpr const char* const lj_variant_names[]  = { "ONE ON ONE", "TRIPLE THREAT", "TORNADO TAG" };
constexpr const char* const entrant_cam_names[] = { "ZOOM", "MATCH VIEW" };
constexpr const char* const ring_cam_names[]    = { "ALL MEN", "FOLLOW PLAYERS" };
constexpr const char* const rr_elim_names[]     = { "END MATCH", "SPECTATE", "NEXT ENTRANT", "CONTINUE" };
constexpr const char* const cam_angle_names[]   = { "CLASSIC", "HARD CAM (2K)" };
constexpr const char* const target_tri_names[]  = { "OFF", "ON SWITCH", "ALWAYS ON" };
constexpr const char* const target_opa_names[]  = { "TRANSPARENT", "SOLID" };
constexpr const char* const target_scope_names[]= { "ALWAYS", "3+", "6+", "10+" };
constexpr const char* const target_style_names[]= { "COLOR + P#", "COLOR ONLY", "SHAPES", "SHAPES + P#" };
constexpr const char* const page_title[PG_COUNT] = {
    "OPERATOR MENU", "GAME SETTINGS", "COIN / CREDIT SETTINGS",
    "ROYAL RUMBLE", "WRESTLER OPTIONS", "CONTROLS", "INPUT TEST", "COMMENTARY", "PICTURE", "SOUND & FEEL",
    "KEYBOARD MANUAL MAPPING", "DEFAULT MAPPING", "P1 MANUAL BUTTON MAPPING", "P2 MANUAL BUTTON MAPPING",
    "P3 MANUAL BUTTON MAPPING", "P4 MANUAL BUTTON MAPPING", "LUMBERJACK MATCH", "SURVIVOR SERIES", "TARGETING",
    "WEAPONS", "WWF NO MERCY WEAPONS", "NO MERCY ALT MESHES", "WCW/NWO REVENGE WEAPONS",
    "WRESTLEMANIA 2000 WEAPONS", "MOD PACK WEAPONS",
    "DEFAULT COMMENTATORS", "COMMENTATORS BY ARENA", "SELECT ARENA", "ARENA COMMENTATORS"
};

// ---- Multi-Commentator Booth Configuration (JR, King, Michael Cole, Tony Schiavone, Bobby Heenan) ----
constexpr int kCommSpkCount   = 5;
constexpr int kCommGameCount  = 8;   // Built-in & imported games (0..7); Custom Arenas (8) intentionally excluded from Options!

constexpr const char* const comm_override_names[] = { "USE DEFAULT", "CUSTOM" };
constexpr const char* const comm_spk_labels[kCommSpkCount] = {
    "JIM ROSS", "JERRY LAWLER", "MICHAEL COLE", "TONY SCHIAVONE", "BOBBY HEENAN"
};
constexpr const char* const comm_spk_tips[kCommSpkCount] = {
    "INCLUDE JIM ROSS IN THIS ANNOUNCE BOOTH",
    "INCLUDE JERRY 'THE KING' LAWLER IN THIS ANNOUNCE BOOTH",
    "INCLUDE MICHAEL COLE IN THIS ANNOUNCE BOOTH",
    "INCLUDE TONY SCHIAVONE (WCW MAYHEM) IN THIS ANNOUNCE BOOTH",
    "INCLUDE BOBBY 'THE BRAIN' HEENAN (WCW MAYHEM) IN THIS ANNOUNCE BOOTH"
};
constexpr const char* const comm_game_labels[kCommGameCount] = {
    "NO MERCY", "WRESTLEMANIA 2000", "REVENGE",
    "WORLD TOUR", "VPW", "VPW2", "WWE '13", "WWE '12"
};

s32 g_comm_def[kCommSpkCount] = { 1, 1, 0, 0, 0 };  // Default Attitude Era: JR & King
int g_comm_edit_game  = 0;
int g_comm_edit_arena = 0;                          // Active arena choice index being edited in PG_COMM_ARENA_EDIT
s32 g_comm_arena_ovr  = 0;                          // 0 = USE DEFAULT, 1 = CUSTOM (synced to arena.json / commentary_arenas.json)
s32 g_comm_arena_spk[kCommSpkCount] = { 1, 1, 0, 0, 0 };
int g_comm_list_choices[60] = {};
char g_comm_list_labels[60][48] = {};
int g_comm_list_count = 0;

inline u32 comm_pack_mask(const s32 arr[kCommSpkCount]) {
    u32 m = 0u;
    for (int i = 0; i < kCommSpkCount; ++i) if (arr[i]) m |= (1u << i);
    return m;
}
inline void comm_unpack_mask(u32 m, s32 arr[kCommSpkCount]) {
    for (int i = 0; i < kCommSpkCount; ++i) arr[i] = ((m & (1u << i)) != 0u) ? 1 : 0;
}
void comm_booth_defaults() {
    comm_unpack_mask(0x03u, g_comm_def); // JR & King
}
void comm_open_arena_editor(int choice) {
    g_comm_edit_arena = choice;
    const s32 jm = ::arcade_choice_json_comm_mask_native(choice);
    if (jm >= 0) {
        g_comm_arena_ovr = 1;
        comm_unpack_mask(static_cast<u32>(jm), g_comm_arena_spk);
    } else {
        g_comm_arena_ovr = 0;
        const u32 def_m = ::arcade_choice_default_comm_mask_native(choice);
        // When default is JR & King (0x03), reflect user's DEFAULT COMMENTATORS if customized
        const u32 eff_m = (def_m == 0x03u) ? comm_pack_mask(g_comm_def) : def_m;
        comm_unpack_mask(eff_m, g_comm_arena_spk);
    }
}

constexpr int WIZ_N          = 18;
constexpr int WIZ_SLOTS      = 22;
constexpr int WIZ_STICK      = 15;
constexpr int WIZ_SPECIAL    = 19;
constexpr int WIZ_MOVE       = 20;
constexpr int WIZ_STICK_AXES = 8;
constexpr int WIZ_ARC_N      = 12;

constexpr s8 wiz_n64_at[WIZ_N] = { 0, 1, 2, 3, WIZ_MOVE, WIZ_STICK, 4, 5, 6, 7, 8, 9, 10, 11, 12, WIZ_SPECIAL, 13, 14 };
constexpr const char* const wiz_name[WIZ_SLOTS] = {
    "UP", "DOWN", "LEFT", "RIGHT", "A", "B", "Z", "L", "R",
    "C-UP", "C-DOWN", "C-LEFT", "C-RIGHT", "START", "COIN",
    "ANALOG STICK", "STICK DOWN", "STICK LEFT", "STICK RIGHT", "SPECIAL", "LEFT STICK", ""
};
constexpr const char* const wiz_hint[WIZ_SLOTS] = {
    "THE D-PAD (OR THE JOYSTICK THAT MOVES YOU) UP", "THE D-PAD (OR THE JOYSTICK THAT MOVES YOU) DOWN",
    "THE D-PAD (OR THE JOYSTICK THAT MOVES YOU) LEFT", "THE D-PAD (OR THE JOYSTICK THAT MOVES YOU) RIGHT",
    "THE N64 PAD'S A BUTTON", "THE N64 PAD'S B BUTTON", "THE N64 PAD'S Z TRIGGER", "THE N64 PAD'S L BUTTON",
    "THE N64 PAD'S R BUTTON", "THE N64 PAD'S C-UP BUTTON", "THE N64 PAD'S C-DOWN BUTTON",
    "THE N64 PAD'S C-LEFT BUTTON", "THE N64 PAD'S C-RIGHT BUTTON", "START BUTTON  (JOIN / START GAME)",
    "COIN / SELECT BUTTON  (INSERT CREDIT)",
    "THE N64 STICK (TAUNTS, SPECIALS): MOVE IT ROUND  (OF BUTTONS: PUSH IT UP)",
    "THE STICK'S DOWN", "THE STICK'S LEFT", "THE STICK'S RIGHT",
    "HELD: THE STICK PUSHED THE D-PAD'S WAY  (TAUNTS; SPECIAL LIT: FINISHER)",
    "MOVES YOU TOO, WITH THE D-PAD: MOVE IT ROUND  (NONE: SPACE)", ""
};
constexpr s8 wiz_arc_at[WIZ_ARC_N] = { 0, 1, 2, 3, 5, 4, 10, 8, 11, 12, 13, 14 };
constexpr const char* const wiz_arc_name[WIZ_ARC_N] = {
    "UP", "DOWN", "LEFT", "RIGHT", "STRIKE", "GRAPPLE", "RUN",
    "DEFEND", "ACTION", "SPECIAL", "START", "COIN"
};
constexpr const char* const wiz_arc_hint[WIZ_ARC_N] = {
    "JOYSTICK UP", "JOYSTICK DOWN", "JOYSTICK LEFT", "JOYSTICK RIGHT",
    "PUNCHES AND KICKS", "TIE-UPS AND THROWS", "RUN / CLIMB / SLIDE IN",
    "BLOCK STRIKES, REVERSE GRAPPLES  (WITH ACTION: FOCUS)", "PIN / PICK UP / ROPES / WEAPON  (WITH DEFEND: FOCUS)",
    "TAUNT  (SPECIAL LIT, IN A GRAPPLE: FINISHER)",
    "START BUTTON  (JOIN / START GAME)", "COIN / SELECT BUTTON  (INSERT CREDIT)"
};

constexpr int BIND_ROWS     = 19;
constexpr int BIND_STICK_UP = 14;
constexpr int BIND_STICK    = 19;
constexpr int BIND_LIST     = BIND_ROWS + 1;
constexpr const char* const bind_label[BIND_LIST] = {
    "A", "B", "Z", "L", "R", "START", "C-UP", "C-DOWN", "C-LEFT", "C-RIGHT",
    "D-PAD UP (MOVE)", "D-PAD DOWN (MOVE)", "D-PAD LEFT (MOVE)", "D-PAD RIGHT (MOVE)",
    "ANALOG STICK UP", "ANALOG STICK DOWN", "ANALOG STICK LEFT", "ANALOG STICK RIGHT",
    "SPECIAL (STICK PUSH)", "ANALOG STICK"
};
constexpr s8 bind_order[BIND_LIST] = { BIND_STICK, 14, 15, 16, 17, 18, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13 };

// Shared RDRAM addresses table (must match logic_settings_share() in mod/src/logic.c!)
enum SIdx : u32 {
    S_MODE_LATCHED = 0, S_MODE_RUNNING, S_MODE_NEXT, S_MODE_SV_SEEN, S_MODE_MIGRATED,
    S_FREE_PLAY, S_CONTINUE_SECS, S_ATTRACT_DEMOS, S_FAST_GETUP, S_TITANTRON,
    S_FULL_ENTRANCES, S_SELFTEST, S_UNLOCK_ALL, S_RUMBLE_AI, S_COIN_SOUND,
    S_ANN_ON, S_PIC_WINDOW, S_PIC_SHAPE, S_PIC_SMOOTH, S_PIC_LIMIT,
    S_PIC_CRT, S_PIC_HDR, S_HOST_VOLUME, S_HOST_RUMBLE, S_HOST_DEADZONE,
    S_COMM_ON, S_COMM_VOLUME, S_COMM_TALK, S_COMM_LINES, S_COMM_SPLICE,
    S_TRON_SCREENS, S_TRON_LIVE, S_RUMBLE_NO_WOMEN, S_RUMBLE_ENTRANT_CAM, S_RUMBLE_RING_CAM,
    S_RUMBLE_ONE_EACH, S_PAD_SWAP, S_CUSTOM_STORY, S_MERGE_NEXT, S_MERGE_RUNNING,
    S_RUMBLE_SIZE, S_RUMBLE_INTERVAL, S_RUMBLE_RING, S_RUMBLE_START4, S_MENU_IDLE_SECS,
    S_ARCADE_SPEED, S_SPEED_BOOST, S_SETTINGS_LOADED, S_RR_CONT_ON, S_SHORT_MENUS,
    S_SPLASH_ON, S_ATTRACT_ON, S_RULES_PRESET_ON, S_ARC_CONTROLS, S_CTL_MIGRATED,
    S_DBG_CTL_LOADED, S_DBG_CTL_SAVED, S_DBG_CTL_SAVES,
    S_ROSTER_OPT, S_ROSTER_LIVE, S_ROSTER_OPT_LOADED, S_ARCADE_EXTRAS_IN,
    S_LJ_COUNT, S_LJ_PICK, S_LJ_VARIANT, S_SV_SIZE, S_SV_PICK, S_SV_PICK_B, S_SV_RULES_WORD, S_SV_RULES_SET,
    // QA config targets
    S_QA_CTLMODE, S_QA_CTLMAP, S_QA_ON, S_QA_W, S_QA_RULES, S_QA_SETUP_FLAGS, S_QA_DEMO_SET, S_QA_C,
    S_QA_ARENA, S_QA_ARENA2, S_QA_RINGSTAGE, S_QA_WALLS, S_QA_CTL, S_QA_SPECIAL, S_QA_OVER_WAIT,
    S_QA_MATCHES, S_QA_FSLOT, S_QA_BS, S_QA_RR_PORTS, S_QA_RR_FOLDERS, S_QA_RR_FIRST,
    S_QA_RR_OUT, S_QA_RR_OUT_AFTER, S_QA_RR_RING, S_QA_EXTRAS, S_QA_EXTRAS_RULE, S_QA_EXTRAS_WAIT,
    S_QA_LUMBERJACKS, S_QA_SURVIVOR, S_QA_SV_ELIM, S_TEAMS_TRACE, S_QA_SV_P1, S_QA_SV_MENU,
    S_QA_SV_SIZE, S_QA_SV_MASK, S_QA_M7_WALK, S_QA_M7_KEY, S_QA_M7_ROW, S_QA_SV_RULES_CO,
    S_QA_SV_TAUNT_STOCK, S_QA_TAG_REACH, S_QA_SAMEPERSON, S_QA_APRON, S_QA_TL_STATE,
    S_QA_LJ_OUT, S_QA_LJ_ESC, S_QA_LJ_BRAWL, S_QA_LJ_P1, S_QA_LJ_MENU, S_QA_LJ_TRACE,
    S_QA_LJ_BEHIND, S_QA_LJ_SET, S_QA_LJ_CAM, S_QA_CAMPROBE, S_QA_GR_P1, S_QA_GR_TAUNT,
    S_QA_LJ_W, S_QA_VOID_OFF, S_QA_AREA_TRACE, S_QA_OUTFIGHT, S_QA_OF_A, S_QA_OF_B, S_QA_OF_STAGE, S_QA_OF_WX,
    S_QA_RR_RING_FIRST, S_QA_WATCH, S_QA_TABLE, S_QA_HEADGRAB, S_QA_PSPECIAL,
    S_QA_P2, S_QA_P2_AFTER_OP, S_QA_STORY, S_QA_VERSUS, S_QA_VERSUS_P2, S_QA_VARIANT,
    S_QV_TOUR, S_QV_RANDOM, S_VARIANT_QA_RANDOM, S_DBG_TRON_ANY, S_QA_CAM, S_QA_CAM_FROM,
    S_QA_OP, S_QA_OP_AT, S_QA_BIND_ROW, S_DBG_LIST_LABEL, S_QA_FFROM, S_QA_FTO, S_QA_FAS, S_QA_FCYCLE, S_QA_FSUB,
    S_QA_ANIMCOLS, S_QA_MODES, S_QA_REG, S_QA_REG_RIGHT, S_QA_REG_ORDER, S_QA_REG_PLAYER,
    S_QA_OUT_P, S_QA_RR_CREDITS, S_QA_ST_OWN, S_QA_ST_RESULT, S_QA_ST_NO, S_QA_ST_P1, S_QA_ST_ROW,
    // Operator menu & runtime state
    S_OP_OPEN, S_OP_PAUSED, S_MENU_PAGE, S_MENU_SEL, S_MENU_TOP, S_SPEED_PCT,
    S_WIZ_PLAYER, S_WIZ_STEP, S_WIZ_SUB, S_WIZ_STARTS, S_WIZ_RESULT,
    S_BIND_ON, S_BIND_DEV, S_BIND_ROW, S_BIND_DRAIN, S_BIND_LAST, S_BIND_BEGINS, S_BIND_SETS,
    S_QA_PIC_WALK, S_QUIET_OVER, S_REG_GOAL, S_REG_PRESSED,
    S_PHASE, S_GOAL, S_ACTIVE, S_GAME_MODE, S_SP_VERSUS, S_SP_KIND, S_SP_CUSTOM, S_CUSTOM_LAUNCH,
    S_CHALLENGE_ON, S_CHALLENGE_PLAYED, S_CHALLENGER, S_RESUME_PENDING,
    S_RR_PLAYER_OUT, S_RR_RESTORE_DUE, S_LEAVE_FAST, S_SFX_PENDING, S_DBG_OP_DONE,
    S_PAD_PREV, S_PAD_STICK, S_KEY_LATCH,
    S_FN_SET_GOAL, S_FN_START_GAME_OVER,
    S_COUNT
};

u32 g_ptrs[S_COUNT]{};
bool g_ready = false;

// True when the address lies inside the game's RDRAM window (valid mod-side pointer).
inline bool is_mod_ptr(u32 a) { return a >= nm::consts::Memory::kRdramMin && a < nm::consts::Memory::kReadableEnd; }
// Shared-table accessors: A() gives the RDRAM address of a shared variable; rS32/wS32 and
// rU32/wU32 read and write that variable as a signed or unsigned 32-bit value.
inline u32 A(SIdx i) { return g_ptrs[i]; }
// Reads shared variable `i` as s32.
inline s32 rS32(SIdx i) { return static_cast<s32>(nm::ref<s32>(g_ptrs[i])); }
// Writes s32 `v` to shared variable `i`.
inline void wS32(SIdx i, s32 v) { nm::ref<s32>(g_ptrs[i]) = v; }
// Reads shared variable `i` as u32.
inline u32 rU32(SIdx i) { return static_cast<u32>(nm::ref<u32>(g_ptrs[i])); }
// Writes u32 `v` to shared variable `i`.
inline void wU32(SIdx i, u32 v) { nm::ref<u32>(g_ptrs[i]) = v; }

// Host-only F2 UI scratch state
u32 g_pic_sent = 0xFFFFFFFFu;
s32 g_host_a = -1, g_host_b = -1, g_host_c = -1;
int g_nav_last = 0, g_nav_repeat = 0;
int g_menu_note_frames = 0;
const char* g_menu_note = nullptr;
int g_op_pause_was = 0;
int g_wiz_released = 0, g_wiz_space_last = 0, g_wiz_logical = 0;
s8  g_wiz_ax[4]{}, g_wiz_ax_ways[4]{};
char g_wiz[WIZ_SLOTS][16]{};
int g_bind_del_last = 0, g_bind_chain = 0;
int g_pic_walk_t = 0;

// 1 when the title-screen overlay is loaded (its first instruction matches the signature).
inline int title_loaded() { return static_cast<u32>(nm::ref<u32>(nm::addr::title_screen_sig_addr)) == SIG_TITLE ? 1 : 0; }
// 1 when the front end (menus) is running: title code loaded and front-end mode is 0.
inline int in_menus() { return title_loaded() && static_cast<s32>(nm::front_end_mode()) == 0 ? 1 : 0; }
// 1 while a match is in progress (mode -2 and the match frame counter is live).
inline int match_running() { return static_cast<s32>(nm::front_end_mode()) == -2 && static_cast<u16>(nm::match_frames()) != 0xFFFFu ? 1 : 0; }
// 1 when neither player slot is marked active (arcade: nobody has bought in).
inline int nobody_playing() { return !static_cast<s32>(nm::ptr<s32>(A(S_ACTIVE))[0]) && !static_cast<s32>(nm::ptr<s32>(A(S_ACTIVE))[1]); }
// 1 when a single player chose a versus-style match from the story (one-player) side.
inline int vs_solo() { return rS32(S_SP_VERSUS) && rS32(S_GAME_MODE) == GM_STORY; }
// 1 when the current game should return to the versus menus rather than the story menus.
inline int versus_menus() { return rS32(S_GAME_MODE) == GM_VERSUS || vs_solo(); }

// Reads a mod config value by key and coerces u32 / double / bool storage to a u32 (0 if absent).
inline u32 raw_config_u32(const char* key) {
    const recomp::config::ConfigValueVariant val = recomp::mods::get_mod_config_value("nomercy_arcade", key);
    if (const auto* u = std::get_if<uint32_t>(&val)) return *u;
    if (const auto* d = std::get_if<double>(&val)) return static_cast<u32>(static_cast<s32>(*d));
    if (const auto* b = std::get_if<bool>(&val)) return *b ? 1u : 0u;
    return 0u;
}

// Config read with one translation: "continue_secs" is stored as an index 0..5 and returned
// as 5..30 seconds (or `fallback` if out of range). Other keys ignore `fallback`.
inline u32 plat_config(const char* key, u32 fallback) {
    if (std::strcmp(key, "continue_secs") == 0) {
        const u32 i = raw_config_u32("continue_secs");
        return i < 6u ? 5u * (i + 1u) : fallback;
    }
    return raw_config_u32(key);
}

// Config write, the inverse of plat_config: seconds become the stored index, and the value is
// written in whatever type (bool / double / u32) the key already holds.
inline void plat_config_set(const char* key, u32 value) {
    if (std::strcmp(key, "continue_secs") == 0) {
        value = (value >= 5u && value <= 30u) ? (value / 5u - 1u) : 1u;
    }
    const recomp::config::ConfigValueVariant cur = recomp::mods::get_mod_config_value("nomercy_arcade", key);
    if (std::holds_alternative<bool>(cur)) {
        recomp::mods::set_mod_config_value("nomercy_arcade", key, recomp::config::ConfigValueVariant{ value != 0u });
    } else if (std::holds_alternative<double>(cur)) {
        recomp::mods::set_mod_config_value("nomercy_arcade", key, recomp::config::ConfigValueVariant{ static_cast<double>(static_cast<s32>(value)) });
    } else if (std::holds_alternative<uint32_t>(cur)) {
        recomp::mods::set_mod_config_value("nomercy_arcade", key, recomp::config::ConfigValueVariant{ value });
    }
}

// Host-persisted Graphics Mode setting (0 = CLASSIC, 1 = ENHANCED), stored in
// mod_config/graphics_mode.json so it never alters the mod schema.
s32 g_pic_graphics = 0;

void graphics_mode_load() {
    g_pic_graphics = 0;
    if (FILE* f = std::fopen("mod_config/graphics_mode.json", "rb")) {
        char buf[256] = {};
        const size_t n = std::fread(buf, 1, sizeof(buf) - 1, f);
        std::fclose(f);
        buf[n] = '\0';
        if (const char* p = std::strstr(buf, "\"graphics_mode\"")) {
            if (const char* colon = std::strchr(p, ':')) {
                while (*colon == ':' || *colon == ' ' || *colon == '\t') ++colon;
                // Migrate legacy "aaa"/"ultra"/2 and "enhanced"/1 cleanly to 1 (ENHANCED).
                if (std::strncmp(colon, "\"aaa\"", 5) == 0 || std::strncmp(colon, "\"AAA\"", 5) == 0 ||
                    std::strncmp(colon, "\"ultra\"", 7) == 0 || std::strncmp(colon, "\"ULTRA\"", 7) == 0 ||
                    std::strncmp(colon, "\"enhanced\"", 10) == 0 || std::strncmp(colon, "\"ENHANCED\"", 10) == 0 ||
                    *colon == '2' || *colon == '1') {
                    g_pic_graphics = 1;
                }
            }
        }
    }
}

void graphics_mode_save() {
    std::error_code ec;
    std::filesystem::create_directories("mod_config", ec);
    if (FILE* f = std::fopen("mod_config/graphics_mode.json", "wb")) {
        const s32 clamped = std::clamp<s32>(g_pic_graphics, 0, 1);
        std::fprintf(f, "{\n    \"graphics_mode\": %d\n}\n", clamped);
        std::fclose(f);
    }
}

// Host-persisted WWE '13 arena & ringside crowd toggles, stored in
// mod_config/wwe13_settings.json so it never alters the mod schema.
s32 g_wwe13_modern_arenas = 1;
s32 g_wwe13_modern_sent = -1;
s32 g_wwe13_stock_arenas = 0;    // 0 = CLASSIC NM (stock N64 arena & 2D crowd), 1 = 3D STADIUM (WWE '13 bowl, 3D crowd & crowd-fighting)
s32 g_wwe13_stock_sent = -1;
s32 g_wwe13_classic_arenas = 0;  // 0 = 3D STADIUM (WWE '13 bowl & 3D crowd), 1 = CLASSIC NM (N64 floor, square barricade & 2D crowd)
s32 g_wwe13_classic_sent = -1;
s32 g_wwe13_ringside_style = 1;  // 0 = WWE '13, 1 = AKI STYLE
s32 g_wwe13_ringside_sent = -1;
s32 g_wwe13_stands_crowd = 2;    // 0 = 2D CARDS, 1 = LOWER 3D, 2 = FULL 3D
s32 g_wwe13_stands_sent = -1;
s32 g_outside_focus_cam = 1;     // 1 = ON (focus on player's ramp/outside fight when only CPUs remain in ring)
s32 g_hard_cam_mode = 0;         // 0 = CLASSIC, 1 = HARD CAM (2K broadcast angle + rotated controls)

void wwe13_settings_send() {
    const s32 v = g_wwe13_modern_arenas ? 1 : 0;
    if (v != g_wwe13_modern_sent) {
        g_wwe13_modern_sent = v;
        arcade_set_wwe13_modern_arenas_native(v);
    }
    const s32 sa = g_wwe13_stock_arenas ? 1 : 0;
    if (sa != g_wwe13_stock_sent) {
        g_wwe13_stock_sent = sa;
        arcade_set_wwe13_stock_arenas_native(sa);
    }
    const s32 ca = g_wwe13_classic_arenas ? 1 : 0;
    if (ca != g_wwe13_classic_sent) {
        g_wwe13_classic_sent = ca;
        arcade_set_wwe13_classic_arenas_native(ca);
    }
    const s32 rs = g_wwe13_ringside_style ? 1 : 0;
    if (rs != g_wwe13_ringside_sent) {
        g_wwe13_ringside_sent = rs;
        arcade_view_set_ringside_style_native(rs);
    }
    const s32 sc = std::clamp(g_wwe13_stands_crowd, 0, 2);
    if (sc != g_wwe13_stands_sent) {
        g_wwe13_stands_sent = sc;
        arcade_view_set_stands_crowd_native(sc);
    }
}

void wwe13_settings_load() {
    g_wwe13_modern_arenas = 1;
    g_wwe13_stock_arenas = 0;
    g_wwe13_classic_arenas = 0;
    g_wwe13_ringside_style = 1;
    g_wwe13_stands_crowd = 2;
    g_outside_focus_cam = 1;
    g_hard_cam_mode = 0;
    if (FILE* f = std::fopen("mod_config/wwe13_settings.json", "rb")) {
        char buf[512] = {};
        const size_t n = std::fread(buf, 1, sizeof(buf) - 1, f);
        std::fclose(f);
        buf[n] = '\0';
        if (const char* p = std::strstr(buf, "\"wwe13_modern_arenas\"")) {
            if (const char* colon = std::strchr(p, ':')) {
                colon++;
                while (*colon == ' ' || *colon == '\t') colon++;
                if (*colon == '0' || std::strncmp(colon, "false", 5) == 0) {
                    g_wwe13_modern_arenas = 0;
                }
            }
        }
        if (const char* p = std::strstr(buf, "\"wwe13_stock_arenas\"")) {
            if (const char* colon = std::strchr(p, ':')) {
                colon++;
                while (*colon == ' ' || *colon == '\t') colon++;
                if (*colon == '0' || std::strncmp(colon, "false", 5) == 0) {
                    g_wwe13_stock_arenas = 0;
                } else if (*colon == '1' || std::strncmp(colon, "true", 4) == 0) {
                    g_wwe13_stock_arenas = 1;
                }
            }
        }
        if (const char* p = std::strstr(buf, "\"wwe13_classic_arenas\"")) {
            if (const char* colon = std::strchr(p, ':')) {
                colon++;
                while (*colon == ' ' || *colon == '\t') colon++;
                if (*colon == '0' || std::strncmp(colon, "false", 5) == 0) {
                    g_wwe13_classic_arenas = 0;
                } else if (*colon == '1' || std::strncmp(colon, "true", 4) == 0) {
                    g_wwe13_classic_arenas = 1;
                }
            }
        }
        if (const char* p = std::strstr(buf, "\"ringside_crowd_style\"")) {
            if (const char* colon = std::strchr(p, ':')) {
                colon++;
                while (*colon == ' ' || *colon == '\t') colon++;
                if (*colon == '0' || std::strncmp(colon, "false", 5) == 0) {
                    g_wwe13_ringside_style = 0;
                } else if (*colon == '1' || std::strncmp(colon, "true", 4) == 0) {
                    g_wwe13_ringside_style = 1;
                }
            }
        }
        if (const char* p = std::strstr(buf, "\"stands_crowd_mode\"")) {
            if (const char* colon = std::strchr(p, ':')) {
                colon++;
                while (*colon == ' ' || *colon == '\t') colon++;
                if (*colon >= '0' && *colon <= '2') {
                    g_wwe13_stands_crowd = *colon - '0';
                }
            }
        }
        if (const char* p = std::strstr(buf, "\"outside_focus_camera\"")) {
            if (const char* colon = std::strchr(p, ':')) {
                colon++;
                while (*colon == ' ' || *colon == '\t') colon++;
                if (*colon == '0' || std::strncmp(colon, "false", 5) == 0) {
                    g_outside_focus_cam = 0;
                } else if (*colon == '1' || std::strncmp(colon, "true", 4) == 0) {
                    g_outside_focus_cam = 1;
                }
            }
        }
        if (const char* p = std::strstr(buf, "\"hard_cam_mode\"")) {
            if (const char* colon = std::strchr(p, ':')) {
                colon++;
                while (*colon == ' ' || *colon == '\t') colon++;
                if (*colon == '0' || std::strncmp(colon, "false", 5) == 0) {
                    g_hard_cam_mode = 0;
                } else if (*colon == '1' || std::strncmp(colon, "true", 4) == 0) {
                    g_hard_cam_mode = 1;
                }
            }
        }
    }
    if (const char* e = std::getenv("WCW_RINGSIDE_CROWD"); e && e[0]) {
        g_wwe13_ringside_style = (std::atoi(e) != 0) ? 1 : 0;
    }
    if (const char* e = std::getenv("WCW_STANDS_CROWD"); e && e[0]) {
        g_wwe13_stands_crowd = std::clamp(std::atoi(e), 0, 2);
    }
    if (const char* e = std::getenv("WCW_OUTSIDE_FOCUS_CAM"); e && e[0]) {
        g_outside_focus_cam = (std::atoi(e) != 0) ? 1 : 0;
    }
    if (const char* e = std::getenv("WCW_HARD_CAM"); e && e[0]) {
        g_hard_cam_mode = (std::atoi(e) != 0) ? 1 : 0;
    }
    if (const char* e = std::getenv("WCW_STOCK_ARENAS"); e && e[0]) {
        g_wwe13_stock_arenas = (std::atoi(e) != 0) ? 1 : 0;
    }
    if (const char* e = std::getenv("WCW_CLASSIC_WWE13"); e && e[0]) {
        g_wwe13_classic_arenas = (std::atoi(e) != 0) ? 1 : 0;
    }
    wwe13_settings_send();
}

void wwe13_settings_save() {
    std::error_code ec;
    std::filesystem::create_directories("mod_config", ec);
    if (FILE* f = std::fopen("mod_config/wwe13_settings.json", "wb")) {
        std::fprintf(f, "{\n    \"wwe13_modern_arenas\": %d,\n    \"wwe13_stock_arenas\": %d,\n    \"wwe13_classic_arenas\": %d,\n    \"ringside_crowd_style\": %d,\n    \"stands_crowd_mode\": %d,\n    \"outside_focus_camera\": %d,\n    \"hard_cam_mode\": %d\n}\n",
                     g_wwe13_modern_arenas ? 1 : 0, g_wwe13_stock_arenas ? 1 : 0, g_wwe13_classic_arenas ? 1 : 0, g_wwe13_ringside_style ? 1 : 0, std::clamp(g_wwe13_stands_crowd, 0, 2), g_outside_focus_cam ? 1 : 0, g_hard_cam_mode ? 1 : 0);
        std::fclose(f);
    }
    wwe13_settings_send();
}

// Host-persisted graphics & sound enhancement toggles (mod_config/enhancements.json).
// Every visual or audio enhancement has an explicit toggle in F2 Options (PICTURE / SOUND & FEEL).
s32 g_opt_audio_48k      = 1;  // 48 kHz Hi-Fi host mixer output
s32 g_opt_stereo_sfx     = 1;  // Camera-relative spatial stereo SFX panning
s32 g_opt_custom_sfx     = 0;  // 64-voice host WAV/OGG SFX overrides (OFF = original No Mercy SFX)
s32 g_opt_hd_sprites     = 0;  // Optional 4x upscaled HUD, menus, logos & sprites in Enhanced mode (OFF by default)
s32 g_opt_hd_overlays    = 1;  // Full-color RGBA8 HD VS backdrops / banners / nameplates
s32 g_opt_smooth_normals = 1;  // Welded smooth wrestler normals & metallic belts
s32 g_opt_texpacks       = 1;  // Drop-in PNG texture packs (texturepacks/)
s32 g_opt_atmosphere     = 1;  // Enhanced arena atmosphere (entrance pyro / spotlights)
s32 g_opt_pack_select    = 1;  // 2-level Game/Pack Select grid before Superstar Select
s32 g_opt_focus_nearest_4 = 0; // In 5+ wrestler matches, cycle focus through nearest 4 opponents only
s32 g_opt_target_tri     = 0;  // 3D Target Triangle: 0=OFF, 1=ON SWITCH, 2=ALWAYS ON
s32 g_opt_target_solid   = 0;  // 3D Target Triangle Transparency: 0=TRANSPARENT, 1=SOLID
s32 g_opt_target_scope   = 1;  // 3D Target Triangle Scope: 0=ALWAYS, 1=3+, 2=6+, 3=10+
s32 g_opt_target_style   = 0;  // Multiplayer Style: 0=COLOR+P#, 1=COLOR ONLY, 2=SHAPES, 3=SHAPES+P#
s32 g_opt_aim_pad        = 0;  // Hold-Focus 3D Circular Aim Pad: 0=OFF, 1=ON
s32 g_opt_aim_pad_scope  = 1;  // Hold-Focus Aim Pad Scope: 0=ALWAYS, 1=3+, 2=6+, 3=10+
s32 g_opt_shop_enabled   = 0;  // SmackDown Mall Shop: 0=OFF (hidden, Superstar & Pak stay), 1=ON
s32 g_opt_rumble_chyna   = 1;  // Chyna in Royal Rumble random draws: 1=ON (default), 0=OFF
s32 g_opt_rumble_elim_mode = 0; // Royal Rumble elimination behavior: 0=END MATCH, 1=SPECTATE, 2=NEXT ENTRANT, 3=CONTINUE
s32 g_opt_always_special = 0;  // Always Special meter: 0=OFF, 1=PLAYERS ONLY, 2=ALL
s32 g_opt_hiac_cell_style = 0; // Hell in a Cell style: 0=AUTO, 1=CLASSIC NM, 2=WWE '13 (forced regardless of arena)
s32 g_opt_hiac_special_cams = 1; // Hell in a Cell special/cinematic camera cuts: 1=ON (default), 0=OFF (stock camera)
s32 g_targeting_back_pg  = PG_GAME;
s32 g_game_sub_sel       = 0;
s32 g_game_sub_top       = 0;

s32 g_sent_audio_48k      = -1;
s32 g_sent_stereo_sfx     = -1;
s32 g_sent_custom_sfx     = -1;
s32 g_sent_hd_sprites     = -1;
s32 g_sent_hd_overlays    = -1;
s32 g_sent_smooth_normals = -1;
s32 g_sent_texpacks       = -1;
s32 g_sent_atmosphere     = -1;
s32 g_sent_pack_select    = -1;
s32 g_sent_focus_nearest_4 = -1;

void enhancements_send() {
    auto push = [](s32 val, s32& sent, auto fn) {
        const s32 b = val ? 1 : 0;
        if (b != sent) { sent = b; fn(b); }
    };
    push(g_opt_audio_48k,      g_sent_audio_48k,      arcade_audio_set_48k_native);
    push(g_opt_stereo_sfx,     g_sent_stereo_sfx,     arcade_sfx_set_stereo_pan);
    push(g_opt_custom_sfx,     g_sent_custom_sfx,     arcade_sfx_set_enabled);
    push(g_opt_hd_sprites,     g_sent_hd_sprites,     arcade_view_set_hd_sprites_native);
    push(g_opt_hd_overlays,    g_sent_hd_overlays,    arcade_arenas_set_hd_overlays_native);
    push(g_opt_smooth_normals, g_sent_smooth_normals, arcade_view_set_smooth_normals_native);
    push(g_opt_atmosphere,     g_sent_atmosphere,     arcade_view_set_atmosphere_native);
    push(g_opt_pack_select,    g_sent_pack_select,    native::roster_set_pack_select);
    push(g_opt_focus_nearest_4, g_sent_focus_nearest_4, native::teams_set_focus_nearest_4);
    native::hiac_set_cell_style(std::clamp<s32>(g_opt_hiac_cell_style, 0, 2));
    native::hiac_set_special_cams(g_opt_hiac_special_cams != 0);
    {
        native::TargetingSettings ts{};
        ts.triangle_mode  = std::clamp<s32>(g_opt_target_tri, 0, 2);
        ts.triangle_solid = g_opt_target_solid ? 1 : 0;
        ts.triangle_scope = std::clamp<s32>(g_opt_target_scope, 0, 3);
        ts.mp_style       = std::clamp<s32>(g_opt_target_style, 0, 3);
        ts.aim_pad_on     = g_opt_aim_pad ? 1 : 0;
        ts.aim_pad_scope  = std::clamp<s32>(g_opt_aim_pad_scope, 0, 3);
        native::targeting_set_settings(ts);
    }
    const s32 tp = g_opt_texpacks ? 1 : 0;
    if (tp != g_sent_texpacks) {
        const bool had_prev = (g_sent_texpacks >= 0);
        g_sent_texpacks = tp;
        arcade_texpacks_set_enabled(tp);
        if (had_prev) arcade_view_flush_texpacks_native();
    }
}

void enhancements_load() {
    g_opt_audio_48k = 1; g_opt_stereo_sfx = 1; g_opt_custom_sfx = 0;
    g_opt_hd_sprites = 0; g_opt_hd_overlays = 1; g_opt_smooth_normals = 1; g_opt_texpacks = 1; g_opt_atmosphere = 1;
    g_opt_pack_select = 1; g_opt_focus_nearest_4 = 0;
    g_opt_target_tri = 0; g_opt_target_solid = 0; g_opt_target_scope = 1;
    g_opt_target_style = 0; g_opt_aim_pad = 0; g_opt_aim_pad_scope = 1;
    g_opt_shop_enabled = 0;
    g_opt_hiac_special_cams = 1;
    if (FILE* f = std::fopen("mod_config/enhancements.json", "rb")) {
        char buf[2048] = {};
        const size_t n = std::fread(buf, 1, sizeof(buf) - 1, f);
        std::fclose(f);
        buf[n] = '\0';
        auto rd = [&](const char* key, s32& dst) {
            if (const char* p = std::strstr(buf, key)) {
                if (const char* colon = std::strchr(p, ':')) {
                    colon++;
                    while (*colon == ' ' || *colon == '\t') colon++;
                    if (*colon == '0' || std::strncmp(colon, "false", 5) == 0) dst = 0;
                    else if (*colon == '1' || std::strncmp(colon, "true", 4) == 0) dst = 1;
                }
            }
        };
        auto rdi = [&](const char* key, s32& dst, s32 lo, s32 hi) {
            if (const char* p = std::strstr(buf, key)) {
                if (const char* colon = std::strchr(p, ':')) {
                    colon++;
                    while (*colon == ' ' || *colon == '\t') colon++;
                    if (*colon >= '0' && *colon <= '9') {
                        const s32 v = std::atoi(colon);
                        dst = std::clamp<s32>(v, lo, hi);
                    }
                }
            }
        };
        rd("\"audio_48k\"",      g_opt_audio_48k);
        rd("\"stereo_sfx\"",     g_opt_stereo_sfx);
        rd("\"custom_sfx\"",     g_opt_custom_sfx);
        rd("\"hd_sprites\"",     g_opt_hd_sprites);
        rd("\"hd_overlays\"",    g_opt_hd_overlays);
        rd("\"smooth_normals\"", g_opt_smooth_normals);
        rd("\"hd_texpacks\"",    g_opt_texpacks);
        rd("\"atmosphere\"",     g_opt_atmosphere);
        rd("\"pack_select\"",    g_opt_pack_select);
        rd("\"focus_nearest_4\"", g_opt_focus_nearest_4);
        rdi("\"target_triangle\"",    g_opt_target_tri, 0, 2);
        rd("\"target_solid\"",        g_opt_target_solid);
        rdi("\"target_scope\"",       g_opt_target_scope, 0, 3);
        rdi("\"target_mp_style\"",    g_opt_target_style, 0, 3);
        rd("\"target_aim_pad\"",      g_opt_aim_pad);
        rdi("\"target_aim_scope\"",   g_opt_aim_pad_scope, 0, 3);
        rd("\"shop_enabled\"",        g_opt_shop_enabled);
        rd("\"rumble_chyna\"",        g_opt_rumble_chyna);
        rdi("\"rumble_elim_mode\"",   g_opt_rumble_elim_mode, 0, 3);
        rdi("\"always_special\"",     g_opt_always_special, 0, 2);
        {
            s32 legacy_classic = 0;
            rd("\"hiac_classic_textures\"", legacy_classic);
            g_opt_hiac_cell_style = legacy_classic ? 1 : 0;
            rdi("\"hiac_cell_style\"", g_opt_hiac_cell_style, 0, 2);
            rd("\"hiac_special_cams\"", g_opt_hiac_special_cams);
        }
    }
    if (const char* e = std::getenv("WCW_HIAC_STYLE"); e && e[0] >= '0' && e[0] <= '2' && e[1] == '\0') g_opt_hiac_cell_style = e[0] - '0';
    if (const char* e = std::getenv("WCW_HIAC_SPECIAL_CAMS"); e && (e[0] == '0' || e[0] == '1') && e[1] == '\0') g_opt_hiac_special_cams = e[0] - '0';
    if (const char* e = std::getenv("WCW_SHOP_ENABLED"); e && e[0] == '0' && e[1] == '\0') g_opt_shop_enabled = 0;
    else if (const char* e = std::getenv("WCW_SHOP_ENABLED"); e && e[0] == '1' && e[1] == '\0') g_opt_shop_enabled = 1;
    if (const char* e = std::getenv("WCW_HD_SPRITES"); e && (e[0] == '0' || e[0] == '1') && e[1] == '\0') g_opt_hd_sprites = e[0] - '0';
    if (const char* e = std::getenv("WCW_AUDIO_48K"); e && e[0] == '0' && e[1] == '\0') g_opt_audio_48k = 0;
    if (const char* e = std::getenv("WCW_SFX"); e && e[0] == '0' && e[1] == '\0') g_opt_custom_sfx = 0;
    else if (const char* e = std::getenv("WCW_SFX"); e && e[0] == '1' && e[1] == '\0') g_opt_custom_sfx = 1;
    if (const char* e = std::getenv("WCW_RUMBLE_CHYNA"); e && (e[0] == '0' || e[0] == '1') && e[1] == '\0') g_opt_rumble_chyna = e[0] - '0';
    if (const char* e = std::getenv("WCW_RUMBLE_ELIM_MODE"); e && (e[0] >= '0' && e[0] <= '3') && e[1] == '\0') g_opt_rumble_elim_mode = e[0] - '0';
    if (const char* e = std::getenv("WCW_ALWAYS_SPECIAL"); e && (e[0] >= '0' && e[0] <= '2') && e[1] == '\0') g_opt_always_special = e[0] - '0';
    enhancements_send();
}

void enhancements_save() {
    std::error_code ec;
    std::filesystem::create_directories("mod_config", ec);
    if (FILE* f = std::fopen("mod_config/enhancements.json", "wb")) {
        std::fprintf(f,
            "{\n"
            "    \"audio_48k\": %d,\n"
            "    \"stereo_sfx\": %d,\n"
            "    \"custom_sfx\": %d,\n"
            "    \"hd_sprites\": %d,\n"
            "    \"hd_overlays\": %d,\n"
            "    \"smooth_normals\": %d,\n"
            "    \"hd_texpacks\": %d,\n"
            "    \"atmosphere\": %d,\n"
            "    \"pack_select\": %d,\n"
            "    \"focus_nearest_4\": %d,\n"
            "    \"target_triangle\": %d,\n"
            "    \"target_solid\": %d,\n"
            "    \"target_scope\": %d,\n"
            "    \"target_mp_style\": %d,\n"
            "    \"target_aim_pad\": %d,\n"
            "    \"target_aim_scope\": %d,\n"
            "    \"shop_enabled\": %d,\n"
            "    \"rumble_chyna\": %d,\n"
            "    \"rumble_elim_mode\": %d,\n"
            "    \"always_special\": %d,\n"
            "    \"hiac_cell_style\": %d,\n"
            "    \"hiac_special_cams\": %d\n"
            "}\n",
            g_opt_audio_48k ? 1 : 0, g_opt_stereo_sfx ? 1 : 0, g_opt_custom_sfx ? 1 : 0,
            g_opt_hd_sprites ? 1 : 0, g_opt_hd_overlays ? 1 : 0, g_opt_smooth_normals ? 1 : 0, g_opt_texpacks ? 1 : 0,
            g_opt_atmosphere ? 1 : 0, g_opt_pack_select ? 1 : 0, g_opt_focus_nearest_4 ? 1 : 0,
            std::clamp<s32>(g_opt_target_tri, 0, 2), g_opt_target_solid ? 1 : 0,
            std::clamp<s32>(g_opt_target_scope, 0, 3), std::clamp<s32>(g_opt_target_style, 0, 3),
            g_opt_aim_pad ? 1 : 0, std::clamp<s32>(g_opt_aim_pad_scope, 0, 3),
            g_opt_shop_enabled ? 1 : 0, g_opt_rumble_chyna ? 1 : 0,
            std::clamp<s32>(g_opt_rumble_elim_mode, 0, 3),
            std::clamp<s32>(g_opt_always_special, 0, 2),
            std::clamp<s32>(g_opt_hiac_cell_style, 0, 2),
            g_opt_hiac_special_cams ? 1 : 0);
        std::fclose(f);
    }
    enhancements_send();
}

// Tracks the last host window mode observed on the game thread so external toggles
// (double-click, Alt+Enter, F11) stay synchronized with F2 -> PICTURE -> DISPLAY and config.
int g_last_host_win = -1;

void sync_window_mode_from_host() {
    if (!g_ready || rS32(S_QA_PIC_WALK)) return;
    const int host_win = arcade_view_window_mode() ? 1 : 0;
    if (g_last_host_win >= 0 && host_win != g_last_host_win) {
        wS32(S_PIC_WINDOW, host_win);
        g_pic_sent = (g_pic_sent & ~1u) | static_cast<u32>(host_win);
        plat_config_set("picture_window", static_cast<u32>(host_win));
    }
    g_last_host_win = host_win;
}

// Packs the picture options (window, shape, smoothing, frame limit, CRT, HDR, graphics mode)
// into one word and sends it to the host view, but only when it differs from the last word sent.
void picture_send() {
    const u32 v = static_cast<u32>(rS32(S_PIC_WINDOW)) |
                  (static_cast<u32>(rS32(S_PIC_SHAPE)) << 1) |
                  (static_cast<u32>(rS32(S_PIC_SMOOTH)) << 4) |
                  (static_cast<u32>(rS32(S_PIC_LIMIT)) << 5) |
                  (static_cast<u32>(rS32(S_PIC_CRT)) << 6) |
                  (static_cast<u32>(rS32(S_PIC_HDR)) << 8) |
                  (static_cast<u32>(std::clamp<s32>(g_pic_graphics, 0, 1)) << 9);
    if (v != g_pic_sent) {
        g_pic_sent = v;
        arcade_view_set_picture_native(v);
        g_last_host_win = arcade_view_window_mode() ? 1 : 0;
    }
}

// Sends main volume, rumble strength and stick dead zone to the host when any of them changed.
void host_send() {
    const s32 a = rS32(S_HOST_VOLUME), b = rS32(S_HOST_RUMBLE), c = rS32(S_HOST_DEADZONE);
    if (a != g_host_a || b != g_host_b || c != g_host_c) {
        g_host_a = a; g_host_b = b; g_host_c = c;
        arcade_host_set_native(a, b, c);
    }
}

void comm_booth_load() {
    comm_booth_defaults(); // JR & King (0x03) ON by default
    if (FILE* f = std::fopen("mod_config/commentary_booth.json", "rb")) {
        char buf[512] = {};
        const size_t n = std::fread(buf, 1, sizeof(buf) - 1, f);
        std::fclose(f);
        if (n > 0) {
            if (const char* p = std::strstr(buf, "\"default_mask\"")) {
                if (const char* c = std::strchr(p, ':')) {
                    const int v = std::atoi(c + 1);
                    if (v >= 0 && v <= 0x1F) {
                        comm_unpack_mask(static_cast<u32>(v), g_comm_def);
                    }
                }
            }
        }
    }
    ::arcade_choice_reload_comm_json_native();
}
void comm_booth_save() {
    const u32 m = comm_pack_mask(g_comm_def) & 0x1Fu;
    std::error_code ec;
    std::filesystem::create_directories("mod_config", ec);
    if (FILE* f = std::fopen("mod_config/commentary_booth.json", "wb")) {
        std::fprintf(f, "{\n  \"default_mask\": %u\n}\n", unsigned(m));
        std::fclose(f);
    }
}

// One-time upgrade of older saved settings: forces titantron off below v2, converts the old
// arcade "enabled" switch to game_mode below v5, resets the control mode below v6, then stamps
// the current settings version.
void settings_migrate() {
    const int sv = static_cast<int>(plat_config("settings_version", 0u));
    wS32(S_MODE_SV_SEEN, sv);
    if (sv < 2) plat_config_set("titantron", 0u);
    if (sv >= 1 && sv < 6) {
        plat_config_set("controls", 0u);
        wS32(S_CTL_MIGRATED, 1);
    }
    if (sv < SETTINGS_VERSION) plat_config_set("settings_version", static_cast<u32>(SETTINGS_VERSION));
}

// Returns the running game mode (REGULAR or ARCADE). On first call it migrates old settings
// and latches the saved mode, so a mode change only takes effect at the next start-up.
int nm_mode_impl() {
    if (!g_ready) return MODE_REGULAR;
    if (!rS32(S_MODE_LATCHED)) {
        settings_migrate();
        int m = static_cast<int>(plat_config("game_mode", MODE_REGULAR)) == MODE_ARCADE ? MODE_ARCADE : MODE_REGULAR;
        const auto& qacli = native::qa_cli();
        const int running_m = (qacli.scenario == "arcade") ? MODE_ARCADE
                            : ((!qacli.scenario.empty() || !qacli.caw_spec.empty() || !qacli.hiac_qa.empty()) ? MODE_REGULAR : m);
        wS32(S_MODE_RUNNING, running_m);
        wS32(S_MODE_NEXT, m);
        wS32(S_MODE_LATCHED, 1);
    }
    return rS32(S_MODE_RUNNING);
}

// 1 when the running mode is ARCADE.
inline int nm_arcade_impl() { return nm_mode_impl() == MODE_ARCADE ? 1 : 0; }
// Picks the arcade or the regular config key name for options that are stored per mode.
inline const char* mode_key(const char* ak, const char* rk) { return nm_arcade_impl() ? ak : rk; }

// Resets every roster switch to on, then applies the saved "No Mercy Plus media" option to
// both the edited and the live copy.
void roster_opts_load_impl() {
    if (!g_ready) return;
    nm_mode_impl();
    const P<s32> ro_opt = nm::ptr<s32>(A(S_ROSTER_OPT));
    const P<s32> ro_live = nm::ptr<s32>(A(S_ROSTER_LIVE));
    for (int k = 0; k < ROSTER_OPTS; k++) {
        ro_opt[k] = 1;
        ro_live[k] = 1;
    }
    // Global No Mercy Plus media toggle removed (Round 8 Item #1): per-wrestler nmplus\ assets
    // now handle stock No Mercy themes & Titantron videos cleanly without a global override.
    ro_opt[RO_MEDIA] = 0;
    ro_live[RO_MEDIA] = 0;
    wS32(S_ROSTER_OPT_LOADED, 1);
}

// Loads every setting from the config store into the shared RDRAM variables, clamping
// out-of-range values to their defaults, and pushes picture/host values to the host.
// Also loads the QA/debug automation targets, most of which only apply when qa_mode is on.
void load_settings_impl() {
    // Mode latch and roster switches first.
    if (!g_ready) return;
    nm_mode_impl();
    wS32(S_MODE_NEXT, static_cast<int>(plat_config("game_mode", MODE_REGULAR)) == MODE_ARCADE ? MODE_ARCADE : MODE_REGULAR);
    roster_opts_load_impl();
    native::weapons_init();
    native::weapons_load_config();
    // Game, coin, entrance and titantron options.
    wS32(S_FREE_PLAY, static_cast<s32>(plat_config("free_play", 0u)));
    int cs = static_cast<int>(plat_config("continue_secs", 10u));
    if (cs < 5 || cs > 30) cs = 10;
    wS32(S_CONTINUE_SECS, cs);
    wS32(S_ATTRACT_DEMOS, plat_config("attract_demos", 1u) != 0u ? 1 : 0);
    wS32(S_FAST_GETUP, plat_config(mode_key("fast_getup", "fast_getup_regular"), 1u) != 0u ? 1 : 0);
    wS32(S_RR_CONT_ON, plat_config(mode_key("rumble_continue_arcade", "rumble_continue_regular"), 1u) != 0u ? 1 : 0);
    wS32(S_SHORT_MENUS, plat_config(mode_key("short_menus_arcade", "short_menus_regular"), 1u) != 0u ? 1 : 0);
    wS32(S_SPLASH_ON, plat_config(mode_key("splash_arcade", "splash_regular"), 1u) != 0u ? 1 : 0);
    wS32(S_ATTRACT_ON, plat_config(mode_key("attract_arcade", "attract_regular"), 1u) != 0u ? 1 : 0);
    wS32(S_RULES_PRESET_ON, plat_config(mode_key("rumble_rules_arcade", "rumble_rules_regular"), 1u) != 0u ? 1 : 0);
    wS32(S_UNLOCK_ALL, plat_config("unlock_all", 1u) != 0u ? 1 : 0);
    wS32(S_RUMBLE_AI, plat_config("rumble_ai", 1u) != 0u ? 1 : 0);
    int csnd = static_cast<int>(plat_config("coin_sound", 1u));
    if (csnd < 0 || csnd > COIN_SOUNDS) csnd = 1;
    wS32(S_COIN_SOUND, csnd);
    wS32(S_TITANTRON, plat_config("titantron", 0u) != 0u ? 1 : 0);
    wS32(S_FULL_ENTRANCES, plat_config("full_entrances", 1u) != 0u ? 1 : 0);
    wS32(S_TRON_SCREENS, plat_config("titantron_screens", 1u) != 0u ? 1 : 0);
    wS32(S_TRON_LIVE, plat_config("titantron_live", 1u) != 0u ? 1 : 0);
    // Picture and host (volume / rumble / dead zone) options, sent to the host at once.
    wS32(S_PIC_WINDOW, static_cast<s32>(plat_config("picture_window", 0u)));
    wS32(S_PIC_SHAPE, static_cast<s32>(plat_config("picture_shape", 0u)));
    wS32(S_PIC_SMOOTH, plat_config("picture_smooth", 1u) != 0u ? 1 : 0);
    wS32(S_PIC_LIMIT, static_cast<s32>(plat_config("picture_limit", 0u)));
    wS32(S_PIC_CRT, static_cast<s32>(plat_config("picture_crt", 0u)));
    wS32(S_PIC_HDR, plat_config("picture_hdr", 0u) != 0u ? 1 : 0);
    graphics_mode_load();
    wwe13_settings_load();
    enhancements_load();
    picture_send();
    wS32(S_HOST_VOLUME, static_cast<s32>(plat_config("main_volume", 100u)));
    wS32(S_HOST_RUMBLE, static_cast<s32>(plat_config("rumble_strength", 25u)));
    wS32(S_HOST_DEADZONE, static_cast<s32>(plat_config("stick_deadzone", 5u)));
    host_send();
    // Royal Rumble, lumberjack and survivor match options, each clamped to its legal range.
    wS32(S_RUMBLE_NO_WOMEN, plat_config("rumble_no_women", 1u) != 0u ? 1 : 0);
    wS32(S_RUMBLE_ENTRANT_CAM, plat_config("rumble_entrant_cam", 0u) != 0u ? 1 : 0);
    wS32(S_RUMBLE_RING_CAM, plat_config("rumble_ring_cam", 0u) != 0u ? 1 : 0);
    wS32(S_RUMBLE_ONE_EACH, plat_config("rumble_one_each", 1u) != 0u ? 1 : 0);
    wS32(S_CUSTOM_STORY, plat_config("custom_story", 1u) != 0u ? 1 : 0);
    const int mn = plat_config("auto_merge", 0u) != 0u ? 1 : 0;
    wS32(S_MERGE_NEXT, mn);
    if (rS32(S_MERGE_RUNNING) < 0) wS32(S_MERGE_RUNNING, mn);
    const int swap = plat_config("pad_swap", 0u) != 0u ? 1 : 0;
    if (swap != rS32(S_PAD_SWAP)) { arcade_pad_swap_native(); wS32(S_PAD_SWAP, swap); }
    wS32(S_SELFTEST, plat_config("selftest", 0u) != 0u ? 1 : 0);
    // Built-in Royal Rumble match defaults (configurable per-match on the in-game NUMBER screen).
    int rsz = 30;
    if (const char* es = std::getenv("WCW_RUMBLE_SIZE"); es && es[0]) rsz = std::atoi(es);
    if (rsz < 2 || rsz > 40) rsz = 30;
    wS32(S_RUMBLE_SIZE, rsz);
    int ljc = static_cast<int>(plat_config("lumberjacks", 12u));
    if (ljc < 2 || ljc > NM_SLOTS_CAP - 2) ljc = 12;
    wS32(S_LJ_COUNT, ljc);
    wS32(S_LJ_PICK, plat_config("lumberjack_pick", 0u) != 0u ? 1 : 0);
    int ljv = static_cast<int>(plat_config("lumberjack_match", 0u));
    if (ljv < 0 || ljv > 2) ljv = 0;
    wS32(S_LJ_VARIANT, ljv);
    int svs = static_cast<int>(plat_config("survivor_size", 4u));
    if (svs < 2 || svs > 8) svs = 4;
    wS32(S_SV_SIZE, svs);
    wS32(S_SV_PICK, plat_config("survivor_pick", 0u) != 0u ? 1 : 0);
    wS32(S_SV_PICK_B, plat_config("survivor_pick_b", 0u) != 0u ? 1 : 0);
    wS32(S_SV_RULES_SET, plat_config("survivor_rules_set", 0u) != 0u ? 1 : 0);
    wU32(S_SV_RULES_WORD, (plat_config("survivor_rules_lo", 0u) & 0xFFFFu) | ((plat_config("survivor_rules_hi", 0u) & 0xFFFFu) << 16));
    int riv = 30;
    if (const char* ei = std::getenv("WCW_RUMBLE_INTERVAL"); ei && ei[0]) riv = std::atoi(ei);
    if (riv < 2 || riv > 120) riv = 30;
    wS32(S_RUMBLE_INTERVAL, riv);
    wS32(S_RUMBLE_START4, 0);
    int mis = static_cast<int>(plat_config("menu_idle_secs", 90u));
    if (mis < 0 || mis > 300) mis = 90;
    mis -= mis % 30;
    wS32(S_MENU_IDLE_SECS, mis);
    int rrng = 6;
    if (const char* er = std::getenv("WCW_RUMBLE_RING"); er && er[0]) rrng = std::atoi(er);
    if (rrng < 4 || rrng > NM_SLOTS_CAP) rrng = 6;
    wS32(S_RUMBLE_RING, rrng);
    // Game speed, commentary and control mode.
    wS32(S_ARCADE_SPEED, plat_config(mode_key("arcade_speed", "regular_speed"), 1u) != 0u ? 1 : 0);
    int spb = static_cast<int>(plat_config("speed_boost", 15u));
    if (spb < 5 || spb > 30) spb = 15;
    spb -= spb % 5;
    wS32(S_SPEED_BOOST, spb);
    wS32(S_COMM_ON, plat_config("commentary", 1u) != 0u ? 1 : 0);
    wS32(S_ANN_ON, plat_config("announcers", 1u) != 0u ? 1 : 0);
    {
        const u32 c = plat_config("controls", 0u);
        wS32(S_ARC_CONTROLS, c != 0u ? 1 : 0);
        wU32(S_DBG_CTL_LOADED, c + 1u);
    }
    wS32(S_QA_CTLMODE, plat_config("qa_ctlmode", 0u) != 0u ? 1 : 0);
    wS32(S_QA_CTLMAP, plat_config("qa_ctlmap", 0u) != 0u ? 1 : 0);
    int cv = static_cast<int>(plat_config("commentary_volume", 80u));
    if (cv < 0 || cv > 100) cv = 80;
    cv -= cv % 10;
    wS32(S_COMM_VOLUME, cv);
    int ct = static_cast<int>(plat_config("commentary_talk", 2u));
    if (ct < 0 || ct > 3) ct = 2;
    wS32(S_COMM_TALK, ct);
    wS32(S_COMM_LINES, 0);
    wS32(S_COMM_SPLICE, 1); // Nuke Splice commentary is always enabled
    comm_booth_load();

    // QA / debug automation targets.
    const int qa_on = static_cast<int>(plat_config("qa_mode", 0u));
    wS32(S_QA_ON, qa_on);
    static constexpr const char* const kw[4] = { "qa_w1", "qa_w2", "qa_w3", "qa_w4" };
    static constexpr const char* const kc[4] = { "qa_c1", "qa_c2", "qa_c3", "qa_c4" };
    static constexpr const char* const kctl[4] = { "qa_ctl1", "qa_ctl2", "qa_ctl3", "qa_ctl4" };
    for (int i = 0; i < 4; i++) {
        nm::ptr<s32>(A(S_QA_W))[i] = static_cast<s32>(plat_config(kw[i], 0u));
        nm::ptr<s32>(A(S_QA_C))[i] = static_cast<s32>(plat_config(kc[i], 0u) & 3u);
        nm::ptr<s32>(A(S_QA_CTL))[i] = static_cast<s32>(plat_config(kctl[i], 0u));
    }
    wS32(S_QA_RULES, static_cast<s32>(plat_config("qa_rules", 0u) & 0x3Fu));
    wU32(S_QA_SETUP_FLAGS, plat_config("qa_setup_flags", 0u));
    int ds = static_cast<int>(plat_config("qa_demo_set", 1u));
    if (ds < 0 || ds > 8 || ds == 5) ds = 1;
    wS32(S_QA_DEMO_SET, ds);
    wS32(S_QA_ARENA, static_cast<s32>(plat_config("qa_arena", 0u)));
    wS32(S_QA_ARENA2, static_cast<s32>(plat_config("qa_arena2", 0u)));
    wS32(S_QA_RINGSTAGE, static_cast<s32>(plat_config("qa_ringstage", 0u)));
    wS32(S_QA_WALLS, static_cast<s32>(plat_config("qa_walls", 0u)));
    wS32(S_QA_SPECIAL, static_cast<s32>(plat_config("qa_special", 0u)));
    wS32(S_QA_OVER_WAIT, static_cast<s32>(plat_config("qa_over_wait", 2u)));
    wS32(S_QA_MATCHES, static_cast<s32>(plat_config("qa_matches", 0u)));
    wS32(S_QA_FSLOT, qa_on ? static_cast<s32>(plat_config("qa_fslot", 0u)) : 0);
    wS32(S_QA_BS, qa_on == 2 ? static_cast<s32>(plat_config("qa_bsuplex", 0u)) : 0);
    wS32(S_QA_RR_PORTS, qa_on == 2 ? static_cast<s32>(plat_config("qa_rr_ports", 0u)) : 0);
    wS32(S_QA_RR_FOLDERS, qa_on == 2 ? static_cast<s32>(plat_config("qa_rr_folders", 0u)) : 0);
    wS32(S_QA_RR_FIRST, qa_on == 2 ? static_cast<s32>(plat_config("qa_rr_first", 0u)) : 0);
    wS32(S_QA_RR_OUT, qa_on == 2 ? static_cast<s32>(plat_config("qa_rr_out", 0u)) : 0);
    wS32(S_QA_RR_OUT_AFTER, qa_on == 2 ? static_cast<s32>(plat_config("qa_rr_out_after", 0u)) : 0);
    wS32(S_QA_RR_RING, qa_on == 2 ? static_cast<s32>(plat_config("qa_rr_ring", 0u)) : 0);
    wS32(S_QA_EXTRAS, qa_on == 1 ? static_cast<s32>(plat_config("qa_extras", 0u)) : 0);
    wS32(S_QA_EXTRAS_RULE, static_cast<s32>(plat_config("qa_extras_rule", 0u)));
    wS32(S_QA_EXTRAS_WAIT, static_cast<s32>(plat_config("qa_extras_wait", 0u)));
    wS32(S_QA_LUMBERJACKS, qa_on == 1 ? static_cast<s32>(plat_config("qa_lumberjacks", 0u)) : 0);
    const int qsv = qa_on == 1 ? static_cast<int>(plat_config("qa_survivor", 0u)) : 0;
    wS32(S_QA_SURVIVOR, qsv);
    wS32(S_QA_SV_ELIM, static_cast<s32>(plat_config("qa_sv_elim", 0u)));
    wS32(S_TEAMS_TRACE, qsv ? 1 : 0);
    wS32(S_QA_SV_P1, static_cast<s32>(plat_config("qa_sv_p1", 0u)));
    const int qsvm = static_cast<int>(plat_config("qa_sv_menu", 0u));
    wS32(S_QA_SV_MENU, qsvm);
    wS32(S_QA_SV_SIZE, static_cast<s32>(plat_config("qa_sv_size", 0u)));
    wS32(S_QA_SV_MASK, static_cast<s32>(plat_config("qa_sv_mask", 0u)));
    wS32(S_QA_M7_WALK, static_cast<s32>(plat_config("qa_m7_walk", 0u)));
    wS32(S_QA_M7_KEY, static_cast<s32>(plat_config("qa_m7_key", 0u)));
    wS32(S_QA_M7_ROW, static_cast<s32>(plat_config("qa_m7_row", 0u)));
    wS32(S_QA_SV_RULES_CO, static_cast<s32>(plat_config("qa_sv_rules_co", 0u)));
    wS32(S_QA_SV_TAUNT_STOCK, static_cast<s32>(plat_config("qa_sv_taunt_stock", 0u)));
    wS32(S_QA_TAG_REACH, static_cast<s32>(plat_config("qa_tag_reach", 0u)));
    wS32(S_QA_SAMEPERSON, static_cast<s32>(plat_config("qa_sameperson", 0u)));
    wS32(S_QA_APRON, static_cast<s32>(plat_config("qa_apron", 0u)));
    wS32(S_QA_TL_STATE, static_cast<s32>(plat_config("qa_tl_state", 0u)));
    if (qsvm) wS32(S_TEAMS_TRACE, 1);
    wS32(S_QA_LJ_OUT, static_cast<s32>(plat_config("qa_lj_out", 0u)));
    wS32(S_QA_LJ_ESC, static_cast<s32>(plat_config("qa_lj_esc", 0u)));
    wS32(S_QA_LJ_BRAWL, static_cast<s32>(plat_config("qa_lj_brawl", 0u)) - 1);
    wS32(S_QA_LJ_P1, static_cast<s32>(plat_config("qa_lj_p1", 0u)));
    wS32(S_QA_LJ_MENU, static_cast<s32>(plat_config("qa_lj_menu", 0u)));
    wS32(S_QA_LJ_TRACE, static_cast<s32>(plat_config("qa_lj_trace", 0u)));
    wS32(S_QA_LJ_BEHIND, static_cast<s32>(plat_config("qa_lj_behind", 0u)));
    wS32(S_QA_LJ_SET, static_cast<s32>(plat_config("qa_lj_set", 0u)));
    {
        static constexpr const char* const klc[4] = { "qa_lj_camx", "qa_lj_camy", "qa_lj_camin", "qa_lj_gap" };
        const P<s32> lj_cam = nm::ptr<s32>(A(S_QA_LJ_CAM));
        for (int i = 0; i < 4; i++) lj_cam[i] = static_cast<s32>(plat_config(klc[i], 0u));
    }
    wS32(S_QA_CAMPROBE, qa_on ? static_cast<s32>(plat_config("qa_camprobe", 0u)) : 0);
    wS32(S_QA_GR_P1, qa_on ? static_cast<s32>(plat_config("qa_gr_p1", 0u)) : 0);
    wS32(S_QA_GR_TAUNT, qa_on ? static_cast<s32>(plat_config("qa_gr_taunt", 0u)) : 0);
    {
        static constexpr const char* const klw[4] = { "qa_lj_w1", "qa_lj_w2", "qa_lj_w3", "qa_lj_w4" };
        const P<s32> lj_w = nm::ptr<s32>(A(S_QA_LJ_W));
        for (int i = 0; i < 4; i++) lj_w[i] = static_cast<s32>(plat_config(klw[i], 0u));
    }
    wS32(S_QA_VOID_OFF, qa_on ? static_cast<s32>(plat_config("qa_void_off", 0u)) : 0);
    wS32(S_QA_AREA_TRACE, qa_on ? static_cast<s32>(plat_config("qa_area_trace", 0u)) : 0);
    wS32(S_QA_OUTFIGHT, qa_on ? static_cast<s32>(plat_config("qa_outfight", 0u)) : 0);
    wS32(S_QA_OF_A, static_cast<s32>(plat_config("qa_of_a", 0u)));
    wS32(S_QA_OF_B, static_cast<s32>(plat_config("qa_of_b", 1u)));
    wS32(S_QA_OF_STAGE, static_cast<s32>(plat_config("qa_of_stage", 0u)));
    wS32(S_QA_OF_WX, static_cast<s32>(plat_config("qa_of_wx", 0u)));
    wS32(S_QA_RR_RING_FIRST, qa_on == 2 ? static_cast<s32>(plat_config("qa_rr_ring_first", 0u)) : 0);
    nm::ptr<u32>(A(S_QA_WATCH))[0] = qa_on == 2 ? plat_config("qa_watch1", 0u) : 0u;
    nm::ptr<u32>(A(S_QA_WATCH))[1] = qa_on == 2 ? plat_config("qa_watch2", 0u) : 0u;
    wS32(S_QA_TABLE, qa_on == 1 ? static_cast<s32>(plat_config("qa_table", 0u)) : 0);
    wS32(S_QA_HEADGRAB, qa_on == 1 ? static_cast<s32>(plat_config("qa_headgrab", 0u)) : 0);
    wS32(S_QA_PSPECIAL, qa_on == 1 ? static_cast<s32>(plat_config("qa_pspecial", 0u)) : 0);
    wS32(S_QA_P2, static_cast<s32>(plat_config("qa_p2", 0u)));
    wS32(S_QA_P2_AFTER_OP, static_cast<s32>(plat_config("qa_p2_after_op", 0u)));
    const int qst = static_cast<int>(plat_config("qa_story", 0u));
    wS32(S_QA_STORY, qst);
    const int qvs = qa_on ? 0 : static_cast<int>(plat_config("qa_versus", 0u));
    wS32(S_QA_VERSUS, qvs);
    wS32(S_QA_VERSUS_P2, qvs ? static_cast<s32>(plat_config("qa_versus_p2", 0u)) : 0);
    const int qvar = static_cast<int>(plat_config("qa_variant", 0u));
    wS32(S_QA_VARIANT, qvar);
    if (qvar & 1) {
        const int t = static_cast<int>(plat_config("qa_variant_tour", 0u));
        wS32(S_QV_TOUR, (t > 0 ? t : 8) + 2);
    }
    if (qvar & 8) {
        nm::ref<u16>(A(S_VARIANT_QA_RANDOM)) = 0x0003u;
        wS32(S_QV_RANDOM, 8);
    }
    wU32(S_DBG_TRON_ANY, qa_on ? plat_config("qa_tron", 0u) : 0u);
    {
        static constexpr const char* const kcam[7] = { "qa_cam", "qa_cam_ex", "qa_cam_ey", "qa_cam_ez", "qa_cam_ax", "qa_cam_ay", "qa_cam_az" };
        const P<f32> qa_cam = nm::ptr<f32>(A(S_QA_CAM));
        const u32 c0 = plat_config(kcam[0], 0u);
        qa_cam[0] = (qa_on && c0) ? 1.0f : 0.0f;
        wS32(S_QA_CAM_FROM, qa_on ? static_cast<s32>(c0) - 1 : 0);
        for (int i = 1; i < 7; i++) {
            qa_cam[i] = static_cast<f32>(static_cast<s32>(plat_config(kcam[i], 3000u)) - 3000);
        }
    }
    wS32(S_QA_OP, (qa_on || qst) ? static_cast<s32>(plat_config("qa_op", 0u)) : 0);
    wS32(S_QA_OP_AT, static_cast<s32>(plat_config("qa_op_at", 0u)));
    wS32(S_QA_BIND_ROW, qa_on ? static_cast<s32>(plat_config("qa_bind_row", 0u)) : 0);
    wS32(S_DBG_LIST_LABEL, qa_on ? static_cast<s32>(plat_config("qa_list_dbg", 0u)) : 0);
    wS32(S_QA_FFROM, static_cast<s32>(plat_config("qa_ffrom", 0u)));
    wS32(S_QA_FTO, static_cast<s32>(plat_config("qa_fto", 0u)));
    wS32(S_QA_FAS, static_cast<s32>(plat_config("qa_fas", 0u)));
    wS32(S_QA_FCYCLE, static_cast<s32>(plat_config("qa_fcycle", 0u)));
    wS32(S_QA_FSUB, static_cast<s32>(plat_config("qa_fsub", 0u)));
    wS32(S_QA_ANIMCOLS, qa_on ? static_cast<s32>(plat_config("qa_animcols", 0u)) : 0);
    wS32(S_QA_MODES, plat_config("qa_modes", 0u) != 0u ? 1 : 0);
    wS32(S_QA_REG, static_cast<s32>(plat_config("qa_reg", 0u)));
    wS32(S_QA_REG_RIGHT, static_cast<s32>(plat_config("qa_reg_right", 0u)));
    wS32(S_QA_REG_ORDER, static_cast<s32>(plat_config("qa_reg_order", 0u)));
    wS32(S_QA_REG_PLAYER, static_cast<s32>(plat_config("qa_reg_player", 0u)));
    nm::ptr<s32>(A(S_QA_OUT_P))[0] = static_cast<s32>(plat_config("qa_out_p1", 0u));
    nm::ptr<s32>(A(S_QA_OUT_P))[1] = static_cast<s32>(plat_config("qa_out_p2", 0u));
    wS32(S_QA_RR_CREDITS, static_cast<s32>(plat_config("qa_rr_credits", 0u)));
    wS32(S_QA_ST_OWN, static_cast<s32>(plat_config("qa_st_own", 0u)));
    wS32(S_QA_ST_RESULT, static_cast<s32>(plat_config("qa_st_result", 0u)));
    wS32(S_QA_ST_NO, static_cast<s32>(plat_config("qa_st_no", 0u)));
    const int qstp1 = static_cast<int>(plat_config("qa_st_p1", 0u));
    wS32(S_QA_ST_P1, qstp1);
    int qstr = static_cast<int>(plat_config("qa_st_row", 0u));
    if (qstr < 0 || qstr > 6) qstr = 0;
    wS32(S_QA_ST_ROW, qstr);
    if (qstp1 && !rS32(S_QA_GR_P1)) wS32(S_QA_GR_P1, 4);
    // CLI scenario overrides (process-local; never saved back to user settings).
    const auto& qacli = native::qa_cli();
    if (!qacli.hiac_qa.empty()) {
        // Direct native C++ match boot in cfg_run_game_loop(): force Regular mode and never arm menu automation.
        wS32(S_MODE_RUNNING, MODE_REGULAR);
        wS32(S_SPLASH_ON, 0);
        wS32(S_ATTRACT_ON, 0);
        wS32(S_ATTRACT_DEMOS, 0);
        wS32(S_QA_REG, 0);
    } else if (!qacli.scenario.empty() || !qacli.caw_spec.empty()) {
        wS32(S_SPLASH_ON, 0);
        wS32(S_ATTRACT_ON, 0);
        wS32(S_ATTRACT_DEMOS, 0);
        wS32(S_SHORT_MENUS, 0);
        if (qacli.scenario == "arcade") {
            wS32(S_FREE_PLAY, 1);
            wS32(S_QA_VERSUS, 1);
        } else if (qacli.scenario == "rumble") {
            wS32(S_QA_REG, 256);
        } else if (qacli.scenario == "caw" || !qacli.caw_spec.empty()) {
            wS32(S_QA_REG, 1);
        } else if (qacli.scenario == "options") {
            wS32(S_QA_REG, 1024 | 2);
        } else if (qacli.scenario == "roster_groups") {
            wS32(S_QA_REG, 1);
        } else if (qacli.scenario == "championship") {
            wS32(S_QA_REG, 16);
        } else if (qacli.scenario == "survival" || qacli.scenario == "career") {
            wS32(S_QA_REG, 16);
        } else if (qacli.scenario == "guest_ref") {
            wS32(S_QA_REG, 4 | 32768);
        } else if (qacli.scenario == "lumberjack") {
            wS32(S_QA_REG, 4 | 16384);
        } else if (qacli.scenario == "survivor") {
            wS32(S_QA_REG, 4);
            wS32(S_QA_SV_MENU, 1);
        } else if (qacli.scenario == "ladder" || qacli.scenario == "ironman" ||
                   qacli.scenario == "kotr" || qacli.scenario == "ppv") {
            wS32(S_QA_REG, 4);
            wS32(S_QA_M7_ROW, 0);
        } else if (qacli.scenario == "singles" || qacli.scenario == "tag" || qacli.scenario == "triple" ||
                   qacli.scenario == "handicap" || qacli.scenario == "cage" || qacli.scenario == "hardcore" ||
                   qacli.scenario == "hiac" || qacli.scenario == "hell_in_a_cell") {
            wS32(S_QA_REG, 4);
            int row = 0;
            if (qacli.scenario == "tag") row = 1;
            else if (qacli.scenario == "triple") row = 2;
            else if (qacli.scenario == "handicap") row = 3;
            else if (qacli.scenario == "cage") row = 4;
            else if (qacli.scenario == "hiac" || qacli.scenario == "hell_in_a_cell") row = 5;
            wS32(S_QA_M7_ROW, row);
        }
        fprintf(stderr, "[qa-cli] active scenario='%s' arena='%s' caw_spec='%s' cpu=%d speed=%d\n",
                qacli.scenario.c_str(), qacli.arena.c_str(), qacli.caw_spec.c_str(), (int)qacli.cpu_all, qacli.speed);
    }
    wS32(S_SETTINGS_LOADED, 1);
}

// Writes the operator-editable settings back to the config store (per-mode keys where they
// apply). Survivor rules are only stored once they have been set. QA targets are never saved.
void save_settings_impl() {
    if (!g_ready) return;
    plat_config_set("game_mode", static_cast<u32>(rS32(S_MODE_NEXT)));
    plat_config_set("free_play", static_cast<u32>(rS32(S_FREE_PLAY)));
    plat_config_set("continue_secs", static_cast<u32>(rS32(S_CONTINUE_SECS)));
    plat_config_set("attract_demos", static_cast<u32>(rS32(S_ATTRACT_DEMOS)));
    plat_config_set(mode_key("fast_getup", "fast_getup_regular"), static_cast<u32>(rS32(S_FAST_GETUP)));
    plat_config_set(mode_key("rumble_continue_arcade", "rumble_continue_regular"), static_cast<u32>(rS32(S_RR_CONT_ON)));
    plat_config_set(mode_key("short_menus_arcade", "short_menus_regular"), static_cast<u32>(rS32(S_SHORT_MENUS)));
    plat_config_set(mode_key("splash_arcade", "splash_regular"), static_cast<u32>(rS32(S_SPLASH_ON)));
    plat_config_set(mode_key("attract_arcade", "attract_regular"), static_cast<u32>(rS32(S_ATTRACT_ON)));
    plat_config_set(mode_key("rumble_rules_arcade", "rumble_rules_regular"), static_cast<u32>(rS32(S_RULES_PRESET_ON)));
    plat_config_set("unlock_all", static_cast<u32>(rS32(S_UNLOCK_ALL)));
    plat_config_set("rumble_ai", static_cast<u32>(rS32(S_RUMBLE_AI)));
    plat_config_set("coin_sound", static_cast<u32>(rS32(S_COIN_SOUND)));
    plat_config_set("titantron", static_cast<u32>(rS32(S_TITANTRON)));
    plat_config_set("full_entrances", static_cast<u32>(rS32(S_FULL_ENTRANCES)));
    plat_config_set("titantron_screens", static_cast<u32>(rS32(S_TRON_SCREENS)));
    plat_config_set("titantron_live", static_cast<u32>(rS32(S_TRON_LIVE)));
    plat_config_set("picture_window", static_cast<u32>(rS32(S_PIC_WINDOW)));
    plat_config_set("picture_shape", static_cast<u32>(rS32(S_PIC_SHAPE)));
    plat_config_set("picture_smooth", static_cast<u32>(rS32(S_PIC_SMOOTH)));
    plat_config_set("main_volume", static_cast<u32>(rS32(S_HOST_VOLUME)));
    plat_config_set("rumble_strength", static_cast<u32>(rS32(S_HOST_RUMBLE)));
    plat_config_set("stick_deadzone", static_cast<u32>(rS32(S_HOST_DEADZONE)));
    plat_config_set("picture_limit", static_cast<u32>(rS32(S_PIC_LIMIT)));
    plat_config_set("picture_crt", static_cast<u32>(rS32(S_PIC_CRT)));
    plat_config_set("picture_hdr", static_cast<u32>(rS32(S_PIC_HDR)));
    graphics_mode_save();
    wwe13_settings_save();
    enhancements_save();
    native::weapons_save_config();
    plat_config_set("lumberjacks", static_cast<u32>(rS32(S_LJ_COUNT)));
    plat_config_set("lumberjack_pick", static_cast<u32>(rS32(S_LJ_PICK)));
    plat_config_set("lumberjack_match", static_cast<u32>(rS32(S_LJ_VARIANT)));
    plat_config_set("survivor_size", static_cast<u32>(rS32(S_SV_SIZE)));
    plat_config_set("survivor_pick", static_cast<u32>(rS32(S_SV_PICK)));
    plat_config_set("survivor_pick_b", static_cast<u32>(rS32(S_SV_PICK_B)));
    if (rS32(S_SV_RULES_SET)) {
        const u32 w = rU32(S_SV_RULES_WORD);
        plat_config_set("survivor_rules_lo", w & 0xFFFFu);
        plat_config_set("survivor_rules_hi", w >> 16);
        plat_config_set("survivor_rules_set", 1u);
    }
    plat_config_set("menu_idle_secs", static_cast<u32>(rS32(S_MENU_IDLE_SECS)));
    plat_config_set(mode_key("arcade_speed", "regular_speed"), static_cast<u32>(rS32(S_ARCADE_SPEED)));
    plat_config_set("speed_boost", static_cast<u32>(rS32(S_SPEED_BOOST)));
    plat_config_set("rumble_no_women", static_cast<u32>(rS32(S_RUMBLE_NO_WOMEN)));
    plat_config_set("rumble_entrant_cam", static_cast<u32>(rS32(S_RUMBLE_ENTRANT_CAM)));
    plat_config_set("rumble_ring_cam", static_cast<u32>(rS32(S_RUMBLE_RING_CAM)));
    plat_config_set("custom_story", static_cast<u32>(rS32(S_CUSTOM_STORY)));
    plat_config_set("auto_merge", static_cast<u32>(rS32(S_MERGE_NEXT)));
    plat_config_set("pad_swap", static_cast<u32>(rS32(S_PAD_SWAP)));
    plat_config_set("commentary", static_cast<u32>(rS32(S_COMM_ON)));
    plat_config_set("announcers", static_cast<u32>(rS32(S_ANN_ON)));
    plat_config_set("controls", static_cast<u32>(rS32(S_ARC_CONTROLS)));
    wU32(S_DBG_CTL_SAVED, plat_config("controls", 9u) + 1u);
    wU32(S_DBG_CTL_SAVES, rU32(S_DBG_CTL_SAVES) + 1u);
    plat_config_set("commentary_volume", static_cast<u32>(rS32(S_COMM_VOLUME)));
    plat_config_set("commentary_talk", static_cast<u32>(rS32(S_COMM_TALK)));
    plat_config_set("commentary_splice", 1u);
    comm_booth_save();
    recomp::mods::flush_mod_configs();
}

// Restores factory defaults in memory only (nothing is saved here). Mode-dependent options
// default to on in ARCADE and off in REGULAR; the game mode itself is left alone.
void factory_settings_impl() {
    if (!g_ready) return;
    wS32(S_HOST_VOLUME, 100); wS32(S_HOST_RUMBLE, 25); wS32(S_HOST_DEADZONE, 5);
    wS32(S_PIC_WINDOW, 0); wS32(S_PIC_SHAPE, 0); wS32(S_PIC_SMOOTH, 1);
    wS32(S_PIC_LIMIT, 0); wS32(S_PIC_CRT, 0); wS32(S_PIC_HDR, 0);
    g_pic_graphics = 0;
    g_wwe13_modern_arenas = 1;
    g_wwe13_stock_arenas = 0;
    g_wwe13_classic_arenas = 0;
    g_wwe13_ringside_style = 1;
    g_wwe13_stands_crowd = 2;
    g_outside_focus_cam = 1;
    g_hard_cam_mode = 0;
    wwe13_settings_send();
    g_opt_audio_48k = 1; g_opt_stereo_sfx = 1; g_opt_custom_sfx = 0;
    g_opt_hd_sprites = 0; g_opt_hd_overlays = 1; g_opt_smooth_normals = 1; g_opt_texpacks = 1; g_opt_atmosphere = 1;
    g_opt_pack_select = 1; g_opt_focus_nearest_4 = 0;
    g_opt_target_tri = 0; g_opt_target_solid = 0; g_opt_target_scope = 1;
    g_opt_target_style = 0; g_opt_aim_pad = 0; g_opt_aim_pad_scope = 1;
    g_opt_shop_enabled = 0;
    g_opt_rumble_chyna = 1;
    g_opt_always_special = 0;
    g_opt_hiac_cell_style = 0;
    g_opt_hiac_special_cams = 1;
    enhancements_send();
    native::weapons_reset_defaults();
    wS32(S_FREE_PLAY, 0); wS32(S_CONTINUE_SECS, 10); wS32(S_ATTRACT_DEMOS, 1);
    wS32(S_TITANTRON, 0); wS32(S_FULL_ENTRANCES, 1); wS32(S_TRON_SCREENS, 1); wS32(S_TRON_LIVE, 1);
    wS32(S_UNLOCK_ALL, 1); wS32(S_COIN_SOUND, 1); wS32(S_RUMBLE_AI, 1);
    wS32(S_RUMBLE_SIZE, 30); wS32(S_RUMBLE_INTERVAL, 30); wS32(S_RUMBLE_RING, 6);
    wS32(S_SPEED_BOOST, 15); wS32(S_RUMBLE_NO_WOMEN, 1); wS32(S_RUMBLE_ONE_EACH, 1);
    wS32(S_RUMBLE_ENTRANT_CAM, 0); wS32(S_RUMBLE_RING_CAM, 0);
    wS32(S_LJ_COUNT, 12); wS32(S_LJ_PICK, 0); wS32(S_LJ_VARIANT, 0);
    wS32(S_SV_SIZE, 4); wS32(S_SV_PICK, 0); wS32(S_SV_PICK_B, 0);
    wS32(S_CUSTOM_STORY, 1); wS32(S_MERGE_NEXT, 0);
    wS32(S_COMM_ON, 1); wS32(S_COMM_VOLUME, 80); wS32(S_COMM_TALK, 2);
    wS32(S_COMM_LINES, 0); wS32(S_COMM_SPLICE, 1); wS32(S_ANN_ON, 1); wS32(S_ARC_CONTROLS, 0);
    comm_booth_defaults();
    if (rS32(S_PAD_SWAP)) { arcade_pad_swap_native(); wS32(S_PAD_SWAP, 0); }
    nm::ptr<s32>(A(S_ROSTER_OPT))[RO_MEDIA] = 0;
    const int arc = nm_arcade_impl();
    wS32(S_ARCADE_SPEED, arc); wS32(S_FAST_GETUP, arc); wS32(S_RR_CONT_ON, arc);
    wS32(S_SHORT_MENUS, arc); wS32(S_RULES_PRESET_ON, arc);
    wS32(S_SPLASH_ON, 1); wS32(S_ATTRACT_ON, 1);
    wS32(S_RUMBLE_START4, 0); wS32(S_MENU_IDLE_SECS, 90);
}

// ---- Roster Option & Per-Frame Roster Service ----

// Returns which extra content packs (EXTRAS_* bits) roster switch `i` needs before it can be
// on; 0 means it needs none.
inline u32 arcade_ro_needs(int i) {
    if (i == RO_BENOIT) return 0u;
    if (i == RO_BIG_SHOW || i == RO_MEDIA || (i >= RO_EXT0 && i < RO_EXT0 + 4)) return EXTRAS_NMPLUS;
    if (i == RO_JARRETT || i == RO_MEANIE) return EXTRAS_WM2000;
    if (i == RO_DROZ || i == RO_MIDEON || i == RO_TAKER99) return EXTRAS_NMPLUS;
    if (i >= RO_PETEGAS && i <= RO_TIGER) return EXTRAS_NMPLUS;
    if (i >= RO_BRET && i <= RO_BISCHOFF) return EXTRAS_REVENGE;
    return EXTRAS_ALL;
}

// 1 when it is safe to apply a roster change: in ARCADE when nobody is playing, in REGULAR
// only on the title / mode-select menu screens.
inline int between_games() {
    if (nm_arcade_impl()) return nobody_playing();
    if (!in_menus()) return 0;
    const s16 scr = nm::menu_screen();
    return (scr == SCR_TITLE || scr == SCR_MULTIPLAY || scr == SCR_SINGLEPLAY || scr == SCR_COMMISSIONER) ? 1 : 0;
}

// Returns 1 if roster switch `i` is live. Alternate-attire "bank" switches map to their base
// wrestler. The media switch only follows its edited value between games with the operator
// menu closed; a switch whose required extras pack is not installed always reads 0.
int arcade_roster_opt_impl(int i) {
    if (!g_ready) return 0;
    if (i >= RO_BANK0 && i < RO_BANK0 + ROSTER_BANKS_N) i = ro_bank_base[i - RO_BANK0];
    if (!rS32(S_ROSTER_OPT_LOADED)) roster_opts_load_impl();
    const P<s32> ro_live = nm::ptr<s32>(A(S_ROSTER_LIVE));
    const P<s32> ro_opt = nm::ptr<s32>(A(S_ROSTER_OPT));
    if (i != RO_MEDIA) ro_live[i] = 1;
    else if (!rS32(S_OP_OPEN) && between_games()) {
        ro_live[i] = static_cast<s32>(ro_opt[i]);
    }
    const u32 need = arcade_ro_needs(i);
    const u32 ein = rU32(S_ARCADE_EXTRAS_IN);
    if (need && !(ein != 0u && (ein & need) == need)) return 0;
    return static_cast<s32>(ro_live[i]);
}

// Per-frame roster service: gathers the live switches (Big Show, media, extended and late
// wrestlers as a bit mask) and feeds them to the roster, Big Show and media frame handlers.
// With `on` == 0 everything is passed as disabled.
void arcade_roster_service_impl(int on) {
    if (!g_ready) return;
    const int bs = (on && arcade_roster_opt_impl(RO_BIG_SHOW)) ? 1 : 0;
    const bool has_nmplus = (rU32(S_ARCADE_EXTRAS_IN) & EXTRAS_NMPLUS) == EXTRAS_NMPLUS;
    const int ext_media = (on && has_nmplus) ? 1 : 0;
    u64 mask = 0ull;
    for (int k = 0; k < 4; k++) {
        if (on && arcade_roster_opt_impl(RO_EXT0 + k)) mask |= (1ull << k);
    }
    for (int k = 0; k < ROSTER_LATE_N; k++) {
        if (on && arcade_roster_opt_impl(RO_JARRETT + k)) mask |= (ROSTER_EXT_JARRETT << k);
    }
    native::bigshow_frame_direct(bs);
    // Global NM+ media override is always 0 (stock No Mercy wrestlers use per-wrestler nmplus\ assets).
    // Extension wrestlers (Funaki, Gangrel, Mosh, Thrasher) still receive ext_media when NM+ V3 is installed.
    native::media_frame_direct(on, bs, 0, static_cast<u32>(mask >> 6) & 0xFu);
    native::roster_frame(mask, ext_media);
    if (in_menus()) native::roster_menus_frame();
}

// ---- F2 Operator Menu ----

// Number of steps in the mapping wizard for the current control mode (one fewer when the
// pad reported a logical layout at learn start).
inline int wiz_steps() { return (rS32(S_ARC_CONTROLS) ? WIZ_ARC_N : WIZ_N) - (g_wiz_logical ? 1 : 0); }
// Maps a wizard step to the binding slot it fills, for the current control mode.
inline int wiz_slot(int step) { return rS32(S_ARC_CONTROLS) ? wiz_arc_at[step] : wiz_n64_at[step]; }
// Display name of the control asked for at a wizard step.
inline const char* wiz_step_name(int step) { return rS32(S_ARC_CONTROLS) ? wiz_arc_name[step] : wiz_name[wiz_n64_at[step]]; }
// Hint line shown under the control name at a wizard step.
inline const char* wiz_step_hint(int step) { return rS32(S_ARC_CONTROLS) ? wiz_arc_hint[step] : wiz_hint[wiz_n64_at[step]]; }
// Position of binding row `row` in the on-screen manual-mapping list (0 if not found).
inline int bind_pos_impl(int row) { for (int i = 0; i < BIND_LIST; i++) if (bind_order[i] == row) return i; return 0; }
// 1 when `page` is one of the manual mapping pages (keyboard, default pad, P1..P4).
inline int bind_page(int page) { return (page >= PG_KEYS && page <= PG_P4KEYS) ? 1 : 0; }
// Binding set shown by the current mapping page: 0 keyboard, 1 default pad, 2..5 players 1..4.
inline int bind_page_dev() { return rS32(S_MENU_PAGE) - PG_KEYS; }
// Pixel width of a string in the 8-pixel menu font at the given size multiplier.
inline int ptext_width(const char* s, int size) { return static_cast<int>(std::strlen(s)) * 8 * size; }
// Builds an RGBA8888 colour from 5-bit-per-channel components, fully opaque.
inline constexpr u32 MC(int r, int g, int b) {
    return (static_cast<u32>(r * 255 / 31) << 24) | (static_cast<u32>(g * 255 / 31) << 16) |
           (static_cast<u32>(b * 255 / 31) << 8) | 0xFFu;
}

// Fills `a` with the rows of operator menu page `page` and returns the row count. Every page
// except the main one ends with BACK; some rows only appear in ARCADE mode.
constexpr int kMaxMenuItems = 128;
int page_items(int page, MI* a) {
    int n = 0;
    auto V = [&](const char* l, u32 addr, s16 mn, s16 mx, s16 st, const char* const* nm, u8 f,
                 const char* t1 = nullptr, const char* t2 = nullptr) {
        if (n < kMaxMenuItems - 1) a[n++] = MI{ l, MI_VAL, f, addr, mn, mx, st, nm, 0, nullptr, t1, t2 };
    };
    auto VN = [&](const char* l, s32* ptr, s16 mn, s16 mx, s16 st, const char* const* nm, u8 f,
                  const char* t1 = nullptr, const char* t2 = nullptr) {
        if (n < kMaxMenuItems - 1) a[n++] = MI{ l, MI_VAL, f, 0u, mn, mx, st, nm, 0, ptr, t1, t2 };
    };
    auto PG = [&](const char* l, s16 pg, const char* t1 = nullptr, const char* t2 = nullptr) {
        if (n < kMaxMenuItems - 1) a[n++] = MI{ l, MI_PAGE, 0, 0u, 0, 0, 0, nullptr, pg, nullptr, t1, t2 };
    };
    auto ACT = [&](const char* l, s16 id, const char* t1 = nullptr, const char* t2 = nullptr) {
        if (n < kMaxMenuItems - 1) a[n++] = MI{ l, MI_ACT, 0, 0u, 0, 0, 0, nullptr, id, nullptr, t1, t2 };
    };
    const int arc = nm_arcade_impl();
    switch (page) {
    case PG_MAIN:
        PG("GAME SETTINGS", PG_GAME, "MATCH SPEED, ENTRANCES, CAMERA, ARENA & AUDIENCE OPTIONS", "CHANGES HERE APPLY TO YOUR CURRENT GAME MODE");
        PG("TARGETING", PG_TARGETING, "3D TARGET INDICATOR, TRANSPARENCY, HOLD-FOCUS AIM PAD & SCOPE");
        PG("COMMENTARY", PG_COMM, "SELECT COMMENTATORS, GAME/ARENA BOOTHS, VOLUME & TABLE OPTIONS");
        PG("PICTURE", PG_PICTURE, "DISPLAY, ASPECT RATIO, FRAME RATE, GRAPHICS & HD PACKS");
        PG("SOUND & FEEL", PG_SOUND, "AUDIO VOLUME, HI-FI MIXER, HD SFX, RUMBLE & STICK DEAD ZONE");
        if (arc) PG("COIN / CREDIT SETTINGS", PG_COIN, "ARCADE FREE PLAY AND COIN-DROP SOUND EFFECT");
        PG("ROYAL RUMBLE", PG_RUMBLE, "ROYAL RUMBLE AI, CONTINUE, RULES FILTER & CAMERAS");
        PG("LUMBERJACK MATCH", PG_LUMBERJACK, "LUMBERJACK COUNT, SELECTION RULE & MATCH VARIANT");
        PG("SURVIVOR SERIES", PG_SURVIVOR, "TEAM SIZE AND ROSTER SELECTION RULES FOR ELIMINATION TAG");
        PG("CONTROLS", PG_CONTROLS, "CONTROLLER MAPPING WIZARD, MANUAL BINDS & CONTROL MODE");
        PG("INPUT TEST", PG_TEST, "LIVE BUTTON AND STICK DIAGNOSTICS FOR PLAYERS 1 AND 2");
        ACT("QUIT MATCH", ACT_QUIT_MATCH, "END THE CURRENT MATCH AND RETURN TO THE MENU");
        ACT("RESET TO TITLE", ACT_RESET, "REBOOT BACK TO THE WWF NO MERCY TITLE SCREEN");
        ACT("RESTORE FACTORY SETTINGS", ACT_DEFAULTS, "RESET ALL OPTIONS ON THIS PAGE TREE BACK TO DEFAULTS");
        ACT("SAVE AND EXIT", ACT_SAVE_EXIT, "SAVE ALL SETTING CHANGES TO DISK AND CLOSE THIS MENU");
        ACT("EXIT WITHOUT SAVING", ACT_EXIT, "CLOSE THIS MENU AND DISCARD UNSAVED CHANGES");
        ACT("QUIT GAME", ACT_QUIT, "EXIT ULTIMATE NO MERCY TO DESKTOP");
        return n;
    case PG_GAME:
        V("GAME MODE", A(S_MODE_NEXT), MODE_REGULAR, MODE_ARCADE, 1, mode_names, VF_PLAIN,
          "REGULAR: FULL CONSOLE MENUS  |  ARCADE: CABINET QUICK-PLAY", "TAKES EFFECT AT THE NEXT START-UP");
        if (arc || rS32(S_RR_CONT_ON)) V("CONTINUE TIMER", A(S_CONTINUE_SECS), 5, 30, 5, nullptr, VF_SEC,
          "SECONDS GIVEN TO CONTINUE AFTER LOSING IN ARCADE OR RUMBLE");
        V("GAME SPEED", A(S_SPEED_PCT), 0, 30, 5, nullptr, VF_SPEED,
          "BOOSTS OVERALL IN-RING MATCH PACE ABOVE ORIGINAL N64 SPEED");
        V("FAST GET UP", A(S_FAST_GETUP), 0, 1, 1, off_on, VF_PLAIN,
          "SHORTENS GROUNDED RECOVERY TIME FOR FASTER-PACED MATCHES");
        static constexpr const char* const always_special_names[] = { "OFF", "PLAYERS ONLY", "ALL" };
        VN("ALWAYS SPECIAL", &g_opt_always_special, 0, 2, 1, always_special_names, VF_PLAIN,
          "KEEPS THE SPECIAL METER FULL AND ACTIVE THROUGHOUT THE MATCH",
          "OFF: NORMAL  |  PLAYERS ONLY: HUMAN SLOTS  |  ALL: EVERYONE");
        V("ABBREVIATED MENUS", A(S_SHORT_MENUS), 0, 1, 1, off_on, VF_PLAIN,
          "SKIPS EXTRA TRANSITION SCREENS FOR QUICKER MATCH SETUP");
        V("SPLASH SCREENS", A(S_SPLASH_ON), 0, 1, 1, off_on, VF_PLAIN,
          "SHOWS BOOT LOGOS AND INTRO SCREENS WHEN THE GAME STARTS");
        V("ATTRACT", A(S_ATTRACT_ON), 0, 1, 1, off_on, VF_PLAIN,
          "PLAYS TITLE-SCREEN ATTRACT SEQUENCE WHEN IDLE");
        if (arc) V("ATTRACT DEMOS", A(S_ATTRACT_DEMOS), 0, 1, 1, off_on, VF_PLAIN,
          "PLAYS LIVE CPU DEMO MATCHES DURING ARCADE ATTRACT MODE");
        if (arc) V("MENU IDLE (0: NEVER)", A(S_MENU_IDLE_SECS), 0, 300, 30, nullptr, VF_SEC,
          "SECONDS OF MENU INACTIVITY BEFORE RETURNING TO ATTRACT MODE");
        V("UNLOCK EVERYTHING", A(S_UNLOCK_ALL), 0, 1, 1, off_on, VF_PLAIN,
          "UNLOCKS ALL SMACKDOWN MALL WRESTLERS, ATTIRES & ARENAS");
        VN("SMACKDOWN MALL SHOP", &g_opt_shop_enabled, 0, 1, 1, off_on, VF_PLAIN,
          "OFF: HIDES THE SHOP IN SMACKDOWN MALL (SUPERSTAR & PAK STAY)",
          "ON: RESTORES THE SHOP WITH EXISTING SAVE DATA INTACT");
        V("FULL ENTRANCES", A(S_FULL_ENTRANCES), 0, 1, 1, off_on, VF_PLAIN,
          "ON: FULL WALK-TO-RING ENTRANCES  |  OFF: ORIGINAL SHORT CUTS");
        V("FULL SCREEN TITANTRONS", A(S_TITANTRON), 0, 1, 1, off_on, VF_PLAIN,
          "SHOWS FULL-SCREEN TITANTRON VIDEO OVERLAYS ON ENTRANCES");
        V("TITANTRON VIDEOS", A(S_TRON_SCREENS), 0, 1, 1, off_on, VF_PLAIN,
          "PLAYS ENTRANCE VIDEOS ON THE STAGE TITANTRON SCREEN");
        V("TITANTRON LIVE CAMERA", A(S_TRON_LIVE), 0, 1, 1, off_on, VF_PLAIN,
          "FEEDS LIVE IN-ARENA MATCH CAMERA TO THE TITANTRON DURING PLAY");
        V("CUSTOM STORIES", A(S_CUSTOM_STORY), 0, 1, 1, off_on, VF_PLAIN,
          "ENABLES CUSTOM CHAMPIONSHIP / STORY PACKS FROM STORIES FOLDER");
        V("MERGE SAME WRESTLERS", A(S_MERGE_NEXT), 0, 1, 1, off_on, VF_PLAIN,
          "GROUPS SAME WRESTLER ACROSS GAMES INTO ONE SELECT SLOT", "USE TYPE ARROWS TO PICK VARIANTS (NEXT START-UP)");
        VN("PACK SELECT", &g_opt_pack_select, 0, 1, 1, off_on, VF_PLAIN,
          "ON: GAME / MOD / CUSTOM GROUP GRID BEFORE WRESTLER SELECT",
          "OFF: FLAT L/R PAGE CYCLING ACROSS ALL WRESTLERS & GROUPS");
        PG("TARGETING", PG_TARGETING,
          "3D TARGET INDICATOR, TRANSPARENCY, HOLD-FOCUS AIM PAD & SCOPE");
        PG("WEAPONS", PG_WEAPONS,
          "DEFAULT MATCH WEAPON POOL BY AKI GAME (SELECT / DESELECT)",
          "ALL IMPORTED WEAPONS ARE SEPARATE ENTRIES; LADDER & STEPS STAY EXEMPT");
        VN("CAMERA ANGLE", &g_hard_cam_mode, 0, 1, 1, cam_angle_names, VF_PLAIN,
          "CLASSIC: ORIGINAL NO MERCY ANGLE  |  HARD CAM: BROADCAST VIEW", "ENTRANCES ALWAYS PLAY WITH DEFAULT CAMERA");
        VN("OUTSIDE FOCUS CAMERA", &g_outside_focus_cam, 0, 1, 1, off_on, VF_PLAIN,
          "KEEPS CAMERA FOCUSED ON YOUR RAMP / CROWD FIGHT OUTSIDE RING");
        {
            static const char* const hiac_style_names[] = { "AUTO", "CLASSIC NM", "WWE '13" };
            VN("HIAC CELL STYLE", &g_opt_hiac_cell_style, 0, 2, 1, hiac_style_names, VF_PLAIN,
               "VISUAL STYLE FOR HELL IN A CELL (NEVER RESIZES THE CELL)",
               "AUTO: MATCHES ARENA  |  CLASSIC NM: NO MERCY  |  WWE '13: FORCED ON ALL");
            VN("HIAC SPECIAL CAMS", &g_opt_hiac_special_cams, 0, 1, 1, off_on, VF_PLAIN,
               "CINEMATIC CAMERA CUTS FOR HELL IN A CELL BIG MOMENTS",
               "OFF: REMOVES ALL SPECIAL HIAC CAMERA ANGLES (USES STRAIGHT-ON CAM)");
        }
        if (arcade_wwe13_disc_present_native()) {
            static const char* const stock_arena_names[]  = { "CLASSIC NM", "3D STADIUM" };
            static const char* const wwe13_arena_names[]  = { "3D STADIUM", "CLASSIC NM" };
            static const char* const crowd_model_names[]  = { "WWE '13", "AKI STYLE" };
            static const char* const stands_crowd_names[] = { "2D CARDS", "LOWER 3D", "FULL 3D" };
            VN("STOCK NM ARENAS", &g_wwe13_stock_arenas, 0, 1, 1, stock_arena_names, VF_PLAIN,
               "ARENA & CROWD FOR THE 10 BUILT-IN WWF NO MERCY ARENAS",
               g_wwe13_stock_arenas ? "3D STADIUM: CLASSIC GUARDRAIL WITH 3D CROWD & STADIUM BOWL"
                                    : "CLASSIC NM: ORIGINAL N64 FLOOR, SQUARE BARRICADE & 2D CROWD");
            VN("WWE '12/'13 ARENAS", &g_wwe13_classic_arenas, 0, 1, 1, wwe13_arena_names, VF_PLAIN,
               "ARENA & CROWD FOR WWE '12 & '13 ARENAS (KEEPS RING & STAGE)",
               g_wwe13_classic_arenas ? "CLASSIC NM: N64 FLOOR, SQUARE BARRICADE & CLASSIC 2D CROWD"
                                      : "3D STADIUM: WWE '13 BOWL, ROUNDED RAIL, 3D CROWD & CROWD FIGHT");
            VN("3D CROWD MODELS", &g_wwe13_ringside_style, 0, 1, 1, crowd_model_names, VF_PLAIN,
               "SPECTATOR ART STYLE USED WHENEVER 3D STADIUM MODE IS ACTIVE",
               g_wwe13_ringside_style ? "AKI STYLE: NO MERCY / AKI 3D FANS ON FLOOR & 3D STANDS"
                                      : "WWE '13: ORIGINAL WWE '13 WII 3D SPECTATORS");
            VN("3D STADIUM STANDS", &g_wwe13_stands_crowd, 0, 2, 1, stands_crowd_names, VF_PLAIN,
               "UPPER & LOWER BOWL CROWD DETAIL IN 3D STADIUM ARENAS",
               g_wwe13_stands_crowd == 2 ? "FULL 3D: 3D FANS THROUGHOUT BOTH LOWER & UPPER TIERS"
               : g_wwe13_stands_crowd == 1 ? "LOWER 3D: 3D LOWER BOWL WITH 2D BILLBOARD UPPER DECK"
                                           : "2D CARDS: WWE '13 ORIGINAL 2D CROWD CARDS IN STANDS");
            VN("MODERN WWE ARENAS", &g_wwe13_modern_arenas, 0, 1, 1, off_on, VF_PLAIN,
               "SHOWS MODERN (2010-2012) WWE '12 & '13 ARENAS IN ARENA SELECT",
               "OFF: ONLY SHOWS ATTITUDE ERA & CLASSIC WCW ARENAS");
        }
        break;
    case PG_TARGETING:
        VN("3D TARGET TRIANGLE", &g_opt_target_tri, 0, 2, 1, target_tri_names, VF_PLAIN,
          "3D INDICATOR ABOVE TARGETED WRESTLER: OFF / ON SWITCH / ALWAYS ON",
          "P1 RED, P2 BLUE, P3 YELLOW, P4 GREEN WITH SIDE-BY-SIDE SPLIT");
        VN("TRIANGLE TRANSPARENCY", &g_opt_target_solid, 0, 1, 1, target_opa_names, VF_PLAIN,
          "TRANSPARENT: SUBTLE TRANSLUCENT ICON  |  SOLID: HIGH VISIBILITY");
        VN("TRIANGLE MATCH SCOPE", &g_opt_target_scope, 0, 3, 1, target_scope_names, VF_PLAIN,
          "MINIMUM ACTIVE WRESTLERS IN MATCH FOR THE 3D TRIANGLE TO SHOW",
          "ALWAYS (1V1+)  |  3+ (TRIPLE THREAT / TAG)  |  6+  |  10+");
        VN("MULTIPLAYER STYLE", &g_opt_target_style, 0, 3, 1, target_style_names, VF_PLAIN,
          "HOW 2P-4P TARGET INDICATORS DIFFER (P# AUTO-HIDES IN 1P)",
          "SHAPES: P1 ARROW, P2 DIAMOND, P3 DOUBLE CHEVRON, P4 RING");
        VN("HOLD FOCUS AIM PAD", &g_opt_aim_pad, 0, 1, 1, off_on, VF_PLAIN,
          "HOLD CHANGE FOCUS (C-RIGHT) TO GLIDE A 3D TARGET CIRCLE FREELY",
          "RELEASE ON A WRESTLER TO LOCK, OR EMPTY FLOOR TO REVERT");
        VN("AIM PAD MATCH SCOPE", &g_opt_aim_pad_scope, 0, 3, 1, target_scope_names, VF_PLAIN,
          "MINIMUM ACTIVE WRESTLERS IN MATCH FOR HOLD-FOCUS AIM PAD",
          "ALWAYS (1V1+)  |  3+ (TRIPLE THREAT / TAG)  |  6+  |  10+");
        {
            static const char* const focus_target_names[] = { "ALL", "NEAREST 4" };
            VN("FOCUS CYCLE TARGETS", &g_opt_focus_nearest_4, 0, 1, 1, focus_target_names, VF_PLAIN,
              "WITH 5+ WRESTLERS: TAP FOCUS CYCLES ALL OR NEAREST 4",
              "NEAREST 4: LIMITS TARGET CYCLING TO THE 4 CLOSEST OPPONENTS");
        }
        break;
    case PG_WEAPONS: {
        native::weapons_init();
        static constexpr struct { native::WeaponGroup grp; s16 pg; const char* label; } kSub[native::WG_COUNT] = {
            { native::WG_NOMERCY,     PG_WEAPONS_NM,      "WWF NO MERCY" },
            { native::WG_NOMERCY_ALT, PG_WEAPONS_NM_ALT,  "NO MERCY ALT MESHES" },
            { native::WG_REVENGE,     PG_WEAPONS_REVENGE, "WCW/NWO REVENGE" },
            { native::WG_WM2000,      PG_WEAPONS_WM2000,  "WRESTLEMANIA 2000" },
            { native::WG_MODS,        PG_WEAPONS_MODS,    "MOD PACK WEAPONS" },
        };
        for (const auto& s : kSub) {
            if (native::weapons_group_count(s.grp) > 0) {
                PG(s.label, s.pg, native::weapons_group_tip(s.grp),
                   "TOGGLE INDIVIDUAL WEAPONS OR USE SELECT ALL / DESELECT ALL");
            }
        }
        ACT("SELECT ALL WEAPONS", ACT_WEAPONS_ALL_ON,
            "ENABLE EVERY AVAILABLE WEAPON ACROSS ALL IMPORTED GAMES");
        ACT("DESELECT ALL WEAPONS", ACT_WEAPONS_ALL_OFF,
            "DISABLE ALL RANDOM / CROWD / BACKSTAGE WEAPONS (LADDER & STEPS EXEMPT)");
        ACT("RESET WEAPON DEFAULTS", ACT_WEAPONS_DEFAULTS,
            "RESTORE DEFAULT WEAPON AVAILABILITY (SAVED ON SAVE AND EXIT)");
        break;
    }
    case PG_WEAPONS_NM:
    case PG_WEAPONS_NM_ALT:
    case PG_WEAPONS_REVENGE:
    case PG_WEAPONS_WM2000:
    case PG_WEAPONS_MODS: {
        native::weapons_init();
        const auto grp = static_cast<native::WeaponGroup>(page - PG_WEAPONS_NM);
        ACT("SELECT ALL", ACT_WEAPONS_GRP_ON, "ENABLE EVERY WEAPON IN THIS GAME CATEGORY");
        ACT("DESELECT ALL", ACT_WEAPONS_GRP_OFF, "DISABLE EVERY WEAPON IN THIS GAME CATEGORY");
        for (native::WeaponEntry* e : native::weapons_entries_mut()) {
            if (e->group != grp) continue;
            VN(e->name.c_str(), &e->enabled, 0, 1, 1, off_on, VF_PLAIN,
               native::weapons_group_tip(grp), "SAVE AND EXIT TO APPLY TO MATCHES");
        }
        break;
    }
    case PG_SOUND:
        V("MAIN VOLUME", A(S_HOST_VOLUME), 0, 100, 5, nullptr, VF_PLAIN,
          "MASTER GAME AUDIO VOLUME LEVEL");
        V("RUMBLE STRENGTH", A(S_HOST_RUMBLE), 0, 100, 5, nullptr, VF_PLAIN,
          "CONTROLLER VIBRATION INTENSITY ON SLAMS AND IMPACTS");
        V("STICK DEAD ZONE", A(S_HOST_DEADZONE), 0, 30, 1, nullptr, VF_PLAIN,
          "ANALOG STICK CENTER DEAD ZONE PERCENTAGE TO PREVENT DRIFT");
        VN("48 KHZ HI-FI AUDIO", &g_opt_audio_48k, 0, 1, 1, off_on, VF_PLAIN,
          "UPSAMPLES HOST AUDIO MIXER TO CRISP 48 KHZ OUTPUT");
        VN("SPATIAL STEREO SFX", &g_opt_stereo_sfx, 0, 1, 1, off_on, VF_PLAIN,
          "PANS RING IMPACTS AND CROWD SFX BY ON-SCREEN POSITION");
        VN("CUSTOM HD SFX", &g_opt_custom_sfx, 0, 1, 1, off_on, VF_PLAIN,
          "OPTIONAL WWE '13 RING BELL & MAT SLAM SFX (OFF: ORIGINAL NO MERCY)");
        break;
    case PG_PICTURE:
        V("DISPLAY", A(S_PIC_WINDOW), 0, 1, 1, pic_window_names, VF_PLAIN,
          "SWITCHES BETWEEN RESIZABLE WINDOW AND BORDERLESS FULL SCREEN");
        V("SHAPE", A(S_PIC_SHAPE), 0, 5, 1, pic_shape_names, VF_PLAIN,
          "OUTPUT ASPECT RATIO (4:3 CLASSIC, 16:9 WIDESCREEN, ULTRA WIDE)");
        V("SMOOTH MOTION", A(S_PIC_SMOOTH), 0, 1, 1, off_on, VF_PLAIN,
          "HIGH-FRAMERATE INTERPOLATION FOR SMOOTHER 60+ FPS MOTION");
        V("FRAME RATE", A(S_PIC_LIMIT), 0, 1, 1, pic_limit_names, VF_PLAIN,
          "CAPS RENDER RATE TO DISPLAY REFRESH OR UNLOCKED");
        V("CRT", A(S_PIC_CRT), 0, 2, 1, pic_crt_names, VF_PLAIN,
          "OPTIONAL RETRO CRT SCANLINE / PHOSPHOR DISPLAY FILTER");
        V("HDR", A(S_PIC_HDR), 0, 1, 1, off_on, VF_PLAIN,
          "ENABLES HIGH DYNAMIC RANGE OUTPUT ON SUPPORTED DISPLAYS");
        VN("GRAPHICS MODE", &g_pic_graphics, 0, 1, 1, pic_graphics_names, VF_PLAIN,
          "CLASSIC N64 OR ENHANCED PBR/IBL/SSR/PCSS PIPELINE");
        VN("HD UI & SPRITES", &g_opt_hd_sprites, 0, 1, 1, off_on, VF_PLAIN,
          "OPTIONAL 4X UPSCALED HUD, MENUS & LOGOS IN ENHANCED MODE (DEFAULT: OFF)");
        VN("HD ARENA OVERLAYS", &g_opt_hd_overlays, 0, 1, 1, off_on, VF_PLAIN,
          "HIGH-RES MATCHUP BACKDROPS, NAMEPLATES & SHOW-OPEN BANNERS");
        VN("SMOOTH WRESTLER NORMALS", &g_opt_smooth_normals, 0, 1, 1, off_on, VF_PLAIN,
          "SMOOTH-SHADES WRESTLER MODELS FOR SOFTER LIGHTING");
        VN("HD TEXTURE PACKS", &g_opt_texpacks, 0, 1, 1, off_on, VF_PLAIN,
          "LOADS INSTALLED HI-RES TEXTURE PACKS FROM TEXTUREPACKS FOLDER");
        VN("ARENA ATMOSPHERE", &g_opt_atmosphere, 0, 1, 1, off_on, VF_PLAIN,
          "DYNAMIC ARENA LIGHTING, SPOTLIGHTS & ENTRANCE SMOKE EFFECTS");
        break;
    case PG_COMM:
        V("COMMENTARY", A(S_COMM_ON), 0, 1, 1, off_on, VF_PLAIN,
          "ENABLES LIVE MATCH COMMENTARY");
        V("VOLUME", A(S_COMM_VOLUME), 0, 100, 10, nullptr, VF_PLAIN,
          "COMMENTARY VOICE MIX LEVEL RELATIVE TO ARENA AUDIO");
        V("AMOUNT", A(S_COMM_TALK), 0, 3, 1, comm_talk_names, VF_PLAIN,
          "HOW FREQUENTLY COMMENTATORS CALL MOVES AND MATCH EVENTS");
        V("ANNOUNCERS AT THE TABLE", A(S_ANN_ON), 0, 1, 1, off_on, VF_PLAIN,
          "SHOWS ANNOUNCERS SEATED AT THE ANNOUNCE DESK");
        PG("DEFAULT COMMENTATORS", PG_COMM_DEFAULT,
          "PICK DEFAULT COMMENTATORS ONE BY ONE (SOLO, DUO, 3-MAN OR NONE)",
          "DEFAULT: JIM ROSS & JERRY LAWLER");
        PG("COMMENTATORS BY ARENA", PG_COMM_GAMES,
          "EDIT PER-ARENA BOOTHS (SYNCED WITH ARENA.JSON)",
          "WCW=TONY/BOBBY | MODERN=COLE/KING | ATTITUDE=JR/KING");
        break;
    case PG_COMM_DEFAULT:
        for (int i = 0; i < kCommSpkCount; ++i) {
            VN(comm_spk_labels[i], &g_comm_def[i], 0, 1, 1, off_on, VF_PLAIN, comm_spk_tips[i],
               "BANTER LINES ONLY PLAY WHEN BOTH COMMENTATORS ARE ACTIVE");
        }
        break;
    case PG_COMM_GAMES: {
        // Show No Mercy + imported games (0..7); Custom Arenas (CAT_CUSTOM=8) are intentionally omitted (edit via arena.json).
        bool has_cat[kCommGameCount] = {};
        has_cat[0] = true; // No Mercy always present
        const int ac = ::arcade_choice_count_native();
        for (int i = 0; i < ac; ++i) {
            const int c = ::arcade_choice_game_native(i);
            if (c >= 0 && c < kCommGameCount) has_cat[c] = true;
        }
        for (int g = 0; g < kCommGameCount; ++g) {
            if (!has_cat[g]) continue;
            const char* tip = "SELECT AN INDIVIDUAL ARENA TO EDIT ITS COMMENTATORS (DEFAULT: JR & KING)";
            if (g == 2) tip = "SELECT A WCW ARENA TO EDIT ITS COMMENTATORS (DEFAULT: TONY & BOBBY)";
            else if (g == 3 || g == 4 || g == 5) tip = "SELECT AN ARENA TO EDIT ITS COMMENTATORS (DEFAULT: NONE)";
            else if (g == 6) tip = "ATTITUDE ARENAS: JR & KING | MODERN WWE '13 ARENAS: COLE & KING";
            else if (g == 7) tip = "WCW ARENAS: TONY & BOBBY | MODERN WWE '12 ARENAS: COLE & KING";
            ACT(comm_game_labels[g], static_cast<s16>(ACT_COMM_GAME_BASE + g), tip);
        }
        break;
    }
    case PG_COMM_ARENA_LIST: {
        const int g = std::clamp(g_comm_edit_game, 0, kCommGameCount - 1);
        g_comm_list_count = 0;
        const int ac = ::arcade_choice_count_native();
        for (int i = 0; i < ac && g_comm_list_count < 60; ++i) {
            if (::arcade_choice_game_native(i) != g) continue;
            const int idx = g_comm_list_count++;
            g_comm_list_choices[idx] = i;
            const char* lbl = ::arcade_choice_display_name_native(i);
            const s32 jm = ::arcade_choice_json_comm_mask_native(i);
            std::snprintf(g_comm_list_labels[idx], sizeof(g_comm_list_labels[idx]), "%s%s",
                          lbl ? lbl : "ARENA", (jm >= 0) ? " *" : "");
            ACT(g_comm_list_labels[idx], static_cast<s16>(ACT_COMM_ARENA_BASE + idx),
                "PRESS ENTER TO CONFIGURE COMMENTATORS FOR THIS ARENA (* = JSON/CUSTOM OVERRIDE)");
        }
        if (g_comm_list_count > 0) {
            ACT("RESET GAME ARENAS TO DEFAULTS", ACT_COMM_GAME_RESET,
                "RESTORES AUTHENTIC DEFAULT COMMENTATORS FOR EVERY ARENA IN THIS GAME");
        }
        break;
    }
    case PG_COMM_ARENA_EDIT: {
        VN("BOOTH MODE", &g_comm_arena_ovr, 0, 1, 1, comm_override_names, VF_PLAIN,
           "USE DEFAULT: ERA DEFAULT | CUSTOM: SAVED TO JSON",
           "CHANGES APPLY IMMEDIATELY AND SYNC TO ARENA JSON");
        for (int i = 0; i < kCommSpkCount; ++i) {
            VN(comm_spk_labels[i], &g_comm_arena_spk[i], 0, 1, 1, off_on, VF_PLAIN, comm_spk_tips[i],
               "CHANGING ANY TOGGLE SAVES A CUSTOM BOOTH TO JSON");
        }
        break;
    }
    case PG_COIN:
        V("FREE PLAY", A(S_FREE_PLAY), 0, 1, 1, off_on, VF_PLAIN,
          "ALLOWS STARTING ARCADE MATCHES WITHOUT INSERTING CREDITS");
        V("COIN SOUND", A(S_COIN_SOUND), 0, COIN_SOUNDS, 1, coin_sound_names, VF_PLAIN,
          "SELECTS SOUND EFFECT PLAYED WHEN A COIN IS INSERTED");
        break;
    case PG_RUMBLE:
        V("CPU GOES FOR ELIMINATIONS", A(S_RUMBLE_AI), 0, 1, 1, off_on, VF_PLAIN,
          "TEACHES CPU WRESTLERS TO ACTIVELY TOSS OPPONENTS OVER TOP ROPE");
        VN("ON ELIMINATION", &g_opt_rumble_elim_mode, 0, 3, 1, rr_elim_names, VF_PLAIN,
          "WHEN A PLAYER IS ELIMINATED: END MATCH, SPECTATE, TAKE OVER NEXT ENTRANT, OR CONTINUE");
        V("RUMBLE CONTINUE", A(S_RR_CONT_ON), 0, 1, 1, off_on, VF_PLAIN,
          "GLOBAL CONTINUE AVAILABILITY (REQUIRED WHEN ON ELIMINATION IS SET TO CONTINUE)");
        V("OVER THE TOP ONLY (RULES)", A(S_RULES_PRESET_ON), 0, 1, 1, off_on, VF_PLAIN,
          "PRE-SETS OVER-THE-TOP-ROPE ELIMINATION RULES AUTOMATICALLY");
        V("NO WOMEN / ANNOUNCERS", A(S_RUMBLE_NO_WOMEN), 0, 1, 1, off_on, VF_PLAIN,
          "FILTERS NON-WRESTLER / MANAGER SLOTS OUT OF RANDOM ENTRANTS");
        VN("CHYNA IN RUMBLE", &g_opt_rumble_chyna, 0, 1, 1, off_on, VF_PLAIN,
          "ALLOWS CHYNA IN RANDOM ROYAL RUMBLE ENTRANTS",
          "OFF: EXCLUDES CHYNA FROM RANDOM RUMBLE DRAWS");
        V("ENTRANT CAMERA", A(S_RUMBLE_ENTRANT_CAM), 0, 1, 1, entrant_cam_names, VF_PLAIN,
          "CAMERA BEHAVIOR WHEN A NEW RUMBLE ENTRANT RUNS DOWN THE RAMP");
        V("RING CAMERA", A(S_RUMBLE_RING_CAM), 0, 1, 1, ring_cam_names, VF_PLAIN,
          "CAMERA FRAMING FOR MULTI-MAN ROYAL RUMBLE RING ACTION");
        break;
    case PG_WRESTLERS:
        break;
    case PG_LUMBERJACK:
        V("LUMBERJACKS", A(S_LJ_COUNT), 2, NM_SLOTS_CAP - 2, 1, nullptr, VF_PLAIN,
          "NUMBER OF LUMBERJACKS SURROUNDING THE RING OUTSIDE");
        V("PICKED", A(S_LJ_PICK), 0, 1, 1, lj_pick_names, VF_PLAIN,
          "HOW LUMBERJACK ROSTER PARTICIPANTS ARE CHOSEN FOR THE MATCH");
        V("MATCH", A(S_LJ_VARIANT), 0, 2, 1, lj_variant_names, VF_PLAIN,
          "LUMBERJACK BEHAVIOR VARIANT WHEN WRESTLERS FALL OUTSIDE");
        break;
    case PG_SURVIVOR:
        V("MEN A SIDE", A(S_SV_SIZE), 2, 8, 1, nullptr, VF_PLAIN,
          "NUMBER OF WRESTLERS ON EACH SURVIVOR SERIES ELIMINATION TEAM");
        V("TEAM 1 PICKED", A(S_SV_PICK), 0, 1, 1, lj_pick_names, VF_PLAIN,
          "HOW TEAM 1 MEMBERS ARE SELECTED BEFORE THE MATCH");
        V("TEAM 2 PICKED", A(S_SV_PICK_B), 0, 1, 1, lj_pick_names, VF_PLAIN,
          "HOW TEAM 2 MEMBERS ARE SELECTED BEFORE THE MATCH");
        break;
    case PG_CONTROLS:
        V("CONTROL MODE", A(S_ARC_CONTROLS), 0, 1, 1, control_names, VF_PLAIN);
        a[n++] = MI{ "P1 CONTROLLER", MI_INFO_PAD, 0, 0u, 0, 0, 0, nullptr, 0, nullptr, "LEFT/RIGHT TO PICK CONTROLLER OR NONE FOR PLAYER 1", nullptr };
        a[n++] = MI{ "P2 CONTROLLER", MI_INFO_PAD, 0, 0u, 0, 0, 0, nullptr, 1, nullptr, "LEFT/RIGHT TO PICK CONTROLLER OR NONE FOR PLAYER 2", nullptr };
        a[n++] = MI{ "P3 CONTROLLER", MI_INFO_PAD, 0, 0u, 0, 0, 0, nullptr, 2, nullptr, "LEFT/RIGHT TO PICK CONTROLLER OR NONE FOR PLAYER 3", nullptr };
        a[n++] = MI{ "P4 CONTROLLER", MI_INFO_PAD, 0, 0u, 0, 0, 0, nullptr, 3, nullptr, "LEFT/RIGHT TO PICK CONTROLLER OR NONE FOR PLAYER 4", nullptr };
        ACT("P1 MAPPING WIZARD", ACT_PADSETUP1);
        ACT("P2 MAPPING WIZARD", ACT_PADSETUP2);
        ACT("P3 MAPPING WIZARD", ACT_PADSETUP3);
        ACT("P4 MAPPING WIZARD", ACT_PADSETUP4);
        V("SWAP CONTROLLERS 1/2", A(S_PAD_SWAP), 0, 1, 1, off_on, VF_PLAIN);
        PG("KEYBOARD MANUAL MAPPING", PG_KEYS);
        PG("DEFAULT MAPPING (ALL PLAYERS)", PG_PADKEYS);
        PG("P1 MANUAL MAPPING", PG_P1KEYS);
        PG("P2 MANUAL MAPPING", PG_P2KEYS);
        PG("P3 MANUAL MAPPING", PG_P3KEYS);
        PG("P4 MANUAL MAPPING", PG_P4KEYS);
        break;
    case PG_KEYS:
    case PG_PADKEYS:
        for (int i = 0; i < BIND_LIST; i++) a[n++] = MI{ bind_label[bind_order[i]], MI_BIND, 0, 0u, 0, 0, 0, nullptr, bind_order[i] };
        ACT("RESET TO DEFAULTS", ACT_BIND_RESET);
        break;
    case PG_P1KEYS:
    case PG_P2KEYS:
    case PG_P3KEYS:
    case PG_P4KEYS:
        for (int i = 0; i < BIND_LIST; i++) a[n++] = MI{ bind_label[bind_order[i]], MI_BIND, 0, 0u, 0, 0, 0, nullptr, bind_order[i] };
        ACT("USE THE DEFAULT (ALL ROWS)", ACT_BIND_RESET);
        break;
    case PG_TEST:
        break;
    }
    ACT("BACK", ACT_BACK, "RETURN TO THE PREVIOUS OPTIONS MENU PAGE");
    return n;
}

// Samples the raw menu navigation state from the keyboard and both players' pads as a bit
// mask: 1 up, 2 down, 4 left, 8 right, 16 accept, 32 back.
int menu_nav_raw() {
    int n = 0;
    if (arcade_key_down_native(SC_UP)) n |= 1;
    if (arcade_key_down_native(SC_DOWN)) n |= 2;
    if (arcade_key_down_native(SC_LEFT)) n |= 4;
    if (arcade_key_down_native(SC_RIGHT)) n |= 8;
    if (arcade_key_down_native(SC_RETURN)) n |= 16;
    if (arcade_key_down_native(SC_ESC) || arcade_key_down_native(SC_BACKSPACE)) n |= 32;
    const P<u16> pad_prev = nm::ptr<u16>(A(S_PAD_PREV));
    const P<s8> pad_stick = nm::ptr<s8>(A(S_PAD_STICK));
    const int dz = std::clamp(rS32(S_HOST_DEADZONE), 15, 65);
    const int stick_th = std::max(55, (dz * 127) / 100);
    for (int pl = 0; pl < 2; pl++) {
        const u16 b = pad_prev[pl];
        const s8 sx = pad_stick[2 * pl];
        const s8 sy = pad_stick[2 * pl + 1];
        if ((b & BTN_DU) || sy > stick_th) n |= 1;
        if ((b & BTN_DD) || sy < -stick_th) n |= 2;
        if ((b & BTN_DL) || sx < -stick_th) n |= 4;
        if ((b & BTN_DR) || sx > stick_th) n |= 8;
        if (b & (BTN_A | BTN_START)) n |= 16;
        if (b & BTN_B) n |= 32;
    }
    return n;
}

// Turns the raw navigation state into events: newly pressed bits, plus auto-repeat of the
// direction bits every 6 frames once the same input has been held for more than 30 frames.
int menu_nav() {
    const int n = menu_nav_raw();
    int e = n & ~g_nav_last;
    if (n && n == g_nav_last) {
        if (++g_nav_repeat > 30 && g_nav_repeat % 6 == 0) e |= n & 15;
    } else g_nav_repeat = 0;
    g_nav_last = n;
    return e;
}

// Cancels a running mapping wizard: clears every captured slot, applies the empty set (which
// ends the pad's learn mode) and clears the wizard player.
void wiz_abandon() {
    const int wp = rS32(S_WIZ_PLAYER);
    if (!wp) return;
    for (int k = 0; k < WIZ_SLOTS; k++) g_wiz[k][0] = 0;
    arcade_pad_learn_apply_native(wp - 1, g_wiz);
    wS32(S_WIZ_PLAYER, 0);
}

// Leaves any control-capture state: abandons the wizard and stops a pending manual bind.
void controls_left() {
    wiz_abandon();
    if (rS32(S_BIND_ON)) arcade_bind_start_native(0, -1);
    wS32(S_BIND_ON, 0);
    wS32(S_BIND_DRAIN, 0);
    g_bind_chain = 0;
}

// Opens the operator menu on its main page, remembering whether the match was paused, and
// primes the navigation state so held inputs do not fire on the first frame.
void menu_open_impl() {
    if (!g_ready) return;
    wS32(S_OP_OPEN, 1);
    g_op_pause_was = match_running() ? static_cast<s16>(nm::match_paused()) : 0;
    wS32(S_MENU_PAGE, PG_MAIN);
    wS32(S_MENU_SEL, 0);
    wS32(S_MENU_TOP, 0);
    controls_left();
    if (!rS32(S_ROSTER_OPT_LOADED)) roster_opts_load_impl();
    wS32(S_SPEED_PCT, rS32(S_ARCADE_SPEED) ? rS32(S_SPEED_BOOST) : 0);
    g_nav_repeat = 0;
    g_nav_last = menu_nav_raw();
}

// Closes the operator menu and releases the pause it placed on the match (always unpaused in
// ARCADE, restored to the earlier pause state in REGULAR).
void menu_close_impl() {
    if (!g_ready) return;
    wS32(S_OP_OPEN, 0);
    controls_left();
    if (rS32(S_OP_PAUSED)) {
        nm::match_paused() = nm_arcade_impl() ? 0 : static_cast<s16>(g_op_pause_was);
        wS32(S_OP_PAUSED, 0);
    }
}

// Shows a one-line note at the bottom of the menu for 120 frames.
inline void menu_note_show(const char* s) { g_menu_note = s; g_menu_note_frames = 120; }

// 1 when "QUIT MATCH" may act: a match is running and not yet decided, or the match screen is
// still in its opening steps. In ARCADE it also requires an active play phase with no goal set.
int match_quittable() {
    if (!nm_arcade_impl()) {
        if (rS32(S_REG_GOAL)) return 0;
        if (match_running()) return static_cast<s8>(nm::match_done()) == 0 ? 1 : 0;
        const s32 st = nm::front_end_sequence();
        return (!in_menus() && static_cast<s32>(nm::front_end_mode()) == 0 && static_cast<s16>(nm::menu_screen()) == SCR_MATCH && st > 0 && st < 30) ? 1 : 0;
    }
    if (rS32(S_PHASE) != PLAY || rS32(S_GOAL) != G_NONE) return 0;
    if (match_running()) return static_cast<s8>(nm::match_done()) == 0 ? 1 : 0;
    const s32 step = nm::front_end_sequence();
    return (!in_menus() && static_cast<s32>(nm::front_end_mode()) == 0 && static_cast<s16>(nm::menu_screen()) == SCR_MATCH && step > 0 && step < 30) ? 1 : 0;
}

// Carries out an operator menu action (ACT_*): quit match, reset to title, back, save/exit,
// factory defaults, quit game, reset bindings, or start a player's mapping wizard.
void menu_action_impl(int act) {
    if (!g_ready) return;
    switch (act) {
    // Quit the current match and return to the menus it was started from.
    case ACT_QUIT_MATCH:
        if (!nm_arcade_impl()) {
            if (!match_quittable()) { menu_note_show("NO MATCH TO QUIT"); break; }
            save_settings_impl();
            g_op_pause_was = 0;
            menu_close_impl();
            wS32(S_REG_GOAL, (static_cast<u8>(static_cast<s8>(nm::menu_context())) == CONTEXT_CHAMPIONSHIP || native::story_active_direct()) ? 3 : 1);
            wU32(S_DBG_OP_DONE, rU32(S_DBG_OP_DONE) + 1u);
            break;
        }
        if (!match_quittable()) {
            if (rS32(S_PHASE) == ATTRACT && static_cast<s32>(nm::front_end_mode()) == -6) { menu_action_impl(ACT_RESET); break; }
            menu_note_show("NO MATCH TO QUIT");
            break;
        }
        save_settings_impl();
        menu_close_impl();
        wS32(S_RR_PLAYER_OUT, 0);
        wS32(S_RR_RESTORE_DUE, 0);
        native::logic_set_goal(versus_menus() ? G_VERSUS : G_STORY, 0);
        wS32(S_LEAVE_FAST, 1);
        wU32(S_DBG_OP_DONE, rU32(S_DBG_OP_DONE) + 1u);
        break;
    // Reset to the title screen, dropping any story, challenge or rumble state.
    case ACT_RESET:
        if (!nm_arcade_impl()) {
            save_settings_impl();
            g_op_pause_was = 0;
            menu_close_impl();
            wS32(S_SP_CUSTOM, 0);
            wS32(S_CUSTOM_LAUNCH, 0);
            native::story_stop_direct();
            wS32(S_REG_GOAL, 2);
            wS32(S_REG_PRESSED, 0);
            wU32(S_DBG_OP_DONE, rU32(S_DBG_OP_DONE) + 1u);
            break;
        }
        save_settings_impl();
        menu_close_impl();
        wS32(S_CHALLENGE_ON, 0); wS32(S_CHALLENGE_PLAYED, 0); wS32(S_CHALLENGER, -1); wS32(S_RESUME_PENDING, 0);
        wS32(S_SP_KIND, SP_NONE); wS32(S_SP_CUSTOM, 0); wS32(S_CUSTOM_LAUNCH, 0);
        wS32(S_RR_PLAYER_OUT, 0); wS32(S_RR_RESTORE_DUE, 0);
        native::logic_start_game_over();
        wS32(S_QUIET_OVER, 1);
        wU32(S_DBG_OP_DONE, rU32(S_DBG_OP_DONE) + 1u);
        break;
    // Step back one page, landing on the row that led here; from the main page this exits.
    case ACT_BACK: {
        const int mp = rS32(S_MENU_PAGE);
        if (mp == PG_MAIN) { menu_action_impl(ACT_EXIT); break; }
        if (bind_page(mp)) {
            wS32(S_MENU_SEL, 8 + mp - PG_KEYS);
            wS32(S_MENU_PAGE, PG_CONTROLS); wS32(S_MENU_TOP, 0);
            break;
        }
        if (mp == PG_TARGETING) {
            wS32(S_MENU_PAGE, g_targeting_back_pg);
            wS32(S_MENU_TOP, g_targeting_back_pg == PG_GAME ? g_game_sub_top : 0);
            wS32(S_MENU_SEL, g_targeting_back_pg == PG_MAIN ? 1 : g_game_sub_sel);
            break;
        }
        if (mp == PG_WEAPONS) {
            wS32(S_MENU_PAGE, PG_GAME); wS32(S_MENU_TOP, g_game_sub_top); wS32(S_MENU_SEL, g_game_sub_sel);
            break;
        }
        if (mp >= PG_WEAPONS_NM && mp <= PG_WEAPONS_MODS) {
            wS32(S_MENU_PAGE, PG_WEAPONS); wS32(S_MENU_TOP, 0); wS32(S_MENU_SEL, 0);
            break;
        }
        if (mp == PG_COMM_DEFAULT || mp == PG_COMM_GAMES) {
            wS32(S_MENU_PAGE, PG_COMM); wS32(S_MENU_TOP, 0); wS32(S_MENU_SEL, mp == PG_COMM_DEFAULT ? 4 : 5);
            break;
        }
        if (mp == PG_COMM_ARENA_LIST) {
            wS32(S_MENU_PAGE, PG_COMM_GAMES); wS32(S_MENU_TOP, 0); wS32(S_MENU_SEL, 0);
            break;
        }
        if (mp == PG_COMM_ARENA_EDIT) {
            wS32(S_MENU_PAGE, PG_COMM_ARENA_LIST); wS32(S_MENU_TOP, 0); wS32(S_MENU_SEL, 0);
            break;
        }
        // Find the matching PG_MAIN row index for `mp` instead of assuming `mp - 1` (breaks for enum IDs > 9).
        MI main_items[kMaxMenuItems];
        const int main_n = page_items(PG_MAIN, main_items);
        int back_sel = 0;
        for (int mi = 0; mi < main_n; ++mi) {
            if (main_items[mi].type == MI_PAGE && main_items[mi].arg == mp) { back_sel = mi; break; }
        }
        wS32(S_MENU_SEL, back_sel);
        wS32(S_MENU_PAGE, PG_MAIN); wS32(S_MENU_TOP, 0);
        break;
    }
    case ACT_SAVE_EXIT:
        save_settings_impl();
        menu_close_impl();
        break;
    case ACT_EXIT:
        load_settings_impl();
        roster_opts_load_impl();
        menu_close_impl();
        break;
    case ACT_DEFAULTS:
        factory_settings_impl();
        wS32(S_SPEED_PCT, rS32(S_ARCADE_SPEED) ? rS32(S_SPEED_BOOST) : 0);
        menu_note_show("FACTORY SETTINGS: SAVE AND EXIT TO KEEP THEM");
        break;
    case ACT_QUIT:
        save_settings_impl();
        arcade_quit_native();
        break;
    case ACT_BIND_RESET:
        arcade_bind_reset_native(bind_page_dev());
        menu_note_show(bind_page_dev() >= 2 ? "THE DEFAULT'S BUTTONS, EVERY ROW (SAVED)" : "THE FACTORY BUTTONS (SAVED)");
        break;
    case ACT_WEAPONS_ALL_ON:
        native::weapons_set_all(1);
        menu_note_show("ALL WEAPONS ENABLED: SAVE AND EXIT TO KEEP");
        break;
    case ACT_WEAPONS_ALL_OFF:
        native::weapons_set_all(0);
        menu_note_show("ALL SELECTABLE WEAPONS DISABLED (LADDER & STEPS EXEMPT)");
        break;
    case ACT_WEAPONS_DEFAULTS:
        native::weapons_reset_defaults();
        menu_note_show("WEAPON DEFAULTS RESTORED");
        break;
    case ACT_WEAPONS_GRP_ON: {
        const int mp = rS32(S_MENU_PAGE);
        if (mp >= PG_WEAPONS_NM && mp <= PG_WEAPONS_MODS) {
            native::weapons_set_group(static_cast<native::WeaponGroup>(mp - PG_WEAPONS_NM), 1);
            menu_note_show("ALL WEAPONS IN THIS CATEGORY ENABLED");
        }
        break;
    }
    case ACT_WEAPONS_GRP_OFF: {
        const int mp = rS32(S_MENU_PAGE);
        if (mp >= PG_WEAPONS_NM && mp <= PG_WEAPONS_MODS) {
            native::weapons_set_group(static_cast<native::WeaponGroup>(mp - PG_WEAPONS_NM), 0);
            menu_note_show("ALL WEAPONS IN THIS CATEGORY DISABLED");
        }
        break;
    }
    // Start the mapping wizard for a player, if that player has a controller.
    case ACT_PADSETUP1:
    case ACT_PADSETUP2:
    case ACT_PADSETUP3:
    case ACT_PADSETUP4: {
        const int pl = act == ACT_PADSETUP1 ? 0 : act == ACT_PADSETUP2 ? 1 : act == ACT_PADSETUP3 ? 2 : 3;
        static constexpr const char* const none[4] = {
            "NO CONTROLLER FOR PLAYER 1", "NO CONTROLLER FOR PLAYER 2",
            "NO CONTROLLER FOR PLAYER 3", "NO CONTROLLER FOR PLAYER 4"
        };
        char nm[4];
        if (!arcade_pad_name_native(pl, nm, static_cast<int>(sizeof(nm)))) { menu_note_show(none[pl]); break; }
        for (int k = 0; k < WIZ_SLOTS; k++) g_wiz[k][0] = 0;
        wS32(S_WIZ_PLAYER, pl + 1);
        wS32(S_WIZ_STEP, 0);
        g_wiz_released = 0; g_wiz_space_last = 1;
        wS32(S_WIZ_SUB, 0);
        wS32(S_WIZ_STARTS, rS32(S_WIZ_STARTS) + 1);
        g_wiz_logical = arcade_pad_learn_start_native(pl) == 2 ? 1 : 0;
        break;
    }
    default:
        if (act >= ACT_COMM_GAME_BASE && act < ACT_COMM_GAME_BASE + kCommGameCount) {
            g_comm_edit_game = act - ACT_COMM_GAME_BASE;
            ::arcade_choice_reload_comm_json_native();
            wS32(S_MENU_PAGE, PG_COMM_ARENA_LIST); wS32(S_MENU_TOP, 0); wS32(S_MENU_SEL, 0);
            break;
        }
        if (act >= ACT_COMM_ARENA_BASE && act < ACT_COMM_ARENA_BASE + g_comm_list_count) {
            comm_open_arena_editor(g_comm_list_choices[act - ACT_COMM_ARENA_BASE]);
            wS32(S_MENU_PAGE, PG_COMM_ARENA_EDIT); wS32(S_MENU_TOP, 0); wS32(S_MENU_SEL, 0);
            break;
        }
        if (act == ACT_COMM_GAME_RESET) {
            for (int i = 0; i < g_comm_list_count; ++i) {
                ::arcade_choice_set_json_comm_mask_native(g_comm_list_choices[i], -1);
            }
            menu_note_show("RESTORED AUTHENTIC DEFAULT COMMENTATORS FOR THIS GAME");
            break;
        }
        break;
    }
}

// Starts capturing a manual binding for row `row` of binding set `dev`. Choosing the whole
// analog stick on the keyboard set chains its four direction rows. Shows a note on failure.
void bind_begin_impl(int dev, int row) {
    if (!g_ready) return;
    g_bind_chain = 0;
    if (row == BIND_STICK && dev == 0) { g_bind_chain = 1; row = BIND_STICK_UP; }
    const int r = arcade_bind_start_native(dev, row);
    if (r == 1) {
        wS32(S_BIND_ON, 1); wS32(S_BIND_DRAIN, 0); wS32(S_BIND_DEV, dev); wS32(S_BIND_ROW, row);
        wS32(S_BIND_BEGINS, rS32(S_BIND_BEGINS) + 1);
        return;
    }
    menu_note_show(r == 2 ? "THAT CONTROLLER HAS NO LAYOUT: ITS MAPPING WIZARD FIRST"
                          : dev >= 2 ? "NO CONTROLLER FOR THIS PLAYER" : "NO CONTROLLER PLUGGED IN");
}

// Copies a captured input element name (up to 15 chars) into wizard slot `at`.
void wiz_copy(int at, const char* el) {
    int i = 0;
    for (; el[i] && i < 15; i++) g_wiz[at][i] = el[i];
    g_wiz[at][i] = 0;
}

// Parses an axis element name of the form "+a<n>" / "-a<n>" (or uppercase "+A<n>" / "-A<n>")
// and returns the axis number, or -1 if the element is not an axis.
int wiz_axis_of(const char* el) {
    if ((el[0] != '+' && el[0] != '-') || (el[1] != 'a' && el[1] != 'A') || el[2] < '0' || el[2] > '9') return -1;
    int n = el[2] - '0';
    if (el[3] >= '0' && el[3] <= '9') n = n * 10 + el[3] - '0';
    return n;
}

// Stores a whole-axis element "*a<n>" in wizard slot `at` (lowercase 'a' matches SDL / arcade_pads.cpp).
void wiz_stick_axis(int at, int axis) {
    char* d = g_wiz[at];
    d[0] = '*'; d[1] = 'a';
    if (axis >= 10) { d[2] = static_cast<char>('0' + axis / 10); d[3] = static_cast<char>('0' + axis % 10); d[4] = 0; }
    else { d[2] = static_cast<char>('0' + axis); d[3] = 0; }
}

// 1 if `axis` is already taken by the movement stick captured earlier in the wizard.
int wiz_move_axis(int axis) {
    for (int k = WIZ_MOVE; k <= WIZ_MOVE + 1; k++) {
        if (g_wiz[k][0] == '*') {
            int n = g_wiz[k][2] - '0';
            if (g_wiz[k][3] >= '0' && g_wiz[k][3] <= '9') n = n * 10 + g_wiz[k][3] - '0';
            if (n == axis) return 1;
        }
    }
    return 0;
}

// Handles one captured element during a stick step of the wizard. Axis input is collected
// until two axes have each been seen in both directions (the lower-numbered becomes X);
// button input fills the four stick directions one at a time.
void wiz_stick_take(int at, const char* el) {
    const int axis = wiz_axis_of(el);
    if (axis >= 0 && at == WIZ_STICK && wiz_move_axis(axis)) return;
    if (at == WIZ_MOVE && axis < 0) return;
    int wsub = rS32(S_WIZ_SUB);
    if (wsub == 0 && axis >= 0) {
        for (int i = 0; i < 4; i++) { g_wiz_ax[i] = -1; g_wiz_ax_ways[i] = 0; }
        wsub = WIZ_STICK_AXES;
        wS32(S_WIZ_SUB, wsub);
    }
    if (wsub == WIZ_STICK_AXES) {
        if (axis < 0) return;
        int i = 0;
        while (i < 4 && g_wiz_ax[i] != axis && g_wiz_ax[i] >= 0) i++;
        if (i == 4) return;
        g_wiz_ax[i] = static_cast<s8>(axis);
        g_wiz_ax_ways[i] |= static_cast<s8>(el[0] == '+' ? 1 : 2);
        int x = -1, y = -1;
        for (int k = 0; k < 4; k++) {
            if (g_wiz_ax[k] >= 0 && g_wiz_ax_ways[k] == 3) {
                if (x < 0) x = g_wiz_ax[k];
                else if (y < 0) y = g_wiz_ax[k];
            }
        }
        if (y < 0) return;
        if (y < x) { int t = x; x = y; y = t; }
        if (at == WIZ_MOVE) { wiz_stick_axis(WIZ_MOVE, x); wiz_stick_axis(WIZ_MOVE + 1, y); }
        else {
            wiz_stick_axis(WIZ_STICK + 2, x);
            wiz_stick_axis(WIZ_STICK, y);
            g_wiz[WIZ_STICK + 1][0] = 0; g_wiz[WIZ_STICK + 3][0] = 0;
        }
        wS32(S_WIZ_SUB, 0); wS32(S_WIZ_STEP, rS32(S_WIZ_STEP) + 1); g_wiz_released = 0;
        return;
    }
    wiz_copy(WIZ_STICK + wsub, el);
    if (++wsub == 4) { wsub = 0; wS32(S_WIZ_STEP, rS32(S_WIZ_STEP) + 1); }
    wS32(S_WIZ_SUB, wsub);
    g_wiz_released = 0;
}

// One frame of operator menu logic: services a pending manual bind, then the mapping wizard,
// then normal navigation (move the selection, change values, open pages, run actions).
void menu_tick() {
    MI a[kMaxMenuItems];
    const int n = page_items(rS32(S_MENU_PAGE), a);
    if (g_menu_note_frames > 0) g_menu_note_frames--;
    // Manual binding capture in progress: poll the host and report the outcome.
    if (rS32(S_BIND_ON)) {
        const int r = arcade_bind_poll_native();
        const int brow = rS32(S_BIND_ROW);
        if (r == 3) {
            if (!rS32(S_BIND_DRAIN) && !(g_bind_chain && brow < BIND_STICK_UP + 3)) menu_note_show("SET AND SAVED");
            wS32(S_BIND_DRAIN, 1);
            return;
        }
        wS32(S_BIND_DRAIN, 0);
        if (r == 1) wS32(S_BIND_SETS, rS32(S_BIND_SETS) + 1);
        if (r == 1 && g_bind_chain && brow < BIND_STICK_UP + 3 && arcade_bind_start_native(rS32(S_BIND_DEV), brow + 1) == 1) {
            wS32(S_BIND_ROW, brow + 1);
            return;
        }
        if (r) {
            wS32(S_BIND_ON, 0); wS32(S_BIND_LAST, r); g_bind_chain = 0;
            menu_note_show(r == 1 ? "SET AND SAVED" : "NOT CHANGED");
            g_nav_last = menu_nav_raw();
        }
        return;
    }
    // Mapping wizard in progress: wait for release, then take the next press (SPACE skips).
    const int wp = rS32(S_WIZ_PLAYER);
    if (wp) {
        const int pl = wp - 1;
        char el[16];
        const int held = arcade_pad_learn_read_native(pl, el, static_cast<int>(sizeof(el)));
        const int space = arcade_key_down_native(SC_SPACE);
        if (arcade_key_down_native(SC_ESC)) { wiz_abandon(); wS32(S_WIZ_RESULT, 4); g_nav_last = menu_nav_raw(); return; }
        if (!g_wiz_released) { g_wiz_released = (!held && !space) ? 1 : 0; g_wiz_space_last = space; return; }
        const int wstep = rS32(S_WIZ_STEP);
        if (wstep >= wiz_steps()) {
            int any = 0;
            for (int k = 0; k < WIZ_SLOTS; k++) if (g_wiz[k][0]) any = 1;
            if (any) {
                const int wr = arcade_pad_learn_apply_native(pl, g_wiz) ? 1 : 2;
                wS32(S_WIZ_RESULT, wr);
                menu_note_show(wr == 1 ? "CONTROLLER SET UP" : "THE CONTROLLER DIDN'T TAKE IT");
            } else {
                wiz_abandon(); wS32(S_WIZ_RESULT, 3);
                menu_note_show("NOTHING PRESSED: THE CONTROLLER IS AS IT WAS");
            }
            wS32(S_WIZ_PLAYER, 0);
            g_nav_last = menu_nav_raw();
            return;
        }
        const int at = wiz_slot(wstep);
        if (space && !g_wiz_space_last) {
            const int end = at == WIZ_STICK ? WIZ_STICK + 3 : at == WIZ_MOVE ? WIZ_MOVE + 1 : at;
            for (int k = at; k <= end; k++) g_wiz[k][0] = 0;
            wS32(S_WIZ_STEP, wstep + 1); wS32(S_WIZ_SUB, 0); g_wiz_released = 0;
        } else if (held && el[0]) {
            if (at == WIZ_STICK || at == WIZ_MOVE) wiz_stick_take(at, el);
            else { wiz_copy(at, el); wS32(S_WIZ_STEP, wstep + 1); g_wiz_released = 0; }
        }
        g_wiz_space_last = space;
        return;
    }
    // Normal navigation. The input test page only watches for its exit combination.
    const int nav = menu_nav();
    if (rS32(S_MENU_PAGE) == PG_TEST) {
        const P<u16> pad_prev = nm::ptr<u16>(A(S_PAD_PREV));
        const int st1 = arcade_key_down_native(SC_1) || ((static_cast<u16>(pad_prev[0]) & BTN_START) != 0);
        const int st2 = arcade_key_down_native(SC_2) || ((static_cast<u16>(pad_prev[1]) & BTN_START) != 0);
        if (arcade_key_down_native(SC_ESC) || (nav & 32) || (st1 && st2)) {
            if (!(g_nav_last & 0x80)) menu_action_impl(ACT_BACK);
            g_nav_last |= 0x80;
        }
        return;
    }
    int msel = rS32(S_MENU_SEL);
    if (msel >= n) msel = n - 1;
    if (nav & 1) msel = (msel + n - 1) % n;
    if (nav & 2) msel = (msel + 1) % n;
    wS32(S_MENU_SEL, msel);
    if (nav & 32) { menu_action_impl(ACT_BACK); return; }
    MI* it = &a[msel];
    {
        const int del = arcade_key_down_native(SC_DELETE);
        if (del && !g_bind_del_last && it->type == MI_BIND) {
            arcade_bind_clear_native(bind_page_dev(), it->arg);
            menu_note_show("CLEARED (SAVED)");
        }
        g_bind_del_last = del;
    }
    if (it->type == MI_BIND && (nav & 16)) { bind_begin_impl(bind_page_dev(), it->arg); return; }
    if (it->type == MI_BIND && it->arg == BIND_STICK && bind_page_dev() >= 1 && (nav & (4 | 8))) {
        if (arcade_bind_stick_native(bind_page_dev(), (nav & 8) ? 1 : 0)) {
            menu_note_show((nav & 8) ? "THE RIGHT STICK (SAVED)" : "THE LEFT STICK (SAVED)");
        }
        return;
    }
    if (it->type == MI_INFO_PAD && (nav & (4 | 8 | 16))) {
        arcade_pad_cycle_native(it->arg, (nav & 4) ? -1 : 1);
        return;
    }
    // Value rows step and wrap ONLY on LEFT/RIGHT (matches footer legend; prevents accidental ENTER/A/START flips).
    if (it->type == MI_VAL && (nav & (4 | 8))) {
        const int cur = it->host_ptr ? *it->host_ptr : static_cast<s32>(nm::ref<s32>(it->p_addr));
        int v = cur + ((nav & 4) ? -it->step : it->step);
        if (v < it->min) v = it->max;
        if (v > it->max) v = it->min;
        if (it->host_ptr) {
            *it->host_ptr = v;
            enhancements_send();
            const int cur_pg = rS32(S_MENU_PAGE);
            if (cur_pg == PG_COMM_ARENA_EDIT) {
                if (it->host_ptr == &g_comm_arena_ovr) {
                    if (g_comm_arena_ovr == 0) {
                        ::arcade_choice_set_json_comm_mask_native(g_comm_edit_arena, -1);
                        comm_open_arena_editor(g_comm_edit_arena);
                    } else {
                        ::arcade_choice_set_json_comm_mask_native(g_comm_edit_arena, static_cast<s32>(comm_pack_mask(g_comm_arena_spk)));
                    }
                } else {
                    g_comm_arena_ovr = 1;
                    ::arcade_choice_set_json_comm_mask_native(g_comm_edit_arena, static_cast<s32>(comm_pack_mask(g_comm_arena_spk)));
                }
            }
        } else {
            nm::ref<s32>(it->p_addr) = v;
            if (it->p_addr == A(S_SPEED_PCT)) { wS32(S_ARCADE_SPEED, v > 0 ? 1 : 0); if (v > 0) wS32(S_SPEED_BOOST, v); }
            if (it->p_addr == A(S_PAD_SWAP)) arcade_pad_swap_native();
            if (it->p_addr == A(S_COIN_SOUND) && v > 0 && v <= COIN_SOUNDS) wS32(S_SFX_PENDING, coin_sfx[v]);
        }
    } else if (nav & 16) {
        if (it->type == MI_PAGE) {
            const int cur_pg = rS32(S_MENU_PAGE);
            if (it->arg == PG_TARGETING) g_targeting_back_pg = cur_pg;
            if (cur_pg == PG_GAME && (it->arg == PG_TARGETING || it->arg == PG_WEAPONS)) {
                g_game_sub_sel = rS32(S_MENU_SEL);
                g_game_sub_top = rS32(S_MENU_TOP);
            }
            wS32(S_MENU_PAGE, it->arg); wS32(S_MENU_SEL, 0); wS32(S_MENU_TOP, 0);
        }
        else if (it->type == MI_ACT) menu_action_impl(it->arg);
    }
}

// Formats a numeric menu value: plain, seconds (" SEC"), or speed ("+N%", "OFF" at zero).
void num_text(char* out, int v, int fmt) {
    if (fmt == VF_SPEED && v <= 0) { std::strcpy(out, "OFF"); return; }
    const char* tail = fmt == VF_SEC ? " SEC" : fmt == VF_SPEED ? "%" : "";
    std::snprintf(out, 64, "%s%d%s", fmt == VF_SPEED ? "+" : "", v, tail);
}

// Appends `s` to `d` without letting `d` exceed `max` bytes including the terminator.
void str_cat(char* d, const char* s, int max) {
    int k = static_cast<int>(std::strlen(d));
    for (int i = 0; s[i] && k < max - 1; i++) d[k++] = s[i];
    d[k] = 0;
}

// Draws the input test page: for players 1 and 2 the pad name and a lit box for each control
// currently pressed (N64 layout or the 6-button arcade layout), plus the key legend.
void menu_draw_test() {
    enum { TEST_N = 15 };
    static constexpr const char* const lab[TEST_N] = {
        "UP", "DOWN", "LEFT", "RIGHT", "A", "B", "Z", "L", "R",
        "C-U", "C-D", "C-L", "C-R", "START", "COIN"
    };
    static constexpr u16 bit[13] = {
        BTN_DU, BTN_DD, BTN_DL, BTN_DR, BTN_A, BTN_B, BTN_Z, BTN_L, BTN_R,
        BTN_CU, BTN_CD, BTN_CL, BTN_CR
    };
    const int arc_ctl = rS32(S_ARC_CONTROLS);
    char sz[64];
    const P<u16> pad_prev = nm::ptr<u16>(A(S_PAD_PREV));
    const P<s8> pad_stick = nm::ptr<s8>(A(S_PAD_STICK));
    for (int pl = 0; pl < 2; pl++) {
        const u16 b = pad_prev[pl];
        const s8 sx = pad_stick[2 * pl];
        const s8 sy = pad_stick[2 * pl + 1];
        int st[TEST_N];
        for (int k = 0; k < 13; k++) st[k] = (b & bit[k]) != 0 ? 1 : 0;
        st[0] |= sy > 40 ? 1 : 0; st[1] |= sy < -40 ? 1 : 0;
        st[2] |= sx < -40 ? 1 : 0; st[3] |= sx > 40 ? 1 : 0;
        st[13] = ((b & BTN_START) || arcade_key_down_native(pl ? SC_2 : SC_1)) ? 1 : 0;
        st[14] = ((arcade_pad_buttons_native(pl) & 1u) || arcade_key_down_native(pl ? SC_6 : SC_5)) ? 1 : 0;
        const int y = 70 + pl * 170;
        native::draw_ptext(pl ? "PLAYER 2" : "PLAYER 1", 40, y, 2, MC(31, 31, 31));
        sz[0] = 0; str_cat(sz, "PAD: ", 64);
        char nm[40];
        arcade_pad_name_native(pl, nm, static_cast<int>(sizeof(nm)));
        str_cat(sz, nm, 46);
        native::draw_ptext(sz, 40, y + 24, 1, MC(20, 20, 20));
        for (int j = 0; j < (arc_ctl ? WIZ_ARC_N : TEST_N); j++) {
            const int k = arc_ctl ? wiz_arc_at[j] : j;
            const char* l = arc_ctl ? wiz_arc_name[j] : lab[k];
            const int x = 40 + (j % 8) * 72, yy = y + 46 + (j / 8) * 34;
            native::draw_fill(x - 4, yy - 6, 66, 28, st[k] ? MC(31, 24, 0) : MC(4, 4, 6));
            const int sz2 = std::strlen(l) > 3 ? 1 : 2;
            const int c = st[k] ? 0 : 20;
            native::draw_ptext(l, x + (58 - ptext_width(l, sz2)) / 2, yy + (sz2 == 1 ? 4 : 0), sz2, MC(c, c, c));
        }
    }
    native::draw_ptext("KEYBOARD: 5 / 6 COIN   1 / 2 START   F2 OPERATOR MENU", -1, 420, 1, MC(20, 20, 20));
    native::draw_ptext("ESC / B / 1P+2P START: BACK", -1, 450, 2, MC(31, 31, 31));
}

// Draws the operator menu for the current state: the bind-capture prompt, the mapping wizard
// screen, the input test page, or the scrolling row list with its page-specific footer text.
void menu_draw() {
    MI a[kMaxMenuItems];
    const int mpage = rS32(S_MENU_PAGE);
    const int n = page_items(mpage, a);
    int rows = 16;
    char val[64];
    native::draw_fill(0, 0, 640, 480, MC(0, 0, 3));
    // Bind capture prompt.
    const int bon = rS32(S_BIND_ON), bdrain = rS32(S_BIND_DRAIN), bdev = rS32(S_BIND_DEV), brow = rS32(S_BIND_ROW);
    if (bon && !(bdrain && !(g_bind_chain && brow < BIND_STICK_UP + 3))) {
        native::draw_ptext(page_title[PG_KEYS + bdev], -1, 30, 2, MC(31, 24, 0));
        if (bdev >= 2) native::draw_ptext("ON THIS PLAYER'S OWN CONTROLLER", -1, 236, 1, MC(24, 28, 31));
        native::draw_ptext(bdrain ? "SET AND SAVED: NOW LET GO OF IT" : brow == BIND_STICK ? "MOVE THE STICK TO USE AS"
                   : bdev ? "PRESS A BUTTON OR MOVE A STICK FOR" : "PRESS A KEY FOR", -1, 130, 2, MC(24, 24, 24));
        native::draw_ptext(brow == BIND_STICK ? "THE N64 ANALOG STICK" : bind_label[brow], -1, 172, 3, MC(31, 31, 0));
        if (g_bind_chain) {
            char sz[32];
            std::snprintf(sz, sizeof(sz), "THE STICK'S KEYS: %d OF 4", 1 + brow - BIND_STICK_UP);
            native::draw_ptext(sz, -1, 210, 1, MC(24, 28, 31));
        }
        arcade_bind_name_native(bdev, brow, val, 48);
        native::draw_ptext("NOW:", -1, 260, 1, MC(20, 20, 20));
        native::draw_ptext(val, -1, 276, 1, MC(20, 28, 20));
        if (brow == BIND_ROWS - 1) native::draw_ptext("HELD: THE STICK PUSHED THE D-PAD'S WAY (UP WITH NONE)", -1, 310, 1, MC(24, 28, 31));
        if (brow == BIND_STICK) native::draw_ptext("THE LEFT STICK OR THE RIGHT: ITS FOUR WAYS AT ONCE", -1, 310, 1, MC(24, 28, 31));
        native::draw_ptext("ESC: CANCEL", -1, 440, 2, MC(24, 24, 24));
        return;
    }
    const bool has_tip = (!bind_page(mpage) && mpage != PG_TEST && mpage != PG_CONTROLS);
    if (bind_page(mpage) || has_tip) rows = 14;
    // Mapping wizard screen: current step, hint, and the inputs captured so far.
    const int wp = rS32(S_WIZ_PLAYER);
    if (wp) {
        char sz[64];
        std::snprintf(sz, sizeof(sz), "PLAYER %d MAPPING WIZARD", wp);
        native::draw_ptext(sz, -1, 30, 2, MC(31, 24, 0));
        arcade_pad_name_native(wp - 1, val, 45);
        native::draw_ptext(val, -1, 70, 1, MC(20, 20, 20));
        const int wstep = rS32(S_WIZ_STEP), wsub = rS32(S_WIZ_SUB), wsteps = wiz_steps();
        {
            char st[24];
            std::snprintf(st, sizeof(st), "STEP %d OF %d", (wstep < wsteps ? wstep : wsteps - 1) + 1, wsteps);
            native::draw_ptext(st, -1, 96, 1, MC(24, 28, 31));
        }
        if (wstep >= wsteps) native::draw_ptext("ALL DONE: LET GO TO FINISH", -1, 168, 3, MC(31, 31, 0));
        else {
            const char* nm = wiz_step_name(wstep);
            const char* hint = wiz_step_hint(wstep);
            const int at = wiz_slot(wstep);
            const int stick = (at == WIZ_MOVE || (at == WIZ_STICK && (wsub == 0 || wsub == WIZ_STICK_AXES))) ? 1 : 0;
            if (at == WIZ_STICK && wsub >= 1 && wsub <= 3) { nm = wiz_name[WIZ_STICK + wsub]; hint = wiz_hint[WIZ_STICK + wsub]; }
            if ((at == WIZ_STICK || at == WIZ_MOVE) && wsub == WIZ_STICK_AXES) hint = "KEEP GOING ROUND: UP, DOWN, LEFT AND RIGHT";
            native::draw_ptext(stick ? "MOVE" : "PRESS", -1, 130, 3, MC(24, 24, 24));
            native::draw_ptext(nm, -1, 168, 5, MC(31, 31, 0));
            native::draw_ptext(hint, -1, 226, 1, MC(24, 28, 31));
        }
        for (int j = 0; j < wstep && j < wsteps; j++) {
            const int at = wiz_slot(j);
            sz[0] = 0; str_cat(sz, wiz_step_name(j), 64); str_cat(sz, ":", 64);
            if (at == WIZ_STICK || at == WIZ_MOVE) {
                int any = 0;
                for (int q = at; q < at + (at == WIZ_MOVE ? 2 : 4); q++) {
                    if (g_wiz[q][0]) { str_cat(sz, " ", 64); str_cat(sz, g_wiz[q][0] == '*' ? g_wiz[q] + 1 : g_wiz[q], 64); any = 1; }
                }
                if (!any) str_cat(sz, " -", 64);
            } else { str_cat(sz, " ", 64); str_cat(sz, g_wiz[at][0] ? g_wiz[at] : "-", 64); }
            native::draw_ptext(sz, 40 + (j / 6) * 195, 270 + (j % 6) * 20, 1, MC(20, 28, 20));
        }
        native::draw_ptext("SPACE: SKIP THIS ONE   ESC: CANCEL", -1, 440, 2, MC(24, 24, 24));
        return;
    }
    // Page title and scrolling row list.
    const char* title_str = page_title[mpage];
    if (mpage == PG_COMM_ARENA_LIST) title_str = comm_game_labels[std::clamp(g_comm_edit_game, 0, kCommGameCount - 1)];
    else if (mpage == PG_COMM_ARENA_EDIT) title_str = ::arcade_choice_display_name_native(g_comm_edit_arena);
    native::draw_ptext(title_str, -1, 14, 3, MC(31, 24, 0));
    native::draw_fill(40, 44, 560, 2, MC(31, 24, 0));
    if (mpage == PG_TEST) { menu_draw_test(); return; }
    const int msel = rS32(S_MENU_SEL);
    int mtop = rS32(S_MENU_TOP);
    if (msel < mtop) mtop = msel;
    if (msel >= mtop + rows) mtop = msel - rows + 1;
    wS32(S_MENU_TOP, mtop);
    for (int i = mtop; i < n && i < mtop + rows; i++) {
        MI* it = &a[i];
        const int sel = (i == msel) ? 1 : 0;
        const int y = 58 + (i - mtop) * 22;
        int bflags = 0;
        if (sel) native::draw_fill(24, y - 3, 592, 20, MC(6, 4, 0));
        const int g = sel ? 31 : 22;
        val[0] = 0;
        if (it->type == MI_VAL) {
            const int v = it->host_ptr ? *it->host_ptr : static_cast<s32>(nm::ref<s32>(it->p_addr));
            if (it->names && v >= it->min && v <= it->max) str_cat(val, it->names[v], 64);
            else num_text(val, v, it->fmt);
        } else if (it->type == MI_INFO_PAD) {
            arcade_pad_name_native(it->arg, val, 23);
        } else if (it->type == MI_BIND) {
            bflags = arcade_bind_name_native(bind_page_dev(), it->arg, val, 48);
        }
        if (it->type == MI_INFO_PAD || it->type == MI_BIND) {
            native::draw_ptext(it->label, 40, y, 2, MC(g, g, g));
            if (it->type == MI_BIND && bind_page_dev() >= 2 && !(bflags & 2)) {
                if (val[0]) native::draw_ptext(val, 600 - ptext_width(val, 1), y + 4, 1, MC(15, 18, 22));
            } else if (val[0]) {
                native::draw_ptext(val, 600 - ptext_width(val, 1), y + 4, 1, MC(31, sel ? 31 : 24, sel ? 10 : 0));
            }
            continue;
        }
        native::draw_ptext(it->label, 40, y, 2, MC(g, g, g));
        if (val[0]) native::draw_ptext(val, 600 - ptext_width(val, 2), y, 2, MC(31, sel ? 31 : 24, sel ? 10 : 0));
    }
    if (mtop > 0) native::draw_ptext("MORE ABOVE", 600 - ptext_width("MORE ABOVE", 1), 48, 1, MC(31, 24, 0));
    if (mtop + rows < n) native::draw_ptext("MORE BELOW", 600 - ptext_width("MORE BELOW", 1), 58 + rows * 22 - 2, 1, MC(31, 24, 0));
    // Standard non-blocking bottom description / tooltip panel for the currently highlighted option.
    if (has_tip && msel >= 0 && msel < n && a[msel].tip) {
        native::draw_fill(24, 382, 592, 46, MC(1, 2, 6));
        native::draw_fill(24, 382, 592, 1, MC(18, 14, 2));
        native::draw_fill(24, 427, 592, 1, MC(6, 8, 14));
        native::draw_fill(24, 382, 1, 46, MC(6, 8, 14));
        native::draw_fill(615, 382, 1, 46, MC(6, 8, 14));
        if (a[msel].tip2) {
            native::draw_ptext(a[msel].tip,  -1, 392, 1, MC(27, 29, 31));
            native::draw_ptext(a[msel].tip2, -1, 408, 1, MC(20, 24, 29));
        } else {
            native::draw_ptext(a[msel].tip,  -1, 400, 1, MC(27, 29, 31));
        }
    }
    // Page-specific footer notes and the key legend (below the tooltip bar, zero overlap).
    if (g_menu_note_frames > 0 && g_menu_note && !bind_page(mpage)) {
        native::draw_ptext(g_menu_note, -1, mpage == PG_CONTROLS ? 446 : 436, 1, MC(31, 31, 10));
    } else if (mpage == PG_GAME || (mpage == PG_MAIN && rS32(S_MODE_NEXT) != nm_mode_impl())) {
        const int mode_changed = rS32(S_MODE_NEXT) != nm_mode_impl() ? 1 : 0;
        const int mrun = rS32(S_MERGE_RUNNING);
        const int merge_changed = (mpage == PG_GAME && mrun >= 0 && rS32(S_MERGE_NEXT) != mrun) ? 1 : 0;
        if (mode_changed || merge_changed) {
            native::draw_ptext(mode_changed && merge_changed ? "GAME MODE & MERGE CHANGED: TAKE EFFECT AT THE NEXT START-UP"
                       : mode_changed ? "GAME MODE CHANGED: TAKES EFFECT AT THE NEXT START-UP"
                       : "MERGE SAME WRESTLERS CHANGED: TAKES EFFECT AT THE NEXT START-UP",
                       -1, 436, 1, MC(31, 31, 10));
        } else {
            native::draw_ptext(nm_arcade_impl() ? "EDITING ARCADE MODE VALUES" : "EDITING REGULAR MODE VALUES",
                       -1, 436, 1, MC(15, 16, 18));
        }
    } else if (mpage == PG_RUMBLE) {
        native::draw_ptext("ROYAL RUMBLE RULES, AI & CAMERA OPTIONS",
                   -1, 436, 1, MC(15, 16, 18));
    }
    if (mpage == PG_CONTROLS) {
        native::draw_ptext("MAPPING WIZARD: PRESS EACH CONTROL AS ASKED.", -1, 406, 1, MC(16, 16, 16));
        native::draw_ptext("MANUAL MAPPING: SEE OR CHANGE ANY ONE BY HAND.", -1, 416, 1, MC(16, 16, 16));
        native::draw_ptext("DEFAULT MAPPING: EVERY PLAYER'S BASE. P1-P4: THEIR OWN CHANGES.", -1, 426, 1, MC(16, 16, 16));
        native::draw_ptext("KNOWN CONTROLLERS WORK AS THEY ARE (GAMECONTROLLERDB.TXT).", -1, 436, 1, MC(16, 16, 16));
    }
    if (bind_page(mpage)) {
        native::draw_ptext(mpage == PG_KEYS ? "PLAYER 1'S KEYS. SAVED AS SOON AS SET (CONTROLS_N64.JSON)."
                   : mpage == PG_PADKEYS ? "THE BASE FOR EVERY PLAYER'S PAD. SAVED AS SOON AS SET."
                   : "THIS PLAYER'S PAD. YELLOW: THEIR ROWS, GREY: DEFAULT MAPPING'S.", -1, 380, 1, MC(16, 16, 16));
        native::draw_ptext("SPECIAL: HELD, THE STICK PUSHED THE D-PAD'S WAY (UP WITH NONE)", -1, 394, 1, MC(16, 16, 16));
        if (rS32(S_ARC_CONTROLS)) native::draw_ptext("6-BUTTON: THE STICK MOVES YOU; CABINET SPECIAL = C-RIGHT", -1, 408, 1, MC(16, 16, 16));
        if (g_menu_note_frames > 0 && g_menu_note) native::draw_ptext(g_menu_note, -1, 434, 1, MC(31, 31, 10));
        const int whole = (msel < n && a[msel].type == MI_BIND && a[msel].arg == BIND_STICK) ? 1 : 0;
        native::draw_ptext(whole && bind_page_dev() >= 1 ? "LEFT/RIGHT: LEFT OR RIGHT STICK  ENTER: MOVE ONE  ESC: BACK"
                   : whole ? "ENTER: ITS FOUR KEYS IN TURN  DELETE: CLEAR  ESC: BACK"
                   : "UP/DOWN: SELECT  ENTER: SET  DELETE: CLEAR  ESC: BACK", -1, 456, 1, MC(24, 24, 24));
        return;
    }
    native::draw_ptext("UP/DOWN: SELECT  LEFT/RIGHT: CHANGE  ESC: BACK", -1, 456, 1, MC(24, 24, 24));
}

// Returns 1 once per press of keyboard scancode `sc`, consuming its bit in the key latch.
int key_edge(int sc) {
    const s32 idx = sc >> 3;
    const u8 bit = static_cast<u8>(1u << (sc & 7));
    const P<u8> latch = nm::ptr<u8>(A(S_KEY_LATCH));
    const u8 cur = latch[idx];
    if (cur & bit) { latch[idx] = static_cast<u8>(cur & ~bit); return 1; }
    return 0;
}

// Per-frame operator menu entry. F2 toggles the menu (saving on close); while open it runs
// the menu logic, pushes picture/host changes, draws and flushes the frame. Returns 1 when
// the menu owned this frame. A QA mode steps the picture options on a timer.
int operator_menu_frame_impl(u32 task) {
    if (!g_ready) return 0;
    sync_window_mode_from_host();
    if (key_edge(SC_F4) && !rS32(S_WIZ_PLAYER) && !rS32(S_BIND_ON)) {
        menu_action_impl(ACT_RESET);
        return 0;
    }
    if (key_edge(SC_F2) && !rS32(S_WIZ_PLAYER) && !rS32(S_BIND_ON)) {
        if (rS32(S_OP_OPEN)) menu_action_impl(ACT_SAVE_EXIT);
        else menu_open_impl();
    }
    if (rS32(S_OP_OPEN) && rS32(S_QA_PIC_WALK)) {
        g_pic_walk_t++;
        if (g_pic_walk_t == 240) wS32(S_PIC_SHAPE, 1);
        if (g_pic_walk_t == 480) { wS32(S_MENU_SEL, 4); wS32(S_PIC_CRT, 2); }
        if (g_pic_walk_t == 720) { wS32(S_MENU_SEL, 0); wS32(S_PIC_WINDOW, 1); }
        if (g_pic_walk_t == 960) wS32(S_PIC_WINDOW, 0);
        if (g_pic_walk_t == 1200) { wS32(S_QA_PIC_WALK, 0); picture_send(); menu_action_impl(ACT_SAVE_EXIT); }
    }
    if (rS32(S_OP_OPEN)) {
        menu_tick();
        picture_send();
        wwe13_settings_send();
        host_send();
        if (rS32(S_OP_OPEN)) { menu_draw(); native::draw_menu_frame(); }
        native::draw_flush(task);
        return 1;
    }
    return 0;
}

// ---- RECOMP_IMPORT Export Handlers ----

// Export: receives the mod's table of shared variable addresses and marks this module ready.
void settings_bind_impl(const u32* sp) {
    for (u32 i = 0; i < S_COUNT; i++) g_ptrs[i] = sp[i];
    g_ready = true;
}

// Exports below are thin MIPS-callable wrappers: each binds RDRAM, unpacks its arguments and
// forwards to the matching *_impl function. This one returns the running game mode.
void exp_nm_mode(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); _return<s32>(ctx, nm_mode_impl()); }
// Export: reload the roster switches.
void exp_roster_opts_load(uint8_t* rdram, recomp_context*) { lift_set_rdram(rdram); roster_opts_load_impl(); }
// Export: load all settings from the config store.
void exp_load_settings(uint8_t* rdram, recomp_context*) { lift_set_rdram(rdram); load_settings_impl(); }
// Export: save settings to the config store.
void exp_save_settings(uint8_t* rdram, recomp_context*) { lift_set_rdram(rdram); save_settings_impl(); }
// Export: restore factory settings in memory.
void exp_factory_settings(uint8_t* rdram, recomp_context*) { lift_set_rdram(rdram); factory_settings_impl(); }
// Export: query roster switch arg0; returns 1 if live.
void exp_roster_opt(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); _return<s32>(ctx, arcade_roster_opt_impl(_arg<0, s32>(rdram, ctx))); }
// Export: run the per-frame roster service (arg0 = enabled).
void exp_roster_service(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); arcade_roster_service_impl(_arg<0, s32>(rdram, ctx)); }
// Export: open the operator menu.
void exp_menu_open(uint8_t* rdram, recomp_context*) { lift_set_rdram(rdram); menu_open_impl(); }
// Export: close the operator menu.
void exp_menu_close(uint8_t* rdram, recomp_context*) { lift_set_rdram(rdram); menu_close_impl(); }
// Export: run operator menu action arg0.
void exp_menu_action(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); menu_action_impl(_arg<0, s32>(rdram, ctx)); }
// Export: begin a manual bind for set arg0, row arg1.
void exp_bind_begin(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); bind_begin_impl(_arg<0, s32>(rdram, ctx), _arg<1, s32>(rdram, ctx)); }
// Export: list position of binding row arg0.
void exp_bind_pos(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); _return<s32>(ctx, bind_pos_impl(_arg<0, s32>(rdram, ctx))); }
// Export: per-frame operator menu; arg0 is the graphics task, returns 1 if the menu drew.
void exp_op_menu_frame(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    _return<s32>(ctx, operator_menu_frame_impl(_arg<0, u32>(rdram, ctx)));
}

}  // namespace

namespace native {

// Direct C++ entry points for other native modules; each forwards to the matching *_impl.
void bind_logic_settings_share(const unsigned int* ptrs) { settings_bind_impl(ptrs); }
// Running game mode (REGULAR / ARCADE).
int logic_nm_mode() { return nm_mode_impl(); }
// 1 when running in ARCADE mode.
int logic_nm_arcade() { return nm_arcade_impl(); }
// Whether CPU wrestlers go for eliminations in the Royal Rumble (defaults to on before setup).
int logic_rumble_ai_on() { return g_ready ? rS32(S_RUMBLE_AI) : 1; }
// Whether the SmackDown Mall Shop entry is shown (F2 > GAME SETTINGS > SMACKDOWN MALL SHOP, default OFF).
int logic_shop_enabled() { return g_opt_shop_enabled ? 1 : 0; }
// Story progression monetary rewards & payday screens are disabled independently of the Shop toggle
// (no stock or custom story branch conditions depend on money or story_money).
int logic_story_money_enabled() { return 0; }
// Load all settings.
void logic_load_settings() { load_settings_impl(); }
// Save settings.
void logic_save_settings() { save_settings_impl(); }
// Restore factory settings in memory.
void logic_factory_settings() { factory_settings_impl(); }
// Reload the roster switches.
void logic_roster_opts_load() { roster_opts_load_impl(); }
// Query roster switch `i`.
int logic_arcade_roster_opt(int i) { return arcade_roster_opt_impl(i); }
// Run the per-frame roster service.
void logic_arcade_roster_service(int on) { arcade_roster_service_impl(on); }

// Open the operator menu.
void logic_menu_open() { menu_open_impl(); }
// Whether the F2 operator menu is currently open.
bool logic_menu_is_open() { return g_ready && rS32(S_OP_OPEN) != 0; }
// Close the operator menu.
void logic_menu_close() { menu_close_impl(); }
// Run an operator menu action.
void logic_menu_action(int act) { menu_action_impl(act); }
// Begin a manual bind.
void logic_bind_begin(int dev, int row) { bind_begin_impl(dev, row); }
// List position of a binding row.
int logic_bind_pos(int row) { return bind_pos_impl(row); }
// Per-frame operator menu; returns nonzero when the menu owned the frame.
int logic_operator_menu_frame(uint32_t task) { return operator_menu_frame_impl(task); }
// Whether F2 > GAME SETTINGS > OUTSIDE FOCUS CAMERA is enabled (default ON).
int outside_focus_cam_enabled() { return g_outside_focus_cam ? 1 : 0; }
// Whether F2 > GAME SETTINGS > CAMERA ANGLE is set to HARD CAM (2K) (default CLASSIC = 0).
int hard_cam_enabled() { return g_hard_cam_mode ? 1 : 0; }
// Whether Chyna is allowed in random Royal Rumble draws (default ON).
int logic_rumble_chyna_on() { return g_opt_rumble_chyna ? 1 : 0; }
// Royal Rumble elimination behavior: 0=END MATCH, 1=SPECTATE, 2=NEXT ENTRANT, 3=CONTINUE.
int logic_rumble_elim_mode() { return std::clamp<s32>(g_opt_rumble_elim_mode, 0, 3); }
// Always Special mode: 0 = OFF, 1 = PLAYERS ONLY, 2 = ALL WRESTLERS.
int logic_always_special_mode() { return std::clamp<s32>(g_opt_always_special, 0, 2); }

uint32_t comm_resolve_booth_for_arena(int arena_choice, const char* arena_tag) {
    (void)arena_tag;
    // 1. Per-arena JSON override (arena.json["commentators"] for folder arenas, or arenas/commentary_arenas.json for stock/all)
    const int32_t jm = ::arcade_choice_json_comm_mask_native(arena_choice);
    if (jm >= 0) return static_cast<uint32_t>(jm) & 0x1Fu;
    // 2. Authentic per-arena default booth:
    //      No Mercy / WM2000 / WWE '13 Attitude / Custom -> JR & King (0x03)
    //      WCW Revenge / WWE '12 WCW                     -> Tony Schiavone & Bobby Heenan (0x18)
    //      WWE '12 & WWE '13 Modern                      -> Michael Cole & Jerry Lawler (0x06)
    //      World Tour / VPW64 / VPW2                     -> None (0x00)
    const uint32_t def_m = ::arcade_choice_default_comm_mask_native(arena_choice);
    const int cat = ::arcade_choice_game_native(arena_choice);
    if (cat == 8) return 0x03u; // Custom arenas always default to JR & King unless edited in arena.json
    if (def_m == 0x03u) return comm_pack_mask(g_comm_def); // Honor DEFAULT COMMENTATORS for JR & King arenas
    return def_m;
}
// True when Always Special applies to the wrestler record at `wrestler_addr`.
bool logic_always_special_applies(uint32_t wrestler_addr) {
    const int mode = logic_always_special_mode();
    if (mode == 0 || wrestler_addr == 0u) return false;
    const nm::view::WrestlerView w(wrestler_addr);
    const u16 cf = w.control_flags();
    if ((cf & nm::consts::WrestlerFlags::ControlFlags::kManager) != 0u) return false;
    if ((cf & nm::consts::WrestlerFlags::ControlFlags::kInPlay) == 0u) return false;
    if ((w.match_flags() & nm::consts::WrestlerFlags::SlotMatchFlags::kEliminated) != 0u) return false;
    if (mode == 1) {
        const s32 slot = static_cast<s32>(w.slot());
        if (slot < 0 || slot >= nm::consts::Slots::kMaxWideSlots) return false;
        if (nm::ptr<s32>(nm::addr::match_slot_controllers)[slot] <= 0) return false;
    }
    return true;
}

}  // namespace native

// Registers every settings / roster / operator-menu export with the recomp runtime.
void arcade_logic_settings_register_exports() {
    recomp::overlays::register_base_export("recomp_arcade_logic_nm_mode", exp_nm_mode);
    recomp::overlays::register_base_export("recomp_arcade_logic_roster_opts_load", exp_roster_opts_load);
    recomp::overlays::register_base_export("recomp_arcade_logic_load_settings", exp_load_settings);
    recomp::overlays::register_base_export("recomp_arcade_logic_save_settings", exp_save_settings);
    recomp::overlays::register_base_export("recomp_arcade_logic_factory_settings", exp_factory_settings);
    recomp::overlays::register_base_export("recomp_arcade_logic_roster_opt", exp_roster_opt);
    recomp::overlays::register_base_export("recomp_arcade_logic_roster_service", exp_roster_service);
    recomp::overlays::register_base_export("recomp_arcade_logic_menu_open", exp_menu_open);
    recomp::overlays::register_base_export("recomp_arcade_logic_menu_close", exp_menu_close);
    recomp::overlays::register_base_export("recomp_arcade_logic_menu_action", exp_menu_action);
    recomp::overlays::register_base_export("recomp_arcade_logic_bind_begin", exp_bind_begin);
    recomp::overlays::register_base_export("recomp_arcade_logic_bind_pos", exp_bind_pos);
    recomp::overlays::register_base_export("recomp_arcade_logic_op_menu_frame", exp_op_menu_frame);
}
