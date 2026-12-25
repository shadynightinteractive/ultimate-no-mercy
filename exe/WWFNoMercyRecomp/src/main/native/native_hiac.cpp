// native_hiac.cpp -- Isolated Hell in a Cell (HIAC) match engine for Ultimate No Mercy.
//
// Reference: WWE '13 / Attitude Era Hell in a Cell layout & gameplay flow adapted natively to
// WWF No Mercy's physics, animations, controls, dual announce tables, and stock steel cage mesh.
//
// Geometry (game-space coordinates; arcade_view negates X when rendering):
//   - Ring mat:        X in [-230, +230], Z in [-230, +230], Y = 90
//   - Ring apron:      X in [-280, +280], Z in [-280, +280], Y = 0..90 (step-less in HIAC)
//   - Cell inner wall: X in [-410, +410], Z in [-410, +410], Y = 0..470 (130u ringside alley)
//   - Cell outer wall: X in [-422, +422], Z in [-422, +422], Y = 0..470 (12u structural thickness)
//   - Ramp Cell Door:  +Z ramp-facing wall (Z = +415), X in [-65, +65], Y in [0, 215]
//   - OMG! Wall Break: +X right-side wall (X = +415), Z in [-205, -75], Y in [0, 215]
//   - Expanded outer:  X in [-585, +585], Z in [-765, +580] (dual announce tables shifted -75u -> front_z = -530)
//   - Breakable roof:  4 center panels directly over the ring:
//                        0: X in [-207.5, 0], Z in [-207.5, 0]
//                        1: X in [0, +207.5], Z in [-207.5, 0]
//                        2: X in [-207.5, 0], Z in [0, +207.5]
//                        3: X in [0, +207.5], Z in [0, +207.5]

#include "native_hiac.h"

#if NM_ENABLE_HIAC

#include "lifted_overrides.h"
#include "native_direct_call.h"
#include "native_hiac_anim.h"
#include "native_logic_rumble.h"
#include "native_logic_settings.h"
#include "native_qa_cli.h"
#include "native_rom_direct.h"
#include "native_roster.h"
#include "nm_bones_bridge.h"
#include "nm_constants.h"
#include "nm_globals.h"
#include "nm_views.h"
#include "../arcade_sfx.h"
#include "../commentary/director.h"

namespace native {
void comm_emit_event(int ev, int slot_a, int slot_b, int arg);
int hard_cam_enabled();
}

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

size_t arcade_rom_read_file_host(uint16_t file_id, uint8_t* dst, size_t cap);
int32_t arcade_choice_picked_native();
bool arcade_arenas_no_stage();
bool arcade_arenas_no_table();
bool arcade_arenas_own_pieces();
bool arcade_arenas_classic_wwe13_active();
bool arcade_arenas_is_wwe12_or_wwe13();
bool arcade_arenas_walls_in_play(int16_t w[6]);
float arcade_arenas_table_dz();
uint16_t arcade_wrestlers_id_for_sid(const std::string& sid);
bool arena_without_table();

namespace ent {
bool in_full_arena_frame();
}

int32_t arcade_choice_find_native(const char* query);
int32_t arcade_choice_venue_native(int32_t idx);

namespace native {
void arena_choose_direct(int32_t a);
void survivor_arm_direct(int32_t v);
void lumberjack_arm_direct(int32_t v);
}

namespace native {

namespace {

constexpr int kMaxSlots = 4;

// Ring & animation anchor geometry constants.
constexpr float kRingMatY      = 90.0f;
constexpr float kRingHalf      = 230.0f;
constexpr float kClimbMinY     = 92.0f;  // lowest climb lift_y so feet (Y_local=-88.5) stay cleanly above ringside floor Y=0
constexpr float kStockDropY    = 218.0f; // exact stock WWF No Mercy Steel Cage drop height (gcf_wrestler_state_197_drop_from_cage_top)

// N64 pad button masks (game +X = D-Right 0x100, -X = D-Left 0x200, +Z = D-Up 0x800, -Z = D-Down 0x400).
constexpr u16 kBtnA     = 0x8000u;
constexpr u16 kBtnB     = 0x4000u;
constexpr u16 kBtnL     = 0x0020u; // Strike/Grapple reversal
constexpr u16 kBtnR     = 0x0010u; // Strike/Grapple reversal
constexpr u16 kBtnDU    = 0x0800u;
constexpr u16 kBtnDD    = 0x0400u;
constexpr u16 kBtnDL    = 0x0200u;
constexpr u16 kBtnDR    = 0x0100u;
constexpr u16 kBtnCU    = 0x0008u; // Exit Ring / Climb / Descend Roof Hole
constexpr u16 kBtnCD    = 0x0004u; // Run

// Authentic WWF No Mercy Steel Cage climb, roof-edge teeter chain, free-fall & dive animation IDs.
constexpr u32 kAnimClimbHold       = 0x3204u; // 60f hang idle on steel cage wall (pelvis Y=-2, Y=[-88..+105])
constexpr u32 kAnimClimbDrop       = 0x3206u; // 50f stock Steel Cage climb-down drop from Y=218 onto floor
constexpr u32 kAnimClimbUp         = 0x3207u; // 30f climb up steel cage
constexpr u32 kAnimClimbDown       = 0x3208u; // 41f climb down steel cage
constexpr u32 kAnimClimbRight      = 0x3209u; // sideways right climb on steel cage
constexpr u32 kAnimClimbLeft       = 0x320Au; // sideways left climb on steel cage
constexpr u32 kAnimClimbUpFast     = 0x320Eu; // 24f fast/special climb up
constexpr u32 kAnimClimbDownFast   = 0x320Fu; // 33f fast/special climb down
constexpr u32 kAnimClimbRightFast  = 0x3210u; // fast/special sideways right climb
constexpr u32 kAnimClimbLeftFast   = 0x3211u; // fast/special sideways left climb
constexpr u32 kAnimClimbOffRoof    = 0x32D9u; // 31f AKI native drop/climb down off flat roof edge/hole
constexpr u32 kAnimStandIdle       = 0x31C9u; // stock standing combat stance for zero-pop handoff
// Authentic 3-phase WWF No Mercy forward-whipped stage-edge teeter chain (0x32F5 -> 0x32F7 -> 0x32F9 -> Idle).
constexpr u32 kAnimEdgeTeeter0     = 0x32F5u;
constexpr u32 kAnimEdgeTeeter1     = 0x32F7u;
constexpr u32 kAnimEdgeTeeter2     = 0x32F9u;
constexpr u32 kAnimEdgeShoveThrow  = 0x2EDFu; // strong shove/throw release animation for attacker throwing off edge
constexpr u32 kAnimFallLaunch      = 0x3240u; // 26f knocked backward off high edge
constexpr u32 kAnimFallMidAir      = 0x3241u; // 1f loop mid-air back-first free-fall flail
constexpr u32 kAnimFallCrashLand   = 0x3242u; // 20f heavy back-first crash landing
constexpr u32 kAnimBigBumpLand     = 0x32CAu; // 29f heavy crash-bump landing
constexpr u32 kAnimDiveLaunch      = 0x322Bu; // 20f intentional dive off cage top
constexpr u32 kAnimDiveMidAir      = 0x322Cu; // 1f loop mid-air diving splash
constexpr u32 kAnimDiveSplashLand  = 0x322Du; // 37f diving splash landing
// Verified directly from WWF No Mercy ovl_e (hit_sound_record_values & match_object_sound_rows):
//   0x002A = heavy steel chair/ladder smash, 0x002C = loud ringing steel crash, 0x003E = metallic clang,
//   0x0034 = heavy steel drop/rattle, 0x0033 = explosive announce table / structure smash,
//   0x0027 = heavy arena-shake slam (28kHz WAV), 0x0049/0x004D = massive Level-3 crowd roar!
constexpr s32 kSfxCageCrash        = 0x002A;  // heavy steel chair / ladder / cage smash
constexpr s32 kSfxHeavyCrash       = 0x0027;  // massive arena-shake high-impact slam
constexpr s32 kSfxMetalImpact      = 0x002C;  // loud ringing steel crash / gate slam
constexpr s32 kSfxMetalClang       = 0x003E;  // heavy metallic weapon clang / reverb
constexpr s32 kSfxMetalRattle      = 0x0034;  // heavy steel drop / chain rattle
constexpr s32 kSfxStructureSmash   = 0x0033;  // explosive announce table / backstage structure smash
constexpr s32 kSfxCrowdPop         = 0x0049;  // massive Level-3 crowd explosion
constexpr s32 kSfxCrowdRoar        = 0x004D;  // massive Level-3 arena roar
constexpr s32 kSfxTableBreak       = 0x0033;  // announce table smash
// Authentic WWE '13 HIAC destruction host SFX IDs (extracted from sound/Game.pck via assets/wwe13/sfx.json;
// automatically fall back to verified N64 ovl_e steel SFX when no WWE '13 disc is present).
constexpr s32 kSfxW13CellBreak     = 0x00F0;  // Play_SE_Cell_Break
constexpr s32 kSfxW13DoorImpact    = 0x00F1;  // Play_cage_door_impact_1410_3_0
constexpr s32 kSfxW13DoorOpen      = 0x00F2;  // Play_cage_opening_1413_3_0
constexpr s32 kSfxW13PartImpact    = 0x00F3;  // Play_cage_part_impacts_1411_3_0
constexpr s32 kSfxW13CeilingFall   = 0x00F4;  // Play_cage_ceiling_fall_1412_3_0
constexpr s32 kSfxW13ChainBreak    = 0x00F5;  // Play_Crash_chain_lrg_1406_5_0
constexpr s32 kSfxW13CageSlam      = 0x00F6;  // Play_crash_to_cage_strong_1403_3_0

inline void play_hiac_sfx(s32 w13_id, s32 n64_fallback_id, s32 vol = 0x80, s32 pan = 0x80) {
    if (w13_id > 0 && arcade_sfx_try_play(w13_id, vol, pan, 0) != 0) return;
    if (n64_fallback_id > 0) native::aud_play_sound(n64_fallback_id, vol, pan, 0, -1);
}

enum class SlotZone : uint8_t {
    InsideCell = 0,
    OutsideCell,
    AttachingWall,
    ClimbingUp,
    ClimbingDown,
    DetachingWall,
    MountingRoof,
    DismountingToWall,
    OnRoof,
    RoofThrowAlign,
    RoofThrowSetup,
    DescendingRoofHole,
    FallingThroughRoof,
    FallingOffCell,
    CrashingThroughWall,
    OmgWallBreak,
    CrashLanding,
};

struct SlotTrack {
    SlotZone zone = SlotZone::InsideCell;
    int climb_wall = 0;       // 0=+Z, 1=+X, 2=-Z, 3=-X
    float lift_y = 0.0f;      // vertical elevation added via ringstage_pose
    float vx = 0.0f;
    float vy = 0.0f;
    float vz = 0.0f;
    float trans_x0 = 0.0f;
    float trans_z0 = 0.0f;
    float trans_xm = 0.0f;
    float trans_zm = 0.0f;
    float trans_x1 = 0.0f;
    float trans_z1 = 0.0f;
    float trans_y0 = 0.0f;
    int trans_frames = 0;
    int trans_total = 0;
    int mount_stage = 0;
    float detach_lift_y = kClimbMinY; // exact anchor height during DetachingWall (218.0f floor / 308.0f table / 92.0f low back-off)
    bool use_stock_drop = false;      // true when playing authentic stock 0x3206 (50f) cage drop
    bool detach_to_table = false;     // true when wall drop/dismount lands squarely on top of an intact announce table
    int  detach_table_id = 0;         // 1 = Announce Table 1 (-X), 2 = Announce Table 2 (+X)
    bool climbed_above_drop = false;  // true once climber reached >= kStockDropY so descending triggers stock 0x3206 drop
    int edge_teeter_phase = -1; // -1=none, 0=0x32F4, 1=0x32F6, 2=0x32F8 (plays once cleanly, never loops!)
    int edge_teeter_wall = -1;  // 0=+Z, 1=+X, 2=-Z, 3=-X
    int edge_teeter_cd = 0;     // brief immunity after recovering from edge teeter
    int dismount_lock = 0;      // frames after DismountingToWall -> ClimbingDown locking downward climb
    int throw_partner = -1;     // ThrowOffCell6 / OmgWallBreak / 2-man roof crash partner slot
    bool throw_is_attacker = false;
    int throw_edge_wall = 0;    // 0=+Z, 1=+X, 2=-Z, 3=-X for ThrowOffCell6
    float throw_dx = 0.0f;
    float throw_dz = 0.0f;
    int roof_hole_id = -1;      // panel id being descended/crashed through
    int roof_anim_variant = 0;  // 0=01697 stand, 1=01695 hang, 2=01673 solo crash, 3=01674 2man atk, 4=01674 2man vic
    s32 descent_facing = 0;     // cardinal facing locked onto the nearest solid roof-hole rim during DescendingRoofHole
    bool started_this_tick = false; // prevents second slot in a paired move from advancing +1 frame on spawn tick
    int roof_solo_ticks = 0;    // frames CPU has waited alone on roof while opponent is below
    u32 wall_groggy_wall = 0u;  // WallRecord address when slumped groggy against closed HIAC breach/door
    u16 wall_groggy_wid  = 0u;  // kHiacWallIdBreachIn or kHiacWallIdDoorIn
    u32 wall_groggy_until = 0u; // monotonic match_frames deadline for strong-strike / OMG! crash-through
    bool crash_is_door = false; // true when CrashingThroughWall / OmgWallBreak is on +Z door
    int crash_side = 2;         // 0=+Z door, 1=+X right, 2=-Z comm, 3=-X left
    s32 crash_facing = 0;       // root animation facing for 4-side wall breaks & inward-aimed roof crashes
    float trans_start_x = 0.0f; // initial pre-ease anchor for smooth zero-snap DescendingRoofHole
    float trans_start_z = 0.0f;
    bool cpu_chase_roof = true; // per-CPU ~80% pursuit roll when human ascends to roof
    int cpu_chase_recheck = 0;  // re-roll timer if CPU initially stayed down while human camps on roof
    // CPU navigation progress / stuck watchdog (prevents walking in place indefinitely against tables/walls).
    float cpu_nav_ref_x = 0.0f;
    float cpu_nav_ref_z = 0.0f;
    int   cpu_nav_stuck_ticks = 0;
    int   cpu_nav_detour_wall = -1; // -1=none, 0=+Z, 1=+X, 3=-X
    int   cpu_nav_detour_ticks = 0;
    bool is_runin_slot = false; // latched true once slot enters as a run-in / exterior interference wrestler
    bool initial_competitor = false; // true for legal starting competitors present at match bell (NEVER run-ins!)
    float prev_x = 0.0f;
    float prev_z = 0.0f;
    s16 prev_stam = 0;
    s32 prev_state = 0;
    int impact_cd = 0;
    int impact_freeze = 0;      // native hit-stop frames (OMG! steel door/wall crunch)
    int table_crash_ticks = 0;  // 6-tick lockstep tabletop collapse cadence (matches native table_break_start -15u/f!)
    bool table_crash_hold = false; // alternates pose hold during table collapse so back rides tabletop 90->0 with ZERO phasing!
    bool table_hit_pending = false;
    bool table_broke = false;   // true once tabletop shattered during current ThrowOffCell6
    u8   throw_fx_flags = 0u;   // one-shot milestone bits driven by live w.anim_frame() (immune to speed_boost!)
    // Seamless grapple-to-roof-throw pre-alignment state (SlotZone::RoofThrowAlign):
    float align_mid_x0 = 0.0f, align_mid_z0 = 0.0f;
    float align_mid_x1 = 0.0f, align_mid_z1 = 0.0f;
    float align_ang0 = 0.0f, align_dang = 0.0f;
    float align_rad0 = 32.0f, align_rad1 = 50.0f;
    s32   align_fac0 = 0, align_fac1 = 0, align_stand_fac1 = 0;
    float align_atk_x1 = 0.0f, align_atk_z1 = 0.0f;
    float align_vic_x1 = 0.0f, align_vic_z1 = 0.0f;
    int   cu_hold_ticks = 0;    // consecutive C-Up-only hold ticks on roof (prevents C-Up+A/B dive vs dismount race)
    // Native assigned top-rope diving attack state (real MoveRecordView animations, ZERO 0x322B hang!):
    u32   dive_anim_air = 0u;
    u32   dive_anim_hit = 0u;
    u32   dive_anim_miss = 0u;
    int   dive_takeoff_f = 6;
    int   dive_land_f = 16;
    int   dive_anim_len = 24;
    bool  dive_pose_hold = false;
    bool  dive_flip_facing = false; // true when assigned top-rope move is back-facing (e.g. Moonsault, mr_flags & 8)
    bool  dive_is_standing = false; // true when assigned top-rope move targets a standing opponent (0x100/0x101/0x107)
    int   dive_table_vic_slot = -1; // opponent riding table collapse in sync with diver during CrashLanding
    int roof_hit_cd = 0;
    int climb_anim_cd = 0;
    int climb_cd = 0;
    int roof_mount_grace = 0;
    int edge_throw_cd = 0;
    int cpu_ring_wait = 0;
    int fall_frames = 0;
    int crash_frames = 0;
    SlotZone crash_next_zone = SlotZone::InsideCell;
    u32 cur_hiac_anim = 0u;
    bool dive_fall = false;
    int dive_target_slot = -1;
    int dive_target_table = 0;   // 0 = floor, 1 = Announce Table 1 (left, -X), 2 = Announce Table 2 (right, +X)
    float dive_land_y = 0.0f;    // 90.0f when landing on intact announce table, 0.0f on floor
    int dive_total_frames = 28;  // predicted ballistic flight frames (30 Hz)
    int dive_cut_frame = 12;     // WWE '13 mid-descent camera cut frame
    bool dive_did_cut = false;
    bool dive_hit_opp = false;
    bool pos_init = false;
};

struct PadSnap {
    u16 btn = 0;
    u16 raw_prev = 0;
    u16 press_latch = 0; // sticky rising edges captured across host polls, consumed once per 30 Hz tick
    bool stick_was_active = false;
    bool special_latch = false; // sticky rising edge of N64 analog stick / SPECIAL button
    s8 sx = 0;
    s8 sy = 0;
};

std::atomic<bool> g_armed{ false };
std::atomic<bool> g_active_now{ false };
std::atomic<bool> g_entrance_now{ false };
std::atomic<int32_t> g_cell_style{ 0 }; // 0 = AUTO, 1 = CLASSIC NM, 2 = WWE '13
std::atomic<bool> g_special_cams{ true }; // Native Options: true = HIAC cinematic cams ON, false = straight-on stock cam only

HiacDims g_dims{};
bool g_match_inited = false;
bool g_qa_seeded = false;
u16  g_last_mf = 0xFFFFu;
bool g_door_open = false;
int  g_door_hits = 0;
float g_door_angle = 0.0f;
float g_door_vel = 0.0f;
bool g_door_bounced = false;
float g_door_blast_t = 0.0f;
float g_side_blast_t[4] = { 0, 0, 0, 0 };
bool g_side_panel_slammed[4] = { false, false, false, false };
int g_break_sfx_cd = 0;
bool g_breach_open = false;
int  g_breach_hits = 0;
float g_breach_rattle = 0.0f;
bool g_breach_left_open = false;
int  g_breach_left_hits = 0;
float g_breach_left_rattle = 0.0f;
float g_breach_left_blast_t = 0.0f;
bool g_breach_left_panel_slammed = false;
bool g_side_open[4] = { false, false, false, false }; // 0=+Z door, 1=+X right, 2=-Z comm right, 3=-X left
float g_side_rattle[4] = { 0, 0, 0, 0 };
constexpr uint8_t kPanelMaxHp = 3u;
uint8_t g_panel_hp[4] = { kPanelMaxHp, kPanelMaxHp, kPanelMaxHp, kPanelMaxHp };
float g_panel_rattle[4] = { 0, 0, 0, 0 };
float g_wall_rattle[4] = { 0, 0, 0, 0 };
SlotTrack g_slots[kMaxSlots];
PadSnap g_pads[4];

// Round 8 Items #7 & #19: 600-frame Stock WWF No Mercy Instant Replay ring for HIAC OMG moments.
struct HiacReplayFrame {
    bool valid = false;
    bool door_open = false;
    bool breach_open = false;
    bool breach_left_open = false;
    bool side_open[4] = { false, false, false, false };
    bool any_on_roof = false;
    bool any_on_ground = true;
    bool any_climbing = false;
    float door_angle = 0.0f;
    float door_blast_t = 0.0f;
    float breach_left_blast_t = 0.0f;
    float side_blast_t[4] = { 0, 0, 0, 0 };
    int solid_wall = -1;
    float breach_rattle = 0.0f;
    float breach_left_rattle = 0.0f;
    float side_rattle[4] = { 0, 0, 0, 0 };
    uint8_t panel_hp[4] = { kPanelMaxHp, kPanelMaxHp, kPanelMaxHp, kPanelMaxHp };
    float panel_rattle[4] = { 0, 0, 0, 0 };
    float wall_rattle[4] = { 0, 0, 0, 0 };
    float slot_lift[kMaxSlots] = { 0, 0, 0, 0 };
    uint8_t slot_anim_kind[kMaxSlots] = { 0, 0, 0, 0 };
    float cam_eye[3] = { 0, 0, 0 };
    float cam_at[3] = { 0, 0, 0 };
    float focus_pos[3] = { 0, 90.0f, 0 };
    bool has_cine_cam = false;
};
constexpr int kReplayRingLen = 600;
HiacReplayFrame g_replay_ring[kReplayRingLen];
bool g_in_replay = false;
int  g_replay_cur_idx = 0;
int  g_pending_replay_delay = 0;
int  g_pending_replay_slot_a = -1;
int  g_pending_replay_slot_b = -1;
int  g_pending_replay_back = -85;
int  g_replay_cooldown = 0;

// Smoothed HIAC elevated & cinematic camera state (updated at 30 Hz in hiac_apply_camera).
bool g_cam_blended = false;
float g_cam_w = 0.0f;
float g_cam_eye[3] = { 0.0f, 380.0f, -860.0f };
float g_cam_at[3]  = { 0.0f, 180.0f, 0.0f };
int g_cine_frames = 0;
int g_cine_slot = -1;
int g_cine_attacker = -1;
int g_cine_kind = 0; // 1 = roof break into ring, 2 = throw off Cell / announce table, 3 = crash through Cell wall/door, 4 = roof dive to ringside/announce table
bool g_human_was_elevated = false;
int g_cpu_roof_chase_epoch = 0;
bool g_cpu_roof_chase_wanted = true;

std::mutex g_snap_mtx;
HiacRenderSnapshot g_snap{};

inline HiacDims compute_active_dims() {
    HiacDims d{};
    int16_t w[6] = { 530, 530, 530, 530, 690, 690 };
    const bool has_walls = arcade_arenas_walls_in_play(w);
    // Larger WWE '13 / '12 Hell in a Cell ONLY in WWE '12 / WWE '13 arenas; smaller stock NM Cell everywhere else!
    const bool w13_arena = arcade_arenas_is_wwe12_or_wwe13() && !arcade_arenas_classic_wwe13_active() && has_walls && (w[1] >= 600);
    if (w13_arena) {
        d.half_w       = 475.0f;
        d.half_d       = 460.0f;
        d.half_d_pos   = 460.0f;
        d.in_w         = 470.0f;
        d.in_d         = 455.0f;
        d.in_d_pos     = 455.0f;
        d.out_w        = 482.0f;
        d.out_d        = 467.0f;
        d.out_d_pos    = 467.0f;
        d.roof_w       = 463.0f;
        d.roof_d       = 448.0f;
        d.roof_d_pos   = 448.0f;
        d.roof_y       = 510.0f;
        // QA10 Item 5: 4 breakable center roof panels aligned squarely inside the +-230 playable ring mat!
        d.panel_half_w = 210.0f;
        d.panel_half_d = 210.0f;
        d.panel_half_d_pos = 210.0f;
        d.door_x0      = -75.0f;
        d.door_x1      =  75.0f;
        d.door_h       = 220.0f;
        // Authentic 4-partition Cell walls: middle bays [-295,0] and [0,+295] frame untouched Announce Tables 1 & 2
        // ([-278,-52] and [+52,+278]); narrower right-side 4th partition [+295..+475] breaks clear of Table 2 (+22u)!
        d.breach_x0    = 295.0f;
        d.breach_x1    = d.half_w;
        d.breach_h     = d.roof_y * 0.5f;
        d.side_panel_z0 = -165.0f;
        d.side_panel_z1 =  -25.0f;
        d.outer_max_x  = static_cast<float>(w[1]) - 25.0f;
        d.outer_max_z  = static_cast<float>(w[3]) - 25.0f;
        d.outer_min_z  = -static_cast<float>(w[5]) + 25.0f;
        d.outer_ramp_max_z = arcade_arenas_no_stage() ? d.outer_max_z : std::max(d.outer_max_z + 180.0f, 760.0f);
        d.ramp_mouth_w = 140.0f;
        d.table_front_z = -455.0f + arcade_arenas_table_dz();
        d.wwe13_scale  = true;
    } else {
        // Stock No Mercy / AKI arena Hell in a Cell:
        //   - half_d = 370 (out_d = 377) leaves 78u of comfortable walking room between the -Z Cell wall
        //     and the intact announce tables (table_front_z = -455), while keeping 120u of inside -Z alley
        //     between the ring apron (-245) and inner Cell wall (-365) and 148u of roof border (-358..-210).
        //   - half_w = 420 (out_w = 427) matches that 78u walking room on the -X/+X sides (505 - 427 = 78u)
        //     while keeping both -Z outer breakable bays (295..420 = 125u) clear of Tables 1 & 2 (+-278).
        d.half_w       = 420.0f;
        d.half_d       = 370.0f;
        d.half_d_pos   = 395.0f;
        d.in_w         = 415.0f;
        d.in_d         = 365.0f;
        d.in_d_pos     = 390.0f;
        d.out_w        = 427.0f;
        d.out_d        = 377.0f;
        d.out_d_pos    = 402.0f;
        d.roof_w       = 408.0f;
        d.roof_d       = 358.0f;
        d.roof_d_pos   = 383.0f;
        d.roof_y       = 470.0f;
        // 4 breakable center roof panels aligned identically to ring footprint (+-210 inside +-230 ropes).
        d.panel_half_w = 210.0f;
        d.panel_half_d = 210.0f;
        d.panel_half_d_pos = 210.0f;
        d.door_x0      = -75.0f;
        d.door_x1      =  75.0f;
        d.door_h       = 215.0f;
        // 4-partition Cell walls: middle bays [-295,0] and [0,+295] frame Announce Tables 1 & 2
        // ([-278,-52] and [+52,+278]); outer left/right partitions [+-295..+-420] break clear of both tables!
        d.breach_x0    = 295.0f;
        d.breach_x1    = d.half_w;
        d.breach_h     = d.roof_y * 0.5f;
        d.side_panel_z0 = -165.0f;
        d.side_panel_z1 =  -25.0f;
        const bool compact_no_table = arcade_arenas_no_table() || arena_without_table();
        d.outer_max_x  = has_walls ? (std::max<float>(static_cast<float>(w[1]), 500.0f) - 25.0f) : 505.0f;
        d.outer_max_z  = has_walls ? (std::max<float>(static_cast<float>(w[3]), 500.0f) - 25.0f) : 505.0f;
        d.outer_min_z  = has_walls
            ? (-(compact_no_table ? std::max<float>(static_cast<float>(w[5]), 500.0f)
                                  : std::max<float>(static_cast<float>(w[5]), 690.0f)) + 25.0f)
            : (compact_no_table ? -505.0f : -665.0f);
        d.outer_ramp_max_z = arcade_arenas_no_stage() ? d.outer_max_z : std::max(d.outer_max_z + 180.0f, 700.0f);
        d.ramp_mouth_w = 140.0f;
        d.table_front_z = -455.0f + arcade_arenas_table_dz();
        d.wwe13_scale  = false;
    }
    return d;
}

inline float in_clamp_x()       { return g_dims.in_w - 32.0f; }
inline float in_clamp_z()       { return g_dims.in_d - 32.0f; }
inline float in_clamp_z_pos()   { return g_dims.in_d_pos - 32.0f; }
inline float out_min_x()        { return g_dims.out_w + 32.0f; }
inline float out_min_z()        { return g_dims.out_d + 32.0f; }
inline float out_min_z_pos()    { return g_dims.out_d_pos + 32.0f; }
inline float climb_top_y()      { return g_dims.roof_y - 90.0f; }
inline float roof_walk_x()      { return g_dims.roof_w - 30.0f; }
inline float roof_walk_z()      { return g_dims.roof_d - 30.0f; }
inline float roof_walk_z_pos()  { return g_dims.roof_d_pos - 30.0f; }
inline float roof_rim_x()       { return roof_walk_x() - 8.0f; }
inline float roof_rim_z()       { return roof_walk_z() - 8.0f; }
inline float roof_rim_z_pos()   { return roof_walk_z_pos() - 8.0f; }
inline float roof_mount_x()     { return g_dims.half_w - 45.0f; }
inline float roof_mount_z()     { return g_dims.half_d - 45.0f; }
inline float roof_mount_z_pos() { return g_dims.half_d_pos - 45.0f; }
inline float dismount_x()       { return std::min(g_dims.half_w + 59.0f, g_dims.outer_max_x - 10.0f); }
inline float dismount_z()       { return std::min(g_dims.half_d + 59.0f, -g_dims.outer_min_z - 10.0f); }
inline float dismount_z_pos()   { return std::min(g_dims.half_d_pos + 59.0f, g_dims.outer_max_z - 10.0f); }
inline float climb_grab_x()     { return g_dims.out_w + 72.0f; }
inline float climb_grab_z()     { return g_dims.out_d + 72.0f; }
inline float climb_grab_z_pos() { return g_dims.out_d_pos + 72.0f; }
inline float outer_z_max_at(float x) {
    return (!arcade_arenas_no_stage() && std::fabs(x) < g_dims.ramp_mouth_w)
        ? g_dims.outer_ramp_max_z : g_dims.outer_max_z;
}

// Exact arcade_bones.cpp local-to-world XZ transform (proven from drive() lines 501, 582, 673):
//   game_x =  cos(theta) * lx - sin(theta) * lz
//   game_z = -sin(theta) * lx - cos(theta) * lz
inline void hiac_local_to_world_xz(s32 anim_facing, float lx, float lz, float& wx, float& wz) {
    const float rad = static_cast<float>(anim_facing & 0x0FFF) * (3.14159265f / 2048.0f);
    const float c = std::cos(rad);
    const float s = std::sin(rad);
    wx =  c * lx - s * lz;
    wz = -s * lx - c * lz;
}

inline bool read_bone1_world_pos(int slot, float& out_x, float& out_y, float& out_z) {
    if (slot < 0 || slot >= kMaxSlots) return false;
    const u32 rec1 = nm::addr::slot_bone_bounds + static_cast<u32>(slot * 0xB24) + 124u;
    const float bx = *P<f32>(rec1 + 0x54u);
    const float by = *P<f32>(rec1 + 0x58u);
    const float bz = *P<f32>(rec1 + 0x5Cu);
    if (!std::isfinite(bx) || !std::isfinite(by) || !std::isfinite(bz)) return false;
    if (std::fabs(bx) > 3000.0f || std::fabs(by) > 3000.0f || std::fabs(bz) > 3000.0f) return false;
    out_x = bx;
    out_y = by;
    out_z = bz;
    return true;
}

inline void clamp_cam_inside_barricades(float& ex_game, float& ez_game) {
    const float mx = g_dims.outer_max_x - 24.0f;
    const float mz_min = g_dims.outer_min_z + 20.0f;
    const float mz_max = outer_z_max_at(ex_game) - 20.0f;
    ex_game = std::clamp(ex_game, -mx, mx);
    ez_game = std::clamp(ez_game, mz_min, mz_max);
}

inline void clear_slot_replay_bit(int slot) {
    if (slot < 0 || slot >= kMaxSlots) return;
    const s32 bit = nm::ref<s32>(nm::addr::rw_slot_replay_bits + static_cast<u32>(slot) * 4u);
    nm::scene_word() = static_cast<s32>(static_cast<u32>(nm::scene_word()) & ~static_cast<u32>(bit));
    if (slot >= static_cast<int>(nm::consts::Slots::kMaxEngineSlotCount)) {
        nm::rw_rp_worthy() = static_cast<s32>(static_cast<u32>(nm::rw_rp_worthy()) & ~(1u << (slot & 31)));
    }
}

inline void schedule_omg_replay(int slot_a, int slot_b, int delay_frames, int frames_back) {
    if (!g_special_cams.load(std::memory_order_acquire)) return; // HIAC SPECIAL CAMS: OFF suppresses cinematic replay cutaways too
    if (g_in_replay || g_replay_cooldown > 0) return;
    if (nm::option_946a() != 0u) return; // player disabled instant replays in Options
    if ((static_cast<u32>(nm::scene_word()) & 0x102u) != 0u) return;
    if ((static_cast<u16>(nm::match_lock_bits()) & 0x300Fu) != 0u) return;
    g_pending_replay_delay = std::max(1, delay_frames);
    g_pending_replay_slot_a = (slot_a >= 0 && slot_a < kMaxSlots) ? slot_a : 0;
    g_pending_replay_slot_b = (slot_b >= 0 && slot_b < kMaxSlots) ? slot_b : g_pending_replay_slot_a;
    g_pending_replay_back = frames_back;
}

inline void trigger_stock_omg_replay() {
    if (nm::option_946a() != 0u) return;
    const u32 sw = static_cast<u32>(nm::scene_word());
    if ((sw & 0x102u) != 0u) return;
    if ((static_cast<u16>(nm::match_lock_bits()) & 0x300Fu) != 0u) return;
    const s32 rf = nm::replay_frame();
    if (rf <= 0) return;
    nm::replay_slot_a() = static_cast<u32>(g_pending_replay_slot_a >= 0 ? g_pending_replay_slot_a : 0);
    nm::replay_slot_b() = (g_pending_replay_slot_b >= 0) ? g_pending_replay_slot_b : static_cast<s32>(nm::replay_slot_a());
    nm::replay_length() = 1;
    nm::replay_kind() = 2; // standard highlight replay (authentic REPLAY HUD, skips simulation!)
    nm::finish_replay_frames_back() = g_pending_replay_back;
    nm::replay_ring_position() = rf;
    nm::replay_end_position() = rf;
    nm::scene_word() = static_cast<s32>((sw & 0x80000u) | 1u);
    g_replay_cooldown = 180; // at least 6s between auto-replays
    std::fprintf(stderr, "[hiac] Armed stock WWF No Mercy Instant Replay (slot_a=%u, slot_b=%d, back=%d, rf=%d)\n",
                 unsigned(nm::replay_slot_a()), int(nm::replay_slot_b()), int(g_pending_replay_back), int(rf));
}

inline void cam_project_input(float raw_x, float raw_z, float& out_gx, float& out_gz) {
    const auto& cam = nm::state::tier1().camera_mode;
    const float ex = -cam.final_cam[0], ez = cam.final_cam[2];
    const float ax = -cam.final_cam[3], az = cam.final_cam[5];
    float fx = ax - ex, fz = az - ez;
    const float fl = std::hypot(fx, fz);
    if (fl < 10.0f) {
        out_gx = raw_x;
        out_gz = raw_z;
        return;
    }
    fx /= fl; fz /= fl;
    const float rx = fz;
    const float rz = -fx;
    out_gx = raw_x * rx + raw_z * fx;
    out_gz = raw_x * rz + raw_z * fz;
}

inline nm::view::WrestlerView wr(int slot) {
    return nm::view::WrestlerView(nm::addr::wrestler_records + static_cast<u32>(slot) * nm::consts::RecordSize::kWrestler);
}

inline int slot_of_addr(uint32_t addr) {
    if (addr < nm::addr::wrestler_records) return -1;
    const uint32_t off = addr - nm::addr::wrestler_records;
    if ((off % nm::consts::RecordSize::kWrestler) != 0u) return -1;
    const int s = static_cast<int>(off / nm::consts::RecordSize::kWrestler);
    return (s >= 0 && s < kMaxSlots) ? s : -1;
}

inline bool slot_present(int s) {
    if (s < 0 || s >= kMaxSlots) return false;
    const auto w = wr(s);
    if (static_cast<s16>(w.superstar_s()) == -1) return false;
    if ((static_cast<u16>(w.match_flags()) & nm::consts::WrestlerFlags::SlotMatchFlags::kEliminated) != 0u) return false;
    return true;
}

inline int port_for_slot(int s) {
    if (s < 0 || s >= kMaxSlots) return -1;
    const s32 ctl = nm::ptr<s32>(nm::addr::match_slot_controllers)[s];
    if (ctl >= 1 && ctl <= 4) return ctl - 1;
    return -1;
}

inline bool match_live_in_stock_nm_arena() {
    if (!g_armed.load(std::memory_order_acquire)) return false;
    if (static_cast<s32>(nm::front_end_mode()) != -2) return false;
    const u16 mf = nm::match_frames();
    if (mf == 0xFFFFu) return false;
    const s16 area = nm::camera_area();
    if (area < 0 || area >= nm::consts::Area::kFirstBackstageArea) return false;
    return true;
}

inline float panel_half_d_for_z(int iz) {
    return iz ? ((g_dims.panel_half_d_pos > 50.0f) ? g_dims.panel_half_d_pos : g_dims.panel_half_d)
              : g_dims.panel_half_d;
}

inline void panel_bounds(int pid, float& x0, float& x1, float& z0, float& z1) {
    x0 = (pid & 1) ? 0.0f : -g_dims.panel_half_w;
    x1 = (pid & 1) ? g_dims.panel_half_w : 0.0f;
    z0 = (pid & 2) ? 0.0f : -g_dims.panel_half_d;
    z1 = (pid & 2) ? panel_half_d_for_z(1) : 0.0f;
}

inline int center_panel_at(float x, float z, float margin = 0.0f) {
    const float phd_pos = panel_half_d_for_z(1);
    if (std::fabs(x) > g_dims.panel_half_w - margin ||
        z < -(g_dims.panel_half_d - margin) || z > (phd_pos - margin)) {
        return -1;
    }
    const int ix = (x >= 0.0f) ? 1 : 0;
    const int iz = (z >= 0.0f) ? 1 : 0;
    return iz * 2 + ix;
}

// Round 9 Item 8: Matches ONLY when standing on a SOLID deck rim band directly bordering broken
// panel `pid` (never across a diagonal corner or from inside an intact neighboring panel's interior!).
inline int nearest_broken_hole(float x, float z, float edge_margin) {
    int best_pid = -1;
    float best_d = 1e9f;
    for (int pid = 0; pid < 4; ++pid) {
        if (g_panel_hp[pid] != 0u) continue;
        float x0 = 0.0f, x1 = 0.0f, z0 = 0.0f, z1 = 0.0f;
        panel_bounds(pid, x0, x1, z0, z1);
        auto solid_outside = [&](int e) -> bool {
            if (e == 0) return (pid & 1) != 0 || g_panel_hp[pid | 1] != 0u;
            if (e == 1) return (pid & 1) == 0 || g_panel_hp[pid & ~1] != 0u;
            if (e == 2) return (pid & 2) != 0 || g_panel_hp[pid | 2] != 0u;
            return (pid & 2) == 0 || g_panel_hp[pid & ~2] != 0u;
        };
        // Check each of the 4 straight rim bands (requires projection within the edge span + solid deck!).
        const bool in_z = (z >= z0 + 10.0f && z <= z1 - 10.0f);
        const bool in_x = (x >= x0 + 10.0f && x <= x1 - 10.0f);
        auto test_band = [&](int e, bool along_ok, float signed_out) {
            if (!along_ok || !solid_outside(e)) return;
            if (signed_out >= -16.0f && signed_out <= edge_margin) {
                const float d = std::fabs(signed_out);
                if (d < best_d) { best_d = d; best_pid = pid; }
            }
        };
        test_band(0, in_z, x - x1);  // +X rim
        test_band(1, in_z, x0 - x);  // -X rim
        test_band(2, in_x, z - z1);  // +Z rim
        test_band(3, in_x, z0 - z);  // -Z rim
    }
    return best_pid;
}

inline int bay_to_wall(int bay) {
    return (bay == 4) ? 2 : bay;
}

inline bool in_door_x(float x, float pad = 0.0f) {
    return (x >= g_dims.door_x0 - pad && x <= g_dims.door_x1 + pad);
}

inline bool in_breach_x(float x, float pad = 0.0f) {
    return (x >= g_dims.breach_x0 - pad && x <= g_dims.breach_x1 + pad);
}

inline bool in_breach_left_x(float x, float pad = 0.0f) {
    return (x >= -g_dims.breach_x1 - pad && x <= -g_dims.breach_x0 + pad);
}

inline bool in_open_breach_x(float x, float pad = 0.0f) {
    return (g_side_open[2] && in_breach_x(x, pad)) ||
           (g_breach_left_open && in_breach_left_x(x, pad));
}

inline bool in_side_panel_z(float z, float pad = 0.0f) {
    return (z >= g_dims.side_panel_z0 - pad && z <= g_dims.side_panel_z1 + pad);
}

inline bool any_cell_bay_open() {
    // Breakable bays: ramp-facing +Z door (0), announce-table-facing -Z RIGHT bay (2), and -Z LEFT bay (4).
    return g_side_open[0] || g_side_open[2] || g_breach_left_open;
}

// Convert a 2D movement vector (dx, dz) into No Mercy's 0..4095 facing angle (0=+Z, 1024=+X, 2048=-Z, 3072=-X).
inline s32 facing_from_vec(float dx, float dz) {
    const float rad = std::atan2(dx, dz);
    int ang = static_cast<int>(std::lround(rad * (2048.0f / 3.14159265f)));
    return static_cast<s32>(ang & 0x0FFF);
}

inline bool hiac_trace_enabled() {
    static const bool on = []() {
        const char* e = std::getenv("WCW_HIAC_TRACE");
        return e && e[0] != '\0' && e[0] != '0';
    }();
    return on;
}

inline const char* zone_name(SlotZone z) {
    switch (z) {
    case SlotZone::InsideCell:         return "Inside";
    case SlotZone::OutsideCell:        return "Outside";
    case SlotZone::AttachingWall:      return "AttachWall";
    case SlotZone::ClimbingUp:         return "ClimbUp";
    case SlotZone::ClimbingDown:       return "ClimbDown";
    case SlotZone::DetachingWall:      return "DetachWall";
    case SlotZone::MountingRoof:       return "MountRoof";
    case SlotZone::DismountingToWall:  return "Dismount";
    case SlotZone::OnRoof:             return "OnRoof";
    case SlotZone::RoofThrowAlign:     return "ThrowAlign";
    case SlotZone::RoofThrowSetup:     return "ThrowSetup";
    case SlotZone::DescendingRoofHole: return "DescHole";
    case SlotZone::FallingThroughRoof:  return "FallRoof";
    case SlotZone::FallingOffCell:      return "FallOff";
    case SlotZone::CrashingThroughWall: return "CrashWall";
    case SlotZone::OmgWallBreak:        return "OmgWallBreak";
    case SlotZone::CrashLanding:        return "CrashLand";
    }
    return "?";
}

inline bool is_strong_breakout_strike(s32 st) {
    // Matches In-Crowd Fighting's crowd_attacker_is_topple_strike:
    // running strikes (7, 8, 26) AND standing strong strikes (0x23 Hold-B, 0x27 strong weapon strike).
    return st == 7 || st == 8 || st == 26 || st == 0x23 || st == 0x27;
}

inline bool is_manager_slot(const nm::view::WrestlerView& w) {
    return (static_cast<u8>(w.control_flags()) & nm::consts::WrestlerFlags::ControlFlags::kManager) != 0u;
}

inline bool detect_runin_slot(int s, const nm::view::WrestlerView& w, u16 mf) {
    if (s < 0 || s >= kMaxSlots) return false;
    SlotTrack& st = g_slots[s];
    if (is_manager_slot(w)) {
        st.is_runin_slot = true;
        return true;
    }
    if (st.initial_competitor) return false; // Starting legal competitors are NEVER run-in entrants!
    if (st.is_runin_slot) return true;
    const u8 cf = static_cast<u8>(w.control_flags());
    const u8 rb = static_cast<u8>(w.run_in_bits());
    const s32 state = static_cast<s32>(w.state());
    if ((cf & nm::consts::WrestlerFlags::ControlFlags::kRunIn) != 0u ||
        (rb & nm::consts::WrestlerFlags::RunInBits::kRunIn) != 0u ||
        state == 0xA3) {
        st.is_runin_slot = true;
        return true;
    }
    // Mid-match interference entrant appearing outside a closed Cell also latches cleanly as run-in.
    if (!st.pos_init && mf > 10u && !g_door_open && !g_breach_open && !g_breach_left_open) {
        const float wx = static_cast<float>(w.x());
        const float wz = static_cast<float>(w.z());
        if (std::fabs(wx) > g_dims.in_w || std::fabs(wz) > g_dims.in_d) {
            st.is_runin_slot = true;
            return true;
        }
    }
    return false;
}

// Plays or cleanly restarts a stock animation under HIAC state ownership (using wh_restart_animation
// when looping the same animation file, matching WWF No Mercy's native Steel Cage climbing code).
inline void hiac_play_anim(int s, u32 anim_id, s32 kind, bool force_restart = false) {
    auto w = wr(s);
    SlotTrack& st = g_slots[s];
    if (st.cur_hiac_anim != anim_id || force_restart) {
        native::wh_restart_animation(static_cast<s32>(w.addr()), static_cast<s32>(anim_id), kind);
        st.cur_hiac_anim = anim_id;
    } else if (w.anim_frames_left() <= 0) {
        native::wh_restart_animation(static_cast<s32>(w.addr()), static_cast<s32>(anim_id), kind);
    }
}

// Returns true when `w`'s facing angle (0=+Z, 1024=+X, 2048=-Z, 3072=-X) points generally along (dx, dz).
inline bool facing_toward(s32 facing_4096, float dx, float dz, float min_dot = 0.40f) {
    const float rad = static_cast<float>(facing_4096 & 0x0FFF) * (3.14159265f / 2048.0f);
    const float fx = std::sin(rad);
    const float fz = std::cos(rad);
    const float len = std::hypot(dx, dz);
    if (len < 1e-4f) return false;
    return ((fx * dx + fz * dz) / len) >= min_dot;
}

inline void reset_match_state() {
    g_dims = compute_active_dims();
    g_match_inited = true;
    g_qa_seeded = false;
    g_door_open = false;
    g_door_hits = 0;
    g_door_angle = 0.0f;
    g_door_vel = 0.0f;
    g_door_bounced = false;
    g_door_blast_t = 0.0f;
    g_break_sfx_cd = 0;
    g_breach_open = false;
    g_breach_hits = 0;
    g_breach_rattle = 0.0f;
    g_breach_left_open = false;
    g_breach_left_hits = 0;
    g_breach_left_rattle = 0.0f;
    g_breach_left_blast_t = 0.0f;
    g_breach_left_panel_slammed = false;
    native::arena_hiac_set_door_open(false);
    native::arena_hiac_set_breach_open(false);
    native::arena_hiac_set_breach_left_open(false);
    for (int i = 0; i < 4; ++i) {
        g_side_open[i] = false;
        g_side_rattle[i] = 0.0f;
        g_side_blast_t[i] = 0.0f;
        g_side_panel_slammed[i] = false;
        native::arena_hiac_set_side_panel_open(i, false);
        g_panel_hp[i] = kPanelMaxHp;
        g_panel_rattle[i] = 0.0f;
        g_wall_rattle[i] = 0.0f;
        g_pads[i].press_latch = 0u;
        native::arena_hiac_set_panel_broken(i, false);
    }
    for (int i = 0; i < kReplayRingLen; ++i) g_replay_ring[i].valid = false;
    g_in_replay = false;
    g_replay_cur_idx = 0;
    g_pending_replay_delay = 0;
    g_pending_replay_slot_a = -1;
    g_pending_replay_slot_b = -1;
    g_replay_cooldown = 0;
    for (int s = 0; s < kMaxSlots; ++s) {
        g_slots[s] = SlotTrack{};
        native::hiac_anim_set_slot(s, native::HiacAnimKind::kNone);
    }
    g_cam_blended = false;
    g_cam_w = 0.0f;
    g_cine_frames = 0;
    g_cine_slot = -1;
    g_cine_attacker = -1;
    g_cine_kind = 0;
    g_human_was_elevated = false;
    g_cpu_roof_chase_epoch = 0;
    g_cpu_roof_chase_wanted = true;
    std::fprintf(stderr, "[hiac] Hell in a Cell match initialized (venue=%d, scale=%s %.0fx%.0f Y=%.0f)\n",
                 static_cast<int>(nm::match_venue()), g_dims.wwe13_scale ? "WWE13" : "NM",
                 g_dims.half_w, g_dims.half_d, g_dims.roof_y);
}

inline void play_hiac_breakout_audio(int slot_hint, bool is_door = false) {
    if (is_door) {
        play_hiac_sfx(kSfxW13DoorImpact, kSfxCageCrash, 0x80, 0x80);
        play_hiac_sfx(kSfxW13ChainBreak, kSfxMetalRattle, 0x80, 0x80);
        play_hiac_sfx(kSfxW13DoorOpen, kSfxStructureSmash, 0x7C, 0x80);
    } else {
        play_hiac_sfx(kSfxW13CellBreak, kSfxStructureSmash, 0x80, 0x80);
        play_hiac_sfx(kSfxW13CageSlam, kSfxCageCrash, 0x80, 0x80);
    }
    native::aud_play_sound(kSfxHeavyCrash, 0x78, 0x80, 0, -1);
    const int cs = (slot_hint >= 0 && slot_hint < kMaxSlots && slot_present(slot_hint)) ? slot_hint : 0;
    if (slot_present(cs)) {
        native::gce_play_wrestler_sound(cs, kSfxCrowdPop);
    } else {
        native::aud_play_sound(kSfxCrowdPop, 0x80, 0x80, 0, -1);
    }
    native::aud_play_sound(kSfxCrowdRoar, 0x80, 0x80, 0, -1);
    g_break_sfx_cd = 2; // +2f staggered heavy ringing steel shear & clang!
}

inline void open_cell_door(const char* reason, bool explosive = false, int slot_hint = -1) {
    if (g_door_open) return;
    g_door_open = true;
    g_side_open[0] = true;
    g_side_rattle[0] = 1.0f;
    native::arena_hiac_set_door_open(true);
    g_wall_rattle[0] = 1.0f;
    if (explosive) {
        g_door_angle = 14.0f; // immediately bends/cracks open 14 deg on exact impact frame so door stays in front of victim!
        g_door_vel = 42.0f;
        g_door_bounced = false;
        g_door_blast_t = 0.01f;
        g_side_blast_t[0] = 0.01f;
        for (int i = 1; i < 4; ++i) g_wall_rattle[i] = std::max(g_wall_rattle[i], 0.85f);
        play_hiac_breakout_audio(slot_hint, true);
        native::util_start_arena_shake(42);
    } else {
        play_hiac_sfx(kSfxW13DoorOpen, kSfxCageCrash, 0x80, 0x80);
        native::aud_play_sound(kSfxCrowdPop, 0x80, 0x80, 0, -1);
        native::util_start_arena_shake(22);
    }
    native::comm_emit_event(comm::EV_HIAC_WALL_BREAK, -1, -1, 0);
    std::fprintf(stderr, "[hiac] Ramp-side Cell Door (+Z) %s (%s)\n",
                 explosive ? "BLASTED OPEN" : "broken open", reason);
}

inline void enter_hiac_knockdown(int s, s16 min_down_frames, s16 punishment_add, bool face_down = false, bool impact_jolt = false);

inline void open_cell_breach(int victim_slot, const char* reason) {
    if (g_breach_open) return;
    g_breach_open = true;
    g_side_open[2] = true;
    g_side_rattle[2] = 1.0f;
    g_side_blast_t[2] = 0.01f;
    g_side_panel_slammed[2] = false;
    g_breach_rattle = 1.0f;
    for (int i = 0; i < 4; ++i) g_wall_rattle[i] = (i == 2) ? 1.0f : std::max(g_wall_rattle[i], 0.78f);
    native::arena_hiac_set_breach_open(true);
    play_hiac_breakout_audio(victim_slot);
    native::comm_emit_event(comm::EV_HIAC_WALL_BREAK, -1, victim_slot, 1);
    native::util_start_arena_shake(42);
    if (victim_slot >= 0 && victim_slot < kMaxSlots && slot_present(victim_slot)) {
        auto w = wr(victim_slot);
        SlotTrack& st = g_slots[victim_slot];
        st.zone = SlotZone::OutsideCell;
        st.climb_cd = 30;
        const float bx = std::clamp(static_cast<float>(w.x()), g_dims.breach_x0 + 18.0f, g_dims.breach_x1 - 18.0f);
        const float out_z = -(g_dims.out_d + 46.0f);
        w.x() = bx; w.y() = 0.0f; w.z() = out_z;
        w.body_x() = bx; w.body_y() = 0.0f; w.body_z() = out_z;
        w.area_bits() = 4u;
        enter_hiac_knockdown(victim_slot, 180, 28, false);
    }
    std::fprintf(stderr, "[hiac] OMG! Commentary-side (-Z) Cell Wall Panel SMASHED OPEN (%s)!\n", reason);
}

inline void open_cell_breach_left(int victim_slot, const char* reason) {
    if (g_breach_left_open) return;
    g_breach_left_open = true;
    g_breach_left_rattle = 1.0f;
    g_breach_left_blast_t = 0.01f;
    g_breach_left_panel_slammed = false;
    g_side_rattle[2] = 1.0f;
    for (int i = 0; i < 4; ++i) g_wall_rattle[i] = (i == 2) ? 1.0f : std::max(g_wall_rattle[i], 0.78f);
    native::arena_hiac_set_breach_left_open(true);
    play_hiac_breakout_audio(victim_slot);
    native::comm_emit_event(comm::EV_HIAC_WALL_BREAK, -1, victim_slot, 4);
    native::util_start_arena_shake(42);
    if (victim_slot >= 0 && victim_slot < kMaxSlots && slot_present(victim_slot)) {
        auto w = wr(victim_slot);
        SlotTrack& st = g_slots[victim_slot];
        st.zone = SlotZone::OutsideCell;
        st.climb_cd = 30;
        const float bx = std::clamp(static_cast<float>(w.x()), -g_dims.breach_x1 + 18.0f, -g_dims.breach_x0 - 18.0f);
        const float out_z = -(g_dims.out_d + 46.0f);
        w.x() = bx; w.y() = 0.0f; w.z() = out_z;
        w.body_x() = bx; w.body_y() = 0.0f; w.body_z() = out_z;
        w.area_bits() = 4u;
        enter_hiac_knockdown(victim_slot, 180, 28, false);
    }
    std::fprintf(stderr, "[hiac] OMG! Commentary-side (-Z LEFT) Cell Wall Panel SMASHED OPEN (%s)!\n", reason);
}

inline void open_cell_side(int side, int victim_slot, const char* reason) {
    if (side == 0) { open_cell_door(reason, true, victim_slot); return; }
    if (side == 2) { open_cell_breach(victim_slot, reason); return; }
    if (side == 4) { open_cell_breach_left(victim_slot, reason); return; }
    if (side != 1 && side != 3) return;
    if (g_side_open[side]) return;
    g_side_open[side] = true;
    g_side_rattle[side] = 1.0f;
    g_side_blast_t[side] = 0.01f;
    g_side_panel_slammed[side] = false;
    for (int i = 0; i < 4; ++i) g_wall_rattle[i] = (i == side) ? 1.0f : std::max(g_wall_rattle[i], 0.78f);
    native::arena_hiac_set_side_panel_open(side, true);
    play_hiac_breakout_audio(victim_slot);
    native::util_start_arena_shake(42);
    native::comm_emit_event(comm::EV_HIAC_WALL_BREAK, -1, victim_slot, side);
    std::fprintf(stderr, "[hiac] OMG! %s Cell Wall Panel SMASHED OPEN (%s)!\n",
                 (side == 1) ? "+X Right" : "-X Left", reason);
}

inline void apply_hiac_damage(int s, s32 stam_loss, f32 body_dmg, int spirit_loss, bool danger_drop, s16 punishment_add = 0) {
    const auto w = wr(s);
    native::glc_add_to_stamina(P<void>(w.addr()), -stam_loss, 0);
    for (int bp = 0; bp < 5; ++bp) {
        native::wh_add_to_body_part_health(static_cast<s32>(w.addr()), bp, -body_dmg);
    }
    if (punishment_add > 0) {
        const int next_p = std::min<int>(30000, static_cast<int>(w.punishment_count()) + static_cast<int>(punishment_add));
        w.punishment_count() = static_cast<s16>(next_p);
    }
    if (spirit_loss > 0) {
        s16 sp = w.spirit();
        sp = static_cast<s16>(std::max<int>(0, static_cast<int>(sp) - spirit_loss));
        w.spirit() = sp;
        u8 mf = static_cast<u8>(w.meter_flags());
        if (danger_drop && !native::logic_always_special_applies(w.addr())) {
            mf = static_cast<u8>(mf & ~0x07u); // strip SPECIAL so gce_compute_down_time doesn't return 0!
        }
        w.meter_flags() = static_cast<u8>(mf | 0x30u);
        if (danger_drop && sp <= 20) {
            native::gea_update_spirit_meter(P<void>(w.addr()), 4u);
        }
    }
}

// Places a victim cleanly into WWF No Mercy's real lying-down knockdown state (0x31 = gla_wrestler_state_49_lying_on_mat,
// NEVER 0x30 = back_to_standing!) with substantial down_timer and mashable recovery so devastating HIAC falls keep
// victims laid out flat instead of popping straight back up.
inline void enter_hiac_knockdown(int s, s16 min_down_frames, s16 punishment_add, bool face_down, bool impact_jolt) {
    if (s < 0 || s >= kMaxSlots || !slot_present(s)) return;
    auto w = wr(s);
    if (punishment_add > 0) {
        const int next_p = std::min<int>(30000, static_cast<int>(w.punishment_count()) + static_cast<int>(punishment_add));
        w.punishment_count() = static_cast<s16>(next_p);
    }
    if (!native::logic_always_special_applies(w.addr())) {
        w.meter_flags() = static_cast<u8>(w.meter_flags() & ~0x07u);
    }
    w.grab_flags() = 0;
    w.break_flags() = 0u;
    w.flags_88() = 0u;
    w.flags_8a() = static_cast<u16>(w.flags_8a() & ~0x0200u);
    if (g_slots[s].zone == SlotZone::OutsideCell && (static_cast<u16>(w.area_bits()) & 0x40u) == 0u) {
        w.area_bits() = 4u;
        w.y() = 0.0f;
        w.body_y() = 0.0f;
    } else {
        const float floor_y = ((static_cast<u16>(w.area_bits()) & 1u) != 0u) ? kRingMatY : 0.0f;
        if (static_cast<float>(w.y()) < floor_y) {
            w.y() = floor_y;
            w.body_y() = floor_y;
        }
    }
    w.ended_pose() = static_cast<s8>(face_down ? 0x2F : 0x2E); // 0x2E = supine (0x324D), 0x2F = prone (0x324E)
    native::wh_change_state(static_cast<s32>(w.addr()), 0x31);
    w.phase() = 1u;
    w.down_timer() = min_down_frames;
    const u32 anim_id = face_down ? 0x324Eu : 0x324Du;
    native::ama_start_animation(static_cast<s32>(w.addr()), anim_id, 0);
    native::gcf_track_mash_presses(P<void>(w.addr()), 0, 0, 0);
    (void)impact_jolt;
}

// Plays WWF No Mercy's authentic grounded diving-attack victim reaction (state 0x63 = gwm_wrestler_state_99_lying_man_hit):
// Phase 1 selects tier-2 heavy recoil 0x3267 (supine) or 0x326A (prone) with kind=6, plays it to completion without
// being overwritten on frame 1 by state 0x31, and cleanly returns to lying state 0x31 with full down_timer!
inline void enter_hiac_lying_hit(int vic_slot, int atk_slot, s16 min_down_frames) {
    if (vic_slot < 0 || vic_slot >= kMaxSlots || !slot_present(vic_slot)) return;
    auto vw = wr(vic_slot);
    if (!native::logic_always_special_applies(vw.addr())) {
        vw.meter_flags() = static_cast<u8>(vw.meter_flags() & ~0x07u);
    }
    vw.grab_flags() = 0;
    vw.break_flags() = 0u;
    vw.flags_88() = 0u;
    // Preserve supine/prone bit (flags_8a & 1) so recoil matches body orientation; clear bit 0x10 of flags_80
    // so state 0x63 plays the authentic heavy mat-impact recoil (0x3265..0x326A) rather than a light stomp!
    vw.flags_8a() = static_cast<u16>(vw.flags_8a() & ~0x0200u);
    vw.flags_80() = static_cast<u16>((vw.flags_80() | 0x0009u) & ~0x0010u);
    if (g_slots[vic_slot].zone == SlotZone::OutsideCell && (static_cast<u16>(vw.area_bits()) & 0x40u) == 0u) {
        vw.area_bits() = 4u;
        vw.y() = 0.0f;
        vw.body_y() = 0.0f;
    } else {
        const float floor_y = ((static_cast<u16>(vw.area_bits()) & 1u) != 0u) ? kRingMatY : 0.0f;
        if (static_cast<float>(vw.y()) < floor_y) {
            vw.y() = floor_y;
            vw.body_y() = floor_y;
        }
    }
    if (atk_slot >= 0 && atk_slot < kMaxSlots && slot_present(atk_slot)) {
        vw.target_slot() = atk_slot;
        vw.link_slot() = atk_slot;
        native::wh_copy_move_to_other(P<void>(wr(atk_slot).addr()), P<void>(vw.addr()));
    }
    // Guarantee tier-2 heavy recoil (punishment_count >= 0x1F -> 0x3267 supine / 0x326A prone)
    if (vw.punishment_count() < 0x1F) vw.punishment_count() = 0x1F;
    native::wh_change_state(static_cast<s32>(vw.addr()), 0x63);
    vw.phase() = 1u; // skip Phase 0 double-damage (HIAC damage was already applied cleanly)
    vw.down_timer() = min_down_frames;
    native::gcf_track_mash_presses(P<void>(vw.addr()), 0, 0, 0);
}

// Cleanly clears any stale grapple tie-up state (0x51/0x52) before starting a scripted HIAC 2-man sequence
// so stock grapple/turn-toward logic can never fight facing or stall/abort the move.
inline void clear_grapple_state_for_hiac(int s) {
    if (s < 0 || s >= kMaxSlots || !slot_present(s)) return;
    auto w = wr(s);
    native::wh_change_state(static_cast<s32>(w.addr()), static_cast<s32>(nm::consts::WrestlerStateId::kIdle));
    w.grab_flags() = 0;
    w.break_flags() = 0u;
    w.flags_88() = 0u;
    w.flags_8a() = static_cast<u16>(w.flags_8a() & ~0x0200u);
    w.team_partner_slot() = -1;
    w.team_man_slot() = -1;
}

inline bool is_on_intact_announce_table(int s, int* out_table_idx = nullptr) {
    if (s < 0 || s >= kMaxSlots || !slot_present(s)) return false;
    if (arcade_arenas_no_table() || arena_without_table()) return false;
    const auto w = wr(s);
    const float wx = static_cast<float>(w.x());
    const float wy = static_cast<float>(w.y());
    const float wz = static_cast<float>(w.z());
    const float t1_lo = static_cast<float>(nm::consts::AnnounceTables::kTable1ColX - nm::consts::AnnounceTables::kColHalfWidth) - 10.0f;
    const float t2_hi = static_cast<float>(hiac_table2_col_x() + nm::consts::AnnounceTables::kColHalfWidth) + 10.0f;
    const bool ab_table = (static_cast<u16>(w.area_bits()) & 0x40u) != 0u;
    const bool pos_table = (g_slots[s].zone == SlotZone::OutsideCell) && (wy >= 65.0f) &&
                           (wz <= g_dims.table_front_z + 25.0f) && (wz >= g_dims.table_front_z - 165.0f) &&
                           (wx >= t1_lo && wx <= t2_hi);
    if (!ab_table && !pos_table) return false;
    const int tid = (wx < hiac_table_split_x()) ? 1 : 2;
    const bool intact = (tid == 1) ? ((nm::backstage_intact_bits() & 4u) != 0u) : native::table2_is_intact();
    if (!intact) return false;
    if (out_table_idx) *out_table_idx = tid;
    return true;
}

inline bool is_grounded_ringside_state(s32 st) {
    return st == 0x31 || st == 0x30 || st == 0x4F || (st >= 0x3A && st <= 0x4E);
}

inline bool has_intact_announce_table_at(float wx, float wz) {
    if (arcade_arenas_no_table() || arena_without_table()) return false;
    // Exact physical Announce Table footprints (Table 1: [-278,-52], Table 2: [t2_cx-113, t2_cx+113],
    // Z in [table_front_z - 150, table_front_z + 8]); excludes empty gap & front apron!
    if (wz > g_dims.table_front_z + 8.0f || wz < g_dims.table_front_z - 155.0f) return false;
    const float hw = static_cast<float>(nm::consts::AnnounceTables::kColHalfWidth) + 4.0f;
    const float t1_cx = static_cast<float>(nm::consts::AnnounceTables::kTable1ColX);
    const float t2_cx = static_cast<float>(hiac_table2_col_x());
    if (wx >= t1_cx - hw && wx <= t1_cx + hw && (nm::backstage_intact_bits() & 4u) != 0u) return true;
    if (wx >= t2_cx - hw && wx <= t2_cx + hw && native::table2_is_intact()) return true;
    return false;
}

// True when a wall-drop landing point (wx, wz) falls over (or onto the front edge of) an intact
// announce table. Outputs the table index (1 or 2) and a safe clamped standing point on the tabletop.
inline bool find_intact_table_landing(float wx, float wz, int& out_tid, float& out_tx, float& out_tz) {
    if (arcade_arenas_no_table() || arena_without_table()) return false;
    if (wz > g_dims.table_front_z + 16.0f || wz < g_dims.table_front_z - 165.0f) return false;
    const float hw = static_cast<float>(nm::consts::AnnounceTables::kColHalfWidth) + 6.0f;
    const float t1_cx = static_cast<float>(nm::consts::AnnounceTables::kTable1ColX);
    const float t2_cx = static_cast<float>(hiac_table2_col_x());
    int tid = 0;
    float cx = 0.0f;
    if ((nm::backstage_intact_bits() & 4u) != 0u && wx >= t1_cx - hw && wx <= t1_cx + hw) {
        tid = 1; cx = t1_cx;
    } else if (native::table2_is_intact() && wx >= t2_cx - hw && wx <= t2_cx + hw) {
        tid = 2; cx = t2_cx;
    }
    if (tid == 0) return false;
    out_tid = tid;
    out_tx = std::clamp(wx, cx - 92.0f, cx + 92.0f);
    out_tz = std::clamp(wz, g_dims.table_front_z - 125.0f, g_dims.table_front_z - 34.0f);
    return true;
}

// True when intact announce tables sit too close to the -Z outer Cell wall (< 68u clearance)
// for a CPU wrestler to walk between the tables and the -Z Cell wall to climb it.
inline bool neg_z_blocked_by_tables() {
    if (arcade_arenas_no_table() || arena_without_table()) return false;
    const bool t1_up = (nm::backstage_intact_bits() & 4u) != 0u;
    const bool t2_up = native::table2_is_intact();
    if (!t1_up && !t2_up) return false;
    const float gap = (-g_dims.out_d) - g_dims.table_front_z; // stock NM: -377 - (-455) = 78u (walkable!)
    return gap < 68.0f;
}

// True when world X falls inside (or within `pad` of) an intact announce table's horizontal span.
inline bool neg_z_x_blocked_by_table(float wx, float pad = 28.0f) {
    if (arcade_arenas_no_table() || arena_without_table()) return false;
    const float hw = static_cast<float>(nm::consts::AnnounceTables::kColHalfWidth) + pad;
    const float t1_cx = static_cast<float>(nm::consts::AnnounceTables::kTable1ColX);
    const float t2_cx = static_cast<float>(hiac_table2_col_x());
    if ((nm::backstage_intact_bits() & 4u) != 0u && wx >= t1_cx - hw && wx <= t1_cx + hw) return true;
    if (native::table2_is_intact() && wx >= t2_cx - hw && wx <= t2_cx + hw) return true;
    return false;
}

inline bool try_break_announce_table_at(float wx, float wz, int forced_table = 0) {
    if (arcade_arenas_no_table() || arena_without_table()) return false;
    // Strict physical contact test: a miss outside the tabletop footprint NEVER breaks a table remotely!
    if (wz > g_dims.table_front_z + 10.0f || wz < g_dims.table_front_z - 155.0f) return false;

    const float split_x = hiac_table_split_x();
    auto drop_table_riders = [&](int tid) {
        for (int s = 0; s < kMaxSlots; ++s) {
            if (!slot_present(s)) continue;
            auto ww = wr(s);
            const bool on_this = (static_cast<u16>(ww.area_bits()) & 0x40u) != 0u &&
                                 ((tid == 1 && static_cast<float>(ww.x()) < split_x) ||
                                  (tid == 2 && static_cast<float>(ww.x()) >= split_x));
            if (on_this) {
                ww.area_bits() = 4u;
                ww.y() = 0.0f;
                ww.body_y() = 0.0f;
                ww.zone_override() = 0u;
                if (g_slots[s].zone == SlotZone::InsideCell) {
                    g_slots[s].zone = SlotZone::OutsideCell;
                }
            }
        }
    };

    const float hw = static_cast<float>(nm::consts::AnnounceTables::kColHalfWidth) + 4.0f;
    const float t1_cx = static_cast<float>(nm::consts::AnnounceTables::kTable1ColX);
    const float t2_cx = static_cast<float>(hiac_table2_col_x());
    const bool hit_t1 = (wx >= t1_cx - hw && wx <= t1_cx + hw);
    const bool hit_t2 = (wx >= t2_cx - hw && wx <= t2_cx + hw);
    const bool want_t1 = hit_t1 && (forced_table == 0 || forced_table == 1);
    if (want_t1) {
        const u8 intact = nm::backstage_intact_bits();
        if ((intact & 4u) != 0u) {
            native::aud_play_menu_sound(kSfxTableBreak);
            native::table_break_start(0);
            nm::backstage_intact_bits() = static_cast<u8>(intact & 0xFBu);
            native::otf_relink_walls_for_broken_object(2);
            nm::match_event_bits() |= 0x40;
            drop_table_riders(1);
            native::comm_emit_event(comm::EV_TABLE, -1, -1, 1);
            std::fprintf(stderr, "[hiac] Announce Table 1 (left) SHATTERED by Cell Roof impact at (%.0f, %.0f)!\n", wx, wz);
            return true;
        }
    }
    const bool want_t2 = hit_t2 && (forced_table == 0 || forced_table == 2);
    if (want_t2) {
        if (native::table2_is_intact()) {
            native::aud_play_menu_sound(kSfxTableBreak);
            native::table2_break_start(0);
            native::arena_table2_relink_broken();
            nm::match_event_bits() |= 0x40;
            drop_table_riders(2);
            native::comm_emit_event(comm::EV_TABLE, -1, -1, 2);
            std::fprintf(stderr, "[hiac] Announce Table 2 (right) SHATTERED by Cell Roof impact at (%.0f, %.0f)!\n", wx, wz);
            return true;
        }
    }
    return false;
}

// Loads each wrestler's REAL assigned top-rope diving attack from their native moveset
// (mirroring gcf_pick_turnbuckle_move: 0x106/0x105/0x108 vs grounded, 0x101/0x100/0x107 vs standing)
// and populates SlotTrack's takeoff/mid-air/hit/miss animations (ZERO hardcoded 0x322B cage-wall hang!).
inline void load_assigned_roof_dive_move(int s, int tgt_slot, bool target_grounded) {
    SlotTrack& st = g_slots[s];
    auto w = wr(s);
    const u32 mi = static_cast<u32>(P<void>(w.match_info()).a);
    const u32 mbits = (mi >= nm::consts::Memory::kRdramMin && mi < nm::consts::Memory::kReadableEnd)
                          ? static_cast<u32>(nm::view::MatchInfoView(mi).move_bits())
                          : 0x1E0u;
    const s32 tgt_addr = (tgt_slot >= 0 && tgt_slot < kMaxSlots && slot_present(tgt_slot))
                             ? static_cast<s32>(wr(tgt_slot).addr())
                             : static_cast<s32>(w.addr());
    s32 move_idx = 0;
    if (target_grounded) {
        if (tgt_slot >= 0 && native::gam_special_move_available(static_cast<s32>(w.addr()), tgt_addr, 0x106) != 0) move_idx = 0x106;
        else if ((mbits & 0x40u) != 0u)  move_idx = 0x105;
        else if ((mbits & 0x100u) != 0u) move_idx = 0x108;
        else                             move_idx = 0x105;
    } else {
        if (tgt_slot >= 0 && native::gam_special_move_available(static_cast<s32>(w.addr()), tgt_addr, 0x101) != 0) move_idx = 0x101;
        else if ((mbits & 0x20u) != 0u)  move_idx = 0x100;
        else if ((mbits & 0x80u) != 0u)  move_idx = 0x107;
        else                             move_idx = 0x100;
    }

    native::gameplay_wrestler_set_move(static_cast<s32>(w.addr()), s, move_idx);
    const u32 mr_addr = static_cast<u32>(P<void>(w.move_record()).a);
    const u32 mr_flags = (mr_addr >= nm::consts::Memory::kRdramMin && mr_addr < nm::consts::Memory::kReadableEnd)
                             ? static_cast<u32>(nm::view::MoveRecordView(mr_addr).flags())
                             : 0u;
    s32 air_anim = native::movex_anim(P<void>(w.addr()), 0);
    if (air_anim <= 0) air_anim = static_cast<s32>(kAnimDiveMidAir);
    // Round 9 Item 6: Populate takeoff_frames & landing_frames from the live animation table BEFORE reading!
    native::movex_anim_details(static_cast<s32>(w.addr() + 0x2E8u), air_anim);

    // Stock WWF No Mercy top-rope move animation slots:
    //   - Grounded dives (0x105/0x106/0x108): who=0 air, who=1 (or 4 if flags&0x200) HIT, who=3 MISS!
    //     (who=2 is knees-up counter and must NEVER be used as the normal hit landing!)
    //   - Standing dives (0x100/0x101/0x107): only who=0 exists; use kAnimBigBumpLand / kAnimFallCrashLand on ground.
    s32 hit_anim = 0;
    s32 miss_anim = 0;
    if (target_grounded) {
        if ((mr_flags & 0x200u) != 0u) {
            // Pinning top-rope moves store the non-pinning impact rebound in who=4 (who=1 is a paired pin cover!)
            hit_anim = native::movex_anim(P<void>(w.addr()), 4);
            if (hit_anim <= 0) hit_anim = static_cast<s32>(kAnimBigBumpLand);
        } else {
            hit_anim = native::movex_anim(P<void>(w.addr()), 1);
        }
        miss_anim = native::movex_anim(P<void>(w.addr()), 3);
    }

    st.dive_anim_air    = static_cast<u32>(air_anim);
    st.dive_anim_hit    = (hit_anim > 0) ? static_cast<u32>(hit_anim) : kAnimBigBumpLand;
    st.dive_anim_miss   = (miss_anim > 0) ? static_cast<u32>(miss_anim) : kAnimFallCrashLand;
    st.dive_flip_facing = (mr_flags & 8u) != 0u;
    st.dive_is_standing = !target_grounded;
    st.dive_table_vic_slot = -1;
    const s32 alen = std::max<s32>(12, native::movex_anim_frames(air_anim));
    int tf = static_cast<int>(w.takeoff_frames());
    int lf = static_cast<int>(w.landing_frames());
    if (tf <= 0 || tf >= alen - 3) tf = std::max(3, alen / 4);
    if (lf <= tf + 1 || lf >= alen - 1) lf = std::clamp((alen * 3) / 4, tf + 2, std::max(tf + 2, alen - 2));
    st.dive_takeoff_f = tf;
    st.dive_land_f    = lf;
    st.dive_anim_len  = static_cast<int>(alen);
    st.dive_pose_hold = false;
    std::fprintf(stderr, "[hiac] Slot %d assigned roof dive move=0x%X (std=%d flip=%d) air=0x%X hit=0x%X miss=0x%X (takeoff=%d land=%d len=%d)\n",
                 s, unsigned(move_idx), st.dive_is_standing ? 1 : 0, st.dive_flip_facing ? 1 : 0,
                 unsigned(st.dive_anim_air), unsigned(st.dive_anim_hit),
                 unsigned(st.dive_anim_miss), tf, lf, int(alen));
}

inline void start_fall_through_roof(int s, int panel_idx, bool is_dive = false, int attacker_slot = -1) {
    SlotTrack& st = g_slots[s];
    const auto w = wr(s);
    float px0 = 0.0f, px1 = 0.0f, pz0 = 0.0f, pz1 = 0.0f;
    panel_bounds(panel_idx, px0, px1, pz0, pz1);
    const float pcx = 0.5f * (px0 + px1);
    const float pcz = 0.5f * (pz0 + pz1);
    if (!is_dive) {
        clear_grapple_state_for_hiac(s);
        clear_slot_replay_bit(s);
        if (attacker_slot >= 0) clear_slot_replay_bit(attacker_slot);
    } else {
        clear_slot_replay_bit(s);
    }
    st.zone = SlotZone::FallingThroughRoof;
    st.roof_hole_id = panel_idx;
    st.dive_fall = is_dive;
    st.fall_frames = 0;
    st.trans_frames = 0;
    st.roof_hit_cd = 60;
    st.cur_hiac_anim = 0u;
    if (!is_dive) {
        native::comm_emit_event(comm::EV_HIAC_ROOF_BREAK, attacker_slot, s, panel_idx);
    }

    if (is_dive) {
        // QA10 Item 11: Target actual in-ring opponent (prioritizing grounded then standing inside ring ropes)
        // and reuse their real assigned top-rope diving attack with exact ballistic flight!
        int best_opp = -1;
        bool opp_grounded = true;
        float best_d = 1e9f;
        float land_x = pcx, land_z = pcz;
        const float wx = static_cast<float>(w.x()), wz = static_cast<float>(w.z());
        for (int o = 0; o < kMaxSlots; ++o) {
            if (o == s || !slot_present(o) || g_slots[o].zone != SlotZone::InsideCell) continue;
            const auto ow = wr(o);
            if ((ow.area_bits() & 1u) == 0u) continue;
            const float ox = static_cast<float>(ow.x()), oz = static_cast<float>(ow.z());
            const bool gnd = is_grounded_ringside_state(static_cast<s32>(ow.state()));
            const float d = std::hypot(ox - pcx, oz - pcz) - (gnd ? 120.0f : 0.0f);
            if (d < best_d) {
                best_d = d; best_opp = o; opp_grounded = gnd;
                land_x = std::clamp(ox, -kRingHalf + 26.0f, kRingHalf - 26.0f);
                land_z = std::clamp(oz, -kRingHalf + 26.0f, kRingHalf - 26.0f);
            }
        }
        constexpr float kDiveGravity = 1.35f;
        st.lift_y = g_dims.roof_y;
        st.vy = 4.2f;
        const float drop_h = std::max(40.0f, g_dims.roof_y - kRingMatY);
        const float flight_t = (st.vy + std::sqrt(st.vy * st.vy + 2.0f * kDiveGravity * drop_h)) / kDiveGravity;
        st.dive_target_slot = best_opp;
        st.dive_land_y = kRingMatY;
        st.dive_total_frames = std::max(16, static_cast<int>(std::lround(flight_t)));
        st.vx = std::clamp((land_x - wx) / flight_t, -9.5f, 9.5f);
        st.vz = std::clamp((land_z - wz) / flight_t, -9.5f, 9.5f);
        st.roof_anim_variant = -1;
        load_assigned_roof_dive_move(s, best_opp, opp_grounded);
        if (std::hypot(land_x - wx, land_z - wz) > 6.0f) {
            s32 df = facing_from_vec(land_x - wx, land_z - wz);
            if (st.dive_flip_facing) df = (df + 2048) & 0x0FFF;
            w.facing() = df;
        }
        hiac_play_anim(s, st.dive_anim_air, 0, true);
    } else {
        // Pure native C++ 19-bone AKI Solo Roof Crash (01673, 100f @ 30Hz NM gravity, exact ring-mat slam at f=14)!
        // Pick crash_facing=2048 on +Z panels (and 0 on -Z panels) so landing stays cleanly inside ring center.
        const float ax = std::clamp(pcx, -kRingHalf + 48.0f, kRingHalf - 48.0f);
        const float az = std::clamp(pcz, -kRingHalf + 48.0f, kRingHalf - 48.0f);
        const s32 cf = (pcz >= 0.0f) ? 2048 : 0;
        float lx1 = 0.0f, lz1 = 0.0f;
        hiac_local_to_world_xz(cf, -35.1f, -54.3f, lx1, lz1);
        st.roof_anim_variant = 2;
        st.crash_facing = cf;
        st.throw_partner = -1;
        st.throw_is_attacker = false;
        st.lift_y = climb_top_y();
        st.trans_x0 = ax;
        st.trans_z0 = az;
        st.trans_x1 = std::clamp(ax + lx1, -kRingHalf + 24.0f, kRingHalf - 24.0f);
        st.trans_z1 = std::clamp(az + lz1, -kRingHalf + 24.0f, kRingHalf - 24.0f);
        st.trans_total = 100;
        w.x() = ax; w.y() = 0.0f; w.z() = az;
        w.body_x() = ax; w.body_y() = 0.0f; w.body_z() = az;
        w.facing() = cf;
        w.area_bits() = 4u;
        native::hiac_anim_set_slot(s, native::HiacAnimKind::kRoofCrashSolo);
        hiac_play_anim(s, native::kHiacCarrierRoofCrashSolo, 0, true);
        native::ringstage_pose(static_cast<s32>(w.addr()), 0, 0);
    }

    if (!is_dive) {
        play_hiac_sfx(kSfxW13CeilingFall, kSfxCageCrash, 0x80, 0x80);
    } else {
        native::aud_play_sound(kSfxCageCrash, 0x70, 0x80, 0, -1);
    }
    native::aud_play_sound(kSfxMetalImpact, 0x78, 0x80, 0, -1);
    native::aud_play_sound(kSfxCrowdPop, 0x80, 0x80, 0, -1);
    native::util_start_arena_shake(24);
    if (g_special_cams.load(std::memory_order_acquire)) {
        g_cine_frames = 128;
        g_cine_slot = s;
        g_cine_attacker = attacker_slot;
        g_cine_kind = 1;
    }
    std::fprintf(stderr, "[hiac] Slot %d %s THROUGH roof panel %d!\n", s, is_dive ? "diving" : "crashing (01673 C++)", panel_idx);
}

inline void start_two_man_roof_crash(int atk_slot, int vic_slot, int panel_idx) {
    if (atk_slot < 0 || atk_slot >= kMaxSlots || vic_slot < 0 || vic_slot >= kMaxSlots || atk_slot == vic_slot) return;
    if (!slot_present(atk_slot) || !slot_present(vic_slot)) return;
    float px0 = 0.0f, px1 = 0.0f, pz0 = 0.0f, pz1 = 0.0f;
    panel_bounds(panel_idx, px0, px1, pz0, pz1);
    const float pcx = 0.5f * (px0 + px1);
    const float pcz = 0.5f * (pz0 + pz1);
    const float ax = std::clamp(pcx, -kRingHalf + 56.0f, kRingHalf - 56.0f);
    const float az = std::clamp(pcz, -kRingHalf + 56.0f, kRingHalf - 56.0f);

    // Round 9 Item 13: Pick the best of all 4 cardinal crash facings so BOTH attacker & victim land
    // cleanly inside the ring ropes with guaranteed >= 120u separation (ZERO model overlap on any panel!).
    const s32 cands[4] = { 0, 1024, 2048, 3072 };
    s32 cf = (pcz >= 0.0f) ? 2048 : 0;
    float best_score = -1e9f;
    float best_ax1 = ax, best_az1 = az, best_vx1 = ax, best_vz1 = az;
    constexpr float kLim = kRingHalf - 24.0f;
    for (s32 cand : cands) {
        float adx = 0.0f, adz = 0.0f, vdx = 0.0f, vdz = 0.0f;
        hiac_local_to_world_xz(cand,  50.4f, -148.0f, adx, adz);
        hiac_local_to_world_xz(cand, -45.5f,  -54.3f, vdx, vdz);
        const float raw_ax = ax + adx, raw_az = az + adz;
        const float raw_vx = ax + vdx, raw_vz = az + vdz;
        const float c_ax = std::clamp(raw_ax, -kLim, kLim), c_az = std::clamp(raw_az, -kLim, kLim);
        const float c_vx = std::clamp(raw_vx, -kLim, kLim), c_vz = std::clamp(raw_vz, -kLim, kLim);
        const float sep = std::hypot(c_ax - c_vx, c_az - c_vz);
        const float clip_pen = std::fabs(raw_ax - c_ax) + std::fabs(raw_az - c_az) +
                               std::fabs(raw_vx - c_vx) + std::fabs(raw_vz - c_vz);
        const float score = sep - clip_pen * 1.5f;
        if (score > best_score) {
            best_score = score;
            cf = cand;
            best_ax1 = c_ax; best_az1 = c_az;
            best_vx1 = c_vx; best_vz1 = c_vz;
        }
    }
    // Enforce >= 115u final grounded separation even if clamped against a ring corner.
    {
        const float dx = best_ax1 - best_vx1, dz = best_az1 - best_vz1;
        const float d = std::hypot(dx, dz);
        if (d < 115.0f && d > 1e-3f) {
            const float push = (115.0f - d);
            best_ax1 = std::clamp(best_ax1 + (dx / d) * push, -kLim, kLim);
            best_az1 = std::clamp(best_az1 + (dz / d) * push, -kLim, kLim);
        }
    }
    clear_grapple_state_for_hiac(atk_slot);
    clear_grapple_state_for_hiac(vic_slot);
    clear_slot_replay_bit(atk_slot);
    clear_slot_replay_bit(vic_slot);
    native::comm_emit_event(comm::EV_HIAC_ROOF_BREAK, atk_slot, vic_slot, panel_idx);
    auto setup = [&](int slot, bool is_atk, float x1, float z1) {
        SlotTrack& st = g_slots[slot];
        auto w = wr(slot);
        st.zone = SlotZone::FallingThroughRoof;
        st.roof_hole_id = panel_idx;
        st.dive_fall = false;
        st.roof_anim_variant = is_atk ? 3 : 4;
        st.crash_facing = cf;
        st.throw_is_attacker = is_atk;
        st.throw_partner = is_atk ? vic_slot : atk_slot;
        st.started_this_tick = true;
        st.lift_y = climb_top_y();
        st.trans_x0 = ax; st.trans_z0 = az;
        st.trans_x1 = x1;
        st.trans_z1 = z1;
        st.trans_frames = 0; st.trans_total = 130;
        st.fall_frames = 0; st.roof_hit_cd = 60;
        st.cur_hiac_anim = 0u;
        w.x() = ax; w.y() = 0.0f; w.z() = az;
        w.body_x() = ax; w.body_y() = 0.0f; w.body_z() = az;
        w.facing() = cf;
        w.area_bits() = 4u;
        native::hiac_anim_set_slot(slot, is_atk ? native::HiacAnimKind::kRoofCrash2Atk
                                                : native::HiacAnimKind::kRoofCrash2Vic);
        hiac_play_anim(slot, is_atk ? native::kHiacCarrierRoofCrash2Atk : native::kHiacCarrierRoofCrash2Vic, 0, true);
        native::ringstage_pose(static_cast<s32>(w.addr()), 0, 0);
    };
    setup(atk_slot, true,  best_ax1, best_az1);
    setup(vic_slot, false, best_vx1, best_vz1);

    play_hiac_sfx(kSfxW13CeilingFall, kSfxCageCrash, 0x80, 0x80);
    native::aud_play_sound(kSfxMetalImpact, 0x78, 0x80, 0, -1);
    native::aud_play_sound(kSfxCrowdPop, 0x80, 0x80, 0, -1);
    native::util_start_arena_shake(28);
    if (g_special_cams.load(std::memory_order_acquire)) {
        g_cine_frames = 148;
        g_cine_slot = vic_slot;
        g_cine_attacker = atk_slot;
        g_cine_kind = 1;
    }
    std::fprintf(stderr, "[hiac] TWO-MAN Roof Crash (01674 C++) through panel %d (atk=%d, vic=%d)!\n", panel_idx, atk_slot, vic_slot);
}

inline void start_controlled_hole_descent(int s, int panel_idx, bool prefer_hang = false) {
    SlotTrack& st = g_slots[s];
    const auto w = wr(s);
    const float wx = static_cast<float>(w.x());
    const float wz = static_cast<float>(w.z());

    // Exact solid steel rim coordinates of broken roof panel `panel_idx`:
    float hx0 = 0.0f, hx1 = 0.0f, hz0 = 0.0f, hz1 = 0.0f;
    panel_bounds(panel_idx, hx0, hx1, hz0, hz1);

    // QA10 Item 3: Pick the solid-deck rim the wrestler is actually standing beside!
    // In kRoofDropRimCtrls (82f, hit_f=66), local_x = 0 is the exact steel rim:
    //   * local_x > 0 = SOLID roof deck (Y >= +90, approach + crouch)
    //   * local_x < 0 = OPEN HOLE void (legs lower feet-first -> rim hang -> drop straight down at local_x = -32, local_z = 0!)
    //   * ZERO bone ever enters local_x > 0, Y < +90 -> mathematically ZERO clipping into intact panels!
    auto edge_has_solid_outside = [&](int e) -> bool {
        if (e == 0) return (panel_idx & 1) != 0 || g_panel_hp[panel_idx | 1] != 0u;
        if (e == 1) return (panel_idx & 1) == 0 || g_panel_hp[panel_idx & ~1] != 0u;
        if (e == 2) return (panel_idx & 2) != 0 || g_panel_hp[panel_idx | 2] != 0u;
        return (panel_idx & 2) == 0 || g_panel_hp[panel_idx & ~2] != 0u;
    };
    const float edist[4] = {
        std::fabs(wx - hx1) + (edge_has_solid_outside(0) ? 0.0f : 400.0f) + ((wx < hx1 - 24.0f) ? 240.0f : 0.0f),
        std::fabs(wx - hx0) + (edge_has_solid_outside(1) ? 0.0f : 400.0f) + ((wx > hx0 + 24.0f) ? 240.0f : 0.0f),
        std::fabs(wz - hz1) + (edge_has_solid_outside(2) ? 0.0f : 400.0f) + ((wz < hz1 - 24.0f) ? 240.0f : 0.0f),
        std::fabs(wz - hz0) + (edge_has_solid_outside(3) ? 0.0f : 400.0f) + ((wz > hz0 + 24.0f) ? 240.0f : 0.0f),
    };
    int best_e = 0;
    for (int e = 1; e < 4; ++e) if (edist[e] < edist[best_e]) best_e = e;

    // Authentic WWE '12/'13 01672 Voluntary Roof-Hole Climb-Down (90f / 46 kf, release f=58, ring-mat touchdown f=74):
    //   * local_z = 0 is the exact steel rim; +local_z = SOLID roof deck; -local_z = OPEN HOLE void.
    //   * hiac_local_to_world_xz: wx = c*lx - s*lz, wz = -s*lx - c*lz  =>  +lz maps to (-s, -c), -lz maps to (+s, +c).
    float ax = 0.0f, az = 0.0f;
    s32 dfac = 0;
    constexpr float kRimNear = 36.0f;
    constexpr float kRimDrift = 56.0f; // accommodates +30.3u lateral landing offset cleanly inside the open hole
    if (best_e == 0) {
        // +X solid rim (+lz -> +X, -lz -> -X hole; +lx -> +Z)
        ax = hx1; az = std::clamp(wz, hz0 + kRimNear, hz1 - kRimDrift); dfac = 3072;
    } else if (best_e == 1) {
        // -X solid rim (+lz -> -X, -lz -> +X hole; +lx -> -Z)
        ax = hx0; az = std::clamp(wz, hz0 + kRimDrift, hz1 - kRimNear); dfac = 1024;
    } else if (best_e == 2) {
        // +Z solid rim (+lz -> +Z, -lz -> -Z hole; +lx -> -X)
        ax = std::clamp(wx, hx0 + kRimDrift, hx1 - kRimNear); az = hz1; dfac = 2048;
    } else {
        // -Z solid rim (+lz -> -Z, -lz -> +Z hole; +lx -> +X)
        ax = std::clamp(wx, hx0 + kRimNear, hx1 - kRimDrift); az = hz0; dfac = 0;
    }

    constexpr float kF0Lx  =   0.0f;
    constexpr float kF0Lz  = +28.6f; // frame-0 pelvis on solid roof deck
    constexpr float kEndLx = +30.3f;
    constexpr float kEndLz = -72.6f; // frame-89 standing pelvis inside open hole on ring mat
    float land_dx = 0.0f, land_dz = 0.0f;
    hiac_local_to_world_xz(dfac, kEndLx, kEndLz, land_dx, land_dz);
    const float land_x = ax + land_dx;
    const float land_z = az + land_dz;

    // Start anchor so frame-0 pelvis matches wrestler's live (wx, wz) cleanly,
    // easing smoothly onto the exact steel rim (ax, az) over the first 8 frames while STILL ABOVE roof_y!
    float f0_dx = 0.0f, f0_dz = 0.0f;
    hiac_local_to_world_xz(dfac, kF0Lx, kF0Lz, f0_dx, f0_dz);
    const float start_ax = wx - f0_dx;
    const float start_az = wz - f0_dz;

    st.zone = SlotZone::DescendingRoofHole;
    clear_slot_replay_bit(s);
    st.roof_hole_id = panel_idx;
    st.roof_anim_variant = prefer_hang ? 1 : 0;
    st.descent_facing = dfac;
    st.lift_y = climb_top_y();
    st.trans_start_x = start_ax; st.trans_start_z = start_az;
    st.trans_x0 = ax; st.trans_z0 = az;
    st.trans_x1 = std::clamp(land_x, -kRingHalf + 24.0f, kRingHalf - 24.0f);
    st.trans_z1 = std::clamp(land_z, -kRingHalf + 24.0f, kRingHalf - 24.0f);
    st.trans_frames = 0;
    st.trans_total = 90;
    st.throw_fx_flags = 0u;
    st.cur_hiac_anim = 0u;
    w.x() = start_ax; w.y() = 0.0f; w.z() = start_az;
    w.body_x() = start_ax; w.body_y() = 0.0f; w.body_z() = start_az;
    w.facing() = dfac;
    w.area_bits() = 4u;
    native::wh_change_state(static_cast<s32>(w.addr()), static_cast<s32>(nm::consts::WrestlerStateId::kIdle));
    native::hiac_anim_set_slot(s, prefer_hang ? native::HiacAnimKind::kRoofDropHang
                                              : native::HiacAnimKind::kRoofDropStand);
    hiac_play_anim(s, prefer_hang ? native::kHiacCarrierRoofDropHang : native::kHiacCarrierRoofDropStand, 0, true);
    native::ringstage_pose(static_cast<s32>(w.addr()), 0, 0);
    native::aud_play_sound(kSfxCageCrash, 0x58, 0x80, 0, -1);
    std::fprintf(stderr, "[hiac] Slot %d WWE13 01672 roof-hole climb-down edge %d of hole %d at (%.0f, %.0f, fac=%d) (90f C++)\n",
                 s, best_e, panel_idx, ax, az, dfac);
}

// Pure native C++ 19-bone AKI Throw Off Cell #6 (60355 Strike/Boot Off, 120f paired Attacker + Victim):
// The ONLY way to throw an opponent off the top of the Cell (for now). Clears stale grapple state cleanly,
// synchronizes both slots identically, and tracks the full fall & floor/table impact on camera!
inline bool start_throw_off_cell_6(int atk_slot, int vic_slot, int edge_w) {
    if (atk_slot < 0 || atk_slot >= kMaxSlots || vic_slot < 0 || vic_slot >= kMaxSlots || atk_slot == vic_slot) return false;
    if (!slot_present(atk_slot) || !slot_present(vic_slot)) return false;
    SlotTrack& ast = g_slots[atk_slot];
    SlotTrack& vst = g_slots[vic_slot];
    if (ast.zone != SlotZone::OnRoof || vst.zone != SlotZone::OnRoof) return false;
    clear_slot_replay_bit(atk_slot);
    clear_slot_replay_bit(vic_slot);
    native::comm_emit_event(comm::EV_HIAC_THROW_OFF, atk_slot, vic_slot, edge_w);

    const auto vw = wr(vic_slot);
    const float vx = static_cast<float>(vw.x());
    const float vz = static_cast<float>(vw.z());

    // Compute exact roof-edge anchor & local->world mapping (per arcade_bones.cpp) for all 4 roof edges:
    //   60355 Attacker end local: (+17.5, +172.3, -21.5)  (stays ON roof)
    //   60355 Victim   end local: ( -4.4, -366.0,+191.1)  (lands OFF Cell on outside floor)
    float ax0 = 0.0f, az0 = 0.0f;
    float dx_e = 0.0f, dz_e = 0.0f;
    s32 edge_facing = 0;
    auto local_to_world = [&](float lx, float lz, float& wx, float& wz) {
        if (edge_w == 2)      { wx = ax0 + lx; wz = az0 - lz; } // -Z outward (facing=0)
        else if (edge_w == 0) { wx = ax0 - lx; wz = az0 + lz; } // +Z outward (facing=2048)
        else if (edge_w == 1) { wx = ax0 + lz; wz = az0 + lx; } // +X outward (facing=3072)
        else                  { wx = ax0 - lz; wz = az0 - lx; } // -X outward (facing=1024)
    };

    if (edge_w == 2) {
        ax0 = std::clamp(vx, -roof_rim_x() + 36.0f, roof_rim_x() - 36.0f);
        az0 = -g_dims.half_d; dx_e = 0.0f; dz_e = -1.0f; edge_facing = 0;
    } else if (edge_w == 0) {
        ax0 = std::clamp(vx, -roof_rim_x() + 36.0f, roof_rim_x() - 36.0f);
        az0 =  g_dims.half_d_pos; dx_e = 0.0f; dz_e =  1.0f; edge_facing = 2048;
    } else if (edge_w == 1) {
        ax0 =  g_dims.half_w;
        az0 = std::clamp(vz, -roof_rim_z() + 36.0f, roof_rim_z_pos() - 36.0f);
        dx_e = 1.0f; dz_e = 0.0f; edge_facing = 3072;
    } else {
        ax0 = -g_dims.half_w;
        az0 = std::clamp(vz, -roof_rim_z() + 36.0f, roof_rim_z_pos() - 36.0f);
        dx_e = -1.0f; dz_e = 0.0f; edge_facing = 1024;
    }

    float atk_x1 = 0.0f, atk_z1 = 0.0f, vic_x1_raw = 0.0f, vic_z1_raw = 0.0f;
    local_to_world(17.5f, -21.5f, atk_x1, atk_z1);
    local_to_world(-4.4f, 191.1f, vic_x1_raw, vic_z1_raw);
    atk_x1 = std::clamp(atk_x1, -roof_rim_x(), roof_rim_x());
    atk_z1 = std::clamp(atk_z1, -roof_rim_z(), roof_rim_z_pos());
    // In WWE '12 / WWE '13 arenas (g_dims.wwe13_scale), ringside is wide enough for the full WWE '13 throw distance
    // (+191u outward, 510u drop). On tight Stock NM / Revenge / AKI side walls, clamp safely inside the barricade and
    // ease the delta smoothly during the fall so there is zero barricade clip and zero frame-120 snap-back!
    float vic_x1 = std::clamp(vic_x1_raw, -(g_dims.outer_max_x - 20.0f), g_dims.outer_max_x - 20.0f);
    float vic_z1 = std::clamp(vic_z1_raw, g_dims.outer_min_z + 20.0f, outer_z_max_at(vic_x1) - 20.0f);
    // On the -Z commentary side, if an intact announce table sits below the launch point (within 145u of its center),
    // smoothly guide the throw trajectory onto the dead center of that table so the victim crashes cleanly THROUGH it!
    if (edge_w == 2 && !arcade_arenas_no_table() && !arena_without_table()) {
        const bool t1_ok = (nm::backstage_intact_bits() & 4u) != 0u;
        const bool t2_ok = native::table2_is_intact();
        float best_tcx = 0.0f;
        float best_td = 145.0f;
        if (t1_ok && std::fabs(vic_x1_raw - (-165.0f)) < best_td) { best_td = std::fabs(vic_x1_raw - (-165.0f)); best_tcx = -165.0f; }
        if (t2_ok && std::fabs(vic_x1_raw - ( 165.0f)) < best_td) { best_td = std::fabs(vic_x1_raw - ( 165.0f)); best_tcx =  165.0f; }
        if (best_tcx != 0.0f) {
            vic_x1 = std::clamp(vic_x1_raw, best_tcx - 32.0f, best_tcx + 32.0f);
            vic_z1 = std::clamp(g_dims.table_front_z - 72.0f, g_dims.outer_min_z + 24.0f, -out_min_z() - 32.0f);
        }
    }

    // Capture live world positions & facings BEFORE clearing grapple state, then smoothly orbit BOTH
    // wrestlers around their shared midpoint along the shortest angular arc in SlotZone::RoofThrowAlign
    // so Attacker NEVER snaps or crosses through Victim before the f=10..12 boot kick!
    const auto aw_live = wr(atk_slot);
    const float live_ax = static_cast<float>(aw_live.x()), live_az = static_cast<float>(aw_live.z());
    const float live_vx = vx, live_vz = vz;
    const s32 atk_live_fac = aw_live.facing();
    const s32 vic_live_fac = vw.facing();
    float atk_f0_dx = 0.0f, atk_f0_dz = 0.0f, vic_f0_dx = 0.0f, vic_f0_dz = 0.0f;
    hiac_local_to_world_xz(edge_facing,  25.6f, -118.1f, atk_f0_dx, atk_f0_dz);
    hiac_local_to_world_xz(edge_facing, -15.2f,  -19.2f, vic_f0_dx, vic_f0_dz);
    const float atk_w0x = ax0 + atk_f0_dx, atk_w0z = az0 + atk_f0_dz;
    const float vic_w0x = ax0 + vic_f0_dx, vic_w0z = az0 + vic_f0_dz;
    // Exact upright standing facings facing one another at frame-0 of kThrowOff6 (so Attacker stays
    // upright facing Victim during RoofThrowAlign and NEVER pitches face-down or spins 180 deg!).
    const s32 atk_stand_fac1 = facing_from_vec(vic_w0x - atk_w0x, vic_w0z - atk_w0z);
    const s32 vic_stand_fac1 = facing_from_vec(atk_w0x - vic_w0x, atk_w0z - vic_w0z);

    const float mid0x = 0.5f * (live_ax + live_vx), mid0z = 0.5f * (live_az + live_vz);
    const float mid1x = 0.5f * (atk_w0x + vic_w0x), mid1z = 0.5f * (atk_w0z + vic_w0z);
    const float dv0x = live_vx - live_ax, dv0z = live_vz - live_az;
    const float dv1x = vic_w0x - atk_w0x, dv1z = vic_w0z - atk_w0z;
    const float rad0 = std::max(26.0f, 0.5f * std::hypot(dv0x, dv0z));
    const float rad1 = std::max(26.0f, 0.5f * std::hypot(dv1x, dv1z));
    const float ang0 = std::atan2(dv0x, dv0z);
    const float ang1 = std::atan2(dv1x, dv1z);
    float dang = ang1 - ang0;
    constexpr float kPi = 3.14159265f;
    while (dang >  kPi) dang -= 2.0f * kPi;
    while (dang < -kPi) dang += 2.0f * kPi;
    const int align_frames = std::clamp(static_cast<int>(std::lround(6.0f + std::fabs(dang) * (8.0f / kPi))), 6, 14);

    ast.edge_teeter_phase = -1; ast.edge_teeter_wall = -1;
    vst.edge_teeter_phase = -1; vst.edge_teeter_wall = -1;

    clear_grapple_state_for_hiac(atk_slot);
    clear_grapple_state_for_hiac(vic_slot);
    clear_slot_replay_bit(atk_slot);
    clear_slot_replay_bit(vic_slot);

    auto init_align = [&](int slot, SlotTrack& st, bool is_atk, s32 fac0, s32 stand_fac1, float x1, float z1, float xm, float zm) {
        auto w = wr(slot);
        st.zone = SlotZone::RoofThrowAlign;
        st.throw_is_attacker = is_atk;
        st.throw_partner = is_atk ? vic_slot : atk_slot;
        st.throw_edge_wall = edge_w;
        st.throw_dx = dx_e; st.throw_dz = dz_e;
        st.started_this_tick = true;
        st.lift_y = g_dims.roof_y;
        st.align_mid_x0 = mid0x; st.align_mid_z0 = mid0z;
        st.align_mid_x1 = mid1x; st.align_mid_z1 = mid1z;
        st.align_ang0 = ang0;    st.align_dang = dang;
        st.align_rad0 = rad0;    st.align_rad1 = rad1;
        st.align_fac0 = fac0;    st.align_fac1 = edge_facing;
        st.align_stand_fac1 = stand_fac1;
        st.align_atk_x1 = atk_x1; st.align_atk_z1 = atk_z1;
        st.align_vic_x1 = vic_x1; st.align_vic_z1 = vic_z1;
        st.trans_start_x = ax0; st.trans_start_z = az0;
        st.trans_x0 = ax0; st.trans_z0 = az0;
        st.trans_xm = xm;  st.trans_zm = zm;
        st.trans_x1 = x1;  st.trans_z1 = z1;
        st.trans_frames = 0; st.trans_total = align_frames;
        st.impact_freeze = 0;
        st.table_crash_ticks = 0;
        st.table_crash_hold = false;
        st.table_hit_pending = false;
        st.table_broke = false;
        st.cur_hiac_anim = 0u;
        w.y() = 0.0f; w.body_y() = 0.0f;
        w.area_bits() = 4u;
        native::hiac_anim_set_slot(slot, native::HiacAnimKind::kNone);
        // Always stay upright in combat stance (0x31C9) during the brief orbit into throw alignment
        // (NEVER 0x2ED4, which is a face-plant dive animation!).
        hiac_play_anim(slot, kAnimStandIdle, 0, true);
        native::ringstage_pose(static_cast<s32>(w.addr()), 0, 0);
    };
    init_align(atk_slot, ast, true,  atk_live_fac, atk_stand_fac1, atk_x1, atk_z1, 0.0f, 0.0f);
    init_align(vic_slot, vst, false, vic_live_fac, vic_stand_fac1, vic_x1, vic_z1, vic_x1 - vic_x1_raw, vic_z1 - vic_z1_raw);

    native::aud_play_sound(kSfxMetalRattle, 0x58, 0x80, 0, -1);
    if (g_special_cams.load(std::memory_order_acquire)) {
        g_cine_frames = 152 + align_frames;
        g_cine_slot = vic_slot;
        g_cine_attacker = atk_slot;
        g_cine_kind = 2;
    }
    std::fprintf(stderr, "[hiac] Throw Off Cell #6 align (%df orbit, dang=%.1f deg): atk=%d -> vic=%d off wall %d!\n",
                 align_frames, dang * (180.0f / kPi), atk_slot, vic_slot, edge_w);
    return true;
}

struct RoofDiveTarget {
    int slot = -1;
    int table_idx = 0; // 0 = floor, 1 = Table 1, 2 = Table 2
    float tx = 0.0f;
    float ty = 0.0f;
    float tz = 0.0f;
    bool grounded = false;
};

// Finds the best ringside target for a roof diving attack, strictly prioritizing:
//   1) Grounded opponent laid out on EITHER intact announce table (Table 1 or Table 2)
//   2) Standing opponent on EITHER intact announce table
//   3) Grounded opponent on the ringside floor reachable from the launch edge
//   4) Standing opponent on the ringside floor reachable from the launch edge
inline RoofDiveTarget find_roof_dive_target(int diver_slot, float dir_x, float dir_z) {
    RoofDiveTarget best{};
    int best_tier = 99;
    float best_dist = 1e9f;
    const auto dw = wr(diver_slot);
    const float dx0 = static_cast<float>(dw.x());
    const float dz0 = static_cast<float>(dw.z());
    const bool launching_table_side = (dir_z < -0.5f);

    for (int o = 0; o < kMaxSlots; ++o) {
        if (o == diver_slot || !slot_present(o)) continue;
        const auto ow = wr(o);
        const bool on_tbl = is_on_intact_announce_table(o, nullptr);
        const SlotZone oz_zone = g_slots[o].zone;
        const bool landed_throw = (oz_zone == SlotZone::RoofThrowSetup && static_cast<u16>(ow.anim_frame()) >= 88u);
        const bool valid_outside = (oz_zone == SlotZone::OutsideCell || oz_zone == SlotZone::CrashLanding ||
                                    oz_zone == SlotZone::CrashingThroughWall || landed_throw);
        if (!on_tbl && !valid_outside) continue;

        float ox = static_cast<float>(ow.x());
        float oz = static_cast<float>(ow.z());
        // For victims mid-settle (e.g. just landed from throw/crash), read live Bone-1 world pelvis X/Z so aim is exact!
        float obx = 0.0f, oby = 0.0f, obz = 0.0f;
        if ((landed_throw || oz_zone == SlotZone::CrashLanding) && read_bone1_world_pos(o, obx, oby, obz)) {
            ox = obx; oz = obz;
        }
        const float dist = std::hypot(ox - dx0, oz - dz0);
        const bool grounded = is_grounded_ringside_state(static_cast<s32>(ow.state())) ||
                              oz_zone == SlotZone::CrashLanding || landed_throw;

        int tid = 0;
        if (on_tbl) {
            is_on_intact_announce_table(o, &tid);
            // Allow diving onto an intact announce table when aligned along the -Z edge within realistic leap range
            // (covers both Stock NM and deeper WWE '13 table_dz=-165!).
            if (!launching_table_side || std::fabs(ox - dx0) > 260.0f || dist > 460.0f) continue;
            const int tier = grounded ? 1 : 2;
            if (tier < best_tier || (tier == best_tier && dist < best_dist)) {
                best_tier = tier;
                best_dist = dist;
                best.slot = o;
                best.table_idx = tid;
                const float tcx = (tid == 1) ? static_cast<float>(nm::consts::AnnounceTables::kTable1ColX)
                                             : static_cast<float>(hiac_table2_col_x());
                best.tx = std::clamp(ox, tcx - 72.0f, tcx + 72.0f);
                best.ty = kRingMatY;
                best.tz = std::clamp(oz, g_dims.table_front_z - 125.0f, g_dims.table_front_z - 25.0f);
                best.grounded = grounded;
            }
            continue;
        }

        // Ringside floor opponent: must be on the launch side, within a realistic lateral aim cone (<= 220u),
        // and within jump range (<= 440u, covering WWE '13 -Z ringside depth while genuinely missing far-side dives!).
        const float rel_x = ox - dx0;
        const float rel_z = oz - dz0;
        const float proj = rel_x * dir_x + rel_z * dir_z;
        const float lat  = std::fabs(rel_x * (-dir_z) + rel_z * dir_x);
        if (proj < 10.0f || lat > 220.0f || dist > 440.0f) continue;
        const int tier = grounded ? 3 : 4;
        if (tier < best_tier || (tier == best_tier && dist < best_dist)) {
            best_tier = tier;
            best_dist = dist;
            best.slot = o;
            best.table_idx = 0;
            best.tx = std::clamp(ox, -(g_dims.outer_max_x - 28.0f), g_dims.outer_max_x - 28.0f);
            best.ty = 0.0f;
            best.tz = std::clamp(oz, g_dims.outer_min_z + 28.0f, g_dims.outer_max_z - 28.0f);
            best.grounded = grounded;
        }
    }
    return best;
}

inline void start_fall_off_cell(int s, float dir_x, float dir_z, bool is_dive = false, int attacker_slot = -1) {
    SlotTrack& st = g_slots[s];
    auto w = wr(s);
    const float len = std::sqrt(dir_x * dir_x + dir_z * dir_z);
    if (len > 1e-4f) { dir_x /= len; dir_z /= len; }
    else { dir_x = 0.0f; dir_z = -1.0f; }

    // Determine cardinal outward normal of the launch wall so cameras ALWAYS stay outside the Cell mesh.
    float wall_dx = 0.0f, wall_dz = 0.0f;
    if (std::fabs(dir_z) >= std::fabs(dir_x)) wall_dz = (dir_z >= 0.0f) ? 1.0f : -1.0f;
    else                                      wall_dx = (dir_x >= 0.0f) ? 1.0f : -1.0f;

    const float wx = static_cast<float>(w.x());
    const float wz = static_cast<float>(w.z());

    st.zone = SlotZone::FallingOffCell;
    st.lift_y = g_dims.roof_y;
    st.dive_fall = is_dive;
    st.dive_target_slot = -1;
    st.dive_target_table = 0;
    st.dive_land_y = 0.0f;
    st.dive_did_cut = false;
    st.dive_hit_opp = false;
    st.throw_dx = wall_dx;
    st.throw_dz = wall_dz;
    st.climb_cd = 45;
    native::comm_emit_event(is_dive ? comm::EV_HIAC_ROOF_DIVE : comm::EV_HIAC_THROW_OFF,
                            is_dive ? s : attacker_slot, is_dive ? -1 : s, 0);

    constexpr float kDiveGravity = 1.35f;
    st.vy = is_dive ? 6.2f : 3.5f;

    float land_x = wx + dir_x * (is_dive ? 210.0f : 165.0f);
    float land_z = wz + dir_z * (is_dive ? 210.0f : 165.0f);
    float land_y = 0.0f;

    if (is_dive) {
        const RoofDiveTarget tgt = find_roof_dive_target(s, dir_x, dir_z);
        bool tgt_grounded = true;
        if (tgt.slot >= 0) {
            st.dive_target_slot = tgt.slot;
            st.dive_target_table = tgt.table_idx;
            tgt_grounded = tgt.grounded;
            land_x = tgt.tx;
            land_y = tgt.ty;
            land_z = tgt.tz;
            // If diving onto an announce table, force camera exterior normal to -Z (commentary side) so the Cell stays behind the shot.
            if (tgt.table_idx != 0) {
                st.throw_dx = 0.0f;
                st.throw_dz = -1.0f;
            }
        } else if (wall_dz < -0.5f && !arcade_arenas_no_table() && !arena_without_table() && std::fabs(wx) < 300.0f) {
            const bool t1_ok = (nm::backstage_intact_bits() & 4u) != 0u;
            const bool t2_ok = native::table2_is_intact();
            if (t1_ok || t2_ok) {
                int tid = (wx < hiac_table_split_x()) ? 1 : 2;
                if (tid == 1 && !t1_ok) tid = 2;
                if (tid == 2 && !t2_ok) tid = 1;
                st.dive_target_table = tid;
                land_x = (tid == 1) ? static_cast<float>(nm::consts::AnnounceTables::kTable1ColX)
                                    : static_cast<float>(hiac_table2_col_x());
                land_y = kRingMatY;
                land_z = g_dims.table_front_z - 72.5f;
            }
        }
        // Load wrestler's REAL assigned top-rope diving attack (0x106/0x105/0x108 vs grounded, 0x101/0x100/0x107 vs standing)!
        load_assigned_roof_dive_move(s, tgt.slot, tgt_grounded);
    }

    // Clamp landing strictly inside outer arena bounds and outside the actual Cell wall perimeter
    // (use out_w/out_d + 16 rather than out_min_z + 8 so floor victims near the -Z Cell wall aren't
    // shoved backward onto the announce table!).
    land_x = std::clamp(land_x, -(g_dims.outer_max_x - 28.0f), g_dims.outer_max_x - 28.0f);
    land_z = std::clamp(land_z, g_dims.outer_min_z + 28.0f, outer_z_max_at(land_x) - 28.0f);
    const float excl_x = g_dims.out_w + 16.0f;
    const float excl_z = g_dims.out_d + 16.0f;
    const float excl_zp = g_dims.out_d_pos + 16.0f;
    if (std::fabs(land_x) < excl_x && land_z > -excl_z && land_z < excl_zp) {
        if (std::fabs(st.throw_dx) > 0.5f) land_x = (st.throw_dx > 0.0f) ? (excl_x + 12.0f) : -(excl_x + 12.0f);
        else                               land_z = (st.throw_dz > 0.0f) ? (excl_zp + 12.0f) : -(excl_z + 12.0f);
    }

    // Solve exact ballistic flight duration T so diver lands dead-on the target on both Stock NM and WWE '13 stadium dimensions!
    const float drop_h = std::max(40.0f, g_dims.roof_y - land_y);
    const float flight_t = (st.vy + std::sqrt(st.vy * st.vy + 2.0f * kDiveGravity * drop_h)) / kDiveGravity;
    st.dive_land_y = land_y;
    st.dive_total_frames = std::max(16, static_cast<int>(std::lround(flight_t)));
    st.dive_cut_frame = std::max(12, (st.dive_total_frames * 64) / 100);
    st.vx = (land_x - wx) / flight_t;
    st.vz = (land_z - wz) / flight_t;
    st.trans_x0 = wx;     st.trans_z0 = wz;
    st.trans_x1 = land_x; st.trans_z1 = land_z;

    st.fall_frames = 0;
    st.cur_hiac_anim = 0u;
    const float aim_dx = land_x - wx;
    const float aim_dz = land_z - wz;
    if (is_dive) {
        s32 dfac = facing_from_vec(aim_dx, aim_dz);
        if (st.dive_flip_facing) dfac = (dfac + 0x800) & 0x0FFF;
        w.facing() = dfac;
        // CRITICAL: Pass kind=0 (NOT kind=1!) so arcade_bones.cpp does NOT mutate w.x/w.z on frame 0
        // and shift the diver off the solved ballistic trajectory to the downed opponent!
        hiac_play_anim(s, st.dive_anim_air ? st.dive_anim_air : kAnimDiveMidAir, 0, true);
    } else {
        w.facing() = facing_from_vec(-dir_x, -dir_z);
        hiac_play_anim(s, kAnimFallLaunch, 9, true);
    }
    native::aud_play_sound(kSfxCrowdPop, 0x80, 0x80, 0, -1);

    // WWE '13-style camera (skipped cleanly when HIAC Special Cams is OFF in Options!):
    if (g_special_cams.load(std::memory_order_acquire)) {
        g_cam_blended = false;
        g_cine_frames = is_dive ? (st.dive_total_frames + 54) : 68;
        g_cine_slot = s;
        g_cine_attacker = attacker_slot;
        g_cine_kind = is_dive ? 4 : 2;
    }
    std::fprintf(stderr, "[hiac] Slot %d %s OFF Cell roof -> (%.0f,%.0f,%.0f) tgt=%d tbl=%d T=%df cut=%df!\n",
                 s, is_dive ? "DIVING" : "thrown", land_x, land_y, land_z,
                 st.dive_target_slot, st.dive_target_table, st.dive_total_frames, st.dive_cut_frame);
}

inline void start_dismount_to_wall(int s, int edge_w, float x, float z) {
    SlotTrack& st = g_slots[s];
    auto w = wr(s);
    st.zone = SlotZone::DismountingToWall;
    st.climb_wall = edge_w;
    st.dismount_lock = 24;
    st.lift_y = climb_top_y();
    const float along_x = std::clamp(x, -g_dims.half_w + 28.0f, g_dims.half_w - 28.0f);
    const float along_z = std::clamp(z, -g_dims.half_d + 28.0f, g_dims.half_d_pos - 28.0f);
    if (edge_w == 1) {
        st.trans_x0 = x + 45.0f; st.trans_z0 = along_z;
        st.trans_x1 =  g_dims.half_w; st.trans_z1 = along_z;
        w.facing() = 3072;
    } else if (edge_w == 3) {
        st.trans_x0 = x - 45.0f; st.trans_z0 = along_z;
        st.trans_x1 = -g_dims.half_w; st.trans_z1 = along_z;
        w.facing() = 1024;
    } else if (edge_w == 0) {
        st.trans_x0 = along_x; st.trans_z0 = z + 45.0f;
        st.trans_x1 = along_x; st.trans_z1 =  g_dims.half_d_pos;
        w.facing() = 2048;
    } else {
        st.trans_x0 = along_x; st.trans_z0 = z - 45.0f;
        st.trans_x1 = along_x; st.trans_z1 = -g_dims.half_d;
        w.facing() = 0;
    }
    w.x() = st.trans_x0; w.y() = 0.0f; w.z() = st.trans_z0;
    w.body_x() = st.trans_x0; w.body_y() = 0.0f; w.body_z() = st.trans_z0;
    w.area_bits() = 4u;
    st.trans_frames = 0;
    st.trans_total = 67;
    st.cur_hiac_anim = 0u;
    native::hiac_anim_set_slot(s, native::HiacAnimKind::kDismountRoof);
    hiac_play_anim(s, native::kHiacCarrierDismountRoof, 0, true);
    native::ringstage_pose(static_cast<s32>(w.addr()), 0, 0);
}

// Starts WWE '13 Cell Break OMG #4 (Round 8 Items #6 & #13: 104f @ 30Hz = 3.47s authentic NM pacing,
// supported on ALL 4 closed Cell breakout sides: 0=+Z door, 1=+X right, 2=-Z commentary, 3=-X left).
bool start_omg4_wall_break(int atk_slot, int vic_slot, int side) {
    if (atk_slot < 0 || atk_slot >= kMaxSlots || vic_slot < 0 || vic_slot >= kMaxSlots || atk_slot == vic_slot) return false;
    if (!slot_present(atk_slot) || !slot_present(vic_slot)) return false;
    // Breakable bays: ramp-facing +Z door (0), announce-table-facing -Z RIGHT bay (2), and -Z LEFT bay (4).
    if (side != 0 && side != 2 && side != 4) return false;
    SlotTrack& ast = g_slots[atk_slot];
    SlotTrack& vst = g_slots[vic_slot];
    if (ast.zone != SlotZone::InsideCell || vst.zone != SlotZone::InsideCell) return false;
    if ((side == 4) ? g_breach_left_open : g_side_open[side]) return false;

    auto aw = wr(atk_slot);
    auto vw = wr(vic_slot);

    // Consume Special using WWF No Mercy's exact native spirit-meter logic (respecting Always Special).
    if (!native::logic_always_special_applies(aw.addr())) {
        aw.spirit() = 0x3Cu;
        aw.special_timer() = 0x78u;
        aw.meter_flags() = static_cast<u8>(aw.meter_flags() & ~7u);
    }

    hiac_wall_groggy_clear(vic_slot);
    native::comm_emit_event(comm::EV_HIAC_WALL_BREAK, atk_slot, vic_slot, side);

    // Shared wall-plane anchor (Z=0 in local anim space) & exact end-of-anim outside handoff coords (f103):
    //   Attacker local end pelvis: (-75.3, 84.3, +72.7)
    //   Victim   local end pelvis: (+49.3, 17.7, +121.9)
    //   Local +Z blasts outward through the closed bay:
    //     side 0 (+Z door): wall_facing = 2048  (local +Z -> +Z)
    //     side 1 (+X right): wall_facing = 3072 (local +Z -> +X)
    //     side 2 (-Z comm): wall_facing = 0     (local +Z -> -Z)
    //     side 3 (-X left): wall_facing = 1024  (local +Z -> -X)
    const float vx = static_cast<float>(vw.x());
    const float vz = static_cast<float>(vw.z());
    const float clamp_x_hi = g_dims.outer_max_x - 24.0f;
    const float clamp_z_lo = g_dims.outer_min_z + 24.0f;
    float ax0 = 0.0f, az0 = 0.0f;
    s32 wall_facing = 0;
    if (side == 0) {
        ax0 = std::clamp(vx, g_dims.door_x0 + 24.0f, g_dims.door_x1 - 24.0f);
        az0 = g_dims.half_d_pos;
        wall_facing = 2048;
    } else if (side == 1) {
        ax0 = g_dims.half_w;
        az0 = std::clamp(vz, g_dims.side_panel_z0 + 24.0f, g_dims.side_panel_z1 - 24.0f);
        wall_facing = 3072;
    } else if (side == 2) {
        // Right -Z outer 4th partition [+295..+HW]: keeps attacker (ax0 - 75.3) clear of untouched Table 2 (+278)!
        const float t2_hi = static_cast<float>(hiac_table2_col_x() + nm::consts::AnnounceTables::kColHalfWidth);
        const bool t2_blocks = !arcade_arenas_no_table() && !arena_without_table() &&
                               native::table2_is_intact() &&
                               (g_dims.table_front_z > -(g_dims.half_d + 150.0f));
        const float min_ax0 = t2_blocks ? std::max(g_dims.breach_x0 + 30.0f, t2_hi + 84.0f) : (g_dims.breach_x0 + 30.0f);
        const float max_ax0 = std::max(min_ax0, g_dims.breach_x1 - 24.0f);
        ax0 = std::clamp(vx, min_ax0, max_ax0);
        az0 = -g_dims.half_d;
        wall_facing = 0;
    } else if (side == 4) {
        // Left -Z outer 1st partition [-HW..-295]: keeps victim (ax0 + 49.3) clear of untouched Table 1 (-278)
        // AND attacker (ax0 - 75.3) strictly inside the -X barricade (-clamp_x_hi)!
        const float t1_lo = static_cast<float>(nm::consts::AnnounceTables::kTable1ColX - nm::consts::AnnounceTables::kColHalfWidth);
        const bool t1_blocks = !arcade_arenas_no_table() && !arena_without_table() &&
                               ((nm::backstage_intact_bits() & 4u) != 0u) &&
                               (g_dims.table_front_z > -(g_dims.half_d + 150.0f));
        const float max_ax0 = t1_blocks ? std::min(-g_dims.breach_x0 - 30.0f, t1_lo - 58.0f) : (-g_dims.breach_x0 - 30.0f);
        const float min_ax0 = std::min(max_ax0, std::max(-g_dims.breach_x1 + 24.0f, -clamp_x_hi + 76.0f));
        ax0 = std::clamp(vx, min_ax0, max_ax0);
        az0 = -g_dims.half_d;
        wall_facing = 0;
    } else {
        ax0 = -g_dims.half_w;
        az0 = std::clamp(vz, g_dims.side_panel_z0 + 24.0f, g_dims.side_panel_z1 - 24.0f);
        wall_facing = 1024;
    }

    float atk_dx = 0.0f, atk_dz = 0.0f, vic_dx = 0.0f, vic_dz = 0.0f;
    hiac_local_to_world_xz(wall_facing, -75.3f,  72.7f, atk_dx, atk_dz);
    hiac_local_to_world_xz(wall_facing,  49.3f, 121.9f, vic_dx, vic_dz);
    const float atk_x1 = std::clamp(ax0 + atk_dx, -clamp_x_hi, clamp_x_hi);
    const float atk_z1 = std::clamp(az0 + atk_dz, clamp_z_lo, outer_z_max_at(atk_x1) - 24.0f);
    const float vic_x1 = std::clamp(ax0 + vic_dx, -clamp_x_hi, clamp_x_hi);
    const float vic_z1 = std::clamp(az0 + vic_dz, clamp_z_lo, outer_z_max_at(vic_x1) - 24.0f);

    const float live_ax = static_cast<float>(aw.x()), live_az = static_cast<float>(aw.z());
    const float live_vx = vx, live_vz = vz;
    float atk_f0_dx = 0.0f, atk_f0_dz = 0.0f, vic_f0_dx = 0.0f, vic_f0_dz = 0.0f;
    hiac_local_to_world_xz(wall_facing,  -7.2f, -108.8f, atk_f0_dx, atk_f0_dz);
    hiac_local_to_world_xz(wall_facing, -20.5f,  -18.8f, vic_f0_dx, vic_f0_dz);

    clear_grapple_state_for_hiac(atk_slot);
    clear_grapple_state_for_hiac(vic_slot);
    clear_slot_replay_bit(atk_slot);
    clear_slot_replay_bit(vic_slot);

    auto init_slot = [&](int slot, SlotTrack& st, bool is_atk, float start_x, float start_z, float x1, float z1) {
        auto w = wr(slot);
        st.zone = SlotZone::OmgWallBreak;
        clear_slot_replay_bit(slot);
        st.throw_is_attacker = is_atk;
        st.throw_partner = is_atk ? vic_slot : atk_slot;
        st.crash_is_door = (side == 0);
        st.crash_side = side;
        st.crash_facing = wall_facing;
        st.started_this_tick = true;
        st.lift_y = 0.0f;
        st.trans_start_x = start_x;
        st.trans_start_z = start_z;
        st.trans_x0 = ax0;
        st.trans_z0 = az0;
        st.trans_x1 = x1;
        st.trans_z1 = z1;
        st.trans_frames = 0;
        st.trans_total = 104;
        st.impact_freeze = 0;
        st.throw_fx_flags = 0u;
        st.cur_hiac_anim = 0u;
        w.x() = start_x; w.y() = 0.0f; w.z() = start_z;
        w.body_x() = start_x; w.body_y() = 0.0f; w.body_z() = start_z;
        w.facing() = wall_facing;
        w.area_bits() = 4u;
        native::hiac_anim_set_slot(slot, is_atk ? native::HiacAnimKind::kCellBreakOmg4Atk
                                                : native::HiacAnimKind::kCellBreakOmg4Vic);
        hiac_play_anim(slot, is_atk ? native::kHiacCarrierOmg4Atk : native::kHiacCarrierOmg4Vic, 6, true);
        native::ringstage_pose(static_cast<s32>(w.addr()), 0, 0);
    };

    init_slot(atk_slot, ast, true,  live_ax - atk_f0_dx, live_az - atk_f0_dz, atk_x1, atk_z1);
    init_slot(vic_slot, vst, false, live_vx - vic_f0_dx, live_vz - vic_f0_dz, vic_x1, vic_z1);

    native::aud_play_sound(kSfxCrowdPop, 0x80, 0x80, 0, -1);

    if (g_special_cams.load(std::memory_order_acquire)) {
        g_cam_blended = false;
        g_cine_frames = 112;
        g_cine_slot = vic_slot;
        g_cine_attacker = atk_slot;
        g_cine_kind = 3;
    }
    const char* side_lbl[5] = { "+Z Door", "+X Right Panel", "-Z Right Commentary Breach", "-X Left Panel", "-Z Left Commentary Breach" };
    std::fprintf(stderr, "[hiac] OMG! Cell Break #4 TRIGGERED (atk=%d, vic=%d, bay=%s, anchor=(%.0f, %.0f), 104f)!\n",
                 atk_slot, vic_slot, side_lbl[side], ax0, az0);
    return true;
}

// Builds the 2096-byte 128x32 CI4 TEX0 label "Hell in a Cell" directly from WWF No Mercy's
// own Exhibition menu glyphs (0x44A4 "Handicap Match", 0x44A1 "Single Match", 0x448E "Championship")
// using Single/Cage Match's exact Exhibition palette so it matches "Cage Match" pixel-for-pixel.
const uint8_t* build_hiac_rom_label() {
    static bool built = false;
    static uint8_t buf[2096];
    if (built) return buf;
    built = true;

    constexpr int W = 128, H = 32;
    auto read_tex = [](u16 fid, uint8_t pal32[32], std::array<uint8_t, W * H>& px, uint8_t hdr16[16]) -> bool {
        uint8_t raw[2200]{};
        const size_t n = arcade_rom_read_file_host(fid, raw, sizeof(raw));
        if (n < 48 || std::memcmp(raw, "TEX\0", 4) != 0) return false;
        const int tw = (int(raw[4]) << 8) | raw[5];
        const int th = (int(raw[6]) << 8) | raw[7];
        const int np = (int(raw[10]) << 8) | raw[11];
        if (tw != W || th != H || np < 16 || n < size_t(16 + np * 2 + (W * H) / 2)) return false;
        if (hdr16) std::memcpy(hdr16, raw, 16);
        std::memcpy(pal32, raw + 16, 32);
        const uint8_t* src = raw + 16 + np * 2;
        for (int i = 0; i < (W * H) / 2; ++i) {
            px[size_t(i * 2)]     = static_cast<uint8_t>(src[i] >> 4);
            px[size_t(i * 2 + 1)] = static_cast<uint8_t>(src[i] & 0x0Fu);
        }
        return true;
    };

    auto lum5551 = [](const uint8_t* p, int idx) -> int {
        const u16 c = static_cast<u16>((u16(p[idx * 2]) << 8) | p[idx * 2 + 1]);
        return int((c >> 11) & 31) + int((c >> 6) & 31) + int((c >> 1) & 31);
    };

    uint8_t hdr16[16]{}, pal_base[32]{};
    std::array<uint8_t, W * H> px_single{}, px_handi{}, px_champ{};
    uint8_t pal_handi[32]{}, pal_champ[32]{};

    const bool ok =
        read_tex(0x44A1u, pal_base, px_single, hdr16) &&
        read_tex(0x44A4u, pal_handi, px_handi, nullptr) &&
        read_tex(0x448Eu, pal_champ, px_champ, nullptr);

    if (!ok) {
        native::logic_label_text_render_host(buf, "Hell in a Cell");
        return buf;
    }

    int target_lum[16];
    for (int i = 0; i < 16; ++i) target_lum[i] = lum5551(pal_base, i);

    auto make_remap = [&](const uint8_t pal[32]) -> std::array<uint8_t, 16> {
        std::array<uint8_t, 16> m{};
        for (int i = 2; i < 16; ++i) {
            const int lv = lum5551(pal, i);
            int best = 2;
            for (int j = 3; j < 16; ++j) {
                if (std::abs(target_lum[j] - lv) < std::abs(target_lum[best] - lv)) best = j;
            }
            m[i] = static_cast<uint8_t>(best);
        }
        return m;
    };

    const auto map_s = make_remap(pal_base);
    const auto map_h = make_remap(pal_handi);
    const auto map_c = make_remap(pal_champ);

    struct Slice { const std::array<uint8_t, W * H>* px; const std::array<uint8_t, 16>* map; int x0, x1; };
    const Slice gH{ &px_handi,  &map_h,  4, 13 };
    const Slice ge{ &px_single, &map_s, 53, 62 };
    const Slice gl{ &px_single, &map_s, 48, 52 };
    const Slice gi{ &px_single, &map_s, 23, 27 };
    const Slice gn{ &px_single, &map_s, 28, 38 };
    const Slice ga{ &px_handi,  &map_h, 14, 22 };
    const Slice gC{ &px_champ,  &map_c,  5, 15 };
    const Slice gSp{ nullptr, nullptr, 0, 5 };
    const Slice gGap{ nullptr, nullptr, 0, 1 };

    const Slice seq[] = {
        gH, gGap, ge, gGap, gl, gGap, gl,
        gSp,
        gi, gGap, gn,
        gSp,
        ga,
        gSp,
        gC, gGap, ge, gGap, gl, gGap, gl
    };

    int total_w = 0;
    for (const auto& s : seq) total_w += (s.x1 - s.x0);
    int cur_x = std::max(2, (W - total_w) / 2);

    std::array<uint8_t, W * H> canvas{};
    for (const auto& s : seq) {
        const int sw = s.x1 - s.x0;
        if (s.px && s.map) {
            for (int dx = 0; dx < sw && cur_x + dx < W - 1; ++dx) {
                for (int y = 0; y < H; ++y) {
                    const uint8_t v = (*s.px)[size_t(y * W + s.x0 + dx)];
                    if (v >= 2u) canvas[size_t(y * W + cur_x + dx)] = (*s.map)[v];
                }
            }
        }
        cur_x += sw;
    }

    std::array<uint8_t, W * H> out_px = canvas;
    for (int y = 1; y < H - 1; ++y) {
        for (int x = 1; x < W - 1; ++x) {
            if (canvas[size_t(y * W + x)] != 0u) continue;
            bool touch = false;
            for (int dy = -1; dy <= 1 && !touch; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    if (canvas[size_t((y + dy) * W + (x + dx))] >= 2u) { touch = true; break; }
                }
            }
            if (touch) out_px[size_t(y * W + x)] = 1u;
        }
    }

    std::memcpy(buf, hdr16, 16);
    std::memcpy(buf + 16, pal_base, 32);
    for (int i = 0; i < (W * H) / 2; ++i) {
        buf[48 + i] = static_cast<uint8_t>((out_px[size_t(i * 2)] << 4) | (out_px[size_t(i * 2 + 1)] & 0x0Fu));
    }
    return buf;
}

} // namespace

void hiac_set_armed(bool on) {
    const bool prev = g_armed.exchange(on, std::memory_order_acq_rel);
    if (prev != on) {
        std::fprintf(stderr, "[hiac] armed = %d\n", on ? 1 : 0);
    }
    if (!on) {
        g_active_now.store(false, std::memory_order_release);
        g_entrance_now.store(false, std::memory_order_release);
        g_match_inited = false;
        std::lock_guard<std::mutex> lk(g_snap_mtx);
        g_snap.active = false;
    }
}

bool hiac_is_armed() {
    return g_armed.load(std::memory_order_acquire);
}

bool hiac_in_stock_arena() {
    if (!g_armed.load(std::memory_order_acquire)) return false;
    return true;
}

void hiac_get_dims(HiacDims* out) {
    if (!out) return;
    *out = compute_active_dims();
}

void hiac_set_cell_style(int32_t style) {
    g_cell_style.store(std::clamp<int32_t>(style, 0, 2), std::memory_order_release);
}

int32_t hiac_cell_style() {
    return g_cell_style.load(std::memory_order_acquire);
}

void hiac_set_special_cams(bool on) {
    g_special_cams.store(on, std::memory_order_release);
    if (!on) {
        g_cine_frames = 0;
        g_cine_kind = 0;
        g_pending_replay_delay = 0;
    }
}

bool hiac_special_cams() {
    return g_special_cams.load(std::memory_order_acquire);
}

bool hiac_is_active() {
    return g_active_now.load(std::memory_order_acquire);
}

bool hiac_is_entrance_active() {
    return g_entrance_now.load(std::memory_order_acquire);
}

const uint8_t* hiac_label_picture() {
    return build_hiac_rom_label();
}

void hiac_pad_hook(const uint16_t ob[4], const uint8_t ox[4], const uint8_t oy[4]) {
    for (int p = 0; p < 4; ++p) {
        g_pads[p].press_latch |= static_cast<u16>(ob[p] & ~g_pads[p].raw_prev);
        g_pads[p].raw_prev = ob[p];
        g_pads[p].btn = ob[p];
        const s8 sx = static_cast<s8>(ox[p]);
        const s8 sy = static_cast<s8>(oy[p]);
        const bool stick_now = (std::abs(int(sx)) >= 40 || std::abs(int(sy)) >= 40);
        if (stick_now && !g_pads[p].stick_was_active) {
            g_pads[p].special_latch = true;
        }
        g_pads[p].stick_was_active = stick_now;
        g_pads[p].sx = sx;
        g_pads[p].sy = sy;
    }
}

void hiac_on_rules_apply() {
    if (!g_armed.load(std::memory_order_acquire)) return;
    // Authentic Hell in a Cell rules: Pinfall & Submission INSIDE THE RING, NO DQ, NO Count-Out,
    // Ring Out ON, and never set stock Steel Cage (0x10000) so the stock ring-edge cage does not spawn.
    nm::match_flags() = nm::match_flags() & ~static_cast<s32>(nm::consts::MatchFlags::kSteelCage);
    nm::count_out_kind() = 0;
    s32 rules = nm::match_rules();
    rules |= 0x0003;   // Pinfall (0x2) + Submission (0x1)
    rules &= ~0x6000;  // Clear DQ (0x2000) and No-Ring-Out (0x4000)
    nm::match_rules() = rules;
}

static bool entrance_visible_in_stock_nm_arena(s32& out_seq) {
    out_seq = 0;
    if (!hiac_in_stock_arena()) return false;
    if (static_cast<s32>(nm::front_end_mode()) == -2) return false;
    if (static_cast<s16>(nm::menu_screen()) != 42) return false;
    const s32 seq = static_cast<s32>(nm::front_end_sequence());
    out_seq = seq;
    // Show Opening (0x22), Title Match card (0x2C), and In-Ring Introductions / fade-out (0x1A..0x1D) show the full 3D ring arena.
    if (seq == 0x22 || seq == 0x2C || (seq >= 0x1A && seq <= 0x1D)) return true;
    // Per-entrant steps 2..25: sub 0 & 2 are full-screen Titantron videos (no 3D ring).
    if (seq >= 2 && seq < 0x1A) {
        const s32 sub = (seq - 2) % 6;
        if (sub == 1 || sub == 4) return true;
        if (sub == 3) return (static_cast<s32>(nm::scene_arena()) == 0) || ent::in_full_arena_frame();
    }
    return false;
}

static bool celebration_visible_in_hiac(s32& out_seq) {
    out_seq = 0;
    if (!hiac_in_stock_arena()) return false;
    if (static_cast<s32>(nm::front_end_mode()) != 0) return false;
    const s32 seq = static_cast<s32>(nm::front_end_sequence());
    out_seq = seq;
    // Special post-match victory scenes (0x2D / 0x2E, e.g. Austin 4-corner, Rock, Kane):
    // nm::scene_arena() stays -1 during story/victory scenes; check nm::scene_stage() / nm::built_stage()!
    if (seq == 0x2D || (seq == 0x2E && static_cast<s32>(nm::victory_scene_looks()) != 0)) {
        const s16 stg = nm::scene_stage();
        const s16 bstg = nm::built_stage();
        const auto is_ring_stg = [](s16 v) {
            return (v >= 0 && v < nm::consts::Area::kFirstBackstageArea) ||
                   (v >= 0x10 && v < 0x10 + nm::consts::Area::kFirstBackstageArea);
        };
        return is_ring_stg(stg) || is_ring_stg(bstg);
    }
    // Generic post-match in-ring winner celebrations (0x23 / 0x24)
    if (seq == 0x23 || seq == 0x24) {
        const s16 sa = nm::scene_arena();
        const s16 fa = nm::match_finish_area();
        return (sa >= 0 && sa < nm::consts::Area::kFirstBackstageArea) &&
               (fa < nm::consts::Area::kFirstBackstageArea);
    }
    return false;
}

void hiac_frame_tick() {
    const bool live = match_live_in_stock_nm_arena();
    g_active_now.store(live, std::memory_order_release);
    if (!live) {
        g_match_inited = false;
        g_last_mf = 0xFFFFu;
        s32 ent_seq = 0, cel_seq = 0;
        const bool ent_vis = entrance_visible_in_stock_nm_arena(ent_seq);
        const bool cel_vis = !ent_vis && celebration_visible_in_hiac(cel_seq);
        g_entrance_now.store(ent_vis || cel_vis, std::memory_order_release);
        if (ent_vis || cel_vis) {
            const HiacDims ed = compute_active_dims();
            HiacRenderSnapshot snap{};
            snap.active = true;
            snap.is_entrance = true; // enables close-up camera-obstruction transparency cleanly
            if (cel_vis) {
                // Post-match victory celebration: preserve final match Cell damage & openings!
                snap.door_open = g_door_open;
                snap.door_angle_deg = g_door_angle;
                snap.breach_open = g_breach_open;
                snap.breach_left_open = g_breach_left_open;
                for (int i = 0; i < 4; ++i) {
                    snap.side_open[i] = g_side_open[i];
                    snap.panel_hp[i] = g_panel_hp[i];
                }
            } else {
                snap.door_open = true;
                snap.door_angle_deg = 115.0f; // Ramp-side Cell Door swung wide open throughout entrances
                snap.breach_open = false;
                snap.side_open[0] = true;
            }
            snap.any_on_roof = false;
            snap.any_on_ground = true;
            snap.any_climbing = false;
            snap.wwe13_style = ed.wwe13_scale;
            snap.cell_style = g_cell_style.load(std::memory_order_acquire);
            snap.classic_textures = (snap.cell_style == 1);
            snap.half_w = ed.half_w;
            snap.half_d = ed.half_d;
            snap.half_d_pos = ed.half_d_pos;
            snap.roof_y = ed.roof_y;
            snap.door_x0 = ed.door_x0;
            snap.door_x1 = ed.door_x1;
            snap.door_h  = ed.door_h;
            snap.breach_x0 = ed.breach_x0;
            snap.breach_x1 = ed.breach_x1;
            snap.breach_h  = ed.breach_h;
            snap.side_panel_z0 = ed.side_panel_z0;
            snap.side_panel_z1 = ed.side_panel_z1;
            snap.climbing_wall = -1;
            const auto& cam = nm::state::tier1().camera_mode;
            snap.cam_eye[0] = cam.menu_eye[0];
            snap.cam_eye[1] = cam.menu_eye[1];
            snap.cam_eye[2] = cam.menu_eye[2];
            snap.cam_at[0]  = cam.menu_target[0];
            snap.cam_at[1]  = cam.menu_target[1];
            snap.cam_at[2]  = cam.menu_target[2];
            snap.focus_pos[0] = 0.0f;
            snap.focus_pos[1] = 90.0f;
            snap.focus_pos[2] = 0.0f;
            const u32 ab = static_cast<u32>(nm::scene_actors());
            if ((cel_vis || (ent_seq >= 2 && ent_seq < 0x1A)) && ab >= 0x80000000u && ab < 0x80800000u) {
                const auto a0 = nm::view::SceneActorView::from(ab)[0];
                if (static_cast<s32>(a0.draw_flags()) != 0x80) {
                    snap.focus_pos[0] = static_cast<float>(a0.x());
                    snap.focus_pos[1] = static_cast<float>(a0.y());
                    snap.focus_pos[2] = static_cast<float>(a0.z());
                }
            }
            std::lock_guard<std::mutex> lk(g_snap_mtx);
            g_snap = snap;
        } else {
            std::lock_guard<std::mutex> lk(g_snap_mtx);
            g_snap.active = false;
        }
        return;
    }
    g_entrance_now.store(false, std::memory_order_release);

    // Round 8 Items #7 & #19: While WWF No Mercy's native Instant Replay is playing (scene_word & 2),
    // freeze live HIAC simulation completely (ZERO duplicate damage/destruction!) and publish the
    // exact historical Cell state (door, side panels, roof panels) from our 600-frame replay ring!
    if (((static_cast<u32>(nm::scene_word()) & 2u) != 0u) || g_in_replay) {
        const int ridx = ((g_in_replay ? g_replay_cur_idx : static_cast<int>(nm::replay_start_position())) % kReplayRingLen + kReplayRingLen) % kReplayRingLen;
        const HiacReplayFrame& rf = g_replay_ring[ridx];
        const auto& cam = nm::state::tier1().camera_mode;
        if (rf.valid) {
            HiacRenderSnapshot snap{};
            snap.active = true;
            snap.door_open = rf.door_open;
            snap.breach_open = rf.breach_open;
            snap.breach_left_open = rf.breach_left_open;
            snap.any_on_roof = rf.any_on_roof;
            snap.any_on_ground = rf.any_on_ground;
            snap.any_climbing = rf.any_climbing;
            snap.wwe13_style = g_dims.wwe13_scale;
            snap.cell_style = g_cell_style.load(std::memory_order_acquire);
            snap.classic_textures = (snap.cell_style == 1);
            snap.half_w = g_dims.half_w;
            snap.half_d = g_dims.half_d;
            snap.half_d_pos = g_dims.half_d_pos;
            snap.roof_y = g_dims.roof_y;
            snap.door_x0 = g_dims.door_x0;
            snap.door_x1 = g_dims.door_x1;
            snap.door_h  = g_dims.door_h;
            snap.breach_x0 = g_dims.breach_x0;
            snap.breach_x1 = g_dims.breach_x1;
            snap.breach_h  = g_dims.breach_h;
            snap.side_panel_z0 = g_dims.side_panel_z0;
            snap.side_panel_z1 = g_dims.side_panel_z1;
            snap.door_angle_deg = rf.door_angle;
            snap.door_blast_t = rf.door_blast_t;
            snap.breach_left_blast_t = rf.breach_left_blast_t;
            snap.solid_wall = rf.solid_wall;
            snap.breach_rattle = rf.breach_rattle;
            snap.breach_left_rattle = rf.breach_left_rattle;
            for (int i = 0; i < 4; ++i) {
                snap.side_open[i] = rf.side_open[i];
                snap.side_rattle[i] = rf.side_rattle[i];
                snap.side_blast_t[i] = rf.side_blast_t[i];
                snap.panel_hp[i] = rf.panel_hp[i];
                snap.panel_rattle[i] = rf.panel_rattle[i];
                snap.wall_rattle[i] = rf.wall_rattle[i];
            }
            snap.climbing_wall = -1;
            for (int k = 0; k < 3; ++k) {
                snap.focus_pos[k] = rf.focus_pos[k];
                snap.cam_eye[k]   = cam.final_cam[k];
                snap.cam_at[k]    = cam.final_cam[k + 3];
            }
            std::lock_guard<std::mutex> lk(g_snap_mtx);
            g_snap = snap;
        }
        return;
    }

    // Strict 30 Hz match-frame gate: logic_frame() polls many times per 30 Hz match tick,
    // so run all physics, timers, climbs, falls, and edge checks EXACTLY ONCE per match_frames step!
    // When match_frames pauses (in-ring post-pinfall celebration, replay, pause), still refresh live
    // camera eye/at so camera-obstruction Cell wall transparency tracks circling celebration cameras!
    const u16 mf = nm::match_frames();
    if (!g_match_inited || (g_last_mf != 0xFFFFu && mf < g_last_mf)) {
        reset_match_state();
    } else if (mf == g_last_mf) {
        const auto& cam = nm::state::tier1().camera_mode;
        std::lock_guard<std::mutex> lk(g_snap_mtx);
        if (g_snap.active) {
            g_snap.cam_eye[0] = cam.final_cam[0];
            g_snap.cam_eye[1] = cam.final_cam[1];
            g_snap.cam_eye[2] = cam.final_cam[2];
            g_snap.cam_at[0]  = cam.final_cam[3];
            g_snap.cam_at[1]  = cam.final_cam[4];
            g_snap.cam_at[2]  = cam.final_cam[5];
        }
        return;
    }
    g_last_mf = mf;

    // Optional CLI QA sandbox seeding (--hiac-qa=climb|autoclimb|roof|roof_hole|roof_hole_z|roof_break|roof_break_2man|throw_floor_z|omg4|dive_*) once match actors are live.
    const std::string& qm_check = native::qa_cli().hiac_qa;
    const bool is_dive_qa = (qm_check == "dive_floor" || qm_check == "dive_t1" || qm_check == "dive_t2" || qm_check == "dive_miss" || qm_check == "dive_stand");
    const bool is_runin_qa = (qm_check == "runin_closed" || qm_check == "runin_open");
    const u16 qa_seed_mf = (qm_check == "omg4" || qm_check == "omg4_left" || is_dive_qa || is_runin_qa || qm_check == "wall_brawl" || qm_check == "roof_hole" || qm_check == "roof_hole_z" || qm_check == "roof_break" || qm_check == "roof_break_2man" || qm_check == "throw_floor_z") ? 92u : 2u;
    if (!g_qa_seeded && mf >= qa_seed_mf && !qm_check.empty()) {
        g_qa_seeded = true;
        const std::string& qm = qm_check;
        if (qm == "climb" || qm == "autoclimb" || qm == "roof" || qm == "roof_edge_a" || qm == "roof_edge_b" || qm == "roof_hole" || qm == "roof_hole_z" || qm == "roof_break" || qm == "roof_break_2man" || qm == "throw_floor_z" || qm == "omg4" || qm == "omg4_left" || is_dive_qa || is_runin_qa || qm == "wall_brawl") {
            if (qm != "omg4" && qm != "omg4_left" && qm != "runin_closed" && qm != "wall_brawl") {
                g_door_open = true;
                g_side_open[0] = true;
                g_door_angle = 115.0f;
                native::arena_hiac_set_door_open(true);
            }
            auto place_outside = [&](int slot, float px, float pz, s16 fac) {
                if (!slot_present(slot)) return;
                auto ww = wr(slot);
                auto& sst = g_slots[slot];
                sst = SlotTrack{};
                sst.zone = SlotZone::OutsideCell;
                sst.lift_y = 0.0f;
                sst.climb_cd = 0;
                sst.pos_init = true;
                sst.prev_x = px; sst.prev_z = pz;
                sst.prev_stam = ww.stamina();
                ww.area_bits() = 4u;
                ww.x() = px; ww.y() = 0.0f; ww.z() = pz;
                ww.body_x() = px; ww.body_y() = 0.0f; ww.body_z() = pz;
                ww.facing() = fac;
                native::wh_change_state(static_cast<s32>(ww.addr()), static_cast<s32>(nm::consts::WrestlerStateId::kIdle));
            };
            auto place_climbing = [&](int slot, int wall, float along, float start_y) {
                if (!slot_present(slot)) return;
                auto ww = wr(slot);
                auto& sst = g_slots[slot];
                sst = SlotTrack{};
                sst.zone = SlotZone::ClimbingUp;
                sst.climb_wall = wall;
                sst.lift_y = start_y;
                sst.climbed_above_drop = (start_y >= kStockDropY);
                sst.cur_hiac_anim = 0u;
                float px = 0.0f, pz = 0.0f;
                s16 fac = 2048;
                if (wall == 0)      { px = along; pz =  g_dims.half_d; fac = 2048; }
                else if (wall == 1) { px =  g_dims.half_w; pz = along; fac = 3072; }
                else if (wall == 2) { px = along; pz = -g_dims.half_d; fac = 0;    }
                else                { px = -g_dims.half_w; pz = along; fac = 1024; }
                sst.pos_init = true;
                sst.prev_x = px; sst.prev_z = pz;
                sst.prev_stam = ww.stamina();
                ww.area_bits() = 4u;
                ww.x() = px; ww.y() = 0.0f; ww.z() = pz;
                ww.body_x() = px; ww.body_y() = 0.0f; ww.body_z() = pz;
                ww.facing() = fac;
                hiac_play_anim(slot, kAnimClimbUp, 0xE, true);
            };
            auto place_roof = [&](int slot, float px, float pz, s16 fac) {
                if (!slot_present(slot)) return;
                auto ww = wr(slot);
                auto& sst = g_slots[slot];
                sst = SlotTrack{};
                sst.zone = SlotZone::OnRoof;
                sst.lift_y = g_dims.roof_y;
                sst.roof_mount_grace = 30;
                sst.climb_cd = 25;
                sst.pos_init = true;
                sst.prev_x = px; sst.prev_z = pz;
                sst.prev_stam = ww.stamina();
                ww.area_bits() = 4u;
                ww.x() = px; ww.y() = 0.0f; ww.z() = pz;
                ww.body_x() = px; ww.body_y() = 0.0f; ww.body_z() = pz;
                ww.facing() = fac;
                native::wh_change_state(static_cast<s32>(ww.addr()), static_cast<s32>(nm::consts::WrestlerStateId::kIdle));
            };

            if (qm == "climb") {
                place_outside(0, g_dims.out_w + 42.0f, 75.0f, 3072);
                place_climbing(1, 0, -145.0f, 150.0f);
                std::fprintf(stderr, "[hiac] QA sandbox 'climb': Slot 0 outside (+X wall), Slot 1 climbing +Z wall to top!\n");
            } else if (qm == "autoclimb") {
                place_climbing(0, 0, -145.0f, 150.0f);
                place_outside(1, g_dims.out_w + 42.0f, 75.0f, 3072);
                std::fprintf(stderr, "[hiac] QA sandbox 'autoclimb': Slot 0 climbing +Z wall to top, Slot 1 outside!\n");
            } else if (qm == "roof") {
                // Both wrestlers start directly ON TOP of the Cell!
                place_roof(0, -110.0f, 0.0f, 1024);
                place_roof(1,  110.0f, 0.0f, 3072);
                std::fprintf(stderr, "[hiac] QA sandbox 'roof': both wrestlers on top of the Cell!\n");
            } else if (qm == "roof_edge_a") {
                // Position A: inverted/angled grapple near -Z rim directly above Announce Table 1 (-165, -527)
                place_roof(0, -125.0f, -(g_dims.roof_d - 42.0f), 3072);
                place_roof(1, -175.0f, -(g_dims.roof_d - 22.0f), 1024);
                g_slots[0].roof_mount_grace = 0; g_slots[1].roof_mount_grace = 0;
                std::fprintf(stderr, "[hiac] QA sandbox 'roof_edge_a': angled grapple near -Z rim above Table 1!\n");
            } else if (qm == "roof_edge_b") {
                // Position B: opposite side-on grapple near -Z rim directly above Announce Table 2 (hiac_table2_col_x())
                const float t2x = hiac_table2_col_x();
                place_roof(0, t2x + 30.0f, -(g_dims.roof_d - 22.0f), 3072);
                place_roof(1, t2x - 20.0f, -(g_dims.roof_d - 32.0f), 1024);
                g_slots[0].roof_mount_grace = 0; g_slots[1].roof_mount_grace = 0;
                std::fprintf(stderr, "[hiac] QA sandbox 'roof_edge_b': side-on grapple near -Z rim above Table 2 (x=%.0f)!\n", t2x);
            } else if (qm == "roof_hole") {
                // Panel 0 (-X, -Z) already broken open; Slot 0 stands on intact panel right beside its +X rim facing into the hole;
                // Slot 1 stands in the ring below so camera & climb-down trajectory into the ring are tested cleanly!
                g_panel_hp[0] = 0u;
                place_roof(0, 44.0f, -g_dims.panel_half_d * 0.5f, 3072);
                g_slots[0].roof_mount_grace = 0;
                if (slot_present(1)) {
                    auto w1 = wr(1);
                    g_slots[1].zone = SlotZone::InsideCell;
                    g_slots[1].lift_y = 0.0f;
                    w1.area_bits() = 1u;
                    w1.x() = 95.0f; w1.y() = kRingMatY; w1.z() = 95.0f;
                    w1.body_x() = 95.0f; w1.body_y() = kRingMatY; w1.body_z() = 95.0f;
                    w1.facing() = 3072;
                    native::wh_change_state(static_cast<s32>(w1.addr()), static_cast<s32>(nm::consts::WrestlerStateId::kIdle));
                }
                std::fprintf(stderr, "[hiac] QA sandbox 'roof_hole': Panel 0 open, Slot 0 at intact +X rim, Slot 1 in ring!\n");
            } else if (qm == "roof_break") {
                // Panel 0 primed at 2 hits (next slam breaks it cleanly); both wrestlers directly centered over Panel 0!
                g_panel_hp[0] = 1u;
                const float px = -g_dims.panel_half_w * 0.5f;
                const float pz = -g_dims.panel_half_d * 0.5f;
                place_roof(0, px - 22.0f, pz, 1024);
                place_roof(1, px + 22.0f, pz, 3072);
                g_slots[0].roof_mount_grace = 0; g_slots[1].roof_mount_grace = 0;
                wr(0).spirit() = 0x64;
                wr(0).meter_flags() = static_cast<u8>(wr(0).meter_flags() | 0x04u);
                std::fprintf(stderr, "[hiac] QA sandbox 'roof_break': Panel 0 at 2 hits, both wrestlers centered over (%.0f, %.0f)!\n", px, pz);
            } else if (qm == "roof_hole_z") {
                // Second approach edge (+Z intact rim of open Panel 0) + Slot 1 in ring!
                g_panel_hp[0] = 0u;
                place_roof(0, -g_dims.panel_half_w * 0.5f, 42.0f, 2048);
                g_slots[0].roof_mount_grace = 0;
                if (slot_present(1)) {
                    auto w1 = wr(1);
                    g_slots[1].zone = SlotZone::InsideCell;
                    g_slots[1].lift_y = 0.0f;
                    w1.area_bits() = 1u;
                    w1.x() = 95.0f; w1.y() = kRingMatY; w1.z() = 95.0f;
                    w1.body_x() = 95.0f; w1.body_y() = kRingMatY; w1.body_z() = 95.0f;
                    w1.facing() = 3072;
                    native::wh_change_state(static_cast<s32>(w1.addr()), static_cast<s32>(nm::consts::WrestlerStateId::kIdle));
                }
                std::fprintf(stderr, "[hiac] QA sandbox 'roof_hole_z': Panel 0 open, Slot 0 at intact +Z rim, Slot 1 in ring!\n");
            } else if (qm == "roof_break_2man") {
                // Direct 2-man paired roof crash through Panel 0 into the ring!
                g_panel_hp[0] = 0u;
                native::arena_hiac_set_panel_broken(0, true);
                const float px = -g_dims.panel_half_w * 0.5f;
                const float pz = -g_dims.panel_half_d * 0.5f;
                place_roof(0, px - 22.0f, pz, 1024);
                place_roof(1, px + 22.0f, pz, 3072);
                g_slots[0].roof_mount_grace = 0; g_slots[1].roof_mount_grace = 0;
                play_hiac_sfx(kSfxW13CeilingFall, kSfxCageCrash, 0x80, 0x80);
                start_two_man_roof_crash(0, 1, 0);
                std::fprintf(stderr, "[hiac] QA sandbox 'roof_break_2man': TWO-MAN paired roof crash through Panel 0!\n");
            } else if (qm == "throw_floor_z") {
                // -Z roof rim away from announce tables (x=+320, clear floor!) for -Z floor throw + split-elev camera!
                place_roof(0, 290.0f, -(g_dims.roof_d - 34.0f), 1024);
                place_roof(1, 335.0f, -(g_dims.roof_d - 24.0f), 3072);
                g_slots[0].roof_mount_grace = 0; g_slots[1].roof_mount_grace = 0;
                std::fprintf(stderr, "[hiac] QA sandbox 'throw_floor_z': near -Z rim over open ringside floor (x=320)!\n");
            } else if (is_dive_qa) {
                // Slot 0 on the Cell roof rim facing outward; Slot 1 laid out on ringside floor or Table 1 / Table 2!
                if (qm == "dive_floor") {
                    const bool narrow = (g_dims.outer_max_x - g_dims.out_w) < 115.0f;
                    const float gx = narrow ? 0.5f * (g_dims.out_w + g_dims.outer_max_x) : (g_dims.out_w + 52.0f);
                    place_roof(0, g_dims.roof_w - 38.0f, 20.0f, 1024); // 1024 = facing +X outward!
                    place_outside(1, gx, 20.0f, narrow ? 0 : 1024);
                    enter_hiac_knockdown(1, 360, 0, false);
                    g_slots[0].roof_mount_grace = 0;
                    std::fprintf(stderr, "[hiac] QA sandbox 'dive_floor': Slot 0 on +X roof rim facing +X, Slot 1 grounded on ringside floor!\n");
                } else if (qm == "dive_stand") {
                    place_roof(0, g_dims.roof_w - 38.0f, 20.0f, 1024);
                    place_outside(1, g_dims.out_w + 58.0f, 20.0f, 3072);
                    g_slots[0].roof_mount_grace = 0;
                    std::fprintf(stderr, "[hiac] QA sandbox 'dive_stand': Slot 0 on +X roof rim facing +X, Slot 1 STANDING on ringside floor!\n");
                } else if (qm == "dive_miss") {
                    place_roof(0, g_dims.roof_w - 38.0f, 20.0f, 1024);
                    place_outside(1, -g_dims.out_w - 58.0f, -260.0f, 1024);
                    g_slots[0].roof_mount_grace = 0;
                    std::fprintf(stderr, "[hiac] QA sandbox 'dive_miss': Slot 0 on +X roof rim facing +X, Slot 1 far away -> genuine MISS!\n");
                } else {
                    const bool use_t1 = (qm == "dive_t1");
                    const float tcx = use_t1 ? -165.0f : hiac_table2_col_x();
                    const float tcz = g_dims.table_front_z - 72.0f;
                    place_roof(0, use_t1 ? -150.0f : tcx, -(g_dims.roof_d - 38.0f), 2048); // 2048 = facing -Z outward!
                    place_outside(1, tcx, tcz, 2048);
                    auto ww = wr(1);
                    ww.area_bits() = 0x40u;
                    ww.y() = kRingMatY;
                    ww.body_y() = kRingMatY;
                    ww.zone_override() = use_t1 ? static_cast<s32>(nm::addr::arena_zone_t28_default)
                                                : static_cast<s32>(native::arena_table2_zone_t28());
                    enter_hiac_knockdown(1, 360, 0, false);
                    g_slots[0].roof_mount_grace = 0;
                    std::fprintf(stderr, "[hiac] QA sandbox '%s': Slot 0 on -Z roof rim facing -Z, Slot 1 laid out on Announce Table %d (%.0f, %.0f, %.0f)!\n",
                                 qm.c_str(), use_t1 ? 1 : 2, tcx, kRingMatY, tcz);
                }
            } else if (is_runin_qa) {
                // Trigger WWF No Mercy's OWN stock run-in entry (`agm_try_bring_in_run_in(2, 0)`) so Slot 2
                // Triple H runs down the ramp natively in state 0xA3 / phase 0xD!
                auto w2 = wr(2);
                const s16 s2_id = nm::ref<s16>(nm::addr::match_slot_entrants + 4u);
                if (static_cast<s16>(w2.superstar_s()) == -1 && s2_id > 0) {
                    wr(0).rumble_entrant() = s2_id;
                    w2.control_flags() = static_cast<u8>((w2.control_flags() & ~nm::consts::WrestlerFlags::ControlFlags::kManager) |
                                                         nm::consts::WrestlerFlags::ControlFlags::kRunIn);
                    *P<s32>(nm::addr::run_in_conditions) = 0;
                    nm::match_lock_bits() = static_cast<u16>(nm::match_lock_bits() | *P<u16>(nm::addr::run_in_side_bits));
                    const s32 ok = native::agm_try_bring_in_run_in(2, 0);
                    if (ok == 0 && static_cast<s16>(w2.superstar_s()) == -1) {
                        w2.superstar() = s2_id;
                        native::wh_change_state(static_cast<s32>(w2.addr()), 0xA3);
                        w2.phase() = 0xD;
                    }
                }
                if (slot_present(2)) {
                    g_slots[2] = SlotTrack{};
                    g_slots[2].zone = SlotZone::OutsideCell;
                    g_slots[2].is_runin_slot = true;
                    g_slots[2].initial_competitor = false;
                    g_slots[2].pos_init = true;
                    const float rz = g_dims.out_d_pos + 165.0f;
                    g_slots[2].prev_x = 0.0f; g_slots[2].prev_z = rz;
                    w2.control_flags() = static_cast<u8>((w2.control_flags() & ~nm::consts::WrestlerFlags::ControlFlags::kManager) |
                                                         nm::consts::WrestlerFlags::ControlFlags::kRunIn);
                    w2.run_in_bits() = static_cast<u8>(w2.run_in_bits() | nm::consts::WrestlerFlags::RunInBits::kRunIn);
                    w2.area_bits() = 4u;
                    w2.x() = 0.0f; w2.y() = 0.0f; w2.z() = rz;
                    w2.body_x() = 0.0f; w2.body_y() = 0.0f; w2.body_z() = rz;
                    w2.facing() = 2048;
                }
                std::fprintf(stderr, "[hiac] QA sandbox '%s': Slot 2 Triple H run-in triggered natively (present=%d, door_open=%d)\n",
                             qm.c_str(), slot_present(2) ? 1 : 0, g_side_open[0] ? 1 : 0);
            } else if (qm == "wall_brawl") {
                // Both wrestlers in the +X inside alley beside the closed Cell wall to audit zero spurious shake vs real whip impact!
                if (slot_present(0) && slot_present(1)) {
                    auto w0 = wr(0); auto w1 = wr(1);
                    w0.area_bits() = 4u; w1.area_bits() = 4u;
                    const float ax = g_dims.in_w - 88.0f;
                    w0.x() = ax - 42.0f; w0.y() = 0.0f; w0.z() = 0.0f;
                    w0.body_x() = ax - 42.0f; w0.body_y() = 0.0f; w0.body_z() = 0.0f; w0.facing() = 1024;
                    w1.x() = ax + 32.0f; w1.y() = 0.0f; w1.z() = 0.0f;
                    w1.body_x() = ax + 32.0f; w1.body_y() = 0.0f; w1.body_z() = 0.0f; w1.facing() = 3072;
                    native::wh_change_state(static_cast<s32>(w0.addr()), static_cast<s32>(nm::consts::WrestlerStateId::kIdle));
                    native::wh_change_state(static_cast<s32>(w1.addr()), static_cast<s32>(nm::consts::WrestlerStateId::kIdle));
                }
                std::fprintf(stderr, "[hiac] QA sandbox 'wall_brawl': Both wrestlers placed in +X inside alley beside closed Cell wall!\n");
            } else if (qm == "omg4" || qm == "omg4_left") {
                const bool left_bay = (qm == "omg4_left");
                // Slot 0 (full Special) stands inside Cell alley right next to wall-groggy Slot 1 at -Z right or left breach!
                const float bx = (left_bay ? -0.5f : 0.5f) * (g_dims.breach_x0 + g_dims.breach_x1);
                const float bz = -(g_dims.in_d - 22.0f);
                if (slot_present(0)) {
                    auto w0 = wr(0);
                    g_slots[0].zone = SlotZone::InsideCell;
                    g_slots[0].lift_y = 0.0f;
                    w0.area_bits() = 4u;
                    w0.x() = bx; w0.y() = 0.0f; w0.z() = bz + 88.0f;
                    w0.body_x() = bx; w0.body_y() = 0.0f; w0.body_z() = bz + 88.0f;
                    w0.facing() = 2048;
                    w0.spirit() = 0x64;
                    w0.meter_flags() = static_cast<u8>(w0.meter_flags() | 0x04u);
                    native::wh_change_state(static_cast<s32>(w0.addr()), static_cast<s32>(nm::consts::WrestlerStateId::kIdle));
                }
                if (slot_present(1)) {
                    auto w1 = wr(1);
                    g_slots[1].zone = SlotZone::InsideCell;
                    g_slots[1].lift_y = 0.0f;
                    w1.area_bits() = 4u;
                    w1.x() = bx; w1.y() = 0.0f; w1.z() = bz;
                    w1.body_x() = bx; w1.body_y() = 0.0f; w1.body_z() = bz;
                    w1.facing() = 0;
                    g_slots[1].wall_groggy_wall = 1u;
                    g_slots[1].wall_groggy_wid  = left_bay ? kHiacWallIdBreachLeftIn : kHiacWallIdBreachIn;
                    g_slots[1].wall_groggy_until = static_cast<u32>(mf) + 300u;
                    native::wh_change_state(static_cast<s32>(w1.addr()), 0x15);
                    w1.phase() = 4;
                    w1.down_timer() = 300;
                    native::ama_start_animation(static_cast<s32>(w1.addr()), 0x2F18, 2);
                }
                std::fprintf(stderr, "[hiac] QA sandbox '%s': Slot 0 (SPECIAL full) beside wall-groggy Slot 1 at -Z %s breach (%.0f, %.0f)!\n",
                             qm.c_str(), left_bay ? "LEFT" : "RIGHT", bx, bz);
            }
            std::fflush(stderr);
        }
    }

    // Consume latched button rising edges once per 30 Hz tick so quick presses are never missed.
    u16 tick_pressed[4]{};
    bool tick_special[4]{};
    for (int p = 0; p < 4; ++p) {
        tick_pressed[p] = g_pads[p].press_latch;
        g_pads[p].press_latch = 0u;
        tick_special[p] = g_pads[p].special_latch;
        g_pads[p].special_latch = false;
    }

    // Decay visual rattle timers and swing open ramp-side Cell Door smoothly at 30 Hz.
    for (int i = 0; i < 4; ++i) {
        g_panel_rattle[i] = std::max(0.0f, g_panel_rattle[i] - 0.05f);
        g_wall_rattle[i]  = std::max(0.0f, g_wall_rattle[i]  - 0.06f);
        g_side_rattle[i]  = std::max(0.0f, g_side_rattle[i]  - 0.05f);
    }
    g_breach_rattle = std::max(0.0f, g_breach_rattle - 0.05f);
    g_breach_left_rattle = std::max(0.0f, g_breach_left_rattle - 0.05f);
    if (g_breach_left_blast_t > 0.0f) {
        g_breach_left_blast_t = std::min(6.0f, g_breach_left_blast_t + (1.0f / 30.0f));
        if (!g_breach_left_panel_slammed && g_breach_left_blast_t >= 0.45f) {
            g_breach_left_panel_slammed = true;
            play_hiac_sfx(kSfxW13PartImpact, kSfxCageCrash, 0x80, 0x80);
            native::aud_play_sound(kSfxMetalRattle, 0x74, 0x80, 0, -1);
            native::util_start_arena_shake(18);
        }
    }
    if (g_break_sfx_cd > 0) {
        g_break_sfx_cd--;
        if (g_break_sfx_cd == 0) {
            play_hiac_sfx(kSfxW13CageSlam, kSfxMetalImpact, 0x80, 0x80);
            native::aud_play_sound(kSfxMetalClang, 0x70, 0x80, 0, -1);
        }
    }
    bool omg_door_crunching = false;
    for (int s = 0; s < kMaxSlots; ++s) {
        if (slot_present(s) && g_slots[s].zone == SlotZone::OmgWallBreak && g_slots[s].crash_side == 0 && g_slots[s].impact_freeze > 0) {
            omg_door_crunching = true;
            break;
        }
    }
    for (int i = 0; i < 4; ++i) {
        if (g_side_blast_t[i] > 0.0f) {
            g_side_blast_t[i] = std::min(6.0f, g_side_blast_t[i] + (1.0f / 30.0f));
            // Torn steel wall panel slams flat onto the outside ringside floor at t=0.45s -> authentic WWE '13 crash!
            if (i != 0 && !g_side_panel_slammed[i] && g_side_blast_t[i] >= 0.45f) {
                g_side_panel_slammed[i] = true;
                play_hiac_sfx(kSfxW13PartImpact, kSfxCageCrash, 0x80, 0x80);
                native::aud_play_sound(kSfxMetalRattle, 0x74, 0x80, 0, -1);
                native::util_start_arena_shake(18);
            }
        }
    }
    if (g_door_open) {
        if (g_door_blast_t > 0.0f) {
            g_door_blast_t = std::min(6.0f, g_door_blast_t + (1.0f / 30.0f));
            if (omg_door_crunching) {
                // During the 2f crunch hit-stop, the door visibly bends/buckles open right against the victim's back
                // instead of flying wide open before the wrestlers move!
                g_door_angle = std::min(30.0f, g_door_angle + 12.0f);
            } else if (std::fabs(g_door_vel) > 0.15f || std::fabs(g_door_angle - 118.0f) > 0.4f) {
                g_door_angle += g_door_vel;
                if (g_door_angle >= 142.0f) {
                    g_door_angle = 142.0f;
                    g_door_vel = -std::fabs(g_door_vel) * 0.48f;
                    if (!g_door_bounced) {
                        g_door_bounced = true;
                        g_wall_rattle[0] = 1.0f;
                        g_side_rattle[0] = 1.0f;
                        play_hiac_sfx(kSfxW13DoorImpact, kSfxCageCrash, 0x80, 0x80);
                        native::aud_play_sound(kSfxMetalImpact, 0x78, 0x80, 0, -1);
                        native::util_start_arena_shake(20);
                    }
                } else if (g_door_bounced) {
                    g_door_vel += (118.0f - g_door_angle) * 0.24f;
                    g_door_vel *= 0.75f;
                    if (g_door_angle < 85.0f) {
                        g_door_angle = 85.0f;
                        g_door_vel = std::fabs(g_door_vel) * 0.5f;
                    }
                } else {
                    g_door_vel *= 0.96f;
                }
            }
        } else if (g_door_angle < 115.0f) {
            g_door_angle = std::min(115.0f, g_door_angle + 8.5f);
        }
    }
    if (g_replay_cooldown > 0) g_replay_cooldown--;
    if (g_pending_replay_delay > 0) {
        g_pending_replay_delay--;
        if (g_pending_replay_delay == 0) {
            trigger_stock_omg_replay();
        }
    }

    if (g_cine_frames > 0) {
        g_cine_frames--;
        if (g_cine_frames == 0) { g_cine_slot = -1; g_cine_attacker = -1; g_cine_kind = 0; }
    }

    // Snapshot global wrestler distribution for CPU navigation & renderer state.
    bool any_in_alley = false;
    bool any_outside_or_roof = false;
    bool any_competitor_outside = false;
    bool any_on_roof = false;
    bool any_on_ground = false;
    bool any_in_ring_under_roof = false;
    bool any_climbing = false;
    bool any_human_elevated = false;
    float max_wy = 0.0f;
    for (int s = 0; s < kMaxSlots; ++s) {
        if (!slot_present(s)) continue;
        const auto w = wr(s);
        const SlotZone z = g_slots[s].zone;
        const u16 ab = static_cast<u16>(w.area_bits());
        const bool is_runin_s = detect_runin_slot(s, w, mf);
        const bool is_mgr_s = (static_cast<u8>(w.control_flags()) & (nm::consts::WrestlerFlags::ControlFlags::kRunIn |
                                                                     nm::consts::WrestlerFlags::ControlFlags::kManager)) != 0u;
        if (!is_runin_s && !is_mgr_s && (z == SlotZone::InsideCell || z == SlotZone::OutsideCell)) any_on_ground = true;
        if (!is_runin_s && !is_mgr_s && z == SlotZone::InsideCell) any_in_ring_under_roof = true;
        if (z == SlotZone::InsideCell && (ab & 4u) != 0u) any_in_alley = true;
        if (!is_runin_s && (z == SlotZone::OutsideCell || z == SlotZone::CrashingThroughWall ||
            (z == SlotZone::OmgWallBreak && (g_slots[s].throw_fx_flags & 1u) != 0u) ||
            z == SlotZone::FallingOffCell ||
            (z == SlotZone::CrashLanding && g_slots[s].crash_next_zone == SlotZone::OutsideCell))) {
            any_competitor_outside = true;
        }
        if (!is_runin_s && (z == SlotZone::OutsideCell || z == SlotZone::AttachingWall || z == SlotZone::ClimbingUp ||
            z == SlotZone::DetachingWall || z == SlotZone::MountingRoof || z == SlotZone::CrashingThroughWall ||
            (z == SlotZone::OmgWallBreak && (g_slots[s].throw_fx_flags & 1u) != 0u) ||
            z == SlotZone::DismountingToWall || z == SlotZone::OnRoof ||
            z == SlotZone::RoofThrowAlign || z == SlotZone::RoofThrowSetup)) {
            any_outside_or_roof = true;
        }
        if (z == SlotZone::OnRoof || z == SlotZone::RoofThrowAlign || z == SlotZone::RoofThrowSetup ||
            z == SlotZone::FallingThroughRoof || z == SlotZone::FallingOffCell) any_on_roof = true;
        if (z == SlotZone::AttachingWall || z == SlotZone::ClimbingUp || z == SlotZone::ClimbingDown ||
            z == SlotZone::DetachingWall || z == SlotZone::MountingRoof || z == SlotZone::DismountingToWall ||
            z == SlotZone::DescendingRoofHole) {
            any_climbing = true;
        }
        if (port_for_slot(s) >= 0 &&
            (z == SlotZone::ClimbingUp || z == SlotZone::MountingRoof || z == SlotZone::OnRoof ||
             z == SlotZone::RoofThrowAlign || z == SlotZone::RoofThrowSetup)) {
            any_human_elevated = true;
        }
    }
    // Per-CPU rooftop pursuit roll on each new human ascent:
    //   - Participating CPU opponents: ~80% chance (4/5), 100% in QA.
    //   - Non-manager run-in wrestlers: ~25% chance (1/4) so they occasionally climb up to interfere!
    //   - Managers / valets: 0% (never climb the Cell).
    if (any_human_elevated && !g_human_was_elevated) {
        g_cpu_roof_chase_epoch++;
        const bool force_qa = !native::qa_cli().hiac_qa.empty();
        g_cpu_roof_chase_wanted = force_qa || ((g_cpu_roof_chase_epoch % 5) != 3);
        for (int s = 0; s < kMaxSlots; ++s) {
            if (!slot_present(s) || port_for_slot(s) >= 0) continue;
            const auto ws = wr(s);
            if (is_manager_slot(ws)) {
                g_slots[s].cpu_chase_roof = false;
                g_slots[s].cpu_chase_recheck = 360;
                continue;
            }
            const bool is_ri_s = detect_runin_slot(s, ws, mf);
            if (is_ri_s) {
                const int hr = (g_cpu_roof_chase_epoch * 29 + s * 17 + static_cast<int>(mf)) % 4;
                g_slots[s].cpu_chase_roof = (hr == 0); // 25% chance for run-in wrestlers
                g_slots[s].cpu_chase_recheck = 360;
            } else {
                const int h = (g_cpu_roof_chase_epoch * 37 + s * 13 + static_cast<int>(mf)) % 5;
                g_slots[s].cpu_chase_roof = force_qa || (h != 0); // 80% chance for opponents
                g_slots[s].cpu_chase_recheck = 300;
            }
            std::fprintf(stderr, "[hiac] Human elevated (ascent #%d) -> %s slot %d chase to roof = %d\n",
                         g_cpu_roof_chase_epoch, is_ri_s ? "Run-in" : "CPU", s, g_slots[s].cpu_chase_roof ? 1 : 0);
        }
    } else if (any_human_elevated) {
        for (int s = 0; s < kMaxSlots; ++s) {
            if (!slot_present(s) || port_for_slot(s) >= 0) continue;
            const auto ws = wr(s);
            if (is_manager_slot(ws)) { g_slots[s].cpu_chase_roof = false; continue; }
            if (!g_slots[s].cpu_chase_roof) {
                if (g_slots[s].cpu_chase_recheck > 0) g_slots[s].cpu_chase_recheck--;
                if (g_slots[s].cpu_chase_recheck == 0) {
                    const bool is_ri_s = detect_runin_slot(s, ws, mf);
                    if (is_ri_s) {
                        const int hr = (static_cast<int>(mf) * 23 + s * 17) % 4;
                        g_slots[s].cpu_chase_roof = (hr == 0); // 25% re-roll for run-ins
                        g_slots[s].cpu_chase_recheck = 360;
                    } else {
                        const int h = (static_cast<int>(mf) * 17 + s * 11) % 5;
                        g_slots[s].cpu_chase_roof = (h != 0); // 80% re-roll for opponents
                        g_slots[s].cpu_chase_recheck = 300;
                    }
                }
            }
        }
    }
    g_human_was_elevated = any_human_elevated;
    (void)any_competitor_outside;

    for (int s = 0; s < kMaxSlots; ++s) {
        g_slots[s].started_this_tick = false;
    }

    for (int s = 0; s < kMaxSlots; ++s) {
        if (!slot_present(s)) continue;
        const auto w = wr(s);
        SlotTrack& st = g_slots[s];
        if (st.started_this_tick) {
            st.started_this_tick = false;
            continue;
        }

        float x = static_cast<float>(w.x());
        float y = static_cast<float>(w.y());
        float z = static_cast<float>(w.z());
        const s32 state = static_cast<s32>(w.state());
        const u16 abits = static_cast<u16>(w.area_bits());
        const s16 stam  = w.stamina();

        const bool is_mgr = is_manager_slot(w);
        if (!st.pos_init && mf <= 10u && state != 0xA3 && !is_mgr &&
            (static_cast<u8>(w.control_flags()) & nm::consts::WrestlerFlags::ControlFlags::kRunIn) == 0u) {
            st.initial_competitor = true;
        }
        const bool is_runin = detect_runin_slot(s, w, mf);
        if (is_mgr && st.zone == SlotZone::InsideCell) {
            // Round 9 Item 4: Accompanying valets/managers ALWAYS remain outside the Cell!
            st.zone = SlotZone::OutsideCell;
            if (std::fabs(x) < g_dims.out_w + 14.0f && z > -g_dims.out_d - 14.0f && z < g_dims.out_d_pos + 14.0f) {
                const float sgn = (x >= 0.0f) ? 1.0f : -1.0f;
                x = sgn * std::min(g_dims.out_w + 46.0f, g_dims.outer_max_x - 16.0f);
                z = std::clamp(z, -160.0f, 160.0f);
                w.x() = x; w.z() = z;
                w.body_x() = x; w.body_z() = z;
                w.area_bits() = 4u;
            }
        }

        if (!st.pos_init) {
            st.prev_x = x;
            st.prev_z = z;
            st.prev_stam = stam;
            st.prev_state = state;
            st.pos_init = true;
        }

        const float dx = x - st.prev_x;
        const float dz = z - st.prev_z;
        const float speed = std::sqrt(dx * dx + dz * dz);
        const int stam_drop = static_cast<int>(st.prev_stam) - static_cast<int>(stam);
        if (st.impact_cd > 0) st.impact_cd--;
        if (st.roof_hit_cd > 0) st.roof_hit_cd--;
        if (st.climb_anim_cd > 0) st.climb_anim_cd--;
        if (st.climb_cd > 0) st.climb_cd--;
        if (st.roof_mount_grace > 0) st.roof_mount_grace--;
        if (st.edge_throw_cd > 0) st.edge_throw_cd--;
        if (st.edge_teeter_cd > 0) st.edge_teeter_cd--;
        if (st.dismount_lock > 0) st.dismount_lock--;

        const int port = port_for_slot(s);
        const bool is_human = (port >= 0);

        // Run-in wrestlers enter on the ramp OUTSIDE the Cell:
        //  - Managers always stay outside the Cell.
        //  - Non-manager run-ins wait outside ONLY while the Cell is closed; as soon as ANY bay
        //    (+Z door, -Z right breach, -Z left breach) is open, they freely walk/sprint inside!
        //  - Crucially, exit stock state 0xA3 (which sprints straight down the ramp toward ringside forever
        //    when blocked by the locked Cell door) as soon as they reach the exterior of a closed Cell!
        if (is_runin) {
            if (!st.pos_init && st.zone == SlotZone::InsideCell &&
                (std::fabs(x) > g_dims.in_w - 6.0f || z < -(g_dims.in_d - 6.0f) || z > (g_dims.in_d_pos - 6.0f))) {
                st.zone = SlotZone::OutsideCell;
                st.climb_cd = 90;
            }
            if (state == 0xA3) {
                const bool can_sprint_in_door = !is_mgr && g_side_open[0] && in_door_x(x, -8.0f);
                if (can_sprint_in_door) {
                    if (z < g_dims.in_d_pos + 2.0f) {
                        st.zone = SlotZone::InsideCell;
                    }
                } else if (z <= g_dims.out_d_pos + 72.0f) {
                    st.zone = SlotZone::OutsideCell;
                    st.climb_cd = 90;
                    if (!is_mgr) {
                        st.cpu_chase_roof = (((static_cast<int>(mf) * 29 + s * 17) % 4) == 0);
                        st.cpu_chase_recheck = 360;
                    } else {
                        st.cpu_chase_roof = false;
                    }
                    w.area_bits() = 4u;
                    native::wh_change_state(static_cast<s32>(w.addr()), static_cast<s32>(nm::consts::WrestlerStateId::kIdle));
                    // Round 9 Item 11: Ensure run-in lock bit & late-phase lock are released immediately.
                    if (s < 4) {
                        const u16 sbit = nm::ref<u16>(nm::addr::rw_slot_sequence_lock_bits + static_cast<u32>(s * 2));
                        nm::match_lock_bits() &= static_cast<u16>(~(sbit | nm::consts::MatchWords::kLockLatePhase));
                    }
                    std::fprintf(stderr, "[hiac] Run-in slot %d reached locked Cell exterior (z=%.0f) -- holding outside until Cell opens or brawl spills out\n", s, z);
                }
            }
        } else if (!is_human) {
            // Never overwrite a HUMAN player's focus target (players must be able to focus run-ins immediately
            // via C-Right / focus button just like a regular match!). Only redirect CPU slots away from
            // unreachable exterior run-ins when the Cell is completely closed (or managers).
            const s32 cur_tgt = static_cast<s32>(w.target_slot());
            if (cur_tgt >= 0 && cur_tgt < kMaxSlots && cur_tgt != s && slot_present(cur_tgt) &&
                detect_runin_slot(cur_tgt, wr(cur_tgt), mf) &&
                (is_manager_slot(wr(cur_tgt)) || (!any_cell_bay_open() && !hiac_same_plane(s, cur_tgt)))) {
                int best_o = -1;
                float best_d = 1e9f;
                for (int o = 0; o < kMaxSlots; ++o) {
                    if (o == s || !slot_present(o)) continue;
                    if (detect_runin_slot(o, wr(o), mf)) continue;
                    const auto ow = wr(o);
                    const float d = std::hypot(static_cast<float>(ow.x()) - x, static_cast<float>(ow.z()) - z);
                    if (d < best_d) { best_d = d; best_o = o; }
                }
                if (best_o >= 0) {
                    w.target_slot() = best_o;
                }
            }
        }
        const u16 btn = is_human ? g_pads[port].btn : 0u;
        const u16 pressed = is_human ? tick_pressed[port] : 0u;
        const bool cu_held = (btn & kBtnCU) != 0u;
        const bool cu_edge = (pressed & kBtnCU) != 0u;
        const bool cd_held = (btn & kBtnCD) != 0u;
        const bool a_edge  = (pressed & kBtnA) != 0u;
        const bool b_edge  = (pressed & kBtnB) != 0u;
        const bool rev_edge = (pressed & (kBtnL | kBtnR)) != 0u;
        const bool special_edge = is_human ? tick_special[port] : false;

        // Raw screen-space input AND camera-relative world-space input (works from all 4 sides & any camera angle!).
        float raw_ix = 0.0f, raw_iz = 0.0f;
        if (is_human) {
            if (btn & kBtnDR) raw_ix += 1.0f;
            if (btn & kBtnDL) raw_ix -= 1.0f;
            if (btn & kBtnDU) raw_iz += 1.0f;
            if (btn & kBtnDD) raw_iz -= 1.0f;
            if (raw_ix == 0.0f && std::abs(int(g_pads[port].sx)) > 20) raw_ix = (g_pads[port].sx > 0) ? 1.0f : -1.0f;
            if (raw_iz == 0.0f && std::abs(int(g_pads[port].sy)) > 20) raw_iz = (g_pads[port].sy > 0) ? 1.0f : -1.0f;
        }
        float ix = raw_ix, iz = raw_iz;
        if (raw_ix != 0.0f || raw_iz != 0.0f) {
            cam_project_input(raw_ix, raw_iz, ix, iz);
        }

        const bool in_ring = (abits & 1u) != 0u;
        const bool on_apron = (abits & 2u) != 0u;

        // Strict WWE Hell in a Cell rule: Pinfalls only count INSIDE the ring!
        if (!in_ring && (state == 0x7A || state == 0x7B)) {
            native::wh_change_state(static_cast<s32>(w.addr()), static_cast<s32>(nm::consts::WrestlerStateId::kIdle));
        }

        // ---- State Machine per Slot ----
        switch (st.zone) {
        case SlotZone::InsideCell: {
            st.lift_y = 0.0f;

            // CPU ring-exit awareness is driven cleanly via hiac_ai_after_step() buttons; track wait counter here.
            if (in_ring) {
                if (!is_human && (any_in_alley || any_outside_or_roof) &&
                    state <= static_cast<s32>(nm::consts::WrestlerStateId::kRunning)) {
                    st.cpu_ring_wait++;
                } else {
                    st.cpu_ring_wait = 0;
                }
                break;
            }
            if (on_apron) {
                if (!is_human && (any_in_alley || any_outside_or_roof) &&
                    state == static_cast<s32>(nm::consts::WrestlerStateId::kIdle)) {
                    native::wh_change_state(static_cast<s32>(w.addr()), 0x6E);
                }
                // Round 8 Item #4: During ring-exit / apron-drop / knock-off transitions (0x9A/0x6E/0x70)
                // near tight Cell walls, do NOT skip the closed-wall containment clamp below!
                if (state != 0x9A && state != 0x6E && state != 0x70) {
                    break;
                }
            }

            // Transition InsideCell -> OutsideCell ONLY through an OPEN bay!
            if (g_side_open[0] && in_door_x(x, 6.0f) && z > g_dims.half_d_pos + 2.0f) {
                st.zone = SlotZone::OutsideCell;
                st.climb_cd = 12;
                break;
            }
            if (in_open_breach_x(x, 6.0f) && z < -g_dims.half_d - 2.0f) {
                st.zone = SlotZone::OutsideCell;
                st.climb_cd = 12;
                break;
            }
            if (g_side_open[1] && in_side_panel_z(z, 6.0f) && x > g_dims.half_w + 2.0f) {
                st.zone = SlotZone::OutsideCell;
                st.climb_cd = 12;
                break;
            }
            if (g_side_open[3] && in_side_panel_z(z, 6.0f) && x < -g_dims.half_w - 2.0f) {
                st.zone = SlotZone::OutsideCell;
                st.climb_cd = 12;
                break;
            }

            // 0. OMG! Cell Wall Break #4 (Special Button near a Wall-Groggy Opponent on ANY closed breakable bay!):
            {
                const bool has_special = ((static_cast<u8>(w.meter_flags()) & 0x04u) != 0u) ||
                                         native::logic_always_special_applies(w.addr());
                const bool can_launch_omg = !is_runin && has_special &&
                    (state <= static_cast<s32>(nm::consts::WrestlerStateId::kRunning) ||
                     (state == 0x1B && w.anim_frame() <= 3));
                const bool cpu_wants_omg = !is_human &&
                    (((native::qa_cli().hiac_qa == "omg4" || native::qa_cli().hiac_qa == "omg4_left") && mf >= 105u) ||
                     ((mf % 15u) == 0u));
                if (can_launch_omg && (special_edge || cpu_wants_omg)) {
                    int best_vic = -1;
                    float best_d = 165.0f;
                    int best_side = -1;
                    for (int o = 0; o < kMaxSlots; ++o) {
                        if (o == s || !slot_present(o)) continue;
                        if (g_slots[o].zone != SlotZone::InsideCell) continue;
                        u32 gw = 0u;
                        if (!hiac_wall_groggy_active(o, &gw)) continue;
                        const auto ow = wr(o);
                        const float d = std::hypot(static_cast<float>(ow.x()) - x, static_cast<float>(ow.z()) - z);
                        if (d < best_d) {
                            best_d = d;
                            best_vic = o;
                            const u16 wid = g_slots[o].wall_groggy_wid;
                            if (wid == kHiacWallIdDoorIn) best_side = 0;
                            else if (wid == kHiacWallIdPxPanelIn) best_side = 1;
                            else if (wid == kHiacWallIdBreachIn) best_side = 2;
                            else if (wid == kHiacWallIdBreachLeftIn) best_side = 4;
                            else if (wid == kHiacWallIdNxPanelIn) best_side = 3;
                        }
                    }
                    if (best_vic >= 0 && best_side >= 0 && start_omg4_wall_break(s, best_vic, best_side)) {
                        break;
                    }
                }
            }

            // 1. Wall-Groggy Strong-Strike Breakout Catch-All (+Z Cell door, -Z RIGHT & -Z LEFT announce-table panels):
            //    Primary trigger is hooked directly in native hit states (state 45/46 in glb, state 53 in gwm),
            //    matching In-Crowd Fighting. This fallback also catches direct strong-strike knockdowns (e.g. state 0x30)
            //    so ANY strong strike or running strike against a wall-groggy victim blasts them through!
            {
                u32 gw = 0u;
                if (hiac_wall_groggy_active(s, &gw) && gw != 0u) {
                    const bool struck_out = (state >= 0x2B && state <= 0x4E && state != 0x15) ||
                                            (stam_drop >= 3 && state != 0x15);
                    if (struck_out) {
                        bool strong_atk_near = false;
                        for (int o = 0; o < kMaxSlots; ++o) {
                            if (o == s || !slot_present(o)) continue;
                            const auto ow = wr(o);
                            if (is_strong_breakout_strike(static_cast<s32>(ow.state())) &&
                                std::hypot(static_cast<float>(ow.x()) - x, static_cast<float>(ow.z()) - z) < 135.0f) {
                                strong_atk_near = true;
                                break;
                            }
                        }
                        if (strong_atk_near && hiac_try_crash_through_wall(static_cast<u32>(w.addr()), gw)) {
                            break;
                        }
                    }
                }
            }

            // Cell wall shake & clank are fired EXCLUSIVELY by hiac_on_wall_impact() directly from stock
            // Irish-whip wall collisions, close-range face-smashes into walls, and knockback wall crashes
            // (NEVER from standing, blocking, or ordinary brawling near the fence!).

            // Safety fallback ONLY if a wild grapple / apron-exit animation clips across a CLOSED wall.
            const bool in_open_door   = g_side_open[0] && in_door_x(x, 2.0f) && z > 0.0f;
            const bool in_open_breach = in_open_breach_x(x, 2.0f) && z < 0.0f;
            const bool in_open_px     = g_side_open[1] && in_side_panel_z(z, 2.0f) && x > 0.0f;
            const bool in_open_nx     = g_side_open[3] && in_side_panel_z(z, 2.0f) && x < 0.0f;
            if ((!is_runin || state != 0xA3) && !in_open_door && !in_open_breach && !in_open_px && !in_open_nx &&
                (std::fabs(x) > g_dims.in_w - 2.0f || z < -(g_dims.in_d - 2.0f) || z > (g_dims.in_d_pos - 2.0f))) {
                x = std::clamp(x, -in_clamp_x(), in_clamp_x());
                z = std::clamp(z, -in_clamp_z(), in_clamp_z_pos());
                w.x() = x; w.z() = z;
                w.body_x() = x; w.body_z() = z;
            }
            break;
        }

        case SlotZone::OutsideCell: {
            st.lift_y = 0.0f;

            // Round 9 Item 4: Accompanying valets/managers stay outside the Cell walls throughout the match;
            // non-manager run-ins and all legal competitors freely walk INSIDE through ANY open bay!
            if (!is_mgr) {
                if (g_side_open[0] && in_door_x(x, 6.0f) && z < g_dims.in_d_pos + 2.0f && z > 200.0f) {
                    st.zone = SlotZone::InsideCell;
                    break;
                }
                if (in_open_breach_x(x, 6.0f) && z > -g_dims.in_d - 2.0f && z < -200.0f) {
                    st.zone = SlotZone::InsideCell;
                    break;
                }
            }

            // Safety fallback if a grapple animation ever pushed an outside wrestler past a CLOSED outer wall.
            const bool in_open_door   = g_side_open[0] && in_door_x(x, 2.0f) && z > 200.0f;
            const bool in_open_breach = in_open_breach_x(x, 2.0f) && z < -200.0f;
            const bool in_open_px     = g_side_open[1] && in_side_panel_z(z, 2.0f) && x > 200.0f;
            const bool in_open_nx     = g_side_open[3] && in_side_panel_z(z, 2.0f) && x < -200.0f;
            if (!in_open_door && !in_open_breach && !in_open_px && !in_open_nx &&
                std::fabs(x) < g_dims.out_w && z > -g_dims.out_d && z < g_dims.out_d_pos) {
                if (std::fabs(x) / g_dims.out_w >= std::fabs(z) / g_dims.out_d)
                    x = (x >= 0.0f) ? out_min_x() : -out_min_x();
                else
                    z = (z >= 0.0f) ? out_min_z_pos() : -out_min_z();
                w.x() = x; w.z() = z;
                w.body_x() = x; w.body_z() = z;
            }

            // Check adjacency to any climbable outer Cell wall (excluding open breakout gaps and standing on tables!).
            int adj_wall = -1;
            const bool on_table_now = (abits & 0x40u) != 0u;
            if (!on_table_now) {
                if (z >= -g_dims.half_d + 20.0f && z <= g_dims.half_d_pos - 20.0f && x >= g_dims.out_w - 6.0f && x <= climb_grab_x() &&
                    !(g_side_open[1] && in_side_panel_z(z, 10.0f))) {
                    adj_wall = 1; // +X right outer wall
                } else if (z >= -g_dims.half_d + 20.0f && z <= g_dims.half_d_pos - 20.0f && x <= -g_dims.out_w + 6.0f && x >= -climb_grab_x() &&
                           !(g_side_open[3] && in_side_panel_z(z, 10.0f))) {
                    adj_wall = 3; // -X left outer wall
                } else if (std::fabs(x) <= g_dims.half_w - 20.0f && z >= g_dims.out_d_pos - 6.0f && z <= climb_grab_z_pos() &&
                           !in_door_x(x, 10.0f)) {
                    adj_wall = 0; // +Z ramp-side outer wall
                } else if (std::fabs(x) <= g_dims.half_w - 20.0f && z <= -g_dims.out_d + 6.0f && z >= -climb_grab_z() &&
                           !in_open_breach_x(x, 10.0f) &&
                           (is_human || !(neg_z_blocked_by_tables() && neg_z_x_blocked_by_table(x, 24.0f)))) {
                    adj_wall = 2; // -Z front announce-table outer wall
                }
            }

            // Proper climb controls (camera-relative): ONLY C-Up (kBtnCU) + pushing toward the wall (or C-Up tap at wall)!
            // Non-manager run-ins can also climb if they rolled their 25% rooftop pursuit chance; managers never climb.
            const bool can_climb = !is_mgr && (st.climb_cd == 0) && (state <= static_cast<s32>(nm::consts::WrestlerStateId::kRunning));
            bool pushing_toward_wall = false;
            if (adj_wall == 1) pushing_toward_wall = (ix < -0.2f);
            else if (adj_wall == 3) pushing_toward_wall = (ix > 0.2f);
            else if (adj_wall == 0) pushing_toward_wall = (iz < -0.2f);
            else if (adj_wall == 2) pushing_toward_wall = (iz > 0.2f);

            bool want_climb = false;
            if (adj_wall >= 0 && can_climb) {
                if (is_human && ((cu_held && pushing_toward_wall) || cu_edge)) {
                    want_climb = true;
                } else if (!is_human && st.cpu_chase_roof && (any_on_roof || any_climbing)) {
                    want_climb = true;
                }
            }

            if (want_climb) {
                st.zone = SlotZone::AttachingWall;
                st.climb_wall = adj_wall;
                st.lift_y = kClimbMinY;
                st.climbed_above_drop = false;
                native::comm_emit_event(comm::EV_HIAC_CLIMB, s, -1, adj_wall);
                const float along_x = std::clamp(x, -g_dims.half_w + 24.0f, g_dims.half_w - 24.0f);
                const float along_z = std::clamp(z, -g_dims.half_d + 24.0f, g_dims.half_d_pos - 24.0f);
                if (adj_wall == 1) {
                    st.trans_x0 = x - 53.0f; st.trans_z0 = along_z;
                    st.trans_x1 =  g_dims.half_w; st.trans_z1 = along_z;
                    w.facing() = 3072;
                } else if (adj_wall == 3) {
                    st.trans_x0 = x + 53.0f; st.trans_z0 = along_z;
                    st.trans_x1 = -g_dims.half_w; st.trans_z1 = along_z;
                    w.facing() = 1024;
                } else if (adj_wall == 0) {
                    st.trans_x0 = along_x; st.trans_z0 = z - 53.0f;
                    st.trans_x1 = along_x; st.trans_z1 =  g_dims.half_d_pos;
                    w.facing() = 2048;
                } else {
                    st.trans_x0 = along_x; st.trans_z0 = z + 53.0f;
                    st.trans_x1 = along_x; st.trans_z1 = -g_dims.half_d;
                    w.facing() = 0;
                }
                w.x() = st.trans_x0; w.y() = 0.0f; w.z() = st.trans_z0;
                w.body_x() = st.trans_x0; w.body_y() = 0.0f; w.body_z() = st.trans_z0;
                w.area_bits() = 4u;
                st.trans_frames = 0;
                st.trans_total = 17;
                st.cur_hiac_anim = 0u;
                native::hiac_anim_set_slot(s, native::HiacAnimKind::kAttachWall);
                hiac_play_anim(s, native::kHiacCarrierAttachWall, 0, true);
                native::ringstage_pose(static_cast<s32>(w.addr()), 0, 0);
                native::aud_play_sound(kSfxCageCrash, 0x58, 0x80, 0, -1);
                std::fprintf(stderr, "[hiac] Slot %d smoothly attaching to outer Cell wall %d\n", s, adj_wall);
            }
            break;
        }

        case SlotZone::AttachingWall: {
            w.flags_80() = static_cast<u16>(w.flags_80() & ~8u);
            st.trans_frames++;
            // Ease any slight initial ringside-distance difference into exact +-385 over first 6 frames.
            const float ht = std::clamp(static_cast<float>(st.trans_frames) / 6.0f, 0.0f, 1.0f);
            const float hu = ht * ht * (3.0f - 2.0f * ht);
            const float nx = st.trans_x0 + (st.trans_x1 - st.trans_x0) * hu;
            const float nz = st.trans_z0 + (st.trans_z1 - st.trans_z0) * hu;
            st.lift_y = kClimbMinY;
            w.x() = nx; w.y() = 0.0f; w.z() = nz;
            w.body_x() = nx; w.body_y() = 0.0f; w.body_z() = nz;
            w.area_bits() = 4u;
            if (w.anim_frames_left() <= 0 || st.trans_frames >= st.trans_total) {
                native::hiac_anim_set_slot(s, native::HiacAnimKind::kNone);
                st.zone = SlotZone::ClimbingUp;
                st.lift_y = kClimbMinY;
                w.x() = st.trans_x1; w.y() = 0.0f; w.z() = st.trans_z1;
                w.body_x() = st.trans_x1; w.body_y() = 0.0f; w.body_z() = st.trans_z1;
                st.cur_hiac_anim = 0u;
                hiac_play_anim(s, kAnimClimbUp, 0, true); // kind=0 -> exact 0.00u/0.00deg handoff into 0x3207!
                native::ringstage_pose(static_cast<s32>(w.addr()), 0, 0);
            }
            break;
        }

        case SlotZone::DetachingWall: {
            w.flags_80() = static_cast<u16>(w.flags_80() & ~8u);
            st.trans_frames++;
            st.lift_y = st.detach_lift_y;
            float nx = st.trans_x0;
            float nz = st.trans_z0;
            // For authentic stock 0x3206 cage drop (50f from lift_y=218.0f):
            // frames 0..24 keep exact wall anchor so hands never clip into the Cell mesh;
            // frames 25..49 gently ease any tiny tight-barricade excess (if half+93 > outer_max-4)
            // so boots land cleanly inside the ringside barricade with zero 1-frame snap!
            if (st.use_stock_drop && st.trans_frames > 24) {
                const float t = std::clamp(static_cast<float>(st.trans_frames - 24) / 25.0f, 0.0f, 1.0f);
                const float u = t * t * (3.0f - 2.0f * t);
                nx = st.trans_x0 + (st.trans_xm - st.trans_x0) * u;
                nz = st.trans_z0 + (st.trans_zm - st.trans_z0) * u;
            }
            w.x() = nx; w.y() = 0.0f; w.z() = nz;
            w.body_x() = nx; w.body_y() = 0.0f; w.body_z() = nz;
            w.area_bits() = 4u;
            if (st.use_stock_drop && st.trans_frames == 38) {
                native::aud_play_sound(kSfxCageCrash, 0x48, 0x80, 0, -1);
            }
            if (w.anim_frames_left() <= 0 || st.trans_frames >= st.trans_total) {
                native::hiac_anim_set_slot(s, native::HiacAnimKind::kNone);
                const bool land_table = st.detach_to_table &&
                    ((st.detach_table_id == 1 && (nm::backstage_intact_bits() & 4u) != 0u) ||
                     (st.detach_table_id == 2 && native::table2_is_intact()));
                const int tid = st.detach_table_id;
                st.zone = SlotZone::OutsideCell;
                st.lift_y = 0.0f;
                st.use_stock_drop = false;
                st.detach_to_table = false;
                st.detach_table_id = 0;
                st.climbed_above_drop = false;
                st.climb_cd = 28;
                st.cur_hiac_anim = 0u;
                w.x() = st.trans_x1; w.z() = st.trans_z1;
                w.body_x() = st.trans_x1; w.body_z() = st.trans_z1;
                if (land_table) {
                    w.area_bits() = 0x40u;
                    w.y() = kRingMatY;
                    w.body_y() = kRingMatY;
                    w.zone_override() = (tid == 1)
                        ? static_cast<s32>(nm::addr::arena_zone_t28_default)
                        : static_cast<s32>(native::arena_table2_zone_t28());
                } else {
                    w.area_bits() = 4u;
                    w.y() = 0.0f;
                    w.body_y() = 0.0f;
                    w.zone_override() = 0u;
                }
                st.prev_x = st.trans_x1; st.prev_z = st.trans_z1;
                native::wh_change_state(static_cast<s32>(w.addr()), static_cast<s32>(nm::consts::WrestlerStateId::kIdle));
                native::ama_start_animation(static_cast<s32>(w.addr()), kAnimStandIdle, 0); // kind=0 -> exact 0.00u/0.00deg handoff!
                native::ringstage_pose(static_cast<s32>(w.addr()), 0, 0);                   // atomic pose/STREAM sync -> zero 1-frame teleport!
                std::fprintf(stderr, "[hiac] Slot %d cleanly dropped/dismounted Cell wall onto %s at (%.0f, %.0f)\n",
                             s, land_table ? (tid == 1 ? "ANNOUNCE TABLE 1" : "ANNOUNCE TABLE 2") : "floor",
                             st.trans_x1, st.trans_z1);
            }
            break;
        }

        case SlotZone::ClimbingUp:
        case SlotZone::ClimbingDown: {
            // Never allow stock ground-grapple checks to see a climber as downed on the mat.
            w.flags_80() = static_cast<u16>(w.flags_80() & ~8u);
            // Keep wrestler flush against the exact outer chain-link mesh (+-g_dims.half_w / +-g_dims.half_d) at 30 Hz.
            // hiac_owns_wrestler_state() prevents stock idle/walk dispatch from overwriting climb anims!
            auto clamp_wall_pos = [&](float& wx_io, float& wz_io) {
                if (st.climb_wall == 1) {
                    wx_io = g_dims.half_w;
                    w.facing() = 3072;
                    wz_io = std::clamp(wz_io, -g_dims.half_d + 24.0f, g_dims.half_d_pos - 24.0f);
                    if (g_side_open[1] && st.lift_y < g_dims.breach_h && in_side_panel_z(wz_io, 8.0f)) {
                        wz_io = (wz_io < 0.5f * (g_dims.side_panel_z0 + g_dims.side_panel_z1)) ? (g_dims.side_panel_z0 - 8.0f) : (g_dims.side_panel_z1 + 8.0f);
                    }
                } else if (st.climb_wall == 3) {
                    wx_io = -g_dims.half_w;
                    w.facing() = 1024;
                    wz_io = std::clamp(wz_io, -g_dims.half_d + 24.0f, g_dims.half_d_pos - 24.0f);
                    if (g_side_open[3] && st.lift_y < g_dims.breach_h && in_side_panel_z(wz_io, 8.0f)) {
                        wz_io = (wz_io < 0.5f * (g_dims.side_panel_z0 + g_dims.side_panel_z1)) ? (g_dims.side_panel_z0 - 8.0f) : (g_dims.side_panel_z1 + 8.0f);
                    }
                } else if (st.climb_wall == 0) {
                    wz_io = g_dims.half_d_pos;
                    w.facing() = 2048;
                    wx_io = std::clamp(wx_io, -g_dims.half_w + 24.0f, g_dims.half_w - 24.0f);
                    if (st.lift_y < g_dims.door_h && in_door_x(wx_io, 8.0f)) {
                        wx_io = (wx_io < 0.0f) ? (g_dims.door_x0 - 8.0f) : (g_dims.door_x1 + 8.0f);
                    }
                } else {
                    wz_io = -g_dims.half_d;
                    w.facing() = 0;
                    wx_io = std::clamp(wx_io, -g_dims.half_w + 24.0f, g_dims.half_w - 24.0f);
                    if (g_side_open[2] && st.lift_y < g_dims.breach_h && in_breach_x(wx_io, 8.0f)) {
                        wx_io = (wx_io < 0.5f * (g_dims.breach_x0 + g_dims.breach_x1)) ? (g_dims.breach_x0 - 8.0f) : (g_dims.breach_x1 + 8.0f);
                    }
                    if (g_breach_left_open && st.lift_y < g_dims.breach_h && in_breach_left_x(wx_io, 8.0f)) {
                        wx_io = (wx_io > -0.5f * (g_dims.breach_x0 + g_dims.breach_x1)) ? (-g_dims.breach_x0 + 8.0f) : (-g_dims.breach_x1 - 8.0f);
                    }
                }
            };
            clamp_wall_pos(x, z);
            w.x() = x; w.y() = 0.0f; w.z() = z;
            w.body_x() = x; w.body_z() = z;
            w.area_bits() = 4u;

            // Camera-relative wall orientation (consistent across all 4 walls and any camera orbit!).
            bool toward_wall = false;
            bool away_wall = false;
            if (st.climb_wall == 1)      { toward_wall = (ix < -0.2f); away_wall = (ix >  0.2f); }
            else if (st.climb_wall == 3) { toward_wall = (ix >  0.2f); away_wall = (ix < -0.2f); }
            else if (st.climb_wall == 0) { toward_wall = (iz < -0.2f); away_wall = (iz >  0.2f); }
            else                         { toward_wall = (iz >  0.2f); away_wall = (iz < -0.2f); }

            // Project screen-horizontal stick/D-pad onto the wall's tangent axis for intuitive lateral shimmy.
            float hgx = 0.0f, hgz = 0.0f;
            if (std::fabs(raw_ix) > 0.2f) cam_project_input(raw_ix, 0.0f, hgx, hgz);

            float climb_dir = 0.0f;
            float shimmy_dir = 0.0f;
            if (is_human) {
                if (b_edge) {
                    // Intentional jump/drop off wall back to ringside floor (NOT an uninitialized roof dive!)
                    st.zone = SlotZone::FallingOffCell;
                    st.vy = -1.5f;
                    st.vx = (st.climb_wall == 1) ? 3.5f : (st.climb_wall == 3 ? -3.5f : 0.0f);
                    st.vz = (st.climb_wall == 0) ? 3.5f : (st.climb_wall == 2 ? -3.5f : 0.0f);
                    st.fall_frames = 0;
                    st.dive_fall = false;
                    st.dive_target_slot = -1;
                    st.dive_target_table = 0;
                    st.climb_cd = 30;
                    st.cur_hiac_anim = 0u;
                    hiac_play_anim(s, kAnimDiveLaunch, 0xE, true);
                    break;
                }
                // Camera-relative wall-climb controls on ALL 4 walls:
                //  - During dismount_lock (right after climbing off roof onto wall), holding C-Up or Down
                //    continues downward cleanly and NEVER re-triggers upward climbing!
                //  - Screen-DOWN (raw_iz < -0.2) ALWAYS climbs DOWN.
                //  - Screen-UP (raw_iz > 0.2) climbs UP (unless dismount_lock is still active).
                //  - Holding C-Up + pushing toward the wall climbs UP when already ClimbingUp.
                //  - Holding C-Up alone continues in the current vertical direction.
                if (st.dismount_lock > 0) {
                    if (raw_iz < -0.2f || cu_held || away_wall) {
                        climb_dir = -1.0f;
                        st.zone = SlotZone::ClimbingDown;
                    }
                } else if (raw_iz < -0.2f) {
                    climb_dir = -1.0f;
                    st.zone = SlotZone::ClimbingDown;
                } else if (raw_iz > 0.2f || (cu_held && toward_wall && st.zone == SlotZone::ClimbingUp)) {
                    climb_dir = 1.0f;
                    st.zone = SlotZone::ClimbingUp;
                } else if (st.zone == SlotZone::ClimbingDown && cu_held) {
                    climb_dir = -1.0f;
                } else if (st.zone == SlotZone::ClimbingUp && cu_held && !away_wall) {
                    climb_dir = 1.0f;
                } else if (std::fabs(raw_ix) > 0.2f) {
                    if (st.climb_wall == 0 || st.climb_wall == 2) {
                        shimmy_dir = (hgx > 0.15f) ? 1.0f : (hgx < -0.15f ? -1.0f : 0.0f);
                    } else {
                        shimmy_dir = (hgz > 0.15f) ? 1.0f : (hgz < -0.15f ? -1.0f : 0.0f);
                    }
                }
            } else {
                climb_dir = (st.zone == SlotZone::ClimbingDown) ? -1.0f : 1.0f;
            }

            // Authentic stock No Mercy Steel Cage climbing animations (up/down/left/right/hang).
            const bool has_spec = (w.meter_flags() & 0x04u) != 0u;
            u32 anim = kAnimClimbHold;
            if (climb_dir > 0.1f) {
                anim = has_spec ? kAnimClimbUpFast : kAnimClimbUp;
            } else if (climb_dir < -0.1f) {
                anim = has_spec ? kAnimClimbDownFast : kAnimClimbDown;
            } else if (std::fabs(shimmy_dir) > 0.1f) {
                // Mirror left/right animation to match wrestler facing direction on each wall.
                const bool anim_right = (st.climb_wall == 0 || st.climb_wall == 3) ? (shimmy_dir < 0.0f) : (shimmy_dir > 0.0f);
                anim = anim_right ? (has_spec ? kAnimClimbRightFast : kAnimClimbRight)
                                  : (has_spec ? kAnimClimbLeftFast  : kAnimClimbLeft);
            }
            hiac_play_anim(s, anim, 0xE);

            // Stock No Mercy Steel Cage climb cadence (verified from ovl_e @ 30 Hz):
            //   Up: 2.58f normal / 3.25f special, scaled smoothly by spirit & limb condition
            //   Down: 2.05f normal / 2.61f special | Lateral shimmy: 1.70f normal / 2.18f special
            const float spirit_norm = std::clamp(static_cast<float>(w.spirit()) / 100.0f, 0.0f, 1.0f);
            const float fatigue_scale = 0.85f + 0.15f * spirit_norm;
            const float up_speed = (has_spec ? 3.25f : 2.58f) * fatigue_scale;
            const float dn_speed = (has_spec ? 2.61f : 2.05f);
            if (climb_dir > 0.1f)      st.lift_y += climb_dir * up_speed;
            else if (climb_dir < -0.1f) st.lift_y += climb_dir * dn_speed;
            if (st.lift_y >= kStockDropY) st.climbed_above_drop = true;

            if (std::fabs(shimmy_dir) > 0.1f) {
                const float sspeed = has_spec ? 2.18f : 1.70f;
                if (st.climb_wall == 0 || st.climb_wall == 2) x += shimmy_dir * sspeed;
                else                                          z += shimmy_dir * sspeed;
                clamp_wall_pos(x, z);
                w.x() = x; w.z() = z;
                w.body_x() = x; w.body_z() = z;
            }

            // Check if a stock 0x3206 drop from this wall position lands squarely on an intact announce table!
            int drop_tid = 0;
            float drop_tx = x, drop_tz = z;
            const bool drop_onto_table = (st.climb_wall == 2) &&
                find_intact_table_landing(x + 12.5f, -g_dims.half_d - 93.0f, drop_tid, drop_tx, drop_tz);
            const float eff_drop_y = drop_onto_table ? (kStockDropY + kRingMatY) : kStockDropY;
            const bool can_stock_drop_now = st.climbed_above_drop && climb_dir < -0.1f &&
                st.lift_y <= eff_drop_y && (!drop_onto_table || st.lift_y >= eff_drop_y - 16.0f);

            const float top_y = climb_top_y();
            if (st.lift_y >= top_y - 5.0f && climb_dir > 0.1f) {
                // Single continuous, 100% pure native C++ 19-bone AKI animation (kMountRoof, 75f @ 30 Hz):
                // kind=6 (flags=2|4): smoothly blends any mid-stride climb limbs over 5f WITHOUT settle_keys
                // subtracting bz=+33 -> ZERO 1-foot forward-and-back clip into the Cell wall!
                st.zone = SlotZone::MountingRoof;
                st.mount_stage = 0;
                st.lift_y = top_y;
                st.trans_x0 = x;
                st.trans_z0 = z;
                st.trans_x1 = x;
                st.trans_z1 = z;
                if (st.climb_wall == 1)      st.trans_x1 =  roof_mount_x();
                else if (st.climb_wall == 3) st.trans_x1 = -roof_mount_x();
                else if (st.climb_wall == 0) st.trans_z1 =  roof_mount_z_pos();
                else                         st.trans_z1 = -roof_mount_z();
                st.trans_frames = 0;
                st.trans_total = 75;
                st.cur_hiac_anim = 0u;
                native::hiac_anim_set_slot(s, native::HiacAnimKind::kMountRoof);
                hiac_play_anim(s, native::kHiacCarrierMountRoof, 6, true);
                native::ringstage_pose(static_cast<s32>(w.addr()), 0, 0);
                native::aud_play_sound(kSfxCageCrash, 0x60, 0x80, 0, -1);
                std::fprintf(stderr, "[hiac] Slot %d reached top bar (Y=%.0f) -- hoisting smoothly onto Cell roof...\n", s, g_dims.roof_y);
            } else if (st.lift_y > top_y) {
                st.lift_y = top_y;
            } else if (can_stock_drop_now) {
                // Authentic stock WWF No Mercy Steel Cage drop (0x3206, 50f @ 30 Hz):
                // Drops from Y=218 onto floor (Y=0) or Y=308 onto intact Announce Table (Y=90) with 0.00u clip!
                st.zone = SlotZone::DetachingWall;
                st.use_stock_drop = true;
                st.detach_to_table = drop_onto_table;
                st.detach_table_id = drop_onto_table ? drop_tid : 0;
                st.detach_lift_y = eff_drop_y;
                st.lift_y = eff_drop_y;
                st.trans_x0 = x;
                st.trans_z0 = z;
                const float ox_lim = g_dims.outer_max_x - 4.0f;
                const float oz_max = outer_z_max_at(x) - 4.0f;
                const float oz_min = g_dims.outer_min_z + 4.0f;
                float raw_x1 = x, raw_z1 = z;
                if (st.climb_wall == 1)      { raw_x1 =  g_dims.half_w + 93.0f; raw_z1 = z + 12.5f; }
                else if (st.climb_wall == 3) { raw_x1 = -g_dims.half_w - 93.0f; raw_z1 = z - 12.5f; }
                else if (st.climb_wall == 0) { raw_x1 = x - 12.5f; raw_z1 =  g_dims.half_d_pos + 93.0f; }
                else                         { raw_x1 = x + 12.5f; raw_z1 = -g_dims.half_d - 93.0f; }
                if (drop_onto_table) {
                    st.trans_x1 = drop_tx;
                    st.trans_z1 = drop_tz;
                } else {
                    st.trans_x1 = std::clamp(raw_x1, -ox_lim, ox_lim);
                    st.trans_z1 = std::clamp(raw_z1, oz_min, oz_max);
                }
                // Shift anchor smoothly on frames 25..49 ONLY by clamp/table-center delta so f=49 -> Idle has 0.00u pop!
                st.trans_xm = x + (st.trans_x1 - raw_x1);
                st.trans_zm = z + (st.trans_z1 - raw_z1);
                st.trans_frames = 0;
                st.trans_total = 50;
                st.cur_hiac_anim = 0u;
                native::hiac_anim_set_slot(s, native::HiacAnimKind::kNone);
                hiac_play_anim(s, kAnimClimbDrop, 6, true); // kind=6 (flags=2|4) -> zero 1-foot forward-and-back clip!
                native::ringstage_pose(static_cast<s32>(w.addr()), 0, 0);
                std::fprintf(stderr, "[hiac] Slot %d dropping from Cell wall via stock NM 0x3206 at Y=%.0f -> %s (%.0f, %.0f)\n",
                             s, eff_drop_y, drop_onto_table ? "TABLE" : "floor", st.trans_x1, st.trans_z1);
            } else if (st.lift_y <= kClimbMinY && climb_dir < -0.1f) {
                // Low back-off before reaching drop height: pure native C++ kDetachWall (17f -> smooth handoff onto Y=0).
                st.zone = SlotZone::DetachingWall;
                st.use_stock_drop = false;
                st.detach_to_table = false;
                st.detach_table_id = 0;
                st.detach_lift_y = kClimbMinY;
                st.lift_y = kClimbMinY;
                st.trans_x0 = x;
                st.trans_z0 = z;
                st.trans_xm = x;
                st.trans_zm = z;
                st.trans_x1 = x;
                st.trans_z1 = z;
                if (st.climb_wall == 1)      st.trans_x1 =  dismount_x();
                else if (st.climb_wall == 3) st.trans_x1 = -dismount_x();
                else if (st.climb_wall == 0) st.trans_z1 =  dismount_z_pos();
                else                         st.trans_z1 = -dismount_z();
                st.trans_frames = 0;
                st.trans_total = 17;
                st.cur_hiac_anim = 0u;
                native::hiac_anim_set_slot(s, native::HiacAnimKind::kDetachWall);
                hiac_play_anim(s, native::kHiacCarrierDetachWall, 6, true);
                native::ringstage_pose(static_cast<s32>(w.addr()), 0, 0);
            } else if (st.lift_y < kClimbMinY) {
                st.lift_y = kClimbMinY;
            }
            break;
        }

        case SlotZone::MountingRoof: {
            w.flags_80() = static_cast<u16>(w.flags_80() & ~8u);
            st.trans_frames++;
            // Lock wall-inward facing and FIXED root throughout the entire 75f native AKI mount!
            if (st.climb_wall == 1)      w.facing() = 3072;
            else if (st.climb_wall == 3) w.facing() = 1024;
            else if (st.climb_wall == 0) w.facing() = 2048;
            else                         w.facing() = 0;

            st.lift_y = climb_top_y();
            w.x() = st.trans_x0; w.y() = 0.0f; w.z() = st.trans_z0;
            w.body_x() = st.trans_x0; w.body_y() = 0.0f; w.body_z() = st.trans_z0;
            w.area_bits() = 4u;

            if (std::getenv("WCW_HIAC_TRACE") && (st.trans_frames == 1 || (st.trans_frames % 10) == 0 || st.trans_frames >= st.trans_total - 2)) {
                const u32 off = static_cast<u32>(s * 0xC0);
                const s32 bleft = *P<s32>(nm::addr::anim_stream_bytes_left + off);
                const f32 pelv_y = *P<f32>(nm::addr::slot_bone_bounds + static_cast<u32>(s * 0xB24) + 124u + 0x58u);
                const f32 pelv_z = *P<f32>(nm::addr::slot_bone_bounds + static_cast<u32>(s * 0xB24) + 124u + 0x5Cu);
                std::fprintf(stderr, "[hiac-trace] Mount slot=%d tf=%d/%d anim_f=%d left=%d stream_left=%d pelv=(y=%.1f,z=%.1f)\n",
                             s, st.trans_frames, st.trans_total, (int)w.anim_frame(), (int)w.anim_frames_left(), (int)bleft, pelv_y, pelv_z);
                std::fflush(stderr);
            }

            if (w.anim_frames_left() <= 0 || st.trans_frames >= st.trans_total) {
                native::hiac_anim_set_slot(s, native::HiacAnimKind::kNone);
                st.zone = SlotZone::OnRoof;
                st.lift_y = g_dims.roof_y;
                st.roof_mount_grace = 35;
                st.climb_cd = (!is_human && native::qa_cli().hiac_qa == "climb") ? 9999 : 25;
                st.edge_teeter_phase = -1;
                st.edge_teeter_wall = -1;
                st.roof_solo_ticks = 0;
                st.cur_hiac_anim = 0u;
                w.x() = st.trans_x1; w.y() = 0.0f; w.z() = st.trans_z1;
                w.body_x() = st.trans_x1; w.body_y() = 0.0f; w.body_z() = st.trans_z1;
                st.prev_x = st.trans_x1; st.prev_z = st.trans_z1;
                native::wh_change_state(static_cast<s32>(w.addr()), static_cast<s32>(nm::consts::WrestlerStateId::kIdle));
                native::ama_start_animation(static_cast<s32>(w.addr()), kAnimStandIdle, 0);
                native::ringstage_pose(static_cast<s32>(w.addr()), 0, 0);
                std::fprintf(stderr, "[hiac] Slot %d climbed smoothly onto Cell roof & stood up at (%.0f, %.0f)!\n",
                             s, st.trans_x1, st.trans_z1);
            }
            break;
        }

        case SlotZone::DismountingToWall: {
            w.flags_80() = static_cast<u16>(w.flags_80() & ~8u);
            st.trans_frames++;
            // Native C++ kDismountRoof (67f, fixed lift_y=climb_top_y()): ease initial rim-offset into wall plane over 6 frames.
            const float ht = std::clamp(static_cast<float>(st.trans_frames) / 6.0f, 0.0f, 1.0f);
            const float hu = ht * ht * (3.0f - 2.0f * ht);
            const float nx = st.trans_x0 + (st.trans_x1 - st.trans_x0) * hu;
            const float nz = st.trans_z0 + (st.trans_z1 - st.trans_z0) * hu;
            st.lift_y = climb_top_y();
            w.x() = nx; w.y() = 0.0f; w.z() = nz;
            w.body_x() = nx; w.body_y() = 0.0f; w.body_z() = nz;
            w.area_bits() = 4u;
            if (w.anim_frames_left() <= 0 || st.trans_frames >= st.trans_total) {
                native::hiac_anim_set_slot(s, native::HiacAnimKind::kNone);
                st.zone = SlotZone::ClimbingDown;
                st.climbed_above_drop = true; // descending from roof always finishes with stock NM 0x3206 drop at Y=218!
                st.dismount_lock = 28; // lock downward climb briefly so holding descent direction + C-Up never bounces up!
                st.lift_y = climb_top_y();
                if (st.climb_wall == 1)      w.facing() = 3072;
                else if (st.climb_wall == 3) w.facing() = 1024;
                else if (st.climb_wall == 0) w.facing() = 2048;
                else                         w.facing() = 0;
                w.x() = st.trans_x1; w.y() = 0.0f; w.z() = st.trans_z1;
                w.body_x() = st.trans_x1; w.body_y() = 0.0f; w.body_z() = st.trans_z1;
                st.cur_hiac_anim = 0u;
                hiac_play_anim(s, kAnimClimbDown, 0, true);
                native::ringstage_pose(static_cast<s32>(w.addr()), 0, 0);
            }
            break;
        }

        case SlotZone::OnRoof: {
            st.lift_y = g_dims.roof_y;
            if (abits != 4u) w.area_bits() = 4u;
            if (y > 2.0f && state <= static_cast<s32>(nm::consts::WrestlerStateId::kRunning)) {
                w.y() = 0.0f;
            }

            const float rw_x = roof_walk_x();
            const float rw_z = roof_walk_z();
            const float rw_z_pos = roof_walk_z_pos();
            const float rim_x = roof_rim_x();
            const float rim_z = roof_rim_z();
            const float rim_z_pos = roof_rim_z_pos();

            // Helper: determine nearest roof rim (0=+Z, 1=+X, 2=-Z, 3=-X) and outward unit vector.
            auto roof_edge_for = [&](float rx, float rz, float margin, int& out_wall, float& out_dx, float& out_dz) -> bool {
                const float dx_m = std::fabs(rx) - (rw_x - margin);
                const float dz_pos_m = rz - (rw_z_pos - margin);
                const float dz_neg_m = (-rz) - (rw_z - margin);
                const float dz_m = std::max(dz_pos_m, dz_neg_m);
                if (dx_m < 0.0f && dz_m < 0.0f) return false;
                if (dx_m >= dz_m) {
                    out_wall = (rx >= 0.0f) ? 1 : 3;
                    out_dx = (rx >= 0.0f) ? 1.0f : -1.0f;
                    out_dz = 0.0f;
                } else {
                    out_wall = (dz_pos_m >= dz_neg_m) ? 0 : 2;
                    out_dx = 0.0f;
                    out_dz = (out_wall == 0) ? 1.0f : -1.0f;
                }
                return true;
            };

            // 0. Authentic 3-Phase WWF No Mercy Stage-Edge Teeter Chain (0x32F4 -> 0x32F6 -> 0x32F8 -> Idle):
            //    Plays through cleanly ONCE and recovers naturally (NEVER loops 0x32F4!).
            if (st.edge_teeter_phase >= 0) {
                const bool fast_recover = is_human && (a_edge || b_edge || cu_edge);
                if (w.anim_frames_left() <= 0 || fast_recover) {
                    st.edge_teeter_phase++;
                    if (st.edge_teeter_phase == 1) {
                        hiac_play_anim(s, kAnimEdgeTeeter1, 3, true);
                    } else if (st.edge_teeter_phase == 2) {
                        hiac_play_anim(s, kAnimEdgeTeeter2, 3, true);
                    } else {
                        st.edge_teeter_phase = -1;
                        st.edge_teeter_wall = -1;
                        st.edge_teeter_cd = 60;
                        st.cur_hiac_anim = 0u;
                        native::wh_change_state(static_cast<s32>(w.addr()), static_cast<s32>(nm::consts::WrestlerStateId::kIdle));
                        native::ama_start_animation(static_cast<s32>(w.addr()), kAnimStandIdle, 2);
                        break;
                    }
                }
                // Match outward running facing (0=+Z, 1024=+X, 2048=-Z, 3072=-X) for forward-whipped teeter 0x32F5->0x32F9 (ZERO 180-deg flip!).
                if (st.edge_teeter_wall == 1)      { x =  rim_x; w.facing() = 1024; }
                else if (st.edge_teeter_wall == 3) { x = -rim_x; w.facing() = 3072; }
                else if (st.edge_teeter_wall == 0) { z =  rim_z_pos; w.facing() = 0; }
                else                               { z = -rim_z; w.facing() = 2048; }
                x = std::clamp(x, -rim_x, rim_x);
                z = std::clamp(z, -rim_z, rim_z_pos);
                w.x() = x; w.y() = 0.0f; w.z() = z;
                w.body_x() = x; w.body_z() = z;
                break;
            }

            // 1. Controlled Roof-Hole Descent (press C-Up near any broken center roof panel -> pure-C++ 01697 or 01695!).
            if (is_human && cu_edge && !(btn & (kBtnA | kBtnB)) && !a_edge && !b_edge &&
                st.climb_cd == 0 && state <= static_cast<s32>(nm::consts::WrestlerStateId::kRunning)) {
                const int near_hole = nearest_broken_hole(x, z, 54.0f);
                if (near_hole >= 0) {
                    const bool prefer_hang = cd_held || (state == static_cast<s32>(nm::consts::WrestlerStateId::kRunning));
                    start_controlled_hole_descent(s, near_hole, prefer_hang);
                    break;
                }
            }

            // 2. Deliberate DIVING OFF THE ROOF onto ringside floor or announce table (Round 8 Item #19):
            //    Checked BEFORE Climb Down so C-Up + A/B NEVER dismounts instead of diving!
            //    Primary human trigger also intercepts inside gce_wrestler_state_1_standing via
            //    hiac_try_roof_dive_from_step() BEFORE stock strike/grapple consumes A/B.
            //    Corner-safe best-dot rim picker ensures corner roof positions pick the direction the player faces/pushes.
            if (st.roof_mount_grace == 0 && state <= static_cast<s32>(nm::consts::WrestlerStateId::kRunning)) {
                const s32 fac = w.facing();
                const float frad = static_cast<float>(fac & 0x0FFF) * (3.14159265f / 2048.0f);
                const float fvx = std::sin(frad), fvz = std::cos(frad);
                struct RimCand { bool near; float nx, nz; };
                const RimCand cands[4] = {
                    { (z <= -rw_z + 48.0f),     0.0f, -1.0f },
                    { (x >=  rw_x - 48.0f),     1.0f,  0.0f },
                    { (x <= -rw_x + 48.0f),    -1.0f,  0.0f },
                    { (z >=  rw_z_pos - 48.0f), 0.0f,  1.0f },
                };
                float best_score = 0.25f;
                float ox = 0.0f, oz = 0.0f;
                for (const auto& c : cands) {
                    if (!c.near) continue;
                    const float sc = std::max(fvx * c.nx + fvz * c.nz, ix * c.nx + iz * c.nz);
                    if (sc > best_score) { best_score = sc; ox = c.nx; oz = c.nz; }
                }

                if (ox != 0.0f || oz != 0.0f) {
                    bool opp_nearby_on_roof = false;
                    for (int o = 0; o < kMaxSlots; ++o) {
                        if (o != s && slot_present(o) && g_slots[o].zone == SlotZone::OnRoof) {
                            const auto ow = wr(o);
                            if (std::hypot(static_cast<float>(ow.x()) - x, static_cast<float>(ow.z()) - z) < 145.0f) {
                                opp_nearby_on_roof = true;
                                break;
                            }
                        }
                    }
                    const RoofDiveTarget preview = find_roof_dive_target(s, ox, oz);
                    const bool ab_trig = b_edge || a_edge || ((btn & (kBtnA | kBtnB)) != 0u && cu_held);
                    const bool explicit_dive = is_human && (preview.slot >= 0) && cu_held && ab_trig;
                    const bool natural_dive  = is_human && !opp_nearby_on_roof && (preview.slot >= 0) && (b_edge || a_edge);
                    const bool qa_auto_dive  = (!is_human && s == 0 && is_dive_qa && mf >= 95u);
                    if (explicit_dive || natural_dive || qa_auto_dive) {
                        start_fall_off_cell(s, ox, oz, true, s);
                        break;
                    }
                }
            }

            // 3. Deliberate camera-relative climb back down from any roof edge (require >= 4f C-Up-only hold
            //    without A/B so pressing C-Up+A/B for a roof dive NEVER misfires into dismounting!).
            if (is_human && cu_held && !(btn & (kBtnA | kBtnB)) && !a_edge && !b_edge) {
                st.cu_hold_ticks = std::min(30, st.cu_hold_ticks + 1);
            } else {
                st.cu_hold_ticks = 0;
            }
            if (is_human && st.cu_hold_ticks >= 4 && !(btn & (kBtnA | kBtnB)) && !a_edge && !b_edge &&
                st.climb_cd == 0 && state <= static_cast<s32>(nm::consts::WrestlerStateId::kRunning)) {
                int edge_w = -1;
                float out_x = 0.0f, out_z = 0.0f;
                if (roof_edge_for(x, z, 54.0f, edge_w, out_x, out_z)) {
                    const bool blocked_bay =
                        (edge_w == 2 && in_open_breach_x(x, 8.0f)) ||
                        (edge_w == 0 && in_door_x(x, 8.0f)) ||
                        (edge_w == 1 && g_side_open[1] && in_side_panel_z(z, 8.0f)) ||
                        (edge_w == 3 && g_side_open[3] && in_side_panel_z(z, 8.0f));
                    if (!blocked_bay) {
                        const float push_dot = ix * out_x + iz * out_z;
                        const bool want_dismount = (push_dot >= -0.25f);
                        if (want_dismount) {
                            st.cu_hold_ticks = 0;
                            start_dismount_to_wall(s, edge_w, x, z);
                            std::fprintf(stderr, "[hiac] Slot %d climbing down from Cell roof onto wall %d\n", s, edge_w);
                            break;
                        }
                    }
                }
            }

            // 4. Deliberate WWE '13-Style ROOF EDGE THROWS with Fair Reversal Window (SlotZone::RoofThrowSetup):
            //    Method A: Opponent is teetering at a roof rim -> walk up + A/B or Strike (attacker must be standing/striking!).
            //    Method B: Attacker holds a standing grapple lock (EXCLUSIVELY state 0x51 = wrestler_state_81_grapple_attacker,
            //              opponent EXCLUSIVELY state 0x52 = wrestler_state_82_grappled_man) near any roof rim -> push toward
            //              rim + A/B! NEVER hijack an active Special / Finisher / Grapple Move (states 0x55..0x62) and NEVER
            //              allow a grapple/move receiver (0x52, 0x56, 0x5A, 0x5C, 0x5E, 0x60) to clip up and throw the attacker!
            if (st.edge_throw_cd == 0 && st.roof_mount_grace == 0) {
                const bool in_grapple_lock_atk = (state == 0x51);
                const bool in_strike_atk       = (state == 0x07 || state == 0x08 || (state >= 0x22 && state <= 0x2A));
                const bool in_active_move      = (state >= 0x55 && state <= 0x62);
                const bool is_attacker_valid   = !in_active_move &&
                    (state <= static_cast<s32>(nm::consts::WrestlerStateId::kRunning) || in_strike_atk || in_grapple_lock_atk);
                const bool has_spec            = (w.meter_flags() & 0x04u) != 0u;
                for (int o = 0; is_attacker_valid && o < kMaxSlots; ++o) {
                    if (o == s || !slot_present(o) || g_slots[o].zone != SlotZone::OnRoof) continue;
                    if (g_slots[o].roof_mount_grace > 0) continue;
                    const auto ow = wr(o);
                    const s32 ostate = static_cast<s32>(ow.state());
                    // Never interrupt a wrestler who is actively executing or taking a Special / Grapple move!
                    if (ostate >= 0x55 && ostate <= 0x62) continue;
                    const float ox_p = static_cast<float>(ow.x());
                    const float oz_p = static_cast<float>(ow.z());
                    const float odist = std::hypot(ox_p - x, oz_p - z);
                    if (odist > 125.0f) continue;

                    int edge_w = -1;
                    float dx_e = 0.0f, dz_e = 0.0f;
                    bool initiate_throw = false;

                    if (g_slots[o].edge_teeter_phase >= 0 && g_slots[o].edge_teeter_wall >= 0) {
                        edge_w = g_slots[o].edge_teeter_wall;
                        dx_e = (edge_w == 1) ? 1.0f : (edge_w == 3 ? -1.0f : 0.0f);
                        dz_e = (edge_w == 0) ? 1.0f : (edge_w == 2 ? -1.0f : 0.0f);
                        initiate_throw = (is_human && (a_edge || b_edge)) || in_strike_atk || in_grapple_lock_atk;
                    } else if (in_grapple_lock_atk && ostate == 0x52) {
                        const bool near_rim = roof_edge_for(ox_p, oz_p, 78.0f, edge_w, dx_e, dz_e) ||
                                              roof_edge_for(x, z, 78.0f, edge_w, dx_e, dz_e);
                        if (near_rim && odist <= 110.0f) {
                            const bool pushing_to_edge = (ix * dx_e + iz * dz_e) > 0.25f;
                            const bool direct_throw =
                                (is_human && (a_edge || b_edge) && pushing_to_edge) ||
                                (!is_human && (has_spec || ow.stamina() < 120));
                            if (direct_throw) {
                                initiate_throw = true;
                            }
                        }
                    }

                    if (initiate_throw && start_throw_off_cell_6(s, o, edge_w)) {
                        break;
                    }
                }
                if (st.zone != SlotZone::OnRoof) break;
            }

            // 5. OPEN ROOF HOLES: Invisible solid perimeter collision around broken roof panels (Round 9 Item 9).
            //    Walking, running, fighting, or being Irish whipped over an open hole NEVER causes an accidental
            //    fall! Passage is ONLY via intentional climb-down (C-Up at rim) or qualifying move impact in
            //    hiac_on_roof_impact() (plus intentional C-Up + B dive through the hole).
            {
                constexpr float kHolePad = 18.0f;
                for (int pid = 0; pid < 4; ++pid) {
                    if (g_panel_hp[pid] != 0u) continue;
                    float hx0 = 0.0f, hx1 = 0.0f, hz0 = 0.0f, hz1 = 0.0f;
                    panel_bounds(pid, hx0, hx1, hz0, hz1);
                    const float ex0 = hx0 - kHolePad, ex1 = hx1 + kHolePad;
                    const float ez0 = hz0 - kHolePad, ez1 = hz1 + kHolePad;
                    if (x > ex0 && x < ex1 && z > ez0 && z < ez1) {
                        // Push smoothly out to the nearest solid rim edge (never into an adjacent broken panel!).
                        const float d_px = ex1 - x;
                        const float d_nx = x - ex0;
                        const float d_pz = ez1 - z;
                        const float d_nz = z - ez0;
                        auto edge_solid = [&](int e) -> bool {
                            if (e == 0) return (pid & 1) != 0 || g_panel_hp[pid | 1] != 0u;
                            if (e == 1) return (pid & 1) == 0 || g_panel_hp[pid & ~1] != 0u;
                            if (e == 2) return (pid & 2) != 0 || g_panel_hp[pid | 2] != 0u;
                            return (pid & 2) == 0 || g_panel_hp[pid & ~2] != 0u;
                        };
                        const float pen[4] = {
                            d_px + (edge_solid(0) ? 0.0f : 500.0f),
                            d_nx + (edge_solid(1) ? 0.0f : 500.0f),
                            d_pz + (edge_solid(2) ? 0.0f : 500.0f),
                            d_nz + (edge_solid(3) ? 0.0f : 500.0f),
                        };
                        int best_e = 0;
                        for (int e = 1; e < 4; ++e) if (pen[e] < pen[best_e]) best_e = e;
                        if (best_e == 0)      x = ex1;
                        else if (best_e == 1) x = ex0;
                        else if (best_e == 2) z = ez1;
                        else                  z = ez0;
                        w.x() = x; w.z() = z;
                        w.body_x() = x; w.body_z() = z;
                        // Stop whipped running cleanly at an open roof-hole rim too!
                        if (state == static_cast<s32>(nm::consts::WrestlerStateId::kRunning) &&
                            (static_cast<u16>(w.run_flags()) & 0x20u) != 0u) {
                            w.run_flags() = 0u;
                            native::wh_change_state(static_cast<s32>(w.addr()), static_cast<s32>(nm::consts::WrestlerStateId::kIdle));
                        }
                    }
                }
                if (is_human && cu_held && b_edge) {
                    const int hole_id = nearest_broken_hole(x, z, 42.0f);
                    if (hole_id >= 0) {
                        start_fall_through_roof(s, hole_id, true, s);
                        break;
                    }
                }
            }

            // 6. ROOF EDGE COLLISION -> IRISH-WHIP-ONLY STAGE-EDGE TEETER (Round 9 Item 10):
            //    Stock WWF No Mercy Irish whip running is state == kRunning (0x03) with (run_flags() & 0x20) != 0
            //    (or state 0x0C whip-stagger). Stop whipped running cleanly using No Mercy's stage-edge teeter
            //    chain (0x32F5 -> 0x32F7 -> 0x32F9 -> Idle), NEVER running indefinitely and NEVER falling off!
            {
                int teeter_w = -1;
                float tdx = 0.0f, tdz = 0.0f;
                const bool is_whip_run =
                    (state == 0x0C) ||
                    (state == static_cast<s32>(nm::consts::WrestlerStateId::kRunning) &&
                     (static_cast<u16>(w.run_flags()) & 0x20u) != 0u);
                const bool whipped_into_rim = is_whip_run && roof_edge_for(x, z, 28.0f, teeter_w, tdx, tdz);
                if (st.roof_mount_grace == 0 && st.edge_teeter_cd == 0 && whipped_into_rim) {
                    w.run_flags() = 0u;
                    st.edge_teeter_phase = 0;
                    st.edge_teeter_wall = teeter_w;
                    st.cur_hiac_anim = 0u;
                    // Face outward along the whip direction so forward-whipped teeter 0x32F5 has ZERO snap!
                    if (teeter_w == 1)      w.facing() = 1024;
                    else if (teeter_w == 3) w.facing() = 3072;
                    else if (teeter_w == 0) w.facing() = 0;
                    else                    w.facing() = 2048;
                    hiac_play_anim(s, kAnimEdgeTeeter0, 3, true);
                    native::aud_play_sound(kSfxCageCrash, 0x70, 0x80, 0, -1);
                    std::fprintf(stderr, "[hiac] Slot %d Irish-whipped into roof edge (wall %d) -> stage-edge teeter 0x32F5\n", s, teeter_w);
                    break;
                }
            }

            // Soft roof perimeter containment (zero invisible-wall collisions on walks/runs!).
            if (std::fabs(x) > rw_x || z < -rw_z || z > rw_z_pos) {
                x = std::clamp(x, -rw_x, rw_x);
                z = std::clamp(z, -rw_z, rw_z_pos);
                w.x() = x; w.z() = z;
                w.body_x() = x; w.body_z() = z;
            }

            // 7. CPU Rooftop Patience Timer: if alone on the roof for >= 4s (120f), actively descend via
            //    an open broken roof hole OR climb down a clear Cell edge!
            if (!is_human) {
                bool opp_on_roof_or_climb = false;
                for (int o = 0; o < kMaxSlots; ++o) {
                    if (o != s && slot_present(o)) {
                        const SlotZone oz = g_slots[o].zone;
                        if (oz == SlotZone::OnRoof || oz == SlotZone::MountingRoof ||
                            oz == SlotZone::ClimbingUp || oz == SlotZone::RoofThrowSetup) {
                            opp_on_roof_or_climb = true;
                        }
                    }
                }
                if (!opp_on_roof_or_climb) {
                    st.roof_solo_ticks++;
                } else {
                    st.roof_solo_ticks = 0;
                }
                if (st.roof_solo_ticks >= 120 && st.climb_cd == 0 &&
                    state <= static_cast<s32>(nm::consts::WrestlerStateId::kRunning)) {
                    const int hid = nearest_broken_hole(x, z, 52.0f);
                    if (hid >= 0) {
                        st.roof_solo_ticks = 0;
                        start_controlled_hole_descent(s, hid);
                        break;
                    }
                    int edge_w = -1;
                    float out_x = 0.0f, out_z = 0.0f;
                    if (roof_edge_for(x, z, 36.0f, edge_w, out_x, out_z)) {
                        const bool blocked_bay =
                            (edge_w == 2 && in_open_breach_x(x, 8.0f)) ||
                            (edge_w == 0 && in_door_x(x, 8.0f));
                        if (!blocked_bay) {
                            st.roof_solo_ticks = 0;
                            start_dismount_to_wall(s, edge_w, x, z);
                            break;
                        }
                    }
                }
            }
            break;
        }

        case SlotZone::RoofThrowAlign: {
            // Smooth midpoint-orbit pre-alignment from ANY initial grapple angle/position into exact
            // kThrowOff6 frame-0 orientation: Attacker & Victim rotate cleanly around their shared center
            // without ever crossing/snapping through one another, then atomically launch kThrowOff6!
            st.trans_frames++;
            const float t = std::clamp(static_cast<float>(st.trans_frames) / float(std::max(1, st.trans_total)), 0.0f, 1.0f);
            const float u = t * t * (3.0f - 2.0f * t);
            const float mx = st.align_mid_x0 + (st.align_mid_x1 - st.align_mid_x0) * u;
            const float mz = st.align_mid_z0 + (st.align_mid_z1 - st.align_mid_z0) * u;
            const float ang = st.align_ang0 + st.align_dang * u;
            const float rad = st.align_rad0 + (st.align_rad1 - st.align_rad0) * u;
            const float sign = st.throw_is_attacker ? -1.0f : 1.0f;
            const float px = mx + sign * std::sin(ang) * rad;
            const float pz = mz + sign * std::cos(ang) * rad;
            s32 df = (st.align_stand_fac1 - st.align_fac0) & 0x0FFF;
            if (df > 2048) df -= 4096;
            const s32 cur_fac = (st.align_fac0 + static_cast<s32>(std::lround(float(df) * u))) & 0x0FFF;
            st.lift_y = g_dims.roof_y;
            w.x() = px; w.y() = 0.0f; w.z() = pz;
            w.body_x() = px; w.body_y() = 0.0f; w.body_z() = pz;
            w.facing() = cur_fac;
            w.area_bits() = 4u;

            if (st.trans_frames >= st.trans_total) {
                const int partner = st.throw_partner;
                auto launch_pair = [&](int sl) {
                    if (sl < 0 || sl >= kMaxSlots || !slot_present(sl)) return;
                    SlotTrack& pst = g_slots[sl];
                    auto pw = wr(sl);
                    pst.zone = SlotZone::RoofThrowSetup;
                    pst.lift_y = climb_top_y();
                    pst.trans_start_x = pst.trans_x0;
                    pst.trans_start_z = pst.trans_z0;
                    pst.trans_frames = 0;
                    pst.trans_total = 135; // generous safety cap; real completion is w.anim_frames_left() <= 0
                    pst.throw_fx_flags = 0u;
                    pst.table_broke = false;
                    pst.table_crash_ticks = 0;
                    pst.table_crash_hold = false;
                    pst.started_this_tick = (sl != s && sl > s);
                    pst.cur_hiac_anim = 0u;
                    pw.x() = pst.trans_x0; pw.y() = 0.0f; pw.z() = pst.trans_z0;
                    pw.body_x() = pst.trans_x0; pw.body_y() = 0.0f; pw.body_z() = pst.trans_z0;
                    pw.facing() = pst.align_fac1;
                    pw.area_bits() = 4u;
                    native::hiac_anim_set_slot(sl, pst.throw_is_attacker ? native::HiacAnimKind::kThrowOff6Atk
                                                                         : native::HiacAnimKind::kThrowOff6Vic);
                    hiac_play_anim(sl, pst.throw_is_attacker ? native::kHiacCarrierThrowOff6Atk
                                                             : native::kHiacCarrierThrowOff6Vic, 0, true);
                    native::ringstage_pose(static_cast<s32>(pw.addr()), 0, 0);
                };
                launch_pair(s);
                if (partner >= 0 && partner < kMaxSlots && g_slots[partner].zone == SlotZone::RoofThrowAlign) {
                    launch_pair(partner);
                }
            }
            break;
        }

        case SlotZone::RoofThrowSetup: {
            const int partner = st.throw_partner;
            const s32 edge_facing = (st.throw_edge_wall == 2) ? 0 : (st.throw_edge_wall == 0 ? 2048 : (st.throw_edge_wall == 1 ? 3072 : 1024));
            // Drive ALL RoofThrowSetup milestones & interpolation from the wrestler's TRUE live animation playhead
            // (w.anim_frame()), NEVER a decoupled 1.0x counter — so arcade_speed / speed_boost (+15%/+30%) NEVER
            // lets the victim fall through an intact tabletop before table_break_start() fires!
            int af = static_cast<int>(static_cast<u16>(w.anim_frame()));

            // Lockstep 6-frame tabletop collapse: on odd ticks hold the pose via hiac_pose_frozen() with a -13u
            // half-step drop; on even ticks advance af strictly +1 (89->90->91->92) restoring the +13u half-step
            // -> exact monotonic descent riding the snapping tabletop (90->75->60->45->30->15->0) with ZERO phasing!
            if (st.table_crash_ticks > 0) {
                st.table_crash_ticks--;
                const bool hold_now = ((st.table_crash_ticks & 1) != 0);
                st.table_crash_hold = hold_now;
                const int target_af = 92 - (st.table_crash_ticks / 2);
                if (af > target_af) {
                    const int delta = af - target_af;
                    w.anim_frame() = static_cast<s16>(target_af);
                    w.anim_frames_left() = static_cast<s16>(static_cast<s16>(w.anim_frames_left()) + delta);
                    af = target_af;
                }
                const float u = std::clamp(static_cast<float>(af - 64) / 28.0f, 0.0f, 1.0f);
                const float base_lift = climb_top_y() + (380.0f - climb_top_y()) * u;
                st.lift_y = hold_now ? (base_lift - 13.0f) : base_lift;
                const float fx = st.trans_x0 + st.trans_xm * u;
                const float fz = st.trans_z0 + st.trans_zm * u;
                w.x() = fx; w.y() = 0.0f; w.z() = fz;
                w.body_x() = fx; w.body_y() = 0.0f; w.body_z() = fz;
                w.facing() = edge_facing;
                w.area_bits() = 4u;
                if (hold_now) break;
            } else {
                st.table_crash_hold = false;
            }

            st.trans_frames++;
            float cur_x = st.trans_x0;
            float cur_z = st.trans_z0;
            if (!st.throw_is_attacker && af >= 64) {
                const float u = std::clamp(static_cast<float>(af - 64) / 28.0f, 0.0f, 1.0f);
                st.lift_y = climb_top_y() + (380.0f - climb_top_y()) * u;
                cur_x = st.trans_x0 + st.trans_xm * u;
                cur_z = st.trans_z0 + st.trans_zm * u;
            } else {
                st.lift_y = climb_top_y();
            }
            w.x() = cur_x; w.y() = 0.0f; w.z() = cur_z;
            w.body_x() = cur_x; w.body_y() = 0.0f; w.body_z() = cur_z;
            w.facing() = edge_facing;
            w.area_bits() = 4u;

            // Victim reversal window (af 6..36): explicit HUMAN L/R tap reverses with authentic shove anim!
            // (Never silently random-abort CPU mid-setup, which previously looked like a freeze & snap-back!)
            if (!st.throw_is_attacker && is_human && rev_edge && af >= 6 && af <= 36 &&
                partner >= 0 && partner < kMaxSlots && slot_present(partner) &&
                g_slots[partner].zone == SlotZone::RoofThrowSetup) {
                SlotTrack& ast = g_slots[partner];
                const auto aw = wr(partner);
                native::hiac_anim_set_slot(s, native::HiacAnimKind::kNone);
                native::hiac_anim_set_slot(partner, native::HiacAnimKind::kNone);
                st.zone = SlotZone::OnRoof;
                ast.zone = SlotZone::OnRoof;
                st.lift_y = g_dims.roof_y;
                ast.lift_y = g_dims.roof_y;
                st.throw_partner = -1;
                ast.throw_partner = -1;
                st.edge_throw_cd = 45;
                ast.edge_throw_cd = 75;
                st.cur_hiac_anim = 0u;
                ast.cur_hiac_anim = 0u;
                g_cine_frames = 0;
                const float nx = std::clamp(st.trans_x0 - st.throw_dx * 65.0f, -roof_rim_x(), roof_rim_x());
                const float nz = std::clamp(st.trans_z0 - st.throw_dz * 65.0f, -roof_rim_z(), roof_rim_z());
                w.x() = nx; w.z() = nz; w.body_x() = nx; w.body_z() = nz;
                const float ax = std::clamp(nx - st.throw_dx * 48.0f, -roof_rim_x(), roof_rim_x());
                const float az = std::clamp(nz - st.throw_dz * 48.0f, -roof_rim_z(), roof_rim_z());
                aw.x() = ax; aw.z() = az; aw.body_x() = ax; aw.body_z() = az;
                native::wh_change_state(static_cast<s32>(w.addr()), static_cast<s32>(nm::consts::WrestlerStateId::kIdle));
                native::ama_start_animation(static_cast<s32>(w.addr()), kAnimEdgeShoveThrow, 0);
                native::wh_change_state(static_cast<s32>(aw.addr()), 0x2D);
                native::ringstage_pose(static_cast<s32>(w.addr()), 0, 0);
                native::ringstage_pose(static_cast<s32>(aw.addr()), 0, 0);
                native::aud_play_sound(kSfxCageCrash, 0x70, 0x80, 0, -1);
                native::aud_play_sound(kSfxCrowdPop, 0x78, 0x80, 0, -1);
                std::fprintf(stderr, "[hiac] Slot %d REVERSED Slot %d's Throw Off Cell #6!\n", s, partner);
                break;
            }

            // Boot-to-gut impact SFX at af>=11, shove launch SFX at af>=54, IMMEDIATE tabletop shatter at af>=89, floor crash at af>=92!
            if (!st.throw_is_attacker && !(st.throw_fx_flags & 1u) && af >= 11) {
                st.throw_fx_flags |= 1u;
                native::aud_play_sound(0x001B, 0x74, 0x80, 0, -1);
            }
            if (!st.throw_is_attacker && !(st.throw_fx_flags & 2u) && af >= 54) {
                st.throw_fx_flags |= 2u;
                native::aud_play_sound(kSfxHeavyCrash, 0x78, 0x80, 0, -1);
                native::gce_play_wrestler_sound(s, kSfxCrowdPop);
            }
            // Exact tabletop contact: at af=89 pelvis Y=107.7 -> back surface touches Y=90 tabletop!
            // Even if speed_boost stepped af 88->90 in one tick, clamp to af=89 so the body NEVER penetrates an intact table!
            if (!st.throw_is_attacker && !(st.throw_fx_flags & 8u) && af >= 89) {
                st.throw_fx_flags |= 8u;
                if (!st.table_broke && has_intact_announce_table_at(st.trans_x1, st.trans_z1)) {
                    if (af > 89) {
                        const int delta = af - 89;
                        w.anim_frame() = static_cast<s16>(89);
                        w.anim_frames_left() = static_cast<s16>(static_cast<s16>(w.anim_frames_left()) + delta);
                        af = 89;
                    }
                    st.table_broke = try_break_announce_table_at(st.trans_x1, st.trans_z1);
                    if (st.table_broke) {
                        st.table_crash_ticks = 6; // rides collapsing tabletop 90->75->60->45->30->15->0 in 100% lockstep!
                        st.table_crash_hold = false;
                        native::aud_play_sound(kSfxHeavyCrash, 0x80, 0x80, 0, -1);
                        native::gce_play_wrestler_sound(s, kSfxCrowdPop);
                        native::aud_play_sound(kSfxCrowdRoar, 0x80, 0x80, 0, -1);
                        native::util_start_arena_shake(46);
                        apply_hiac_damage(s, 78, 42.0f, 58, true, 64);
                        schedule_omg_replay(s, partner, 34, -85);
                        std::fprintf(stderr, "[hiac] Slot %d CRASHED STRAIGHT THROUGH ANNOUNCE TABLE on exact contact (af=%d, tf=%d)!\n",
                                     s, af, st.trans_frames);
                    }
                }
            }
            if (!st.throw_is_attacker && !(st.throw_fx_flags & 16u) && af >= 92 && st.table_crash_ticks == 0) {
                st.throw_fx_flags |= 16u;
                // QA10 Item 2: Hold landing cleanly through replay trigger (36f >= 34f delay so camera never cuts early!).
                if (g_special_cams.load(std::memory_order_acquire) && g_cine_kind == 2 && g_cine_slot == s) {
                    g_cine_frames = std::max(g_cine_frames, 36);
                }
                if (st.table_broke) {
                    // Secondary floor impact thud as victim & collapsed table wreckage hit Y=0 together!
                    native::aud_play_sound(kSfxHeavyCrash, 0x74, 0x80, 0, -1);
                    native::util_start_arena_shake(22);
                } else {
                    const bool broke_table = try_break_announce_table_at(st.trans_x1, st.trans_z1);
                    native::aud_play_sound(kSfxHeavyCrash, 0x80, 0x80, 0, -1);
                    native::util_start_arena_shake(broke_table ? 38 : 30);
                    apply_hiac_damage(s, broke_table ? 75 : 58, broke_table ? 40.0f : 32.0f, broke_table ? 55 : 45, true, broke_table ? 60 : 48);
                    schedule_omg_replay(s, partner, 34, -85);
                    std::fprintf(stderr, "[hiac] Slot %d crashed onto %s from Throw Off Cell #6 (af=%d)!\n",
                                 s, broke_table ? "ANNOUNCE TABLE" : "outside ringside floor", af);
                }
            }

            if (w.anim_frames_left() <= 0 || st.trans_frames >= st.trans_total) {
                const bool was_atk = st.throw_is_attacker;
                native::hiac_anim_set_slot(s, native::HiacAnimKind::kNone);
                st.throw_partner = -1;
                st.cur_hiac_anim = 0u;
                w.x() = st.trans_x1; w.y() = 0.0f; w.z() = st.trans_z1;
                w.body_x() = st.trans_x1; w.body_y() = 0.0f; w.body_z() = st.trans_z1;
                st.prev_x = st.trans_x1; st.prev_z = st.trans_z1;
                if (was_atk) {
                    st.zone = SlotZone::OnRoof;
                    st.lift_y = g_dims.roof_y;
                    st.edge_throw_cd = 65;
                    w.facing() = facing_from_vec(st.throw_dx, st.throw_dz);
                    native::wh_change_state(static_cast<s32>(w.addr()), static_cast<s32>(nm::consts::WrestlerStateId::kIdle));
                    native::ama_start_animation(static_cast<s32>(w.addr()), kAnimStandIdle, 0);
                } else {
                    st.zone = SlotZone::OutsideCell;
                    st.lift_y = 0.0f;
                    st.climb_cd = 60;
                    // Exact 0.00u / 0.00deg match to kThrowOff6Vic[60] (settled into rotated 0x324D at df=-1149 ticks):
                    // compensate 0x324D's local pelvis offset (0, 18, +10.0) so the victim stays 100% motionless!
                    const s32 land_fac = (edge_facing - 1149) & 0x0FFF;
                    float p_dx = 0.0f, p_dz = 0.0f;
                    hiac_local_to_world_xz(land_fac, 0.0f, 10.0f, p_dx, p_dz);
                    const float land_wx = st.trans_x1 - p_dx;
                    const float land_wz = st.trans_z1 - p_dz;
                    w.x() = land_wx; w.y() = 0.0f; w.z() = land_wz;
                    w.body_x() = land_wx; w.body_y() = 0.0f; w.body_z() = land_wz;
                    st.prev_x = land_wx; st.prev_z = land_wz;
                    w.facing() = land_fac;
                    enter_hiac_knockdown(s, 300, 0, false); // devastating 10s base knockdown!
                }
                native::ringstage_pose(static_cast<s32>(w.addr()), 0, 0);
            }
            break;
        }

        case SlotZone::DescendingRoofHole: {
            clear_slot_replay_bit(s);
            // Authentic WWE '12/'13 01672 Roof-Hole Climb-Down (90f, release f=58, ring-mat touchdown f=74, driven by live w.anim_frame()):
            //   - Smoothly eases (wx, wz) over first 8 frames while STILL ABOVE roof_y onto the exact steel rim!
            //   - Kneels on solid deck (+local_z) -> hands on steel beam (local_z=0, Y=+90) -> turns facing rim
            //     -> lowers legs into hole (-local_z) -> brief clean two-hand hang -> drops straight down feet-first
            //     -> lands on ring canvas (f=74) -> knee-bend absorb & clean stand-up!
            st.trans_frames++;
            const int af = static_cast<int>(static_cast<u16>(w.anim_frame()));
            constexpr int kFallStart = 58;
            constexpr int kHitF      = 74;
            const float ht = std::clamp(static_cast<float>(af) / 8.0f, 0.0f, 1.0f);
            const float hu = ht * ht * (3.0f - 2.0f * ht);
            const float nx = st.trans_start_x + (st.trans_x0 - st.trans_start_x) * hu;
            const float nz = st.trans_start_z + (st.trans_z0 - st.trans_start_z) * hu;
            const float y_roof = g_dims.roof_y - 90.0f;
            const float u = std::clamp(static_cast<float>(af - kFallStart) / float(kHitF - kFallStart), 0.0f, 1.0f);
            st.lift_y = y_roof + ((kRingMatY + 290.0f) - y_roof) * u;
            w.x() = nx; w.y() = 0.0f; w.z() = nz;
            w.body_x() = nx; w.body_y() = 0.0f; w.body_z() = nz;
            w.facing() = st.descent_facing;
            w.area_bits() = 4u;
            if (!(st.throw_fx_flags & 1u) && af >= kHitF) {
                st.throw_fx_flags |= 1u;
                native::gce_play_wrestler_sound(s, 0x11Au);
            }
            if (w.anim_frames_left() <= 0 || st.trans_frames >= st.trans_total + 12) {
                native::hiac_anim_set_slot(s, native::HiacAnimKind::kNone);
                st.zone = SlotZone::InsideCell;
                st.lift_y = 0.0f;
                st.roof_hole_id = -1;
                st.climb_cd = 25;
                st.throw_fx_flags = 0u;
                st.cur_hiac_anim = 0u;
                w.area_bits() = 1u;
                w.x() = st.trans_x1; w.y() = kRingMatY; w.z() = st.trans_z1;
                w.body_x() = st.trans_x1; w.body_y() = kRingMatY; w.body_z() = st.trans_z1;
                // Keep exact frame-89 facing (facing back toward the rim he dropped from) for zero pop into StandIdle!
                w.facing() = (st.descent_facing + 2048) & 0x0FFF;
                st.prev_x = st.trans_x1; st.prev_z = st.trans_z1;
                native::wh_change_state(static_cast<s32>(w.addr()), static_cast<s32>(nm::consts::WrestlerStateId::kIdle));
                native::ama_start_animation(static_cast<s32>(w.addr()), kAnimStandIdle, 0);
                native::ringstage_pose(static_cast<s32>(w.addr()), 0, 0);
                std::fprintf(stderr, "[hiac] Slot %d landed safely in the ring via broken roof hole (%.0f, %.0f)\n",
                             s, st.trans_x1, st.trans_z1);
            }
            break;
        }

        case SlotZone::FallingThroughRoof: {
            clear_slot_replay_bit(s);
            if (st.throw_partner >= 0) clear_slot_replay_bit(st.throw_partner);
            if (!st.dive_fall && st.roof_anim_variant >= 2) {
                // Pure native C++ 19-bone AKI Roof Crash (01673 solo 100f hit=14 / 01674 2-man 130f vic=18, atk=104).
                // Round 9 Item 7: Drive height & impact from TRUE live w.anim_frame() so speed_boost never desyncs!
                st.trans_frames++;
                const int af = static_cast<int>(static_cast<u16>(w.anim_frame()));
                const bool is_2man_atk = (st.roof_anim_variant == 3);
                const bool is_2man_vic = (st.roof_anim_variant == 4);
                const int fall_start = is_2man_atk ? 82 : (is_2man_vic ? 4 : 0);
                const int hit_f      = is_2man_atk ? 104 : (is_2man_vic ? 18 : 14);
                const float u = std::clamp(static_cast<float>(af - fall_start) / float(std::max(1, hit_f - fall_start)), 0.0f, 1.0f);
                st.lift_y = climb_top_y() + ((kRingMatY + 290.0f) - climb_top_y()) * u;
                w.x() = st.trans_x0; w.y() = 0.0f; w.z() = st.trans_z0;
                w.body_x() = st.trans_x0; w.body_y() = 0.0f; w.body_z() = st.trans_z0;
                w.facing() = st.crash_facing;
                w.area_bits() = 4u;
                if (!(st.throw_fx_flags & 1u) && af >= hit_f) {
                    st.throw_fx_flags |= 1u;
                    if (!is_2man_atk) {
                        native::gce_play_wrestler_sound(s, 0x11Du); // max authentic ring-canvas crash + phys_bounce_ring(5)!
                        native::aud_play_sound(kSfxHeavyCrash, 0x80, 0x80, 0, -1);
                        native::util_start_arena_shake(32);
                        apply_hiac_damage(s, 62, 34.0f, 48, true, 52);
                        schedule_omg_replay(s, st.throw_partner >= 0 ? st.throw_partner : s, is_2man_vic ? 106 : 78, -95);
                    } else {
                        native::gce_play_wrestler_sound(s, 0x11Au); // crisp ring-mat drop landing
                        apply_hiac_damage(s, 10, 5.0f, 6, false, 0);
                    }
                }
                if (w.anim_frames_left() <= 0 || st.trans_frames >= st.trans_total) {
                    const int partner = st.throw_partner;
                    const s32 cf = st.crash_facing;
                    native::hiac_anim_set_slot(s, native::HiacAnimKind::kNone);
                    st.zone = SlotZone::InsideCell;
                    st.lift_y = 0.0f;
                    st.roof_hole_id = -1;
                    st.throw_partner = -1;
                    st.throw_fx_flags = 0u;
                    st.cur_hiac_anim = 0u;
                    w.area_bits() = 1u;
                    w.x() = st.trans_x1; w.y() = kRingMatY; w.z() = st.trans_z1;
                    w.body_x() = st.trans_x1; w.body_y() = kRingMatY; w.body_z() = st.trans_z1;
                    st.prev_x = st.trans_x1; st.prev_z = st.trans_z1;
                    if (is_2man_atk) {
                        if (partner >= 0 && partner < kMaxSlots && slot_present(partner)) {
                            const float fdx = g_slots[partner].trans_x1 - st.trans_x1;
                            const float fdz = g_slots[partner].trans_z1 - st.trans_z1;
                            if (std::hypot(fdx, fdz) > 1.0f) w.facing() = facing_from_vec(fdx, fdz);
                        }
                        native::wh_change_state(static_cast<s32>(w.addr()), static_cast<s32>(nm::consts::WrestlerStateId::kIdle));
                        native::ama_start_animation(static_cast<s32>(w.addr()), kAnimStandIdle, 0);
                    } else {
                        // QA10 Items 7 & 11: Compensate 0x324E prone-idle local pelvis offset (0, 18, +10) & push clear
                        // of any overlapping wrestler so handoff into grounded hurt state has ZERO sink, ZERO snap, ZERO overlap!
                        const s32 land_fac = (cf - 1396) & 0x0FFF;
                        float pdx = 0.0f, pdz = 0.0f;
                        hiac_local_to_world_xz(land_fac, 0.0f, 10.0f, pdx, pdz);
                        float lx = std::clamp(st.trans_x1 - pdx, -kRingHalf + 22.0f, kRingHalf - 22.0f);
                        float lz = std::clamp(st.trans_z1 - pdz, -kRingHalf + 22.0f, kRingHalf - 22.0f);
                        for (int o = 0; o < kMaxSlots; ++o) {
                            if (o == s || !slot_present(o) || g_slots[o].zone != SlotZone::InsideCell) continue;
                            const auto ow = wr(o);
                            const float dx = lx - static_cast<float>(ow.x()), dz = lz - static_cast<float>(ow.z());
                            const float d = std::hypot(dx, dz);
                            if (d < 62.0f) {
                                const float nx_ = (d > 1e-3f) ? (dx / d) : 1.0f;
                                const float nz_ = (d > 1e-3f) ? (dz / d) : 0.0f;
                                lx = std::clamp(lx + nx_ * (62.0f - d), -kRingHalf + 22.0f, kRingHalf - 22.0f);
                                lz = std::clamp(lz + nz_ * (62.0f - d), -kRingHalf + 22.0f, kRingHalf - 22.0f);
                            }
                        }
                        w.x() = lx; w.y() = kRingMatY; w.z() = lz;
                        w.body_x() = lx; w.body_y() = kRingMatY; w.body_z() = lz;
                        st.prev_x = lx; st.prev_z = lz;
                        w.facing() = land_fac;
                        enter_hiac_knockdown(s, 270, 0, true); // devastating 9s prone knockdown in ring (pinnable!)
                    }
                    native::ringstage_pose(static_cast<s32>(w.addr()), 0, 0);
                    std::fprintf(stderr, "[hiac] Slot %d crashed cleanly onto the ring mat through the Cell roof (%.0f, %.0f)!\n",
                                 s, st.trans_x1, st.trans_z1);
                }
                break;
            }
            // Intentional diving attack through broken roof hole (C-Up + B) using wrestler's real top-rope attack:
            st.fall_frames++;
            {
                const int cur_af = static_cast<int>(static_cast<u16>(w.anim_frame()));
                const int hold_max = std::max(st.dive_takeoff_f + 1, st.dive_anim_len - 2);
                const float frac = std::clamp(1.0f - (st.lift_y - kRingMatY) / std::max(40.0f, g_dims.roof_y - kRingMatY), 0.0f, 1.0f);
                const int want_af = st.dive_takeoff_f + static_cast<int>(std::lround(frac * float(hold_max - st.dive_takeoff_f)));
                st.dive_pose_hold = (cur_af >= want_af && cur_af >= st.dive_takeoff_f) || (w.anim_frames_left() <= 2);
            }
            st.vy -= 1.35f;
            st.lift_y += st.vy;
            // Live Bone-1 homing toward in-ring target cancels baked turnbuckle forward-leap offset!
            if (st.dive_target_slot >= 0 && st.dive_target_slot < kMaxSlots && slot_present(st.dive_target_slot) &&
                g_slots[st.dive_target_slot].zone == SlotZone::InsideCell) {
                const int rem_f = std::max(1, st.dive_total_frames - st.fall_frames);
                const auto tw = wr(st.dive_target_slot);
                float tbx = static_cast<float>(tw.x()), tby = kRingMatY, tbz = static_cast<float>(tw.z());
                (void)read_bone1_world_pos(st.dive_target_slot, tbx, tby, tbz);
                float dbx = x, dby = st.lift_y, dbz = z;
                if (read_bone1_world_pos(s, dbx, dby, dbz)) {
                    st.vx = std::clamp((tbx - dbx) / float(rem_f), -16.0f, 16.0f);
                    st.vz = std::clamp((tbz - dbz) / float(rem_f), -16.0f, 16.0f);
                }
            }
            x = std::clamp(x + st.vx, -kRingHalf + 24.0f, kRingHalf - 24.0f);
            z = std::clamp(z + st.vz, -kRingHalf + 24.0f, kRingHalf - 24.0f);
            w.x() = x; w.y() = 0.0f; w.z() = z;
            w.body_x() = x; w.body_z() = z;

            float hdbx = x, hdby = st.lift_y, hdbz = z;
            const bool has_hb1 = read_bone1_world_pos(s, hdbx, hdby, hdbz);
            const bool hole_land = (st.lift_y <= kRingMatY) ||
                                   (st.fall_frames >= 10 && has_hb1 && hdby <= kRingMatY + 36.0f && st.lift_y <= kRingMatY + 95.0f);
            if (hole_land) {
                st.dive_pose_hold = false;
                st.zone = SlotZone::CrashLanding;
                st.crash_next_zone = SlotZone::InsideCell;
                st.crash_frames = 20;
                st.lift_y = 0.0f;
                w.area_bits() = 1u;
                w.x() = x; w.y() = kRingMatY; w.z() = z;
                w.body_x() = x; w.body_y() = kRingMatY; w.body_z() = z;
                st.cur_hiac_anim = 0u;
                bool hit_opp = false;
                for (int o = 0; o < kMaxSlots; ++o) {
                    if (o == s || !slot_present(o) || g_slots[o].zone != SlotZone::InsideCell) continue;
                    const auto ow = wr(o);
                    if ((ow.area_bits() & 1u) == 0u) continue;
                    float obx = static_cast<float>(ow.x()), oby = kRingMatY, obz = static_cast<float>(ow.z());
                    (void)read_bone1_world_pos(o, obx, oby, obz);
                    if (std::hypot(obx - hdbx, obz - hdbz) <= 76.0f) {
                        apply_hiac_damage(o, 58, 32.0f, 42, true, 44);
                        if (is_grounded_ringside_state(static_cast<s32>(ow.state()))) {
                            enter_hiac_lying_hit(o, s, 230);
                        } else {
                            enter_hiac_knockdown(o, 230, 0, false);
                        }
                        hit_opp = true;
                    }
                }
                st.dive_hit_opp = hit_opp;
                hiac_play_anim(s, hit_opp ? (st.dive_anim_hit ? st.dive_anim_hit : kAnimBigBumpLand)
                                          : (st.dive_anim_miss ? st.dive_anim_miss : kAnimFallCrashLand), 1, true);
                native::ringstage_pose(P<void>(w.addr()), 0, 1);
                native::aud_play_sound(kSfxHeavyCrash, 0x80, 0x80, 0, -1);
                native::aud_play_sound(kSfxCageCrash, 0x80, 0x80, 0, -1);
                native::phys_bounce_ring(4);
                native::util_start_arena_shake(28);
                apply_hiac_damage(s, hit_opp ? 14 : 60, hit_opp ? 8.0f : 32.0f, hit_opp ? 8 : 42, !hit_opp, hit_opp ? 6 : 44);
                st.dive_fall = false;
                std::fprintf(stderr, "[hiac] Slot %d dove onto the ring mat through the Cell roof (hit=%d)!\n", s, hit_opp ? 1 : 0);
            }
            break;
        }

        case SlotZone::FallingOffCell: {
            st.fall_frames++;
            if (st.dive_fall) {
                // Play assigned top-rope diving attack smoothly across [dive_takeoff_f .. dive_anim_len - 2]
                // so baked turnbuckle height drops all the way into impact pose right at touchdown (never cutting
                // off early at dive_land_f - 1 and never wrapping past dive_anim_len - 2!).
                const int cur_af = static_cast<int>(static_cast<u16>(w.anim_frame()));
                const int hold_max = std::max(st.dive_takeoff_f + 1, st.dive_anim_len - 2);
                const float frac = std::clamp(static_cast<float>(st.fall_frames) / float(std::max(1, st.dive_total_frames)), 0.0f, 1.0f);
                const int want_af = st.dive_takeoff_f + static_cast<int>(std::lround(frac * float(hold_max - st.dive_takeoff_f)));
                st.dive_pose_hold = (cur_af >= want_af && cur_af >= st.dive_takeoff_f) || (w.anim_frames_left() <= 2);
            } else if (st.fall_frames >= 8) {
                st.dive_pose_hold = false;
                hiac_play_anim(s, kAnimFallMidAir, 9);
            }
            st.vy -= 1.35f;
            st.lift_y += st.vy;

            // Live Bone-1-to-Bone-1 flight steering (mirrors stock maf_step_dive_flight!):
            // Stock top-rope animations bake 100..180u of forward turnbuckle leap into Bone-1 relative to w.x/w.z.
            // Steering live Bone-1 (dbx, dbz) directly onto target's live Bone-1 (tx_live, tz_live) cancels that
            // baked offset automatically for EVERY move on EVERY wrestler so the diver lands squarely on the
            // opponent instead of sailing 120u past them!
            float dbx_air = x, dby_air = st.lift_y, dbz_air = z;
            const bool has_b1_air = read_bone1_world_pos(s, dbx_air, dby_air, dbz_air);
            if (st.dive_fall && st.fall_frames >= 2) {
                const int rem_f = std::max(1, st.dive_total_frames - st.fall_frames);
                float aim_x = st.trans_x1;
                float aim_z = st.trans_z1;
                if (st.dive_target_slot >= 0 && st.dive_target_slot < kMaxSlots && slot_present(st.dive_target_slot)) {
                    const SlotZone tz = g_slots[st.dive_target_slot].zone;
                    if (tz == SlotZone::OutsideCell || tz == SlotZone::CrashLanding || tz == SlotZone::RoofThrowSetup) {
                        const auto tw = wr(st.dive_target_slot);
                        float tx_live = static_cast<float>(tw.x());
                        float tz_live = static_cast<float>(tw.z());
                        float tbx = tx_live, tby = 0.0f, tbz = tz_live;
                        if (read_bone1_world_pos(st.dive_target_slot, tbx, tby, tbz)) {
                            tx_live = tbx; tz_live = tbz;
                        }
                        // Cap tracking within 145u of planned landing so running opponents can still dodge!
                        if (std::hypot(tx_live - st.trans_x1, tz_live - st.trans_z1) <= 145.0f) {
                            aim_x = tx_live;
                            aim_z = tz_live;
                            st.trans_x1 = tx_live;
                            st.trans_z1 = tz_live;
                        }
                    }
                }
                if (has_b1_air) {
                    const float dx_err = aim_x - dbx_air;
                    const float dz_err = aim_z - dbz_air;
                    st.vx = std::clamp(dx_err / float(rem_f), -18.0f, 18.0f);
                    st.vz = std::clamp(dz_err / float(rem_f), -18.0f, 18.0f);
                } else {
                    st.vx = std::clamp((aim_x - x) / float(rem_f), -18.0f, 18.0f);
                    st.vz = std::clamp((aim_z - z) / float(rem_f), -18.0f, 18.0f);
                }
            }

            if (st.dive_fall) {
                // Allow root anchor w.x/w.z to compensate for baked forward Bone-1 offset while keeping the
                // VISIBLE body (Bone-1) strictly inside arena barricades!
                const float b1_off_x = has_b1_air ? (dbx_air - x) : 0.0f;
                const float b1_off_z = has_b1_air ? (dbz_air - z) : 0.0f;
                float want_bx = std::clamp((x + st.vx) + b1_off_x, -g_dims.outer_max_x + 22.0f, g_dims.outer_max_x - 22.0f);
                float want_bz = std::clamp((z + st.vz) + b1_off_z, g_dims.outer_min_z + 22.0f, outer_z_max_at(want_bx) - 22.0f);
                x = want_bx - b1_off_x;
                z = want_bz - b1_off_z;
            } else {
                x = std::clamp(x + st.vx, -g_dims.outer_max_x + 22.0f, g_dims.outer_max_x - 22.0f);
                z = std::clamp(z + st.vz, g_dims.outer_min_z + 22.0f, outer_z_max_at(x) - 22.0f);
                if (st.fall_frames >= 8 && st.lift_y < g_dims.roof_y - 40.0f &&
                    std::fabs(x) < out_min_x() && z > -out_min_z() && z < out_min_z_pos()) {
                    if (std::fabs(st.throw_dx) > 0.5f) x = (st.throw_dx >= 0.0f) ? out_min_x() : -out_min_x();
                    else                               z = (st.throw_dz >= 0.0f) ? out_min_z_pos() : -out_min_z();
                }
            }
            w.x() = x; w.y() = 0.0f; w.z() = z;
            w.body_x() = x; w.body_z() = z;

            // Refresh live Bone-1 estimate with the step just applied.
            const float cur_bx = has_b1_air ? (dbx_air + st.vx) : x;
            const float cur_by = has_b1_air ? (dby_air + st.vy) : st.lift_y;
            const float cur_bz = has_b1_air ? (dbz_air + st.vz) : z;

            // Mid-air contact against STANDING ringside opponents (using live Bone-1 world coordinates!).
            int standing_hit_slot = -1;
            if (st.dive_fall && cur_by <= 125.0f && cur_by > 28.0f && st.fall_frames >= 10) {
                for (int o = 0; o < kMaxSlots; ++o) {
                    if (o == s || !slot_present(o)) continue;
                    if (g_slots[o].zone != SlotZone::OutsideCell) continue;
                    const auto ow = wr(o);
                    if (is_grounded_ringside_state(static_cast<s32>(ow.state()))) continue;
                    if (is_on_intact_announce_table(o, nullptr)) continue;
                    float obx = static_cast<float>(ow.x()), oby = 0.0f, obz = static_cast<float>(ow.z());
                    (void)read_bone1_world_pos(o, obx, oby, obz);
                    if (std::hypot(obx - cur_bx, obz - cur_bz) <= 72.0f) {
                        standing_hit_slot = o;
                        break;
                    }
                }
            }

            const bool over_intact_table = has_intact_announce_table_at(cur_bx, cur_bz);
            const bool allow_table_land = over_intact_table &&
                (!st.dive_fall || st.dive_target_table != 0 || st.dive_target_slot < 0 ||
                 st.fall_frames >= st.dive_total_frames - 2);
            const float land_thresh = allow_table_land ? kRingMatY : 0.0f;
            // Trigger touchdown the moment actual visible Bone-1 height (cur_by) contacts the target/tabletop/floor
            // (eliminates sinking/clipping through grounded victims while waiting for root lift_y to reach 0!).
            const bool body_contact_now = st.dive_fall && st.fall_frames >= 10 && has_b1_air &&
                                          (cur_by <= land_thresh + 36.0f) && (st.lift_y <= land_thresh + 95.0f);
            if (standing_hit_slot >= 0 || st.lift_y <= land_thresh || body_contact_now) {
                st.dive_pose_hold = false;
                const bool was_dive = st.dive_fall;
                const int tgt_slot = st.dive_target_slot;

                // Read exact live Bone-1 world pelvis BEFORE switching animation.
                float dbx = cur_bx, dby = cur_by, dbz = cur_bz;
                (void)read_bone1_world_pos(s, dbx, dby, dbz);

                const bool broke_table = (standing_hit_slot < 0 && allow_table_land)
                                             ? try_break_announce_table_at(dbx, dbz, 0)
                                             : false;

                st.zone = SlotZone::CrashLanding;
                st.crash_next_zone = SlotZone::OutsideCell;
                st.crash_frames = broke_table ? 16 : 12;
                st.lift_y = broke_table ? kRingMatY : (standing_hit_slot >= 0 ? std::min(std::max(0.0f, st.lift_y), 48.0f) : 0.0f);
                st.climb_cd = 40;
                st.dive_hit_opp = false;
                st.dive_table_vic_slot = -1;
                w.area_bits() = 4u;
                w.y() = 0.0f;
                w.body_y() = 0.0f;
                st.cur_hiac_anim = 0u;

                if (was_dive) {
                    bool hit_opp = false;
                    for (int o = 0; o < kMaxSlots; ++o) {
                        if (o == s || !slot_present(o)) continue;
                        const SlotZone oz = g_slots[o].zone;
                        auto ow = wr(o);
                        const bool landed_throw = (oz == SlotZone::RoofThrowSetup && static_cast<u16>(ow.anim_frame()) >= 88u);
                        if (oz != SlotZone::OutsideCell && oz != SlotZone::CrashLanding &&
                            oz != SlotZone::CrashingThroughWall && !landed_throw) continue;
                        const float ox = static_cast<float>(ow.x());
                        const float oz_p = static_cast<float>(ow.z());
                        float obx = ox, oby = 0.0f, obz = oz_p;
                        (void)read_bone1_world_pos(o, obx, oby, obz);
                        // Honest Bone-1-to-Bone-1 contact check (NEVER fake-hits via root distance when visible bodies missed!).
                        const float d_bone = std::hypot(obx - dbx, obz - dbz);
                        if (o == standing_hit_slot || d_bone <= 74.0f) {
                            ow.area_bits() = 4u;
                            ow.y() = 0.0f;
                            ow.body_y() = 0.0f;
                            ow.zone_override() = 0u;
                            g_slots[o].zone = SlotZone::OutsideCell;
                            if (broke_table) {
                                g_slots[o].lift_y = kRingMatY;
                                st.dive_table_vic_slot = o;
                            } else {
                                g_slots[o].lift_y = 0.0f;
                            }
                            apply_hiac_damage(o, broke_table ? 78 : 66, broke_table ? 42.0f : 36.0f,
                                              broke_table ? 54 : 44, true, broke_table ? 60 : 46);
                            if (o == standing_hit_slot) {
                                enter_hiac_knockdown(o, broke_table ? 290 : 240, 0, false);
                            } else {
                                // Authentic stock state 0x63 (lying_man_hit) heavy recoil preserving prone/supine!
                                enter_hiac_lying_hit(o, s, broke_table ? 290 : 240);
                            }
                            hit_opp = true;
                        }
                    }
                    st.dive_hit_opp = hit_opp;
                    // CRITICAL: kind=1 + atomic ringstage_pose(..., 1) keeps diver's live Bone-1 world XZ continuous
                    // right at the point of impact (0.00u backward teleport onto the floor behind the opponent!).
                    hiac_play_anim(s, hit_opp ? (st.dive_anim_hit ? st.dive_anim_hit : kAnimBigBumpLand)
                                              : (st.dive_anim_miss ? st.dive_anim_miss : kAnimFallCrashLand), 1, true);
                    native::ringstage_pose(P<void>(w.addr()), 0, 1);
                    // Clamp synced post-handoff root cleanly inside arena bounds.
                    float sx_post = std::clamp(static_cast<float>(w.x()), -g_dims.outer_max_x + 22.0f, g_dims.outer_max_x - 22.0f);
                    float sz_post = std::clamp(static_cast<float>(w.z()), g_dims.outer_min_z + 22.0f, outer_z_max_at(sx_post) - 22.0f);
                    w.x() = sx_post; w.z() = sz_post;
                    w.body_x() = sx_post; w.body_z() = sz_post;
                    st.trans_x1 = sx_post;
                    st.trans_z1 = sz_post;

                    native::aud_play_sound(kSfxHeavyCrash, 0x80, 0x80, 0, -1);
                    native::aud_play_sound(kSfxCrowdPop, 0x80, 0x80, 0, -1);
                    native::util_start_arena_shake(broke_table ? 42 : 30);
                    apply_hiac_damage(s, hit_opp ? 14 : 64, hit_opp ? 8.0f : 36.0f,
                                      hit_opp ? 8 : 44, !hit_opp, hit_opp ? 6 : 48);
                    if (g_special_cams.load(std::memory_order_acquire) && g_cine_kind == 4 && g_cine_slot == s) {
                        g_cine_frames = std::max(g_cine_frames, 36);
                    }
                    if (hit_opp || broke_table) {
                        schedule_omg_replay(s, tgt_slot >= 0 ? tgt_slot : s, 26, -72);
                    }
                } else {
                    st.trans_x1 = x;
                    st.trans_z1 = z;
                    w.x() = x; w.z() = z;
                    w.body_x() = x; w.body_z() = z;
                    hiac_play_anim(s, kAnimFallCrashLand, 0, true);
                    native::aud_play_sound(kSfxHeavyCrash, 0x80, 0x80, 0, -1);
                    native::aud_play_sound(kSfxCrowdPop, 0x80, 0x80, 0, -1);
                    native::util_start_arena_shake(broke_table ? 38 : 30);
                    apply_hiac_damage(s, broke_table ? 75 : 58, broke_table ? 40.0f : 32.0f, broke_table ? 55 : 45, true, broke_table ? 60 : 48);
                    schedule_omg_replay(s, s, 24, -72);
                }
                st.dive_fall = false;
                std::fprintf(stderr, "[hiac] Slot %d %s onto %s from top of Cell (hit=%d, standing=%d, table=%d, b1=(%.0f,%.0f,%.0f))!\n",
                             s, was_dive ? "DOVE" : "crashed",
                             broke_table ? "ANNOUNCE TABLE" : "ringside floor",
                             st.dive_hit_opp ? 1 : 0, standing_hit_slot >= 0 ? 1 : 0, broke_table ? 1 : 0,
                             dbx, dby, dbz);
            }
            break;
        }

        case SlotZone::CrashingThroughWall: {
            st.trans_frames++;
            const int af = static_cast<int>(static_cast<u16>(w.anim_frame()));
            st.lift_y = 0.0f;
            w.x() = st.trans_x0; w.y() = 0.0f; w.z() = st.trans_z0;
            w.body_x() = st.trans_x0; w.body_y() = 0.0f; w.body_z() = st.trans_z0;
            w.facing() = st.crash_facing;
            w.area_bits() = 4u;
            // QA10 Item 8: Break cell panel at exact physical back-to-wall contact (af >= 4, Z ~ 0), never early!
            if (!(st.throw_fx_flags & 1u) && af >= 4) {
                st.throw_fx_flags |= 1u;
                open_cell_side(st.crash_side, -1, "Strong strike through Cell panel");
            }
            // Heavy floor impact audio & arena shake right as victim slams onto outside ringside floor (af >= 26).
            if (!(st.throw_fx_flags & 2u) && af >= 26) {
                st.throw_fx_flags |= 2u;
                native::aud_play_sound(kSfxHeavyCrash, 0x80, 0x80, 0, -1);
                native::util_start_arena_shake(22);
                schedule_omg_replay(s, s, 24, -58);
            }
            if (w.anim_frames_left() <= 0 || st.trans_frames >= st.trans_total + 10) {
                native::hiac_anim_set_slot(s, native::HiacAnimKind::kNone);
                st.zone = SlotZone::OutsideCell;
                st.lift_y = 0.0f;
                st.climb_cd = 40;
                st.throw_fx_flags = 0u;
                st.cur_hiac_anim = 0u;
                w.x() = st.trans_x1; w.y() = 0.0f; w.z() = st.trans_z1;
                w.body_x() = st.trans_x1; w.body_y() = 0.0f; w.body_z() = st.trans_z1;
                w.facing() = st.crash_facing;
                st.prev_x = st.trans_x1; st.prev_z = st.trans_z1;
                enter_hiac_knockdown(s, 180, 24, false);
                native::ringstage_pose(static_cast<s32>(w.addr()), 0, 0);
                std::fprintf(stderr, "[hiac] Slot %d crashed cleanly through Cell side %d onto outside floor (%.0f, %.0f)\n",
                             s, st.crash_side, st.trans_x1, st.trans_z1);
            }
            break;
        }

        case SlotZone::OmgWallBreak: {
            // QA10 Item 8: Driven strictly by live w.anim_frame() (immune to speed_boost & slow-mo replay!).
            // Exact back-to-wall contact occurs at af == 53 (BEFORE victim shoulders/back cross Z=0 at af=54..55):
            // clamps af to 53 on impact, blasts panel/door open strictly ahead of victim with 2f hit-stop!
            if (st.impact_freeze > 0) {
                st.impact_freeze--;
                const float jit = (st.impact_freeze & 1) ? 3.0f : -3.0f;
                w.x() = st.trans_x0 + jit; w.y() = 0.0f; w.z() = st.trans_z0 - jit * 0.7f;
                w.body_x() = st.trans_x0 + jit; w.body_y() = 0.0f; w.body_z() = st.trans_z0 - jit * 0.7f;
                w.facing() = st.crash_facing;
                w.area_bits() = 4u;
                break;
            }
            st.trans_frames++;
            int af = static_cast<int>(static_cast<u16>(w.anim_frame()));
            st.lift_y = 0.0f;
            const float st_t = std::clamp(static_cast<float>(af) / 8.0f, 0.0f, 1.0f);
            const float st_u = st_t * st_t * (3.0f - 2.0f * st_t);
            const float ox_cur = st.trans_start_x + (st.trans_x0 - st.trans_start_x) * st_u;
            const float oz_cur = st.trans_start_z + (st.trans_z0 - st.trans_start_z) * st_u;
            w.x() = ox_cur; w.y() = 0.0f; w.z() = oz_cur;
            w.body_x() = ox_cur; w.body_y() = 0.0f; w.body_z() = oz_cur;
            w.facing() = st.crash_facing;
            w.area_bits() = 4u;

            // Exact door/wall contact frame (af == 53/104: Victim back reaches Z=0 steel plane BEFORE any penetration!):
            if (!(st.throw_fx_flags & 1u) && af >= 53) {
                st.throw_fx_flags |= 1u;
                if (af > 53) {
                    const int delta = af - 53;
                    w.anim_frame() = static_cast<s16>(53);
                    w.anim_frames_left() = static_cast<s16>(static_cast<s16>(w.anim_frames_left()) + delta);
                    af = 53;
                }
                st.impact_freeze = 2;
                if (!st.throw_is_attacker) {
                    open_cell_side(st.crash_side, -1, "OMG! Cell Wall Break #4");
                    if (g_special_cams.load(std::memory_order_acquire)) g_cine_frames += 6;
                }
            }
            // Exact outside floor powerslam impact frame (af >= 72/104): heavy crash SFX, arena shake, OMG! damage + Replay!
            if (!st.throw_is_attacker && !(st.throw_fx_flags & 2u) && af >= 72) {
                st.throw_fx_flags |= 2u;
                native::aud_play_sound(kSfxHeavyCrash, 0x80, 0x80, 0, -1);
                native::aud_play_sound(kSfxCageCrash, 0x74, 0x80, 0, -1);
                native::util_start_arena_shake(32);
                apply_hiac_damage(s, 42, 24.0f, 34, true, 32);
                schedule_omg_replay(s, st.throw_partner >= 0 ? st.throw_partner : s, 36, -96);
            }

            if (w.anim_frames_left() <= 0 || st.trans_frames >= st.trans_total + 16) {
                const bool was_atk = st.throw_is_attacker;
                const int partner = st.throw_partner;
                const s32 wf = st.crash_facing;
                native::hiac_anim_set_slot(s, native::HiacAnimKind::kNone);
                st.zone = SlotZone::OutsideCell;
                st.lift_y = 0.0f;
                st.climb_cd = 40;
                st.throw_fx_flags = 0u;
                st.cur_hiac_anim = 0u;
                st.throw_partner = -1;
                w.x() = st.trans_x1; w.y() = 0.0f; w.z() = st.trans_z1;
                w.body_x() = st.trans_x1; w.body_y() = 0.0f; w.body_z() = st.trans_z1;
                st.prev_x = st.trans_x1; st.prev_z = st.trans_z1;
                if (was_atk) {
                    if (partner >= 0 && partner < kMaxSlots && slot_present(partner)) {
                        const float fdx = g_slots[partner].trans_x1 - st.trans_x1;
                        const float fdz = g_slots[partner].trans_z1 - st.trans_z1;
                        if (std::hypot(fdx, fdz) > 1.0f) {
                            w.facing() = facing_from_vec(fdx, fdz);
                        }
                    }
                    native::wh_change_state(static_cast<s32>(w.addr()), static_cast<s32>(nm::consts::WrestlerStateId::kIdle));
                    native::ama_start_animation(static_cast<s32>(w.addr()), kAnimStandIdle, 0);
                } else {
                    float wfx = 0.0f, wfz = 0.0f;
                    hiac_local_to_world_xz(wf, 21.7f, 62.2f, wfx, wfz);
                    w.facing() = facing_from_vec(wfx, wfz);
                    enter_hiac_knockdown(s, 210, 0, false);
                }
                native::ringstage_pose(static_cast<s32>(w.addr()), 0, 0);
                std::fprintf(stderr, "[hiac] OMG! Cell Break #4 complete for %s slot %d (side=%d) -> OutsideCell (%.0f, %.0f, fac=%d)\n",
                             was_atk ? "Attacker" : "Victim", s, st.crash_side, st.trans_x1, st.trans_z1, int(w.facing()));
            }
            break;
        }

        case SlotZone::CrashLanding: {
            // Native Stock Top-Rope Phase 4 Parity:
            //   1. Clean -15u/f tabletop collapse descent synchronized with table victim.
            //   2. On a dive HIT, let the diver visibly land ON the victim during the impact rebound frames
            //      before gentle separation near anim end (never shoving 56u off on frame 0!).
            //   3. Finish as soon as anim_frames_left <= 0: call wrs_finish_animation_file() FIRST so Bone-1
            //      world XZ syncs cleanly into w.x/w.z, then transition EVERY dive HIT (grounded OR standing)
            //      to authentic stock state 0x30 (back_to_standing) — NEVER snapping to knocked-out prone!
            const bool to_inside = (st.crash_next_zone == SlotZone::InsideCell);
            const float target_y = to_inside ? kRingMatY : 0.0f;
            if (st.lift_y > 0.0f) {
                st.lift_y = std::max(0.0f, st.lift_y - 15.0f);
                if (!to_inside && st.dive_table_vic_slot >= 0 && st.dive_table_vic_slot < kMaxSlots && slot_present(st.dive_table_vic_slot)) {
                    g_slots[st.dive_table_vic_slot].lift_y = st.lift_y;
                }
            }
            w.area_bits() = to_inside ? 1u : 4u;
            if (static_cast<float>(w.y()) != target_y) {
                w.y() = target_y;
                w.body_y() = target_y;
            }
            // Gentle separation on misses or after the hit-rebound settles (<= 8f remaining).
            {
                float cx = static_cast<float>(w.x()), cz = static_cast<float>(w.z());
                const bool in_lat_alley = !to_inside && (std::fabs(cx) > out_min_x() - 8.0f) &&
                                          (cz > -out_min_z() && cz < out_min_z_pos());
                const bool narrow_lat   = in_lat_alley && ((g_dims.outer_max_x - out_min_x()) < 115.0f);
                const bool do_sep = !st.dive_hit_opp || (w.anim_frames_left() <= 8);
                if (do_sep) {
                    for (int o = 0; o < kMaxSlots; ++o) {
                        if (o == s || !slot_present(o)) continue;
                        const SlotZone oz = g_slots[o].zone;
                        if (to_inside ? (oz != SlotZone::InsideCell) : (oz != SlotZone::OutsideCell && oz != SlotZone::CrashLanding)) continue;
                        const auto ow = wr(o);
                        const float dx = cx - static_cast<float>(ow.x());
                        const float dz = cz - static_cast<float>(ow.z());
                        const float d = std::hypot(dx, dz);
                        constexpr float kMinSep = 48.0f;
                        if (d < kMinSep) {
                            const float step = std::min(kMinSep - d, 8.0f);
                            if (narrow_lat) {
                                const float zdir = (std::fabs(dz) > 1e-2f) ? ((dz >= 0.0f) ? 1.0f : -1.0f)
                                                                           : ((s & 1) ? 1.0f : -1.0f);
                                cz += zdir * step;
                            } else {
                                const float nx_ = (d > 1e-3f) ? (dx / d) : ((s & 1) ? 1.0f : -1.0f);
                                const float nz_ = (d > 1e-3f) ? (dz / d) : 0.0f;
                                cx += nx_ * step;
                                cz += nz_ * step;
                            }
                        }
                    }
                }
                if (to_inside) {
                    cx = std::clamp(cx, -kRingHalf + 22.0f, kRingHalf - 22.0f);
                    cz = std::clamp(cz, -kRingHalf + 22.0f, kRingHalf - 22.0f);
                } else {
                    if (narrow_lat) {
                        const float mid_x = 0.5f * (out_min_x() + g_dims.outer_max_x);
                        cx = (cx >= 0.0f) ? mid_x : -mid_x;
                    } else {
                        cx = std::clamp(cx, -g_dims.outer_max_x + 24.0f, g_dims.outer_max_x - 24.0f);
                    }
                    cz = std::clamp(cz, g_dims.outer_min_z + 24.0f, outer_z_max_at(cx) - 24.0f);
                    if (std::fabs(cx) < out_min_x() && cz > -out_min_z() && cz < out_min_z_pos()) {
                        if (std::fabs(st.throw_dx) > 0.5f) cx = (st.throw_dx >= 0.0f) ? (out_min_x() + 10.0f) : -(out_min_x() + 10.0f);
                        else                               cz = (st.throw_dz >= 0.0f) ? (out_min_z_pos() + 10.0f) : -(out_min_z() + 10.0f);
                    }
                }
                w.x() = cx; w.z() = cz;
                w.body_x() = cx; w.body_z() = cz;
            }
            st.crash_frames--;
            const bool anim_done = (w.anim_frames_left() <= 0) || (st.crash_frames <= -45);
            if (st.lift_y <= 0.0f && anim_done) {
                if (st.dive_table_vic_slot >= 0 && st.dive_table_vic_slot < kMaxSlots) {
                    g_slots[st.dive_table_vic_slot].lift_y = 0.0f;
                    st.dive_table_vic_slot = -1;
                }
                // Sync final Bone-1 world XZ & facing cleanly into w.x/w.z BEFORE changing wrestler state!
                native::wrs_finish_animation_file(P<void>(w.addr()));
                st.zone = st.crash_next_zone;
                st.cur_hiac_anim = 0u;
                w.area_bits() = to_inside ? 1u : 4u;
                w.y() = target_y;
                w.body_y() = target_y;
                const bool was_hit = st.dive_hit_opp;
                st.dive_hit_opp = false;
                st.dive_is_standing = false;
                if (was_hit) {
                    // Authentic stock top-rope Phase 4 HIT recovery: state 0x30 (back_to_standing) rolls/pops
                    // cleanly up from the impact pose to standing — ZERO snap to knocked-out prone on the floor!
                    native::wh_change_state(static_cast<s32>(w.addr()), 0x30);
                } else {
                    // Genuine miss or thrown crash: let stock end-of-animation state handler settle into 0x31.
                    native::gcf_state_after_animation(P<void>(w.addr()));
                    if (static_cast<s32>(w.state()) == 0x31) {
                        // Advance past Phase 0 so gla_wrestler_state_49_lying_on_mat does NOT clobber
                        // down_timer with gce_compute_down_time() (~10f on a fresh wrestler), matching enter_hiac_knockdown!
                        w.phase() = 1u;
                        w.down_timer() = 240;
                        native::gcf_track_mash_presses(P<void>(w.addr()), 0, 0, 0);
                    } else {
                        enter_hiac_knockdown(s, 260, 0, false);
                    }
                }
                native::ringstage_pose(P<void>(w.addr()), 0, 0);
            }
            break;
        }
        }

        const float eff_y = static_cast<float>(w.y()) + st.lift_y;
        if (eff_y > max_wy) max_wy = eff_y;

        st.prev_x = static_cast<float>(w.x());
        st.prev_z = static_cast<float>(w.z());
        st.prev_stam = w.stamina();
        st.prev_state = static_cast<s32>(w.state());
    }

    // Opt-in playtest telemetry (WCW_HIAC_TRACE=1): logs once per 15 match frames (2 Hz).
    if (hiac_trace_enabled() && (mf % 15u) == 0u) {
        const auto& cam = nm::state::tier1().camera_mode;
        std::fprintf(stderr, "[hiac-trace] mf=%u door=%d(%.0f) breach=%d,%d panels=%u%u%u%u cam=(%.0f,%.0f,%.0f)->(%.0f,%.0f,%.0f)",
                     unsigned(mf), g_door_open ? 1 : 0, g_door_angle, g_breach_open ? 1 : 0, g_breach_left_open ? 1 : 0,
                     unsigned(g_panel_hp[0]), unsigned(g_panel_hp[1]), unsigned(g_panel_hp[2]), unsigned(g_panel_hp[3]),
                     cam.final_cam[0], cam.final_cam[1], cam.final_cam[2],
                     cam.final_cam[3], cam.final_cam[4], cam.final_cam[5]);
        for (int s = 0; s < 3; ++s) {
            if (!slot_present(s)) continue;
            const auto w = wr(s);
            u16 wid = 0u;
            const u32 nw = static_cast<P<void>>(w.nearest_wall()).a;
            if (nw >= nm::consts::Memory::kRdramMin && nw < nm::consts::Memory::kReadableEnd) wid = static_cast<u16>(nm::view::WallRecordView::from(nw).wall_number());
            std::fprintf(stderr, " | S%d:%s pos=(%.0f,%.0f,%.0f)+L%.0f ab=0x%X st=0x%X tgt=%d stam=%d wall=%u",
                         s, zone_name(g_slots[s].zone),
                         static_cast<float>(w.x()), static_cast<float>(w.y()), static_cast<float>(w.z()),
                         g_slots[s].lift_y, unsigned(static_cast<u16>(w.area_bits())),
                         unsigned(static_cast<s32>(w.state())), int(w.target_slot()), int(w.stamina()), unsigned(wid));
        }
        std::fprintf(stderr, "\n");
    }

    // Publish thread-safe render snapshot for arcade_view.cpp.
    {
        HiacRenderSnapshot snap{};
        snap.active = true;
        snap.door_open = g_door_open;
        snap.breach_open = g_breach_open;
        snap.breach_left_open = g_breach_left_open;
        snap.any_on_roof = any_on_roof;
        snap.any_on_ground = any_on_ground;
        snap.any_in_ring_under_roof = any_in_ring_under_roof;
        snap.any_climbing = any_climbing;
        snap.wwe13_style = g_dims.wwe13_scale;
        snap.cell_style = g_cell_style.load(std::memory_order_acquire);
        snap.classic_textures = (snap.cell_style == 1);
        snap.half_w = g_dims.half_w;
        snap.half_d = g_dims.half_d;
        snap.half_d_pos = g_dims.half_d_pos;
        snap.roof_y = g_dims.roof_y;
        snap.panel_half_w = g_dims.panel_half_w;
        snap.panel_half_d = g_dims.panel_half_d;
        snap.panel_half_d_pos = g_dims.panel_half_d_pos;
        snap.door_x0 = g_dims.door_x0;
        snap.door_x1 = g_dims.door_x1;
        snap.door_h = g_dims.door_h;
        snap.breach_x0 = g_dims.breach_x0;
        snap.breach_x1 = g_dims.breach_x1;
        snap.breach_h = g_dims.breach_h;
        snap.side_panel_z0 = g_dims.side_panel_z0;
        snap.side_panel_z1 = g_dims.side_panel_z1;
        snap.door_angle_deg = g_door_angle;
        snap.door_blast_t = g_door_blast_t;
        snap.breach_left_blast_t = g_breach_left_blast_t;
        snap.breach_rattle = g_breach_rattle;
        snap.breach_left_rattle = g_breach_left_rattle;
        for (int i = 0; i < 4; ++i) {
            snap.side_open[i] = g_side_open[i];
            snap.side_rattle[i] = g_side_rattle[i];
            snap.side_blast_t[i] = g_side_blast_t[i];
            snap.panel_hp[i] = g_panel_hp[i];
            snap.panel_rattle[i] = g_panel_rattle[i];
            snap.wall_rattle[i] = g_wall_rattle[i];
        }
        snap.max_wrestler_y = max_wy;
        float fx = 0.0f, fy = 0.0f, fz = 0.0f;
        int fcnt = 0;
        int cwall = -1;
        int swall = -1;
        for (int s = 0; s < kMaxSlots; ++s) {
            if (!slot_present(s)) continue;
            const auto w = wr(s);
            fx += static_cast<float>(w.x());
            fy += static_cast<float>(w.y()) + g_slots[s].lift_y;
            fz += static_cast<float>(w.z());
            fcnt++;
            if (g_slots[s].zone == SlotZone::ClimbingUp || g_slots[s].zone == SlotZone::ClimbingDown ||
                g_slots[s].zone == SlotZone::MountingRoof || g_slots[s].zone == SlotZone::DismountingToWall) {
                cwall = g_slots[s].climb_wall;
            }
            if (g_slots[s].zone == SlotZone::OmgWallBreak || g_slots[s].zone == SlotZone::CrashingThroughWall) {
                swall = bay_to_wall(g_slots[s].crash_side);
            }
        }
        if (fcnt > 0) {
            snap.focus_pos[0] = fx / float(fcnt);
            snap.focus_pos[1] = fy / float(fcnt);
            snap.focus_pos[2] = fz / float(fcnt);
        }
        snap.climbing_wall = cwall;
        snap.solid_wall = swall;
        const auto& cam = nm::state::tier1().camera_mode;
        snap.cam_eye[0] = cam.final_cam[0];
        snap.cam_eye[1] = cam.final_cam[1];
        snap.cam_eye[2] = cam.final_cam[2];
        snap.cam_at[0]  = cam.final_cam[3];
        snap.cam_at[1]  = cam.final_cam[4];
        snap.cam_at[2]  = cam.final_cam[5];
        std::lock_guard<std::mutex> lk(g_snap_mtx);
        g_snap = snap;
    }
}

float hiac_pose_lift(uint32_t wrestler_addr) {
    if (!g_active_now.load(std::memory_order_acquire)) return 0.0f;
    const int s = slot_of_addr(wrestler_addr);
    if (s < 0) return 0.0f;
    if (g_in_replay) return hiac_replay_lift(s);
    return g_slots[s].lift_y;
}

bool hiac_pose_frozen(int slot) {
    if (!g_active_now.load(std::memory_order_acquire) || g_in_replay) return false;
    if (slot < 0 || slot >= kMaxSlots) return false;
    return g_slots[slot].impact_freeze > 0 || g_slots[slot].table_crash_hold || g_slots[slot].dive_pose_hold;
}

bool hiac_shadow_override(int slot, float* out_y) {
    if (!g_active_now.load(std::memory_order_acquire) || !out_y) return false;
    if (slot < 0 || slot >= kMaxSlots) return false;
    if (g_in_replay) {
        const float rl = hiac_replay_lift(slot);
        if (rl >= g_dims.roof_y - 20.0f) { *out_y = g_dims.roof_y + 1.0f; return true; }
        if (rl > 15.0f) { *out_y = 0.0f; return true; }
        return false;
    }
    const SlotTrack& st = g_slots[slot];
    const SlotZone z = st.zone;
    if (z == SlotZone::OnRoof || z == SlotZone::RoofThrowAlign ||
        (z == SlotZone::RoofThrowSetup && (st.throw_is_attacker || st.trans_frames < 54)) ||
        (z == SlotZone::MountingRoof && st.trans_frames >= 38) ||
        (z == SlotZone::DismountingToWall && st.trans_frames < 33)) {
        *out_y = g_dims.roof_y + 1.0f;
        return true;
    }
    if (z == SlotZone::RoofThrowSetup) {
        *out_y = 0.0f;
        return true;
    }
    if (z == SlotZone::FallingThroughRoof || z == SlotZone::DescendingRoofHole) {
        *out_y = kRingMatY + 1.0f;
        return true;
    }
    if (z == SlotZone::AttachingWall || z == SlotZone::ClimbingUp || z == SlotZone::ClimbingDown ||
        z == SlotZone::DetachingWall || z == SlotZone::MountingRoof || z == SlotZone::DismountingToWall ||
        z == SlotZone::FallingOffCell || z == SlotZone::CrashingThroughWall || z == SlotZone::OmgWallBreak) {
        *out_y = 0.0f;
        return true;
    }
    return false;
}

float hiac_shadow_y(int slot, float default_y) {
    float hy = default_y;
    return hiac_shadow_override(slot, &hy) ? hy : default_y;
}

bool hiac_owns_wrestler_state(uint32_t wrestler_addr) {
    if (!g_active_now.load(std::memory_order_acquire)) return false;
    const int s = slot_of_addr(wrestler_addr);
    if (s < 0) return false;
    const SlotZone z = g_slots[s].zone;
    if (z == SlotZone::OnRoof && g_slots[s].edge_teeter_phase >= 0) return true;
    return (z == SlotZone::AttachingWall ||
            z == SlotZone::ClimbingUp ||
            z == SlotZone::ClimbingDown ||
            z == SlotZone::DetachingWall ||
            z == SlotZone::MountingRoof ||
            z == SlotZone::DismountingToWall ||
            z == SlotZone::RoofThrowAlign ||
            z == SlotZone::RoofThrowSetup ||
            z == SlotZone::DescendingRoofHole ||
            z == SlotZone::FallingThroughRoof ||
            z == SlotZone::FallingOffCell ||
            z == SlotZone::CrashingThroughWall ||
            z == SlotZone::OmgWallBreak ||
            z == SlotZone::CrashLanding);
}

bool hiac_skip_stock_walls(uint32_t wrestler_addr) {
    return hiac_owns_wrestler_state(wrestler_addr);
}

bool hiac_slot_is_outside_cell(int slot) {
    if (!g_active_now.load(std::memory_order_acquire)) return false;
    if (slot < 0 || slot >= kMaxSlots) return false;
    return g_slots[slot].zone == SlotZone::OutsideCell;
}

bool hiac_slot_is_on_roof(int slot) {
    if (!g_active_now.load(std::memory_order_acquire)) return false;
    if (slot < 0 || slot >= kMaxSlots) return false;
    return g_slots[slot].zone == SlotZone::OnRoof ||
           g_slots[slot].zone == SlotZone::RoofThrowAlign ||
           g_slots[slot].zone == SlotZone::RoofThrowSetup;
}

bool hiac_door_is_open() {
    return g_active_now.load(std::memory_order_acquire) && g_door_open;
}

bool hiac_breach_is_open() {
    return g_active_now.load(std::memory_order_acquire) && (g_breach_open || g_breach_left_open);
}

bool hiac_breach_left_is_open() {
    return g_active_now.load(std::memory_order_acquire) && g_breach_left_open;
}

// Native Cell-wall impact shake & metallic clank trigger — invoked ONLY from genuine stock wall-impact
// paths (Irish whip into Cell wall, close-range face-smash into Cell wall, knockback wall crash).
void hiac_on_wall_impact(uint32_t wall_addr, int slot, float intensity) {
    if (!g_active_now.load(std::memory_order_acquire) || !wall_addr) return;
    if (wall_addr < nm::consts::Memory::kRdramMin || wall_addr >= nm::consts::Memory::kReadableEnd) return;
    const u16 wid = static_cast<u16>(nm::view::WallRecordView::from(wall_addr).wall_number());
    int wall_side = -1;
    bool is_left_breach = false;
    bool is_right_breach = false;
    if (wid == kHiacWallIdBase + 0u || wid == kHiacWallIdBase + 1u || wid == kHiacWallIdDoorIn ||
        wid == kHiacWallIdOuterBase + 0u || wid == kHiacWallIdOuterBase + 1u || wid == kHiacWallIdDoorOut) {
        wall_side = 0; // +Z ramp-side door wall (inner 1100,1101,1104 / outer 1108,1109,1112)
    } else if ((wid >= kHiacWallIdSideInBase && wid <= kHiacWallIdSideInBase + 2u) ||
               (wid >= kHiacWallIdSideOutBase && wid <= kHiacWallIdSideOutBase + 2u)) {
        wall_side = 1; // +X right wall (inner 1136..1138 / outer 1142..1144)
    } else if (wid == kHiacWallIdBase + 2u || wid == kHiacWallIdBase + 3u || wid == kHiacWallIdBase + 5u ||
               wid == kHiacWallIdBreachIn || wid == kHiacWallIdBreachLeftIn ||
               wid == kHiacWallIdOuterBase + 2u || wid == kHiacWallIdOuterBase + 3u || wid == kHiacWallIdOuterBase + 5u ||
               wid == kHiacWallIdBreachOut || wid == kHiacWallIdBreachLeftOut) {
        wall_side = 2; // -Z announce-table wall (inner 1102,1103,1105,1106,1107 / outer 1110,1111,1113,1114,1115)
        if (wid == kHiacWallIdBreachIn || wid == kHiacWallIdBreachOut) is_right_breach = true;
        if (wid == kHiacWallIdBreachLeftIn || wid == kHiacWallIdBreachLeftOut) is_left_breach = true;
    } else if ((wid >= kHiacWallIdSideInBase + 3u && wid <= kHiacWallIdSideInBase + 5u) ||
               (wid >= kHiacWallIdSideOutBase + 3u && wid <= kHiacWallIdSideOutBase + 5u)) {
        wall_side = 3; // -X left wall (inner 1139..1141 / outer 1145..1147)
    }
    if (wall_side < 0) return;

    if (slot >= 0 && slot < kMaxSlots) {
        if (g_slots[slot].impact_cd > 0) return;
        g_slots[slot].impact_cd = 15;
    }

    const float mag = std::clamp(intensity, 0.35f, 1.0f);
    g_wall_rattle[wall_side] = std::max(g_wall_rattle[wall_side], mag);
    g_side_rattle[wall_side] = std::max(g_side_rattle[wall_side], mag);
    if (is_right_breach) g_breach_rattle = std::max(g_breach_rattle, mag);
    if (is_left_breach)  g_breach_left_rattle = std::max(g_breach_left_rattle, mag);

    const s32 vol = static_cast<s32>(std::lround(0x52 + 0x2E * mag));
    play_hiac_sfx(kSfxW13CageSlam, kSfxCageCrash, vol, 0x80);
    native::aud_play_sound(kSfxMetalRattle, static_cast<s32>(std::lround(0x46 + 0x2A * mag)), 0x80, 0, -1);
    native::util_start_arena_shake(static_cast<s32>(std::lround(6.0f + 8.0f * mag)));
    if (hiac_trace_enabled()) {
        std::fprintf(stderr, "[hiac-wall-impact] slot=%d wid=%u side=%d mag=%.2f\n", slot, unsigned(wid), wall_side, mag);
    }
}

bool hiac_wall_is_breakable_bay(uint16_t wall_id) {
    if (!g_active_now.load(std::memory_order_acquire)) return false;
    // Breakable bays: ramp-facing +Z Door (0), -Z RIGHT announce-table partition (2), and -Z LEFT partition (4)!
    if (wall_id == kHiacWallIdDoorIn       && !g_side_open[0]) return true;
    if (wall_id == kHiacWallIdBreachIn     && !g_side_open[2]) return true;
    if (wall_id == kHiacWallIdBreachLeftIn && !g_breach_left_open) return true;
    return false;
}

void hiac_wall_groggy_mark(int slot, uint32_t wall_addr) {
    if (slot < 0 || slot >= kMaxSlots) return;
    g_slots[slot].wall_groggy_wall = wall_addr;
    g_slots[slot].wall_groggy_wid = wall_addr ? nm::view::WallRecordView::from(wall_addr).wall_number() : 0u;
    const u32 now = static_cast<u32>(static_cast<u16>(nm::match_frames()));
    g_slots[slot].wall_groggy_until = now + 145u;
}

bool hiac_wall_groggy_active(int slot, uint32_t* out_wall) {
    if (!g_active_now.load(std::memory_order_acquire)) return false;
    if (slot < 0 || slot >= kMaxSlots) return false;
    const u32 w = g_slots[slot].wall_groggy_wall;
    const u16 wid = g_slots[slot].wall_groggy_wid;
    if (!w || !wid) return false;
    const u32 now = static_cast<u32>(static_cast<u16>(nm::match_frames()));
    if (now == 0xFFFFu || static_cast<s32>(g_slots[slot].wall_groggy_until - now) <= 0) {
        g_slots[slot].wall_groggy_wall = 0u;
        g_slots[slot].wall_groggy_wid  = 0u;
        return false;
    }
    if (!hiac_wall_is_breakable_bay(wid)) {
        g_slots[slot].wall_groggy_wall = 0u;
        g_slots[slot].wall_groggy_wid  = 0u;
        return false;
    }
    if (out_wall) *out_wall = w;
    return true;
}

void hiac_wall_groggy_clear(int slot) {
    if (slot >= 0 && slot < kMaxSlots) {
        g_slots[slot].wall_groggy_wall = 0u;
        g_slots[slot].wall_groggy_wid  = 0u;
        g_slots[slot].wall_groggy_until = 0u;
    }
}

bool hiac_try_crash_through_wall(uint32_t victim_rec, uint32_t wall_addr) {
    if (!g_active_now.load(std::memory_order_acquire) || !victim_rec || !wall_addr) return false;
    const int s = slot_of_addr(victim_rec);
    if (s < 0 || s >= kMaxSlots) return false;
    SlotTrack& st = g_slots[s];
    if (st.zone != SlotZone::InsideCell) return false;

    const u16 wid = nm::view::WallRecordView::from(wall_addr).wall_number();
    int side = -1;
    if (wid == kHiacWallIdDoorIn            && !g_side_open[0]) side = 0;
    else if (wid == kHiacWallIdBreachIn     && !g_side_open[2]) side = 2;
    else if (wid == kHiacWallIdBreachLeftIn && !g_breach_left_open) side = 4;
    if (side < 0) return false;

    hiac_wall_groggy_clear(s);
    auto w = wr(s);
    const float vx = static_cast<float>(w.x());
    const float vz = static_cast<float>(w.z());

    // QA10 Item 8: Defer open_cell_side() to live af >= 4 inside CrashingThroughWall (exact wall contact!)
    s32 wf = 0;
    if (side == 0) {
        const float ax = std::clamp(vx, g_dims.door_x0 + 24.0f, g_dims.door_x1 - 24.0f);
        st.trans_x0 = ax; st.trans_z0 = g_dims.half_d_pos;
        st.trans_x1 = ax; st.trans_z1 = std::min(g_dims.half_d_pos + 126.0f, outer_z_max_at(ax) - 18.0f);
        wf = 2048;
    } else if (side == 1) {
        const float az = std::clamp(vz, g_dims.side_panel_z0 + 24.0f, g_dims.side_panel_z1 - 24.0f);
        st.trans_x0 = g_dims.half_w; st.trans_z0 = az;
        st.trans_x1 = std::min(g_dims.half_w + 126.0f, g_dims.outer_max_x - 18.0f); st.trans_z1 = az;
        wf = 3072;
    } else if (side == 2) {
        const float t2_hi = static_cast<float>(hiac_table2_col_x() + nm::consts::AnnounceTables::kColHalfWidth);
        const bool t2_blocks = !arcade_arenas_no_table() && !arena_without_table() &&
                               native::table2_is_intact() &&
                               (g_dims.table_front_z > -(g_dims.half_d + 150.0f));
        const float min_ax = t2_blocks ? std::max(g_dims.breach_x0 + 24.0f, t2_hi + 42.0f) : (g_dims.breach_x0 + 24.0f);
        const float max_ax = std::max(min_ax, g_dims.breach_x1 - 24.0f);
        const float ax = std::clamp(vx, min_ax, max_ax);
        st.trans_x0 = ax; st.trans_z0 = -g_dims.half_d;
        st.trans_x1 = ax; st.trans_z1 = std::max(-(g_dims.half_d + 126.0f), g_dims.outer_min_z + 18.0f);
        wf = 0;
    } else if (side == 4) {
        // Left -Z outer 1st partition [-HW..-295]: clears untouched Announce Table 1 (-278) cleanly!
        const float t1_lo = static_cast<float>(nm::consts::AnnounceTables::kTable1ColX - nm::consts::AnnounceTables::kColHalfWidth);
        const bool t1_blocks = !arcade_arenas_no_table() && !arena_without_table() &&
                               ((nm::backstage_intact_bits() & 4u) != 0u) &&
                               (g_dims.table_front_z > -(g_dims.half_d + 150.0f));
        const float max_ax = t1_blocks ? std::min(-g_dims.breach_x0 - 24.0f, t1_lo - 42.0f) : (-g_dims.breach_x0 - 24.0f);
        const float min_ax = std::min(max_ax, -g_dims.breach_x1 + 24.0f);
        const float ax = std::clamp(vx, min_ax, max_ax);
        st.trans_x0 = ax; st.trans_z0 = -g_dims.half_d;
        st.trans_x1 = ax; st.trans_z1 = std::max(-(g_dims.half_d + 126.0f), g_dims.outer_min_z + 18.0f);
        wf = 0;
    } else {
        const float az = std::clamp(vz, g_dims.side_panel_z0 + 24.0f, g_dims.side_panel_z1 - 24.0f);
        st.trans_x0 = -g_dims.half_w; st.trans_z0 = az;
        st.trans_x1 = std::max(-(g_dims.half_w + 126.0f), -(g_dims.outer_max_x - 18.0f)); st.trans_z1 = az;
        wf = 1024;
    }

    st.zone = SlotZone::CrashingThroughWall;
    clear_slot_replay_bit(s);
    clear_slot_replay_bit(static_cast<int>(w.target_slot()));
    st.crash_is_door = (side == 0);
    st.crash_side = side;
    st.crash_facing = wf;
    st.lift_y = 0.0f;
    st.trans_frames = 0;
    st.trans_total = 45;
    st.throw_fx_flags = 0u;
    st.cur_hiac_anim = 0u;
    w.x() = st.trans_x0; w.y() = 0.0f; w.z() = st.trans_z0;
    w.body_x() = st.trans_x0; w.body_y() = 0.0f; w.body_z() = st.trans_z0;
    w.facing() = wf;
    w.area_bits() = 4u;

    native::hiac_anim_set_slot(s, native::HiacAnimKind::kCrashThroughWall);
    hiac_play_anim(s, native::kHiacCarrierCrashThrough, 0, true);
    native::ringstage_pose(static_cast<s32>(w.addr()), 0, 0);
    apply_hiac_damage(s, 22, 12.0f, 16, false);

    if (g_special_cams.load(std::memory_order_acquire)) {
        g_cam_blended = false;
        g_cine_frames = 52;
        g_cine_slot = s;
        g_cine_attacker = -1;
        g_cine_kind = 3;
    }
    std::fprintf(stderr, "[hiac] Slot %d BLASTED THROUGH Cell side %d via strong strike!\n", s, side);
    return true;
}

// Primary native Special-button interceptor for HIAC OMG! Cell Wall Break #4 (all 4 sides):
bool hiac_try_omg4_wall_break_from_step(uint32_t step_addr) {
    if (!g_active_now.load(std::memory_order_acquire) || !step_addr) return false;
    const nm::view::StepContextView sc(step_addr);
    if (sc.taunt_input() == 0) return false;
    const u32 his = static_cast<u32>(P<void>(sc.his_record()).a);
    const int s = slot_of_addr(his);
    if (s < 0 || s >= kMaxSlots || !slot_present(s)) return false;
    const SlotTrack& st = g_slots[s];
    if (st.zone != SlotZone::InsideCell || st.is_runin_slot) return false;
    const auto w = wr(s);
    const bool has_special = ((static_cast<u8>(w.meter_flags()) & 0x04u) != 0u) ||
                             native::logic_always_special_applies(w.addr());
    if (!has_special) return false;

    const float x = static_cast<float>(w.x());
    const float z = static_cast<float>(w.z());
    int best_vic = -1;
    float best_d = 165.0f;
    int best_side = -1;
    for (int o = 0; o < kMaxSlots; ++o) {
        if (o == s || !slot_present(o)) continue;
        if (g_slots[o].zone != SlotZone::InsideCell) continue;
        u32 gw = 0u;
        if (!hiac_wall_groggy_active(o, &gw)) continue;
        const auto ow = wr(o);
        const float d = std::hypot(static_cast<float>(ow.x()) - x, static_cast<float>(ow.z()) - z);
        if (d < best_d) {
            best_d = d;
            best_vic = o;
            const u16 wid = g_slots[o].wall_groggy_wid;
            if (wid == kHiacWallIdDoorIn) best_side = 0;
            else if (wid == kHiacWallIdBreachIn) best_side = 2;
            else if (wid == kHiacWallIdBreachLeftIn) best_side = 4;
        }
    }
    if (best_vic < 0 || best_side < 0) return false;
    return start_omg4_wall_break(s, best_vic, best_side);
}

// Intercept roof-hole C-Up climb-down BEFORE stock gce_try_c_up_at_ropes fires apron-climb on the roof!
bool hiac_try_roof_hole_descent_from_step(uint32_t step_addr) {
    if (!g_active_now.load(std::memory_order_acquire) || !step_addr) return false;
    const nm::view::StepContextView sc(step_addr);
    const u32 his = static_cast<u32>(P<void>(sc.his_record()).a);
    const int s = slot_of_addr(his);
    if (s < 0 || s >= kMaxSlots || !slot_present(s)) return false;
    const SlotTrack& st = g_slots[s];
    if (st.zone != SlotZone::OnRoof || st.climb_cd > 0 || st.edge_teeter_phase >= 0) return false;
    const int port = port_for_slot(s);
    if (port < 0) return false;

    const u16 pad_btn  = g_pads[port].btn;
    const u16 pad_edge = g_pads[port].press_latch;
    const u32 step_btn = static_cast<u32>(sc.controls_pressed());
    const bool cu_pressed = ((step_btn & kBtnCU) != 0u) || ((pad_edge & kBtnCU) != 0u);
    if (!cu_pressed) return false;
    // Never steal C-Up + A/B roof-dive inputs!
    if ((pad_btn & (kBtnA | kBtnB)) != 0u || (pad_edge & (kBtnA | kBtnB)) != 0u ||
        (step_btn & (kBtnA | kBtnB)) != 0u) {
        return false;
    }

    const auto w = wr(s);
    const s32 state = static_cast<s32>(w.state());
    if (state > static_cast<s32>(nm::consts::WrestlerStateId::kRunning)) return false;

    const float wx = static_cast<float>(w.x());
    const float wz = static_cast<float>(w.z());
    const int near_hole = nearest_broken_hole(wx, wz, 54.0f);
    if (near_hole < 0) return false;

    const bool prefer_hang = ((pad_btn & kBtnCD) != 0u) || (state == static_cast<s32>(nm::consts::WrestlerStateId::kRunning));
    start_controlled_hole_descent(s, near_hole, prefer_hang);
    // Consume latched C-Up press so hiac_frame_tick() does not double-fire on the same tick.
    g_pads[port].press_latch = static_cast<u16>(g_pads[port].press_latch & ~kBtnCU);
    return true;
}

// Round 8 Item #19: Intercept roof-edge diving attacks BEFORE stock state-1 strike/grapple consumes A/B!
// Uses authentic No Mercy top-rope conventions:
//   - Press A or B while facing/pushing outward near ANY roof rim when an opponent is at ringside or on an
//     announce table below (and no opponent is within 145u on the roof), OR
//   - Hold C-Up + press A or B near any roof rim (forces dive even if another wrestler is on the roof).
bool hiac_try_roof_dive_from_step(uint32_t step_addr) {
    if (!g_active_now.load(std::memory_order_acquire) || !step_addr) return false;
    const nm::view::StepContextView sc(step_addr);
    const u32 his = static_cast<u32>(P<void>(sc.his_record()).a);
    const int s = slot_of_addr(his);
    if (s < 0 || s >= kMaxSlots || !slot_present(s)) return false;
    const SlotTrack& st = g_slots[s];
    if (st.zone != SlotZone::OnRoof || st.roof_mount_grace > 0 || st.edge_teeter_phase >= 0) return false;

    const int port = port_for_slot(s);
    if (port < 0) return false; // human trigger (QA auto-dive runs in hiac_frame_tick)

    const u16 pad_btn = g_pads[port].btn;
    const u16 pad_edge = g_pads[port].press_latch;
    const u32 step_btn = static_cast<u32>(sc.controls_pressed());
    const bool ab_pressed = ((step_btn & (kBtnA | kBtnB)) != 0u) || ((pad_edge & (kBtnA | kBtnB)) != 0u);
    if (!ab_pressed) return false;
    const bool cu_held = ((pad_btn & kBtnCU) != 0u) || ((static_cast<u32>(sc.controls_held()) & kBtnCU) != 0u);

    const auto w = wr(s);
    const float x = static_cast<float>(w.x());
    const float z = static_cast<float>(w.z());
    const float rw_x = roof_walk_x();
    const float rw_z = roof_walk_z();
    const float rw_z_pos = roof_walk_z_pos();

    // Camera-relative stick/D-pad input
    float raw_ix = 0.0f, raw_iz = 0.0f;
    if (pad_btn & kBtnDR) raw_ix += 1.0f;
    if (pad_btn & kBtnDL) raw_ix -= 1.0f;
    if (pad_btn & kBtnDU) raw_iz += 1.0f;
    if (pad_btn & kBtnDD) raw_iz -= 1.0f;
    if (raw_ix == 0.0f && std::abs(int(g_pads[port].sx)) > 20) raw_ix = (g_pads[port].sx > 0) ? 1.0f : -1.0f;
    if (raw_iz == 0.0f && std::abs(int(g_pads[port].sy)) > 20) raw_iz = (g_pads[port].sy > 0) ? 1.0f : -1.0f;
    float ix = raw_ix, iz = raw_iz;
    if (raw_ix != 0.0f || raw_iz != 0.0f) cam_project_input(raw_ix, raw_iz, ix, iz);

    // Best-dot corner-safe rim selection
    const float frad = static_cast<float>(w.facing() & 0x0FFF) * (3.14159265f / 2048.0f);
    const float fvx = std::sin(frad), fvz = std::cos(frad);
    struct RimCand { bool near; float nx, nz; };
    const RimCand cands[4] = {
        { (z <= -rw_z + 50.0f),     0.0f, -1.0f },
        { (x >=  rw_x - 50.0f),     1.0f,  0.0f },
        { (x <= -rw_x + 50.0f),    -1.0f,  0.0f },
        { (z >=  rw_z_pos - 50.0f), 0.0f,  1.0f },
    };
    float best_score = 0.25f;
    float ox = 0.0f, oz = 0.0f;
    for (const auto& c : cands) {
        if (!c.near) continue;
        const float sc_dot = std::max(fvx * c.nx + fvz * c.nz, ix * c.nx + iz * c.nz);
        if (sc_dot > best_score) { best_score = sc_dot; ox = c.nx; oz = c.nz; }
    }
    if (ox == 0.0f && oz == 0.0f) return false;

    bool opp_nearby_on_roof = false;
    for (int o = 0; o < kMaxSlots; ++o) {
        if (o != s && slot_present(o) && g_slots[o].zone == SlotZone::OnRoof) {
            const auto ow = wr(o);
            if (std::hypot(static_cast<float>(ow.x()) - x, static_cast<float>(ow.z()) - z) < 145.0f) {
                opp_nearby_on_roof = true;
                break;
            }
        }
    }

    // Voluntary roof dive requires an actual opponent within striking distance below (no accidental leaps into empty space!).
    const RoofDiveTarget preview = find_roof_dive_target(s, ox, oz);
    if (preview.slot < 0) return false;
    if (!cu_held && opp_nearby_on_roof) return false;

    // Consume latched A/B press so hiac_frame_tick doesn't double-fire.
    g_pads[port].press_latch &= static_cast<u16>(~(kBtnA | kBtnB));
    start_fall_off_cell(s, ox, oz, true, s);
    return true;
}

// Native impact-frame roof panel durability hook called from maf_break_backstage_object_at_impact():
// Every qualifying strong-grapple/slam/throw move (same impact_frame class as table breaks!) damages
// the roof square underneath the victim (HP 3 -> 2 -> 1 -> 0, breaking on the 3rd qualifying slam!).
// Actual Special / Finisher moves (MoveRecordView::flags() & 0x8000) shatter intact panels immediately!
void hiac_on_roof_impact(uint32_t wrestler_addr) {
    if (!g_active_now.load(std::memory_order_acquire) || !wrestler_addr) return;
    const int s = slot_of_addr(wrestler_addr);
    if (s < 0 || s >= kMaxSlots || !slot_present(s)) return;
    if (g_slots[s].zone != SlotZone::OnRoof) return;

    const auto w = wr(s);
    const s32 state = static_cast<s32>(w.state());
    int atk_slot = -1;
    int vic_slot = -1;
    const bool is_attacker_state = (state == 0x55 || state == 0x59 || state == 0x5B || state == 0x5D || state == 0x5F || state == 0x61 || state == 0x83);
    const bool is_victim_state   = (state == 0x56 || state == 0x5A || state == 0x5C || state == 0x5E || state == 0x60 || state == 0x62);
    const int ts = static_cast<int>(w.target_slot());
    if (is_attacker_state && ts >= 0 && ts < kMaxSlots && ts != s && slot_present(ts) && g_slots[ts].zone == SlotZone::OnRoof) {
        atk_slot = s;
        vic_slot = ts;
    } else if (is_victim_state) {
        vic_slot = s;
        if (ts >= 0 && ts < kMaxSlots && ts != s && slot_present(ts) && g_slots[ts].zone == SlotZone::OnRoof) {
            atk_slot = ts;
        }
    } else {
        if (ts >= 0 && ts < kMaxSlots && ts != s && slot_present(ts) && g_slots[ts].zone == SlotZone::OnRoof) {
            const auto tw = wr(ts);
            if (std::hypot(static_cast<float>(tw.x()) - static_cast<float>(w.x()),
                           static_cast<float>(tw.z()) - static_cast<float>(w.z())) < 135.0f) {
                atk_slot = s;
                vic_slot = ts;
            }
        }
    }
    if (vic_slot < 0) return;

    SlotTrack& vst = g_slots[vic_slot];
    if (vst.roof_hit_cd > 0) return;

    const auto vw = wr(vic_slot);
    const float vx = static_cast<float>(vw.x());
    const float vz = static_cast<float>(vw.z());
    // Round 9 Item 9: Also allow qualifying slams/finishers right beside/over an ALREADY-OPEN hole
    // (within 32u of its rim) to send the victim (or both!) cleanly through the open hole!
    int pid = center_panel_at(vx, vz, 0.0f);
    if (pid < 0) {
        pid = nearest_broken_hole(vx, vz, 32.0f);
    }
    if (pid < 0) return;

    vst.roof_hit_cd = 32;
    g_panel_rattle[pid] = 1.0f;

    const bool already_open = (g_panel_hp[pid] == 0u);

    // True Stock WWF No Mercy Special / Finisher detection:
    //   - WrestlerView::flags_8c() bit 0x04 is set by the engine specifically during Special/Finisher moves.
    //   - Special move_index() slots (0x5E Front Special, 0x5F Back Special, 0x91..0x9E corner/apron/ground
    //     specials, 0x101/0x106/0x113 diving/running specials) when SPECIAL is active (meter_flags & 0x04).
    // (NOTE: MoveRecordView::flags() & 0x8000 is set on ordinary strong-grapple slams like Piledrivers and
    //  must NOT be used here, or non-special slams would skip the 3-hit progressive roof panel durability!)
    bool is_special = false;
    auto check_special = [&](int sl) {
        if (sl < 0 || sl >= kMaxSlots || !slot_present(sl)) return;
        const auto sw = wr(sl);
        const u16 f8c = static_cast<u16>(sw.flags_8c());
        if ((f8c & 4u) != 0u) {
            is_special = true;
            return;
        }
        const s16 mv = static_cast<s16>(sw.move_index());
        const bool is_spec_slot =
            (mv == 0x5E || mv == 0x5F || (mv >= 0x91 && mv <= 0x9E) ||
             mv == 0x101 || mv == 0x106 || mv == 0x113);
        if (is_spec_slot && ((static_cast<u8>(sw.meter_flags()) & 4u) != 0u)) {
            is_special = true;
        }
    };
    check_special(atk_slot);
    if (!is_special && atk_slot < 0) check_special(vic_slot);

    if (!already_open && !is_special && g_panel_hp[pid] > 1u) {
        g_panel_hp[pid] = static_cast<uint8_t>(g_panel_hp[pid] - 1u);
        play_hiac_sfx(kSfxW13CageSlam, kSfxCageCrash, 0x80, 0x80);
        native::aud_play_sound(kSfxMetalRattle, 0x74, 0x80, 0, -1);
        native::util_start_arena_shake(g_panel_hp[pid] == 1u ? 22 : 14);
        std::fprintf(stderr, "[hiac] Roof panel %d weakened by strong slam -> HP=%u/%u!\n",
                     pid, unsigned(g_panel_hp[pid]), unsigned(kPanelMaxHp));
        return;
    }

    g_panel_hp[pid] = 0u;
    native::arena_hiac_set_panel_broken(pid, true);
    bool launched_two_man = false;
    if (atk_slot >= 0 && slot_present(atk_slot) && g_slots[atk_slot].zone == SlotZone::OnRoof) {
        const auto aw = wr(atk_slot);
        const float ad = std::hypot(static_cast<float>(aw.x()) - vx, static_cast<float>(aw.z()) - vz);
        const s32 astate = static_cast<s32>(aw.state());
        const bool atk_upright = ((static_cast<u32>(aw.flags_80()) & 8u) == 0u) &&
                                 (static_cast<float>(aw.body_y()) >= 55.0f) &&
                                 (astate != 0x5E && astate != 0x31 && astate != 0x30);
        if (!atk_upright && ad < 95.0f && astate >= 0x51) {
            play_hiac_sfx(kSfxW13CeilingFall, kSfxCageCrash, 0x80, 0x80);
            start_two_man_roof_crash(atk_slot, vic_slot, pid);
            launched_two_man = true;
        }
    }
    if (!launched_two_man) {
        start_fall_through_roof(vic_slot, pid, false, atk_slot);
    }
    std::fprintf(stderr, "[hiac] Roof panel %d SHATTERED (special=%d, two_man=%d)!\n",
                 pid, is_special ? 1 : 0, launched_two_man ? 1 : 0);
}

// Round 8 Items #7 & #19: Stock WWF No Mercy 600-frame Instant Replay bridge.
void hiac_replay_record_frame(int frame_idx) {
    if (!g_active_now.load(std::memory_order_acquire)) return;
    if (frame_idx < 0 || frame_idx >= kReplayRingLen) return;
    HiacReplayFrame& rf = g_replay_ring[frame_idx];
    rf.valid = true;
    rf.door_open = g_door_open;
    rf.breach_open = g_breach_open;
    rf.breach_left_open = g_breach_left_open;
    rf.door_angle = g_door_angle;
    rf.door_blast_t = g_door_blast_t;
    rf.breach_left_blast_t = g_breach_left_blast_t;
    rf.breach_rattle = g_breach_rattle;
    rf.breach_left_rattle = g_breach_left_rattle;
    bool a_roof = false, a_gnd = false, a_clm = false;
    int swall = -1;
    float fx = 0.0f, fy = 0.0f, fz = 0.0f;
    int fcnt = 0;
    for (int i = 0; i < 4; ++i) {
        rf.side_open[i] = g_side_open[i];
        rf.side_rattle[i] = g_side_rattle[i];
        rf.side_blast_t[i] = g_side_blast_t[i];
        rf.panel_hp[i] = g_panel_hp[i];
        rf.panel_rattle[i] = g_panel_rattle[i];
        rf.wall_rattle[i] = g_wall_rattle[i];
    }
    for (int s = 0; s < kMaxSlots; ++s) {
        rf.slot_lift[s] = g_slots[s].lift_y;
        rf.slot_anim_kind[s] = static_cast<uint8_t>(native::hiac_anim_slot_kind(s));
        const SlotZone z = g_slots[s].zone;
        if (z == SlotZone::OnRoof || z == SlotZone::RoofThrowSetup) a_roof = true;
        if (z == SlotZone::InsideCell || z == SlotZone::OutsideCell) a_gnd = true;
        if (z == SlotZone::ClimbingUp || z == SlotZone::ClimbingDown || z == SlotZone::MountingRoof || z == SlotZone::DismountingToWall) a_clm = true;
        if (z == SlotZone::OmgWallBreak || z == SlotZone::CrashingThroughWall) swall = bay_to_wall(g_slots[s].crash_side);
        if (slot_present(s)) {
            const auto w = wr(s);
            fx += static_cast<float>(w.x());
            fy += static_cast<float>(w.y()) + g_slots[s].lift_y;
            fz += static_cast<float>(w.z());
            fcnt++;
        }
    }
    rf.solid_wall = swall;
    rf.any_on_roof = a_roof;
    rf.any_on_ground = a_gnd;
    rf.any_climbing = a_clm;
    if (fcnt > 0) {
        rf.focus_pos[0] = fx / float(fcnt);
        rf.focus_pos[1] = fy / float(fcnt);
        rf.focus_pos[2] = fz / float(fcnt);
    }
    const auto& cam = nm::state::tier1().camera_mode;
    for (int k = 0; k < 3; ++k) {
        rf.cam_eye[k] = cam.final_cam[k];
        rf.cam_at[k]  = cam.final_cam[k + 3];
    }
    rf.has_cine_cam = (g_special_cams.load(std::memory_order_acquire) && g_cine_frames > 0) || (g_cam_w > 0.1f);
}

void hiac_replay_begin_step(int frame_idx) {
    if (!g_active_now.load(std::memory_order_acquire)) return;
    g_in_replay = true;
    g_replay_cur_idx = ((frame_idx % kReplayRingLen) + kReplayRingLen) % kReplayRingLen;
    // Any replay starting (stock highlight OR HIAC OMG replay) cancels any queued HIAC replay
    // so a stale delayed replay can never fire seconds later while interacting with the hole or taunting.
    g_pending_replay_delay = 0;
    g_pending_replay_slot_a = -1;
    g_pending_replay_slot_b = -1;
    g_replay_cooldown = 180;
}

void hiac_replay_end() {
    g_in_replay = false;
    g_pending_replay_delay = 0;
    g_pending_replay_slot_a = -1;
    g_pending_replay_slot_b = -1;
    g_replay_cooldown = 180;
    // ALWAYS clear lingering cinematic camera & snap cleanly into straight-on split-elevation framing
    // on replay exit (fixes snapping back to victim-only Shot B or dipping to ground level!).
    g_cine_frames = 0;
    g_cine_kind = 0;
    g_cam_blended = false;
    for (int s = 0; s < kMaxSlots; ++s) {
        if (slot_present(s) && g_slots[s].lift_y > 60.0f) {
            g_cam_w = 1.0f;
            break;
        }
    }
}

// Announce Table 2 remains at its exact original stock position (+165, [+52..+278]) in BOTH normal
// and Hell in a Cell matches; the 4-partition Cell puts the narrower right-side breach panel at [+295..+HW].
int hiac_table2_col_x() {
    return nm::consts::AnnounceTables::kTable2ColX;
}
float hiac_table2_render_x() {
    return -static_cast<float>(nm::consts::AnnounceTables::kTable2ColX);
}
float hiac_table_split_x() {
    return 0.0f;
}

bool hiac_replay_active() {
    return g_active_now.load(std::memory_order_acquire) && g_in_replay;
}

float hiac_replay_lift(int slot) {
    if (!g_in_replay || slot < 0 || slot >= kMaxSlots) return 0.0f;
    const HiacReplayFrame& rf = g_replay_ring[g_replay_cur_idx];
    return rf.valid ? rf.slot_lift[slot] : 0.0f;
}

int hiac_replay_anim_kind_raw(int slot) {
    if (!g_in_replay || slot < 0 || slot >= kMaxSlots) return 0;
    const HiacReplayFrame& rf = g_replay_ring[g_replay_cur_idx];
    return rf.valid ? static_cast<int>(rf.slot_anim_kind[slot]) : 0;
}

bool hiac_should_skip_wall(int slot, uint16_t wall_id) {
    if (!g_active_now.load(std::memory_order_acquire)) return false;
    if (slot < 0 || slot >= kMaxSlots) return false;
    const SlotZone z = g_slots[slot].zone;
    if (z == SlotZone::OnRoof) {
        // Roof wrestlers collide with soft roof perimeter (1116..1119) AND active broken roof-hole walls (1120..1135)!
        if (wall_id >= kHiacWallIdRoofBase && wall_id < kHiacWallIdHoleBase) return false;
        if (wall_id >= kHiacWallIdHoleBase && wall_id < kHiacWallIdHoleEnd) {
            const int pid = static_cast<int>(wall_id - kHiacWallIdHoleBase) / 4;
            return !(pid >= 0 && pid < 4 && g_panel_hp[pid] == 0u);
        }
        return true;
    }
    // Ground wrestlers never collide with roof-perimeter or roof-hole walls (1116..1135).
    if (wall_id >= kHiacWallIdRoofBase && wall_id < kHiacWallIdHoleEnd) return true;
    // Inner/Outer HIAC perimeter walls: 1100..1115 AND 1136..1147 (+X/-X 3-segment breakout walls).
    const bool in_std_hiac  = (wall_id >= kHiacWallIdBase && wall_id < kHiacWallIdRoofBase);
    const bool in_side_hiac = (wall_id >= kHiacWallIdSideInBase && wall_id <= 1147u);
    if (in_std_hiac || in_side_hiac) {
        if ((wall_id == kHiacWallIdDoorIn       || wall_id == kHiacWallIdDoorOut)       && g_side_open[0]) return true;
        if ((wall_id == kHiacWallIdPxPanelIn    || wall_id == kHiacWallIdPxPanelOut)    && g_side_open[1]) return true;
        if ((wall_id == kHiacWallIdBreachIn     || wall_id == kHiacWallIdBreachOut)     && g_side_open[2]) return true;
        if ((wall_id == kHiacWallIdBreachLeftIn || wall_id == kHiacWallIdBreachLeftOut) && g_breach_left_open) return true;
        if ((wall_id == kHiacWallIdNxPanelIn    || wall_id == kHiacWallIdNxPanelOut)    && g_side_open[3]) return true;
        const bool is_outer = (in_std_hiac && wall_id >= kHiacWallIdOuterBase) ||
                              (in_side_hiac && wall_id >= kHiacWallIdSideOutBase);
        const bool w_out = (z == SlotZone::OutsideCell);
        if (w_out != is_outer) return true;
    }
    return false;
}

// Native CPU navigation hook called right after rs::ai_after_step().
// Steers CPU wrestlers cleanly via AiRecordView::buttons_held() / buttons_pressed() (NEVER
// teleporting x/z/facing against stock AI!) including run-in exterior positioning, open breach/door
// routing, and rooftop descent via open roof holes or Cell edges after the patience timeout.
void hiac_ai_after_step() {
    if (!g_active_now.load(std::memory_order_acquire)) return;
    const nm::view::WrestlerView man(nm::ai_wrestler_now());
    const nm::view::AiRecordView ai(nm::ai_record_now());
    const s32 s = static_cast<s32>(static_cast<s16>(man.slot()));
    if (s < 0 || s >= kMaxSlots) return;
    if (port_for_slot(s) >= 0) return; // human-controlled

    SlotTrack& st = g_slots[s];
    if (hiac_owns_wrestler_state(static_cast<u32>(man.addr()))) {
        ai.buttons_held() = 0u;
        ai.buttons_pressed() = 0u;
        st.cpu_nav_stuck_ticks = 0;
        return;
    }

    const s32 state = static_cast<s32>(man.state());
    const u16 mf = nm::match_frames();
    const bool is_runin = detect_runin_slot(s, man, mf);
    if (!is_runin &&
        state != static_cast<s32>(nm::consts::WrestlerStateId::kIdle) &&
        state != 1 && state != 2 &&
        state != static_cast<s32>(nm::consts::WrestlerStateId::kRunning)) {
        return;
    }

    const float sx = static_cast<float>(man.x());
    const float sz = static_cast<float>(man.z());
    const u16 ab = static_cast<u16>(man.area_bits());
    const bool in_ring = (ab & 1u) != 0u;

    bool steered_now = false;
    // Round 8 Item #10: Camera-relative CPU steering! Project desired world vector (dx, dz)
    // onto the active camera's right/forward basis so CPU NEVER steers backward when camera orbits!
    auto steer_toward = [&](float tx, float tz, bool press_cu = false) {
        steered_now = true;
        const float dx = tx - sx;
        const float dz = tz - sz;
        const auto& cam = nm::state::tier1().camera_mode;
        const float ex = -cam.final_cam[0], ez = cam.final_cam[2];
        const float ax = -cam.final_cam[3], az = cam.final_cam[5];
        float fx = ax - ex, fz = az - ez;
        const float fl = std::hypot(fx, fz);
        float sx_in = dx, sz_in = dz;
        if (fl >= 10.0f) {
            fx /= fl; fz /= fl;
            const float rx = fz, rz = -fx;
            sx_in = dx * rx + dz * rz;
            sz_in = dx * fx + dz * fz;
        }
        const float adx = std::fabs(sx_in), adz = std::fabs(sz_in);
        u16 held = 0u;
        if (adz > 0.35f * adx) held |= (sz_in > 0.0f) ? kBtnDU : kBtnDD;
        if (adx > 0.35f * adz) held |= (sx_in > 0.0f) ? kBtnDR : kBtnDL;
        if (press_cu) held |= kBtnCU;
        ai.buttons_held() = held;
        ai.buttons_pressed() = press_cu ? kBtnCU : 0u;
    };

    // Update CPU stuck/progress watchdog: if steering makes < 26u progress for 40 ticks (1.3s),
    // automatically switch to the next unobstructed Cell wall detour so CPU NEVER walks in place!
    auto update_stuck_watchdog = [&]() {
        if (st.cpu_nav_detour_ticks > 0) st.cpu_nav_detour_ticks--;
        if (!steered_now) {
            st.cpu_nav_stuck_ticks = 0;
            st.cpu_nav_ref_x = sx;
            st.cpu_nav_ref_z = sz;
            return;
        }
        if (std::hypot(sx - st.cpu_nav_ref_x, sz - st.cpu_nav_ref_z) >= 26.0f) {
            st.cpu_nav_ref_x = sx;
            st.cpu_nav_ref_z = sz;
            st.cpu_nav_stuck_ticks = 0;
        } else {
            st.cpu_nav_stuck_ticks++;
            if (st.cpu_nav_stuck_ticks >= 40) {
                // Rotate across all clear outer walls: -X (3) -> +X (1) -> -Z (2) -> +Z (0)
                if (st.cpu_nav_detour_wall == 3)      st.cpu_nav_detour_wall = 1;
                else if (st.cpu_nav_detour_wall == 1) st.cpu_nav_detour_wall = neg_z_blocked_by_tables() ? 0 : 2;
                else if (st.cpu_nav_detour_wall == 2) st.cpu_nav_detour_wall = 0;
                else                                  st.cpu_nav_detour_wall = (sx < 0.0f) ? 3 : 1;
                st.cpu_nav_detour_ticks = 120;
                st.cpu_nav_stuck_ticks = 0;
                st.cpu_nav_ref_x = sx;
                st.cpu_nav_ref_z = sz;
            }
        }
    };

    // Table-obstacle-aware steering for OutsideCell: if CPU is standing ON TOP of an announce table
    // or positioned behind/beside an intact announce table trying to reach the -Z walkway or side walls,
    // cleanly hop off the table or route around the nearest open vertical aisle (x=0 center gap or outer +-325).
    auto steer_around_tables_to = [&](float gx, float gz) {
        const bool on_tbl = (static_cast<u16>(man.area_bits()) & 0x40u) != 0u;
        if (on_tbl) {
            // Hop off the front edge of the table straight into the -Z walkway.
            const bool near_front = (sz >= g_dims.table_front_z - 52.0f);
            steer_toward(sx, g_dims.table_front_z + 40.0f, near_front && ((mf & 3u) == 0u));
            return;
        }
        // If CPU is south of the table front face and trying to go north past an intact announce table,
        // route laterally to the nearest clear vertical aisle (center gap x=0 or outer side +-325) first!
        if (sz <= g_dims.table_front_z + 14.0f && gz > g_dims.table_front_z - 8.0f &&
            neg_z_x_blocked_by_table(sx, 22.0f)) {
            const float outer_aisle = (sx < 0.0f) ? -328.0f : 328.0f;
            const float aisle_x = (std::fabs(sx) < 130.0f) ? 0.0f : outer_aisle;
            const float clear_z = (sz < g_dims.table_front_z - 140.0f)
                ? std::min(sz, g_dims.table_front_z - 168.0f)
                : std::min(sz, g_dims.table_front_z - 22.0f);
            steer_toward(aisle_x, clear_z);
            return;
        }
        steer_toward(gx, gz);
    };

    bool opp_in_alley = false, opp_outside = false, opp_on_roof = false;
    for (int o = 0; o < kMaxSlots; ++o) {
        if (o == s || !slot_present(o)) continue;
        if (detect_runin_slot(o, wr(o), mf)) continue;
        const SlotZone oz = g_slots[o].zone;
        const auto ow = wr(o);
        if (oz == SlotZone::OnRoof || oz == SlotZone::MountingRoof || oz == SlotZone::ClimbingUp || oz == SlotZone::RoofThrowSetup) opp_on_roof = true;
        else if (oz == SlotZone::OutsideCell || oz == SlotZone::CrashingThroughWall || oz == SlotZone::FallingOffCell ||
                 (oz == SlotZone::CrashLanding && g_slots[o].crash_next_zone == SlotZone::OutsideCell)) opp_outside = true;
        else if ((static_cast<u16>(ow.area_bits()) & 1u) == 0u) opp_in_alley = true;
    }

    // Pick nearest of all open Cell breakout bays (0=+Z door, 1=+X right, 2=-Z comm right, 3=-X left, 4=-Z comm left).
    auto nearest_open_bay = [&](float px, float pz, float& out_bx, float& out_bz) -> int {
        const float bx[5] = { 0.5f * (g_dims.door_x0 + g_dims.door_x1), g_dims.half_w,
                              0.5f * (g_dims.breach_x0 + g_dims.breach_x1), -g_dims.half_w,
                             -0.5f * (g_dims.breach_x0 + g_dims.breach_x1) };
        const float bz[5] = { g_dims.half_d_pos, 0.5f * (g_dims.side_panel_z0 + g_dims.side_panel_z1),
                              -g_dims.half_d, 0.5f * (g_dims.side_panel_z0 + g_dims.side_panel_z1),
                              -g_dims.half_d };
        int best = -1;
        float best_d = 1e9f;
        for (int b = 0; b < 5; ++b) {
            const bool is_open = (b == 4) ? g_breach_left_open : g_side_open[b];
            if (!is_open) continue;
            const float d = std::hypot(bx[b] - px, bz[b] - pz);
            if (d < best_d) { best_d = d; best = b; out_bx = bx[b]; out_bz = bz[b]; }
        }
        return best;
    };

    // Corner-aware routing from OutsideCell cleanly around Cell corners & intact announce tables into any open bay!
    // Checks aligned-in-bay FIRST so a wrestler stepping into the opening NEVER reverses at out_d+18 and shakes in place!
    auto route_outside_into_open_bay = [&]() {
        float obx = 0.0f, obz = 0.0f;
        const int ob = nearest_open_bay(sx, sz, obx, obz);
        if (ob < 0) return;
        const float side_x = (sx >= 0.0f) ? (g_dims.out_w + 42.0f) : -(g_dims.out_w + 42.0f);
        if (ob == 0) {
            // +Z door: once horizontally aligned in the doorway on the +Z side, walk straight IN without ever reversing!
            if (std::fabs(sx - obx) <= 44.0f && sz >= g_dims.in_d_pos - 20.0f) {
                steer_toward(obx, g_dims.in_d_pos - 85.0f);
            } else if (sz < g_dims.out_d_pos + 18.0f) {
                if (std::fabs(sx) < g_dims.out_w + 18.0f && sz < 0.0f) steer_toward(side_x, sz);
                else                                                   steer_toward(side_x, g_dims.out_d_pos + 38.0f);
            } else if (std::fabs(sx - obx) > 26.0f) {
                steer_toward(obx, g_dims.out_d_pos + 36.0f);
            } else {
                steer_toward(obx, g_dims.in_d_pos - 85.0f);
            }
        } else if (ob == 2 || ob == 4) {
            // -Z right (2) or left (4) breach:
            //   1) If already aligned inside/in front of the open bay, ALWAYS walk straight INWARD (zero reversal shake!).
            //   2) If blocked laterally by intact announce tables, drop clear south behind them before aligning with obx.
            //   3) Otherwise route cleanly around the matching Cell corner, align dead-center on obx, then walk straight in!
            const float corner_x = (ob == 2) ? (g_dims.out_w + 42.0f) : -(g_dims.out_w + 42.0f);
            if (std::fabs(sx - obx) <= 42.0f && sz <= -g_dims.in_d + 20.0f) {
                steer_toward(obx, -(g_dims.in_d - 85.0f));
            } else if (sz > -(g_dims.out_d + 16.0f)) {
                if (std::fabs(sx) < g_dims.out_w + 18.0f && sz > 0.0f) steer_toward(corner_x, sz);
                else                                                   steer_toward(corner_x, -(g_dims.out_d + 40.0f));
            } else if (std::fabs(sx - obx) > 24.0f) {
                steer_around_tables_to(obx, -(g_dims.out_d + 36.0f));
            } else {
                steer_around_tables_to(obx, -(g_dims.in_d - 85.0f));
            }
        } else if (ob == 1) {
            steer_toward(g_dims.in_w - 50.0f, obz);
        } else if (ob == 3) {
            steer_toward(-(g_dims.in_w - 50.0f), obz);
        }
    };

    // Run-in wrestlers:
    //  - Managers stay outside watching the match.
    //  - Non-manager run-ins stay outside ONLY while the Cell is closed; the moment ANY bay opens,
    //    they freely walk inside the Cell to interfere (and brawl outside freely if action spills out!).
    if (is_runin) {
        if (is_manager_slot(man)) {
            const float watch_x = (sx >= 0.0f) ? (g_dims.out_w + 58.0f) : -(g_dims.out_w + 58.0f);
            const float watch_z = 120.0f;
            if (sz > g_dims.out_d_pos + 20.0f && std::fabs(sx) < g_dims.out_w + 35.0f) {
                steer_toward(watch_x, g_dims.out_d_pos + 48.0f);
            } else if (std::hypot(watch_x - sx, watch_z - sz) > 48.0f) {
                steer_toward(watch_x, watch_z);
            } else {
                ai.buttons_held() = 0u;
                ai.buttons_pressed() = 0u;
            }
            return;
        }
        // Non-manager run-in who rolled the 25% rooftop pursuit chance climbs to follow the action!
        if (opp_on_roof && st.cpu_chase_roof) {
            // Fall through to standard roof-chase wall routing below!
        } else {
            if (st.zone == SlotZone::OutsideCell) {
                if (opp_outside) {
                    return; // Brawl freely outside!
                }
                if (any_cell_bay_open()) {
                    route_outside_into_open_bay();
                    return;
                }
                const float watch_x = (sx >= 0.0f) ? (g_dims.out_w + 58.0f) : -(g_dims.out_w + 58.0f);
                const float watch_z = 120.0f;
                if (sz > g_dims.out_d_pos + 20.0f && std::fabs(sx) < g_dims.out_w + 35.0f) {
                    steer_toward(watch_x, g_dims.out_d_pos + 48.0f);
                } else if (std::hypot(watch_x - sx, watch_z - sz) > 48.0f) {
                    steer_toward(watch_x, watch_z);
                } else {
                    ai.buttons_held() = 0u;
                    ai.buttons_pressed() = 0u;
                }
                return;
            }
            // Non-manager run-in already INSIDE the Cell: let stock AI enter the ring & interfere freely!
            return;
        }
    }

    const bool want_chase_roof = opp_on_roof && st.cpu_chase_roof;

    if (st.zone == SlotZone::InsideCell) {
        if (in_ring) {
            const bool need_exit = ((want_chase_roof || opp_outside) && st.cpu_ring_wait > 28) ||
                                   (opp_in_alley && st.cpu_ring_wait > 55);
            if (need_exit) {
                float obx = 0.0f, obz = 215.0f;
                const int ob = nearest_open_bay(sx, sz, obx, obz);
                float exit_x = 0.0f, exit_z = 215.0f;
                if (ob == 2 || ob == 4) { exit_x = 0.0f; exit_z = -215.0f; }
                else if (ob == 1)       { exit_x = 215.0f; exit_z = 0.0f; }
                else if (ob == 3)       { exit_x = -215.0f; exit_z = 0.0f; }
                const bool at_ropes = (std::fabs(exit_x) > 100.0f)
                    ? ((exit_x > 0.0f) ? (sx >= 180.0f) : (sx <= -180.0f))
                    : ((exit_z > 0.0f) ? (sz >= 180.0f) : (sz <= -180.0f));
                if (!at_ropes) {
                    steer_toward(exit_x, exit_z);
                } else {
                    const bool pulse_cu = ((mf & 3u) == 0u);
                    steer_toward(exit_x * 1.15f, exit_z * 1.15f, pulse_cu);
                }
            }
            return;
        }
        // In the inside-Cell alley: corner-aware waypoint routing out the nearest open bay!
        if ((opp_outside || want_chase_roof) && any_cell_bay_open()) {
            float obx = 0.0f, obz = 0.0f;
            const int ob = nearest_open_bay(sx, sz, obx, obz);
            const float side_x = (sx >= 0.0f) ? (g_dims.in_w - 58.0f) : -(g_dims.in_w - 58.0f);
            if (ob == 2 || ob == 4) {
                const float lane_x = (ob == 2) ? (g_dims.in_w - 58.0f) : -(g_dims.in_w - 58.0f);
                if (sz > -295.0f && std::fabs(sx) < 305.0f) steer_toward(lane_x, sz);
                else if (sz > -(g_dims.in_d - 60.0f))       steer_toward(lane_x, -(g_dims.in_d - 48.0f));
                else if (std::fabs(sx - obx) > 24.0f)       steer_toward(obx, -(g_dims.in_d - 48.0f));
                else                                        steer_toward(obx, -(g_dims.half_d + 85.0f));
            } else if (ob == 0) {
                if (sz < 295.0f && std::fabs(sx) < 305.0f)  steer_toward(side_x, sz);
                else if (sz < g_dims.in_d_pos - 60.0f)      steer_toward(side_x, g_dims.in_d_pos - 48.0f);
                else if (std::fabs(sx - obx) > 24.0f)       steer_toward(obx, g_dims.in_d_pos - 48.0f);
                else                                        steer_toward(obx, g_dims.half_d_pos + 85.0f);
            } else if (ob == 1) {
                if (sx < 295.0f && std::fabs(sz) < 305.0f)  steer_toward(sx, -315.0f);
                else if (sx < g_dims.in_w - 60.0f)          steer_toward(g_dims.in_w - 48.0f, obz);
                else if (std::fabs(sz - obz) > 24.0f)       steer_toward(g_dims.in_w - 48.0f, obz);
                else                                        steer_toward(g_dims.half_w + 85.0f, obz);
            } else if (ob == 3) {
                if (sx > -295.0f && std::fabs(sz) < 305.0f) steer_toward(sx, -315.0f);
                else if (sx > -(g_dims.in_w - 60.0f))       steer_toward(-(g_dims.in_w - 48.0f), obz);
                else if (std::fabs(sz - obz) > 24.0f)       steer_toward(-(g_dims.in_w - 48.0f), obz);
                else                                        steer_toward(-(g_dims.half_w + 85.0f), obz);
            }
        }
    } else if (st.zone == SlotZone::OutsideCell) {
        if (want_chase_roof && st.climb_cd == 0) {
            const bool tables_block_nz = neg_z_blocked_by_tables();
            const float nz_walk_z = -(g_dims.out_d + 34.0f);
            int target_wall = -1;
            if (st.cpu_nav_detour_ticks > 0 && st.cpu_nav_detour_wall >= 0) {
                target_wall = st.cpu_nav_detour_wall;
            } else if (sz > g_dims.half_d_pos - 30.0f) {
                target_wall = 0; // +Z ramp wall (away from door)
            } else if (sz < -(g_dims.half_d - 30.0f)) {
                if (tables_block_nz) {
                    target_wall = (sx < 0.0f) ? 3 : 1;
                } else if (std::fabs(sx) > g_dims.breach_x0 - 15.0f && in_open_breach_x(sx, 20.0f)) {
                    // Right outside an open left/right -Z breach: step into the nearby clear -Z center bay or side wall!
                    target_wall = (std::fabs(sx) > g_dims.half_w - 50.0f) ? ((sx < 0.0f) ? 3 : 1) : 2;
                } else {
                    target_wall = 2; // -Z wall walkway is open (78u on stock NM, 153u on WWE '13)
                }
            } else {
                target_wall = (sx >= 0.0f) ? 1 : 3;
            }

            if (target_wall == 1 || target_wall == 3) {
                const float sign_x = (target_wall == 1) ? 1.0f : -1.0f;
                const float clear_abs_x = std::min(g_dims.out_w + 38.0f, g_dims.outer_max_x - 24.0f);
                const float clear_x = sign_x * clear_abs_x;
                const float climb_x = sign_x * (g_dims.out_w + 20.0f);
                const float cz = std::clamp(sz, -g_dims.half_d + 65.0f, g_dims.half_d_pos - 65.0f);
                if (sz < -(g_dims.out_d - 10.0f) && (sign_x * sx) < (g_dims.out_w + 18.0f)) {
                    if (sz > -(g_dims.out_d + 24.0f)) {
                        steer_around_tables_to(sx, nz_walk_z);
                    } else {
                        steer_around_tables_to(clear_x, nz_walk_z);
                    }
                } else if (sz > (g_dims.out_d_pos - 10.0f) && (sign_x * sx) < (g_dims.out_w + 18.0f)) {
                    if (sz < g_dims.out_d_pos + 28.0f) steer_toward(sx, g_dims.out_d_pos + 44.0f);
                    else                               steer_toward(clear_x, std::max(sz, g_dims.out_d_pos + 40.0f));
                } else if (sz < -g_dims.half_d + 50.0f || sz > g_dims.half_d_pos - 50.0f) {
                    steer_around_tables_to(clear_x, cz);
                } else {
                    const float side_cz = ((target_wall == 1 ? g_side_open[1] : g_side_open[3]) && in_side_panel_z(sz, 28.0f))
                                              ? (g_dims.side_panel_z1 + 52.0f)
                                              : cz;
                    steer_toward(climb_x, side_cz);
                }
            } else if (target_wall == 0) {
                const float cx = (in_door_x(sx, 28.0f)) ? (g_dims.door_x1 + 52.0f) : std::clamp(sx, g_dims.door_x1 + 52.0f, g_dims.half_w - 48.0f);
                if (sz < g_dims.out_d_pos + 12.0f) {
                    const float side_x = (sx >= 0.0f) ? (g_dims.out_w + 38.0f) : -(g_dims.out_w + 38.0f);
                    steer_around_tables_to(side_x, g_dims.out_d_pos + 36.0f);
                } else {
                    steer_toward(cx, g_dims.out_d_pos + 22.0f);
                }
            } else {
                // -Z wall: pick a solid (non-breach) X inside [-breach_x0+40 .. +breach_x0-40],
                // route cleanly around any intact announce table into the 78u walkway, then press straight into -Z!
                float cx = std::clamp(sx, -(g_dims.breach_x0 - 40.0f), g_dims.breach_x0 - 40.0f);
                if (g_side_open[2] && in_breach_x(cx, 24.0f)) cx = g_dims.breach_x0 - 48.0f;
                if (g_breach_left_open && in_breach_left_x(cx, 24.0f)) cx = -(g_dims.breach_x0 - 48.0f);
                if (sz > g_dims.table_front_z + 10.0f && std::fabs(sx - cx) > 36.0f) {
                    // Already in the clear -Z walkway: slide horizontally to solid panel X before pressing north.
                    steer_toward(cx, nz_walk_z);
                } else {
                    steer_around_tables_to(cx, -(g_dims.out_d + 18.0f));
                }
            }
        } else if (!opp_outside && !opp_on_roof && any_cell_bay_open()) {
            route_outside_into_open_bay();
        }
        update_stuck_watchdog();
    } else if (st.zone == SlotZone::OnRoof) {
        // Round 9 Item 9: CPU avoids walking into open roof holes unless deliberately descending!
        const bool cpu_descending = (!opp_on_roof && st.roof_solo_ticks >= 120 && st.climb_cd == 0);
        if (cpu_descending) {
            int best_hole = -1;
            float best_d = 1e9f;
            for (int pid = 0; pid < 4; ++pid) {
                if (g_panel_hp[pid] != 0u) continue;
                float hx0 = 0.0f, hx1 = 0.0f, hz0 = 0.0f, hz1 = 0.0f;
                panel_bounds(pid, hx0, hx1, hz0, hz1);
                const float hx = 0.5f * (hx0 + hx1), hz = 0.5f * (hz0 + hz1);
                const float d = std::hypot(hx - sx, hz - sz);
                if (d < best_d) { best_d = d; best_hole = pid; }
            }
            if (best_hole >= 0) {
                float hx0 = 0.0f, hx1 = 0.0f, hz0 = 0.0f, hz1 = 0.0f;
                panel_bounds(best_hole, hx0, hx1, hz0, hz1);
                const float hx = 0.5f * (hx0 + hx1), hz = 0.5f * (hz0 + hz1);
                steer_toward(hx, hz);
            } else {
                steer_toward(roof_walk_x() - 12.0f, 110.0f);
            }
        } else {
            // If standing right against an open hole rim while chasing an opponent on the roof, steer around it!
            for (int pid = 0; pid < 4; ++pid) {
                if (g_panel_hp[pid] != 0u) continue;
                float hx0 = 0.0f, hx1 = 0.0f, hz0 = 0.0f, hz1 = 0.0f;
                panel_bounds(pid, hx0, hx1, hz0, hz1);
                if (sx > hx0 - 34.0f && sx < hx1 + 34.0f && sz > hz0 - 34.0f && sz < hz1 + 34.0f) {
                    const float hcx = 0.5f * (hx0 + hx1), hcz = 0.5f * (hz0 + hz1);
                    const float rx = (sx >= hcx) ? (hx1 + 64.0f) : (hx0 - 64.0f);
                    const float rz = (sz >= hcz) ? (hz1 + 64.0f) : (hz0 - 64.0f);
                    steer_toward(std::clamp(rx, -roof_walk_x() + 20.0f, roof_walk_x() - 20.0f),
                                 std::clamp(rz, -roof_walk_z() + 20.0f, roof_walk_z_pos() - 20.0f));
                    break;
                }
            }
        }
    }
}

bool hiac_same_plane(int slot_a, int slot_b) {
    if (!g_active_now.load(std::memory_order_acquire)) return true;
    if (slot_a < 0 || slot_a >= kMaxSlots || slot_b < 0 || slot_b >= kMaxSlots) return true;
    const SlotZone za = g_slots[slot_a].zone;
    const SlotZone zb = g_slots[slot_b].zone;
    if (za == SlotZone::FallingThroughRoof || za == SlotZone::FallingOffCell ||
        za == SlotZone::RoofThrowAlign || za == SlotZone::RoofThrowSetup || za == SlotZone::CrashingThroughWall ||
        za == SlotZone::OmgWallBreak || za == SlotZone::CrashLanding || za == SlotZone::DescendingRoofHole ||
        za == SlotZone::MountingRoof || za == SlotZone::DismountingToWall ||
        za == SlotZone::AttachingWall || za == SlotZone::DetachingWall ||
        zb == SlotZone::FallingThroughRoof || zb == SlotZone::FallingOffCell ||
        zb == SlotZone::RoofThrowAlign || zb == SlotZone::RoofThrowSetup || zb == SlotZone::CrashingThroughWall ||
        zb == SlotZone::OmgWallBreak || zb == SlotZone::CrashLanding || zb == SlotZone::DescendingRoofHole ||
        zb == SlotZone::MountingRoof || zb == SlotZone::DismountingToWall ||
        zb == SlotZone::AttachingWall || zb == SlotZone::DetachingWall) {
        return false;
    }
    const bool a_roof = (za == SlotZone::OnRoof);
    const bool b_roof = (zb == SlotZone::OnRoof);
    if (a_roof != b_roof) return false;
    const bool a_climb = (za == SlotZone::ClimbingUp || za == SlotZone::ClimbingDown);
    const bool b_climb = (zb == SlotZone::ClimbingUp || zb == SlotZone::ClimbingDown);
    if (a_climb || b_climb) {
        return a_climb && b_climb &&
               g_slots[slot_a].climb_wall == g_slots[slot_b].climb_wall &&
               std::fabs(g_slots[slot_a].lift_y - g_slots[slot_b].lift_y) < 90.0f;
    }
    // Cell Wall Isolation: InsideCell vs OutsideCell CANNOT grapple, strike, or touch through a closed steel wall!
    // Only allow combat right across any OPEN Cell breakout bay (all 4 sides).
    const bool a_in = (za == SlotZone::InsideCell);
    const bool b_in = (zb == SlotZone::InsideCell);
    if (a_in != b_in) {
        if (!slot_present(slot_a) || !slot_present(slot_b)) return false;
        const auto wa = wr(slot_a);
        const auto wb = wr(slot_b);
        const float ax = static_cast<float>(wa.x()), az = static_cast<float>(wa.z());
        const float bx = static_cast<float>(wb.x()), bz = static_cast<float>(wb.z());
        if (g_side_open[0] && in_door_x(ax, 12.0f) && in_door_x(bx, 12.0f) &&
            az > g_dims.in_d_pos - 60.0f && az < g_dims.out_d_pos + 60.0f &&
            bz > g_dims.in_d_pos - 60.0f && bz < g_dims.out_d_pos + 60.0f) {
            return true;
        }
        if (in_open_breach_x(ax, 12.0f) && in_open_breach_x(bx, 12.0f) &&
            az < -g_dims.in_d + 60.0f && az > -g_dims.out_d - 60.0f &&
            bz < -g_dims.in_d + 60.0f && bz > -g_dims.out_d - 60.0f) {
            return true;
        }
        if (g_side_open[1] && in_side_panel_z(az, 12.0f) && in_side_panel_z(bz, 12.0f) &&
            ax > g_dims.in_w - 60.0f && ax < g_dims.out_w + 60.0f &&
            bx > g_dims.in_w - 60.0f && bx < g_dims.out_w + 60.0f) {
            return true;
        }
        if (g_side_open[3] && in_side_panel_z(az, 12.0f) && in_side_panel_z(bz, 12.0f) &&
            ax < -g_dims.in_w + 60.0f && ax > -g_dims.out_w - 60.0f &&
            bx < -g_dims.in_w + 60.0f && bx > -g_dims.out_w - 60.0f) {
            return true;
        }
        return false;
    }
    return true;
}

void hiac_apply_camera() {
    if (!g_active_now.load(std::memory_order_acquire)) return;

    auto& cam = nm::state::tier1().camera_mode;

    // 0. Stock WWF No Mercy Instant Replay Camera: replay the recorded HIAC camera framing cleanly!
    if (g_in_replay) {
        const HiacReplayFrame& rf = g_replay_ring[g_replay_cur_idx];
        if (rf.valid && rf.has_cine_cam) {
            for (int k = 0; k < 3; ++k) {
                cam.final_cam[k]     = rf.cam_eye[k];
                cam.final_cam[k + 3] = rf.cam_at[k];
            }
            nm::ref<f32>(nm::addr::camera_shot_height_offset) = 0.0f;
        }
        return;
    }

    auto safe_clamp = [](float v, float lo, float hi) -> float {
        return (lo <= hi) ? std::clamp(v, lo, hi) : (0.5f * (lo + hi));
    };

    // Pre-scan ONLY active participating match competitors (NEVER managers/valets and NEVER run-in /
    // interference wrestlers — focusing a run-in switches only wrestler target_slot, never the camera,
    // and rooftop fights frame only participating competitors such as Triple Threat / Fatal 4-Way!).
    // CRITICAL: Track TRUE HIAC elevation (`hiac_elev_y` = 0 for normal InsideCell/OutsideCell, never counting
    // ring mat w.y() = 90 or turnbuckles!) separately from ground `wy` so normal ring matches & Hard Cam
    // NEVER accidentally engage the elevated HIAC camera!
    struct CamActor {
        int slot;
        float x, foot_y, head_y, z;
    };
    CamActor actors[kMaxSlots];
    int actor_n = 0;

    const u16 mf_cam = nm::match_frames();
    float min_x = 1e9f, max_x = -1e9f, min_foot_y = 1e9f, max_head_y = -1e9f, min_z = 1e9f, max_z = -1e9f;
    float min_y = 1e9f, max_y = -1e9f;
    int count = 0;
    float hiac_elev_y = 0.0f;
    bool all_inside = true;
    bool any_ground_slot = false;
    bool any_roof_slot = false;

    for (int s = 0; s < kMaxSlots; ++s) {
        if (!slot_present(s)) continue;
        const auto w = wr(s);
        if (is_manager_slot(w)) continue;
        if (detect_runin_slot(s, w, mf_cam)) continue;

        const SlotZone sz = g_slots[s].zone;
        float wx = static_cast<float>(w.x());
        float wy = static_cast<float>(w.y()) + g_slots[s].lift_y;
        float wz = static_cast<float>(w.z());
        float b1x = 0.0f, b1y = 0.0f, b1z = 0.0f;
        const bool has_b1 = read_bone1_world_pos(s, b1x, b1y, b1z);
        const bool is_baked_or_trans =
            (sz == SlotZone::RoofThrowSetup || sz == SlotZone::FallingThroughRoof ||
             sz == SlotZone::DescendingRoofHole || sz == SlotZone::FallingOffCell ||
             sz == SlotZone::CrashLanding || sz == SlotZone::OmgWallBreak ||
             sz == SlotZone::CrashingThroughWall || sz == SlotZone::DetachingWall ||
             sz == SlotZone::MountingRoof || sz == SlotZone::DismountingToWall);
        if (has_b1 && is_baked_or_trans) {
            wx = b1x;
            wy = std::max(0.0f, b1y - 40.0f);
            wz = b1z;
        }
        const bool is_prone = has_b1 && (b1y < wy + 46.0f) &&
                              (is_grounded_ringside_state(static_cast<s32>(w.state())) || static_cast<s32>(w.state()) == 0x63);
        const float foot_y = has_b1 ? std::max(0.0f, std::min(wy, b1y - (is_prone ? 18.0f : 88.0f))) : std::max(0.0f, wy);
        const float head_y = is_prone ? std::max(wy + 38.0f, b1y + 30.0f)
                                      : (has_b1 ? std::max(wy + 180.0f, b1y + 102.0f) : (wy + 180.0f));

        // True HIAC vertical elevation above normal ground/ring play (0 for InsideCell/OutsideCell!).
        float slot_elev = 0.0f;
        if (sz == SlotZone::OnRoof || sz == SlotZone::RoofThrowAlign) {
            slot_elev = g_dims.roof_y;
        } else if (sz == SlotZone::AttachingWall || sz == SlotZone::ClimbingUp || sz == SlotZone::ClimbingDown) {
            slot_elev = g_slots[s].lift_y;
        } else if (sz == SlotZone::DetachingWall || sz == SlotZone::MountingRoof || sz == SlotZone::DismountingToWall ||
                   sz == SlotZone::RoofThrowSetup || sz == SlotZone::DescendingRoofHole ||
                   sz == SlotZone::FallingThroughRoof || sz == SlotZone::FallingOffCell) {
            slot_elev = has_b1 ? std::max(0.0f, b1y - 45.0f) : g_slots[s].lift_y;
        }
        if (slot_elev > hiac_elev_y) hiac_elev_y = slot_elev;

        if (sz != SlotZone::InsideCell) all_inside = false;
        if (sz == SlotZone::InsideCell || sz == SlotZone::OutsideCell || sz == SlotZone::CrashLanding || slot_elev < 140.0f) {
            any_ground_slot = true;
        }
        if (slot_elev >= 140.0f) {
            any_roof_slot = true;
        }
        min_x = std::min(min_x, wx); max_x = std::max(max_x, wx);
        min_y = std::min(min_y, wy); max_y = std::max(max_y, wy);
        min_foot_y = std::min(min_foot_y, foot_y);
        max_head_y = std::max(max_head_y, head_y);
        min_z = std::min(min_z, wz); max_z = std::max(max_z, wz);
        actors[actor_n++] = { s, wx, foot_y, head_y, wz };
        count++;
    }

    // Opt-in NDC framing auditor under WCW_HIAC_TRACE=1: logs any active competitor clipped outside frame!
    auto audit_cam_framing = [&](const char* phase_tag) {
        if (!hiac_trace_enabled() || actor_n <= 0) return;
        const float ex = cam.final_cam[0], ey = cam.final_cam[1], ez = cam.final_cam[2];
        const float ax = cam.final_cam[3], ay = cam.final_cam[4], az = cam.final_cam[5];
        float fx = ax - ex, fy = ay - ey, fz = az - ez;
        const float fl = std::sqrt(fx * fx + fy * fy + fz * fz);
        if (fl < 1e-3f) return;
        fx /= fl; fy /= fl; fz /= fl;
        // right = normalize(cross(fwd, (0,1,0))) = (-fz, 0, fx)
        float rx = -fz, ry = 0.0f, rz = fx;
        const float rl = std::hypot(rx, rz);
        if (rl < 1e-4f) { rx = 1.0f; rz = 0.0f; } else { rx /= rl; rz /= rl; }
        // up = cross(right, fwd)
        const float ux = ry * fz - rz * fy;
        const float uy = rz * fx - rx * fz;
        const float uz = rx * fy - ry * fx;
        constexpr float kTanHalfV = 0.2962135f; // tan(33 deg / 2)
        constexpr float kAsp169   = 1.7777778f;
        const u16 mf_now = nm::match_frames();
        for (int i = 0; i < actor_n; ++i) {
            const float gx = -actors[i].x;
            const float gz =  actors[i].z;
            const float ys[2] = { actors[i].foot_y + 18.0f, actors[i].head_y - 12.0f };
            for (int k = 0; k < 2; ++k) {
                const float dx = gx - ex, dy = ys[k] - ey, dz = gz - ez;
                const float depth = dx * fx + dy * fy + dz * fz;
                const float nx169 = (depth > 10.0f) ? ((dx * rx + dy * ry + dz * rz) / (depth * kTanHalfV * kAsp169)) : 9.9f;
                const float ny    = (depth > 10.0f) ? ((dx * ux + dy * uy + dz * uz) / (depth * kTanHalfV)) : 9.9f;
                if (depth < 80.0f || std::fabs(nx169) > 0.94f || ny < -0.92f || ny > 0.92f) {
                    std::fprintf(stderr, "[hiac-cam-oof] mf=%u tag=%s slot=%d(%s) pt=%s depth=%.0f nx=%.2f ny=%.2f eye=(%.0f,%.0f,%.0f) at=(%.0f,%.0f,%.0f)\n",
                                 unsigned(mf_now), phase_tag, actors[i].slot, zone_name(g_slots[actors[i].slot].zone),
                                 k == 0 ? "foot" : "head", depth, nx169, ny, ex, ey, ez, ax, ay, az);
                    break;
                }
            }
        }
    };

    // 1. Round 8 Item #7: WWE '13-style Barricade-Safe 2-Shot Impact Cameras
    //    Gated on native Options toggle `HIAC SPECIAL CAMS` (`g_special_cams`): when OFF, ALL special
    //    HIAC cinematic camera overrides are cleanly bypassed and gameplay stays on straight-on stock framing!
    if (g_special_cams.load(std::memory_order_acquire) && g_cine_frames > 0 &&
        g_cine_slot >= 0 && g_cine_slot < kMaxSlots && slot_present(g_cine_slot)) {
        const auto vw = wr(g_cine_slot);
        SlotTrack& vst = g_slots[g_cine_slot];
        float vx = static_cast<float>(vw.x());
        float vy = static_cast<float>(vw.y()) + vst.lift_y;
        float vz = static_cast<float>(vw.z());

        float b1x = 0.0f, b1y = 0.0f, b1z = 0.0f;
        if (read_bone1_world_pos(g_cine_slot, b1x, b1y, b1z)) {
            vx = b1x;
            vy = std::max(18.0f, b1y);
            vz = b1z;
        } else if (vst.zone == SlotZone::RoofThrowSetup) {
            const float u = std::clamp(static_cast<float>(vst.trans_frames - 56) / 36.0f, 0.0f, 1.0f);
            const float ug = 0.15f * u + 0.85f * u * u;
            vx = vst.trans_x0 + (vst.trans_x1 - vst.trans_x0) * u;
            vz = vst.trans_z0 + (vst.trans_z1 - vst.trans_z0) * u;
            vy = g_dims.roof_y + (22.0f - g_dims.roof_y) * ug;
        } else if (vst.zone == SlotZone::FallingThroughRoof && !vst.dive_fall && vst.roof_anim_variant >= 2) {
            const int f0 = (vst.roof_anim_variant == 4) ? 4 : 0;
            const int fh = (vst.roof_anim_variant == 4) ? 28 : 24;
            const float u = std::clamp(static_cast<float>(vst.trans_frames - f0) / float(fh - f0), 0.0f, 1.0f);
            const float ug = 0.15f * u + 0.85f * u * u;
            vx = vst.trans_x0 + (vst.trans_x1 - vst.trans_x0) * u;
            vz = vst.trans_z0 + (vst.trans_z1 - vst.trans_z0) * u;
            vy = g_dims.roof_y + ((kRingMatY + 18.0f) - g_dims.roof_y) * ug;
        } else if (vst.zone == SlotZone::OutsideCell || vst.zone == SlotZone::InsideCell || vst.zone == SlotZone::CrashLanding) {
            vy = (vst.zone == SlotZone::InsideCell && (vw.area_bits() & 1u) != 0u) ? (kRingMatY + 18.0f) : 22.0f;
        }

        // Helper: live midpoint of cine victim + cine attacker (keeps BOTH participants framed in Shot A / pre-burst!).
        float mid_vx = vx, mid_vy = vy, mid_vz = vz;
        if (g_cine_attacker >= 0 && g_cine_attacker < kMaxSlots && g_cine_attacker != g_cine_slot && slot_present(g_cine_attacker)) {
            const auto aw = wr(g_cine_attacker);
            float ax_p = static_cast<float>(aw.x()), ay_p = static_cast<float>(aw.y()) + g_slots[g_cine_attacker].lift_y, az_p = static_cast<float>(aw.z());
            float ab1x = 0.0f, ab1y = 0.0f, ab1z = 0.0f;
            if (read_bone1_world_pos(g_cine_attacker, ab1x, ab1y, ab1z)) { ax_p = ab1x; ay_p = std::max(18.0f, ab1y); az_p = ab1z; }
            mid_vx = 0.5f * (vx + ax_p);
            mid_vy = 0.5f * (vy + ay_p);
            mid_vz = 0.5f * (vz + az_p);
        }

        float c_at[3]  = { -vx, std::max(38.0f, vy + 28.0f), vz };
        float c_eye[3] = { -vx * 0.45f, vy + 180.0f, vz - 640.0f };
        float alpha = 0.24f;
        if (g_cine_kind == 1) {
            // Roof-break plunge into ring: live anim_frame cut so speed_boost never desyncs!
            const int v_af = static_cast<int>(static_cast<u16>(vw.anim_frame()));
            const bool shot_b = (vst.zone != SlotZone::FallingThroughRoof) ||
                                (vst.dive_fall ? (vst.fall_frames >= 10) : (v_af >= 10));
            if (shot_b && vst.zone == SlotZone::FallingThroughRoof && !(vst.throw_fx_flags & 4u)) {
                vst.throw_fx_flags |= 4u;
                g_cam_blended = false;
            }
            const float side = (mid_vx >= 0.0f) ? -1.0f : 1.0f;
            if (!shot_b) {
                const float ex_g = mid_vx + side * 270.0f;
                const float ez_g = mid_vz - 370.0f;
                c_eye[0] = -ex_g;
                c_eye[1] = g_dims.roof_y + 125.0f;
                c_eye[2] = ez_g;
                c_at[0]  = -mid_vx;
                c_at[1]  = std::max(kRingMatY + 30.0f, mid_vy + 18.0f);
                c_at[2]  = mid_vz;
            } else {
                const float fx_b = (vst.roof_anim_variant == 3 || vst.roof_anim_variant == 4) ? mid_vx : vx;
                const float fz_b = (vst.roof_anim_variant == 3 || vst.roof_anim_variant == 4) ? mid_vz : vz;
                const float ex_g = safe_clamp(fx_b + side * 245.0f, -(g_dims.in_w - 28.0f), g_dims.in_w - 28.0f);
                const float ez_g = safe_clamp(fz_b - 325.0f, -(g_dims.in_d - 28.0f), g_dims.in_d_pos - 28.0f);
                c_eye[0] = -ex_g;
                c_eye[1] = 230.0f;
                c_eye[2] = ez_g;
                c_at[0]  = -fx_b;
                c_at[1]  = safe_clamp(vy + 22.0f, kRingMatY + 18.0f, g_dims.roof_y - 30.0f);
                c_at[2]  = fz_b;
            }
        } else if (g_cine_kind == 2) {
            // Throw Off Cell #6 / Announce Table crash: Shot A is 550u+ in the air so NEVER clamp it to
            // ground barricades (which crushed camera distance on Stock NM!). Frame BOTH attacker & victim!
            const float ox = vst.throw_dx;
            const float oz = vst.throw_dz;
            const float lat_x = -oz;
            const float lat_z =  ox;
            const int v_af = static_cast<int>(static_cast<u16>(vw.anim_frame()));
            const bool shot_b = (vst.zone != SlotZone::RoofThrowAlign && vst.zone != SlotZone::RoofThrowSetup) ||
                                (vst.zone == SlotZone::RoofThrowSetup && v_af >= 80);
            if (vst.zone == SlotZone::RoofThrowSetup && shot_b && !(vst.throw_fx_flags & 4u)) {
                vst.throw_fx_flags |= 4u;
                g_cam_blended = false;
            }
            if (!shot_b) {
                const float ex_g = mid_vx + ox * 310.0f + lat_x * 260.0f;
                const float ez_g = mid_vz + oz * 310.0f + lat_z * 260.0f;
                c_eye[0] = -ex_g;
                c_eye[1] = g_dims.roof_y + 96.0f;
                c_eye[2] = ez_g;
                c_at[0]  = -mid_vx;
                c_at[1]  = std::max(140.0f, mid_vy + 22.0f);
                c_at[2]  = mid_vz;
            } else {
                const float side = (vst.trans_x1 >= 0.0f) ? -1.0f : 1.0f;
                float ex_g = vst.trans_x1 + ox * 140.0f + lat_x * (side * 235.0f);
                float ez_g = vst.trans_z1 + oz * 140.0f + lat_z * (side * 235.0f);
                if (oz < -0.5f) {
                    ez_g = safe_clamp(vst.trans_z1 - 150.0f, g_dims.outer_min_z + 18.0f, -out_min_z() - 48.0f);
                    ex_g = safe_clamp(vst.trans_x1 + side * 225.0f, -(g_dims.outer_max_x - 28.0f), g_dims.outer_max_x - 28.0f);
                } else if (oz > 0.5f) {
                    ez_g = safe_clamp(vst.trans_z1 + 155.0f, out_min_z_pos() + 48.0f, outer_z_max_at(vst.trans_x1) - 18.0f);
                    ex_g = safe_clamp(vst.trans_x1 + side * 225.0f, -(g_dims.outer_max_x - 28.0f), g_dims.outer_max_x - 28.0f);
                } else if (ox > 0.5f) {
                    ex_g = safe_clamp(vst.trans_x1 + 20.0f, out_min_x() + 18.0f, g_dims.outer_max_x - 24.0f);
                    ez_g = safe_clamp(vst.trans_z1 - 295.0f, g_dims.outer_min_z + 24.0f, g_dims.outer_max_z - 24.0f);
                } else {
                    ex_g = safe_clamp(vst.trans_x1 - 20.0f, -(g_dims.outer_max_x - 24.0f), -(out_min_x() + 18.0f));
                    ez_g = safe_clamp(vst.trans_z1 - 295.0f, g_dims.outer_min_z + 24.0f, g_dims.outer_max_z - 24.0f);
                }
                c_eye[0] = -ex_g;
                c_eye[1] = 224.0f;
                c_eye[2] = ez_g;
                c_at[0]  = -vx;
                c_at[1]  = (vst.zone == SlotZone::RoofThrowSetup && v_af < 94)
                    ? safe_clamp(vy + 16.0f, 36.0f, 410.0f)
                    : safe_clamp(vy + 22.0f, 36.0f, 220.0f);
                c_at[2]  = vz;
                if (vst.zone == SlotZone::RoofThrowSetup && v_af <= 96) {
                    alpha = 0.42f;
                }
            }
        } else if (g_cine_kind == 3) {
            // Crash through Cell Wall / Door / OMG #4 (supports +Z door=0, -Z right=2, -Z left=4):
            // Drive cut strictly by live anim_frame (>= 48) and give -Z right/left exterior shots full
            // ~320u clear camera distance elevated over the announce tables so BOTH wrestlers stay 100% framed!
            const int side = vst.crash_side;
            const int v_af = static_cast<int>(static_cast<u16>(vw.anim_frame()));
            const bool pre_burst = (vst.zone == SlotZone::OmgWallBreak && v_af < 48);
            if (!pre_burst && vst.zone == SlotZone::OmgWallBreak && !(vst.throw_fx_flags & 4u)) {
                vst.throw_fx_flags |= 4u;
                g_cam_blended = false;
            }
            float ox = 0.0f, oz = -1.0f;
            if (side == 0)      { ox =  0.0f; oz =  1.0f; }
            else if (side == 1) { ox =  1.0f; oz =  0.0f; }
            else if (side == 2 || side == 4) { ox = 0.0f; oz = -1.0f; }
            else                { ox = -1.0f; oz =  0.0f; }
            const float lat_x = -oz, lat_z = ox;
            float ex_g = 0.0f, ez_g = 0.0f;
            if (pre_burst) {
                if (side == 2 || side == 4) {
                    // Place camera cleanly inside the front -Z alley strictly in front of the z=-230 ring posts
                    // so corner posts & turnbuckles NEVER obstruct the windup!
                    const float alley_in_x = (side == 2) ? -225.0f : 225.0f;
                    ex_g = safe_clamp(mid_vx + alley_in_x, -(g_dims.in_w - 28.0f), g_dims.in_w - 28.0f);
                    ez_g = -(g_dims.in_d - 115.0f);
                    c_eye[1] = 175.0f;
                } else {
                    const float lat_s_in = (side == 1) ? -1.0f : 1.0f;
                    ex_g = safe_clamp(mid_vx - ox * 200.0f + lat_x * (lat_s_in * 230.0f), -(g_dims.in_w - 28.0f), g_dims.in_w - 28.0f);
                    ez_g = safe_clamp(mid_vz - oz * 200.0f + lat_z * (lat_s_in * 230.0f), -(g_dims.in_d - 28.0f), g_dims.in_d_pos - 28.0f);
                    c_eye[1] = 188.0f;
                }
                c_at[0]  = -mid_vx;
                c_at[1]  = safe_clamp(mid_vy + 18.0f, 52.0f, 150.0f);
                c_at[2]  = mid_vz;
            } else {
                if (side == 2 || side == 4) {
                    // Place camera cleanly on the open interior-X side (over tables at Y=255 -> zero occlusion, generous headroom!)
                    const float inward_x = (side == 2) ? -345.0f : 345.0f;
                    ex_g = safe_clamp(mid_vx + inward_x, -(g_dims.outer_max_x - 28.0f), g_dims.outer_max_x - 28.0f);
                    ez_g = safe_clamp(vst.trans_z1 - 175.0f, g_dims.outer_min_z + 18.0f, -(out_min_z() + 44.0f));
                    c_eye[1] = 255.0f;
                } else {
                    const float lat_s_out = (side == 1) ? -1.0f : 1.0f;
                    ex_g = mid_vx + ox * 155.0f + lat_x * (lat_s_out * 275.0f);
                    ez_g = mid_vz + oz * 155.0f + lat_z * (lat_s_out * 275.0f);
                    clamp_cam_inside_barricades(ex_g, ez_g);
                    if (side == 1)      ex_g = std::max(ex_g, out_min_x() + 20.0f);
                    else if (side == 3) ex_g = std::min(ex_g, -(out_min_x() + 20.0f));
                    else if (side == 0) ez_g = std::max(ez_g, out_min_z_pos() + 42.0f);
                    c_eye[1] = 205.0f;
                }
                c_at[0]  = -mid_vx;
                c_at[1]  = safe_clamp(mid_vy + 30.0f, 78.0f, 150.0f);
                c_at[2]  = mid_vz;
            }
            c_eye[0] = -ex_g;
            c_eye[2] = ez_g;
        } else if (g_cine_kind == 4) {
            // WWE '13 Reference Roof-Dive Camera:
            //   Shot A (Takeoff + Upper Descent) -> Clean Mid-Descent Cut -> Shot B (Lower Descent + Contact + Recovery)
            SlotTrack& vst_mut = g_slots[g_cine_slot];
            const float ox = vst.throw_dx;
            const float oz = vst.throw_dz;
            const float lat_x = -oz;
            const float lat_z =  ox;
            const bool in_shot_b = (vst.zone != SlotZone::FallingOffCell) || (vst.fall_frames >= vst.dive_cut_frame);
            if (in_shot_b && !vst_mut.dive_did_cut) {
                vst_mut.dive_did_cut = true;
                g_cam_blended = false;
            }

            if (!in_shot_b) {
                const float side = (vst.trans_x1 >= 0.0f) ? -1.0f : 1.0f;
                const float ex_g = safe_clamp(vx + ox * 305.0f + lat_x * (side * 245.0f),
                                              -(g_dims.outer_max_x + 120.0f), g_dims.outer_max_x + 120.0f);
                const float ez_g = safe_clamp(vz + oz * 305.0f + lat_z * (side * 245.0f),
                                              g_dims.outer_min_z - 110.0f, g_dims.outer_max_z + 110.0f);
                c_eye[0] = -ex_g;
                c_eye[1] = g_dims.roof_y + 92.0f;
                c_eye[2] = ez_g;
                c_at[0]  = -vx;
                c_at[1]  = std::max(140.0f, vy + 24.0f);
                c_at[2]  = vz;
            } else {
                float mid_x = vst.trans_x1;
                float mid_z = vst.trans_z1;
                if (vst.dive_target_slot >= 0 && vst.dive_target_slot < kMaxSlots && slot_present(vst.dive_target_slot)) {
                    const auto tw = wr(vst.dive_target_slot);
                    float tbx = static_cast<float>(tw.x()), tby = 0.0f, tbz = static_cast<float>(tw.z());
                    (void)read_bone1_world_pos(vst.dive_target_slot, tbx, tby, tbz);
                    mid_x = 0.5f * (vst.trans_x1 + tbx);
                    mid_z = 0.5f * (vst.trans_z1 + tbz);
                }
                const float side = (mid_x >= 0.0f) ? -1.0f : 1.0f;
                float ex_g = 0.0f, ez_g = 0.0f;
                float eye_y = 225.0f;
                if (oz < -0.5f) {
                    ez_g = safe_clamp(mid_z - 155.0f, g_dims.outer_min_z + 16.0f, -out_min_z() - 56.0f);
                    ex_g = safe_clamp(mid_x + side * 235.0f, -(g_dims.outer_max_x - 28.0f), g_dims.outer_max_x - 28.0f);
                    eye_y = 236.0f;
                } else if (oz > 0.5f) {
                    ez_g = safe_clamp(mid_z + 155.0f, out_min_z_pos() + 56.0f, outer_z_max_at(mid_x) - 16.0f);
                    ex_g = safe_clamp(mid_x + side * 235.0f, -(g_dims.outer_max_x - 28.0f), g_dims.outer_max_x - 28.0f);
                    eye_y = 220.0f;
                } else if (ox > 0.5f) {
                    ex_g = safe_clamp(mid_x + 22.0f, out_min_x() + 18.0f, g_dims.outer_max_x - 26.0f);
                    ez_g = safe_clamp(mid_z - 310.0f, g_dims.outer_min_z + 24.0f, g_dims.outer_max_z - 24.0f);
                    eye_y = 220.0f;
                } else {
                    ex_g = safe_clamp(mid_x - 22.0f, -(g_dims.outer_max_x - 26.0f), -(out_min_x() + 18.0f));
                    ez_g = safe_clamp(mid_z - 310.0f, g_dims.outer_min_z + 24.0f, g_dims.outer_max_z - 24.0f);
                    eye_y = 220.0f;
                }
                // Raise focus ceiling to 290u while diver is still descending so diver is visible on frame 1 of Shot B!
                const float impact_focus_y = (vst.zone == SlotZone::FallingOffCell)
                    ? safe_clamp(vy * 0.50f + 48.0f, 54.0f, 290.0f)
                    : 54.0f;
                c_eye[0] = -ex_g;
                c_eye[1] = eye_y;
                c_eye[2] = ez_g;
                c_at[0]  = -mid_x;
                c_at[1]  = impact_focus_y;
                c_at[2]  = mid_z;
            }
        }
        const bool to_elevated_cam = (count > 0 && hiac_elev_y > 20.0f);
        const float blend_out = (!to_elevated_cam && g_cine_frames < 18)
            ? (static_cast<float>(g_cine_frames) / 18.0f)
            : 1.0f;
        if (!g_cam_blended) {
            g_cam_blended = true;
            for (int k = 0; k < 3; ++k) { g_cam_eye[k] = c_eye[k]; g_cam_at[k] = c_at[k]; }
        } else {
            for (int k = 0; k < 3; ++k) {
                g_cam_eye[k] += (c_eye[k] - g_cam_eye[k]) * alpha;
                g_cam_at[k]  += (c_at[k]  - g_cam_at[k])  * alpha;
            }
        }
        if (to_elevated_cam) {
            g_cam_w = 1.0f;
        }
        for (int k = 0; k < 3; ++k) {
            cam.final_cam[k]     = cam.final_cam[k]     + (g_cam_eye[k] - cam.final_cam[k])     * blend_out;
            cam.final_cam[k + 3] = cam.final_cam[k + 3] + (g_cam_at[k]  - cam.final_cam[k + 3]) * blend_out;
        }
        nm::ref<f32>(nm::addr::camera_shot_height_offset) = 0.0f;
        audit_cam_framing("cine");
        return;
    }

    if (count == 0) return;

    // 2. Ground / Inside-Cell camera (hiac_elev_y <= 20.0f):
    //    Leave stock WWF No Mercy in-ring camera 100% untouched (no jerky frustum pull-back!) except for
    //    the gentle ceiling-clip clamp inside the Cell, basic exterior side-wall clamp, and smooth blend-out
    //    when returning down from the roof.
    if (hiac_elev_y <= 20.0f) {
        const float max_inside_cam_y = g_dims.roof_y - 50.0f;
        if (all_inside && cam.final_cam[1] > max_inside_cam_y) {
            cam.final_cam[1] = max_inside_cam_y;
        } else if (!all_inside && !native::hard_cam_enabled()) {
            float eye_gx = -cam.final_cam[0];
            float eye_gz = cam.final_cam[2];
            const float max_cam_x = g_dims.outer_max_x - 24.0f;
            if (min_x > g_dims.half_w + 10.0f) {
                const float lo_x = std::min(out_min_x() + 18.0f, max_cam_x);
                if (eye_gx < lo_x || eye_gx > max_cam_x) {
                    eye_gx = safe_clamp(eye_gx, lo_x, max_cam_x);
                    cam.final_cam[0] = -eye_gx;
                    if (cam.final_cam[1] < 165.0f) cam.final_cam[1] = 165.0f;
                }
                if (eye_gz > g_dims.outer_max_z - 24.0f || eye_gz < g_dims.outer_min_z + 24.0f) {
                    cam.final_cam[2] = safe_clamp(eye_gz, g_dims.outer_min_z + 24.0f, g_dims.outer_max_z - 24.0f);
                }
            } else if (max_x < -g_dims.half_w - 10.0f) {
                const float hi_x = -std::min(out_min_x() + 18.0f, max_cam_x);
                if (eye_gx > hi_x || eye_gx < -max_cam_x) {
                    eye_gx = safe_clamp(eye_gx, -max_cam_x, hi_x);
                    cam.final_cam[0] = -eye_gx;
                    if (cam.final_cam[1] < 165.0f) cam.final_cam[1] = 165.0f;
                }
                if (eye_gz > g_dims.outer_max_z - 24.0f || eye_gz < g_dims.outer_min_z + 24.0f) {
                    cam.final_cam[2] = safe_clamp(eye_gz, g_dims.outer_min_z + 24.0f, g_dims.outer_max_z - 24.0f);
                }
            }
        }
        if (g_cam_w > 0.01f) {
            g_cam_w *= 0.85f;
            for (int k = 0; k < 3; ++k) {
                cam.final_cam[k]     += (g_cam_eye[k] - cam.final_cam[k])     * g_cam_w;
                cam.final_cam[k + 3] += (g_cam_at[k]  - cam.final_cam[k + 3]) * g_cam_w;
            }
        } else {
            g_cam_w = 0.0f;
            g_cam_blended = false;
        }
        audit_cam_framing(all_inside ? "inside" : "ground_split");
        return;
    }

    // 3. Tight Continuous Elevated / Roof / Split-Elevation Per-Actor Frustum Camera:
    //    Projects each ACTUAL participating competitor's tight capsule (no phantom 8-corner AABB corners!)
    //    so roof-vs-ringside framing stays zoomed in comfortably while keeping every participating
    //    wrestler clearly inside the shot (never run-ins, valets, or managers).
    const float target_w = std::clamp((hiac_elev_y - 20.0f) / 140.0f, 0.0f, 1.0f);
    const float w_rate = (target_w > g_cam_w) ? 0.24f : 0.12f;
    g_cam_w += (target_w - g_cam_w) * w_rate;

    const bool split_elev = (any_ground_slot && any_roof_slot) || ((max_y - min_y) > 200.0f);
    const float cx = 0.5f * (min_x + max_x);
    const float cy = 0.5f * (min_foot_y + max_head_y);
    const float cz = 0.5f * (min_z + max_z);

    // Pure straight-on stock broadcast pitch (~17 deg downward, zero diagonal yaw — respects Hard Cam too!).
    constexpr float kSinP = 0.2923717f; // sin(17 deg)
    constexpr float kCosP = 0.9563048f; // cos(17 deg)
    constexpr float kTanHalfFovY = 0.2962135f; // tan(33 deg / 2)
    constexpr float kAspect      = 1.52f;      // clean tighter horizontal framing (zero excessive upper-deck zoom-out!)
    constexpr float kFillV       = 0.90f;
    constexpr float kFillH       = 0.90f;
    constexpr float kActorRad    = 42.0f;

    float req_dist = split_elev ? 760.0f : 620.0f;
    for (int i = 0; i < actor_n; ++i) {
        const float y_lo = std::max(0.0f, actors[i].foot_y - ((split_elev && actors[i].z < -420.0f) ? 40.0f : 20.0f));
        const float y_hi = actors[i].head_y + 20.0f;
        const float ax_s[2] = { actors[i].x - kActorRad, actors[i].x + kActorRad };
        const float ay_s[2] = { y_lo, y_hi };
        const float az_s[2] = { actors[i].z - kActorRad, actors[i].z + kActorRad };
        for (int ix = 0; ix < 2; ++ix)
            for (int iy = 0; iy < 2; ++iy)
                for (int iz = 0; iz < 2; ++iz) {
                    const float px = ax_s[ix] - cx;
                    const float py = ay_s[iy] - cy;
                    const float pz = az_s[iz] - cz;
                    const float pr = std::fabs(px);
                    const float pu = std::fabs(py * kCosP + pz * kSinP);
                    const float pf = -py * kSinP + pz * kCosP;
                    const float dv = pu / (kTanHalfFovY * kFillV) - pf;
                    const float dh = pr / (kTanHalfFovY * kAspect * kFillH) - pf;
                    req_dist = std::max({ req_dist, dv, dh });
                }
    }
    const float dist = safe_clamp(req_dist, split_elev ? 760.0f : 620.0f, 3200.0f);
    const float want_at[3]  = { -cx, cy, cz };
    const float want_eye[3] = { -cx, std::max(240.0f, cy + kSinP * dist), cz - kCosP * dist };

    if (!g_cam_blended) {
        g_cam_blended = true;
        for (int k = 0; k < 3; ++k) {
            g_cam_eye[k] = want_eye[k];
            g_cam_at[k]  = want_at[k];
        }
    } else {
        const float cur_dist = std::sqrt((g_cam_eye[0] - g_cam_at[0]) * (g_cam_eye[0] - g_cam_at[0]) +
                                         (g_cam_eye[1] - g_cam_at[1]) * (g_cam_eye[1] - g_cam_at[1]) +
                                         (g_cam_eye[2] - g_cam_at[2]) * (g_cam_eye[2] - g_cam_at[2]));
        const float s_rate = (dist > cur_dist + 20.0f) ? 0.26f : 0.12f;
        for (int k = 0; k < 3; ++k) {
            g_cam_eye[k] += (want_eye[k] - g_cam_eye[k]) * s_rate;
            g_cam_at[k]  += (want_at[k]  - g_cam_at[k])  * s_rate;
        }
    }

    for (int k = 0; k < 3; ++k) {
        cam.final_cam[k]     = cam.final_cam[k]     + (g_cam_eye[k] - cam.final_cam[k])     * g_cam_w;
        cam.final_cam[k + 3] = cam.final_cam[k + 3] + (g_cam_at[k]  - cam.final_cam[k + 3]) * g_cam_w;
    }
    nm::ref<f32>(nm::addr::camera_shot_height_offset) = 0.0f;
    audit_cam_framing(split_elev ? "split_elev" : "elev");
}

bool hiac_get_render_snapshot(HiacRenderSnapshot* out) {
    if (!out) return false;
    std::lock_guard<std::mutex> lk(g_snap_mtx);
    *out = g_snap;
    return out->active;
}

bool hiac_direct_boot_prepare() {
    const auto& qacli = native::qa_cli();
    if (qacli.hiac_qa.empty()) return false;

    // One-time engine bootstrap normally done by lkd_start_front_end() before entering a match.
    // Runs with zero title screens, zero menus, and zero simulated inputs.
    static bool s_boot_inited = false;
    if (!s_boot_inited) {
        s_boot_inited = true;
        native::qcs_load_animation_file_headers();
        native::util_clear_graphics_task();
        native::misc_wait_for_graphics_thread_80003094();
        native::ama_start_graphics();
        native::ctrl_set_active_controllers(0xF);
        native::gta_set_up_roster();
        native::ssd_load_move_tables();
        native::tfs_init_sprite_cache();
        native::hfs_load_fonts(1);
        native::qcs_open_save_image();
        native::tfs_rebuild_roster_from_save();
        native::roster_pages_from_save_native();
        native::gea_load_titles_from_save();
        native::sh_load_flag_bits_from_save();
        native::misc_load_money_from_save();
        native::brc_allocate_text_requests();
        native::eng_apply_volume_setting(0x7F);
        native::logic_load_settings();
    }

    // Disarm any unrelated match modes and arm Hell in a Cell (stock RAW IS WAR unless --arena= is given).
    native::survivor_arm_direct(0);
    native::lumberjack_arm_direct(0);
    native::hiac_set_armed(true);

    int32_t arena_choice = 0;
    u8 arena_venue = 0u;
    if (!qacli.arena.empty()) {
        const int32_t found = ::arcade_choice_find_native(qacli.arena.c_str());
        if (found >= 0) {
            arena_choice = found;
            arena_venue = static_cast<u8>(::arcade_choice_venue_native(found));
        }
    }
    native::arena_choose_direct(arena_choice);
    nm::select_arena() = arena_venue;
    nm::venue() = arena_venue;
    nm::match_venue() = arena_venue;

    nm::menu_context() = 0;
    nm::match_type() = 0x001; // Singles base (HIAC overlays on Singles)
    nm::title_on_the_line() = -1;
    nm::remembered_title() = -1;
    nm::belt_carrier_titles() = -1;
    nm::belt_carrier_titles_1() = -1;
    nm::belt_carrier_titles_2() = -1;
    nm::belt_carrier_titles_3() = -1;

    // Populate Stone Cold Steve Austin (Slot 0, P1 Human unless --cpu) vs The Rock (Slot 1, CPU).
    native::awa_clear_match_slots();
    const uint16_t id_austin = arcade_wrestlers_id_for_sid("steve_austin");
    const uint16_t id_rock   = arcade_wrestlers_id_for_sid("the_rock");
    const u32 austin = (id_austin != 0u) ? static_cast<u32>(id_austin) : 0x0002u;
    const u32 rock   = (id_rock   != 0u) ? static_cast<u32>(id_rock)   : 0x0001u;

    native::brc_put_superstar_in_match_slot(0, austin);
    native::brc_put_superstar_in_match_slot(1, rock);
    const bool spawn_runin = (qacli.hiac_qa == "runin_closed" || qacli.hiac_qa == "runin_open");
    if (spawn_runin) {
        const uint16_t id_hhh = arcade_wrestlers_id_for_sid("triple_h");
        native::brc_put_superstar_in_match_slot(2, (id_hhh != 0u) ? static_cast<u32>(id_hhh) : 0x0101u);
    } else {
        native::brc_put_superstar_in_match_slot(2, 0u);
    }
    native::brc_put_superstar_in_match_slot(3, 0u);

    const P<s32> slot_ctl(nm::addr::match_slot_controllers);
    slot_ctl[0] = qacli.cpu_all ? 0 : 1;
    slot_ctl[1] = 0;
    slot_ctl[2] = 0;
    slot_ctl[3] = 0;

    // Authentic Hell in a Cell rules (No Time Limit, No Count-Out, No DQ, Pinfall/Sub/TKO/Blood ON).
    const P<u8> rules(nm::addr::rules_page_choices);
    rules[1] = 0u;  // Time limit: None
    rules[2] = 3u;  // Count-Out: OFF
    rules[3] = 0u;  // Pinfall: ON
    rules[4] = 0u;  // Submission: ON
    rules[5] = 0u;  // TKO: ON
    rules[6] = 0u;  // Rope Break: ON
    rules[7] = 1u;  // DQ: OFF
    rules[8] = 0u;  // Blood: ON
    rules[9] = spawn_runin ? 0u : 1u;  // Interference: ON for runin QA fixtures, OFF otherwise
    rules[10] = 0u;

    // Initialize player button layouts (and options) just as the normal menu path does,
    // so C-Right (Focus), C-Down (Run/Irish Whip), C-Up, B, L, R all map identically to normal play!
    for (s32 p = 0; p < 4; ++p) {
        native::ctrl_reset_button_layout(p);
    }

    native::gce_set_match_flags_from_kind(); // also invokes hiac_on_rules_apply()
    nm::venue() = arena_venue;
    nm::match_venue() = arena_venue;
    nm::time_limit() = 0;
    nm::match_result_bits() = 0;
    nm::match_flags() = static_cast<s32>(static_cast<u32>(nm::match_flags()) & ~0x08000000u);
    nm::match_song() = 1;

    native::hooks_build_match_records();

    // Live match mode + route_flags=1 so if the player later picks Quit Match from Pause,
    // the next loop iteration skips the boot intro and lands cleanly in the Main Menu.
    nm::front_end_mode() = -2;
    nm::menu_screen() = static_cast<s16>(nm::consts::MenuScreenId::kEntrance);
    nm::game_loop_route_flags() = 1;

    std::fprintf(stderr, "[hiac] direct C++ launch: Stone Cold (0x%04X, %s) vs The Rock (0x%04X, CPU) | RAW IS WAR | mode=%s\n",
                 unsigned(austin), qacli.cpu_all ? "CPU" : "P1", unsigned(rock), qacli.hiac_qa.c_str());
    std::fflush(stderr);
    return true;
}

} // namespace native

#endif // NM_ENABLE_HIAC
