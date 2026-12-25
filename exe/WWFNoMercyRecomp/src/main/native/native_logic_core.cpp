// native_logic_core.cpp -- native arcade core, controller hook, routing, attract/title/continue
// loop, and frame orchestration migrated from mod/src/logic.c.
//
// Overview:
//   - Shared-state plumbing: C_* slots are guest addresses handed over by exp_logic_core_share and
//     read/written through the A()/rS32()/wS32() accessors.
//   - Controller hook (logic_pad_hook): latches edges, remaps ports to seats, intercepts menu presses.
//   - Goal routing (route / regular_route): walks the front end to the title, story or versus pages
//     and asks a running match to leave.
//   - Arcade loop (logic_frame): coins, credits, attract/play/game-over phases, continue countdown,
//     challenger hand-off, flight-recorder snapshot, and the non-arcade "regular" frame path.
#include "native_logic_core.h"
#include "native_draw.h"
#include "native_logic_menus.h"
#include "native_logic_rt.h"
#include "native_logic_rumble.h"
#include "native_logic_settings.h"
#include "nm_career_ui.h"
#include "nm_groups_ui.h"
#include "native_roster.h"
#include "native_slots.h"
#include "native_story_rt.h"
#include "native_targeting.h"
#include "native_hiac.h"
#include "native_tron.h"
#include "native_variants.h"

#include <cstdint>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

#include "librecomp/helpers.hpp"
#ifdef near
#undef near
#endif
#ifdef far
#undef far
#endif
#include "librecomp/overlays.hpp"
#include "lifted_overrides.h"
#include "native_direct_call.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_globals.h"
#include "nm_views.h"

// Host C++ helpers in src/main/arcade_*.cpp
const std::vector<uint16_t>& arcade_defaults_attract_pool_native();
int arcade_key_down_native(int scancode);
uint32_t arcade_pad_buttons_native(int player);
uint32_t arcade_packs_address(uint8_t* rdram, int32_t which);
int32_t arcade_choice_count_native();
int32_t arcade_choice_random_native(uint32_t r);
int32_t arcade_choice_venue_native(int32_t a);
int32_t arcade_choice_picked_native();
int32_t arcade_choice_current_native(uint8_t venue_byte);
void arcade_announce_frame_native();

// Direct C++ entry points in other native_*.cpp subsystems
namespace native {
void arcctl_port_direct(int port, uint16_t in, int8_t sx, int8_t sy, uint16_t* ob, uint8_t* ox, uint8_t* oy);
void arcctl_frame_direct(int on);
void arcctl_draw_direct(int port, uint32_t rgb);
void comm_settings_direct(int on, int volume, int talk);
void comm_frame_direct(int dbg_on, int arena_cur, int rr_offset);
void guestref_qa_pad_direct(uint32_t pad, int32_t p1, int32_t taunt, uint32_t words_addr);
void arena_choose_direct(int32_t a);
void arena_raw_anim_direct();
void arena_frame_direct();
void arena_page_frame_direct(int menus_on, int on_page);
void arena_page_pad_direct(uint16_t* ob, uint16_t* oe, int ports);
int arena_page_in_sub_direct();
}  // namespace native

namespace native {
namespace logic_core_detail {

uint32_t g_core_ptrs[C_COUNT]{};
bool g_core_ready = false;

uint16_t g_qa_pad_bits[2]{};
int g_qa_pad_frames[2]{};
int8_t g_qa_stick_x = 0;
int g_qa_stick_frames = 0;
int g_qv_p2_start = 0;
int g_pick_wait = 0;
int g_pick_steps = 0;
uint32_t g_dbg_pick_presses = 0;

}  // namespace logic_core_detail
}  // namespace native

namespace {

using namespace native::logic_core_detail;

// Guest address stored in shared-core slot i.
inline u32 A(CIdx i) { return g_core_ptrs[i]; }
// Read the signed 32-bit shared-core variable in slot i.
inline s32 rS32(CIdx i) { return static_cast<s32>(nm::ref<s32>(g_core_ptrs[i])); }
// Write the signed 32-bit shared-core variable in slot i.
inline void wS32(CIdx i, s32 v) { nm::ref<s32>(g_core_ptrs[i]) = v; }
// Read the unsigned 32-bit shared-core variable in slot i.
inline u32 rU32(CIdx i) { return static_cast<u32>(nm::ref<u32>(g_core_ptrs[i])); }
// Write the unsigned 32-bit shared-core variable in slot i.
inline void wU32(CIdx i, u32 v) { nm::ref<u32>(g_core_ptrs[i]) = v; }

// True when p lies inside the game's RDRAM address range (safe to dereference as a guest pointer).
inline bool GAME_PTR(u32 p) { return p >= nm::consts::Memory::kRdramMin && p < nm::consts::Memory::kReadableEnd; }

static_assert(nm::view::WrestlerView::kStride == nm::consts::RecordSize::kWrestler);
static_assert(nm::view::MenuRowView::kStride == nm::consts::RecordSize::kMenuRow);
static_assert(nm::view::Vec3fView::kStride == nm::consts::RecordSize::kVec3f);

constexpr u32 SIG_INTRO = 0x3C028016u;
constexpr u32 SIG_TITLE = 0x27BDFFB8u;

constexpr int SCR_TITLE         = 0;
constexpr int SCR_TRANS_A       = 1;
constexpr int SCR_MULTIPLAY     = 2;
constexpr int SCR_SINGLEPLAY    = 3;
constexpr int SCR_COMMISSIONER  = 4;
constexpr int SCR_ARENA         = static_cast<int>(nm::consts::MenuScreenId::kArena);
constexpr int SCR_PLAYERS       = static_cast<int>(nm::consts::MenuScreenId::kPlayer);
constexpr int SCR_EXHIBITION    = static_cast<int>(nm::consts::MenuScreenId::kMatchType);
constexpr int SCR_RULES         = static_cast<int>(nm::consts::MenuScreenId::kRules);
constexpr int SCR_CHAMPIONSHIP  = 22;
constexpr int SCR_STORY_CARD    = 23;
constexpr int SCR_VS            = 25;
constexpr int SCR_SELECT        = 26;
constexpr int SCR_SELECT2       = 27;
constexpr int SCR_MATCH_RESULTS = 28;
constexpr int SCR_RESULTS       = 29;
constexpr int SCR_TRANS_B       = 41;
constexpr int SCR_MATCH         = static_cast<int>(nm::consts::MenuScreenId::kEntrance);

constexpr int ACT_EXHIBITION      = 0x0402;
constexpr int ACT_SURVIVAL        = 0x0403;
constexpr int ACT_CHAMPIONSHIP    = 0x040C;
constexpr int ACT_RESULTS_NEXT    = 0x0464;
constexpr int SINGLEPLAY_SURVIVAL = 1;

constexpr int SFX_BELL         = 0x0001;
constexpr int SFX_MENU_CONFIRM = 0x0402;
constexpr int SFX_IMPACT       = 0x0413;

constexpr u32 NM_MENU_STRIDE     = 0x138u;
constexpr u32 LEGAL_PAGE_WORDS   = 480u * 240u / 2u / 4u;
constexpr u32 LEGAL_PAGE_HASH    = 0xB53E5BCFu;
constexpr s32 INTRO_THQ_FADE     = 96;
constexpr u32 SIX_HEAP_SHIFT     = 0x20000u;

constexpr u32 NM_TITLE_IDLE_LIMIT   = 900;
constexpr int NM_DEMO_SINGLES_FIRST = 3;
constexpr int NM_DEMO_SINGLES_END   = 11;
constexpr int NM_DEMO_SET_SINGLES   = 1;
constexpr u32 NM_DEMO_RECORDS       = 33u;
constexpr s8  CONTEXT_CHAMPIONSHIP  = static_cast<s8>(nm::consts::MenuContext::kMultiEntrantList);

constexpr u32 FLIGHT        = nm::addr::flight;
constexpr u32 FLIGHT_HIST   = 0x480u;
constexpr u32 FLIGHT_HIST_N = 128u;

constexpr u32 GT_GLOW    = 0x0020u;
constexpr u32 GT_BIG     = 0x8000u;
constexpr u32 COL_PROMPT = 0xFFE040FFu;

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
constexpr u16 BTN_CL    = 0x0002u;
constexpr u16 BTN_CR    = 0x0001u;

constexpr int SC_1      = 30;
constexpr int SC_2      = 31;
constexpr int SC_5      = 34;
constexpr int SC_6      = 35;
constexpr int SC_F2     = 59;
constexpr int SC_F4     = 61;
constexpr int SC_UP     = 82;
constexpr int SC_DOWN   = 81;
constexpr int SC_LEFT   = 80;
constexpr int SC_RIGHT  = 79;
constexpr int SC_RETURN = 40;

constexpr int ATTRACT  = 0;
constexpr int PLAY     = 1;
constexpr int GAMEOVER = 2;

constexpr int GM_NONE   = 0;
constexpr int GM_STORY  = 1;
constexpr int GM_VERSUS = 2;

constexpr int G_NONE   = 0;
constexpr int G_STORY  = 1;
constexpr int G_VERSUS = 2;
constexpr int G_TITLE  = 3;

constexpr int RR_OFF    = 0;
constexpr int RR_SELECT = 1;
constexpr int RR_START  = 2;
constexpr int RR_LIVE   = 3;

constexpr int SP_NONE     = 0;
constexpr int SP_STORY    = 1;
constexpr int SP_RUMBLE   = 2;
constexpr int SP_SURVIVAL = 3;

constexpr u32 FL_PHASE      = 1u;
constexpr u32 FL_GOAL       = 2u;
constexpr u32 FL_PLAYER_OUT = 3u;
constexpr u32 FL_COIN       = 7u;
constexpr u32 FL_CONTINUE   = 8u;

constexpr int CHAMP_FREE_ROW   = 7;
constexpr u32 CHAMP_FREE_DEF   = nm::addr::champ_free_mode_def;
constexpr u16 LABEL_ROYAL_RUMBLE = 0x8502u;
constexpr int CHAMP_CUSTOM_ROW = 8;
constexpr int CHAMP_SURV_ROW   = 9;
constexpr u32 CHAMP_SURV_DEF   = nm::addr::champ_survival_mode_def;
constexpr u16 LABEL_SURVIVAL   = 0x850Au;
constexpr int CHAMP_VERSUS_ROW = 10;
constexpr u16 LABEL_CAGE       = static_cast<u16>(nm::consts::MatchTypeLabel::kRow8520);
constexpr int LIST_ROWS        = 8;
constexpr int PLAYER_ROWS      = 8;
constexpr int ROSTER_N         = 24;
constexpr int NM_SLOTS_CAP     = nm::consts::Slots::kMaxWideSlots;
constexpr int MAX_SAY          = 6;
constexpr u32 SEL_PAGE_SIZE    = 0x38u;
constexpr s32 SEQ_LOAD_PAGE    = 0x71;
constexpr u32 STR_POOL_CAP     = 2048u;

constexpr u8 kWatchedKeys[] = {
    SC_1, SC_2, SC_5, SC_6, SC_F2, SC_F4, SC_UP, SC_DOWN, SC_LEFT, SC_RIGHT, SC_RETURN
};
constexpr s16 kCoinSfx[] = { -1, 149, 132, 156, 142 };
constexpr u8 kOptionFirst[4] = { 0, 4, 11, 17 };
constexpr u8 kOptionLast[4]  = { 3, 10, 16, 24 };

const char* const kCreditWords[10] = {
    "CREDITS 0", "CREDIT 1", "CREDITS 2", "CREDITS 3", "CREDITS 4",
    "CREDITS 5", "CREDITS 6", "CREDITS 7", "CREDITS 8", "CREDITS 9",
};
const char* const kNumberWords[31] = {
    "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12", "13", "14", "15",
    "16", "17", "18", "19", "20", "21", "22", "23", "24", "25", "26", "27", "28", "29", "30",
};

// Host-only core state
u32 g_flight_hist_n = 0;
int g_resume_list_wait = 0;
int g_players_from = 0;
int g_players_done = 0;
int g_players_auto = 0;
u32 g_hdr_addr = nm::addr::arena_header_default_buf;
int g_hdr_scan_screen = -1;
u8  g_key_prev[256 / 8]{};
u8  g_pad_coin_prev[2]{};
u8  g_pad_coin_latch[2]{};
u16 g_held_back[2]{};
u16 g_reg_held[4]{};
int g_intro_legal_done = 0;
int g_demo_a = 0, g_demo_b = 0;
int g_reg_goal_frames = 0, g_reg_leave_asked = 0, g_reg_settle = 0;
u16 g_reg_st_prev[4]{};
int g_story_arena_by_story = 0;
int g_qa_p2_frames = 0;

// Permanent RDRAM string intern pool (preserves glyph-cache identity & says[i].s guest ptrs)
std::unordered_map<std::string, u32> g_str_intern;
u32 g_str_pool_used = 0;

// Copy a host C string into the permanent guest string pool (once per distinct string) and return
// its guest address. Returns 0 if s is null or the pool is not set up, and the pool base when full.
u32 intern_str(const char* s) {
    if (!s) return 0u;
    const u32 pool = A(C_STR_POOL);
    if (!pool) return 0u;
    const std::string key(s);
    auto it = g_str_intern.find(key);
    if (it != g_str_intern.end()) return it->second;
    const u32 len = static_cast<u32>(key.size()) + 1u;
    if (g_str_pool_used + len > STR_POOL_CAP) return pool;
    const u32 addr = pool + g_str_pool_used;
    const P<u8> dst = nm::ptr<u8>(addr);
    for (u32 i = 0; i < len; i++) {
        dst[static_cast<s32>(i)] = static_cast<u8>(s[i]);
    }
    g_str_pool_used = (g_str_pool_used + len + 3u) & ~3u;
    g_str_intern.emplace(key, addr);
    return addr;
}

// Number of wrestler slots in the current match (HUD player count); falls back to 4 if out of range.
inline int nm_slots() {
    const int n = static_cast<u8>(nm::hud_player_count());
    return (n < 1 || n > NM_SLOTS_CAP) ? nm::consts::Slots::kStockSlotCount : n;
}
// Typed view of slot s's wrestler record.
inline nm::view::WrestlerView wrestler(int s) { return nm::view::WrestlerView(nm::addr::wrestler_records)[s]; }
// Typed view of the menu record for the given front-end screen.
inline nm::view::MenuScreenView menu_screen(int screen) {
    return nm::view::MenuScreenView(nm::addr::menu_records + static_cast<u32>(screen) * NM_MENU_STRIDE);
}
// Typed view of controller port i's OSContPad record (6-byte stride).
inline nm::view::OSContPadView cont_pad(u32 i) {
    return nm::view::OSContPadView(nm::addr::controller_read_pads + 6u * i);
}
// Blink phase for the INSERT COIN prompt: lit for 36 of every 60 frames.
inline int coin_lit() { return (rU32(C_FRAME_NO) % 60u) < 36u ? 1 : 0; }
// 1 when neither arcade seat is active.
inline int nobody_playing() {
    const P<s32> active = nm::ptr<s32>(A(C_ACTIVE));
    return !static_cast<s32>(active[0]) && !static_cast<s32>(active[1]) ? 1 : 0;
}
// 1 when a lone player has opened versus from the single-player (story) side.
inline int vs_solo() { return rS32(C_SP_VERSUS) && rS32(C_GAME_MODE) == GM_STORY ? 1 : 0; }
// 1 when the versus menu flow is in effect (two-player versus, or solo versus).
inline int versus_menus() { return rS32(C_GAME_MODE) == GM_VERSUS || vs_solo() ? 1 : 0; }
// 1 when a start press can be honoured: free play, or at least one credit banked.
inline int can_start() { return rS32(C_FREE_PLAY) || rS32(C_CREDITS) > 0 ? 1 : 0; }
// The A/START bits of an edge mask -- the buttons a hijacked menu press consumes.
inline u16 ob_taken(u16 e) { return static_cast<u16>(e & (BTN_A | BTN_START)); }
// Arena choice currently in effect for the game's venue byte (collapses folder arenas to base venue 0..9).
inline int arena_current_now() { return static_cast<int>(arcade_choice_current_native(static_cast<u8>(nm::match_venue()))); }
// Exact arena choice currently in effect (preserves folder arena indices for WWE '12/'13, AKI, VPW, and custom arenas).
inline int arena_comm_choice_now() {
    const int p = static_cast<int>(arcade_choice_picked_native());
    return p >= 0 ? p : static_cast<int>(static_cast<u8>(nm::match_venue()));
}

// Spend one credit (free play costs nothing) and start the credit-display flash.
// Returns 1 if the play was paid for, 0 if there were no credits.
int pay() {
    if (rS32(C_FREE_PLAY)) return 1;
    const s32 cr = rS32(C_CREDITS);
    if (cr <= 0) return 0;
    wS32(C_CREDITS, cr - 1);
    wS32(C_CREDIT_FLASH, 180);
    return 1;
}

// Ask the game which entrance video belongs to a wrestler id / costume pair.
u32 call_entrance_video(u32 id, u32 costume) {
    return native::misc_entrance_video(static_cast<s32>(id), static_cast<s32>(costume));
}

// Play a menu sound effect by id through the game's own sound routine.
void call_play_sound(u32 id) {
    native::aud_play_menu_sound(static_cast<s32>(id));
}

// Run the game's initialiser for one of the main menu pages.
void call_page_init(u32 page) {
    native::otf_open_main_menu_page(static_cast<s32>(page));
}

// Run the game's initialiser for the exhibition match page.
void call_exh_init(void) {
    native::menus_init_match_page();
}

// Locate wrestler/box id in the roster-select page table. On success stores the page index and
// cell (0-8) through the out pointers and returns 1; returns 0 if the id is 0 or not listed.
int sel_find(u16 id, int* page, int* cell) {
    if (id == 0u) return 0;
    const u32 tab = A(C_ROSTER_PAGES_TAB);
    const int n_pages = rS32(C_ROSTER_PAGES_N);
    for (int p = 0; p < n_pages; p++) {
        const u32 pg = tab + SEL_PAGE_SIZE * static_cast<u32>(p);
        u32 n = static_cast<u16>(nm::ref<u16>(pg + 0x24u));
        if (n > 9u) n = 9u;
        for (u32 c = 0; c < n; c++) {
            if (static_cast<u16>(nm::ref<u16>(pg + 4u * c)) == id) {
                *page = p;
                *cell = static_cast<int>(c);
                return 1;
            }
        }
    }
    return 0;
}

// Send an automated button press for the auto-picker: pl < 0 injects on the shared menu pad,
// 0 / 1 go to the QA pad of that seat. Also bumps the debug press counter.
void pick_press(int pl, u16 b) {
    g_dbg_pick_presses = (g_dbg_pick_presses & 0xFF0000u) + 0x10000u + b;
    if (pl < 0) inject_press(b);
    else if (pl == 0) qa_pad(b);
    else qa_pad2(b);
}

// Wrestler id fielded by seat pl in the running match (first owned slot with a valid id), or 0.
u16 slot_wrestler_of(int pl) {
    const P<s8> owners = nm::ptr<s8>(A(C_SLOT_OWNER));
    const P<s32> superstars = nm::ptr<s32>(nm::addr::match_slot_superstars);
    for (int s = 0; s < 4; s++) {
        if (static_cast<s8>(owners[s]) != pl) continue;
        const u32 id = static_cast<u32>(static_cast<s32>(superstars[s])) & 0xFFFFu;
        if (id != 0u && id < 0x1000u) return static_cast<u16>(id);
    }
    return 0u;
}

// Open survival setup: mark the single-player kind and choose the Survival row on the page.
void survival_open(void) {
    wS32(C_SP_KIND, SP_SURVIVAL);
    wS32(C_SV_SETUP, 1);
    native::logic_menu_choose(SCR_SINGLEPLAY, SINGLEPLAY_SURVIVAL, ACT_SURVIVAL);
}

// Settle a challenger match. The winner keeps playing (a winning challenger's wrestler becomes
// the single-player pick), the loser's seat is deactivated, ports are reassigned to the winner,
// and the interrupted single-player run is flagged for resume.
void challenge_decided(int loser) {
    const P<s32> active = nm::ptr<s32>(A(C_ACTIVE));
    const P<s32> lost_pending = nm::ptr<s32>(A(C_LOST_PENDING));
    const P<s32> port_player = nm::ptr<s32>(A(C_PORT_PLAYER));
    const s32 ch = rS32(C_CHALLENGER);
    int winner = loser ^ 1;
    if (winner != ch || !static_cast<s32>(active[winner])) {
        winner = ch ^ 1;
        loser = ch;
    }
    const u16 w = slot_wrestler_of(winner);
    if (w && winner == ch) {
        nm::ref<u16>(A(C_SP_PICK)) = w;
        nm::ref<u8>(A(C_SP_COSTUME)) = 0u;
    }
    active[loser] = 0;
    lost_pending[loser] = 0;
    port_player[0] = winner;
    port_player[1] = loser;
    wS32(C_CHALLENGE_ON, 0);
    wS32(C_CHALLENGE_PLAYED, 0);
    wS32(C_CHALLENGER, -1);
    if (rS32(C_SP_KIND) != SP_NONE) wS32(C_RESUME_PENDING, 1);
}

// After a challenge ends, steer the surviving player back into what they were playing: reopen
// Royal Rumble or Survival, or re-select the belt row and auto-pick their wrestler for story.
// Runs only in the PLAY phase with no goal, continue or injected press pending.
void resume_single(void) {
    if (!rS32(C_RESUME_PENDING) || rS32(C_PHASE) != PLAY || rS32(C_GAME_MODE) != GM_STORY ||
        rS32(C_GOAL) != G_NONE || rS32(C_CONT_PLAYER) >= 0) return;
    if (!in_menus() || menus_loading() || rS32(C_INJECT_FRAMES) > 0) return;
    const s16 scr = nm::menu_screen();
    if (scr == SCR_CHAMPIONSHIP) {
        if (rS32(C_SCR_STABLE) < 20) { g_resume_list_wait = 0; return; }
        const s32 spk = rS32(C_SP_KIND);
        if (spk == SP_RUMBLE) { wS32(C_RESUME_PENDING, 0); native::logic_rr_open(1); return; }
        if (spk == SP_SURVIVAL) { survival_open(); return; }
        menu_screen(SCR_CHAMPIONSHIP).cursor() = static_cast<s16>(rS32(C_SP_BELT));
        if (++g_resume_list_wait < 20) return;
        g_resume_list_wait = -100;
        g_pick_steps = 0;
        g_pick_wait = 30;
        inject_press(BTN_A);
        return;
    }
    const s32 spk = rS32(C_SP_KIND);
    if (is_select(scr) && (spk == SP_STORY || spk == SP_SURVIVAL)) {
        if (rS32(C_SCR_STABLE) < 30) return;
        const int r = auto_pick(static_cast<u16>(nm::ref<u16>(A(C_SP_PICK))));
        if (r != 0) wS32(C_RESUME_PENDING, 0);
    }
}

// Players-page option ids that are offered in versus play.
int versus_option(int id) { return id == 0 || id == 5 || id == 12 || id == 13 || id == 19 || id == 21; }
// Players-page option ids that are offered to a lone player.
int solo_option(int id) { return id == 1 || id == 7 || id == 14 || id == 15 || id == 22; }

// Undo the row filtering done by players_page(): rebuild the full option group that contains the
// highlighted row and point the cursor back at the same option, so the game sees its own layout.
void players_restore() {
    if (!native::logic_nm_arcade()) return;
    const nm::view::MenuScreenView rec = menu_screen(SCR_PLAYERS);
    const u32 items_addr = static_cast<P<void>>(rec.rows()).a;
    if (!GAME_PTR(items_addr)) return;
    const nm::view::MenuRowView rows(items_addr);
    const int cur = static_cast<s16>(rec.cursor());
    if (cur < 0 || cur >= PLAYER_ROWS) return;
    const int id = static_cast<u8>(rows[cur].label_index());
    int g = -1;
    for (int i = 0; i < 4; i++) {
        if (id >= kOptionFirst[i] && id <= kOptionLast[i]) g = i;
    }
    if (g < 0) return;
    for (int i = 0; i < PLAYER_ROWS; i++) {
        const nm::view::MenuRowView row = rows[i];
        const int o = kOptionFirst[g] + i;
        if (o <= kOptionLast[g]) {
            row.flags_hi() = 0u;
            row.alpha() = 0xFFu;
            row.label() = static_cast<u16>(0x0700u | static_cast<u8>(o));
        } else {
            row.flags_hi() = 1u;
            row.alpha() = 0u;
            row.label() = 0xFFFFu;
        }
    }
    rec.cursor() = static_cast<s16>(id - kOptionFirst[g]);
}

// Arcade filter for the players (match-type) page: hide options that do not suit the current
// solo/versus flow, keep the cursor on the same option, and auto-confirm when only one remains.
void players_page(void) {
    if (rS32(C_DBG_NO_PLAYERS) || !native::logic_nm_arcade()) return;
    if (!in_menus()) { g_players_done = 0; return; }
    const s16 scr = nm::menu_screen();
    if (scr != SCR_PLAYERS) { g_players_done = 0; g_players_auto = 0; g_players_from = scr; return; }
    const nm::view::MenuScreenView rec = menu_screen(SCR_PLAYERS);
    const u32 items_addr = static_cast<P<void>>(rec.rows()).a;
    if (!GAME_PTR(items_addr)) return;
    const nm::view::MenuRowView rows(items_addr);
    // Collect the option ids of the rows the game currently shows.
    int ids[PLAYER_ROWS], n = 0, keep[PLAYER_ROWS], k = 0;
    for (int i = 0; i < PLAYER_ROWS; i++) {
        const nm::view::MenuRowView row = rows[i];
        if (static_cast<u8>(row.flags_hi()) || static_cast<u8>(row.label_index()) == 0xFFu) continue;
        ids[n++] = static_cast<u8>(row.label_index());
    }
    if (n == 0) return;
    // Keep only the options valid for this flow; rewrite the rows if any were dropped.
    const int solo = vs_solo();
    for (int i = 0; i < n; i++) {
        if (solo ? solo_option(ids[i]) : versus_option(ids[i])) keep[k++] = ids[i];
    }
    if (k == 0) return;
    if (k != n) {
        const int cur = static_cast<s16>(rec.cursor());
        const int cur_id = (cur >= 0 && cur < PLAYER_ROWS) ? static_cast<int>(static_cast<u8>(rows[cur].label_index())) : -1;
        for (int i = 0; i < PLAYER_ROWS; i++) {
            const nm::view::MenuRowView row = rows[i];
            if (i < k) {
                row.label_index() = static_cast<u8>(keep[i]);
            } else {
                row.flags_hi() = 1u;
                row.alpha() = 0u;
                row.label() = 0xFFFFu;
            }
        }
        rec.cursor() = 0;
        for (int i = 0; i < k; i++) if (keep[i] == cur_id) rec.cursor() = static_cast<s16>(i);
    }
    // With a single option left there is nothing to choose -- confirm it once the page has settled.
    g_players_auto = (k == 1) ? 1 : 0;
    if (k == 1 && !g_players_done && rS32(C_SCR_STABLE) >= 2 && !menus_loading() && rS32(C_INJECT_FRAMES) == 0) {
        g_players_done = 1;
        if (g_players_from == SCR_ARENA) native::logic_menu_change(SCR_EXHIBITION);
        else { players_restore(); native::logic_menu_confirm(SCR_PLAYERS, -1); }
    }
}

// Read big-endian word i of a header image stored byte-wise in guest memory.
u32 hdr_word_guest(u32 base, u32 i) {
    const P<u8> b = nm::ptr<u8>(base + i * 4u);
    return (static_cast<u32>(static_cast<u8>(b[0])) << 24) |
           (static_cast<u32>(static_cast<u8>(b[1])) << 16) |
           (static_cast<u32>(static_cast<u8>(b[2])) << 8) |
           static_cast<u32>(static_cast<u8>(b[3]));
}

// Compare n_words words at a against the stored header image b_guest (quick two-word reject first).
// Returns 1 when they match.
int hdr_is_guest(u32 a, u32 b_guest, u32 n_words) {
    const P<u32> words = nm::ptr<u32>(a);
    if (static_cast<u32>(words[0]) != hdr_word_guest(b_guest, 0u) ||
        static_cast<u32>(words[0x10]) != hdr_word_guest(b_guest, 0x10u)) return 0;
    for (u32 i = 0; i < n_words; i++) {
        if (static_cast<u32>(words[static_cast<s32>(i)]) != hdr_word_guest(b_guest, i)) return 0;
    }
    return 1;
}

// Swap the "EXHIBITION" page header graphic for the "VERSUS" one in arcade mode. Finds the live
// header buffer (default address, else a heap scan once per screen) and overwrites its words.
void header_versus() {
    if (!native::logic_nm_arcade()) return;
    if (!title_loaded() || static_cast<s32>(nm::front_end_mode()) != 0) { g_hdr_scan_screen = -1; return; }
    const u32 exh = A(C_HDR_EXHIBITION);
    const u32 ver = A(C_HDR_VERSUS);
    const u32 n_words = A(C_HDR_BYTES) / 4u;
    if (!exh || !ver || n_words == 0u) return;
    const int scr = static_cast<s16>(nm::menu_screen());
    if (!hdr_is_guest(g_hdr_addr, exh, n_words)) {
        if (hdr_is_guest(g_hdr_addr, ver, n_words) || scr == g_hdr_scan_screen) return;
        g_hdr_scan_screen = scr;
        const u32 w0 = hdr_word_guest(exh, 0u);
        u32 a = 0x80180000u + SIX_HEAP_SHIFT;
        for (; a < 0x80200000u + SIX_HEAP_SHIFT; a += 8u) {
            if (static_cast<u32>(nm::ref<u32>(a)) == w0 && hdr_is_guest(a, exh, n_words)) break;
        }
        if (a >= 0x80200000u) return;
        g_hdr_addr = a;
    }
    const P<u32> dst = nm::ptr<u32>(g_hdr_addr);
    for (u32 i = 0; i < n_words; i++) dst[static_cast<s32>(i)] = hdr_word_guest(ver, i);
}

// Front-end screen the game should return to for the current goal.
int goal_return_screen() {
    const s32 g = rS32(C_GOAL);
    return g == G_TITLE ? SCR_TITLE : g == G_STORY ? SCR_SINGLEPLAY : SCR_MULTIPLAY;
}

// Snap the menu camera to (x, y, z): writes every camera copy, aims the target 500 units ahead,
// sets the camera-move page id and bumps the debug counter.
void menu_cam_put(float x, float y, float z, u32 page) {
    static constexpr u32 kAt[3] = {
        nm::addr::menu_camera,
        nm::addr::menu_camera_kept_turn,
        nm::addr::menu_camera_values,
    };
    for (int i = 0; i < 3; i++) {
        const nm::view::Vec3fView cam(kAt[i]);
        cam.x() = x;
        cam.y() = y;
        cam.z() = z;
    }
    auto& cam_mode = nm::state::tier1().camera_mode;
    cam_mode.menu_eye[0] = x;
    cam_mode.menu_eye[1] = y;
    cam_mode.menu_eye[2] = z;
    cam_mode.menu_target[0] = x;
    cam_mode.menu_target[1] = y;
    cam_mode.menu_target[2] = z + 500.0f;
    nm::menu_camera_move() = static_cast<s32>(page);
    wU32(C_DBG_MENU_CAM, rU32(C_DBG_MENU_CAM) + 1u);
}

// Correct the menu camera after a short-menu jump left it at another page's viewpoint, and
// re-initialise the exhibition page when it was reached that way.
void menu_cam_fix(void) {
    if (!native::logic_nm_arcade() || !in_menus()) return;
    const s16 scr = nm::menu_screen();
    const auto& eye = nm::state::tier1().camera_mode.menu_eye;
    const float ex = eye[0];
    const float ey = eye[1];
    const float ez = eye[2];
    const int is_far = (ex == 0.0f && ey == 200.0f && ez == -1280.0f) ? 1 : 0;
    const int champ  = (ex == 100.0f && ey == 50.0f && ez == 520.0f) ? 1 : 0;
    if ((scr == SCR_SINGLEPLAY || scr == SCR_CHAMPIONSHIP) && is_far) menu_cam_put(100.0f, 50.0f, 520.0f, 14u);
    if (scr == SCR_EXHIBITION && !menus_loading() && (is_far || champ)) {
        menu_cam_put(750.0f, 0.0f, 720.0f, 13u);
        if (exh_is_exhibition()) {
            call_exh_init();
            menu_screen(SCR_EXHIBITION).cursor() = 0;
        }
    }
}

// Put the menu camera at the multiplayer page viewpoint if it is anywhere else.
void menu_cam_multiplay() {
    if (!native::logic_nm_arcade()) return;
    const auto& eye = nm::state::tier1().camera_mode.menu_eye;
    const float ex = eye[0];
    const float ey = eye[1];
    const float ez = eye[2];
    if (ex != 750.0f || ey != 0.0f || ez != 720.0f) menu_cam_put(750.0f, 0.0f, 720.0f, 13u);
}

// Arcade goal router, run each frame while a goal (title / story / versus) is set. Fades out
// movies, skips the intro, asks a running match to quit, then steps the menus to the target
// page. dt is the number of frames elapsed; a goal is abandoned after 60 seconds.
void route(int dt) {
    menu_cam_fix();
    const s32 g = rS32(C_GOAL);
    if (g == G_NONE) return;
    const s32 gf = rS32(C_GOAL_FRAMES) + dt;
    wS32(C_GOAL_FRAMES, gf);
    if (rS32(C_GOAL_WAIT) > 0) wS32(C_GOAL_WAIT, rS32(C_GOAL_WAIT) - dt);
    if (rS32(C_LEAVE_FAST) && !match_running()) wS32(C_GOAL_WAIT, 0);
    if (gf > 60 * 60) { wS32(C_GOAL, G_NONE); return; }
    const s32 mode = nm::front_end_mode();

    // Movie / cut-scene mode: request a fade-out and wait.
    if (mode == -6) {
        const u16 f = nm::match_frames();
        if (f != 0xFFFFu && static_cast<s8>(nm::match_fading_in()) == 0) {
            nm::match_fade_flags() |= static_cast<u8>(0x80u);
        }
        return;
    }
    if (intro_running()) { nm::front_end_mode() = 1; return; }
    // Not in the menus yet (match or scene running): hurry the scene, lift the banner pause, and
    // ask the match to leave, retrying if the request was ignored for a second.
    if (!in_menus()) {
        const s32 step = nm::front_end_sequence();
        if (rS32(C_LEAVE_FAST) && mode == 0 && static_cast<s16>(nm::menu_screen()) == SCR_MATCH && step > 0 && step < 30) {
            nm::front_end_sequence() = 30;
        }
        if (match_running() && rS32(C_LEAVE_FAST) && rS32(C_GOAL_WAIT) <= 0 && !rS32(C_LEAVE_ASKED) &&
            static_cast<s8>(nm::match_fading_in()) != 0) {
            nm::match_fading_in() = 0;
        }
        if (rS32(C_GOAL_WAIT) <= 0 && rS32(C_BANNER_PAUSED)) {
            if (match_running()) nm::match_paused() = 0;
            wS32(C_BANNER_PAUSED, 0);
        }
        if (rS32(C_LEAVE_ASKED) && match_running() && gf - rS32(C_LEAVE_ASKED_AT) > 60 &&
            static_cast<s16>(nm::match_leave_frames()) == 0 && static_cast<s8>(nm::match_done()) == 0) {
            wS32(C_LEAVE_ASKED, 0);
            wU32(C_DBG_LEAVE_RETRIES, rU32(C_DBG_LEAVE_RETRIES) + 1u);
        }
        if (match_running() && !rS32(C_LEAVE_ASKED) && rS32(C_GOAL_WAIT) <= 0 &&
            static_cast<s16>(nm::match_leave_frames()) == 0 && static_cast<s8>(nm::match_done()) == 0 &&
            static_cast<s8>(nm::match_fading_in()) == 0) {
            nm::match_quit() = 1;
            nm::match_leave_frames() = static_cast<s16>(rS32(C_LEAVE_FAST) ? 1 : 60);
            wS32(C_LEAVE_ASKED, 1);
            wS32(C_LEAVE_ASKED_AT, gf);
        }
        if (rS32(C_LEAVE_ASKED) || mode != -2) nm::return_screen() = static_cast<s16>(goal_return_screen());
        return;
    }

    // In the menus: nothing to do on transition screens, otherwise move toward the goal page.
    s16 scr = nm::menu_screen();
    if (scr == SCR_TRANS_A || scr == SCR_TRANS_B || scr == SCR_MATCH) return;
    switch (g) {
    case G_TITLE:
        if (scr == SCR_TITLE) { wS32(C_GOAL, G_NONE); return; }
        nm::return_screen() = SCR_TITLE;
        nm::front_end_mode() = -1;
        return;
    case G_STORY:
        if (menus_loading()) return;
        if (!rS32(C_SHORT_MENUS)) {
            if (scr == SCR_TITLE) { nm::screen_changed() = 1; native::logic_menu_change(SCR_MULTIPLAY); }
            else wS32(C_GOAL, G_NONE);
            return;
        }
        {
            const int fresh = (scr == SCR_TITLE) ? 1 : 0;
            if (fresh) {
                nm::screen_changed() = 1;
                native::logic_menu_change(SCR_MULTIPLAY);
                scr = nm::menu_screen();
            }
            if (scr == SCR_CHAMPIONSHIP || is_select(scr)) { wS32(C_GOAL, G_NONE); return; }
            if (!fresh) {
                nm::screen_changed() = 1;
                native::logic_menu_change(SCR_MULTIPLAY);
                call_page_init(SCR_SINGLEPLAY);
                menu_cam_put(100.0f, 50.0f, 520.0f, 14u);
            }
            native::logic_menu_choose(SCR_SINGLEPLAY, 0, ACT_CHAMPIONSHIP);
        }
        return;
    case G_VERSUS:
        if (!rS32(C_SHORT_MENUS)) {
            if (scr == SCR_TITLE) { nm::screen_changed() = 1; native::logic_menu_change(SCR_MULTIPLAY); }
            else wS32(C_GOAL, G_NONE);
            return;
        }
        if (scr == SCR_EXHIBITION) { wS32(C_GOAL, G_NONE); return; }
        menu_cam_multiplay();
        if (scr != SCR_MULTIPLAY) {
            call_page_init(SCR_MULTIPLAY);
            nm::screen_history_count() = 0;
        }
        if (native::logic_menu_choose(SCR_MULTIPLAY, 0, ACT_EXHIBITION) >= 0 && !rS32(C_DBG_KEEP_VOICE)) {
            nm::menu_sound() = -1;
        }
        return;
    }
}

// Lone player chose the Versus row: switch to solo-versus and head for the versus menus.
void vs_open() {
    wS32(C_SP_VERSUS, 1);
    wS32(C_SP_KIND, SP_NONE);
    native::logic_set_goal(G_VERSUS, 0);
    if (rS32(C_SFX_PENDING) < 0) wS32(C_SFX_PENDING, SFX_MENU_CONFIRM);
}

// Lone player backed out of versus: return to the story page and restore the cursor later.
void vs_back() {
    wS32(C_SP_VERSUS, 0);
    wS32(C_VS_CURSOR_PENDING, 1);
    native::logic_set_goal(G_STORY, 0);
}

// Sample the watched keyboard scancodes and latch each new key-down into the shared key latch.
void poll_keys() {
    const P<u8> kl = nm::ptr<u8>(A(C_KEY_LATCH));
    for (unsigned k = 0; k < sizeof(kWatchedKeys); k++) {
        const int sc = kWatchedKeys[k];
        const int down = arcade_key_down_native(sc);
        const int idx = sc >> 3;
        const int bit = 1 << (sc & 7);
        const int was = (g_key_prev[idx] & bit) != 0;
        if (down) g_key_prev[idx] |= static_cast<u8>(bit);
        else g_key_prev[idx] &= static_cast<u8>(~bit);
        if (down && !was) kl[idx] |= static_cast<u8>(bit);
    }
}

// Consume the latched press for scancode sc; returns 1 if it had been pressed since last asked.
int key_edge(int sc) {
    const P<u8> kl = nm::ptr<u8>(A(C_KEY_LATCH));
    const int idx = sc >> 3;
    const int bit = 1 << (sc & 7);
    const u8 cur = kl[idx];
    const int hit = (cur & bit) != 0;
    kl[idx] = static_cast<u8>(cur & ~bit);
    return hit;
}

// Fetch and clear the latched button presses for pad i.
u16 take_pressed(int i) {
    const Ref<u16> pl = nm::ptr<u16>(A(C_PAD_LATCH))[i];
    const u16 v = pl;
    pl = 0u;
    return v;
}

// Final stage of the pad hook: merge debug/auto-injected presses into port 0, write the buttons
// and stick bytes into the game's pad records, and (without the TitanTron feature) step the
// entrance sequence past its video-pick states using the game's own entrance video choice.
void pads_out(u16* ob, u8* ox, u8* oy) {
    const s32 dif = rS32(C_DBG_INJECT_FRAMES);
    if (dif > 0) {
        const u16 di = static_cast<u16>(rS32(C_DBG_INJECT));
        if (dif == 4) nm::pad_pressed() |= di;
        wS32(C_DBG_INJECT_FRAMES, dif - 1);
        ob[0] |= di;
    }
    const s32 inj_f = rS32(C_INJECT_FRAMES);
    if (inj_f > 0) {
        const u16 ib = nm::ref<u16>(A(C_INJECT_BITS));
        if (inj_f == 3) nm::pad_pressed() |= ib;
        wS32(C_INJECT_FRAMES, inj_f - 1);
        ob[0] |= ib;
    }
    for (int i = 0; i < 4; i++) {
        const nm::view::OSContPadView pad = cont_pad(static_cast<u32>(i));
        pad.button() = ob[i];
        pad.stick_x() = ox[i];
        pad.stick_y() = oy[i];
    }
    if (!rS32(C_TITANTRON) && static_cast<s32>(nm::front_end_mode()) == 0 && static_cast<s16>(nm::menu_screen()) == SCR_MATCH) {
        const s32 st = nm::front_end_sequence();
        if (st == 4 || st == 10) {
            const s32 who = nm::entering_entrant();
            if (who >= 0 && who < 4) {
                const u32 vid = call_entrance_video(
                    static_cast<u32>(static_cast<s32>(nm::ptr<s32>(nm::addr::match_slot_superstars)[who])),
                    static_cast<u32>(static_cast<s32>(nm::ptr<s32>(nm::addr::match_slot_costumes)[who])));
                native::tron_video_picked_direct(static_cast<s32>(vid));
            }
            nm::front_end_sequence() = st + 1;
        }
    }
}

// Pad path for the regular (non-arcade) game: passes the four pads through, but intercepts presses
// on the story list / custom-story row of the championship page, forwards the arena page, applies
// the arcade control scheme during a match, and blanks everything while the operator menu is open.
void regular_pads(const u16* raw, const u16* edge) {
    u16 ob[4]{}, oe[4]{};
    u8 ox[4]{}, oy[4]{};
    const int op = rS32(C_OP_OPEN);
    for (int i = 0; i < 4; i++) {
        const nm::view::OSContPadView pad = cont_pad(static_cast<u32>(i));
        ob[i] = raw[i];
        oe[i] = edge[i];
        ox[i] = pad.stick_x();
        oy[i] = pad.stick_y();
        g_reg_held[i] &= raw[i];
        if (op) { ob[i] = 0; oe[i] = 0; ox[i] = 0; oy[i] = 0; }
    }
    // Menu interception: story list paging/pick/back and opening the custom-story list.
    if (!op && in_menus() && !menus_loading()) {
        const s16 scr = nm::menu_screen();
        const nm::view::MenuScreenView champ = menu_screen(SCR_CHAMPIONSHIP);
        const u16 any = static_cast<u16>(oe[0] | oe[1] | oe[2] | oe[3]);
        if (scr == SCR_CHAMPIONSHIP && rS32(C_CUSTOM_LAUNCH)) {
            for (int i = 0; i < 4; i++) ob[i] = 0;
        } else if (scr == SCR_CHAMPIONSHIP && rS32(C_LIST_ON)) {
            const int cur = static_cast<s16>(champ.cursor());
            const s32 lt = rS32(C_LIST_TOP);
            if (any & (BTN_A | BTN_START)) wS32(C_LIST_PICK_PENDING, lt + cur);
            else if (any & BTN_B) wS32(C_LIST_BACK_PENDING, 1);
            else if ((any & BTN_R) && lt + LIST_ROWS < list_count()) {
                wS32(C_LIST_TOP, lt + LIST_ROWS);
                champ.cursor() = 0;
                native::logic_list_fade_in();
            } else if ((any & BTN_L) && lt > 0) {
                wS32(C_LIST_TOP, lt - LIST_ROWS);
                champ.cursor() = 0;
                native::logic_list_fade_in();
            }
            for (int i = 0; i < 4; i++) {
                g_reg_held[i] |= static_cast<u16>(oe[i] & (BTN_A | BTN_START | BTN_B | BTN_L | BTN_R | BTN_Z));
                ob[i] &= static_cast<u16>(~(BTN_A | BTN_START | BTN_B | BTN_L | BTN_R | BTN_Z));
            }
            nm::pad_pressed() &= static_cast<u16>(~(BTN_A | BTN_START | BTN_B | BTN_L | BTN_R));
        }
        if (scr == SCR_ARENA) native::arena_page_pad_direct(ob, oe, 4);
    }
    // Drop buttons still held from an intercepted press, then apply arcade controls in a match.
    for (int i = 0; i < 4; i++) ob[i] &= static_cast<u16>(~g_reg_held[i]);
    if (!op && rS32(C_ARC_CONTROLS) && match_running() && !static_cast<s16>(nm::match_paused())) {
        for (int port = 0; port < 2; port++) {
            native::arcctl_port_direct(port, ob[port], static_cast<s8>(ox[port]), static_cast<s8>(oy[port]),
                                       &ob[port], &ox[port], &oy[port]);
        }
    }
    native::targeting_pad_hook(ob, ox, oy, !op && match_running() && !static_cast<s16>(nm::match_paused()),
                               rS32(C_ARC_CONTROLS) != 0);
    pads_out(ob, ox, oy);
}

// Sparse hash (every 57th word) of the legal-notice page image, used to recognise it.
u32 legal_page_hash() {
    const P<u32> page = nm::ptr<u32>(nm::addr::nm_legal_page);
    u32 h = 0u;
    for (u32 i = 0; i < LEGAL_PAGE_WORDS; i += 57u) {
        h = h * 31u + static_cast<u32>(page[static_cast<s32>(i)]);
    }
    return h;
}

// Shorten the boot intro: once the legal page is recognised it is blanked, and the intro clock
// is advanced so the logo fade starts sooner (sooner still after the first boot).
void intro_service() {
    const P<u32> first_flag = nm::ptr<u32>(nm::addr::intro_first_flag);
    if (static_cast<u32>(nm::ref<u32>(nm::addr::sig_intro_addr)) != SIG_INTRO ||
        static_cast<u32>(static_cast<s32>(nm::intro_entry_now())) != nm::addr::intro_first_flag ||
        static_cast<u32>(first_flag[0]) != 0x00000000u ||
        static_cast<u32>(first_flag[1]) != 0x01860101u) {
        g_intro_legal_done = 0;
        return;
    }
    const s32 t = (static_cast<s32>(nm::intro_time()) - static_cast<s32>(nm::intro_start())) / 2;
    if (t < 0 || t >= INTRO_THQ_FADE) return;
    if (!g_intro_legal_done) {
        if (legal_page_hash() != LEGAL_PAGE_HASH) return;
        const P<u32> page = nm::ptr<u32>(nm::addr::nm_legal_page);
        for (u32 i = 0; i < LEGAL_PAGE_WORDS; i++) page[static_cast<s32>(i)] = 0u;
        g_intro_legal_done = 1;
    }
    const s32 from = rS32(C_BOOTED) ? INTRO_THQ_FADE - 24 : INTRO_THQ_FADE - 56;
    if (t < from) nm::intro_start() = static_cast<s32>(nm::intro_time()) - 2 * from;
}

// Point every singles record of the attract demo table at wrestlers w0 vs w1.
void patch_demo_table(u16 w0, u16 w1) {
    for (int r = NM_DEMO_SINGLES_FIRST; r < NM_DEMO_SINGLES_END; r++) {
        const P<u16> rec = nm::ptr<u16>(nm::addr::demo_match_records + 10u * static_cast<u32>(r));
        rec[0] = w0; rec[1] = w1; rec[2] = 0u; rec[3] = 0u;
    }
}

// Replace wrestlers that have been removed from the roster in every demo-match record with a
// stand-in that is not already in that record (costume nibble preserved).
void demo_table_removed(void) {
    if (native::roster_removed_n() <= 0 || !title_loaded()) return;
    for (u32 r = 0; r < NM_DEMO_RECORDS; r++) {
        const P<u16> rec = nm::ptr<u16>(nm::addr::demo_match_records + 10u * r);
        for (u32 k = 0; k < 4u; k++) {
            const u16 v = rec[static_cast<s32>(k)];
            const u16 id = static_cast<u16>(v & 0x0FFFu);
            if (!id || !native::roster_id_removed(id)) continue;
            u16 s = 0u;
            for (int nth = 0; nth < 8 && !s; nth++) {
                const u16 c = native::roster_stand_in(id, nth);
                if (!c) break;
                int there = 0;
                for (u32 j = 0; j < 4u; j++) {
                    if ((static_cast<u16>(rec[static_cast<s32>(j)]) & 0x0FFFu) == c) there = 1;
                }
                if (!there) s = c;
            }
            if (s) rec[static_cast<s32>(k)] = static_cast<u16>((v & 0xF000u) | s);
        }
    }
}

// Keep the attract loop moving on the title screen: pick two different random wrestlers (never
// removed ones) for the next demo, patch the demo table, select demo vs. movie in the attract
// counter, and shorten the title idle time.
void drive_title() {
    if (!native::logic_nm_arcade()) return;
    if (!rS32(C_ATTRACT_ON)) return;
    if (!on_title() || rS32(C_PHASE) != ATTRACT || rS32(C_GOAL) != G_NONE) return;
    const s32 idle = nm::title_idle();
    const auto& tc_pool = arcade_defaults_attract_pool_native();
    if (tc_pool.size() >= 2u) {
        static u16 s_tc_a = 0u, s_tc_b = 0u;
        if ((idle >= 0 && idle < 20) || s_tc_a == 0u || s_tc_b == 0u) {
            const size_t n = tc_pool.size();
            const size_t ia = static_cast<size_t>(native::logic_rng() % static_cast<u32>(n));
            size_t ib = static_cast<size_t>(native::logic_rng() % static_cast<u32>(n - 1u));
            if (ib >= ia) ib++;
            s_tc_a = tc_pool[ia];
            s_tc_b = tc_pool[ib];
        }
        patch_demo_table(s_tc_a, s_tc_b);
    } else {
        const P<u16> rid = nm::ptr<u16>(A(C_ROSTER_ID));
        if (idle >= 0 && idle < 20) {
            g_demo_a = static_cast<int>(native::logic_rng() % static_cast<u32>(ROSTER_N));
            const int r = static_cast<int>(native::logic_rng() % static_cast<u32>(ROSTER_N - 1));
            g_demo_b = r >= g_demo_a ? r + 1 : r;
            if (native::roster_removed_n() > 0) {
                for (int t = 0; t < ROSTER_N; t++) {
                    const u16 ida = rid[g_demo_a];
                    const u16 idb = rid[g_demo_b];
                    if (!native::roster_id_removed(ida) && !native::roster_id_removed(idb) && g_demo_a != g_demo_b) break;
                    if (native::roster_id_removed(ida)) g_demo_a = (g_demo_a + 1) % ROSTER_N;
                    else g_demo_b = (g_demo_b + 1) % ROSTER_N;
                }
            }
        }
        patch_demo_table(rid[g_demo_a], rid[g_demo_b]);
    }
    const u8 counter = nm::attract_counter();
    if (!(counter & 1u)) {
        nm::attract_counter() = rS32(C_ATTRACT_DEMOS)
            ? static_cast<u8>(NM_DEMO_SET_SINGLES * 2)
            : static_cast<u8>(counter | 1u);
    }
    if (idle >= 0 && idle < static_cast<s32>(NM_TITLE_IDLE_LIMIT) - 300) {
        nm::title_idle() = static_cast<s32>(NM_TITLE_IDLE_LIMIT) - 300;
    }
}

// Schedule the Royal Rumble state restore in `wait` frames (at least one).
void rr_continue(int wait) {
    wS32(C_RR_RESTORE_DUE, wait > 0 ? wait : 1);
}

// Watch the running match for the arcade rules. Once every wrestler is in, record which seat
// owns each slot; afterwards detect a seat whose wrestlers are all eliminated and either settle
// the challenge, start a Rumble continue, or queue the continue countdown for that seat.
void watch_match() {
    if (!match_running() || static_cast<u16>(nm::match_frames()) < 10u) {
        wS32(C_MATCH_ARMED, 0);
        return;
    }
    const P<s32> elim_secs = nm::ptr<s32>(nm::addr::slot_elimination_seconds);
    const P<s32> match_lost = nm::ptr<s32>(A(C_MATCH_LOST));
    const P<s8> slot_owner = nm::ptr<s8>(A(C_SLOT_OWNER));
    // Arming: wait for all four slots to be in the match, then map slots to seats.
    if (!rS32(C_MATCH_ARMED)) {
        int all_in = 1;
        for (int s = 0; s < 4; s++) {
            if (static_cast<s32>(elim_secs[s]) >= 0) all_in = 0;
        }
        if (!all_in) return;
        wS32(C_MATCH_ARMED, 1);
        match_lost[0] = 0;
        match_lost[1] = 0;
        if (rS32(C_CHALLENGE_ON) && rS32(C_GAME_MODE) == GM_VERSUS && !rS32(C_CHALLENGE_OLD)) {
            wS32(C_CHALLENGE_PLAYED, 1);
        }
        const P<s32> slot_pads = nm::ptr<s32>(nm::addr::match_slot_controllers);
        const P<u8> slot_human = nm::ptr<u8>(nm::addr::slot_human_flags);
        const P<s32> port_player = nm::ptr<s32>(A(C_PORT_PLAYER));
        for (int s = 0; s < 4; s++) {
            const s32 pad = slot_pads[s];
            const s8 owner = ((pad == 1 || pad == 2) && static_cast<u8>(slot_human[s]) != 0u)
                ? static_cast<s8>(static_cast<s32>(port_player[pad - 1]))
                : static_cast<s8>(-1);
            slot_owner[s] = owner;
        }
        return;
    }
    // Armed: a seat has lost once every slot it owns has an elimination time.
    const P<s32> active = nm::ptr<s32>(A(C_ACTIVE));
    const P<s32> lost_pending = nm::ptr<s32>(A(C_LOST_PENDING));
    for (int pl = 0; pl < 2; pl++) {
        if (!static_cast<s32>(active[pl]) || static_cast<s32>(match_lost[pl])) continue;
        int owns = 0, out = 1;
        for (int s = 0; s < 4; s++) {
            if (static_cast<s8>(slot_owner[s]) != pl) continue;
            owns = 1;
            if (static_cast<s32>(elim_secs[s]) < 0) out = 0;
        }
        if (owns && out) {
            match_lost[pl] = 1;
            if (rS32(C_CHALLENGE_ON)) { challenge_decided(pl); return; }
            if (rS32(C_RR_CONT_ON) && rS32(C_GAME_MODE) == GM_STORY && rS32(C_SP_KIND) == SP_RUMBLE && rS32(C_RR_MODE) == RR_LIVE) {
                wS32(C_RR_PLAYER_OUT, 1);
                native::logic_flight_event(FL_PLAYER_OUT, static_cast<u32>(pl), static_cast<u32>(rS32(C_FREE_PLAY)));
                native::logic_rumble_capture();
                if (rS32(C_FREE_PLAY)) { rr_continue(90); continue; }
            }
            if (!rS32(C_FREE_PLAY)) lost_pending[pl] = 1;
        }
    }
}

// 1 when seat pl may buy a full-power refill with START: credits (not free play), seat active with a
// wrestler still in an armed, unpaused, unfinished match, and no continue/challenge/goal pending.
int power_start_ok(int pl) {
    if (rS32(C_FREE_PLAY) || rS32(C_CREDITS) <= 0 || !static_cast<s32>(nm::ptr<s32>(A(C_ACTIVE))[pl]) ||
        rS32(C_CONT_PLAYER) == pl || rS32(C_CHALLENGER_FRAMES) > 0 || rS32(C_GOAL) != G_NONE) return 0;
    if (!match_running() || !rS32(C_MATCH_ARMED) || static_cast<s32>(nm::ptr<s32>(A(C_MATCH_LOST))[pl]) ||
        static_cast<s8>(nm::match_done()) != 0 || static_cast<s16>(nm::match_paused()) != 0) return 0;
    const P<s8> slot_owner = nm::ptr<s8>(A(C_SLOT_OWNER));
    const P<s32> elim_secs = nm::ptr<s32>(nm::addr::slot_elimination_seconds);
    for (int s = 0; s < 4; s++) {
        if (static_cast<s8>(slot_owner[s]) == pl && static_cast<s32>(elim_secs[s]) < 0) return 1;
    }
    return 0;
}

// Give full power to every wrestler seat pl still has in the match.
void power_fill(int pl) {
    const P<s8> slot_owner = nm::ptr<s8>(A(C_SLOT_OWNER));
    const P<s32> elim_secs = nm::ptr<s32>(nm::addr::slot_elimination_seconds);
    for (int s = 0; s < 4; s++) {
        if (static_cast<s8>(slot_owner[s]) == pl && static_cast<s32>(elim_secs[s]) < 0) {
            native::logic_full_power(s);
        }
    }
    wU32(C_DBG_POWER_FILLS, rU32(C_DBG_POWER_FILLS) + 1u);
}

// Menu idle timeout: after the configured seconds without input in the menus, clear all
// single-player/challenge state and end the game quietly (no GAME OVER banner).
void menu_idle(int dt) {
    const int menus = in_menus() && !menus_loading() && static_cast<s16>(nm::menu_screen()) != SCR_MATCH;
    const s32 secs = rS32(C_MENU_IDLE_SECS);
    if (!menus || secs <= 0 || rS32(C_OP_OPEN) || rS32(C_CONT_PLAYER) >= 0 ||
        rS32(C_CHALLENGER_FRAMES) > 0 || rS32(C_GOAL) != G_NONE || rS32(C_CHALLENGE_ON)) {
        wS32(C_MENU_IDLE_FRAMES, 0);
        return;
    }
    const s32 mf = rS32(C_MENU_IDLE_FRAMES) + dt;
    wS32(C_MENU_IDLE_FRAMES, mf);
    if (mf < secs * 60) return;
    wS32(C_MENU_IDLE_FRAMES, 0);
    wU32(C_DBG_MENU_IDLE, rU32(C_DBG_MENU_IDLE) + 1u);
    wS32(C_CHALLENGE_ON, 0);
    wS32(C_CHALLENGE_PLAYED, 0);
    wS32(C_CHALLENGER, -1);
    wS32(C_RESUME_PENDING, 0);
    wS32(C_SP_KIND, SP_NONE);
    wS32(C_SP_CUSTOM, 0);
    wS32(C_CUSTOM_LAUNCH, 0);
    wS32(C_RR_PLAYER_OUT, 0);
    wS32(C_RR_RESTORE_DUE, 0);
    native::logic_start_game_over();
    wS32(C_QUIET_OVER, 1);
}

// Text for the credit display: "FREE PLAY" or the "CREDITS n" word (clamped to 0-9).
const char* credits_word() {
    if (rS32(C_FREE_PLAY)) return "FREE PLAY";
    s32 c = rS32(C_CREDITS);
    if (c < 0) c = 0;
    if (c > 9) c = 9;
    return kCreditWords[c];
}

// 1 when the title screen itself is showing (title code loaded, menu mode, title screen id).
int says_on_title() {
    return title_loaded() && static_cast<s32>(nm::front_end_mode()) == 0 && static_cast<s16>(nm::menu_screen()) == SCR_TITLE;
}

// Draw a host string with the game's own text renderer (string interned into guest memory).
void draw_gtext_lit(const char* s, u32 style, int cx, int y, u32 rgba) {
    native::draw_gtext_guest(intern_str(s), style, cx, y, rgba);
}

// Draw text, except on the title screen where it is queued in the shared "says" table (string,
// style, centre x, adjusted y) so the title's own draw pass renders it.
void say_text(const char* s, u32 style, int cx, int y, u32 rgba) {
    const u32 str_addr = intern_str(s);
    if (says_on_title()) {
        const s32 n = rS32(C_N_SAYS);
        if (n < MAX_SAY) {
            const int h = ((style & GT_BIG) ? 25 : 15) + ((style & GT_GLOW) ? 16 : 0);
            const u32 t = A(C_SAYS) + 12u * static_cast<u32>(n);
            nm::ref<u32>(t + 0u) = str_addr;
            nm::ref<u32>(t + 4u) = style;
            nm::ref<s16>(t + 8u) = static_cast<s16>(cx);
            nm::ref<s16>(t + 10u) = static_cast<s16>(y + h / 2 - 5);
            wS32(C_N_SAYS, n + 1);
        }
        return;
    }
    native::draw_gtext_guest(str_addr, style, cx, y, rgba);
}

// Draw the credit display at the top centre; moved down in matches with more than four slots.
void draw_credits(int row) {
    (void)row;
    int y = 4;
    if (match_running() && nm_slots() > 4) y = rS32(C_CONT_PLAYER) >= 0 ? 182 : 50;
    say_text(credits_word(), GT_GLOW, 240, y, 0xFFFFFFFFu);
}

// Continue countdown for one seat at a time. Claims the next seat with a pending loss, lets A/B
// hurry the timer, resumes on a paid START, and on timeout deactivates the seat (game over when
// nobody is left). pr = pressed buttons per seat, start = START pressed per seat.
void continue_screen(u16 pr[2], int start[2]) {
    const P<s32> lost_pending = nm::ptr<s32>(A(C_LOST_PENDING));
    s32 cp = rS32(C_CONT_PLAYER);
    if (cp < 0) {
        for (int pl = 0; pl < 2; pl++) {
            if (static_cast<s32>(lost_pending[pl])) {
                lost_pending[pl] = 0;
                cp = pl;
                wS32(C_CONT_PLAYER, pl);
                wS32(C_CONT_FRAMES, 0);
                break;
            }
        }
        if (cp < 0) return;
    }
    // Service the active countdown: speed-up, paid continue, or timeout.
    const int pl = cp;
    s32 cf = rS32(C_CONT_FRAMES);
    const int secs = rS32(C_CONTINUE_SECS) - cf / 60;
    if (pr[pl] & (BTN_A | BTN_B)) { cf += 20; wS32(C_CONT_FRAMES, cf); }
    if (start[pl] && pay()) {
        native::logic_flight_event(FL_CONTINUE, static_cast<u32>(pl), static_cast<u32>(rS32(C_RR_PLAYER_OUT)));
        wS32(C_CONT_PLAYER, -1);
        if (rS32(C_RR_PLAYER_OUT) && rS32(C_SP_KIND) == SP_RUMBLE) rr_continue(0);
        return;
    }
    if (secs < 0) {
        nm::ptr<s32>(A(C_ACTIVE))[pl] = 0;
        wS32(C_CONT_PLAYER, -1);
        if (nobody_playing() && !static_cast<s32>(lost_pending[0]) && !static_cast<s32>(lost_pending[1])) {
            native::logic_start_game_over();
        }
        return;
    }
    // Draw the PLAYER n / CONTINUE? / seconds / prompt overlay.
    draw_gtext_lit(pl == 0 ? "PLAYER 1" : "PLAYER 2", GT_GLOW, 240, 52, pl == 0 ? 0xFF5040FFu : 0x60D0FFFFu);
    draw_gtext_lit("CONTINUE?", GT_BIG | GT_GLOW, 240, 70, 0xFFE040FFu);
    draw_gtext_lit(kNumberWords[secs > 30 ? 30 : secs], GT_BIG | GT_GLOW, 240, 104, 0xFFFFFFFFu);
    if (can_start() || coin_lit()) {
        draw_gtext_lit(can_start() ? "PRESS START" : "INSERT COIN", GT_BIG | GT_GLOW, 240, 146, COL_PROMPT);
    }
    draw_credits(28);
}

// Extend the flight-recorder block with draw-list counts, free-heap statistics (largest block,
// block count), match frame, per-wrestler state words, and a 128-entry rolling history record.
void flight_more() {
    const u32 draws = static_cast<u16>(static_cast<s16>(nm::draw_list_count()));
    const u32 pool  = static_cast<u16>(static_cast<s16>(nm::draw_list_counts()));
    u32 largest = 0u, blocks = 0u;
    const u32 freep = static_cast<P<void>>(nm::heap_free_list()).a;
    u32 p = freep;
    if (GAME_PTR(p)) {
        do {
            const nm::view::FreeBlockView blk(p);
            const u32 sz = static_cast<u32>(static_cast<s32>(blk.units())) * 16u;
            if (sz > largest) largest = sz;
            blocks++;
            p = static_cast<P<void>>(blk.next()).a;
        } while (p != freep && blocks < 400u && GAME_PTR(p));
    }
    nm::ref<u32>(FLIGHT + 0x44u) = (draws << 16) | pool;
    nm::ref<u32>(FLIGHT + 0x48u) = ((largest >> 10) << 16) | blocks;
    nm::ref<u32>(FLIGHT + 0x4Cu) = static_cast<u16>(nm::match_frames());
    u32 st = 0u;
    for (int s = 0; s < nm::consts::Slots::kMaxEngineSlotCount; s++) {
        const nm::view::WrestlerView w = wrestler(s);
        const u32 wstate = static_cast<u32>(static_cast<s32>(w.state()));
        nm::ref<u32>(FLIGHT + 0x50u + 4u * static_cast<u32>(s)) =
            (static_cast<u32>(static_cast<u16>(w.superstar())) << 16) | (wstate & 0xFFFFu);
        st |= (wstate & 0xFFu) << (4u * static_cast<u32>(s));
    }
    const P<u32> h = nm::ptr<u32>(FLIGHT + FLIGHT_HIST + (g_flight_hist_n % FLIGHT_HIST_N) * 16u);
    h[0] = (rU32(C_FRAME_NO) << 16) | (static_cast<u32>(static_cast<u16>(nm::match_frames())) & 0xFFFFu);
    h[1] = (draws << 16) | pool;
    h[2] = ((largest >> 10) << 16) | blocks;
    h[3] = st;
    g_flight_hist_n++;
    nm::ref<u32>(FLIGHT + 0x68u) = g_flight_hist_n;
}

// Per-frame intro/title housekeeping: remember the title was reached, skip the intro when the
// splash is disabled, and hold the title idle timer at zero when attract mode is off.
void splash_attract_service() {
    if (on_title()) wS32(C_TITLE_SEEN, 1);
    if (!rS32(C_SPLASH_ON) && !rS32(C_TITLE_SEEN) && intro_running()) nm::front_end_mode() = 1;
    if (!rS32(C_ATTRACT_ON) && !rS32(C_QA_ON) && on_title()) {
        if (static_cast<s32>(nm::title_idle()) > 0) nm::title_idle() = 0;
    }
}

// Track how many frames the current front-end screen has been showing (C_SCR_STABLE).
void screen_watch(int dt) {
    const s16 scr = in_menus() ? static_cast<s16>(nm::menu_screen()) : static_cast<s16>(-1);
    const Ref<s16> scr_prev = nm::ref<s16>(A(C_SCR_PREV));
    const s16 prev = scr_prev;
    if (scr == prev) wS32(C_SCR_STABLE, rS32(C_SCR_STABLE) + dt);
    else wS32(C_SCR_STABLE, 0);
    scr_prev = scr;
}

// Short-menu helper for the regular game's story flow: skip story cards and auto-confirm the
// rules page and the versus splash once they have been up long enough.
void regular_short_menus(void) {
    if (!rS32(C_SHORT_MENUS) || !in_menus() || static_cast<s8>(nm::menu_context()) != CONTEXT_CHAMPIONSHIP) {
        wS32(C_CARD_CONFIRMED, 0);
        return;
    }
    const s16 scr = nm::menu_screen();
    if (scr != SCR_STORY_CARD) wS32(C_CARD_CONFIRMED, 0);
    if (scr == SCR_STORY_CARD && !rS32(C_DBG_NO_CARD_SKIP)) {
        native::logic_story_card_skip(scr, static_cast<s32>(nm::front_end_sequence()));
        return;
    }
    if (menus_loading()) return;
    if ((scr == SCR_RULES && rS32(C_SCR_STABLE) > 2) || (scr == SCR_VS && rS32(C_SCR_STABLE) > 300)) {
        native::logic_menu_confirm(scr, -1);
        wS32(C_SCR_STABLE, 0);
    }
}

// Goal router for the regular (non-arcade) game. Goal 1 = leave the match, 2 = go to the title,
// 3 = stop the custom story and return to single play, 4 = settle on the title. Gives up after 60 s.
void regular_route(int dt) {
    const s32 rg = rS32(C_REG_GOAL);
    if (!rg) { g_reg_goal_frames = 0; g_reg_leave_asked = 0; return; }
    g_reg_goal_frames += dt;
    if (g_reg_goal_frames > 60 * 60) { wS32(C_REG_GOAL, 0); return; }
    const s32 mode = nm::front_end_mode();
    // Movie mode: request a fade-out and wait.
    if (mode == -6) {
        if (static_cast<u16>(nm::match_frames()) != 0xFFFFu && static_cast<s8>(nm::match_fading_in()) == 0) {
            nm::match_fade_flags() |= static_cast<u8>(0x80u);
        }
        return;
    }
    // Match or scene running: hurry the scene and ask the match to quit.
    if (!in_menus()) {
        const s32 step = nm::front_end_sequence();
        if (mode == 0 && static_cast<s16>(nm::menu_screen()) == SCR_MATCH && step > 0 && step < 30) {
            nm::front_end_sequence() = 30;
        }
        if (match_running() && !g_reg_leave_asked && static_cast<s16>(nm::match_leave_frames()) == 0 &&
            static_cast<s8>(nm::match_done()) == 0 && static_cast<s8>(nm::match_fading_in()) == 0) {
            if (static_cast<s16>(nm::match_paused()) != 0) nm::match_paused() = 0;
            nm::match_quit() = 1;
            nm::match_leave_frames() = 60;
            g_reg_leave_asked = 1;
        }
        if (rg == 2 && (g_reg_leave_asked || mode != -2)) nm::return_screen() = SCR_TITLE;
        if (rg == 3 && (g_reg_leave_asked || mode != -2)) nm::return_screen() = SCR_SINGLEPLAY;
        return;
    }
    // Back in the menus: finish the goal or keep heading for the title.
    const s16 scr = nm::menu_screen();
    if (scr == SCR_TRANS_A || scr == SCR_TRANS_B || scr == SCR_MATCH || menus_loading()) return;
    if (rg == 3) {
        native::story_stop_direct();
        wS32(C_SP_CUSTOM, 0);
        wS32(C_CUSTOM_LAUNCH, 0);
        nm::menu_context() = 0;
        wS32(C_REG_GOAL, 0);
        return;
    }
    if (rg == 1) { wS32(C_REG_GOAL, 0); return; }
    if (rg == 4) {
        if (rS32(C_REG_PRESSED) || --g_reg_settle <= 0) { wS32(C_REG_GOAL, 0); return; }
        if (scr == SCR_TITLE) return;
    } else if (scr == SCR_TITLE) {
        wS32(C_REG_GOAL, 4);
        g_reg_settle = 300;
        wS32(C_REG_PRESSED, 0);
        return;
    }
    nm::return_screen() = SCR_TITLE;
    nm::front_end_mode() = -1;
}

// 1 for screens that lie on the way from finalized Rumble select into the match.
// Excludes SCR_SELECT / SCR_SELECT2 so backing out from SCR_VS to re-pick cleanly resets RR_START -> RR_OFF.
int rr_on_way(s16 scr) {
    const s16 dst = nm::page_to_open();
    return scr == SCR_MATCH || scr == SCR_VS || scr == SCR_TRANS_A || scr == SCR_TRANS_B ||
           (menus_loading() && (dst == SCR_VS || dst == SCR_MATCH));
}

// Royal Rumble upkeep for the regular game: drop stale Rumble state when the menus are showing,
// then run a per-slot CONTINUE? countdown for each eliminated human entrant, restoring that
// entrant when their pad presses START.
void regular_rumble() {
    const s32 rrm = rS32(C_RR_MODE);
    if ((rrm == RR_START || rrm == RR_LIVE) && in_menus() && !rr_on_way(static_cast<s16>(nm::menu_screen()))) {
        wS32(C_RR_MODE, RR_OFF);
    }
    if (rS32(C_RR_MODE) == RR_OFF && !match_running()) wS32(C_GM_LIVE, 0);
    if (rS32(C_GM_ON) && in_menus() &&
        !(static_cast<u32>(static_cast<s32>(nm::match_type())) & nm::consts::MatchType::kRoyalRumble) &&
        static_cast<s16>(nm::menu_screen()) == SCR_MULTIPLAY) {
        wS32(C_GM_ON, 0);
    }
    const P<s32> rcont = nm::ptr<s32>(A(C_REG_CONT));
    if (!native::logic_rr_live() || !rS32(C_RR_CONT_ON) || native::logic_rumble_elim_mode() != 3) {
        for (int k = 0; k < NM_SLOTS_CAP; k++) rcont[k] = 0;
        return;
    }
    // Per-slot countdown and overlay for every eliminated, pad-controlled entrant.
    int counting = 0, shown = 0;
    u16 st_now[4]{};
    for (int c = 0; c < 4; c++) st_now[c] = cont_pad(static_cast<u32>(c)).button();
    static const char* const kWho[4] = { "PLAYER 1", "PLAYER 2", "PLAYER 3", "PLAYER 4" };
    const P<s32> slot_pads = nm::ptr<s32>(nm::addr::match_slot_controllers);
    const P<s32> elim_secs = nm::ptr<s32>(nm::addr::slot_elimination_seconds);
    for (int s = 0, slots = nm_slots(); s < slots && s < NM_SLOTS_CAP; s++) {
        const s32 pad = slot_pads[s];
        if (pad < 1 || pad > 4) { rcont[s] = 0; continue; }
        if (native::logic_rr_absent(s)) continue;
        s32 rc = rcont[s];
        if (!rc) {
            if (static_cast<s32>(elim_secs[s]) >= 0 &&
                !(static_cast<u8>(wrestler(s).control_flags()) & nm::consts::WrestlerFlags::ControlFlags::kInPlay)) {
                rc = 1;
                rcont[s] = 1;
            } else {
                continue;
            }
        }
        if (rc < 0) continue;
        const int secs = rS32(C_CONTINUE_SECS) - rc / 60;
        rcont[s] = rc + 1;
        const int start = ((st_now[pad - 1] & BTN_START) && !(g_reg_st_prev[pad - 1] & BTN_START)) ? 1 : 0;
        if (start && (rc + 1) > 30 && rS32(C_RR_RESTORE_DUE) == 0) {
            wS32(C_RR_BACK_SLOT, s);
            rr_continue(0);
            rcont[s] = 0;
            continue;
        }
        if (secs < 0) { rcont[s] = -1; continue; }
        counting = 1;
        const int x = ((pad - 1) & 1) ? 360 : 120;
        const int y = ((pad - 1) & 2) ? 150 : 60;
        draw_gtext_lit(kWho[pad - 1], GT_GLOW, x, y, 0xFFFFFFFFu);
        draw_gtext_lit("CONTINUE?", GT_BIG | GT_GLOW, x, y + 16, 0xFFE040FFu);
        draw_gtext_lit(kNumberWords[secs > 30 ? 30 : secs], GT_BIG | GT_GLOW, x, y + 48, 0xFFFFFFFFu);
        shown++;
    }
    for (int c = 0; c < 4; c++) g_reg_st_prev[c] = st_now[c];
    if (shown) draw_gtext_lit("PRESS START", GT_GLOW, 240, 200, COL_PROMPT);
    wS32(C_RR_PLAYER_OUT, (counting || rS32(C_RR_RESTORE_DUE) > 0) ? 1 : 0);
}

// Frame update for the regular (non-arcade) game: unlocks, costume variants on the select screen,
// debug menu actions, short menus, custom-story list, routing, Rumble continues, QA hooks, and
// the operator menu, then flushes queued drawing for this graphics task.
void regular_frame(u32 task, int dt) {
    wS32(C_N_SAYS, 0);
    native::logic_unlock_everything();
    if (in_menus() && is_select(static_cast<s16>(nm::menu_screen())) && !menus_loading()) {
        native::variant_select_frame_direct(menu_screen(static_cast<s16>(nm::menu_screen())).addr());
    }
    if (rS32(C_DBG_SEL_ACTION)) {
        const s32 act = rS32(C_DBG_SEL_ACTION);
        const s32 res = act < 0
            ? native::logic_menu_confirm(rS32(C_DBG_SEL_SCREEN), rS32(C_DBG_SEL_ITEM))
            : native::logic_menu_choose(rS32(C_DBG_SEL_SCREEN), rS32(C_DBG_SEL_ITEM), act);
        wS32(C_DBG_SEL_RESULT, res);
        wS32(C_DBG_SEL_ACTION, 0);
    }
    screen_watch(dt);
    if (on_title() || intro_running()) wS32(C_BOOTED, 1);
    splash_attract_service();
    regular_short_menus();
    native::logic_champ_custom_defs();
    native::logic_custom_label_lend();
    if (rS32(C_CUSTOM_OPEN_PENDING)) {
        wS32(C_CUSTOM_OPEN_PENDING, 0);
        if (in_menus() && static_cast<s16>(nm::menu_screen()) == SCR_CHAMPIONSHIP && !menus_loading()) {
            native::logic_list_open();
        }
    }
    native::logic_custom_frame();
    if (in_menus() && static_cast<s16>(nm::menu_screen()) == SCR_CHAMPIONSHIP &&
        !rS32(C_LIST_ON) && !rS32(C_CUSTOM_LAUNCH) && !rS32(C_CUSTOM_OPEN_PENDING)) {
        wS32(C_SP_CUSTOM, 0);
    }
    regular_route(dt);
    regular_rumble();
    if (rS32(C_QA_ON) == 1) { qa_frame(); native::draw_flush(task); return; }
    if (rS32(C_QA_REG)) qa_regular_frame();
    if (rS32(C_QA_ST_RESULT)) { qa_st_force_frame(); qa_st_card_frame(); }
    const bool ui_menus_ok = in_menus() && !menus_loading() && !rS32(C_OP_OPEN);
    native::career_hub_frame(ui_menus_ok);
    native::groups_ui_frame(ui_menus_ok);
    if (native::logic_operator_menu_frame(task)) return;
    native::draw_flush(task);
}

// Export: receive the table of shared-core variable addresses from the guest side (arg0 points at
// C_COUNT words) and mark the native core ready.
void logic_core_bind_impl(const u32* ptrs) {
    for (int i = 0; i < C_COUNT; i++) {
        g_core_ptrs[i] = ptrs[i];
    }
    g_core_ready = true;
}

// Export: per-frame entry from the guest; arg0 is the graphics task being built.
void exp_logic_frame(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::logic_frame(_arg<0, u32>(rdram, ctx));
}

// Export: called by the guest once a demo match has been set up.
void exp_logic_demo_setup_done(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    native::logic_demo_setup_done();
}

// Export: let the QA harness adjust the demo-match flags.
void exp_logic_qa_demo_flags(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    lift_set_rdram(rdram);
    native::logic_qa_demo_flags();
}

// Export: return the entrance video id for the wrestler currently entering.
void exp_logic_entrant_video(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    _return<s32>(ctx, native::logic_entrant_video());
}

}  // namespace

namespace native {
namespace logic_core_detail {

// Queue a button press on the shared menu pad for the next three pad polls.
void inject_press(uint16_t bits) {
    nm::ref<u16>(A(C_INJECT_BITS)) = bits;
    wS32(C_INJECT_FRAMES, 3);
}

// Queue a QA button press on seat 1's pad for five pad polls.
void qa_pad(uint16_t bits) {
    g_qa_pad_bits[0] = bits;
    g_qa_pad_frames[0] = 5;
}

// Queue a QA button press on seat 2's pad for five pad polls.
void qa_pad2(uint16_t bits) {
    g_qa_pad_bits[1] = bits;
    g_qa_pad_frames[1] = 5;
}

// Wrestler id under the select-screen cursor, read from the highlighted cell of the screen's menu
// items when valid, otherwise from the game's hover variable.
uint16_t sel_hover() {
    const s16 scr = nm::menu_screen();
    const nm::view::MenuScreenView rec = menu_screen(scr);
    const u32 items_addr = static_cast<P<void>>(rec.rows()).a;
    const s32 cur = static_cast<s16>(rec.cursor());
    if (is_select(scr) && GAME_PTR(items_addr) && cur >= 0 && cur < 9) {
        const u16 id = nm::view::MenuRowView(items_addr)[cur].kind_data();
        if (id && id < 0x1000u) return id;
    }
    return static_cast<u16>(static_cast<s16>(nm::model_slot_superstars()));
}

// One step of the automatic wrestler picker: drive the cursor toward wrestler `want` (and costume
// want_c if >= 0) with presses for seat pl (-1 = shared pad). Returns 1 once A was pressed on the
// target, 0 while still working, -1 if the target cannot be found or the step budget ran out.
int auto_pick_c(uint16_t want, int want_c, int pl) {
    if (rS32(C_INJECT_FRAMES) > 0 || g_qa_pad_frames[0] > 0 || g_qa_pad_frames[1] > 0) return 0;
    if (g_pick_wait > 0) { g_pick_wait--; return 0; }
    // 2-level Pack Select ("SELECT GAME"): enter the highlighted pack first and stay at 0 (not yet picked).
    if (native::roster_sel_in_pack_grid()) {
        pick_press(pl, BTN_A);
        g_pick_wait = 35;
        return 0;
    }
    const u16 h = sel_hover();
    if (want == 0u && h != 0u) {
        pick_press(pl, BTN_A);
        g_pick_steps = 0;
        g_pick_wait = 20;
        return 1;
    }
    const u16 hb = static_cast<u16>(native::variant_base_of(h));
    const u16 box = native::variant_box_for_direct(want, want_c);
    u16 hbox = native::variant_cursor_box_direct();
    if (!hbox) hbox = hb ? hb : h;
    // Target not on the loaded pages yet (roster staging): page with R and try again.
    int tp = 0, tc = 0, cp = 0, cc = 0;
    const int stg = native::roster_staging_direct();
    if (stg && !sel_find(box, &tp, &tc) && sel_find(hbox, &cp, &cc) && ++g_pick_steps <= 600) {
        pick_press(pl, BTN_R);
        g_pick_wait = 8;
        return 0;
    }
    if (!sel_find(box, &tp, &tc) || !sel_find(hbox, &cp, &cc) || ++g_pick_steps > (stg ? 600 : 80)) return -1;
    // Cursor is on the right box: cycle costumes/variants until the exact wrestler shows, then press A.
    if (hbox == box) {
        const s32 tour = rS32(C_QV_TOUR);
        if (tour > 0) {
            pick_press(pl, tour == 2 ? BTN_CL : BTN_CR);
            wS32(C_QV_TOUR, tour - 1);
            g_pick_steps--;
            g_pick_wait = 75;
            return 0;
        }
        if (h == want && (want_c < 0 || static_cast<s16>(nm::select_costume()) == want_c)) {
            pick_press(pl, BTN_A);
            g_pick_steps = 0;
            g_pick_wait = 20;
            return 1;
        }
        pick_press(pl, BTN_CR);
        g_pick_wait = rS32(C_QA_VARIANT) ? 75 : 20;
        return 0;
    }
    // Otherwise move one step: change page, then row, then column.
    u16 b;
    if (cp != tp) b = BTN_R;
    else if (cc / 3 != tc / 3) b = (tc / 3 > cc / 3) ? BTN_DD : BTN_DU;
    else b = (tc % 3 > cc % 3) ? BTN_DR : BTN_DL;
    pick_press(pl, b);
    g_pick_wait = 8;
    return 0;
}

// Auto-pick wrestler `want` with any costume using the shared menu pad.
int auto_pick(uint16_t want) {
    return auto_pick_c(want, -1, -1);
}

// Change the arcade phase (attract / play / game over), log it, and restart the phase timer.
void set_phase(int p) {
    native::logic_flight_event(FL_PHASE, static_cast<u32>(p), static_cast<u32>(rS32(C_PHASE)));
    wS32(C_PHASE, p);
    wS32(C_PHASE_FRAMES, 0);
}

// Number of entries in the custom-story list (0 while the list is unavailable).
int list_count() {
    return rS32(C_LIST_WHY) >= 0 ? 0 : native::story_count_direct();
}

// 1 when the title/menu overlay code is loaded (signature word check).
int title_loaded() { return static_cast<u32>(nm::ref<u32>(nm::addr::title_screen_sig_addr)) == SIG_TITLE ? 1 : 0; }
// 1 when the front-end menus are active (title code loaded and game mode 0).
int in_menus() { return title_loaded() && static_cast<s32>(nm::front_end_mode()) == 0 ? 1 : 0; }
// 1 when the menus are active and showing the title screen.
int on_title() { return in_menus() && static_cast<s16>(nm::menu_screen()) == SCR_TITLE ? 1 : 0; }
// 1 while the skippable boot intro is playing.
int intro_running() {
    return static_cast<u32>(nm::ref<u32>(nm::addr::sig_intro_addr)) == SIG_INTRO &&
           static_cast<s32>(nm::front_end_mode()) == 0 &&
           static_cast<s32>(nm::front_end_sequence()) == 0 &&
           static_cast<s32>(nm::intro_skippable()) != 0 ? 1 : 0;
}
// 1 while a match is in progress (match mode with a valid frame counter).
int match_running() {
    return static_cast<s32>(nm::front_end_mode()) == -2 && static_cast<u16>(nm::match_frames()) != 0xFFFFu ? 1 : 0;
}
// 1 while the front end is loading a menu page (sequence step in the load-page states).
int menus_loading() {
    if (rS32(C_DBG_NO_LOAD_ROUTE)) return 0;
    const s32 st = nm::front_end_sequence();
    return (st == SEQ_LOAD_PAGE || st == SEQ_LOAD_PAGE + 1) ? 1 : 0;
}
// 1 for either wrestler-select screen.
int is_select(int16_t scr) { return (scr == SCR_SELECT || scr == SCR_SELECT2) ? 1 : 0; }
// 1 for the top-level pages: title, multiplay, singleplay, commissioner, championship.
int is_main_page(int16_t scr) {
    return (scr == SCR_TITLE || scr == SCR_MULTIPLAY || scr == SCR_SINGLEPLAY ||
            scr == SCR_COMMISSIONER || scr == SCR_CHAMPIONSHIP) ? 1 : 0;
}
// 1 when the exhibition page shows its normal rows (the fifth row is the visible Cage entry).
int exh_is_exhibition() {
    const u32 items_addr = static_cast<P<void>>(menu_screen(SCR_EXHIBITION).rows()).a;
    if (!GAME_PTR(items_addr)) return 0;
    const nm::view::MenuRowView cage = nm::view::MenuRowView(items_addr)[4];
    return (static_cast<u16>(cage.label()) == LABEL_CAGE && static_cast<u8>(cage.flags_hi()) == 0u) ? 1 : 0;
}
// 1 when at least one of the six exhibition rows is visible.
int exh_rows_in() {
    const u32 items_addr = static_cast<P<void>>(menu_screen(SCR_EXHIBITION).rows()).a;
    if (!GAME_PTR(items_addr)) return 0;
    const nm::view::MenuRowView rows(items_addr);
    for (int i = 0; i < 6; i++) {
        if (static_cast<u8>(rows[i].flags_hi()) == 0u) return 1;
    }
    return 0;
}

}  // namespace logic_core_detail

// Set the routing goal (G_*) with an optional delay in frames; clears the banner pause and any
// earlier leave request and logs the change.
void logic_set_goal(int g, int wait) {
    if (!g_core_ready) return;
    logic_flight_event(FL_GOAL, static_cast<u32>(g), static_cast<u32>(wait));
    if (rS32(C_BANNER_PAUSED) && match_running()) nm::match_paused() = 0;
    wS32(C_BANNER_PAUSED, 0);
    wS32(C_GOAL, g);
    wS32(C_GOAL_FRAMES, 0);
    wS32(C_GOAL_WAIT, wait);
    wS32(C_LEAVE_ASKED, 0);
    wS32(C_LEAVE_FAST, 0);
}

// End the arcade game: deactivate both seats, clear continue/challenge state, route back to the
// title and enter the GAMEOVER phase.
void logic_start_game_over() {
    if (!g_core_ready) return;
    wS32(C_GAME_MODE, GM_NONE);
    wS32(C_SP_VERSUS, 0);
    wS32(C_VS_CURSOR_PENDING, 0);
    const P<s32> active = nm::ptr<s32>(A(C_ACTIVE));
    active[0] = 0;
    active[1] = 0;
    wS32(C_CONT_PLAYER, -1);
    const P<s32> lost_pending = nm::ptr<s32>(A(C_LOST_PENDING));
    lost_pending[0] = 0;
    lost_pending[1] = 0;
    wS32(C_CHALLENGER_FRAMES, 0);
    logic_set_goal(G_TITLE, 0);
    set_phase(GAMEOVER);
}

// Controller hook, run after the game polls its pads. Services text/TitanTron, applies QA and
// injected input, latches button edges and coin presses, then decides what the game may see:
// in arcade mode pads are remapped from seats to ports and menu presses that the arcade flow
// takes over (back, survival, versus, custom story, Rumble rows) are swallowed and queued.
void logic_pad_hook() {
    if (!g_core_ready) return;
    if (!rS32(C_SETTINGS_LOADED)) logic_load_settings();
    draw_gtext_service();
    tron_main_direct();
    if (rS32(C_DBG_PASSIVE)) return;
    logic_number_page_frame(1);
    // QA overrides: scripted buttons/stick and feature-specific test pads.
    const P<s32> port_player = nm::ptr<s32>(A(C_PORT_PLAYER));
    for (int q = 0; q < 2; q++) {
        if (g_qa_pad_frames[q] > 0) {
            const u32 pp = static_cast<u32>(static_cast<s32>(port_player[q]));
            cont_pad(pp).button() |= g_qa_pad_bits[q];
            g_qa_pad_frames[q]--;
        }
    }
    if (g_qa_stick_frames > 0) {
        cont_pad(0u).stick_x() = static_cast<u8>(g_qa_stick_x);
        g_qa_stick_frames--;
    }
    if (rS32(C_QA_PSPECIAL)) logic_qa_pspecial_pad();
    const u32 p0_pad = cont_pad(static_cast<u32>(static_cast<s32>(port_player[0]))).addr();
    if (rS32(C_QA_LJ_P1)) lumberjack_qa_pad_direct(p0_pad);
    if (rS32(C_QA_GR_P1)) guestref_qa_pad_direct(p0_pad, rS32(C_QA_GR_P1), rS32(C_QA_GR_TAUNT), A(C_QA_GR_WORDS));
    if (rS32(C_QA_SV_P1)) teams_qa_pad_direct(p0_pad);
    if (rS32(C_QA_APRON) & 2) {
        for (int q = 0; q < 2; q++) {
            apron_audit_pad_direct(cont_pad(static_cast<u32>(static_cast<s32>(port_player[q]))).addr(), q);
        }
    }
    if (rS32(C_QA_RINGSTAGE) & 4) logic_qa_ringstage_pad();
    // Deferred sound effects and the "new challenger" banner pause.
    if (rS32(C_DBG_SFX) >= 0) { call_play_sound(static_cast<u32>(rS32(C_DBG_SFX))); wS32(C_DBG_SFX, -1); }
    if (rS32(C_SFX_PENDING) >= 0) { call_play_sound(static_cast<u32>(rS32(C_SFX_PENDING))); wS32(C_SFX_PENDING, -1); }
    if (rS32(C_GOAL) == G_VERSUS && rS32(C_LEAVE_FAST) && rS32(C_GOAL_WAIT) > 0 && match_running()) {
        nm::match_paused() = 1;
        wS32(C_BANNER_PAUSED, 1);
    }
    // Read raw pads, compute edges, latch presses, mirror sticks, and latch pad coin buttons.
    poll_keys();
    u16 raw[4]{}, edge[4]{};
    const P<u16> pprev = nm::ptr<u16>(A(C_PAD_PREV));
    const P<u16> platch = nm::ptr<u16>(A(C_PAD_LATCH));
    const P<s8> pstick = nm::ptr<s8>(A(C_PAD_STICK));
    for (int i = 0; i < 4; i++) {
        const nm::view::OSContPadView pad = cont_pad(static_cast<u32>(i));
        raw[i] = pad.button();
        const u16 prev = pprev[i];
        edge[i] = static_cast<u16>(raw[i] & ~prev);
        platch[i] |= edge[i];
        pprev[i] = raw[i];
        if (i < 2) {
            pstick[2 * i + 0] = static_cast<s8>(static_cast<u8>(pad.stick_x()));
            pstick[2 * i + 1] = static_cast<s8>(static_cast<u8>(pad.stick_y()));
        }
    }
    if (edge[0] | edge[1] | edge[2] | edge[3]) {
        wS32(C_MENU_IDLE_FRAMES, 0);
        wS32(C_REG_PRESSED, 1);
    }
    for (int i = 0; i < 2; i++) {
        const int c = (arcade_pad_buttons_native(i) & 1u) != 0u ? 1 : 0;
        if (c && !g_pad_coin_prev[i] && !rS32(C_WIZ_PLAYER) && !rS32(C_BIND_ON)) g_pad_coin_latch[i] = 1;
        g_pad_coin_prev[i] = static_cast<u8>(c);
    }
    // Operator menu pauses the match; the regular game takes its own pad path.
    if (rS32(C_OP_OPEN) && match_running()) {
        nm::match_paused() = 1;
        wS32(C_OP_PAUSED, 1);
    }
    const bool career_menus_ok = in_menus() && !menus_loading() && !rS32(C_OP_OPEN);
    if (native::career_hub_process_input(raw, edge, career_menus_ok) ||
        native::groups_ui_process_input(raw, edge, career_menus_ok)) {
        u16 z[4]{};
        u8 zx[4]{}, zy[4]{};
        pads_out(z, zx, zy);
        return;
    }
    if (!logic_nm_arcade()) { regular_pads(raw, edge); return; }
    // Arcade pass-through: only while playing with no continue/goal/operator menu in the way.
    // Each port receives the pad of the seat assigned to it.
    const int pass = ((rS32(C_PHASE) == PLAY || rS32(C_QA_ON)) && !rS32(C_OP_OPEN) &&
                      rS32(C_CONT_PLAYER) < 0 && rS32(C_GOAL) == G_NONE) ? 1 : 0;
    u16 ob[4]{}, oe[4]{};
    u8 ox[4]{}, oy[4]{};
    if (pass) {
        const P<s32> active = nm::ptr<s32>(A(C_ACTIVE));
        for (int port = 0; port < 2; port++) {
            const int pl = static_cast<s32>(port_player[port]);
            if (!static_cast<s32>(active[pl])) continue;
            const nm::view::OSContPadView src = cont_pad(static_cast<u32>(pl));
            ob[port] = raw[pl];
            oe[port] = edge[pl];
            ox[port] = src.stick_x();
            oy[port] = src.stick_y();
            g_held_back[port] &= raw[pl];
            if (match_running()) g_held_back[port] |= static_cast<u16>(raw[pl] & BTN_START);
            ob[port] &= static_cast<u16>(~g_held_back[port]);
            if (rS32(C_ARC_CONTROLS) && match_running() && !static_cast<s16>(nm::match_paused())) {
                arcctl_port_direct(port, ob[port], static_cast<s8>(ox[port]), static_cast<s8>(oy[port]),
                                   &ob[port], &ox[port], &oy[port]);
            }
        }
    }
    // Menu interception for the arcade flow.
    if (pass && in_menus()) {
        const s16 scr = nm::menu_screen();
        const s32 gm = rS32(C_GAME_MODE);
        if (rS32(C_SHORT_MENUS) && ((gm == GM_STORY && scr == SCR_CHAMPIONSHIP) ||
            (versus_menus() && scr == SCR_EXHIBITION && (exh_is_exhibition() || menus_loading() || !exh_rows_in())))) {
            for (int i = 0; i < 4; i++) ob[i] &= static_cast<u16>(~BTN_B);
        }
        if (vs_solo() && scr == SCR_EXHIBITION && exh_is_exhibition() && !menus_loading() && exh_rows_in() && (oe[0] & BTN_B)) {
            g_held_back[0] |= BTN_B;
            nm::pad_pressed() &= static_cast<u16>(~BTN_B);
            wS32(C_VS_BACK_PENDING, 1);
        }
        if (versus_menus() && (scr == SCR_PLAYERS || (scr == SCR_ARENA && !arena_page_in_sub_direct()) || scr == SCR_RULES)) {
            int was = 0;
            for (int i = 0; i < 4; i++) {
                if (ob[i] & BTN_B) ob[i] = static_cast<u16>((ob[i] & ~BTN_B) | BTN_L);
                if (oe[i] & BTN_B) was = 1;
            }
            if (was || (static_cast<u16>(nm::pad_pressed()) & BTN_B)) {
                nm::pad_pressed() = static_cast<u16>((static_cast<u16>(nm::pad_pressed()) & ~BTN_B) | BTN_L);
            }
        }
        if (scr == SCR_ARENA && !menus_loading()) arena_page_pad_direct(ob, oe, 2);
        if (versus_menus() && scr == SCR_PLAYERS && g_players_auto) {
            for (int i = 0; i < 4; i++) ob[i] &= static_cast<u16>(~(BTN_A | BTN_B | BTN_START));
        }
        if (gm == GM_STORY && rS32(C_SV_SETUP) && (scr == SCR_ARENA || scr == SCR_RULES)) {
            for (int i = 0; i < 4; i++) ob[i] &= static_cast<u16>(~BTN_B);
        }
        // Championship page rows taken over by the arcade: Survival, Versus, custom story, the story
        // list, and Royal Rumble. The press is removed and a *_PENDING flag is handled in logic_frame.
        const nm::view::MenuScreenView champ = menu_screen(SCR_CHAMPIONSHIP);
        if (gm == GM_STORY && scr == SCR_CHAMPIONSHIP && !rS32(C_CHALLENGE_ON) && !menus_loading() &&
            static_cast<s16>(champ.cursor()) == CHAMP_SURV_ROW &&
            static_cast<u16>(nm::view::MenuRowDefView(CHAMP_SURV_DEF).label()) == LABEL_SURVIVAL &&
            (oe[0] & (BTN_A | BTN_START))) {
            ob[0] &= static_cast<u16>(~(BTN_A | BTN_START));
            g_held_back[0] |= ob_taken(oe[0]);
            wS32(C_SV_OPEN_PENDING, 1);
        }
        if (gm == GM_STORY && scr == SCR_CHAMPIONSHIP && !rS32(C_CHALLENGE_ON) && !menus_loading() &&
            !rS32(C_LIST_ON) && !rS32(C_CUSTOM_LAUNCH) &&
            static_cast<s16>(champ.cursor()) == CHAMP_VERSUS_ROW && logic_champ_versus_on() && (oe[0] & (BTN_A | BTN_START))) {
            ob[0] &= static_cast<u16>(~(BTN_A | BTN_START));
            g_held_back[0] |= ob_taken(oe[0]);
            nm::pad_pressed() &= static_cast<u16>(~(BTN_A | BTN_START));
            wS32(C_VS_OPEN_PENDING, 1);
        }
        if (scr == SCR_CHAMPIONSHIP && rS32(C_CUSTOM_LAUNCH)) {
            for (int i = 0; i < 4; i++) ob[i] = 0;
        }
        if (gm == GM_STORY && scr == SCR_CHAMPIONSHIP && !rS32(C_CHALLENGE_ON) && !menus_loading() &&
            !rS32(C_CUSTOM_LAUNCH) && static_cast<s16>(champ.cursor()) == CHAMP_CUSTOM_ROW && logic_custom_row_on() &&
            (oe[0] & (BTN_A | BTN_START))) {
            ob[0] &= static_cast<u16>(~(BTN_A | BTN_START));
            g_held_back[0] |= ob_taken(oe[0]);
            wS32(C_CUSTOM_OPEN_PENDING, 1);
        }
        if (gm == GM_STORY && scr == SCR_CHAMPIONSHIP && rS32(C_LIST_ON) && !menus_loading()) {
            const int cur = static_cast<s16>(champ.cursor());
            const s32 lt = rS32(C_LIST_TOP);
            if (oe[0] & (BTN_A | BTN_START)) wS32(C_LIST_PICK_PENDING, lt + cur);
            else if (oe[0] & BTN_B) wS32(C_LIST_BACK_PENDING, 1);
            else if ((oe[0] & BTN_R) && lt + LIST_ROWS < list_count()) {
                wS32(C_LIST_TOP, lt + LIST_ROWS);
                champ.cursor() = 0;
                logic_list_fade_in();
            } else if ((oe[0] & BTN_L) && lt > 0) {
                wS32(C_LIST_TOP, lt - LIST_ROWS);
                champ.cursor() = 0;
                logic_list_fade_in();
            }
            g_held_back[0] |= static_cast<u16>(oe[0] & (BTN_A | BTN_START | BTN_B | BTN_L | BTN_R));
            for (int i = 0; i < 4; i++) ob[i] &= static_cast<u16>(~(BTN_A | BTN_START | BTN_B | BTN_L | BTN_R | BTN_Z));
            oe[0] &= static_cast<u16>(~(BTN_A | BTN_START | BTN_B | BTN_L | BTN_R));
        }
        if (gm == GM_STORY && scr == SCR_CHAMPIONSHIP && !rS32(C_CHALLENGE_ON) && !menus_loading() &&
            static_cast<s16>(champ.cursor()) == CHAMP_FREE_ROW &&
            static_cast<u16>(nm::view::MenuRowDefView(CHAMP_FREE_DEF).label()) == LABEL_ROYAL_RUMBLE &&
            (oe[0] & (BTN_A | BTN_START))) {
            ob[0] &= static_cast<u16>(~(BTN_A | BTN_START));
            g_held_back[0] |= ob_taken(oe[0]);
            wS32(C_RR_OPEN_PENDING, 1);
        }
        // Remember the single-player pick and what kind of run it starts.
        if (gm == GM_STORY && is_select(scr) && (oe[0] & BTN_A) && !rS32(C_CHALLENGE_ON) && !rS32(C_SP_VERSUS)) {
            const u16 h = sel_hover();
            if (h && h < 0x1000u) nm::ref<u16>(A(C_SP_PICK)) = h;
            const s32 spk = (rS32(C_RR_MODE) == RR_SELECT) ? SP_RUMBLE
                          : (rS32(C_SP_KIND) == SP_SURVIVAL && rS32(C_SV_SETUP)) ? SP_SURVIVAL : SP_STORY;
            wS32(C_SP_KIND, spk);
            wS32(C_SV_SETUP, 0);
            if (spk == SP_STORY) wS32(C_SP_BELT, static_cast<s32>(static_cast<s16>(champ.cursor())));
        }
        if (gm == GM_STORY && is_select(scr) && rS32(C_RR_MODE) == RR_SELECT) {
            for (int i = 0; i < 4; i++) ob[i] &= static_cast<u16>(~BTN_B);
        }
        if (scr == SCR_PLAYERS && ((oe[0] | oe[1]) & (BTN_A | BTN_START))) players_restore();
    }
    native::targeting_pad_hook(ob, ox, oy, pass != 0 && match_running() && !static_cast<s16>(nm::match_paused()),
                               rS32(C_ARC_CONTROLS) != 0);
    pads_out(ob, ox, oy);
}

// Entrance video id for the wrestler currently entering (by wrestler id and costume), or -1 if
// no entrant index is set.
int32_t logic_entrant_video(void) {
    const s32 who = nm::entering_entrant();
    if (who < 0 || who >= 4) return -1;
    return static_cast<s32>(call_entrance_video(
        static_cast<u32>(static_cast<s32>(nm::ptr<s32>(nm::addr::match_slot_superstars)[who])),
        static_cast<u32>(static_cast<s32>(nm::ptr<s32>(nm::addr::match_slot_costumes)[who]))));
}

// Demo-match setup hook: QA takes over when active; in attract mode a venue is chosen (debug
// override or random) and written to the game's venue byte.
void logic_demo_setup_done(void) {
    if (!g_core_ready) return;
    if (rS32(C_QA_ON) == 1) { qa_demo_setup(); return; }
    if (rS32(C_PHASE) == ATTRACT) {
        const u32 dv = rU32(C_DBG_DEMO_VENUE);
        const int a = dv < 0xFFu ? static_cast<int>(dv) : static_cast<int>(arcade_choice_random_native(logic_rng()));
        arena_choose_direct(a);
        nm::match_venue() = static_cast<u8>(arcade_choice_venue_native(a));
    }
}

// Forward the demo-flags hook to the QA harness once the core is ready.
void logic_qa_demo_flags() {
    if (!g_core_ready) return;
    qa_hook_demo_flags();
}

// Main per-frame arcade update. Advances timers by the VI delta, services commentary, custom
// story, arenas and the flight recorder, then (arcade mode) handles pending menu actions, coins
// and start presses and runs the ATTRACT / PLAY / GAMEOVER phase machine before flushing the
// overlay drawing for this graphics task.
void logic_frame(uint32_t task) {
    if (!g_core_ready) return;
    // Frame timing: dt is the VI-counter delta, treated as 1 when implausible.
    const u32 vi = static_cast<u32>(static_cast<s32>(nm::vi_count()));
    int dt = static_cast<int>(vi - rU32(C_LAST_VI));
    if (dt < 0 || dt > 10) dt = 1;
    wU32(C_LAST_VI, vi);
    wU32(C_FRAME_NO, rU32(C_FRAME_NO) + static_cast<u32>(dt));
    wS32(C_PHASE_FRAMES, rS32(C_PHASE_FRAMES) + dt);
    if (rS32(C_CONT_PLAYER) >= 0) wS32(C_CONT_FRAMES, rS32(C_CONT_FRAMES) + dt);
    if (rS32(C_CREDIT_FLASH) > 0) wS32(C_CREDIT_FLASH, rS32(C_CREDIT_FLASH) - dt);
    if (!rS32(C_SETTINGS_LOADED)) logic_load_settings();
    // Subsystem services: demo table, commentary, custom story and its arena, number pages, controls.
    demo_table_removed();
    const s32 cl = rS32(C_COMM_LINES);
    const s32 talk = rS32(C_COMM_TALK) | (cl ? 0x10 : 0) | (cl == 2 ? 0x20 : 0);
    comm_settings_direct(rS32(C_COMM_ON), rS32(C_COMM_VOLUME), talk);
    comm_frame_direct(1, arena_comm_choice_now(), rS32(C_RR_NUM_OFFSET));
    story_frame_direct((story_in_career_cutscene_mode() ||
                        (rS32(C_SP_CUSTOM) && rS32(C_PHASE) == PLAY &&
                             (rS32(C_CHALLENGE_ON) || rS32(C_RESUME_PENDING)))) ? 1 : 0);
    arena_raw_anim_direct();
    if (story_active_direct() && !story_in_career_cutscene_mode() && static_cast<u16>(nm::story_phase()) == 10u) {
        if (logic_nm_arcade()) { if (rS32(C_PHASE) == PLAY) logic_start_game_over(); }
        else if (!rS32(C_REG_GOAL)) wS32(C_REG_GOAL, 2);
    }
    if (story_active_direct() && !story_in_career_cutscene_mode() && in_menus()) {
        const int a = story_xarena_direct();
        if (a >= 10) {
            if (arcade_choice_picked_native() != a) {
                arena_choose_direct(a);
                nm::built_stage() = -1;
            }
            g_story_arena_by_story = 1;
        } else if (g_story_arena_by_story) {
            arena_choose_direct(-1);
            nm::built_stage() = -1;
            g_story_arena_by_story = 0;
        }
    } else if (!story_active_direct()) {
        g_story_arena_by_story = 0;
    }
    logic_number_page_frame(0);
    logic_qa_press_start_second();
    arcade_announce_frame_native();
    arcctl_frame_direct(rS32(C_ARC_CONTROLS));
    native::targeting_frame();
    native::hiac_frame_tick();
    // Flight recorder: magic, guard block with pack addresses, and a snapshot of the arcade state.
    const P<s32> active = nm::ptr<s32>(A(C_ACTIVE));
    const P<s32> lost_pending = nm::ptr<s32>(A(C_LOST_PENDING));
    const P<s32> match_lost = nm::ptr<s32>(A(C_MATCH_LOST));
    const P<s32> port_player = nm::ptr<s32>(A(C_PORT_PLAYER));
    draw_begin();
    nm::ref<u32>(FLIGHT) = 0x4152434Cu;
    {
        const P<u32> guard = nm::ptr<u32>(FLIGHT + 0xF00u);
        guard[1] = arcade_packs_address(lift_rdram, 0 /* PACK_CONTENT */);
        guard[2] = arcade_packs_address(lift_rdram, -1);
        guard[0] = 0x47415244u;
    }
    nm::ref<u32>(FLIGHT + 0x04u) = rU32(C_FRAME_NO);
    nm::ref<u32>(FLIGHT + 0x08u) = static_cast<u32>(rS32(C_PHASE));
    nm::ref<u32>(FLIGHT + 0x0Cu) = static_cast<u32>(rS32(C_RR_MODE));
    nm::ref<u32>(FLIGHT + 0x10u) = static_cast<u32>(rS32(C_RR_PLAYER_OUT));
    nm::ref<u32>(FLIGHT + 0x14u) = static_cast<u32>(rS32(C_CONT_PLAYER));
    nm::ref<u32>(FLIGHT + 0x18u) = static_cast<u32>(rS32(C_GOAL));
    nm::ref<u32>(FLIGHT + 0x1Cu) = static_cast<u32>(static_cast<s32>(nm::front_end_mode()));
    nm::ref<u32>(FLIGHT + 0x20u) = static_cast<u32>(static_cast<s32>(static_cast<s16>(nm::menu_screen())));
    nm::ref<u32>(FLIGHT + 0x24u) = static_cast<u32>(rS32(C_GAME_MODE));
    nm::ref<u32>(FLIGHT + 0x28u) = static_cast<u32>(rS32(C_SP_KIND));
    nm::ref<u32>(FLIGHT + 0x2Cu) = static_cast<u32>(rS32(C_CREDITS));
    nm::ref<u32>(FLIGHT + 0x30u) = static_cast<u32>(rS32(C_OP_OPEN));
    nm::ref<u32>(FLIGHT + 0x34u) = static_cast<u32>(rS32(C_RR_WALK_IN));
    nm::ref<u32>(FLIGHT + 0x38u) = static_cast<u32>(static_cast<s32>(match_lost[0])) |
                                   (static_cast<u32>(static_cast<s32>(match_lost[1])) << 8);
    nm::ref<u32>(FLIGHT + 0x3Cu) = static_cast<u32>(static_cast<s32>(lost_pending[0])) |
                                   (static_cast<u32>(static_cast<s32>(lost_pending[1])) << 8);
    nm::ref<u32>(FLIGHT + 0x40u) = static_cast<u32>(static_cast<s32>(active[0])) |
                                   (static_cast<u32>(static_cast<s32>(active[1])) << 8);
    flight_more();
    // Arena, menus and QA state; passive debug mode and the regular game exit here.
    arena_frame_direct();
    arena_page_frame_direct(title_loaded(),
                            (in_menus() && static_cast<s16>(nm::menu_screen()) == SCR_ARENA &&
                             !menus_loading() && rS32(C_SCR_STABLE) > 1) ? 1 : 0);
    logic_menus_frame();
    qa_state();
    if (rS32(C_DBG_PASSIVE)) {
        if (rS32(C_DBG_SEL_ACTION)) {
            const s32 act = rS32(C_DBG_SEL_ACTION);
            const s32 res = act < 0
                ? logic_menu_confirm(rS32(C_DBG_SEL_SCREEN), rS32(C_DBG_SEL_ITEM))
                : logic_menu_choose(rS32(C_DBG_SEL_SCREEN), rS32(C_DBG_SEL_ITEM), act);
            wS32(C_DBG_SEL_RESULT, res);
            wS32(C_DBG_SEL_ACTION, 0);
        }
        draw_flush(task);
        return;
    }
    if (!logic_nm_arcade()) { regular_frame(task, dt); return; }

    // Arcade menu upkeep and the pending actions queued by the pad hook.
    wS32(C_N_SAYS, 0);
    logic_unlock_everything();
    logic_tabs_without_belt();
    logic_champ_survival_defs();
    logic_champ_custom_defs();
    logic_versus_links();
    if (rS32(C_CUSTOM_OPEN_PENDING)) {
        wS32(C_CUSTOM_OPEN_PENDING, 0);
        if (in_menus() && static_cast<s16>(nm::menu_screen()) == SCR_CHAMPIONSHIP && !menus_loading()) {
            logic_list_open();
        }
    }
    logic_custom_frame();
    if (rS32(C_SV_OPEN_PENDING)) {
        wS32(C_SV_OPEN_PENDING, 0);
        if (in_menus() && static_cast<s16>(nm::menu_screen()) == SCR_CHAMPIONSHIP && !menus_loading()) {
            survival_open();
        }
    }
    if (rS32(C_VS_OPEN_PENDING)) {
        wS32(C_VS_OPEN_PENDING, 0);
        if (in_menus() && static_cast<s16>(nm::menu_screen()) == SCR_CHAMPIONSHIP &&
            !menus_loading() && rS32(C_GAME_MODE) == GM_STORY && rS32(C_GOAL) == G_NONE) {
            vs_open();
        }
    }
    if (rS32(C_VS_BACK_PENDING)) {
        wS32(C_VS_BACK_PENDING, 0);
        if (in_menus() && static_cast<s16>(nm::menu_screen()) == SCR_EXHIBITION &&
            !menus_loading() && vs_solo() && rS32(C_GOAL) == G_NONE) {
            vs_back();
        }
    }
    if (versus_menus()) logic_exh_rows_fix();
    header_versus();
    players_page();
    if (in_menus() && is_select(static_cast<s16>(nm::menu_screen())) && !menus_loading()) {
        variant_select_frame_direct(menu_screen(static_cast<s16>(nm::menu_screen())).addr());
    }
    // Royal Rumble row, mode bookkeeping and the rebuild auto-start.
    logic_champ_rumble_slot();
    if (rS32(C_RR_OPEN_PENDING)) {
        wS32(C_RR_OPEN_PENDING, 0);
        if (in_menus() && static_cast<s16>(nm::menu_screen()) == SCR_CHAMPIONSHIP && !menus_loading()) {
            logic_rr_open(0);
        }
    }
    if (rS32(C_RR_MODE) == RR_SELECT && in_menus() && static_cast<s16>(nm::menu_screen()) == SCR_CHAMPIONSHIP &&
        !menus_loading() && rS32(C_SCR_STABLE) > 30) {
        wS32(C_RR_MODE, RR_OFF);
    }
    {
        const s32 rrm = rS32(C_RR_MODE);
        const s16 scr = nm::menu_screen();
        const s16 dst = nm::page_to_open();
        if ((rrm == RR_START || rrm == RR_LIVE) && in_menus() && scr != SCR_MATCH &&
            !(rS32(C_GM_LIVE) && (scr == SCR_VS || scr == SCR_TRANS_A || scr == SCR_TRANS_B ||
                                  (menus_loading() && (dst == SCR_VS || dst == SCR_MATCH))))) {
            wS32(C_RR_MODE, RR_OFF);
        }
    }
    if (rS32(C_RR_MODE) == RR_START && rS32(C_RR_REBUILD) && static_cast<s32>(nm::front_end_mode()) == 0 &&
        static_cast<s16>(nm::menu_screen()) == SCR_MATCH && static_cast<s32>(nm::front_end_sequence()) == 5 &&
        rS32(C_INJECT_FRAMES) == 0) {
        inject_press(BTN_START);
    }

    if (rS32(C_DBG_SEL_ACTION)) {
        const s32 act = rS32(C_DBG_SEL_ACTION);
        const s32 res = act < 0
            ? logic_menu_confirm(rS32(C_DBG_SEL_SCREEN), rS32(C_DBG_SEL_ITEM))
            : logic_menu_choose(rS32(C_DBG_SEL_SCREEN), rS32(C_DBG_SEL_ITEM), act);
        wS32(C_DBG_SEL_RESULT, res);
        wS32(C_DBG_SEL_ACTION, 0);
    }
    // QA harness modes.
    const s32 qa_on = rS32(C_QA_ON);
    if (qa_on == 1) { qa_frame(); draw_flush(task); return; }
    if (qa_on == 2) { qa_rumble(); qa_frame(); }
    if (!qa_on) qa_story_frame();
    if (!qa_on) qa_versus_frame();

    // Coins (keys 5/6 or pad coin buttons, capped at 9 credits) and start keys.
    int coin = 0;
    for (int i = 0; i < 2; i++) {
        const int c = (key_edge(i ? SC_6 : SC_5) || g_pad_coin_latch[i]) ? 1 : 0;
        g_pad_coin_latch[i] = 0;
        if (c && !rS32(C_OP_OPEN)) {
            if (rS32(C_CREDITS) < 9) wS32(C_CREDITS, rS32(C_CREDITS) + 1);
            coin = 1;
        }
    }
    if (coin) {
        logic_flight_event(FL_COIN, static_cast<u32>(rS32(C_CREDITS)), 0u);
        wS32(C_CREDIT_FLASH, 180);
        const s32 cs = rS32(C_COIN_SOUND);
        if (cs > 0 && cs <= 4) wS32(C_SFX_PENDING, kCoinSfx[cs]);
    }
    const int kstart1 = key_edge(SC_1);
    const int kstart2 = key_edge(SC_2);
    const bool arc_ui_ok = in_menus() && !menus_loading() && !rS32(C_OP_OPEN);
    native::career_hub_frame(arc_ui_ok);
    native::groups_ui_frame(arc_ui_ok);
    if (logic_operator_menu_frame(task)) return;

    // Collect start requests per seat, including QA-scripted second-player joins.
    u16 pr[2] = { take_pressed(0), take_pressed(1) };
    int start[2] = {
        (kstart1 || (pr[0] & BTN_START)) ? 1 : 0,
        (kstart2 || (pr[1] & BTN_START)) ? 1 : 0,
    };
    {
        const int q = static_cast<s32>(active[0]) ? 1 : 0;
        if (rS32(C_PHASE) == PLAY && rS32(C_QA_P2) > 0 && !static_cast<s32>(active[q]) &&
            (!rS32(C_QA_P2_AFTER_OP) || rU32(C_DBG_OP_DONE)) && ++g_qa_p2_frames == rS32(C_QA_P2)) {
            start[q] = 1;
        }
    }
    if (g_qv_p2_start) {
        g_qv_p2_start = 0;
        if (!static_cast<s32>(active[1])) start[1] = 1;
    }

    intro_service();
    if (on_title() || intro_running()) wS32(C_BOOTED, 1);
    splash_attract_service();
    screen_watch(dt);

    // Phase machine.
    switch (rS32(C_PHASE)) {
    case ATTRACT: {
        // ATTRACT: a paid START seats that player and begins a story game; otherwise show the prompt.
        logic_demo_label_off();
        if (rS32(C_SELFTEST) && !rS32(C_SELFTEST_DONE) && on_title() && rS32(C_PHASE_FRAMES) > 180) {
            wS32(C_SELFTEST_DONE, 1);
            wS32(C_CREDITS, rS32(C_CREDITS) + 1);
            start[0] = 1;
        }
        for (int pl = 0; pl < 2; pl++) {
            if (start[pl] && rS32(C_BOOTED) && pay()) {
                active[0] = 0;
                active[1] = 0;
                active[pl] = 1;
                port_player[0] = pl;
                port_player[1] = pl ^ 1;
                wS32(C_GAME_MODE, GM_STORY);
                wS32(C_MATCH_ARMED, 0);
                logic_set_goal(G_STORY, 0);
                set_phase(PLAY);
                break;
            }
        }
        if (rS32(C_PHASE) != ATTRACT) break;
        if (can_start()) say_text("PRESS START", GT_BIG | GT_GLOW, 240, 178, 0xFFFFFFFFu);
        else if (coin_lit()) say_text("INSERT COIN", GT_BIG | GT_GLOW, 240, 178, 0xFFFFFFFFu);
        draw_credits(28);
        break;
    }
    case PLAY: {
        // PLAY: an inactive seat pressing START (paid) joins; in story mode that is a challenge.
        for (int pl = 0; pl < 2; pl++) {
            if (!static_cast<s32>(active[pl]) && start[pl] && rS32(C_CONT_PLAYER) != pl && pay()) {
                active[pl] = 1;
                if (rS32(C_GAME_MODE) == GM_STORY) {
                    wS32(C_CHALLENGER_FRAMES, 150);
                    wS32(C_CHALLENGE_ON, 1);
                    wS32(C_CHALLENGE_PLAYED, 0);
                    wS32(C_CHALLENGER, pl);
                    wS32(C_RESUME_PENDING, 0);
                    const int old_m = (static_cast<s32>(nm::front_end_mode()) == -2 ||
                                       static_cast<s16>(nm::menu_screen()) == SCR_MATCH) ? 1 : 0;
                    wS32(C_CHALLENGE_OLD, old_m);
                    if (rS32(C_SP_KIND) == SP_RUMBLE && match_running()) logic_rumble_capture();
                    wS32(C_SFX_PENDING, old_m ? SFX_BELL : SFX_IMPACT);
                }
            }
        }
        // A paid START from a seat already fighting refills its power.
        for (int pl = 0; pl < 2; pl++) {
            if (start[pl] && power_start_ok(pl) && pay()) power_fill(pl);
        }
        watch_match();
        menu_idle(dt);
        if (rS32(C_PHASE) != PLAY) break;
        if (rS32(C_CHALLENGE_OLD) && in_menus() && static_cast<s16>(nm::menu_screen()) != SCR_MATCH) {
            wS32(C_CHALLENGE_OLD, 0);
        }
        if (rS32(C_CHALLENGE_ON) && rS32(C_CHALLENGE_PLAYED) && !match_running() && in_menus()) {
            challenge_decided(rS32(C_CHALLENGER));
        }
        route(dt);
        resume_single();
        if (!rS32(C_RESUME_PENDING) && rS32(C_GAME_MODE) == GM_STORY && in_menus() &&
            static_cast<s16>(nm::menu_screen()) == SCR_CHAMPIONSHIP) {
            wS32(C_SP_KIND, SP_NONE);
            if (!rS32(C_CUSTOM_LAUNCH) && !rS32(C_CUSTOM_OPEN_PENDING)) wS32(C_SP_CUSTOM, 0);
            if (rS32(C_GOAL) == G_NONE && !rS32(C_VS_OPEN_PENDING)) wS32(C_SP_VERSUS, 0);
            if (rS32(C_VS_CURSOR_PENDING) && rS32(C_GOAL) == G_NONE && !menus_loading()) {
                wS32(C_VS_CURSOR_PENDING, 0);
                if (logic_champ_versus_on()) menu_screen(SCR_CHAMPIONSHIP).cursor() = CHAMP_VERSUS_ROW;
            }
        }
        // Keep the game mode in step with the number of active seats and re-route when it changes.
        if (rS32(C_CONT_PLAYER) < 0 && !static_cast<s32>(lost_pending[0]) && !static_cast<s32>(lost_pending[1])) {
            const int want = (static_cast<s32>(active[0]) && static_cast<s32>(active[1])) ? GM_VERSUS : GM_STORY;
            if (want != rS32(C_GAME_MODE)) {
                wS32(C_GAME_MODE, want);
                logic_set_goal((want == GM_VERSUS || rS32(C_SP_VERSUS)) ? G_VERSUS : G_STORY,
                               want == GM_VERSUS ? 150 : 0);
                if (want == GM_VERSUS) wS32(C_LEAVE_FAST, 1);
            } else if (rS32(C_SHORT_MENUS) && rS32(C_GOAL) == G_NONE && in_menus() &&
                       rS32(C_SCR_STABLE) > 2 && is_main_page(static_cast<s16>(nm::menu_screen())) &&
                       !(rS32(C_GAME_MODE) == GM_STORY && static_cast<s16>(nm::menu_screen()) == SCR_CHAMPIONSHIP)) {
                logic_set_goal(versus_menus() ? G_VERSUS : G_STORY, 0);
            }
        }
        // Short menus: skip story cards and auto-confirm results, arena, rules and versus screens.
        if (rS32(C_SHORT_MENUS) && rS32(C_GAME_MODE) == GM_STORY && !rS32(C_SP_VERSUS) &&
            rS32(C_GOAL) == G_NONE && rS32(C_CONT_PLAYER) < 0 && in_menus()) {
            const s16 scr = nm::menu_screen();
            const s32 step = nm::front_end_sequence();
            if (scr != SCR_STORY_CARD) wS32(C_CARD_CONFIRMED, 0);
            if (scr == SCR_STORY_CARD && !rS32(C_DBG_NO_CARD_SKIP)) {
                logic_story_card_skip(scr, step);
            } else if (scr == SCR_MATCH_RESULTS && rS32(C_SP_KIND) == SP_RUMBLE && !menus_loading() && rS32(C_SCR_STABLE) > 2) {
                const int nx = logic_menu_choose_action(scr, ACT_RESULTS_NEXT);
                const u32 prev = rU32(C_DBG_RR_NEXT);
                wU32(C_DBG_RR_NEXT, (static_cast<u32>(nx) & 0xFFFFu) | (((prev >> 16) + 1u) << 16));
                wS32(C_SCR_STABLE, 0);
            } else if (scr == SCR_ARENA && rS32(C_SV_SETUP) && !menus_loading() && rS32(C_SCR_STABLE) > 2) {
                logic_menu_confirm(scr, -1);
                wS32(C_SCR_STABLE, 0);
            } else if (!menus_loading() &&
                       ((scr == SCR_RULES && rS32(C_SCR_STABLE) > rS32(C_DBG_RULES_WAIT) && !rS32(C_DBG_NO_RULES_SKIP)) ||
                        (scr == SCR_VS && rS32(C_SCR_STABLE) > 300))) {
                logic_menu_confirm(scr, -1);
                wS32(C_SCR_STABLE, 0);
            }
        }
        // Challenger banner, continue countdown, and join prompts for empty seats.
        if (rS32(C_CHALLENGER_FRAMES) > 0 || (rS32(C_GOAL) == G_VERSUS && rS32(C_LEAVE_FAST) && !vs_solo())) {
            if (rS32(C_CHALLENGER_FRAMES) > 0) wS32(C_CHALLENGER_FRAMES, rS32(C_CHALLENGER_FRAMES) - dt);
            draw_gtext_lit("HERE COMES A", GT_GLOW, 240, 84, 0xFFE040FFu);
            draw_gtext_lit("NEW CHALLENGER!", GT_BIG | GT_GLOW, 240, 100, 0xFF4030FFu);
        }
        continue_screen(pr, start);
        if (rS32(C_PHASE) != PLAY) break;
        if (rS32(C_CONT_PLAYER) < 0 && rS32(C_CHALLENGER_FRAMES) <= 0 && rS32(C_GOAL) == G_NONE && rS32(C_PHASE) == PLAY) {
            for (int pl = 0; pl < 2; pl++) {
                if (static_cast<s32>(active[pl]) || (!can_start() && !coin_lit())) continue;
                const char* w = can_start() ? (pl == 0 ? "1P PRESS START" : "2P PRESS START")
                                            : (pl == 0 ? "1P INSERT COIN" : "2P INSERT COIN");
                draw_gtext_lit(w, GT_GLOW, pl == 0 ? 72 : 408, 4, pl == 0 ? 0xFF6050FFu : 0x70D8FFFFu);
            }
            if (rS32(C_CREDIT_FLASH) > 0) draw_credits(28);
        }
        break;
    }
    case GAMEOVER: {
        // GAMEOVER: return to the title, show the banner, then fall back to attract.
        route(dt);
        if (!on_title() && !rS32(C_QUIET_OVER)) draw_gtext_lit("GAME OVER", GT_BIG | GT_GLOW, 240, 96, 0xFF4030FFu);
        draw_credits(28);
        if (rS32(C_GOAL) == G_NONE && on_title()) { wS32(C_QUIET_OVER, 0); set_phase(ATTRACT); }
        if (rS32(C_PHASE_FRAMES) > 60 * 60) { wS32(C_GOAL, G_NONE); wS32(C_QUIET_OVER, 0); set_phase(ATTRACT); }
        break;
    }
    }

    // Draw the arcade control hints for each active seat, keep the attract loop going, and flush.
    if (rS32(C_ARC_CONTROLS) && rS32(C_PHASE) == PLAY && match_running() &&
        !rS32(C_OP_OPEN) && rS32(C_CONT_PLAYER) < 0) {
        for (int port = 0; port < 2; port++) {
            const int pl = static_cast<s32>(port_player[port]);
            if (static_cast<s32>(active[pl])) {
                arcctl_draw_direct(port, pl == 0 ? 0xFF5040u : 0x60D0FFu);
            }
        }
    }
    drive_title();
    draw_flush(task);
}

void bind_logic_core_share(const unsigned int* ptrs) {
    logic_core_bind_impl(ptrs);
}

}  // namespace native

// Register the guest-callable exports of this file with the recompiled overlay runtime.
void arcade_logic_core_register_exports() {
    recomp::overlays::register_base_export("recomp_arcade_logic_frame", exp_logic_frame);
    recomp::overlays::register_base_export("recomp_arcade_logic_demo_setup_done", exp_logic_demo_setup_done);
    recomp::overlays::register_base_export("recomp_arcade_logic_qa_demo_flags", exp_logic_qa_demo_flags);
    recomp::overlays::register_base_export("recomp_arcade_logic_entrant_video", exp_logic_entrant_video);
}
