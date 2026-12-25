// native_teams_rt.cpp -- native N-on-N tag & Survivor Series match runtime migrated from mod/src/teams.c.
//
// Runs team setup, apron line & home-return, elimination/count-out/tag management, HUD switching,
// apron dodging, apron audit, taunt telemetry, and QA pad drivers natively in C++.
#include <cstdint>
#include <cstring>
#include <string>
#include <variant>

#include "librecomp/helpers.hpp"
#include "librecomp/mods.hpp"
#include "librecomp/overlays.hpp"
#ifdef near
#undef near
#endif
#ifdef far
#undef far
#endif
#include "lifted_overrides.h"
#include "native_direct_call.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_globals.h"
#include "nm_log.h"
#include "nm_views.h"
#include "native_roster.h"
#include "native_slots.h"
#include "native_logic_rumble.h"

void native_teams_set_elim_mask(u32 mask);
void native_teams_eliminate_direct(s32 slot, u32 how);
s32 native_teams_on_elim(s32 slot);

extern "C" {
void func_8000F944(uint8_t* rdram, recomp_context* ctx);
void func_800159FC(uint8_t* rdram, recomp_context* ctx);
void func_800173C0(uint8_t* rdram, recomp_context* ctx);
void func_800DC818(uint8_t* rdram, recomp_context* ctx);
void func_800DC85C(uint8_t* rdram, recomp_context* ctx);
void func_800E0A0C(uint8_t* rdram, recomp_context* ctx);
void func_800E2B44(uint8_t* rdram, recomp_context* ctx);
void func_800EC484(uint8_t* rdram, recomp_context* ctx);
void func_800FCEB4(uint8_t* rdram, recomp_context* ctx);
void func_800FCFA4(uint8_t* rdram, recomp_context* ctx);
void func_8010B1C8(uint8_t* rdram, recomp_context* ctx);
void func_80114294(uint8_t* rdram, recomp_context* ctx);
void func_80116378(uint8_t* rdram, recomp_context* ctx);
void func_801166B8(uint8_t* rdram, recomp_context* ctx);
void func_80118A20(uint8_t* rdram, recomp_context* ctx);
void func_8012E040(uint8_t* rdram, recomp_context* ctx);
void func_8012E294(uint8_t* rdram, recomp_context* ctx);
void func_8012EB34(uint8_t* rdram, recomp_context* ctx);
void func_8012EC28(uint8_t* rdram, recomp_context* ctx);
void func_80137FD0(uint8_t* rdram, recomp_context* ctx);
void func_801381E0(uint8_t* rdram, recomp_context* ctx);
void func_801384A0(uint8_t* rdram, recomp_context* ctx);
}

namespace {

constexpr u32 NM_SLOTS_CAP     = static_cast<u32>(nm::consts::Slots::kMaxWideSlots);
constexpr u32 SIXA_80154668    = nm::addr::player_hud_panel_bones;
constexpr u32 SIXA_801556F0    = nm::addr::player_hud_spirit_bar_bones;
constexpr u32 SIXA_80155B50    = nm::addr::player_hud_name_plate_bones;
constexpr u32 NM_SEL_REC       = nm::addr::select_picks;
constexpr u32 NM_SEL_REC_SIZE  = 12u;
static_assert(nm::view::WrestlerView::kStride == nm::consts::RecordSize::kWrestler);

constexpr u8 MS_LEGAL      = 0u;
constexpr u8 MS_WAITING    = 1u;
constexpr u8 MS_ELIMINATED = 2u;
constexpr int MS_RULE_RINGSIDE = 0;
constexpr int MS_JOB_TEAM      = 2;

#define GAME_PTR(p) ((static_cast<u32>(p)) >= nm::consts::Memory::kRdramMin && (static_cast<u32>(p)) < nm::consts::Memory::kReadableEnd)
#define BTN_A     0x8000u
#define BTN_B     0x4000u
#define BTN_Z     0x2000u
#define BTN_START 0x1000u
#define BTN_DU    0x0800u
#define BTN_DD    0x0400u
#define BTN_DL    0x0200u
#define BTN_DR    0x0100u
#define BTN_L     0x0020u
#define BTN_R     0x0010u
#define BTN_CU    0x0008u
#define BTN_CD    0x0004u
#define BTN_CL    0x0002u
#define BTN_CR    0x0001u

// True if `a` lies inside the (extended) guest RAM range used by the mod.
inline bool is_mod_ptr(u32 a) { return a >= nm::consts::Memory::kRdramMin && a < nm::consts::Memory::kReadableEnd; }

struct TeamsRtShare {
    // From teams_share_ptrs[0..37] (identical layout as native_teams.cpp):
    u32 live_addr;
    u32 per_side_addr;
    u32 slots_addr;
    u32 team_arr_addr;
    u32 dbg_rb_calls_addr;
    u32 dbg_rb_spared_addr;
    u32 dbg_ho_steps_addr;
    u32 dbg_ho_kept_addr;
    u32 elim_addr;
    u32 over_addr;
    u32 winner_addr;
    u32 co_final_addr;
    u32 last_out_addr;
    u32 legal_addr;
    u32 left_addr;
    u32 state_addr;
    u32 since_addr;
    u32 exit_addr;
    u32 leg_addr;
    u32 exit_t_addr;
    u32 steps_addr;
    u32 q_elims_addr;
    u32 q_elim_mask_addr;
    u32 q_next_legal_addr;
    u32 q_legal_seen_addr;
    u32 q_picks_addr;
    u32 q_takeovers_addr;
    u32 q_player_slot_addr;
    u32 q_player_acts_addr;
    u32 q_player_steps_addr;
    u32 sv_sole_addr;
    u32 sv_result_addr;
    u32 dbg_rt_calls_addr;
    u32 dbg_tl_calls_addr;
    u32 dbg_tl_dropped_addr;
    // Extra runtime share pointers:
    u32 q_qa_addr;
    u32 pending_n_addr;
    u32 pending_elim_addr;
    u32 teams_trace_addr;
    u32 qa_sv_p1_addr;
    u32 qa_tag_reach_addr;
    u32 qa_apron_addr;
    u32 dbg_taunt_kept_addr;
    u32 dbg_taunt_dropped_addr;
    u32 qa_sv_taunt_stock_addr;
    u32 scratch_addr;  // 48 u32s in RDRAM for game-function out/in arrays
    // Menu / Select / Rules / Panel share pointers (Batch 44):
    u32 sv_size_addr;
    u32 sv_pick_addr;
    u32 sv_pick_b_addr;
    u32 sv_armed_addr;
    u32 sv_rules_word_addr;
    u32 sv_rules_set_addr;
    u32 dbg_sv_rules_addr;
    u32 dbg_sv_rules_qa_addr;
    u32 dbg_sv_boxes_addr;
    u32 dbg_sv_panel_calls_addr;
    u32 dbg_sv_panel_last_addr;
    u32 sv_box_frame_addr;
    u32 sv_box_photo_addr;
    u32 sv_box_mark_addr;
    u32 sv_box_idle_addr;
    u32 fn_draw_lumberjacks;
    u32 dbg_pm_calls_addr;
};

TeamsRtShare g_sh{};
bool g_sh_ready = false;
nm::RemovalLog g_log;

// Appends a string to the pending log line.
inline void removal_s(const char* s) { g_log.s(s); }
// Appends a number to the pending log line.
inline void removal_num(s32 v) { g_log.num(v); }
// Emits the pending log line.
inline void removal_say() { g_log.say(); }

// Proxy accessors into RDRAM-shared fields of `tm`:
template <typename T>
struct SharedScalar {
    u32* addr;
    // Proxy operations: every read or write goes straight to the guest word at *addr, so the
    // value stays in step with the other modules that share it.
    Ref<T> ref() const { return nm::ref<T>(*addr); }
    operator T() const { return static_cast<T>(ref()); }
    T operator=(T v) const { ref() = v; return v; }
    T operator=(const SharedScalar& o) const { const T v = o; ref() = v; return v; }
    T operator|=(T v) const { ref() |= v; return static_cast<T>(ref()); }
    T operator&=(T v) const { ref() &= v; return static_cast<T>(ref()); }
    T operator+=(T v) const { ref() += v; return static_cast<T>(ref()); }
    T operator-=(T v) const { ref() -= v; return static_cast<T>(ref()); }
    T operator++() const { ref() += static_cast<T>(1); return static_cast<T>(ref()); }
    T operator++(int) const { return ref()++; }
    T operator--() const { ref() -= static_cast<T>(1); return static_cast<T>(ref()); }
    T operator--(int) const { return ref()--; }
};

// Byte array living in guest memory, indexed like a normal array.
struct SharedU8Arr  { u32* addr; Ref<u8>  operator[](int i) const { return nm::ref<u8>(*addr + static_cast<u32>(i)); } };
// 16-bit array living in guest memory.
struct SharedU16Arr { u32* addr; Ref<u16> operator[](int i) const { return nm::ref<u16>(*addr + 2u * static_cast<u32>(i)); } };
// 32-bit unsigned array living in guest memory.
struct SharedU32Arr { u32* addr; Ref<u32> operator[](int i) const { return nm::ref<u32>(*addr + 4u * static_cast<u32>(i)); } };
// 32-bit signed array living in guest memory.
struct SharedS32Arr { u32* addr; Ref<s32> operator[](int i) const { return nm::ref<s32>(*addr + 4u * static_cast<u32>(i)); } };

struct TeamsProxy {
    // Shared with native_teams.cpp / native_story.cpp / teams.c via RDRAM:
    SharedU8Arr  team{&g_sh.team_arr_addr};
    SharedU8Arr  state{&g_sh.state_addr};
    SharedU32Arr since{&g_sh.since_addr};
    SharedU8Arr  exit{&g_sh.exit_addr};
    SharedU8Arr  leg{&g_sh.leg_addr};
    SharedU16Arr exit_t{&g_sh.exit_t_addr};
    SharedScalar<s32> live{&g_sh.live_addr};
    SharedScalar<s32> per_side{&g_sh.per_side_addr};
    SharedScalar<s32> elim{&g_sh.elim_addr};
    SharedScalar<s32> slots{&g_sh.slots_addr};
    SharedS32Arr legal{&g_sh.legal_addr};
    SharedS32Arr left{&g_sh.left_addr};
    SharedScalar<s32> winner{&g_sh.winner_addr};
    SharedScalar<s32> over{&g_sh.over_addr};
    SharedScalar<u32> steps{&g_sh.steps_addr};
    SharedScalar<u32> q_elims{&g_sh.q_elims_addr};
    SharedScalar<u32> q_legal_seen{&g_sh.q_legal_seen_addr};
    SharedScalar<u32> q_elim_mask{&g_sh.q_elim_mask_addr};
    SharedScalar<u32> q_next_legal{&g_sh.q_next_legal_addr};
    SharedScalar<u32> q_picks{&g_sh.q_picks_addr};
    SharedScalar<u32> q_qa{&g_sh.q_qa_addr};
    SharedScalar<u32> q_takeovers{&g_sh.q_takeovers_addr};
    SharedScalar<u32> q_player_acts{&g_sh.q_player_acts_addr};
    SharedScalar<u32> q_player_steps{&g_sh.q_player_steps_addr};
    SharedScalar<u8>  q_player_slot{&g_sh.q_player_slot_addr};
    SharedScalar<s32> last_out{&g_sh.last_out_addr};
    SharedScalar<s32> co_final{&g_sh.co_final_addr};
    // Private runtime-only fields (fast native C++ storage):
    s32 prev_tgt[NM_SLOTS_CAP]{};
    s32 st_last[NM_SLOTS_CAP]{};
    u16 st_steps[NM_SLOTS_CAP]{};
    int armed = 0;
    u32 q_tags[2]{};
    u32 q_apron = 0, q_pins_stopped = 0, q_left_ring = 0, q_gone = 0, q_stray = 0;
    u32 q_tagged_in = 0, q_ring_max = 0, q_waiting_in = 0, q_errors = 0;
    u32 q_targets_fixed = 0, q_pairs_kept = 0, q_stuck = 0, q_countouts = 0, q_walked = 0;
    u32 q_player_first = 0;
    u8 q_player_team = 0xFF;
    u16 floor_t[NM_SLOTS_CAP]{};
    u32 q_co_shown = 0, q_co_floor_min = 0, q_floor_max = 0, q_floor_steps = 0;
};

TeamsProxy tm;
static s8 hud_corner[NM_SLOTS_CAP], hud_pic[NM_SLOTS_CAP];

#define tm_pending_n      nm::ref<s32>(g_sh.pending_n_addr)
#define tm_pending_elim   nm::ref<s32>(g_sh.pending_elim_addr)
#define teams_trace       nm::ref<s32>(g_sh.teams_trace_addr)
#define sv_sole           nm::ref<s32>(g_sh.sv_sole_addr)
#define qa_sv_p1          nm::ref<s32>(g_sh.qa_sv_p1_addr)
#define qa_tag_reach      nm::ref<s32>(g_sh.qa_tag_reach_addr)
#define qa_apron          nm::ref<s32>(g_sh.qa_apron_addr)
#define dbg_taunt_kept    nm::ref<u32>(g_sh.dbg_taunt_kept_addr)
#define dbg_taunt_dropped nm::ref<u32>(g_sh.dbg_taunt_dropped_addr)
#define qa_sv_taunt_stock nm::ref<s32>(g_sh.qa_sv_taunt_stock_addr)
#define dbg_rb_calls      nm::ref<u32>(g_sh.dbg_rb_calls_addr)
#define dbg_rb_spared     nm::ref<u32>(g_sh.dbg_rb_spared_addr)
#define dbg_ho_steps      nm::ref<u32>(g_sh.dbg_ho_steps_addr)
#define dbg_ho_kept       nm::ref<u32>(g_sh.dbg_ho_kept_addr)
#define dbg_rt_calls      nm::ref<u32>(g_sh.dbg_rt_calls_addr)
#define dbg_tl_calls      nm::ref<u32>(g_sh.dbg_tl_calls_addr)
#define dbg_tl_dropped    nm::ref<u32>(g_sh.dbg_tl_dropped_addr)

// Game function lift_call wrappers:
// Ring quadrant (0-3) of a position vector.
inline s32 call_func_8012EC28(u32 vec) { return native::math_quadrant_of_vector(P<void>(vec)); }
// Stops the referee's pin count on `slot`.
inline void call_func_80116378(s32 slot) { native::wr_stop_pin_count(slot); }
// Runs the game's count-out update in the given mode.
inline void call_func_801166B8(s32 mode) { native::ringstage_count_out(nm_arg<s32>(mode)); }
// Plays a menu sound effect.
inline void call_sound(u32 id) { (void)native::aud_play_menu_sound(static_cast<s32>(id)); }
// Shows or hides a wrestler's model.
inline void call_player_show(s32 s, s32 show) { native::gta_show_model(s, show); }
// Runs the team-aware target switch for the wrestler record `self`; non-zero if it changed.
inline s32 call_retarget(u32 self, s32 flags) { return native::nm_teams_retarget(static_cast<s32>(self), flags); }
// Hands an elimination to the shared team layer (`how`: 0 fall, 1 count-out, 2 other).
inline void call_teams_eliminate(s32 slot, u32 how) { native_teams_eliminate_direct(slot, how); }
// Places a HUD quad's points from a position/scale/colour spec.
inline void call_func_800DC85C(u32 bones, u32 parts, u32 spec) { native::maf_place_hud_quad_points(P<void>(bones), P<void>(parts), P<void>(spec)); }
// Loads a picture file and its palette into a picture pair.
inline void call_func_8000F944(u32 pair, s32 file, s32 pal) { native::sls_load_picture_and_palette(P<void>(pair), file, pal); }
// Points a model part at a loaded picture pair.
inline void call_func_800DC818(u32 part, u32 pair) { native::core_set_part_picture_pointers(P<void>(part), P<void>(pair)); }
// Shows the per-side number counters beside the HUD panels.
inline void call_func_800E0A0C(u32 counts) { native::htm_show_player_hud_counts(P<s16>(counts)); }
// Non-zero if the wrestler stands in his team's tag zone on the apron.
inline s32 call_func_801381E0(u32 w) { return native::phys_at_own_tag_corner(P<void>(w)); }
// Non-zero if two wrestlers' bodies are within tagging reach.
inline s32 call_func_801384A0(u32 a, u32 b) { return native::core_bodies_within_range(static_cast<s32>(a), static_cast<s32>(b)); }
// Signed difference between two angles.
inline s32 call_func_8012E294(s32 a, s32 b) { return native::math_angle_difference(a, b); }
// Rolls a `chance`-in-1000 probability.
inline s32 call_func_8012E040(s32 chance) { return native::core_chance_in_1000(chance); }
// Starts a plan for the CPU wrestler currently being decided.
inline void call_func_800FCEB4(s32 plan) { native::ai_set_plan(plan); }
// Picks a plan for the current CPU wrestler from a weighted table.
inline void call_func_800FCFA4(u32 table) { native::ai_pick_plan_from_table(P<u16>(table)); }
// Marks a tag partner's apron bits so the game's tag can reach him.
inline void call_func_80137FD0(u32 w) { native::phys_mark_tag_man_apron_bits(P<void>(w)); }

void teams_player_reach(void);
void teams_taunt_choice(s32 s);
u32 dbg_dodge_hook, dbg_dodge_late, dbg_dodge_runners, dbg_dodge_added, dbg_dodge_game, dbg_dodge_partner, dbg_dodge_watch;
u32 dbg_home_legs, dbg_home_done, dbg_home_gaveup, dbg_home_swaps;

// Ends the match through the game's own routine: copies up to four winner and loser slots
// into guest scratch memory and passes the finish kind and whether to tally the result.
inline void call_end_match(const s32* w, const s32* l, u32 how, s32 tally) {
    const auto wb = nm::ptr<s32>(g_sh.scratch_addr);
    const auto lb = nm::ptr<s32>(g_sh.scratch_addr + 16u);
    for (int i = 0; i < 4; i++) { wb[i] = w[i]; }
    for (int i = 0; i < 4; i++) { lb[i] = l[i]; }
    native::crowd_match_end(nm_arg<s32>(static_cast<s32>(wb.a)), nm_arg<s32>(static_cast<s32>(lb.a)), nm_arg<s32>(static_cast<s32>(how)), nm_arg<s32>(tally));
}

struct HudSpec { s16 x, y; f32 ax, ay; float sx, sy; u8 r, g, b, a; };

// Serialises a HudSpec into guest scratch memory and returns its address.
inline u32 write_hud_spec(const HudSpec& spec) {
    const nm::view::HudSpriteView dst(g_sh.scratch_addr + 32u);
    dst.x() = spec.x;
    dst.y() = spec.y;
    dst.anchor_x() = spec.ax;
    dst.anchor_y() = spec.ay;
    dst.scale_x() = spec.sx;
    dst.scale_y() = spec.sy;
    dst.red() = spec.r;
    dst.green() = spec.g;
    dst.blue() = spec.b;
    dst.alpha() = spec.a;
    return dst.addr();
}

// Copies the per-side score counts into guest scratch memory and returns the address.
inline u32 write_score_counts(const s16* counts) {
    const auto dst = nm::ptr<s16>(g_sh.scratch_addr + 112u);
    for (u32 i = 0; i < NM_SLOTS_CAP; i++) dst[static_cast<s32>(i)] = counts[i];
    return dst.a;
}

// Measures from one guest position to another with the game's routine and copies the nine
// result floats (distance, angle, ...) out to the host.
inline void call_measure_dodge(u32 from, u32 to, float* out9) {
    const auto dst = nm::ptr<f32>(g_sh.scratch_addr + 64u);
    (void)native::math_measure_between_points(static_cast<s32>(from), static_cast<s32>(to), dst);
    for (u32 i = 0; i < 9u; i++) out9[i] = dst[static_cast<s32>(i)];
}

// Typed view of the wrestler record for slot `s`.
static inline nm::view::WrestlerView wrestler(int s) { return nm::view::WrestlerView(nm::addr::wrestler_records)[s]; }
// Address of the wrestler record for slot `s`.
static inline u32 rec(int s) { return wrestler(s).addr(); }
// True if the slot holds a wrestler (id != -1).
static inline int present(int s) { return static_cast<s16>(wrestler(s).superstar_s()) != -1; }
// True if the slot is CPU-controlled (role bit 8).
static inline int cpu(int s) { return (wrestler(s).control_flags() & 8u) != 0u; }
// Ring X of slot `s`.
static inline float wx(int s) { return wrestler(s).x(); }
// Ring Z of slot `s`.
static inline float wz(int s) { return wrestler(s).z(); }
// Absolute value.
static inline float fabs_f(float v) { return v < 0.0f ? -v : v; }
// Square root by 20 Newton iterations.
static inline float sqrt_f(float v) { if (v <= 0.0f) return 0.0f; float x = v > 1.0f ? v : 1.0f; for (int i = 0; i < 20; i++) x = 0.5f * (x + v / x); return x; }
// Ground distance between two slots.
static inline float dist2(int a, int b) { float dx = wx(a) - wx(b), dz = wz(a) - wz(b); return sqrt_f(dx * dx + dz * dz); }
// The opposing team's index.
static inline int other(int t) { return t ^ 1; }

static u32 r6_tt_h, r6_tt_c, r6_cr, r6_cr_bad, r6_tmask, r6_cam_ok, r6_cam_far;

#define P_WAIT          55       // ai_plan_55_wait_for_target: no buttons
#define P_WALK          60       // ai_plan_60_walk_back_along_apron: its step 1 holds built_buttons for step_counter steps (a walk leg)

#define T_SECOND        30
#define T_APRON_IN      120.0f   // the line of waiting men on the apron past the first of a side: the first this far from the
#define T_APRON_STEP    30.0f    //  side's middle (the game's apron walk reaches ~120), the next ones this much nearer it
#define T_APRON_MIN     60.0f    // ... and never nearer the side's middle than this: the game's tag zone is past 20
                                 //  (at_own_tag_corner), and a waiting man drifts up to ~40 from his place (svfix 11-28:
                                 //  with the innermost place at 40, 4-16% of the apron samples stood outside the zone, where
                                 //  no tag reaches him and the player's C-up beside him went out through the ropes)
#define T_AISLE_Z       620.0f   // the aisle, just up from its mouth by the ring (z 530)
#define T_BACK_Z        1150.0f  // up the ramp: past here an eliminated man is out of sight (hidden, put away)
#define T_EXIT_MAX      (35 * T_SECOND)   // an eliminated man is put away at most this long after his elimination
#define T_PARK_Z        7000.0f

enum { T_EXIT_NONE = 0, T_EXIT_RING, T_EXIT_WALK, T_EXIT_GONE };

// ---- the apron line --------------------------------------------------------------------------------------------------
// his facing on the apron: the side the point is on, that side's angle (set_up_match_wrestlers does the same for 1 / 3)
static s32 apron_facing(int s) {
    const auto w = wrestler(s);
    const s32 q = call_func_8012EC28(w.field_ptr<void>(nm::field::Wrestler::x).a);
    return (q >= 0 && q < 4) ? static_cast<s32>(nm::ptr<s32>(nm::addr::side_angles_2)[q]) : static_cast<s32>(w.facing());
}
// Teleports a wrestler to an apron spot: sets position and the whole position history (so
// no motion is inferred), marks his area as apron, and faces him along that ring side.
static void put_on_apron(int s, float x, float z) {
    const auto w = wrestler(s);
    const float y = w.y();
    w.x() = x;
    w.z() = z;
    const nm::view::Vec3fView hist(w.field_ptr<void>(nm::field::Wrestler::body_x));
    for (int i = 0; i < 5; i++) { hist[i].x() = x; hist[i].y() = y; hist[i].z() = z; }
    w.area_bits() = static_cast<u16>((w.area_bits() & ~7u) | 2u);
    w.facing() = apron_facing(s);
}
// waiting man k of team t (k 0: where the game puts slot 1 / 3), along the team's two apron sides from its corner
static void apron_spot(int t, int k, float* x, float* z) {
    const u32 spot_addr = nm::addr::tag_start_spot_x + 4u * static_cast<u32>(t * 2 + 1);
    float x1 = static_cast<float>(static_cast<s16>(nm::ref<s16>(spot_addr)));
    float z1 = static_cast<float>(static_cast<s16>(nm::ref<s16>(spot_addr + 2u)));
    float sx = x1 < 0 ? -1.0f : 1.0f, sz = z1 < 0 ? -1.0f : 1.0f, ax = fabs_f(x1), az = fabs_f(z1);
    int on_x = ax >= az;                                         // (his side: the apron line x = +-ax, else z = +-az)
    float line = on_x ? ax : az, along = on_x ? az : ax;         // (along: from the side's middle toward the corner)
    int side_x = (k & 1) ? !on_x : on_x;                         // (odd k: the other side of the corner, the same distance)
    // (the first of each side at the game's tag spot (180 from the side's middle: where it puts slot 1 / 3, and where the
    //  game's climb back onto the apron, state 146, lands a man); the others inside the game's apron walk, which reaches
    //  about 120 from the middle -- 120, 90, 60 (svfix 11-28; were 110, 75, 40) -- so a man knocked off walks back to his
    //  place (apronaudit fix 3) and the innermost one, with his drift, stays in the team's tag zone)
    float a = (k >> 1) == 0 ? along : T_APRON_IN - T_APRON_STEP * (float)((k >> 1) - 1);
    if (a < T_APRON_MIN) a = T_APRON_MIN;
    if (side_x) { *x = sx * line; *z = sz * a; } else { *x = sx * a; *z = sz * line; }
}

// ---- partners: a waiting man's is his legal man; the legal man's the man he tags next --------------------------------
// Sets a wrestler's partner slot, writing only on change.
static void set_partner(int s, int p) { const auto w = wrestler(s); if (w.partner_slot_c() != p) w.partner_slot_c() = p; }
// True if the wrestler's area is the apron.
static int on_apron(int s) { return (wrestler(s).area_bits() & 7u) == 2u; }
// Chooses the team's next man to tag in: the longest-waiting man, preferring those on the
// apron; for a player-controlled legal man, the waiting man nearest to him instead.
static int pick_next(int t) {
    int L = tm.legal[t], best = -1, near_best = -1; u32 since = 0xFFFFFFFFu; float nd = 1e9f;
    for (int pass = 0; pass < 2 && best < 0; pass++)            // (on the apron first; then any of them)
        for (int s = 0; s < tm.slots; s++) {
            if (tm.team[s] != t || tm.state[s] != MS_WAITING || !present(s)) continue;
            if (pass == 0 && !on_apron(s)) continue;
            if (tm.since[s] < since) { since = tm.since[s]; best = s; }
            float d = L >= 0 ? dist2(L, s) : 0; if (d < nd) { nd = d; near_best = s; }
        }
    if (L >= 0 && !cpu(L) && near_best >= 0) return near_best;   // (a player's legal man: the one nearest him)
    return best;
}
// ONE PARTNER (b8): the legal man and the man he tags next are each other's partner -- the game's own tag pair, as in its
// two-a-side match; the other waiting men have none (+0x0C their own slot: the game's "a man without a partner"), so they
// wait on the apron (non_legal_man_free_to_act 0: they neither come in for saves nor roam) until the turn comes round to
// them. b6, every waiting man the legal man's partner: each fall broken up by three men at once, all eight brawling on the
// floor and backstage (where no count-out runs) -- 2 eliminations in 80 minutes of a 4-on-4.
static void relink(int t) {
    int L = tm.legal[t];
    int p = L >= 0 ? pick_next(t) : -1;
    for (int s = 0; s < tm.slots; s++) {
        if (tm.team[s] != t || !present(s) || s == L) continue;
        if (tm.state[s] == MS_ELIMINATED || s != p) set_partner(s, s);
        else set_partner(s, L);
    }
    if (L < 0) return;
    if (p >= 0 && wrestler(L).partner_slot_c() != p) tm.q_picks++;
    set_partner(L, p >= 0 ? p : L);
}
// a computer man's target: the other side's legal man (a player picks his own -- C-right)
static void aim(int s) {
    if (s < 0 || !cpu(s) || tm.state[s] == MS_ELIMINATED) return;
    int o = tm.legal[other(tm.team[s])];
    const auto w = wrestler(s);
    if (o >= 0 && w.target_slot() != o) {
        const s32 st = w.state();
        if (st <= static_cast<s32>(nm::consts::WrestlerStateId::kRunning)) w.target_slot() = o;               // (only on his feet: in a hold or a move +0x08 is his pair's)
    }
}
// Re-aims every CPU wrestler of the match at the opposing legal man.
static void aim_all(void) { for (int s = 0; s < tm.slots; s++) if (tm.team[s] != 0xFF && present(s)) aim(s); }

static void home_reset(void); static void home_set(int s, int kk); static void home_tag(int out, int in); static int teams_steady_partner(void);   // (more than three a side: below)
// ---- the tag zone of a team match (svfix 11-28) ------------------------------------------------------------------------------
// The game's tag reaches a man on the apron only "at his team's corner" (at_own_tag_corner, 0x801381E0, and only it reads these
// two ROM constants: past 20 on both x and z toward his corner -- f64 20.0 at 0x80151750 for the team with +0xE9 0x20, -20.0
// at 0x80151758 for the other), the quarter of the apron round a stock tag team's one waiting man. A team of three or more
// waits in a line along its two sides, and the game keeps the men on it about 66 apart (the bodies push each other: the
// apron_* traces), so a side's part of that quarter (20 .. 180 from the side's middle) holds three men at most -- the fourth
// of an 8-on-8's side is pushed past the line, out of every tag (the player's C-up before him went out through the ropes;
// f12 .. f15). With the team layer live the zone is the team's own two apron sides instead -- what "his corner" is for a
// team that waits along both: the same test with the bounds at the far ends of those sides (-260 / +260), so only the other
// team's two sides are out. Put back to the ROM's 20 / -20 whenever no team match is live (the stock tag match: as ever).
static int zone_set;
// Widens (on) or restores (off) the two constants the game uses for its tag-zone test.
static void zone_team(int on) {
    if (on == zone_set && !on) return;                            // (on: every step -- an overlay load would bring the ROM's back)
    nm::f64_20_3() = on ? -260.0 : 20.0;
    nm::f64_minus_20() = on ? 260.0 : -20.0;
    zone_set = on;
}
// Forces the stock tag-zone constants back; called at the start of every match.
void teams_zone_reset(void) { zone_set = -1; zone_team(0); }   // (slots.c match_slots_setup: every match starts with the ROM's)
// ---- set-up (slots.c match_slots_setup, after the game's set_up_match_wrestlers) --------------------------------------

// Sets up a team match after the game has placed its wrestlers: assigns teams, marks the
// first man of each side legal and the rest waiting on the apron line, shares a player's
// controller across his whole team, links partners and targets, and logs the layout.
void teams_setup(int slots) {
    
    zone_team(0);
    tm.live = 0;
    native_teams_set_elim_mask(0);
    int n = tm_pending_n;
    tm_pending_n = 0;
    // Only a tag match with tags (not tornado) becomes a team match.
    const u32 mf = static_cast<u32>(static_cast<s32>(nm::match_flags()));
    if (n < 2) return;
    if (!(mf & nm::consts::MatchFlags::kTeamLow) || (static_cast<u32>(static_cast<s32>(nm::match_rules())) & 0x40u)) {            // (the game's tag match, one legal man a side: else nothing)
        removal_s("teams: not a tag match with tags (flags "); removal_num((s32)mf); removal_s(") -- left as it is"); removal_say();
        return;
    }
    // Reset all per-slot and QA state.
    for (int s = 0; s < NM_SLOTS_CAP; s++) { tm.team[s] = 0xFF; tm.state[s] = MS_LEGAL; tm.since[s] = 0; tm.exit[s] = 0; tm.leg[s] = 0; tm.exit_t[s] = 0; }
    tm.per_side = n; tm.elim = tm_pending_elim; tm.slots = slots; tm.winner = 0; tm.over = 0; tm.steps = 0;
    tm.q_tags[0] = tm.q_tags[1] = 0; tm.q_elims = tm.q_legal_seen = tm.q_elim_mask = tm.q_apron = tm.q_pins_stopped = 0;
    tm.q_left_ring = tm.q_gone = tm.q_next_legal = tm.q_stray = tm.q_picks = tm.q_tagged_in = tm.q_ring_max = tm.q_waiting_in = tm.q_errors = tm.q_targets_fixed = tm.q_pairs_kept = tm.q_stuck = tm.q_countouts = tm.q_walked = tm.q_takeovers = tm.q_player_acts = tm.q_player_steps = 0;
    tm.q_player_slot = 0xFF; tm.q_player_team = 0xFF; tm.q_player_first = 0xFF; tm.last_out = -1;
    for (int s = 0; s < NM_SLOTS_CAP; s++) { tm.st_last[s] = -1; tm.st_steps[s] = 0; tm.floor_t[s] = 0; }
    tm.q_co_shown = tm.q_co_floor_min = tm.q_floor_max = tm.q_floor_steps = 0;
    tm.left[0] = tm.left[1] = 0; tm.legal[0] = tm.legal[1] = -1;
    int k[2] = { 0, 0 };
    home_reset();
    // Assign teams; extra men (slots 4+) get role bits fixed and a place on the apron.
    for (int s = 0; s < slots; s++) {
        if (!present(s)) continue;
        int t = (s >> 1) & 1;
        tm.team[s] = (u8)t; tm.left[t]++;
        const auto w = wrestler(s);
        if (s == t * 2) { tm.state[s] = MS_LEGAL; tm.legal[t] = s; continue; }   // (slot 0 / 2: the game's legal men)
        tm.state[s] = MS_WAITING; tm.since[s] = (u32)k[t];
        int kk = k[t]++;
        home_set(s, kk);                                         // (his place in the line: more than three a side, home_cpu)
        if (s >= 4) {                                            // (slots 1 / 3 are the game's own: as it set them)
            u8 role = static_cast<u8>(w.control_flags() & static_cast<u8>(~0x37u));              // (no legal, corner, waiting-outside, held-back, valet bits)
            role |= static_cast<u8>(wrestler(t * 2).control_flags() & nm::consts::WrestlerFlags::ControlFlags::kSideSelect);            // (his team's corner bit, as the game gave its first man: b1's
                                                                 //  log -- team B, slots 2 / 3, carry it; their corner is + +)
            w.control_flags() = role;
            float x, z; apron_spot(t, kk, &x, &z); put_on_apron(s, x, z);
        }
        if (on_apron(s)) tm.q_apron++;
    }
    if (tm.legal[0] < 0 || tm.legal[1] < 0) { tm.q_errors++; removal_s("teams: a side has no man in its first slot -- left as it is"); removal_say(); return; }
    for (int s = 0; s < slots; s++) if (tm.team[s] != 0xFF && s != tm.legal[tm.team[s]]) wrestler(s).control_flags() &= static_cast<u8>(~nm::consts::WrestlerFlags::ControlFlags::kInPlay);
    // a player's team: every man of it on his controller (the computer's bit on all but the legal man, as the game gives the
    // partner of a one-player tag team), so the tag and the take-over pass the player from man to man
    // A player's team: every member reads that player's controller.
    const auto slot_ctrl = nm::ptr<s32>(nm::addr::slot_controllers_in_match);
    const auto slot_pad = nm::ptr<s32>(nm::addr::match_slot_controllers);
    for (int tt = 0; tt < 2; tt++) {
        int lead = tt * 2;
        if (cpu(lead)) continue;
        tm.q_player_slot = (u8)lead; tm.q_player_team = (u8)tt; tm.q_player_first = (u32)lead;
        for (int s = 0; s < slots; s++) {
            if (tm.team[s] != tt || s == lead) continue;
            slot_ctrl[s] = static_cast<s32>(slot_ctrl[lead]);
            slot_pad[s] = static_cast<s32>(slot_pad[lead]);
            wrestler(s).control_flags() |= 8u;
        }
        removal_s("teams: team "); removal_num(tt); removal_s(" is a player's (slot "); removal_num(lead); removal_s(", controller ");
        removal_num(slot_ctrl[lead]); removal_s(")"); removal_say();
    }
    // Partners, targets and bookkeeping; then log the set-up.
    relink(0); relink(1);
    for (int s = 0; s < slots; s++) if (tm.team[s] != 0xFF && s >= 4) wrestler(s).target_slot() = tm.legal[other(tm.team[s])];
    tm.q_legal_seen = (1u << tm.legal[0]) | (1u << tm.legal[1]);
    for (int s = 0; s < NM_SLOTS_CAP; s++) tm.prev_tgt[s] = s < slots ? static_cast<s32>(wrestler(s).target_slot()) : -1;
    for (int s = 0; s < NM_SLOTS_CAP; s++) { hud_corner[s] = -1; hud_pic[s] = -1; }   // (every panel placed by teams_hud at its first call: rc1 showed UNDERTAKER at 0:05 in team A's lower corner -- the game's own corners are not slot k at k)
    tm.live = 1; tm.armed = 1; tm.q_qa = 1; sv_sole = 0; tm.co_final = -1;
    native_teams_set_elim_mask(0);
    removal_s("teams: set up "); removal_num(n); removal_s(" a side, slots "); removal_num(slots); removal_s(", elimination "); removal_num(tm.elim);
    removal_s(", tag spots "); for (int i = 0; i < 4; i++) { removal_num(nm::ref<s16>(nm::addr::tag_start_spot_x + 4u * static_cast<u32>(i))); removal_s(","); removal_num(nm::ref<s16>(nm::addr::tag_start_spot_x + 4u * static_cast<u32>(i) + 2u)); removal_s(" "); }
    removal_say();
    for (int s = 0; s < slots; s++) {
        if (tm.team[s] == 0xFF) continue;
        const auto w = wrestler(s);
        removal_s("teams:  slot "); removal_num(s); removal_s(" team "); removal_num(tm.team[s]); removal_s(" id "); removal_num(w.superstar_s());
        removal_s(" role "); removal_num(w.control_flags()); removal_s(" partner "); removal_num(w.partner_slot_c()); removal_s(" target "); removal_num(w.target_slot());
        removal_s(" area "); removal_num(w.area_bits()); removal_s(" at "); removal_num((s32)wx(s)); removal_s(","); removal_num((s32)wz(s)); removal_s(" facing "); removal_num(w.facing());
        removal_say();
    }
}
// an area change (the men taken to another area and set up there again by the game): the team stays as it is
static void put_away(int s);
// After the game moves everyone to another area, hides again the eliminated men who had
// already been put away.
void teams_area_change(void) {
    if (!tm.live) return;
    // (the game's area change takes every man to the new area's arrival places, the eliminated ones put away too -- b6: two
    //  eliminated men back among the others backstage): out of sight again
    int n = 0;
    for (int s = 0; s < tm.slots; s++) if (tm.team[s] != 0xFF && tm.state[s] == MS_ELIMINATED && tm.exit[s] == T_EXIT_GONE) { put_away(s); n++; }
    removal_s("teams: the area changed -- the teams kept, eliminated men put away again: "); removal_num(n); removal_say();
}

// ---- the elimination ---------------------------------------------------------------------------------------------------
// Marks a man as waiting, stamped so that he is last in the tag rotation.
static void begin_waiting(int s) { tm.state[s] = MS_WAITING; tm.since[s] = 1000u + tm.steps; }
#ifdef ARCADE_TEST
// Makes `s` his team's legal man: role bit, legal-time counter and entry stamina.
static void make_legal(int t, int s) {
    const auto w = wrestler(s);
    tm.legal[t] = s; tm.state[s] = MS_LEGAL;
    w.control_flags() |= nm::consts::WrestlerFlags::ControlFlags::kInPlay;                                     // (the legal man, as the hand-over makes him)
    w.legal_time() = 0; w.tag_stamina() = static_cast<s16>(w.stamina());
    tm.q_legal_seen |= 1u << s;
}
// THE TAKE-OVER (2026-11-26: when a human's man is eliminated, the human takes over his team's next man still in
// and plays on until his whole team is out). The game's own way, as its tag hand-over passes a player from one man to the
// other (hand_over_legal_man): the computer bit +0xE9 8 moves -- the eliminated man becomes the computer's (his walk out is
// its), the man taking over loses it, and the game reads the player's controller for him from then on (read_slot_controls:
// a man without the computer bit gets his controller's buttons; his controller is the team's, set at the start as the game
// gives a one-player tag team -- set_up_wrestlers' partners share one controller). Nothing of his is written: state, target,
// buttons and plans stay the game's and the player's. The man taking over: the legal man now, else the first still in.
static void note_sole_survivor(void);
static void aim(int s);
// When the player's man is eliminated, passes the player's controller to a surviving
// teammate (the legal man if possible) and makes the eliminated man CPU-controlled.
static void take_over(int t, int s) {
    int n = tm.legal[t];
    if (n < 0 || n == s) for (int k = 0; k < tm.slots; k++) if (tm.team[k] == t && tm.state[k] != MS_ELIMINATED && present(k)) { n = k; break; }
    if (n < 0 || !cpu(n)) return;
    // (round 6, b26: the man taken over kept the target his computer player had -- a waiting man's is his legal partner, the
    //  tag's -- so the player started on a teammate. While he is still the computer's: aimed as every computer man is, at the
    //  other side's legal man (aim); from then on his target is the player's, C-right)
    aim(n);
    const auto slot_ctrl = nm::ptr<s32>(nm::addr::slot_controllers_in_match);
    const auto slot_pad = nm::ptr<s32>(nm::addr::match_slot_controllers);
    slot_ctrl[n] = static_cast<s32>(slot_ctrl[s]);
    slot_pad[n] = static_cast<s32>(slot_pad[s]);
    wrestler(n).control_flags() &= static_cast<u8>(~8u);
    wrestler(s).control_flags() |= 8u;
    tm.q_takeovers++; tm.q_player_slot = (u8)n; tm.q_player_acts = 0; tm.q_player_steps = 0;
    removal_s("teams: TAKE-OVER: the player's slot "); removal_num(s); removal_s(" out -> he plays slot "); removal_num(n);
    removal_s(" (controller "); removal_num(slot_ctrl[n]); removal_s(")"); removal_say();
}
// Test-build elimination: marks the man out, updates counts and masks, ends the match when
// a side is empty, promotes the next legal man, runs the take-over and relinks both teams.
static void eliminate(int s, const char* how) {
    int t = tm.team[s];
    if (t == 0xFF || tm.state[s] == MS_ELIMINATED) return;
    int was_legal = tm.state[s] == MS_LEGAL, was_player = !cpu(s);
    tm.state[s] = MS_ELIMINATED; tm.exit[s] = T_EXIT_RING; tm.exit_t[s] = 0; tm.leg[s] = 0;
    tm.left[t]--; tm.q_elims++; tm.q_elim_mask |= 1u << s; tm.last_out = s;
    native_teams_set_elim_mask(tm.q_elim_mask);
    wrestler(s).control_flags() &= static_cast<u8>(~nm::consts::WrestlerFlags::ControlFlags::kInPlay);
    removal_s("teams: ELIMINATED slot "); removal_num(s); removal_s(" (team "); removal_num(t); removal_s(", "); removal_s(how);
    removal_s(") at "); removal_num((s32)(tm.steps / T_SECOND)); removal_s(" s; left "); removal_num(tm.left[0]); removal_s(" - "); removal_num(tm.left[1]);
    removal_say();
    if (tm.left[t] <= 0) { tm.over = 1; tm.winner = other(t) + 1; tm.legal[t] = -1; removal_s("teams: the match is over: team "); removal_num(other(t)); removal_s(" wins"); removal_say(); note_sole_survivor(); return; }
    if (was_legal || tm.legal[t] == s) {
        tm.legal[t] = -1;
        int n = pick_next(t);
        if (n >= 0) { make_legal(t, n); tm.q_next_legal++; removal_s("teams: next legal man: slot "); removal_num(n); removal_say(); }
    }
    if (was_player) take_over(t, s);
    relink(t); relink(other(t));
    aim_all();
}
#else
// Elimination in the shipped build: forwards to the shared team layer with the cause.
static void eliminate(int s, const char* how) {
    
    u32 kind = (how && how[0] == 'c') ? 1u : (how && how[0] == 'o') ? 2u : 0u;
    call_teams_eliminate((s32)s, kind);
}
#endif
// The match over by our own count (the count-out above): the game's end -- end_match_with_result with the winners (the side
// left, its legal man first, three at most: the game's lists) and the last man out, the count-out and the match's end -- and
// the bell, as a story's scripted count-out ends it (story.c story_co_call).
static void end_by_sides(int tally) {
    int wt = tm.winner - 1;
    if (wt < 0) return;
    s32 w[4] = { -1, -1, -1, -1 }, l[4] = { tm.last_out, -1, -1, -1 };
    int k = 0;
    if (tm.legal[wt] >= 0) w[k++] = tm.legal[wt];
    for (int s = 0; s < tm.slots && k < 3; s++) if (tm.team[s] == wt && tm.state[s] != MS_ELIMINATED && s != tm.legal[wt] && present(s)) w[k++] = s;
    call_end_match(w, l, 0x80400u, tally);
    removal_s("teams: the match ended by the count-out: team "); removal_num(wt); removal_s(" wins"); removal_say();
}
// story.c story_co_call, the game's end check's count-out decision (match_end_check, a man's lost bit 0x10): 1 -- a Survivor
// Series' last man counted out (tm.co_final): the match's end with the side left as the winners (the game's check plays the
// bell and answers 1); 0 not ours
int teams_co_call(void) {
    if (!tm.live || !tm.elim || tm.co_final < 0) return 0;
    int L = tm.co_final;
    tm.co_final = -1;
    if (tm.state[L] != MS_ELIMINATED) eliminate(L, "count-out");
    if (!tm.over) return 0;
    end_by_sides(0);                                             // (the end check has tallied the count-out already)
    return 1;
}
// func_8011723C (logic.c arcade_elim_check): slot is out (a fall on him) -> 1 the match is over, 0 it goes on; -1 not ours
#ifdef ARCADE_TEST
// Fall handler for elimination matches: eliminates `slot`; returns 1 if the match is over,
// 0 if it goes on, -1 if the slot is not part of a live elimination match.
int teams_on_elim(s32 slot) {
    const u32 mf = static_cast<u32>(static_cast<s32>(nm::match_flags()));
    if ((mf & nm::consts::MatchFlags::kTeamLow) == 0u || (mf & nm::consts::MatchFlags::kEntrantRotation) != 0u) return -1;
    if (!tm.live || !tm.elim) return -1;
    if (slot < 0 || slot >= tm.slots || tm.team[slot] == 0xFF) return -1;
    if (tm.over) return 1;
    eliminate(slot, slot == tm.co_final ? "count-out" : "a fall");
    return tm.over ? 1 : 0;
}
#endif

// ---- the eliminated man's walk out -------------------------------------------------------------------------------------
static u16 dpad_to(float dx, float dz) {                         // (the eight ways: up +z, right +x -- gameplay.c)
    float ax = fabs_f(dx), az = fabs_f(dz);
    u16 b = 0;
    if (az > ax * 0.414f) b |= dz > 0.0f ? 0x0800 : 0x0400;
    if (ax > az * 0.414f) b |= dx > 0.0f ? 0x0100 : 0x0200;
    return b;
}
// Gives a CPU wrestler a fresh plan: resets step counters and flags and the same-plan timer.
static void give_plan(int s, nm::view::AiRecordView ai, s32 plan) {
    ai.plan() = plan;
    ai.plan_step() = 0;
    ai.plan_substep() = 0;
    ai.target_state_at_plan() = 0;
    ai.ai_flags() = static_cast<u8>((ai.ai_flags() & 0xFCu) | 1u);
    nm::ptr<u16>(nm::addr::cpu_same_plan_timers)[s] = 0u;
}
// Gives a CPU wrestler one walking leg toward (tx, tz): plan 60 holding the D-pad for 12-40
// steps, or the wait plan if he is already there.
static void give_leg(int s, nm::view::AiRecordView ai, float tx, float tz) {        // (plan 60 at its walking step: the D-pad held for a leg)
    float dx = tx - wx(s), dz = tz - wz(s);
    u16 dp = dpad_to(dx, dz);
    if (!dp) { give_plan(s, ai, P_WAIT); return; }
    int steps = (int)(sqrt_f(dx * dx + dz * dz) / 3.5f);
    if (steps < 12) steps = 12; else if (steps > 40) steps = 40;
    give_plan(s, ai, P_WALK);
    ai.plan_step() = 1;
    ai.built_buttons() = dp;
    ai.step_counter() = steps;
}
// the next point of his walk to the back: round the ring by its corner on the aisle's side, then up the aisle
static void exit_waypoint(int s, float* tx, float* tz) {
    float x = wx(s), z = wz(s), sx = x < 0 ? -1.0f : 1.0f;
    if (z > T_AISLE_Z - 60.0f) { *tx = 0.0f; *tz = T_BACK_Z + 100.0f; return; }   // (in the aisle: up it)
    if (z > 380.0f) { *tx = 0.0f; *tz = T_AISLE_Z; return; }                     // (by the aisle's side of the ring)
    if (fabs_f(x) > 380.0f) { *tx = sx * 470.0f; *tz = 470.0f; return; }         // (along his side to the corner)
    *tx = sx * 470.0f; *tz = z;                                                  // (behind the far side: out to its corner first)
}
// Parks an eliminated man far outside the arena, hides his model and marks him gone.
static void put_away(int s) {
    const auto w = wrestler(s);
    int back = wz(s) > T_BACK_Z;                                 // (walked there himself)
    float x = -1500.0f + 100.0f * (float)s, z = T_PARK_Z;
    w.x() = x; w.y() = 0.0f; w.z() = z;
    const nm::view::Vec3fView hist(w.field_ptr<void>(nm::field::Wrestler::body_x));
    for (int i = 0; i < 5; i++) { hist[i].x() = x; hist[i].y() = 0.0f; hist[i].z() = z; }
    w.area_bits() = static_cast<u16>((w.area_bits() & ~7u) | 4u);
    call_player_show(static_cast<s32>((u32)s), static_cast<s32>(0));
    if (tm.exit[s] == T_EXIT_GONE) return;                       // (again, after an area change)
    tm.exit[s] = T_EXIT_GONE; tm.q_gone++;
    removal_s("teams: slot "); removal_num(s); removal_s(back ? " walked to the back after " : " put away (not back by himself) after "); removal_num(tm.exit_t[s] / T_SECOND); removal_s(" s"); removal_say();
}

// ---- more than three a side (apronaudit fixes, approved 2026-11-28) ---------------------------------------
// The apron line of a team of four or more covers most of each rope side; the audit (STATE_apronaudit.md) measured what
// the stock rules do to it: a rebound knocks off every man on the apron within 66 whatever his team (knock_men_off_apron,
// 0x801211F8), a man knocked off climbs back at his team's corner (state 146's fixed points), and a player's legal man's
// tag partner moved to the nearest waiting man every second. Here, only above three a side:
//   1. a man's rope rebound (state 4) and his dives over the ropes (113, 114) never knock his own waiting teammates off
//      the apron: for the step the game's own skip (+0x80 bit 0, "busy", which knock_men_off_apron passes over) is set on
//      his teammates on the apron and put back after (teams_rebound_pre / _post, hooks_recomp.c on the three state steps,
//      reached through the state table 0x80144CF0). An opponent's rebound knocks them off as ever;
//   2. a player's legal man keeps his tag partner until a tag or an elimination (teams_steady_partner, teams_step);
//   3. a waiting man back on the apron after he was off it walks along the apron to his own place in the line
//      (apron_spot, his home_k; teams_home_target: the nearest the game's apron walk reaches): the game's plan 60 legs (the
//      D-pad along the side he is on; a place on the team's other side is swapped for its mirror on his), a computer man's
//      only, standing only, given when a leg is over (home_cpu, teams_cpu). His place passes at a tag from the man tagged in
//      to the man tagged out.
// True in a live team match with more than three a side.
static int big_teams(void) { return tm.live && tm.per_side > 3; }
// (1) the rebound's own team spared: runs natively in exe/WWFNoMercyRecomp/src/main/native/native_teams.cpp
//     (func_8010F624, func_8013BB78, func_8013B0B4). Kept under ARCADE_TEST for headless N64 tests only.
static int teams_steady_partner(void) { return big_teams(); }
static s8 home_k[NM_SLOTS_CAP];
static u8 home_off[NM_SLOTS_CAP], home_go[NM_SLOTS_CAP];
static u16 home_t[NM_SLOTS_CAP];
// dbg_home_* declared at top of anonymous namespace.
// Records a waiting man's index in his team's apron line.
static void home_set(int s, int kk) { if (s >= 0 && s < NM_SLOTS_CAP) home_k[s] = (s8)kk; }
// Clears all apron-line bookkeeping.
static void home_reset(void) { for (int s = 0; s < NM_SLOTS_CAP; s++) { home_k[s] = -1; home_off[s] = 0; home_go[s] = 0; home_t[s] = 0; } }
// where his walk ends: his place in the line (apron_spot puts every place but the corner's inside the game's apron walk)
void teams_home_target(int t, int k, float* x, float* z) { apron_spot(t, k, x, z); }
// After a tag, the man tagged out inherits the apron place of the man tagged in.
static void home_tag(int out, int in) {   // (the man tagged out takes the place the man tagged in leaves)
    if (out < 0 || in < 0 || out >= NM_SLOTS_CAP || in >= NM_SLOTS_CAP) return;
    home_k[out] = home_k[in]; home_k[in] = -1; home_go[out] = 0; home_off[out] = 1;   // (he walks back off the ring: home then)
}
// Walks a CPU waiting man back to his own apron place after he was knocked off: short
// D-pad legs along the side he is on, swapping places with a teammate when his own place
// lies on the team's other side. Gives up after 25 seconds.
static void home_cpu(int s) {
    if (!big_teams() || s < 0 || s >= tm.slots || tm.team[s] == 0xFF || tm.state[s] != MS_WAITING) return;
    if (!present(s) || !cpu(s) || home_k[s] < 0) return;
    const auto w = wrestler(s);
    if ((w.area_bits() & 7u) != 2u) { home_off[s] = 1; home_go[s] = 0; return; }   // (off the apron: when he is back)
    if (home_off[s]) { home_off[s] = 0; home_go[s] = 1; home_t[s] = 0; }
    if (!home_go[s]) return;
    if (++home_t[s] > 25 * T_SECOND) { home_go[s] = 0; dbg_home_gaveup++; return; }   // (not there in 25 s: the game's as he is)
    const nm::view::AiRecordView ai(nm::ai_record_now());
    if (ai.addr() < nm::consts::Memory::kRdramBase || ai.addr() >= nm::consts::Memory::kRdramWatchEnd) return;
    if (w.state() != static_cast<s32>(nm::consts::WrestlerStateId::kIdle)) return;    // (standing: walking by the D-pad)
    if (ai.plan() == P_WALK && ai.step_counter() > 0) return;                         // (on a leg)
    float hx, hz; teams_home_target(tm.team[s], home_k[s], &hx, &hz);
    float x = wx(s), z = wz(s);
    int on_z = fabs_f(z) >= fabs_f(x), home_z = fabs_f(hz) >= fabs_f(hx);            // (the side: the line z = +-265, walked along x)
    // Place is round the corner: take a free place on this side and swap owners.
    if (on_z != home_z) {
        // (his place is on the team's other side: a tag man does not walk round his own corner (apron_walk_not_blocked keeps
        //  the stick that would carry him off his side), so he takes a place on the side he is on whose man is not standing
        //  on it -- its mirror across the corner (k ^ 1) first -- and that man takes his. None such: he stays where he is)
        int want = -1, owner = -1;
        for (int pass = 0; pass < 2 && want < 0; pass++)
            for (int k = 0; k < tm.per_side && want < 0; k++) {                       // (the line's places, 0 .. per_side - 2, and the last one's mirror)
                if (pass == 0 && k != (home_k[s] ^ 1)) continue;
                float kx, kz; apron_spot(tm.team[s], k, &kx, &kz);
                if ((fabs_f(kz) >= fabs_f(kx)) != on_z) continue;                       // (a place on his side)
                int o = -1;
                for (int q = 0; q < tm.slots; q++) if (q != s && tm.team[q] == tm.team[s] && home_k[q] == k) { o = q; break; }
                if (o >= 0 && tm.state[o] == MS_WAITING && (wrestler(o).area_bits() & 7u) == 2u &&
                    (fabs_f(wz(o)) >= fabs_f(wx(o))) == on_z) continue;                    // (its man stands on this side: his)
                want = k; owner = o;
            }
        if (want < 0) { home_go[s] = 0; dbg_home_gaveup++; return; }
        if (owner >= 0) home_k[owner] = home_k[s];
        home_k[s] = (s8)want;
        teams_home_target(tm.team[s], home_k[s], &hx, &hz);
        dbg_home_swaps++;
    }
    // Walk a leg toward the place, or finish when within 12 units.
    float d = on_z ? hx - x : hz - z;
    if ((home_k[s] >> 1) == 0 && fabs_f(on_z ? x : z) >= 110.0f && d * (on_z ? x : z) >= 0.0f) d = 0.0f;   // (the corner's place: past the walk's reach -- at its end is there)
    if (fabs_f(d) < 12.0f) { home_go[s] = 0; dbg_home_done++; give_plan(s, ai, 0); return; }   // (there: the game's choice again)
    u16 dp = on_z ? (d > 0.0f ? BTN_DR : BTN_DL) : (d > 0.0f ? BTN_DU : BTN_DD);
    int steps = (int)(fabs_f(d) / 3.5f);                                             // (legs of 8 steps at most: held 9 at a side's end the
    if (steps > 8) steps = 8; else if (steps < 2) steps = 2;                         //  game would try its corner turn)
    give_plan(s, ai, P_WALK);
    ai.plan_step() = 1; ai.built_buttons() = dp; ai.step_counter() = steps;
    dbg_home_legs++;
}

// ---- the tag's hand-over keeps the game's pairs (2026-11-28, launch: the stuck hold) -----------------------------------
// The man tagged in (state 147, wrestler_state_147_tagged_in_at_corner) runs hand_over_legal_man (0x80138994), which aims
// him at slot ^ 2 (or ^ 3) and that man and his slot ^ 1 at him -- whatever they are doing. With more than two a side
// those are any men (fx2's run: a waiting man held the player's legal man across the ropes, 81 / 82, as the other team
// tagged; the hand-over aimed the held man at the man tagged in and he stayed in 82 for good, his hold's pair gone). The
// game's pairing is the two men's +0x08 each naming the other (put_pair_in_states_linked), both in a move or hold (not
// standing, walking or running). Around the 147 step (hooks_recomp.c: the state table reaches the hooked copy) every man
// of the match whose target the step changed is given his pair's man back when the two were such a pair as the step
// began -- human or computer alike: the game's own pairing kept, not a choice of target -- except the tag's own two men
// (the man tagged in and his +0x0C, the man tagged out), whom the hand-over aims as it means to.
// On PC, func_8013874C (tag handover pair guard) runs natively in exe/WWFNoMercyRecomp/src/main/native/native_teams.cpp.

// CPU hook for team members. Waiting men are steered home along the apron; eliminated men
// are walked out of the ring, round it and up the aisle, then put away.
void teams_cpu(s32 s) {
    if (tm.live && s >= 0 && s < tm.slots && tm.state[s] == MS_WAITING) { home_cpu(s); return; }   // (more than three a side: back to his place)
    if (!tm.live || s < 0 || s >= tm.slots || tm.team[s] == 0xFF || tm.state[s] != MS_ELIMINATED) return;
    const nm::view::AiRecordView ai(nm::ai_record_now());
    if (ai.addr() < nm::consts::Memory::kRdramBase || ai.addr() >= nm::consts::Memory::kRdramWatchEnd) return;
    if (tm.exit[s] == T_EXIT_GONE) { ai.buttons_held() = 0u; ai.buttons_pressed() = 0u; return; }
    const auto w = wrestler(s);
    // Still leaving the ring: wait until he is on the floor.
    if (tm.exit[s] == T_EXIT_RING) {
        if (w.area_bits() & 1u) return;                       // (in the ring: the game's own way out, state 150)
        if (!(w.area_bits() & 4u)) return;                    // (on the apron: off it the game's way, as he came)
        tm.exit[s] = T_EXIT_WALK; tm.q_left_ring++;
    }
    const s32 st = w.state();
    if (st > static_cast<s32>(nm::consts::WrestlerStateId::kRunning)) return; // (down, getting up, in a move: when he is on his feet)
    // (nobody to turn to: the stage steering leaves him be. Only now, on his feet -- in a hold +0x08 is his pair's other
    //  man: b6 wrote it while the man was held (82), and the hold never ended)
    if (w.target_slot() != s) w.target_slot() = s;
    // Up the ramp: hide him. Otherwise walk the next leg of the exit route.
    if (wz(s) > T_BACK_Z) { tm.q_walked++; put_away(s); ai.buttons_held() = 0u; ai.buttons_pressed() = 0u; return; }
    if (ai.plan() == P_WALK && ai.step_counter() > 0) return;   // (on a leg)
    float tx, tz; exit_waypoint(s, &tx, &tz);
    give_leg(s, ai, tx, tz);
}

// A target that names no man in the match: the game's own hand-over (hand_over_legal_man) aims the man tagged in at slot ^ 2,
// or ^ 1 when that one is not legal -- a four-slot rule: slot 4 tagged in got slot 7, past a 3-a-side match's seven slots,
// and his computer player read that empty record the same step (b2's crash in ai_update_estimates, a null moveset). Such a
// target is put right to the other side's legal man, as the stock four-slot hand-over means it; a man's real choice is never
// touched (any present man of the match is left as he is).
// True if the wrestler's target is not a present member of the match.
static int target_bad(int s) {
    const s32 t = wrestler(s).target_slot();
    return t < 0 || t >= tm.slots || tm.team[t] == 0xFF || !present(t);
}
// Points a CPU wrestler with an invalid target at the opposing legal man.
static void target_fix(int s) {
    if (tm.team[s] == 0xFF || !cpu(s) || !target_bad(s)) return;          // (a player's man: never)
    int o = tm.legal[other(tm.team[s])];
    if (o < 0) for (int k = 0; k < tm.slots; k++) if (tm.team[k] == other(tm.team[s]) && present(k)) { o = k; break; }
    if (o >= 0) { wrestler(s).target_slot() = o; tm.q_targets_fixed++; }
}
// the computer player is about to decide slot s (run_cpu_step's start, hooks_recomp.c arcade_on_cpu): his target a man present
void teams_cpu_pre(s32 s) {
    if (!tm.live || s < 0 || s >= tm.slots) return;
    target_fix(s);
    // (round 6: players can't focus on their own team members, and the CPU's target choice keeps
    //  the same rule) A computer man in the ring, standing, whose target is a teammate (b25: a waiting man's target is
    //  his legal partner -- the tag's, as in a stock tag match -- and a man who came in for a save kept it and grappled him):
    //  the game's own target switch for him (func_800EC484, as C-right: the nearest man of the other side). A waiting man on
    //  the apron keeps his partner (the tag). Never a player's man.
    const auto w = wrestler(s);
    const s32 tg = w.target_slot(), st = w.state();
    if (cpu(s) && tg >= 0 && tg < tm.slots && tg != s && tm.team[tg] == tm.team[s] && tm.state[s] != MS_ELIMINATED &&
        (w.area_bits() & 1u) && st >= 1 && st <= 3 &&
#ifdef ARCADE_TEST
        teams_retarget(w.addr(), 1))
#else
        call_retarget(w.addr(), static_cast<s32>(1)))
#endif
        tm.q_targets_fixed++;
}

// (svfix QA) how long each legal man has been on the floor outside the ring, and the count-outs as they come: the number the
// referee had shown (10 / 20 at the count's real end) and the man's time outside before it (an "instant" count-out: 0 s)
// QA: counts how long each legal man has been on the floor outside the ring.
static void count_floor_time(void) {
    for (int s = 0; s < tm.slots && s < NM_SLOTS_CAP; s++) {
        int out = tm.team[s] != 0xFF && tm.state[s] == MS_LEGAL && present(s) && !(wrestler(s).area_bits() & 3u);
        if (!out) { tm.floor_t[s] = 0; continue; }
        if (tm.floor_t[s] < 0xFFFF) tm.floor_t[s]++;
        tm.q_floor_steps++;
        if (tm.floor_t[s] > tm.q_floor_max) tm.q_floor_max = tm.floor_t[s];
    }
}
// QA: logs a count-out with the referee's count and the man's time on the floor.
static void note_count_out(int s) {
    const u32 shown = static_cast<u32>(static_cast<s32>(nm::ref<s32>(nm::addr::teams_count_shown_flag)));
    const u32 t = s < NM_SLOTS_CAP ? tm.floor_t[s] : 0;
    tm.q_co_shown = shown;
    if (!tm.q_co_floor_min || t < tm.q_co_floor_min) tm.q_co_floor_min = t ? t : 1;
    removal_s("teams: COUNT-OUT slot "); removal_num(s); removal_s(" at the count's end: "); removal_num((s32)shown);
    removal_s(" counted, "); removal_num((s32)(t / T_SECOND)); removal_s(" s on the floor (count-out kind "); removal_num(static_cast<u8>(static_cast<s8>(nm::count_out_kind())));
    removal_s(")"); removal_say();
}

// ---- after every step of the match (slots.c match_slots_step) --------------------------------------------------------
static void r6_measure(void);
// Runs after every match step: detects tags and elimination-relevant events, enforces the
// team rules (count-outs, pins only on the legal man, partner rotation, exits of eliminated
// men) and gathers QA counters.
void teams_step(void) {
    if (!tm.live) { zone_team(0); return; }
    zone_team(1);
    tm.steps++;
    r6_measure();
    // the tag: the game moved the legal bit (hand_over_legal_man) -- the team as it is now
    // Tag detection: the game moved the legal bit to another man of the team.
    for (int t = 0; t < 2; t++) {
        int L = tm.legal[t], seen = -1, n = 0;
        if (L < 0) continue;
        for (int s = 0; s < tm.slots; s++)
            if (tm.team[s] == t && tm.state[s] != MS_ELIMINATED && present(s) && (wrestler(s).control_flags() & nm::consts::WrestlerFlags::ControlFlags::kInPlay)) { seen = s; n++; }
        if (n == 1 && seen != L) {
            begin_waiting(L); tm.state[seen] = MS_LEGAL; tm.legal[t] = seen;
            tm.q_tags[t]++; tm.q_legal_seen |= 1u << seen; tm.q_tagged_in |= 1u << seen;
            removal_s("teams: TAG team "); removal_num(t); removal_s(": slot "); removal_num(L); removal_s(" -> slot "); removal_num(seen);
            removal_s(" at "); removal_num((s32)(tm.steps / T_SECOND)); removal_s(" s"); removal_say();
            // the game's hand-over also aims the other side's men at the man tagged in -- by slot ^ 2 / ^ 1, the four-slot
            // pairs -- whatever they are doing. With three or more a side that can be a man in a move with another (b3: an
            // apron man held slot 0 across the ropes, 19 / 20, while his partners tagged; the hand-over set slot 0's +0x08,
            // the other man of his pair, to the man tagged in, and slot 0 stayed in 20 for good -- 1300 s). A man in a move
            // or a hold whose target the hand-over changed this step gets his pair's man back.
            for (int s = 0; s < tm.slots; s++) {
                if (tm.team[s] == 0xFF || s == seen || !present(s) || !cpu(s)) continue;   // (a player's man: never)
                const auto ws = wrestler(s);
                const s32 tg = ws.target_slot(), st = ws.state();
                const s32 pm = tm.prev_tgt[s];                         // (his man as the step began, in a move with him: both
                int pair = pm >= 0 && pm < tm.slots && pm != s && present(pm) &&   //  in a move, each the other's man; a man
                           wrestler(pm).state() > 3 && wrestler(pm).target_slot() == s;   //  lying alone takes the new aim)
                if (tg == seen && tg != pm && st > 3 && pair) {
                    ws.target_slot() = tm.prev_tgt[s]; tm.q_pairs_kept++;
                    removal_s("teams: slot "); removal_num(s); removal_s(" in state "); removal_num(st); removal_s(" keeps his man "); removal_num(tm.prev_tgt[s]); removal_say();
                }
            }
            home_tag(L, seen);                                   // (the man tagged out takes the place the man tagged in left)
            relink(t); aim_all();
        } else if (n == 0 && !tm.over && !(wrestler(L).match_flags() & nm::consts::WrestlerFlags::SlotMatchFlags::kEliminated)) {
            wrestler(L).control_flags() |= nm::consts::WrestlerFlags::ControlFlags::kInPlay;                       // (the legal bit lost outside a tag: his again)
            tm.q_errors++;
        }
    }
    // (a target the game's four-slot hand-over left on no man: put right -- target_fix)
    for (int s = 0; s < tm.slots; s++) if (tm.team[s] != 0xFF && present(s) && tm.state[s] != MS_ELIMINATED) target_fix(s);
    // THE COUNT-OUT: the referee has counted to the end (the count's numbers all shown -- the next step the game decides the
    // match by who is out, decide_match_result(0x80000), which ends a tag match). Under the elimination rule every legal man
    // on the floor is counted out -- eliminated as the game's own count-out records a man out (end_match_with_result, the
    // count-out, not the match's end) -- and the count starts again; the last man of a side out ends the match (b5's first
    // elimination run: slot 1 counted out in a brawl outside ended the whole match at 77 s).
    // (svfix, the play test of 7a574258: leaving the ring or being thrown out of it gave an instant
    //  count-out loss. The count's numbers still to come (0x8016B594) are the count's length while no count runs: update_
    //  count_out's reset (mode 1) sets them from the table 0x80146568 by the count-out kind 0x800A9462 -- { 0, 10, 20 } -- and
    //  mode 3 takes one off per number shown. With count-outs off (kind 0: the RULES page's COUNT OUT row on its last
    //  choices -- the game's own tag preset has it so) they are 0 at every step, and a legal man was "counted out" the step
    //  he reached the floor. The game itself decides by them only while its count-out runs: mode 2 reads them only with
    //  0x80162A80 bit 0, which mode 0 sets at the match's start from that kind, and only in the ring's own area (0x80159628
    //  under 10). So the same here: no count-out without the game's count -- as in the stock tag match, a man outside gets
    //  the referee's full count, and with count-outs off none at all.)
    teams_player_reach();   // (svfix: the player's tag partner by reach, below)
    count_floor_time();
    // Count-out: the referee's count has run out with a legal man on the floor.
    if (tm.elim && !tm.over && (nm::match_scene_bits() & 1u) && nm::match_area() < nm::consts::Area::kFirstBackstageArea && nm::taking_part_count() == 0) {
        int out[2] = { -1, -1 }, n = 0;
        for (int t = 0; t < 2; t++) {
            int L = tm.legal[t];
            if (L >= 0 && present(L) && !(wrestler(L).match_flags() & nm::consts::WrestlerFlags::SlotMatchFlags::kEliminated) && !(wrestler(L).area_bits() & 3u)) out[n++] = L;
        }
        if (n) {
            // (b15: the last man of a side counted out ended nothing -- end_match_with_result from here records the result, but
            //  the match only stops when the game's own end check answers 1 to the match step. So the last man is marked as the
            //  game's count-out marks a man out, his result's lost bit 0x10 (award_fall's way for a fall), and the game's end
            //  check finds him: eliminate_slot (teams_on_elim) and then the count-out's decision, story.c story_co_call, which
            //  asks teams_co_call for the result -- the match's end as the game makes it.)
            for (int i = 0; i < n; i++) {
                int L = out[i];
                note_count_out(L);
                if (tm.left[tm.team[L]] <= 1) { wrestler(L).match_flags() |= 0x10u; tm.co_final = L; tm.q_countouts++; continue; }
                s32 w[4] = { tm.legal[other(tm.team[L])], -1, -1, -1 }, l[4] = { L, -1, -1, -1 };
                call_end_match(w, l, 0x80000u, 1);
                tm.q_countouts++;
                eliminate(L, "count-out");
            }
            call_func_801166B8(1);
            if (tm.co_final >= 0) { removal_s("teams: the last man counted out: slot "); removal_num(tm.co_final); removal_s(" (the game's end check ends it)"); removal_say(); }
        }
    }
    // a man out of the match the elimination never saw (the count-out takes every man out at once, then asks about one)
    // Anyone marked out by the game whom we have not eliminated yet.
    for (int s = 0; s < tm.slots; s++)
        if (tm.team[s] != 0xFF && tm.state[s] != MS_ELIMINATED && present(s) && (wrestler(s).match_flags() & nm::consts::WrestlerFlags::SlotMatchFlags::kEliminated) && tm.elim && !tm.over) {
            tm.q_stray++; eliminate(s, "out of the match");
        }
    // only the legal man may be pinned: the referee's count on a waiting or eliminated man is stopped
    const s32 man = nm::pin_count_man();
    if (man >= 0 && man < tm.slots && tm.team[man] != 0xFF && tm.state[man] != MS_LEGAL) { call_func_80116378(man); tm.q_pins_stopped++; }
    // the legal man's next tag: a new choice when the one chosen is no longer waiting (each second; a player's: the nearest)
    // Once a second: refresh the tag partner choice and stale targets.
    if (tm.steps % T_SECOND == 0) {
        for (int t = 0; t < 2; t++) {
            int L = tm.legal[t];
            if (L < 0) continue;
            const int p = wrestler(L).partner_slot_c();
            if (p == L || p < 0 || p >= tm.slots || tm.state[p] != MS_WAITING || (!cpu(L) && !teams_steady_partner())) relink(t);   // (a save of his: still his; a player's: the nearest, but kept above three a side)
        }
        // a computer man still after a man eliminated: the other side's legal man (aim: only on his feet)
        for (int s = 0; s < tm.slots; s++) {
            if (tm.team[s] == 0xFF || !present(s) || tm.state[s] == MS_ELIMINATED) continue;
            const s32 tg = wrestler(s).target_slot();
            if (tg >= 0 && tg < tm.slots && tm.state[tg] == MS_ELIMINATED) aim(s);
        }
    }
    // the eliminated men: the tag rule's "back to your corner" is not theirs. The game tells a man outside the legal pair who
    // is off his apron to go back (tag_man_must_return: his out-of-place count +0x54 past the option's limit sets +0xF2 bit 1,
    // and state 1 sends him to 146, the walk back to his apron) -- it never asks whether he is still in the match (a stock tag
    // match ends at its first fall). b8: every eliminated man walking out was turned round by it and walked back to his
    // corner from up the aisle, even from where he was put away. His count is kept at nothing.
    // Eliminated men are exempt from the tag rule's return-to-corner logic...
    for (int s = 0; s < tm.slots; s++) {
        if (tm.team[s] == 0xFF || tm.state[s] != MS_ELIMINATED || !present(s)) continue;
        const auto w = wrestler(s);
        w.out_of_place_count() = 0;
        w.tag_flags() &= static_cast<u8>(~3u);
    }
    // ... and put away at last, wherever they are
    for (int s = 0; s < tm.slots; s++) {
        if (tm.team[s] == 0xFF || tm.state[s] != MS_ELIMINATED || tm.exit[s] == T_EXIT_GONE) continue;
        if (tm.exit_t[s] < 0xFFFF) tm.exit_t[s]++;
        if (tm.exit_t[s] < T_EXIT_MAX || (wrestler(s).area_bits() & 1u)) continue;
        int held = 0;                                            // (not while another man has him in a move: his would break)
        for (int o = 0; o < tm.slots; o++) if (o != s && present(o) && wrestler(o).target_slot() == s && wrestler(o).state() > 3) held = 1;
        if (!held) put_away(s);
    }
    // QA: the player's man after a take-over -- his steps, and each attack he begins (a strike 34, a grab 80: his own
    // buttons, the game's moves)
    if (tm.q_takeovers && tm.q_player_slot < tm.slots && tm.state[tm.q_player_slot] != MS_ELIMINATED && !cpu(tm.q_player_slot)) {
        static s32 last_st = -1;
        const s32 st = wrestler(tm.q_player_slot).state();
        tm.q_player_steps++;
        if (st != last_st && (st == 34 || st == 80)) tm.q_player_acts++;
        last_st = st;
    }
    for (int s = 0; s < tm.slots; s++) tm.prev_tgt[s] = wrestler(s).target_slot();
    // QA: a man held in one state (not standing, walking or waiting outside the match) 60 s on end -- stuck
    for (int s = 0; s < tm.slots; s++) {
        if (tm.team[s] == 0xFF || !present(s) || tm.state[s] == MS_ELIMINATED) continue;
        const s32 st = wrestler(s).state();
        if (st != tm.st_last[s]) { tm.st_last[s] = st; tm.st_steps[s] = 0; continue; }
        if (st <= 3 || tm.st_steps[s] == 0xFFFF) continue;
        if (++tm.st_steps[s] == 60 * T_SECOND) {
            tm.q_stuck++;
            removal_s("teams: STUCK slot "); removal_num(s); removal_s(" in state "); removal_num(st); removal_s(" 60 s, target "); removal_num(wrestler(s).target_slot()); removal_say();
        }
    }
    // QA: men in the ring now, waiting men among them
    u32 in = 0, wait_in = 0;
    for (int s = 0; s < tm.slots; s++) {
        if (tm.team[s] == 0xFF || !present(s) || tm.state[s] == MS_ELIMINATED) continue;
        if (wrestler(s).area_bits() & 1u) { in++; if (tm.state[s] == MS_WAITING) wait_in++; }
    }
    if (in > tm.q_ring_max) tm.q_ring_max = in;
    if (wait_in) tm.q_waiting_in++;
    // QA trace (teams_trace, logic.c: a QA team match): every man every 5 s -- "teams: t <s> | slot state area role partner
    // target x z st"
    if (teams_trace && tm.steps % (5 * T_SECOND) == 0) {
        removal_s("teams: t "); removal_num((s32)(tm.steps / T_SECOND));
        for (int s = 0; s < tm.slots; s++) {
            if (tm.team[s] == 0xFF) continue;
            const auto w = wrestler(s);
            removal_s(" | "); removal_num(s); removal_s(" "); removal_num(tm.state[s]); removal_s(" a"); removal_num(w.area_bits() & 0x7FFu);
            removal_s(" r"); removal_num(w.control_flags()); removal_s(" p"); removal_num(w.partner_slot_c()); removal_s(" t"); removal_num(w.target_slot());
            removal_s(" "); removal_num((s32)wx(s)); removal_s(","); removal_num((s32)wz(s)); removal_s(" st"); removal_num(w.state());
        }
        removal_say();
    }
}

// The match is over and its overlay gone (slots.c match_slots_after): nothing more of ours.
// Match over: logs totals, restores the tag zone and switches the team layer off.
void teams_after(void) {
    zone_team(0);
    if (!tm.live) return;
    removal_s("teams: the match is over: tags "); removal_num((s32)tm.q_tags[0]); removal_s(" / "); removal_num((s32)tm.q_tags[1]);
    removal_s(", eliminations "); removal_num((s32)tm.q_elims); removal_s(", winner "); removal_num(tm.winner); removal_say();
    { // (svfix item 5)
      removal_s("teams: waiting men's dodges: the game's "); removal_num((s32)dbg_dodge_game); removal_s(", extra at the plan choice "); removal_num((s32)dbg_dodge_added); removal_s(", as a man ran at him "); removal_num((s32)dbg_dodge_watch);
      removal_s(" (partner "); removal_num((s32)dbg_dodge_partner); removal_s("), runners met "); removal_num((s32)dbg_dodge_runners);
      removal_s("; plan-choice hook calls "); removal_num((s32)dbg_dodge_hook); removal_s(", late path "); removal_num((s32)dbg_dodge_late); removal_say(); }
    tm.live = 0;
    native_teams_set_elim_mask(0);
}

// ---- the HUD (round 3): the panels of the legal men -------------------------------------------------------------------
// The tag match's HUD has a panel a slot (panel k is slot k's: his name plate, spirit, the player's letter), each at a corner
// of the screen -- its HUD entry's byte 0 (0x8016B9F0, 0xC a panel; place_player_hud_parts gives a tag match's slot k corner
// k: 0 top left, 1 bottom left, 2 top right, 3 bottom right; the six-man engine has 4 / 5 at the top and bottom middle).
// A team match shows each side's legal man at its top corner and the man he tags next under him (team A left, team B
// right), the others' panels hidden; when the legal man changes (a tag, an elimination) the panels move: the corner byte,
// the panel's place (+8 / +0xA), its three quads placed again as place_player_hud_parts places them (the panel, the name
// plate, the icon), its picture copied again for its side (copy_player_hud_picture: by the corner's half). The spirit bar
// and the SPECIAL quads follow by themselves (update_hud_panels places them by the corner each frame).



#define HUD_PICS          nm::addr::hud_player_picture_copies                       // 8 a panel: its picture's copy (picture, palette)
#define HUD_PIC_BY_PAD_A  nm::addr::hud_panel_picture_by_pad_a                       // s8 a controller: the left panels' picture (+ 0x340), palette 0x32D
#define HUD_PIC_BY_PAD_B  nm::addr::hud_panel_picture_by_pad_b                       // ... the right panels', palette 0x331
#define HUD_ENTRY(p)      (nm::addr::player_hud_slots + 0xCu * (u32)(p))   // +0 corner (& 7; bits 0x40 / 0x80 the spirit's up / down), +8 x, +0xA y
#define HUD_START_X       nm::addr::player_hud_panel_start_x                       // s16 a corner: the panel's place (the six-man engine's tables)
#define HUD_START_Y       nm::addr::player_hud_panel_start_y
#define HUD_PLATE_X       nm::addr::player_hud_name_plate_x
#define HUD_PLATE_Y       nm::addr::player_hud_name_plate_y
#define HUD_ICON_X        nm::addr::player_hud_icon_x
static HudSpec hud_spec;
// (hud_corner / hud_pic: each panel's corner and the picture -- side | controller << 1 -- it shows: declared with tm, above)
// The panel's picture is the game's by its side and its controller (set_up_match_hud: file 0x340 + the table's entry for the
// slot's controller -- the player's letter, or C for the computer). Its letter follows the player: the man without the
// computer bit has the player's controller's picture, the others the computer's (so a tag or a take-over moves the "1").
// Loads the controller-letter picture for a HUD panel on the given screen side, if it changed.
static void hud_picture(int p, int side) {
    int pad = cpu(p) ? 0 : static_cast<s32>(nm::ptr<s32>(nm::addr::match_slot_controllers)[p]);
    if (pad < 0 || pad > 7) pad = 0;
    int want = side | pad << 1;
    if (hud_pic[p] == want) return;
    const s32 file = 0x340 + static_cast<s32>(static_cast<s8>(nm::ref<s8>((side ? HUD_PIC_BY_PAD_B : HUD_PIC_BY_PAD_A) + static_cast<u32>(pad))));
    call_func_8000F944(HUD_PICS + 8u * (u32)p, file, side ? 0x331 : 0x32D);
    call_func_800DC818(nm::addr::player_hud_panel_parts + nm::consts::RecordSize::kModelPart * (u32)p, HUD_PICS + 8u * (u32)p);
    hud_pic[p] = (s8)want;
}
u32 dbg_hud_moves;
static u32 dbg_hud_shown, dbg_hud_max, dbg_hud_panels, dbg_hud_missing;   // (svfix QA: lj_x)
// Moves a HUD panel to corner `c`: updates its entry and re-places its three quads (panel,
// name plate, icon).
static void hud_place(int p, int c) {
    const u32 e = HUD_ENTRY(p);
    nm::ref<u8>(e) = static_cast<u8>((nm::ref<u8>(e) & 0xC0u) | static_cast<u32>(c));
    const s16 sx = nm::ptr<s16>(HUD_START_X)[c];
    const s16 sy = nm::ptr<s16>(HUD_START_Y)[c];
    nm::ref<s16>(e + 8u) = sx;
    nm::ref<s16>(e + 0xAu) = sy;
    hud_spec.ax = 0.0f; hud_spec.ay = 0.0f; hud_spec.r = hud_spec.g = hud_spec.b = hud_spec.a = 0xFF;
    hud_spec.x = sx; hud_spec.y = sy; hud_spec.sx = 1.0f; hud_spec.sy = 1.0f;
    call_func_800DC85C(nm::addr::player_hud_panel_bones + nm::consts::RecordSize::kBone * (u32)p, nm::addr::player_hud_panel_parts + nm::consts::RecordSize::kModelPart * (u32)p, write_hud_spec(hud_spec));
    hud_spec.x = nm::ptr<s16>(HUD_PLATE_X)[c]; hud_spec.y = nm::ptr<s16>(HUD_PLATE_Y)[c]; hud_spec.sx = 0.95f; hud_spec.sy = 0.6f;
    call_func_800DC85C(nm::addr::player_hud_name_plate_bones + nm::consts::RecordSize::kBone * (u32)p, nm::addr::player_hud_name_plate_parts + nm::consts::RecordSize::kModelPart * (u32)p, write_hud_spec(hud_spec));
    hud_spec.x = nm::ptr<s16>(HUD_ICON_X)[c]; hud_spec.y = sy; hud_spec.sx = 2.0f; hud_spec.sy = 1.0f;
    call_func_800DC85C(nm::addr::player_hud_icon_bones + nm::consts::RecordSize::kBone * (u32)p, nm::addr::hud_player_quad3_parts + nm::consts::RecordSize::kModelPart * (u32)p, write_hud_spec(hud_spec));
    hud_corner[p] = (s8)c; dbg_hud_moves++;
}
// ---- the score (svfix): each team's eliminations, on screen ---------------------------------------------------------------
// Requested: in the match, a score of how many pins each team has, placed the way the Royal Rumble places its
// extra on-screen text. The game's own numbers beside the HUD panels: show_player_hud_counts
// (func_800E0A0C, ovl_e) -- a two-digit number a side in the HUD's digit pictures (0x80153730), which the game's match HUD
// (update_hud_popups_and_counts, func_800E0304) shows for the Royal Rumble's counts (the men left to enter) and, under the
// falls rule 0x80000, for a tag match's falls a side (slot_fall_count of the side's two slots summed: counts[0] team 1's,
// counts[1] team 2's -- the two-player places, beside each side's top panel). A Survivor Series is the tag match without
// that rule, so the game never calls it; here it is called each frame the HUD updates with the same two numbers the tag
// match's falls would give: the men each team has eliminated. Its digit pictures are rebuilt only when a digit changes
// (its cache 0x8017C810, 3 bytes a side): the cache is cleared once a match so the first numbers are drawn.

#define SCORE_DIGITS_SEEN nm::addr::rw_rumble_count_digits      // s8 x 3 a side: the digits last drawn
#define SCORE_DIGIT_OBJ   nm::addr::player_hud_number_bones      // the number bones: 0x294 a side, 3 digits 0xDC each (+0x14: the draw object -- hud_number_draw_objects)
static s16 score_counts[NM_SLOTS_CAP] __attribute__((aligned(8)));   // (one a side; past them -1: hidden)
static u32 score_calls, score_seen_steps = 0xFFFFFFFFu;
// A team's score: how many of the other team have been eliminated.
static int score_of(int t) {                 // (the men of the other team eliminated)
    int n = 0;
    for (int s = 0; s < tm.slots; s++) if (tm.team[s] == other(t) && tm.state[s] == MS_ELIMINATED) n++;
    return n;
}
// Draws both teams' scores with the game's counter display (elimination matches only).
static void show_score(void) {
    if (!tm.elim) return;                    // (plain N-on-N tag: one fall ends it, no score)
    if (tm.steps < score_seen_steps) for (u32 i = 0; i < 6; i++) nm::ref<u8>(SCORE_DIGITS_SEEN + i) = 0xFFu;   // (a new match)
    score_seen_steps = tm.steps;
    for (int i = 2; i < NM_SLOTS_CAP; i++) score_counts[i] = -1;
    score_counts[0] = (s16)score_of(0); score_counts[1] = (s16)score_of(1);
    call_func_800E0A0C(write_score_counts(score_counts));
    score_calls++;
}
// True if a team's score digit is currently visible.
static int score_shown(int t) {
    const nm::view::DrawObjectView inst(nm::view::BoneView(SCORE_DIGIT_OBJ + 0x294u * static_cast<u32>(t)).draw_object());
    return inst.addr() >= nm::consts::Memory::kRdramMin && inst.addr() < nm::consts::Memory::kRdramWatchEnd &&
           !(static_cast<u32>(static_cast<s32>(inst.flags())) & nm::consts::WrestlerFlags::Misc::kDrawObjectHidden);
}
// (QA) lj_y  team 1's score | team 2's << 8 | the score's units shown on screen (bit 0 team 1, bit 1 team 2) << 16 |
//            frames drawn (/ 30, 8 bits) << 24
static u32 score_qa(void) {
    return (u32)(score_counts[0] & 0xFF) | (u32)(score_counts[1] & 0xFF) << 8 | (u32)(score_shown(0) | score_shown(1) << 1) << 16 |
           ((score_calls / T_SECOND) & 0xFF) << 24;
}
// the match HUD has updated (slots.c match_slots_hud): each slot's panel shown at its corner or hidden. 1: done (a team match)
// Per HUD update: shows each side's legal man in the top corner and the next man in line
// below him, hides all other panels, and draws the score. Returns 1 while a team match is live.
int teams_hud(void) {
    static const u32 obj[3] = { SIXA_80154668, SIXA_801556F0, SIXA_80155B50 };
    if (!tm.live) return 0;
    int want[NM_SLOTS_CAP];
    for (int s = 0; s < NM_SLOTS_CAP; s++) want[s] = -1;
    // (svfix: power bars kept to 4 -- always the legal wrestlers in the match, then the next
    //  two in line, swapped as wrestlers are tagged in, eliminated, etc. Each side's legal man at its top corner and its NEXT IN
    //  LINE under him: the waiting man who has waited longest -- the one who comes in when the legal man is eliminated
    //  (pick_next's order). It was the legal man's partner, which for a player's legal man is the waiting man nearest him,
    //  so the lower panels changed as he walked about the ring. Four panels at most; every other one hidden.)
    // Decide which slot's panel goes in which corner.
    for (int t = 0; t < 2; t++) {
        int L = tm.legal[t];
        if (L < 0) continue;
        want[L] = t * 2;
        int p = -1; u32 since = 0xFFFFFFFFu;
        for (int s = 0; s < tm.slots; s++)
            if (tm.team[s] == t && tm.state[s] == MS_WAITING && present(s) && tm.since[s] < since) { since = tm.since[s]; p = s; }
        if (p >= 0 && p != L) want[p] = t * 2 + 1;
    }
    int panels = nm::hud_placed_players(), shown = 0;
    // Place, picture and show/hide each panel.
    for (int s = 0; s < tm.slots && s < panels && s < NM_SLOTS_CAP; s++) {
        // (placed again whenever the panel is not where it should be: its corner byte as the HUD has it now -- an area
        //  change sets the HUD up again, slot k at place k, which a remembered corner would not see)
        if (want[s] >= 0 && (hud_corner[s] != want[s] || static_cast<int>(nm::ref<u8>(HUD_ENTRY(s)) & 7u) != want[s])) hud_place(s, want[s]);
        if (want[s] >= 0) shown++;
        if (want[s] >= 0) hud_picture(s, want[s] >> 1);
        for (int k = 0; k < 3; k++) {
            const nm::view::DrawObjectView inst(nm::view::BoneView(obj[k] + nm::consts::RecordSize::kBone * static_cast<u32>(s)).draw_object());
            if (inst.addr() < nm::consts::Memory::kRdramMin || inst.addr() >= nm::consts::Memory::kRdramWatchEnd) continue;
            if (want[s] < 0) inst.flags() |= static_cast<s32>(nm::consts::WrestlerFlags::Misc::kDrawObjectHidden);
            else inst.flags() &= ~static_cast<s32>(nm::consts::WrestlerFlags::Misc::kDrawObjectHidden);
        }
    }
    show_score();
    int missing = 0;
    for (int s = panels; s < tm.slots && s < NM_SLOTS_CAP; s++) if (want[s] >= 0) missing++;
    dbg_hud_shown = (u32)shown; if ((u32)shown > dbg_hud_max) dbg_hud_max = (u32)shown;
    dbg_hud_panels = (u32)panels; if ((u32)missing > dbg_hud_missing) dbg_hud_missing = (u32)missing;
    return 1;
}

// QA: state.csv lj_a .. lj_h (QA_STATE + 0x244 ..) while a team match is up and after it (logic.c qa_state)
//  lj_a  tags team A | tags team B << 8 | eliminations << 16 | a side << 24
//  lj_b  slots that were ever the legal man (bits 0..15) | slots eliminated << 16
//  lj_c  legal A | legal B << 8 | men left A << 16 | left B << 24
//  lj_d  winner (1 A, 2 B, 0 none) | over << 2 | elimination << 3 | live << 4 | waiting men on the apron at the set-up << 8 |
//        referee's counts stopped on a waiting man << 16 | errors << 24
//  lj_e  eliminated men out of the ring | put away (out of sight) << 8 | next legal men after an elimination << 16 | of those
//        put away, walked up the aisle all the way << 24 (4 bits) | men out the elimination did not see << 28 (4 bits)
//  lj_f  the legal man's next tag chosen anew (rotation) | slots tagged in (bits) << 16
//  lj_g  the most men in the ring at once | men held 60 s in one state (stuck) << 8 | match seconds << 16
//  lj_h  steps with a waiting man in the ring (12 bits) | men counted out << 12 | targets on no man put right (target_fix) << 16 | pairs kept through a
//        hand-over << 24
// True once a team match has been set up (QA state should be written).
int teams_qa_on(void) { return tm.q_qa; }
// Packs the main team-match counters into eight QA words at `q`.
void teams_qa(u32 q) {
    nm::ref<u32>(q + 0x00) = (tm.q_tags[0] & 0xFF) | (tm.q_tags[1] & 0xFF) << 8 | (tm.q_elims & 0xFF) << 16 | (u32)tm.per_side << 24;
    nm::ref<u32>(q + 0x04) = (tm.q_legal_seen & 0xFFFF) | (tm.q_elim_mask & 0xFFFF) << 16;
    nm::ref<u32>(q + 0x08) = (u32)(tm.legal[0] & 0xFF) | (u32)(tm.legal[1] & 0xFF) << 8 | (u32)(tm.left[0] & 0xFF) << 16 | (u32)(tm.left[1] & 0xFF) << 24;
    nm::ref<u32>(q + 0x0C) = (u32)tm.winner | (u32)tm.over << 2 | (u32)(tm.elim & 1) << 3 | (u32)tm.live << 4 | (tm.q_apron & 0xFF) << 8 |
                             (tm.q_pins_stopped & 0xFF) << 16 | (tm.q_errors & 0xFF) << 24;
    nm::ref<u32>(q + 0x10) = (tm.q_left_ring & 0xFF) | (tm.q_gone & 0xFF) << 8 | (tm.q_next_legal & 0xFF) << 16 | (tm.q_walked & 0xF) << 24 | (tm.q_stray & 0xF) << 28;
    nm::ref<u32>(q + 0x14) = (tm.q_picks & 0xFFFF) | (tm.q_tagged_in & 0xFFFF) << 16;
    nm::ref<u32>(q + 0x18) = (tm.q_ring_max & 0xFF) | (tm.q_stuck & 0xFF) << 8 | ((tm.steps / T_SECOND) & 0xFFFF) << 16;
    nm::ref<u32>(q + 0x1C) = (tm.q_waiting_in & 0xFFF) | (tm.q_countouts & 0xF) << 12 | (tm.q_targets_fixed & 0xFF) << 16 | (tm.q_pairs_kept & 0xFF) << 24;
}
// (survivor round 2) lj_i  take-overs | the player's slot now << 8 | his first slot << 16 | his team << 24 (0xFF: none)
//                    lj_j  attacks the player began after a take-over (strikes 34, grabs 80) | his steps since (/30) << 16
// (r6_tt_h .. r6_cam_far declared at top of anonymous namespace)

static int r6_cr_wait = -1;
// QA measurements: targets aimed at teammates or eliminated men, whether the camera follows
// a lone man walking out, and where the player's target lands after a C-right press.
static void r6_measure(void) {
    if (tm.steps == 1) { r6_tt_h = r6_tt_c = r6_cr = r6_cr_bad = r6_tmask = r6_cam_ok = r6_cam_far = 0; r6_cr_wait = -1; }
    int far_walker = 0, others_out = 0, walker = -1;
    for (int s = 0; s < tm.slots; s++) {
        if (tm.team[s] == 0xFF || !present(s)) continue;
        if (tm.state[s] == MS_ELIMINATED) {
            float x = wx(s), z = wz(s);
            if (tm.exit[s] != T_EXIT_GONE && x * x + z * z > 650.0f * 650.0f && z < 3000.0f) { far_walker = 1; walker = s; }
            continue;
        }
        const auto w = wrestler(s);
        const s32 tg = w.target_slot(), st = w.state();
        { float x = wx(s), z = wz(s); if (x * x + z * z > 500.0f * 500.0f) others_out = 1; }
        if (tg < 0 || tg >= tm.slots || tg == s || tm.team[tg] == 0xFF) continue;
        if (!(w.area_bits() & 1u) || st < 1 || st > 3 || tm.state[s] == MS_WAITING) continue;   // (in the ring, standing, not waiting)
        if (tm.team[tg] == tm.team[s] || tm.state[tg] == MS_ELIMINATED) {
            if (cpu(s)) r6_tt_c++;
            else if (tm.team[tg] == tm.team[s]) r6_tt_h++;          // (a player's target an eliminated man: his till he presses
                                                                    //  C-right, as a stock player's is -- the game never turns him)
            static u8 said; static s8 said_s = -1, said_t = -1;
            if (said < 40 && (said_s != s || said_t != tg)) {          // (the log: who, what he was in, his target before)
                said++; said_s = (s8)s; said_t = (s8)tg;
                removal_s("teams: r6 target "); removal_s(cpu(s) ? "CPU " : "HUMAN "); removal_num(s); removal_s(" -> "); removal_num(tg);
                removal_s(tm.team[tg] == tm.team[s] ? " (teammate)" : " (eliminated)"); removal_s(" state "); removal_num(st);
                removal_s(" prev target "); removal_num(tm.prev_tgt[s]); removal_s(" tm.state "); removal_num(tm.state[s]);
                removal_s(" at "); removal_num((s32)(tm.steps / T_SECOND)); removal_say();
            }
        }
    }
    if (far_walker && !others_out) {                               // (only he is out there: does the camera go after him?)
        const auto& final_cam = nm::state::tier1().camera_mode.final_cam;
        const float cx = final_cam[3];
        const float cz = final_cam[5];   // (the frame's camera: the point looked at)
        float dx = cx - wx(walker), dz = cz - wz(walker);
        if (dx * dx + dz * dz < cx * cx + cz * cz) r6_cam_far++; else r6_cam_ok++;   // (nearer him than the ring's middle: following him)
    }
    // (the player's C-right: 20 steps after each press, his target -- a teammate is a bad press; the men he reaches)
    int h = tm.q_player_slot;
    if (r6_cr_wait > 0 && --r6_cr_wait == 0 && h < tm.slots && !cpu(h)) {
        const s32 tg = wrestler(h).target_slot();
        if (tg >= 0 && tg < tm.slots && tg != h) { r6_tmask |= 1u << (tg & 7); if (tm.team[tg] == tm.team[h]) r6_cr_bad++; }
    }
}
// Notes a C-right press so r6_measure can check the resulting target 20 steps later.
void teams_qa_cright(void) { r6_cr++; r6_cr_wait = 20; }

// QA (qa_sv_p1): player 1's controller pressed as a player would. Until his man is eliminated he does nothing (the computer
// side beats and pins him: the take-over is what is tried); after the take-over he plays the man he has now -- into the ring
// (from the apron: toward the middle with C-up, through the ropes; from the floor the same at the apron), at his man, B to
// strike and A to grab when close. Buttons only, on the controller: the game turns them into his man's moves.

// (QA, qa_tag_reach) player 1 tags by reach as a player does: his legal man walks to a point just inside the ropes in front
// of a waiting teammate on the apron (each teammate in turn), then C-up with the stick toward that teammate (the tag at the
// ropes); with 2, every third try C-up toward the ropes in front of a side with no man of his on that apron (the way out),
// then back into the ring. Buttons only. Counted: tries beside a teammate, tags of that very man, the way out taken beside
// a teammate (110 within 2 s of such a press: the bug), tries away from them, the way out taken there.

u32 dbg_tr_zone_waits, dbg_tr_tries, dbg_tr_tagged, dbg_tr_other, dbg_tr_exit_beside, dbg_tr_away, dbg_tr_exit_away;
static int tr_target = -1, tr_mode, tr_phase, tr_count, tr_last_legal = -1;
static u32 tr_press_t, tr_wait;
static void tr_inner(int s, float* x, float* z) {               // (the point inside the ropes in front of the apron man s)
    float ax = wx(s), az = wz(s);
    if (fabs_f(az) > fabs_f(ax)) { *x = ax; *z = az > 0 ? 205.0f : -205.0f; } else { *x = ax > 0 ? 205.0f : -205.0f; *z = az; }
}
// QA pad script: the player's legal man walks to the ropes beside each waiting teammate in
// turn and presses C-Up to tag, counting tags that reached the intended man and exits
// through the ropes instead.
static void qa_pad_tag(u32 pad) {
    if (!tm.live || tm.over) return;
    int t = tm.q_player_team;
    if (t > 1) return;
    int h = tm.legal[t];
    if (h < 0 || cpu(h)) return;
    const auto w = wrestler(h);
    const s32 st = w.state();
    const u16 area = w.area_bits();
    u16 b = 0;
    // Legal man changed: score the last try and restart.
    if (h != tr_last_legal) {                                       // (a tag happened, or a new legal man)
        if (tr_last_legal >= 0 && tr_phase == 2 && tr_mode == 0) { if (h == tr_target) dbg_tr_tagged++; else dbg_tr_other++; }
        tr_last_legal = h; tr_phase = 0; tr_target = -1; tr_wait = tm.steps + 3 * T_SECOND;
        removal_s("qa tag: legal man now slot "); removal_num(h); removal_s(" (tries "); removal_num((s32)dbg_tr_tries); removal_s(", tagged as aimed ");
        removal_num((s32)dbg_tr_tagged); removal_s(", another "); removal_num((s32)dbg_tr_other); removal_s(", out beside a teammate ");
        removal_num((s32)dbg_tr_exit_beside); removal_s(")"); removal_say();
    }
    // the way out taken: within 2 s of a press
    // He stepped out through the ropes within the try window: record which kind of exit.
    if (st == 110 && tr_phase == 2) {
        if (tr_mode == 0) dbg_tr_exit_beside++; else dbg_tr_exit_away++;
        removal_s(tr_mode == 0 ? "qa tag: OUT THROUGH THE ROPES beside teammate slot " : "qa tag: out through the ropes away from his men, as asked (slot ");
        removal_num(tr_target); removal_s(tr_mode == 0 ? "" : ")");
        { const int p = w.partner_slot_c();
          if (tr_mode == 0 && p >= 0 && p < tm.slots && p != h) {
            const auto wp = wrestler(p);
            removal_s(" -- partner "); removal_num(p); removal_s(" st "); removal_num(wp.state());
            removal_s(" bits "); removal_num(wp.tag_flags()); removal_s(" zone "); removal_num(call_func_801381E0(wp.addr()));
            removal_s(" reach "); removal_num(call_func_801384A0(w.addr(), wp.addr())); removal_s(" at "); removal_num((s32)wx(p)); removal_s(","); removal_num((s32)wz(p)); } }
        removal_say();
        tr_phase = 3;
    }
    if (tm.steps < tr_wait || st > 3) return;
    if (!(area & 1u)) {                                             // (outside: back in, toward the middle, C-up at the ropes)
        b = dpad_to(-wx(h), -wz(h)); if ((tm.steps & 7u) < 2u) b |= 0x0008u;
        nm::view::OSContPadView(pad).button() |= b; tr_phase = 0; tr_target = -1; return;
    }
    if (tr_phase == 2 || tr_phase == 3) {                          // (a try made: the next one after a while)
        if (tm.steps - tr_press_t > 2 * T_SECOND) { tr_phase = 0; tr_target = -1; }
        return;
    }
    // Choose the next teammate (or, in mode 1, the far ropes) to try.
    if (tr_target < 0) {
        tr_count++;
        tr_mode = (qa_tag_reach >= 2 && tr_count % 3 == 0) ? 1 : 0;
        if (tr_mode == 0) {                                         // (the next teammate on the apron, in turn)
            for (int k = 0; k < tm.slots && tr_target < 0; k++) {
                int s = (int)((u32)(tr_count + k) % (u32)tm.slots);
                if (s != h && tm.team[s] == t && tm.state[s] == MS_WAITING && present(s) && (wrestler(s).area_bits() & 7u) == 2u) tr_target = s;
            }
            if (tr_target < 0) return;
        } else tr_target = 99;                                      // (the far side's ropes: the other team's corner)
        tr_phase = 1;
    }
    // Walk to the point inside the ropes, wait for the teammate to stand ready, then press.
    float px, pz, sx, sz;
    if (tr_mode == 0) {
        if (tr_target >= tm.slots || tm.state[tr_target] != MS_WAITING || (wrestler(tr_target).area_bits() & 7u) != 2u) { tr_target = -1; tr_phase = 0; return; }
        tr_inner(tr_target, &px, &pz); sx = wx(tr_target); sz = wz(tr_target);
    } else {                                                        // (team A's corner is - -, team B's + +: the other side's middle)
        float sg = t == 0 ? 1.0f : -1.0f;
        px = sg * 205.0f; pz = 0.0f; sx = sg * 300.0f; sz = 0.0f;
    }
    float dx = px - wx(h), dz = pz - wz(h);
    if (dx * dx + dz * dz > 22.0f * 22.0f) { nm::view::OSContPadView(pad).button() |= dpad_to(dx, dz); return; }   // (walk there)
    // (a player waits for his man to stand ready on the apron -- half a second: f8 pressed the very step the man stood up after a
    //  blow, a step before the partner by reach was set after it, and went out; a player's reaction is slower than that)
    static u32 tr_ready_since; static int tr_ready_who = -1;
    if (tr_mode == 0) {
        if (wrestler(tr_target).state() != static_cast<s32>(nm::consts::WrestlerStateId::kIdle)) { tr_ready_who = -1; return; }
        // (f9: a teammate who has stepped past his corner's line toward the side's middle is out of the game's own tag zone
        //  -- at_own_tag_corner, x and z past 20 -- and no tag reaches him, in a stock tag match too: wait for him to be in it)
        // (svfix 11-28: the driver no longer waits for the zone -- the line now keeps the men in it; it counts a press beside a
        //  man out of the zone, dbg_tr_zone_waits, to tell such an exit from a real one)
        {  if (!call_func_801381E0(rec(tr_target))) dbg_tr_zone_waits++; }
        if (tr_ready_who != tr_target) { tr_ready_who = tr_target; tr_ready_since = tm.steps; }
        if (tm.steps - tr_ready_since < 15u) return;
    }
    nm::view::OSContPadView(pad).button() |= static_cast<u16>(dpad_to(sx - wx(h), sz - wz(h)) | 0x0008u);  // (at the ropes: the stick toward him, C-up)
    tr_phase = 2; tr_press_t = tm.steps;
    if (tr_mode == 0) dbg_tr_tries++; else dbg_tr_away++;
    removal_s(tr_mode == 0 ? "qa tag: C-up beside teammate slot " : "qa tag: C-up at the ropes away from his men");
    if (tr_mode == 0) { removal_num(tr_target); removal_s(" (partner "); removal_num(w.partner_slot_c()); removal_s(")"); }
    removal_s(" at "); removal_num((s32)(tm.steps / T_SECOND)); removal_s(" s"); removal_say();
}
// (QA) lj_z while qa_tag_reach: tries beside | tagged as aimed << 8 | out beside << 16 (the bug) | away tries << 20 | out away << 26
u32 qa_tag_reach_word(void) {
    return (dbg_tr_tries & 0xFF) | (dbg_tr_tagged & 0xFF) << 8 | (dbg_tr_exit_beside & 0xF) << 16 | (dbg_tr_away & 0x3F) << 20 | (dbg_tr_exit_away & 0x3F) << 26;
}
// (svfix, qa_sv_p1 & 4) player 1 LEAVES THE RING and stays out on the floor, from the bell on and with every man he takes over:
// the referee's count is what is tried -- with the count-out on, his man is counted out at the count's end (not the step he
// lands outside: the play test of 7a574258), with it off he stays out as long as he likes. Buttons only: through the
// ropes the way he came in (the stick out from the ring's middle, C-up at the ropes; off the apron the stick out), then on
// the floor a few steps out from the apron and nothing more. Back in the ring (thrown in): out again.
// QA pad script: the player's legal man leaves the ring and stays on the floor so that the
// count-out can be observed.
static void qa_pad_leave(u32 pad) {
    int h = tm.q_player_slot;
    if (h >= tm.slots || tm.state[h] != MS_LEGAL || cpu(h)) return;    // (waiting on the apron: the game's own tag rules)
    const auto w = wrestler(h);
    if (w.state() > 3) return;                                         // (in a move or down: his buttons as the game takes them)
    const u16 area = w.area_bits();
    u16 b = 0;
    float x = wx(h), z = wz(h), far = fabs_f(x) > fabs_f(z) ? fabs_f(x) : fabs_f(z);
    if ((area & 3u) || far < 330.0f) {
        b = dpad_to(x, z);                                             // (out from the middle; z toward the far side when centred)
        if (!b) b = 0x0400u;
        if ((area & 1u) && (tm.steps & 7u) < 2u) b |= 0x0008u;         // (C-up at the ropes: through them)
    }
    nm::view::OSContPadView(pad).button() |= b;
}
// QA pad entry: runs the tag-reach or leave-the-ring script if selected; otherwise, after a
// take-over, plays the player's man simply (re-enter the ring, target, approach, strike/grab).
void teams_qa_pad(u32 pad) {
    if (qa_tag_reach) { qa_pad_tag(pad); return; }                   // (svfix: player 1 tags by reach)
    if (qa_sv_p1 & 4) { if (tm.live && !tm.over) qa_pad_leave(pad); return; }
    if (!qa_sv_p1 || !tm.live || tm.over || !tm.q_takeovers) return;
    int h = tm.q_player_slot;
    if (h >= tm.slots || tm.state[h] == MS_ELIMINATED || cpu(h)) return;
    const auto w = wrestler(h);
    const s32 st = w.state(), tg = w.target_slot();
    if (st > 3) return;                                            // (in a move or down: his buttons as the game takes them)
    const u16 area = w.area_bits();
    u16 b = 0;
    u32 now = tm.steps;
    float x = wx(h), z = wz(h);
    if (!(area & 1u)) {                                            // (not in the ring: toward its middle, C-up at the ropes)
        b = dpad_to(-x, -z);
        if ((now & 7u) < 2u) b |= 0x0008u;
    } else if (tg < 0 || tg >= tm.slots || !present(tg)) {
        b = (now & 7u) == 0 ? 0x0001u : 0;                         // (C-right: his focus on a man)
    } else if ((qa_sv_p1 & 2) && (now % 90u) == 0u) {
        b = 0x0001u; teams_qa_cright();                           // (round 6: C-right every 3 s -- the target switch, as a player tries it)
    } else {
        float dx = wx(tg) - x, dz = wz(tg) - z, d = sqrt_f(dx * dx + dz * dz);
        if (d > 85.0f) b = dpad_to(dx, dz);
        else b = (now % 24u) < 2u ? 0x8000u : ((now % 6u) < 2u ? 0x4000u : 0);   // (a grab now and then, else strikes)
    }
    nm::view::OSContPadView(pad).button() |= b;
}

// ---- the waiting men's dodge (svfix item 5) --------------------------------------------------------------------------------
// Requested: the AI much stronger in Survivor Series matches with more than 3 men a team -- dodging about 50% more
// at least. The apron audit (2026-11-27, its QA block below): a waiting man is knocked off the apron by a man rebounding off the
// ropes beside him (knock_men_off_apron, 0x801211F8: every man on the apron within 66 of the rebounder, team-blind), and the
// line of three to seven waiting men covers most of a side's ropes -- rebounds with a waiting man within reach: stock 3 in
// 93, 4-on-4 14 in 43, 8-on-8 28 in 60. The game's own answer is the dodge: when a computer man on the apron picks a new
// plan with his target in the ring (ai_choose_on_apron_in_tag_match, 0x800F3D70), on a skill roll, a man RUNNING (state 3)
// within 160 of him and facing him (within 0x11C of the line to him) makes him back away -- plan 7, defend briefly: R on the
// apron is state 9, the back-away, and a man backing away is skipped by the knock-off (+0x80 bit 0) -- on 800 in 1000, 400
// for his own partner (+0x0C). Here, with more than three a side, a computer waiting man on the apron whose new plan is not
// the dodge, with such a runner by the game's own test (measure_between_points from the runner's place to his, the same 160
// and 0x11C), gets one more roll at it: 1000 in 1000 for any runner but his partner (80% -> 100%, the skill roll's misses
// too) and 333 for his partner (40% -> 60%); the dodge is set the game's way (ai_set_plan(7)). Not when the game sent him
// into the ring (plans 33 / 35: a man free to act).
// Where: at the end of the CPU's plan choice -- ai_plan_0_choose (0x800FD970, converted) is reached through the plan table
// 0x80145A10 by run_cpu_step (0x800F03F0, translated), so a return hook on it (hooks_recomp.c) can fire; if it never does
// (a converted function's hook not reached), the same choice is looked at after run_cpu_step's step (arcade_on_cpu_done),
// one step late. QA counts which path ran.




#define AI_OWN_POS      nm::addr::ai_own_x      // his place, as the CPU's step copied it (ai_own_x)
float dodge_out[9]{};
// dbg_dodge_* declared at top of anonymous namespace.
static s8 dodge_seen[NM_SLOTS_CAP]; static u32 dodge_seen_t[NM_SLOTS_CAP];
// the game's own test: a man running (state 3) within 160 of him (from the runner's place to the CPU's copy of his), facing
// him within 0x11C -- from slot `from` on; -> the runner, -1 none
static int dodge_runner(int s, int from) {
    for (int r = from; r < tm.slots; r++) {
        if (r == s || !present(r)) continue;
        const auto wr = wrestler(r);
        if (wr.state() != static_cast<s32>(nm::consts::WrestlerStateId::kRunning)) continue;
        call_measure_dodge(wr.field_ptr<void>(nm::field::Wrestler::body_x).a, AI_OWN_POS, dodge_out);
        if (!(dodge_out[4] < 160.0f)) continue;                     // (the ground distance)
        s32 d = call_func_8012E294((s32)dodge_out[7], wr.facing());
        if (d < 0) d = -d;
        if (d >= 0x11C) continue;                                   // (not running at him)
        return r;
    }
    return -1;
}
// a computer waiting man on his apron, the CPU deciding him now (its AI record his) -> that record, else 0
static nm::view::AiRecordView dodge_man(s32 s) {
    if (!tm.live || tm.over || tm.per_side <= 3 || s < 0 || s >= tm.slots || tm.team[s] == 0xFF) return nm::view::AiRecordView(0u);
    if (tm.state[s] != MS_WAITING || !cpu(s) || (wrestler(s).area_bits() & 7u) != 2u) return nm::view::AiRecordView(0u);
    const nm::view::AiRecordView ai(nm::ai_record_now());
    if (!GAME_PTR(ai.addr()) || P<void>(nm::ai_wrestler_now()).a != rec(s)) return nm::view::AiRecordView(0u);
    return ai;
}
// Extra dodge roll for a CPU waiting man on the apron in big teams: if his new plan is not
// already a dodge and a runner is coming at him, sets plan 7 (certain for opponents, 1 in 3
// for his own partner). `from_hook` distinguishes the plan-choice hook from the late path.
void teams_dodge(s32 s, int from_hook) {
    if (from_hook) teams_taunt_choice(s);   // (svfix: the waiting men's taunts, below)
    if (from_hook) dbg_dodge_hook++;
    else if (dbg_dodge_hook) return;                               // (the hook fires: never the late path)
    else dbg_dodge_late++;
    const nm::view::AiRecordView ai = dodge_man(s);
    if (!ai) return;
    if ((ai.ai_flags() & 3u) != 1u) return;                        // (a plan chosen this step)
    const s32 plan = ai.plan();
    if (plan == 7) { dbg_dodge_game++; return; }                   // (the game's own dodge)
    if (plan == 0 || plan == 33 || plan == 35) return;
    const s32 partner = wrestler(s).partner_slot_c();
    for (int r = dodge_runner(s, 0); r >= 0; r = dodge_runner(s, r + 1)) {
        dbg_dodge_runners++;
        if (s < NM_SLOTS_CAP) { dodge_seen[s] = (s8)r; dodge_seen_t[s] = tm.steps; }
        if (!call_func_8012E040(r == partner ? 333 : 1000)) continue;
        call_func_800FCEB4(7);
        dbg_dodge_added++; if (r == partner) dbg_dodge_partner++;
        return;
    }
}
// (svfix item 5, f3c: at the plan choices alone the extra roll came 8 times in a 23-minute 4-on-4 -- a waiting man seldom
//  chooses a plan in the second a man runs at him, and the dodges were 28 against 33 before.) So also AS a man runs at him:
//  once each run (a runner not rolled for in the last 1.5 s), a computer waiting man on his feet on the apron who is not
//  already dodging gets the stronger roll for that runner -- 1000 in 1000, 600 for his partner (the game's 800 / 400 lifted
//  as at the plan choice; f4 with the game's own 800 / 400: dodges with a runner near +44% a minute, under the +50% asked)
//  -- and the dodge the game's way (ai_set_plan(7)), as the game's chooser would give it had his plan ended then. After each
//  of his CPU steps (arcade_on_cpu_done). Never a player's man.
void teams_dodge_watch(s32 s) {
    const nm::view::AiRecordView ai = dodge_man(s);
    if (!ai || s >= NM_SLOTS_CAP) return;
    const auto w = wrestler(s);
    const s32 st = w.state();
    if (st < 1 || st > 3 || ai.plan() == 7) return;                // (on his feet, not dodging already)
    const s32 partner = w.partner_slot_c();
    for (int r = dodge_runner(s, 0); r >= 0; r = dodge_runner(s, r + 1)) {
        if (dodge_seen[s] == r && tm.steps - dodge_seen_t[s] < 45u) continue;   // (rolled for this run already)
        dodge_seen[s] = (s8)r; dodge_seen_t[s] = tm.steps;
        dbg_dodge_runners++;
        if (!call_func_8012E040(r == partner ? 600 : 1000)) continue;
        call_func_800FCEB4(7);
        dbg_dodge_watch++; if (r == partner) dbg_dodge_partner++;
        return;
    }
}

// ---- who a man may target, and whom the camera frames (survivor round 6, a play test) ----------------------------
// (rc2) In a match, players can't focus on their own team members, as in tag matches.
// The target switch (C-right, the CPU's too: ai_press_c_right_when_free) is func_800EC484 -- in this build the six-man
// engine's rewrite (six-engine/work/rw/r_800EC484.c): the men in play by distance, never himself, his current target
// (+0x08) or his partner (+0x0C). That is the stock tag match's rule: a side of two, the other man his +0x0C. A team of
// up to eight has one +0x0C (the man he tags with: teams.c ONE PARTNER), so his other teammates were targetable. Here the
// same function, the rewrite's own steps, with the partner rule taken per side: in a team match nobody of his own team,
// and nobody eliminated (out of the match, +0x94 & 1, walking out); every other match exactly as before.
// (retarget/camera mask run natively in native_teams.cpp)

#define AA_N NM_SLOTS_CAP
static struct {
    int live, n; u32 steps, flash;
    s32 st[AA_N], area[AA_N], link[AA_N], plan[AA_N], st_t[AA_N]; u8 legal[AA_N], spot[AA_N], drift[AA_N], stuck[AA_N], f2[AA_N];
    float sx[AA_N], sz[AA_N]; u32 off_t[AA_N]; u16 ov[AA_N];
    s32 leg[2]; int logs;
    u32 reb, reb_near_own, reb_near_other, reb_far, whips, knock_reb_own, knock_reb_other, knock_other, to_ring, to_floor,
        back_on, back_far, walks146, told_back, tags, tags_far, acts_other, acts_own, hits_other, hits_own, ov_steps, ov_pairs,
        ov_max, drift_eps, stuck_n, wait_ring_steps, wait_floor_steps, p_whips, p_runs, touch_own, touch_other, touch_whipped, dodges, dodge_near, knock_in9,
        settle_n, settle_near, settle_sum, pflips[2];
    u32 settle_at[AA_N]; s32 last_p[2], last_l[2];
    s32 touch[AA_N];
} aa;
// Team of a slot by the stock layout (slots 0/1 vs 2/3, repeating).
static int aa_team(int s) { return (s >> 1) & 1; }
// True if the slot is a non-legal man still in the match (and waiting, in a team match).
static int aa_waiting(int s) {
    if (!present(s)) return 0;
    const auto w = wrestler(s);
    if ((w.match_flags() & nm::consts::WrestlerFlags::SlotMatchFlags::kEliminated) ||
        (w.control_flags() & nm::consts::WrestlerFlags::ControlFlags::kInPlay)) return 0;
    if (tm.live && s < tm.slots && tm.state[s] != MS_WAITING) return 0;
    return 1;
}
// Distance between two points.
static float aa_d(float ax, float az, float bx, float bz) { float dx = ax - bx, dz = az - bz; return sqrt_f(dx * dx + dz * dz); }
// Starts an audit log line with the elapsed time.
static void aa_t(void) { removal_s("apron: t "); removal_num((s32)(aa.steps / T_SECOND)); removal_s(" "); }
// Appends a slot's position to the log line.
static void aa_pos(int s) { removal_num((s32)wx(s)); removal_s(","); removal_num((s32)wz(s)); }
// Logs the audit's running totals (rebounds, knock-offs, tags, overlaps, drifts...).
static void aa_summary(const char* why) {
    removal_s("apron: SUM "); removal_s(why); removal_s(" t "); removal_num((s32)(aa.steps / T_SECOND));
    removal_s(" | rebounds "); removal_num((s32)aa.reb); removal_s(" (within 66 of a waiting man: own "); removal_num((s32)aa.reb_near_own);
    removal_s(" other "); removal_num((s32)aa.reb_near_other); removal_s("; none near "); removal_num((s32)aa.reb_far);
    removal_s(") whips "); removal_num((s32)aa.whips); removal_say();
    removal_s("apron: SUM2 off the apron: rebound own "); removal_num((s32)aa.knock_reb_own);
    removal_s(" other "); removal_num((s32)aa.knock_reb_other); removal_s(", other causes "); removal_num((s32)aa.knock_other);
    removal_s(" (to floor "); removal_num((s32)aa.to_floor); removal_s(", into ring "); removal_num((s32)aa.to_ring);
    removal_s(") | back on "); removal_num((s32)aa.back_on); removal_s(" (40+ from his place "); removal_num((s32)aa.back_far);
    removal_s(") walks 146 "); removal_num((s32)aa.walks146); removal_s(" told back "); removal_num((s32)aa.told_back);
    removal_s(" | tags "); removal_num((s32)aa.tags); removal_s(" (60+ from the corner spot "); removal_num((s32)aa.tags_far);
    removal_s(")"); removal_say();
    removal_s("apron: SUM3 waiting men's acts at other side "); removal_num((s32)aa.acts_other); removal_s(" own "); removal_num((s32)aa.acts_own);
    removal_s(", blows landed by waiting men on other side "); removal_num((s32)aa.hits_other); removal_s(" own "); removal_num((s32)aa.hits_own);
    removal_s(" | apron overlaps: steps "); removal_num((s32)aa.ov_steps); removal_s(" pairs "); removal_num((s32)aa.ov_pairs);
    removal_s(" max at once "); removal_num((s32)aa.ov_max); removal_s(" | drifts "); removal_num((s32)aa.drift_eps);
    removal_say();
    removal_s("apron: SUM4 stuck "); removal_num((s32)aa.stuck_n); removal_s(" | waiting-man steps in ring "); removal_num((s32)aa.wait_ring_steps);
    removal_s(" on floor "); removal_num((s32)aa.wait_floor_steps); removal_s(" | driven whips "); removal_num((s32)aa.p_whips);
    removal_s(" runs "); removal_num((s32)aa.p_runs); removal_s(" | runner touched a waiting man on the apron: own "); removal_num((s32)aa.touch_own);
    removal_s(" other "); removal_num((s32)aa.touch_other); removal_s(" (whipped "); removal_num((s32)aa.touch_whipped); removal_s(") | dodges (st 9) "); removal_num((s32)aa.dodges);
    removal_s(" with a runner within 160 "); removal_num((s32)aa.dodge_near); removal_s(", off the apron from st 9 "); removal_num((s32)aa.knock_in9); removal_say();
    removal_s("apron: SUM5 settled 15 s after back on: "); removal_num((s32)aa.settle_n); removal_s(" (within 25 of his place "); removal_num((s32)aa.settle_near);
    removal_s(", mean d "); removal_num(aa.settle_n ? (s32)(aa.settle_sum / aa.settle_n) : -1); removal_s(") | partner changes, legal man the same: team 0 "); removal_num((s32)aa.pflips[0]);
    removal_s(" team 1 "); removal_num((s32)aa.pflips[1]); {
    removal_s(" | fix hooks: rebound steps "); removal_num((s32)dbg_rb_calls); removal_s(" teammates spared "); removal_num((s32)dbg_rb_spared);
    removal_say(); removal_s("apron: SUM6");
    { removal_s(" hand-over steps "); removal_num((s32)dbg_ho_steps); removal_s(" pairs kept "); removal_num((s32)dbg_ho_kept); }
    removal_s(" | home legs "); removal_num((s32)dbg_home_legs); removal_s(" swaps "); removal_num((s32)dbg_home_swaps); removal_s(" there "); removal_num((s32)dbg_home_done); removal_s(" gave up "); removal_num((s32)dbg_home_gaveup); }
    removal_say();
}
// True for apron states that are not an action aimed at anyone.
static int aa_quiet(s32 st) {   // (a waiting man's own states on the apron that are not an act at anyone)
    return st == 1 || st == 2 || st == 9 || st == 27 || st == 48 || st == 149 || st == 147 || st == 148 || st == 10 || st == 146 ||
           st == 110 || st == 111 || st == 112 || st == 45 || st == 53 || st == 49 || st == 50 || st == 57 || st == 5 || st == 23 || st == 150 || st == 164;
}
// Audit hook: remembers the plan the CPU just gave slot `s`.
void apron_audit_cpu(s32 s) {   // (hooks_recomp.c arcade_on_cpu_done: the plan the computer player gave slot s, for the log)
    if (!qa_apron || s < 0 || s >= AA_N) return;
    const nm::view::AiRecordView ai(nm::ai_record_now());
    if (ai.addr() >= nm::consts::Memory::kRdramBase && ai.addr() < nm::consts::Memory::kRdramWatchEnd) aa.plan[s] = ai.plan();
}
// Starts the apron audit: zeroes counters and snapshots every slot's state.
static void aa_start(int n) {
    aa.live = 1; aa.steps = 0; aa.flash = 0; aa.logs = 0;
    aa.reb = aa.reb_near_own = aa.reb_near_other = aa.reb_far = aa.whips = aa.knock_reb_own = aa.knock_reb_other = aa.knock_other = 0;
    aa.to_ring = aa.to_floor = aa.back_on = aa.back_far = aa.walks146 = aa.told_back = aa.tags = aa.tags_far = 0;
    aa.acts_other = aa.acts_own = aa.hits_other = aa.hits_own = aa.ov_steps = aa.ov_pairs = aa.ov_max = aa.drift_eps = 0;
    aa.stuck_n = aa.wait_ring_steps = aa.wait_floor_steps = aa.p_whips = aa.p_runs = aa.touch_own = aa.touch_other = aa.touch_whipped = aa.dodges = aa.dodge_near = aa.knock_in9 = 0;
    aa.settle_n = aa.settle_near = aa.settle_sum = aa.pflips[0] = aa.pflips[1] = 0; aa.last_p[0] = aa.last_p[1] = aa.last_l[0] = aa.last_l[1] = -1;
    for (int s = 0; s < AA_N; s++) {
        int p = s < n && present(s);
        const auto w = wrestler(s);
        aa.plan[s] = -1;
        aa.st[s] = p ? static_cast<s32>(w.state()) : -1; aa.area[s] = p ? static_cast<s32>(w.area_bits() & 7u) : 0;
        aa.link[s] = p ? static_cast<s32>(w.link_slot()) : -1; aa.legal[s] = p ? ((w.control_flags() & nm::consts::WrestlerFlags::ControlFlags::kInPlay) != 0) : 0;
        aa.spot[s] = 0; aa.drift[s] = 0; aa.stuck[s] = 0; aa.st_t[s] = 0; aa.off_t[s] = 0; aa.ov[s] = 0; aa.f2[s] = 0; aa.touch[s] = -1; aa.settle_at[s] = 0;
    }
    aa.leg[0] = aa.leg[1] = -1;
    for (int s = 0; s < n; s++) if (present(s) && aa.legal[s]) aa.leg[aa_team(s)] = s;
    removal_s("apron: the measure is on: "); removal_num(n); removal_s(" slots, tag spots ");
    for (int i = 0; i < 4; i++) { removal_num(nm::ref<s16>(nm::addr::tag_start_spot_x + 4u * static_cast<u32>(i))); removal_s(","); removal_num(nm::ref<s16>(nm::addr::tag_start_spot_x + 4u * static_cast<u32>(i) + 2u)); removal_s(" "); }
    removal_say();
}
// Audits one wrestler for this step, comparing with last step: rebounds near waiting men,
// dodges, touches, leaving and regaining the apron, out-of-place walks, actions and hits by
// waiting men, drifting from his place, and being stuck in one state.
static void aa_man(int s, int n) {
    const auto w = wrestler(s);
    const s32 st = w.state(), area = static_cast<s32>(w.area_bits() & 7u), link = w.link_slot();
    int wait = aa_waiting(s), t = aa_team(s);
    const u8 f2 = w.tag_flags();
    // 15 s after he came back on the apron: how far from his place (his place in the line, home_k; else where he first stood)
    if (aa.settle_at[s] && aa.steps >= aa.settle_at[s]) {
        aa.settle_at[s] = 0;
        if (wait && area == 2) {
            float hx = aa.sx[s], hz = aa.sz[s];
            if (tm.live && home_k[s] >= 0) teams_home_target(tm.team[s], home_k[s], &hx, &hz);
            float d = aa_d(wx(s), wz(s), hx, hz);
            aa.settle_n++; aa.settle_sum += (u32)d; if (d < 25.0f) aa.settle_near++;
            if (aa.logs < 6000) { aa.logs++; aa_t(); removal_s("settled slot "); removal_num(s); removal_s(" at "); aa_pos(s); removal_s(" his place "); removal_num((s32)hx); removal_s(","); removal_num((s32)hz);
                removal_s(" d "); removal_num((s32)d); removal_say(); }
        }
    }
    // the waiting man's place on the apron: where he first stands there waiting
    if (wait && area == 2 && st == 1 && !aa.spot[s]) { aa.spot[s] = 1; aa.sx[s] = wx(s); aa.sz[s] = wz(s); }
    if (!wait && aa.legal[s]) aa.spot[s] = 0;
    // a rebound off the ropes (state 4): the nearest waiting man on the apron
    if (st == 4 && aa.st[s] != 4) {
        aa.reb++;
        int best = -1; float bd = 1e9f;
        for (int k = 0; k < n; k++) {
            if (k == s || !aa_waiting(k) || (wrestler(k).area_bits() & 7u) != 2u) continue;
            float d = dist2(s, k); if (d < bd) { bd = d; best = k; }
        }
        if (best >= 0 && bd <= 66.0f) { if (aa_team(best) == t) aa.reb_near_own++; else aa.reb_near_other++; } else aa.reb_far++;
        if (aa.logs < 2000) { aa.logs++; aa_t(); removal_s("rebound slot "); removal_num(s); removal_s(" team "); removal_num(t); removal_s(" at "); aa_pos(s);
            removal_s(" side "); removal_num(w.corner()); removal_s(" prev st "); removal_num(aa.st[s]);
            if (best >= 0) { removal_s(" nearest waiting slot "); removal_num(best); removal_s(aa_team(best) == t ? " (own)" : " (other)"); removal_s(" d "); removal_num((s32)bd); }
            removal_say(); }
    }
    if (st == 11 && aa.st[s] != 11) aa.whips++;
    // a waiting man's apron back-away (R on the apron: state 9, file 0x2E64 -- the CPU's plan 7 holds R): how often, and
    // whether a runner was coming (a man running, state 3 or 4, within 160)
    if (wait && area == 2 && st == 9 && aa.st[s] != 9) {
        aa.dodges++;
        int near = -1; float nd = 1e9f;
        for (int o = 0; o < n; o++) { if (o == s || !present(o)) continue; const s32 os = wrestler(o).state(); if (os != 3 && os != 4) continue; float d = dist2(s, o); if (d < nd) { nd = d; near = o; } }
        if (near >= 0 && nd < 160.0f) aa.dodge_near++;
        if (aa.logs < 6000) { aa.logs++; aa_t(); removal_s("DODGE slot "); removal_num(s); removal_s(" team "); removal_num(t); removal_s(" at "); aa_pos(s); removal_s(" plan "); removal_num(aa.plan[s]);
            if (near >= 0) { removal_s(" runner "); removal_num(near); removal_s(aa_team(near) == t ? " (own" : " (other"); removal_s(", st "); removal_num(wrestler(near).state()); removal_s(") d "); removal_num((s32)nd); }
            removal_say(); }
    }
    // a runner touching a waiting man on the apron (resolve_running_contact keeps what the run touched at +0x68)
    {
        const s32 tc = (st == 3 || st == 4 || st == 5) ? static_cast<s32>(static_cast<u32>(w.touching())) : -1;
        if (tc != aa.touch[s] && tc >= 0 && tc < n && tc != s && present(tc) && aa_waiting(tc) && (wrestler(tc).area_bits() & 7u) == 2u) {
            int whipped = (w.run_flags() & nm::consts::WrestlerFlags::RunFlags::kBit20) != 0;
            if (aa_team(tc) == t) aa.touch_own++; else aa.touch_other++;
            if (whipped) aa.touch_whipped++;
            aa.flash = 30;
            if (aa.logs < 6000) { aa.logs++; aa_t(); removal_s("TOUCH runner slot "); removal_num(s); removal_s(whipped ? " (whipped)" : ""); removal_s(" st "); removal_num(st);
                removal_s(" at "); aa_pos(s); removal_s(" touched waiting slot "); removal_num(tc); removal_s(aa_team(tc) == t ? " (own)" : " (other)"); removal_s(" at "); aa_pos(tc);
                removal_s(" st "); removal_num(wrestler(tc).state()); removal_say(); }
        }
        aa.touch[s] = tc;
    }
    // a waiting man off the apron, and why
    if (wait && aa.area[s] == 2 && area != 2) {
        const s32 hf = w.hit_flags(); int by = link;
        int byok = by >= 0 && by < n && present(by);
        if (area & 1) aa.to_ring++; else aa.to_floor++;
        int reb = (st == 112 || aa.st[s] == 112) && (hf & 0x800) && byok;
        if (reb) { if (aa_team(by) == t) aa.knock_reb_own++; else aa.knock_reb_other++; } else aa.knock_other++;
        if (aa.st[s] == 9) aa.knock_in9++;
        aa.off_t[s] = aa.steps; aa.flash = 30;
        if (aa.logs < 6000) { aa.logs++; aa_t(); removal_s("OFF apron slot "); removal_num(s); removal_s(" team "); removal_num(t); removal_s(" from "); aa_pos(s);
            removal_s(" area "); removal_num(area); removal_s(" st "); removal_num(st); removal_s(" was "); removal_num(aa.st[s]); removal_s(" hit "); removal_num(hf);
            removal_s(" by "); removal_num(by); if (byok) { removal_s(aa_team(by) == t ? " (own, st " : " (other, st "); removal_num(wrestler(by).state()); removal_s(")"); }
            if (reb) removal_s(" REBOUND KNOCK-OFF");
            removal_say(); }
    }
    // ... and back on it
    if (wait && aa.area[s] != 2 && area == 2) {
        aa.back_on++;
        float d = aa.spot[s] ? aa_d(wx(s), wz(s), aa.sx[s], aa.sz[s]) : 0.0f;
        if (d >= 40.0f) aa.back_far++;
        aa.settle_at[s] = aa.steps + 15u * T_SECOND;
        if (aa.logs < 6000) { aa.logs++; aa_t(); removal_s("back on apron slot "); removal_num(s); removal_s(" at "); aa_pos(s); removal_s(" st "); removal_num(st);
            removal_s(" his place "); removal_num((s32)aa.sx[s]); removal_s(","); removal_num((s32)aa.sz[s]); removal_s(" d "); removal_num((s32)d);
            removal_s(" after "); removal_num((s32)((aa.steps - aa.off_t[s]) / T_SECOND)); removal_s(" s"); removal_say(); }
    }
    if (wait && (area & 1)) aa.wait_ring_steps++;
    if (wait && (area & 4)) aa.wait_floor_steps++;
    // the out-of-place walk (146) and the tag rule's "go back" (+0xF2 bit 1)
    if (st == 146 && aa.st[s] != 146) {
        aa.walks146++;
        if (aa.logs < 6000) { aa.logs++; aa_t(); removal_s("146 slot "); removal_num(s); removal_s(" from "); aa_pos(s); removal_s(" area "); removal_num(area); removal_say(); }
    }
    if ((f2 & 2) && !(aa.f2[s] & 2)) aa.told_back++;
    aa.f2[s] = f2;
    // a waiting man acting on the apron (a state not his standing / waiting / being hit)
    if (wait && area == 2 && st != aa.st[s] && !aa_quiet(st)) {
        const s32 tg = w.target_slot(); int tok = tg >= 0 && tg < n && present(tg);
        if (tok && aa_team(tg) != t) aa.acts_other++; else aa.acts_own++;
        aa.flash = 30;
        if (aa.logs < 6000) { aa.logs++; aa_t(); removal_s("ACT waiting slot "); removal_num(s); removal_s(" team "); removal_num(t); removal_s(" at "); aa_pos(s);
            removal_s(" st "); removal_num(st); removal_s(" plan "); removal_num(aa.plan[s]); removal_s(" target "); removal_num(tg);
            if (tok) {
                const auto wtg = wrestler(tg);
                removal_s(aa_team(tg) == t ? " (own" : " (other"); removal_s(", st "); removal_num(wtg.state()); removal_s(", area "); removal_num(wtg.area_bits() & 7u); removal_s(")");
            }
            removal_say(); }
    }
    // a blow landed by a waiting man (his +0x00: the man whose blow last landed on him)
    if (link != aa.link[s] && link >= 0 && link < n && link != s && aa_waiting(link)) {
        if (aa_team(link) != t) aa.hits_other++; else aa.hits_own++;
        aa.flash = 30;
        if (aa.logs < 6000) {
            const auto wl = wrestler(link);
            aa.logs++; aa_t(); removal_s("HIT by waiting slot "); removal_num(link); removal_s(" (area "); removal_num(wl.area_bits() & 7u);
            removal_s(", st "); removal_num(wl.state()); removal_s(") on slot "); removal_num(s); removal_s(aa_team(link) == t ? " (own team)" : " (other team)");
            removal_s(" st "); removal_num(st); removal_s(" at "); aa_pos(s); removal_s(" hit "); removal_num(w.hit_flags()); removal_say();
        }
    }
    // a waiting man pushed or walked away from his place on the apron
    if (wait && area == 2 && aa.spot[s]) {
        float d = aa_d(wx(s), wz(s), aa.sx[s], aa.sz[s]);
        if (d > 40.0f && !aa.drift[s]) {
            aa.drift[s] = 1; aa.drift_eps++;
            if (aa.logs < 6000) { aa.logs++; aa_t(); removal_s("drift slot "); removal_num(s); removal_s(" from "); removal_num((s32)aa.sx[s]); removal_s(","); removal_num((s32)aa.sz[s]);
                removal_s(" to "); aa_pos(s); removal_s(" st "); removal_num(st); removal_s(" plan "); removal_num(aa.plan[s]); removal_say(); }
        } else if (d < 15.0f) aa.drift[s] = 0;
    }
    // a man in one state 30 s (not standing or running)
    if (st != aa.st[s]) { aa.st_t[s] = 0; aa.stuck[s] = 0; }
    else if (st > 3 && !aa.stuck[s] && ++aa.st_t[s] >= 30 * T_SECOND) {
        aa.stuck[s] = 1; aa.stuck_n++;
        aa_t(); removal_s("STUCK slot "); removal_num(s); removal_s(" in state "); removal_num(st); removal_s(" 30 s at "); aa_pos(s); removal_s(" area "); removal_num(area);
        removal_s(wait ? " (waiting)" : " (legal)"); removal_say();
    }
    aa.st[s] = st; aa.area[s] = area; aa.link[s] = link;
}
// Audit step: runs aa_man for everyone, then checks tags, overlapping apron men and
// partner changes, and prints a summary every 30 seconds and at match end.
void apron_audit_step(void) {   // (logic.c arcade_match_step: after every step of the match)
    if (!qa_apron) return;
    const u16 mf = nm::match_frames();
    if (mf == 0xFFFFu || !(static_cast<u32>(static_cast<s32>(nm::match_flags())) & nm::consts::MatchFlags::kTeamLow)) { if (aa.live) { aa_summary("END"); aa.live = 0; } return; }
    int n = tm.live ? tm.slots : 4;
    if (!aa.live) aa_start(n);
    aa.n = n; aa.steps++;
    if (aa.flash) aa.flash--;
    for (int s = 0; s < n; s++) if (present(s)) aa_man(s, n);
    // the tags: the legal bit moved within a team
    for (int t = 0; t < 2; t++) {
        int L = -1, k = 0;
        for (int s = 0; s < n; s++) if (present(s) && aa_team(s) == t && (wrestler(s).control_flags() & nm::consts::WrestlerFlags::ControlFlags::kInPlay) && !(wrestler(s).match_flags() & nm::consts::WrestlerFlags::SlotMatchFlags::kEliminated)) { L = s; k++; }
        if (k == 1 && L != aa.leg[t] && aa.leg[t] >= 0) {
            int old = aa.leg[t];
            const u32 spot_addr = nm::addr::tag_start_spot_x + 4u * static_cast<u32>(t * 2 + 1);
            float cx = static_cast<float>(static_cast<s16>(nm::ref<s16>(spot_addr)));
            float cz = static_cast<float>(static_cast<s16>(nm::ref<s16>(spot_addr + 2u)));
            float d = aa.spot[L] ? aa_d(aa.sx[L], aa.sz[L], cx, cz) : aa_d(wx(L), wz(L), cx, cz);
            aa.tags++; if (d >= 60.0f) aa.tags_far++;
            aa_t(); removal_s("TAG team "); removal_num(t); removal_s(": slot "); removal_num(old); removal_s(" at "); aa_pos(old); removal_s(" -> slot "); removal_num(L);
            removal_s(" at "); aa_pos(L); removal_s(" (his place "); removal_num((s32)aa.sx[L]); removal_s(","); removal_num((s32)aa.sz[L]); removal_s(", "); removal_num((s32)d);
            removal_s(" from the tag spot) st "); removal_num(wrestler(L).state()); removal_say();
        }
        if (k == 1) aa.leg[t] = L;
    }
    for (int s = 0; s < n; s++) if (present(s)) aa.legal[s] = (wrestler(s).control_flags() & nm::consts::WrestlerFlags::ControlFlags::kInPlay) != 0;
    // waiting men on the apron standing on each other (bodies 28 apart or less)
    u32 pairs = 0;
    for (int i = 0; i < n; i++) {
        if (!aa_waiting(i) || (wrestler(i).area_bits() & 7u) != 2u) { aa.ov[i] = 0; continue; }
        for (int j = i + 1; j < n; j++) {
            u16 bit = (u16)(1u << j);
            int on = aa_waiting(j) && (wrestler(j).area_bits() & 7u) == 2u && dist2(i, j) <= 28.0f;
            if (on) {
                pairs++;
                if (!(aa.ov[i] & bit)) {
                    aa.ov_pairs++; aa.flash = 30;
                    if (aa.logs < 6000) { aa.logs++; aa_t(); removal_s("OVERLAP slots "); removal_num(i); removal_s(" & "); removal_num(j); removal_s(" at "); aa_pos(i); removal_s(" / "); aa_pos(j);
                        removal_s(" st "); removal_num(wrestler(i).state()); removal_s(" / "); removal_num(wrestler(j).state()); removal_say(); }
                }
                aa.ov[i] |= bit;
            } else aa.ov[i] &= (u16)~bit;
        }
    }
    if (pairs) { aa.ov_steps++; if (pairs > aa.ov_max) aa.ov_max = pairs; }
    // the legal men's tag partners: how often each changes while the legal man stays (a player's: the nearest each second, stock)
    for (int t = 0; t < 2; t++) {
        int L = aa.leg[t]; if (L < 0 || !present(L)) continue;
        const s32 p = wrestler(L).partner_slot_c();
        if (L == aa.last_l[t] && p != aa.last_p[t] && p != L && aa.last_p[t] != L) aa.pflips[t]++;
        aa.last_l[t] = L; aa.last_p[t] = p;
    }
    if (aa.steps % (30 * T_SECOND) == 0) aa_summary("30s");
}
// Packs the audit counters into the QA state words.
void apron_audit_qa(u32 q) {   // (logic.c qa state, QA_STATE: lj_s .. lj_x)
    if (!qa_apron) return;
    nm::ref<u32>(q + 0x28C) = (aa.reb & 0xFFFFu) | ((aa.knock_reb_own + aa.knock_reb_other + aa.knock_other) & 0xFFFFu) << 16;
    nm::ref<u32>(q + 0x290) = (aa.tags & 0xFFu) | (aa.tags_far & 0xFFu) << 8 | (aa.walks146 & 0xFFu) << 16 | (aa.drift_eps & 0xFFu) << 24;
    nm::ref<u32>(q + 0x294) = (aa.acts_other & 0xFFFFu) | (aa.hits_other & 0xFFFFu) << 16;
    nm::ref<u32>(q + 0x298) = (aa.ov_steps & 0xFFFFu) | (aa.stuck_n & 0xFFFFu) << 16;
    nm::ref<u32>(q + 0x29C) = aa.flash;
    nm::ref<u32>(q + 0x2A0) = (aa.steps & 0xFFFFFFu) | (aa.p_whips & 0xFFu) << 24;
}
// the drivers (qa_apron & 2): a PLAYER's legal man (no computer bit) of team q, pressing as a player would: up to his man
// and a grab (A), then the whip from the grab (the stick toward a side or a corner, C-down); between grabs a rope run (the
// stick toward a side, C-down). The way turns round the four sides and the two tag corners every 8 s. Team q's legal man only.
// Audit pad script: a player-controlled legal man grabs, whips and rope-runs toward each
// ring side in turn to provoke apron interactions.
void apron_audit_pad(u32 pad, int q) {
    if (!(qa_apron & 2) || !aa.live) return;
    const u16 mf = nm::match_frames();
    if (mf == 0xFFFFu || mf < 120u) return;
    int n = aa.n, L = -1, O = -1;
    for (int s = 0; s < n; s++) if (present(s) && (wrestler(s).control_flags() & nm::consts::WrestlerFlags::ControlFlags::kInPlay) && !(wrestler(s).match_flags() & nm::consts::WrestlerFlags::SlotMatchFlags::kEliminated)) { if (aa_team(s) == q) L = s; else O = s; }
    if (L < 0 || cpu(L)) return;
    const auto w = wrestler(L);
    const s32 st = w.state(); const u16 area = w.area_bits();
    static const u16 way[6] = { BTN_DU, BTN_DR, BTN_DD, BTN_DL, BTN_DD | BTN_DL, BTN_DU | BTN_DR };
    u16 dir = way[(mf / 480u) % 6u], b = 0;
    u32 ph = mf % 480u;
    if (st == 81) {                                                   // (his front grab: the whip -- the stick and C-down)
        b = dir; if ((mf % 30u) < 4u) { b |= BTN_CD; if ((mf % 30u) == 0u) aa.p_whips++; }
    } else if (st > 3) {
        b = 0;                                                        // (in a move or down: as the game takes it)
    } else if (!(area & 1u)) {                                        // (outside: back to the ring, C-up at the ropes)
        b = dpad_to(-wx(L), -wz(L)); if ((mf & 15u) < 3u) b |= BTN_CU;
    } else if (ph >= 300u && ph < 312u) {                             // (a rope run toward the side)
        b = dir | BTN_CD; if (ph == 300u) aa.p_runs++;
    } else if (ph >= 312u && ph < 420u) {
        b = 0;                                                        // (let him run)
    } else if (O >= 0 && present(O)) {
        float dx = wx(O) - wx(L), dz = wz(O) - wz(L), d = sqrt_f(dx * dx + dz * dz);
        if (d > 70.0f) b = dpad_to(dx, dz);
        else if ((mf % 40u) < 3u) b = BTN_A;                          // (the grab)
    }
    nm::view::OSContPadView(pad).button() |= b;
}

// ==== svfix (2026-11-28, the play test of f374ed3): the player's tag and the waiting men's taunts =====================
// (1) "it seems very hard to tag in a teammate on your Survivor Series team. The default button also controls getting out of
// the ring, and I get out of the ring instead of tagging, even if I'm in front of a partner ... It should work based on who
// you're closest to." The game's tag at the ropes (C-up toward the ropes: try_c_up_at_ropes -> try_corner_tag, else out
// through them, state 110) tags only the man's partner (+0x0C), the one man the team layer pairs him with (ONE PARTNER;
// above three a side kept steady for a player). So C-up beside any other teammate fell through to the way out. Here, after
// each step, a player's legal man in the ring on his feet gets as his partner the NEAREST waiting teammate the game's own
// tag would reach -- on his apron at his team's corner (at_own_tag_corner) and within the tag's reach (bodies_within_range)
// -- that man's partner set to him and the old partner's to himself (ONE PARTNER), so the game's own tag (try_corner_tag,
// set_corner_tag_states, hand_over_legal_man) tags exactly that man. Nobody in reach: the partner as it was. The computer's
// tags are unchanged.

// True if a waiting man is in a state from which the game's tag can take him.
static int tag_ready(int s) {
    const auto w = wrestler(s);
    const s32 st = w.state(), ph = w.phase();
    return st == 1 || st == 9 || (st == 3 && ph < 4) || (st == 27 && ph == 1) || (st == 149 && ph < 2);
}
u32 dbg_reach_set, dbg_reach_steps;
// For a player's legal man: makes the nearest reachable, ready teammate in the tag zone
// his partner each step, so C-Up at the ropes tags whoever he stands beside.
void teams_player_reach(void) {
    if (!tm.live || tm.over) return;
    for (int t = 0; t < 2; t++) {
        int L = tm.legal[t];
        if (L < 0 || !present(L) || cpu(L)) continue;
        const auto wL = wrestler(L);
        if (!(wL.area_bits() & 1u) || wL.state() > 3) continue;
        int best = -1; float bd = 1e9f;
        for (int s = 0; s < tm.slots; s++) {
            if (s == L || tm.team[s] != t || tm.state[s] != MS_WAITING || !present(s)) continue;
            if ((wrestler(s).area_bits() & 7u) != 2u || !tag_ready(s)) continue;
            if (!call_func_801381E0(rec(s)) || !call_func_801384A0(wL.addr(), rec(s))) continue;
            float d = dist2(L, s);
            if (d < bd) { bd = d; best = s; }
        }
        if (best < 0) continue;
        dbg_reach_steps++;
        const int old = wL.partner_slot_c();
        if (old == best) continue;
        set_partner(L, best); set_partner(best, L);
        if (old >= 0 && old < tm.slots && old != L && tm.state[old] == MS_WAITING) set_partner(old, old);
        call_func_80137FD0(rec(best));
        dbg_reach_set++;
        removal_s("teams: the player's tag partner by reach: slot "); removal_num(L); removal_s(" -> slot "); removal_num(best);
        removal_s(" (was "); removal_num(old); removal_s(") at "); removal_num((s32)(tm.steps / T_SECOND)); removal_s(" s"); removal_say();
    }
}

#define AI_TAG_APRON_TABLE nm::addr::ai_tag_apron_plan_table
#define TAUNT_TEAM_GAP (24 * T_SECOND)
static u32 tt_team_last[2];
// Number of men of team `t` currently waiting.
static int waiting_count(int t) { int w = 0; for (int s = 0; s < tm.slots; s++) if (tm.team[s] == t && tm.state[s] == MS_WAITING && present(s)) w++; return w; }
// Thins out apron taunts in big teams: when a waiting CPU man chooses a taunt plan (49/50)
// within 24 seconds of a teammate's, replaces it with a pick from the apron plan table.
void teams_taunt_choice(s32 s) {
    if (!tm.live || tm.over || s < 0 || s >= tm.slots || tm.team[s] == 0xFF || tm.state[s] != MS_WAITING || !cpu(s)) return;
    const nm::view::AiRecordView ai(nm::ai_record_now());
    if (!GAME_PTR(ai.addr()) || P<void>(nm::ai_wrestler_now()).a != rec(s) || (ai.ai_flags() & 3u) != 1u) return;
    const s32 plan = ai.plan();
    if (plan != 49 && plan != 50) return;
    int w = waiting_count(tm.team[s]), tt = tm.team[s];
    if (w <= 2 || qa_sv_taunt_stock) { dbg_taunt_kept++; return; }
    if (tm.steps < tt_team_last[tt] || tm.steps - tt_team_last[tt] >= TAUNT_TEAM_GAP || !tt_team_last[tt]) {
        tt_team_last[tt] = tm.steps ? tm.steps : 1; dbg_taunt_kept++; return;
    }
    call_func_800FCFA4(AI_TAG_APRON_TABLE);
    dbg_taunt_dropped++;
}

static u8 tt_prev[NM_SLOTS_CAP]; static s16 tt_plan[NM_SLOTS_CAP];
static u32 tt_count[2], tt_steps, tt_by_plan[4];   // (plan 49 / 50 / other)
// Remembers the plan chosen for slot `s` this step (for taunt statistics).
void teams_taunt_note(s32 s) {                  // (arcade_on_cpu_done: his plan this step)
    const nm::view::AiRecordView ai(nm::ai_record_now());
    if (s >= 0 && s < NM_SLOTS_CAP && GAME_PTR(ai.addr())) tt_plan[s] = static_cast<s16>(static_cast<s32>(ai.plan()));
}
// Logs the taunt statistics line.
static void tt_say(const char* head) {
    removal_s("taunts: "); removal_s(head); removal_num((s32)(tt_steps / T_SECOND)); removal_s(" s: team 0 "); removal_num((s32)tt_count[0]);
    removal_s(" team 1 "); removal_num((s32)tt_count[1]); removal_s("; plans 49 "); removal_num((s32)tt_by_plan[0]);
    removal_s(" 50 "); removal_num((s32)tt_by_plan[1]); removal_s(" other "); removal_num((s32)tt_by_plan[2]);
    removal_s("; kept "); removal_num((s32)dbg_taunt_kept); removal_s(" dropped "); removal_num((s32)dbg_taunt_dropped);
    removal_s("; reach partners "); removal_num((s32)dbg_reach_set); removal_say();
}
// Counts taunts started by waiting men per team and per plan; logs every 60 seconds and
// resets when no tag match is running.
void teams_taunt_measure(void) {
    const u16 mf = nm::match_frames();
    if (mf == 0xFFFFu || !(static_cast<u32>(static_cast<s32>(nm::match_flags())) & nm::consts::MatchFlags::kTeamLow)) {
        if (tt_steps) tt_say("END at ");
        tt_steps = 0; tt_count[0] = tt_count[1] = 0; for (int i = 0; i < 4; i++) tt_by_plan[i] = 0;
        dbg_taunt_kept = 0u; dbg_taunt_dropped = 0u;
        for (int s = 0; s < NM_SLOTS_CAP; s++) { tt_prev[s] = 0; tt_plan[s] = -1; }
        return;
    }
    tt_steps++;
    int n = tm.live ? tm.slots : 4;
    for (int s = 0; s < n && s < NM_SLOTS_CAP; s++) {
        if (!present(s)) continue;
        const auto w = wrestler(s);
        const s32 st = w.state();
        u8 in = (u8)(st == 27 || st == 28);
        int waiting = !(w.control_flags() & nm::consts::WrestlerFlags::ControlFlags::kInPlay) &&
                      !(w.match_flags() & nm::consts::WrestlerFlags::SlotMatchFlags::kEliminated);
        if (in && !tt_prev[s] && waiting) {
            tt_count[(s >> 1) & 1]++;
            int p = tt_plan[s];
            tt_by_plan[p == 49 ? 0 : p == 50 ? 1 : 2]++;
        }
        tt_prev[s] = in;
    }
    if (tt_steps % (60 * T_SECOND) == 0) tt_say("t ");
}

// ---- Menu / Select / Rules / Panel / Records logic (Batch 44) ----

// Writes a mod config option, converting `value` to whichever type the option already has.
inline void plat_config_set_native(const char* key, u32 value) {
    const std::string opt(key);
    const recomp::config::ConfigValueVariant cur = recomp::mods::get_mod_config_value("nomercy_arcade", opt);
    if (std::holds_alternative<bool>(cur)) {
        recomp::mods::set_mod_config_value("nomercy_arcade", opt, recomp::config::ConfigValueVariant{ value != 0u });
    } else if (std::holds_alternative<double>(cur)) {
        recomp::mods::set_mod_config_value("nomercy_arcade", opt, recomp::config::ConfigValueVariant{ static_cast<double>(static_cast<int32_t>(value)) });
    } else if (std::holds_alternative<uint32_t>(cur)) {
        recomp::mods::set_mod_config_value("nomercy_arcade", opt, recomp::config::ConfigValueVariant{ value });
    }
}

// Draws up to 16 random wrestlers (ids and looks), excluding the ids in `not_these`.
inline int call_draw_lumberjacks(u16* ids, u8* looks, int n, const u16* not_these, int n_not) {
    if (n > 16) n = 16;
    if (n_not > 16) n_not = 16;
    return native::logic_draw_lumberjacks(ids, looks, n, not_these, n_not);
}

// Collects up to `n` valid picks (id and look) from the select screen starting at pick `from`.
inline int picked_lumberjacks_native(u16* ids, u8* looks, int from, int n) {
    int k = 0;
    for (int i = from; i < 50 && k < n; i++) {
        const u16 id = nm::ref<u16>(NM_SEL_REC + static_cast<u32>(i) * NM_SEL_REC_SIZE);
        if (id == 0u || id >= 0x1000u) continue;
        ids[k] = id;
        looks[k] = nm::ref<u8>(NM_SEL_REC + static_cast<u32>(i) * NM_SEL_REC_SIZE + 2u);
        k++;
    }
    return k;
}

#define sv_size            nm::ref<s32>(g_sh.sv_size_addr)
#define sv_pick            nm::ref<s32>(g_sh.sv_pick_addr)
#define sv_pick_b          nm::ref<s32>(g_sh.sv_pick_b_addr)
#define sv_armed           nm::ref<s32>(g_sh.sv_armed_addr)
#define sv_rules_word      nm::ref<u32>(g_sh.sv_rules_word_addr)
#define sv_rules_set       nm::ref<s32>(g_sh.sv_rules_set_addr)
#define dbg_sv_rules       nm::ref<u32>(g_sh.dbg_sv_rules_addr)
#define dbg_sv_rules_qa    nm::ref<u32>(g_sh.dbg_sv_rules_qa_addr)
#define dbg_sv_boxes       nm::ref<u32>(g_sh.dbg_sv_boxes_addr)
#define dbg_sv_panel_calls nm::ref<u32>(g_sh.dbg_sv_panel_calls_addr)
#define dbg_sv_panel_last  nm::ref<u32>(g_sh.dbg_sv_panel_last_addr)
#define sv_sole_shared     nm::ref<s32>(g_sh.sv_sole_addr)
#define sv_result_shared   nm::ref<s32>(g_sh.sv_result_addr)

static int sv_m_size = -1, sv_m_pick = -1, sv_drawn = 0, sv_n = 0, sv_rule10 = -1, sv_drawn_mask = -1;
static u16 sv_pair[4]{}, sv_ids[16]{};
static u8 sv_looks[16]{};
static int sel_on = 0, sel_total = 0, sel_scr = -1;
static u8 sel_orig[4]{}, sel_layout[16]{}, sel_saved[16][12]{};
static u32 dbg_sel_slides = 0u, dbg_sel_first_slide = 0xFFu, dbg_sel_moved = 0u, dbg_sel_drawn = 0u, dbg_sel_restored = 0u;

static int sv_rules_slot = -1, sv_load_swap = 0, sv_apply_swap = 0;
static u32 sv_slot_saved = 0u, sv_apply_words[14]{};
static u32 sv_tag_first = 0u;
static int sv_tag_seen = 0;
static u32 sv_q_loads = 0u, sv_q_stores = 0u, sv_q_defaults = 0u, sv_q_tag_ok = 0u, sv_q_tag_co = 0xFu;

// Match slot of man `k` of team `t` (two per team per block of four slots).
static int side_slot_arm(int t, int k) { return ((k >> 1) << 2) | (t << 1) | (k & 1); }
// Number of match slots needed for `n` men a side.
static int count_for_arm(int n) {
    const int a = side_slot_arm(0, n - 1), b = side_slot_arm(1, n - 1);
    return (a > b ? a : b) + 1;
}

// Arms a team match of `n` a side: lays the extra men's ids and looks out in slot order,
// records the pending size and elimination flag, and adds the extra slots to the match.
// Returns the slot count (0 if not possible).
static int teams_arm_host(int n, int elim, const u16* ids, const u8* looks) {
    if (!g_sh_ready) return 0;
    tm_pending_n = 0;
    if (n < 2 || n > 8) return 0;
    const int count = count_for_arm(n);
    u16 rid[NM_SLOTS_CAP]{};
    u8 rlook[NM_SLOTS_CAP]{};
    int next[2] = { 0, 0 };
    for (int s = 4; s < count; s++) {
        const int t = (s >> 1) & 1, k = ((s >> 2) << 1) | (s & 1);
        rid[s - 4] = 0xFFFFu; rlook[s - 4] = 0u;
        if (k < n) {
            const int i = t * (n - 2) + next[t]++;
            rid[s - 4] = ids[i];
            rlook[s - 4] = looks ? looks[i] : 0u;
        }
    }
    tm_pending_n = n; tm_pending_elim = elim;
    removal_s("teams: armed "); removal_num(n); removal_s(" a side, elimination "); removal_num(elim);
    removal_s(", slots "); removal_num(count); removal_say();
    if (count <= 4) return 4;
    return native::slots_add_at_direct(4, count - 4, rid, rlook, MS_RULE_RINGSIDE, 0, MS_JOB_TEAM);
}

// Same as teams_arm_host with the id and look lists read from guest memory.
static int teams_arm_rdram(int n, int elim, u32 ids_addr, u32 looks_addr) {
    u16 ids[16]{};
    u8 looks[16]{};
    const int want = (n >= 2 && n <= 8) ? 2 * (n - 2) : 0;
    for (int i = 0; i < want && i < 16; i++) {
        ids[i] = ids_addr ? static_cast<u16>(nm::ptr<u16>(ids_addr)[i]) : 0u;
        looks[i] = looks_addr ? static_cast<u8>(nm::ptr<u8>(looks_addr)[i]) : 0u;
    }
    return teams_arm_host(n, elim, ids, looks_addr ? looks : nullptr);
}

// Cancels a pending team match.
static void teams_disarm_impl() {
    if (!g_sh_ready) return;
    tm_pending_n = 0;
}

// Team size in effect: the menu's override or the shared setting, clamped to 2..8.
static int eff_size() {
    const int n = sv_m_size >= 2 ? sv_m_size : static_cast<int>(sv_size);
    return n < 2 ? 2 : n > 8 ? 8 : n;
}
// Bit mask of teams picked by hand (bit 0 team 1, bit 1 team 2); unset teams are random.
static int eff_pick() {
    return sv_m_pick >= 0 ? (sv_m_pick & 3) : ((static_cast<int>(sv_pick) & 1) | ((static_cast<int>(sv_pick_b) & 1) << 1));
}
// Alias of eff_pick for the select screen.
static int sel_mask() { return eff_pick(); }
// Number of teams picked by hand.
static int sel_teams() { const int m = sel_mask(); return (m & 1) + ((m >> 1) & 1); }
// True if Survivor Series (1) or Regular Multi-Man Tag (2 with >= 3/side) is armed and at least one team is hand-picked.
static int sel_live() {
    if (!g_sh_ready || !sv_armed) return 0;
    if (static_cast<int>(sv_armed) == 2 && eff_size() <= 2) return 0;
    return sel_mask() != 0;
}

// Arms or disarms the Survivor Series menu mode; disarming clears menu overrides.
static void survivor_arm_impl(int on) {
    if (!g_sh_ready) return;
    sv_armed = on; sel_on = 0;
    if (!on) { sv_drawn = 0; sv_m_size = sv_m_pick = -1; }
}
// Stores the menu's team size and pick mode overrides.
static void survivor_menu_set_impl(int size, int pick) { sv_m_size = size; sv_m_pick = pick; }
// Whether Survivor Series is armed.
static int survivor_armed_impl() { return g_sh_ready ? static_cast<int>(sv_armed) : 0; }
// Team size in effect (4 before the shared state exists).
static int survivor_size_impl() { return g_sh_ready ? eff_size() : 4; }

// Maps select-screen pick index `j` to (team, k): hand-picked teams come first, each
// filling its whole side. Returns the team, or -1 past the end.
static int sel_tk(int j, int* k) {
    const int n = eff_size(), m = sel_mask();
    for (int pass = 0; pass < 2; pass++)
        for (int t = 0; t < 2; t++) {
            if (((m >> t) & 1) != (pass == 0)) continue;
            if (j < n) { *k = j; return t; }
            j -= n;
        }
    *k = 0;
    return -1;
}
// Index in the game's pick table for man `k` of team `t` (first two per team, then extras).
static int game_index(int t, int k) { const int e = eff_size() - 2; return k < 2 ? 2 * t + k : 4 + t * e + (k - 2); }
// Controller for a pick: the original controller for a team's first two men, CPU for others.
static u8 sel_ctrl(int t, int k) { return k < 2 ? sel_orig[2 * t + k] : 0u; }

// Number of picks the select screen should collect for hand-picked teams.
static int survivor_select_picks_impl() {
    if (!sel_live()) return 0;
    return sel_teams() * eff_size();
}

// Per frame on the select screen: keeps the picks in team order (each team's whole side in
// a row), restores that order when coming back from a later screen, assigns controllers
// per pick, and tells the game when the next pick starts a new team.
static void survivor_select_step_impl(int on_select, s32 scr) {
    constexpr u32 SEL_REC = nm::addr::select_picks;
    if (!on_select) { if (sel_on == 1) sel_on = 0; sel_scr = -1; return; }
    if (!sel_live()) return;
    const int n = eff_size(), total = sel_teams() * n, placed = nm::picks_placed();
    if (placed < 0 || placed > 16) return;
    sel_total = total;
    // Returning to the select: put the saved team-order picks back.
    if (sel_on == 2 && placed > 0) {
        for (int j = 0; j < total && j < 16; j++)
            for (u32 b = 0u; b < 12u; b++) nm::ref<u8>(SEL_REC + 12u * static_cast<u32>(j) + b) = sel_saved[j][b];
        for (int j = placed; j < 2 * n && j < 16; j++) nm::ref<u16>(SEL_REC + 12u * static_cast<u32>(j)) = 0xFFFFu;
        sel_on = 1; dbg_sel_restored++;
        removal_s("teams: back on the select: the picks in team order again, "); removal_num(placed); removal_s(" placed"); removal_say();
    }
    // First frame here: remember the original controllers.
    if (sel_on != 1) {
        int ours = (sel_on == 0 && sel_total > 0) ? 1 : 0;
        for (int j = 0; j < total && j < 16 && ours; j++)
            ours = (static_cast<u8>(nm::ref<u8>(SEL_REC + 12u * static_cast<u32>(j) + 3u)) == sel_layout[j]) ? 1 : 0;
        if (!ours) for (int j = 0; j < 4; j++) sel_orig[j] = nm::ref<u8>(SEL_REC + 12u * static_cast<u32>(j) + 3u);
        sel_on = 1; dbg_sel_slides = 0u; dbg_sel_first_slide = 0xFFu;
        removal_s("teams: the select in team order: "); removal_num(n); removal_s(" a side, team 1 "); removal_s((sel_mask() & 1) ? "Select" : "Random");
        removal_s(", team 2 "); removal_s((sel_mask() & 2) ? "Select" : "Random"); removal_s("; picks "); removal_num(total);
        removal_s("; controllers "); for (int j = 0; j < 4; j++) { removal_num(sel_orig[j]); removal_s(" "); } removal_say();
    }
    // Controller of every pick, and the team boundary for the next pick.
    for (int j = 0; j < total && j < 16; j++) {
        int k = 0;
        const int t = sel_tk(j, &k);
        sel_layout[j] = sel_ctrl(t, k);
        nm::ref<u8>(SEL_REC + 12u * static_cast<u32>(j) + 3u) = sel_layout[j];
    }
    if (placed + 1 < total) {
        int k0 = 0, k1 = 0;
        const int t0 = sel_tk(placed, &k0), t1 = sel_tk(placed + 1, &k1);
        const s32 next = native::chs_first_pick_of_team(placed + 1);
        nm::select_current_team_first_pick() = (t0 == t1) ? next : (next == -1 ? -2 : -1);
    }
    if (sel_scr >= 0 && scr != sel_scr) {
        dbg_sel_slides++;
        if (dbg_sel_first_slide == 0xFFu) dbg_sel_first_slide = static_cast<u32>(placed);
    }
    sel_scr = scr;
}

// When all picks are placed: saves them, draws random men for unpicked teams, and rewrites
// the pick table in the order the game expects (two per team, then each team's extras).
static void sel_to_game_order() {
    constexpr u32 SEL_REC = nm::addr::select_picks;
    if (!sel_live() || sel_on != 1) return;
    const int n = eff_size(), total = sel_teams() * n, placed = nm::picks_placed();
    if (placed < total) return;
    u8 man[2][8][12]{};
    for (int j = 0; j < total && j < 16; j++) {
        for (u32 b = 0u; b < 12u; b++) sel_saved[j][b] = nm::ref<u8>(SEL_REC + 12u * static_cast<u32>(j) + b);
        int k = 0;
        const int t = sel_tk(j, &k);
        for (u32 b = 0u; b < 12u; b++) man[t][k][b] = sel_saved[j][b];
    }
    u16 not_these[16]{}; int nn = 0;
    for (int j = 0; j < total && nn < 16; j++) {
        const u16 id = nm::ref<u16>(SEL_REC + 12u * static_cast<u32>(j));
        if (id && id < 0x1000u) not_these[nn++] = id;
    }
    dbg_sel_drawn = 0u;
    for (int t = 0; t < 2; t++) {
        if ((sel_mask() >> t) & 1) continue;
        u16 ids[8]{}; u8 looks[8]{};
        const int got = call_draw_lumberjacks(ids, looks, n, not_these, nn);
        for (int k = 0; k < n; k++) {
            for (u32 b = 0u; b < 12u; b++) man[t][k][b] = 0u;
            const u16 id = k < got ? ids[k] : 0xFFFFu;
            man[t][k][0] = static_cast<u8>(id >> 8);
            man[t][k][1] = static_cast<u8>(id);
            man[t][k][2] = k < got ? looks[k] : 0u;
            man[t][k][3] = sel_ctrl(t, k);
            if (k < got && nn < 16) not_these[nn++] = id;
        }
        dbg_sel_drawn += static_cast<u32>(got);
    }
    for (int t = 0; t < 2; t++) for (int k = 0; k < n; k++) {
        const u32 at = SEL_REC + 12u * static_cast<u32>(game_index(t, k));
        for (u32 b = 0u; b < 12u; b++) nm::ref<u8>(at + b) = man[t][k][b];
    }
    sel_on = 2; dbg_sel_moved++;
    removal_s("teams: the picks in the game's order: team 1");
    for (int k = 0; k < n; k++) { removal_s(" "); removal_num(nm::ref<u16>(SEL_REC + 12u * static_cast<u32>(game_index(0, k)))); }
    removal_s("; team 2"); for (int k = 0; k < n; k++) { removal_s(" "); removal_num(nm::ref<u16>(SEL_REC + 12u * static_cast<u32>(game_index(1, k)))); }
    removal_s("; drawn "); removal_num(static_cast<s32>(dbg_sel_drawn)); removal_say();
}

constexpr u32 SV_RULE_ROWS   = nm::addr::rules_page_choices;
constexpr u32 SV_RULES_WORDS = 0x6E28u;
constexpr u32 SV_ROM_PRESETS = nm::addr::rules_presets;
constexpr u8  SV_COUNT_OUT_20 = 1u;

// Address of rules word `slot` inside the save image (0 if no image).
static u32 sv_word_at(int slot) {
    const u32 img = P<void>(nm::save_image()).a;
    return GAME_PTR(img) ? img + SV_RULES_WORDS + 4u * static_cast<u32>(slot) : 0u;
}

// Before the game loads a tag rules preset while Survivor Series is armed: temporarily
// swaps the Survivor Series' own rules word into that save slot.
static void survivor_rules_load_pre_impl(s32 e, u32 dst) {
    sv_load_swap = 0;
    if (!g_sh_ready || static_cast<int>(sv_armed) != 1 || e < 0x4B || e >= 0x4B + 14 || (dst | nm::consts::Memory::kRdramBase) != SV_RULE_ROWS) return;
    const u32 at = sv_word_at(e - 0x4B);
    if (!at) return;
    sv_rules_slot = e - 0x4B; sv_slot_saved = nm::ref<u32>(at); sv_load_swap = 1;
    if (!sv_tag_seen) { sv_tag_seen = 1; sv_tag_first = sv_slot_saved; }
    if (sv_rules_set) nm::ref<u32>(at) = static_cast<u32>(sv_rules_word);
}

// After the load: restores the tag slot; with no Survivor rules saved yet, fills the rows
// from the ROM preset with a 20 count-out.
static void survivor_rules_load_post_impl() {
    if (!sv_load_swap || !g_sh_ready) return;
    sv_load_swap = 0;
    const u32 at = sv_word_at(sv_rules_slot);
    if (at) nm::ref<u32>(at) = sv_slot_saved;
    if (!sv_rules_set) {
        for (u32 i = 1u; i < 12u; i++) nm::ref<u8>(SV_RULE_ROWS + i) = static_cast<u8>(nm::ref<u8>(SV_ROM_PRESETS + 12u * static_cast<u32>(sv_rules_slot) + i));
        nm::ref<u8>(SV_RULE_ROWS + 2u) = SV_COUNT_OUT_20;
        dbg_sv_rules = static_cast<u32>(dbg_sv_rules) + (1u << 16);
        sv_q_defaults++;
    } else {
        dbg_sv_rules = static_cast<u32>(dbg_sv_rules) + 1u;
        sv_q_loads++;
    }
    dbg_sv_rules = (static_cast<u32>(dbg_sv_rules) & 0x00FFFFFFu) | (static_cast<u32>(static_cast<u8>(nm::ref<u8>(SV_RULE_ROWS + 2u))) << 24);
    removal_s("teams: the Survivor Series' RULES loaded ("); removal_s(sv_rules_set ? "its own" : "the tag preset, the 20 count");
    removal_s("): COUNT OUT row "); removal_num(nm::ref<u8>(SV_RULE_ROWS + 2u)); removal_s(", slot "); removal_num(sv_rules_slot); removal_say();
}

// Before rules are stored: snapshots all 14 rules words.
static void survivor_rules_apply_pre_impl(s32 apply) {
    sv_apply_swap = 0;
    if (!g_sh_ready || static_cast<int>(sv_armed) != 1 || !apply || sv_rules_slot < 0 || !sv_word_at(0)) return;
    for (int k = 0; k < 14; k++) sv_apply_words[k] = nm::ref<u32>(sv_word_at(k));
    sv_apply_swap = 1;
}

// After rules are stored: takes the changed word as the Survivor Series' own rules, puts
// every save slot back, saves the word to the mod config, and verifies the tag slot.
static void survivor_rules_apply_post_impl(bool probe_tag_slot) {
    if (!sv_apply_swap || !g_sh_ready) return;
    sv_apply_swap = 0;
    if (!sv_word_at(0)) return;
    int k = sv_rules_slot;
    for (int j = 0; j < 14; j++) if (static_cast<u32>(nm::ref<u32>(sv_word_at(j))) != sv_apply_words[j]) k = j;
    const u32 at = sv_word_at(k);
    const u32 w = nm::ref<u32>(at);
    sv_rules_word = w; sv_rules_set = 1;
    for (int j = 0; j < 14; j++) nm::ref<u32>(sv_word_at(j)) = sv_apply_words[j];
    plat_config_set_native("survivor_rules_lo", w & 0xFFFFu);
    plat_config_set_native("survivor_rules_hi", w >> 16);
    plat_config_set_native("survivor_rules_set", 1u);
    dbg_sv_rules = ((static_cast<u32>(dbg_sv_rules) + (1u << 8)) & 0x00FFFFFFu) | (static_cast<u32>(static_cast<u8>(nm::ref<u8>(SV_RULE_ROWS + 2u))) << 24);
    removal_s("teams: the Survivor Series' RULES kept (its own word; the tag slot untouched): COUNT OUT row ");
    removal_num(nm::ref<u8>(SV_RULE_ROWS + 2u)); removal_say();
    sv_q_stores++;
    sv_q_tag_ok = (static_cast<u32>(nm::ref<u32>(sv_word_at(sv_rules_slot))) == sv_tag_first) ? 1u : 0u;
    if (probe_tag_slot && is_mod_ptr(g_sh.scratch_addr)) {
        const u32 rows_dst = g_sh.scratch_addr;
        native::nm_load_rules_preset(0x4B + sv_rules_slot, static_cast<s32>(rows_dst));
        sv_q_tag_co = nm::ref<u8>(rows_dst + 2u);
    }
    removal_s("teams: the tag slot after the Survivor Series' store: "); removal_s(sv_q_tag_ok ? "as it was" : "CHANGED");
    removal_s(", its COUNT OUT row "); removal_num(static_cast<s32>(sv_q_tag_co)); removal_say();
}

// Before the match is finalised: reorders picks for the game and hides rule row 10's value
// 5 from the game for the duration.
static void survivor_finalize_pre_impl() {
    sel_to_game_order();
    sv_rule10 = -1;
    const int mode = g_sh_ready ? static_cast<int>(sv_armed) : 0;
    const bool need_tag_rules = (mode == 1) || (mode == 2 && eff_size() >= 3);
    if (!need_tag_rules || static_cast<u8>(nm::ref<u8>(SV_RULE_ROWS + 10u)) != 5u) return;
    sv_rule10 = static_cast<u8>(nm::ref<u8>(SV_RULE_ROWS + 10u));
    nm::ref<u8>(SV_RULE_ROWS + 10u) = 0u;
}

// Restores rule row 10 after finalisation.
static void survivor_finalize_post_impl() {
    if (sv_rule10 >= 0) nm::ref<u8>(SV_RULE_ROWS + 10u) = static_cast<u8>(sv_rule10);
    sv_rule10 = -1;
}

// Called when match records are set up: for an armed Survivor Series on a plain tag match,
// gathers each team's extra men (picked or drawn at random, reusing the previous draw when
// nothing changed) and arms the team match. Returns 1 if armed.
static int teams_on_records_impl() {
    if (!g_sh_ready) return 0;
    sv_result_shared = 0; sv_sole_shared = 0;
    const int mode = static_cast<int>(sv_armed);
    if (!mode) return 0;
    const int elim = (mode == 1) ? 1 : 0;
    const u32 f = static_cast<u32>(static_cast<s32>(nm::match_flags()));
    if (!(f & nm::consts::MatchFlags::kTeamLow) || (f & 0x134000u)) return 0;
    u16 four[4]{};
    const auto slot_wrestlers = nm::ptr<s32>(nm::addr::match_slot_superstars);
    for (int k = 0; k < 4; k++) {
        const s32 id = slot_wrestlers[k];
        if (id <= 0) return 0;
        four[k] = static_cast<u16>(id);
    }
    int n = eff_size();
    if (!elim && n <= 2) return 0;
    int want = 2 * (n - 2), mask = eff_pick();
    if (sel_on == 2) mask = 3 | 4;
    int same = (sv_drawn && sv_n == want && sv_drawn_mask == mask && sel_on != 2) ? 1 : 0;
    for (int k = 0; k < 4 && same; k++) same = (sv_pair[k] == four[k]) ? 1 : 0;
    // New draw needed: picked men from the select table, random men for the other teams.
    if (!same) {
        const int e = n - 2;
        int at = 4, got[2] = { 0, 0 };
        u16 ids[2][8]{}; u8 looks[2][8]{};
        if (e > 0) for (int t = 0; t < 2; t++) if ((mask >> t) & 1) { got[t] = picked_lumberjacks_native(ids[t], looks[t], at, e); at += e; }
        for (int t = 0; t < 2 && e > 0; t++) {
            if ((mask >> t) & 1) continue;
            u16 not_these[16]{}; int nn = 0;
            for (int k = 0; k < 4; k++) not_these[nn++] = four[k];
            for (int u = 0; u < 2; u++) for (int i = 0; i < got[u] && nn < 16; i++) not_these[nn++] = ids[u][i];
            got[t] = call_draw_lumberjacks(ids[t], looks[t], e, not_these, nn);
        }
        sv_n = 0;
        const int each = got[0] < got[1] ? got[0] : got[1];
        for (int t = 0; t < 2; t++) for (int i = 0; i < each; i++) { sv_ids[sv_n] = ids[t][i]; sv_looks[sv_n] = looks[t][i]; sv_n++; }
        for (int k = 0; k < 4; k++) sv_pair[k] = four[k];
        sv_drawn = 1; sv_drawn_mask = mask;
        int bad = 0; for (int i = 0; i < sv_n; i++) bad += (native::roster_not_drawn(sv_ids[i]) != 0) ? 1 : 0;
        removal_s(elim ? "teams: a Survivor Series from the menus: " : "teams: a Tag Team match from the menus: ");
        removal_num(n); removal_s(" a side; team 1's men past two ");
        removal_s((mask & 1) ? "picked " : "drawn "); removal_num(got[0]); removal_s(", team 2's ");
        removal_s((mask & 2) ? "picked " : "drawn "); removal_num(got[1]); removal_s(" of "); removal_num(e > 0 ? e : 0);
        removal_s(" each; not wrestlers among the drawn "); removal_num(bad); removal_say();
        if (sv_n < want) { n = 2 + sv_n / 2; want = 2 * (n - 2); }
    }
    teams_arm_host(n, elim, sv_ids, sv_looks);
    return 1;
}

// Pending team size (0 if none armed).
static int teams_armed_impl() { return g_sh_ready ? static_cast<int>(tm_pending_n) : 0; }
// Whether a team match is live.
static int teams_live_impl() { return g_sh_ready ? static_cast<int>(tm.live) : 0; }
// Whether an elimination team match is live and undecided.
static int teams_elim_live_impl() { return (g_sh_ready && tm.live && tm.elim && !tm.over) ? 1 : 0; }
// Whether team QA output is on.
static int teams_qa_on_impl() { return g_sh_ready ? static_cast<int>(static_cast<u32>(tm.q_qa)) : 0; }

constexpr int SVP_X0  = 330;
constexpr int SVP_X1  = 478;
constexpr int SVP_A0  = 8;
constexpr int SVP_VS0 = 99;
constexpr int SVP_VS1 = 115;
constexpr int SVP_B1  = 200;

// Picks the row count (1-4) that gives the widest portrait frames for `n` boxes in height `h`.
static int sv_box_rows(int n, int h) {
    int best = 1, bw = 0;
    for (int r = 1; r <= 4 && r <= n; r++) {
        const int cols = (n + r - 1) / r, cw = (SVP_X1 - SVP_X0) / cols, ch = h / r;
        int fw = cw - 4;
        if (fw > (ch - 14) * 3 / 2) fw = (ch - 14) * 3 / 2;
        if (fw > bw) { bw = fw; best = r; }
    }
    return best;
}

// Computes the frame, photo, marker and idle rectangles of box `i` (man `k` of `team`) on
// the versus panel and writes them to the shared rectangle tables.
static void sv_box_rect(int team, int k, int n, int i) {
    const int y0b = team == 0 ? SVP_A0 : SVP_VS1 + 3, y1b = team == 0 ? SVP_VS0 - 3 : SVP_B1, h = y1b - y0b;
    const int rows = sv_box_rows(n, h), cols = (n + rows - 1) / rows;
    const int r = k / cols, c = k % cols;
    const int in_row = r < rows - 1 ? cols : n - cols * (rows - 1);
    const int cw = (SVP_X1 - SVP_X0) / cols, ch = h / rows;
    int fw = cw - 4;
    if (fw > (ch - 14) * 3 / 2) fw = (ch - 14) * 3 / 2;
    const int fh = fw * 2 / 3;
    const int cx = SVP_X0 + (SVP_X1 - SVP_X0 - in_row * cw) / 2 + c * cw + cw / 2;
    const int cy0 = y0b + r * ch + (ch - fh - 12) / 2;
    const int fl = cx - fw / 2, fr = fl + fw;
    const int ft = team == 0 ? cy0 + 12 : cy0, fb = ft + fh;
    const u32 off = 16u * static_cast<u32>(i);
    nm::ref<s32>(g_sh.sv_box_frame_addr + off + 0u)  = fl;
    nm::ref<s32>(g_sh.sv_box_frame_addr + off + 4u)  = ft;
    nm::ref<s32>(g_sh.sv_box_frame_addr + off + 8u)  = fr;
    nm::ref<s32>(g_sh.sv_box_frame_addr + off + 12u) = fb;
    const int ix = fw * 7 / 75, iy = fh * 5 / 50;
    nm::ref<s32>(g_sh.sv_box_photo_addr + off + 0u)  = fl + ix;
    nm::ref<s32>(g_sh.sv_box_photo_addr + off + 4u)  = ft + iy;
    nm::ref<s32>(g_sh.sv_box_photo_addr + off + 8u)  = fr - ix;
    nm::ref<s32>(g_sh.sv_box_photo_addr + off + 12u) = fb - iy;
    const int mx = fw / 5;
    nm::ref<s32>(g_sh.sv_box_mark_addr + off + 0u)  = fl + mx;
    nm::ref<s32>(g_sh.sv_box_mark_addr + off + 8u)  = fr - mx;
    if (team == 0) {
        nm::ref<s32>(g_sh.sv_box_mark_addr + off + 4u)  = ft - 12;
        nm::ref<s32>(g_sh.sv_box_mark_addr + off + 12u) = ft + 4;
    } else {
        nm::ref<s32>(g_sh.sv_box_mark_addr + off + 4u)  = fb - 2;
        nm::ref<s32>(g_sh.sv_box_mark_addr + off + 12u) = fb + 14;
    }
    nm::ref<s32>(g_sh.sv_box_idle_addr + off + 0u)  = fl + fw / 5;
    nm::ref<s32>(g_sh.sv_box_idle_addr + off + 8u)  = fr - fw / 5;
    nm::ref<s32>(g_sh.sv_box_idle_addr + off + 4u)  = ft + fh * 17 / 50;
    nm::ref<s32>(g_sh.sv_box_idle_addr + off + 12u) = ft + fh * 33 / 50;
}

// Rewrites the versus panel's arguments for Survivor Series: lays out a box for every man
// of both teams, blanks picks not yet made, draws the VS picture and points the panel at
// our rectangle tables.
static void sv_panel_args_host_impl(u32 args[8]) {
    constexpr u32 SEL_PICKS    = nm::addr::select_picks;
    constexpr u32 SEL_VS_RECTS = nm::addr::vs_screen_rect_table;
    if (!g_sh_ready) return;
    const s32 kind = static_cast<s32>(args[2]), count = static_cast<s32>(args[3]);
    const int n = eff_size();
    dbg_sv_panel_calls = static_cast<u32>(dbg_sv_panel_calls) + 1u;
    dbg_sv_panel_last = static_cast<u32>(kind & 0xF) | (static_cast<u32>(count & 0xF) << 4) |
                        (static_cast<u32>(static_cast<int>(sv_armed) & 1) << 8) | (static_cast<u32>(n & 0xF) << 12);
    const int mask = eff_pick(), e = n - 2;
    int i = 0;
    if (!sv_armed || kind != 1 || count != 4 || (n <= 2 && !mask)) return;
    int wanted = 4 + e * ((mask & 1) + ((mask >> 1) & 1));
    if (sel_live() && sel_on != 2) {
        wanted = sel_teams() * n;
        for (int j = 0; j < 2 * n; j++) { int k = 0; const int t = sel_tk(j, &k); sv_box_rect(t, k, n, i++); }
    } else {
        for (int k = 0; k < 2; k++) sv_box_rect(0, k, n, i++);
        for (int k = 0; k < 2; k++) sv_box_rect(1, k, n, i++);
        for (int t = 0; t < 2; t++) if ((mask >> t) & 1) for (int k = 2; k < n; k++) sv_box_rect(t, k, n, i++);
        for (int t = 0; t < 2; t++) if (!((mask >> t) & 1)) for (int k = 2; k < n; k++) sv_box_rect(t, k, n, i++);
        if (sel_on == 2) wanted = 2 * n;
    }
    int placed = nm::picks_placed();
    if (sel_on == 2) placed = i;
    for (int j = placed > 4 ? placed : 4; j < i && j < 16; j++) nm::ref<u16>(SEL_PICKS + 12u * static_cast<u32>(j)) = 0xFFFFu;
    for (int j = wanted; j < i && j < 16; j++) nm::ref<u8>(SEL_PICKS + 12u * static_cast<u32>(j) + 3u) = 0u;
    {
        const s32 w = static_cast<s32>(nm::ref<s32>(SEL_VS_RECTS + 0x18u)) - static_cast<s32>(nm::ref<s32>(SEL_VS_RECTS + 0x10u));
        const s32 cx = (SVP_X0 + SVP_X1) / 2;
        native::gea_draw_screen_picture(P<P<s32>>(args[0]),
                                        0x459E, cx - w / 2, SVP_VS0, cx - w / 2 + w, SVP_VS1, 0xFFu);
    }
    args[2] = static_cast<u32>(-1);
    args[3] = static_cast<u32>(i);
    args[4] = g_sh.sv_box_frame_addr;
    args[5] = g_sh.sv_box_photo_addr;
    args[6] = g_sh.sv_box_mark_addr;
    args[7] = g_sh.sv_box_idle_addr;
    dbg_sv_boxes = static_cast<u32>(i) | (((static_cast<u32>(dbg_sv_boxes) >> 8) + 1u) << 8);
}

static void sv_panel_args_impl(u32 area) {
    u32 args[8];
    for (u32 k = 0; k < 8u; ++k) {
        args[k] = nm::ref<u32>(area + k * 4u);
    }
    sv_panel_args_host_impl(args);
    for (u32 k = 0; k < 8u; ++k) {
        nm::ref<u32>(area + k * 4u) = args[k];
    }
}

// Full teams_qa_more (runtime + select/rules telemetry words).
// Packs the remaining QA words: take-over, targeting, camera, rules, count-out, select
// order, HUD, score and dodge counters.
static void teams_qa_more_full(u32 q) {
    static u32 prev_steps = 0xFFFFFFFFu;
    static u32 sel_check = 0u;
    const u32 cur_steps = tm.steps;
    if (cur_steps < prev_steps) {
        dbg_hud_max = dbg_hud_missing = 0u;
        sel_check = 0u;
    }
    prev_steps = cur_steps;
    const u32 dbg_pm_calls = is_mod_ptr(g_sh.dbg_pm_calls_addr) ? static_cast<u32>(nm::ref<u32>(g_sh.dbg_pm_calls_addr)) : 0u;
    nm::ref<u32>(q + 0x00) = (static_cast<u32>(tm.q_takeovers) & 0xFFu) | (static_cast<u32>(static_cast<u8>(tm.q_player_slot)) << 8) | (tm.q_player_first & 0xFFu) << 16 | (static_cast<u32>(tm.q_player_team) << 24);
    nm::ref<u32>(q + 0x04) = (static_cast<u32>(tm.q_player_acts) & 0xFFFFu) | ((static_cast<u32>(tm.q_player_steps) / T_SECOND) & 0xFFFFu) << 16;
    nm::ref<u32>(q + 0x08) = (r6_tt_h & 0xFFFFu) | (r6_tt_c & 0xFFFFu) << 16;
    nm::ref<u32>(q + 0x0C) = (r6_cr & 0xFFFFu) | (r6_tmask & 0xFFu) << 16 | (r6_cr_bad & 0xFu) << 24;
    nm::ref<u32>(q + 0x10) = (r6_cam_ok & 0xFFFFu) | (r6_cam_far & 0xFFFFu) << 16;
    nm::ref<u32>(q + 0x1C) = (static_cast<u32>(dbg_rt_calls) & 0xFFFFu) | (dbg_pm_calls & 0xFFFFu) << 16;
    nm::ref<u32>(q + 0x20) = (static_cast<u32>(dbg_tl_calls) & 0xFFFFu) | (static_cast<u32>(dbg_tl_dropped) & 0xFFFFu) << 16;
    nm::ref<u32>(q + 0x24) = (sv_q_loads & 0xFu) | ((sv_q_defaults & 0xFu) << 4) | ((sv_q_stores & 0xFu) << 8) |
                             ((sv_q_tag_ok & 1u) << 12) | ((sv_q_tag_co & 0xFu) << 16) |
                             ((static_cast<u32>(static_cast<u8>(nm::ref<u8>(SV_RULE_ROWS + 2u))) & 0xFu) << 20) |
                             (((static_cast<u32>(dbg_sv_rules_qa) >> 24) & 1u) << 24);
    nm::ref<u32>(q + 0x28) = (tm.q_countouts & 0xFFu) | (tm.q_co_shown & 0xFFu) << 8 | (nm::match_scene_bits() & 1u) << 16 | (static_cast<u8>(static_cast<s8>(nm::count_out_kind())) & 0xFu) << 20 |
                             ((tm.q_co_floor_min / T_SECOND) & 0xFFu) << 24;
    nm::ref<u32>(q + 0x2C) = ((tm.q_floor_max / T_SECOND) & 0xFFFFu) | ((tm.q_floor_steps / T_SECOND) & 0xFFFFu) << 16;
    nm::ref<u32>(q + 0x30) = (dbg_sel_moved & 0xFu) | (static_cast<u32>(sel_on & 3) << 4) | (static_cast<u32>(sel_mask() & 3) << 6) |
                             (static_cast<u32>(sel_total & 0xFF) << 8) | ((dbg_sel_drawn & 0xFFu) << 16) | ((dbg_sel_restored & 0xFFu) << 24);
    nm::ref<u32>(q + 0x34) = (dbg_sel_slides & 0xFFu) | ((dbg_sel_first_slide & 0xFFu) << 8) | (static_cast<u32>(sel_orig[0] & 0xFu) << 16) |
                             (static_cast<u32>(sel_orig[1] & 0xFu) << 20) | (static_cast<u32>(sel_orig[2] & 0xFu) << 24) |
                             (static_cast<u32>(sel_orig[3] & 0xFu) << 28);
    if (!(sel_check >> 24) && cur_steps > T_SECOND && dbg_sel_moved) {
        int a = 0, b = 0, cross = 0;
        const int slots = tm.slots;
        for (int s = 0; s < slots; s++) {
            if (static_cast<u8>(tm.team[s]) == 0xFFu || !present(s)) continue;
            const u16 id = static_cast<u16>(static_cast<s16>(wrestler(s).superstar_s()) & 0x0FFF);
            for (int j = 0; j < sel_total && j < 16; j++) {
                int k = 0;
                const int t = sel_tk(j, &k);
                const u16 pid = static_cast<u16>((static_cast<u16>(sel_saved[j][0]) << 8 | sel_saved[j][1]) & 0x0FFFu);
                if (pid != id) continue;
                if (t == static_cast<int>(static_cast<u8>(tm.team[s]))) { if (t == 0) a++; else b++; } else if (t == 0) cross++;
            }
        }
        sel_check = static_cast<u32>(a) | (static_cast<u32>(b) << 8) | (static_cast<u32>(cross) << 16) | (1u << 24);
    }
    nm::ref<u32>(q + 0x38) = sel_check;
    nm::ref<u32>(q + 0x3C) = (dbg_hud_shown & 0xFu) | (dbg_hud_max & 0xFu) << 4 | (dbg_hud_panels & 0xFFu) << 8 | (dbg_hud_missing & 0xFFu) << 16 |
                             (dbg_hud_moves & 0xFFu) << 24;
    nm::ref<u32>(q + 0x40) = score_qa();
    nm::ref<u32>(q + 0x44) = ((dbg_dodge_added + dbg_dodge_watch) & 0xFFFu) | (dbg_dodge_runners & 0xFFFu) << 12 | (dbg_dodge_hook ? 1u : 0u) << 24 |
                             (dbg_dodge_late ? 1u : 0u) << 25 | (dbg_dodge_game > 63u ? 63u : dbg_dodge_game) << 26;
    if (qa_tag_reach) nm::ref<u32>(q + 0x44) = qa_tag_reach_word();
}

// ---- Mod-callable exports ----

// Export called once at startup: copies the shared guest addresses into g_sh.
void tm_rt_bind_impl(const u32* table) {
    g_sh.live_addr               = table[0];
    g_sh.per_side_addr           = table[1];
    g_sh.slots_addr              = table[2];
    g_sh.team_arr_addr           = table[3];
    g_sh.dbg_rb_calls_addr       = table[4];
    g_sh.dbg_rb_spared_addr      = table[5];
    g_sh.dbg_ho_steps_addr       = table[6];
    g_sh.dbg_ho_kept_addr        = table[7];
    g_sh.elim_addr               = table[8];
    g_sh.over_addr               = table[9];
    g_sh.winner_addr             = table[10];
    g_sh.co_final_addr           = table[11];
    g_sh.last_out_addr           = table[12];
    g_sh.legal_addr              = table[13];
    g_sh.left_addr               = table[14];
    g_sh.state_addr              = table[15];
    g_sh.since_addr              = table[16];
    g_sh.exit_addr               = table[17];
    g_sh.leg_addr                = table[18];
    g_sh.exit_t_addr             = table[19];
    g_sh.steps_addr              = table[20];
    g_sh.q_elims_addr            = table[21];
    g_sh.q_elim_mask_addr        = table[22];
    g_sh.q_next_legal_addr       = table[23];
    g_sh.q_legal_seen_addr       = table[24];
    g_sh.q_picks_addr            = table[25];
    g_sh.q_takeovers_addr        = table[26];
    g_sh.q_player_slot_addr      = table[27];
    g_sh.q_player_acts_addr      = table[28];
    g_sh.q_player_steps_addr     = table[29];
    g_sh.sv_sole_addr            = table[30];
    g_sh.sv_result_addr          = table[31];
    g_sh.dbg_rt_calls_addr       = table[32];
    g_sh.dbg_tl_calls_addr       = table[33];
    g_sh.dbg_tl_dropped_addr     = table[34];
    g_sh.q_qa_addr               = table[35];
    g_sh.pending_n_addr          = table[36];
    g_sh.pending_elim_addr       = table[37];
    g_sh.teams_trace_addr        = table[38];
    g_sh.qa_sv_p1_addr           = table[39];
    g_sh.qa_tag_reach_addr       = table[40];
    g_sh.qa_apron_addr           = table[41];
    g_sh.dbg_taunt_kept_addr     = table[42];
    g_sh.dbg_taunt_dropped_addr  = table[43];
    g_sh.qa_sv_taunt_stock_addr  = table[44];
    g_sh.scratch_addr            = table[45];
    g_sh.sv_size_addr            = table[46];
    g_sh.sv_pick_addr            = table[47];
    g_sh.sv_pick_b_addr          = table[48];
    g_sh.sv_armed_addr           = table[49];
    g_sh.sv_rules_word_addr      = table[50];
    g_sh.sv_rules_set_addr       = table[51];
    g_sh.dbg_sv_rules_addr       = table[52];
    g_sh.dbg_sv_rules_qa_addr    = table[53];
    g_sh.dbg_sv_boxes_addr       = table[54];
    g_sh.dbg_sv_panel_calls_addr = table[55];
    g_sh.dbg_sv_panel_last_addr  = table[56];
    g_sh.sv_box_frame_addr       = table[57];
    g_sh.sv_box_photo_addr       = table[58];
    g_sh.sv_box_mark_addr        = table[59];
    g_sh.sv_box_idle_addr        = table[60];
    g_sh.fn_draw_lumberjacks     = table[61];
    g_sh.dbg_pm_calls_addr       = table[62];
    g_sh_ready = true;
}

// Export: arms a team match from guest id/look lists; returns the slot count.
void exp_tm_arm(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    const s32 r = teams_arm_rdram(_arg<0, s32>(rdram, ctx), _arg<1, s32>(rdram, ctx), _arg<2, u32>(rdram, ctx), _arg<3, u32>(rdram, ctx));
    _return<s32>(ctx, r);
}
// Export shim for teams_disarm_impl.
void exp_tm_disarm(uint8_t* rdram, recomp_context*) { lift_set_rdram(rdram); teams_disarm_impl(); }
// Export shim for survivor_arm_impl.
void exp_tm_sv_arm(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); survivor_arm_impl(_arg<0, s32>(rdram, ctx)); }
// Export shim for survivor_menu_set_impl.
void exp_tm_sv_menu_set(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); survivor_menu_set_impl(_arg<0, s32>(rdram, ctx), _arg<1, s32>(rdram, ctx)); }
// Export shim for survivor_armed_impl.
void exp_tm_sv_armed(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); _return<s32>(ctx, survivor_armed_impl()); }
// Export shim for survivor_size_impl.
void exp_tm_sv_size(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); _return<s32>(ctx, survivor_size_impl()); }
// Export shim for survivor_select_picks_impl.
void exp_tm_sv_select_picks(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); _return<s32>(ctx, survivor_select_picks_impl()); }
// Export shim for survivor_select_step_impl.
void exp_tm_sv_select_step(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    survivor_select_step_impl(_arg<0, s32>(rdram, ctx), _arg<1, s32>(rdram, ctx));
}
// Export shim for survivor_rules_load_pre_impl.
void exp_tm_sv_rules_load_pre(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    survivor_rules_load_pre_impl(_arg<0, s32>(rdram, ctx), _arg<1, u32>(rdram, ctx));
}
// Export shim for survivor_rules_load_post_impl.
void exp_tm_sv_rules_load_post(uint8_t* rdram, recomp_context*) { lift_set_rdram(rdram); survivor_rules_load_post_impl(); }
// Export shim for survivor_rules_apply_pre_impl.
void exp_tm_sv_rules_apply_pre(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); survivor_rules_apply_pre_impl(_arg<0, s32>(rdram, ctx)); }
// Export shim for survivor_rules_apply_post_impl.
void exp_tm_sv_rules_apply_post(uint8_t* rdram, recomp_context*) {
    lift_set_rdram(rdram);
    survivor_rules_apply_post_impl(true);
}
// Export shim for survivor_finalize_pre_impl.
void exp_tm_sv_finalize_pre(uint8_t* rdram, recomp_context*) {
    lift_set_rdram(rdram);
    survivor_finalize_pre_impl();
}
// Export shim for survivor_finalize_post_impl.
void exp_tm_sv_finalize_post(uint8_t* rdram, recomp_context*) { lift_set_rdram(rdram); survivor_finalize_post_impl(); }
// Export shim for teams_on_records_impl.
void exp_tm_on_records(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    const s32 r = teams_on_records_impl();
    _return<s32>(ctx, r);
}
// Export shim for teams_armed_impl.
void exp_tm_armed(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); _return<s32>(ctx, teams_armed_impl()); }
// Export shim for teams_live_impl.
void exp_tm_live(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); _return<s32>(ctx, teams_live_impl()); }
// Export shim for teams_elim_live_impl.
void exp_tm_elim_live(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); _return<s32>(ctx, teams_elim_live_impl()); }
// Export shim for teams_qa_on_impl.
void exp_tm_qa_on(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); _return<s32>(ctx, teams_qa_on_impl()); }
// Export shim for sv_panel_args_impl.
void exp_tm_sv_panel_args(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    sv_panel_args_impl(_arg<0, u32>(rdram, ctx));
}

// Export shim for teams_zone_reset.
void exp_tm_zone_reset(uint8_t* rdram, recomp_context*) { lift_set_rdram(rdram); teams_zone_reset(); }
// Export shim for teams_setup.
void exp_tm_setup(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); teams_setup(_arg<0, s32>(rdram, ctx)); }
// Export shim for teams_area_change.
void exp_tm_area_change(uint8_t* rdram, recomp_context*) { lift_set_rdram(rdram); teams_area_change(); }
// Export shim for teams_co_call.
void exp_tm_co_call(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); const s32 r = teams_co_call(); _return<s32>(ctx, r); }
// Export shim for native_teams_on_elim.
void exp_tm_on_elim(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); const s32 r = native_teams_on_elim(_arg<0, s32>(rdram, ctx)); _return<s32>(ctx, r); }
// Export shim for teams_cpu.
void exp_tm_cpu(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); teams_cpu(_arg<0, s32>(rdram, ctx)); }
// Export shim for teams_cpu_pre.
void exp_tm_cpu_pre(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); teams_cpu_pre(_arg<0, s32>(rdram, ctx)); }
// Export shim for teams_step.
void exp_tm_step(uint8_t* rdram, recomp_context*) { lift_set_rdram(rdram); teams_step(); }
// Export shim for teams_after.
void exp_tm_after(uint8_t* rdram, recomp_context*) { lift_set_rdram(rdram); teams_after(); }
// Export shim for teams_hud.
void exp_tm_hud(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); const s32 r = teams_hud(); _return<s32>(ctx, r); }
// Export shim for teams_qa.
void exp_tm_qa(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); teams_qa(_arg<0, u32>(rdram, ctx)); }
// Export shim for teams_qa_more_full.
void exp_tm_qa_more(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); teams_qa_more_full(_arg<0, u32>(rdram, ctx)); }
// Export shim for teams_qa_pad.
void exp_tm_qa_pad(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); teams_qa_pad(_arg<0, u32>(rdram, ctx)); }
// Export shim for teams_dodge.
void exp_tm_dodge(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); teams_dodge(_arg<0, s32>(rdram, ctx), _arg<1, s32>(rdram, ctx)); }
// Export shim for teams_dodge_watch.
void exp_tm_dodge_watch(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); teams_dodge_watch(_arg<0, s32>(rdram, ctx)); }
// Export shim for apron_audit_cpu.
void exp_tm_aa_cpu(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); apron_audit_cpu(_arg<0, s32>(rdram, ctx)); }
// Export shim for apron_audit_step.
void exp_tm_aa_step(uint8_t* rdram, recomp_context*) { lift_set_rdram(rdram); apron_audit_step(); }
// Export shim for apron_audit_qa.
void exp_tm_aa_qa(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); apron_audit_qa(_arg<0, u32>(rdram, ctx)); }
// Export shim for apron_audit_pad.
void exp_tm_aa_pad(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); apron_audit_pad(_arg<0, u32>(rdram, ctx), _arg<1, s32>(rdram, ctx)); }
// Export shim for teams_taunt_note.
void exp_tm_taunt_note(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); teams_taunt_note(_arg<0, s32>(rdram, ctx)); }
// Export shim for teams_taunt_measure.
void exp_tm_taunt_measure(uint8_t* rdram, recomp_context*) { lift_set_rdram(rdram); teams_taunt_measure(); }

}  // namespace

namespace native {
// Direct native entry for teams_on_records_impl.
int teams_on_records_direct(void) { return teams_on_records_impl(); }
// Direct native entry for teams_armed_impl.
int teams_armed_direct() { return teams_armed_impl(); }
// Direct native entry for teams_live_impl.
int teams_live_direct() { return teams_live_impl(); }
// Direct native entry for sv_panel_args_impl.
void sv_panel_args_direct(uint32_t area) { sv_panel_args_impl(area); }
// Host-array entry for sv_panel_args_host_impl.
void sv_panel_args_host(uint32_t out_args[8]) { sv_panel_args_host_impl(out_args); }
// Direct native entry for survivor_arm_impl.
void survivor_arm_direct(int on) { survivor_arm_impl(on); }
// Direct native entry for survivor_menu_set_impl.
void survivor_menu_set_direct(int size, int pick) { survivor_menu_set_impl(size, pick); }
// Direct native entry for survivor_armed_impl.
int survivor_armed_direct() { return survivor_armed_impl(); }
// Direct native entry for survivor_select_picks_impl.
int survivor_select_picks_direct() { return survivor_select_picks_impl(); }
// Direct native entry for survivor_select_step_impl.
void survivor_select_step_direct(int on_select, int32_t scr) {
    survivor_select_step_impl(on_select, scr);
}
// Direct native entry for survivor_rules_load_pre_impl.
void survivor_rules_load_pre_direct(int32_t e, uint32_t dst) { survivor_rules_load_pre_impl(e, dst); }
// Direct native entry for survivor_rules_load_post_impl.
void survivor_rules_load_post_direct() { survivor_rules_load_post_impl(); }
// Direct native entry for survivor_rules_apply_pre_impl.
void survivor_rules_apply_pre_direct(int32_t apply) { survivor_rules_apply_pre_impl(apply); }
// Direct native entry for survivor_rules_apply_post_impl.
void survivor_rules_apply_post_direct() { survivor_rules_apply_post_impl(false); }
// Direct native entry for survivor_finalize_pre_impl.
void survivor_finalize_pre_direct() { survivor_finalize_pre_impl(); }
// Direct native entry for survivor_finalize_post_impl.
void survivor_finalize_post_direct() { survivor_finalize_post_impl(); }
// Direct native entry for teams_cpu_pre.
void teams_cpu_pre_direct(int32_t s) { teams_cpu_pre(s); }
// Direct native entry for teams_dodge.
void teams_dodge_direct(int32_t s, int from_hook) { teams_dodge(s, from_hook); }
// Direct native entry for teams_dodge_watch.
void teams_dodge_watch_direct(int32_t s) { teams_dodge_watch(s); }
// Direct native entry for teams_taunt_note.
void teams_taunt_note_direct(int32_t s) { teams_taunt_note(s); }
// Direct native entry for teams_taunt_measure.
void teams_taunt_measure_direct(void) { teams_taunt_measure(); }
// Direct native entry for apron_audit_cpu.
void apron_audit_cpu_direct(int32_t s) { apron_audit_cpu(s); }
// Direct native entry for apron_audit_step.
void apron_audit_step_direct(void) { apron_audit_step(); }
// Direct native entry for teams_zone_reset.
void teams_zone_reset_direct(void) { teams_zone_reset(); }
// Direct native entry for teams_setup.
void teams_setup_direct(int slots) { teams_setup(slots); }
// Direct native entry for teams_after.
void teams_after_direct(void) { teams_after(); }
// Direct native entry for teams_area_change.
void teams_area_change_direct(void) { teams_area_change(); }
// Direct native entry for teams_step.
void teams_step_direct(void) { teams_step(); }
// Direct native entry for teams_cpu.
void teams_cpu_direct(int32_t s) { teams_cpu(s); }
// Direct native entry for teams_hud.
int teams_hud_direct(void) { return teams_hud(); }
// Direct native entry for teams_co_call.
int teams_co_call_direct(void) { return teams_co_call(); }
// Direct native entry for teams_arm_host.
int teams_arm_direct(int n, int elim, const uint16_t* ids, const uint8_t* looks) { return teams_arm_host(n, elim, ids, looks); }
// Direct native entry for teams_qa_on_impl.
int teams_qa_on_direct() { return teams_qa_on_impl(); }
// Direct native entry for teams_qa.
void teams_qa_direct(uint32_t q) { teams_qa(q); }
// Direct native entry for teams_qa_more_full.
void teams_qa_more_direct(uint32_t q) { teams_qa_more_full(q); }
// Direct native entry for teams_qa_pad.
void teams_qa_pad_direct(uint32_t pad) { teams_qa_pad(pad); }
// Direct native entry for apron_audit_pad.
void apron_audit_pad_direct(uint32_t pad, int q) { apron_audit_pad(pad, q); }
// Direct native entry for apron_audit_qa.
void apron_audit_qa_direct(uint32_t q) { apron_audit_qa(q); }
void bind_tm_rt_share(const unsigned int* ptrs) { tm_rt_bind_impl(ptrs); }

// Returns the per-side team size (3 or 4, capped at 4 for entrance scene slots) when a 3-on-3 or 4-on-4
// multi-man tag / Survivor Series match is pending/armed; returns 0 otherwise.
s32 survivor_entrance_team_count() {
    if (!g_sh_ready) return 0;
    const int n = static_cast<int>(tm_pending_n);
    if (n >= 3 && sv_n >= 2) return std::min(n, 4);
    return 0;
}

// Fetches extra team member `k` (k >= 2, i.e. 3rd or 4th member of `team` 0 or 1) for multi-person entrances.
bool survivor_entrance_member(s32 team, s32 k, s32* out_ss, s32* out_cost) {
    if (!g_sh_ready || team < 0 || team > 1 || k < 2 || k >= 4) return false;
    const int n = static_cast<int>(tm_pending_n);
    if (n <= k || sv_n <= 0) return false;
    const int each = sv_n / 2;
    const int extra_i = k - 2;
    if (extra_i >= each) return false;
    const int idx = team * each + extra_i;
    if (idx < 0 || idx >= sv_n) return false;
    if (out_ss) *out_ss = static_cast<s32>(sv_ids[idx]);
    if (out_cost) *out_cost = static_cast<s32>(sv_looks[idx]) & 3;
    return sv_ids[idx] != 0u && sv_ids[idx] != 0xFFFFu;
}
}  // namespace native

// Registers all team-runtime exports with the recomp overlay table.
void arcade_teams_rt_register_exports() {
    recomp::overlays::register_base_export("recomp_arcade_tm_arm", exp_tm_arm);
    recomp::overlays::register_base_export("recomp_arcade_tm_disarm", exp_tm_disarm);
    recomp::overlays::register_base_export("recomp_arcade_tm_sv_arm", exp_tm_sv_arm);
    recomp::overlays::register_base_export("recomp_arcade_tm_sv_menu_set", exp_tm_sv_menu_set);
    recomp::overlays::register_base_export("recomp_arcade_tm_sv_armed", exp_tm_sv_armed);
    recomp::overlays::register_base_export("recomp_arcade_tm_sv_size", exp_tm_sv_size);
    recomp::overlays::register_base_export("recomp_arcade_tm_sv_select_picks", exp_tm_sv_select_picks);
    recomp::overlays::register_base_export("recomp_arcade_tm_sv_select_step", exp_tm_sv_select_step);
    recomp::overlays::register_base_export("recomp_arcade_tm_sv_rules_load_pre", exp_tm_sv_rules_load_pre);
    recomp::overlays::register_base_export("recomp_arcade_tm_sv_rules_load_post", exp_tm_sv_rules_load_post);
    recomp::overlays::register_base_export("recomp_arcade_tm_sv_rules_apply_pre", exp_tm_sv_rules_apply_pre);
    recomp::overlays::register_base_export("recomp_arcade_tm_sv_rules_apply_post", exp_tm_sv_rules_apply_post);
    recomp::overlays::register_base_export("recomp_arcade_tm_sv_finalize_pre", exp_tm_sv_finalize_pre);
    recomp::overlays::register_base_export("recomp_arcade_tm_sv_finalize_post", exp_tm_sv_finalize_post);
    recomp::overlays::register_base_export("recomp_arcade_tm_on_records", exp_tm_on_records);
    recomp::overlays::register_base_export("recomp_arcade_tm_armed", exp_tm_armed);
    recomp::overlays::register_base_export("recomp_arcade_tm_live", exp_tm_live);
    recomp::overlays::register_base_export("recomp_arcade_tm_elim_live", exp_tm_elim_live);
    recomp::overlays::register_base_export("recomp_arcade_tm_qa_on", exp_tm_qa_on);
    recomp::overlays::register_base_export("recomp_arcade_tm_sv_panel_args", exp_tm_sv_panel_args);
    recomp::overlays::register_base_export("recomp_arcade_tm_zone_reset", exp_tm_zone_reset);
    recomp::overlays::register_base_export("recomp_arcade_tm_setup", exp_tm_setup);
    recomp::overlays::register_base_export("recomp_arcade_tm_area_change", exp_tm_area_change);
    recomp::overlays::register_base_export("recomp_arcade_tm_co_call", exp_tm_co_call);
    recomp::overlays::register_base_export("recomp_arcade_tm_on_elim", exp_tm_on_elim);
    recomp::overlays::register_base_export("recomp_arcade_tm_cpu", exp_tm_cpu);
    recomp::overlays::register_base_export("recomp_arcade_tm_cpu_pre", exp_tm_cpu_pre);
    recomp::overlays::register_base_export("recomp_arcade_tm_step", exp_tm_step);
    recomp::overlays::register_base_export("recomp_arcade_tm_after", exp_tm_after);
    recomp::overlays::register_base_export("recomp_arcade_tm_hud", exp_tm_hud);
    recomp::overlays::register_base_export("recomp_arcade_tm_qa", exp_tm_qa);
    recomp::overlays::register_base_export("recomp_arcade_tm_qa_more", exp_tm_qa_more);
    recomp::overlays::register_base_export("recomp_arcade_tm_qa_pad", exp_tm_qa_pad);
    recomp::overlays::register_base_export("recomp_arcade_tm_dodge", exp_tm_dodge);
    recomp::overlays::register_base_export("recomp_arcade_tm_dodge_watch", exp_tm_dodge_watch);
    recomp::overlays::register_base_export("recomp_arcade_tm_aa_cpu", exp_tm_aa_cpu);
    recomp::overlays::register_base_export("recomp_arcade_tm_aa_step", exp_tm_aa_step);
    recomp::overlays::register_base_export("recomp_arcade_tm_aa_qa", exp_tm_aa_qa);
    recomp::overlays::register_base_export("recomp_arcade_tm_aa_pad", exp_tm_aa_pad);
    recomp::overlays::register_base_export("recomp_arcade_tm_taunt_note", exp_tm_taunt_note);
    recomp::overlays::register_base_export("recomp_arcade_tm_taunt_measure", exp_tm_taunt_measure);
}
