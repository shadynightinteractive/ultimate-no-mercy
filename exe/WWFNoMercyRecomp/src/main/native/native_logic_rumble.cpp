// native_logic_rumble.cpp -- native Royal Rumble manager, random draw engine, and NUMBER page extensions
// migrated from mod/src/logic.c:
//   - rng, flight_event, label_text_draw / label_text_render
//   - rr_same_man, rr_random_superstar, arcade_rr_offer, rr_draw_field_from / rr_draw_field
//   - arcade_draw_lumberjacks, arcade_picked_lumberjacks, arcade_not_a_wrestler
//   - rm_rumble_field_say, rt_qa_field
//   - arcade_rules_preset_done, rr_configure, rr_open
//   - arcade_menu_action_done, arcade_number_setup, number_page_defs, np_captions_make/lend,
//     arcade_number_setup_done, arcade_row_update/done, number_page_frame, arcade_number_confirm_done
//   - gm_fill_ring, gm_start, arcade_rr_finalize_pre, arcade_rr_finalize_post, arcade_rr_match_setup
//   - rr_leave, rr_return, full_power, rr_back_in, rr_walk_in_step, rr_players_in/out_step,
//     arcade_rr_co_call, arcade_rr_frame, rumble_capture
//
// How the pieces fit together:
//   - Draw engine: every selectable wrestler is "offered" to a pool, the pool is shuffled
//     and the Rumble field (or a set of lumberjacks) is dealt from it.
//   - NUMBER page: the stock entrant-count page is extended with extra value rows (ring
//     size, entry interval, starting four) and rendered caption textures.
//   - Finalize / match set-up: turn the picks and drawn field into match slots.
//   - Live runtime: each frame calls in the next entrant when the timer is due, removes
//     eliminated wrestlers from the ring-side and handles a human player re-entering.
// Most state lives in mod memory; LogicRumbleShare holds the addresses of those variables.
#include "native_logic_rumble.h"
#include "native_direct_call.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_globals.h"
#include "nm_log.h"
#include "nm_views.h"
#include "native_logic_menus.h"
#include "native_logic_settings.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif
#include <cstdio>

void arcade_wrestlers_prefetch_match(const uint16_t* up_ids, const int8_t* up_costumes, size_t up_n,
                                     const uint16_t* pin_ids, size_t pin_n);
bool arcade_wrestlers_is_meta_ready(uint16_t id);
namespace native {
void roster_preseat_id(u16 id);
}
#include <cstdlib>
#include <cstring>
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
#include "native_roster.h"
#include "native_slots.h"
#include "native_variants.h"

// Arena choice helpers implemented elsewhere in the executable.
int32_t arcade_choice_count_native();
int32_t arcade_choice_venue_native(int32_t a);
bool arcade_arenas_no_stage();

namespace native {
void arena_choose_direct(int32_t a);
s32 rumble_next_entrant_from_clock(s32 slot);
}  // namespace native

extern "C" {
void func_800EC484(uint8_t* rdram, recomp_context* ctx);  // retarget
void func_80117438(uint8_t* rdram, recomp_context* ctx);  // decide_match_outcome
void func_80136784(uint8_t* rdram, recomp_context* ctx);  // set_up_match_from_picks
void func_80136CC8(uint8_t* rdram, recomp_context* ctx);  // build_match_records
}

namespace {

static_assert(nm::view::WrestlerView::kStride == nm::consts::RecordSize::kWrestler,
              "WrestlerView stride must match RecordSize::kWrestler");
static_assert(nm::view::MenuRowView::kStride == nm::consts::RecordSize::kMenuRow,
              "MenuRowView stride must match RecordSize::kMenuRow");

// Limits: match slots, stock roster rows, entrants remembered across a rebuild, and
// wrestlers kept out of a redraw.
constexpr int NM_SLOTS_CAP = nm::consts::Slots::kMaxWideSlots;
constexpr int ROSTER_N     = 24;
constexpr int RR_MAX       = 48;
constexpr int RR_KEEP_MAX  = NM_SLOTS_CAP;

// Values of mod-side state variables: arcade mode, story game mode, the Rumble special
// match kind, and the Rumble state machine (off -> select -> start -> live).
constexpr int MODE_ARCADE = 1;
constexpr int GM_STORY    = 1;
constexpr int SP_RUMBLE   = 2;
constexpr int RR_OFF      = 0;
constexpr int RR_SELECT   = 1;
constexpr int RR_START    = 2;
constexpr int RR_LIVE     = 3;

// Menu screen numbers used here.
constexpr int SCR_NUMBER       = static_cast<int>(nm::consts::MenuScreenId::kNumber);
constexpr int SCR_CHAMPIONSHIP = 22;
constexpr int SCR_SELECT       = 26;
constexpr int SCR_MATCH        = static_cast<int>(nm::consts::MenuScreenId::kEntrance);

// Overlay signature, menu table strides, and select-pick record size.
constexpr u32 SIG_TITLE       = 0x27BDFFB8u;
constexpr u32 NM_SEL_REC_SIZE = 12u;
constexpr u32 NM_MENU_STRIDE  = 0x138u;

// Flight recorder: a ring buffer of 64 debug events and two of its event codes.
constexpr u32 FLIGHT_EVENTS = 64u;
constexpr u32 FL_BACK_IN    = 4u;
constexpr u32 FL_MATCH_OVER = 6u;

// Select-page record size, the "never draw from this page" flag, and Rumble menu constants.
constexpr u32 SEL_PAGE_SIZE      = 0x38u;
constexpr u8  PAGE_NO_RANDOM     = 0x01u;
constexpr int CHAMP_FREE_ROW     = 7;
constexpr s32 ACT_ROYAL_RUMBLE   = 0x0404;
constexpr s32 ACT_RUMBLE_MP      = 0x0404;
constexpr u32 SEL_FLAGS_RUMBLE   = nm::consts::MatchType::kMultiPlayLabel8522 | nm::consts::MatchType::kRoyalRumble;
constexpr s8  CONTEXT_RUMBLE     = static_cast<s8>(nm::consts::MenuContext::kMultiPlay);
constexpr s8  CTX_ONE_PICK       = static_cast<s8>(nm::consts::MenuContext::kContext7);
constexpr u8  ARENA_ROYAL_RUMBLE = 6;
// Countdown before the first entrant call, and how long a returning player is
// walked in under CPU control (12 seconds at 60 frames a second).
constexpr int RR_COUNTDOWN   = 10;
constexpr int WALK_IN_FRAMES = 60 * 12;

// Eliminated wrestler ramp walk-out and 5% frustrated revenge return (mirrors Survivor Series exit flow).
constexpr int   RR_EXIT_NONE      = 0;
constexpr int   RR_EXIT_DOWN      = 1;  // falling / lying (state 49) / stumbling up naturally
constexpr int   RR_EXIT_WALK      = 2;  // on feet outside; walking around ring and up the ramp
constexpr int   RR_EXIT_REV_ENTER = 3;  // frustrated (5%): got SPECIAL, climbing back into the ring
constexpr int   RR_EXIT_REV_FIGHT = 4;  // back in the ring: hunting eliminator with SPECIAL (60-120s)
constexpr int   RR_EXIT_REV_LEAVE = 5;  // hit finisher or time up: finish damage/recovery, leave ring -> walk out
constexpr s32   RR_P_WAIT         = 55; // ai_plan_55_wait_for_target
constexpr s32   RR_P_WALK         = 60; // ai_plan_60_walk_back_along_apron
constexpr s32   RR_ST_LEAVE_RING  = 150; // ama_wrestler_state_150_walk_to_ropes_to_leave
constexpr float RR_AISLE_Z        = 620.0f;
constexpr float RR_BACK_Z         = 1150.0f;
constexpr float RR_NOSTAGE_Z      = 560.0f;
constexpr float RR_RECYCLE_Z      = 980.0f; // far up the ramp, out of ring camera view
constexpr float RR_SIDE_ALONG     = 170.0f; // stay clear of ring corner posts when sliding back in
constexpr float RR_APRON_DIST     = 340.0f; // ringside distance at which C-Down slides under ropes
constexpr s32   RR_EXIT_MAX_S     = 28;     // safety cap in match seconds for ramp walk-out
constexpr s32   RR_REV_ENTER_MAX_S = 22;    // max seconds to climb back in before giving up
constexpr s32   RR_REV_MIN_S      = 60;     // minimum revenge brawl duration (1 minute)
constexpr s32   RR_REV_MAX_S      = 120;    // maximum revenge brawl duration (2 minutes)
constexpr s32   RR_REV_LEAVE_MAX_S = 35;    // safety cap for leaving the ring after revenge ends
constexpr u32   RR_REVENGE_PCT    = 5u;     // 5% chance to get frustrated and return with SPECIAL

int   g_rr_exit[NM_SLOTS_CAP]{};
s32   g_rr_exit_start_s[NM_SLOTS_CAP]{};
s32   g_rr_exit_walk_s[NM_SLOTS_CAP]{};
s32   g_rr_exit_stall[NM_SLOTS_CAP]{};
float g_rr_exit_last_x[NM_SLOTS_CAP]{};
float g_rr_exit_last_z[NM_SLOTS_CAP]{};
s32   g_rr_elim_by[NM_SLOTS_CAP]{};
u8    g_rr_rev_rolled[NM_SLOTS_CAP]{};
u8    g_rr_rev_hit_special[NM_SLOTS_CAP]{};
s32   g_rr_rev_enter_s[NM_SLOTS_CAP]{};
s32   g_rr_rev_deadline_s[NM_SLOTS_CAP]{};
s32   g_rr_rev_leave_s[NM_SLOTS_CAP]{};
u32   g_rr_rev_ticks[NM_SLOTS_CAP]{};
u16   g_rr_rev_hold[NM_SLOTS_CAP]{};

inline float rr_absf(float v) { return v < 0.0f ? -v : v; }

inline float rr_sqrtf(float v) {
    if (v <= 0.0f) return 0.0f;
    float x = v > 1.0f ? v : 1.0f;
    for (int i = 0; i < 16; i++) x = 0.5f * (x + v / x);
    return x;
}

inline u16 rr_exit_dpad_to(float dx, float dz) {
    const float ax = rr_absf(dx), az = rr_absf(dz);
    u16 b = 0u;
    if (az > ax * 0.414f) b |= (dz > 0.0f) ? 0x0800u : 0x0400u;
    if (ax > az * 0.414f) b |= (dx > 0.0f) ? 0x0100u : 0x0200u;
    return b;
}

inline bool rr_is_revenge_state(int st) {
    return st == RR_EXIT_REV_ENTER || st == RR_EXIT_REV_FIGHT || st == RR_EXIT_REV_LEAVE;
}

inline void rr_exit_reset(int s) {
    if (s < 0 || s >= NM_SLOTS_CAP) return;
    g_rr_exit[s] = RR_EXIT_NONE;
    g_rr_exit_start_s[s] = 0;
    g_rr_exit_walk_s[s] = -1;
    g_rr_exit_stall[s] = 0;
    g_rr_exit_last_x[s] = 0.0f;
    g_rr_exit_last_z[s] = 0.0f;
    g_rr_elim_by[s] = -1;
    g_rr_rev_rolled[s] = 0u;
    g_rr_rev_hit_special[s] = 0u;
    g_rr_rev_enter_s[s] = 0;
    g_rr_rev_deadline_s[s] = 0;
    g_rr_rev_leave_s[s] = 0;
    g_rr_rev_ticks[s] = 0u;
    g_rr_rev_hold[s] = 0u;
}

inline void rr_exit_reset_all() {
    for (int s = 0; s < NM_SLOTS_CAP; s++) rr_exit_reset(s);
}

inline bool rr_exit_qa_enabled() {
    static const bool s_qa = (std::getenv("WCW_QA_STATE") != nullptr);
    return s_qa;
}

inline u32 rr_revenge_chance_pct() {
    if (rr_exit_qa_enabled()) {
        if (const char* env = std::getenv("WCW_QA_RR_REVENGE_PCT")) {
            const int v = std::atoi(env);
            if (v >= 0 && v <= 100) return static_cast<u32>(v);
        }
    }
    return RR_REVENGE_PCT;
}

inline void rr_revenge_arm_special(nm::view::WrestlerView w, bool initial_burst) {
    w.spirit() = 100;
    w.meter_flags() = static_cast<u8>((static_cast<u8>(w.meter_flags()) & ~7u) | 4u);
    w.special_timer() = 0x258u;
    if (initial_burst && static_cast<s16>(w.stamina()) < 150) {
        w.stamina() = 150;
    }
}

inline void rr_revenge_clear_special(nm::view::WrestlerView w) {
    w.meter_flags() = static_cast<u8>(static_cast<u8>(w.meter_flags()) & ~6u);
    if (static_cast<s16>(w.spirit()) > 50) w.spirit() = 50;
    w.special_timer() = 0x78u;
}

// Rows on the rules page that the preset touches.
constexpr int RULE_ROW_COUNT_OUT  = 2;
constexpr int RULE_ROW_PIN        = 3;
constexpr int RULE_ROW_SUBMISSION = 4;
constexpr int RULE_ROW_ROPE_BREAK = 6;

// NUMBER page layout: value limits, row counts, row-definition size, caption label
// and sprite file numbers, and caption offsets relative to their value row.
constexpr int NUMBER_MIN        = 2;
constexpr int NUMBER_MAX        = 40;
constexpr int NP_ROWS           = 9;
constexpr int NP_PAIRS          = 8;
constexpr int NP_CAP_NUM_ROW    = 8;
constexpr u32 NP_DEF            = 0x16u;
constexpr u16 NP_CAP_LABEL0     = 0x8528u;
constexpr u32 FILE_STORY_LABEL0 = 0x4E00u;
constexpr u32 STORY_LABELS_N    = 32u;
constexpr u32 FILE_NP_CAP0      = FILE_STORY_LABEL0 + STORY_LABELS_N;
constexpr u32 FILE_NP_CAP_NUM   = FILE_NP_CAP0 + 6u;
constexpr u32 STORY_TEXT_STYLE  = 0x8001u; // 22px proportional menu font (0x4477), no 6-pass heavy halo
constexpr int NP_CAP_DY_TEXT    = 13;
constexpr int NP_CAP_DY_PIC     = -30;

// Rules-page choices applied for a Rumble; position, label, min and max of the four
// NUMBER page values; caption texts; roster class names for QA logs; QA wrestler list.
constexpr u8 rr_rules_rumble[12] = { 0x0D, 0x05, 0x00, 0x01, 0x01, 0x01, 0x01, 0x01, 0x00, 0x00, 0x00, 0x00 };
constexpr s16 np_xy[4][2]        = { { -76, -4 }, { 76, -4 }, { -76, 56 }, { 76, 56 } };
constexpr u16 np_label[4]        = { 0x0800, 0x0800, 0x0850, 0x0822 };
constexpr s8  np_min[4]          = { NUMBER_MIN, 4, 2, 0 };
constexpr s8  np_max[4]          = { NUMBER_MAX, NM_SLOTS_CAP, 19, 1 };
constexpr const char* const np_caption[4] = { "In the Ring at Once", "Entry Time (sec)", "Starts With", "Number of Superstars" };
constexpr const char* const rt_class_names[] = { "none", "wrestler", "woman", "valet", "manager", "announcer", "referee", "official", "authority" };
constexpr u16 qa_ports[] = {
    0x030B, 0x060E, 0x060B, 0x0509, 0x050A, 0x030C, 0x030D, 0x030E, 0x060C,
    0x030F, 0x0409, 0x060A, 0x0408, 0x0309, 0x030A, 0x000A, 0x060D, 0x0105, 0x0106, 0x0107
};
constexpr int QA_PORTS_N = static_cast<int>(sizeof(qa_ports) / sizeof(qa_ports[0]));

// True when `a` is a plausible pointer into game RAM.
inline bool is_mod_ptr(u32 a) { return a >= nm::consts::Memory::kRdramMin && a < nm::consts::Memory::kReadableEnd; }
inline bool game_ptr(u32 a) { return a >= nm::consts::Memory::kRdramMin && a < nm::consts::Memory::kReadableEnd; }
// Typed view of the wrestler record for match slot `s`.
inline nm::view::WrestlerView wrestler(int s) { return nm::view::WrestlerView(nm::addr::wrestler_records)[s]; }
// Typed view of the menu screen record for a screen.
inline nm::view::MenuScreenView menu_screen(int screen) {
    return nm::view::MenuScreenView(nm::addr::menu_records + static_cast<u32>(screen) * NM_MENU_STRIDE);
}
// Typed view of a screen's {row definitions, row count} entry.
inline nm::view::PageEntryView page_entry(int s) {
    return nm::view::PageEntryView(nm::addr::menu_screen_row_definitions + 8u * static_cast<u32>(s));
}
// Typed view of the picture-table entry for a row label (low byte indexes the table).
inline nm::view::U16PairView label_entry(u16 l) {
    return nm::view::U16PairView(nm::addr::menu_row_picture_table + 4u * (static_cast<u32>(l) & 0xFFu));
}
// Address of select pick record `i`.
inline u32 select_pick_addr(u32 i) { return nm::addr::select_picks + i * NM_SEL_REC_SIZE; }
// True while the menu overlay code is loaded (checked by its first instruction word).
inline int title_loaded() { return static_cast<u32>(nm::ref<u32>(nm::addr::title_screen_sig_addr)) == SIG_TITLE ? 1 : 0; }
// True while the menus are loaded and the front end is in menu mode.
inline int in_menus() { return title_loaded() && static_cast<s32>(nm::front_end_mode()) == 0 ? 1 : 0; }
// Number of match slots in this match (falls back to 4 if the stored count is out of range).
inline int nm_slots() {
    const int n = static_cast<u8>(nm::hud_player_count());
    return (n < 1 || n > NM_SLOTS_CAP) ? nm::consts::Slots::kStockSlotCount : n;
}

// Addresses of mod-side variables, in the order the mod passes them (index in the
// trailing comment).
struct LogicRumbleShare {
    u32 rng_state_addr;          // 0
    u32 frame_no_addr;           // 1
    u32 flight_n_addr;           // 2
    u32 rr_mode_addr;            // 3
    u32 rr_called_addr;          // 4
    u32 rr_due_addr;             // 5
    u32 rr_last_call_addr;       // 6
    u32 rr_model_addr;           // 7
    u32 rr_rebuild_addr;         // 8
    u32 rr_rest_addr;            // 9
    u32 rr_rest_a_addr;          // 10
    u32 rr_rest_b_addr;          // 11
    u32 rr_rest_n_addr;          // 12
    u32 rr_kept_addr;            // 13
    u32 rr_next_cap_addr;        // 14
    u32 rr_num_offset_addr;      // 15
    u32 rr_time0_addr;           // 16
    u32 rr_player_out_addr;      // 17
    u32 reg_cont_addr;           // 18
    u32 rr_players_over_addr;    // 19
    u32 rr_reelim_slot_addr;     // 20
    u32 rr_reelim_time_addr;     // 21
    u32 rr_restore_due_addr;     // 22
    u32 rr_walk_in_addr;         // 23
    u32 rr_walk_slot_addr;       // 24
    u32 rr_walk_rule_addr;       // 25
    u32 rr_back_slot_addr;       // 26
    u32 dbg_rr_interval_addr;    // 27
    u32 dbg_back_in_addr;        // 28
    u32 gm_on_addr;              // 29
    u32 gm_live_addr;            // 30
    u32 gm_size_addr;            // 31
    u32 gm_ring_addr;            // 32
    u32 gm_interval_addr;        // 33
    u32 gm_start4_addr;          // 34
    u32 gm_page_index_addr;      // 35
    u32 rumble_size_addr;        // 36
    u32 rumble_interval_addr;    // 37
    u32 rumble_ring_addr;        // 38
    u32 rumble_start4_addr;      // 39
    u32 rumble_no_women_addr;    // 40
    u32 rules_preset_on_addr;    // 41
    u32 rr_cont_on_addr;         // 42
    u32 mode_running_addr;       // 43
    u32 active_addr;             // 44
    u32 game_mode_addr;          // 45
    u32 sp_kind_addr;            // 46
    u32 sp_pick_addr;            // 47
    u32 sp_costume_addr;         // 48
    u32 match_lost_addr;         // 49
    u32 sp_caught_addr;          // 50
    u32 qa_on_addr;              // 51
    u32 qa_arena_addr;           // 52
    u32 qa_rr_first_addr;        // 53
    u32 qa_rr_folders_addr;      // 54
    u32 qa_rr_ports_addr;        // 55
    u32 qa_rr_ring_addr;         // 56
    u32 qa_rr_ring_first_addr;   // 57
    u32 qa_done_addr;            // 58
    u32 roster_pages_tab_addr;   // 59
    u32 roster_pages_n_addr;     // 60
    u32 roster_pages_flags_addr; // 61
    u32 roster_id_addr;          // 62
    u32 number_by_one_addr;      // 63
    u32 np_rows_on_addr;         // 64
    u32 np_rows_up_addr;         // 65
    u32 np_defs_addr;            // 66
    u32 np_cap_tex_addr;         // 67
    u32 label_custom_story_addr; // 68
    u32 dbg_number_setups_addr;  // 69
    u32 dbg_story_tex_addr;      // 70
    u32 fn_menu_change;          // 71
    u32 scratch_addr;            // 72
};

LogicRumbleShare g_sh{};
bool g_sh_ready = false;
nm::RemovalLog g_log;

// Log helpers: append text, a number or a wrestler's name, then flush the line.
inline void removal_s(const char* s) { g_log.s(s); }
inline void removal_num(s32 v) { g_log.num(v); }
inline void removal_who(u32 id) { g_log.who(id); }
inline void removal_say() { g_log.say(); }

// Internal host-only state for NUMBER page & random draw pool:
u16 g_rr_pool[128]{};
u16 g_rr_pool_keep[RR_KEEP_MAX]{};
int g_rr_pool_n = 0;
int g_rr_pool_past = 0;
int g_rr_from = 0;
int g_lj_drawing = 0;

int g_np_page_index_was[4]{};
u8  g_np_cap_ok[4]{};
u16 g_np_lend_was[4][2]{};
int g_np_row1_hidden = 0;
int g_np_cap_num_teams = 0;
int g_np_lent = 0;
u32 g_row_update_at = 0u;
u32 g_np_cap_update_at = 0u;
int g_np_cap_update_widget = 0;
int g_rt_qa_done = 0;

// Reads an unsigned/bool/number setting from the mod's configuration, with a fallback.
u32 logic_config_u32(const char* key, u32 fallback) {
    const recomp::config::ConfigValueVariant v = recomp::mods::get_mod_config_value("nomercy_arcade", key);
    if (const auto* u = std::get_if<uint32_t>(&v)) return *u;
    if (const auto* d = std::get_if<double>(&v)) return static_cast<u32>(static_cast<s32>(*d));
    if (const auto* b = std::get_if<bool>(&v)) return *b ? 1u : 0u;
    return fallback;
}

// True while the mod's arcade mode is running.
inline int nm_arcade() {
    if (!g_sh_ready) return 0;
    return static_cast<s32>(nm::ref<s32>(g_sh.mode_running_addr)) == MODE_ARCADE ? 1 : 0;
}

// True if either of the mod's two "active" words is non-zero.
inline int active_any() {
    if (!g_sh_ready) return 0;
    return (static_cast<s32>(nm::ref<s32>(g_sh.active_addr)) != 0 ||
            static_cast<s32>(nm::ref<s32>(g_sh.active_addr + 4u)) != 0) ? 1 : 0;
}

// QA override for how many wrestlers are in the ring at once (0 = no override). A
// separate first-run value is used until the QA run is marked done.
inline int qa_ring() {
    if (!g_sh_ready) return 0;
    const int done = static_cast<s32>(nm::ref<s32>(g_sh.qa_done_addr));
    const int first = static_cast<s32>(nm::ref<s32>(g_sh.qa_rr_ring_first_addr));
    const int n = (done == 0 && first != 0) ? first : static_cast<s32>(nm::ref<s32>(g_sh.qa_rr_ring_addr));
    return (n >= 4 && n <= NM_SLOTS_CAP) ? n : 0;
}

// Seconds between entrant calls: debug override, else the menu Rumble's or the
// configured interval.
inline int rr_interval() {
    const int dbg = static_cast<s32>(nm::ref<s32>(g_sh.dbg_rr_interval_addr));
    if (dbg > 0) return dbg;
    return static_cast<s32>(nm::ref<s32>(g_sh.gm_live_addr)) != 0
        ? static_cast<s32>(nm::ref<s32>(g_sh.gm_interval_addr))
        : static_cast<s32>(nm::ref<s32>(g_sh.rumble_interval_addr));
}

// Match clock in seconds.
inline s32 rr_clock() {
    return static_cast<s32>(nm::match_minutes()) * 60 + static_cast<s32>(nm::match_seconds());
}

// True while a Rumble managed here is actually in progress in a match.
inline int rr_live() {
    if (!g_sh_ready) return 0;
    return static_cast<s32>(nm::ref<s32>(g_sh.rr_mode_addr)) == RR_LIVE &&
           static_cast<s32>(nm::front_end_mode()) == -2 &&
           (static_cast<u32>(static_cast<s32>(nm::match_flags())) & nm::consts::MatchFlags::kEntrantRotation) != 0u;
}

// Slot has no model in the arena right now (superstar id is 0xFFFF / -1).
inline int rr_absent(int s) {
    return static_cast<u16>(wrestler(s).superstar()) == nm::consts::Slots::kEmptySuperstar ? 1 : 0;
}
// Slot is CPU controlled (no controller assigned).
inline int rr_cpu(int s) {
    return static_cast<s32>(nm::ptr<s32>(nm::addr::match_slot_controllers)[s]) == 0 ? 1 : 0;
}

// Slot is present but out of the match: not active, flagged eliminated, not walking in.
inline int rr_out(int s) {
    const nm::view::WrestlerView w = wrestler(s);
    return !rr_absent(s) &&
           !(static_cast<u8>(w.control_flags()) & nm::consts::WrestlerFlags::ControlFlags::kInPlay) &&
           (static_cast<u16>(w.match_flags()) & nm::consts::WrestlerFlags::SlotMatchFlags::kEliminated) &&
           !(static_cast<u8>(w.run_in_bits()) & nm::consts::WrestlerFlags::RunInBits::kReplacementQueued);
}
// An eliminated CPU slot (free to be reused for the next entrant).
inline int rr_out_cpu(int s) { return rr_out(s) && rr_cpu(s); }
// Slot is present, active and not eliminated.
inline int rr_in(int s) {
    const nm::view::WrestlerView w = wrestler(s);
    return !rr_absent(s) &&
           (static_cast<u8>(w.control_flags()) & nm::consts::WrestlerFlags::ControlFlags::kInPlay) &&
           !(static_cast<u16>(w.match_flags()) & nm::consts::WrestlerFlags::SlotMatchFlags::kEliminated);
}

// First slot that is present and controlled by a human player (-1 if none).
inline int rr_player_slot() {
    for (int s = 0, slots = nm_slots(); s < slots; s++) {
        if (!rr_absent(s) && !rr_cpu(s)) return s;
    }
    return nm::consts::Slots::kNoSlot;
}

// True if a human player in this slot may still continue (so the slot must not be
// recycled): in arcade story Rumbles while a credit is active, otherwise while the
// slot's continue counter is non-negative.
inline int rr_cont_held(int s) {
    if (!g_sh_ready || !static_cast<s32>(nm::ref<s32>(g_sh.rr_cont_on_addr)) || rr_absent(s) || rr_cpu(s)) return 0;
    if (nm_arcade()) {
        return active_any() &&
               static_cast<s32>(nm::ref<s32>(g_sh.game_mode_addr)) == GM_STORY &&
               static_cast<s32>(nm::ref<s32>(g_sh.sp_kind_addr)) == SP_RUMBLE;
    }
    return s < NM_SLOTS_CAP && static_cast<s32>(nm::ptr<s32>(g_sh.reg_cont_addr)[s]) >= 0;
}

// True if the wrestler ID is in the QA list.
inline int qa_is_port(u16 id) {
    for (int i = 0; i < QA_PORTS_N; i++) if (qa_ports[i] == id) return 1;
    return 0;
}

// ---- RNG & Flight Events ----

// The mod's random generator: a linear congruential step stirred with the frame
// number, the video interrupt count and the game's own random value. Returns the
// upper 24 bits.
u32 rng_impl() {
    if (!g_sh_ready) return 0u;
    const u32 st = static_cast<u32>(nm::ref<u32>(g_sh.rng_state_addr));
    const u32 fn = static_cast<u32>(nm::ref<u32>(g_sh.frame_no_addr));
    const u32 next = st * 1103515245u + 12345u + fn +
                     static_cast<u32>(static_cast<s32>(nm::vi_count())) * 2654435761u +
                     static_cast<u32>(nm::game_random());
    nm::ref<u32>(g_sh.rng_state_addr) = next;
    return next >> 8;
}

// Appends {frame, code, a, b} to the flight recorder ring buffer.
void flight_event_impl(u32 code, u32 a, u32 b) {
    if (!g_sh_ready) return;
    const u32 n = static_cast<u32>(nm::ref<u32>(g_sh.flight_n_addr));
    const P<u32> e = nm::ptr<u32>(nm::addr::flight + 0x80u + (n % FLIGHT_EVENTS) * 16u);
    e[0] = static_cast<u32>(nm::ref<u32>(g_sh.frame_no_addr));
    e[1] = code;
    e[2] = a;
    e[3] = b;
    const u32 next = n + 1u;
    nm::ref<u32>(g_sh.flight_n_addr) = next;
    nm::ref<u32>(nm::addr::flight + 0x7Cu) = next;
}

// ---- Label Text Rasterizer ----

// Reads one 4-bit pixel from an I4 texture.
inline int i4_at(u32 tx, int stride, int x, int y) {
    const u8 b = nm::ref<u8>(tx + static_cast<u32>(y * (stride / 2) + x / 2));
    return (x & 1) ? (b & 15) : (b >> 4);
}

// Shared stock-matching 128x32 CI4 label rasterizer (QA-10 / QA-11 / QA-16):
// Renders from 22px proportional menu font (STORY_TEXT_STYLE = 0x8001, zero pre-halo),
// crops to exact glyph ink bounds, area-box resamples smoothly to stock 19px ink height
// (y=6..24, max width 116px) with authentic anti-aliased palette shades 2..15, and adds
// a single crisp 1px 8-connected outline (index 1).
bool label_text_rasterize_i4(u32 r, u8 (&g)[32][128]) {
    std::memset(g, 0, sizeof(g));
    const nm::view::TextTextureView tex(r);
    const u32 tx = static_cast<u32>(tex.picture_u());
    const int stride = static_cast<u16>(tex.pitch_u());
    const int h      = static_cast<u16>(tex.height_u());
    const int w      = static_cast<u16>(static_cast<s16>(tex.width()));
    if (!game_ptr(tx) || w <= 0 || h <= 0 || stride < w) return false;

    int x0 = w, x1 = -1, y0 = h, y1 = -1;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            if (i4_at(tx, stride, x, y) > 0) {
                if (x < x0) x0 = x;
                if (x > x1) x1 = x;
                if (y < y0) y0 = y;
                if (y > y1) y1 = y;
            }
        }
    }
    if (x1 < x0 || y1 < y0) return false;

    const int sw = x1 - x0 + 1;
    const int sh = y1 - y0 + 1;
    // Stock menu labels have ink height ~18-19px centered in 32px (y=6..24), max width 116px.
    const int fh = (sh > 19) ? 19 : sh;
    int fw = (sw * fh + sh / 2) / sh;
    if (fw < 1) fw = 1;
    if (fw > 116) fw = 116;
    const int ox = (128 - fw) / 2;
    const int oy = (32 - fh) / 2;

    // Area-box resampling matching stock ROM anti-aliasing (mirrors arcade_firstrun_labels.cpp).
    for (int y = 0; y < fh; y++) {
        const float sy0 = static_cast<float>(y) * static_cast<float>(sh) / static_cast<float>(fh);
        const float sy1 = static_cast<float>(y + 1) * static_cast<float>(sh) / static_cast<float>(fh);
        const int iy0 = std::max(0, static_cast<int>(std::floor(sy0)));
        const int iy1 = std::min(sh - 1, static_cast<int>(std::ceil(sy1)) - 1);
        for (int x = 0; x < fw; x++) {
            const float sx0 = static_cast<float>(x) * static_cast<float>(sw) / static_cast<float>(fw);
            const float sx1 = static_cast<float>(x + 1) * static_cast<float>(sw) / static_cast<float>(fw);
            const int ix0 = std::max(0, static_cast<int>(std::floor(sx0)));
            const int ix1 = std::min(sw - 1, static_cast<int>(std::ceil(sx1)) - 1);
            float sum = 0.0f;
            float area = 0.0f;
            for (int sy = iy0; sy <= iy1; ++sy) {
                const float wy = std::min(sy1, static_cast<float>(sy + 1)) - std::max(sy0, static_cast<float>(sy));
                if (wy <= 0.0f) continue;
                for (int sx = ix0; sx <= ix1; ++sx) {
                    const float wx = std::min(sx1, static_cast<float>(sx + 1)) - std::max(sx0, static_cast<float>(sx));
                    if (wx <= 0.0f) continue;
                    const float wt = wx * wy;
                    sum += static_cast<float>(i4_at(tx, stride, x0 + sx, y0 + sy)) * wt;
                    area += wt;
                }
            }
            const float avg = (area > 0.0f) ? (sum / area) : 0.0f;
            const float cov = avg / 15.0f;
            if (cov >= 0.16f) {
                int shade = 2 + static_cast<int>(std::lround(((cov - 0.16f) / 0.84f) * 13.0f));
                if (shade < 2) shade = 2;
                if (shade > 15) shade = 15;
                g[oy + y][ox + x] = static_cast<u8>(shade);
            }
        }
    }

    // Single crisp 1px 8-connected outline (palette index 1) around glyph ink.
    for (int y = 0; y < 32; y++) {
        for (int x = 0; x < 128; x++) {
            if (g[y][x]) continue;
            bool has_near = false;
            for (int dy = -1; dy <= 1 && !has_near; dy++) {
                for (int dx = -1; dx <= 1; dx++) {
                    const int yy = y + dy, xx = x + dx;
                    if (yy >= 0 && yy < 32 && xx >= 0 && xx < 128 && g[yy][xx] >= 2) {
                        has_near = true;
                        break;
                    }
                }
            }
            if (has_near) g[y][x] = 1u;
        }
    }
    return true;
}

// Copies the text of a game-rendered text texture into a 128x32 4-bit label picture
// at dst+48 using stock No Mercy typography proportions and a crisp 1px outline. Always returns 1.
int label_text_draw_impl(u32 dst_rdram, u32 r) {
    u8 g[32][128];
    if (label_text_rasterize_i4(r, g)) {
        for (int y = 0; y < 32; y++) {
            for (int x = 0; x < 128; x += 2) {
                nm::ref<u8>(dst_rdram + 48u + static_cast<u32>(y * 64 + x / 2)) =
                    static_cast<u8>((g[y][x] << 4) | g[y][x + 1]);
            }
        }
        if (g_sh_ready) {
            nm::ref<u32>(g_sh.dbg_story_tex_addr) = static_cast<u32>(nm::ref<u32>(g_sh.dbg_story_tex_addr)) + 1u;
        }
    }
    return 1;
}

// Authentic WWF No Mercy menu-label Impact rasterizer (QA-10 / QA-11 / QA-16):
// Stock WWF No Mercy menu row labels ("Championship", "Survival", "Smackdown Mall", "Options",
// "World Heavyweight", "Women's", "Cage Match") are set in condensed Impact on a 128x32 CI4
// canvas (ink height ~19px, max width 116px, anti-aliased luminance shades 2..15, 1px 8-connected
// black outline index 1). Renders 4x supersampled Impact via GDI and area-box downsamples so
// Career Mode, Custom Stories, Roster Groups, all imported championship belts, and all Custom
// Story list entries match stock menu labels pixel-for-pixel.
bool label_text_rasterize_impact_i4(const char* text, u8 (&g)[32][128]) {
#ifdef _WIN32
    if (!text || !text[0]) return false;
    std::memset(g, 0, sizeof(g));
    constexpr int kCanvasW = 1024;
    constexpr int kCanvasH = 128;
    HDC hdc = CreateCompatibleDC(nullptr);
    if (!hdc) return false;
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = kCanvasW;
    bmi.bmiHeader.biHeight = -kCanvasH;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(hdc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bmp || !bits) {
        if (bmp) DeleteObject(bmp);
        DeleteDC(hdc);
        return false;
    }
    HGDIOBJ old_bmp = SelectObject(hdc, bmp);
    std::memset(bits, 0, static_cast<size_t>(kCanvasW) * kCanvasH * 4u);

    HFONT font = CreateFontA(
        -76, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        ANSI_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
        DEFAULT_PITCH | FF_SWISS, "Impact");
    if (!font) {
        SelectObject(hdc, old_bmp);
        DeleteObject(bmp);
        DeleteDC(hdc);
        return false;
    }
    HGDIOBJ old_font = SelectObject(hdc, font);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(255, 255, 255));
    RECT rc{ 16, 12, kCanvasW - 16, kCanvasH - 12 };
    DrawTextA(hdc, text, -1, &rc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    GdiFlush();

    const uint8_t* px = static_cast<const uint8_t*>(bits);
    int x0 = kCanvasW, x1 = -1, y0 = kCanvasH, y1 = -1;
    for (int y = 0; y < kCanvasH; ++y) {
        const uint8_t* row = px + static_cast<size_t>(y) * kCanvasW * 4u;
        for (int x = 0; x < kCanvasW; ++x) {
            if (row[x * 4 + 1] > 8u) {
                if (x < x0) x0 = x;
                if (x > x1) x1 = x;
                if (y < y0) y0 = y;
                if (y > y1) y1 = y;
            }
        }
    }

    bool ok = false;
    if (x1 >= x0 && y1 >= y0) {
        // Measure fixed reference capital height ('H') once for this -76 Impact font so EVERY
        // added menu label (Career Mode, Custom Stories, Championship belts, HIAC, Roster Groups)
        // shares the exact stock No Mercy cap height (~15px, y=8..22 inside 32px) instead of
        // stretching descenderless strings to 19px (+20..46% oversized!).
        static int s_ref_cap_top = -1;
        static int s_ref_cap_h = 0;
        if (s_ref_cap_h <= 0) {
            std::memset(bits, 0, static_cast<size_t>(kCanvasW) * kCanvasH * 4u);
            DrawTextA(hdc, "H", -1, &rc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            GdiFlush();
            int ry0 = kCanvasH, ry1 = -1;
            for (int y = 0; y < kCanvasH; ++y) {
                const uint8_t* row = px + static_cast<size_t>(y) * kCanvasW * 4u;
                for (int x = 0; x < 160; ++x) {
                    if (row[x * 4 + 1] > 8u) {
                        if (y < ry0) ry0 = y;
                        if (y > ry1) ry1 = y;
                    }
                }
            }
            if (ry1 >= ry0) {
                s_ref_cap_top = ry0;
                s_ref_cap_h = ry1 - ry0 + 1;
            } else {
                s_ref_cap_top = y0;
                s_ref_cap_h = y1 - y0 + 1;
            }
            // Re-render actual text now that reference metrics are cached.
            std::memset(bits, 0, static_cast<size_t>(kCanvasW) * kCanvasH * 4u);
            DrawTextA(hdc, text, -1, &rc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            GdiFlush();
        }

        const int sw = x1 - x0 + 1;
        const int sh = y1 - y0 + 1;
        constexpr double kTargetCapH = 15.0;  // Matches stock Screen 3/12 ROM labels (13-16px cap height)
        constexpr int kTargetCapTop = 8;      // Capitals land on y=8..22; descenders on y=23..25
        const double scale_y = kTargetCapH / static_cast<double>(std::max(1, s_ref_cap_h));
        int fh = std::max(1, static_cast<int>(std::lround(static_cast<double>(sh) * scale_y)));
        int oy = kTargetCapTop + static_cast<int>(std::lround(static_cast<double>(y0 - s_ref_cap_top) * scale_y));
        if (oy < 2) oy = 2;
        if (oy + fh > 30) {
            if (fh > 28) fh = 28;
            oy = std::max(2, 30 - fh);
        }
        int fw = static_cast<int>(std::lround(static_cast<double>(sw) * scale_y * 0.88));
        if (fw < 1) fw = 1;
        if (fw > 116) fw = 116;
        const int ox = (128 - fw) / 2;

        for (int y = 0; y < fh; ++y) {
            const float sy0 = static_cast<float>(y) * static_cast<float>(sh) / static_cast<float>(fh);
            const float sy1 = static_cast<float>(y + 1) * static_cast<float>(sh) / static_cast<float>(fh);
            const int iy0 = std::max(0, static_cast<int>(std::floor(sy0)));
            const int iy1 = std::min(sh - 1, static_cast<int>(std::ceil(sy1)) - 1);
            for (int x = 0; x < fw; ++x) {
                const float sx0 = static_cast<float>(x) * static_cast<float>(sw) / static_cast<float>(fw);
                const float sx1 = static_cast<float>(x + 1) * static_cast<float>(sw) / static_cast<float>(fw);
                const int ix0 = std::max(0, static_cast<int>(std::floor(sx0)));
                const int ix1 = std::min(sw - 1, static_cast<int>(std::ceil(sx1)) - 1);
                float sum = 0.0f;
                float area = 0.0f;
                for (int sy = iy0; sy <= iy1; ++sy) {
                    const float wy = std::min(sy1, static_cast<float>(sy + 1)) - std::max(sy0, static_cast<float>(sy));
                    if (wy <= 0.0f) continue;
                    const uint8_t* row = px + static_cast<size_t>(y0 + sy) * kCanvasW * 4u;
                    for (int sx = ix0; sx <= ix1; ++sx) {
                        const float wx = std::min(sx1, static_cast<float>(sx + 1)) - std::max(sx0, static_cast<float>(sx));
                        if (wx <= 0.0f) continue;
                        const float wt = wx * wy;
                        sum += static_cast<float>(row[(x0 + sx) * 4 + 1]) * wt;
                        area += wt;
                    }
                }
                const float cov = (area > 0.0f) ? (sum / (area * 255.0f)) : 0.0f;
                if (cov >= 0.18f) {
                    int shade = 2 + static_cast<int>(std::lround(((cov - 0.18f) / 0.82f) * 13.0f));
                    if (shade < 2) shade = 2;
                    if (shade > 15) shade = 15;
                    g[oy + y][ox + x] = static_cast<u8>(shade);
                }
            }
        }

        // Single crisp 1px 8-connected black outline (palette index 1) around glyph ink.
        for (int y = 0; y < 32; ++y) {
            for (int x = 0; x < 128; ++x) {
                if (g[y][x]) continue;
                bool has_near = false;
                for (int dy = -1; dy <= 1 && !has_near; ++dy) {
                    for (int dx = -1; dx <= 1; ++dx) {
                        const int yy = y + dy, xx = x + dx;
                        if (yy >= 0 && yy < 32 && xx >= 0 && xx < 128 && g[yy][xx] >= 2) {
                            has_near = true;
                            break;
                        }
                    }
                }
                if (has_near) g[y][x] = 1u;
            }
        }
        ok = true;
    }

    SelectObject(hdc, old_font);
    SelectObject(hdc, old_bmp);
    DeleteObject(font);
    DeleteObject(bmp);
    DeleteDC(hdc);
    return ok;
#else
    (void)text; (void)g;
    return false;
#endif
}

// Renders `text` in authentic No Mercy Impact menu typography into a 128x32 CI4 label picture
// in RDRAM (falling back to the game's built-in text renderer if GDI Impact is unavailable).
int label_text_render_impl(u32 dst_rdram, const char* text) {
    if (!g_sh_ready || !text) return 0;
    const P<u8> dst = nm::ptr<u8>(dst_rdram);
    const P<u8> hdr = nm::ptr<u8>(g_sh.label_custom_story_addr);
    for (s32 k = 0; k < 48; k++) dst[k] = static_cast<u8>(hdr[k]);
    for (s32 k = 48; k < 2096; k++) dst[k] = 0u;
    u8 g[32][128];
    if (label_text_rasterize_impact_i4(text, g)) {
        for (int y = 0; y < 32; y++) {
            for (int x = 0; x < 128; x += 2) {
                nm::ref<u8>(dst_rdram + 48u + static_cast<u32>(y * 64 + x / 2)) =
                    static_cast<u8>((g[y][x] << 4) | g[y][x + 1]);
            }
        }
        nm::ref<u32>(g_sh.dbg_story_tex_addr) = static_cast<u32>(nm::ref<u32>(g_sh.dbg_story_tex_addr)) + 1u;
        return 1;
    }
    const u32 sbuf = g_sh.scratch_addr;
    const P<u8> sdst = nm::ptr<u8>(sbuf);
    s32 i = 0;
    for (; i < 127 && text[i]; i++) sdst[i] = static_cast<u8>(text[i]);
    sdst[i] = 0u;
    const s32 saved_text_total = nm::text_texture_total();
    nm::text_texture_total() = 0;
    const u32 r = static_cast<u32>(native::gam_build_text_texture(static_cast<s32>(sbuf), static_cast<s32>(STORY_TEXT_STYLE)));
    nm::text_texture_total() = saved_text_total;
    if (!game_ptr(r)) return 0;
    label_text_draw_impl(dst_rdram, r);
    native::awa_free_text_texture(static_cast<s32>(r));
    return 1;
}

// Host-buffer twin of label_text_render_impl: renders `text` in authentic No Mercy Impact menu
// typography into a linear 2096-byte picture buffer (48-byte header + 128x32 outlined I4 bitmap).
int label_text_render_host_impl(u8* dst, const char* text) {
    if (!g_sh_ready || !dst || !text) return 0;
    const P<u8> hdr = nm::ptr<u8>(g_sh.label_custom_story_addr);
    for (s32 k = 0; k < 48; k++) dst[k] = static_cast<u8>(hdr[k]);
    std::memset(dst + 48, 0, 2096 - 48);
    u8 g[32][128];
    if (label_text_rasterize_impact_i4(text, g)) {
        for (int y = 0; y < 32; y++) {
            for (int x = 0; x < 128; x += 2) {
                dst[48 + y * 64 + x / 2] = static_cast<u8>((g[y][x] << 4) | g[y][x + 1]);
            }
        }
        return 1;
    }
    const u32 sbuf = g_sh.scratch_addr;
    const P<u8> sdst = nm::ptr<u8>(sbuf);
    s32 i = 0;
    for (; i < 127 && text[i]; i++) sdst[i] = static_cast<u8>(text[i]);
    sdst[i] = 0u;
    const s32 saved_text_total = nm::text_texture_total();
    nm::text_texture_total() = 0;
    const u32 r = static_cast<u32>(native::gam_build_text_texture(static_cast<s32>(sbuf), static_cast<s32>(STORY_TEXT_STYLE)));
    nm::text_texture_total() = saved_text_total;
    if (!game_ptr(r)) return 0;

    if (label_text_rasterize_i4(r, g)) {
        for (int y = 0; y < 32; y++) {
            for (int x = 0; x < 128; x += 2) {
                dst[48 + y * 64 + x / 2] = static_cast<u8>((g[y][x] << 4) | g[y][x + 1]);
            }
        }
    }
    native::awa_free_text_texture(static_cast<s32>(r));
    return 1;
}

// ---- Random Draw & Same-Person ----

// True if the two wrestler IDs are the same person (same ID, or roster entries of one
// man). Logs the first few catches that are not simply costume variants.
int rr_same_man(u16 a, u16 b) {
    if (a == b) return 1;
    if (!native::same_person(a, b)) return 0;
    if (!native::variant_same_man(a, b)) {
        const u32 c = static_cast<u32>(nm::ref<u32>(g_sh.sp_caught_addr)) + 1u;
        nm::ref<u32>(g_sh.sp_caught_addr) = c;
        if (c <= 12u) {
            removal_s("sameperson: not drawn -- "); removal_who(a);
            removal_s(" is the same person as "); removal_who(b); removal_say();
        }
    }
    return 1;
}

// Picks one random eligible wrestler who is not the same person as `not_this`. QA
// settings can force an ID or restrict the choice; otherwise random select-screen
// pages are sampled. Falls back to ID 1 or 2.
u16 rr_random_superstar(u16 not_this) {
    const int qa_on = static_cast<s32>(nm::ref<s32>(g_sh.qa_on_addr));
    const int qa_first = static_cast<s32>(nm::ref<s32>(g_sh.qa_rr_first_addr));
    if (qa_on == 2 && qa_first > 0 && qa_first < 0x1000) return static_cast<u16>(qa_first);
    if (qa_on == 2 && static_cast<s32>(nm::ref<s32>(g_sh.qa_rr_folders_addr)) != 0) {
        for (int tries = 0; tries < 8; tries++) {
            const u16 id = native::roster_folder_id_at(rng_impl());
            if (id && !rr_same_man(id, not_this)) return id;
        }
    }
    if (qa_on == 2 && static_cast<s32>(nm::ref<s32>(g_sh.qa_rr_ports_addr)) != 0) {
        for (int tries = 0; tries < 8; tries++) {
            const u16 id = qa_ports[rng_impl() % static_cast<u32>(QA_PORTS_N)];
            if (!rr_same_man(id, not_this)) {
                if (native::wr_rumble_eligible(static_cast<s32>(id))) return id;
            }
        }
    }
    // Normal draw: random page (skipping no-random pages), random box, random variant.
    const s32 pages_n = static_cast<s32>(nm::ref<s32>(g_sh.roster_pages_n_addr));
    const u32 mod_n = static_cast<u32>(pages_n > 0 ? pages_n : 1);
    const int no_women = static_cast<s32>(nm::ref<s32>(g_sh.rumble_no_women_addr));
    const bool allow_chyna = (native::logic_rumble_chyna_on() != 0);
    auto rr_excluded = [&](u16 id) -> bool {
        const u16 base = id & 0x0FFFu;
        if (!allow_chyna && (base == 0x0701u || native::same_person(base, 0x0701u) != 0)) return true;
        if (no_women && native::roster_not_drawn(base)) return true;
        return false;
    };
    for (int tries = 0; tries < 64; tries++) {
        const u32 p = rng_impl() % mod_n;
        if (static_cast<u8>(nm::ref<u8>(g_sh.roster_pages_flags_addr + p)) & PAGE_NO_RANDOM) continue;
        const u32 pg = g_sh.roster_pages_tab_addr + SEL_PAGE_SIZE * p;
        const u32 n = static_cast<u16>(nm::ref<u16>(pg + 0x24u));
        if (n == 0u || n > 9u) continue;
        u16 id = static_cast<u16>(nm::ref<u16>(pg + 4u * (rng_impl() % n)));
        if (id && id < 0x1000) id = native::variant_pick_member(id, rng_impl());
        if (id && id < 0x1000 && rr_excluded(id)) continue;
        if (id && id < 0x1000 && !rr_same_man(id, not_this)) {
            if (native::wr_rumble_eligible(static_cast<s32>(id))) return id;
        }
    }
    return not_this == 0x001u ? 0x002u : 0x001u;
}

// Offers the wrestler in a select box (and each member of his variant family) to the
// draw pool. Skips people who must be kept out, non-wrestlers when asked, ineligible
// or duplicate entries. Once the pool holds 128, new entries replace random ones
// (reservoir sampling) so every candidate keeps an equal chance.
void rr_offer_impl(u16 box) {
    if (!g_sh_ready || box == 0u || box >= 0x1000u) return;
    int nf = native::variant_family_n(box);
    if (!nf) nf = 1;
    const int no_women = static_cast<s32>(nm::ref<s32>(g_sh.rumble_no_women_addr));
    const int qa_on = static_cast<s32>(nm::ref<s32>(g_sh.qa_on_addr));
    const int qa_ports_on = static_cast<s32>(nm::ref<s32>(g_sh.qa_rr_ports_addr));
    const int qa_folders_on = static_cast<s32>(nm::ref<s32>(g_sh.qa_rr_folders_addr));
    for (int k = 0; k < nf; k++) {
        const u16 id = native::variant_family_at(box, k);
        int kept = 0;
        for (int m = 0; m < g_rr_from && m < RR_KEEP_MAX && !kept; m++) {
            kept = rr_same_man(id, g_rr_pool_keep[m]);
        }
        if (kept) continue;
        if (!g_lj_drawing && !native::logic_rumble_chyna_on() &&
            ((id & 0x0FFFu) == 0x0701u || native::same_person(id & 0x0FFFu, 0x0701u) != 0)) continue;
        if ((no_women || g_lj_drawing) && native::roster_not_drawn(id)) continue;
        if (g_lj_drawing && native::roster_not_drawn(id)) continue;
        native::roster_probe(1);
        s32 ok = 0;
        {
            ok = nm_arg<s32>(native::wr_rumble_eligible(static_cast<s32>(id)));
        }
        native::roster_probe(0);
        if (!ok) continue;
        if (qa_on == 2 && qa_ports_on && !qa_is_port(id)) continue;
        if (qa_on == 2 && qa_folders_on && !native::roster_is_folder_id(id)) continue;
        int dup = 0;
        for (int j = 0; j < g_rr_pool_n && !dup; j++) dup = rr_same_man(g_rr_pool[j], id);
        if (dup) continue;
        if (g_rr_pool_n < 128) { g_rr_pool[g_rr_pool_n++] = id; continue; }
        const u32 j = rng_impl() % static_cast<u32>(128 + ++g_rr_pool_past);
        if (j < 128u) g_rr_pool[j] = id;
    }
}

// Offers every wrestler on every select page to the pool (or lets the roster module
// do it when it has its own box list).
void rr_offer_all_pages(void) {
    if (native::roster_boxes_to_rumble()) return;
    const u32 sel_pages_n = static_cast<u32>(static_cast<s32>(nm::ref<s32>(g_sh.roster_pages_n_addr)));
    const u32 page_table = g_sh.roster_pages_tab_addr + 0x24u;
    for (u32 pg = 0; pg < sel_pages_n; pg++) {
        const u32 count = static_cast<u16>(nm::ref<u16>(page_table + pg * SEL_PAGE_SIZE));
        if (count > 9u) continue;
        for (u32 i = 0; i < count; i++) {
            u32 box = 0u;
            {
                box = nm_arg<u32>(native::mn_select_page_superstar(static_cast<s32>(pg), static_cast<s32>(i)));
            }
            rr_offer_impl(static_cast<u16>(box));
        }
    }
}

// Draws the Rumble field: keeps the first `from` entrants (the picks), fills
// positions from..w-1 from a shuffled pool and sets each one's costume. Returns the
// field size actually reached.
int rr_draw_field_from(int from, int w) {
    g_rr_pool_n = 0; g_rr_pool_past = 0; g_rr_from = from;
    const P<u16> entrants = nm::ptr<u16>(nm::addr::entrant_ids);
    const P<u8> costumes = nm::ptr<u8>(nm::addr::entrant_costumes);
    for (int k = 0; k < from && k < 4; k++) {
        g_rr_pool_keep[k] = static_cast<u16>(entrants[k]) & 0x0FFFu;
    }
    rr_offer_all_pages();
    const int n = g_rr_pool_n;
    if (n == 0 || w <= from) return w;
    for (int i = n - 1; i > 0; i--) {
        const int j = static_cast<int>(rng_impl() % static_cast<u32>(i + 1));
        const u16 t = g_rr_pool[i]; g_rr_pool[i] = g_rr_pool[j]; g_rr_pool[j] = t;
    }
    if (w > n + from) w = n + from;
    for (int k = from; k < w; k++) {
        const u16 who = g_rr_pool[k - from];
        entrants[k] = who;
        costumes[k] = static_cast<u8>(native::variant_shown_look(who, static_cast<int>(rng_impl() & 1u)));
    }
    return w;
}

// Draws the field keeping the first two entrants.
int rr_draw_field(int w) { return rr_draw_field_from(2, w); }

// Fills all CPU pick slots (0..3 with controller == 0, or empty) for a Random Royal Rumble
// from the full eligible draw pool, preserving every human player's pick and avoiding duplicates.
void rr_fill_random_cpu_picks() {
    int kept = 0;
    int need = 0;
    for (u32 k = 0; k < 4u; k++) {
        const u32 p = select_pick_addr(k);
        const u8 ctrl = static_cast<u8>(nm::ref<u8>(p + 3u));
        const u16 id = static_cast<u16>(nm::ref<u16>(p));
        if (ctrl != 0u && id != 0u && id < 0x1000u && id != nm::consts::Slots::kEmptySuperstar) {
            g_rr_pool_keep[kept++] = id & 0x0FFFu;
        } else {
            need++;
        }
    }
    if (need == 0) return;

    g_rr_pool_n = 0;
    g_rr_pool_past = 0;
    g_rr_from = kept;
    rr_offer_all_pages();

    const int n = g_rr_pool_n;
    for (int i = n - 1; i > 0; i--) {
        const int j = static_cast<int>(rng_impl() % static_cast<u32>(i + 1));
        const u16 t = g_rr_pool[i];
        g_rr_pool[i] = g_rr_pool[j];
        g_rr_pool[j] = t;
    }

    int next_pool = 0;
    u16 last_id = kept > 0 ? g_rr_pool_keep[0] : 0u;
    for (u32 k = 0; k < 4u; k++) {
        const u32 p = select_pick_addr(k);
        const u8 ctrl = static_cast<u8>(nm::ref<u8>(p + 3u));
        const u16 cur_id = static_cast<u16>(nm::ref<u16>(p));
        if (ctrl != 0u && cur_id != 0u && cur_id < 0x1000u && cur_id != nm::consts::Slots::kEmptySuperstar) {
            continue;
        }
        u16 who = 0u;
        if (next_pool < n) {
            who = g_rr_pool[next_pool++];
        } else {
            who = rr_random_superstar(last_id);
        }
        last_id = who;
        nm::ref<u16>(p) = who;
        nm::ref<u8>(p + 2u) = static_cast<u8>(native::variant_shown_look(who, static_cast<int>(rng_impl() & 1u)));
    }
}

// Draws up to `n` lumberjacks (IDs and costumes) avoiding the people in `not_these`.
// If the pool runs short, tops up from the stock roster. Returns how many were drawn.
int draw_lumberjacks_impl(u16* ids, u8* looks, int n, const u16* not_these, int n_not) {
    if (!g_sh_ready) return 0;
    if (n_not > RR_KEEP_MAX) n_not = RR_KEEP_MAX;
    g_rr_pool_n = 0; g_rr_pool_past = 0; g_rr_from = n_not;
    for (int k = 0; k < RR_KEEP_MAX; k++) {
        g_rr_pool_keep[k] = k < n_not ? static_cast<u16>(not_these[k] & 0x0FFFu) : 0u;
    }
    g_lj_drawing = 1;
    rr_offer_all_pages();
    g_lj_drawing = 0;
    const int m = g_rr_pool_n;
    for (int i = m - 1; i > 0; i--) {
        const int j = static_cast<int>(rng_impl() % static_cast<u32>(i + 1));
        const u16 t = g_rr_pool[i]; g_rr_pool[i] = g_rr_pool[j]; g_rr_pool[j] = t;
    }
    int k = 0;
    for (int i = 0; i < m && k < n; i++) {
        ids[k] = g_rr_pool[i];
        looks[k] = static_cast<u8>(native::variant_shown_look(g_rr_pool[i], static_cast<int>(rng_impl() & 1u)));
        k++;
    }
    // Top-up from the stock roster table, cycling costumes on each pass.
    const P<u16> roster_ids = nm::ptr<u16>(g_sh.roster_id_addr);
    for (int i = 0; i < 4 * ROSTER_N && k < n; i++) {
        const u16 id = static_cast<u16>(roster_ids[i % ROSTER_N]);
        int used = 0;
        for (int c = 0; c < n_not && !used; c++) used = rr_same_man(id, g_rr_pool_keep[c]);
        for (int j = 0; j < k && !used; j++) used = native::same_person(ids[j], id);
        if (used || native::roster_not_drawn(id)) continue;
        ids[k] = id;
        looks[k] = static_cast<u8>(i / ROSTER_N);
        k++;
    }
    return k;
}

// Collects lumberjacks the player picked by hand: select picks from index `from`
// onwards that hold a real wrestler ID. Returns how many were found.
int picked_lumberjacks_impl(u16* ids, u8* looks, int from, int n) {
    int k = 0;
    for (int i = from; i < 50 && k < n; i++) {
        const u32 p = select_pick_addr(static_cast<u32>(i));
        const u16 id = static_cast<u16>(nm::ref<u16>(p));
        if (id == 0u || id >= 0x1000u) continue;
        ids[k] = id;
        looks[k] = static_cast<u8>(nm::ref<u8>(p + 2u));
        k++;
    }
    return k;
}

// Logs whether any removed wrestler ended up in the Rumble field (and the whole
// field when QA dumps are on).
void rm_rumble_field_say(int w) {
    if (native::roster_removed_n() <= 0 && !(native::roster_removed_qa() & 2)) return;
    int bad = 0;
    const int qa2 = (native::roster_removed_qa() & 2) != 0;
    const P<u16> entrants = nm::ptr<u16>(nm::addr::entrant_ids);
    for (int i = 0; i < w && i < 100; i++) {
        const u16 id = static_cast<u16>(entrants[i]) & 0x0FFFu;
        if (native::roster_id_removed(id)) bad++;
        if (qa2 && i % 8 == 0) { removal_s("qa rumble field "); removal_num(i + 1); removal_s("-:"); }
        if (qa2) { removal_s(" "); removal_who(id); if (i % 8 == 7 || i == w - 1) removal_say(); }
    }
    if (bad) { removal_s("WARNING: the Royal Rumble's field has "); removal_num(bad); removal_s(" removed men"); }
    else { removal_s("rumble: none of the field's "); removal_num(w); removal_s(" entrants is removed"); }
    removal_say();
}

// Logs a wrestler's name and roster class.
void rt_qa_say_who(u16 id) {
    const int c = native::roster_class(id);
    removal_who(id); removal_s("="); removal_s(rt_class_names[c >= 0 && c <= 8 ? c : 0]);
}

// One-time QA self-test of the roster tags (config "qa_tags"): lists the field,
// repeats the pool and lumberjack draws 20 times checking nobody excluded is drawn,
// and checks the rivals relation against a table of known answers.
void rt_qa_field(int w) {
    if (g_rt_qa_done || !logic_config_u32("qa_tags", 0u)) return;
    g_rt_qa_done = 1;
    const int no_women = static_cast<s32>(nm::ref<s32>(g_sh.rumble_no_women_addr));
    const int allow_chyna = native::logic_rumble_chyna_on();
    auto qa_bad_id = [&](u16 id) -> bool {
        const u16 b = id & 0x0FFFu;
        if (!allow_chyna && (b == 0x0701u || native::same_person(b, 0x0701u) != 0)) return true;
        return no_women && native::roster_not_drawn(b);
    };
    removal_s("tags: NO WOMEN / ANNOUNCERS "); removal_num(no_women); removal_s(", CHYNA "); removal_num(allow_chyna); removal_s(", the field "); removal_num(w); removal_say();
    int bad = 0;
    const P<u16> entrants = nm::ptr<u16>(nm::addr::entrant_ids);
    for (int i = 0; i < w && i < 100; i++) {
        const u16 id = static_cast<u16>(entrants[i]) & 0x0FFFu;
        removal_s("tags: field "); removal_num(i + 1); removal_s(" "); rt_qa_say_who(id);
        if (i >= 2 && qa_bad_id(id)) { removal_s(" BAD"); bad++; }
        removal_say();
    }
    int draws = 0, men = 0, imports = 0;
    for (int d = 0; d < 20; d++) {
        g_rr_pool_n = 0; g_rr_pool_past = 0; g_rr_from = 0;
        rr_offer_all_pages();
        for (int i = 0; i < g_rr_pool_n; i++) {
            men++;
            imports += (g_rr_pool[i] >= 0x340u && g_rr_pool[i] < 0x400u) ? 1 : 0;
            if (qa_bad_id(g_rr_pool[i])) {
                removal_s("tags: pool BAD "); rt_qa_say_who(g_rr_pool[i]); removal_say();
                bad++;
            }
        }
        draws++;
    }
    removal_s("tags: rumble pool draws "); removal_num(draws); removal_s(", men "); removal_num(men);
    removal_s(" (imports 0x340-0x3FF "); removal_num(imports); removal_s(")"); removal_say();
    int lj_men = 0, lj_imports = 0;
    for (int d = 0; d < 20; d++) {
        u16 ids[30]; u8 looks[30];
        static constexpr u16 not_these[2] = { 0x001u, 0x002u };
        const int n = draw_lumberjacks_impl(ids, looks, 30, not_these, 2);
        for (int i = 0; i < n; i++) {
            lj_men++;
            lj_imports += (ids[i] >= 0x340u && ids[i] < 0x400u) ? 1 : 0;
            if (native::roster_not_drawn(ids[i])) {
                removal_s("tags: lumberjack BAD "); rt_qa_say_who(ids[i]); removal_say();
                bad++;
            }
        }
    }
    removal_s("tags: lumberjack draws 20, men "); removal_num(lj_men);
    removal_s(" (imports "); removal_num(lj_imports); removal_s(")"); removal_say();
    for (u16 id = 0x340u; id < 0x400u; id++) {
        const int c = native::roster_class(id);
        if (c == 1 || !native::roster_is_folder_id(id)) continue;
        removal_s("tags: not drawn "); rt_qa_say_who(id); removal_say();
    }
    int pairs = 0;
    for (int i = 0; i < w && i < 100; i++) {
        for (int j = i + 1; j < w && j < 100; j++) {
            const u16 a = static_cast<u16>(entrants[i]) & 0x0FFFu;
            const u16 b = static_cast<u16>(entrants[j]) & 0x0FFFu;
            if (!native::roster_rivals(a, b)) continue;
            removal_s("tags: field rivals "); rt_qa_say_who(a); removal_s(" - "); rt_qa_say_who(b); removal_say();
            pairs++;
        }
    }
    static constexpr u16 probe[][3] = {
        { 0x001, 0x101, 1 },
        { 0x101, 0x001, 1 },
        { 0x10D, 0x105, 1 },
        { 0x10B, 0x105, 1 },
        { 0x035C, 0x0365, 1 },
        { 0x0362, 0x10D, 1 },
        { 0x03A1, 0x03A2, 1 },
        { 0x03C4, 0x03C5, 1 },
        { 0x0105, 0x0106, 1 },
        { 0x001, 0x03A1, 0 },
        { 0x03A1, 0x03E9, 0 },
        { 0x0105, 0x0107, 0 },
    };
    for (u32 k = 0; k < sizeof(probe) / sizeof(probe[0]); k++) {
        const int r = native::roster_rivals(probe[k][0], probe[k][1]);
        const int want = static_cast<int>(probe[k][2]);
        removal_s("tags: rivals? "); rt_qa_say_who(probe[k][0]); removal_s(" - "); rt_qa_say_who(probe[k][1]);
        removal_s(r ? ": yes" : ": no"); removal_s(r == want ? " (as expected)" : " UNEXPECTED"); removal_say();
        bad += (r != want) ? 1 : 0;
    }
    removal_s("tags: done, rival pairs in the field "); removal_num(pairs);
    removal_s(", bad "); removal_num(bad); removal_say();
}

// ---- Rules Preset, Rumble Open & NUMBER Page ----

// After the game applies a rules preset (mod option on, match type Royal Rumble flag set):
// sets the count-out row to choice 0 and the pin, submission and rope-break rows to
// choice 1.
void rules_preset_done_impl() {
    if (!g_sh_ready) return;
    if (!static_cast<s32>(nm::ref<s32>(g_sh.rules_preset_on_addr))) return;
    if (!(static_cast<u32>(static_cast<s32>(nm::match_type())) & nm::consts::MatchType::kRoyalRumble)) return;
    const P<u8> rules = nm::ptr<u8>(nm::addr::rules_page_choices);
    rules[RULE_ROW_COUNT_OUT]  = 0u;
    rules[RULE_ROW_PIN]        = 1u;
    rules[RULE_ROW_SUBMISSION] = 1u;
    rules[RULE_ROW_ROPE_BREAK] = 1u;
}

// Configures the menus for a Royal Rumble as if it had been chosen from the
// championship screen: match type flags, entrant count, ring size, arena, rules and
// the remembered-choice bytes.
void rr_configure(void) {
    const nm::view::MenuScreenView rec = menu_screen(SCR_CHAMPIONSHIP);
    const nm::view::MenuRowView items(rec.rows());
    native::hooks_menu_action(static_cast<s32>(ACT_ROYAL_RUMBLE), static_cast<s32>(rec.addr()), static_cast<s32>(items[CHAMP_FREE_ROW].addr()));
    native::hooks_rules_apply(1);
    nm::match_type() = static_cast<s32>(SEL_FLAGS_RUMBLE);
    native::maf_reset_remembered_choices(2);
    nm::wobble_counter() = static_cast<s16>(0x0318);
    nm::picks_wanted() = 4;
    const int rsize = static_cast<s32>(nm::ref<s32>(g_sh.rumble_size_addr));
    nm::mode_number() = static_cast<s16>(rsize + 2);
    const int qr = qa_ring();
    nm::six_rumble_ring() = static_cast<u8>(qr ? qr : static_cast<s32>(nm::ref<s32>(g_sh.rumble_ring_addr)));
    // Clear the four picks; only the first belongs to a controller.
    for (u32 r = 0; r < 4u; r++) {
        const u32 p = select_pick_addr(r);
        nm::ref<u16>(p) = nm::consts::Slots::kEmptySuperstar;
        nm::ref<u8>(p + 2u) = 0xFFu;
        nm::ref<u8>(p + 3u) = r == 0u ? 1u : 0u;
    }
    // Arena: a QA-chosen one if valid, else the Royal Rumble venue.
    const int qa_on = static_cast<s32>(nm::ref<s32>(g_sh.qa_on_addr));
    const int qa_arena = static_cast<s32>(nm::ref<s32>(g_sh.qa_arena_addr));
    const int qa_ar = (qa_on == 2 && qa_arena >= 1 && qa_arena <= arcade_choice_count_native()) ? 1 : 0;
    native::arena_choose_direct(qa_ar ? qa_arena - 1 : -1);
    const u8 venue = qa_ar ? static_cast<u8>(arcade_choice_venue_native(qa_arena - 1)) : ARENA_ROYAL_RUMBLE;
    nm::select_arena() = venue;
    const P<u8> rules = nm::ptr<u8>(nm::addr::rules_page_choices);
    for (s32 i = 0; i < 12; i++) rules[i] = rr_rules_rumble[i];
    nm::match_rules() = 0x00040C00;
    nm::title_on_the_line() = -1;
    nm::page_colour() = -1;
    nm::menu_byte_9461() = -1;
    nm::remembered_choices() = 0;
    nm::remembered_player() = 3;
    nm::page_memory() = static_cast<s8>(venue);
    nm::remembered_choice_3() = 1;
    nm::remembered_title() = -1;
    nm::pages_number() = static_cast<s8>(rsize + 2);
    nm::match_flags() = static_cast<s32>(nm::consts::MatchFlags::kEntrantRotation | 0xFu);
    nm::match_song() = 5;
    nm::match_venue() = venue;
    nm::menu_context() = CTX_ONE_PICK;
}

// Switches the menus to another screen.
void call_menu_change(int next) {
    native::logic_menu_change(next);
}

// Opens a Rumble from the mod's own menus. Fresh start: go to Superstar Select.
// Rebuild (continuing after the player was eliminated): restore the player's pick and
// go straight to the match screen.
void rr_open_impl(int rebuild) {
    if (!g_sh_ready) return;
    rr_configure();
    nm::ref<s32>(g_sh.gm_live_addr) = 0;
    nm::ref<s32>(g_sh.gm_on_addr) = 0;
    nm::ref<s32>(g_sh.rr_rebuild_addr) = rebuild;
    nm::ref<s32>(g_sh.rr_player_out_addr) = 0;
    nm::ref<s32>(g_sh.rr_mode_addr) = RR_SELECT;
    nm::screen_changed() = 1;
    if (!rebuild) { call_menu_change(SCR_SELECT); return; }
    const u32 p = select_pick_addr(0u);
    nm::ref<u16>(p) = static_cast<u16>(nm::ref<u16>(g_sh.sp_pick_addr));
    nm::ref<u8>(p + 2u) = static_cast<u8>(nm::ref<u8>(g_sh.sp_costume_addr));
    {
        native::gce_set_up_match_slots(1);
        (void)native::hooks_match_finalize(0);
    }
    call_menu_change(SCR_MATCH);
}

// After a menu action: when the game-menu Royal Rumble entry was chosen, copy the
// configured size/ring/interval/start-four into the menu Rumble's settings and preset
// the NUMBER page.
void menu_action_done_impl(s32 action) {
    if (!g_sh_ready || action != ACT_RUMBLE_MP) return;
    nm::ref<s32>(g_sh.gm_on_addr) = 1;
    nm::ref<s32>(g_sh.gm_live_addr) = 0;
    const int sz = static_cast<s32>(nm::ref<s32>(g_sh.rumble_size_addr));
    nm::ref<s32>(g_sh.gm_size_addr) = sz;
    nm::ref<s32>(g_sh.gm_ring_addr) = static_cast<s32>(nm::ref<s32>(g_sh.rumble_ring_addr));
    nm::ref<s32>(g_sh.gm_interval_addr) = static_cast<s32>(nm::ref<s32>(g_sh.rumble_interval_addr));
    nm::ref<s32>(g_sh.gm_start4_addr) = static_cast<s32>(nm::ref<s32>(g_sh.rumble_start4_addr));
    const int n = sz < 4 ? 4 : sz > 40 ? 40 : sz;
    nm::pages_number() = static_cast<s8>(n);
    nm::ref<s32>(g_sh.gm_page_index_addr) = n >> 2;
}

// Before the NUMBER page is set up for a menu Rumble: preset its value from the
// stored Rumble size (clamped 4..40).
void number_setup_impl() {
    if (!g_sh_ready) return;
    nm::ref<u32>(g_sh.dbg_number_setups_addr) = static_cast<u32>(nm::ref<u32>(g_sh.dbg_number_setups_addr)) + 1u;
    if (!static_cast<s32>(nm::ref<s32>(g_sh.gm_on_addr)) ||
        !(static_cast<u32>(static_cast<s32>(nm::match_type())) & nm::consts::MatchType::kRoyalRumble)) return;
    const int sz = static_cast<s32>(nm::ref<s32>(g_sh.gm_size_addr));
    const int n = sz < 4 ? 4 : sz > 40 ? 40 : sz;
    nm::pages_number() = static_cast<s8>(n);
    nm::ref<s32>(g_sh.gm_page_index_addr) = n >> 2;
}

// First row of the NUMBER page (screen 9), or null view if its rows are not allocated.
inline nm::view::MenuRowView number_row() {
    const u32 items = static_cast<P<void>>(menu_screen(SCR_NUMBER).rows()).a;
    return game_ptr(items) ? nm::view::MenuRowView(items) : nm::view::MenuRowView(0u);
}
// Row `r` of the NUMBER page, or null view.
inline nm::view::MenuRowView np_row(int r) {
    const nm::view::MenuRowView it = number_row();
    return it ? it[r] : nm::view::MenuRowView(0u);
}
// Sprite file number that holds caption `k`.
inline u32 np_cap_file(int k) { return k < 3 ? FILE_NP_CAP0 + static_cast<u32>(k) : FILE_NP_CAP_NUM; }

// Replaces the NUMBER page's two stock row definitions with nine of our own (four
// value rows, their captions and one more caption), laid out in a 2x2 grid, and points
// the screen's definition entry at them. Does nothing if the page is already patched.
void number_page_defs_impl() {
    if (!g_sh_ready || !title_loaded()) return;
    const u32 defs = g_sh.np_defs_addr;
    const nm::view::PageEntryView pe = page_entry(SCR_NUMBER);
    if (static_cast<P<void>>(pe.defs()).a != nm::addr::np_defs_rom || static_cast<u8>(pe.count()) != 2u) {
        nm::ref<s32>(g_sh.np_rows_on_addr) = (static_cast<P<void>>(pe.defs()).a == defs) ? 1 : 0;
        return;
    }
    // Start from copies of the two stock definitions, then copy style/anim_flags of the
    // women's championship row definition into the caption rows.
    const P<u8> defs_bytes = nm::ptr<u8>(defs);
    const P<u8> rom_bytes = nm::ptr<u8>(nm::addr::np_defs_rom);
    for (s32 k = 0; k < static_cast<s32>(2u * NP_DEF); k++) defs_bytes[k] = static_cast<u8>(rom_bytes[k]);
    for (int r = 2; r < NP_ROWS; r++) {
        const u32 src = static_cast<u32>(r < NP_PAIRS ? (r & 1) : 1) * NP_DEF;
        for (u32 k = 0; k < NP_DEF; k++) {
            nm::ref<u8>(defs + static_cast<u32>(r) * NP_DEF + k) = static_cast<u8>(nm::ref<u8>(defs + src + k));
        }
    }
    const nm::view::MenuRowDefView womens_def(nm::addr::champ_womens_def);
    const u8 w_e = womens_def.style();
    const u8 w_f = womens_def.anim_flags();
    for (int r = 3; r < NP_ROWS; r += 2) {
        const nm::view::MenuRowDefView def(defs + static_cast<u32>(r) * NP_DEF);
        def.style() = w_e;
        def.anim_flags() = w_f;
    }
    {
        const nm::view::MenuRowDefView def(defs + static_cast<u32>(NP_CAP_NUM_ROW) * NP_DEF);
        def.style() = w_e;
        def.anim_flags() = w_f;
    }
    // Position each value row and its caption and set their four link bytes: value rows
    // link to the previous/next value row, captions only to themselves.
    for (int g = 0; g < 4; g++) {
        const nm::view::MenuRowDefView wd(defs + static_cast<u32>(2 * g) * NP_DEF);
        const nm::view::MenuRowDefView cd(defs + static_cast<u32>(2 * g + 1) * NP_DEF);
        wd.x() = np_xy[g][0];
        wd.y() = np_xy[g][1];
        cd.x() = np_xy[g][0];
        cd.y() = static_cast<s16>(np_xy[g][1] + (g ? NP_CAP_DY_PIC : NP_CAP_DY_TEXT));
        wd.up() = static_cast<u8>(2 * g);
        wd.down() = static_cast<u8>(2 * g);
        wd.left() = static_cast<u8>(2 * ((g + 3) & 3));
        wd.right() = static_cast<u8>(2 * ((g + 1) & 3));
        const u8 c_link = static_cast<u8>(2 * g + 1);
        cd.up() = c_link;
        cd.down() = c_link;
        cd.left() = c_link;
        cd.right() = c_link;
        if (g) {
            cd.label() = static_cast<u16>(NP_CAP_LABEL0 + g - 1);
            cd.action() = static_cast<s16>(-1);
        }
        cd.linked_item() = static_cast<s16>(2 * g);
    }
    {
        const nm::view::MenuRowDefView cd(defs + static_cast<u32>(NP_CAP_NUM_ROW) * NP_DEF);
        cd.x() = np_xy[0][0];
        cd.y() = static_cast<s16>(np_xy[0][1] + NP_CAP_DY_PIC);
        const u8 c_link = static_cast<u8>(NP_CAP_NUM_ROW);
        cd.up() = c_link;
        cd.down() = c_link;
        cd.left() = c_link;
        cd.right() = c_link;
        cd.label() = static_cast<u16>(NP_CAP_LABEL0 + 3);
        cd.action() = static_cast<s16>(-1);
        cd.linked_item() = 0;
    }
    pe.defs() = P<void>(defs);
    pe.count() = static_cast<u8>(NP_ROWS);
    nm::ref<s32>(g_sh.np_rows_on_addr) = 1;
}

// Renders the four caption textures once (re-rendering the last when it changes
// between "Superstars" and "Teams") and drops any cached sprite so it is reloaded.
void np_captions_make() {
    const int teams = (static_cast<u32>(static_cast<s32>(nm::match_type())) & nm::consts::MatchType::kMultiPlayLabel8524) != 0u ? 1 : 0;
    if (g_np_cap_ok[3] && g_np_cap_num_teams != teams) g_np_cap_ok[3] = 0u;
    for (int k = 0; k < 4; k++) {
        if (!g_np_cap_ok[k] &&
            label_text_render_impl(g_sh.np_cap_tex_addr + static_cast<u32>(k) * 2096u,
                                   (k == 3 && teams) ? "Number of Teams" : np_caption[k])) {
            g_np_cap_ok[k] = 1u;
            if (k == 3) g_np_cap_num_teams = teams;
            native::ui_release_sprite_file(static_cast<s32>(np_cap_file(k)));
        }
    }
}

// Points the four caption labels at our rendered pictures while the page is up, and
// restores the original picture-table entries afterwards.
void np_captions_lend(int up) {
    if (up && !g_np_lent) {
        for (int k = 0; k < 4; k++) {
            const nm::view::U16PairView e = label_entry(static_cast<u16>(NP_CAP_LABEL0 + k));
            g_np_lend_was[k][0] = static_cast<u16>(e.first());
            g_np_lend_was[k][1] = static_cast<u16>(e.second());
        }
        g_np_lent = 1;
    }
    if (up) {
        for (int k = 0; k < 4; k++) {
            const nm::view::U16PairView e = label_entry(static_cast<u16>(NP_CAP_LABEL0 + k));
            e.first() = static_cast<u16>(np_cap_file(k));
            e.second() = 9u;
        }
    } else if (g_np_lent) {
        if (title_loaded()) {
            for (int k = 0; k < 4; k++) {
                const nm::view::U16PairView e = label_entry(static_cast<u16>(NP_CAP_LABEL0 + k));
                e.first() = g_np_lend_was[k][0];
                e.second() = g_np_lend_was[k][1];
            }
        }
        g_np_lent = 0;
    }
}

// Sets a number row's value fields (current, first shown, stored, numeric and scroll).
inline void number_row_put(nm::view::MenuRowView row, int v, int show_from) {
    row.choice() = static_cast<s8>(v);
    row.value() = static_cast<s8>(show_from);
    row.stored_choice() = static_cast<u8>(v);
    row.kind_data_s() = static_cast<s16>(v);
    row.bar_position() = static_cast<s16>(v << 7);
}

// After the game has set up the NUMBER page: show/hide the extra rows for this match
// type and load the current Rumble settings into them.
void number_setup_done_impl() {
    if (!g_sh_ready) return;
    nm::ref<s32>(g_sh.number_by_one_addr) = 0;
    nm::ref<s32>(g_sh.np_rows_up_addr) = 0;
    const int rows_on = static_cast<s32>(nm::ref<s32>(g_sh.np_rows_on_addr));
    // Default: hide every extra row and undo any earlier hiding of row 1.
    if (rows_on) {
        for (int r = 2; r < NP_ROWS; r++) {
            const nm::view::MenuRowView x = np_row(r);
            if (x) x.flags_hi() = 1u;
        }
    }
    if (rows_on && g_np_row1_hidden) {
        const nm::view::MenuRowView x = np_row(1);
        if (x) x.flags_hi() = 0u;
        g_np_row1_hidden = 0;
    }
    // Only a menu Rumble gets the extended page.
    const u32 match_type_bits = static_cast<u32>(static_cast<s32>(nm::match_type()));
    if (!static_cast<s32>(nm::ref<s32>(g_sh.gm_on_addr)) || !(match_type_bits & nm::consts::MatchType::kRoyalRumble)) return;
    const nm::view::MenuRowView row = number_row();
    if (!row) return;
    const int teams = (match_type_bits & nm::consts::MatchType::kMultiPlayLabel8524) != 0u ? 1 : 0;
    const int pick_all = (match_type_bits & nm::consts::MatchType::kMultiPlayLabel8523) != 0u ? 1 : 0;
    const int min0 = pick_all ? 4 : NUMBER_MIN;
    const int sz = static_cast<s32>(nm::ref<s32>(g_sh.gm_size_addr));
    const int v = sz < min0 ? min0 : sz > NUMBER_MAX ? NUMBER_MAX : sz;
    // Non-team Royal Rumbles (both Single and All-Pick) step entrant count by one so
    // standard counts like 30 are directly selectable instead of skipping 28 -> 32.
    if (!teams) {
        row.label() = 0x0800u;
        row.flags() = static_cast<u16>((static_cast<u16>(row.flags()) & 0x00FFu) | 0xF000u);
        number_row_put(row, v, v);
        nm::ref<s32>(g_sh.number_by_one_addr) = 1;
    }
    if (!rows_on) return;
    // Reveal the extra rows (with the teams flag the ring-size pair stays hidden) and
    // fill the three extra values: ring size, interval (in 5-second steps), starting four.
    for (int r = teams ? 4 : 2; r < NP_ROWS; r++) {
        const nm::view::MenuRowView x = np_row(r);
        if (x) x.flags_hi() = 0u;
    }
    if (teams && static_cast<s16>(menu_screen(SCR_NUMBER).cursor()) == 2) {
        menu_screen(SCR_NUMBER).cursor() = 0;
    }
    {
        const nm::view::MenuRowView x = np_row(1);
        if (x && !static_cast<u8>(x.flags_hi())) { x.flags_hi() = 1u; g_np_row1_hidden = 1; }
    }
    {
        const nm::view::MenuRowView x = np_row(NP_CAP_NUM_ROW);
        if (x) x.label() = static_cast<u16>(NP_CAP_LABEL0 + 3);
    }
    nm::ref<s32>(g_sh.np_rows_up_addr) = 1;
    int iv = static_cast<s32>(nm::ref<s32>(g_sh.gm_interval_addr)) / 5;
    if (iv > 19) iv = 19;
    if (iv < 2) iv = 2;
    const int val[4] = {
        v,
        static_cast<s32>(nm::ref<s32>(g_sh.gm_ring_addr)),
        iv,
        static_cast<s32>(nm::ref<s32>(g_sh.gm_start4_addr)) ? 1 : 0
    };
    for (int g = 1; g < 4; g++) {
        const nm::view::MenuRowView w = np_row(2 * g);
        const nm::view::MenuRowView c = np_row(2 * g + 1);
        if (!w || !c) continue;
        const int x = val[g] < np_min[g] ? np_min[g] : val[g] > np_max[g] ? np_max[g] : val[g];
        w.label() = np_label[g];
        w.flags() = static_cast<u16>((static_cast<u16>(row.flags()) & 0x00FFu) | 0xF000u);
        w.bar_velocity() = static_cast<s16>(row.bar_velocity());
        w.wobble_phase() = static_cast<s16>(row.wobble_phase());
        w.help_text() = static_cast<u16>(row.help_text());
        w.list_top() = static_cast<s16>(row.list_top());
        number_row_put(w, x, x);
        c.label() = static_cast<u16>(NP_CAP_LABEL0 + g - 1);
    }
    g_np_page_index_was[0] = v;
    g_np_page_index_was[1] = val[1];
    g_np_page_index_was[2] = iv;
    g_np_page_index_was[3] = val[3];
}

// Called before the game updates a menu row on the NUMBER page. Caption rows are only
// noted for highlighting; for our number rows the high byte of the row's flags word
// (the 0xF0 "no clamp" marker) is cleared while the game's own update runs.
void row_update_impl(u32 row) {
    g_row_update_at = 0u;
    g_np_cap_update_at = 0u;
    if (!g_sh_ready) return;
    const int by_one = static_cast<s32>(nm::ref<s32>(g_sh.number_by_one_addr));
    const int rows_up = static_cast<s32>(nm::ref<s32>(g_sh.np_rows_up_addr));
    if (!(by_one || rows_up) || !in_menus() || static_cast<s16>(nm::menu_screen()) != static_cast<s16>(nm::consts::MenuScreenId::kNumber)) return;
    if (rows_up) {
        static constexpr u8 caps[4] = { NP_CAP_NUM_ROW, 3, 5, 7 };
        for (int g = 0; g < 4; g++) {
            if (row == np_row(caps[g]).addr()) {
                g_np_cap_update_at = row;
                g_np_cap_update_widget = 2 * g;
                return;
            }
        }
    }
    int r = -1;
    for (int k = by_one ? 0 : 2; k < (rows_up ? NP_PAIRS : 1); k += 2) {
        if (row == np_row(k).addr()) r = k;
    }
    if (r < 0) return;
    const nm::view::MenuRowView rv(row);
    rv.flags() = static_cast<u16>(static_cast<u16>(rv.flags()) & 0x00FFu);
    g_row_update_at = row;
}

// Lights the caption of the value row under the cursor.
void np_caption_light() {
    const nm::view::MenuRowView c(g_np_cap_update_at);
    g_np_cap_update_at = 0u;
    if (!c || (static_cast<u8>(c.flags_hi()) & 1u)) return;
    const int cur = static_cast<s16>(menu_screen(SCR_NUMBER).cursor());
    if (cur == g_np_cap_update_widget && static_cast<u8>(c.alpha()) == 0xFFu) {
        c.unlit() = 0u;
    }
}

// Called after the game's row update: handles caption highlighting and puts the
// "no clamp" marker back on the number row.
void row_update_done_impl() {
    if (g_np_cap_update_at) np_caption_light();
    if (!g_row_update_at) return;
    const nm::view::MenuRowView rv(g_row_update_at);
    rv.flags() = static_cast<u16>((static_cast<u16>(rv.flags()) & 0x00FFu) | 0xF000u);
    g_row_update_at = 0u;
}

// Per-frame NUMBER page upkeep: keeps the caption pictures lent while the page is up
// and wraps each value row between its own minimum and maximum.
void number_page_frame_impl(int hold_limits) {
    if (!g_sh_ready) return;
    const int by_one = static_cast<s32>(nm::ref<s32>(g_sh.number_by_one_addr));
    const int rows_up = static_cast<s32>(nm::ref<s32>(g_sh.np_rows_up_addr));
    const int on_pg9 = in_menus() && static_cast<s16>(nm::menu_screen()) == static_cast<s16>(nm::consts::MenuScreenId::kNumber);
    const int up = (rows_up && on_pg9) ? 1 : 0;
    if (!hold_limits) {
        if (up) np_captions_make();
        np_captions_lend(up);
    }
    if ((!by_one && !rows_up) || !on_pg9) return;
    const nm::view::MenuRowView row = number_row();
    if (!row) return;
    const int pick_all = (static_cast<u32>(static_cast<s32>(nm::match_type())) & nm::consts::MatchType::kMultiPlayLabel8523) != 0u ? 1 : 0;
    for (int g = by_one ? 0 : 1; g < (rows_up ? 4 : 1); g++) {
        const nm::view::MenuRowView w = np_row(2 * g);
        if (!w) continue;
        if (hold_limits) {
            w.flags() = static_cast<u16>((static_cast<u16>(w.flags()) & 0x00FFu) | 0xF000u);
            w.label() = np_label[g];
        }
        const int mn = (g == 0 && pick_all) ? 4 : np_min[g];
        const int v = static_cast<s8>(w.choice());
        if (v > np_max[g]) number_row_put(w, mn, static_cast<s8>(w.value()));
        else if (v < mn) number_row_put(w, np_max[g], static_cast<s8>(w.value()));
    }
}

// After the NUMBER page is confirmed: store the chosen entrant count, ring size,
// interval and starting-four choice back into the menu Rumble settings.
void number_confirm_done_impl() {
    if (!g_sh_ready || !static_cast<s32>(nm::ref<s32>(g_sh.gm_on_addr))) return;
    if (static_cast<s32>(nm::ref<s32>(g_sh.number_by_one_addr))) {
        const nm::view::MenuRowView row = number_row();
        if (row) {
            const int v = static_cast<s8>(static_cast<u8>(row.stored_choice()));
            if (v >= NUMBER_MIN && v <= NUMBER_MAX) nm::ref<s32>(g_sh.gm_size_addr) = v;
        }
        const int sz = static_cast<s32>(nm::ref<s32>(g_sh.gm_size_addr));
        nm::mode_number() = static_cast<s16>(sz < 4 ? 4 : sz);
        nm::pages_number() = static_cast<s8>(sz);
        (void)native::sls_store_team_sizes(1);
    } else {
        const s32 n = static_cast<s16>(nm::mode_number());
        if ((n >> 2) != static_cast<s32>(nm::ref<s32>(g_sh.gm_page_index_addr))) nm::ref<s32>(g_sh.gm_size_addr) = n;
    }
    if (static_cast<s32>(nm::ref<s32>(g_sh.np_rows_up_addr))) {
        for (int g = 1; g < 4; g++) {
            const nm::view::MenuRowView w = np_row(2 * g);
            if (!w || static_cast<u8>(w.flags_hi())) continue;
            const int v = static_cast<s8>(static_cast<u8>(w.stored_choice()));
            if (v < np_min[g] || v > np_max[g] || v == g_np_page_index_was[g]) continue;
            if (g == 1) nm::ref<s32>(g_sh.gm_ring_addr) = v;
            else if (g == 2) nm::ref<s32>(g_sh.gm_interval_addr) = v * 5;
            else nm::ref<s32>(g_sh.gm_start4_addr) = (v != 0) ? 1 : 0;
        }
    }
}

// ---- Finalize Pre/Post & Match Setup ----

// For a Rumble (type flags 0x200 and 0x40000, neither 0x10000 nor 0x20000) with a
// ring of six or more: copies entrants 5..n from the field into the extra match slots
// as CPU wrestlers and raises the match slot count.
void gm_fill_ring() {
    const u32 kind = static_cast<u32>(static_cast<s32>(nm::match_type()));
    if (!(kind & nm::consts::MatchType::kRoyalRumble) ||
        !(kind & nm::consts::MatchType::kMultiPlayLabel8523) ||
        (kind & (nm::consts::MatchType::kMultiPlayLabel8524 | nm::consts::MatchType::kMultiPlayLabel8522))) return;
    s32 n = static_cast<u8>(nm::six_rumble_ring());
    const s32 entrants = static_cast<s16>(nm::mode_number());
    if (n > entrants) n = entrants;
    if (n > NM_SLOTS_CAP) n = NM_SLOTS_CAP;
    if (n < 5 || static_cast<s32>(nm::six_match_count()) >= n) return;
    const P<s32> slot_superstars = nm::ptr<s32>(nm::addr::match_slot_superstars);
    const P<s32> slot_costumes = nm::ptr<s32>(nm::addr::match_slot_costumes);
    const P<s32> slot_controllers = nm::ptr<s32>(nm::addr::match_slot_controllers);
    const P<u16> slot_diff = nm::ptr<u16>(nm::addr::slot_difficulty);
    const P<u16> entrant_ids = nm::ptr<u16>(nm::addr::entrant_ids);
    const P<u8> entrant_costumes = nm::ptr<u8>(nm::addr::entrant_costumes);
    const P<u8> entrant_diff = nm::ptr<u8>(nm::addr::entrant_difficulty);
    for (s32 i = 4; i < n; i++) {
        slot_superstars[i] = static_cast<s32>(static_cast<u16>(entrant_ids[i]));
        slot_costumes[i] = static_cast<s32>(static_cast<u8>(entrant_costumes[i]));
        slot_controllers[i] = 0;
        slot_diff[i] = static_cast<u16>(static_cast<u8>(entrant_diff[i]));
    }
    nm::six_match_count() = n;
}

// Empties every CPU slot beyond the starting two (or four), so those wrestlers enter
// later; slots holding a human player are always kept.
void gm_start() {
    int slots = static_cast<s32>(nm::six_match_count());
    if (slots < 4) slots = 4;
    if (slots > NM_SLOTS_CAP) slots = NM_SLOTS_CAP;
    int keep = static_cast<s32>(nm::ref<s32>(g_sh.gm_start4_addr)) ? 4 : 2;
    const int sz = static_cast<s32>(nm::ref<s32>(g_sh.gm_size_addr));
    if (keep > sz && sz >= NUMBER_MIN) keep = sz;
    const P<s32> slot_superstars = nm::ptr<s32>(nm::addr::match_slot_superstars);
    const P<s32> slot_controllers = nm::ptr<s32>(nm::addr::match_slot_controllers);
    for (int s = 0; s < 4; s++) {
        const s32 pad = static_cast<s32>(slot_controllers[s]);
        if (pad > 0 && s + 1 > keep) keep = s + 1;
    }
    for (int s = keep; s < slots; s++) {
        if (static_cast<s32>(slot_controllers[s]) > 0) continue;
        slot_superstars[s] = -1;
        slot_controllers[s] = -1;
        if (s < 4) nm::ref<u16>(select_pick_addr(static_cast<u32>(s))) = nm::consts::Slots::kEmptySuperstar;
    }
}

// Runs before the game finalizes the select screen. For a menu Rumble it applies the
// ring size and entrant count; for a mod-opened Rumble it records the player's pick
// and fills the remaining picks (a random opponent, or the kept wrestlers on rebuild).
void rr_finalize_pre_impl(void) {
    native::lumberjack_finalize_pre_direct();
    native::survivor_finalize_pre_direct();
    if (!g_sh_ready) return;
    const int rmode = static_cast<s32>(nm::ref<s32>(g_sh.rr_mode_addr));
    const u32 match_type_bits = static_cast<u32>(static_cast<s32>(nm::match_type()));
    if ((rmode == RR_OFF || rmode == RR_START) && static_cast<s32>(nm::ref<s32>(g_sh.gm_on_addr)) &&
        static_cast<s8>(nm::menu_context()) == CONTEXT_RUMBLE &&
        (match_type_bits & nm::consts::MatchType::kRoyalRumble)) {
        if (rmode != RR_OFF) nm::ref<s32>(g_sh.rr_mode_addr) = RR_OFF;
        const int qr = qa_ring();
        nm::six_rumble_ring() = static_cast<u8>(qr ? qr : static_cast<s32>(nm::ref<s32>(g_sh.gm_ring_addr)));
        const int sz = static_cast<s32>(nm::ref<s32>(g_sh.gm_size_addr));
        if (!(match_type_bits & nm::consts::MatchType::kMultiPlayLabel8524)) {
            nm::mode_number() = static_cast<s16>(sz < 4 ? 4 : sz > 40 ? 40 : sz);
        }
        if ((match_type_bits & nm::consts::MatchType::kMultiPlayLabel8522) &&
            !(match_type_bits & (nm::consts::MatchType::kMultiPlayLabel8523 | nm::consts::MatchType::kMultiPlayLabel8524))) {
            rr_fill_random_cpu_picks();
        }
        nm::ref<s32>(g_sh.gm_live_addr) = 2;
        return;
    }
    if (rmode != RR_SELECT) return;
    const u32 pick0 = select_pick_addr(0u);
    const u16 me = static_cast<u16>(nm::ref<u16>(pick0));
    nm::ref<u8>(pick0 + 3u) = 1u;
    const int rebuild = static_cast<s32>(nm::ref<s32>(g_sh.rr_rebuild_addr));
    if (!rebuild && me != nm::consts::Slots::kEmptySuperstar && me < 0x1000u) {
        nm::ref<u16>(g_sh.sp_pick_addr) = me;
        nm::ref<u8>(g_sh.sp_costume_addr) = static_cast<u8>(nm::ref<u8>(pick0 + 2u));
    }
    if (rebuild) {
        const int kept = static_cast<s32>(nm::ref<s32>(g_sh.rr_kept_addr));
        const P<u16> rest = nm::ptr<u16>(g_sh.rr_rest_addr);
        const P<u8> rest_a = nm::ptr<u8>(g_sh.rr_rest_a_addr);
        for (int k = 0; k < kept && k < 3; k++) {
            const u32 p = select_pick_addr(static_cast<u32>(k + 1));
            nm::ref<u16>(p) = static_cast<u16>(rest[k]);
            nm::ref<u8>(p + 2u) = static_cast<u8>(rest_a[k]);
            nm::ref<u8>(p + 3u) = 0u;
        }
        return;
    }
    const u32 p = select_pick_addr(1u);
    nm::ref<u16>(p) = rr_random_superstar(me);
    nm::ref<u8>(p + 2u) = 0u;
    nm::ref<u8>(p + 3u) = 0u;
}

// Runs after the game finalizes the select screen: builds the final entrant list
// (drawing the rest of the field or restoring the remembered one), builds the match
// records and marks which slots start empty.
void rr_finalize_post_impl() {
    native::lumberjack_finalize_post_direct();
    native::survivor_finalize_post_direct();
    if (!g_sh_ready) return;
    const int rmode = static_cast<s32>(nm::ref<s32>(g_sh.rr_mode_addr));
    const P<u16> entrants = nm::ptr<u16>(nm::addr::entrant_ids);
    const P<u8> costumes = nm::ptr<u8>(nm::addr::entrant_costumes);
    const P<u8> levels = nm::ptr<u8>(nm::addr::entrant_difficulty);
    // Menu Rumble path.
    if (static_cast<s32>(nm::ref<s32>(g_sh.gm_live_addr)) == 2 && rmode == RR_OFF) {
        if (logic_config_u32("qa_tags", 0u)) {
            removal_s("tags: game-menu Rumble, set-up bits "); removal_num(static_cast<s32>(nm::match_type()));
            removal_s(", entrants "); removal_num(static_cast<s32>(nm::entrant_list_count()));
            removal_s(" (NUMBER "); removal_num(static_cast<s16>(nm::mode_number()));
            removal_s("), picks' controllers ");
            for (u32 k = 0; k < 4u; k++) {
                removal_num(static_cast<u8>(nm::ref<u8>(select_pick_addr(k) + 3u)));
                removal_s(" ");
            }
            removal_say();
        }
        int w = static_cast<s16>(nm::mode_number());
        if (w < 0 || w > 100) w = 0;
        const u32 match_type_bits = static_cast<u32>(static_cast<s32>(nm::match_type()));
        if ((match_type_bits & nm::consts::MatchType::kMultiPlayLabel8522) && w > 4) w = rr_draw_field_from(4, w);
        const int sz = static_cast<s32>(nm::ref<s32>(g_sh.gm_size_addr));
        if ((match_type_bits & nm::consts::MatchType::kMultiPlayLabel8522) && sz >= NUMBER_MIN && sz < 4 && w > sz) w = sz;
        if (w > 0) {
            for (int i = w; i < 101; i++) entrants[i] = nm::consts::Slots::kEmptySuperstar;
            nm::mode_number() = static_cast<s16>(w);
            nm::entrant_list_count() = w;
        }
        rt_qa_field(w);
        gm_fill_ring();
        gm_start();
        nm::ref<s32>(g_sh.rr_rebuild_addr) = 0;
        nm::ref<s32>(g_sh.rr_num_offset_addr) = 0;
        nm::ref<s32>(g_sh.gm_live_addr) = 1;
        nm::ref<s32>(g_sh.rr_mode_addr) = RR_START;
        return;
    }
    // Mod-opened Rumble path: first compact the list, dropping unused pick places.
    if (rmode != RR_SELECT) return;
    s32 n = static_cast<s16>(nm::mode_number());
    if (n < 1 || n > 100) n = 1;
    int w = 0;
    for (int i = 0; i < n; i++) {
        const u16 id = static_cast<u16>(entrants[i]);
        if (i < 4 && id == nm::consts::Slots::kEmptySuperstar) continue;
        entrants[w] = id;
        costumes[w] = static_cast<u8>(costumes[i]);
        levels[w] = static_cast<u8>(levels[i]);
        w++;
    }
    // Rebuild: player + kept wrestlers + the remembered rest. Otherwise draw a new field.
    if (static_cast<s32>(nm::ref<s32>(g_sh.rr_rebuild_addr))) {
        const int kept = static_cast<s32>(nm::ref<s32>(g_sh.rr_kept_addr));
        const int rest_n = static_cast<s32>(nm::ref<s32>(g_sh.rr_rest_n_addr));
        const P<u16> rest = nm::ptr<u16>(g_sh.rr_rest_addr);
        const P<u8> rest_a = nm::ptr<u8>(g_sh.rr_rest_a_addr);
        const P<u8> rest_b = nm::ptr<u8>(g_sh.rr_rest_b_addr);
        w = 1 + kept;
        for (int i = kept; i < rest_n && w < 100; i++, w++) {
            entrants[w] = static_cast<u16>(rest[i]);
            costumes[w] = static_cast<u8>(rest_a[i]);
            levels[w] = static_cast<u8>(rest_b[i]);
        }
        if (w < 2) w = 2;
        nm::ref<s32>(g_sh.rr_num_offset_addr) = static_cast<s32>(nm::ref<s32>(g_sh.rr_next_cap_addr)) - (1 + kept);
    } else {
        nm::ref<s32>(g_sh.rr_num_offset_addr) = 0;
        const int rsize = static_cast<s32>(nm::ref<s32>(g_sh.rumble_size_addr));
        if (w > rsize) w = rsize;
        w = rr_draw_field(w);
    }
    for (int i = w; i < 101; i++) entrants[i] = nm::consts::Slots::kEmptySuperstar;
    nm::entrant_list_count() = w;
    rm_rumble_field_say(w);
    rt_qa_field(w);
    // Build the match, then blank the slots that have no pick and all extended slots.
    {
        native::hooks_build_match_records();
    }
    const P<s32> slot_superstars = nm::ptr<s32>(nm::addr::match_slot_superstars);
    const P<s32> slot_controllers = nm::ptr<s32>(nm::addr::match_slot_controllers);
    for (u32 s = 0; s < 4u; s++) {
        if (static_cast<u16>(nm::ref<u16>(select_pick_addr(s))) == nm::consts::Slots::kEmptySuperstar) {
            slot_controllers[static_cast<s32>(s)] = -1;
        }
    }
    const s32 mc = static_cast<s32>(nm::six_match_count());
    if (mc >= 6) {
        for (s32 s = 4; s < mc && s < NM_SLOTS_CAP; s++) {
            slot_superstars[s] = -1;
            slot_controllers[s] = -1;
        }
    }
    nm::ref<s32>(g_sh.rr_mode_addr) = RR_START;
}

void rr_clear_takeovers_impl();
void rr_prefetch_reset_state();
void rr_prefetch_step(int slots);

// Runs at match set-up for a Rumble: links the present wrestlers as each other's
// targets, parks the absent slots as eliminated CPU entries, resets the entrant timer
// and switches the state machine to live.
void rr_match_setup_impl(void) {
    native::slots_setup_direct();
    if (!g_sh_ready) return;
    const int rmode = static_cast<s32>(nm::ref<s32>(g_sh.rr_mode_addr));
    const int gmlive = static_cast<s32>(nm::ref<s32>(g_sh.gm_live_addr));
    if (rmode != RR_START && !(gmlive == 1 && rmode == RR_OFF)) return;
    if (!(static_cast<u32>(static_cast<s32>(nm::match_flags())) & nm::consts::MatchFlags::kEntrantRotation)) {
        nm::ref<s32>(g_sh.rr_mode_addr) = RR_OFF;
        return;
    }
    int in[NM_SLOTS_CAP];
    int n = 0;
    const int slots = nm_slots();
    for (int s = 0; s < slots; s++) if (!rr_absent(s)) in[n++] = s;
    nm::rumble_next_entrant() = n;
    for (int k = 0; k < n; k++) wrestler(in[k]).target_slot() = in[(k + 1) % n];
    // With just the first two slots present, move slot 1 to another start spot and
    // turn the two to face each other.
    if (n == 2 && in[0] == 0 && in[1] == 1) {
        const nm::view::WrestlerView w1 = wrestler(1);
        w1.x() = static_cast<f32>(static_cast<s16>(nm::ref<s16>(nm::addr::multi_man_start_spot_x + 3u * 4u)));
        w1.z() = static_cast<f32>(static_cast<s16>(nm::ref<s16>(nm::addr::multi_man_start_spot_z + 3u * 4u)));
        for (int k = 0; k < 2; k++) {
            const nm::view::WrestlerView wk = wrestler(k);
            const nm::view::WrestlerView wo = wrestler(k ^ 1);
            wk.facing() = native::math_angle_to(
                static_cast<s32>(wk.field_ptr<f32>(nm::field::Wrestler::x).a),
                static_cast<s32>(wo.field_ptr<f32>(nm::field::Wrestler::x).a));
        }
    }
    // Absent slots: not active, flagged out, CPU controlled, model remembered as 1.
    const P<s32> slot_controllers = nm::ptr<s32>(nm::addr::match_slot_controllers);
    const P<u16> rr_models = nm::ptr<u16>(g_sh.rr_model_addr);
    for (int s = 0; s < slots; s++) {
        if (!rr_absent(s)) continue;
        const nm::view::WrestlerView w = wrestler(s);
        w.control_flags() = static_cast<u8>(static_cast<u8>(w.control_flags()) & ~nm::consts::WrestlerFlags::ControlFlags::kInPlay);
        w.match_flags() = static_cast<u16>(static_cast<u16>(w.match_flags()) | nm::consts::WrestlerFlags::SlotMatchFlags::kEliminated);
        slot_controllers[s] = 0;
        if (s < 4) nm::match_flags() = static_cast<s32>(static_cast<u32>(static_cast<s32>(nm::match_flags())) | (1u << s));
        w.control_flags() = static_cast<u8>(static_cast<u8>(w.control_flags()) | nm::consts::WrestlerFlags::ControlFlags::kBit08);
        rr_models[s] = 1u;
    }
    nm::menu_context() = CONTEXT_RUMBLE;
    nm::ref<s32>(g_sh.rr_called_addr) = 0;
    nm::ref<s32>(g_sh.rr_due_addr) = 0;
    const int rebuild = static_cast<s32>(nm::ref<s32>(g_sh.rr_rebuild_addr));
    const int t0 = static_cast<s32>(nm::ref<s32>(g_sh.rr_time0_addr));
    nm::ref<s32>(g_sh.rr_last_call_addr) = (rebuild ? -t0 : 0) - RR_COUNTDOWN;
    nm::ref<s32>(g_sh.rr_rebuild_addr) = 0;
    nm::ref<s32>(g_sh.rr_player_out_addr) = 0;
    nm::ref<s32>(g_sh.rr_players_over_addr) = 0;
    nm::ref<s32>(g_sh.rr_reelim_slot_addr) = -1;
    nm::ref<s32>(g_sh.rr_restore_due_addr) = 0;
    nm::ref<s32>(g_sh.rr_walk_in_addr) = 0;
    nm::ref<s32>(g_sh.rr_walk_slot_addr) = -1;
    nm::ref<u32>(g_sh.rr_walk_rule_addr) = 0u;
    rr_exit_reset_all();
    rr_clear_takeovers_impl();
    nm::ref<s32>(g_sh.rr_mode_addr) = RR_LIVE;
    rr_prefetch_reset_state();
    // Kick off off-thread preloading of Entrants #2/#3/#4 immediately at match setup
    // so they are already warm before Entrant #1 finishes walking to the ring!
    rr_prefetch_step(nm_slots());
}

// ---- Live Royal Rumble Runtime ----

void rr_walk_cpu(int s, int on);

// ---- Royal Rumble Async Entrant Preloader (QA7 #9) ----
// Keeps the next 3 upcoming Rumble entrants continuously preloaded off-thread (exact ID + costume:
// LowModel .bin files, Rice/Jabo hi-res PNGs, moveset/animations, WWE '13 .w13w models) and pre-seats
// the immediate next entrant on the game thread once its metadata is warm in RAM -> zero entry hitch!
uint64_t g_rr_prefetch_sig = 0u;
u16 g_rr_preseated_id = 0u;

void rr_prefetch_reset_state() {
    g_rr_prefetch_sig = 0u;
    g_rr_preseated_id = 0u;
}

void rr_prefetch_clear() {
    if (g_rr_prefetch_sig != 0u) {
        g_rr_prefetch_sig = 0u;
        g_rr_preseated_id = 0u;
        arcade_wrestlers_prefetch_match(nullptr, nullptr, 0, nullptr, 0);
    }
}

void rr_prefetch_step(int slots) {
    // Pure QA benchmark opt-out (only active when WCW_QA_PERF=1 AND WCW_QA_RR_NO_PREFETCH=1) to measure before/after frame times.
    static const bool s_qa_no_prefetch = (std::getenv("WCW_QA_PERF") != nullptr && std::getenv("WCW_QA_RR_NO_PREFETCH") != nullptr);
    if (s_qa_no_prefetch) return;
    const s32 total = static_cast<s32>(nm::rumble_entrant_count());
    const s32 next = static_cast<s32>(nm::rumble_next_entrant());
    const P<u16> ids = nm::ptr<u16>(nm::addr::entrant_ids);
    const P<u8> costs = nm::ptr<u8>(nm::addr::entrant_costumes);

    u16 up_ids[8]{};
    int8_t up_costs[8]{};
    size_t up_n = 0;
    auto push_up = [&](u16 raw_id, int8_t c) {
        const u16 id = static_cast<u16>(raw_id & 0x0FFFu);
        if (!id || id >= 0x1000u || up_n >= 8) return;
        for (size_t k = 0; k < up_n; ++k) if (up_ids[k] == id && up_costs[k] == (c & 3)) return;
        up_ids[up_n] = id;
        up_costs[up_n] = static_cast<int8_t>(c & 3);
        up_n++;
    };

    // Keep any currently-spawning replacement entrant (kReplacementQueued) at the HEAD of the prefetch list
    // so incrementing rumble_next_entrant never cancels their in-flight preload before their model finishes loading!
    for (int s = 0; s < slots; ++s) {
        if (rr_absent(s)) continue;
        const nm::view::WrestlerView ws = wrestler(s);
        if (static_cast<u8>(ws.run_in_bits()) & nm::consts::WrestlerFlags::RunInBits::kReplacementQueued) {
            const s32 ri = static_cast<s32>(static_cast<u8>(ws.rumble_index()));
            if (ri >= 0 && ri < total) {
                push_up(ids[ri], static_cast<int8_t>(costs[ri] & 3u));
            } else {
                push_up(static_cast<u16>(ws.superstar()), static_cast<int8_t>(static_cast<u8>(nm::ptr<u8>(nm::addr::match_slot_costumes)[s]) & 3u));
            }
        }
    }

    // Standard Rumble queue: preload the next 4 upcoming entrants in order.
    if (next >= 0 && next < total) {
        const s32 lim = std::min<s32>(total, next + 4);
        for (s32 idx = next; idx < lim; ++idx) {
            push_up(ids[idx], static_cast<int8_t>(costs[idx] & 3u));
        }
    }
    // Team/Survivor Rumbles: also look ahead to each active slot's next queued teammate.
    if ((static_cast<u32>(static_cast<s32>(nm::match_flags())) & nm::consts::MatchFlags::kTeamSizesActive) != 0u) {
        for (int s = 0; s < slots && up_n < 8; ++s) {
            if (rr_absent(s)) continue;
            const s32 ri = static_cast<s32>(wrestler(s).rumble_index()) + 1;
            if (ri > 0 && ri < total) {
                push_up(ids[ri], static_cast<int8_t>(costs[ri] & 3u));
            }
        }
    }

    // Active slots pinned so their LowModels are never evicted while in the ring/exiting.
    u16 pin_ids[16]{};
    size_t pin_n = 0;
    for (int s = 0; s < slots && pin_n < 16; ++s) {
        if (rr_absent(s)) continue;
        const u16 sid = static_cast<u16>(wrestler(s).superstar());
        if (sid > 0 && sid < 0x1000u) pin_ids[pin_n++] = sid;
    }

    uint64_t sig = 14695981039346656037ull;
    auto mix = [&](uint64_t v) { sig ^= v; sig *= 1099511628211ull; };
    mix(static_cast<uint64_t>(up_n));
    for (size_t i = 0; i < up_n; ++i) mix((uint64_t(up_ids[i]) << 4) | uint64_t(up_costs[i] & 3));
    mix(static_cast<uint64_t>(pin_n));
    for (size_t i = 0; i < pin_n; ++i) mix(pin_ids[i]);

    if (sig != g_rr_prefetch_sig) {
        g_rr_prefetch_sig = sig;
        arcade_wrestlers_prefetch_match(up_ids, up_costs, up_n, pin_ids, pin_n);
    }
    // Once the immediate next entrant's metadata is warmed in RAM, pre-seat it cleanly on the game thread.
    if (up_n > 0 && up_ids[0] != g_rr_preseated_id && arcade_wrestlers_is_meta_ready(up_ids[0])) {
        native::roster_preseat_id(up_ids[0]);
        g_rr_preseated_id = up_ids[0];
    }
}

// Pending human controller takeovers when Royal Rumble ON ELIMINATION == NEXT ENTRANT (mode 2).
struct RrTakeoverEntry {
    s32 pad = 0;
    s32 ctrl = 0;
};
RrTakeoverEntry g_rr_takeover_q[8]{};
int g_rr_takeover_n = 0;

void rr_clear_takeovers_impl() {
    g_rr_takeover_n = 0;
}

bool rr_queue_takeover_impl(s32 s) {
    if (!g_sh_ready || !rr_live() || s < 0 || s >= nm_slots()) return false;
    if (static_cast<s32>(nm::rumble_next_entrant()) >= static_cast<s32>(nm::rumble_entrant_count())) return false;
    const P<s32> pads = nm::ptr<s32>(nm::addr::match_slot_controllers);
    const P<s32> ctrls = nm::ptr<s32>(nm::addr::slot_controllers_in_match);
    const s32 pad = static_cast<s32>(pads[s]);
    if (pad < 1 || pad > 4) return false;
    const s32 ctrl = static_cast<s32>(ctrls[s]);
    if (g_rr_takeover_n < 8) {
        g_rr_takeover_q[g_rr_takeover_n++] = { pad, ctrl };
    }
    // Release the eliminated slot to CPU control so it walks up the ramp and returns cleanly to the CPU pool.
    pads[s] = 0;
    ctrls[s] = 0;
    rr_walk_cpu(s, 1);
    return true;
}

// Takes an eliminated wrestler out of the arena: remembers and clears his superstar id,
// drops him from the camera list and hides the model.
void rr_leave(int s) {
    static const bool s_rr_exit_qa = (std::getenv("WCW_QA_STATE") != nullptr);
    const nm::view::WrestlerView w = wrestler(s);
    if (s_rr_exit_qa && g_rr_exit[s] != RR_EXIT_NONE) {
        std::fprintf(stderr, "[rr_exit] leave slot=%d id=0x%04X state=%d exit=%d pos=(%.1f,%.1f) elapsed=%ds stall=%d\n",
                     s, static_cast<unsigned>(static_cast<u16>(w.superstar())),
                     static_cast<int>(w.state()), g_rr_exit[s],
                     static_cast<double>(static_cast<f32>(w.x())),
                     static_cast<double>(static_cast<f32>(w.z())),
                     rr_clock() - g_rr_exit_start_s[s], g_rr_exit_stall[s]);
    }
    const nm::view::AiRecordView ai(static_cast<u32>(nm::addr::ai_records) + static_cast<u32>(s) * 0xB0u);
    ai.buttons_held() = 0u;
    ai.buttons_pressed() = 0u;
    rr_exit_reset(s);
    nm::ptr<u16>(g_sh.rr_model_addr)[s] = static_cast<u16>(w.superstar());
    w.superstar() = nm::consts::Slots::kEmptySuperstar;
    nm::ptr<u16>(nm::addr::match_slot_entrants)[s] = nm::consts::Slots::kEmptySuperstar;
    // In SPECTATE mode (mode 1), once an eliminated human has walked backstage, release their
    // slot back into the CPU recycling pool so all 30 entrants can still enter normally.
    if (native::logic_rumble_elim_mode() == 1 && !rr_cpu(s)) {
        nm::ptr<s32>(nm::addr::match_slot_controllers)[s] = 0;
        nm::ptr<s32>(nm::addr::slot_controllers_in_match)[s] = 0;
        rr_walk_cpu(s, 1);
    }
    native::gta_show_model(s, 0);
}

// Brings an absent slot back so it can be reused: restores the superstar id and puts the
// wrestler in the out-of-ring, eliminated state.
void rr_return(int s) {
    rr_exit_reset(s);
    const nm::view::WrestlerView w = wrestler(s);
    w.superstar() = static_cast<u16>(nm::ptr<u16>(g_sh.rr_model_addr)[s]);
    w.state() = static_cast<s32>(nm::consts::WrestlerStateId::kIdle);
    w.phase() = 0;
    w.area_bits() = nm::consts::WrestlerFlags::AreaBits::kBit2;
    w.match_flags() = static_cast<u16>(static_cast<u16>(w.match_flags()) | nm::consts::WrestlerFlags::SlotMatchFlags::kEliminated);
}

// Pad inputs that steer an outside wrestler clear of the corner zone, approach the apron,
// and slide under the bottom rope back into the ring (C-Down + inward D-pad).
inline u16 rr_climb_in_buttons(int s, u32 ticks) {
    const nm::view::WrestlerView w = wrestler(s);
    const float x = static_cast<f32>(w.x());
    const float z = static_cast<f32>(w.z());
    const bool along_x = rr_absf(x) < rr_absf(z);
    const float across = along_x ? rr_absf(z) : rr_absf(x);
    const float along  = along_x ? x : z;
    const float sg     = (along_x ? z : x) >= 0.0f ? 1.0f : -1.0f;
    const u16 inward   = along_x ? (sg > 0.0f ? 0x0400u : 0x0800u) : (sg > 0.0f ? 0x0200u : 0x0100u);
    const u16 area     = static_cast<u16>(w.area_bits());
    // On the apron (bit 1 = 0x2): press inward + pulsed C-Down to step through the ropes into the ring.
    if (area & 2u) {
        return static_cast<u16>(inward | (((ticks & 7u) < 5u) ? 0x0004u : 0u));
    }
    // Clear the ring corner posts before approaching the apron side.
    if (rr_absf(along) > RR_SIDE_ALONG) {
        const float t_al = (along > 0.0f) ? (RR_SIDE_ALONG - 25.0f) : -(RR_SIDE_ALONG - 25.0f);
        const float t_ac = sg * (across > 410.0f ? across : 410.0f);
        return rr_exit_dpad_to((along_x ? t_al : t_ac) - x, (along_x ? t_ac : t_al) - z);
    }
    // Walk up against the apron, then press inward + pulsed C-Down to slide under the ropes.
    if (across > RR_APRON_DIST + 45.0f) return inward;
    return static_cast<u16>(inward | (((ticks & 7u) < 5u) ? 0x0004u : 0u));
}

// Pad inputs to hop off the apron back down to the ringside floor.
inline u16 rr_apron_drop_buttons(int s, u32 ticks) {
    const nm::view::WrestlerView w = wrestler(s);
    const float x = static_cast<f32>(w.x());
    const float z = static_cast<f32>(w.z());
    const bool along_x = rr_absf(x) < rr_absf(z);
    const float sg = (along_x ? z : x) >= 0.0f ? 1.0f : -1.0f;
    const u16 outward = along_x ? (sg > 0.0f ? 0x0800u : 0x0400u) : (sg > 0.0f ? 0x0100u : 0x0200u);
    return static_cast<u16>(outward | (((ticks & 7u) < 5u) ? 0x0004u : 0u));
}

// Computes the next waypoint for an eliminated wrestler walking around the ring and up the entrance ramp.
void rr_exit_waypoint(int s, float* tx, float* tz) {
    const nm::view::WrestlerView w = wrestler(s);
    const float x = static_cast<f32>(w.x());
    const float z = static_cast<f32>(w.z());
    const float sx = (x < 0.0f) ? -1.0f : 1.0f;
    if (arcade_arenas_no_stage()) {
        *tx = sx * 560.0f;
        *tz = (z > 0.0f) ? 580.0f : -520.0f;
        return;
    }
    const float lane_x = (s & 1) ? 42.0f : -42.0f;
    if (z > RR_AISLE_Z - 60.0f) {
        *tx = lane_x;
        *tz = RR_BACK_Z + 100.0f;
        return;
    }
    if (z > 380.0f) {
        *tx = lane_x;
        *tz = RR_AISLE_Z;
        return;
    }
    if (rr_absf(x) > 380.0f) {
        *tx = sx * 470.0f;
        *tz = 470.0f;
        return;
    }
    *tx = sx * 470.0f;
    *tz = z;
}

// Issues one native AI walk leg (plan 60) toward (tx, tz), mirroring Survivor Series's exit steering.
void rr_exit_give_leg(int s, nm::view::AiRecordView ai, float tx, float tz) {
    const nm::view::WrestlerView w = wrestler(s);
    const float dx = tx - static_cast<f32>(w.x());
    const float dz = tz - static_cast<f32>(w.z());
    const u16 dp = rr_exit_dpad_to(dx, dz);
    if (!dp) {
        ai.plan() = RR_P_WAIT;
        ai.plan_step() = 0;
        ai.plan_substep() = 0;
        ai.target_state_at_plan() = 0;
        ai.ai_flags() = static_cast<u8>((static_cast<u8>(ai.ai_flags()) & 0xFCu) | 1u);
        nm::ptr<u16>(nm::addr::cpu_same_plan_timers)[s] = 0u;
        return;
    }
    int steps = static_cast<int>(rr_sqrtf(dx * dx + dz * dz) / 3.5f);
    if (steps < 12) steps = 12;
    else if (steps > 40) steps = 40;
    ai.plan() = RR_P_WALK;
    ai.plan_step() = 1;
    ai.plan_substep() = 0;
    ai.target_state_at_plan() = 0;
    ai.ai_flags() = static_cast<u8>((static_cast<u8>(ai.ai_flags()) & 0xFCu) | 1u);
    nm::ptr<u16>(nm::addr::cpu_same_plan_timers)[s] = 0u;
    ai.built_buttons() = dp;
    ai.step_counter() = steps;
}

// True if `s` is an eliminated Royal Rumble wrestler managed by the exit / revenge state machine.
bool rr_should_exit_walk(int s) {
    if (!g_sh_ready || !rr_live() || s < 0 || s >= nm_slots()) return false;
    const int reelim = static_cast<s32>(nm::ref<s32>(g_sh.rr_reelim_slot_addr));
    if (!rr_out(s) || rr_cont_held(s) || s == reelim) return false;
    return true;
}

// Records the eliminator slot when a Rumble participant is eliminated.
void rr_on_eliminated_impl(s32 loser_slot, s32 eliminator_slot) {
    if (!g_sh_ready || !rr_live()) return;
    const int slots = nm_slots();
    if (loser_slot < 0 || loser_slot >= slots) return;
    int elim = eliminator_slot;
    if (elim < 0 || elim >= slots || elim == loser_slot || !rr_in(elim)) {
        const s32 tg = static_cast<s32>(wrestler(loser_slot).target_slot());
        if (tg >= 0 && tg < slots && tg != loser_slot && rr_in(tg)) {
            elim = tg;
        } else {
            elim = -1;
        }
    }
    g_rr_elim_by[loser_slot] = elim;
    g_rr_rev_rolled[loser_slot] = 0u;
    g_rr_rev_hit_special[loser_slot] = 0u;
}

// Called from crowd_move on every landed move impact: marks revenge complete when the
// frustrated wrestler delivers their special/finisher to their eliminator.
void rr_on_move_hit_impl(s32 attacker_slot, s32 victim_slot, s32 is_special) {
    if (!g_sh_ready || !rr_live() || is_special == 0) return;
    const int slots = nm_slots();
    if (attacker_slot < 0 || attacker_slot >= slots) return;
    if (g_rr_exit[attacker_slot] != RR_EXIT_REV_FIGHT) return;
    const int elim = g_rr_elim_by[attacker_slot];
    if (elim >= 0 && victim_slot != elim) return;
    g_rr_rev_hit_special[attacker_slot] = 1u;
    if (rr_exit_qa_enabled()) {
        const nm::view::WrestlerView atk = wrestler(attacker_slot);
        std::fprintf(stderr, "[rr_exit] revenge_hit_special slot=%d on elim=%d mv=0x%X f8c=0x%X t=%ds\n",
                     attacker_slot, victim_slot,
                     static_cast<unsigned>(static_cast<u16>(atk.move_index())),
                     static_cast<unsigned>(static_cast<u16>(atk.flags_8c())),
                     rr_clock());
    }
}

// Allows a frustrated eliminated wrestler to slide back into the ring during their revenge spot.
int rr_revenge_may_enter_impl(s32 slot) {
    if (!g_sh_ready || !rr_live() || slot < 0 || slot >= nm_slots()) return 0;
    return (g_rr_exit[slot] == RR_EXIT_REV_ENTER || g_rr_exit[slot] == RR_EXIT_REV_FIGHT) ? 1 : 0;
}

// True while a frustrated eliminated wrestler is actively fighting inside the ring for revenge.
int rr_revenge_fighting_impl(s32 slot) {
    if (!g_sh_ready || !rr_live() || slot < 0 || slot >= nm_slots()) return 0;
    if (g_rr_exit[slot] != RR_EXIT_REV_FIGHT) return 0;
    return ((static_cast<u16>(wrestler(slot).area_bits()) & nm::consts::WrestlerFlags::AreaBits::kBit0) != 0u) ? 1 : 0;
}

// Returns the active in-ring eliminator slot targeted by a revenge fighter, or -1 if unavailable.
s32 rr_revenge_target_impl(s32 slot) {
    if (!rr_revenge_fighting_impl(slot)) return -1;
    const int elim = g_rr_elim_by[slot];
    if (elim < 0 || elim >= nm_slots() || !rr_in(elim)) return -1;
    if ((static_cast<u16>(wrestler(elim).area_bits()) & nm::consts::WrestlerFlags::AreaBits::kBit0) == 0u) return -1;
    return elim;
}

// Checks whether an eliminated wrestler who just stood up outside is eligible for the 5%
// frustrated revenge return against their eliminator.
bool rr_try_start_revenge(int s, nm::view::WrestlerView w) {
    if (g_rr_rev_rolled[s]) return false;
    g_rr_rev_rolled[s] = 1u;
    if (static_cast<s16>(nm::result_up()) != 0 || static_cast<s8>(nm::match_done()) != 0) return false;
    if (static_cast<u32>(static_cast<s32>(nm::match_flags())) & nm::consts::MatchFlags::kSteelCage) return false;
    const int slots = nm_slots();
    int elim = g_rr_elim_by[s];
    if (elim < 0 || elim >= slots || elim == s || !rr_in(elim) ||
        !(static_cast<u16>(wrestler(elim).area_bits()) & nm::consts::WrestlerFlags::AreaBits::kBit0)) {
        // Fallback: if eliminator wasn't recorded, check if their last target is still active in-ring.
        const s32 tg = static_cast<s32>(w.target_slot());
        if (tg >= 0 && tg < slots && tg != s && rr_in(tg) &&
            (static_cast<u16>(wrestler(tg).area_bits()) & nm::consts::WrestlerFlags::AreaBits::kBit0)) {
            elim = tg;
            g_rr_elim_by[s] = elim;
        } else {
            return false;
        }
    }
    // Keep final-winner celebration clean: require at least 2 active wrestlers or entrants still pending.
    int active_in = 0;
    for (int k = 0; k < slots; k++) if (rr_in(k)) active_in++;
    const bool more_coming = static_cast<s32>(nm::rumble_next_entrant()) < static_cast<s32>(nm::rumble_entrant_count());
    if (active_in < 2 && !more_coming) return false;

    const u32 pct = rr_revenge_chance_pct();
    if (pct == 0u || (pct < 100u && (rng_impl() % 100u) >= pct)) return false;

    rr_revenge_arm_special(w, true);
    w.target_slot() = elim;
    g_rr_exit[s] = RR_EXIT_REV_ENTER;
    g_rr_rev_enter_s[s] = rr_clock();
    g_rr_rev_hit_special[s] = 0u;
    g_rr_rev_ticks[s] = 0u;
    if (rr_exit_qa_enabled()) {
        std::fprintf(stderr, "[rr_exit] revenge_start slot=%d id=0x%04X elim=%d pos=(%.1f,%.1f) t=%ds\n",
                     s, static_cast<unsigned>(static_cast<u16>(w.superstar())), elim,
                     static_cast<double>(static_cast<f32>(w.x())),
                     static_cast<double>(static_cast<f32>(w.z())), g_rr_rev_enter_s[s]);
    }
    return true;
}

// Transitions a revenge wrestler into RR_EXIT_REV_LEAVE (waiting for any active damage/knockdown
// animation to play out naturally before leaving the ring and walking up the ramp).
void rr_begin_revenge_leave(int s, nm::view::WrestlerView w, const char* reason) {
    rr_revenge_clear_special(w);
    g_rr_exit[s] = RR_EXIT_REV_LEAVE;
    g_rr_rev_leave_s[s] = rr_clock();
    g_rr_rev_ticks[s] = 0u;
    g_rr_rev_hold[s] = 0u;
    if (rr_exit_qa_enabled()) {
        std::fprintf(stderr, "[rr_exit] revenge_leave slot=%d reason=%s state=%d area=0x%X t=%ds\n",
                     s, reason ? reason : "done", static_cast<int>(w.state()),
                     static_cast<unsigned>(static_cast<u16>(w.area_bits())), g_rr_rev_leave_s[s]);
    }
}

// Transitions a slot into RR_EXIT_WALK (walking around the ring and up the ramp).
void rr_begin_ramp_walk(int s, nm::view::WrestlerView w, s32 st) {
    g_rr_exit[s] = RR_EXIT_WALK;
    g_rr_exit_start_s[s] = rr_clock();
    g_rr_exit_walk_s[s] = g_rr_exit_start_s[s];
    g_rr_exit_stall[s] = 0;
    g_rr_exit_last_x[s] = static_cast<f32>(w.x());
    g_rr_exit_last_z[s] = static_cast<f32>(w.z());
    if (rr_exit_qa_enabled()) {
        std::fprintf(stderr, "[rr_exit] walk slot=%d id=0x%04X state=%d pos=(%.1f,%.1f) t=%ds\n",
                     s, static_cast<unsigned>(static_cast<u16>(w.superstar())),
                     static_cast<int>(st),
                     static_cast<double>(g_rr_exit_last_x[s]),
                     static_cast<double>(g_rr_exit_last_z[s]), g_rr_exit_walk_s[s]);
    }
}

// Pre-CPU hook: handles natural recovery, 5% frustrated revenge return (climb in -> fight with
// SPECIAL -> wait for damage recovery -> leave ring), and Survivor-Series-style ramp walk-out.
void rr_exit_cpu_pre_impl(s32 s) {
    if (!rr_should_exit_walk(s)) return;
    const nm::view::WrestlerView w = wrestler(s);
    const u16 area = static_cast<u16>(w.area_bits());
    const bool in_ring = (area & nm::consts::WrestlerFlags::AreaBits::kBit0) != 0u;
    const bool on_apron = (area & 2u) != 0u;
    const bool outside = (area & nm::consts::WrestlerFlags::AreaBits::kBit2) != 0u;
    const s32 st = static_cast<s32>(w.state());
    const nm::view::AiRecordView ai(static_cast<u32>(nm::addr::ai_records) + static_cast<u32>(s) * 0xB0u);
    const s32 t = rr_clock();

    // 1. Frustrated revenge: climbing back into the ring.
    if (g_rr_exit[s] == RR_EXIT_REV_ENTER) {
        if (in_ring) {
            const s32 dur = RR_REV_MIN_S + static_cast<s32>(rng_impl() % static_cast<u32>(RR_REV_MAX_S - RR_REV_MIN_S + 1));
            g_rr_exit[s] = RR_EXIT_REV_FIGHT;
            g_rr_rev_deadline_s[s] = t + dur;
            g_rr_rev_ticks[s] = 0u;
            const int elim = g_rr_elim_by[s];
            if (elim >= 0 && elim < nm_slots() && rr_in(elim)) w.target_slot() = elim;
            ai.plan() = 0;
            ai.plan_step() = 0;
            if (rr_exit_qa_enabled()) {
                std::fprintf(stderr, "[rr_exit] revenge_in_ring slot=%d elim=%d dur=%ds t=%ds\n",
                             s, elim, dur, t);
            }
            return;
        }
        const int elim = g_rr_elim_by[s];
        const bool elim_ok = (elim >= 0 && elim < nm_slots() && rr_in(elim) &&
                              (static_cast<u16>(wrestler(elim).area_bits()) & nm::consts::WrestlerFlags::AreaBits::kBit0) != 0u);
        if (!elim_ok || (t - g_rr_rev_enter_s[s]) >= RR_REV_ENTER_MAX_S ||
            static_cast<s16>(nm::result_up()) != 0 || static_cast<s8>(nm::match_done()) != 0) {
            rr_revenge_clear_special(w);
            if (outside && st <= static_cast<s32>(nm::consts::WrestlerStateId::kRunning)) {
                rr_begin_ramp_walk(s, w, st);
            } else {
                rr_begin_revenge_leave(s, w, "enter_abort");
            }
            return;
        }
        rr_revenge_arm_special(w, false);
        if (static_cast<s32>(w.target_slot()) != elim) w.target_slot() = elim;
        g_rr_rev_ticks[s]++;
        // Wait while sliding under ropes or knocked down; steer with plan 55 + post pad override when standing/walking.
        if (st <= static_cast<s32>(nm::consts::WrestlerStateId::kRunning) || st == 79) {
            ai.plan() = RR_P_WAIT;
            ai.plan_step() = 0;
        }
        return;
    }

    // 2. Frustrated revenge: fighting inside the ring for 1-2 minutes trying to deliver SPECIAL.
    if (g_rr_exit[s] == RR_EXIT_REV_FIGHT) {
        if (outside) {
            // Thrown back out to the floor: let knockdown/recovery play out naturally, then walk up the ramp.
            rr_revenge_clear_special(w);
            g_rr_exit[s] = RR_EXIT_DOWN;
            g_rr_exit_start_s[s] = t;
            g_rr_exit_walk_s[s] = -1;
            if (rr_exit_qa_enabled()) {
                std::fprintf(stderr, "[rr_exit] revenge_thrown_out slot=%d state=%d pos=(%.1f,%.1f) t=%ds\n",
                             s, static_cast<int>(st),
                             static_cast<double>(static_cast<f32>(w.x())),
                             static_cast<double>(static_cast<f32>(w.z())), t);
            }
            return;
        }
        const int elim = g_rr_elim_by[s];
        const bool elim_ok = (elim >= 0 && elim < nm_slots() && rr_in(elim));
        if (g_rr_rev_hit_special[s]) {
            rr_begin_revenge_leave(s, w, "hit_special");
            return;
        }
        if (t >= g_rr_rev_deadline_s[s]) {
            rr_begin_revenge_leave(s, w, "timeout");
            return;
        }
        if (!elim_ok || static_cast<s16>(nm::result_up()) != 0 || static_cast<s8>(nm::match_done()) != 0) {
            rr_begin_revenge_leave(s, w, elim_ok ? "match_over" : "elim_out");
            return;
        }
        // Keep SPECIAL armed until landed or time runs out, and periodically refocus on the eliminator
        // when standing idle while still allowing full stock combat against anyone offering resistance.
        if (!(static_cast<u8>(w.meter_flags()) & 4u) || static_cast<u16>(w.special_timer()) < 120u) {
            rr_revenge_arm_special(w, false);
        }
        g_rr_rev_ticks[s]++;
        if (st == static_cast<s32>(nm::consts::WrestlerStateId::kIdle) &&
            static_cast<s32>(w.target_slot()) != elim &&
            (static_cast<u16>(wrestler(elim).area_bits()) & nm::consts::WrestlerFlags::AreaBits::kBit0) != 0u &&
            (g_rr_rev_ticks[s] % 45u) == 0u) {
            w.target_slot() = elim;
        }
        return;
    }

    // 3. Revenge finished: let any damage, knockdown, KO, or active move finish naturally,
    //    then leave the ring (state 150) and walk up the entrance ramp.
    if (g_rr_exit[s] == RR_EXIT_REV_LEAVE) {
        if (outside) {
            if (st > static_cast<s32>(nm::consts::WrestlerStateId::kRunning)) return; // finish floor recovery first
            rr_begin_ramp_walk(s, w, st);
            // Fall through below to start the first ramp walk leg immediately.
        } else {
            // While knocked down, taking a move, KO'd, finishing a finisher, or already walking to ropes (150): hands off!
            if (st > static_cast<s32>(nm::consts::WrestlerStateId::kRunning)) return;
            if (static_cast<s32>(w.target_slot()) != s) w.target_slot() = s;
            ai.plan() = RR_P_WAIT;
            ai.plan_step() = 0;
            ai.buttons_held() = 0u;
            ai.buttons_pressed() = 0u;
            if (in_ring) {
                native::wh_change_state(static_cast<s32>(w.addr()), RR_ST_LEAVE_RING);
            } else if (on_apron) {
                g_rr_rev_ticks[s]++;
            }
            return;
        }
    }

    // 4. Standard elimination on the floor: wait for knockdown/lying (state 49) & stumble-up to finish.
    if (!outside) return;
    if (st > static_cast<s32>(nm::consts::WrestlerStateId::kRunning)) return;

    if (g_rr_exit[s] != RR_EXIT_WALK) {
        // First frame back on feet after elimination: 5% chance to get frustrated and return with SPECIAL!
        if (rr_try_start_revenge(s, w)) {
            ai.plan() = RR_P_WAIT;
            ai.plan_step() = 0;
            return;
        }
        rr_begin_ramp_walk(s, w, st);
    }
    if (static_cast<s32>(w.target_slot()) != s) w.target_slot() = s;

    const float x = static_cast<f32>(w.x());
    const float z = static_cast<f32>(w.z());
    const bool no_stage = arcade_arenas_no_stage();
    const bool reached = no_stage ? (z > RR_NOSTAGE_Z || rr_absf(x) > 520.0f) : (z > RR_BACK_Z);
    if (reached) {
        ai.plan() = RR_P_WAIT;
        ai.plan_step() = 0;
        ai.buttons_held() = 0u;
        ai.buttons_pressed() = 0u;
        return;
    }

    // Track whether the wrestler is making progress so a corner/stairs snag can be steered around.
    if (rr_absf(x - g_rr_exit_last_x[s]) + rr_absf(z - g_rr_exit_last_z[s]) > 6.0f) {
        g_rr_exit_stall[s] = 0;
        g_rr_exit_last_x[s] = x;
        g_rr_exit_last_z[s] = z;
    } else {
        g_rr_exit_stall[s]++;
    }

    if (static_cast<s32>(ai.plan()) == RR_P_WALK &&
        static_cast<s32>(ai.plan_step()) == 1 &&
        static_cast<s32>(ai.step_counter()) > 0 &&
        g_rr_exit_stall[s] != 45) {
        return;
    }
    float tx = 0.0f, tz = 0.0f;
    rr_exit_waypoint(s, &tx, &tz);
    if (g_rr_exit_stall[s] >= 45 && !no_stage) {
        // Brief lateral dodge around ring steps or another wrestler on the floor.
        const float sx = (x < 0.0f) ? -1.0f : 1.0f;
        tx = (z > 420.0f) ? -tx : (x + sx * 110.0f);
    }
    rr_exit_give_leg(s, ai, tx, tz);
}

// Post-CPU hook: drive climb-in buttons during RR_EXIT_REV_ENTER, apron drop during
// RR_EXIT_REV_LEAVE, and keep only directional walk buttons during RR_EXIT_WALK.
void rr_exit_cpu_post_impl(s32 s) {
    if (!rr_should_exit_walk(s)) return;
    const nm::view::AiRecordView ai(static_cast<u32>(nm::addr::ai_records) + static_cast<u32>(s) * 0xB0u);
    const nm::view::WrestlerView w = wrestler(s);
    const s32 st = static_cast<s32>(w.state());
    if (g_rr_exit[s] == RR_EXIT_WALK) {
        ai.buttons_held() = static_cast<u16>(static_cast<u16>(ai.buttons_held()) & 0x0F00u);
        ai.buttons_pressed() = 0u;
        return;
    }
    // Release prolonged pin / submission holds (states 0x44, 0x48, 0x4A) when pinfalls/submissions
    // cannot end a Rumble, mirroring rumble_ai_step for legal entrants.
    if (g_rr_exit[s] == RR_EXIT_REV_FIGHT || g_rr_exit[s] == RR_EXIT_REV_LEAVE) {
        if (st == 0x44 || st == 0x48 || st == 0x4A) {
            if (++g_rr_rev_hold[s] > 90u) {
                ai.buttons_held() = 0x0010u;
                ai.buttons_pressed() = 0x0010u;
            }
            return;
        }
        g_rr_rev_hold[s] = 0u;
    }
    if (g_rr_exit[s] == RR_EXIT_REV_ENTER &&
        (st <= static_cast<s32>(nm::consts::WrestlerStateId::kRunning) || st == 79)) {
        const u16 btn = rr_climb_in_buttons(s, g_rr_rev_ticks[s]);
        ai.buttons_held() = btn;
        ai.buttons_pressed() = static_cast<u16>(btn & 0x000Cu);
        return;
    }
    if (g_rr_exit[s] == RR_EXIT_REV_LEAVE && st <= static_cast<s32>(nm::consts::WrestlerStateId::kRunning)) {
        if (static_cast<u16>(w.area_bits()) & 2u) {
            const u16 btn = rr_apron_drop_buttons(s, g_rr_rev_ticks[s]);
            ai.buttons_held() = btn;
            ai.buttons_pressed() = static_cast<u16>(btn & 0x000Cu);
        } else {
            ai.buttons_held() = 0u;
            ai.buttons_pressed() = 0u;
        }
    }
}

// Restores a wrestler to full strength: stamina and max stamina go to 255 and the five
// body-part health values go to 50. Spirit is set to 99 when the manager control flag is
// set, otherwise to 100 with a 600-frame special timer.
void full_power_impl(int s) {
    const nm::view::WrestlerView w = wrestler(s);
    w.stamina() = 255;
    w.stamina_max() = 255;
    w.body_part_health() = 50.0f;
    w.body_part_health_1() = 50.0f;
    w.body_part_health_2() = 50.0f;
    w.body_part_health_3() = 50.0f;
    w.body_part_health_4() = 50.0f;
    w.punishment_count() = 0;
    w.meter_flags() = static_cast<u8>(static_cast<u8>(w.meter_flags()) & ~1u);
    if (static_cast<u8>(w.control_flags()) & nm::consts::WrestlerFlags::ControlFlags::kManager) {
        w.spirit() = 99;
    } else {
        w.spirit() = 100;
        w.special_timer() = 600;
        w.meter_flags() = static_cast<u8>(static_cast<u8>(w.meter_flags()) | 2u);
    }
}

// Turns temporary CPU control of a slot on or off (wrestler control flag 0x08 plus the
// slot's bit in the match flags).
void rr_walk_cpu(int s, int on) {
    const nm::view::WrestlerView w = wrestler(s);
    if (on) {
        w.control_flags() = static_cast<u8>(static_cast<u8>(w.control_flags()) | nm::consts::WrestlerFlags::ControlFlags::kBit08);
        if (s < 4) nm::match_flags() = static_cast<s32>(static_cast<u32>(static_cast<s32>(nm::match_flags())) | (1u << s));
    } else {
        w.control_flags() = static_cast<u8>(static_cast<u8>(w.control_flags()) & ~nm::consts::WrestlerFlags::ControlFlags::kBit08);
        if (s < 4) nm::match_flags() = static_cast<s32>(static_cast<u32>(static_cast<s32>(nm::match_flags())) & ~(1u << s));
    }
}

// Runs the walk-in of a returning player: the CPU steers him only while he is outside
// the ring; ends on timeout, elimination or once he is inside in idle state, restoring
// the rule bit that was suspended.
void rr_walk_in_step() {
    const int ws = static_cast<s32>(nm::ref<s32>(g_sh.rr_walk_slot_addr));
    if (ws < 0) return;
    const nm::view::WrestlerView w = wrestler(ws);
    const int outside = (static_cast<u16>(w.area_bits()) & nm::consts::WrestlerFlags::AreaBits::kBit2) != 0u ? 1 : 0;
    const int left = static_cast<s32>(nm::ref<s32>(g_sh.rr_walk_in_addr)) - 1;
    nm::ref<s32>(g_sh.rr_walk_in_addr) = left;
    if (left <= 0 ||
        (static_cast<u16>(w.match_flags()) & nm::consts::WrestlerFlags::SlotMatchFlags::kEliminated) ||
        (!outside && static_cast<s32>(w.state()) == static_cast<s32>(nm::consts::WrestlerStateId::kIdle))) {
        rr_walk_cpu(ws, 0);
        nm::match_rules() = static_cast<s32>(
            static_cast<u32>(static_cast<s32>(nm::match_rules())) | static_cast<u32>(nm::ref<u32>(g_sh.rr_walk_rule_addr)));
        nm::ref<u32>(g_sh.rr_walk_rule_addr) = 0u;
        nm::ref<s32>(g_sh.rr_walk_slot_addr) = -1;
        nm::ref<s32>(g_sh.rr_walk_in_addr) = 0;
        return;
    }
    rr_walk_cpu(ws, outside);
}

// Puts an eliminated human player back into the Rumble: clears the elimination state,
// restores full strength, suspends rule bit 0x400 and starts the CPU walk-in.
void rr_back_in_impl() {
    if (!g_sh_ready) return;
    flight_event_impl(FL_BACK_IN, static_cast<u32>(static_cast<s32>(nm::ref<s32>(g_sh.rr_walk_slot_addr))), 0u);
    const int bslot = static_cast<s32>(nm::ref<s32>(g_sh.rr_back_slot_addr));
    const int s = bslot >= 0 ? bslot : rr_player_slot();
    nm::ref<s32>(g_sh.rr_back_slot_addr) = -1;
    nm::ref<s32>(g_sh.rr_player_out_addr) = 0;
    nm::ref<s32>(g_sh.match_lost_addr) = 0;
    nm::ref<s32>(g_sh.match_lost_addr + 4u) = 0;
    if (s < 0) return;
    rr_exit_reset(s);
    const nm::view::WrestlerView w = wrestler(s);
    w.match_flags() = static_cast<u16>(static_cast<u16>(w.match_flags()) & ~0x33u);
    nm::ptr<s32>(nm::addr::slot_elimination_seconds)[s] = -1;
    w.control_flags() = static_cast<u8>(static_cast<u8>(w.control_flags()) | nm::consts::WrestlerFlags::ControlFlags::kInPlay);
    full_power_impl(s);
    nm::ref<u32>(g_sh.dbg_back_in_addr) = static_cast<u32>(nm::ref<u32>(g_sh.dbg_back_in_addr)) + 1u;
    nm::ref<u32>(g_sh.rr_walk_rule_addr) = static_cast<u32>(static_cast<s32>(nm::match_rules())) & nm::consts::MatchRules::kBit400;
    nm::match_rules() = static_cast<s32>(static_cast<u32>(static_cast<s32>(nm::match_rules())) & ~nm::consts::MatchRules::kBit400);
    nm::ref<s32>(g_sh.rr_walk_slot_addr) = s;
    nm::ref<s32>(g_sh.rr_walk_in_addr) = WALK_IN_FRAMES;
    rr_walk_in_step();
}

// True if any human player other than `not_this` is still in the match, on the way
// in, or entitled to continue.
int rr_players_in(int slots, int not_this) {
    const P<s32> slot_controllers = nm::ptr<s32>(nm::addr::match_slot_controllers);
    for (int s = 0; s < slots; s++) {
        const s32 pad = static_cast<s32>(slot_controllers[s]);
        if (s == not_this || pad < 1 || pad > 4 || rr_absent(s)) continue;
        const nm::view::WrestlerView w = wrestler(s);
        if (!(static_cast<u16>(w.match_flags()) & nm::consts::WrestlerFlags::SlotMatchFlags::kEliminated) ||
            (static_cast<u8>(w.run_in_bits()) & nm::consts::WrestlerFlags::RunInBits::kReplacementQueued) ||
            rr_cont_held(s)) {
            return 1;
        }
    }
    return 0;
}

// When no human player is left in a live Rumble: marks the first eliminated player
// slot for re-elimination (flag 0x10) so the match can be decided. Returns 1 if it
// marked one this frame.
int rr_players_out_step(int slots) {
    if (static_cast<s32>(nm::ref<s32>(g_sh.rr_players_over_addr)) ||
        static_cast<s32>(nm::ref<s32>(g_sh.rr_reelim_slot_addr)) >= 0 ||
        static_cast<s16>(nm::result_up()) ||
        static_cast<s8>(nm::match_done())) {
        return 0;
    }
    // Spectate mode (1) and queued Next-Entrant takeovers (2) keep the Rumble running when no player is currently in ring.
    const bool is_story_or_arcade =
        (static_cast<s32>(nm::ref<s32>(g_sh.mode_running_addr)) == MODE_ARCADE) ||
        (static_cast<s32>(nm::ref<s32>(g_sh.game_mode_addr)) == GM_STORY);
    if (!is_story_or_arcade) {
        const int em = native::logic_rumble_elim_mode();
        if (em == 1) return 0;
        if (em == 2 && g_rr_takeover_n > 0) return 0;
    }
    if (rr_players_in(slots, -1)) return 0;
    const P<s32> slot_controllers = nm::ptr<s32>(nm::addr::match_slot_controllers);
    const P<s32> elim_times = nm::ptr<s32>(nm::addr::slot_elimination_seconds);
    for (int s = 0; s < slots; s++) {
        const s32 pad = static_cast<s32>(slot_controllers[s]);
        const nm::view::WrestlerView w = wrestler(s);
        if (pad < 1 || pad > 4 || rr_absent(s) ||
            !(static_cast<u16>(w.match_flags()) & nm::consts::WrestlerFlags::SlotMatchFlags::kEliminated)) continue;
        nm::ref<s32>(g_sh.rr_reelim_slot_addr) = s;
        nm::ref<s32>(g_sh.rr_reelim_time_addr) = static_cast<s32>(elim_times[s]);
        w.match_flags() = static_cast<u16>(static_cast<u16>(w.match_flags()) | 0x10u);
        flight_event_impl(FL_MATCH_OVER, 0xFFu, static_cast<u32>(s));
        return 1;
    }
    return 0;
}

// Asks the game for a match decision once all players are out (state 1 -> 2).
// Returns -1 when not applicable.
s32 rr_co_call_impl(u32 how, s32 forced) {
    (void)forced;
    if (!g_sh_ready) return -1;
    if (static_cast<s32>(nm::ref<s32>(g_sh.rr_players_over_addr)) != 1 || !rr_live()) return -1;
    nm::ref<s32>(g_sh.rr_players_over_addr) = 2;
    return native::nm_match_decision(static_cast<s32>(how), 1);
}

// Remembers field entry `li` (ID, costume, level) in the list restored on a rebuild.
void rr_keep(int li, int n) {
    const int rn = static_cast<s32>(nm::ref<s32>(g_sh.rr_rest_n_addr));
    if (li < 0 || li >= n || rn >= RR_MAX) return;
    const u16 id = static_cast<u16>(nm::ptr<u16>(nm::addr::entrant_ids)[li]);
    if (id == nm::consts::Slots::kEmptySuperstar || id == 0u) return;
    nm::ptr<u16>(g_sh.rr_rest_addr)[rn] = id;
    nm::ptr<u8>(g_sh.rr_rest_a_addr)[rn] = static_cast<u8>(nm::ptr<u8>(nm::addr::entrant_costumes)[li]);
    nm::ptr<u8>(g_sh.rr_rest_b_addr)[rn] = static_cast<u8>(nm::ptr<u8>(nm::addr::entrant_difficulty)[li]);
    nm::ref<s32>(g_sh.rr_rest_n_addr) = rn + 1;
}

// Snapshots the Rumble for a rebuild: CPU wrestlers still in or walking in (the first
// three become the kept opponents), every entrant not yet called, and how long it has
// been since the last call.
void rumble_capture_impl() {
    if (!g_sh_ready) return;
    const s32 n = static_cast<s32>(nm::rumble_entrant_count());
    const s32 next = static_cast<s32>(nm::rumble_next_entrant());
    if (n <= 0 || n > 100 || next < 0 || next > n) return;
    nm::ref<s32>(g_sh.rr_rest_n_addr) = 0;
    for (int s = 0, slots = nm_slots(); s < slots; s++) {
        const nm::view::WrestlerView w = wrestler(s);
        if (rr_cpu(s) &&
            (rr_in(s) || (!rr_absent(s) && (static_cast<u8>(w.run_in_bits()) & nm::consts::WrestlerFlags::RunInBits::kReplacementQueued)))) {
            const int li = static_cast<u8>(w.rumble_index());
            rr_keep(li, n);
        }
    }
    const int rn = static_cast<s32>(nm::ref<s32>(g_sh.rr_rest_n_addr));
    nm::ref<s32>(g_sh.rr_kept_addr) = rn > 3 ? 3 : rn;
    nm::ref<s32>(g_sh.rr_next_cap_addr) = next;
    for (int i = next; i < n; i++) rr_keep(i, n);
    const s32 waited = rr_clock() - static_cast<s32>(nm::ref<s32>(g_sh.rr_last_call_addr));
    nm::ref<s32>(g_sh.rr_time0_addr) = waited < 0 ? 0 : waited;
}

// One frame of the live Rumble.
void rr_frame_impl(void) {
    if (!g_sh_ready) return;
    if (!rr_live()) {
        if (static_cast<s32>(nm::ref<s32>(g_sh.rr_mode_addr)) == RR_LIVE && static_cast<s32>(nm::front_end_mode()) != -2) {
            nm::ref<s32>(g_sh.rr_mode_addr) = RR_OFF;
            rr_clear_takeovers_impl();
            rr_prefetch_clear();
        }
        return;
    }
    rr_prefetch_step(nm_slots());
    if (static_cast<s32>(nm::ref<s32>(g_sh.rr_player_out_addr))) rumble_capture_impl();
    // Call the next entrant when the interval has elapsed, or at once if the ring has
    // emptied to one wrestler with nobody due or on the way.
    const s32 t = rr_clock();
    int in = 0, coming = 0;
    const int slots = nm_slots();
    for (int s = 0; s < slots; s++) {
        if (rr_in(s)) in++;
        if (!rr_absent(s) &&
            (static_cast<u8>(wrestler(s).run_in_bits()) & nm::consts::WrestlerFlags::RunInBits::kReplacementQueued)) {
            coming++;
        }
    }
    const s32 due = static_cast<s32>(nm::ref<s32>(g_sh.rr_due_addr));
    if (static_cast<s32>(nm::rumble_next_entrant()) + due < static_cast<s32>(nm::rumble_entrant_count()) &&
        (t - static_cast<s32>(nm::ref<s32>(g_sh.rr_last_call_addr)) >= rr_interval() || (in <= 1 && due == 0 && coming == 0))) {
        nm::ref<s32>(g_sh.rr_called_addr) = static_cast<s32>(nm::ref<s32>(g_sh.rr_called_addr)) + 1;
        nm::ref<s32>(g_sh.rr_due_addr) = due + 1;
        nm::ref<s32>(g_sh.rr_last_call_addr) = t;
    }
    // Give each due entrant a slot: prefer an already-absent CPU slot first so exiting
    // wrestlers finish walking up the ramp undisturbed; only recycle an exiting CPU slot
    // when every slot is full and that wrestler is already well up the ramp (or exiting long enough).
    const P<s32> elim_times = nm::ptr<s32>(nm::addr::slot_elimination_seconds);
    while (static_cast<s32>(nm::ref<s32>(g_sh.rr_due_addr)) > 0) {
        int pick = -1;
        for (int s = 0; s < slots && pick < 0; s++) if (rr_absent(s) && rr_cpu(s)) pick = s;
        if (pick < 0) {
            float best_z = -1.0e9f;
            for (int s = 0; s < slots; s++) {
                if (!rr_out_cpu(s) || rr_is_revenge_state(g_rr_exit[s])) continue;
                const float wz = static_cast<f32>(wrestler(s).z());
                const bool ready_to_recycle = (g_rr_exit[s] == RR_EXIT_WALK) &&
                    ((wz > RR_RECYCLE_Z) || ((t - g_rr_exit_start_s[s]) >= RR_EXIT_MAX_S));
                if (ready_to_recycle && wz > best_z) {
                    best_z = wz;
                    pick = s;
                }
            }
        }
        if (pick < 0) break;
        if (!rr_absent(pick)) rr_leave(pick);
        rr_return(pick);
        const nm::view::WrestlerView wp = wrestler(pick);
        const u8 e1 = wp.control_flags();
        wp.control_flags() = static_cast<u8>(e1 | nm::consts::WrestlerFlags::ControlFlags::kInPlay);
        static const bool s_rr_perf = (std::getenv("WCW_QA_PERF") != nullptr);
        const s32 ent_idx_before = static_cast<s32>(nm::rumble_next_entrant());
        const u16 ent_id_before = (ent_idx_before >= 0 && ent_idx_before < static_cast<s32>(nm::rumble_entrant_count()))
            ? static_cast<u16>(nm::ptr<u16>(nm::addr::entrant_ids)[ent_idx_before]) : 0u;
        const bool was_meta_ready = (ent_id_before != 0u) && arcade_wrestlers_is_meta_ready(ent_id_before);
        const auto t_sp0 = s_rr_perf ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
        const s32 ok = nm_arg<s32>(native::rumble_next_entrant_from_clock(pick));
        if (s_rr_perf && ok) {
            const double sp_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t_sp0).count();
            std::fprintf(stderr, "[rr-perf] entrant=#%d slot=%d id=0x%04X pre_meta=%d spawn_ms=%.2f\n",
                         ent_idx_before + 1, pick, unsigned(ent_id_before), was_meta_ready ? 1 : 0, sp_ms);
            std::fflush(stderr);
        }
        if (!ok) { wp.control_flags() = e1; rr_leave(pick); break; }
        wp.run_in_bits() = static_cast<u8>(static_cast<u8>(wp.run_in_bits()) | nm::consts::WrestlerFlags::RunInBits::kReplacementQueued);
        elim_times[pick] = -1;
        // Mode 2 (Take Over Next Entrant): hand the next eligible incoming entrant to the queued human player!
        if (g_rr_takeover_n > 0) {
            const RrTakeoverEntry tk = g_rr_takeover_q[0];
            for (int qi = 1; qi < g_rr_takeover_n; ++qi) g_rr_takeover_q[qi - 1] = g_rr_takeover_q[qi];
            g_rr_takeover_n--;
            nm::ptr<s32>(nm::addr::match_slot_controllers)[pick] = tk.pad;
            nm::ptr<s32>(nm::addr::slot_controllers_in_match)[pick] = tk.ctrl;
            rr_walk_cpu(pick, 0);
        }
        // Aim the incoming entrant at an active, in-play opponent (never a stale or out-of-range slot).
        int aim = -1;
        for (int s = 0; s < slots; s++) {
            if (s == pick || rr_absent(s)) continue;
            const nm::view::WrestlerView ws = wrestler(s);
            if (!(static_cast<u16>(ws.match_flags()) & nm::consts::WrestlerFlags::SlotMatchFlags::kEliminated)) {
                aim = s;
                break;
            }
        }
        if (aim < 0) aim = (pick > 0) ? 0 : (slots > 1 ? 1 : 0);
        wp.target_slot() = aim;
    }
    // Delayed return of a player, the walk-in, and the players-all-out check.
    const s32 rdue = static_cast<s32>(nm::ref<s32>(g_sh.rr_restore_due_addr));
    if (rdue > 0) {
        nm::ref<s32>(g_sh.rr_restore_due_addr) = rdue - 1;
        if (rdue - 1 == 0) rr_back_in_impl();
    }
    rr_walk_in_step();
    const int marked = rr_players_out_step(slots);
    const int reelim = static_cast<s32>(nm::ref<s32>(g_sh.rr_reelim_slot_addr));
    // Eliminated wrestlers stumble up naturally on the floor and walk around the ring and up
    // the entrance ramp (driven by rr_exit_cpu_pre/post via plan 60), leaving only once backstage
    // or on a safety timeout.
    const bool no_stage = arcade_arenas_no_stage();
    for (int s = 0; s < slots; s++) {
        if (!rr_out(s) || rr_cont_held(s) || (marked && s == reelim)) {
            if (!rr_out(s)) rr_exit_reset(s);
            continue;
        }
        const nm::view::WrestlerView w = wrestler(s);
        if (g_rr_exit[s] == RR_EXIT_NONE) {
            g_rr_exit[s] = RR_EXIT_DOWN;
            g_rr_exit_start_s[s] = t;
            g_rr_exit_walk_s[s] = -1;
            g_rr_exit_stall[s] = 0;
            g_rr_exit_last_x[s] = static_cast<f32>(w.x());
            g_rr_exit_last_z[s] = static_cast<f32>(w.z());
            if (rr_exit_qa_enabled()) {
                std::fprintf(stderr, "[rr_exit] down slot=%d id=0x%04X elim=%d state=%d area=0x%X pos=(%.1f,%.1f) t=%ds\n",
                             s, static_cast<unsigned>(static_cast<u16>(w.superstar())), g_rr_elim_by[s],
                             static_cast<int>(w.state()), static_cast<unsigned>(static_cast<u16>(w.area_bits())),
                             static_cast<double>(g_rr_exit_last_x[s]),
                             static_cast<double>(g_rr_exit_last_z[s]), t);
            }
        }
        // Eliminated human player (match continuing, no continue pending): hand temporary CPU
        // control so they also stumble up and walk to the back naturally.
        if (!rr_cpu(s) && !(static_cast<u8>(w.control_flags()) & nm::consts::WrestlerFlags::ControlFlags::kBit08)) {
            rr_walk_cpu(s, 1);
        }
        // Only apply ramp-arrival / timeout removal during RR_EXIT_DOWN or RR_EXIT_WALK (never mid-revenge!).
        if (g_rr_exit[s] == RR_EXIT_DOWN || g_rr_exit[s] == RR_EXIT_WALK) {
            const bool outside = (static_cast<u16>(w.area_bits()) & nm::consts::WrestlerFlags::AreaBits::kBit2) != 0u;
            const float x = static_cast<f32>(w.x());
            const float z = static_cast<f32>(w.z());
            const bool reached = outside && (no_stage ? (z > RR_NOSTAGE_Z || rr_absf(x) > 520.0f) : (z > RR_BACK_Z));
            const bool walk_done_nostage = no_stage && g_rr_exit_walk_s[s] >= 0 && (t - g_rr_exit_walk_s[s]) >= 5;
            const bool timed_out = (t - g_rr_exit_start_s[s]) >= RR_EXIT_MAX_S;
            if (reached || walk_done_nostage || timed_out || g_rr_exit_stall[s] >= 180) {
                rr_leave(s);
            }
        } else if (g_rr_exit[s] == RR_EXIT_REV_LEAVE && (t - g_rr_rev_leave_s[s]) >= RR_REV_LEAVE_MAX_S &&
                   static_cast<s32>(w.state()) <= static_cast<s32>(nm::consts::WrestlerStateId::kRunning)) {
            rr_leave(s);
        }
    }
    // Active wrestlers targeting themselves, an absent slot, or an eliminated wrestler who is NOT
    // currently fighting back inside the ring pick a new target.
    for (int s = 0; s < slots; s++) {
        if (rr_absent(s) || rr_out(s)) continue;
        const nm::view::WrestlerView w = wrestler(s);
        const s32 tg = static_cast<s32>(w.target_slot());
        if (tg >= 0 && tg < slots) {
            const bool tg_revenge_fighting = (g_rr_exit[tg] == RR_EXIT_REV_FIGHT) &&
                ((static_cast<u16>(wrestler(tg).area_bits()) & nm::consts::WrestlerFlags::AreaBits::kBit0) != 0u);
            if (tg == s || rr_absent(tg) || (rr_out(tg) && !tg_revenge_fighting)) {
                (void)native::nm_teams_retarget(static_cast<s32>(w.addr()), 1);
            }
        }
    }
}

// ---- RECOMP_IMPORT Export Handlers ----

// Export: receives the table of mod variable addresses (see LogicRumbleShare).
void logic_rumble_bind_impl(const u32* tbl) {
    auto R = [&](s32 i) -> u32 { return tbl[i]; };
    g_sh.rng_state_addr          = R(0);
    g_sh.frame_no_addr           = R(1);
    g_sh.flight_n_addr           = R(2);
    g_sh.rr_mode_addr            = R(3);
    g_sh.rr_called_addr          = R(4);
    g_sh.rr_due_addr             = R(5);
    g_sh.rr_last_call_addr       = R(6);
    g_sh.rr_model_addr           = R(7);
    g_sh.rr_rebuild_addr         = R(8);
    g_sh.rr_rest_addr            = R(9);
    g_sh.rr_rest_a_addr          = R(10);
    g_sh.rr_rest_b_addr          = R(11);
    g_sh.rr_rest_n_addr          = R(12);
    g_sh.rr_kept_addr            = R(13);
    g_sh.rr_next_cap_addr        = R(14);
    g_sh.rr_num_offset_addr      = R(15);
    g_sh.rr_time0_addr           = R(16);
    g_sh.rr_player_out_addr      = R(17);
    g_sh.reg_cont_addr           = R(18);
    g_sh.rr_players_over_addr    = R(19);
    g_sh.rr_reelim_slot_addr     = R(20);
    g_sh.rr_reelim_time_addr     = R(21);
    g_sh.rr_restore_due_addr     = R(22);
    g_sh.rr_walk_in_addr         = R(23);
    g_sh.rr_walk_slot_addr       = R(24);
    g_sh.rr_walk_rule_addr       = R(25);
    g_sh.rr_back_slot_addr       = R(26);
    g_sh.dbg_rr_interval_addr    = R(27);
    g_sh.dbg_back_in_addr        = R(28);
    g_sh.gm_on_addr              = R(29);
    g_sh.gm_live_addr            = R(30);
    g_sh.gm_size_addr            = R(31);
    g_sh.gm_ring_addr            = R(32);
    g_sh.gm_interval_addr        = R(33);
    g_sh.gm_start4_addr          = R(34);
    g_sh.gm_page_index_addr      = R(35);
    g_sh.rumble_size_addr        = R(36);
    g_sh.rumble_interval_addr    = R(37);
    g_sh.rumble_ring_addr        = R(38);
    g_sh.rumble_start4_addr      = R(39);
    g_sh.rumble_no_women_addr    = R(40);
    g_sh.rules_preset_on_addr    = R(41);
    g_sh.rr_cont_on_addr         = R(42);
    g_sh.mode_running_addr       = R(43);
    g_sh.active_addr             = R(44);
    g_sh.game_mode_addr          = R(45);
    g_sh.sp_kind_addr            = R(46);
    g_sh.sp_pick_addr            = R(47);
    g_sh.sp_costume_addr         = R(48);
    g_sh.match_lost_addr         = R(49);
    g_sh.sp_caught_addr          = R(50);
    g_sh.qa_on_addr              = R(51);
    g_sh.qa_arena_addr           = R(52);
    g_sh.qa_rr_first_addr        = R(53);
    g_sh.qa_rr_folders_addr      = R(54);
    g_sh.qa_rr_ports_addr        = R(55);
    g_sh.qa_rr_ring_addr         = R(56);
    g_sh.qa_rr_ring_first_addr   = R(57);
    g_sh.qa_done_addr            = R(58);
    g_sh.roster_pages_tab_addr   = R(59);
    g_sh.roster_pages_n_addr     = R(60);
    g_sh.roster_pages_flags_addr = R(61);
    g_sh.roster_id_addr          = R(62);
    g_sh.number_by_one_addr      = R(63);
    g_sh.np_rows_on_addr         = R(64);
    g_sh.np_rows_up_addr         = R(65);
    g_sh.np_defs_addr            = R(66);
    g_sh.np_cap_tex_addr         = R(67);
    g_sh.label_custom_story_addr = R(68);
    g_sh.dbg_number_setups_addr  = R(69);
    g_sh.dbg_story_tex_addr      = R(70);
    g_sh.fn_menu_change          = R(71);
    g_sh.scratch_addr            = R(72);
    g_sh_ready = true;
}

// Export: returns the next mod random number.
void exp_logic_rng(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    _return<u32>(ctx, rng_impl());
}

// Export: records a flight event (code, a, b).
void exp_logic_flight_event(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    flight_event_impl(_arg<0, u32>(rdram, ctx), _arg<1, u32>(rdram, ctx), _arg<2, u32>(rdram, ctx));
}

// Export: converts a text texture into a label picture.
void exp_logic_label_text_draw(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    _return<s32>(ctx, label_text_draw_impl(_arg<0, u32>(rdram, ctx), _arg<1, u32>(rdram, ctx)));
}

// Export: opens a Rumble (argument = rebuild flag).
void exp_logic_rr_open(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    rr_open_impl(_arg<0, s32>(rdram, ctx));
}

// Export: installs the extended NUMBER page row definitions.
void exp_logic_number_page_defs(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    (void)ctx;
    number_page_defs_impl();
}

// Export: per-frame NUMBER page upkeep (argument = hold_limits).
void exp_logic_number_page_frame(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    number_page_frame_impl(_arg<0, s32>(rdram, ctx));
}

// Export: restores the wrestler in a slot to full strength.
void exp_logic_full_power(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    full_power_impl(_arg<0, s32>(rdram, ctx));
}

// Export: snapshots the Rumble for a rebuild.
void exp_logic_rumble_capture(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    (void)ctx;
    rumble_capture_impl();
}

// Export: offers one select box to the draw pool.
void exp_logic_rr_offer(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    rr_offer_impl(static_cast<u16>(_arg<0, u32>(rdram, ctx)));
}

// Export: draws lumberjacks into mod arrays (ids, looks, count, exclusions; the
// exclusion count is the fifth argument, read from the stack).
void exp_logic_draw_lumberjacks(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    const u32 ids_a = _arg<0, u32>(rdram, ctx);
    const u32 looks_a = _arg<1, u32>(rdram, ctx);
    const s32 n = _arg<2, s32>(rdram, ctx);
    const u32 not_a = _arg<3, u32>(rdram, ctx);
    // 5th arg on MIPS stack at sp + 0x10
    const s32 n_not = static_cast<s32>(nm::ref<s32>(static_cast<u32>(ctx->r29) + 0x10u));
    u16 ids[NM_SLOTS_CAP]{};
    u8 looks[NM_SLOTS_CAP]{};
    u16 nt[RR_KEEP_MAX]{};
    const int cn = n > NM_SLOTS_CAP ? NM_SLOTS_CAP : n;
    const int cnt = n_not > RR_KEEP_MAX ? RR_KEEP_MAX : (n_not < 0 ? 0 : n_not);
    const P<u16> nt_src = nm::ptr<u16>(not_a);
    for (int i = 0; i < cnt; i++) nt[i] = static_cast<u16>(nt_src[i]);
    const int got = draw_lumberjacks_impl(ids, looks, cn, nt, cnt);
    const P<u16> ids_dst = nm::ptr<u16>(ids_a);
    const P<u8> looks_dst = nm::ptr<u8>(looks_a);
    for (int i = 0; i < got; i++) {
        ids_dst[i] = ids[i];
        looks_dst[i] = looks[i];
    }
    _return<s32>(ctx, got);
}

// Export: copies hand-picked lumberjacks into mod arrays.
void exp_logic_picked_lumberjacks(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    const u32 ids_a = _arg<0, u32>(rdram, ctx);
    const u32 looks_a = _arg<1, u32>(rdram, ctx);
    const s32 from = _arg<2, s32>(rdram, ctx);
    const s32 n = _arg<3, s32>(rdram, ctx);
    u16 ids[NM_SLOTS_CAP]{};
    u8 looks[NM_SLOTS_CAP]{};
    const int cn = n > NM_SLOTS_CAP ? NM_SLOTS_CAP : n;
    const int got = picked_lumberjacks_impl(ids, looks, from, cn);
    const P<u16> ids_dst = nm::ptr<u16>(ids_a);
    const P<u8> looks_dst = nm::ptr<u8>(looks_a);
    for (int i = 0; i < got; i++) {
        ids_dst[i] = ids[i];
        looks_dst[i] = looks[i];
    }
    _return<s32>(ctx, got);
}

// Export: true if the ID is tagged as not to be drawn (non-wrestler).
void exp_logic_not_a_wrestler(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    _return<s32>(ctx, native::roster_not_drawn(static_cast<u16>(_arg<0, u32>(rdram, ctx))));
}

// Export: Rumble match-decision call.
void exp_logic_rr_co_call(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    _return<s32>(ctx, rr_co_call_impl(_arg<0, u32>(rdram, ctx), _arg<1, s32>(rdram, ctx)));
}

// Export: one frame of the live Rumble.
void exp_logic_rr_frame(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    rr_frame_impl();
}

// Export: Rumble match set-up hook.
void exp_logic_rr_match_setup(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    rr_match_setup_impl();
}

// Export: hook before the select screen is finalized.
void exp_logic_rr_finalize_pre(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    rr_finalize_pre_impl();
}

// Export: hook after the select screen is finalized.
void exp_logic_rr_finalize_post(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    rr_finalize_post_impl();
}

}  // namespace

namespace native {

// Native entry points for other modules; each forwards to the implementation above.
// This one returns the next mod random number.
uint32_t logic_rng() { return rng_impl(); }
// Records a flight event.
void logic_flight_event(uint32_t code, uint32_t a, uint32_t b) { flight_event_impl(code, a, b); }
// Converts a text texture into a label picture.
int logic_label_text_draw(uint32_t dst_rdram, uint32_t r) { return label_text_draw_impl(dst_rdram, r); }
// Renders text into a label picture using the game's font.
int logic_label_text_render(uint32_t dst_rdram, const char* text) {
    return label_text_render_impl(dst_rdram, text);
}
int logic_label_text_render_host(uint8_t* dst, const char* text) {
    return label_text_render_host_impl(dst, text);
}

// Rules preset hook.
void logic_rules_preset_done() { rules_preset_done_impl(); }
// Opens a Rumble (rebuild = continue an interrupted one).
void logic_rr_open(int rebuild) { rr_open_impl(rebuild); }
// Menu action hook.
void logic_menu_action_done(int32_t action) { menu_action_done_impl(action); }
// NUMBER page hook: before the game sets the page up.
void logic_number_setup() { number_setup_impl(); }
// Installs the extended NUMBER page row definitions.
void logic_number_page_defs() { number_page_defs_impl(); }
// NUMBER page hook: after the game has set the page up.
void logic_number_setup_done() { number_setup_done_impl(); }
// NUMBER page hook: before the game updates a row.
void logic_row_update(uint32_t row) { row_update_impl(row); }
// NUMBER page hook: after the game has updated a row.
void logic_row_update_done() { row_update_done_impl(); }
// Per-frame NUMBER page upkeep.
void logic_number_page_frame(int hold_limits) { number_page_frame_impl(hold_limits); }
// NUMBER page hook: after the page is confirmed.
void logic_number_confirm_done() { number_confirm_done_impl(); }

// Offers one select box to the draw pool.
void logic_rr_offer(uint16_t box) { rr_offer_impl(box); }
// Draws lumberjacks into host arrays.
int logic_draw_lumberjacks(uint16_t* ids, uint8_t* looks, int n, const uint16_t* not_these, int n_not) {
    return draw_lumberjacks_impl(ids, looks, n, not_these, n_not);
}
// Collects hand-picked lumberjacks into host arrays.
int logic_picked_lumberjacks(uint16_t* ids, uint8_t* looks, int from, int n) {
    return picked_lumberjacks_impl(ids, looks, from, n);
}
// True if the ID is tagged as not to be drawn.
int logic_not_a_wrestler(uint16_t id) { return native::roster_not_drawn(id); }

// Hook before the select screen is finalized.
void logic_rr_finalize_pre(void) { rr_finalize_pre_impl(); }
// Hook after the select screen is finalized.
void logic_rr_finalize_post() { rr_finalize_post_impl(); }
// Rumble match set-up hook.
void logic_rr_match_setup(void) { rr_match_setup_impl(); }
// Restores a slot's wrestler to full strength.
void logic_full_power(int s) { full_power_impl(s); }
// Puts the eliminated player back into the Rumble.
void logic_rr_back_in() { rr_back_in_impl(); }
// Asks for the match decision once all players are out.
int32_t logic_rr_co_call(uint32_t how, int32_t forced) { return rr_co_call_impl(how, forced); }
// One frame of the live Rumble.
void logic_rr_frame(void) { rr_frame_impl(); }
// Pre/post CPU step hooks for eliminated Royal Rumble wrestlers walking up the ramp / revenge returns.
void logic_rr_exit_cpu_pre(int32_t slot) { rr_exit_cpu_pre_impl(slot); }
void logic_rr_exit_cpu_post(int32_t slot) { rr_exit_cpu_post_impl(slot); }
void logic_rr_on_eliminated(int32_t loser_slot, int32_t eliminator_slot) {
    rr_on_eliminated_impl(loser_slot, eliminator_slot);
}
void logic_rr_on_move_hit(int32_t attacker_slot, int32_t victim_slot, int32_t is_special) {
    rr_on_move_hit_impl(attacker_slot, victim_slot, is_special);
}
int logic_rr_revenge_may_enter(int32_t slot) { return rr_revenge_may_enter_impl(slot); }
int logic_rr_revenge_fighting(int32_t slot) { return rr_revenge_fighting_impl(slot); }
int32_t logic_rr_revenge_target(int32_t slot) { return rr_revenge_target_impl(slot); }
// Snapshots the Rumble for a rebuild.
void logic_rumble_capture() { rumble_capture_impl(); }
// Match clock in seconds.
int32_t logic_rr_clock() { return rr_clock(); }
// Seconds between entrant calls.
int logic_rr_interval() { return rr_interval(); }
// True while a managed Rumble is in progress.
int logic_rr_live() { return rr_live(); }
// True if the slot has no model in the arena.
int logic_rr_absent(int s) { return rr_absent(s); }
// First human-controlled slot that is present (-1 if none).
int logic_rr_player_slot() { return rr_player_slot(); }
bool rumble_random_vs_humans(int out_slots[4], int& out_count) {
    out_count = 0;
    const u32 mt = static_cast<u32>(static_cast<s32>(nm::match_type()));
    const bool is_rr_rand =
        (mt & (nm::consts::MatchType::kRoyalRumble | nm::consts::MatchType::kMultiPlayLabel8522)) ==
            (nm::consts::MatchType::kRoyalRumble | nm::consts::MatchType::kMultiPlayLabel8522) &&
        (mt & (nm::consts::MatchType::kMultiPlayLabel8523 | nm::consts::MatchType::kMultiPlayLabel8524)) == 0u;
    if (!is_rr_rand) return false;
    for (int s = 0; s < 4; ++s) {
        if (nm::ptr<s32>(nm::addr::match_slot_controllers)[s] > 0 &&
            nm::ptr<s32>(nm::addr::match_slot_superstars)[s] > 0) {
            out_slots[out_count++] = s;
        }
    }
    return out_count >= 1 && out_count <= 3;
}
void bind_logic_rumble_share(const unsigned int* ptrs) { logic_rumble_bind_impl(ptrs); }
bool logic_rr_queue_takeover(int32_t eliminated_slot) { return rr_queue_takeover_impl(eliminated_slot); }
bool logic_rr_has_pending_takeover() { return g_rr_takeover_n > 0; }
void logic_rr_clear_takeovers() { rr_clear_takeovers_impl(); }

}  // namespace native

// Registers the Rumble exports under their mod-visible names.
void arcade_logic_rumble_register_exports() {
    recomp::overlays::register_base_export("recomp_arcade_logic_rng", exp_logic_rng);
    recomp::overlays::register_base_export("recomp_arcade_logic_flight_event", exp_logic_flight_event);
    recomp::overlays::register_base_export("recomp_arcade_logic_label_text_draw", exp_logic_label_text_draw);
    recomp::overlays::register_base_export("recomp_arcade_logic_rr_open", exp_logic_rr_open);
    recomp::overlays::register_base_export("recomp_arcade_logic_number_page_defs", exp_logic_number_page_defs);
    recomp::overlays::register_base_export("recomp_arcade_logic_number_page_frame", exp_logic_number_page_frame);
    recomp::overlays::register_base_export("recomp_arcade_logic_full_power", exp_logic_full_power);
    recomp::overlays::register_base_export("recomp_arcade_logic_rumble_capture", exp_logic_rumble_capture);
    recomp::overlays::register_base_export("recomp_arcade_logic_rr_offer", exp_logic_rr_offer);
    recomp::overlays::register_base_export("recomp_arcade_logic_draw_lumberjacks", exp_logic_draw_lumberjacks);
    recomp::overlays::register_base_export("recomp_arcade_logic_picked_lumberjacks", exp_logic_picked_lumberjacks);
    recomp::overlays::register_base_export("recomp_arcade_logic_not_a_wrestler", exp_logic_not_a_wrestler);
    recomp::overlays::register_base_export("recomp_arcade_logic_rr_co_call", exp_logic_rr_co_call);
    recomp::overlays::register_base_export("recomp_arcade_logic_rr_frame", exp_logic_rr_frame);
    recomp::overlays::register_base_export("recomp_arcade_logic_rr_match_setup", exp_logic_rr_match_setup);
    recomp::overlays::register_base_export("recomp_arcade_logic_rr_finalize_pre", exp_logic_rr_finalize_pre);
    recomp::overlays::register_base_export("recomp_arcade_logic_rr_finalize_post", exp_logic_rr_finalize_post);
}
