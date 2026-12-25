// native_lumberjack.cpp -- native Lumberjack match engine migrated from mod/src/lumberjack.c.
//
// Runs the entire Lumberjack runtime natively in C++: ramp walk-out intro & camera, post holding,
// competitor swarming, ring-roll throws, rival brawls, health keeper, area changes, and QA telemetry.
#include <cstdint>
#include <cstring>

#include "librecomp/helpers.hpp"
#include "librecomp/overlays.hpp"
#include "lifted_overrides.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_globals.h"
#include "nm_log.h"
#include "nm_views.h"
#include "native_roster.h"
#include "native_logic_rumble.h"
#include "native_slots.h"
#include "native_variants.h"

float native_ringstage_ground_at(float x, float z);

extern "C" {
void func_800159FC(uint8_t* rdram, recomp_context* ctx);  // player_show(slot, show)
void func_800EB6D4(uint8_t* rdram, recomp_context* ctx);  // set_wrestler_state(wrestler, state)
void func_800F1EA4(uint8_t* rdram, recomp_context* ctx);  // ai_choose_by_target_situation()
void func_80120560(uint8_t* rdram, recomp_context* ctx);  // compute_body_part_radii(wrestler)
}

namespace {

constexpr u32 NM_SLOTS_CAP     = static_cast<u32>(nm::consts::Slots::kMaxWideSlots);
constexpr u32 NM_SEL_REC_SIZE  = 12u;
constexpr int MS_RULE_RINGSIDE  = 0;
constexpr int MS_JOB_LUMBERJACK = 1;
static_assert(nm::view::WrestlerView::kStride == nm::consts::RecordSize::kWrestler);
static_assert(nm::view::Vec3fView::kStride == nm::consts::RecordSize::kVec3f);

struct LjShare {
    u32 live_addr;
    u32 cam_addr;
    u32 kind_addr;
    u32 c_addr;
    u32 q_drawn_bad_addr;
    u32 q_caption_addr;
    u32 qa_out_addr;
    u32 qa_esc_addr;
    u32 qa_brawl_addr;
    u32 qa_p1_addr;
    u32 qa_trace_addr;
    u32 qa_behind_addr;
    u32 qa_cam_addr;
    u32 fn_ms_count;
    u32 fn_ms_competitors;
    u32 fn_ms_is_extra;
    u32 fn_ms_steps;
    u32 fn_roster_rivals;
    u32 n_addr;
    u32 qa_n_addr;
    u32 armed_addr;
    u32 count_addr;
    u32 pick_addr;
    u32 variant_addr;
    u32 m_count_addr;
    u32 m_pick_addr;
    u32 m_variant_addr;
    u32 qa_set_addr;
    u32 fn_draw_lumberjacks;
    u32 scratch_addr;
};

LjShare g_sh{};
bool g_sh_ready = false;
nm::RemovalLog g_log;

// Appends text to the pending log line.
inline void removal_s(const char* s) { g_log.s(s); }
// Appends a number to the pending log line.
inline void removal_num(s32 v) { g_log.num(v); }
// Appends a wrestler's name (by id) to the pending log line.
inline void removal_who(u32 id) { g_log.who(id); }
// Emits the pending log line.
inline void removal_say() { g_log.say(); }

// True when a lies inside the game's RAM window (used to validate the shared-variable block pointer).
inline bool is_mod_ptr(u32 a) { return a >= nm::consts::Memory::kRdramMin && a < nm::consts::Memory::kReadableEnd; }

// Ground height at a world position, from the ring/stage map.
inline float ringstage_ground_at(float x, float z) { return native_ringstage_ground_at(x, z); }

// Shows or hides a slot's model.
inline void call_player_show(s32 slot, s32 show) {
    native::gta_show_model(slot, show);
}

// Puts a wrestler record into a new state through the game's own state change.
inline void call_set_state(u32 w, s32 st) {
    native::wh_change_state(static_cast<s32>(w), st);
}

// Recomputes a wrestler's body-part radii with the game's routine.
inline void call_compute_radii(u32 w) {
    native::brc_compute_body_part_radii(P<void>(w));
}

// Runs the game's own AI attack chooser for the current AI record.
inline void call_ai_choose() {
    native::gwm_ai_choose_by_target_situation();
}

// Total match slots in use (competitors plus extras).
inline int match_slots_count() { return native::slots_count(); }
// Number of competitor slots.
inline int match_slots_competitors() { return native::slots_competitors(); }
// Nonzero when slot s is an extra (a lumberjack) rather than a competitor.
inline int match_slots_is_extra(int s) { return native::slots_is_extra(s); }
// Match steps counted by the slot engine.
inline int match_slots_steps() { return native::slots_steps(); }

// Nonzero when the two wrestler ids are listed as rivals in the roster data.
inline int roster_rivals(u16 a, u16 b) {
    return native::roster_rivals(a, b);
}

// Draws up to n random lumberjack ids and costumes, excluding the listed ids. Counts are clamped
// to the slot cap and 16 exclusions; returns how many were drawn.
inline int call_draw_lumberjacks(u16* ids, u8* looks, int n, const u16* not_these, int n_not) {
    if (n > static_cast<int>(NM_SLOTS_CAP)) n = static_cast<int>(NM_SLOTS_CAP);
    if (n_not > 16) n_not = 16;
    return native::logic_draw_lumberjacks(ids, looks, n, not_these, n_not);
}

// Collects up to n lumberjacks the player picked on the select screen, starting at pick index
// `from`, skipping empty or invalid ids. Returns how many were found.
inline int picked_lumberjacks_native(u16* ids, u8* looks, int from, int n) {
    int k = 0;
    for (int i = from; i < 50 && k < n; i++) {
        const u32 rec_addr = nm::addr::select_picks + static_cast<u32>(i) * NM_SEL_REC_SIZE;
        const u16 id = nm::ref<u16>(rec_addr);
        if (id == 0u || id >= 0x1000u) continue;
        ids[k] = id;
        looks[k] = nm::ref<u8>(rec_addr + 2u);
        k++;
    }
    return k;
}

// Base wrestler id for a variant id, or the id itself when it has no base.
inline u32 man_of(u32 id) {
    const u32 b = native::variant_base_of(static_cast<u16>(id));
    return b ? b : id;
}

// Array-style accessors for the intro camera floats and the QA camera overrides in shared memory.
struct CamProxy {
    Ref<f32> operator[](int i) const { return nm::ptr<f32>(g_sh.cam_addr)[i]; }
};
struct QaCamProxy {
    Ref<s32> operator[](int i) const { return nm::ptr<s32>(g_sh.qa_cam_addr)[i]; }
};
CamProxy lumberjack_cam;
QaCamProxy qa_lj_cam;

#define lj_live       nm::ref<s32>(g_sh.live_addr)
#define lj_kind       nm::ref<s32>(g_sh.kind_addr)
#define lj_c          nm::ref<s32>(g_sh.c_addr)
#define q_drawn_bad   nm::ref<u32>(g_sh.q_drawn_bad_addr)
#define q_caption     nm::ref<u32>(g_sh.q_caption_addr)
#define qa_lj_out     nm::ref<s32>(g_sh.qa_out_addr)
#define qa_lj_esc     nm::ref<s32>(g_sh.qa_esc_addr)
#define qa_lj_brawl   nm::ref<s32>(g_sh.qa_brawl_addr)
#define qa_lj_p1      nm::ref<s32>(g_sh.qa_p1_addr)
#define qa_lj_trace   nm::ref<s32>(g_sh.qa_trace_addr)
#define qa_lj_behind  nm::ref<s32>(g_sh.qa_behind_addr)
#define lj_n          nm::ref<s32>(g_sh.n_addr)
#define lj_qa_n       nm::ref<s32>(g_sh.qa_n_addr)
#define lj_armed      nm::ref<s32>(g_sh.armed_addr)
#define lj_count      nm::ref<s32>(g_sh.count_addr)
#define lj_pick       nm::ref<s32>(g_sh.pick_addr)
#define lj_variant    nm::ref<s32>(g_sh.variant_addr)
#define lj_m_count    nm::ref<s32>(g_sh.m_count_addr)
#define lj_m_pick     nm::ref<s32>(g_sh.m_pick_addr)
#define lj_m_variant  nm::ref<s32>(g_sh.m_variant_addr)
#define qa_lj_set     nm::ref<s32>(g_sh.qa_set_addr)

static const u16 lj_user_set[12] = { 0x0108, 0x03BC, 0x0370, 0x0382, 0x0609, 0x0603, 0x0902, 0x0384, 0x060C, 0x010B, 0x0102, 0x0202 };
static int lj_drawn = 0;
static int lj_rule10 = -1;
static u16 lj_ids[NM_SLOTS_CAP]{};
static u16 lj_pair[4]{};
static u8 lj_looks[NM_SLOTS_CAP]{};
static int lj_custom_n = 0;
static u16 lj_custom_ids[NM_SLOTS_CAP]{};
static u8 lj_custom_looks[NM_SLOTS_CAP]{};

// Lumberjack count in effect: the match-type menu's value when set (2 or more), else the saved setting.
static int eff_count() { return lj_m_count >= 2 ? static_cast<int>(lj_m_count) : static_cast<int>(lj_count); }
// Pick mode in effect (1 = the player picks them): the menu's value when set, else the saved setting.
static int eff_pick() { return lj_m_pick >= 0 ? static_cast<int>(lj_m_pick) : static_cast<int>(lj_pick); }
// Match variant in effect, 0 single / 1 triple threat / 2 tornado tag; out-of-range values become 0.
static int lumberjack_variant() {
    const int v = lj_m_variant >= 0 ? static_cast<int>(lj_m_variant) : static_cast<int>(lj_variant);
    return (v < 0 || v > 2) ? 0 : v;
}
// Stores the match-type menu's lumberjack count, pick mode and variant.
static void lumberjack_menu_set(int count, int pick, int variant) {
    if (!g_sh_ready) return;
    lj_m_count = count; lj_m_pick = pick; lj_m_variant = variant;
}
// Arms or disarms the Lumberjack match. Disarming also forgets the drawn set and the menu overrides.
static void lumberjack_arm(int on) {
    if (!g_sh_ready) return;
    lj_armed = on; lj_qa_n = 0;
    if (!on) { lj_drawn = 0; lj_custom_n = 0; lj_m_count = -1; lj_m_pick = -1; lj_m_variant = -1; }
}
// QA: arms a Lumberjack match with exactly n lumberjacks (0 disarms) and forces a fresh draw.
static void lumberjack_arm_qa(int n) {
    if (!g_sh_ready) return;
    lj_armed = n > 0 ? 1 : 0; lj_qa_n = n; lj_drawn = 0; lj_custom_n = 0;
}
// Custom Story: arms a Lumberjack match with explicit lumberjack wrestler IDs & costumes (fills any remainder via draw).
static void lumberjack_arm_custom(int n, const uint16_t* ids, const uint8_t* looks) {
    if (!g_sh_ready) return;
    lj_armed = n > 0 ? 1 : 0;
    lj_qa_n = n;
    lj_drawn = 0;
    lj_custom_n = 0;
    if (ids && n > 0) {
        const int cap = std::min<int>(n, static_cast<int>(NM_SLOTS_CAP));
        for (int i = 0; i < cap; i++) {
            if (ids[i] == 0u || ids[i] == 0xFFFFu) continue;
            lj_custom_ids[lj_custom_n] = ids[i];
            lj_custom_looks[lj_custom_n] = looks ? static_cast<u8>(looks[i] & 3u) : 0u;
            lj_custom_n++;
        }
    }
}
// Nonzero when a Lumberjack match is armed.
static int lumberjack_armed() { return g_sh_ready ? static_cast<int>(lj_armed) : 0; }
// Number of competitors for the current variant: 2, 3 or 4.
static int lumberjack_competitors() {
    static const int c[3] = { 2, 3, 4 };
    return c[lumberjack_variant()];
}
// Total picks the select screen must collect (competitors plus lumberjacks) when the player
// chooses the lumberjacks; 0 when they are drawn automatically. Limited to 48 and the slot cap.
static int lumberjack_select_picks() {
    if (!g_sh_ready || !lj_armed || lj_qa_n || eff_pick() != 1) return 0;
    int n = eff_count() < 1 ? 1 : eff_count();
    const int c = lumberjack_competitors();
    if (c + n > 48) n = 48 - c;
    if (c + n > static_cast<int>(NM_SLOTS_CAP)) n = static_cast<int>(NM_SLOTS_CAP) - c;
    return c + n;
}
// Before the match is finalised: for the tornado variant, temporarily sets rules row 10 to 5
// (tornado), remembering the old choice.
static void lumberjack_finalize_pre() {
    lj_rule10 = -1;
    if (!g_sh_ready || !lj_armed || lj_qa_n || lumberjack_variant() != 2) return;
    lj_rule10 = nm::ptr<u8>(nm::addr::rules_page_choices)[10];
    nm::ptr<u8>(nm::addr::rules_page_choices)[10] = 5u;
}
// After the match is finalised: puts rules row 10 back if it was changed.
static void lumberjack_finalize_post() {
    if (lj_rule10 >= 0) nm::ptr<u8>(nm::addr::rules_page_choices)[10] = static_cast<u8>(lj_rule10);
    lj_rule10 = -1;
}

static u8 lj_engaged[NM_SLOTS_CAP];
static s16 lj_brawl_sta[NM_SLOTS_CAP];
// Reads rival/partner entry k for slot s: a 12-bit wrestler id unpacked from the slot's packed
// ability bits in its match record.
static u32 tie(int s, int k) {
    const u32 a = nm::addr::entrant_match_records + 0x114u * static_cast<u32>(s) + 0xBCu;
    u32 pos = 149u + 12u * static_cast<u32>(k), v = 0;
    for (u32 i = 0; i < 12; i++, pos++) v = (v << 1) | ((static_cast<u8>(nm::ref<u8>(a + (pos >> 3))) >> (7 - (pos & 7))) & 1u);
    return v;
}
// Nonzero when the wrestlers in slots a and b are rivals.
static int rivals(int a, int b) {
    const nm::view::WrestlerView wr(nm::addr::wrestler_records);
    return roster_rivals(static_cast<u16>(wr[a].superstar()), static_cast<u16>(wr[b].superstar()));
}

#define LJ_GRAB_BEHIND  0x80u    // grab_flags & 0x80: the grab was from behind (the man faced away)

// the wrestler states this job uses (names.json)
#define ST_STANDING     1
#define ST_WALKING      2
#define ST_RUNNING      3
#define ST_TAUNT        27       // taunting (wrestler_state_27: the taunt from the moveset)
#define ST_GRAPPLER     81       // holding a man in the front grapple
#define ST_GRAPPLED     82       // held in it (the other man of the pair: his +0x08)
#define ST_CLIMB_IN     111      // climbing in (from the floor: onto the apron, then over the ropes with C-up held)
#define ST_OVER_TOP     112      // going over the top rope to the floor (wrestler_state_112_over_top_rope)
#define ST_SLIDE_IN     155      // under the bottom rope, in (file 0x2E4D) -- the game's own, from a run: a man in it is on
                                 //  his way in by himself (never set here since lumberjack4)
#define ST_WALK_IN      126      // wrestler_state_126_walk_to_ring_to_climb (likewise only recognised, never set)
#define ST_DOOR_WALK    190      // (areaslots) through a door to another area: the man shoved and his partner (rw_800EDCF4)

// the buttons (the computer player's, as a controller's; the D-pad is a world direction: up +z, right +x -- gameplay.c)
#define B_A             0x8000u
#define B_B             0x4000u  // (a strike: the QA player's)
#define B_CUP           0x0008u  // C-up: through the ropes / climb in
#define B_CDOWN         0x0004u  // C-down: run
#define B_CRIGHT        0x0001u  // C-right: pick another man
#define B_R             0x0010u  // R: alone, in a grapple, the game's break-off (count_down_grapple_tie_up); the guard

#define LJ_SECOND       30                // steps a second
// WHEN they roll a man back in (lumberjack4, requirement: they do not fight the match's men indefinitely;
// they throw them in more often, but after some attacks): a short beating first -- this many
// of their hits landed on him out there, or this long out, whichever comes first -- then the roll-in; and when an attempt
// fails (no grip, or the hold broken) they try again soon, without another beating. The HOW is the game's own (the
// computer player's plan for it: LJ_PLAN_THROW).
#define LJ_BEAT_HITS    3                 // their hits landed on him outside before they roll him in
#define LJ_BEAT_TIME    (4 * LJ_SECOND)   // ... or his time out of the ring, whichever first (well inside the referee's count)
#define LJ_RETRY        10                // a failed attempt -- no grip, the hold broken, the grapple gone into another move:
                                          //  the next one starts this soon (a third of a second: at once, without a new beating)
#define LJ_ROLLERS      1                 // lumberjacks who go for the grab at once (pick_rollers keeps the nearest on it). One:
                                          //  with two, both got hold of him and the game made it its own double-team move
                                          //  (131 / 133) instead of the walk to the ring (b31)
#define LJ_GRAB_MAX     (4 * LJ_SECOND)   // the roller's time to get hold of him, close to him and him up (then another attempt,
                                          //  LJ_RETRY later)
#define LJ_LATE         (13 * LJ_SECOND)  // a computer-played man out this long: sent in at once, whatever the roller is at (the
                                          //  count must never reach him: b3's lumberjack_match was won by count-out)
#define LJ_WALK_MAX     (8 * LJ_SECOND)   // the roller's way to his man (him up), at most (then another attempt)
#define LJ_TRY_MAX      (12 * LJ_SECOND)  // an attempt to get hold of him, at most in all (him down included)
#define LJ_HOLD         10                // steps the hold shows before the roller's move ends it
#define LJ_HOLD_MAX     (8 * LJ_SECOND)   // the roll's hold, at most (then on as if it had ended)
#define LJ_ROLL_NEAR    150.0f            // the roller farther than this from his man: our walk brings him over (then his own)
#define LJ_DOWN_WAIT    95.0f             // (ljtwitch2) the roller by his man lying waits once this near (the man's body keeps him
#define LJ_DOWN_WALK    125.0f            //  60-100 off) and walks up again only once he is this far
#define LJ_GRAB_NEAR    70.0f             // the roller this near his man (him on his feet): the game's grapple plan is his
#define LJ_PLAN_GRAB    1                 // the game's own computer-player plan for grabbing his man: ai_plan_1_grapple (holds A
                                          //  -- the CPU's held buttons -- and answers the man's own grab or strike as it does)
#define LJ_PLAN_THROW   103               // the game's own computer-player plan for it (2026-11-21: the CPU
                                          //  grapples the player, walks (in the grapple) toward the ring, and then rolls
                                          //  him in): ai_plan_103_whip_with_stick -- in a grapple outside it turns to the
                                          //  ring's middle, walks the man in the grapple, lines up and presses C-up with the
                                          //  side's stick; the game's throw (pair 15 / 16) lands him in the ring. It decides
                                          //  where, as for its own computer players: no distance of ours.
#define LJ_GRIP_MAX     (4 * LJ_SECOND)   // ANY lumberjack holding a man this long ends it with his own grapple move (A):
                                          //  lumberjack4 -- in b13's triple threat two competitors were held for good by
                                          //  lumberjacks and one was carried off through the walls in the hold
#define LJ_SEND_MAX     (12 * LJ_SECOND)  // a computer-played man sent back in: his buttons are ours this long at most
#define LJ_NEAR         140.0f            // a swarming lumberjack this close is "on him"
#define LJ_REACH        55.0f             // close enough for the roller's grapple
#define LJ_AT_POST      28.0f             // close enough to his post
#define LJ_HOME_LEAVE   80.0f             // ... and once there, pushed this far off it before he walks back (lumberjack3)
#define LJ_ROPES        200.0f            // the ring's half size where wrestlers stop (gameplay.c RR_EDGE)
#define LJ_APRON        310.0f            // the apron's edge
#define LJ_SIDE_ALONG   180.0f            // a man sent back in climbs in along a side within this of its middle (clear of the
                                          //  ring posts and the steps at the corners)
#define LJ_RING_BOX     325.0f            // the ring and its apron, as a walk round them sees it (from close to the ring)
#define LJ_STEPS_BOX    395.0f            // ... and with the ring steps at its corners, from out at the posts' square
#define LJ_POST_H       400.0f            // the posts: a square this far out from the middle, clear of the ring steps (b5's walk-
                                          //  out: at 360 the posts by the corners were walked to over the steps and never reached)
#define LJ_CORNER       470.0f            // the walk round the ring back to a post goes by this square, out past the posts (its
                                          //  corners past the ring steps)
#define LJ_BRAWL_WIN    (10 * LJ_SECOND)  // the brawls' window: each window a 10% chance of one
#define LJ_BRAWL_FIGHT  (10 * LJ_SECOND)  // a brawl lasts this long once the two have met
#define LJ_BRAWL_MAX    (20 * LJ_SECOND)  // ... and this long at most
// the intro (lumberjack5, a play test of b33: the lumberjacks' entrances too long; wanted: a side angle of the ramp (not the
// stage entrance), them walking down the ramp in one shot, one after the other): one camera at the side of
// the ramp, the lumberjacks walking down it one after another through the shot; each one past the shot waits out of
// sight; then all of them are put at their posts as the camera cuts back to the game's, and the bell. (lumberjack4's
// one-by-one close shots at the stage took 17.5 s for twelve.)
#define LJ_RAMP_FOOT    530.0f            // the aisle's mouth by the ring (arena_ringstage's XRS_MOUTH_Z): the ramp runs up from here
#define LJ_RAMP_MID     420.0f            // the middle of the stretch of ramp the shot shows: this far up from its foot (the
                                          //  posts by the ring stay out of the frame)
#define LJ_RAMP_HALF    300.0f            // the stretch, each way from its middle: a man sets off just above it (out of the
                                          //  frame) and is gone once past its bottom end
#define LJ_RAMP_CAM_X   330.0f            // the camera: this far to the side of the ramp (x),
#define LJ_RAMP_CAM_UP  300.0f            //  this high above it -- above No Mercy's crowd signs by the aisle (b2 at 150 and b4 at 200:
                                          //  a sign filled the shot on SmackDown, then RAW; b3 tried 440 / 420 out: signs again),
#define LJ_RAMP_CAM_IN  110.0f            //  a little toward the ring of the middle (they walk toward it), looking at the ramp's
#define LJ_RAMP_LOOK_UP 75.0f             //  middle this high (their chests)
#define LJ_RAMP_LOOK_IN 20.0f             //  and this far up the ramp of it
#define LJ_RAMP_GAP     90.0f             // the next one sets off once the last one is this far down the ramp from the start
#define LJ_RAMP_CLOSE   70.0f             // a walker this close behind the man ahead stands a step (men walk at their own pace)
#define LJ_RAMP_RESUME  80.0f             // ... and walks on once the man ahead is this much further off (ljtwitch: a wait of near a
                                          //  second, not a stutter -- at 30 the stands were a third of a second, b-t5's lumberjack_p1)
#define LJ_RAMP_FIRST   15                // steps of the shot before the first one is in it (the game's fade into the match)
#define LJ_RAMP_MAX     (14 * LJ_SECOND)  // the intro at most (then every one to his post, wherever he is)
#define LJ_MODEL_SIZE   nm::addr::model_slot_size       // s16 a model slot: its size (slot_model_scale: 0.97 + it x 0.00047; superstar_size)
#define LJ_LANE         36.0f             // (ljround8) the intro's two files: this far either side of the aisle's middle line
#define LJ_PACE_MAX     7.0f              // (ljround8) the fastest walk seen down the ramp (round 7 / 8's traces: 5.2, 5.9, 6.7 a step)
#define LJ_PARK_Z       6000.0f           // where the lumberjacks wait, out of sight, before their turn and after it

enum { LJ_POST, LJ_SWARM, LJ_EXIT, LJ_ROLL, LJ_BRAWL, LJ_PARKED, LJ_INTRO, LJ_GONE };   // (LJ_GONE: walked through the intro's shot)
// a lumberjack: his job (mode), his man (prey), turned to the ring once home (faced), home at his post (home), steps in his
// job (t), steps holding a man (grip), when he met his brawl's rival (met), the slot he watches at his post (across: the
// lumberjack across the ring, who stands still -- lumberjack4), his post (px, pz), and the QA stillness measure's last step
typedef struct { u8 mode, prey, faced, home, last_st, across; u16 t, met, grip; s16 last_df; s32 last_f; float last_x, last_z; float px, pz;
                 // (lumberjack5, QA trace qa_lj_trace: what his computer player chose before our buttons, ours, the step it ran;
                 //  what the trace saw of him last -- state, animation file, facing, place)
                 u16 ai_h, ai_p, our_h, our_p; u32 cpu_t; s32 tr_st, tr_anim, tr_f, tr_tg; float tr_x, tr_z;
                 u8 iwalk, said_ai;   // (the intro: walking down the ramp this step, or standing a step)
                 u16 wr, last_dpad;   // (ljtwitch, QA: what this code wrote to him this step -- LJW_* bits; our last D-pad)
                 // (ljtwitch: our walk pressed into something -- the steps pressed, the place they began, the steps he now
                 //  stands before trying again; the computer player's plan when it chose his buttons, for the trace)
                 u8 bt, bwait; float bx, bz; s32 ai_plan;
                 // (ljtwitch: his walk goes straight in to his post, not by the walkway -- the walkway was blocked; the
                 //  corner of the walk round the ring he last reached, +1 -- 0 none; his walk home blocked so many times
                 //  running; the roller near his man -- his own computer player closes; the roller going round to the
                 //  man's front)
                 u8 direct, corner, blocks, rnear, rside, rwait;   // (rwait: the roller waiting by his man lying, ljtwitch2)
                 // (ljrole, ROUND 7: the role -- the job and man last decided for (seen: a new one is decided at once), the plan
                 //  last given his computer player, his walk leg (on, start place and step, steps), his pace a step, the roller on
                 //  the far side of his man from the ring)
                 u16 seen; s32 given; u8 leg_on, outer; u16 leg_n; u32 leg_t; float leg_x, leg_z, pace;
                 // (ljround8: the hold he has a competitor in -- the competitor + 1, and what was decided for it: 1 the throw
                 //  in, 2 a grapple move; his hold from behind -- the competitor + 1; the intro: his stops, standing now,
                 //  walked yet, his model size and his place the last step)
                 u8 hold_k, hdec, rear_k, rear_in, istops, istand, iwalked, mv, hd, stk, sk_up, sk_k, idle_run, ostand; s16 sk_sta; s16 isize; float iz, iwd; u16 iws; } Lumberjack;
// (ljtwitch, QA) this code's writes to a man, for the per-step trace (qa_lj_trace & 4): a bit each this step
#define LJW_TGT_CPU   0x001u   // his target changed before his state's step (lumberjack_cpu_job)
#define LJW_TGT_STEP  0x002u   // his target changed after it (lumberjack_step)
#define LJW_FACING    0x004u   // his facing set (the turn to the ring on arrival)
#define LJW_STICK     0x008u   // his computer player's stick zeroed (it was not)
#define LJW_PLAN      0x010u   // a plan given to his computer player
#define LJW_COMP_TGT  0x020u   // (a competitor) his target changed by this code
#define LJW_STATE     0x040u   // a state set
#define LJW_PLACE     0x080u   // placed (moved) by this code
#define LJW_BUTTONS   0x100u   // his computer player's buttons replaced by others
#define LJW_DPAD_FLIP 0x200u   // our D-pad this step points another way than last step's (both held)
static Lumberjack lj[NM_SLOTS_CAP];
// a competitor: his time out, the swarm's time on him, the roll back in (0 none, 1 the roller getting hold of him, 2 the
// hold and the throw, 3 -- a computer-played man only, the last resort -- on his way back in by his own computer player's
// buttons), the lumberjacks standing off him before another attempt (rest), their hits landed on him out there (hits),
// beaten already (ready: the next attempt needs no beating), escaping by himself, the QA probe
typedef struct { u16 out, beat, rt, rest, walk, tries_t; u8 was_out, roll, roller, roller2, coming, esc, probe, threw, said, hits, ready, behind; u16 probe_t; s16 stamina;
                 u8 sside, smid, tdec; } Competitor;   // (ljtwitch: sent back in -- the side he goes in by, 1 x along it / 2 z; in its
                                                       //  middle stretch. ROUND 9 tdec: this roll's throw decided, kept through the turn
                                                       //  from behind and the grab again: cleared once the roll is over)
static Competitor lc[4];

typedef struct { s16 sta, max, spirit, punished; s8 hurt; u8 ok; u32 body[5]; s32 att; } LjHealth;   // (att: +0x00, the last striker)
static LjHealth lj_health[NM_SLOTS_CAP];   // (lumberjack3: each lumberjack after the last step -- no damage among them)
static u32 q_outs, q_thrown, q_sends, q_back, q_engaged, q_ring_steps, q_side, q_probes, q_hits, q_max_out, q_present;
static u32 q_grabbed, q_sent_in, q_rolled_in, q_esc, q_esc_back, q_esc_hits, q_esc_probes;
static u32 q_brawl_rolls, q_brawls, q_brawl_bad, q_brawl_hits, q_rival_pairs;
static u32 q_released, q_arrived, q_min_d, q_intro_steps, q_cam, q_held, q_intro_done, q_intro_on, q_walk_min;
// (lumberjack3: the hits among lumberjacks / what they would have done and was put back; the competitors' hits on them and
//  those that hurt; the lowest lumberjack spirit at the bell)
static u32 q_lj_hits, q_lj_undone, q_comp_hits, q_comp_dmg, q_spirit_bell, q_bell_seen;
static u32 q_post_steps, q_post_flips, q_face_rev, q_post_moves;   // (lumberjack3: at the post, still -- lj_l, lj_m)
static u32 q_post_busy, q_post_taunts;   // (lumberjack5: at the post, steps not standing; taunts begun)
static u32 q_post_pushed;                  // (ROUND 9: at the post, steps he was pushed a little by a man within 90 -- not his own moves)
// (lumberjack4: player 1's hits on his opponent in the ring, outside, in the ring after a roll-in, in the ring after he was
//  out and grabbed; the times the lumberjacks grabbed him; a competitor at ring height off the ring (steps), out of the
//  arena (steps); a watched man's target changed by the game (the twitch's cause); slot 0 driven by a controller seen)
static u32 q_p1_in, q_p1_out, q_p1_after_roll, q_float, q_away, q_tgt_taken, q_p1_human;
static u32 q_p1_lj_hits, tr_lines, tr_p1_last, lj_qa_pad_last;   // (lumberjack5: player 1's hits that hurt a lumberjack, kept; the trace's lines; the QA player's last buttons)
static u32 q_behind, q_behind_cup, q_turned, q_behind_lost, q_radii;   // (lumberjack5: roll-in holds from behind let go; steps a roller holding from behind had C-up -- never)
static u32 q_behind_cup_game;              // (ROUND 9: C-up from behind in a hold the game's own move was decided for -- its plan 112, the shoulder lift: the game's)
static u32 q_throws, q_p1_outs, q_p1_thrown, q_p1_long;   // (the roll-in throw: men thrown into the ring by it; the game's plan for it given to a roller)
// (ljtwitch, QA: the jitter measure -- every man each step, by what he is doing (JC_*): his turns that reverse within a
//  third of a second (any size), his animation file switching back to the one before within 2/3 s, the file restarted
//  before its end, his state switching back likewise, his step reversing his last one's way (any size). A play test, 11-23:
//  still some twitching, not only at the posts, seen most when they stand idle outside the ring
//  -- the posts-only measure (above) passed while it went on)
enum { JC_IDLE_POST, JC_IDLE_AWAY, JC_WALK, JC_SWARM, JC_ROLL, JC_BRAWL, JC_EXIT, JC_BUSY, JC_INTRO, JC_COMP_OUT, JC_N };
enum { JE_STEPS, JE_TURN, JE_ANIM, JE_RESTART, JE_STATE, JE_POS, JE_N };
static u32 q_jit[JC_N][JE_N];
typedef struct { s32 f, anim, anim_prev, st, st_prev, fr, left; float x, z, mx, mz; s8 fsign; u8 ok; u16 fsince, anim_t, st_t, m_t; s16 lastdf; } Jit;
#define LJ_JIT_TURN     3                 // a turn reversed counts when both turns are this big at least (0.26 degrees; a unit
                                          //  either way as the standing file loops is not a twitch: scratch jit.py counts all)
static Jit lj_jit[NM_SLOTS_CAP];
static u32 tr_full;                        // (the per-step trace's lines this match)
static u32 q_blocked, q_second_walks;      // (ljtwitch: walks that pressed on the spot; the second's walk turned to the approach)
// (ljrole, QA: the role's steps, plans given, walk legs given, the game's attack chooser asked, its choices put aside (into the
//  ring / onto the apron / the ropes), steps a roller pressed R (the turn to the front -- the role's one button), throws
//  refused (his back to the ring), throw plans a non-roller's grapple chose that were put aside; the role's steps OUTSIDE a
//  Lumberjack match -- never: the "doesn't leak" proof, in the log at every Lumberjack match's end)
static u32 q_role_steps, q_plans, q_legs, q_chooser, q_vetoed, q_r_steps, q_throw_refused, q_throw_vetoed;
// (ljround8, QA: 2026-11-23 -- too few attacks, more on the player than on the CPU, the throw in about 60%
//  and a grapple move about 40%, the escape loop, the intro's stops)
static u32 q_run_hits[2], q_run_eng[2];   // (ROUND 9, QA lj_y: competitors 0 and 1 over the whole run -- never reset: each run is a game of its own)
static u32 q_c_hits[4], q_c_out[4], q_c_eng[4];   // per competitor: the lumberjacks' hits on him out there, his steps out on
                                                  //  the floor, the lumberjack-steps on him (in the swarm or rolling him, within 140)
static s32 q_c_att[4]; static u16 q_c_quiet[4];   // (his +0x00 last step; steps since his last hit taken -- a hit is a drop
                                                  //  after 10 quiet steps)
static u32 q_hold_throw, q_hold_move;      // a lumberjack's hold of a competitor from the front: the throw in / a grapple move
static u32 q_rear_grabs, q_rear_in, q_loops;   // holds of a competitor from behind; of those, on a man heading back in; out
                                               //  spells with two or more of those ending in his escape (the escape loop)
static u32 q_rear_esc, q_rear_esc_in, q_rear_turned;   // (ljround8) holds from behind that ended with the man free, not turned
                                               //  to face the lumberjack (he got out: the elbow); of those, on a man heading in; turned by R
static u8 q_c_rear_in[4];                  // (this out spell's holds from behind on him heading in)
static float q_c_rd[4][16];                // (his distance out from the ring, the last 16 steps)
static u32 q_istops, q_istop_max, q_iwalkers;  // the intro: walkers' stops (standing again after walking), the most by one, walkers
#define LJ_STRIKE_NEAR  85.0f             // (ljround8) the role's attack from this near; farther, a walk leg up to him first
static u32 q_dec_throw, q_dec_move;        // (ljround8, QA: the holds' decisions -- the throw, a grapple move; ROUND 9: every hold, front or behind)
static u32 lj_dec_t, lj_dec_m;             // (ljround8: this match's hold decisions so far -- throws, grapple moves)
static u32 q_passive_vetoed;                // (ljround8: the game's passive choices turned to attacks)
static u32 q_mv_out, q_mv_apron, q_mv_far, q_mv_rear;   // (ROUND 9, QA lj_x: lumberjacks' grapple moves on a man out there; by the apron's edge; by the barricade / aisle; from behind)
// (ljround10, QA) what a lumberjack on a man (the swarm's, the roller's, within LJ_NEAR) spends his steps on -- the log's
// "on a man" line at a match's end, a share each: striking | grabbing (80) | holding (81) | in a move (85 / 93 / 95) | on his
// feet: on a walk leg (plan 60) | waiting (55) | a strike given (6, 22) not yet begun | a grab given | the game's other plans |
// down, hit, staggered (anything else); and on his feet within 85 of the man with no attack under way
enum { EC_STRIKE, EC_GRAB, EC_HOLD, EC_MOVE, EC_LEG, EC_WAIT, EC_STRIKE_GIVEN, EC_GRAB_GIVEN, EC_OTHER_PLAN, EC_DOWN, EC_N };
static u32 q_eng_cls[EC_N], q_eng_near_idle, q_eng_man_down, q_eng_man_held;
static u32 q_out_d[3], q_hold_d[3];
static u32 q_strikes, q_steps_last, q_vi_first, q_vi_last;
static u32 q_mate_way;
static u32 q_held_blow, q_struck_other;                    // (ljround10, QA: attacks held a moment -- the man reeling or in a move)
static u32 q_engage_reach, q_raised_whips, q_raised_holds, q_idle_steps, q_idle_spells, q_whipped_down;   // (ljround10, QA lj_z)
static u32 q_sk[3][2];                     // (ljround10, QA: his strikes on a man up | down (lying, rising) | else -- missed, landed)                     // (ljround10, QA: attacks put off for a fellow lumberjack in the way -- to his own side first)   // (ljround10, QA: strikes begun on a man out there; the match's steps and the game's frame count)        // (ljround10, QA: competitor-steps out / lumberjacks' holds begun, the man under 370 out | 370-430 | 430+)
static const char* const ec_name[EC_N] = { "striking", "grabbing", "holding", "in a move", "walk leg", "waiting", "strike given",
                                           "grab given", "the game's other plans", "down / hit" };
static u32 lj_role_outside;                // (never reset: role steps asked for outside a Lumberjack match -- refused, counted)
static int lj_role_said;
static u8 lj_float_run[4];
static s16 lj_p1_opp_sta;
static u32 lj_rand;
static int lj_intro, lj_intro_t, lj_hold_on, lj_brawl_t;
// (areaslots, 2026-11-27) the match away from the ring's world -- backstage: the lumberjacks wait out of sight at ringside
// (lumberjack_area_change); QA lj_area: the area changes, the returns to the ring's world, and from the first return the
// lumberjacks' steps at their posts and the roll-ins started
static int lj_away;
static u32 q_area_n, q_ring_back, q_post0, q_sends0;

// Typed view of slot s's wrestler record.
static nm::view::WrestlerView rec(int s) { return nm::view::WrestlerView(nm::addr::wrestler_records)[s]; }

// a competitor a controller drives: this code never writes his state, target, buttons or plan (lumberjack4)
static int human(int k) { return k >= 0 && k < 4 && static_cast<u8>(nm::ptr<u8>(nm::addr::slot_human_flags)[k]) != 0; }
// standing, walking or running: free -- in no move, no hold, not down. Only then is a man's target (+0x08) ever written
// here: in a hold or a move together it is the other man of the pair, and b13 broke pairs by writing it (lumberjack4)
static int free_state(s32 st) { return st == 1 || st == 2 || st == 3; }
// Absolute value.
static float fabs_f(float v) { return v < 0.0f ? -v : v; }
// World X of slot s.
static float wx(int s) { return rec(s).x(); }
// World Z of slot s.
static float wz(int s) { return rec(s).z(); }
// Area bits of slot s: 1 the ring, 2 the apron, 4 the floor outside.
static int area(int s) { return static_cast<u16>(rec(s).area_bits()) & 0x7FF; }
// Nonzero when slot s is on the floor outside the ring.
static int on_floor(int s) { return (area(s) & 4) != 0; }
// (ljround10) on the ramp or the stage: the ground under him raised (the arena's map: the exe's native_ringstage.cpp), past the aisle's
// mouth -- where the roll-in is the game's whip toward the ring, not a walk all the way down with the man held

#define LJ_RAISED       15.0f
// Nonzero when slot s stands on raised ground (ramp or stage) or well up the aisle.
static int raised(int s) {
    // (r6's lumberjack_stage_raw: RAW's aisle is floor-high all the way to its stage -- the man 1410 up it on ground 0, and the
    //  throw in walked him back from there. Up the aisle past its mouth counts as much as raised ground)
    return ringstage_ground_at(wx(s), wz(s)) > LJ_RAISED || (wz(s) > LJ_RAMP_FOOT + 100.0f && fabs_f(wx(s)) < 400.0f);
}
// (ljround10, 2026-11-24: a lumberjack is never idle when a wrestler is out of the ring in striking distance)
// a lumberjack this near a competitor out there engages him: an attack or a grab -- whatever his job was
#define LJ_ENGAGE       100.0f
// Nonzero when slot s holds a wrestler who is still in the match.
static int present(int s) {
    const nm::view::WrestlerView r = rec(s);
    return static_cast<u16>(r.superstar()) != nm::consts::Slots::kEmptySuperstar &&
           !(static_cast<u16>(r.match_flags()) & nm::consts::WrestlerFlags::SlotMatchFlags::kEliminated);
}
// Current wrestler state of slot s.
static s32 state_of(int s) { return rec(s).state(); }
static float dist2(int a, int b);
// Manhattan (|dx| + |dz|) distance between two slots.
static float dist1(int a, int b) { return fabs_f(wx(a) - wx(b)) + fabs_f(wz(a) - wz(b)); }
// his distance out from the ring, as the apron sees it (the larger of |x|, |z|)
static float ring_d(int s) { float x = fabs_f(wx(s)), z = fabs_f(wz(s)); return x > z ? x : z; }
// Private linear-congruential random number generator.
static u32 rnd(void) { lj_rand = lj_rand * 1103515245u + 12345u; return lj_rand >> 8; }   // (its own: the game's numbers stay the game's)
// Square root by Newton iteration; 0 for non-positive input.
static float sqrt_f(float v) {                      // (Newton's: no library here)
    if (v <= 0.0f) return 0.0f;
    float r = v > 1.0f ? v : 1.0f;
    for (int i = 0; i < 20; i++) r = 0.5f * (r + v / r);
    return r;
}
// D-pad bits (one of eight directions) pointing along (dx, dz): up is +z, right is +x.
static u16 dpad_to(float dx, float dz) {            // (gameplay.c's: the eight ways)
    float ax = fabs_f(dx), az = fabs_f(dz);
    u16 b = 0;
    if (az > ax * 0.414f) b |= dz > 0.0f ? 0x0800 : 0x0400;
    if (ax > az * 0.414f) b |= dx > 0.0f ? 0x0100 : 0x0200;
    return b;
}
static s32 facing_to(float dx, float dz);
// his facing off a way (0..2048)
static s32 off_way(int s, s32 way) { s32 d = ((static_cast<s32>(rec(s).facing()) - way + 2048) & 4095) - 2048; return d < 0 ? -d : d; }
// Facing value 0..4095 for the direction (dx, dz), using a polynomial arctangent.
static s32 facing_to(float dx, float dz) {           // (slots.c's ms_facing: 0..4095 with (sin f, cos f) along (dx, dz))
    float ax = fabs_f(dx), az = fabs_f(dz);
    if (ax < 1e-3f && az < 1e-3f) return 0;
    float t = ax < az ? ax / az : az / ax;
    float a = t * (0.7853982f + 0.2730f * (1.0f - t));
    if (ax > az) a = 1.5707963f - a;
    if (dz < 0) a = 3.1415927f - a;
    if (dx < 0) a = -a;
    return (s32)(a * (4096.0f / 6.2831853f)) & 4095;
}
// the way out of the ring from where he is: (nx, nz) toward the nearest ropes, and how far in from them he is
static float way_out(float x, float z, float* nx, float* nz) {
    if (fabs_f(x) >= fabs_f(z)) { *nx = x >= 0.0f ? 1.0f : -1.0f; *nz = 0.0f; return LJ_ROPES - fabs_f(x); }
    *nx = 0.0f; *nz = z >= 0.0f ? 1.0f : -1.0f; return LJ_ROPES - fabs_f(z);
}
// a straight walk from (x, z) to (tx, tz) that would cross the ring or its apron -- and, from out at the posts' square,
// the ring steps at its corners (from close to the ring, at the apron: the ring and apron only)
// (ljtwitch: the steps are at the corners only -- the whole square out to LJ_STEPS_BOX counted as steps, so a man by the
//  apron in the middle of a side could not be walked to from the posts: the walk went to a corner, and at it the next
//  corner and back -- a roller turning left and right every step at the corner for seconds, the trace's roll-in)
#define LJ_STEPS_CORNER 290.0f            // the ring steps: where both |x| and |z| are past this (and inside LJ_STEPS_BOX) --
                                          //  (ljtwitch2: 250 took in the floor by the apron 50 along from each corner: a roller 60
                                          //  from his man lying there was sent round by the corner, away from him, and back)
#define LJ_STEPS_NEAR   160.0f            // a walk this short is never sent round for the steps (ljtwitch2: walked straight,
                                          //  the man is beside them; blocked, unblocked stands him)
// (ljtwitch2: the ring's box is drawn no further out than the walker himself and the point he walks to, less a little, and
//  never inside the apron's edge -- the box is 325, the apron 310, and a man on the floor hugging the apron stood INSIDE
//  it: from there every walk "crossed the ring", the walk went to a corner, a step out of the box it went straight again,
//  a step in it crossed again -- the D-pad turning between two ways every step or two. The merged build's
//  lumberjack_twitch, match 2: a roller by the apron after his man lying a few steps off, 15 jitter events a second)
#define LJ_BOX_MARGIN   8.0f
// Returns 1 when the straight walk from (x, z) to (tx, tz) would pass through the ring/apron box
// or, for longer walks starting outside the posts' square, the ring steps at the corners.
static int crosses_ring(float x, float z, float tx, float tz) {
    int out = !(fabs_f(x) < LJ_STEPS_BOX && fabs_f(z) < LJ_STEPS_BOX) && fabs_f(tx - x) + fabs_f(tz - z) > LJ_STEPS_NEAR;
    float own = fabs_f(x) > fabs_f(z) ? fabs_f(x) : fabs_f(z), to = fabs_f(tx) > fabs_f(tz) ? fabs_f(tx) : fabs_f(tz);
    float rb = LJ_RING_BOX;
    if (own - LJ_BOX_MARGIN < rb) rb = own - LJ_BOX_MARGIN;
    if (to - LJ_BOX_MARGIN < rb) rb = to - LJ_BOX_MARGIN;
    if (rb < LJ_APRON - 10.0f) rb = LJ_APRON - 10.0f;
    for (int k = 1; k < 8; k++) {
        float u = fabs_f(x + (tx - x) * (float)k / 8.0f), v = fabs_f(z + (tz - z) * (float)k / 8.0f);
        if (u < rb && v < rb) return 1;
        if (out && u < LJ_STEPS_BOX && v < LJ_STEPS_BOX && u > LJ_STEPS_CORNER && v > LJ_STEPS_CORNER) return 1;
    }
    return 0;
}
// the next point of a walk on the floor to (tx, tz): the target itself, or the corner of the square to go round by. A post
// is walked to along the walkway (LJ_CORNER out) and stepped in to from the walkway's point outside it, so a man on his
// way never passes close by another already standing at his post.
// (ljtwitch, 11-23: the twitching was seen most when they stood idle outside the ring. The step in from the
//  walkway's point to the post is 70 long, but a man counted as on it only within 30 of either end: a step or two in from
//  the walkway's point he was sent back out to it, then in again -- the D-pad turned round every step, the walk files
//  switching back and forth, a lumberjack stuck twitching by his post for ten seconds and more (the trace: 236 man-seconds
//  of 1287 in one match, 3460 walk-file switch-backs). Now the whole stretch from the walkway to the post and a little
//  either side of it is the step in: anywhere on it he walks straight to the post.)
#define LJ_LEG_SIDE     45.0f             // the step in to a post: this far either side of the line from the walkway's point,
#define LJ_LEG_IN       40.0f             //  and from this far on the ring's side of the post to as far past the walkway
// Returns 1 when (x, z) is on the short stretch between the walkway and the post at (tx, tz).
static int on_post_leg(float x, float z, float tx, float tz) {
    float ax = fabs_f(tx), az = fabs_f(tz);
    if (ax >= az) {                                       // (a post on a side across x: the step in runs along x)
        if ((x > 0.0f) != (tx > 0.0f) || fabs_f(z - tz) > LJ_LEG_SIDE) return 0;
        return fabs_f(x) > LJ_POST_H - LJ_LEG_IN && fabs_f(x) < LJ_CORNER + LJ_LEG_IN;
    }
    if ((z > 0.0f) != (tz > 0.0f) || fabs_f(x - tx) > LJ_LEG_SIDE) return 0;
    return fabs_f(z) > LJ_POST_H - LJ_LEG_IN && fabs_f(z) < LJ_CORNER + LJ_LEG_IN;
}
// Next waypoint for slot s walking on the floor to (tx, tz): the target, the walkway point
// outside a post, or a walkway corner when the direct line would cross the ring.
static void next_point(int s, float x, float z, float tx, float tz, float* nx, float* nz) {
    *nx = tx; *nz = tz;
    float ax = fabs_f(tx), az = fabs_f(tz);
    Lumberjack* L = &lj[s];
    if (!L->direct && (ax > LJ_POST_H - 1.0f || az > LJ_POST_H - 1.0f) && fabs_f(x - tx) + fabs_f(z - tz) > 30.0f && !on_post_leg(x, z, tx, tz)) {
        float wxp = ax >= az ? (tx > 0.0f ? LJ_CORNER : -LJ_CORNER) : tx, wzp = ax >= az ? tz : (tz > 0.0f ? LJ_CORNER : -LJ_CORNER);
        // (not yet on the step in: to the walkway's point -- round by the corners if need be)
        tx = wxp; tz = wzp; *nx = tx; *nz = tz;
    }
    if (!crosses_ring(x, z, tx, tz)) return;
    float best = 1e9f; int keep = -1;
    for (int k = 0; k < 4; k++) {
        float qx = (k & 1) ? LJ_CORNER : -LJ_CORNER, qz = (k & 2) ? LJ_CORNER : -LJ_CORNER, dq = fabs_f(qx - x) + fabs_f(qz - z);
        if (dq < 40.0f) { L->corner = (u8)(k + 1); continue; }    // (the corner he is at: on to the next -- b5's walkers stood at it)
        // (ljtwitch: nor back to it while still near it -- a step off it, it was the nearest again: the walk turned back to
        //  it, and on, every step)
        if (crosses_ring(x, z, qx, qz)) continue;
        if (L->corner == k + 1 && dq < 160.0f) { keep = k; continue; }
        float d = fabs_f(qx - x) + fabs_f(qz - z) + fabs_f(tx - qx) + fabs_f(tz - qz);
        if (d < best) { best = d; *nx = qx; *nz = qz; }
    }
    if (best >= 1e9f && keep >= 0) { *nx = (keep & 1) ? LJ_CORNER : -LJ_CORNER; *nz = (keep & 2) ? LJ_CORNER : -LJ_CORNER; }   // (no other way)
}
// Teleports slot s to (x, z) on the floor with the given facing, rewriting the trailing
// position history and setting the area to "floor".
static void place(int s, float x, float z, s32 facing) {
    const nm::view::WrestlerView r = rec(s);
    r.x() = x; r.y() = 0.0f; r.z() = z;
    const nm::view::Vec3fView hist(r.addr() + static_cast<u32>(nm::field::Wrestler::body_x));
    for (int i = 0; i < 5; i++) { hist[i].x() = x; hist[i].y() = 0.0f; hist[i].z() = z; }
    r.area_bits() = nm::consts::WrestlerFlags::AreaBits::kBit2;
    r.facing() = facing;
    lj[s].wr |= LJW_PLACE;
}

// ---- the intro (lumberjack5) ---------------------------------------------------------------------------------------
// The competitors' own entrances are the front end's, before the match; the lumberjacks are match slots, there from the
// match's set-up. So before the bell -- the lead-in held -- they walk down the ramp one after another through ONE shot from
// the side of the ramp: each sets off from just above the stretch the shot shows (out of the frame), walks down it by his
// own stick (x 0, the aisle's middle line, toward the ring), and once past its bottom end waits out of sight. The next one
// sets off when the last is LJ_RAMP_GAP down from the start, and a man who closes on the one ahead (men walk at their own
// pace: the moveset's walk) stands a step, so nobody walks into anybody. When the last one is half-way down the shot, the
// camera cuts back to the game's, every lumberjack is at his post, and the bell rings. (lumberjack4 showed them one by one
// at the stage, 17.5 s for twelve: too long, in the b33 play test.)
// The stretch shown: from the ramp's foot (by the ring) up LJ_RAMP_MID -- every arena's ramp runs up the aisle from there
// (z +), its height the arena's map (ringstage_ground_at: RAW's stands at ring height, others at the floor's).
// Z of the middle of the ramp stretch the intro shot shows.
static float ramp_mid_z(void) { return LJ_RAMP_FOOT + LJ_RAMP_MID; }
// Z where each intro walker starts, just above the shot.
static float ramp_top_z(void) { return ramp_mid_z() + LJ_RAMP_HALF + 60.0f; }   // (where each sets off: out of the frame)
// Z past which an intro walker is out of the shot.
static float ramp_end_z(void) { return ramp_mid_z() - LJ_RAMP_HALF - 40.0f; }   // (past it: out of the frame)
// (ljrole) the intro's ANCHOR: one lumberjack waiting out of sight stands, hidden, at the ramp's foot (z LJ_ANCHOR_Z: below
// every walker, 70 below where a walker is hidden, and up the aisle from its mouth, 530); the walker with nobody ahead of
// him has him for his man. A man walking by his stick faces his man: so he faces down the ramp; and the fight-on-stage
// steering (the exe's native_ringstage.cpp, run inside the computer player's step) walks -- and, lined up, RUNS -- a man on
// the ramp whose man is by the ring (r1: the first walkers' man was player 1: they ran down, 1.6 jitter events a second;
// r2: a waiting man up behind the stage -- walked down backwards, facing him); a man up the aisle it leaves alone. So the
// walk is the computer player's own plan (71, the run-in's walk down the aisle), at a walk, facing the ring. (The hide
// point moved 20 up the ramp from round 5's for the anchor's room: still past the shot's bottom edge.)
#define LJ_ANCHOR_Z     540.0f
static int lj_anchor = -1;
// (placed there once. His own man: one already through the shot, parked off the map for good, or -- before anyone is --
//  himself: the stage steering then leaves him standing. r5: his man a lumberjack still to set off, who then walked down the
//  ramp: the hidden anchor walked UP toward him and stood in the walkers' way, a jam of stops and starts, 3 events a second)
static void anchor_put(int a, int c, int n) {
    place(a, 0.0f, LJ_ANCHOR_Z, 2048);
    int t = a;
    for (int o = c; o < n; o++) if (o != a && match_slots_is_extra(o) && present(o) && lj[o].mode == LJ_GONE) t = o;
    rec(a).target_slot() = t;
}
// the shot: from the side (x +), a little toward the ring, above the ramp, looking at the stretch's middle
// Sets the intro camera: eye beside and above the ramp, looking at the middle of the stretch.
static void ramp_camera(void) {
    float zm = ramp_mid_z(), y = ringstage_ground_at(0.0f, zm);
    float cx = qa_lj_cam[0] ? (float)qa_lj_cam[0] : LJ_RAMP_CAM_X, cu = qa_lj_cam[1] ? (float)qa_lj_cam[1] : LJ_RAMP_CAM_UP;
    float ci = qa_lj_cam[2] ? (float)qa_lj_cam[2] : LJ_RAMP_CAM_IN;   // (QA: qa_lj_camx / camy / camin try other places)
    lumberjack_cam[1] = cx;   lumberjack_cam[2] = y + cu; lumberjack_cam[3] = zm - ci;
    lumberjack_cam[4] = 0.0f; lumberjack_cam[5] = y + LJ_RAMP_LOOK_UP; lumberjack_cam[6] = zm + LJ_RAMP_LOOK_IN;
    lumberjack_cam[0] = 1.0f;
    q_cam++;
}
// a lumberjack to his post: there at once, facing the ring, shown, home (the intro's end of him, off camera)
// Puts a lumberjack at his post, shown, facing the ring and marked home.
static void to_post(int s) {
    Lumberjack* L = &lj[s];
    place(s, L->px, L->pz, facing_to(-L->px, -L->pz));
    call_player_show(static_cast<s32>((u32)s), static_cast<s32>(1));
    L->mode = LJ_POST; L->home = 1; L->faced = 1; L->t = 0;
    q_arrived++;
}
// out of sight, each in a place of his own, far behind the stage (before his turn, and after it)
// Hides a lumberjack far behind the stage, each at his own spot.
static void park(int s) {
    place(s, -1500.0f + 100.0f * (float)s, ramp_top_z() + LJ_PARK_Z, 2048);
    call_player_show(static_cast<s32>((u32)s), static_cast<s32>(0));
}
// Prepares the ramp walk-out intro when the match starts in a ring venue: parks every
// lumberjack out of sight, chooses the hidden anchor, and switches the intro on.
static void intro_setup(int c, int n) {
    lj_intro = 0; lj_intro_t = 0; lj_hold_on = 0; lumberjack_cam[0] = 0.0f;
    s32 venue = nm::match_area();
    if (venue < 0 || venue >= nm::consts::Area::kFirstBackstageArea || static_cast<s32>(nm::match_phase_counter()) != static_cast<s32>(nm::consts::MatchPhase::kPreMatchInit)) return;   // (a ring venue, the match not yet under way)
    lj_anchor = -1;
    for (int s = c; s < n; s++) {
        if (!match_slots_is_extra(s) || !present(s)) continue;
        lj[s].mode = LJ_PARKED; lj[s].t = 0; lj[s].iwalk = 0;
        park(s);
        lj_anchor = s;                                               // (the last to be released: the anchor till then)
    }
    if (lj_anchor >= 0) anchor_put(lj_anchor, c, n);                // (hidden, standing at the ramp's foot)
    lj_intro = 1; q_intro_on = 1;
}
// the intro's end: the game's camera back, every one at his post, full spirit at the bell
// Ends the intro: camera released, everyone still walking or parked goes to his post with
// full spirit, each turned to the lumberjack he watches; logs the intro's figures.
static void intro_end(int c, int n) {
    lumberjack_cam[0] = 0.0f;
    for (int s = c; s < n; s++) {
        if (!match_slots_is_extra(s) || !present(s)) continue;
        if (lj[s].mode == LJ_PARKED || lj[s].mode == LJ_INTRO || lj[s].mode == LJ_GONE) to_post(s);
        rec(s).spirit() = 100;
    }
    // (ljtwitch: each one already facing the man he watches, his target that man -- the intro left the walkers' target on
    //  player 1, so at the bell every lumberjack turned 30 degrees one way and at once back: the trace, two steps each)
    // (ljrole: a one-time set-up, as each is put at his post out of sight of the camera -- not a steering: from here on his
    //  computer player's plan (the role's watch) keeps him there, and the game turns him to the man he watches)
    for (int s = c; s < n; s++) {
        if (!match_slots_is_extra(s) || !present(s) || lj[s].mode != LJ_POST) continue;
        int a = lj[s].across;
        if (a == s || a >= n || !match_slots_is_extra(a) || !present(a)) continue;
        const nm::view::WrestlerView r = rec(s);
        r.target_slot() = a;
        r.facing() = facing_to(lj[a].px - lj[s].px, lj[a].pz - lj[s].pz);
    }
    for (int a = c; a < n; a++) {                                    // (the closest two at their posts: QA)
        if (!match_slots_is_extra(a) || !present(a)) continue;
        for (int b = a + 1; b < n; b++) {
            if (!match_slots_is_extra(b) || !present(b)) continue;
            float dx = wx(a) - wx(b), dz = wz(a) - wz(b);
            u32 d = (u32)sqrt_f(dx * dx + dz * dz);
            if (!q_min_d || d < q_min_d) q_min_d = d ? d : 1;
        }
    }
    if (!q_walk_min) q_walk_min = 0xFFFFu;                          // (never two walking at once: nobody near anybody)
    lj_intro = 0; q_intro_done = 1;
    removal_s("lumberjack: the intro done in "); removal_num(lj_intro_t); removal_s(" steps, down the ramp "); removal_num((s32)q_released);
    removal_s(", at their posts "); removal_num((s32)q_arrived); removal_s(", the closest two on the ramp "); removal_num((s32)q_walk_min);
    removal_s(", at their posts "); removal_num((s32)q_min_d); removal_say();
}
// every step of the match loop (slots.c: before its own, which waits for the match proper): the intro, the bell held
// One step of the intro while the match is in its lead-in: holds the bell, runs the ramp
// camera, retires walkers past the shot, keeps walkers apart, releases the next one, and ends
// the intro when all have set off and the last is half-way down.
static void lead_in_body(void) {
    int n = match_slots_count(), c = match_slots_competitors();
    s32 ms = static_cast<s32>(nm::match_phase_counter());
    if (ms == static_cast<s32>(nm::consts::MatchPhase::kPreMatchInit)) return;
    if (ms != static_cast<s32>(nm::consts::MatchPhase::kCountdownAndReveal)) { lj_intro = 0; lumberjack_cam[0] = 0.0f; return; }   // (the match is on: no more intro)
    if (!lj_hold_on && static_cast<s32>(nm::ref<s32>(nm::addr::match_phase_timer)) > 27) return;             // (the game's own first steps of it: 30 and 28 do things)
    lj_hold_on = 1;
    lj_intro_t++; q_intro_steps = (u32)lj_intro_t;
    ramp_camera();
    if (lj_intro_t > LJ_RAMP_MAX) { intro_end(c, n); return; }
    nm::ref<s32>(nm::addr::match_phase_timer) = 27; q_held++;                               // (the bell waits)
    if (lj_intro_t <= LJ_RAMP_FIRST) return;
    // the walkers: past the shot -> out of sight; the newest (the highest up the ramp) found for the next start
    float end = ramp_end_z();
    int left = 0, newest = -1;
    for (int s = c; s < n; s++) {
        if (!match_slots_is_extra(s) || !present(s)) continue;
        Lumberjack* L = &lj[s];
        if (L->mode == LJ_PARKED) left++;
        if (L->mode != LJ_INTRO) continue;
        L->t++;
        // (ljrole: his target is player 1's slot from his release (below) -- a man standing a step faces down the ramp, to the
        //  ring; his walk is his computer player's plan 71, the run-in's walk down the aisle -- lumberjack_role)
        if (wz(s) < end) {
            // (ljround8, QA: the log -- each walker's model size, pace and stops)
            removal_s("lumberjack: the intro walker "); removal_num(s); removal_s(" "); removal_who(static_cast<u16>(rec(s).superstar()));
            removal_s(" model size "); removal_num(nm::ptr<s16>(nm::addr::model_slot_size)[s]); removal_s(", pace x10 "); removal_num(L->t ? (s32)(10.0f * (ramp_top_z() - wz(s)) / (float)L->t) : 0); removal_s(", walking pace x10 "); removal_num(L->iws ? (s32)(10.0f * L->iwd / (float)L->iws) : 0);
            removal_s(", stops "); removal_num(L->istops); removal_say();
            L->mode = LJ_GONE; L->iwalk = 0; park(s); continue;
        }
        if (newest < 0 || L->t < lj[newest].t) newest = s;
    }
    // each walker's gap to the man ahead of him (the nearest walker below him): closer than LJ_RAMP_CLOSE, he stands this
    // step; and the closest two walkers (QA: never into each other)
    for (int s = c; s < n; s++) {
        if (!match_slots_is_extra(s) || !present(s) || lj[s].mode != LJ_INTRO) continue;
        float ahead = 1e9f; int ah = -1;
        for (int o = c; o < n; o++) {
            if (o == s || !match_slots_is_extra(o) || !present(o) || lj[o].mode != LJ_INTRO) continue;
            float dz = wz(s) - wz(o), dx = wx(s) - wx(o), d = sqrt_f(dx * dx + dz * dz);
            if (dz > 0.0f && d < ahead && fabs_f(dx) < LJ_LANE) { ahead = d; ah = o; }   // (ljround8: the man ahead in his own file)
            if (o > s && (!q_walk_min || (u32)d < q_walk_min)) q_walk_min = (u32)d ? (u32)d : 1u;
        }
        // (ljtwitch: on again only once the man ahead is LJ_RAMP_RESUME further off -- with one threshold the walker caught
        //  up, stood a step, walked a step: the trace's intro, a walk and a stand every 8 steps, 61 switch-backs)
        lj[s].iwalk = lj[s].iwalk ? ahead > LJ_RAMP_CLOSE : ahead > LJ_RAMP_CLOSE + LJ_RAMP_RESUME;
        {   // (ljround8, QA: they paused in the aisle, and the CPU behind them had to stop behind them too --
            // a stop: standing again (under 2 a step) once he has walked)
            float z = wz(s);
            if (lj[s].iz - z > 2.0f) { if (!lj[s].iwalked) { lj[s].iwalked = 1; q_iwalkers++; } lj[s].istand = 0; if (lj[s].iz - z < 20.0f) { lj[s].iwd += lj[s].iz - z; lj[s].iws++; } }
            else if (lj[s].iwalked && !lj[s].istand) { lj[s].istand = 1; if (lj[s].istops < 255) lj[s].istops++; q_istops++; if (lj[s].istops > q_istop_max) q_istop_max = lj[s].istops; }
            lj[s].iz = z;
        }
        // (ljrole: his man is the intro's anchor (LJ_ANCHOR_Z) -- set when that changes: a walker faces him, down the ramp,
        //  and the fight-on-stage steering leaves him to his own plan)
        //  (r3: the walker ahead for his man, 90 off, swayed his facing a few units each way with every stride -- 1.5 jitter
        //  events a second; the anchor, far below and standing still, does not)
        {   int want = lj_anchor >= 0 && lj_anchor != s ? lj_anchor : ah >= 0 ? ah : 0;
            if (free_state(state_of(s)) && static_cast<s32>(rec(s).target_slot()) != want) { rec(s).target_slot() = want; lj[s].wr |= LJW_TGT_STEP; } }
    }
    // the next one sets off when the newest is LJ_RAMP_GAP down from the start (or none is walking)
    // (ljround8: they paused in the aisle, and the CPU behind them had to stop behind them too, then they
    //  went on; they should all just walk -- men walk at their own pace (round 7's trace: 6.0 and 6.7 a step; round 8's:
    //  5.2, 5.9, 6.7), so a faster man set off 90 behind a slower one closed on him and stood (LJ_RAMP_CLOSE, then 80 more
    //  before walking on), and the men behind him in turn. The stand-a-step stays only as the guard; the stops are counted.)
    //  (r3: set off biggest first -- the model's size is not the pace (Big Show 5.2 a step, Chyna 6.0, D-Lo Brown 6.7): the
    //  stops stayed. So: two files, LJ_LANE either side of the middle line, the men set off into them in turn -- one after
    //  another down the ramp, LJ_RAMP_GAP apart as before -- and a man sets off only once the man ahead IN HIS FILE is far
    //  enough down that not even the fastest walk could close on him before he is out of the shot: his own pace measured
    //  (5 a step until he has walked 4 steps), the gap needed LJ_RAMP_CLOSE + 10 + (LJ_PACE_MAX - his pace) x his steps
    //  left. A faster man in the other file passes a slower one 72 to the side; nobody stands.)
    int lane = (int)(q_released & 1);
    float lane_x = lane ? LJ_LANE : -LJ_LANE;
    int prev = -1;                                          // (the newest man walking in that file)
    for (int s = c; s < n; s++) {
        if (!match_slots_is_extra(s) || !present(s) || lj[s].mode != LJ_INTRO || fabs_f(wx(s) - lane_x) > LJ_LANE) continue;
        if (prev < 0 || lj[s].t < lj[prev].t) prev = s;
    }
    int file_clear = 1;
    if (prev >= 0) {
        float v = lj[prev].iws >= 4 ? lj[prev].iwd / (float)lj[prev].iws : 5.0f, left_z = wz(prev) - ramp_end_z();
        if (v < 1.0f) v = 1.0f;
        float need = LJ_RAMP_CLOSE + 10.0f + (LJ_PACE_MAX > v ? (LJ_PACE_MAX - v) * (left_z > 0.0f ? left_z : 0.0f) / v : 0.0f);
        file_clear = ramp_top_z() - wz(prev) >= need;
    }
    int next = -1;
    for (int s = c; s < n; s++) {
        if (!match_slots_is_extra(s) || !present(s) || lj[s].mode != LJ_PARKED || (s == lj_anchor && left > 1)) continue;
        next = s; break;
    }
    if (left && next >= 0 && file_clear && (newest < 0 || ramp_top_z() - wz(newest) >= (qa_lj_cam[3] ? (float)qa_lj_cam[3] : LJ_RAMP_GAP))) {
        for (int s = next; s < n; s++) {
            if (!match_slots_is_extra(s) || !present(s) || lj[s].mode != LJ_PARKED) continue;
            if (s == lj_anchor) {                                    // (the anchor sets off: the last one gone takes his place)
                lj_anchor = -1;
                for (int o = c; o < n; o++) if (o != s && match_slots_is_extra(o) && present(o) && lj[o].mode == LJ_GONE) lj_anchor = o;
                if (lj_anchor >= 0) anchor_put(lj_anchor, c, n);
            }
            place(s, lane_x, ramp_top_z(), 2048);                    // (facing down the ramp: -z; ljround8: in his file)
            call_player_show(static_cast<s32>((u32)s), static_cast<s32>(1));
            call_set_state(rec(s).addr(), static_cast<s32>(ST_STANDING)); lj[s].wr |= LJW_STATE;
            rec(s).target_slot() = 0;
            lj[s].mode = LJ_INTRO; lj[s].t = 0; lj[s].iwalk = 1; q_released++;
            newest = s; left--;
            break;
        }
    }
    // all set off, and the last one half-way down the shot: the cut, the posts, the bell
    if (!left && (newest < 0 || wz(newest) < ramp_mid_z())) intro_end(c, n);
}
static void qa_jitter(int c, int n, int intro_t);
// Per-step entry for the lead-in: runs the intro and its jitter measurement while the intro is on.
void lumberjack_lead_in(void) {
    if (!lj_live || !lj_intro) return;
    lead_in_body();
    if (lj_intro) qa_jitter(match_slots_competitors(), match_slots_count(), lj_intro_t);   // (QA: the intro's walk too, ljtwitch)
}

// ---- the match ------------------------------------------------------------------------------------------------------
// Sets up a Lumberjack match: resets all per-slot and QA state, spreads the lumberjacks'
// posts evenly round the ring, chooses who each watches, logs the line-up and starts the intro.
void lumberjack_setup(void) {
    int n = match_slots_count(), c = match_slots_competitors();
    for (int s = 0; s < NM_SLOTS_CAP; s++) {
        lj[s].mode = LJ_POST; lj[s].prey = 0; lj[s].faced = 0; lj[s].t = 0; lj[s].met = 0; lj[s].grip = 0; lj[s].across = (u8)s; lj_engaged[s] = 0; lj[s].said_ai = 0;
        lj[s].px = s < n ? wx(s) : 0.0f; lj[s].pz = s < n ? wz(s) : 0.0f;
        lj_brawl_sta[s] = s < n ? static_cast<s16>(rec(s).stamina()) : 0;
    }
    // the posts: evenly round the square LJ_POST_H out (slots.c's are 360 out: by the corners that is on the ring steps), facing in
    {   int m = 0, i = 0;
        for (int s = c; s < n; s++) if (match_slots_is_extra(s) && present(s)) m++;
        for (int s = c; s < n && m > 0; s++) {
            if (!match_slots_is_extra(s) || !present(s)) continue;
            const float h = LJ_POST_H, u = (8.0f * h) * ((float)i++ + 0.5f) / (float)m;
            float x, z;
            if (u < 2 * h) { x = -h + u; z = -h; } else if (u < 4 * h) { x = h; z = -h + (u - 2 * h); }
            else if (u < 6 * h) { x = h - (u - 4 * h); z = h; } else { x = -h; z = h - (u - 6 * h); }
            lj[s].px = x; lj[s].pz = z;
            place(s, x, z, facing_to(-x, -z));
            rec(s).spirit() = 100;                         // (lumberjack3: full spirit from the start)
        }
    }
    // the man each one watches at his post: the lumberjack whose post is nearest the point across the ring from his own
    // (lumberjack4: the stand-still fix -- the game turns a standing man to his target (+0x08) every step, exactly, and with
    // a competitor there he followed every shuffle of the fight in the ring: b13 measured 0.8 reversed turns a second at
    // each post, the "shaking". The man across stands still, so the watcher does too, facing the ring. With no one across,
    // the nearest competitor, as before.)
    for (int s = c; s < n; s++) {
        if (!match_slots_is_extra(s) || !present(s)) continue;
        int best = -1; float bd = 1e9f;
        for (int o = c; o < n; o++) {
            if (o == s || !match_slots_is_extra(o) || !present(o)) continue;
            float d = fabs_f(lj[o].px + lj[s].px) + fabs_f(lj[o].pz + lj[s].pz);
            if (d < bd) { bd = d; best = o; }
        }
        lj[s].across = (u8)(best >= 0 ? best : s);
    }
    for (int k = 0; k < 4; k++) {
        Competitor* m = &lc[k];
        m->out = m->beat = m->rt = m->rest = m->walk = m->tries_t = 0; m->roller2 = 0xFF; m->was_out = m->roll = m->roller = m->coming = m->esc = m->probe = m->threw = m->hits = m->ready = 0; m->probe_t = 0;
        m->stamina = k < c ? static_cast<s16>(rec(k).stamina()) : 0;
    }
    q_outs = q_thrown = q_sends = q_back = q_engaged = q_ring_steps = q_side = q_probes = q_hits = q_max_out = q_present = 0;
    q_grabbed = q_sent_in = q_rolled_in = q_esc = q_esc_back = q_esc_hits = q_esc_probes = 0;
    q_brawl_rolls = q_brawls = q_brawl_bad = q_brawl_hits = q_rival_pairs = 0;
    q_released = q_arrived = q_min_d = q_intro_steps = q_cam = q_held = q_intro_done = q_intro_on = q_walk_min = 0;
    q_lj_hits = q_lj_undone = q_comp_hits = q_comp_dmg = 0; q_spirit_bell = 0xFF; q_bell_seen = 0;
    q_post_steps = q_post_flips = q_face_rev = q_post_moves = q_post_busy = q_post_taunts = q_post_pushed = 0;
    q_p1_in = q_p1_out = q_p1_after_roll = q_float = q_away = q_tgt_taken = q_p1_human = 0;
    q_thrown = q_throws = q_p1_outs = q_p1_thrown = q_p1_long = 0;
    q_p1_lj_hits = 0; tr_lines = 0; tr_p1_last = 0; q_behind = q_behind_cup = q_turned = q_behind_lost = q_radii = 0; q_behind_cup_game = 0;
    lj_p1_opp_sta = -1;
    for (int i = 0; i < JC_N; i++) for (int e = 0; e < JE_N; e++) q_jit[i][e] = 0;
    for (int s = 0; s < NM_SLOTS_CAP; s++) { lj_jit[s].ok = 0; lj[s].wr = 0; lj[s].last_dpad = 0; lj[s].bt = lj[s].bwait = 0; lj[s].direct = lj[s].corner = lj[s].blocks = lj[s].rnear = lj[s].rside = lj[s].rwait = 0; }
    q_blocked = q_second_walks = 0;
    q_role_steps = q_plans = q_legs = q_chooser = q_vetoed = q_r_steps = q_throw_refused = q_throw_vetoed = 0; lj_role_said = 0;
    for (int k = 0; k < 4; k++) { q_c_hits[k] = q_c_out[k] = q_c_eng[k] = 0; q_c_att[k] = k < c ? static_cast<s32>(rec(k).link_slot()) : -1; q_c_quiet[k] = 100; q_c_rear_in[k] = 0;
                                  for (int i = 0; i < 16; i++) q_c_rd[k][i] = 0.0f; }
    q_hold_throw = q_hold_move = q_rear_grabs = q_rear_in = q_loops = q_rear_esc = q_rear_esc_in = q_rear_turned = 0; q_istops = q_istop_max = q_iwalkers = 0; q_passive_vetoed = 0; q_mv_out = q_mv_apron = q_mv_far = q_mv_rear = 0;
    for (int i = 0; i < EC_N; i++) q_eng_cls[i] = 0;
    q_eng_near_idle = q_eng_man_down = q_eng_man_held = 0;
    for (int i = 0; i < 3; i++) q_out_d[i] = q_hold_d[i] = 0;
    q_strikes = 0; q_mate_way = 0; q_held_blow = 0; q_struck_other = 0; q_engage_reach = q_raised_whips = q_raised_holds = q_idle_steps = q_idle_spells = q_whipped_down = 0; for (int i = 0; i < 3; i++) q_sk[i][0] = q_sk[i][1] = 0; q_steps_last = 0; q_vi_first = q_vi_last = 0xFFFFFFFFu; lj_dec_t = lj_dec_m = 0; q_dec_throw = q_dec_move = 0;
    for (int s = 0; s < NM_SLOTS_CAP; s++) lj[s].idle_run = 0;   // (ljround10, the review of b143c55: the idle-in-reach spell begun afresh each match)
    for (int s = 0; s < NM_SLOTS_CAP; s++) { lj[s].hold_k = lj[s].hdec = lj[s].rear_k = lj[s].rear_in = lj[s].istops = lj[s].istand = lj[s].iwalked = 0; lj[s].isize = 0; lj[s].iz = 0.0f; lj[s].iwd = 0.0f; lj[s].iws = 0; }
    for (int s = 0; s < NM_SLOTS_CAP; s++) { lj[s].seen = 0xFFFF; lj[s].given = -1; lj[s].leg_on = lj[s].outer = 0; lj[s].leg_n = 0; lj[s].leg_t = 0; lj[s].pace = 0.0f; }
    tr_full = 0;
    for (int k = 0; k < 4; k++) lj_float_run[k] = 0;
    for (int s = 0; s < NM_SLOTS_CAP; s++) lj_health[s].ok = 0;
    for (int s = 0; s < NM_SLOTS_CAP; s++) { lj[s].home = 0; lj[s].last_st = 0; lj[s].last_df = 0; lj[s].last_f = 0; lj[s].last_x = lj[s].last_z = 0.0f; }
    lj_rand = 0x6C1E5EEDu; lj_brawl_t = 0;
    lj_away = 0; q_area_n = q_ring_back = 0; q_post0 = q_sends0 = 0xFFFFFFFFu;   // (areaslots: in the ring's world, no area change yet)
    for (int s = c; s < n; s++) if (match_slots_is_extra(s) && present(s)) q_present++;
    for (int a = c; a < n; a++) for (int b = a + 1; b < n; b++)
        if (match_slots_is_extra(a) && match_slots_is_extra(b) && present(a) && present(b) && rivals(a, b)) q_rival_pairs++;
    lj_live = 1;
    removal_s("lumberjack: the match set up: competitors "); removal_num(c); removal_s(", lumberjacks "); removal_num((s32)q_present);
    removal_s(", rival pairs among them "); removal_num((s32)q_rival_pairs); removal_say();
    for (int k = 0; k < c; k++) {                                    // (the log: the competitors' records and movesets -- lumberjack3:
        const nm::view::WrestlerView rk = rec(k);
        const u32 mi = static_cast<P<void>>(rk.match_info()).a;                              //  b6/b7's tornado crashed on an empty record 3)
        removal_s("lumberjack: competitor "); removal_num(k); removal_s(" "); removal_who(static_cast<u16>(rk.superstar()));
        removal_s(", match record "); removal_s(static_cast<u8>(nm::ref<u8>(nm::addr::entrant_match_records + 0x114u * (u32)k + 0xDCu)) ? "built" : "EMPTY");
        removal_s(", walk row "); removal_num((mi >= nm::consts::Memory::kRdramBase && mi < nm::consts::Memory::kRdramWatchEnd) ? (s32)static_cast<u8>(nm::view::MatchInfoView(mi).walk_row()) : -1); removal_say();
    }
    for (int s = c; s < n; s++) {                                    // (the log: each one's rivals, the game's data)
        if (!match_slots_is_extra(s) || !present(s)) continue;
        const nm::view::WrestlerView rs = rec(s);
        removal_s("lumberjack: slot "); removal_num(s); removal_s(" "); removal_who(static_cast<u16>(rs.superstar()));
        if (qa_lj_trace) { removal_s(", +0x80 "); removal_num(rs.flags_80()); removal_s(" +0xF6 "); removal_num(rs.state_bits_f6()); removal_s(" +0xE9 "); removal_num(rs.control_flags()); removal_s(" +0xF1 "); removal_num(rs.run_in_bits()); }
        removal_s(", rivals");
        for (int k = 0; k < 3; k++) { u32 t = tie(s, k); removal_s(" "); if (t) removal_who(t); else removal_s("-"); }
        removal_say();
    }
    intro_setup(c, n);
}
static void jit_say(void);
// Match end: writes the QA summary lines to the log and switches the Lumberjack engine off.
void lumberjack_after(void) {
    if (lj_live) {                                   // (the log: the hits among lumberjacks, put back; the competitors' on them)
        removal_s("lumberjack: the match over: lumberjack-on-lumberjack hits "); removal_num((s32)q_lj_hits); removal_s(" (damage put back "); removal_num((s32)q_lj_undone);
        removal_s("), the competitors' hits on lumberjacks "); removal_num((s32)q_comp_hits); removal_s(" (hurt "); removal_num((s32)q_comp_dmg); removal_s(")"); removal_say();
        removal_s("lumberjack: at the posts: lumberjack-seconds "); removal_num((s32)(q_post_steps / 30u)); removal_s(", steps not standing "); removal_num((s32)q_post_busy);
        removal_s(", taunts "); removal_num((s32)q_post_taunts); removal_s(", moves "); removal_num((s32)q_post_moves); removal_s(" (pushed by a man beside him "); removal_num((s32)q_post_pushed); removal_s(")"); removal_s(", state changes "); removal_num((s32)q_post_flips);
        removal_s(", reversed turns "); removal_num((s32)q_face_rev); removal_s("; player 1's hits on lumberjacks "); removal_num((s32)q_p1_lj_hits); removal_s(" (radii computed "); removal_num((s32)q_radii); removal_s(")");
        removal_s("; roll-in holds from behind "); removal_num((s32)q_behind); removal_s(", turned to the front "); removal_num((s32)q_turned); removal_s(", ended "); removal_num((s32)q_behind_lost); removal_s(", C-up from behind with the throw decided "); removal_num((s32)q_behind_cup); removal_s(" (the game's own moves' "); removal_num((s32)q_behind_cup_game); removal_s(")"); removal_say();
        jit_say();                                   // (ljtwitch: the jitter measure, every phase)
        {   // (ljround8: the aggression measure -- per competitor, the lumberjacks' hits on him out there, his time out, the
            //  lumberjack-time on him; the holds' throw / grapple-move decisions; holds from behind, on a man heading in, loops;
            //  the intro's stops)
            int c = match_slots_competitors(); if (c > 4) c = 4;
            for (int k = 0; k < c; k++) {
                removal_s("lumberjack: aggression -- competitor "); removal_num(k); removal_s(human(k) ? " (a controller's)" : " (the computer's)");
                removal_s(": lumberjacks' hits on him outside "); removal_num((s32)q_c_hits[k]); removal_s(", his time out (s) "); removal_num((s32)(q_c_out[k] / 30u));
                removal_s(", lumberjack-seconds on him "); removal_num((s32)(q_c_eng[k] / 30u));
                removal_s(", hits a minute out x10 "); removal_num(q_c_out[k] ? (s32)(q_c_hits[k] * 18000u / q_c_out[k]) : 0);
                removal_s(", hits a lumberjack-minute x10 "); removal_num(q_c_eng[k] ? (s32)(q_c_hits[k] * 18000u / q_c_eng[k]) : 0); removal_say();
            }
            {   u32 all = 0; for (int i = 0; i < EC_N; i++) all += q_eng_cls[i];
                removal_s("lumberjack: on a man (lumberjack-steps "); removal_num((s32)all); removal_s("), per 1000:");
                for (int i = 0; i < EC_N; i++) { removal_s(" "); removal_s(ec_name[i]); removal_s(" "); removal_num(all ? (s32)(q_eng_cls[i] * 1000u / all) : 0); removal_s(","); }
                removal_s(" on his feet within 85 with no attack under way "); removal_num(all ? (s32)(q_eng_near_idle * 1000u / all) : 0);
                removal_s("; the man held "); removal_num(all ? (s32)(q_eng_man_held * 1000u / all) : 0); removal_s(", down / in a move / hit "); removal_num(all ? (s32)(q_eng_man_down * 1000u / all) : 0);
                removal_say();
                removal_s("lumberjack: on a man (continued)");
                removal_s("; the men out (s) by how far out: under 370 "); removal_num((s32)(q_out_d[0] / 30u)); removal_s(", 370-430 "); removal_num((s32)(q_out_d[1] / 30u)); removal_s(", 430+ "); removal_num((s32)(q_out_d[2] / 30u));
                removal_s("; idle in reach (spells / s) "); removal_num((s32)q_idle_spells); removal_s(" / "); removal_num((s32)(q_idle_steps / 30u));
                removal_s(", whips on the ramp / stage "); removal_num((s32)q_raised_whips); removal_s(", put on a man in reach "); removal_num((s32)q_engage_reach);
                removal_say(); removal_s("lumberjack: on a man (continued 2)");
                removal_s("; strikes begun on him "); removal_num((s32)q_strikes); removal_s(", attacks put off for a mate in the way "); removal_num((s32)q_mate_way); removal_s(" / for the man reeling or in a move "); removal_num((s32)q_held_blow);
                removal_s(" (landed / of: the man up "); removal_num((s32)q_sk[0][1]); removal_s("/"); removal_num((s32)(q_sk[0][0] + q_sk[0][1]));
                removal_s(", down "); removal_num((s32)q_sk[1][1]); removal_s("/"); removal_num((s32)(q_sk[1][0] + q_sk[1][1]));
                removal_s(", else "); removal_num((s32)q_sk[2][1]); removal_s("/"); removal_num((s32)(q_sk[2][0] + q_sk[2][1])); removal_s(")");
                removal_s("; the match's steps "); removal_num((s32)q_steps_last); removal_s(" over the game's frames "); removal_num((s32)(q_vi_last - q_vi_first));
                removal_s("; holds begun there "); removal_num((s32)q_hold_d[0]); removal_s(" / "); removal_num((s32)q_hold_d[1]); removal_s(" / "); removal_num((s32)q_hold_d[2]);
                removal_say();
            }
            removal_s("lumberjack: holds of a competitor from the front -- the throw in "); removal_num((s32)q_hold_throw); removal_s(", a grapple move "); removal_num((s32)q_hold_move);
            removal_s(" (decisions, front or behind: the throw "); removal_num((s32)q_dec_throw); removal_s(" / a move "); removal_num((s32)q_dec_move); removal_s(")");
            removal_s("; from behind "); removal_num((s32)q_rear_grabs); removal_s(", on a man heading back in "); removal_num((s32)q_rear_in); removal_s(", turned to face by R "); removal_num((s32)q_rear_turned);
            removal_s(", got out of "); removal_num((s32)q_rear_esc); removal_s(" (heading in "); removal_num((s32)q_rear_esc_in); removal_s("), escape loops "); removal_num((s32)q_loops);
            removal_s("; the intro's stops "); removal_num((s32)q_istops); removal_s(" (most by one "); removal_num((s32)q_istop_max); removal_s(", walkers "); removal_num((s32)q_iwalkers); removal_s(")");
            removal_s("; the game's passive choices made attacks "); removal_num((s32)q_passive_vetoed); removal_say();
        }
    }
    if (lj_live && q_area_n) {                       // (areaslots: the match's area changes)
        removal_s("lumberjack: the match over: area changes "); removal_num((s32)q_area_n); removal_s(", back to the ring's world "); removal_num((s32)q_ring_back);
        removal_s(", since the first: lumberjack-seconds at the posts "); removal_num(q_post0 != 0xFFFFFFFFu ? (s32)((q_post_steps - q_post0) / 30u) : -1);
        removal_s(", roll-ins started "); removal_num(q_sends0 != 0xFFFFFFFFu ? (s32)(q_sends - q_sends0) : -1); removal_say();
    }
    lj_live = 0; lj_intro = 0; lj_away = 0; lumberjack_cam[0] = 0.0f;
}

// ---- an area change (areaslots, 2026-11-27) -------------------------------------------------------------------------
// The fight has gone through a door (slots.c ms_area_change: the game's area change keeps the match's slots). The game
// takes every man present to the new area's arrival spot -- the lumberjacks too, all standing there in a heap -- and
// stops whatever each was doing. A lumberjack's job is the ring's (his post round it, the man out of it, the throw back
// in), and only a ring's world has a ring:
//   - away from it (backstage): the lumberjacks stay at ringside -- each waits out of sight, as before his turn in the
//     intro (park: hidden, his computer player's wait), and none is in the brawl back there. A computer-played competitor
//     whose man is a lumberjack gets his opponent back (as in the ring: lumberjack_step), every step while away.
//   - back in a ring's world: each is at his post again at once, off camera (as the intro's end puts them: shown, facing
//     the ring, home, watching the man across), and the job goes on -- the men come back on the stage by the door, out of
//     the ring, and the lumberjacks go for them as for any man out there.
// Either way what the competitors were going through out there is over (the roll-in, the beating, the escape): each
// begins afresh. Nothing of a controller's man is written. A lumberjack the game has on the door's walk (190: he went
// through, or was the one shoved with him) is stood up first.
static int opponent_of(int k, int c); static void health_keep(int s);
// Handles a change of match area. Resets every competitor's out-of-ring bookkeeping; with
// ring != 0 the lumberjacks return to their posts, otherwise they are parked out of sight.
void lumberjack_area_change(int ring) {
    if (!lj_live) return;
    int n = match_slots_count(), c = match_slots_competitors();
    lj_intro = 0; lumberjack_cam[0] = 0.0f;
    q_area_n++;
    for (int k = 0; k < 4; k++) {
        Competitor* m = &lc[k];
        m->out = m->beat = m->rt = m->rest = m->walk = m->tries_t = 0; m->roller2 = 0xFF;
        m->was_out = m->roll = m->roller = m->coming = m->esc = m->probe = m->threw = m->said = m->hits = m->ready = m->behind = 0; m->probe_t = 0;
        m->sside = m->smid = m->tdec = 0;
        m->stamina = k < c ? static_cast<s16>(rec(k).stamina()) : 0;
    }
    for (int s = c; s < n; s++) {
        if (!match_slots_is_extra(s) || !present(s)) continue;
        Lumberjack* L = &lj[s];
        if (state_of(s) == ST_DOOR_WALK) { call_set_state(rec(s).addr(), static_cast<s32>(ST_STANDING)); L->wr |= LJW_STATE; }
        L->prey = 0; L->t = 0; L->met = 0; L->grip = 0; L->leg_on = 0; L->bwait = 0; L->seen = 0xFFFF; L->given = -1;
        L->direct = L->corner = L->blocks = 0; lj_engaged[s] = 0;
        if (ring) {
            place(s, L->px, L->pz, facing_to(-L->px, -L->pz));
            call_player_show(static_cast<s32>((u32)s), static_cast<s32>(1));
            L->mode = LJ_POST; L->home = 1; L->faced = 1;
        } else {
            L->mode = LJ_PARKED; L->home = 0; L->faced = 0;
            park(s);
        }
    }
    if (ring) {                                      // (each one facing the man he watches, his target that man: intro_end's)
        for (int s = c; s < n; s++) {
            if (!match_slots_is_extra(s) || !present(s) || lj[s].mode != LJ_POST) continue;
            int a = lj[s].across;
            if (a == s || a >= n || !match_slots_is_extra(a) || !present(a)) continue;
            rec(s).target_slot() = a;
            rec(s).facing() = facing_to(lj[a].px - lj[s].px, lj[a].pz - lj[s].pz);
        }
        q_ring_back++;
        if (q_post0 == 0xFFFFFFFFu) { q_post0 = q_post_steps; q_sends0 = q_sends; }
    }
    lj_away = !ring;
    removal_s("lumberjack: the area changed -- "); removal_s(ring ? "back in a ring's world: the lumberjacks at their posts again" : "away from the ring: the lumberjacks wait at ringside, out of sight");
    removal_s(" (area changes "); removal_num((s32)q_area_n); removal_s(")"); removal_say();
}
// every step while the match is away from the ring's world: the lumberjacks wait (their computer players' wait, lumberjack_role);
// a computer-played competitor's man a lumberjack -- the game makes whoever hit him his man -- is his opponent again
// Step while the match is away from the ring: a CPU competitor whose target became a
// lumberjack gets an opponent back, and lumberjack health snapshots are refreshed.
static void away_step(int c, int n) {
    for (int k = 0; k < c && k < 4; k++) {
        if (!present(k) || human(k) || !free_state(state_of(k))) continue;
        const s32 tg = rec(k).target_slot();
        if (match_slots_is_extra(tg)) { rec(k).target_slot() = opponent_of(k, c); lj[k].wr |= LJW_COMP_TGT; }
    }
    for (int s = c; s < n; s++) if (match_slots_is_extra(s) && present(s)) health_keep(s);
}

// ---- no damage among lumberjacks (lumberjack3, decided 2026-11-21) --------------------------------------------------
// A lumberjack's move on another lumberjack -- a brawl, or two of them in the swarm round a man -- plays as the game plays
// it (the move, the bump, the sell), but it does him no damage. The game's damage step (apply_move_damage, func_80112074)
// takes the attacker from the man hit's own target (its callers pass his step's target record). So after each step: a
// lumberjack whose damage went up with another lumberjack the nearest man to him, and no competitor close (120), gets back
// what he had -- stamina and its cap, the five body parts, the hurt walk's part, his time down, his spirit; a competitor's
// hit stands. (lumberjack4: by the nearest man, not his target -- at his post a lumberjack's target is now the lumberjack
// across the ring, and a competitor's punch there must still hurt. A hook on apply_move_damage itself never ran: the
// converted move states call it directly, and it has no compiled hook place -- b10's brawls, 0 calls seen.)
// the strike states: find_strike_target's callers (lifted.cpp: the strikes' hit test)
// Nonzero for the wrestler states that are strikes.
static int striking(s32 st) {                   // (the strike states: find_strike_target's callers)
    return st == 7 || st == 8 || st == 26 || (st >= 31 && st <= 44) || st == 97 || st == 98 || st == 191 || st == 203;
}
// Snapshots a lumberjack's stamina, spirit, body-part health and last striker for the next step's check.
static void health_keep(int s) {
    LjHealth* h = &lj_health[s]; const nm::view::WrestlerView r = rec(s);
    h->sta = r.stamina(); h->max = r.stamina_max(); h->spirit = r.spirit();
    h->punished = r.punishment_count(); h->hurt = r.hurt_part(); h->att = r.link_slot();
    const P<u32> body = nm::ptr<u32>(r.addr() + static_cast<u32>(nm::field::Wrestler::body_part_health));
    for (s32 i = 0; i < 5; i++) h->body[i] = body[i];
    h->ok = 1;
}
// If a lumberjack lost health since the snapshot, works out who hit him. Damage from another
// lumberjack is undone; damage from a competitor stands and is counted.
static void health_check(int s, int c) {
    LjHealth* h = &lj_health[s]; const nm::view::WrestlerView r = rec(s);
    if (!h->ok) return;
    int hurt = static_cast<s16>(r.stamina()) < h->sta || static_cast<s16>(r.stamina_max()) < h->max;
    const P<u32> body = nm::ptr<u32>(r.addr() + static_cast<u32>(nm::field::Wrestler::body_part_health));
    for (s32 i = 0; i < 5; i++) { union { u32 u; float f; } a, b; a.u = body[i]; b.u = h->body[i]; if (a.f < b.f) hurt = 1; }
    if (!hurt) return;
    int by = -1, n = match_slots_count(); float bd = 1e9f, comp = 1e9f;
    for (int o = 0; o < n; o++) {
        if (o == s || !present(o)) continue;
        float d = dist1(o, s);
        if (d < bd) { bd = d; by = o; }
        if (o < c && d < comp) comp = d;
    }
    // who did it (lumberjack5): a strike that landed this step names its striker in the man's +0x00 (apply_strike_to_target);
    // a move's other man is his target (set_pair_states); else the nearest man. (lumberjack3/4 took the nearest man alone:
    // in a crowd of lumberjacks round the player one of them was often nearer, and the player's own hit was put back.)
    const s32 att = r.link_slot(), tg = r.target_slot();
    int who = by;
    if (att != h->att && att >= 0 && att < n) who = att;
    else if (tg >= 0 && tg < n && tg != s && present(tg) && dist1(tg, s) < 200.0f) who = tg;
    int lumberjack = who >= c && match_slots_is_extra(who);
    if ((qa_lj_trace & 2) && present(0) && dist1(0, s) < 200.0f) {
        removal_s("ljhurt t "); removal_num(match_slots_steps()); removal_s(" lj "); removal_num(s); removal_s(" by "); removal_num(who);
        removal_s(" (struck by "); removal_num(att); removal_s(", his target "); removal_num(tg); removal_s(", nearest "); removal_num(by); removal_s(" at "); removal_num((s32)bd);
        removal_s(") p1 st "); removal_num(state_of(0)); removal_s(" at "); removal_num((s32)dist1(0, s));
        removal_s(lumberjack ? " -> PUT BACK" : " -> kept"); removal_say();
    }
    if (lumberjack) {
        q_lj_hits++; q_lj_undone++;
        r.stamina() = h->sta; r.stamina_max() = h->max; r.spirit() = h->spirit;
        r.punishment_count() = h->punished; r.hurt_part() = h->hurt;
        for (s32 i = 0; i < 5; i++) body[i] = h->body[i];
    } else if (who >= 0 && who < c) {
        q_comp_hits++; q_comp_dmg++;
        if (who == 0 && human(0)) q_p1_lj_hits++;             // (QA: player 1's own hits on a lumberjack, kept)
    }
}

// the nearest lumberjack free to go (at or on the way to his post, on the floor) to competitor k; -1 none
// Nearest lumberjack at (or heading to) his post on the floor, by distance to competitor k; -1 if none.
static int nearest_free(int k, int c, int n) {
    int best = -1; float bd = 1e9f;
    for (int s = c; s < n; s++) {
        if (!match_slots_is_extra(s) || !present(s) || lj[s].mode != LJ_POST || !on_floor(s)) continue;
        float d = dist1(s, k);
        if (d < bd) { bd = d; best = s; }
    }
    return best;
}
// The rollers for competitor k (LJ_ROLLERS): the nearest lumberjacks on the floor who are free, on him already (the swarm),
// or his rollers already -- so an attempt that failed is followed at once by the next with the men who are there, not by
// men called from their posts (b30: every retry released the roller and picked one walking back to his post, 400-800 off,
// and no approach was ever finished). Those no longer picked go back to their posts. Returns the roller, -1 none.
// Chooses the lumberjack(s) who will grab competitor k from those free or already on him,
// releases any previous roller no longer chosen, and returns the first roller (-1 if none).
static int pick_rollers(int k, int c, int n) {
    Competitor* m = &lc[k];
    int a = -1, b = -1; float da = 1e9f, db = 1e9f;
    for (int t = c; t < n; t++) {
        if (!match_slots_is_extra(t) || !present(t) || !on_floor(t)) continue;
        int ok = lj[t].mode == LJ_POST || ((lj[t].mode == LJ_SWARM || lj[t].mode == LJ_ROLL) && lj[t].prey == k);
        if (!ok) continue;
        float d = dist1(t, k);
        if (d < da) { b = a; db = da; a = t; da = d; } else if (d < db) { b = t; db = d; }
    }
    for (int t = c; t < n; t++)                       // (the rollers no longer picked: back to their posts)
        if (lj[t].mode == LJ_ROLL && lj[t].prey == k && t != a && t != b) lj[t].mode = LJ_POST;
    if (LJ_ROLLERS < 2) b = -1;
    if (a >= 0) { lj[a].mode = LJ_ROLL; lj[a].prey = (u8)k; if (!lj_engaged[a]) { lj_engaged[a] = 1; q_engaged++; } }
    if (b >= 0) { lj[b].mode = LJ_ROLL; lj[b].prey = (u8)k; if (!lj_engaged[b]) { lj_engaged[b] = 1; q_engaged++; } }
    m->roller = (u8)(a >= 0 ? a : 0); m->roller2 = (u8)(b >= 0 ? b : 0xFF);
    return a;
}
// a competitor on his way back in by himself: climbing in, sliding in, on the apron, or walking / running at it close to it,
// facing in -- the lumberjacks never stop that (real lumberjacks put a man back in; they never keep him out)
// Nonzero when competitor k is getting back into the ring by himself (climbing or sliding in,
// on the apron, or moving toward it close by and facing in).
static int escaping(int k) {
    s32 st = state_of(k);
    if (st == ST_CLIMB_IN || st == ST_SLIDE_IN || st == ST_WALK_IN || (area(k) & 2)) return 1;
    // (on his way, walking or running: standing still by the apron is not -- b22: the player stood there facing in and the
    //  lumberjacks let him be 20 s)
    if (st != ST_WALKING && st != ST_RUNNING) return 0;
    float x = wx(k), z = wz(k), edge = (fabs_f(x) > fabs_f(z) ? fabs_f(x) : fabs_f(z)) - LJ_APRON;
    if (edge > 45.0f) return 0;
    const s32 f = rec(k).facing(), in = facing_to(-x, -z), d = (f - in) & 4095;
    return d < 600 || d > 4096 - 600;
}
// Opponent for competitor k: the nearest present competitor (not a team-mate in a four-man match).
static int opponent_of(int k, int c) {          // in the ring: his man is a competitor (the nearest of the other side)
    int best = k ^ 1; float bd = 1e9f;
    for (int j = 0; j < c; j++) {
        if (j == k || !present(j)) continue;
        if (c == 4 && static_cast<s32>(rec(j).partner_slot_c()) == static_cast<s32>(rec(k).partner_slot_c())) continue;
        float d = dist1(j, k);
        if (d < bd) { bd = d; best = j; }
    }
    return best;
}
// the man a lumberjack's target (+0x08) is to be: a swarming or rolling lumberjack's is his man, a brawling one's his
// rival; at his post (or on the way back to it) the lumberjack across the ring (lumberjack4: he stands still, so the
// watcher does -- the game turns a standing man to his target every step), or with nobody across the nearest competitor
// (ljtwitch: the man watched must stand still -- at his post. The game turns a standing man to his target every step, so a
//  watcher followed every step of his man across the ring once that one left his post: the trace's posts, 3432 turns
//  reversed, all but 33 of them while the man watched was off his post. When he leaves it the watcher takes another
//  lumberjack who is at his post, the nearest to the point across the ring, and keeps him while he stays there.)
// Nonzero when slot o is a lumberjack standing still at his own post.
static int still_at_post(int o) {
    return o < match_slots_count() && match_slots_is_extra(o) && present(o) && lj[o].mode == LJ_POST && lj[o].home && state_of(o) == ST_STANDING;
}
// A computer-played competitor sent back in: to the middle stretch of the side he is nearest (out past the ring steps
// while he goes along it), then into it with C-up held -- the game's own climb in from the floor (111: onto the apron,
// on over the ropes with C-up held), the way the QA escape probe has climbed in since round 2. Only his computer
// player's buttons (lumberjack_cpu runs for no man a controller drives); once he is in, nothing more.
// (lumberjack4: rounds 2-3 put him in the game's walk to the ring (126) and at its climb switched him to the slide under
//  the bottom rope (155): the slide takes its way in from the wall record he touches (+0x348), mid-climb not the one in
//  front of him, and in b13's triple threat it carried Triple H along the apron at ring height and he walked off it at
//  that height, floating -- the reported opponent off the ring while staying at ring level)
// Writes the AI buttons that walk a CPU competitor back into the ring: along the nearest side
// to its middle, in to the apron, then the climb with C-up held.
static void send_in(int k, nm::view::AiRecordView ai) {
    Competitor* m = &lc[k];
    float x = wx(k), z = wz(k), ax = fabs_f(x), az = fabs_f(z);
    // (ljtwitch: his side kept once chosen, while he is no more than 40 the other side's way -- by a corner, |x| and |z|
    //  about equal, it was picked afresh each step; and the side's middle stretch entered within LJ_SIDE_ALONG and left only
    //  40 past it -- b-t4's trace: the opponent turned between up and left every step or two at x 180, the stretch's edge)
    if (!m->sside || (m->sside == 1 && ax > az + 40.0f) || (m->sside == 2 && az > ax + 40.0f)) { m->sside = ax < az ? 1 : 2; m->smid = 0; }
    int along_x = m->sside == 1;                         // (his side: x along it on the near / far sides, z on the others)
    float across = along_x ? az : ax, along = along_x ? x : z, sg = (along_x ? z : x) >= 0.0f ? 1.0f : -1.0f;
    u16 in = along_x ? (sg > 0.0f ? 0x0400 : 0x0800) : (sg > 0.0f ? 0x0200 : 0x0100);   // (the D-pad into the ring)
    u16 held = 0, pressed = 0;
    if (fabs_f(along) <= LJ_SIDE_ALONG) m->smid = 1; else if (fabs_f(along) > LJ_SIDE_ALONG + 40.0f) m->smid = 0;
    if ((area(k) & 4) && !m->smid) {
        // along the side to its middle stretch, kept out past the steps (420) on the way
        float t_al = along > 0.0f ? LJ_SIDE_ALONG - 20.0f : -(LJ_SIDE_ALONG - 20.0f), t_ac = sg * (across > 420.0f ? across : 420.0f);
        float tx = along_x ? t_al : t_ac, tz = along_x ? t_ac : t_al;
        held = dpad_to(tx - x, tz - z);
    } else if ((area(k) & 4) && across > LJ_APRON + 40.0f) {
        held = in;                                        // (in to the apron)
    } else if (!(area(k) & 6)) {
        // (ljtwitch: neither the floor by the ring nor the apron -- out past the barricade, in the aisle: toward the ring,
        //  no C-up. It used to take this for "at the apron" and climb with C-up wherever he was: lumberjack_p1's one float
        //  in ~29 runs began a climb (111) at z -509, far past the apron -- by its place, this is the likely way in)
        held = dpad_to(-x, -z);
    } else {
        held = (u16)(in | B_CUP);                         // (at the apron, on it: in, C-up held -- the climb, over the ropes)
        pressed = (match_slots_steps() & 7) == 0 ? B_CUP : 0;
    }
    ai.buttons_held() = held;
    ai.buttons_pressed() = pressed;
}
// QA (lumberjack4), each step of the match: player 1's hits on his opponent -- in the ring, outside, in the ring after a
// roll-in, in the ring after the lumberjacks had him outside -- and any competitor at ring height off the ring (more than
// half a second running: the reported floating man) or out of the arena
// QA per step: counts player 1's hits on his opponent by location and detects a competitor
// hovering at ring height outside the ring or leaving the arena.
static void qa_watch(int c) {
    if (human(0)) q_p1_human = 1;
    if (c >= 2 && present(0)) {
        int o = opponent_of(0, c);
        s16 v = rec(o).stamina();
        if (lj_p1_opp_sta >= 0 && v < lj_p1_opp_sta && present(o)) {
            int by = -1; float bd = 1e9f;                // (the hit was his: he is the nearest man to the opponent, close)
            for (int s = 0; s < match_slots_count(); s++) { if (s == o || !present(s)) continue; float d = dist1(s, o); if (d < bd) { bd = d; by = s; } }
            // (his hit: he is the nearest man to the opponent, or close to him and striking or in a move with him -- in a crowd
            //  of lumberjacks outside one of them is often the nearer: b18 counted no hit outside)
            s32 p1st = state_of(0);
            int attacking = p1st == 34 || p1st == 35 || p1st == 36 || p1st == 81 || p1st == 85 || p1st == 89 || p1st == 97 || p1st == 98 || p1st == 160;
            if ((by == 0 && bd < 130.0f) || (attacking && dist1(0, o) < 130.0f)) {
                if ((area(0) & 1) && (area(o) & 1)) {
                    q_p1_in++;
                    if (q_rolled_in) q_p1_after_roll++;
                } else if (on_floor(0) && on_floor(o)) q_p1_out++;
            }
        }
        lj_p1_opp_sta = v;
    }
    for (int k = 0; k < c && k < 4; k++) {
        if (!present(k)) { lj_float_run[k] = 0; continue; }
        // (ljround10, decided 2026-11-25: both must be out -- a float step needs BOTH his recorded place (+0xFC / +0x104, the
        //  record's height +0x100 at ring height above the ground there: the old test) AND his drawn body point (+0x120 / +0x128,
        //  the middle of his model's bones, which the game's own wall and reach tests use) off the ring in the same band, the
        //  ground looked up at the body's x / z; the height stays the record's. The tornado partner's record went 360 out over
        //  the ropes while his drawn body stayed at the downed man in the ring (r30's frames): not a float. A man thrown or
        //  diving over the ropes has his body out while his record is still in: not a float either)
        float y = rec(k).y();
        float x = fabs_f(wx(k)), z = wz(k), az = fabs_f(z);
        float edge = x > az ? x : az, side = x > az ? az : x;
        // (above the ground there -- the arena's map: RAW's ramp in the aisle stands at ring height, and a man on it is not
        //  floating: b24's "float" was The Rock on the ramp at (-59, 90, 548))
        float ground = ringstage_ground_at(wx(k), z);
        float bxs = rec(k).body_x(), bz = rec(k).body_z(), bx = fabs_f(bxs), abz = fabs_f(bz);
        float bedge = bx > abz ? bx : abz, bside = bx > abz ? abz : bx, bground = ringstage_ground_at(bxs, bz);
        int rec_out = edge > 345.0f && edge < 700.0f && side < 250.0f && y > ground + 40.0f;
        int body_out = bedge > 345.0f && bedge < 700.0f && bside < 250.0f && y > bground + 40.0f;
        if (rec_out && body_out) {
            if (lj_float_run[k] < 255) lj_float_run[k]++;
            if (lj_float_run[k] == 15) q_float += 15; else if (lj_float_run[k] > 15) q_float++;
            if ((lj_float_run[k] == 1 || lj_float_run[k] == 15) && q_float < 200u) {   // (ljround10, QA: the float's man -- his state, file,
                //  his computer player's plan and buttons as it chose them and as they went out, his target; the tornado tag's partner
                //  running past the ropes, r20 / r21)
                Lumberjack* F = &lj[k];
                removal_s("lumberjack: FLOAT step "); removal_num(lj_float_run[k]); removal_s(" competitor "); removal_num(k);
                removal_s(" state "); removal_num(state_of(k)); removal_s(" was "); removal_num(rec(k).prev_state()); removal_s(" file "); removal_num(rec(k).anim_file());
                removal_s(" frame "); removal_num(rec(k).anim_frame()); removal_s(" at "); removal_num((s32)wx(k)); removal_s(", "); removal_num((s32)y); removal_s(", "); removal_num((s32)z);
                removal_s(" place "); removal_num(static_cast<u16>(rec(k).area_bits())); removal_s(" human "); removal_num(human(k));
                removal_s(" plan "); removal_num(F->ai_plan); removal_s(" buttons "); removal_num(F->ai_h); removal_s(" / "); removal_num(F->ai_p);
                removal_s(" -> "); removal_num(F->our_h); removal_s(" / "); removal_num(F->our_p); removal_s(" cpu step "); removal_num((s32)F->cpu_t);
                removal_s(" now "); removal_num(match_slots_steps()); removal_s(" roll "); removal_num(lc[k].roll); removal_s(" probe "); removal_num(lc[k].probe);
                removal_s(" target "); removal_num(rec(k).target_slot());
                {   // (who is near him: the nearest other man, how far, his state)
                    int nb = -1; float nd = 1e9f;
                    for (int o = 0; o < match_slots_count(); o++) { if (o == k || !present(o)) continue; float d = dist1(o, k); if (d < nd) { nd = d; nb = o; } }
                    if (nb >= 0) { removal_s(" nearest "); removal_num(nb); removal_s(" at "); removal_num((s32)nd); removal_s(" state "); removal_num(state_of(nb)); removal_s(" ("); removal_num((s32)wx(nb)); removal_s(", "); removal_num((s32)wz(nb)); removal_s(")"); }
                }
                removal_say();
            }
        } else lj_float_run[k] = 0;
        if (fabs_f(wx(k)) > 1100.0f || wz(k) < -1100.0f || wz(k) > 3300.0f) q_away++;   // (out of the arena: his record's place, as before)
    }
}
// QA (lumberjack5, qa_lj_trace): the game's log, to see what moves at the posts and where player 1's strikes go.
//   & 1  each lumberjack home at his post: a line whenever his state, animation file, facing or place changes (600 lines a
//        match at most), and every step of the first one for 5 s from 20 s in -- with what his computer player chose, what
//        went out after our job's buttons, and the step that last ran (a play test of b33: the lumberjacks twitching in place;
//        the reversed-turn count saw 0.003 a second)
//   & 2  player 1's strikes: each one started, his target and the nearest lumberjack (how far, how far off his facing, the
//        lumberjack's +0x80 / +0xF6 bits the game's hit test reads); each hurt on a lumberjack near player 1 (health_check)
// Appends a label and a number to the pending log line.
static void tr_num(const char* k, s32 v) { removal_s(k); removal_num(v); }
// QA trace output: lines for lumberjacks at their posts when something about them changes,
// and for player 1's strikes and time on the floor.
static void qa_trace(int c, int n) {
    int t = match_slots_steps();
    // Trace bit 1: lumberjacks home at their posts.
    if (qa_lj_trace & 1) {
        for (int s = c; s < n; s++) {
            if (!match_slots_is_extra(s) || !present(s)) continue;
            Lumberjack* L = &lj[s]; const nm::view::WrestlerView r = rec(s);
            const s32 st = state_of(s), anim = static_cast<u16>(static_cast<s16>(r.anim_file())), f = r.facing(), tg = r.target_slot();
            float x = wx(s), z = wz(s);
            int home = L->mode == LJ_POST && L->home && L->faced;
            int every = s == c && t >= 20 * LJ_SECOND && t < 25 * LJ_SECOND;
            int changed = st != L->tr_st || anim != L->tr_anim || f != L->tr_f || tg != L->tr_tg || fabs_f(x - L->tr_x) + fabs_f(z - L->tr_z) > 0.05f;
            if (home && (every || (changed && tr_lines < 600))) {
                if (!every) tr_lines++;
                removal_s("ljtrace "); tr_num("t ", t); tr_num(" s ", s); tr_num(" st ", st); tr_num(" ph ", r.phase());
                tr_num(" anim ", anim); tr_num(" fr ", r.anim_frame()); tr_num(" left ", r.anim_frames_left());
                tr_num(" f ", f); tr_num(" df ", ((f - L->tr_f + 2048) & 4095) - 2048);
                tr_num(" x10 ", (s32)(x * 10.0f)); tr_num(" z10 ", (s32)(z * 10.0f));
                tr_num(" dx100 ", (s32)((x - L->tr_x) * 100.0f)); tr_num(" dz100 ", (s32)((z - L->tr_z) * 100.0f));
                tr_num(" tg ", tg); tr_num(" ai ", L->ai_h); tr_num("/", L->ai_p); tr_num(" out ", L->our_h); tr_num("/", L->our_p);
                tr_num(" ran ", (s32)L->cpu_t); tr_num(" f80 ", static_cast<u16>(r.flags_80())); removal_say();
            }
            L->tr_st = st; L->tr_anim = anim; L->tr_f = f; L->tr_tg = tg; L->tr_x = x; L->tr_z = z;
        }
    }
    // Trace bit 2: player 1's strikes and his steps on the floor.
    if ((qa_lj_trace & 2) && present(0)) {
        s32 st = state_of(0);
        if (striking(st) && !striking((s32)tr_p1_last)) {
            int best = -1; float bd = 1e9f;
            for (int s = c; s < n; s++) if (match_slots_is_extra(s) && present(s)) { float d = dist1(s, 0); if (d < bd) { bd = d; best = s; } }
            const s32 tg = rec(0).target_slot(), f0 = rec(0).facing();
            removal_s("ljstrike "); tr_num("t ", t); tr_num(" p1 st ", st); tr_num(" area ", area(0)); tr_num(" his target ", tg);
            if (tg >= 0 && tg < n) { tr_num(" at ", (s32)dist1(tg, 0)); tr_num(" off his facing ", ((facing_to(wx(tg) - wx(0), wz(tg) - wz(0)) - f0 + 2048) & 4095) - 2048); }
            if (best >= 0) {
                const nm::view::WrestlerView r = rec(best);
                const s32 f = rec(0).facing(), to = facing_to(wx(best) - wx(0), wz(best) - wz(0));
                tr_num(" nearest lj ", best); tr_num(" at ", (s32)bd); tr_num(" off his facing ", ((to - f + 2048) & 4095) - 2048);
                tr_num(" lj st ", state_of(best)); tr_num(" f80 ", static_cast<u16>(r.flags_80())); tr_num(" f6 ", static_cast<u8>(r.state_bits_f6())); tr_num(" area ", area(best));
                // (the hit test's own inputs: his body point 0 (+0x114) against his place (+0xFC), his radius (0x80188950-block,
                //  +0x70 a slot) -- and player 1's)
                for (int w = 0; w < 2; w++) {
                    int q = w ? 0 : best; const nm::view::WrestlerView rq = rec(q);
                    removal_s(w ? " | p1" : " | lj"); tr_num(" bp0x ", static_cast<s32>(static_cast<f32>(rq.body_quad_x()))); tr_num(" bp0y ", static_cast<s32>(static_cast<f32>(rq.pos_y_118())));
                    tr_num(" bp0z ", static_cast<s32>(static_cast<f32>(rq.body_quad_z()))); tr_num(" px ", (s32)wx(q)); tr_num(" pz ", (s32)wz(q));
                    tr_num(" r0x100 ", static_cast<s32>(100.0f * static_cast<f32>(nm::ref<f32>(nm::addr::wrestler_body_part_radii + 0x70u * static_cast<u32>(q)))));
                    tr_num(" r5x100 ", static_cast<s32>(100.0f * static_cast<f32>(nm::ref<f32>(nm::addr::wrestler_body_part_radii + 0x70u * static_cast<u32>(q) + 20u))));
                }
            }
            removal_say();
        }
        tr_p1_last = (u32)st;
        // (each step player 1 is on the floor outside: his state, his target and how far, how far his facing is off it, the
        //  target's state and +0x80, the bot's buttons this step -- 900 lines a match at most)
        if (on_floor(0) && tr_lines < 1500) {
            const s32 tg = rec(0).target_slot();
            tr_lines++;
            removal_s("ljp1 "); tr_num("t ", t); tr_num(" st ", st); tr_num(" ph ", rec(0).phase()); tr_num(" tg ", tg);
            if (tg >= 0 && tg < n) {
                tr_num(" at ", (s32)dist1(tg, 0)); tr_num(" off ", ((facing_to(wx(tg) - wx(0), wz(tg) - wz(0)) - static_cast<s32>(rec(0).facing()) + 2048) & 4095) - 2048);
                tr_num(" tgst ", state_of(tg)); tr_num(" tgf80 ", static_cast<u16>(rec(tg).flags_80())); tr_num(" tgsta ", rec(tg).stamina());
                if (tg >= c) { tr_num(" tgmode ", lj[tg].mode); tr_num(" tgai ", lj[tg].ai_h); tr_num("/", lj[tg].ai_p); tr_num(" tgout ", lj[tg].our_h); tr_num("/", lj[tg].our_p);
                               tr_num(" tgx10 ", (s32)(wx(tg) * 10.0f)); tr_num(" tgz10 ", (s32)(wz(tg) * 10.0f)); }
                tr_num(" x10 ", (s32)(wx(0) * 10.0f)); tr_num(" z10 ", (s32)(wz(0) * 10.0f));
            }
            tr_num(" pad ", (s32)lj_qa_pad_last); removal_say();
        }
    }
}

// (ljtwitch, QA) what a man is doing this step, for the jitter measure (JC_*); -1 not measured (a competitor in the ring,
// on the apron; a lumberjack parked out of sight)
// Classifies what slot s is doing this step for the jitter statistics; -1 when it is not measured.
static int jit_class(int s, int c) {
    s32 st = state_of(s);
    if (s < c) return on_floor(s) ? JC_COMP_OUT : -1;
    Lumberjack* L = &lj[s];
    if (L->mode == LJ_PARKED || L->mode == LJ_GONE) return -1;
    if (L->mode == LJ_INTRO) return JC_INTRO;
    if (!free_state(st)) return JC_BUSY;
    switch (L->mode) {
    case LJ_SWARM: return JC_SWARM;
    case LJ_ROLL: return JC_ROLL;
    case LJ_BRAWL: return JC_BRAWL;
    case LJ_EXIT: return JC_EXIT;
    default: break;
    }
    if (L->home && L->faced) return JC_IDLE_POST;
    // (a lumberjack walks home in the standing state -- walk_by_stick; walking (2) / running (3) in no job is the game's:
    //  a whip, a run -- with the busy ones)
    return st == ST_STANDING ? JC_IDLE_AWAY : JC_WALK;
}
// (ljtwitch, QA) each step: the jitter measure for every man (q_jit), and with qa_lj_trace & 4 a line a man a step in the
// game's log ("ljf": what he is doing, his state, animation, facing, travel angle, place, target, buttons, our writes)
// QA per step: counts reversed turns, animation/state switch-backs, restarts and reversed
// steps per activity class, and optionally writes a full per-man trace line.
static void qa_jitter(int c, int n, int intro_t) {
    int t = match_slots_steps();
    for (int s = 0; s < n && s < NM_SLOTS_CAP; s++) {
        if (!present(s) || (s >= c && !match_slots_is_extra(s))) continue;
        Jit* J = &lj_jit[s]; Lumberjack* L = &lj[s]; const nm::view::WrestlerView r = rec(s);
        const s32 st = state_of(s), anim = static_cast<u16>(static_cast<s16>(r.anim_file())), fr = r.anim_frame(), left = r.anim_frames_left(), f = r.facing();
        float x = wx(s), z = wz(s);
        int k = jit_class(s, c);
        if (J->ok && k >= 0) {
            u32* q = q_jit[k];
            q[JE_STEPS]++;
            s32 df = ((f - J->f + 2048) & 4095) - 2048;
            if (df) {
                s8 sg = df > 0 ? 1 : -1;
                s32 a0 = df < 0 ? -df : df, a1 = J->lastdf < 0 ? -J->lastdf : J->lastdf;
                if (J->fsign == -sg && J->fsince <= 10 && a0 >= LJ_JIT_TURN && a1 >= LJ_JIT_TURN) q[JE_TURN]++;
                J->fsign = sg; J->fsince = 0; J->lastdf = (s16)df;
            } else if (J->fsince < 0xFFFF) J->fsince++;
            if (anim != J->anim) {
                if (anim == J->anim_prev && J->anim_t <= 20) q[JE_ANIM]++;
                J->anim_prev = J->anim; J->anim_t = 0;
            } else {
                if (J->anim_t < 0xFFFF) J->anim_t++;
                if (fr < J->fr && J->left > 1) q[JE_RESTART]++;       // (the same file back to an earlier frame before its end)
            }
            if (st != J->st) {
                if (st == J->st_prev && J->st_t <= 20) q[JE_STATE]++;
                J->st_prev = J->st; J->st_t = 0;
            } else if (J->st_t < 0xFFFF) J->st_t++;
            float mx = x - J->x, mz = z - J->z;
            if (fabs_f(mx) + fabs_f(mz) > 0.05f) {
                if (J->m_t <= 10 && mx * J->mx + mz * J->mz < 0.0f) q[JE_POS]++;
                J->mx = mx; J->mz = mz; J->m_t = 0;
            } else if (J->m_t < 0xFFFF) J->m_t++;
        } else if (!J->ok) { J->anim_prev = anim; J->st_prev = st; J->fsign = 0; J->fsince = J->anim_t = J->st_t = J->m_t = 0xFFFF; J->mx = J->mz = 0.0f; }
        if (k < 0) J->fsince = J->anim_t = J->st_t = J->m_t = 0xFFFF;     // (a gap: nothing carried over it)
        if ((qa_lj_trace & 4) && (k >= 0 || s < c) && tr_full < 250000u) {   // (ljround8: the competitors in the ring too, k -1)
            tr_full++;
            removal_s("ljf "); tr_num("t ", t); tr_num(" i ", intro_t); tr_num(" s ", s); tr_num(" k ", k); tr_num(" m ", s < c ? -1 : L->mode);
            tr_num(" st ", st); tr_num(" ph ", r.phase()); tr_num(" an ", anim); tr_num(" fr ", fr); tr_num(" lf ", left);
            tr_num(" f ", f); tr_num(" ta ", r.travel_angle()); tr_num(" x ", (s32)(x * 10.0f)); tr_num(" z ", (s32)(z * 10.0f));
            tr_num(" y ", static_cast<s32>(static_cast<f32>(r.y()) * 10.0f)); tr_num(" gy ", (s32)(ringstage_ground_at(x, z) * 10.0f));   // (ljround8: height, the ground's there)
            tr_num(" tg ", r.target_slot()); tr_num(" ai ", L->ai_h); tr_num(" o ", L->our_h); tr_num(" p ", L->our_p); tr_num(" pl ", L->ai_plan);
            tr_num(" w ", L->wr); tr_num(" h ", s < c ? -1 : L->home * 2 + L->faced); tr_num(" a ", area(s)); removal_say();
        }
        J->f = f; J->anim = anim; J->fr = fr; J->left = left; J->st = st; J->x = x; J->z = z; J->ok = 1;
        L->wr = 0;
    }
}
// Logs the role counters and the jitter statistics for each activity class.
static void jit_say(void) {
    removal_s("lumberjack: walk legs blocked (little headway) "); removal_num((s32)q_blocked); removal_say();
    // (ljrole: the role's numbers -- its decisions, never a step's steering)
    removal_s("lumberjack: the role: lumberjack steps "); removal_num((s32)q_role_steps); removal_s(", plans given "); removal_num((s32)q_plans);
    removal_s(" (walk legs "); removal_num((s32)q_legs); removal_s("), the game's attack choice asked "); removal_num((s32)q_chooser);
    removal_s(" (its plan put aside "); removal_num((s32)q_vetoed); removal_s("), steps a roller pressed R (from behind) "); removal_num((s32)q_r_steps);
    removal_s(", throws refused (his back to the ring) "); removal_num((s32)q_throw_refused); removal_s(", a non-roller's throw put aside "); removal_num((s32)q_throw_vetoed);
    removal_s("; role calls outside a Lumberjack match (never) "); removal_num((s32)lj_role_outside); removal_say();
    static const char* const nm[JC_N] = { "idle at post", "idle away from post (standing, or walking back)", "running / whipped, no job", "swarm", "roll-in", "brawl", "leaving ring", "busy (down / moves)", "intro walk", "competitor out" };
    for (int k = 0; k < JC_N; k++) {
        u32* q = q_jit[k];
        if (!q[JE_STEPS]) continue;
        removal_s("lumberjack: jitter, "); removal_s(nm[k]); tr_num(": man-seconds ", (s32)(q[JE_STEPS] / 30u));
        tr_num(", turn reversals ", (s32)q[JE_TURN]); tr_num(", animation switch-backs ", (s32)q[JE_ANIM]); tr_num(", restarts ", (s32)q[JE_RESTART]);
        tr_num(", state switch-backs ", (s32)q[JE_STATE]); tr_num(", step reversals ", (s32)q[JE_POS]); removal_say();
    }
}
// (QA) the jitter events of some classes together, and their man-seconds: v | secs << 16 -- lj_p .. lj_s
// Packs the jitter events (low 16 bits) and measured seconds (high 16 bits) of classes k0..k1.
static u32 jit_word(int k0, int k1) {
    u32 ev = 0, st = 0;
    for (int k = k0; k <= k1; k++) { st += q_jit[k][JE_STEPS]; for (int e = JE_TURN; e < JE_N; e++) ev += q_jit[k][e]; }
    st /= 30u;
    return (ev > 0xFFFFu ? 0xFFFFu : ev) | (st > 0xFFFFu ? 0xFFFFu : st) << 16;
}
// Main per-step engine during the match. Tracks each competitor's time outside and the
// roll-in attempt on him, updates each lumberjack's job (post, swarm, roll, brawl, exit),
// assigns lumberjacks to men outside, starts rival brawls, and gathers QA measurements.
// The actual button and plan decisions are made later in lumberjack_cpu.
void lumberjack_step(void) {
    if (!lj_live || lj_intro) return;
    int n = match_slots_count(), c = match_slots_competitors();
    if (n <= 0 || c <= 0) return;
    {   const u32 mf = static_cast<u16>(nm::match_frames());           // (ljround10, QA: the match's steps over the game's own frame count -- the pacing)
        if (mf != 0xFFFFu) { if (q_vi_first == 0xFFFFFFFFu) q_vi_first = mf; q_vi_last = mf; q_steps_last++; } }
    // (lumberjack5, a play-test report: strikes did not land on lumberjacks -- b13's trace of the hit test: every
    //  lumberjack's body-part radii were 0 (the player's 13.5): the game computes them in state 0 / the Rumble's walk-in
    //  (compute_body_part_radii), which for a lumberjack ran before his model was built. A strike lands when a striking point
    //  comes within the two men's radii, so none ever reached a lumberjack -- nor a grab. Computed here, the game's own
    //  function, once his model's bounds are there: each step while his part 5 is still 0)
    for (int s = c; s < n; s++)
        if (match_slots_is_extra(s) && present(s) && static_cast<f32>(nm::ref<f32>(nm::addr::wrestler_body_part_radii + 0x70u * static_cast<u32>(s) + 20u)) == 0.0f) { call_compute_radii(rec(s).addr()); q_radii++; }
    for (int s = c; s < n; s++) if (match_slots_is_extra(s) && present(s)) health_check(s, c);   // (no damage among them: above)
    if (!q_bell_seen) {                              // (QA: the lumberjacks' lowest spirit at the match's first step)
        q_bell_seen = 1;
        for (int s = c; s < n; s++) if (match_slots_is_extra(s) && present(s)) { const s32 v = static_cast<s16>(rec(s).spirit()); if ((u32)v < q_spirit_bell) q_spirit_bell = (u32)(v < 0 ? 0 : v); }
    }
    if (c > 4) c = 4;
    if (lj_away) { away_step(c, n); return; }       // (areaslots: backstage -- the lumberjacks wait at ringside: lumberjack_area_change)
    qa_watch(c);
    // the competitors: out of the ring (on the floor), how long, whether the swarm has had him, rolled back in, escaping
    for (int k = 0; k < c; k++) {
        Competitor* m = &lc[k];
        const nm::view::WrestlerView r = rec(k);
        if (!present(k)) continue;
        s32 st = state_of(k);
        int player = human(k);                       // (his state, target, buttons: never ours)
        int out = on_floor(k);
        if (out && !m->was_out) {
            q_outs++;
            if (st == ST_OVER_TOP || static_cast<s32>(r.prev_state()) == ST_OVER_TOP) q_thrown++;   // (thrown over the top, not walked out)
            m->out = 0; m->beat = 0; m->roll = 0; m->rt = 0; m->hits = 0; m->ready = 0; m->rest = 0;
            q_c_rear_in[k] = 0;                      // (ljround8, QA: a new spell out)
            if (k == 0 && player) q_p1_outs++;
        }
        if (!out && m->was_out) {                    // (off the floor: on his way in -- onto the apron, over the ropes)
            m->coming = m->roll >= 2 ? 2 : 1;           // (thrown in from the hold, sent in by us, or back in by himself)
            if (m->roll == 2) {
                q_thrown++;
                if (k == 0 && player) q_p1_thrown++;
                removal_s("lumberjack: the roll-in: competitor "); removal_num(k); removal_s(player ? " (the player's)" : " (the computer's)");
                removal_s(" thrown in from the hold -- his state "); removal_num(st); removal_s(", the roller's "); removal_num(state_of(m->roller));
                removal_s(", the plan given "); removal_num(m->threw); removal_say();
            }
            if (m->roll < 3) m->roll = 0;
            m->out = 0; m->beat = 0;
        }
        if (m->coming && (area(k) & 1)) {            // (back in the ring: from here on nothing of his is ours)
            q_back++;
            if (m->coming == 2) q_rolled_in++; else q_esc_back++;
            m->coming = 0; m->roll = 0;
        }
        if (out) m->coming = 0;
        m->was_out = (u8)out;
        if (!m->roll) m->tdec = 0;                   // (ROUND 9: no roll, no throw decided -- the next hold decides afresh)
        if (m->rest) m->rest--;
        const s16 sta = r.stamina();
        int esc = out && !m->roll && escaping(k);
        if (esc && !m->esc) q_esc++;
        if (esc && sta < m->stamina) q_esc_hits++;   // (hit on his way back in: QA, never wanted)
        m->esc = (u8)esc;
        if (out) {
            if (m->out < 0xFFFF) m->out++;
            if (m->out > q_max_out) q_max_out = m->out;
            int on = 0;
            for (int s = c; s < n; s++) if ((lj[s].mode == LJ_SWARM || lj[s].mode == LJ_ROLL) && lj[s].prey == k && dist1(s, k) < LJ_NEAR) on = 1;
            if (on && m->beat < 0xFFFF) m->beat++;
            // (ljrole, ROUND 7: out there a computer-played competitor is his own computer player's, the stock game's -- the
            //  game makes whoever hits him his man, and he fights back as it chooses. Rounds 4-6 wrote his target here every
            //  step: the nearest lumberjack on him, then his roller -- gone with the steering. A grab from behind is turned
            //  to the front by the roller's R, the game's way.)
            if (on && sta < m->stamina) { q_hits++; if (m->hits < 255) m->hits++; }   // (hit while they were on him)
            if (k == 0 && player && m->out == 20 * LJ_SECOND) q_p1_long++;            // (QA: the player out 20 s: too long)
            // enough of it (LJ_BEAT_HITS hits or LJ_BEAT_TIME out; beaten already after a failed attempt): the roller gets
            // hold of him (the game's own front grapple: A) and is given the game's plan for throwing him in (lumberjack_cpu)
            if (!m->roll && !esc && !m->rest && (m->ready || m->hits >= LJ_BEAT_HITS || m->out >= LJ_BEAT_TIME)) {
                if (pick_rollers(k, c, n) >= 0) { m->roll = 1; m->rt = 0; m->walk = 0; m->tries_t = 0; m->said = 0; m->threw = 0; q_sends++; }
            }
            if (!player && m->roll < 2 && !esc && m->out > LJ_LATE && free_state(st) && !raised(k)) { m->roll = 3; m->rt = 0; m->sside = m->smid = 0; q_sent_in++; }
            if (m->roll == 3) { if (m->rt < 0xFFFF) m->rt++; if (m->rt > LJ_SEND_MAX) m->roll = 0; }
            else if (m->roll) {
                int s = m->roller;
                // (the grab's time counts only with the roller at him and him up to be grabbed -- b21: after a failed attempt the
                //  next roller came from his post, and the time ran out on his way there, attempt after attempt; his way there
                //  has its own limit, LJ_WALK_MAX)
                if (m->roll != 1 || (free_state(st) && dist1(s, k) < 2.0f * LJ_REACH)) { if (m->rt < 0xFFFF) m->rt++; }
                else if (free_state(st) && m->walk < 0xFFFF) m->walk++;   // (his way there: only while the man is up)
                if (m->roll == 1 && m->tries_t < 0xFFFF) m->tries_t++;
                // (the pair: the roller holding (81), he held (82), the two together -- whoever else the roller may have got)
                int held = state_of(s) == ST_GRAPPLER && st == ST_GRAPPLED && dist1(s, k) < 120.0f;
                // (lumberjack5, a play-test report: grappling from behind, they tried to roll the opponent into the ring from the back
                //  grapple, which put the opponent on their shoulders instead; in a back grapple
                //  they must turn the opponent to a front grapple first, with the
                //  same button as the pick-up from the ground. From behind (the grabber's +0x78 & 0x80) C-up is the shoulder
                //  lift for a top-rope team move (129 / 130), not the throw. So a hold from behind is not yet the roll's: the
                //  roller turns his man round with the pick-up button, R (lumberjack_cpu): the game's turn lets him go facing the
                //  roller, who grabs him again at once from the front, and the roll goes on.)
                int holding = held, behind = holding && (static_cast<s32>(rec(s).grab_flags()) & LJ_GRAB_BEHIND) != 0;
                if (behind) {
                    if (!m->behind) {
                        q_behind++;
                        removal_s("lumberjack: the roll-in: competitor "); removal_num(k); removal_s(" held FROM BEHIND by "); removal_num(s);
                        removal_s(" (grab flags "); removal_num(rec(s).grab_flags()); removal_s("): turning him to the front -- R, the pick-up button"); removal_say();
                    }
                    m->behind = 1; held = 0;
                } else if (m->behind) {
                    const s32 df = ((static_cast<s32>(rec(k).facing()) - static_cast<s32>(rec(s).facing()) + 2048) & 4095) - 2048;
                    // (b15: R from behind is the game's turn -- the tie-up's break-off plays the man round to face the roller
                    //  and lets him go (count_down_grapple_tie_up: R alone); facing him, he is grabbed again at once, from
                    //  the front. Counted turned when the pair is still held from the front, or the man now faces him)
                    int faced = holding || df > 1536 || df < -1536;
                    if (faced) q_turned++; else q_behind_lost++;
                    removal_s("lumberjack: the roll-in: competitor "); removal_num(k);
                    removal_s(holding ? " TURNED TO THE FRONT in the hold by " : faced ? " TURNED ROUND TO FACE (R; let go, to be grabbed again from the front): the roller "
                                                                                       : " -- the hold from behind ended (taken again from the front): the roller ");
                    removal_num(s); removal_s(" (grab flags "); removal_num(rec(s).grab_flags()); removal_s(", states "); removal_num(st);
                    removal_s(" / "); removal_num(state_of(s)); removal_s(", facings apart "); removal_num(df < 0 ? -df : df); removal_s(" of 2048 face to face)"); removal_say();
                    m->behind = 0;
                }
                if (held && m->roller2 != 0xFF) {                  // (the roller has him: the second steps back)
                    if (lj[m->roller2].mode == LJ_ROLL && lj[m->roller2].prey == k) lj[m->roller2].mode = LJ_POST;
                    m->roller2 = 0xFF;
                }
                if (m->roll == 1 && !held && st == ST_GRAPPLED) {   // (another lumberjack has hold of him: he is the roller now)
                    for (int t = c; t < n; t++) {
                        if (t == s || !match_slots_is_extra(t) || !present(t) || state_of(t) != ST_GRAPPLER || dist1(t, k) >= 120.0f) continue;
                        if (lj[s].mode == LJ_ROLL && lj[s].prey == k) lj[s].mode = LJ_POST;
                        if (m->roller2 != 0xFF && m->roller2 != t && lj[m->roller2].mode == LJ_ROLL && lj[m->roller2].prey == k) lj[m->roller2].mode = LJ_POST;
                        lj[t].mode = LJ_ROLL; lj[t].prey = (u8)k; m->roller = (u8)t; m->roller2 = 0xFF; s = t;
                        held = !(static_cast<s32>(rec(t).grab_flags()) & LJ_GRAB_BEHIND); holding = 1;   // (from behind: turned first, as above)
                        if (!held && !m->behind) { m->behind = 1; q_behind++; }
                        if (!lj_engaged[t]) { lj_engaged[t] = 1; q_engaged++; }
                        break;
                    }
                }
                int done = 0;                                // (the lumberjacks have had him: on to the last part)
                if (m->roll == 1) {
                    if (held) {
                        m->roll = 2; m->rt = 0; m->threw = 0; q_grabbed++;
                        removal_s("lumberjack: the roll-in: competitor "); removal_num(k); removal_s(" held by "); removal_num(s);
                        removal_s(", his grab flags (+0x78) "); removal_num(rec(s).grab_flags()); removal_s((static_cast<s32>(rec(s).grab_flags()) & 0x80) ? " -- FROM BEHIND" : " -- from the front"); removal_say();
                    } else if (m->rt > LJ_GRAB_MAX || m->walk > LJ_WALK_MAX || m->tries_t > LJ_TRY_MAX) {
                        done = 1;
                        if (!m->said) {                  // (the log: why no grip -- once a roll)
                            m->said = 1;
                            removal_s("lumberjack: the roll-in: competitor "); removal_num(k); removal_s(" -- no grip: ");
                            removal_s(m->rt > LJ_GRAB_MAX ? "the grab's time out" : m->walk > LJ_WALK_MAX ? "the way there too long" : "the attempt too long");
                            removal_s(", the roller ");
                            removal_num(s); removal_s(" state "); removal_num(state_of(s)); removal_s(" at "); removal_num((s32)dist1(s, k));
                            removal_s(", grab plans given "); removal_num(m->threw); removal_s(", his state "); removal_num(st);
                            removal_s(" at ("); removal_num((s32)wx(k)); removal_s(", "); removal_num((s32)wz(k)); removal_s(")"); removal_say();
                        }
                    }
                } else if (m->roll == 2) {
                    // (the throw itself -- the game's pair 15 / 16 -- is waited out: he leaves the floor at its end, into the
                    //  ring. b18 ended the roll at its first step, with him still on the floor, and missed the throw)
                    int throwing = st == 16 || state_of(s) == 15;
                    if ((!holding && !throwing && m->rt > LJ_HOLD) || m->rt > LJ_HOLD_MAX + (throwing ? 3 * LJ_SECOND : 0)) done = 1;
                    if (done && !m->said) {
                        m->said = 1;
                        removal_s("lumberjack: the roll-in: competitor "); removal_num(k); removal_s(" -- the hold ended on the floor: his state ");
                        removal_num(st); removal_s(", the roller's "); removal_num(state_of(s)); removal_s(", the plan given "); removal_num(m->threw);
                        removal_s(", at ("); removal_num((s32)wx(k)); removal_s(", "); removal_num((s32)wz(k)); removal_s(")"); removal_say();
                    }
                }
                if (done) {                                // (failed: the next attempt at once, with the men who are there)
                    m->ready = 1;
                    if (pick_rollers(k, c, n) >= 0) { m->roll = 1; m->rt = 0; m->walk = 0; m->tries_t = 0; m->said = 0; m->threw = 0; q_sends++; }
                    else { m->roll = 0; m->rest = LJ_RETRY; }
                }
                // (the last resort, a computer-played man only: out LJ_LATE all the same -- his own climb in)
                if (!player && m->roll < 3 && m->out > LJ_LATE && free_state(st) && !raised(k)) { m->roll = 3; m->rt = 0; m->sside = m->smid = 0; q_sent_in++; }
            }
        } else if ((area(k) & 1) && !player && free_state(st)) {
            // in the ring, a computer-played man's man is a competitor: a lumberjack picked from inside is put back to him
            // (ljrole: kept -- a write only when the game has made a lumberjack his man, once each time: back in the ring
            //  with a lumberjack outside his man, the stock chooser takes him out to that man again (plan 36: a man who is not
            //  taking part, ai_choose_in_ring_target_outside), and the match would never end -- "never fight forever")
            const s32 tg = r.target_slot();
            if (match_slots_is_extra(tg)) { r.target_slot() = opponent_of(k, c); lj[k].wr |= LJW_COMP_TGT; }
        }
        // (ljround8, QA: "They don't attack enough. They attack the player more than the CPU") the lumberjacks' hits on him out
        // there -- a drop in his stamina after 10 quiet steps, by a lumberjack: the striker a strike names (+0x00, new this
        // step), else the other man of his move (his target), else the nearest lumberjack within 150; his steps out; the
        // lumberjack-steps on him (the swarm or his roller, within LJ_NEAR)
        {   const s32 att = r.link_slot();
            if (q_c_quiet[k] < 0xFFFF) q_c_quiet[k]++;
            if (out) {
                q_c_out[k]++;
                { float d = ring_d(k); q_out_d[d < 370.0f ? 0 : d < 430.0f ? 1 : 2]++; }   // (ljround10, QA: where he is out there)
                for (int s = c; s < n; s++) if ((lj[s].mode == LJ_SWARM || lj[s].mode == LJ_ROLL) && lj[s].prey == k && present(s) && dist1(s, k) < LJ_NEAR) {
                    q_c_eng[k]++; if (k < 2) q_run_eng[k]++;
                    s32 sst = state_of(s), pl = lj[s].ai_plan; int cl;
                    if (striking(sst) && !lj[s].stk) {           // (a strike begun on him: the man up or down, his stamina then)
                        q_strikes++;
                        lj[s].sk_up = (u8)(free_state(st) ? 1 : (st == 49 || st == 50) ? 2 : 3); lj[s].sk_sta = r.stamina(); lj[s].sk_k = (u8)k;
                    }
                    if (!striking(sst) && lj[s].stk && lj[s].sk_k == k) {   // (over: did it land -- his stamina down)
                        int c3 = lj[s].sk_up - 1; if (c3 >= 0 && c3 < 3) { q_sk[c3][static_cast<s16>(r.stamina()) < lj[s].sk_sta ? 1 : 0]++; }
                    }
                    lj[s].stk = (u8)striking(sst);
                    if (striking(sst)) cl = EC_STRIKE;
                    else if (sst == 80) cl = EC_GRAB;
                    else if (sst == ST_GRAPPLER) cl = EC_HOLD;
                    else if (sst == 85 || sst == 93 || sst == 95) cl = EC_MOVE;
                    else if (free_state(sst)) {
                        cl = pl == 60 ? EC_LEG : pl == 55 ? EC_WAIT : (pl == 6 || pl == 22) ? EC_STRIKE_GIVEN :
                             (pl == 1 || pl == 2 || pl == 16 || pl == 17 || pl == 18 || pl == 43 || pl == 19) ? EC_GRAB_GIVEN : EC_OTHER_PLAN;
                        if (dist1(s, k) < 85.0f && (cl == EC_LEG || cl == EC_WAIT || cl == EC_OTHER_PLAN)) q_eng_near_idle++;
                    } else cl = EC_DOWN;
                    q_eng_cls[cl]++;
                    if (!free_state(st) && !striking(st)) { if (st == ST_GRAPPLED) q_eng_man_held++; else q_eng_man_down++; }
                }
                if (sta < m->stamina) {
                    int who = -1;
                    if (att != q_c_att[k] && att >= 0 && att < n) who = att;
                    else { const s32 tg = r.target_slot(); if (tg >= c && tg < n && present(tg) && dist1(tg, k) < 200.0f) who = tg; }
                    if (who < 0) { float bd = 150.0f; for (int s = c; s < n; s++) if (match_slots_is_extra(s) && present(s) && dist1(s, k) < bd) { bd = dist1(s, k); who = s; } }
                    if (who >= c && match_slots_is_extra(who) && q_c_quiet[k] >= 10) { q_c_hits[k]++; if (k < 2) q_run_hits[k]++; }
                    q_c_quiet[k] = 0;
                }
            }
            q_c_att[k] = att;
            for (int i = 15; i > 0; i--) q_c_rd[k][i] = q_c_rd[k][i - 1];
            q_c_rd[k][0] = ring_d(k);
        }
        m->stamina = sta;
    }
    // anyone out: the lumberjacks' job comes first -- a brawl among them ends
    int anyone_out = 0;
    for (int k = 0; k < c; k++) if (present(k) && on_floor(k)) anyone_out = 1;
    // the lumberjacks: never in the ring or on the apron; the swarm lets go of a man back in, let go, gone or escaping
    for (int s = c; s < n; s++) {
        if (!match_slots_is_extra(s) || !present(s)) continue;
        Lumberjack* L = &lj[s];
        if (static_cast<u8>(rec(s).control_flags()) & 0x10u) q_side = 1;                              // (never a side of the match: QA)
        {   // (ROUND 9, QA: lj_x) his grapple moves on a competitor out on the floor -- the game's move (85, the man in 86) as it
            // starts, both men on the floor: all, those with the man by the apron's edge (under 370 out), by the barricade or
            // the aisle (430 out or more), and those done from behind (a rear grapple's move) -- the required regular back
            // grapple, the CPUs free to use any move
            const s32 tg = rec(s).target_slot();
            int mv = state_of(s) == 85 && tg >= 0 && tg < c && state_of(tg) == 86;
            if (mv && !L->mv && on_floor(s) && on_floor(tg)) {
                q_mv_out++;
                if (ring_d(tg) < 370.0f) q_mv_apron++;
                if (ring_d(tg) >= 430.0f) q_mv_far++;
                if (static_cast<s32>(rec(s).grab_flags()) & LJ_GRAB_BEHIND) q_mv_rear++;
            }
            L->mv = (u8)mv;
            // (ljround10, QA) his holds of a competitor out there as they start, by where the man is
            int hd = state_of(s) == ST_GRAPPLER && tg >= 0 && tg < c && on_floor(tg);
            if (hd && !L->hd) { float d = ring_d(tg); q_hold_d[d < 370.0f ? 0 : d < 430.0f ? 1 : 2]++; }
            L->hd = (u8)hd;
        }
        {   // (ljround8, QA) his hold of a competitor from behind, once a hold; on a man heading back in -- his distance out
            // down 15 or more over the half second before -- the reported loop (the CPU player tries to get into the ring, a lumberjack
            // tries to back grapple, the CPU player knocks back with his elbow to escape the grapple, repeat); a spell out with two
            // of those is a loop
            const s32 tg = rec(s).target_slot();
            int rk = 0;
            if (state_of(s) == ST_GRAPPLER && tg >= 0 && tg < c && state_of(tg) == ST_GRAPPLED && dist1(s, tg) < 120.0f &&
                (static_cast<s32>(rec(s).grab_flags()) & LJ_GRAB_BEHIND)) rk = tg + 1;
            if (L->rear_k && rk != L->rear_k && !qa_lj_behind) {   // (the hold from behind over: turned to face him, or got out)
                int k = L->rear_k - 1;
                const s32 df = ((static_cast<s32>(rec(k).facing()) - static_cast<s32>(rec(s).facing()) + 2048) & 4095) - 2048;
                int faced = df > 1536 || df < -1536 || (state_of(s) == ST_GRAPPLER && state_of(k) == ST_GRAPPLED);
                if (faced) q_rear_turned++;
                else if (free_state(state_of(k)) || state_of(k) == ST_CLIMB_IN) {
                    q_rear_esc++;
                    if (L->rear_in) { q_rear_esc_in++; if (q_c_rear_in[k] < 255 && ++q_c_rear_in[k] == 2) q_loops++; }
                    removal_s("lumberjack: competitor "); removal_num(k); removal_s(" GOT OUT of a hold from behind by "); removal_num(s);
                    removal_s(L->rear_in ? " (he was heading back in)" : ""); removal_s(", his state "); removal_num(state_of(k)); removal_s(", this spell's "); removal_num(q_c_rear_in[k]); removal_say();
                }
            }
            if (rk && L->rear_k != rk && !qa_lj_behind) {
                int k = rk - 1;
                q_rear_grabs++;
                L->rear_in = q_c_rd[k][15] - q_c_rd[k][1] >= 15.0f;
                if (L->rear_in) q_rear_in++;
                removal_s("lumberjack: a hold FROM BEHIND on competitor "); removal_num(k); removal_s(L->rear_in ? " heading back in" : ""); removal_s(" (out ");
                removal_num((s32)q_c_rd[k][15]); removal_s(" -> "); removal_num((s32)q_c_rd[k][1]); removal_s(") by "); removal_num(s);
                removal_s(", his job "); removal_num(L->mode); removal_s(", the plan given "); removal_num(L->given); removal_s(" -- R, turned to face"); removal_say();
            }
            L->rear_k = (u8)rk;
            // (ljround8, QA) his hold of a competitor from the front: at its end, the throw in (plan 103 given in it) or not
            int hk = 0;
            if (state_of(s) == ST_GRAPPLER && tg >= 0 && tg < c && state_of(tg) == ST_GRAPPLED && dist1(s, tg) < 120.0f &&
                !(static_cast<s32>(rec(s).grab_flags()) & LJ_GRAB_BEHIND)) hk = tg + 1;
            if (L->hold_k && hk != L->hold_k) { if (L->hdec & 1) q_hold_throw++; else q_hold_move++; L->hdec = 0; }
            if (!hk && !L->hold_k && state_of(s) != ST_GRAPPLER) L->hdec &= 1;   // (bit 8: R pressed in this hold from behind)   // (no hold: the next one decides afresh)
            L->hold_k = (u8)hk;
        }
        if (state_of(s) == ST_GRAPPLER && !(L->mode == LJ_ROLL && L->prey < 4 && lc[L->prey].roll == 2)) { if (L->grip < 0xFFFF) L->grip++; }
        else L->grip = 0;                                                         // (holding a man -- not the roll's hold: how long)
        // (in the ring or on the apron: out at once. QA counts the steps he is there on his feet -- able to leave: a lumberjack
        //  thrown in by a competitor, with the game's own throw, lies there a while first, b32's triple threat)
        // (ljround8: by his place too -- r5's trace: a lumberjack the player threw over the top lay and rose on the floor 300-420
        //  out with the game's area still 1, the ring's; the leave-the-ring plan walked him about the floor for 5 s, turning
        //  each step -- 21 jitter events a second. Within the apron's footprint only)
        if ((area(s) & 3) && ring_d(s) < LJ_APRON + 30.0f) { if (L->mode != LJ_EXIT) L->mode = LJ_EXIT; if (free_state(state_of(s))) q_ring_steps++; continue; }
        if (L->mode == LJ_EXIT) L->mode = LJ_POST;
        // (ljtwitch: off on a job, he is not at his post -- home and faced stayed set through a roll-in or a brawl, and back
        //  in POST far from the post he counted as at it, and was watched as standing still there)
        if (L->mode != LJ_POST) { L->home = 0; L->faced = 0; L->direct = 0; L->corner = 0; L->blocks = 0; }
        if (L->mode == LJ_BRAWL && anyone_out) L->mode = LJ_POST;
        if (L->mode == LJ_SWARM) {
            int k = L->prey;
            int near = present(k) && dist2(s, k) <= LJ_ENGAGE;   // (ljround10: in reach, he stays on him -- only the roll's hold lets go)
            if (k >= c || !present(k) || !on_floor(k) || lc[k].roll == 2 || ((lc[k].roll >= 2 || lc[k].esc || lc[k].rest) && !near)) L->mode = LJ_POST;   // (ljround8: on him through the roller's grab, roll 1)
        }
        if (L->mode == LJ_ROLL) {
            int k = L->prey;
            if (k >= c || !present(k) || !on_floor(k) || lc[k].roll == 0 || (lc[k].roller != s && lc[k].roller2 != s)) L->mode = LJ_POST;
        }
    }
    // each man out, not being thrown in nor escaping: the nearest lumberjacks go for him (2, or 3 with ten or more) --
    // (ljround8: "They don't attack enough") on him through the roller's grab too. (r3 sent 3 / 4: four round one man
    // walked into each other, the swarm's jitter 6 events a second)
    // (ljround10: r10 tried 4 with ten or more -- more of them waiting round him and hitting each other (19-33 a match), fewer
    //  hits on him: back to 3)
    int want = (n - c) >= 10 ? 3 : 2;
    // (ljround10) first: any lumberjack in reach of a competitor out there -- at his post, on his way back to it, leaving the
    // ring's footprint -- is on him (r5: a lumberjack stood looking at a computer-played man stuck walking on the ramp, the
    // roll's "sent back in" (roll 3) keeping the swarm off; requirement: never idle in striking distance). Not while the roll's
    // own hold / throw is under way (roll 2: the game's move in progress), nor a lumberjack on another job of his own
    for (int k = 0; k < c; k++) {
        if (!present(k) || !on_floor(k) || lc[k].roll == 2) continue;
        for (int s = c; s < n; s++) {
            Lumberjack* L = &lj[s];
            if (!match_slots_is_extra(s) || !present(s) || (area(s) & 3)) continue;
            // (on his post, home, a brawl; or on the swarm of another man not in his reach -- r6: a swarm lumberjack walking past
            //  a man stuck up the aisle, 60 from him, on his way to the other competitor)
            int other = L->mode == LJ_SWARM && L->prey != k && (L->prey >= c || !present(L->prey) || dist2(s, L->prey) > LJ_ENGAGE);
            if (L->mode != LJ_POST && L->mode != LJ_BRAWL && !other) continue;
            if (dist2(s, k) > LJ_ENGAGE || crosses_ring(wx(s), wz(s), wx(k), wz(k))) continue;
            if (L->mode == LJ_BRAWL) { if (lj[L->prey].mode == LJ_BRAWL && lj[L->prey].prey == s) lj[L->prey].mode = LJ_POST; }
            L->mode = LJ_SWARM; L->prey = (u8)k; L->faced = 0; q_engage_reach++;
            if (!lj_engaged[s]) { lj_engaged[s] = 1; q_engaged++; }
        }
    }
    for (int k = 0; k < c; k++) {
        if (!present(k) || !on_floor(k) || lc[k].roll >= 2 || lc[k].esc || lc[k].rest) continue;
        int have = 0;
        for (int s = c; s < n; s++) if (lj[s].mode == LJ_SWARM && lj[s].prey == k) have++;
        while (have < want) {
            int s = nearest_free(k, c, n);
            if (s < 0) break;
            lj[s].mode = LJ_SWARM; lj[s].prey = (u8)k; lj[s].faced = 0; have++;
            if (!lj_engaged[s]) { lj_engaged[s] = 1; q_engaged++; }
        }
    }
    // (ljround10, QA lj_z) a lumberjack idle in striking distance of a competitor out there: on his feet within 85 of him
    // (not in the roll's hold, not held), and not on him -- another job, or his plan the wait (55) or none. A spell of 60
    // steps (2 s) is counted -- decided 2026-11-24: half a second is fine, only an extended idle counts (was 15 steps, half
    // a second, from the first requirement, never idle)
    for (int s = c; s < n; s++) {
        if (!match_slots_is_extra(s) || !present(s)) continue;
        Lumberjack* L = &lj[s];
        int idle = 0, who = -1;
        if (free_state(state_of(s)) && !(area(s) & 3))
            for (int k = 0; k < c && !idle; k++) {
                s32 kst = state_of(k);
                if (!present(k) || !on_floor(k) || lc[k].roll == 2 || dist2(s, k) > LJ_STRIKE_NEAR) continue;
                if (!free_state(kst) && kst != 49) continue;   // (reeling from a blow, coming up, in a move, held: in progress)
                int on = (L->mode == LJ_SWARM || L->mode == LJ_ROLL) && L->prey == k;
                if (!on || L->ai_plan == 55 || L->ai_plan == 0) { idle = 1; who = k; }
            }
        if (!idle) { L->idle_run = 0; continue; }
        q_idle_steps++;
        if (L->idle_run < 255) L->idle_run++;
        if (L->idle_run == 60) {
            q_idle_spells++;
            if (q_idle_spells <= 10u) {
                removal_s("lumberjack: IDLE IN REACH -- lumberjack "); removal_num(s); removal_s(" job "); removal_num(L->mode); removal_s(" man "); removal_num(L->prey);
                removal_s(" plan "); removal_num(L->ai_plan); removal_s(" state "); removal_num(state_of(s)); removal_s(", competitor "); removal_num(who);
                removal_s(" state "); removal_num(state_of(who)); removal_s(" roll "); removal_num(lc[who].roll); removal_s(" at "); removal_num((s32)dist2(s, who));
                removal_s(" ("); removal_num((s32)wx(who)); removal_s(", "); removal_num((s32)wz(who)); removal_s(")"); removal_say();
            }
        }
    }
    // the brawls: lumberjacks fight among themselves -- only rivals (the game's own Rival 1-3), a 10% chance each 10 s
    // window with nobody out, for that window
    for (int s = c; s < n; s++) {                    // (a brawl: on till 10 s after they met, 20 s at most)
        if (lj[s].mode != LJ_BRAWL) continue;
        Lumberjack* L = &lj[s];
        if (L->t < 0xFFFF) L->t++;
        if (!L->met && dist1(s, L->prey) < LJ_NEAR) L->met = (u16)L->t;
        if ((L->met && L->t - L->met > LJ_BRAWL_FIGHT) || L->t > LJ_BRAWL_MAX || lj[L->prey].mode != LJ_BRAWL) L->mode = LJ_POST;
    }
    int brawling = 0;
    for (int s = c; s < n; s++) if (lj[s].mode == LJ_BRAWL) brawling = 1;
    if (++lj_brawl_t >= LJ_BRAWL_WIN) {
        lj_brawl_t = 0;
        int pct = qa_lj_brawl >= 0 ? qa_lj_brawl : 10;
        if (!anyone_out && !brawling) {
            q_brawl_rolls++;
            if ((int)(rnd() % 100u) < pct) {
                int pa[64], pb[64], np = 0;
                for (int a = c; a < n; a++) for (int b = a + 1; b < n && np < 64; b++) {
                    if (!match_slots_is_extra(a) || !match_slots_is_extra(b) || !present(a) || !present(b)) continue;
                    if (lj[a].mode != LJ_POST || lj[b].mode != LJ_POST || !on_floor(a) || !on_floor(b)) continue;
                    if (rivals(a, b)) { pa[np] = a; pb[np] = b; np++; }
                }
                if (np) {
                    int i = (int)(rnd() % (u32)np);                  // (a pair at random; then the closest pair, half the time:
                    if (rnd() & 1) { float bd = 1e9f; for (int j = 0; j < np; j++) { float d = dist1(pa[j], pb[j]); if (d < bd) { bd = d; i = j; } } }   //  neighbours fall out more)
                    int a = pa[i], b = pb[i];
                    lj[a].mode = LJ_BRAWL; lj[a].prey = (u8)b; lj[b].mode = LJ_BRAWL; lj[b].prey = (u8)a;
                    lj[a].t = lj[b].t = 0; lj[a].met = lj[b].met = 0;
                    q_brawls++;
                    if (!rivals(a, b)) q_brawl_bad++;
                    removal_s("lumberjack: a brawl -- "); removal_who(static_cast<u16>(rec(a).superstar())); removal_s(" and "); removal_who(static_cast<u16>(rec(b).superstar())); removal_say();
                }
            }
        }
    }
    // QA: at his post, is he still? -- each step a lumberjack is home in POST: a step in any state but standing (lumberjack5:
    // a taunt, a run -- what the play test saw twitching; b1's trace), a taunt begun, a move over 1 unit; (lumberjack3) a state
    // change, a turn that reverses the last one (both over 8 / 4096) -- the measure that saw 0.003 a second and missed it
    for (int s = c; s < n; s++) {
        if (!match_slots_is_extra(s) || !present(s)) continue;
        Lumberjack* L = &lj[s];
        const s32 st = state_of(s), f = rec(s).facing(); float x = wx(s), z = wz(s);
        if (L->mode == LJ_POST && L->home && L->faced) {
            q_post_steps++;
            if (st != L->last_st) q_post_flips++;
            if (st != ST_STANDING) q_post_busy++;
            if (st == ST_TAUNT && L->last_st != ST_TAUNT) q_post_taunts++;
            s32 df = ((f - L->last_f + 2048) & 4095) - 2048;
            if ((df > 8 && L->last_df < -8) || (df < -8 && L->last_df > 8)) q_face_rev++;
            float mvd = fabs_f(x - L->last_x) + fabs_f(z - L->last_z);
            // (ROUND 9: what moved him -- r6's trace, lumberjack_p1_triple: each match's first 12 "moves" were the intro's end
            //  putting each at his post (400-670 in a step: a placement, not a move), and the rest a man standing next to him
            //  (61-84 away: the game's keeping two men apart) pushing him a step at a time -- counted apart, as pushes; his own
            //  moves, with nobody within 90 of him, are what the stillness check counts)
            int pushed = 0;
            if (mvd > 1.0f && mvd <= 50.0f) for (int j = 0; j < n; j++) if (j != s && present(j) && dist2(j, s) < 90.0f) pushed = 1;
            if (mvd > 1.0f && mvd <= 50.0f && pushed) q_post_pushed++;
            if (mvd > 1.0f && mvd <= 50.0f && !pushed) {
                q_post_moves++;
                if ((qa_lj_trace & 8) && q_post_moves <= 60u) {   // (ROUND 9, QA: who moved him -- the nearest man and what he is doing)
                    int o = -1; float od = 1e9f;
                    for (int j = 0; j < n; j++) if (j != s && present(j) && dist1(j, s) < od) { od = dist1(j, s); o = j; }
                    removal_s("ljpost s "); removal_num(s); removal_s(" moved "); removal_num((s32)(10.0f * (fabs_f(x - L->last_x) + fabs_f(z - L->last_z))));
                    removal_s(" x10, st "); removal_num(st); removal_s(" at ("); removal_num((s32)x); removal_s(", "); removal_num((s32)z);
                    removal_s("), the nearest "); removal_num(o); removal_s(" at "); removal_num((s32)od); removal_s(" st "); removal_num(o >= 0 ? state_of(o) : -1);
                    removal_s(" job "); removal_num(o >= c ? lj[o].mode : -1); removal_say();
                }
            }
            L->last_df = (s16)df;
        } else L->last_df = 0;
        L->last_st = (u8)st; L->last_f = f; L->last_x = x; L->last_z = z;
    }
    // (QA: the brawls' hits)
    // (ljrole, ROUND 7: no more targets written here each step (lj_target, rounds 4-6), no facing turned for a roller
    //  waiting by his man (ljtwitch2), none for the first steps after the intro (ljtwitch): a lumberjack's man is set by his
    //  role when it decides a job -- lumberjack_role, at his computer player's choice -- and the game turns him)
    for (int s = c; s < n; s++) {
        if (!match_slots_is_extra(s) || !present(s)) continue;
        const s16 v = rec(s).stamina();
        if (lj[s].mode == LJ_BRAWL && v < lj_brawl_sta[s]) q_brawl_hits++;
        lj_brawl_sta[s] = v;
    }
    if (qa_lj_trace) qa_trace(c, n);                                                           // (QA: the trace, lumberjack5)
    qa_jitter(c, n, 0);                                                                         // (QA: the jitter measure, ljtwitch)
    for (int s = c; s < n; s++) if (match_slots_is_extra(s) && present(s)) health_keep(s);      // (what the next step is checked against)
}

// QA (qa_lj_out): the last competitor walks out of the ring -- to the nearest ropes, out through them (C-up) -- every
// qa_lj_out seconds from 15 s in, as a man who leaves the ring would; the lumberjacks' answer is what the test looks at.
// With qa_lj_esc every other one climbs back in by himself 3 s after he is out (to the nearest side, C-up held: the
// game's own climb), as a player would: the lumberjacks must let him.
// QA probe: makes the last CPU competitor walk out of the ring on a timer and, on alternate
// probes, climb back in by himself.
static void lj_probe(int s, nm::view::AiRecordView ai) {
    Competitor* m = &lc[s];
    int t = match_slots_steps();
    if (!m->probe) {
        if (t < (15 + (int)q_probes * qa_lj_out) * LJ_SECOND || !(area(s) & 1) || state_of(s) != ST_STANDING) return;
        m->probe = 1; m->probe_t = 0; q_probes++;
    }
    if (m->probe == 1) {                             // (out)
        if (!on_floor(s)) {
            if (++m->probe_t > 8 * LJ_SECOND) { m->probe = 0; return; }
            if (!(area(s) & 1)) return;
            float nx, nz, d = way_out(wx(s), wz(s), &nx, &nz);
            ai.buttons_held() = dpad_to(nx, nz);
            ai.buttons_pressed() = d < 40.0f ? B_CUP : 0;
            return;
        }
        if (!(qa_lj_esc && (q_probes & 1))) { m->probe = 0; return; }
        m->probe = 2; m->probe_t = 0; q_esc_probes++;
    }
    // (back in by himself: 3 s out, then to the nearest side and up -- C-up held till he is in)
    if (++m->probe_t > 20 * LJ_SECOND || (area(s) & 1) || m->roll) { m->probe = 0; return; }
    if (m->probe_t < 3 * LJ_SECOND) return;
    float x = wx(s), z = wz(s);
    u16 held = fabs_f(x) >= fabs_f(z) ? (x > 0.0f ? 0x0200 : 0x0100) : (z > 0.0f ? 0x0400 : 0x0800);
    ai.buttons_held() = static_cast<u16>(held | B_CUP);
    ai.buttons_pressed() = (m->probe_t & 7) == 0 ? B_CUP : 0;
}
// ---- ROUND 7 (ljrole, 2026-11-23): the lumberjack, a ROLE of the game's own computer player -------------------------
// The plan, 2026-11-23, after rounds 6 / 6b patched the steering's boundaries one by one: build it into the
// CPU AI as their role, but only in Lumberjack matches so nothing of it reaches other matches; and look at the special
// referee mode, and at wrestlers who interfere in matches: at a certain point they go outside the ring and don't
// return, but stay watching the match, as managers do.
// What the game has (lifted.cpp, read): its computer player's step (run_cpu_step, func_800F03F0) runs the slot's PLAN from
// the plan table 0x80145A10; with no plan (0) it chooses one -- ai_plan_0_choose -> ai_choose_by_place (func_800F0EF0). Two
// roles outside the competitors live in that choice: a man with +0xE9 bit 1 and no run-in under way (+0xF1 bit 1 clear) --
// the run-in man after his run-in -- and a man with +0xE9 bit 0 (placed outside: a manager, a valet) go to
// ai_choose_for_second_man (func_800FD828): on the floor up the aisle the walk down to ringside (plan 71, until z 530),
// by the ring the walk to a corner side by quadrant (plan 72), else NO plan: he stands, turned to his man (+0x08 set to his
// +0x0C), watching. The manager also fights back once punished enough (the AI +0x5E count, +0x80 bits 4 / 8) while his man
// is within 300, then stands off again. The guest referee has no computer role: no plan counts a pin (STATE_guestref.md).
// A lumberjack (+0xE9 8: neither bit) went to the competitors' choosers, which mostly sent him back to the ring for the
// count (plan 33, ai_try_back_to_ring) -- rounds 2-6 held that off by writing his buttons every step.
// Now the role decides WHAT and WHEN at that same point -- when his plan ends (0) or his job changes -- by giving his
// computer player one of the game's own plans; the game carries it out (walking, turning, facing, animation, collision):
//   watch at his post       plan 55 (wait, no buttons), his man the lumberjack across the ring (the second's watch);
//   walk back to his post   plan 60's walk (its step 1 holds +0x10 for +0x18 steps: the D-pad set once a leg), round the
//                           ring by the walkway's corners; arrived: the watch;
//   go to a man outside     plan 48 (the game's walk up to the target), round the ring by a walk leg when the way crosses it;
//   beat him                the game's own attack choice (ai_choose_by_target_situation, func_800F1EA4), its plans into the
//                           ring, onto the apron or the ropes put aside;
//   grab him                plan 1, from the far side of him from the ring (his roller walks there first);
//   pull him up             plan 19, when he lies;
//   throw him in            plan 103 (in the grapple: turned to the ring, walked to the apron, C-up) -- only with the roller
//                           facing the ring: with his back to it the game's throw lands the man OUTSIDE at ring height (the
//                           p1 float of 2026-11-23 16:22: held at (33,0,-341), thrown to (30,90,-588)); else a grapple
//                           move (plan 26) puts him down, and up again from the right side;
//   from behind             R, the pick-up button: the tie-up's break-off turns him to face the roller (the game's way) --
//                           the role's one button, pressed only while a roller holds his man from behind;
//   brawl with a rival      as the beating, at the rival;
//   out of the ring         plan 36 (the game's leave-the-ring), at a lumberjack outside;
//   the intro               plan 71 (the run-in's walk down the aisle), plan 55 to stand a step.
// THE GATE: lumberjack_cpu runs only from slots.c match_slots_cpu with a Lumberjack match's slots live (ms.job
// MS_JOB_LUMBERJACK) and this match set up as one (lj_live), and the role only for its lumberjacks (match_slots_is_extra,
// slot >= the competitors). Competitors and the player: the stock computer player (the one write kept: a computer-played
// competitor in the ring whose man the game made a lumberjack gets his opponent back -- once, when it happens).
// No per-step write of a lumberjack's D-pad, stick, facing or target: the target is set when a job is decided, the place
// and facing once at the intro's end (each put at his post out of sight); R while a roller holds from behind.
#define P_GRAB          1        // ai_plan_1_grapple
#define P_STRIKE        6        // ai_plan_6_strike
#define P_PULL_UP       19       // ai_plan_19_pull_up_lying_target (R by him)
#define P_MOVE          26       // ai_plan_26_grapple_move_input
#define P_LEAVE_RING    36       // ai_plan_36_leave_ring
#define P_APPROACH      48       // ai_plan_48_walk_up_to_target
#define P_WAIT          55       // ai_plan_55_wait_for_target: no buttons, up to 150 steps
#define P_WALK          60       // ai_plan_60_walk_back_along_apron: its step 1 holds +0x10 for +0x18 steps
#define P_WALK_DOWN     71       // ai_plan_71_walk_down_until_z: the D-pad's down (-z) held -- the run-in's walk to ringside
#define P_THROW         103      // ai_plan_103_whip_with_stick
#define LJ_PACE0        3.0f     // a walk's pace a step before his own is measured (world units)
#define LJ_LEG_MIN      12       // a walk leg's steps, at least (a turn back within 1/3 s is a twitch: never sooner)
#define LJ_LEG_MAX      45       // ... and at most (then the way is looked at again)
#define LJ_LEG_STUCK    10       // a leg this many steps old with under a third of his pace's headway: ended
#define LJ_LEG_REST     30       // ... and he stands this long before the next
#define LJ_HOME_NEAR    40.0f    // arrived at his post (walk legs end within a step or two of it)
#define LJ_FIGHT_NEAR   130.0f   // a man this near: the game's own attack choice; farther, the walk up to him
#define LJ_STOP_SHORT   55.0f    // a walk leg to a man ends this short of him (the game's walk up stops at 120: too far to grab)
#define LJ_THROW_FACE   0x2AA    // the throw's C-up: the roller facing at least this far off the ring's middle (60 degrees: out or
                                 //  across) --
#define LJ_THROW_OUT    10.0f    //  and no farther out than his man and this: the game's throw (pair 15 / 16) throws the man OVER
                                 //  the thrower (ljtwitch3's 17 good throws: the roller at the apron edge, 308-335 out, the man as
                                 //  far out or farther, the roller facing out or across; the 2026-11-23 16:22 float: the roller
                                 //  outside his man, facing the ring -- the man thrown outward, at ring height)
// func_800F1EA4 (ai_choose_by_target_situation): invoked via call_ai_choose().
// Nonzero when a wrestler is standing or walking, i.e. able to take a new plan.
static int can_act(s32 st) { return st == ST_STANDING || st == ST_WALKING; }
// Straight-line distance between two slots.
static float dist2(int a, int b) { float dx = wx(a) - wx(b), dz = wz(a) - wz(b); return sqrt_f(dx * dx + dz * dz); }
// his computer player's plan, set as ai_set_plan sets one (the plan, its step and counter cleared, the target's state now,
// the new-plan bits), and run_cpu_step's same-plan count cleared (a plan given anew is a new plan)
// Gives slot s's AI record a new plan the way the game does: step and counter cleared, the
// target's state recorded, the new-plan flag set and the same-plan timer reset.
static void give_plan(int s, nm::view::AiRecordView ai, s32 plan) {
    ai.plan() = plan; ai.plan_step() = 0; ai.plan_substep() = 0;
    const s32 tg = rec(s).target_slot();
    ai.target_state_at_plan() = static_cast<s16>(tg >= 0 && tg < match_slots_count() ? state_of(tg) : 0);
    ai.ai_flags() = static_cast<u8>((static_cast<u8>(ai.ai_flags()) & 0xFCu) | 1u);
    nm::ptr<u16>(nm::addr::cpu_same_plan_timers)[s] = 0u;
    lj[s].given = plan; lj[s].leg_on = 0; lj[s].wr |= LJW_PLAN; q_plans++;
    if (plan == P_THROW) lj[s].hdec |= 1;          // (ljround8, QA: this hold went to the throw in)
}
// his man: set when a job is decided (only on his feet -- in a hold or a move +0x08 is his pair's other man, lumberjack4)
// Changes slot s's target to t when that is a valid, different slot.
static void set_target(int s, int t) {
    if (t < 0 || t == s || t >= match_slots_count() || static_cast<s32>(rec(s).target_slot()) == t) return;
    rec(s).target_slot() = t; lj[s].wr |= LJW_TGT_CPU;
}
// a walk leg: plan 60 at its walking step -- the D-pad toward (tx, tz), one of the eight ways, held for as many steps as
// take him the way's length along it at his pace (LJ_LEG_MIN .. LJ_LEG_MAX); at its end the way is looked at again
// Starts a walk leg toward (tx, tz): plan 60 with a fixed D-pad direction held for a step
// count based on the distance and the walker's pace, limited to `most`.
static void give_leg_n(int s, nm::view::AiRecordView ai, float tx, float tz, int most) {
    Lumberjack* L = &lj[s];
    float x = wx(s), z = wz(s), dx = tx - x, dz = tz - z;
    u16 dp = dpad_to(dx, dz);
    if (!dp) { give_plan(s, ai, P_WAIT); return; }
    float ux = (dp & 0x0100) ? 1.0f : (dp & 0x0200) ? -1.0f : 0.0f, uz = (dp & 0x0800) ? 1.0f : (dp & 0x0400) ? -1.0f : 0.0f;
    if (ux != 0.0f && uz != 0.0f) { ux *= 0.7071f; uz *= 0.7071f; }
    float pace = L->pace > 0.5f ? L->pace : LJ_PACE0;
    int steps = (int)((dx * ux + dz * uz) / pace);
    if (steps < LJ_LEG_MIN) steps = LJ_LEG_MIN; else if (steps > most) steps = most;
    give_plan(s, ai, P_WALK);
    ai.plan_step() = 1; ai.built_buttons() = dp; ai.step_counter() = steps;
    L->leg_on = 1; L->leg_n = (u16)steps; L->leg_t = (u32)match_slots_steps(); L->leg_x = x; L->leg_z = z;
    L->last_dpad = dp; q_legs++;
}
// Walk leg with the default maximum length.
static void give_leg(int s, nm::view::AiRecordView ai, float tx, float tz) { give_leg_n(s, ai, tx, tz, LJ_LEG_MAX); }
#define LJ_CHASE_MAX    30       // a walk leg after a man: at most this long (r4: legs of up to 45 steps went on the way the man
                                 //  had been, past him or into him; r6: at 15 the turns of the walk each re-decision -- the swarm 3/s)
// a leg over (his plan no longer the walk): his pace measured; little headway is a walk blocked (counted toward giving up
// the way home -- ljtwitch's LJ_BLOCK_GIVE)
#define LJ_BLOCK_GIVE   3
// Ends a walk leg: measures the pace achieved; very little headway counts as a blocked walk.
static void leg_over(int s) {
    Lumberjack* L = &lj[s];
    L->leg_on = 0;
    u32 t = (u32)match_slots_steps() - L->leg_t;
    if (t < 6 || t > 200) return;
    float moved = sqrt_f((wx(s) - L->leg_x) * (wx(s) - L->leg_x) + (wz(s) - L->leg_z) * (wz(s) - L->leg_z)), pace = moved / (float)t;
    float was = L->pace > 0.5f ? L->pace : LJ_PACE0;
    if (pace < 0.3f * was) { q_blocked++; if (L->blocks < 255) L->blocks++; if (L->mode == LJ_POST) L->direct = 1; return; }
    L->blocks = 0;
    if (pace > 1.0f && pace < 8.0f) L->pace = 0.5f * was + 0.5f * pace;
}
// the next point of a walk to (tx, tz) that is not a post: there, or by the walkway's corner that clears the ring
// Next waypoint to a point that is not a post: the point itself, or the walkway corner that
// avoids crossing the ring.
static void round_ring(int s, float x, float z, float tx, float tz, float* nx, float* nz) {
    *nx = tx; *nz = tz;
    if (!crosses_ring(x, z, tx, tz)) return;
    Lumberjack* L = &lj[s];
    float best = 1e9f;
    for (int k = 0; k < 4; k++) {
        float qx = (k & 1) ? LJ_CORNER : -LJ_CORNER, qz = (k & 2) ? LJ_CORNER : -LJ_CORNER, dq = fabs_f(qx - x) + fabs_f(qz - z);
        if (dq < 40.0f) { L->corner = (u8)(k + 1); continue; }
        if (crosses_ring(x, z, qx, qz)) continue;
        float d = dq + fabs_f(tx - qx) + fabs_f(tz - qz);
        if (d < best) { best = d; *nx = qx; *nz = qz; }
    }
}
// the man a lumberjack at his post watches: the lumberjack across the ring while he stands at his post, else another who
// does (lumberjack4 / ljtwitch: the game turns a standing man to his target, so the man watched must stand still)
// The lumberjack slot s should watch from his post (one who stands still at his own post), or -1.
static int watch_target(int s, int c) {
    Lumberjack* L = &lj[s];
    if (!still_at_post(L->across)) {
        int best = -1; float bd = 1e9f;
        for (int o = c; o < match_slots_count(); o++) {
            if (o == s || !still_at_post(o)) continue;
            float d = fabs_f(lj[o].px + L->px) + fabs_f(lj[o].pz + L->pz);
            if (d < bd) { bd = d; best = o; }
        }
        if (best >= 0) L->across = (u8)best;
    }
    return L->across != s ? L->across : -1;
}
// the plans a lumberjack's fight on the floor never takes from the game's choice: into the ring or onto the apron, off the
// ropes or the turnbuckle, the weapon hunt, the second's walks, the cage and ladder -- the role's beating is on the floor
// Returns 1 for AI plans a lumberjack fighting on the floor must not take from the game's
// chooser (entering the ring, ropes, weapons, and similar).
static int put_aside(s32 p) {
    switch (p) {
    case 4: case 5: case 33: case 34: case 35: case 36: case 51: case 57: case 58: case 60: case 62: case 63: case 64:
    case 65: case 66: case 67: case 71: case 72: case 87: case 88: case 89: case 90: case 91: case 92: case 101:
    case 102: case 103: case 104: case 113: case 116: case 118: return 1;
    case 32: case 48: return 1;   // (the wait-and-watch and the walk up, in a fight on the floor: a walk leg or a strike instead --
                                  //  r1's trace, the swarm's most jittery plans: standing turned to a moving man, the walk up's
                                  //  eight-way D-pad toward him every step)
    default: return p >= 121;
    }
}
static void go_to(int s, nm::view::AiRecordView ai, int k);
static int mate_in_way(int s, int k);
// (ljround8, 2026-11-23: the lumberjacks attacked too little and must be more aggressive) the game's
// own choices that are no attack -- guarding, backing off, sidestepping, taunting, waiting, walking about, running off: on
// a competitor out there the lumberjack attacks instead
// Returns 1 for the game's non-attacking plans (guarding, backing off, taunting, waiting).
static int passive_plan(s32 p) {
    switch (p) {
    case 7: case 21: case 27: case 28: case 32: case 38: case 39: case 40: case 41: case 42: case 44: case 45: case 46: case 47:
    case 48: case 49: case 50: case 55: case 69: case 86: case 93: case 95: case 113: case 114: case 131: case 137: return 1;
    default: return 0;
    }
}
// the plans that take hold of the man (a grab, a grab of a runner, a timed grab, the grab and follow-up)
// Returns 1 for the AI plans that grab the target.
static int grab_plan(s32 p) { return p == P_GRAB || p == 2 || p == 16 || p == 17 || p == 18 || p == 43; }
// (ljround9, 2026-11-24: the regular back grapple must stay -- a lumberjack fighting a man
// on the outside may back grapple him, as in the regular game; and the CPUs may do
// whatever moves they like) round 8's gates on where and how a lumberjack may grab or do a move -- only from in front of the
// man, no grab or move with a man's place bits stale, grapple moves only 370-450 out and not on the aisle's side -- are gone:
// he grabs, from the front or behind, and does the game's own moves, anywhere, as any computer player. Why a move by the
// barricade, the aisle or the apron's edge left a man at ring height: movex.c keep_place (ROUND 9) -- an imported move's
// animation that ends on the mat, in any match.
// an attack on a competitor near him, the role's own: lying -- the game's strike at a man down (22); on his feet, now and
// then a grab, from wherever he stands (the hold's throw or grapple move follows: role_grapple), else a strike
// (ljround10) a man a blow can land on: on his feet, lying, coming up -- reeling from a blow (45), in a move, held: not
// (r8's trace: three quarters of the lumberjacks' strikes begun on a man out there were on a man reeling or in a move, and
// one in ten of those landed; swung round a reeling man, they landed on each other -- 24-42 lumberjack-on-lumberjack hits a match)
// (r10: coming up off the mat, 50, he can't be hit either -- 2 of 54 blows begun on a man lying or rising landed)
// Nonzero when a blow can land on slot k: on his feet, or in state 49.
static int hittable(int k) { s32 st = state_of(k); return free_state(st) || st == 49; }
// (ljround10) his own man not to be had this moment, or a walk under way: another competitor out there in reach whom a blow
// can land on gets one meanwhile -- his target his for the blow, back to his own man once it is over (r11's trace: a
// swarm lumberjack waiting by his man reeling, the other competitor standing 58-79 from him; a roller's walk leg past him)
// (ljround10) a blow at another competitor (strike_other) still under way: his plan the strike, his target not his own man --
// left to the game while he swings or closes; standing there 20 steps with it (r14's stage_raw trace: a roller 47 from the
// other man, plan 6, on his feet 4 s -- the plan never swung) it is decided again
// Returns 1 while a strike aimed at a competitor other than k is still in progress and should
// be left alone; after 20 standing steps it gives up and returns 0.
static int other_blow_on(int s, s32 plan, int fresh, int k) {
    Lumberjack* L = &lj[s];
    if (fresh || static_cast<s32>(rec(s).target_slot()) == k || (plan != P_STRIKE && plan != 22) || (L->given != P_STRIKE && L->given != 22)) { L->ostand = 0; return 0; }
    if (!free_state(state_of(s))) { L->ostand = 0; return 1; }
    if (++L->ostand < 20) return 1;
    L->ostand = 0; return 0;
}
// Looks for another competitor on the floor within striking range whom a blow can land on,
// targets him and gives the strike plan. Returns 1 if one was found.
static int strike_other(int s, nm::view::AiRecordView ai, int k) {
    int c = match_slots_competitors(); if (c > 4) c = 4;
    for (int j = 0; j < c; j++) {
        if (j == k || !present(j) || !on_floor(j) || !hittable(j) || lc[j].roll == 2 || dist2(s, j) > LJ_STRIKE_NEAR || mate_in_way(s, j)) continue;
        set_target(s, j); give_plan(s, ai, state_of(j) == 49 ? 22 : P_STRIKE); q_struck_other++;
        return 1;
    }
    return 0;
}
// (ljround10) the backstop's blow: his own man first, if a blow can land on him now, then another in reach
// Strikes the lumberjack's own man k if possible, otherwise another competitor in reach.
static int strike_any(int s, nm::view::AiRecordView ai, int k) {
    if (k >= 0 && k < match_slots_competitors() && k < 4 && present(k) && on_floor(k) && hittable(k) && lc[k].roll != 2 &&
        dist2(s, k) <= LJ_STRIKE_NEAR && !mate_in_way(s, k)) {
        set_target(s, k); give_plan(s, ai, state_of(k) == 49 ? 22 : P_STRIKE); return 1;
    }
    return strike_other(s, ai, k);
}
// The role's own attack on the lumberjack's man: walk closer if far, strike a downed man,
// sometimes grab a standing one, otherwise strike.
static void attack_now(int s, nm::view::AiRecordView ai, float d) {
    int k = lj[s].prey;
    if (d > LJ_STRIKE_NEAR) { go_to(s, ai, k); return; }
    if (k < match_slots_competitors() && !hittable(k)) { if (strike_other(s, ai, k)) return; q_held_blow++; give_plan(s, ai, P_WAIT); return; }   // (ljround10: the next blow once he can take it)
    if (mate_in_way(s, k)) { q_mate_way++; go_to(s, ai, k); return; }   // (ljround10: a fellow lumberjack in the way: his side first)
    if (static_cast<s32>(ai.target_situation()) == 15) { give_plan(s, ai, 22); return; }
    if (free_state(state_of(k)) && d <= LJ_GRAB_NEAR + 10.0f && (rnd() % 100u) < 40u) { give_plan(s, ai, P_GRAB); return; }
    give_plan(s, ai, P_STRIKE);
}
// the game's own attack choice for his man (near), asked as ai_plan_0_choose would ask: what it picks is his plan from the
// next step (this step's buttons are left as they were: the choice is not acted on twice)
// Asks the game's attack chooser for a plan against the lumberjack's man, keeping this step's
// buttons, and replaces unsuitable or passive choices with the role's own attack or approach.
static void choose_attack(int s, nm::view::AiRecordView ai, float d) {
    if (lj[s].prey < match_slots_competitors() && !hittable(lj[s].prey)) { if (strike_other(s, ai, lj[s].prey)) return; q_held_blow++; give_plan(s, ai, P_WAIT); return; }   // (ljround10)
    if (lj[s].prey < match_slots_competitors() && mate_in_way(s, lj[s].prey)) { q_mate_way++; go_to(s, ai, lj[s].prey); return; }   // (ljround10)
    const u16 h = ai.buttons_held(), p = ai.buttons_pressed();
    const u8 sx = static_cast<u8>(ai.stick_x()), sy = static_cast<u8>(ai.special_byte_13());
    ai.plan() = 0;
    call_ai_choose(); q_chooser++;
    ai.buttons_held() = h; ai.buttons_pressed() = p; ai.stick_x() = static_cast<s8>(sx); ai.special_byte_13() = static_cast<s8>(sy);
    const s32 plan = ai.plan();
    int comp = lj[s].prey < match_slots_competitors();
    // (ljround8) on a competitor: no standing off -- the role's attack instead of the game's wait, guard, taunt or walk
    if (comp && (plan == 0 || put_aside(plan) || passive_plan(plan))) { if (plan) q_passive_vetoed++; ai.plan() = 0; attack_now(s, ai, d); return; }
    if (plan == 0 || put_aside(plan)) { if (plan) q_vetoed++; if (d > 100.0f) go_to(s, ai, lj[s].prey); else give_plan(s, ai, P_STRIKE); return; }
    lj[s].given = plan; lj[s].leg_on = 0; lj[s].wr |= LJW_PLAN; q_plans++;
    nm::ptr<u16>(nm::addr::cpu_same_plan_timers)[s] = 0u;
}
// to a man on the floor: a walk leg toward him, ending LJ_STOP_SHORT short of him, or round the ring when the way crosses it
// (r1: the game's walk up (plan 48) holds its eight-way D-pad toward him every step -- a zigzag, 3 jitter events a second)
// (ljround10) the lumberjacks on one competitor out there come at him from different sides: his place among them (by slot)
// picks his side -- the first from straight out of the ring, the next two a quarter-turn and more either way, a fourth from
// the ring's side when there is floor there. r2's trace (lumberjack_p1, lockstep): coming all from outside, in a file,
// their strikes landed on each other -- 50 lumberjack-on-lumberjack hits in a match against 23 on the man, and 31-36% of
// their steps on a man spent down or hit themselves
// Position of lumberjack s among the lumberjacks already on competitor k (used to spread them round him).
static int mate_rank(int s, int k) {
    int r = 0, n = match_slots_count(), c = match_slots_competitors();
    for (int t = c; t < n && t < s; t++) if ((lj[t].mode == LJ_SWARM || lj[t].mode == LJ_ROLL) && lj[t].prey == k && present(t)) r++;
    return r;
}
// Point near competitor k that lumberjack s should walk to, on a side chosen by his rank.
static void side_spot(int s, int k, float* nx, float* nz) {
    float mx = wx(k), mz = wz(k), ox, oz;
    float ax = fabs_f(mx), az = fabs_f(mz);                 // (straight out of the ring from him: the nearer side's normal)
    if (ax >= az) { ox = mx >= 0.0f ? 1.0f : -1.0f; oz = 0.0f; } else { ox = 0.0f; oz = mz >= 0.0f ? 1.0f : -1.0f; }
    static const float cs[4] = { 1.0f, -0.17f, -0.17f, -1.0f }, sn[4] = { 0.0f, 0.985f, -0.985f, 0.0f };   // (0, +-100, 180 degrees)
    int r = mate_rank(s, k) & 3;
    if (r == 3 && ring_d(k) < LJ_APRON + LJ_STOP_SHORT + 20.0f) r = (s & 1) ? 1 : 2;   // (no floor on the ring's side)
    float dx = ox * cs[r] - oz * sn[r], dz = ox * sn[r] + oz * cs[r];
    *nx = mx + dx * LJ_STOP_SHORT; *nz = mz + dz * LJ_STOP_SHORT;
}
// (ljround10) a fellow lumberjack between him and his man, in the way of his strike: within 45 of the line to the man and
// nearer than the man
// Returns 1 when another lumberjack stands between s and k, close to the line between them.
static int mate_in_way(int s, int k) {
    float sx = wx(s), sz = wz(s), dx = wx(k) - sx, dz = wz(k) - sz, d = sqrt_f(dx * dx + dz * dz);
    if (d < 1.0f) return 0;
    int n = match_slots_count(), c = match_slots_competitors();
    for (int t = c; t < n; t++) {
        if (t == s || !present(t) || !match_slots_is_extra(t)) continue;
        float tx = wx(t) - sx, tz = wz(t) - sz, along = (tx * dx + tz * dz) / d;
        if (along <= 0.0f || along >= d) continue;
        float off = fabs_f(tx * dz - tz * dx) / d;
        if (off < 45.0f) return 1;
    }
    return 0;
}
// Starts a walk leg toward slot k, round the ring if needed, stopping short of him or at a side spot.
static void go_to(int s, nm::view::AiRecordView ai, int k) {
    float x = wx(s), z = wz(s), nx, nz, mx = wx(k), mz = wz(k);
    round_ring(s, x, z, mx, mz, &nx, &nz);
    if (nx == mx && nz == mz) {
        if (k < match_slots_competitors() && (lj[s].mode == LJ_SWARM || lj[s].mode == LJ_ROLL) && on_floor(k)) side_spot(s, k, &nx, &nz);
        else {
            float dx = mx - x, dz = mz - z, d = sqrt_f(dx * dx + dz * dz);
            if (d > LJ_STOP_SHORT + 1.0f) { nx = mx - dx * LJ_STOP_SHORT / d; nz = mz - dz * LJ_STOP_SHORT / d; }
        }
    }
    give_leg_n(s, ai, nx, nz, LJ_CHASE_MAX);
}
// his facing off a way (0..2048)

// at his post or on his way back to it
// Job "post": waits at the post watching a still lumberjack, or walks back to it leg by leg.
static void role_post(int s, nm::view::AiRecordView ai, s32 plan, int fresh, int c) {
    Lumberjack* L = &lj[s];
    float x = wx(s), z = wz(s), d = fabs_f(L->px - x) + fabs_f(L->pz - z);
    if (L->home) { if (d > LJ_HOME_LEAVE) L->home = 0; }
    else if (d <= LJ_HOME_NEAR) { L->home = 1; L->direct = 0; L->corner = 0; L->blocks = 0; }
    if (L->home || L->blocks >= LJ_BLOCK_GIVE) {     // (there -- or his way home blocked again and again: he stays where he is)
        int a = watch_target(s, c);
        int changed = a >= 0 && static_cast<s32>(rec(s).target_slot()) != a;
        if (changed) set_target(s, a);
        if (fresh || changed || plan != P_WAIT) give_plan(s, ai, P_WAIT);
        L->faced = (u8)L->home;
        return;
    }
    L->faced = 0;
    if (!fresh && plan == P_WALK && L->given == P_WALK) return;   // (a leg on its way)
    if (L->bwait && plan == P_WAIT && !fresh) return;               // (a moment after a walk that made no headway)
    // (his man on his way home: the still lumberjack he will watch -- a stick walk faces the man, and with the man he had
    //  been after, moving, his face and his walk files swung each step: r7's lumberjack_twitch5 match 1, 4.7 events a second)
    { int a = watch_target(s, c); if (a >= 0) set_target(s, a); }
    float nx, nz; next_point(s, x, z, L->px, L->pz, &nx, &nz);
    give_leg(s, ai, nx, nz);
}
// the swarm's man, or a brawl's rival: to him, then the game's own fight
// Job "swarm" or "brawl": keeps the lumberjack's man as target, approaches, and lets the game's fight run.
static void role_fight(int s, nm::view::AiRecordView ai, s32 plan, int fresh) {
    Lumberjack* L = &lj[s];
    int k = L->prey;
    if (k >= match_slots_count() || !present(k)) return;
    float d = dist2(s, k);
    if (other_blow_on(s, plan, fresh, k)) return;   // (a blow at another, under way)
    if (fresh || static_cast<s32>(rec(s).target_slot()) != k) {
        // (ljround10: his man again -- the game makes whoever hit him his target, a fellow lumberjack's stray blow too -- and
        //  at him at once when he is in reach, not a walk leg first: r3's trace, 30-119 lumberjack-on-lumberjack hits a match)
        int was_mate = !fresh;
        set_target(s, k);
        if (was_mate && k < match_slots_competitors() && d <= LJ_STRIKE_NEAR && !mate_in_way(s, k) && !crosses_ring(wx(s), wz(s), wx(k), wz(k))) { choose_attack(s, ai, d); return; }
        go_to(s, ai, k); return;
    }
    // (ljround10) arrived: a walk leg or the rest after one that brought him within reach of a competitor out there, his way
    // clear -- the attack now, not the rest of the leg (r2's trace: 19-20% of the lumberjacks' steps on a man on walk legs,
    // 6-10% waiting, 8-9% on their feet within 85 of him with no attack under way)
    int reach = k < match_slots_competitors() && d <= LJ_STRIKE_NEAR && !mate_in_way(s, k) && !crosses_ring(wx(s), wz(s), wx(k), wz(k));
    if (plan == P_WALK && L->given == P_WALK && !reach) { if (k < match_slots_competitors()) strike_other(s, ai, k); return; }  // (a leg round the ring, or up to him)
    if (L->bwait && plan == P_WAIT && !reach) return;            // (a moment after a walk that made no headway)
    if (plan == P_WAIT && k >= match_slots_competitors()) return; // (a brawl's wait: the game's)
    if (plan != 0 && plan != P_WALK && plan != P_WAIT && !put_aside(plan)) return; // (the game's fight goes on)
    if (d > LJ_FIGHT_NEAR || crosses_ring(wx(s), wz(s), wx(k), wz(k))) { go_to(s, ai, k); return; }
    choose_attack(s, ai, d);
}
// the roller (lumberjack4-6's roll-in: WHEN is lumberjack_step's): to his man (a walk leg, round the ring if need be), then
// the game's grab (plan 1); lying, the game's pull up (plan 19); else he waits by him (plan 55). The hold and the throw are
// role_grapple's: the game's throw-in walks the pair to the apron itself (plan 103), so no side of the man is chosen here
// (r1 sent the roller round to the far side of his man first: the geometry of the float, and the dance round him)
// Job "roll": the roller walks to his man and grabs him (pulling him up first if he lies),
// striking instead while the man cannot be grabbed.
static void role_roll(int s, nm::view::AiRecordView ai, s32 plan, int fresh) {
    Lumberjack* L = &lj[s];
    int k = L->prey;
    if (k >= 4 || !present(k)) return;
    Competitor* m = &lc[k];
    if (other_blow_on(s, plan, fresh, k)) return;   // (a blow at another, under way)
    if (fresh || static_cast<s32>(rec(s).target_slot()) != k) { set_target(s, k); fresh = 1; }
    if (m->roll != 1) {                                             // (his man sent in by himself: he stands by --
        // (ljround10: in reach, at him all the same -- never idle in striking distance; r6: the roller standing by a
        //  man stuck walking up the aisle, his walk in (roll 3) under way)
        if (dist2(s, k) <= LJ_STRIKE_NEAR && !mate_in_way(s, k) && hittable(k)) {
            if (plan != P_STRIKE || L->given != P_STRIKE) give_plan(s, ai, state_of(k) == 49 ? 22 : P_STRIKE);
            return;
        }
        if (plan != P_WAIT) give_plan(s, ai, P_WAIT); return;
    }
    if (!fresh && plan == P_WALK && L->given == P_WALK) { strike_other(s, ai, k); return; }   // (a leg on its way -- a blow at another in reach)
    if (L->bwait && plan == P_WAIT && !fresh) {                     // (a moment after a walk that made no headway --
        // ljround10, r14's SmackDown stage trace: the roller 79-84 from his man on the stage, his walk to him making no headway,
        // waiting there 1 s and more: in reach, a blow at him meanwhile; else at another in reach)
        if (dist2(s, k) <= LJ_STRIKE_NEAR && hittable(k) && !mate_in_way(s, k)) give_plan(s, ai, state_of(k) == 49 ? 22 : P_STRIKE);
        else strike_other(s, ai, k);
        return;
    }
    if (!fresh && (plan == P_GRAB || plan == P_PULL_UP) && plan == L->given) return;   // (the game at it)
    float d = dist2(s, k);
    if (d > LJ_ROLL_NEAR || crosses_ring(wx(s), wz(s), wx(k), wz(k))) { go_to(s, ai, k); return; }
    if (free_state(state_of(k))) {
        if (d <= LJ_GRAB_NEAR) {
            // (ljround9: the game's grab from wherever he stands -- from behind it is the game's rear grapple, as any
            //  computer player's; role_grapple then decides the hold: the throw, turned to the front first, or a move)
            give_plan(s, ai, P_GRAB); if (m->threw < 255) m->threw++; return;
        }
        go_to(s, ai, k); return;                                   // (up to him)
    }
    if (static_cast<s32>(ai.target_situation()) == 15) { give_plan(s, ai, P_PULL_UP); return; }   // (lying: the game's pull up -- R by him)
    // (rising, reeling: ljround10 -- at him, not waiting by him: r6's trace, the roller standing (plan 55) within 46-72 of a man
    //  reeling or rising: never idle in striking distance. A strike while he can't be grabbed; the grab once he is up)
    if (d <= LJ_STRIKE_NEAR && !mate_in_way(s, k) && hittable(k)) { if (plan != P_STRIKE || fresh || L->given != P_STRIKE) give_plan(s, ai, P_STRIKE); return; }
    if (strike_other(s, ai, k)) return;   // (ljround10, r8: a roller standing by his man, the other man lying 63 from him)
    if (plan != P_WAIT || fresh) give_plan(s, ai, P_WAIT);           // (reeling, in a move, a mate in the way: he waits by him)
}
// his distance out from the ring, as the apron sees it (the larger of |x|, |z|)
// holding a man in a grapple (state 81)
#define LJ_THROW_PCT    60                // (ljround8: the throw into the ring about 60% of the time,
                                          //  a grapple move for damage about 40% of the time)
// Decides what a lumberjack does while holding a man: turn a hold from behind to the front
// with R, choose between throwing him into the ring and a grapple move, or whip him toward
// the ring when on the ramp or stage.
static void role_grapple(int s, nm::view::AiRecordView ai, s32 plan) {
    Lumberjack* L = &lj[s];
    int c = match_slots_competitors(); if (c > 4) c = 4;
    // (ljround8: the man held is his target -- in a hold +0x08 is the pair's other man -- not always the one the job was for:
    //  r26's trace, a swarm lumberjack after competitor 0 grabbed competitor 2 (the tornado tag's other CPU man, who had come
    //  for him), and none of the hold's rules saw it: the game's own move ran, by the ramp's foot (the float). The job takes
    //  the man held)
    {   const s32 tg = rec(s).target_slot();
        if ((L->mode == LJ_SWARM || L->mode == LJ_ROLL) && tg >= 0 && tg < c && tg != L->prey && state_of(tg) == ST_GRAPPLED && dist1(s, tg) < 120.0f) {
            if (L->mode == LJ_ROLL) L->mode = LJ_SWARM;          // (a roller of another man: the roll is not this hold's)
            L->prey = (u8)tg; L->seen = (u16)(L->mode << 8 | tg);
        }
    }
    int k = L->prey;
    // (ROUND 9) the throw decided for a hold from behind: the turn first -- R over whatever the game's plan pressed (r6's
    //  trace: a swarm lumberjack's hold from behind, the throw decided, and the game's own plan 112 pressing C-up, the
    //  shoulder lift, the same step). The roll goes on as below once he holds him from the front
    //  (r7: not by the distance -- the hold's man is his target, +0x08; the pair slides together over the hold's first steps
    //  and turns round each other in R's turn, 120 apart and more: the same plan 112 pressed C-up then)
    const s32 hk = rec(s).target_slot();
    if ((L->hdec & 2) && (static_cast<s32>(rec(s).grab_flags()) & LJ_GRAB_BEHIND) && hk >= 0 && hk < c) {
        if (state_of(hk) == ST_GRAPPLED && !(L->mode == LJ_ROLL && lc[hk].roll == 2 && lc[hk].roller == s)) {   // (his roll, as below)
            Competitor* m = &lc[hk]; int n = match_slots_count();
            for (int t = c; t < n; t++) if (t != s && lj[t].mode == LJ_ROLL && lj[t].prey == hk) lj[t].mode = LJ_POST;
            L->mode = LJ_ROLL; L->prey = (u8)hk; L->seen = (u16)(LJ_ROLL << 8 | hk);
            if (m->roll == 0) q_sends++;
            if (m->roll != 2) { m->roll = 2; m->rt = 0; m->threw = 0; q_grabbed++; }
            m->roller = (u8)s; m->roller2 = 0xFF; m->tdec = 1;
        }
        ai.buttons_held() = B_R;
        ai.buttons_pressed() = (match_slots_steps() & 3) == 0 || !(L->hdec & 8) ? B_R : 0;
        L->hdec |= 8; L->wr |= LJW_BUTTONS; q_r_steps++;
        return;
    }
    // (ROUND 9) any lumberjack on a man (the swarm's, the roller's) holding a competitor -- from the front or from behind, as
    // the game's grab made it -- decides once a hold, at its start: the throw in (LJ_THROW_PCT) or the game's own grapple move
    // (plan 26, the game's choice: from behind its rear grapple moves). The throw makes him the man's roller (the roll's hold:
    // lumberjack_step waits it out and sees him in); held from behind, the throw turns him first (R, below: rear ->
    // R -> front), and stays decided for this roll (tdec) through the turn and the grab again from the front. The move puts the
    // man down, and the next attempt takes him again. No place is ruled out: a move anywhere is the game's (round 8's move
    // zone and its let-go with R are gone, 2026-11-24).
    if ((L->mode == LJ_SWARM || L->mode == LJ_ROLL) && k < c && state_of(k) == ST_GRAPPLED && dist1(s, k) < 120.0f) {
        Competitor* m = &lc[k];
        if (!(L->hdec & 6)) {
            if (L->mode == LJ_ROLL && m->tdec && m->roll >= 1) L->hdec |= 2;   // (this roll's throw, decided before the turn)
            else {
                // (the split kept to it, not left to chance: a grapple move whenever the moves so far would stay within
                //  100 - LJ_THROW_PCT % with it -- throw, throw, move, throw, move ...; r17 / r18 drew it at random: 6 throws
                //  in 7 holds a match)
                int move = (lj_dec_m + 1u) * 100u <= (lj_dec_t + lj_dec_m + 1u) * (100u - LJ_THROW_PCT);
                if (move) { lj_dec_m++; q_dec_move++; } else { lj_dec_t++; q_dec_throw++; }
                L->hdec |= move ? 4 : 2;
            }
        }
        if ((L->hdec & 2) && !(L->mode == LJ_ROLL && m->roll == 2 && m->roller == s)) {
            int n = match_slots_count();
            for (int t = c; t < n; t++) if (t != s && lj[t].mode == LJ_ROLL && lj[t].prey == k) lj[t].mode = LJ_POST;
            L->mode = LJ_ROLL; L->prey = (u8)k; L->seen = (u16)(LJ_ROLL << 8 | k);
            if (m->roll == 0) q_sends++;
            if (m->roll != 2) { m->roll = 2; m->rt = 0; m->threw = 0; q_grabbed++; }
            m->roller = (u8)s; m->roller2 = 0xFF;
            if (!lj_engaged[s]) { lj_engaged[s] = 1; q_engaged++; }
        }
        if (L->hdec & 2) m->tdec = 1;
        if (L->hdec & 4) {                                      // (the grapple move: the game's own, the man down)
            if (plan == P_THROW || plan == 102) q_throw_vetoed++;
            if (plan != P_MOVE || L->given != P_MOVE) give_plan(s, ai, P_MOVE);
            return;
        }
    }
    int roller = L->mode == LJ_ROLL && k < 4 && lc[k].roll >= 1 && state_of(k) == ST_GRAPPLED && dist1(s, k) < 120.0f;
    if (!roller) {          // (a brawl lumberjack's grapple, or one from behind: the game's own move -- never its throw-in, the roller's)
        if (plan == P_THROW || plan == 102) { give_plan(s, ai, P_MOVE); q_throw_vetoed++; }
        return;
    }
    if (static_cast<s32>(rec(s).grab_flags()) & LJ_GRAB_BEHIND) {
        // (lumberjack5: a lumberjack in a back grapple turns the opponent to a front grapple first --
        //  R, the pick-up button: the tie-up's break-off turns him round to face the roller and lets him go; grabbed again
        //  at once from the front. The role's one button: pressed only while he holds his man from behind, over what the
        //  grapple's own plan would press -- never C-up, the shoulder lift)
        ai.buttons_held() = B_R;
        ai.buttons_pressed() = (match_slots_steps() & 3) == 0 ? B_R : 0;
        L->wr |= LJW_BUTTONS; q_r_steps++;
        return;
    }
    Competitor* m = &lc[k];
    if (raised(k) || raised(s)) {
        // (ljround10, 2026-11-24: on the stage the lumberjack grappled the man to carry him to the ring, which is far too
        //  slow; on the ramp or the stage he Irish-whips him back toward the ring
        //  area) the throw in, on the ramp or the stage, is the game's whip toward the ring: the stick toward the ring's middle
        //  and C-up in the hold -- what the game's own whip plan (103) presses once lined up, without its walk to the apron.
        //  The man runs off down toward the ring; the floor's roll-in takes over there
        if (plan != P_THROW || L->given != P_THROW) { give_plan(s, ai, P_THROW); if (m->threw < 255) m->threw++; if (m->threw == 1) q_throws++; }
        ai.buttons_held() = static_cast<u16>(dpad_to(-wx(k), -wz(k)) | B_CUP);
        ai.buttons_pressed() = (match_slots_steps() & 3) == 0 ? B_CUP : 0;
        L->wr |= LJW_BUTTONS;
        if (!(L->hdec & 16)) { L->hdec |= 16; q_raised_whips++; }
        return;
    }
    if (plan == P_THROW) {
        // (its C-up comes at step 3, after the walk to the apron and the line-up: only from the throw's own geometry -- the
        //  roller no farther out than his man (LJ_THROW_OUT) and facing out or across (LJ_THROW_FACE). Else no throw: a grapple
        //  move puts the man down, and the next attempt takes him again)
        if (static_cast<s32>(ai.plan_step()) >= 3) {
            s32 face = off_way(s, facing_to(-wx(s), -wz(s)));
            if (ring_d(s) > ring_d(k) + LJ_THROW_OUT || face < LJ_THROW_FACE) {
                give_plan(s, ai, P_MOVE);
                q_throw_refused++;
                removal_s("lumberjack: the roll-in: the throw refused at its C-up -- roller "); removal_num(s); removal_s(" "); removal_num((s32)ring_d(s));
                removal_s(" out, his man "); removal_num((s32)ring_d(k)); removal_s(", facing "); removal_num(face); removal_s(" off the ring's middle (a grapple move instead)"); removal_say();
            }
        }
        return;
    }
    if (plan == P_MOVE && L->given == P_MOVE) return;
    if (m->rt > LJ_HOLD_MAX - 2 * LJ_SECOND) {   // (held too long: his own move ends it)
        give_plan(s, ai, P_MOVE);
        return;
    }
    give_plan(s, ai, P_THROW);                                   // (the game's throw-in: to the apron, lined up, C-up)
    if (m->threw < 255) m->threw++;
    if (m->threw == 1) q_throws++;
}
// out of the ring or off the apron: the game's leave-the-ring (plan 36) at a lumberjack outside
// Job "exit": a lumberjack in the ring or on the apron leaves through the game's leave-ring plan.
static void role_exit(int s, nm::view::AiRecordView ai, s32 plan, int fresh, int c) {
    int best = -1; float bd = 1e9f;
    for (int o = c; o < match_slots_count(); o++) {
        if (o == s || !match_slots_is_extra(o) || !present(o) || !on_floor(o)) continue;
        float d = dist2(o, s);
        if (d < bd) { bd = d; best = o; }
    }
    if (best >= 0 && (fresh || plan != P_LEAVE_RING)) set_target(s, best);
    if (fresh || plan != P_LEAVE_RING) give_plan(s, ai, P_LEAVE_RING);
}
// the role, after his computer player's step (its plan run, its buttons out): when his plan has ended or his job changed,
// the next plan -- from the next step it runs, the game's
// The lumberjack's role, run after his AI step: ends stalled walk legs, then gives the next
// plan according to his job once his current plan has finished or the job changed.
static void lumberjack_role(s32 s, nm::view::AiRecordView ai) {
    Lumberjack* L = &lj[s];
    int c = match_slots_competitors();
    const s32 st = state_of(s), plan = ai.plan();
    q_role_steps++;
    if (!lj_role_said) {
        lj_role_said = 1;
        removal_s("lumberjack: the role is on (a Lumberjack match; lumberjacks in slots "); removal_num(c); removal_s(" to "); removal_num(match_slots_count() - 1);
        removal_s("; role steps outside a Lumberjack match so far "); removal_num((s32)lj_role_outside); removal_s(")"); removal_say();
    }
    if (L->bwait) L->bwait--;
    if (L->leg_on && (plan != P_WALK || L->given != P_WALK)) leg_over(s);
    else if (L->leg_on && can_act(st) && (u32)match_slots_steps() - L->leg_t >= LJ_LEG_STUCK) {
        // (a leg that makes no headway -- into a wall, the barricade, a man -- ends at once, and he stands a moment: r7's
        //  twitch5 match 1, a walk home on the spot into the aisle's wall for 33 steps, the walk file playing)
        float mx = wx(s) - L->leg_x, mz = wz(s) - L->leg_z, t = (float)((u32)match_slots_steps() - L->leg_t);
        float pace = L->pace > 0.5f ? L->pace : LJ_PACE0;
        if (sqrt_f(mx * mx + mz * mz) < 0.3f * pace * t) { leg_over(s); L->bwait = LJ_LEG_REST; give_plan(s, ai, P_WAIT); return; }
    }
    u16 key = (u16)(L->mode << 8 | L->prey);
    int fresh = key != L->seen;
    if (L->mode == LJ_PARKED || L->mode == LJ_GONE) { L->seen = key; if (plan != P_WAIT) give_plan(s, ai, P_WAIT); return; }
    if (L->mode == LJ_INTRO) {      // (down the ramp: the run-in's walk; standing a step when close behind the man ahead)
        L->seen = key;
        s32 want = L->iwalk ? P_WALK_DOWN : P_WAIT;
        if (plan != want) give_plan(s, ai, want);
        return;
    }
    if (st == ST_GRAPPLER) { L->seen = key; role_grapple(s, ai, plan); return; }
    if (st == ST_RUNNING && (plan == 0 || plan == P_WAIT)) {   // (ljround10, r21 real time: a lumberjack running with no plan by a
        //  man out there, 2-4 s -- the game's own run, nothing asked of it: a hittable man in reach gets the blow, the running one)
        strike_any(s, ai, (L->mode == LJ_SWARM || L->mode == LJ_ROLL || L->mode == LJ_BRAWL) ? (int)L->prey : -1);
        return;
    }
    if (!can_act(st)) return;       // (down, hit, in a move, running, whipped: the game's own -- decided once he is on his feet)
    L->seen = key;
    switch (L->mode) {
    case LJ_SWARM: case LJ_BRAWL: role_fight(s, ai, plan, fresh); break;
    case LJ_ROLL: role_roll(s, ai, plan, fresh); break;
    case LJ_EXIT: role_exit(s, ai, plan, fresh, c); return;
    default: role_post(s, ai, plan, fresh, c); break;
    }
    // (ljround10: never idle in striking distance) whatever the job decided, a lumberjack left standing with no
    // attack -- the wait, or no plan -- and a competitor out there in reach whom a blow can land on: the blow (r19's twitch5:
    // a swarm lumberjack waiting by his man reeling, the other man standing 58 from him; a roller with no plan, the other
    // man lying 57 from him)
    const s32 now = ai.plan();
    if ((now == P_WAIT || now == 0) && free_state(state_of(s)))
        strike_any(s, ai, (L->mode == LJ_SWARM || L->mode == LJ_ROLL || L->mode == LJ_BRAWL) ? (int)L->prey : -1);
}

static void lumberjack_cpu_job(s32 s, nm::view::AiRecordView ai);
// (the computer player's step for slot s done: a lumberjack's role, a computer-played competitor's way back in -- and for
//  the QA trace, what it chose and what went out)
// Hook after the computer player's step for slot s. Runs the lumberjack role or a CPU
// competitor's job and records the buttons before and after for the QA trace. Does nothing
// outside a live Lumberjack match.
void lumberjack_cpu(s32 s) {
    if (s < 0 || s >= NM_SLOTS_CAP) return;
    if (!lj_live) { lj_role_outside++; return; }   // (the gate: never outside a Lumberjack match set up -- counted, QA)
    const u32 ai_addr = static_cast<P<void>>(nm::ai_record_now()).a;
    if (ai_addr < nm::consts::Memory::kRdramBase || ai_addr >= nm::consts::Memory::kRdramWatchEnd) return;
    const nm::view::AiRecordView ai(ai_addr);
    Lumberjack* L = &lj[s];
    L->ai_h = ai.buttons_held(); L->ai_p = ai.buttons_pressed(); L->cpu_t = (u32)match_slots_steps() + 1u; L->ai_plan = ai.plan();
    if ((qa_lj_trace & 2) && !L->said_ai) {       // (QA trace: each computer player's level and skill chance, once a match)
        L->said_ai = 1;
        removal_s("ljai slot "); removal_num(s); removal_s(" level (+0x1C) "); removal_num(ai.difficulty()); removal_s(" skill (+0x20) "); removal_num(ai.skill_chance()); removal_say();
    }
    if (s >= match_slots_competitors() && match_slots_is_extra(s)) lumberjack_role(s, ai);   // (a lumberjack: his role)
    else lumberjack_cpu_job(s, ai);                                                         // (a computer-played competitor)
    L->our_h = ai.buttons_held(); L->our_p = ai.buttons_pressed();
    if (L->our_h != L->ai_h || L->our_p != L->ai_p) L->wr |= LJW_BUTTONS;
    if (s >= match_slots_competitors() && state_of(s) == ST_GRAPPLER && (static_cast<s32>(rec(s).grab_flags()) & LJ_GRAB_BEHIND) && ((L->our_h | L->our_p) & B_CUP)) {
        // (QA: from behind C-up lifts the man onto the shoulders. ROUND 9: with the throw in decided for the hold the role turns
        //  him with R first -- never C-up (lj_o's count); in a hold left to the game's own move (the 40%, or no job) it is the
        //  game's choice -- its plan 112, the shoulder lift -- counted apart, in the log)
        if (L->hdec & 4 || !(L->hdec & 2)) q_behind_cup_game++; else q_behind_cup++;
        if (q_behind_cup + q_behind_cup_game <= 20u) {   // (ROUND 9, QA: whose C-up -- the plan, his job and the hold's decision)
            removal_s("lumberjack: C-UP FROM BEHIND by "); removal_num(s); removal_s(" job "); removal_num(L->mode); removal_s(" man "); removal_num(L->prey);
            removal_s(" plan "); removal_num(ai.plan()); removal_s(" step "); removal_num(ai.plan_step()); removal_s(" given "); removal_num(L->given);
            removal_s(" hdec "); removal_num(L->hdec); removal_s(" his plan before "); removal_num(L->ai_plan); removal_s(" buttons "); removal_num(L->ai_h); removal_s(" / "); removal_num(L->ai_p);
            removal_s(" -> "); removal_num(L->our_h); removal_s(" / "); removal_num(L->our_p); removal_s(" target "); removal_num(rec(s).target_slot()); removal_s(" grab flags "); removal_num(rec(s).grab_flags());
            { const s32 tg = rec(s).target_slot(); if (tg >= 0 && tg < match_slots_count()) { removal_s(" his state "); removal_num(state_of(tg)); removal_s(" at "); removal_num((s32)dist1(s, tg)); } }
            removal_say();
        }
    }
}
// CPU competitor's job: walk back into the ring when sent in, or run the QA walk-out probe.
static void lumberjack_cpu_job(s32 s, nm::view::AiRecordView ai) {
    int c = match_slots_competitors();
    if (s >= c) return;
    // a competitor the computer plays (this hook runs for no man a controller drives)
    if (lj_intro || lj_away || human(s)) return;                 // (areaslots: backstage, the game's own -- no ring to send him to)
    if (s < 4 && lc[s].roll == 3) { send_in(s, ai); return; }     // (sent back in: his way in -- the last resort, 13 s out)
    if (qa_lj_out > 0 && s == c - 1) lj_probe(s, ai);              // (QA: the walk-out probe)
}

// QA (qa_lj_p1, lumberjack4): player 1 -- slot 0, a controller's man -- pressed at his controller as a player would, so
// the match is played as in the play test: after his opponent wherever he is (out through the ropes after him, back in
// over the apron when he is back in), striking (B) and grappling (A, then A for the move) when close. With qa_lj_p1 & 2
// he also goes out by himself every 50 s from 20 s in and stays out there -- the lumberjacks must bring him back in (a
// trip ends once he is back in the ring, or after 25 s). Called at the controller
// read (logic.c arcade_pad_hook) with his controller's buttons word; the game sees it as the player's own.
// QA: player 1's focus is not on an opponent -- on a lumberjack, himself, or (tornado) his partner
static int off_opponents(int c) {
    const s32 tg = rec(0).target_slot();
    if (tg <= 0 || tg >= c) return 1;
    return c == 4 && static_cast<s32>(rec(tg).partner_slot_c()) == static_cast<s32>(rec(0).partner_slot_c());
}
// QA: drives player 1's controller like a human would (chase the opponent, strike, grapple,
// leave and re-enter the ring, struggle when held) by OR-ing buttons into the pad word.
void lumberjack_qa_pad(u32 pad) {
    if (!qa_lj_p1 || !lj_live || lj_intro) return;
    int c = match_slots_competitors();
    if (c < 2 || !present(0)) return;
    int t = match_slots_steps(), o = opponent_of(0, c);
    s32 st = state_of(0);
    float x = wx(0), z = wz(0), ox = wx(o), oz = wz(o);
    // (a trip: 0 not yet out, 1 out on the floor, 2 over -- back in the ring; each window starts a new one)
    static int trip_win = -1, trip_state;
    int win = t >= 20 * LJ_SECOND ? (t - 20 * LJ_SECOND) / (50 * LJ_SECOND) : -1;
    if (win != trip_win) { trip_win = win; trip_state = 0; }
    int in_window = (qa_lj_p1 & 2) && win >= 0 && (t - 20 * LJ_SECOND) % (50 * LJ_SECOND) < 25 * LJ_SECOND;
    if (in_window && trip_state == 0 && on_floor(0)) trip_state = 1;
    if (in_window && trip_state == 1 && (area(0) & 1)) trip_state = 2;
    int trip = in_window && trip_state != 2;
    int want_out = trip || on_floor(o);
    u16 b = 0;
    if (free_state(st)) {
        if (want_out && (area(0) & 1)) {                       // (out: to the nearest ropes, through them -- C-up)
            float nx, nz, d = way_out(x, z, &nx, &nz);
            b = dpad_to(nx, nz);
            if (d < 40.0f && (t & 7) < 2) b |= B_CUP;
        } else if (want_out && (area(0) & 2)) {                // (on the apron: off it, outwards -- as a lumberjack gets off)
            float nx, nz; way_out(x, z, &nx, &nz);
            b = dpad_to(nx, nz);
            if ((t & 15) < 2) b |= B_CUP;
        } else if (!want_out && !(area(0) & 1) && !(area(o) & 4)) {   // (in: to the side's middle, then up and over -- C-up)
            int along_x = fabs_f(x) < fabs_f(z);
            float across = along_x ? fabs_f(z) : fabs_f(x), along = along_x ? x : z, sg = (along_x ? z : x) >= 0.0f ? 1.0f : -1.0f;
            u16 in = along_x ? (sg > 0.0f ? 0x0400 : 0x0800) : (sg > 0.0f ? 0x0200 : 0x0100);
            if ((area(0) & 4) && fabs_f(along) > LJ_SIDE_ALONG) {
                float t_al = along > 0.0f ? LJ_SIDE_ALONG - 20.0f : -(LJ_SIDE_ALONG - 20.0f), t_ac = sg * (across > 420.0f ? across : 420.0f);
                b = dpad_to((along_x ? t_al : t_ac) - x, (along_x ? t_ac : t_al) - z);
            } else if ((area(0) & 4) && across > LJ_APRON + 40.0f) b = in;
            else { b = in; if ((t & 15) < 13) b |= B_CUP; }
        } else if (trip && (qa_lj_p1 & 4)) {
            // (lumberjack5: out by himself he fights the lumberjacks, as in the play test, where strikes could not land
            //  on lumberjacks. No Mercy's man always faces his target (+0x24: the standing state turns him to it; a strike
            //  turns him to it too), so he strikes the lumberjack who is his target -- the game makes the one who hits him his
            //  target -- and, with none near, puts his focus on one the game's own way, C-right (retarget_nearest_wrestler:
            //  every man in the match, lumberjacks too). Then to him, and B)
            const s32 tg = rec(0).target_slot();
            int on_lj = match_slots_is_extra(tg) && present(tg) && on_floor(tg) && dist1(tg, 0) < 250.0f;
            if ((qa_lj_p1 & 8) && on_lj && lj[tg].mode != LJ_POST) on_lj = 0;   // (QA 8: only a lumberjack at his post -- the hit itself, no defence)
            if (!on_lj) b = (t & 3) == 0 ? B_CRIGHT : 0;      // (a tap every 4 steps: the focus goes round the men)
            else if (dist1(tg, 0) > 80.0f) b = dpad_to(wx(tg) - x, wz(tg) - z);   // (close: as with his opponent -- two men never stand
                                                                                 //  much closer than 60-75: b7's bot walked at 45 for good)
            else if ((t % 6) < 2) b = B_B;
        } else if (trip) {
            // (out by himself: he stands there -- the lumberjacks come. ljround10: every other trip he first walks on out to the
            //  barricade's foot (470 out), as a player takes the fight there -- r3's trace, the player's time out mostly by the
            //  apron's edge: few holds, and fewer moves, by the barricade, whose check then rarely had a case)
            b = 0;
            if ((trip_win & 1) && on_floor(0) && ring_d(0) < 465.0f) {
                float ax = fabs_f(x), az = fabs_f(z);
                b = ax >= az ? (x >= 0.0f ? 0x0100 : 0x0200) : (z >= 0.0f ? 0x0800 : 0x0400);   // (straight out: right / left, up / down)
            }
        } else if (off_opponents(c)) {
            b = (t & 3) == 0 ? B_CRIGHT : 0;                   // (lumberjack5: his focus back on his opponent first -- C-right, as a
                                                               //  player would. No Mercy keeps a man's focus on whoever last hit or
                                                               //  held him: after a lumberjack's throw-in it is that lumberjack, and
                                                               //  his blows go that way -- b16's triple threat: 0 hits outside)
        } else {                                               // (with him: after him, then strike and grab)
            float dx = ox - x, dz = oz - z;
            if (fabs_f(dx) + fabs_f(dz) > 75.0f) b = dpad_to(dx, dz);
            else {
                int k = (t / 10) % 4;
                if ((t % 10) < 2) b = k == 3 ? B_A : B_B;      // (mostly strikes, now and then a grapple)
            }
        }
    } else if (st == ST_GRAPPLER && (t % 10) < 2) b = B_A;      // (his grapple: the move)
    else if ((st == 46 || st == 49 || st == 67 || st == 69 || st == 71 || st == 73 || st == 75) && (t % 4) < 2)
        b = 0xC030u;            // (pinned, in a hold, down: he struggles, as a player mashes -- A+B+L+R, the computer player's own
                                //  struggle (0xC030). b14's first run: never struggling,
                                //  pinned in 25 s. Not in a front grapple: b16's mashing broke every lumberjack's hold at once)
    else if ((area(0) & 2) && !want_out) { b = 0; if ((t & 15) < 13) b |= B_CUP; }
    nm::view::OSContPadView(pad).button() |= b;
    lj_qa_pad_last = b;
}

// QA: state.csv's bs_tries / bs_grabs / bs_step (a QA match with qa_lumberjacks) --
//   bs_tries  lumberjacks present | ever went for a man << 8 | steps a lumberjack was in the ring / on the apron on his feet,
//             able to leave (to 255; lumberjack4: not while down there, thrown in) << 16 |
//             a lumberjack ever a side of the match << 24
//   bs_grabs  times a competitor was out | of those, thrown over the top << 8 | roll-ins started << 16 | back in the ring << 24
//   bs_step   the engine's count | competitors << 8 | QA walk-outs << 16 | hits taken out there (to 255) << 24
// and (any Lumberjack match, both modes) lumberjack_qa_word for rr_put_out / rr_kept_out: outs | roll-ins << 8 |
// back in << 16 | (side seen | in the ring over 5 s << 1) << 24; lumberjack_qa2 for lj_a .. lj_h (below).
// Clamps a value to 255.
static u32 b8(u32 v) { return v > 255u ? 255u : v; }
// Writes three packed QA words (presence/engagement, outs/roll-ins, counts/probes/hits) at q.
void lumberjack_qa(u32 q) {
    u32 ring = b8(q_ring_steps), hits = b8(q_hits);
    nm::ref<u32>(q + 0u) = (q_present & 0xFF) | (q_engaged & 0xFF) << 8 | ring << 16 | (q_side & 1) << 24;
    nm::ref<u32>(q + 4u) = (q_outs & 0xFF) | (q_thrown & 0xFF) << 8 | (q_sends & 0xFF) << 16 | (q_back & 0xFF) << 24;
    nm::ref<u32>(q + 8u) = ((u32)match_slots_count() & 0xFF) | ((u32)match_slots_competitors() & 0xFF) << 8 | (q_probes & 0xFF) << 16 | hits << 24;
}
// One packed QA word: times out, roll-ins started, returns, and two "bad" flags.
u32 lumberjack_qa_word(void) {
    u32 bad = (q_side & 1) | (q_ring_steps > 5u * LJ_SECOND ? 2u : 0u);
    return (q_outs & 0xFF) | (q_sends & 0xFF) << 8 | (q_back & 0xFF) << 16 | bad << 24;
}
//   lj_a  the intro: set off down the ramp | at their posts << 8 | (lumberjack5) the closest two lumberjacks walking down
//         the ramp (world units; 0 none walked) << 16
//   lj_b  the intro: set up | done << 1 | steps the bell was held (/30) << 8 | the intro's camera on (/30) << 16 | its steps (/30) << 24
//   lj_c  the roll-ins: started | the roller got hold << 8 | a computer-played man sent back in (his own buttons, the game's
//         climb in; lumberjack4 -- before, slid in under the rope) << 16 | rolled back in the ring << 24
//   lj_d  by himself: escapes seen | back in that way << 8 | hits taken on the way (to 255) << 16 | QA escape probes << 24
//   lj_e  the brawls: windows rolled | brawls << 8 | brawls not between rivals << 16 | hits in them (to 255) << 24
//   lj_f  the lumberjacks: drawn or picked | not wrestlers among them << 8 | picked by the player << 16 | rival pairs << 24
//   lj_g  the card's caption given | the variant << 16 (0 single, 1 triple, 2 tornado) | armed << 24
//   lj_h  the settings: count | picked << 8 | variant << 16 | competitors << 24
// Writes the extended block of packed QA words (intro, roll-ins, escapes, brawls, settings,
// health, stillness, jitter, aggression and area-change figures) starting at q.
void lumberjack_qa2(u32 q) {
    nm::ref<u32>(q + 0x00u) = b8(q_released) | b8(q_arrived) << 8 | (q_walk_min > 0xFFFFu ? 0xFFFFu : q_walk_min) << 16;
    nm::ref<u32>(q + 0x04u) = (q_intro_on & 1) | (q_intro_done & 1) << 1 | b8(q_held / 30u) << 8 | b8(q_cam / 30u) << 16 | b8(q_intro_steps / 30u) << 24;
    nm::ref<u32>(q + 0x08u) = b8(q_sends) | b8(q_grabbed) << 8 | b8(q_sent_in) << 16 | b8(q_rolled_in) << 24;
    nm::ref<u32>(q + 0x0Cu) = b8(q_esc) | b8(q_esc_back) << 8 | b8(q_esc_hits) << 16 | b8(q_esc_probes) << 24;
    nm::ref<u32>(q + 0x10u) = b8(q_brawl_rolls) | b8(q_brawls) << 8 | b8(q_brawl_bad) << 16 | b8(q_brawl_hits) << 24;
    nm::ref<u32>(q + 0x14u) = b8((u32)lj_n) | b8(q_drawn_bad) << 8 | (u32)(lj_kind & 1) << 16 | b8(q_rival_pairs) << 24;
    nm::ref<u32>(q + 0x18u) = (q_caption > 0xFFFFu ? 0xFFFFu : q_caption) | (u32)(lj_qa_n ? (lj_c == 3 ? 1 : lj_c == 4 ? 2 : 0) : lumberjack_variant()) << 16 | (u32)(lj_armed & 1) << 24;
    nm::ref<u32>(q + 0x1Cu) = b8((u32)eff_count()) | (u32)(eff_pick() & 1) << 8 | (u32)lumberjack_variant() << 16 | b8((u32)lj_c) << 24;
    // (lumberjack3)
    //   lj_i  lumberjack-on-lumberjack hits | of those, the damage the game did that was put back << 8 | the competitors' hits
    //         on lumberjacks that hurt (to 255) << 16 | the lumberjacks' lowest spirit at the bell (0xFF not yet) << 24
    //   lj_j  the first two lumberjacks' Superstars (slots c, c + 1) | lj_k the next two
    nm::ref<u32>(q + 0x20u) = b8(q_lj_hits) | b8(q_lj_undone) << 8 | b8(q_comp_dmg) << 16 | (q_spirit_bell & 0xFF) << 24;
    {   u32 v[4];
        for (int k = 0; k < 4; k++) { int s = lj_c + k; v[k] = (lj_live && s < match_slots_count()) ? static_cast<u32>(static_cast<u16>(rec(s).superstar())) : 0u; }
        nm::ref<u32>(q + 0x24u) = v[0] | v[1] << 16; nm::ref<u32>(q + 0x28u) = v[2] | v[3] << 16;
    }
    //   lj_l  (lumberjack5) at the post: steps not standing (a taunt, a run: the twitching; to 0xFFFF) | taunts begun there
    //         (to 15) << 16 | roll-in holds from behind turned to the front with R (to 15) << 20 | player 1's own hits on
    //         lumberjacks that hurt them (kept: to 255) << 24
    //         (lumberjack3's state changes / reversed turns: the game's log, "the match over")
    //   lj_m  at the post: lumberjack-seconds there | moves over 1 unit in a step << 16 (to 0xFFFF)
    nm::ref<u32>(q + 0x2Cu) = (q_post_busy > 0xFFFFu ? 0xFFFFu : q_post_busy) | (q_post_taunts > 15u ? 15u : q_post_taunts) << 16 |
                              (q_turned > 15u ? 15u : q_turned) << 20 | b8(q_p1_lj_hits) << 24;
    nm::ref<u32>(q + 0x30u) = (q_post_steps / 30u > 0xFFFFu ? 0xFFFFu : q_post_steps / 30u) | (q_post_moves > 0xFFFFu ? 0xFFFFu : q_post_moves) << 16;
    // (lumberjack4: playability)
    //   lj_n  player 1's hits on his opponent: in the ring | outside << 8 | in the ring after a roll-in (his or his
    //         opponent's) << 16 (each to 255) | his spells on the floor outside (to 15) << 24 | of those, ended by the
    //         lumberjacks' roll-in (to 15) << 28
    //   lj_o  a competitor at ring height off the ring, steps (to 255) | out of the arena, steps (to 255) << 8 | (lumberjack5)
    //         steps a roller holding his man from behind had C-up (the shoulder lift; to 15) << 16 | roll-in holds from behind
    //         let go to be taken again from the front (to 15) << 20 | men thrown into the ring by the roll-in
    //         (to 7) << 24 | player 1's spells outside that lasted 20 s (to 15) << 27 | slot 0 driven by a controller << 31
    nm::ref<u32>(q + 0x34u) = b8(q_p1_in) | b8(q_p1_out) << 8 | b8(q_p1_after_roll) << 16 | (q_p1_outs > 15u ? 15u : q_p1_outs) << 24 |
                              (q_p1_thrown > 15u ? 15u : q_p1_thrown) << 28;
    nm::ref<u32>(q + 0x38u) = b8(q_float) | b8(q_away) << 8 | (q_behind_cup > 15u ? 15u : q_behind_cup) << 16 | (q_behind > 15u ? 15u : q_behind) << 20 |
                              (q_thrown > 7u ? 7u : q_thrown) << 24 |
                              (q_p1_long > 15u ? 15u : q_p1_long) << 27 | (q_p1_human & 1u) << 31;
    // (ljtwitch: the jitter measure -- each: the events (turns reversed within 1/3 s, animation files switched back within
    //  2/3 s or restarted before their end, states switched back within 2/3 s, steps reversed; to 0xFFFF) | the man-seconds
    //  measured << 16)
    //   lj_p  lumberjacks idle outside the ring: standing at the post, or anywhere else on the floor in no job, or walking
    //         back to the post (the twitching was seen most when they stood idle outside the ring)
    //   lj_q  the intro's walk down the ramp
    //   lj_r  lumberjacks on a man (the swarm, the roll-in's roller), brawling, leaving the ring; down / in a move / whipped
    //   lj_s  the competitors out on the floor
    nm::ref<u32>(q + 0x3Cu) = jit_word(JC_IDLE_POST, JC_IDLE_AWAY);
    nm::ref<u32>(q + 0x40u) = jit_word(JC_INTRO, JC_INTRO);
    nm::ref<u32>(q + 0x44u) = jit_word(JC_WALK, JC_BUSY);
    nm::ref<u32>(q + 0x48u) = jit_word(JC_COMP_OUT, JC_COMP_OUT);
    // (ljround8)
    //   lj_t  competitor 0: the lumberjacks' hits on him out there (to 255) | his seconds out on the floor (to 4095) << 8 |
    //         the lumberjack-seconds on him (to 4095) << 20
    //   lj_u  competitor 1: the same
    //   lj_v  holds of a competitor from the front where either could be done (the move zone): the throw in decided | a grapple
    //         move decided << 8 (the holds out of the zone, the throw forced: the log's "decisions") | holds from behind on a
    //         man heading back in that he got out of (not turned to face: the elbow) << 16 | spells out with two of those -- the
    //         escape loop << 24 (each to 255)
    //   lj_w  the intro: walkers' stops | the most stops by one walker << 8 | walkers << 16 | holds of a competitor from behind << 24
    for (int k = 0; k < 2; k++) nm::ref<u32>(q + 0x4Cu + 4u * static_cast<u32>(k)) = b8(q_c_hits[k]) | (q_c_out[k] / 30u > 4095u ? 4095u : q_c_out[k] / 30u) << 8 |
                                                                                      (q_c_eng[k] / 30u > 4095u ? 4095u : q_c_eng[k] / 30u) << 20;
    nm::ref<u32>(q + 0x54u) = b8(q_dec_throw) | b8(q_dec_move) << 8 | b8(q_rear_esc_in) << 16 | b8(q_loops) << 24;
    nm::ref<u32>(q + 0x58u) = b8(q_istops) | b8(q_istop_max) << 8 | b8(q_iwalkers) << 16 | b8(q_rear_grabs) << 24;
    // (ROUND 9)
    //   lj_x  the lumberjacks' grapple moves on a competitor out on the floor | of those, the man by the apron's edge (under 370
    //         out) << 8 | by the barricade or in the aisle (430 out or more) << 16 | done from behind << 24 (each to 255)
    nm::ref<u32>(q + 0x5Cu) = b8(q_mv_out) | b8(q_mv_apron) << 8 | b8(q_mv_far) << 16 | b8(q_mv_rear) << 24;
    //   lj_y  the aggression over the whole run (the lumberjacks' hits on him out there | lumberjack-seconds on him / 4 << 8):
    //         competitor 0 | competitor 1 << 16 (each to 255) -- ROUND 9: one match's handful of hits on the CPU (r8's
    //         lumberjack_twitch5 match 5: 4 against the player's 21) is no measure of "the CPU as much as the player"
    //   lj_z  (ljround10) lumberjacks idle in striking distance of a competitor out there: spells of 2 s | seconds in
    //         all << 8 | roll-in whips on the ramp / stage << 16 | lumberjacks put on a man for being in reach << 24
    nm::ref<u32>(q + 0x64u) = b8(q_idle_spells) | b8(q_idle_steps / 30u) << 8 | b8(q_raised_whips) << 16 | b8(q_engage_reach) << 24;
    nm::ref<u32>(q + 0x60u) = b8(q_run_hits[0]) | b8(q_run_eng[0] / 120u) << 8 | b8(q_run_hits[1]) << 16 | b8(q_run_eng[1] / 120u) << 24;
    // (areaslots)
    //   lj_area  the area changes the job saw (to 255) | back to a ring's world (to 255) << 8 | lumberjack-seconds at the
    //         posts since the first return (to 255) << 16 | the extra slots live (slots.c ms_live) << 24 | the job away from
    //         the ring now << 25 | roll-ins started since the first return (to 15) << 26 | a Lumberjack match set up << 30
    {   u32 post = q_post0 != 0xFFFFFFFFu ? (q_post_steps - q_post0) / 30u : 0u, sends = q_sends0 != 0xFFFFFFFFu ? q_sends - q_sends0 : 0u;
        nm::ref<u32>(q + 0x68u) = b8(q_area_n) | b8(q_ring_back) << 8 | b8(post) << 16 | (match_slots_count() > 0 ? 1u : 0u) << 24 |
                                  (u32)(lj_away & 1) << 25 | (sends > 15u ? 15u : sends) << 26 | (u32)(lj_live & 1) << 30;
    }
}

// Called when the match records are built: if a Lumberjack match is armed and the match type
// fits, chooses the lumberjacks (picked, drawn or the QA set) and adds them as ringside
// extra slots. Returns 1 when they were added.
static int lumberjack_on_records() {
    if (!g_sh_ready || !lj_armed) return 0;
    // Not for match types with these flag bits; competitor count comes from the match flags.
    const u32 f = static_cast<u32>(static_cast<s32>(nm::match_flags()));
    if (f & 0x134000u) return 0;
    const int c = (f & nm::consts::MatchFlags::kFreeForAll) ? 3 : (f & nm::consts::MatchFlags::kTeamLow) ? 4 : 2;
    if (!lj_qa_n && c != lumberjack_competitors()) return 0;
    u16 comp[4]{};
    const P<s32> slot_ids = nm::ptr<s32>(nm::addr::match_slot_superstars);
    for (int k = 0; k < c; k++) {
        const s32 id = slot_ids[k];
        if (id <= 0) return 0;
        comp[k] = static_cast<u16>(id);
    }
    // Draw or collect the lumberjacks again only when the competitors changed.
    int same = lj_drawn && static_cast<int>(lj_c) == c;
    for (int k = 0; k < c && same; k++) same = (lj_pair[k] == comp[k]);
    if (!same) {
        int n = static_cast<int>(lj_qa_n) > 0 ? static_cast<int>(lj_qa_n) : eff_count();
        if (n < 1) n = 1;
        if (n > static_cast<int>(NM_SLOTS_CAP) - c) n = static_cast<int>(NM_SLOTS_CAP) - c;
        lj_kind = (!lj_qa_n && eff_pick() == 1) ? 1 : 0;
        int got = 0;
        if (lj_custom_n > 0) {
            for (int i = 0; i < lj_custom_n && got < n; i++) {
                lj_ids[got] = lj_custom_ids[i];
                lj_looks[got] = lj_custom_looks[i];
                got++;
            }
            if (got < n) {
                u16 excl[16]{};
                int ne = 0;
                for (int k = 0; k < c && ne < 16; k++) excl[ne++] = comp[k];
                for (int k = 0; k < got && ne < 16; k++) excl[ne++] = lj_ids[k];
                u16 more_ids[NM_SLOTS_CAP]{};
                u8 more_looks[NM_SLOTS_CAP]{};
                const int extra = call_draw_lumberjacks(more_ids, more_looks, n - got, excl, ne);
                for (int i = 0; i < extra && got < n; i++) {
                    lj_ids[got] = more_ids[i];
                    lj_looks[got] = more_looks[i];
                    got++;
                }
            }
        } else {
            got = lj_kind ? picked_lumberjacks_native(lj_ids, lj_looks, c, n)
                          : call_draw_lumberjacks(lj_ids, lj_looks, n, comp, c);
        }
        if (lj_qa_n && qa_lj_set == 1) {
            for (got = 0; got < n && got < 12; got++) {
                lj_ids[got] = lj_user_set[got];
                lj_looks[got] = 0u;
            }
        }
        lj_n = got;
        // Keep a competitor's listed partner out of the first lumberjack slots by swapping him further down.
        for (int s = c; s < 4 && s - c < got; s++) {
            const int k = s - 2;
            if (k < 0 || k >= c) continue;
            const u32 partner = tie(k, 3);
            if (!partner || man_of(lj_ids[s - c]) != man_of(partner)) continue;
            for (int j = got - 1; j > s - c; j--) {
                if (man_of(lj_ids[j]) == man_of(partner)) continue;
                const u16 t = lj_ids[j]; lj_ids[j] = lj_ids[s - c]; lj_ids[s - c] = t;
                const u8 l = lj_looks[j]; lj_looks[j] = lj_looks[s - c]; lj_looks[s - c] = l;
                break;
            }
        }
        for (int k = 0; k < 4; k++) lj_pair[k] = k < c ? comp[k] : 0u;
        lj_c = c;
        lj_drawn = 1;
        u32 bad = 0u;
        for (int i = 0; i < got; i++) if (native::roster_not_drawn(lj_ids[i])) bad++;
        q_drawn_bad = bad;
        removal_s("lumberjack: a Lumberjack match (match flags "); removal_num(static_cast<s32>(f));
        removal_s(", competitors "); removal_num(c);
        removal_s(lj_kind ? "): lumberjacks picked " : "): lumberjacks drawn ");
        removal_num(got); removal_s(" of "); removal_num(n);
        removal_s(", not wrestlers among them "); removal_num(static_cast<s32>(bad)); removal_say();
    }
    // Add the lumberjacks as extra slots (the four-man variant also sets rule bit 0x40).
    const int cur_n = static_cast<int>(lj_n);
    if (cur_n <= 0) return 0;
    if (c == 4) nm::match_rules() = static_cast<s32>(static_cast<u32>(static_cast<s32>(nm::match_rules())) | 0x40u);
    native::slots_add_at_direct(c, cur_n, lj_ids, lj_looks, MS_RULE_RINGSIDE, 0, MS_JOB_LUMBERJACK);
    return 1;
}

// ---- Mod-callable exports ----

// Export: receives the mod's block of shared variable addresses and marks the engine ready.
void lj_bind_impl(const u32* tbl) {
    g_sh.live_addr          = tbl[0];
    g_sh.cam_addr           = tbl[1];
    g_sh.kind_addr          = tbl[2];
    g_sh.c_addr             = tbl[3];
    g_sh.q_drawn_bad_addr   = tbl[4];
    g_sh.q_caption_addr     = tbl[5];
    g_sh.qa_out_addr        = tbl[6];
    g_sh.qa_esc_addr        = tbl[7];
    g_sh.qa_brawl_addr      = tbl[8];
    g_sh.qa_p1_addr         = tbl[9];
    g_sh.qa_trace_addr      = tbl[10];
    g_sh.qa_behind_addr     = tbl[11];
    g_sh.qa_cam_addr        = tbl[12];
    g_sh.fn_ms_count        = tbl[13];
    g_sh.fn_ms_competitors  = tbl[14];
    g_sh.fn_ms_is_extra     = tbl[15];
    g_sh.fn_ms_steps        = tbl[16];
    g_sh.fn_roster_rivals   = tbl[17];
    g_sh.n_addr             = tbl[18];
    g_sh.qa_n_addr          = tbl[19];
    g_sh.armed_addr         = tbl[20];
    g_sh.count_addr         = tbl[21];
    g_sh.pick_addr          = tbl[22];
    g_sh.variant_addr       = tbl[23];
    g_sh.m_count_addr       = tbl[24];
    g_sh.m_pick_addr        = tbl[25];
    g_sh.m_variant_addr     = tbl[26];
    g_sh.qa_set_addr        = tbl[27];
    g_sh.fn_draw_lumberjacks = tbl[28];
    g_sh.scratch_addr       = tbl[29];
    g_sh_ready = true;
}

// Export: stores the match-type menu's lumberjack settings.
void exp_lj_menu_set(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    lumberjack_menu_set(_arg<0, s32>(rdram, ctx), _arg<1, s32>(rdram, ctx), _arg<2, s32>(rdram, ctx));
}
// Export: arms or disarms the Lumberjack match.
void exp_lj_arm(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); lumberjack_arm(_arg<0, s32>(rdram, ctx)); }
// Export: QA arming with a fixed lumberjack count.
void exp_lj_arm_qa(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); lumberjack_arm_qa(_arg<0, s32>(rdram, ctx)); }
// Export: returns whether a Lumberjack match is armed.
void exp_lj_armed(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); _return<s32>(ctx, lumberjack_armed()); }
// Export: returns the match variant.
void exp_lj_variant(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); _return<s32>(ctx, g_sh_ready ? lumberjack_variant() : 0); }
// Export: returns the competitor count.
void exp_lj_competitors(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); _return<s32>(ctx, g_sh_ready ? lumberjack_competitors() : 2); }
// Export: returns the number of select-screen picks needed.
void exp_lj_select_picks(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); _return<s32>(ctx, lumberjack_select_picks()); }
// Export: pre-finalise hook.
void exp_lj_finalize_pre(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); lumberjack_finalize_pre(); }
// Export: post-finalise hook.
void exp_lj_finalize_post(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); lumberjack_finalize_post(); }
// Export: adds the lumberjacks when the match records are built; returns 1 if added.
void exp_lj_on_records(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    const s32 r = lumberjack_on_records();
    _return<s32>(ctx, r);
}

// Export: lead-in step.
void exp_lj_lead_in(uint8_t* rdram, recomp_context*) {
    lift_set_rdram(rdram);
    lumberjack_lead_in();
}

// Export: match set-up.
void exp_lj_setup(uint8_t* rdram, recomp_context*) {
    lift_set_rdram(rdram);
    lumberjack_setup();
}

// Export: match end.
void exp_lj_after(uint8_t* rdram, recomp_context*) {
    lift_set_rdram(rdram);
    lumberjack_after();
}

// Export: area change (argument: back in a ring's world or not).
void exp_lj_area_change(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    lumberjack_area_change(_arg<0, s32>(rdram, ctx));
}

// Export: per-step engine.
void exp_lj_step(uint8_t* rdram, recomp_context*) {
    lift_set_rdram(rdram);
    lumberjack_step();
}

// Export: hook after a slot's computer-player step.
void exp_lj_cpu(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    lumberjack_cpu(_arg<0, s32>(rdram, ctx));
}

// Export: QA controller driver for player 1.
void exp_lj_qa_pad(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    lumberjack_qa_pad(_arg<0, u32>(rdram, ctx));
}

// Export: writes the basic QA words.
void exp_lj_qa(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    lumberjack_qa(_arg<0, u32>(rdram, ctx));
}

// Export: returns the packed QA word.
void exp_lj_qa_word(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    const u32 r = lumberjack_qa_word();
    _return<u32>(ctx, r);
}

// Export: writes the extended QA words.
void exp_lj_qa2(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    lumberjack_qa2(_arg<0, u32>(rdram, ctx));
}

}  // namespace

namespace native {
// Direct C++ entry points for the other native modules.
void lumberjack_menu_set_direct(int count, int pick, int variant) { lumberjack_menu_set(count, pick, variant); }
// Direct: arm or disarm the Lumberjack match.
void lumberjack_arm_direct(int on) { lumberjack_arm(on); }
// Direct: whether a Lumberjack match is armed.
int lumberjack_armed_direct() { return lumberjack_armed(); }
// Direct: number of select-screen picks needed.
int lumberjack_select_picks_direct() { return lumberjack_select_picks(); }
// Direct: competitor count for the variant.
int lumberjack_competitors_direct() { return lumberjack_competitors(); }
// Direct: pre-finalise hook.
void lumberjack_finalize_pre_direct() { lumberjack_finalize_pre(); }
// Direct: post-finalise hook.
void lumberjack_finalize_post_direct() { lumberjack_finalize_post(); }
// Direct: add the lumberjacks when the match records are built.
int lumberjack_on_records_direct(void) { return lumberjack_on_records(); }
// Direct: match set-up.
void lumberjack_setup_direct(void) { lumberjack_setup(); }
// Direct: match end.
void lumberjack_after_direct(void) { lumberjack_after(); }
// Direct: area change.
void lumberjack_area_change_direct(int ring) { lumberjack_area_change(ring); }
// Direct: lead-in step.
void lumberjack_lead_in_direct(void) { lumberjack_lead_in(); }
// Direct: per-step engine.
void lumberjack_step_direct(void) { lumberjack_step(); }
// Direct: hook after a slot's computer-player step.
void lumberjack_cpu_direct(int32_t s) { lumberjack_cpu(s); }
// Direct: QA arming with a fixed lumberjack count.
void lumberjack_arm_qa_direct(int n) { lumberjack_arm_qa(n); }
void lumberjack_arm_custom_direct(int n, const uint16_t* ids, const uint8_t* looks) { lumberjack_arm_custom(n, ids, looks); }
// Direct: QA controller driver for player 1.
void lumberjack_qa_pad_direct(uint32_t pad) { lumberjack_qa_pad(pad); }
// Direct: basic QA words.
void lumberjack_qa_direct(uint32_t q) { lumberjack_qa(q); }
// Direct: packed QA word.
uint32_t lumberjack_qa_word_direct(void) { return lumberjack_qa_word(); }
// Direct: extended QA words.
void lumberjack_qa2_direct(uint32_t q) { lumberjack_qa2(q); }
// Address of the intro camera block in shared memory.
uint32_t lumberjack_cam_addr() { return g_sh.cam_addr; }
void bind_lj_share(const unsigned int* ptrs) { lj_bind_impl(ptrs); }
}  // namespace native

// Registers every Lumberjack export with the overlay export table.
void arcade_lumberjack_register_exports() {
    recomp::overlays::register_base_export("recomp_arcade_lj_menu_set", exp_lj_menu_set);
    recomp::overlays::register_base_export("recomp_arcade_lj_arm", exp_lj_arm);
    recomp::overlays::register_base_export("recomp_arcade_lj_arm_qa", exp_lj_arm_qa);
    recomp::overlays::register_base_export("recomp_arcade_lj_armed", exp_lj_armed);
    recomp::overlays::register_base_export("recomp_arcade_lj_variant", exp_lj_variant);
    recomp::overlays::register_base_export("recomp_arcade_lj_competitors", exp_lj_competitors);
    recomp::overlays::register_base_export("recomp_arcade_lj_select_picks", exp_lj_select_picks);
    recomp::overlays::register_base_export("recomp_arcade_lj_finalize_pre", exp_lj_finalize_pre);
    recomp::overlays::register_base_export("recomp_arcade_lj_finalize_post", exp_lj_finalize_post);
    recomp::overlays::register_base_export("recomp_arcade_lj_on_records", exp_lj_on_records);
    recomp::overlays::register_base_export("recomp_arcade_lj_lead_in", exp_lj_lead_in);
    recomp::overlays::register_base_export("recomp_arcade_lj_setup", exp_lj_setup);
    recomp::overlays::register_base_export("recomp_arcade_lj_after", exp_lj_after);
    recomp::overlays::register_base_export("recomp_arcade_lj_area_change", exp_lj_area_change);
    recomp::overlays::register_base_export("recomp_arcade_lj_step", exp_lj_step);
    recomp::overlays::register_base_export("recomp_arcade_lj_cpu", exp_lj_cpu);
    recomp::overlays::register_base_export("recomp_arcade_lj_qa_pad", exp_lj_qa_pad);
    recomp::overlays::register_base_export("recomp_arcade_lj_qa", exp_lj_qa);
    recomp::overlays::register_base_export("recomp_arcade_lj_qa_word", exp_lj_qa_word);
    recomp::overlays::register_base_export("recomp_arcade_lj_qa2", exp_lj_qa2);
}
