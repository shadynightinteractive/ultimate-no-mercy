// native_entrances.cpp -- Full Continuous Entrances on the unified full-arena engine.
// Toggle: F2 > GAME SETTINGS > FULL ENTRANCES (mod.toml "full_entrances", default ON).
// When OFF: 100% stock No Mercy short entrances (unchanged full-arena close shots from native_entrance.cpp).
// When ON (for match entrances):
//   - Keeps stock sub-step 3 (stage emergence, full un-interrupted stage/ramp taunt, stock stage cameras,
//     stock stage pyro, stock nameplate, and tag-team side-by-side stage paths 3 & 4) in the unified arena.
//   - Transitions seamlessly with ZERO white flash and ZERO position/height pop straight into sub-step 4
//     (continuous ramp walk -> ringside -> ring entry -> signature in-ring / turnbuckle / apron taunt).
//   - Tag teams walk out TOGETHER on stage AND down the ramp into the ring (partner_count = 1 on even
//     entrants, odd entrants skipped cleanly).
//   - Signature in-ring choreography keyed by In-Ring Taunt file (SceneActor + 0x1C8):
//       * 4-Corner Turnbuckle Climb (0x43CE -- Stone Cold Steve Austin)
//       * 2-Corner Turnbuckle Climb (0x43E2)
//       * 1-Corner Turnbuckle Climb (0x43E9 The Rock, 0x43F1, 0x43DD, 0x43D9, 0x43EC)
//       * Stock Apron Taunts (Triple H 0x43EE / entrance_style 0x70 preserved untouched -> single rope entry!)
//       * Center-Ring Taunts (Kane 4-ringpost fire blasts + Kane/Undertaker Lights-Up)
//   - WWE '13-style multi-cut TV broadcast ramp cameras (front-tracking hero -> crowd-side crane ->
//     ringside approach -> outside-ring-box ringside/apron -> dynamic corner / hard-cam) with
//     mathematical ring-clipping prevention & ringstage floor guard.
//   - Accurate entrance lighting (Kane red, Brood/Gangrel crimson red, Undertaker dark blue + lightning,
//     DX green, etc.) plus WWE '13 volumetric ground smoke (with No Mercy mode-2 fallback; zero fog on Mankind).
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <variant>
#include "librecomp/helpers.hpp"
#include "librecomp/mods.hpp"
#include "lifted_overrides.h"
#include "native_direct_call.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_globals.h"
#include "nm_views.h"
#include "native_fullent_plan.h"
#include "native_hiac.h"
#include "native_story_rt.h"

int32_t arcade_entrance_media_native(int32_t f, int32_t mode, int32_t on);

bool arcade_view_has_wwe13_fog();
void arcade_view_set_entrance_fog(int style, float ax, float ay, float az, float stage_z, float stage_y, bool active);
void arcade_view_set_crowd_focus(bool has_ring, float ring_x, float ring_z, bool has_stage, float stage_x, float stage_z, bool is_entrance);
bool arcade_arenas_no_stage();
int arcade_arenas_match_start();
bool arcade_arenas_entrance_start(float* x, float* z);

namespace rs {
bool entrance_stage(f32* x, f32* front);
bool aisle_bounds(f32* out_mouth_z, f32* out_aisle_x);
bool walkable_x_span(f32 z, f32* out_min_x, f32* out_max_x);
f32 ground_here(f32 x, f32 z);
}

namespace native {
void crowd_corner_salute(void);
s32 survivor_entrance_team_count();
bool survivor_entrance_member(s32 team, s32 k, s32* out_ss, s32* out_cost);
}

namespace ent {
bool in_full_arena_frame();
f32 lift_of_place(u32 place);
f32 stage_pose_z();
bool stage_frame_origin(f32* tx, f32* ty, f32* tz, f32* pose_z);
}

// ---- Native multi-corner turnbuckle in-ring walk paths (paths 10, 11, 12) ----
struct NativePathPt {
    s16 x;
    s16 z;
    u16 flags;
};

namespace fullent {
bool lookup_custom_path_point(s32 path, s32 point, NativePathPt& out);
void assign_center_ring_marks();
}

namespace {

namespace orig_ent {
using namespace game::orig;
// Stock camera-shot picker for entrances.
inline void camera_shots(void) { pick_entrance_camera_shots(); }
// Stock per-actor entrance phase machine.
inline void actor_phases(s32 actor, P<void> record) { step_entrance_actor_phases(actor, record); }
// Stock step of an actor along its walk path.
inline s32  step_path(s32 actor) { return step_actor_along_path(actor); }
// Stock entrance lighting step.
inline void lighting(void) { step_entrance_lighting(); }
// Stock low flag nibble of a path point.
inline s32  path_low_flags(s32 path, s32 point) { return path_point_low_flags(path, point); }
// Stock high flag nibble of a path point.
inline s32  path_high_flags(s32 path, s32 point) { return path_point_high_flags(path, point); }
// Stock path-point reader.
inline s32  read_path(s32 path, s32 point, P<void> out) { return read_path_point(path, point, out); }
// Stock menu camera application.
inline void apply_camera(s32 camera) { apply_menu_camera(camera); }
}  // namespace orig_ent

static_assert(nm::view::SceneActorView::kStride == nm::consts::RecordSize::kSceneActor,
              "SceneActorView stride must match RecordSize::kSceneActor");

// Resolved animation file ID for wanted_animation == 0x00E2 inside SceneActor's embedded moveset table.
constexpr int kSceneActorInRingTauntOffset = 0x1C8;

// Fixed Path 5 waypoints: stock Path 5 (0x8012DF60) routed (300,360)->(360,300)->(350,250)->(330,180)
// straight through the (+X,+Z) diagonal steel ring steps ((219,280)-(315,378)-(378,315)-(280,219)).
// Keep identical 8-point count & flags (0x0800..0x0C83), swinging cleanly around the outside of the steps
// (67..104u clearance from steps, 65..85u inside No Mercy's 530 barricade) to climb at (330, 30).
static constexpr s16 kPath5ClearedXZ[8][2] = {
    {   0, 980 },  // pt 0: overridden by stage handoff
    {  30, 560 },  // pt 1: bottom of ramp
    { 130, 465 },  // pt 2: wide in front of +Z apron
    { 310, 465 },  // pt 3: clear past front of (+X,+Z) steel steps
    { 445, 395 },  // pt 4: rounding outside corner of steel steps
    { 445, 225 },  // pt 5: passing outside +X side of steel steps
    { 410,  90 },  // pt 6: turning in cleanly past steps toward +X apron
    { 330,  30 },  // pt 7: climbing onto +X apron well clear of steps
};

// Authentic VPW2 ring-only corner-aisle walk paths (Budokan / Tokyo Dome / AKI Hall / Outdoor Stadium):
// Walk smoothly from the far corner inside the +/-530 barricade straight down ringside to the side apron (+/-330, 30)
// without swinging around non-existent steel ring steps or collapsing into a 1-second (0,440)->(0,300) stub.
static constexpr s16 kNoStagePath5XZ[8][2] = {
    {  440, 440 },
    {  430, 380 },
    {  415, 310 },
    {  400, 240 },
    {  385, 175 },
    {  365, 115 },
    {  345,  65 },
    {  330,  30 },
};
static constexpr s16 kNoStagePath6XZ[8][2] = {
    { -440, 440 },
    { -430, 380 },
    { -415, 310 },
    { -400, 240 },
    { -385, 175 },
    { -365, 115 },
    { -345,  65 },
    { -330,  30 },
};

// True when the active arena has an elevated hanamichi walkway running all the way to the +Z ring apron
// (e.g. VPW2 Dome Road, flat Y=90 from Z=280..1160 within |X|<=140).
static bool is_elevated_hanamichi() {
    return !arcade_arenas_no_stage() && rs::ground_here(0.0f, 340.0f) >= 60.0f;
}

static constexpr NativePathPt kPath1Corner[] = {
    {    0,    0, 0x0000u },
    { -180, -180, 0x0A84u },
    { -180, -180, 0x0005u },
};

static constexpr NativePathPt kPath2Corner[] = {
    {    0,    0, 0x0000u },
    { -180, -180, 0x0A84u },
    { -180, -180, 0x02C0u },
    {  180,  180, 0x0284u },
    {  180,  180, 0x0005u },
};

static constexpr NativePathPt kPath4Corner[] = {
    {    0,    0, 0x0000u },
    { -180, -180, 0x0A84u },  // Corner 1: far-left turnbuckle
    { -180, -180, 0x04C0u },  // 0x40 -> walk to Corner 2
    {  180,  180, 0x0284u },  // Corner 2: near-right turnbuckle
    {  180,  180, 0x0CC0u },  // 0x40 -> walk to Corner 3
    { -180,  180, 0x0E84u },  // Corner 3: near-left turnbuckle
    { -180,  180, 0x08C0u },  // 0x40 -> walk to Corner 4
    {  180, -180, 0x0684u },  // Corner 4: far-right turnbuckle
    {  180, -180, 0x0005u },  // Done
};

// The Rock WWE '13 2-corner choreography (EVT_100):
//   Corner 1: actor (-172, +172) -> cam (+172, +172) near-ramp turnbuckle (00150000 S4-S5)
//   Corner 2: actor (+172, -172) -> cam (-172, -172) far hard-cam turnbuckle (00200000 S2-S3 crane orbit + eyebrow close-up)
// Anchored squarely at the corner turnbuckle (+/-172) so Rock never climbs near the middle of the ropes!
static constexpr NativePathPt kPathRock2Corner[] = {
    {    0,    0, 0x0000u },
    { -172,  172, 0x0E84u },  // Corner 1: near-ramp corner (+X,+Z in render space)
    { -172,  172, 0x06C0u },  // 0x40 -> turn diagonally toward Corner 2 (+172,-172) and cross cleanly
    {  172, -172, 0x0684u },  // Corner 2: far hard-cam corner (-X,-Z in render space)
    {  172, -172, 0x0005u },  // Done
};

// Fetches point `point` (clamped to path length) of a native corner path OR per-actor center-ring taunt mark (20..23).
inline bool lookup_custom_path_point(s32 path, s32 point, NativePathPt& out) {
    return ::fullent::lookup_custom_path_point(path, point, out);
}
inline void assign_center_ring_marks() {
    ::fullent::assign_center_ring_marks();
}

// Disjoint alternate-corner paths (24..26) for 2nd/3rd/4th entering corner-climbers so teammates
// never climb the same turnbuckle or climb empty air at (0,0)!
static constexpr NativePathPt kPathCornerAlt1[] = {
    {    0,    0, 0x0000u },
    {  180, -180, 0x0684u },  // Corner (+X,-Z)
    {  180, -180, 0x0005u },
};
static constexpr NativePathPt kPathCornerAlt2[] = {
    {    0,    0, 0x0000u },
    {  180,  180, 0x0284u },  // Corner (+X,+Z)
    {  180,  180, 0x0005u },
};
static constexpr NativePathPt kPathCornerAlt3[] = {
    {    0,    0, 0x0000u },
    { -180,  180, 0x0E84u },  // Corner (-X,+Z)
    { -180,  180, 0x0005u },
};

// True for the natively defined in-ring turnbuckle paths (10, 11, 12, 14, and alternate corners 24..26).
inline bool is_corner_path(s32 path_id) {
    const s32 id = path_id & 0xFF;
    return id == 10 || id == 11 || id == 12 || id == 14 || (id >= 24 && id <= 26);
}

struct Vec3 {
    f32 x = 0.0f;
    f32 y = 0.0f;
    f32 z = 0.0f;
};

constexpr s32 kMaxEntActors = 4;

struct StageHandoff {
    bool valid = false;
    bool has_partner = false;
    s32 count = 0;
    f32 x[kMaxEntActors] = { 0.0f, 0.0f, 0.0f, 0.0f };
    f32 z[kMaxEntActors] = { 0.0f, 0.0f, 0.0f, 0.0f };
    s32 facing[kMaxEntActors] = { 0x800, 0x800, 0x800, 0x800 };
    u16 walk_anim[kMaxEntActors] = { 0u, 0u, 0u, 0u };
    s16 walk_frame[kMaxEntActors] = { 0, 0, 0, 0 };
    bool resume_walk[kMaxEntActors] = { false, false, false, false };
};

struct FullEntState {
    bool ramp_lift_on     = false;
    bool ring_pyro_armed  = false;
    bool ring_pyro_fired  = false;
    bool taunt_started    = false;
    bool lights_up_armed  = false;
    bool lights_up_now    = false;
    bool use_slide_entry  = false;
    bool held_phase       = false;
    s32  saved_phase0     = 0;
    s32  pyro_hold_ticks  = 0;
    s32  walkoff_ticks    = 0;
    s32  nameplate_t      = 0;     // QA-14: persistent lower-third nameplate timer across stage -> ramp camera cut
    s32  nameplate_entrant = -1;
    s32  group_count      = 1;     // 1..4 entering actors in this entrance wave
    s32  group_slots[kMaxEntActors] = { 0, -1, -1, -1 };
    s32  inring_path      = 9;     // actor 0's path (9=center, 10=1-corner, 11=2-corner, 12=4-corner, 13=apron, 14=Rock)
    s32  inring_paths[kMaxEntActors] = { 9, 9, 9, 9 };
    f32  center_mark_x[kMaxEntActors] = { 0.0f, 68.0f, -72.0f, 76.0f };
    f32  center_mark_z[kMaxEntActors] = { 0.0f, 10.0f, -52.0f, -56.0f };
    s32  stage_delay_ticks[kMaxEntActors] = { 0, 0, 0, 0 };
    s32  salute_pop_pt    = -1;    // Item 11: tracks which turnbuckle waypoint already fired crowd_corner_salute()
    s32  w13_fog_style    = 0;     // 0=off, 1=Undertaker mist, 2=Kane crimson haze, 3=gothic mist
    s32  entrant_id       = -1;
    f32  partner_side     = 1.0f;
    StageHandoff handoff{};
    // WWE '13-style broadcast ramp / choreographed camera state
    s32  cam_shot_id      = -1;
    bool cam_initialized  = false;
    Vec3 cam_eye{};
    Vec3 cam_focus{};
    f32  cam_fov          = 33.0f;
    s32  stage_ticks      = 0;
    s32  shot_ticks       = 0;
    s32  buckle_ticks     = 0;
    s32  last_buckle_pt   = -1;
    s32  final_hold_ticks = 0;
    // Authentic AKI '97 in-ring taunt match-start state (World Tour / VPW64, steps 0x1A..0x1D)
    s32  inring_intro_stage     = 0;   // 0=establish (0x1B), 1=spotlight actor (0x1C), 2=final wide zoom-out / fade (0x1D)
    s32  inring_order[4]        = { 1, 0, 2, 3 };
    s32  inring_order_idx       = 0;   // current index into inring_order[0..n_men-1]
    s32  inring_intro_actor     = 0;   // active wrestler slot (inring_order[inring_order_idx])
    s32  inring_intro_ticks     = 0;   // ticks in current sub-phase
    s32  inring_taunt_done_tick = -1;  // tick when current wrestler's standing taunt finished
    s32  inring_pullback_tick   = -1;  // tick when Beat C pullback started (nameplate hidden)
    s16  inring_taunt_cmd       = -5;
    bool inring_taunt_triggered = false;
};

FullEntState g_ent{};

// Call set_camera_projection_and_view (0x8000E538) with smooth float vertical FOV,
// near=16 (zero near-plane clipping on tight Steadicam shots), far=8192 (full stadium/Titantron).
void apply_custom_fov_camera(s32 camera, f32 fovy_deg, const Vec3& eye, const Vec3& tgt) {
    auto& cam_mode = nm::state::tier1().camera_mode;
    cam_mode.menu_eye[0] = eye.x;
    cam_mode.menu_eye[1] = eye.y;
    cam_mode.menu_eye[2] = eye.z;
    cam_mode.menu_target[0] = tgt.x;
    cam_mode.menu_target[1] = tgt.y;
    cam_mode.menu_target[2] = tgt.z;
    auto fbits = [](f32 v) -> s32 {
        s32 b = 0;
        std::memcpy(&b, &v, sizeof(b));
        return b;
    };
    native::cam_set_projection_and_view(camera,
        fbits(std::clamp(fovy_deg, 10.0f, 65.0f)),
        static_cast<s32>(0x3FAAAAABu),  // 4:3 aspect (expanded by widescreen projection)
        fbits(16.0f), fbits(32768.0f), fbits(1.0f),
        fbits(eye.x), fbits(eye.y), fbits(eye.z),
        fbits(tgt.x), fbits(tgt.y), fbits(tgt.z));
}

// Linear interpolation from a to b with t clamped to 0..1.
inline f32 lerpf(f32 a, f32 b, f32 t) {
    const f32 c = std::clamp(t, 0.0f, 1.0f);
    return a + (b - a) * c;
}

// Point on the quadratic Bezier curve p0-p1-p2 at parameter t (clamped to 0..1).
inline Vec3 quad_bezier(const Vec3& p0, const Vec3& p1, const Vec3& p2, f32 t) {
    const f32 u = std::clamp(t, 0.0f, 1.0f);
    const f32 inv = 1.0f - u;
    const f32 w0 = inv * inv;
    const f32 w1 = 2.0f * inv * u;
    const f32 w2 = u * u;
    return {
        w0 * p0.x + w1 * p1.x + w2 * p2.x,
        w0 * p0.y + w1 * p1.y + w2 * p2.y,
        w0 * p0.z + w1 * p1.z + w2 * p2.z,
    };
}

enum class W13CamProfile : u8 {
    None = 0,
    TheRock = 1,
};

// Camera choreography profile for a superstar id; only id 0x0001 has one.
W13CamProfile wwe13_cam_profile_for_entrant(s32 id) {
    if (id == 0x0001) return W13CamProfile::TheRock;
    return W13CamProfile::None;
}

// Superstar id of the entrant currently entering, falling back to the id saved at step pick.
s32 current_entrant_superstar_id() {
    const s32 entrant = nm::entering_entrant();
    if (entrant >= 0 && entrant < 4) {
        return nm::ptr<s32>(nm::addr::match_slot_superstars)[entrant];
    }
    return g_ent.entrant_id;
}

struct ChoreoCamEval {
    s32  shot_id = 0;
    Vec3 eye{};
    Vec3 focus{};
    f32  fov = 33.0f;
    f32  smooth_eye = 0.14f;
    f32  smooth_focus = 0.20f;
    f32  min_floor_clear = 85.0f;
    bool allow_in_ring = false;
};

// WWE '13 (EVT_100) authentic camera choreography for The Rock (id == 0x0001).
// Decoded directly from WWE '13 Camera01 / tgt.Camera01 / fov.Camera01 tracks:
//   - Stage (00050000): Low-angle lateral dolly-in hero shot (FOV 33 -> 23)
//   - Upper Ramp (00100000 S1): Crowd-right elevated broadcast pan + zoom (FOV 32 -> 23)
//   - Mid/Lower Ramp (00100000 S2): Tight wide-angle front-tracking Steadicam (FOV 40 -> 45)
//   - Ringside Approach (00150000 S1): High crowd-right wide pan (FOV 21 -> 25)
//   - Steps/Apron (00150000 S2): Low ringside handheld outside steps & apron (FOV 39.5 -> 44)
//   - Rope Entry (00150000 S3): High corner-crowd telephoto pan (FOV 16.5 -> 20.5)
//   - In-Ring Walk (00200000 S1): Intimate inside-ring Steadicam (FOV 33 -> 37)
//   - Corner 1 (00150000 S4-S5): Tight telephoto climb zoom (16 -> 12.5) -> Wide arena silhouette tilt-up (32 -> 38)
//   - Corner 2 (00200000 S2-S3): Iconic 90-deg sweeping arena crane orbit (28.5 -> 41) -> Low-angle telephoto "People's Eyebrow" close-up (16.5 -> 13)
//   - Post-Pose Hold (00200000 S5): In-ring final stance push-in (FOV 42 -> 31)
void eval_rock_wwe13_camera(bool is_stage, nm::view::SceneActorView actors,
                            f32 x0, f32 y0, f32 z0,
                            f32 fx, f32 fy, f32 fz, f32 spread,
                            s32 phase0, s32 path0,
                            f32 stage_front, f32 ramp_t,
                            ChoreoCamEval& out) {
    if (is_stage) {
        // 00050000: Low-angle lateral dolly-in hero shot anchored to the stage deck (FOV 34 -> 26).
        // Anchor eye Z/Y to stage_front + stage_y (matching WWE '13's fixed-Z lateral dolly) and guard
        // against frame-1 stale SA_POS_X before actor 0 is placed onto the stage path, eliminating any zoom snap!
        g_ent.stage_ticks++;
        const f32 u = std::clamp((f32)g_ent.stage_ticks / 150.0f, 0.0f, 1.0f);
        const f32 stage_y = rs::ground_here(0.0f, stage_front + 96.0f);
        const bool actor_on_stage = (z0 > stage_front - 140.0f);
        const f32 tx = actor_on_stage ? x0 : 0.0f;
        const f32 ty = actor_on_stage ? y0 : stage_y;
        const f32 tz = actor_on_stage ? z0 : (stage_front + 360.0f);
        out.shot_id         = 101;
        out.eye             = { lerpf(355.0f, 125.0f, u), stage_y + lerpf(86.0f, 96.0f, u), stage_front + lerpf(15.0f, -155.0f, u) };
        out.focus           = { tx, ty + lerpf(134.0f, 142.0f, u), tz };
        out.fov             = lerpf(34.0f, 26.0f, u);
        out.smooth_eye      = 0.16f;
        out.smooth_focus    = 0.24f;
        out.min_floor_clear = 62.0f;
        return;
    }

    // Track ticks spent on the current turnbuckle climb + taunt
    const s32 pt_idx = nm::preview_man_animation();
    if (phase0 == 13 || phase0 == 14) {
        if (g_ent.last_buckle_pt != pt_idx) {
            g_ent.last_buckle_pt = pt_idx;
            g_ent.buckle_ticks   = 0;
        }
        g_ent.buckle_ticks++;
    } else {
        g_ent.last_buckle_pt = -1;
        g_ent.buckle_ticks   = 0;
    }

    if (phase0 >= 15) {
        // Seamless continuation of Shot 144 (NO similar-angle jump cut!):
        // Smoothly pull back, rise from low ringside to eye-level, and widen FOV (17.5 -> 31) as Rock
        // hops down from Corner 2 into his final ring stance!
        const f32 u = (g_ent.cam_shot_id == 144) ? std::clamp((f32)g_ent.final_hold_ticks / 48.0f, 0.0f, 1.0f) : 0.0f;
        g_ent.final_hold_ticks++;
        out.shot_id      = 144;
        out.eye          = { lerpf(-248.0f, -345.0f, u), lerpf(152.0f, 224.0f, u), lerpf(-528.0f, -555.0f, u) };
        out.focus        = { x0, std::max(y0, 90.0f) + lerpf(185.0f, 134.0f, u), z0 };
        out.fov          = lerpf(17.5f, 30.5f, u);
        out.smooth_eye   = 0.12f;
        out.smooth_focus = 0.18f;
        return;
    }

    g_ent.final_hold_ticks = 0;

    if (phase0 == 13 || phase0 == 14) {
        // Turnbuckle climb & signature pose!
        // With kPathRock2Corner at (+/-172, +/-172), Rock's climb anchors squarely onto the turnbuckle corner.
        NativePathPt pt{};
        f32 acx = 172.0f, cz = -172.0f;
        if (lookup_custom_path_point(g_ent.inring_path, pt_idx, pt) && (pt.x != 0 || pt.z != 0)) {
            acx = (f32)pt.x;
            cz  = (f32)pt.z;
        }
        const f32 cx = -acx;
        const f32 sx = (cx < 0.0f) ? -1.0f : 1.0f;
        const f32 sz = (cz < 0.0f) ? -1.0f : 1.0f;
        // Actual turnbuckle pad visual center (+/-218, +/-218) where Rock stands at peak of 0x43CF
        const f32 bx = sx * 218.0f;
        const f32 bz = sz * 218.0f;

        // Compute normalized progress across climb (0.00..0.24) + taunt pose (0.24..1.00)
        const s16 wanted = actors.wanted_animation();
        const s16 frame  = actors.frame();
        const s16 length = actors.length();
        f32 prog = 0.0f;
        if (wanted == 0x00E2 && length > 4 && frame >= 0) {
            prog = 0.24f + 0.76f * std::clamp((f32)frame / (f32)length, 0.0f, 1.0f);
        } else if (phase0 == 13) {
            prog = std::clamp((f32)g_ent.buckle_ticks / 90.0f, 0.0f, 0.24f);
        } else {
            prog = std::clamp(0.24f + (f32)g_ent.buckle_ticks / 160.0f, 0.24f, 1.0f);
        }

        const bool is_corner1_near_ramp = (cx > 0.0f && cz > 0.0f);
        if (is_corner1_near_ramp) {
            // Single continuous sweeping shot on Corner 1 (NO similar-angle +X jump cut!):
            // Starts tight telephoto on the climb (FOV 20) and smoothly cranes back & widens (FOV 36)
            // into the dramatic stadium silhouette as Rock raises his arm!
            const f32 u = std::clamp((prog - 0.15f) / 0.85f, 0.0f, 1.0f);
            out.shot_id      = 141;
            out.eye          = { lerpf(855.0f, 1140.0f, u), lerpf(270.0f, 298.0f, u), lerpf(90.0f, 610.0f, u) };
            out.focus        = { bx, lerpf(275.0f, 340.0f, u), lerpf(bz, bz - 110.0f, u) };
            out.fov          = lerpf(20.5f, 36.5f, u);
            out.smooth_eye   = 0.10f;
            out.smooth_focus = 0.16f;
        } else {
            // Corner 2 (far hard-cam corner (-218,-218)): two genuinely contrasting WWE '13 money shots!
            if (prog < 0.62f) {
                // 00200000 Shot 2: SIGNATURE 90-DEG SWEEPING ARENA CRANE ORBIT AROUND TURNBUCKLE! (FOV 28.5 -> 41)
                const f32 u = std::clamp(prog / 0.62f, 0.0f, 1.0f);
                const Vec3 p0{ sx * 640.0f,  235.0f, sz * 1160.0f };
                const Vec3 p1{ sx * 685.0f,  335.0f, sz * 560.0f  };
                const Vec3 p2{ sx * 1040.0f, 245.0f, sz * 80.0f   };
                out.shot_id      = 143;
                out.eye          = quad_bezier(p0, p1, p2, u);
                out.focus        = { bx, lerpf(275.0f, 320.0f, u), bz };
                out.fov          = lerpf(28.5f, 41.0f, u);
                out.smooth_eye   = 0.24f;
                out.smooth_focus = 0.22f;
            } else {
                // 00200000 Shot 3: SIGNATURE LOW-ANGLE TELEPHOTO "THE PEOPLE'S EYEBROW" CLOSE-UP! (FOV 22 -> 18.5)
                // With kPathRock2Corner at +/-138, Rock stands centered at ~(+/-186, y, +/-186) on the 2nd rope.
                const f32 fx_c = sx * 186.0f;
                const f32 fz_c = sz * 186.0f;
                const f32 u = std::clamp((prog - 0.62f) / 0.38f, 0.0f, 1.0f);
                out.shot_id      = 144;
                out.eye          = { fx_c + sx * lerpf(55.0f, 75.0f, u), 156.0f, fz_c + sz * lerpf(325.0f, 350.0f, u) };
                out.focus        = { fx_c, lerpf(312.0f, 326.0f, u), fz_c };
                out.fov          = lerpf(22.0f, 18.5f, u);
                out.smooth_eye   = 0.14f;
                out.smooth_focus = 0.24f;
            }
        }
        return;
    }

    if (phase0 == 12) {
        // 00200000 Shot 1: In-ring intimate Steadicam tracking Rock cleanly without ever crossing his path (FOV 33 -> 37)
        NativePathPt pt{};
        f32 acx = -180.0f, cz = 180.0f;
        if (lookup_custom_path_point(g_ent.inring_path, pt_idx, pt) && (pt.x != 0 || pt.z != 0)) {
            acx = (f32)pt.x;
            cz  = (f32)pt.z;
        }
        const f32 cx = -acx;
        const bool to_corner1 = (cx > 0.0f && cz > 0.0f);
        const s32 want_sid = to_corner1 ? 131 : 132;
        const f32 u = (g_ent.cam_shot_id == want_sid) ? std::clamp((f32)g_ent.shot_ticks / 75.0f, 0.0f, 1.0f) : 0.0f;
        out.shot_id       = want_sid;
        out.allow_in_ring = true;
        if (to_corner1) {
            // Walking from (-280, 30) to Corner 1 (+180, +180): sit cleanly on the (-Z, +X) side facing his front-right!
            out.eye = { lerpf(155.0f, 85.0f, u), 198.0f, lerpf(-115.0f, -155.0f, u) };
        } else {
            // Diagonal cross from Corner 1 (+180, +180) to Corner 2 (-180, -180):
            // Retreat ahead & right of his diagonal line so WrestleMania stage & palms shine behind him!
            out.eye = { lerpf(115.0f, 155.0f, u), 202.0f, lerpf(-55.0f, -155.0f, u) };
        }
        out.focus        = { x0, std::max(y0, 90.0f) + 132.0f, z0 };
        out.fov          = lerpf(33.0f, 37.0f, u);
        out.smooth_eye   = 0.12f;
        out.smooth_focus = 0.22f;
        return;
    }

    if (phase0 == 11) {
        // 00150000 Shot 3: Side-crowd telephoto pan across the ring as Rock steps over the ropes (FOV 23 -> 27).
        // Positioned inside/above the ringside barricade at (485, 295, 180) so neither front-row 3D crowd/signs
        // nor outdoor stadium ring canopy pillars (WM XXVIII) ever obstruct the camera!
        const f32 u = (g_ent.cam_shot_id == 122) ? std::clamp((f32)g_ent.shot_ticks / 55.0f, 0.0f, 1.0f) : 0.0f;
        out.shot_id      = 122;
        out.eye          = { 485.0f, 295.0f, 180.0f };
        out.focus        = { x0, std::max(y0, 90.0f) + 122.0f, z0 };
        out.fov          = lerpf(23.0f, 27.0f, u);
        out.smooth_eye   = 0.12f;
        out.smooth_focus = 0.22f;
        return;
    }

    const bool hiac_ent = native::hiac_in_stock_arena();
    native::HiacDims hd{};
    if (hiac_ent) native::hiac_get_dims(&hd);

    if (hiac_ent && !arcade_arenas_no_stage() && phase0 < 12 && z0 <= hd.out_d_pos + 360.0f && z0 >= hd.out_d_pos - 65.0f) {
        // Hell in a Cell Door-Entry Shot: sit 215u OUTSIDE the +Z Cell wall (angled from +X past the -X
        // outward-swinging door leaf) so the Cell wall stays 100% solid (zero close-proximity transparency fade)
        // and cleanly frames the wrestler walking straight through the open steel doorway!
        out.shot_id         = 114;
        out.eye             = { 128.0f, std::max(fy, 35.0f) + 185.0f, hd.out_d_pos + 215.0f };
        out.focus           = { fx * 0.65f, std::max(fy, 25.0f) + 125.0f, std::clamp(fz, hd.out_d_pos - 70.0f, hd.out_d_pos + 220.0f) };
        out.fov             = 38.0f;
        out.smooth_eye      = 0.14f;
        out.smooth_focus    = 0.24f;
        out.min_floor_clear = 76.0f;
        return;
    }

    if (phase0 >= 4 && (z0 <= 495.0f || std::fabs(x0) >= 115.0f)) {
        // 00150000 Shot 2: Low ringside handheld strictly inside the +/-530 barricade following steps clearance & apron climb.
        // Clamped to +/-485 in X and Z so front-row 3D fans and signs NEVER clip into or block the lens!
        // In Hell in a Cell, stay >= 175u inside the Cell walls so no wall triggers close-proximity transparency fade.
        const bool on_apron = (phase0 >= 10);
        const f32 u = (g_ent.cam_shot_id == 121) ? std::clamp((f32)g_ent.shot_ticks / 120.0f, 0.0f, 1.0f) : 0.0f;
        const f32 side_sign = (path0 == 6 || x0 > 115.0f) ? 1.0f : -1.0f;
        f32 ex = (side_sign < 0.0f)
                     ? std::clamp(x0 - 145.0f, -485.0f, -420.0f)
                     : std::clamp(x0 + 145.0f,  420.0f,  485.0f);
        f32 ey = on_apron ? 140.0f : 112.0f;
        f32 ez = std::clamp(z0 + 110.0f, 185.0f, 485.0f);
        if (hiac_ent) {
            const f32 safe_x = std::max(210.0f, hd.out_w - 175.0f);
            const f32 safe_z = std::max(220.0f, hd.out_d_pos - 175.0f);
            ex = side_sign * safe_x;
            ey = on_apron ? 255.0f : 230.0f;
            ez = std::clamp(z0 + 95.0f, 185.0f, safe_z);
        }
        out.shot_id         = 121;
        out.eye             = { ex, ey, ez };
        out.focus           = { x0, on_apron ? (std::max(y0, 90.0f) + 115.0f) : (y0 + 116.0f), z0 };
        out.fov             = lerpf(39.5f, 44.0f, u);
        out.smooth_eye      = 0.12f;
        out.smooth_focus    = 0.22f;
        out.min_floor_clear = 68.0f;
        return;
    }

    if (ramp_t > 0.62f) {
        // 00100000 Shot 1: High crowd-right broadcast crane pan + zoom-in (FOV 32 -> 23)
        // Elevated to y+315 so ramp-side 3D fans and signs NEVER cross in front of the lens!
        const f32 u = std::clamp((1.0f - ramp_t) / 0.38f, 0.0f, 1.0f);
        out.shot_id      = 111;
        out.eye          = { 430.0f, std::max(fy, 40.0f) + 315.0f, std::max(stage_front - 360.0f, fz - 220.0f) };
        out.focus        = { fx, fy + 135.0f, fz };
        out.fov          = lerpf(32.0f, 23.0f, u);
        out.smooth_eye   = 0.10f;
        out.smooth_focus = 0.22f;
    } else {
        // 00100000 Shot 2: SIGNATURE TIGHT WIDE-ANGLE FRONT-TRACKING STEADICAM! (FOV 40 -> 45)
        // Held cleanly all the way down to ringside; as Rock reaches the foot of the ramp (fz < 605),
        // eye.z stops smoothly at 435 (outside the 430 ring guard -> zero vertical pop!) and steps aside
        // inside the aisle (fx + 16 -> fx + 105) as Rock strides past into ringside!
        const f32 u = std::clamp((0.62f - ramp_t) / 0.62f, 0.0f, 1.0f);
        const f32 dist_z = lerpf(235.0f, 200.0f, u) + spread * 0.85f;
        const f32 foot_t = std::clamp((605.0f - fz) / 110.0f, 0.0f, 1.0f);
        const f32 eye_x  = fx + lerpf(50.0f, 16.0f, u) + foot_t * 92.0f;
        const f32 min_z  = hiac_ent ? (hd.out_d_pos + 185.0f) : 435.0f;
        out.shot_id         = 112;
        out.eye             = { eye_x, fy + 138.0f, std::max(fz - dist_z, min_z) };
        out.focus           = { fx, fy + 150.0f, fz };
        out.fov             = lerpf(40.0f, 44.0f, u);
        out.smooth_eye      = 0.18f;
        out.smooth_focus    = 0.26f;
        out.min_floor_clear = 70.0f;
    }
}

// Steps showing the wide pre-pyro shot (sub-step 1) for entrants 0-3.
inline bool is_pre_pyro_step(s32 step) {
    return step == 3 || step == 9 || step == 0xF || step == 0x15;
}

// Steps showing the stage appearance (sub-step 3) for entrants 0-3.
inline bool is_stage_step(s32 step) {
    return step == 5 || step == 0xB || step == 0x11 || step == 0x17;
}

// Steps covering the ramp-to-ring walk (sub-step 4) for entrants 0-3.
inline bool is_ring_walk_step(s32 step) {
    return step == 6 || step == 0xC || step == 0x12 || step == 0x18;
}

// True if `addr` is a plausible pointer into guest RAM or the extended game heap.
inline bool is_valid_rdram_ptr(u32 addr) {
    return addr >= nm::consts::Memory::kRdramMin && addr < nm::consts::Memory::kReadableEnd;
}

// Classify stock In-Ring Taunt animation file ID (SceneActor + 0x1C8):
//   12 = 4-Corner Turnbuckle Climb (Stone Cold Steve Austin 0x43CE)
//   11 = 2-Corner Turnbuckle Climb (0x43E2)
//   10 = 1-Corner Turnbuckle Climb (The Rock 0x43CF, Edge & Christian 0x43EE, 0x43E9, 0x43F1, 0x43DD, 0x43D9, 0x43EC)
//   13 = Apron Taunt + Single Rope Entry (Triple H 01 0x43DB, Big Show 0x43DE, Kurt Angle 0x43D7, Taunt 015 0x4330)
//    9 = Center Ring Stationary Taunt (Undertaker 0x43D4, Kane 0x43E4, Gangrel 0x43EF, Shamrock 0x43E0, DX HHH 0x43D5, etc.)
s32 classify_inring_taunt(u16 anim_file) {
    switch (anim_file) {
    case 0x43CE: return 12;
    case 0x43E2: return 11;
    case 0x43CF:  // The Rock (turnbuckle climb)
    case 0x43EE:  // Edge & Christian (turnbuckle climb)
    case 0x43E9:
    case 0x43F1:
    case 0x43DD:
    case 0x43D9:
    case 0x43EC: return 10;
    case 0x43DB:  // Triple H 01 (apron water spit + step through ropes)
    case 0x43DE:  // Big Show / Taunt 012 (apron + step over top rope)
    case 0x43D7:  // Kurt Angle (apron + step into ring)
    case 0x4330:  // Taunt 015 (apron + rope step)
        return 13;
    default:     return 9;
    }
}

// Fog style (0 = off, 1 = Undertaker blue-silver mist, 2 = Kane crimson haze, 3 = gothic mist).
// Uses WWE '13 volumetric ground smoke when extracted from the player's disc, falling back to
// No Mercy's floor-hugging fog (mode 2) when no WWE '13 disc is available.
// Mankind (0x0006) & Cactus Jack (0x0007) intentionally have NO fog.
s32 fog_style_for_entrant(s32 id, s32 fx) {
    const s32 light_kind = fx & 0xF00;
    switch (id) {
    case 0x0003:  // Undertaker
    case 0x000A:  // Undertaker '99
        return 1;
    case 0x0004:  // Kane
        return 2;
    case 0x010B:  // Sting
    case 0x0408:  // Gangrel (Brood)
    case 0x050A:  // Mideon
    case 0x060C:  // Raven
        return 3;
    default:
        break;
    }
    if (light_kind == 0x500) return 2;
    return 0;
}

// Selects how entrance fog is drawn for `style`: the volumetric ground smoke when its
// assets are present, otherwise the game's own low fog (effects flag 2); style 0 turns
// both off.
void apply_entrance_fog_mode(s32 style) {
    if (style > 0 && arcade_view_has_wwe13_fog()) {
        g_ent.w13_fog_style = style;
        nm::effects_flag() = 0;
    } else if (style > 0) {
        g_ent.w13_fog_style = 0;
        arcade_view_set_entrance_fog(0, 0.0f, 0.0f, 0.0f, 2200.0f, 160.0f, false);
        nm::effects_flag() = 2;
    } else {
        g_ent.w13_fog_style = 0;
        arcade_view_set_entrance_fog(0, 0.0f, 0.0f, 0.0f, 2200.0f, 160.0f, false);
        nm::effects_flag() = 0;
    }
}

// In-ring pyro during sub-step 4:
// Stage pyro ALREADY fires accurately via stock No Mercy in sub-steps 1 and 3.
// In the ring itself, ONLY Kane (0x0004) / Kane-style red-fire entrants (light_kind == 0x500)
// fire the 4 ringpost fire blasts (stage_mode 8) timed to the center-ring arm drop!
// Zero fake fireworks on Triple H's apron water spit or other superstars.
s32 ring_pyro_for_entrant(s32 id, s32 fx) {
    if (id == 0x0004 || (fx & 0xF00) == 0x500) {
        return 8;  // 4 ringpost FIRE BLASTS (+/-280, 220, +/-280)
    }
    return -1;
}

// True for entrants whose arena lights should come up at the peak of the in-ring taunt
// (Undertaker, Kane, or lighting kinds 0x500 / 0x700 / 0x900).
bool should_lights_up_on_taunt(s32 id, s32 fx) {
    const s32 light_kind = fx & 0xF00;
    return id == 0x0003 || id == 0x000A || id == 0x0004 ||
           light_kind == 0x500 || light_kind == 0x700 || light_kind == 0x900;
}

// Animation frame at which the in-ring pyro / lights-up cue fires: fixed frames for known
// taunts, otherwise the midpoint clamped to 16..60.
s32 ring_taunt_pyro_frame(u16 anim_file, s32 length) {
    switch (anim_file) {
    case 0x43E4: return 224; // Kane arm drop (len=259, peak arm drop at fr 220..230)
    case 0x43D4: return 195; // Undertaker arm raise lights-up (len=241)
    case 0x43E6: return 84;
    case 0x43E7: return 64;
    default:     break;
    }
    return std::clamp(length / 2, 16, 60);
}

// Walk speed step (1-7) tuned for a given entrance walk animation; 0 keeps the stock speed.
u32 walk_speed_for_anim(u16 anim_file) {
    switch (anim_file) {
    case 0x4468: return 4u;  // Generic 1
    case 0x4469: return 6u;  // Generic 2 / brisk
    case 0x446A: return 5u;  // Austin strut
    case 0x446B: return 4u;  // D'lo
    case 0x446C: return 4u;  // Al
    case 0x446D: return 4u;  // Godfather
    case 0x446E: return 4u;  // Mankind
    case 0x446F: return 4u;  // Gangrel
    case 0x4470: return 5u;  // Women
    case 0x4471: return 5u;  // Too Cool
    case 0x4472: return 5u;  // Tazz
    case 0x4473: return 7u;  // RUN
    default:     return 0u;
    }
}

// Chooses the ringside walk path (5-8) for a superstar and whether they slide in under the
// bottom rope: fixed choices for listed ids, then by the ring-entry and weight abilities.
s32 pick_ring_path_for_entrant(s32 id, bool& slide_entry) {
    slide_entry = false;
    if (id == 0x0001) return 5;  // Rock
    if (id == 0x0002) return 7;  // Steve Austin -> apron -> steps in -> 4 turnbuckles
    if (id == 0x0004 || id == 0x0101) return 6;  // Kane, Triple H
    if (id == 0x0201 || id == 0x0302 || id == 0x0401) return 7;
    if (id == 0x0303) { slide_entry = true; return 8; }

    switch (id) {
    case 0x0102:  // X-Pac
    case 0x0204:  // Eddie Guerrero
    case 0x0202:  // Dean Malenko
    case 0x0301:  // Chris Jericho
    case 0x0404:  // Edge
    case 0x0405:  // Christian
    case 0x0406:  // Matt Hardy
    case 0x0407:  // Jeff Hardy
    case 0x0403:  // Scotty 2 Hotty
    case 0x0608:  // Essa Rios
    case 0x0706:  // Lita
        slide_entry = true;
        return 8;
    default:
        break;
    }

    // Everyone else: agile wrestlers slide in, heavyweights use the steps, the rest vary by id.
    const s32 ring_entry = native::misc_superstar_ability(id, 0x05);
    const s32 weight     = native::misc_superstar_ability(id, 0x01);
    if (ring_entry >= 1) {
        slide_entry = true;
        return 8;
    }
    if (weight >= 2) {
        return (id & 1) ? 5 : 6;
    }
    static constexpr s32 kPaths[3] = { 7, 5, 6 };
    return kPaths[(u32)id % 3u];
}

// Per-frame update of the volumetric fog: feeds it the lead actor's render-space position
// and the stage location, and dims it once the lights have come up.
void update_w13_fog_frame() {
    f32 ax = 0.0f, ay = 0.0f, az = 0.0f;
    bool have_actor = false;
    const u32 ab = static_cast<u32>(nm::scene_actors());
    if (is_valid_rdram_ptr(ab)) {
        const auto actor0 = nm::view::SceneActorView::from(ab);
        ax = -static_cast<f32>(actor0.x());
        ay =  static_cast<f32>(actor0.y()) + ent::lift_of_place(actor0.field_ptr<f32>(nm::field::SceneActor::x).a);
        az =  static_cast<f32>(actor0.z());
        have_actor = true;
    }
    if (have_actor) {
        arcade_view_set_crowd_focus(false, 0.0f, 0.0f, true, ax, az, true);
    }
    if (g_ent.w13_fog_style <= 0) {
        arcade_view_set_entrance_fog(0, 0.0f, 0.0f, 0.0f, 2200.0f, 160.0f, false);
        return;
    }
    f32 sx = 0.0f, front = 2050.0f;
    if (!rs::entrance_stage(&sx, &front)) {
        front = 2050.0f;
    }
    const f32 stage_z = front + 96.0f;
    const f32 stage_y = std::max(rs::ground_here(sx, stage_z), 100.0f);
    arcade_view_set_entrance_fog(g_ent.w13_fog_style, ax, ay, az, stage_z, stage_y, !g_ent.lights_up_now);
}

}  // namespace

// ---- Hooks called by native_entrance.cpp & native_entrance_copies.inc ----
namespace fullent {

namespace {
CareerEntrancePlan g_career_plan{};

// Persistent state for earlier match entrants waiting inside the ring during subsequent entrances.
// Indexed by match slot (0..3) so positions carry seamlessly across sub-steps (pre-pyro -> stage -> ramp)
// and across scene-actor index shifts when a later entrant brings a tag partner or valet.
struct WaitingWrestler {
    bool initialized   = false;
    f32  x             = 0.0f;
    f32  z             = -155.0f;
    s32  facing        = 0;      // 0 = +Z (toward the entrance ramp)
    f32  target_x      = 0.0f;
    f32  target_z      = -155.0f;
    bool moving        = false;
    s32  assigned_spot = -1;
    s32  dodge_hold    = 0;
};

WaitingWrestler g_waiters[4]{};
s32 g_waiter_last_entrant = -1;

void reset_waiting_wrestlers() {
    for (auto& w : g_waiters) w = WaitingWrestler{};
    g_waiter_last_entrant = -1;
}

// Candidate waiting spots inside the ring (Y = 90.0f).
// Corners opposite the ramp (-Z) receive the strongest base preference so waiting wrestlers
// naturally stand across the ring watching the entrance unless an incoming wrestler needs that corner.
struct WaitSpot {
    f32 x;
    f32 z;
    f32 base_bonus;
};
constexpr WaitSpot kWaitSpots[10] = {
    { -155.0f, -155.0f, 55.0f }, // 0: Far-Left corner (opposite ramp)
    {  155.0f, -155.0f, 55.0f }, // 1: Far-Right corner (opposite ramp)
    {    0.0f, -170.0f, 32.0f }, // 2: Far-Center ropes (opposite ramp)
    { -168.0f,  -25.0f, 18.0f }, // 3: Mid-Left ropes
    {  168.0f,  -25.0f, 18.0f }, // 4: Mid-Right ropes
    { -155.0f,  140.0f,  6.0f }, // 5: Near-Left corner
    {  155.0f,  140.0f,  6.0f }, // 6: Near-Right corner
    {    0.0f,  160.0f,  0.0f }, // 7: Near-Center ropes
    {  -58.0f,  -58.0f, 10.0f }, // 8: Inner-Left fallback (for 3 waiters clearing 4 corners)
    {   58.0f,  -58.0f, 10.0f }, // 9: Inner-Right fallback (for 3 waiters clearing 4 corners)
};

// Matches pick_entrance_step's exact competitor-slot rules so managers/valets in slots 2..3
// of a singles match are never spawned inside the ring as waiting competitors.
bool is_match_competitor(s32 e) {
    if (e < 0 || e > 3) return false;
    if (nm::ptr<s32>(nm::addr::match_slot_controllers)[e] < 0) return false;
    if (nm::ptr<s32>(nm::addr::match_slot_superstars)[e] <= 0) return false;
    const u32 mt = static_cast<u32>(nm::match_type());
    if ((mt & 0x10u) != 0u && e >= 2) return false;
    if ((mt & 0x81u) == 0x81u && e >= 3) return false;
    if ((mt & 0x81u) == 0x01u && e >= 2) return false;
    if ((mt & 0x80u) == 0u && (mt & 0x0Cu) != 0u && e >= 3) return false;
    return true;
}

void corner_path_table(s32 path_id, const NativePathPt*& arr, s32& count) {
    const s32 id = path_id & 0xFF;
    if (id == 10)      { arr = kPath1Corner;     count = (s32)(sizeof(kPath1Corner) / sizeof(kPath1Corner[0])); }
    else if (id == 11) { arr = kPath2Corner;     count = (s32)(sizeof(kPath2Corner) / sizeof(kPath2Corner[0])); }
    else if (id == 12) { arr = kPath4Corner;     count = (s32)(sizeof(kPath4Corner) / sizeof(kPath4Corner[0])); }
    else if (id == 14) { arr = kPathRock2Corner; count = (s32)(sizeof(kPathRock2Corner) / sizeof(kPathRock2Corner[0])); }
    else if (id == 24) { arr = kPathCornerAlt1;  count = (s32)(sizeof(kPathCornerAlt1) / sizeof(kPathCornerAlt1[0])); }
    else if (id == 25) { arr = kPathCornerAlt2;  count = (s32)(sizeof(kPathCornerAlt2) / sizeof(kPathCornerAlt2[0])); }
    else if (id == 26) { arr = kPathCornerAlt3;  count = (s32)(sizeof(kPathCornerAlt3) / sizeof(kPathCornerAlt3[0])); }
    else               { arr = nullptr;          count = 0; }
}

// Fetches point `point` (clamped to path length) of a native corner path OR per-actor center-ring taunt mark (20..23).
} // namespace
bool lookup_custom_path_point(s32 path, s32 point, NativePathPt& out) {
    const s32 id = path & 0xFF;
    if (id >= 20 && id <= 23) {
        const s32 a = id - 20;
        const s16 mx = static_cast<s16>(std::lround(g_ent.center_mark_x[a]));
        const s16 mz = static_cast<s16>(std::lround(g_ent.center_mark_z[a]));
        if (point <= 0)      out = { 0, 0, 0x0000u };
        else if (point == 1) out = { mx, mz, 0x0884u }; // 0x0884 matches stock Path 9 facing 0x800 (-Z toward hard cam!)
        else                 out = { mx, mz, 0x0005u };
        return true;
    }
    const NativePathPt* arr = nullptr;
    s32 count = 0;
    corner_path_table(id, arr, count);
    if (!arr || count <= 0) return false;
    const s32 idx = std::clamp(point, 0, count - 1);
    out = arr[idx];
    return true;
}

// Computes individual, non-crossing, side-matched center-ring taunt marks for all center-taunt actors:
//   - Excludes valets (entrance_partner_count < 0, actor 1) so a valet never pushes her wrestler off-center.
//   - Sorts actors by their ramp/apron entry side (-X first, +X second) so partners NEVER cross through (0,0)!
//   - Locks marks once any center-taunt actor enters phase >= 12 so targets never jump mid-walk.
void assign_center_ring_marks() {
    const s32 pcnt = static_cast<s32>(nm::entrance_partner_count());
    const s32 n = std::clamp(g_ent.group_count, 1, kMaxEntActors);
    const auto phases = nm::ptr<s32>(nm::addr::entrance_actor_phases);
    const auto wpaths = nm::ptr<u32>(nm::addr::entrance_walk_path);

    s32 center_actors[kMaxEntActors]{};
    s32 cn = 0;
    bool any_in_ring = false;
    for (s32 a = 0; a < n; ++a) {
        if (pcnt < 0 && a == 1) continue; // valet stays ringside
        if (g_ent.inring_paths[a] == 9) {
            center_actors[cn++] = a;
            if (phases[a] >= 12) any_in_ring = true;
        }
    }
    if (any_in_ring && cn >= 2 && (std::fabs(g_ent.center_mark_x[center_actors[0]]) > 1.0f ||
                                   std::fabs(g_ent.center_mark_x[center_actors[1]]) > 1.0f)) {
        return; // marks already locked for active in-ring walk
    }
    if (cn <= 1) {
        if (cn == 1) {
            // Round 8 Item #14: If any entering teammate uses a multi-corner turnbuckle path
            // (Austin 4-corner, Rock 2-corner, etc.), NEVER park their center-taunt partner at (0,0)
            // dead center of the ring diagonals! Place them cleanly off-diagonal at (0, -135).
            bool teammate_corner = false;
            for (s32 a = 0; a < n; ++a) {
                if (a != center_actors[0] && is_corner_path(g_ent.inring_paths[a])) {
                    teammate_corner = true;
                    break;
                }
            }
            g_ent.center_mark_x[center_actors[0]] = 0.0f;
            g_ent.center_mark_z[center_actors[0]] = teammate_corner ? -135.0f : 0.0f;
        }
        return;
    }
    // Sort by entry side X (-X left apron first -> negative mark, +X right apron second -> positive mark)
    auto side_key = [&](s32 a) -> f32 {
        const u32 pid = wpaths[a] & 0xFFu;
        if (pid == 6u || pid == 7u) return -100.0f + static_cast<f32>(a);
        if (pid == 5u || pid == 8u) return  100.0f + static_cast<f32>(a);
        const u32 ab = static_cast<u32>(nm::scene_actors());
        if (ab >= 0x80000000u && ab < 0x80800000u) {
            return static_cast<f32>(nm::view::SceneActorView::from(ab)[a].x());
        }
        return (a & 1) ? 50.0f : -50.0f;
    };
    std::sort(center_actors, center_actors + cn, [&](s32 a, s32 b) { return side_key(a) < side_key(b); });

    static constexpr f32 kMarks2[2][2] = { { -70.0f, 0.0f }, { 70.0f, 0.0f } };
    static constexpr f32 kMarks3[3][2] = { { -74.0f, 28.0f }, { 74.0f, 28.0f }, { 0.0f, -56.0f } };
    static constexpr f32 kMarks4[4][2] = { { -74.0f, 44.0f }, { 74.0f, 44.0f }, { -78.0f, -56.0f }, { 78.0f, -56.0f } };
    for (s32 i = 0; i < cn; ++i) {
        const s32 a = center_actors[i];
        if (cn == 2)      { g_ent.center_mark_x[a] = kMarks2[i][0]; g_ent.center_mark_z[a] = kMarks2[i][1]; }
        else if (cn == 3) { g_ent.center_mark_x[a] = kMarks3[i][0]; g_ent.center_mark_z[a] = kMarks3[i][1]; }
        else              { g_ent.center_mark_x[a] = kMarks4[i][0]; g_ent.center_mark_z[a] = kMarks4[i][1]; }
    }
}
namespace {

// Determines how many wrestlers enter together for `entrant` (1..4) and fills g_ent.group_slots:
//   - Tag 2v2: 2 (or 3/4 when Survivor Series / Multi-Man Tag team size is 3 or 4)
//   - Handicap 1v2 / 1v3: team B enters together as 2 or 3 wrestlers
//   - Wrestler + Valet: 2
s32 compute_entering_group(s32 entrant, s32 out_slots[kMaxEntActors]) {
    for (s32 i = 0; i < kMaxEntActors; ++i) out_slots[i] = -1;
    if (entrant < 0 || entrant > 3) return 1;
    out_slots[0] = entrant;
    s32 cnt = 1;
    const u32 mt = static_cast<u32>(static_cast<s32>(nm::match_type()));
    const s32 pcnt = static_cast<s32>(nm::entrance_partner_count());
    if ((mt & nm::consts::MatchType::kLayout4Picks) != 0u && (entrant & 1) == 0) {
        if (nm::ptr<s32>(nm::addr::match_slot_controllers)[entrant + 1] >= 0) {
            out_slots[cnt++] = entrant + 1;
        }
        const s32 sv_n = native::survivor_entrance_team_count();
        if (sv_n >= 3 && cnt == 2) {
            const s32 team = entrant / 2;
            for (s32 k = 2; k < sv_n && cnt < kMaxEntActors; ++k) {
                s32 ss = 0, cost = 0;
                if (native::survivor_entrance_member(team, k, &ss, &cost)) {
                    out_slots[cnt++] = -2 - k; // extra team member k (resolved via survivor_entrance_member)
                }
            }
        }
    } else if ((mt & 0x0Cu) == 0x08u && entrant == 1) {
        // Handicap 1v2 or 1v3: team B sits in slots 1, 2 (and 3 for 1v3).
        for (s32 s = 2; s <= 3 && cnt < kMaxEntActors; ++s) {
            if (is_match_competitor(s)) out_slots[cnt++] = s;
        }
    } else if (pcnt != 0) {
        out_slots[cnt++] = (entrant + 1 < 4) ? (entrant + 1) : -1;
    }
    return cnt;
}

} // namespace

void set_career_entrance_plan(const CareerEntrancePlan& plan) {
    g_career_plan = plan;
}

void clear_career_entrance_plan() {
    g_career_plan = CareerEntrancePlan{};
}

bool career_plan_active() {
    return g_career_plan.active;
}

bool career_skip_step(int32_t entrant, int32_t substep) {
    if (!g_career_plan.active) return false;
    if (entrant < 0 || entrant > 3) return false;
    const uint8_t bit = static_cast<uint8_t>(1u << entrant);
    if ((g_career_plan.skip_entrant_mask & bit) != 0u) return true;
    if ((g_career_plan.stage_rush_mask & bit) != 0u) return substep != 4;
    return false;
}

bool career_stage_rush_active() {
    if (!g_career_plan.active || g_career_plan.stage_rush_mask == 0u) return false;
    const s32 entrant = nm::entering_entrant();
    if (entrant < 0 || entrant > 3) return false;
    return (g_career_plan.stage_rush_mask & static_cast<uint8_t>(1u << entrant)) != 0u;
}

bool career_pre_cutscene_handoff_active() {
    return g_career_plan.active && g_career_plan.pre_cutscene_handoff;
}

bool career_skip_ring_intros_active() {
    return g_career_plan.active && g_career_plan.skip_ring_intros;
}

// Read F2 > GAME SETTINGS > FULL ENTRANCES (mod.toml "full_entrances", default ON).
bool enabled() {
    const recomp::config::ConfigValueVariant v =
        recomp::mods::get_mod_config_value("nomercy_arcade", "full_entrances");
    if (const auto* b = std::get_if<bool>(&v)) return *b;
    if (const auto* d = std::get_if<double>(&v)) return *d != 0.0;
    if (const auto* u = std::get_if<uint32_t>(&v)) return *u != 0u;
    if (const auto* s = std::get_if<std::string>(&v)) {
        return !s->empty() && (*s)[0] != '0' && (*s)[0] != 'f' && (*s)[0] != 'F';
    }
    return true;
}

// True while Full Entrances (or Career Stage Rush) is on and the ramp walk wants actors lifted to the ramp height.
bool ramp_lift_active() {
    return (enabled() || career_stage_rush_active()) && g_ent.ramp_lift_on;
}

// In pick_entrance_step's skip loop: stock skips sub-step 4 (steps 6/12/18/24).
// When Full Entrances is ON (or a Career stage rush is armed), keep sub-step 4!
bool skip_ring_walk_steps() {
    if (g_career_plan.active && g_career_plan.stage_rush_mask != 0u) return false;
    return !enabled();
}

// Ring-only arenas with match_start == "in_ring_taunt" (World Tour / VPW64) or no_stage when Full Entrances is OFF:
// skip all stage/ramp steps (0x02..0x19) and jump directly to 0x1A (all wrestlers in the ring + sequential spotlight taunts).
bool skip_to_in_ring_intro() {
    if (g_career_plan.active && g_career_plan.stage_rush_mask != 0u) return false;
    const int ms = arcade_arenas_match_start();
    if (ms == 1) return true;
    if (arcade_arenas_no_stage() && !enabled()) return true;
    return false;
}

// Ring-only arenas with match_start == "ringside_walk" (VPW2 Budokan/Dome/AKI Hall/Stadium):
// skip stage lighting, full-screen Tron, and stage emergence (sub 1..3); allow pre-entrance (sub 0 if present) & ringside walk (sub 4).
bool skip_no_stage_substep(s32 sub) {
    return arcade_arenas_no_stage() && sub != 4 && sub != 0;
}

// Tag Team matches (match_type & 2) and Handicap 1v2/1v3: skip followers who already entered with their team!
bool skip_tag_odd_entrant(s32 entrant) {
    if (!enabled() || entrant < 0 || entrant > 3) return false;
    const u32 mt = static_cast<u32>(static_cast<s32>(nm::match_type()));
    if ((mt & nm::consts::MatchType::kLayout4Picks) != 0u) {
        if ((entrant & 1) == 0) return false;
        const s32 even_active = nm::ptr<s32>(nm::addr::match_slot_controllers)[entrant - 1];
        return even_active >= 0;
    }
    if ((mt & 0x0Cu) == 0x08u && entrant >= 2 && is_match_competitor(1) && is_match_competitor(entrant)) {
        return true;
    }
    return false;
}

// Tag Team / Handicap 1v2 & 1v3: bring team members out together!
bool tag_partner_together(s32 entrant) {
    if (!enabled() || entrant < 0 || entrant >= 3) return false;
    const u32 mt = static_cast<u32>(static_cast<s32>(nm::match_type()));
    if ((mt & nm::consts::MatchType::kLayout4Picks) != 0u) {
        if ((entrant & 1) != 0) return false;
        const s32 partner_active = nm::ptr<s32>(nm::addr::match_slot_controllers)[entrant + 1];
        return partner_active >= 0;
    }
    if ((mt & 0x0Cu) == 0x08u && entrant == 1 && is_match_competitor(2)) {
        return true;
    }
    return false;
}

// Casts any 3rd/4th entering teammates (Handicap 1v3, 3v3/4v4 Tag & Survivor Series) into SceneActor slots 2..3.
void cast_extra_group_members(s32 flags) {
    if (!enabled()) return;
    const s32 entering = static_cast<s32>(nm::entering_entrant());
    s32 slots[kMaxEntActors]{};
    const s32 gcnt = compute_entering_group(entering, slots);
    g_ent.group_count = gcnt;
    for (s32 i = 0; i < kMaxEntActors; ++i) g_ent.group_slots[i] = slots[i];
    if (gcnt <= 2) return;

    const s32 team = (entering >= 2) ? 1 : 0;
    for (s32 a = 2; a < gcnt; ++a) {
        const s32 sl = slots[a];
        if (sl >= 0 && sl < 4) {
            const s32 bflags = *P<s32>(nm::addr::entrant_belt_flags + static_cast<u32>(sl * 4));
            native::wh_cast_entry_from_slot(a, sl, flags | bflags);
        } else if (sl <= -2) {
            const s32 k = -sl - 2;
            s32 ss = 0, cost = 0;
            if (native::survivor_entrance_member(team, k, &ss, &cost)) {
                *P<s32>(nm::addr::actor_modes + static_cast<u32>(a * 4)) = ss;
                *P<s32>(nm::addr::scene_cast_costumes + static_cast<u32>(a * 4)) = (cost & 3) | flags;
            }
        }
    }
    // Note: Do NOT overwrite nm::scene_men_count() here! During entrances it tracks the lead
    // entrance phase (starting at 0), and setting it > 0 stalls actors waiting at phase 0.
}

// Resets all full-entrance state and fog when the entrance sequence starts.
void on_entrances_begin() {
    g_ent = FullEntState{};
    reset_waiting_wrestlers();
    apply_entrance_fog_mode(0);
}

// Resets all full-entrance state and fog when the entrance sequence ends.
void on_entrances_end() {
    g_ent = FullEntState{};
    reset_waiting_wrestlers();
    apply_entrance_fog_mode(0);
    clear_career_entrance_plan();
}

// Called at the end of pick_entrance_step right after its switch (before restart_particles / aim_cam_focus).
void on_step_picked(s32 step, s32 sub, s32 entrant) {
    const bool rush_now = career_stage_rush_active();
    if (!enabled() && !rush_now) {
        g_ent.ramp_lift_on = false;
        apply_entrance_fog_mode(0);
        return;
    }

    if (step >= 0x1A || entrant < 0 || entrant > 3) {
        g_ent = FullEntState{};
        apply_entrance_fog_mode(0);
        return;
    }

    // Look up the entrant's superstar, entrance effects and fog style.
    const s32 id   = nm::ptr<s32>(nm::addr::match_slot_superstars)[entrant];
    const s32 cost = nm::ptr<s32>(nm::addr::match_slot_costumes)[entrant];
    const s32 fx   = native::media_entrance_fx(id, cost);
    const s32 fog  = fog_style_for_entrant(id, fx);

    if (sub == 1) {
        // Pre-pyro wide shot: start atmospheric fog & reset per-entrant handoff.
        g_ent = FullEntState{};
        apply_entrance_fog_mode(fog);
        nm::scene_fade_value() = 0;
        nm::fade_step() = 0;
        return;
    }

    if (sub == 3) {
        // Stock stage close shot in the full arena (or WWE '13 stage choreography when profiled):
        g_ent.ramp_lift_on    = false;
        g_ent.walkoff_ticks   = 0;
        g_ent.stage_ticks     = 0;
        g_ent.shot_ticks      = 0;
        g_ent.entrant_id      = id;
        g_ent.handoff         = StageHandoff{};
        g_ent.lights_up_now   = false;
        g_ent.cam_initialized = false;
        g_ent.cam_shot_id     = -1;
        g_ent.cam_fov         = 33.0f;
        g_ent.salute_pop_pt   = -1;
        g_ent.group_count     = compute_entering_group(entrant, g_ent.group_slots);
        // Staggered stage emergence (~0.5s / 28-32 ticks for rear pair; wider stagger for narrow openings)
        bool narrow_opening = false;
        f32 sx_st = 0.0f, sfront = 0.0f, min_x = 0.0f, max_x = 0.0f;
        if (rs::entrance_stage(&sx_st, &sfront) && rs::walkable_x_span(sfront + 200.0f, &min_x, &max_x)) {
            narrow_opening = (max_x - min_x) < 340.0f;
        }
        // Staggered stage emergence: leave stock 2-person / valet stage paths (0/1 and 3/4) unstaggered
        // so caa_step_entrance_stage_phases stays 100% in sync; stagger 3rd/4th rear stablemates cleanly!
        const bool is_valet_group = (static_cast<s32>(nm::entrance_partner_count()) < 0);
        // Round 9 Item 15: initialize valid stage walk paths for 3rd/4th teammates (stock
        // gta_pick_entrance_walk_path only fills walk_paths[0..1], leaving [2..3] stale) and
        // tighten emergence stagger so the 3rd teammate emerges promptly behind the front pair
        // and begins walking immediately with safe clearance.
        auto walk_paths = nm::ptr<u32>(nm::addr::entrance_walk_path);
        if (g_ent.group_count == 3) {
            walk_paths[2] = 0u; // center stage path cleanly behind front pair (paths 3 & 4)
            walk_paths[3] = 0xFFFFFFFFu;
        } else if (g_ent.group_count >= 4) {
            walk_paths[2] = 3u;
            walk_paths[3] = 4u;
        }
        g_ent.stage_delay_ticks[0] = 0;
        g_ent.stage_delay_ticks[1] = (!is_valet_group && narrow_opening && g_ent.group_count >= 3) ? 8 : 0;
        g_ent.stage_delay_ticks[2] = narrow_opening ? 18 : 12;
        g_ent.stage_delay_ticks[3] = narrow_opening ? 28 : 20;
        apply_entrance_fog_mode(fog);
        if (ent::in_full_arena_frame() && (fx & 0xF00) == 0) {
            native::cam_ease_light_colour(0x80, 0x80, 0x80, 0x80);
        }
        // Never carry a white flash or RDRAM previous-frame crossfade into the stage shot
        nm::scene_fade_value() = 0;
        nm::fade_step() = 0;
        if (static_cast<s32>(nm::screen_fade()) > 0) {
            nm::screen_fade() = 0;
        }
        return;
    }

    if (sub == 4) {
        // Continuous ramp walk -> ringside -> ring entry -> signature in-ring/turnbuckle/apron taunt!
        // Preserve g_ent.handoff captured at the end of sub-step 3 (or seed stage front for Career stage rush).
        const StageHandoff kept_handoff = g_ent.handoff;
        g_ent = FullEntState{};
        g_ent.handoff      = kept_handoff;
        g_ent.entrant_id   = id;
        g_ent.ramp_lift_on = true;
        g_ent.salute_pop_pt = -1;
        g_ent.group_count  = compute_entering_group(entrant, g_ent.group_slots);
        for (s32 a = 0; a < kMaxEntActors; ++a) g_ent.inring_paths[a] = 9;

        const u8 venue = nm::venue();
        const s32 r_pyro = rush_now ? -1 : ring_pyro_for_entrant(id, fx);
        if (r_pyro >= 0) {
            native::entrance_effect_sets(static_cast<s32>(venue), -1, r_pyro);
            g_ent.ring_pyro_armed = true;
        } else {
            native::entrance_effect_sets(-1, 0, 0);
        }

        g_ent.lights_up_armed = rush_now ? false : should_lights_up_on_taunt(id, fx);
        g_ent.lights_up_now   = false;
        apply_entrance_fog_mode(rush_now ? 0 : fog);

        // Career Stage Rush: spawn the called-out opponent right at the stage front where they just stood in the cutscene!
        if (rush_now && !arcade_arenas_no_stage()) {
            f32 sx = 0.0f, front = 0.0f;
            if (rs::entrance_stage(&sx, &front)) {
                g_ent.handoff = StageHandoff{};
                g_ent.handoff.valid = true;
                g_ent.handoff.has_partner = (static_cast<s32>(nm::entrance_partner_count()) != 0);
                g_ent.handoff.x[0] = g_ent.handoff.has_partner ? (sx - 38.0f) : sx;
                g_ent.handoff.z[0] = front + 96.0f;
                g_ent.handoff.facing[0] = 0x0800;
                g_ent.handoff.x[1] = sx + 38.0f;
                g_ent.handoff.z[1] = front + 96.0f;
                g_ent.handoff.facing[1] = 0x0800;
            }
        }

        // Ensure zero white screen flash or RDRAM previous-frame crossfade on hand-off from sub-step 3 to sub-step 4
        nm::scene_fade_value() = 0;
        nm::fade_step() = 0;
        if (static_cast<s32>(nm::screen_fade()) > 0) {
            nm::screen_fade() = 0;
        }

        // Choose ring-walk path(s) without 0x4000/0x2000 so set_floor_height_at leaves y = 0 outside the ring
        // and ent::lift_of_place() lifts smoothly by rs::ground_here(x, z) across every arena.
        bool slide = false;
        s32 path0 = pick_ring_path_for_entrant(id, slide);
        const s32 partner_cnt = nm::entrance_partner_count();
        const bool hanamichi = is_elevated_hanamichi();
        const bool no_stage = arcade_arenas_no_stage();
        // Suppress bottom-rope slide-in for apron-taunt wrestlers, tag teams, & elevated hanamichi (already at Y=90!).
        if (rush_now) {
            slide = !hanamichi && (partner_cnt == 0);
        } else if ((static_cast<u32>(static_cast<s32>(nm::entrance_style())) & 0xF0u) != 0u || partner_cnt > 0 || hanamichi) {
            slide = false;
        }

        const auto walk_paths = nm::ptr<s32>(nm::addr::entrance_walk_path);
        const bool hiac_ent = native::hiac_in_stock_arena();
        if (rush_now && !no_stage && !hanamichi) {
            // Career stage-callout rush: sprint STRAIGHT from the stage promo position down the center ramp
            // to the +Z apron (Path 8) and slide directly under the bottom rope into the ring!
            if (partner_cnt != 0) {
                // Match left (-X -> path 7) and right (+X -> path 8) without crossing over!
                if (g_ent.handoff.valid && g_ent.handoff.has_partner && g_ent.handoff.x[0] <= g_ent.handoff.x[1]) {
                    walk_paths[0] = 7;
                    walk_paths[1] = 8;
                } else {
                    walk_paths[0] = 8;
                    walk_paths[1] = 7;
                }
            } else {
                walk_paths[0] = 8;
                walk_paths[1] = -1;
            }
        } else if (hiac_ent && !hanamichi) {
            // Hell in a Cell (stage AND ring-only arenas): the ramp-side Cell Door (+Z wall, X in [-75, +75])
            // stands wide open during entrances for competitors, while accompanying valets/managers
            // (partner_cnt < 0) stay OUTSIDE the Cell perimeter (Round 9 Item 4).
            if (partner_cnt < 0) {
                walk_paths[0] = (slide || path0 == 8) ? 8 : 7;
                walk_paths[1] = (g_ent.handoff.valid && g_ent.handoff.x[1] < 0.0f) ? 6 : 5;
            } else if (partner_cnt > 0) {
                if (g_ent.handoff.valid && g_ent.handoff.has_partner && g_ent.handoff.x[0] > g_ent.handoff.x[1]) {
                    walk_paths[0] = 8;
                    walk_paths[1] = 7;
                } else {
                    walk_paths[0] = 7;
                    walk_paths[1] = 8;
                }
            } else {
                walk_paths[0] = (slide || path0 == 8) ? 8 : 7;
                walk_paths[1] = -1;
            }
        } else if (hanamichi) {
            // Elevated hanamichi (VPW2 Dome Road): ALL entrants (VPW2 and non-VPW alike) walk straight down
            // the Y=90 hanamichi to the +Z apron (paths 7/8), never turning sideways off the 90u drop!
            if (partner_cnt != 0) {
                if (g_ent.handoff.valid && g_ent.handoff.has_partner && g_ent.handoff.x[0] > g_ent.handoff.x[1]) {
                    walk_paths[0] = 8;
                    walk_paths[1] = 7;
                } else {
                    walk_paths[0] = 7;
                    walk_paths[1] = 8;
                }
            } else {
                walk_paths[0] = (path0 == 8) ? 8 : 7;
                walk_paths[1] = -1;
            }
        } else if (no_stage) {
            // Ring-only arenas (VPW2 Budokan/Tokyo Dome/AKI Hall/Outdoor Stadium): use authentic VPW2
            // corner-to-apron side walk-ins (Path 5 = +X corner, Path 6 = -X corner), alternating corners per entrant.
            if (partner_cnt != 0) {
                walk_paths[0] = 5;
                walk_paths[1] = 6;
            } else {
                walk_paths[0] = ((nm::entering_entrant() & 1) == 0) ? 6 : 5;
                walk_paths[1] = -1;
            }
        } else if (partner_cnt != 0) {
            // Pair actor 0 & actor 1 on opposite ring-walk sides (5 vs 6).
            // In SceneActor X coordinates: Path 5 curves toward +X ringside (kPath5ClearedXZ),
            // and Path 6 curves toward -X ringside. Match each actor to their CURRENT side
            // so tag partners / valets walk down separate parallel lanes without crossing over!
            s32 path1 = (path0 == 6) ? 5 : 6;
            if (g_ent.handoff.valid && g_ent.handoff.has_partner) {
                if (g_ent.handoff.x[0] <= g_ent.handoff.x[1]) {
                    path0 = 6;
                    path1 = 5;
                } else {
                    path0 = 5;
                    path1 = 6;
                }
            } else if (path0 != 5 && path0 != 6) {
                path0 = 5;
                path1 = 6;
            }
            walk_paths[0] = path0;
            walk_paths[1] = path1;
        } else {
            walk_paths[0] = path0;
            walk_paths[1] = -1;
        }
        g_ent.use_slide_entry = slide;
        // Assign distinct non-crossing ramp/apron lanes for 3rd and 4th entering teammates (Item 17):
        //   3 wrestlers: front pair on (6, 5), 3rd on (8) front apron
        //   4 wrestlers: front pair on (6, 5), rear pair on (7, 8) front-left/front-right
        if (g_ent.group_count >= 4) {
            walk_paths[2] = 7;
            walk_paths[3] = 8;
        } else if (g_ent.group_count == 3) {
            walk_paths[2] = 8;
            walk_paths[3] = -1;
        } else {
            walk_paths[2] = 0x1E;
            walk_paths[3] = -1;
        }
        nm::entrance_shot_phase() = 0;

        // Item 16: Continuous stage -> ramp animation handoff across the camera cut!
        // On Frame T (the exact frame sub-step 3 hands off to sub-step 4), pick_entrance_step()
        // resets actor phases to 0 while nm::actor_mode() is still -4. If left untouched, Frame T's
        // gwm_update_entrance_actor() runs case -4/phase 0 (snapping to standing idle -5 frame 0)
        // and step_actor_along_path() stalls 1 frame at point 0, causing a visible half-step jump.
        // Switch actor_mode to -10 immediately and advance handed-off actors straight into phase 4 /
        // waypoint 1 with normalized symbolic walk ID 0x00E1 while preserving their exact stride frame.
        if (g_ent.handoff.valid && !rush_now && !no_stage) {
            nm::actor_mode() = -10;
            const u32 ab = static_cast<u32>(nm::scene_actors());
            const auto phases = nm::ptr<s32>(nm::addr::entrance_actor_phases);
            const auto pma = nm::ptr<s32>(nm::addr::preview_man_animation);
            const s32 n_hand = std::clamp(g_ent.handoff.count, 1, kMaxEntActors);
            if (is_valid_rdram_ptr(ab)) {
                const auto actors = nm::view::SceneActorView::from(ab);
                for (s32 a = 0; a < n_hand; ++a) {
                    const auto rec = actors[a];
                    phases[a] = 4;
                    pma[a] = 1;
                    rec.x() = g_ent.handoff.x[a];
                    rec.z() = g_ent.handoff.z[a];
                    rec.facing() = g_ent.handoff.facing[a];
                    const u16 cur_af = static_cast<u16>(static_cast<s16>(rec.anim_file()));
                    const s32 walk_af = static_cast<s32>(native::ssd_actor_animation_file((s32)rec.addr(), 0x00E1));
                    rec.wanted_animation() = 0x00E1;
                    rec.anim_change() = 0;
                    if (cur_af != 0u && walk_af > 0 && static_cast<u16>(walk_af) == cur_af &&
                        g_ent.handoff.resume_walk[a]) {
                        rec.animation() = 0x00E1;
                        g_ent.handoff.resume_walk[a] = false;
                    }
                }
            }
        }
        return;
    }

    // Any other sub-step (video, title card, etc.): disable ramp lift & fog
    g_ent.ramp_lift_on = false;
    apply_entrance_fog_mode(0);
}

// Called at the start of run_entrance_step. Returns true if run_entrance_step should return immediately.
bool run_step_pre(s32 step) {
    // Career Mode Pre-Cutscene Player Entrance hand-off:
    // Once the player's entrance finishes (or on World Tour in-ring-only arenas), seamlessly hand off
    // inside ovl_b straight to sequence 0x29 (the in-ring call-out cinematic) without leaving the arena!
    if (career_pre_cutscene_handoff_active()) {
        const bool wt_skip = (arcade_arenas_match_start() == 1 && step >= 0x02);
        if (step == 0x1A || step == 0x1D || step == 0x1E || wt_skip) {
            apply_entrance_fog_mode(0);
            native::entrance_effect_sets(-1, 0, 0);
            native::media_play_song(0, 8, 0x50);
            arcade_entrance_media_native(0, 0, 0);
            native::close_scene_show(0);
            nm::actor_mode_3() = -1;
            nm::actor_mode_2() = -1;
            nm::actor_mode_1() = -1;
            nm::actor_modes()  = -1;
            nm::actor_mode()   = -1;
            nm::entrant_word() = 0;
            g_ent = FullEntState{};
            clear_career_entrance_plan();
            nm::screen_fade() = -0xFF;
            nm::menu_screen() = 23;
            nm::front_end_sequence() = 0x29;
            nm::save_screen_kind() = 0;
            nm::front_end_timer() = 0;
            nm::save_state() = 0;
            nm::save_request() = 0;
            return true;
        }
    }

    // Career Mode Post-Cutscene direct-to-match handoff (skip in-ring intros once rush/opponent entrance completes).
    if (career_skip_ring_intros_active() && step == 0x1A) {
        apply_entrance_fog_mode(0);
        nm::entrant_word() = 0;
        g_ent.lights_up_now = false;
        g_ent.ramp_lift_on  = false;
        nm::front_end_sequence() = 0x1D;
        return true;
    }

    // World Tour / VPW64 ("in_ring_taunt", match_start == 1):
    // Skip No Mercy's separate entrance screen (screen == 42) completely while still black and transition
    // straight into run_match() (step 0x1E -> front_end_mode = -2), where native_wt_intro.cpp runs the authentic
    // zero-cut live-match camera & standing-taunt intro seamlessly before the bell!
    if (arcade_arenas_match_start() == 1 && step >= 0x02 && step < 0x1E) {
        apply_entrance_fog_mode(0);
        nm::scene_fade_value() = 0;
        nm::fade_step() = 0;
        nm::screen_fade() = -0xFF;
        nm::front_end_sequence() = 0x1E;
        return true;
    }

    // Ring-only arenas without match_start == 1 when Full Entrances is OFF (e.g. VPW2 ring-only):
    // All match wrestlers start inside the ring in their corners -> wide establishing shot (0x1B) ->
    // sequential spotlight close-up + nameplate + standing/in-ring taunt per wrestler (0x1C) ->
    // brief wide zoom-out -> clean fade to black (0x1D) -> match start (0x1E)!
    if (arcade_arenas_no_stage() && step == 0x1A) {
        apply_entrance_fog_mode(0);
        nm::scene_fade_value() = 0;
        nm::fade_step() = 0;
        native::cam_ease_light_colour(0x80, 0x80, 0x80, 0xFF);
        g_ent.inring_intro_stage     = 0;
        g_ent.inring_order_idx       = 0;
        g_ent.inring_intro_actor     = 0;
        g_ent.inring_intro_ticks     = 0;
        g_ent.inring_taunt_done_tick = -1;
        g_ent.inring_pullback_tick   = -1;
        g_ent.inring_taunt_cmd       = -5;
        g_ent.inring_taunt_triggered = false;
        g_ent.cam_initialized        = false;
        g_ent.cam_shot_id            = -1;
        return false;  // let case 0x1A spawn all 2/3/4 wrestlers in the ring and advance to 0x1B
    }
    if (arcade_arenas_no_stage() && (step == 0x1B || step == 0x1C || step == 0x1D)) {
        apply_entrance_fog_mode(0);
        nm::scene_fade_value() = 0;
        nm::fade_step() = 0;
        native::cam_ease_light_colour(0x80, 0x80, 0x80, 0xFF);

        if (step != 0x1D) {
            // Crisp fade-in from black to full bright (0)
            s32 fade = nm::screen_fade();
            if (fade < 0) {
                fade = std::min(0, fade + 24);
                nm::screen_fade() = fade;
            } else if (fade > 0) {
                nm::screen_fade() = 0;
            }
        }

        // Count the wrestlers actually present and build the spotlight order.
        const s32 raw_n = std::clamp(static_cast<s32>(nm::scene_men_count()), 1, 4);
        s32 n_men = 0;
        const auto slot_ctrls = nm::ptr<s32>(nm::addr::match_slot_controllers);
        const auto slot_stars = nm::ptr<s32>(nm::addr::match_slot_superstars);
        for (s32 i = 0; i < raw_n; i++) {
            const s32 active = slot_ctrls[i];
            const s32 sid    = slot_stars[i];
            if (active >= 0 && sid > 0) n_men = i + 1;
            else break;
        }
        if (n_men < 1) n_men = 1;
        const bool is_tag = (n_men == 4) &&
                            ((static_cast<u32>(static_cast<s32>(nm::match_type())) & nm::consts::MatchType::kLayout4Picks) != 0u);

        // Authentic WCW vs. nWo: World Tour / VPW64 spotlight order (always ends on P1 / Team A):
        //   Singles: P2 (1) -> P1 (0)
        //   3-Way:   P3 (2) -> P2 (1) -> P1 (0)
        //   Tag 2v2: Team B (2, 3) -> Team A (0, 1)
        //   4-Way:   P4 (3) -> P3 (2) -> P2 (1) -> P1 (0)
        if (n_men == 1) {
            g_ent.inring_order[0] = 0;
        } else if (n_men == 2) {
            g_ent.inring_order[0] = 1; g_ent.inring_order[1] = 0;
        } else if (n_men == 3) {
            g_ent.inring_order[0] = 2; g_ent.inring_order[1] = 1; g_ent.inring_order[2] = 0;
        } else if (is_tag) {
            g_ent.inring_order[0] = 2; g_ent.inring_order[1] = 3;
            g_ent.inring_order[2] = 0; g_ent.inring_order[3] = 1;
        } else {
            g_ent.inring_order[0] = 3; g_ent.inring_order[1] = 2;
            g_ent.inring_order[2] = 1; g_ent.inring_order[3] = 0;
        }

        const u32 actors_base = static_cast<u32>(nm::scene_actors());

        // Always pick a TRUE stationary in-ring standing taunt via superstar_move_query (0x8000ADC8):
        //   0x82 = Special/Main Standing Taunt (slot 227)
        //   0x83 = Standing Taunt 001 (slot 228)
        //   0x84 = Standing Taunt 002 (slot 229)
        //   0x85 = Standing Taunt 003 (slot 230)
        // NEVER use 0xE0 (stage entrance walk-out, which has forward root motion -> walking in place!)
        // and NEVER use 0xE2 turnbuckle climbs!
        auto pick_standing_taunt = [&](s32 i, nm::view::SceneActorView rec) -> s16 {
            const s32 sid = slot_stars[i];
            u16 q82 = 0u, q83 = 0u;
            s16 chosen = -5;
            if (sid > 0) {
                for (s32 q : { 0x82, 0x83, 0x84, 0x85 }) {
                    const u16 anim = static_cast<u16>(static_cast<u32>(native::entrance_stage_taunt_query(sid, q)) & 0xFFFFu);
                    if (q == 0x82) q82 = anim;
                    if (q == 0x83) q83 = anim;
                    if (anim >= 0x2DD9u && anim <= 0x4C02u && anim != 0x2DDEu) {
                        chosen = (s16)anim;
                        break;
                    }
                }
            }
            if (chosen < 0) {
                const u16 inring_anim = rec.at<u16>(kSceneActorInRingTauntOffset);
                if (inring_anim >= 0x2DD9u && inring_anim <= 0x4C02u && classify_inring_taunt(inring_anim) == 9) {
                    chosen = (s16)inring_anim;
                }
            }
            if (std::getenv("WCW_QA_STATE")) {
                std::fprintf(stderr,
                    "[inring_taunt] actor=%d sid=0x%04X q82=%04X q83=%04X E2=%04X -> chosen=0x%04X\n",
                    i, sid, (unsigned)q82, (unsigned)q83,
                    (unsigned)static_cast<u16>(rec.at<u16>(kSceneActorInRingTauntOffset)),
                    (unsigned)(u16)chosen);
            }
            return chosen;
        };

        // Determine desired animation command per actor (-5 = calm standing idle, >0 = standing taunt anim ID).
        s16 desired_cmd[4] = { -5, -5, -5, -5 };
        const s32 ord_idx = std::clamp(g_ent.inring_order_idx, 0, n_men - 1);
        const s32 cur     = std::clamp(g_ent.inring_order[ord_idx], 0, n_men - 1);
        g_ent.inring_intro_actor = cur;

        if (step == 0x1C && g_ent.inring_intro_stage == 1 && is_valid_rdram_ptr(actors_base)) {
            const auto cur_rec = nm::view::SceneActorView::from(actors_base)[cur];
            if (!g_ent.inring_taunt_triggered) {
                if (g_ent.inring_intro_ticks >= 12) {
                    g_ent.inring_taunt_cmd       = pick_standing_taunt(cur, cur_rec);
                    g_ent.inring_taunt_triggered = true;
                    desired_cmd[cur]             = g_ent.inring_taunt_cmd;
                }
            } else if (g_ent.inring_taunt_done_tick < 0 && g_ent.inring_pullback_tick < 0) {
                desired_cmd[cur] = g_ent.inring_taunt_cmd;
            }
        }

        // Keep all corner wrestlers spawned, rendered, and animating via scene_cast_values[i]:
        // - actor_mode == -3 ((-3)+0xE = 11 -> L_801100A0) drives wanted_animation directly from scene_cast_values[i]
        //   without entering the stock turnbuckle-climb state machine (case 3 / mode -0xB).
        // - Keep running this in step 0x1D too so wrestlers NEVER drop to Y=0 (sinking into mat) during fade-out!
        nm::actor_mode_3() = -3;
        nm::actor_mode_2() = -3;
        nm::actor_mode_1() = -3;
        nm::actor_modes()  = -3;
        nm::actor_mode()   = -3;
        native::ssd_place_all_men_for_ring_intros(0);  // also seeds 0xE2 into scene_cast_values[i], overridden below

        // Override scene_cast_values[i] AFTER func_80108FF4(0) so L_801100A0 drives wanted_animation with our exact command!
        const auto actor_phases = nm::ptr<s32>(nm::addr::entrance_actor_phases);
        const auto anim_cmds    = nm::ptr<s32>(nm::addr::scene_cast_values);
        for (s32 i = 0; i < n_men; i++) {
            actor_phases[i] = 4;
            anim_cmds[i]    = static_cast<s32>(desired_cmd[i]);
        }

        // Position all active wrestlers in authentic World Tour / VPW64 diagonal ring corners (Y = 90.0f),
        // safely inside the ±227 ropes and facing directly inward toward ring center / their diagonal opponent.
        // Render/camera X = -actor X; facing ang = atan2(target_rx - rx, target_rz - rz) in 0..4095 units.
        if (is_valid_rdram_ptr(actors_base)) {
            static constexpr f32 kPos2[2][3] = {
                {  150.0f, 90.0f, -145.0f },   // Slot 0 (P1): near-right diagonal corner
                { -150.0f, 90.0f,  145.0f },   // Slot 1 (P2): far-left diagonal corner
            };
            static constexpr f32 kPos3[3][3] = {
                {  150.0f, 90.0f, -145.0f },
                { -150.0f, 90.0f,  145.0f },
                {  150.0f, 90.0f,  145.0f },
            };
            static constexpr f32 kPos4Way[4][3] = {
                {  150.0f, 90.0f, -145.0f },
                { -150.0f, 90.0f,  145.0f },
                { -150.0f, 90.0f, -145.0f },
                {  150.0f, 90.0f,  145.0f },
            };
            static constexpr f32 kPosTag[4][3] = {
                {  155.0f, 90.0f, -105.0f },   // Slot 0 (Team A #1)
                {  105.0f, 90.0f, -155.0f },   // Slot 1 (Team A #2)
                { -155.0f, 90.0f,  105.0f },   // Slot 2 (Team B #1)
                { -105.0f, 90.0f,  155.0f },   // Slot 3 (Team B #2)
            };
            const auto actors = nm::view::SceneActorView::from(actors_base);
            for (s32 i = 0; i < n_men; i++) {
                const auto rec = actors[i];
                const f32* p = (n_men <= 2) ? kPos2[i % 2]
                             : (n_men == 3) ? kPos3[i % 3]
                             : (is_tag ? kPosTag[i % 4] : kPos4Way[i % 4]);
                const f32 ang = std::atan2(-p[0], -p[2]);  // actor fwd = (+sin, +cos) => render fwd = (-sin, +cos) toward (0, 0)
                const s32 fac = ((s32)std::lround(ang * 4096.0f / 6.283185307f)) & 0xFFF;
                rec.x() = p[0];
                rec.y() = p[1];
                rec.z() = p[2];
                rec.facing() = fac;
            }
        }

        // Step 0x1D: clean fade-to-black while holding wide ring shot & wrestlers firmly at Y = 90.0f!
        if (step == 0x1D) {
            nm::entrant_word() = 0;
            g_ent.lights_up_now = false;
            g_ent.ramp_lift_on  = false;
            s32 fade = nm::screen_fade();
            if (fade > 0) fade = 0;
            fade -= 16;
            if (fade <= -0xFF) {
                nm::screen_fade() = -0xFF;
                nm::front_end_sequence() = 0x1E;
            } else {
                nm::screen_fade() = fade;
            }
            return true;
        }

        // Pressing START skips straight to the match bell
        if (native::hooks_page_wait(0) != 0) {
            g_ent.inring_intro_stage = 2;
            nm::front_end_sequence() = 0x1D;
            return true;
        }

        if (step == 0x1B) {
            // Phase 1: Wide establishing ring sweep (1.2s) showing all wrestlers facing across the ring
            g_ent.inring_intro_ticks++;
            if (g_ent.inring_intro_ticks >= 36) {
                nm::front_end_sequence() = 0x1C;
                g_ent.inring_intro_stage     = 1;
                g_ent.inring_order_idx       = 0;
                g_ent.inring_intro_actor     = g_ent.inring_order[0];
                nm::entering_entrant()       = g_ent.inring_intro_actor;
                g_ent.inring_intro_ticks     = 0;
                g_ent.inring_taunt_done_tick = -1;
                g_ent.inring_pullback_tick   = -1;
                g_ent.inring_taunt_triggered = false;
            }
            return true;
        }

        // step == 0x1C, Stage 1: sequential corner spotlight (Beat A approach -> Beat B taunt+nameplate -> Beat C pullback)
        if (g_ent.inring_intro_stage == 1) {
            nm::entering_entrant() = cur;

            // Show superstar nameplate ONLY during Beat B (taunt active, hidden cleanly during Beat A & Beat C)
            if (g_ent.inring_taunt_triggered && g_ent.inring_pullback_tick < 0) {
                const s32 name_ptr = native::wh_slot_superstar_name(cur);
                native::hooks_sprite_request(name_ptr, 0xF0, 0xB4, 0x8030, 0x800);
            }

            // Detect standing taunt completion cleanly so it transitions to idle (-5) without looping
            if (is_valid_rdram_ptr(actors_base) && g_ent.inring_taunt_triggered &&
                g_ent.inring_taunt_done_tick < 0 && g_ent.inring_intro_ticks >= 24) {
                const auto rec   = nm::view::SceneActorView::from(actors_base)[cur];
                const s16 frame  = rec.frame();
                const s16 length = rec.length();
                if (length > 5 && frame >= length - 2) {
                    g_ent.inring_taunt_done_tick = g_ent.inring_intro_ticks;
                    anim_cmds[cur] = -5;
                }
            }

            g_ent.inring_intro_ticks++;

            // Enter Beat C (pullback, nameplate off) after taunt completes (with a brief beat) or max cap
            if (g_ent.inring_pullback_tick < 0) {
                const bool taunt_finished = (g_ent.inring_taunt_done_tick >= 0 &&
                                             g_ent.inring_intro_ticks >= g_ent.inring_taunt_done_tick + 8 &&
                                             g_ent.inring_intro_ticks >= 56) ||
                                            (g_ent.inring_intro_ticks >= 96);
                if (taunt_finished) {
                    g_ent.inring_pullback_tick = g_ent.inring_intro_ticks;
                    anim_cmds[cur] = -5;
                }
            } else if (g_ent.inring_intro_ticks >= g_ent.inring_pullback_tick + 10) {
                anim_cmds[cur] = -5;
                g_ent.inring_order_idx++;
                g_ent.inring_intro_ticks     = 0;
                g_ent.inring_taunt_done_tick = -1;
                g_ent.inring_pullback_tick   = -1;
                g_ent.inring_taunt_triggered = false;
                if (g_ent.inring_order_idx >= n_men) {
                    g_ent.inring_intro_stage = 2;
                } else {
                    g_ent.inring_intro_actor = g_ent.inring_order[g_ent.inring_order_idx];
                }
            }
            return true;
        }

        // Phase 3: Final wide hard-cam ring shot right before fade-out to match bell (0.67s)
        g_ent.inring_intro_ticks++;
        if (g_ent.inring_intro_ticks >= 20) {
            nm::front_end_sequence() = 0x1D;
        }
        return true;
    }
    // From here on: Full Entrances handling for stage/ramp arenas (also active during Career Stage Rush
    // and mid-cutscene Career stage-callout entrances where the opponent enters to their music & stage taunt).
    const bool stage_callout_ent =
        ((static_cast<s16>(nm::menu_screen()) == 42 || static_cast<s16>(nm::menu_screen()) == 23) &&
         static_cast<s32>(nm::front_end_actor_mode()) == 1 &&
         native::story_stage_promo_mode());
    if (!enabled() && !career_stage_rush_active() && !stage_callout_ent) {
        arcade_view_set_entrance_fog(0, 0.0f, 0.0f, 0.0f, 2200.0f, 160.0f, false);
        return false;
    }

    const bool pre_pyro  = is_pre_pyro_step(step);
    const bool stage     = is_stage_step(step);
    const bool ring_walk = is_ring_walk_step(step);

    // Clean fade-to-black into match (step 0x1D) instead of stock's blinding +0xFF white flash
    if (step == 0x1D) {
        apply_entrance_fog_mode(0);
        nm::entrant_word() = 0;
        g_ent.lights_up_now = false;
        g_ent.ramp_lift_on  = false;
        s32 fade = nm::screen_fade();
        if (fade > 0) fade = 0;
        fade -= 12;
        if (fade <= -0xFF) {
            nm::screen_fade() = -0xFF;
            nm::front_end_sequence() = 0x1E;
        } else {
            nm::screen_fade() = fade;
        }
        return true;
    }

    // Never draw the N64 RDRAM previous-frame crossfade during entrances (renders white in native D3D11)
    if (pre_pyro || stage || ring_walk) {
        nm::scene_fade_value() = 0;
        nm::fade_step() = 0;
    }

    // Never allow a white fade (+0xFF) during Full Entrances
    if (pre_pyro || stage || ring_walk) {
        const s32 ssk = nm::save_screen_kind();
        if (ssk != 0 && (ssk & 1) == 0) {
            if ((pre_pyro || stage) && (ssk & 0xC0) == 0) {
                // Seamless ZERO-FLASH hand-off from pre-pyro -> stage and stage -> ramp walk!
                nm::screen_fade() = 0;
                if (pre_pyro) nm::front_end_timer() = 0x100;
                nm::save_screen_kind() = ssk | 1;
            } else {
                // Clean fade-to-black (-0xFF) between entrants or on player skip (A/Start)
                s32 fade = nm::screen_fade();
                if (fade > 0) fade = 0;
                fade -= 16;
                if (fade <= -0xFF) {
                    nm::screen_fade() = -0xFF;
                    nm::front_end_timer() = 0;
                    nm::save_screen_kind() = ssk | 1;
                } else {
                    nm::screen_fade() = fade;
                    native::entrances_lighting();
                    update_w13_fog_frame();
                    return true;
                }
            }
        }
    }

    // Sub-step 3 (stage):
    //   1. NEVER allow front_end_timer to cut off the stage/ramp taunt while scene_men_count < 8!
    //   2. Once the stage/ramp taunt finishes (scene_men_count >= 8) and the wrestler strides forward
    //      onto the top of the ramp, capture exact actor (x, z) and transition seamlessly (ZERO flash!)
    //      directly into sub-step 4 (continuous ramp walk)!
    if (stage && static_cast<s32>(nm::save_screen_kind()) == 0) {
        const s32 lead = nm::scene_men_count();
        if (lead < 8) {
            g_ent.walkoff_ticks = 0;
            // Hold timer below stock's 0x150 cutoff so long stage/ramp taunts ALWAYS finish completely!
            if (static_cast<s32>(nm::front_end_timer()) >= 0x140) {
                nm::front_end_timer() = 0x138;
            }
        } else if (stage_callout_ent) {
            // Career stage callout entrance: stop RIGHT ON THE STAGE once the stage taunt completes
            // (do NOT walk down the ramp!) and return true so run_entrance_step does NOT clear
            // save_screen_kind via chs_advance_entrance_sequence before case 43 sees completion!
            arcade_view_set_entrance_fog(0, 0.0f, 0.0f, 0.0f, 2200.0f, 160.0f, false);
            native::cam_ease_light_colour(0x80, 0x80, 0x80, 0x80);
            nm::screen_fade() = 0;
            nm::save_screen_kind() = 3;
            return true;
        } else {
            g_ent.walkoff_ticks++;
            const u32 ab = static_cast<u32>(nm::scene_actors());
            f32 z0 = 2000.0f;
            if (is_valid_rdram_ptr(ab)) {
                z0 = nm::view::SceneActorView::from(ab).z();
            }
            f32 sx = 0.0f, front = 1800.0f;
            const bool has_stage = rs::entrance_stage(&sx, &front);
            // Hand off once they have stepped forward onto the top of the ramp (~38 frames or past stage lip)
            if (g_ent.walkoff_ticks >= 38 || (has_stage && g_ent.walkoff_ticks >= 18 && z0 <= front - 25.0f)) {
                g_ent.handoff = StageHandoff{};
                if (ent::in_full_arena_frame() && is_valid_rdram_ptr(ab) && z0 > 520.0f) {
                    const auto actors = nm::view::SceneActorView::from(ab);
                    const s32 gcnt = std::clamp(g_ent.group_count, 1, kMaxEntActors);
                    g_ent.handoff.valid       = true;
                    g_ent.handoff.has_partner = (gcnt >= 2) || (static_cast<s32>(nm::entrance_partner_count()) != 0);
                    g_ent.handoff.count       = g_ent.handoff.has_partner ? std::max(gcnt, 2) : 1;
                    for (s32 a = 0; a < g_ent.handoff.count; ++a) {
                        const auto rec_a = actors[a];
                        g_ent.handoff.x[a]           = rec_a.x();
                        g_ent.handoff.z[a]           = std::max(static_cast<f32>(rec_a.z()), 540.0f);
                        g_ent.handoff.facing[a]      = rec_a.facing();
                        g_ent.handoff.walk_anim[a]   = static_cast<u16>(static_cast<s16>(rec_a.anim_file()));
                        g_ent.handoff.walk_frame[a]  = rec_a.frame();
                        g_ent.handoff.resume_walk[a] = (g_ent.handoff.walk_frame[a] > 0);
                    }
                }
                // QA-14: Preserve lower-third entrance nameplate timer across the stage -> ramp camera cut
                // so the wrestler's name graphic stays on-screen for its full TV-style hold & fade-out!
                const s32 cur_ew = nm::entrant_word();
                const s32 cur_np_t = cur_ew & 0xFF;
                g_ent.nameplate_entrant = nm::entering_entrant();
                g_ent.nameplate_t = (cur_np_t >= 1 && cur_np_t <= 0x90) ? cur_np_t : 1;
                // Trigger immediate zero-flash advance to sub-step 4 (6/12/18/24)!
                nm::screen_fade() = 0;
                nm::save_screen_kind() = 3;
            }
        }
    }

    // Sub-step 4 (ramp -> ring):
    // Hold step completion while tag partner / walking valet is still finishing OR Kane's ringpost fire hold is active.
    g_ent.held_phase = false;
    if (ring_walk) {
        if (g_ent.pyro_hold_ticks > 0) {
            g_ent.pyro_hold_ticks--;
        }
        if (static_cast<s32>(nm::save_screen_kind()) == 0) {
            const auto phases = nm::ptr<s32>(nm::addr::entrance_actor_phases);
            const s32 p0 = phases[0];
            const s32 pcnt = static_cast<s32>(nm::entrance_partner_count());
            const s32 gcnt = std::max(std::clamp(g_ent.group_count, 1, kMaxEntActors), (pcnt != 0) ? 2 : 1);
            // During Career Stage Rush with a valet (pcnt < 0), the wrestler sprints into the ring while
            // the valet walks down normally to ringside; let the valet reach ringside (capped at 5s).
            static int s_rush_valet_wait = 0;
            if (p0 < 0xF) s_rush_valet_wait = 0;
            bool wait_partner = false;
            for (s32 a = 1; a < gcnt; ++a) {
                if (phases[a] < 0xF) { wait_partner = true; break; }
            }
            if (career_stage_rush_active() && pcnt < 0 && p0 >= 0xF && wait_partner) {
                if (++s_rush_valet_wait > 150) wait_partner = false;
            }
            const bool wait_pyro = (g_ent.pyro_hold_ticks > 0);
            if (p0 >= 0xF && (wait_partner || wait_pyro)) {
                g_ent.saved_phase0 = p0;
                phases[0] = 0xE;
                g_ent.held_phase = true;
            }
        }
    }

    return false;
}

// Called at the end of run_entrance_step.
void run_step_post(s32 step) {
    const bool stage_callout_ent =
        ((static_cast<s16>(nm::menu_screen()) == 42 || static_cast<s16>(nm::menu_screen()) == 23) &&
         static_cast<s32>(nm::front_end_actor_mode()) == 1 &&
         native::story_stage_promo_mode());
    if (!enabled() && !career_stage_rush_active() && !stage_callout_ent) return;

    const bool pre_pyro  = is_pre_pyro_step(step);
    const bool stage     = is_stage_step(step);
    const bool ring_walk = is_ring_walk_step(step);

    if (g_ent.held_phase && static_cast<s32>(nm::entrance_actor_phases()) == 0xE) {
        nm::entrance_actor_phases() = g_ent.saved_phase0;
    }
    g_ent.held_phase = false;

    // Never draw the N64 RDRAM previous-frame crossfade on stock stage camera cuts (renders white in native D3D11)
    if (pre_pyro || stage || ring_walk) {
        nm::scene_fade_value() = 0;
        nm::fade_step() = 0;
    }

    if ((pre_pyro || stage || ring_walk) && static_cast<s32>(nm::screen_fade()) > 0) {
        nm::screen_fade() = 0;
    }

    if (step == 0x1E) {
        nm::screen_fade() = -0xFF;
        apply_entrance_fog_mode(0);
        nm::entrant_word() = 0;
        g_ent.lights_up_now = false;
        g_ent.ramp_lift_on  = false;
        clear_career_entrance_plan();
        return;
    }

    // Apply iconic Kane red / Brood red / Undertaker blue lighting during pre-pyro wide shot too
    if (pre_pyro) {
        const s32 entrant = nm::entering_entrant();
        if (entrant >= 0 && entrant < 4) {
            const s32 id = nm::ptr<s32>(nm::addr::match_slot_superstars)[entrant];
            if (id == 0x0004 || id == 0x0408 || id == 0x0003 || id == 0x000A) {
                native::entrances_lighting();
            }
        }
    }

    if (step >= 0x1A) {
        apply_entrance_fog_mode(0);
        nm::entrant_word() = 0;
        g_ent.nameplate_t = 0;
        g_ent.nameplate_entrant = -1;
        g_ent.lights_up_now = false;
        g_ent.ramp_lift_on  = false;
    } else if (pre_pyro || stage || ring_walk) {
        update_w13_fog_frame();
    } else {
        arcade_view_set_entrance_fog(0, 0.0f, 0.0f, 0.0f, 2200.0f, 160.0f, false);
    }
}

s32 step_ramp_nameplate(s32 entering_entrant) {
    if (!enabled()) return 0;
    if (g_ent.nameplate_entrant == entering_entrant && g_ent.nameplate_t >= 1 && g_ent.nameplate_t <= 0x90) {
        const s32 word = ((s32)(g_ent.nameplate_entrant << 8) | (g_ent.nameplate_t & 0xFF));
        g_ent.nameplate_t++;
        return word;
    }
    return 0;
}

// Keeps all earlier match entrants standing inside the ring watching subsequent entrances
// (in corners opposite the ramp), and dynamically steers them out of the way whenever an
// incoming wrestler approaches or needs a corner turnbuckle (Stone Cold 4-corner, Rock 2-corner,
// 1/2-corner taunts, center taunt, or ring entry).
bool place_other_entrance_actors(int32_t first) {
    // Only manage waiting ring wrestlers during actual match entrance sequences (screen 42, mode 1).
    if (static_cast<s16>(nm::menu_screen()) != static_cast<s16>(nm::consts::MenuScreenId::kEntrance) ||
        static_cast<s32>(nm::front_end_actor_mode()) != 1) {
        return false;
    }
    if (career_pre_cutscene_handoff_active()) return false;

    const s32 seq = static_cast<s32>(nm::front_end_sequence());
    if (seq < 2 || seq >= 0x1A) return false;
    const s32 sub = (seq - 2) % 6;
    const bool arena_vis = (sub == 1) || (sub == 4) ||
                           (sub == 3 && (static_cast<s32>(nm::scene_arena()) == 0 || ent::in_full_arena_frame()));

    const u32 actors_base = static_cast<u32>(nm::scene_actors());
    if (!is_valid_rdram_ptr(actors_base)) return false;
    const auto actors = nm::view::SceneActorView::from(actors_base);

    if (!arena_vis) {
        for (s32 a = first; a < 4; ++a) {
            actors[a].draw_flags() = 0x80;
            nm::ptr<s32>(nm::addr::entrance_other_actor_superstar_0)[a] = -1;
        }
        return true;
    }

    const s32 entering    = static_cast<s32>(nm::entering_entrant());
    const s32 partner_cnt = static_cast<s32>(nm::entrance_partner_count());
    const s32 partner_slot = (partner_cnt > 0) ? (entering + 1) : -1;

    // When a new entrant's entrance begins, reset waiting wrestlers so each already-in-ring wrestler
    // starts stationary in an ideal watching corner instead of walking across the ring during fade-in!
    if (entering != g_waiter_last_entrant) {
        g_waiter_last_entrant = entering;
        for (auto& ww : g_waiters) {
            ww.initialized = false;
            ww.moving = false;
            ww.dodge_hold = 0;
        }
    }

    // Collect every match competitor who is already in the ring before the current entrant(s).
    s32 waiting_slots[4]{};
    s32 waiting_n = 0;
    for (s32 e = 0; e < 4; ++e) {
        if (e == entering || e == partner_slot) continue;
        if (!is_match_competitor(e)) continue;
        const bool already_in = (e < entering) ||
                                (g_career_plan.active && ((g_career_plan.skip_entrant_mask & static_cast<u8>(1u << e)) != 0u));
        if (!already_in) continue;
        if (waiting_n < 4 - first) {
            waiting_slots[waiting_n++] = e;
        }
    }

    if (waiting_n == 0) {
        for (s32 a = first; a < 4; ++a) {
            actors[a].draw_flags() = 0x80;
            nm::ptr<s32>(nm::addr::entrance_other_actor_superstar_0)[a] = -1;
        }
        return true;
    }

    // Determine incoming actor 0's planned in-ring path (even before sub-step 4 begins if model is loaded).
    s32 inring_path = g_ent.inring_path;
    const auto a0 = actors[0];
    const s32 a0_id = (entering >= 0 && entering < 4)
                          ? static_cast<s32>(nm::ptr<s32>(nm::addr::match_slot_superstars)[entering])
                          : -1;
    if (sub != 4 || inring_path == 9) {
        if (static_cast<s16>(a0.loaded_superstar()) == a0_id && a0_id >= 0) {
            const u16 inring_anim = a0.at<u16>(kSceneActorInRingTauntOffset);
            if (inring_anim >= 0x2DD9u && inring_anim <= 0x4C02u) {
                inring_path = classify_inring_taunt(inring_anim);
                if (a0_id == 0x0001 && inring_path == 10) inring_path = 14;
            }
        } else if (a0_id == 0x0002) {
            inring_path = 12; // Stone Cold 4-corner
        } else if (a0_id == 0x0001) {
            inring_path = 14; // The Rock 2-corner
        }
    }

    const s32 phase0 = (sub == 4) ? static_cast<s32>(nm::ptr<s32>(nm::addr::entrance_actor_phases)[0]) : 0;
    const s32 path0_full = (sub == 4) ? static_cast<s32>(nm::ptr<s32>(nm::addr::entrance_walk_path)[0]) : -1;
    const s32 path0_id   = (path0_full >= 0) ? (path0_full & 0xFF) : -1;
    const s32 pt0        = (sub == 4) ? static_cast<s32>(nm::ptr<s32>(nm::addr::preview_man_animation)[0]) : 0;

    // Build list of active/upcoming hazard points inside the ring so waiting wrestlers pick
    // corners and spots that the incoming wrestler(s) will NOT need, and walk clear in advance.
    struct Hazard {
        f32 x;
        f32 z;
        f32 radius;
        f32 penalty;
        bool urgent;
    };
    Hazard hazards[16]{};
    int nhaz = 0;
    auto add_haz = [&](f32 hx, f32 hz, f32 rad, f32 pen, bool urgent) {
        if (nhaz < 16) hazards[nhaz++] = Hazard{ hx, hz, rad, pen, urgent };
    };

    // 1. Live positions & active waypoints of ALL incoming actors (1..4).
    const int n_incoming = std::clamp(std::max(g_ent.group_count, (partner_cnt > 0) ? 2 : 1), 1, kMaxEntActors);
    f32 look_x = 0.0f, look_z = 1100.0f;
    bool have_look = false;
    for (int inc = 0; inc < n_incoming; ++inc) {
        const auto rec = actors[inc];
        if (static_cast<s32>(rec.draw_flags()) == 0x80) continue;
        const f32 ix = static_cast<f32>(rec.x());
        const f32 iy = static_cast<f32>(rec.y());
        const f32 iz = static_cast<f32>(rec.z());
        if (inc == 0) {
            look_x = ix;
            look_z = iz;
            have_look = true;
        }
        const s32 ph = (sub == 4) ? static_cast<s32>(nm::ptr<s32>(nm::addr::entrance_actor_phases)[inc]) : 0;
        const s32 wp = (sub == 4) ? static_cast<s32>(nm::ptr<s32>(nm::addr::entrance_walk_path)[inc]) : -1;
        const s32 wp_id = (wp >= 0) ? (wp & 0xFF) : -1;
        // Ring-entry apron zone for EVERY incoming wrestler (not just actor 0!)
        if (sub == 4 && ph >= 6 && ph < 12) {
            if (wp_id == 5)      add_haz( 185.0f,   30.0f, 125.0f, 140.0f, true);
            else if (wp_id == 6) add_haz(-185.0f,   30.0f, 125.0f, 140.0f, true);
            else if (wp_id == 7 || wp_id == 8) add_haz(0.0f, 185.0f, 125.0f, 140.0f, true);
        }
        // Individual planned center-ring taunt mark hazard for teammates
        if (inc > 0 && g_ent.inring_paths[inc] == 9) {
            add_haz(g_ent.center_mark_x[inc], g_ent.center_mark_z[inc], 105.0f, 130.0f, false);
        }
        const bool near_or_in_ring = (sub == 4) && (ph >= 9 || (std::fabs(ix) < 300.0f && std::fabs(iz) < 300.0f && iy >= 40.0f));
        if (near_or_in_ring) {
            add_haz(ix, iz, 145.0f, 240.0f, true);
            const s32 wi = static_cast<s32>(nm::ptr<s32>(nm::addr::preview_man_animation)[inc]);
            if (wp >= 0 && ph >= 11) {
                nm::PathPoint cur_pt{};
                (void)native::entrances_read_path_point_native(wp, wi, cur_pt);
                if (std::fabs(cur_pt.x) < 260.0f && std::fabs(cur_pt.z) < 260.0f) {
                    add_haz(cur_pt.x, cur_pt.z, 155.0f, 230.0f, true);
                }
                nm::PathPoint nxt_pt{};
                (void)native::entrances_read_path_point_native(wp, wi + 1, nxt_pt);
                if (std::fabs(nxt_pt.x) < 260.0f && std::fabs(nxt_pt.z) < 260.0f &&
                    (std::fabs(nxt_pt.x - cur_pt.x) > 10.0f || std::fabs(nxt_pt.z - cur_pt.z) > 10.0f)) {
                    add_haz(nxt_pt.x, nxt_pt.z, 130.0f, 110.0f, false);
                }
            }
        }
    }
    if (!have_look) {
        look_x = 0.0f;
        look_z = 1100.0f;
    }

    // 2. Upcoming turnbuckle corners for corner-interactive entrances (1-corner, 2-corner, Rock, Austin 4-corner).
    // Already-visited corners (idx < pt0 once on the corner path) have ZERO penalty so a waiting wrestler
    // can smoothly relocate to an already-finished corner when Austin moves toward Corner 4!
    // Only mark immediate corners as urgent when the incoming wrestler is actually approaching/entering
    // the ring (sub == 4 && phase0 >= 7) so waiting wrestlers stand completely still in their corner
    // watching during the opening wide shot (sub == 1), stage intro (sub == 3), and upper ramp walk!
    const bool allow_live_dodge = (sub == 4 && phase0 >= 7);
    if (is_corner_path(inring_path)) {
        const NativePathPt* arr = nullptr;
        s32 cnt = 0;
        corner_path_table(inring_path, arr, cnt);
        const bool on_corner_now = (sub == 4 && phase0 >= 12 && path0_id == inring_path);
        bool first_upcoming = true;
        for (s32 ci = 1; ci < cnt; ++ci) {
            if ((arr[ci].flags & 0x80u) == 0u) continue;
            if (arr[ci].x == 0 && arr[ci].z == 0) continue;
            if (on_corner_now && ci < pt0) continue; // already completed -> safe to use!
            const f32 cx = static_cast<f32>(arr[ci].x);
            const f32 cz = static_cast<f32>(arr[ci].z);
            if (first_upcoming) {
                // Immediate next corner: strongly avoid right away when spawning or once entrant approaches ring!
                add_haz(cx, cz, 160.0f, 220.0f, allow_live_dodge);
                first_upcoming = false;
            } else {
                // Future corner later in the routine: mildly prefer unused corners (for 1/2-corner & Rock)
                // while still letting a waiter start in Corner 4 opposite the ramp for Austin's 4-corner
                // salute and smoothly walk across to already-finished Corner 1 when Austin heads to Corner 4.
                add_haz(cx, cz, 135.0f, 18.0f, false);
            }
        }
    } else if (inring_path == 9) {
        // Center-ring taunt: keep center (0, 0) open while waiters watch from corners opposite the ramp.
        add_haz(0.0f, 0.0f, 115.0f, 160.0f, false);
    }

    // 3. Ring-entry zone while incoming wrestler is climbing onto apron / sliding in (phase < 12).
    if (sub == 4 && phase0 >= 6 && phase0 < 12) {
        if (path0_id == 5)      add_haz( 185.0f,   30.0f, 125.0f, 140.0f, true);
        else if (path0_id == 6) add_haz(-185.0f,   30.0f, 125.0f, 140.0f, true);
        else if (path0_id == 7 || path0_id == 8) add_haz(0.0f, 185.0f, 125.0f, 140.0f, true);
    }

    auto score_point = [&](f32 px, f32 pz, f32 base_bonus, s32 self_e, bool& out_urgent_hit) -> f32 {
        out_urgent_hit = false;
        f32 sc = base_bonus;
        for (int hi = 0; hi < nhaz; ++hi) {
            const f32 dx = px - hazards[hi].x;
            const f32 dz = pz - hazards[hi].z;
            const f32 d = std::sqrt(dx * dx + dz * dz);
            if (d < hazards[hi].radius) {
                const f32 frac = 1.0f - (d / hazards[hi].radius);
                sc -= hazards[hi].penalty * (0.45f + 0.55f * frac);
                if (hazards[hi].urgent && d < hazards[hi].radius * 0.92f) {
                    out_urgent_hit = true;
                }
            }
        }
        // Keep waiting wrestlers separated from each other so tag/multi-man waiters occupy distinct corners.
        for (s32 wi = 0; wi < waiting_n; ++wi) {
            const s32 oe = waiting_slots[wi];
            if (oe == self_e || !g_waiters[oe].initialized) continue;
            const f32 ox = g_waiters[oe].moving ? g_waiters[oe].target_x : g_waiters[oe].x;
            const f32 oz = g_waiters[oe].moving ? g_waiters[oe].target_z : g_waiters[oe].z;
            const f32 dx = px - ox;
            const f32 dz = pz - oz;
            const f32 d = std::sqrt(dx * dx + dz * dz);
            if (d < 120.0f) {
                sc -= 300.0f * (1.0f - d / 120.0f);
                if (d < 78.0f) out_urgent_hit = true;
            }
        }
        return sc;
    };

    auto pick_best_spot = [&](s32 self_e, f32 cur_x, f32 cur_z, bool init_mode) -> s32 {
        s32 best_idx = 0;
        f32 best_sc = -1e9f;
        for (s32 si = 0; si < 10; ++si) {
            bool urg = false;
            f32 sc = score_point(kWaitSpots[si].x, kWaitSpots[si].z, kWaitSpots[si].base_bonus, self_e, urg);
            if (!init_mode) {
                // Mild preference for closer safe spots so dodging feels concise and natural.
                const f32 dx = kWaitSpots[si].x - cur_x;
                const f32 dz = kWaitSpots[si].z - cur_z;
                sc -= std::sqrt(dx * dx + dz * dz) * 0.045f;
            }
            if (sc > best_sc) {
                best_sc = sc;
                best_idx = si;
            }
        }
        return best_idx;
    };

    // Update each waiting wrestler's smart position, facing, and animation, then bind to scene actor slot `a`.
    for (s32 a = first; a < 4; ++a) {
        const s32 wi = a - first;
        const auto actor_v = actors[a];
        if (wi >= waiting_n) {
            actor_v.draw_flags() = 0x80;
            nm::ptr<s32>(nm::addr::entrance_other_actor_superstar_0)[a] = -1;
            continue;
        }

        const s32 e = waiting_slots[wi];
        WaitingWrestler& w = g_waiters[e];
        const s32 ss   = static_cast<s32>(nm::ptr<s32>(nm::addr::match_slot_superstars)[e]);
        const s32 cost = static_cast<s32>(nm::ptr<s32>(nm::addr::match_slot_costumes)[e]) & 3;

        if (!w.initialized) {
            const s32 spot = pick_best_spot(e, 0.0f, -155.0f, true);
            w.initialized   = true;
            w.assigned_spot = spot;
            w.x = w.target_x = kWaitSpots[spot].x;
            w.z = w.target_z = kWaitSpots[spot].z;
            w.moving = false;
            w.dodge_hold = 0;
            const s32 ang = native::glc_integer_atan2(
                static_cast<s32>(look_x - w.x), static_cast<s32>(look_z - w.z));
            w.facing = (ang >= 0) ? (ang & 0xFFF) : 0;
            if (std::getenv("WCW_HIAC_TRACE")) {
                std::fprintf(stderr, "[ent] waiter slot=%d ss=0x%04X spawn spot=%d (%.0f,%.0f) vs entrant=%d ss=0x%04X inring_path=%d\n",
                             e, ss, spot, w.x, w.z, entering, a0_id, inring_path);
                std::fflush(stderr);
            }
        } else {
            if (w.dodge_hold > 0) w.dodge_hold--;
            if (allow_live_dodge) {
                bool cur_urgent = false;
                const f32 eval_x = w.moving ? w.target_x : w.x;
                const f32 eval_z = w.moving ? w.target_z : w.z;
                const f32 cur_base = (w.assigned_spot >= 0 && w.assigned_spot < 10) ? kWaitSpots[w.assigned_spot].base_bonus : 10.0f;
                const f32 cur_sc = score_point(eval_x, eval_z, cur_base, e, cur_urgent);

                // Re-plan whenever our current/target spot becomes threatened by the incoming wrestler or their corner!
                if (cur_urgent || (w.dodge_hold == 0 && cur_sc < -25.0f)) {
                    const s32 best = pick_best_spot(e, w.x, w.z, false);
                    bool best_urg = false;
                    const f32 best_sc = score_point(kWaitSpots[best].x, kWaitSpots[best].z, kWaitSpots[best].base_bonus, e, best_urg);
                    if (best != w.assigned_spot && best_sc > cur_sc + 28.0f) {
                        const s32 prev_spot = w.assigned_spot;
                        w.assigned_spot = best;
                        w.target_x = kWaitSpots[best].x;
                        w.target_z = kWaitSpots[best].z;
                        w.moving = true;
                        w.dodge_hold = 22;
                        if (std::getenv("WCW_HIAC_TRACE")) {
                            std::fprintf(stderr, "[ent] waiter slot=%d dodge spot %d -> %d (%.0f,%.0f) incoming=(%.0f,%.0f) pt=%d\n",
                                         e, prev_spot, best, w.target_x, w.target_z, look_x, look_z, pt0);
                            std::fflush(stderr);
                        }
                    }
                }
            } else {
                // Before the incoming wrestler approaches the ring (sub == 1 wide shot, sub == 3 stage,
                // or early ramp walk): NEVER start walking across the ring! Stand still in the corner
                // watching the stage/ramp. If still hidden (draw_flags == 0x80) and incoming corner data
                // just finished loading, silently snap to the best corner before first draw.
                w.moving = false;
                if (static_cast<s32>(actor_v.draw_flags()) == 0x80) {
                    const s32 best = pick_best_spot(e, w.x, w.z, true);
                    if (best != w.assigned_spot) {
                        w.assigned_spot = best;
                        w.x = w.target_x = kWaitSpots[best].x;
                        w.z = w.target_z = kWaitSpots[best].z;
                    }
                }
            }

            if (w.moving) {
                const f32 dx = w.target_x - w.x;
                const f32 dz = w.target_z - w.z;
                const f32 dist = std::sqrt(dx * dx + dz * dz);
                constexpr f32 kWalkSpd = 4.6f;
                if (dist <= kWalkSpd + 1.5f) {
                    w.x = w.target_x;
                    w.z = w.target_z;
                    w.moving = false;
                } else {
                    const s32 move_ang = native::glc_integer_atan2(static_cast<s32>(dx), static_cast<s32>(dz));
                    if (move_ang >= 0) {
                        w.facing = native::math_turn_angle_toward_by(w.facing, move_ang, 0x88) & 0xFFF;
                    }
                    w.x += (dx / dist) * kWalkSpd;
                    w.z += (dz / dist) * kWalkSpd;
                }
            } else {
                // Calmly turn to watch the incoming wrestler as they walk down the ramp and around the ring.
                const s32 watch_ang = native::glc_integer_atan2(
                    static_cast<s32>(look_x - w.x), static_cast<s32>(look_z - w.z));
                if (watch_ang >= 0) {
                    w.facing = native::math_turn_angle_toward_by(w.facing, watch_ang, 0x48) & 0xFFF;
                }
            }

            // Reactive personal-space buffer: never allow an incoming wrestler inside the ring to clip into a waiter.
            // If displaced > 2u while idle, switch to walking animation so the waiter steps aside naturally instead of sliding.
            f32 pushed_dist = 0.0f;
            for (int inc = 0; inc < n_incoming; ++inc) {
                const auto rec = actors[inc];
                if (static_cast<s32>(rec.draw_flags()) == 0x80) continue;
                const f32 iy = static_cast<f32>(rec.y());
                if (std::fabs(iy - 90.0f) > 38.0f) continue;
                const f32 dx = w.x - static_cast<f32>(rec.x());
                const f32 dz = w.z - static_cast<f32>(rec.z());
                const f32 d2 = dx * dx + dz * dz;
                constexpr f32 kMinBody = 86.0f;
                if (d2 < kMinBody * kMinBody) {
                    const f32 d = std::sqrt(d2);
                    const f32 nx = (d > 1.0f) ? (dx / d) : ((w.x >= 0.0f) ? 1.0f : -1.0f);
                    const f32 nz = (d > 1.0f) ? (dz / d) : -1.0f;
                    const f32 push = std::min(5.0f, kMinBody - d);
                    w.x += nx * push;
                    w.z += nz * push;
                    pushed_dist += push;
                }
            }
            if (pushed_dist > 2.0f && !w.moving) {
                w.target_x = std::clamp(w.x, -182.0f, 182.0f);
                w.target_z = std::clamp(w.z, -182.0f, 182.0f);
                w.moving = true;
            }

            w.x = std::clamp(w.x, -182.0f, 182.0f);
            w.z = std::clamp(w.z, -182.0f, 182.0f);
        }

        nm::ptr<s32>(nm::addr::entrance_other_actor_superstar_0)[a] = ss;
        nm::ptr<s32>(nm::addr::scene_cast_values)[a] = cost;

        actor_v.mode_value_268() = static_cast<s16>(ss);
        actor_v.mode_value_26e() = static_cast<s16>(cost);
        native::core_finish_actor_model_load(a);

        actor_v.x() = w.x;
        actor_v.y() = 90.0f;
        actor_v.z() = w.z;
        actor_v.facing() = w.facing & 0xFFF;

        const s16 want_anim = w.moving ? static_cast<s16>(0x00E1) : static_cast<s16>(-5);
        actor_v.wanted_animation() = want_anim;
        actor_v.anim_change() = 2;

        if (static_cast<s16>(actor_v.loaded_superstar()) >= 0 &&
            static_cast<s16>(actor_v.load_countdown()) == 0) {
            const s32 a16 = static_cast<s32>(static_cast<s16>(a));
            if (static_cast<s32>(actor_v.draw_flags()) == 0x80) {
                native::hfs_copy_slot_part_state(
                    a16, static_cast<s32>((a * 0x2A) + static_cast<s32>(nm::addr::scene_actor_part_states)));
                actor_v.animation() = want_anim;
                actor_v.frame() = 0;
                actor_v.start_frame() = 0;
                const u32 af = static_cast<u32>(static_cast<s32>(
                    native::ssd_actor_animation_file(static_cast<s32>(actor_v.addr()), static_cast<s32>(want_anim))));
                actor_v.anim_file() = static_cast<u16>(af);
                actor_v.length() = static_cast<s16>(native::movex_anim_frames(static_cast<s32>(static_cast<s16>(af))));
                native::chs_start_animation_stream(a16, static_cast<s32>(static_cast<s16>(af)), 0);
                native::gwm_set_match_object_model(a16, a16, -1, 0);
                actor_v.light_request() = 1;
                actor_v.draw_flags() = 4;
            } else if (static_cast<s16>(actor_v.animation()) != want_anim) {
                actor_v.last_file() = static_cast<u16>(static_cast<s16>(actor_v.anim_file()));
                actor_v.animation() = want_anim;
                actor_v.frame() = 0;
                actor_v.start_frame() = 0;
                const u32 af = static_cast<u32>(static_cast<s32>(
                    native::ssd_actor_animation_file(static_cast<s32>(actor_v.addr()), static_cast<s32>(want_anim))));
                actor_v.anim_file() = static_cast<u16>(af);
                actor_v.length() = static_cast<s16>(native::movex_anim_frames(static_cast<s32>(static_cast<s16>(af))));
                native::chs_start_animation_stream(a16, static_cast<s32>(static_cast<s16>(af)), 0);
            }
        } else {
            actor_v.draw_flags() = 0x80;
        }
    }
    return true;
}

int32_t current_group_count() {
    return g_ent.group_count;
}

}  // namespace fullent

namespace native {

// ---- 1. pick_entrance_camera_shots (func_8010A948) ----
// Keep entrance_shot_phase synced to scene_men_count during sub-step 4 so stock spline shots
// don't fight our WWE '13-style broadcast ramp camera director.
void entrances_camera_shots(void) {
    if (!fullent::enabled() && !fullent::career_stage_rush_active()) {
        orig_ent::camera_shots();
        return;
    }
    nm::entrance_shot_phase() = nm::scene_men_count();
}

// ---- 2. step_entrance_actor_phases (func_8010F794) ----
//   - NEVER overwrites entrance_style for actor 0 (so Triple H's 0x70 apron taunt enters the ring ONCE!)
//   - Routes corner-turnbuckle entrants (Austin 4-corner = 12, 2-corner = 11, Rock 1-corner = 10)
//   - Handles agile slide-in entry (0x2E4D -> 0x30E7), valet ringside cheering, tag partner walk fix (0x00E1)
//   - Fires Kane's 4-ringpost fire blasts & Kane/Undertaker Lights-Up cue at peak taunt frame
void entrances_actor_phases(s32 actor, P<void> record) {
    const bool stage_rush = fullent::career_stage_rush_active();
    if (!fullent::enabled() && !stage_rush) {
        orig_ent::actor_phases(actor, record);
        return;
    }

    const auto rec = nm::view::SceneActorView::from(record);
    const auto phase_ref = nm::ptr<s32>(nm::addr::entrance_actor_phases)[actor];
    const s32 prev_phase = phase_ref;
    const s16 wanted     = rec.wanted_animation();
    const bool is_valet  = ((actor & 1) != 0) && (static_cast<s32>(nm::entrance_partner_count()) < 0);

    // Career Stage Rush:
    //  - Wrestler (actor 0 / non-valet): sprint straight down the ramp with built-in run animation 0x4473,
    //    slide under the bottom rope into the ring (0x2E4D -> 0x30E7), and skip all taunts!
    //  - Valet (actor 1, entrance_partner_count < 0): NEVER run and NEVER get into the ring!
    //    Walk down the ramp normally (0x00E1) and stop cleanly at ringside outside the ring!
    if (stage_rush) {
        if (is_valet) {
            if (prev_phase == 1) {
                phase_ref = 4;
                rec.wanted_animation() = 0x00E1;
                rec.anim_change() = 0;
                return;
            }
            if (prev_phase >= 9 && prev_phase < 15) {
                const auto p1_ref = nm::ptr<u32>(nm::addr::entrance_walk_path)[actor];
                p1_ref = static_cast<u32>(p1_ref) | 0x800u;
                rec.wanted_animation() = -5;
                phase_ref = 15;
                return;
            }
        } else {
            if (prev_phase == 1) {
                phase_ref = 4;
                rec.wanted_animation() = 0x4473;
                rec.anim_change() = 0;
                return;
            }
            if (prev_phase == 12) {
                if (wanted == 0x30E7) {
                    const s16 frame = rec.frame();
                    const s16 length = rec.length();
                    if (length > 0 && frame >= length - 2) {
                        rec.wanted_animation() = -5;
                        phase_ref = 15;
                    }
                    return;
                }
                rec.wanted_animation() = -5;
                phase_ref = 15;
                return;
            }
            if (prev_phase >= 13 && prev_phase < 15) {
                rec.wanted_animation() = -5;
                phase_ref = 15;
                return;
            }
        }
    }

    // Classify EVERY entering actor's in-ring taunt (not just actor 0!) so tag teammates and
    // 3/4-person stables never climb invisible air at (0,0) or fight over the same center mark.
    if (actor >= 0 && actor < kMaxEntActors) {
        const u16 inring_anim = rec.at<u16>(kSceneActorInRingTauntOffset);
        if (inring_anim >= 0x2DD9u && inring_anim <= 0x4C02u) {
            s32 cls = classify_inring_taunt(inring_anim);
            const s32 loaded_ss = static_cast<s16>(rec.loaded_superstar());
            if (loaded_ss == 0x0001 && cls == 10) cls = 14; // The Rock WWE '13 2-corner
            // Disjoint corner assignment if an earlier entering teammate already uses a corner path!
            if (actor > 0 && is_corner_path(cls)) {
                bool shared = false;
                for (s32 prev = 0; prev < actor; ++prev) {
                    if (is_corner_path(g_ent.inring_paths[prev])) { shared = true; break; }
                }
                if (shared) {
                    cls = 24 + ((actor - 1) % 3); // Disjoint corner posts: (+180,-180), (+180,+180), (-180,+180)
                }
            }
            g_ent.inring_paths[actor] = cls;
            if (actor == 0) {
                g_ent.inring_path = cls;
                if (!stage_rush && (cls == 13 || (static_cast<u32>(static_cast<s32>(nm::entrance_style())) & 0xF0u) != 0u)) {
                    g_ent.use_slide_entry = false;
                }
            }
            assign_center_ring_marks();
        }
    }

    // Seamless stage->ramp walk handoff: skip phase 1 idle pause & continue exact walk stride frame
    // so there is ZERO stutter when sub-step 3 hands off to sub-step 4 (supports 1..4 entering actors)!
    if (actor >= 0 && actor < kMaxEntActors && g_ent.handoff.valid && g_ent.handoff.resume_walk[actor]) {
        if (prev_phase == 1) {
            phase_ref = 4;
            rec.wanted_animation() = 0x00E1;
            rec.anim_change() = 0;
            return;
        }
        const u16 cur_anim = static_cast<u16>(static_cast<s16>(rec.anim_file()));
        const s16 cur_len  = rec.length();
        if (cur_len > 2 && cur_anim == g_ent.handoff.walk_anim[actor]) {
            const s16 resumed = (s16)((g_ent.handoff.walk_frame[actor] + 2) % cur_len);
            rec.frame() = resumed;
            g_ent.handoff.resume_walk[actor] = false;
        } else if (prev_phase > 4) {
            g_ent.handoff.resume_walk[actor] = false;
        }
    }

    // Valets / managers (partner_cnt < 0): walk cleanly around the OUTSIDE perimeter of the ring
    // (or OUTSIDE the Hell in a Cell cage walls when HIAC is active — Round 9 Item 4!) to a ringside
    // cheer spot facing the ring with synchronized walk animation (anim_change = 2) and Y = 0.
    const bool hiac_valet_outside = is_valet && native::hiac_in_stock_arena();
    if (is_valet && (prev_phase >= 9 || (hiac_valet_outside && prev_phase >= 4 && static_cast<f32>(rec.z()) <= 520.0f)) && prev_phase < 15) {
        if (hiac_valet_outside && prev_phase < 9) {
            phase_ref = 9;
        }
        const f32 vx = static_cast<f32>(rec.x());
        const f32 vz = static_cast<f32>(rec.z());
        const f32 side = (vx >= 0.0f) ? 1.0f : -1.0f;
        f32 cheer_x = side * 385.0f;
        f32 cheer_z = -135.0f;
        f32 corner_z = 355.0f;
        f32 clear_x = 340.0f;
        f32 clear_z = 240.0f;
        if (hiac_valet_outside) {
            native::HiacDims hd{};
            native::hiac_get_dims(&hd);
            cheer_x  = side * std::min(hd.out_w + 46.0f, hd.outer_max_x - 18.0f);
            cheer_z  = 40.0f;
            corner_z = hd.out_d_pos + 46.0f;
            clear_x  = hd.out_w + 20.0f;
            clear_z  = hd.out_d_pos + 12.0f;
        }
        const bool need_corner = (vz > clear_z && std::fabs(vx) < clear_x);
        const f32 tx = cheer_x;
        const f32 tz = need_corner ? corner_z : cheer_z;
        const f32 dx = tx - vx;
        const f32 dz = tz - vz;
        const f32 dist = std::sqrt(dx * dx + dz * dz);
        if ((need_corner || dist > 18.0f) && prev_phase < 14) {
            // Ensure genuine walking animation (anim_change = 2 + verified walk file, never frozen idle gliding!)
            u16 walk_anim = 0x00E1u;
            const s32 resolved = native::ssd_actor_animation_file(static_cast<s32>(rec.addr()), 0x00E1);
            if (resolved < 0x4468 || resolved > 0x4473) {
                walk_anim = 0x4470u; // authentic female / valet walk cycle
            }
            const u32 spd_lvl = walk_speed_for_anim(resolved >= 0x4468 && resolved <= 0x4473 ? static_cast<u16>(resolved) : walk_anim);
            const f32 step = std::min(spd_lvl >= 4u ? 3.8f : 3.1f, std::max(dist, 0.1f));
            const f32 nx = vx + (dx / std::max(dist, 0.1f)) * step;
            const f32 nz = vz + (dz / std::max(dist, 0.1f)) * step;
            rec.x() = nx;
            rec.y() = 0.0f;
            rec.z() = nz;
            const s32 ang = native::glc_integer_atan2(static_cast<s32>(dx), static_cast<s32>(dz));
            if (ang >= 0) rec.facing() = native::math_turn_angle_toward_by(rec.facing(), ang, 0x80) & 0xFFF;
            rec.anim_change() = 2;
            rec.wanted_animation() = static_cast<s16>(walk_anim);
            return;
        }
        rec.y() = 0.0f;
        const s32 ring_ang = native::glc_integer_atan2(static_cast<s32>(-vx), static_cast<s32>(-vz));
        if (ring_ang >= 0) rec.facing() = ring_ang & 0xFFF;
        const auto p1_ref = nm::ptr<u32>(nm::addr::entrance_walk_path)[actor];
        p1_ref = static_cast<u32>(p1_ref) | 0x800u;
        rec.anim_change() = 2;
        rec.wanted_animation() = -5;
        phase_ref = 15;
        return;
    }

    // VPW2 Elevated Hanamichi Ramp (e.g. Dome Road, Y=90 direct to +Z apron):
    // Skip stock phase 9 floor-to-apron climb-up (0x2F57 -> 0x2F58) completely and step directly
    // through/over the ropes (0x2F5A) or into the wrestler's apron-to-ring taunt (0x00E2) at Y=90!
    if (is_elevated_hanamichi() && prev_phase == 9) {
        rec.y() = 90.0f;
        if (static_cast<f32>(rec.z()) > 278.0f) rec.z() = 278.0f;
        rec.facing() = 0x0800; // face -Z directly into the ring
        const u16 a_inring = rec.at<u16>(kSceneActorInRingTauntOffset);
        if (classify_inring_taunt(a_inring) == 13) {
            const auto path_ref = nm::ptr<u32>(nm::addr::entrance_walk_path)[actor];
            path_ref = static_cast<u32>(path_ref) | 0x800u;
            rec.wanted_animation() = 0x00E2;
        } else {
            rec.wanted_animation() = 0x2F5A;
        }
        rec.anim_change() = 2;
        rec.frame() = 0;
        phase_ref = 11;
        return;
    }

    // Agile bottom-rope slide-in ring entry (phase 9): 0x2E4D -> 0x30E7 -> phase 12
    if (actor == 0 && g_ent.use_slide_entry && prev_phase == 9) {
        rec.anim_change() = 2;
        if (wanted != 0x2E4D) {
            rec.wanted_animation() = 0x2E4D;
            return;
        }
        const s16 frame  = rec.frame();
        const s16 length = rec.length();
        rec.anim_change() = 0;
        if (frame > length) {
            native::wh_place_actor_at_wrestler(actor, -1);
            rec.wanted_animation() = 0x30E7;
            phase_ref = 12;
            const auto path_ref = nm::ptr<u32>(nm::addr::entrance_walk_path)[actor];
            const u32 cur_path  = path_ref;
            const u32 dest_path = is_corner_path(g_ent.inring_path) ? (u32)g_ent.inring_path : 9u;
            path_ref = (cur_path & 0xFF00u) | dest_path;
            nm::ptr<s32>(nm::addr::preview_man_animation)[actor] = 1;
        }
        return;
    }

    // Stock No Mercy's set_entrance_style (0x80109F08) never populates bits 0xF0 of entrance_style
    // (AKI stripped query 0x81 when cutting sub-step 4). Set 0x70 dynamically per-actor across BOTH
    // phase 10 (start apron taunt 0x00E2 instead of 0x2F5A) and phase 11 (finish straight to phase 15
    // without a second rope entry!) when that actor's in-ring taunt is an apron-to-ring entry (13),
    // and clear 0xF0 for normal in-ring/turnbuckle actors (including tag partners).
    u32 saved_style = 0u;
    bool patched_style = false;
    if (prev_phase == 10 || prev_phase == 11) {
        saved_style = static_cast<u32>(static_cast<s32>(nm::entrance_style()));
        const u16 a_inring = rec.at<u16>(kSceneActorInRingTauntOffset);
        const u32 want_style = (classify_inring_taunt(a_inring) == 13)
                                   ? ((saved_style & ~0xF0u) | 0x70u)
                                   : (saved_style & ~0xF0u);
        if (want_style != saved_style) {
            nm::entrance_style() = static_cast<s32>(want_style);
            patched_style = true;
        }
    }

    // Independent ring-entry progression vs. Coordinated Simultaneous Tag Center-Ring Taunts (QA7 #8):
    // - For mixed/corner/apron teams (e.g. Austin + partner), bypass stock 0x800 sync so faster
    //   turnbuckle climbers immediately start their routine without freezing on their partner.
    // - For 2-man tag teams where BOTH partners do center-ring taunts (inring_paths[0/1] == 9),
    //   honor stock 0x800 sync (with a 90-tick safety cap) so both partners arrive at their side-by-side
    //   marks (-70, 0) / (+70, 0), face the hard cam, and fire 0x00E2 simultaneously!
    bool restored_partner_sync = false;
    s32 saved_partner_path = 0;
    const u32 partner_idx = static_cast<u32>(actor ^ 1);
    const s32 pcnt_sync = static_cast<s32>(nm::entrance_partner_count());
    const bool both_center_tag = (pcnt_sync > 0 && g_ent.group_count == 2 &&
                                  g_ent.inring_paths[0] == 9 && g_ent.inring_paths[1] == 9);
    const bool allow_sync_wait = both_center_tag && (g_ent.shot_ticks < 600);
    if ((prev_phase == 13 || prev_phase == 14) && pcnt_sync != 0 && !allow_sync_wait) {
        const auto p_ref = nm::ptr<s32>(nm::addr::entrance_walk_path)[partner_idx];
        saved_partner_path = p_ref;
        if ((saved_partner_path & 0x800) == 0) {
            p_ref = saved_partner_path | 0x800;
            restored_partner_sync = true;
        }
    }

    orig_ent::actor_phases(actor, record);

    if (restored_partner_sync) {
        nm::ptr<s32>(nm::addr::entrance_walk_path)[partner_idx] = saved_partner_path;
    }

    if (patched_style) {
        nm::entrance_style() = static_cast<s32>(saved_style);
    }

    const s32 new_phase = phase_ref;

    // Career Stage Rush: force sprinting animation (0x4473) on ramp/ringside legs for wrestlers,
    // while keeping valets walking normally (0x00E1) and stopping at ringside (NEVER entering the ring)!
    if (stage_rush) {
        if (is_valet) {
            if (static_cast<s16>(rec.wanted_animation()) == 0x31C1 || static_cast<s16>(rec.wanted_animation()) == 0x4473) {
                rec.wanted_animation() = 0x00E1;
            }
            if (new_phase >= 9 && new_phase < 15) {
                const auto p1_ref = nm::ptr<u32>(nm::addr::entrance_walk_path)[actor];
                p1_ref = static_cast<u32>(p1_ref) | 0x800u;
                rec.wanted_animation() = -5;
                phase_ref = 15;
            }
            return;
        }
        if (new_phase >= 2 && new_phase < 9) {
            rec.wanted_animation() = 0x4473;
        } else if (new_phase >= 12 && new_phase < 15 && static_cast<s16>(rec.wanted_animation()) != 0x30E7) {
            rec.wanted_animation() = -5;
            phase_ref = 15;
        }
        return;
    }

    // After a 0x70 apron-to-ring taunt completes (phase 11 -> 15, e.g. Triple H 0x43DB),
    // stock leaves wanted_animation = 0x00E1 (1-frame walk) and fades out immediately.
    // Snap cleanly to standing idle (-5) and hold the Hard Cam for 1.0s before fading.
    if (actor == 0 && prev_phase == 11 && new_phase == 15) {
        rec.wanted_animation() = -5;
        g_ent.pyro_hold_ticks = std::max(g_ent.pyro_hold_ticks, 30);
    }

    // After The Rock finishes Corner 2 (phase 14 -> 15), snap cleanly to standing idle (-5)
    // and hold 1.6s (48 ticks) for WWE '13's closing in-ring final stance push-in shot (00200000 S5).
    if (actor == 0 && current_entrant_superstar_id() == 0x0001 && prev_phase == 14 && new_phase == 15) {
        rec.wanted_animation() = -5;
        g_ent.pyro_hold_ticks = std::max(g_ent.pyro_hold_ticks, 48);
    }

    // Route EVERY entering actor (0..3) to their own assigned in-ring path when stepping over the ropes (phase 11 -> 12):
    //   - Corner-taunt actors -> their own (disjoint) turnbuckle path (10/11/12/14/24/25/26)
    //   - Multi-person center-taunt actors -> their own collision-free individual ring mark (20 + actor)
    if (actor >= 0 && actor < kMaxEntActors && prev_phase == 11 && new_phase == 12) {
        const s32 my_ir = g_ent.inring_paths[actor];
        const auto path_ref = nm::ptr<u32>(nm::addr::entrance_walk_path)[actor];
        const u32 cur_path  = path_ref;
        if (is_corner_path(my_ir)) {
            path_ref = (cur_path & 0xFF00u) | static_cast<u32>(my_ir);
            nm::ptr<s32>(nm::addr::preview_man_animation)[actor] = 1;
        } else if (g_ent.group_count >= 2 && my_ir == 9) {
            assign_center_ring_marks();
            path_ref = (cur_path & 0xFF00u) | static_cast<u32>(20 + actor);
            nm::ptr<s32>(nm::addr::preview_man_animation)[actor] = 1;
        }
    }

    // Round 8 Item #14: When any corner-taunt actor starts the turnbuckle climb (phase 13 -> 14,
    // right after step_actor_along_path sets phase 12 -> 13), anchor them cleanly onto the exact
    // corner turnbuckle coordinates & diagonal facing so they never climb the middle of the ropes!
    if (actor >= 0 && actor < kMaxEntActors && prev_phase == 13 && new_phase == 14) {
        const s32 my_ir = g_ent.inring_paths[actor];
        if (is_corner_path(my_ir)) {
            const s32 pt_idx = nm::ptr<s32>(nm::addr::preview_man_animation)[actor];
            NativePathPt pt{};
            if (lookup_custom_path_point(my_ir, pt_idx, pt) && (pt.x != 0 || pt.z != 0)) {
                rec.x() = static_cast<f32>(pt.x);
                rec.z() = static_cast<f32>(pt.z);
                const u16 dir_f = static_cast<u16>((pt.flags & 0x0F00u));
                if (dir_f != 0u) rec.facing() = static_cast<s16>(dir_f);
            }
        }
    }

    // Sync actor root between multi-corner turnbuckles (phase 14 -> 12) and reset salute trigger for next corner.
    if (actor >= 0 && actor < kMaxEntActors && prev_phase == 14 && new_phase == 12) {
        native::wh_place_actor_at_wrestler(actor, -1);
        if (actor == 0) {
            g_ent.taunt_started = false;
            g_ent.salute_pop_pt = -1;
        }
    }

    // Fix stock's partner walk animation (0x31C1 -> 0x00E1) for all group members
    if (actor > 0) {
        if (static_cast<s16>(rec.wanted_animation()) == 0x31C1) {
            rec.wanted_animation() = 0x00E1;
        }
    }

    // Item 11: Stone Cold 4-corner entrance arm-raise synchronized crowd & sign reaction!
    // Triggers ONCE per turnbuckle corner waypoint at the exact arm-raise peak of 0x43CE (and other
    // iconic turnbuckle arm-raise taunts 0x43CF/0x43E2/0x43EE), never re-firing on camera cuts.
    if (actor == 0 && new_phase == 14 && static_cast<s16>(rec.wanted_animation()) == 0x00E2) {
        const u16 af = static_cast<u16>(static_cast<s16>(rec.anim_file()));
        const s16 fr = rec.frame();
        const s16 ln = rec.length();
        const s32 pt_now = nm::ptr<s32>(nm::addr::preview_man_animation)[0];
        const bool is_salute_anim = (af == 0x43CEu || af == 0x43CFu || af == 0x43E2u || af == 0x43EEu);
        if (is_salute_anim && ln > 16 && pt_now != g_ent.salute_pop_pt) {
            const s32 beat_fr = std::clamp(static_cast<s32>(ln * 0.32f), 14, std::max(14, (s32)ln - 10));
            if (fr >= beat_fr) {
                g_ent.salute_pop_pt = pt_now;
                native::crowd_corner_salute();
            }
        }
    }

    // Kane's 4-ringpost fire blasts & Kane/Undertaker Lights-Up cue during In-Ring Taunt (0x00E2)
    if (actor == 0 && static_cast<s16>(rec.wanted_animation()) == 0x00E2) {
        const u16 anim_file = static_cast<u16>(static_cast<s16>(rec.anim_file()));
        const s16 frame     = rec.frame();
        const s16 length    = rec.length();
        if (!g_ent.taunt_started) {
            if (length > 0 && frame >= 0 && frame < 10 &&
                (anim_file < 0x4468u || anim_file > 0x4473u)) {
                g_ent.taunt_started = true;
            }
        }
        if (g_ent.taunt_started && length > 0) {
            const s32 peak = std::min(ring_taunt_pyro_frame(anim_file, length), std::max((s32)length - 6, 1));
            if (frame >= peak) {
                if (g_ent.ring_pyro_armed && !g_ent.ring_pyro_fired) {
                    native::tfs_trigger_effect_group(0);
                    g_ent.ring_pyro_fired = true;
                    g_ent.pyro_hold_ticks = 60;
                }
                if (g_ent.lights_up_armed && !g_ent.lights_up_now) {
                    g_ent.lights_up_now = true;
                }
            }
        }
    }
}

// ---- 3. step_actor_along_path (func_8010F0A4) ----
// Per-walk-anim speed scaling + natural 2/3/4-wrestler formation steering + continuous pairwise 2D
// collision avoidance across stage, ramp, ringside, and in-ring walk so accompanying wrestlers never clip.
// Height on ramp/stage is handled at render time by ent::lift_of_place() so SceneActor::y never pops!
static void enforce_partner_separation(s32 actor, nm::view::SceneActorView actors, bool was_point0) {
    const s32 pcnt = static_cast<s32>(nm::entrance_partner_count());
    const s32 gcnt = std::clamp(std::max(g_ent.group_count, (pcnt != 0) ? 2 : 1), 1, kMaxEntActors);
    if (actor < 0 || actor >= gcnt || gcnt < 2) return;

    const auto phases = nm::ptr<s32>(nm::addr::entrance_actor_phases);
    const s32 p_me = phases[actor];
    const s32 amode = static_cast<s32>(nm::actor_mode());
    const bool in_walk_mode = (amode == -10);
    // In Sub-step 3 (stage walk), stock 2-person paths (0/1 for wrestler+valet, 3/4 for tag teams)
    // already have clean non-overlapping authored lanes — never shove them off their waypoints or cause spins!
    if (amode == -4 && (gcnt <= 2 || p_me == 5 || p_me == 6 || p_me == 7)) return;
    // Never disturb locked rope/apron/turnbuckle climb, active taunt, or finished-cheering states (9..11, 13..15).
    if (in_walk_mode && ((p_me >= 9 && p_me <= 11) || p_me >= 13)) return;

    const auto rec_me = actors[actor];
    const f32 y_me = static_cast<f32>(rec_me.y());
    f32 x_me = rec_me.x();
    f32 z_me = rec_me.z();

    // Once inside the ring approaching a distinct center-ring mark (already 140u apart!), don't shove off-mark!
    if (in_walk_mode && p_me == 12 && g_ent.inring_paths[actor] == 9 &&
        std::hypot(x_me - g_ent.center_mark_x[actor], z_me - g_ent.center_mark_z[actor]) < 28.0f) {
        return;
    }

    const u32 my_pid = static_cast<u32>(nm::ptr<s32>(nm::addr::entrance_walk_path)[actor]) & 0xFFu;
    f32 my_side = (my_pid == 5u || my_pid == 8u || my_pid == 4u) ? 1.0f
                : (my_pid == 6u || my_pid == 7u || my_pid == 3u) ? -1.0f
                : ((actor & 1) ? 1.0f : -1.0f);
    if (actor == 1) g_ent.partner_side = my_side;

    // Natural multi-person walking formations (2 = co-leading side-by-side; 3 = front pair + 1 centered behind;
    // 4 = front pair + staggered rear pair):
    if (actor > 0 && was_point0 && in_walk_mode && !g_ent.handoff.valid) {
        const auto rec0 = actors[0];
        const f32 x0 = rec0.x(), z0 = rec0.z();
        if (gcnt == 2) {
            if (std::fabs(x_me - x0) < 52.0f) x_me = x0 + my_side * 56.0f;
            z_me = z0 + 16.0f;
        } else if (gcnt == 3) {
            if (actor == 1)      { x_me = x0 + 62.0f; z_me = z0 + 12.0f; }
            else if (actor == 2) { x_me = x0;         z_me = z0 + 72.0f; }
        } else if (gcnt >= 4) {
            if (actor == 1)      { x_me = x0 + 58.0f; z_me = z0 + 12.0f; }
            else if (actor == 2) { x_me = x0 - 66.0f; z_me = z0 + 76.0f; }
            else if (actor == 3) { x_me = x0 + 66.0f; z_me = z0 + 88.0f; }
        }
    } else if (in_walk_mode && z_me > 560.0f && p_me >= 4 && p_me < 8) {
        const auto rec0 = actors[0];
        const f32 z0 = rec0.z();
        if (gcnt == 2 && actor == 1 && pcnt > 0) {
            // Subtle organic longitudinal drift for co-leading tag partners (never pull a valet forward!)
            const f32 drift = 12.0f * std::sin(static_cast<f32>(g_ent.shot_ticks) * 0.045f);
            const f32 want_z = z0 + drift;
            if (z_me - want_z > 55.0f) z_me -= 1.2f;
            else if (want_z - z_me > 55.0f) z_me += 0.8f;
        } else if (gcnt == 3 && actor == 2) {
            const f32 mid_x = 0.5f * (actors[0].x() + actors[1].x());
            x_me += std::clamp((mid_x - x_me) * 0.06f, -1.8f, 1.8f);
            const f32 want_z = std::max(actors[0].z(), actors[1].z()) + 68.0f;
            if (z_me < want_z - 12.0f) z_me += 1.1f;
            else if (z_me > want_z + 45.0f) z_me -= 1.0f;
        } else if (gcnt >= 4 && actor >= 2) {
            const f32 want_z = std::max(actors[0].z(), actors[1].z()) + ((actor == 2) ? 76.0f : 88.0f);
            if (z_me < want_z - 12.0f) z_me += 1.1f;
            else if (z_me > want_z + 45.0f) z_me -= 1.0f;
        }
    }

    // Continuous pairwise 2D body-radius collision avoidance (minimum 66u clearance across all 0..gcnt-1).
    constexpr f32 kMinSep = 66.0f;
    for (s32 other = 0; other < gcnt; ++other) {
        if (other == actor) continue;
        const auto rec_other = actors[other];
        if (static_cast<s32>(rec_other.draw_flags()) == 0x80) continue;
        const f32 y_other = static_cast<f32>(rec_other.y());
        if (std::fabs(y_me - y_other) > 42.0f) continue;

        const f32 x_ot = rec_other.x();
        const f32 z_ot = rec_other.z();
        const f32 dx = x_me - x_ot;
        const f32 dz = z_me - z_ot;
        const f32 dist_sq = dx * dx + dz * dz;
        if (dist_sq < kMinSep * kMinSep) {
            const f32 dist = std::sqrt(dist_sq);
            const f32 pen = kMinSep - dist;
            f32 nx = my_side;
            f32 nz = 0.0f;
            if (dist >= 1.0f) {
                nx = dx / dist;
                nz = dz / dist;
                nx = nx * 0.70f + my_side * 0.30f;
                const f32 nl = std::sqrt(nx * nx + nz * nz);
                if (nl > 1e-4f) { nx /= nl; nz /= nl; }
            }
            const s32 p_other = phases[other];
            const bool other_locked = in_walk_mode && ((p_other >= 9 && p_other <= 11) || p_other >= 13);
            const f32 push = other_locked ? pen : (pen * 0.65f);
            x_me += nx * push;
            z_me += nz * push * (z_me > 480.0f ? 0.35f : 0.70f);
        }
    }

    // Keep within safe geometric boundaries (ramp aisle vs ring interior vs HIAC open doorway vs ringside).
    const bool hiac_ent = native::hiac_in_stock_arena();
    const bool actor_is_valet = ((actor & 1) != 0) && (pcnt < 0);
    if (in_walk_mode && p_me >= 12) {
        x_me = std::clamp(x_me, -210.0f, 210.0f);
        z_me = std::clamp(z_me, -210.0f, 210.0f);
    } else if (hiac_ent && actor_is_valet) {
        // Round 9 Item 4: Valets/managers stay strictly OUTSIDE the Hell in a Cell perimeter!
        native::HiacDims hd{};
        native::hiac_get_dims(&hd);
        if (std::fabs(x_me) < hd.out_w + 18.0f && z_me < hd.out_d_pos + 24.0f && z_me > -(hd.out_d + 18.0f)) {
            const f32 side_v = (x_me >= 0.0f) ? 1.0f : -1.0f;
            if (z_me > hd.out_d_pos - 40.0f) {
                z_me = hd.out_d_pos + 28.0f;
            } else {
                x_me = side_v * std::min(hd.out_w + 30.0f, hd.outer_max_x - 16.0f);
            }
        }
        x_me = std::clamp(x_me, -(hd.outer_max_x - 12.0f), hd.outer_max_x - 12.0f);
    } else if (hiac_ent && z_me >= 330.0f && z_me <= 535.0f) {
        // Funnel cleanly through the open ramp-side Cell Door (X in [-75, +75], door leaf swings on -X side)
        for (s32 other = 0; other < actor; ++other) {
            const f32 x_ot = actors[other].x();
            const f32 z_ot = actors[other].z();
            if (std::fabs(x_me - x_ot) < 52.0f && std::fabs(z_me - z_ot) < 52.0f) {
                z_me = std::max(z_me, z_ot + 56.0f);
            }
        }
        x_me = std::clamp(x_me, -36.0f, 46.0f);
    } else if (!arcade_arenas_no_stage() && z_me > 500.0f) {
        const f32 max_ramp_x = is_elevated_hanamichi() ? 92.0f : (hiac_ent ? 96.0f : 118.0f);
        x_me = std::clamp(x_me, -max_ramp_x, max_ramp_x);
    } else if (hiac_ent && z_me < 330.0f) {
        x_me = std::clamp(x_me, -345.0f, 345.0f);
        z_me = std::clamp(z_me, -345.0f, 345.0f);
    } else {
        x_me = std::clamp(x_me, -485.0f, 485.0f);
        z_me = std::clamp(z_me, -485.0f, 485.0f);
    }

    rec_me.x() = x_me;
    rec_me.z() = z_me;
}

static s32 g_cur_step_actor = -1;

struct CurStepActorGuard {
    s32 prev;
    explicit CurStepActorGuard(s32 a) : prev(g_cur_step_actor) { g_cur_step_actor = a; }
    ~CurStepActorGuard() { g_cur_step_actor = prev; }
};

s32 entrances_step_path(s32 actor) {
    CurStepActorGuard step_guard(actor);
    const bool stage_rush = fullent::career_stage_rush_active();
    const auto actors = nm::view::SceneActorView::from(static_cast<P<void>>(nm::scene_actors()));
    const s32 amode = static_cast<s32>(nm::actor_mode());

    // Item 17: Staggered stage emergence (~0.5s beat for rear pair, widened for narrow openings).
    // Hold rear/delayed teammates at spawn until their stage emergence beat arrives so nobody spawns overlapping.
    if (fullent::enabled() && amode == -4 && actor > 0 && actor < kMaxEntActors &&
        g_ent.stage_delay_ticks[actor] > 0) {
        g_ent.stage_delay_ticks[actor]--;
        return 0;
    }

    const bool stage_walkoff_spd =
        fullent::enabled() && amode == -4 && actor >= 0 && actor < 4 &&
        static_cast<s32>(nm::ptr<s32>(nm::addr::entrance_actor_phases)[actor]) == 8;
    if ((!fullent::enabled() && !stage_rush) || (amode != -10 && !stage_walkoff_spd)) {
        const s32 ret = orig_ent::step_path(actor);
        if (fullent::enabled() && (g_ent.group_count >= 2 || static_cast<s32>(nm::entrance_partner_count()) != 0) &&
            is_valid_rdram_ptr(static_cast<u32>(nm::scene_actors()))) {
            enforce_partner_separation(actor, actors, false);
        }
        return ret;
    }

    const auto rec = actors[actor];
    const bool was_point0 = (static_cast<s32>(nm::ptr<s32>(nm::addr::preview_man_animation)[actor]) == 0);

    const u16 anim_file  = static_cast<u16>(static_cast<s16>(rec.anim_file()));
    const bool is_valet  = ((actor & 1) != 0) && (static_cast<s32>(nm::entrance_partner_count()) < 0);
    const u32 custom_spd = (stage_rush && !is_valet) ? 7u : walk_speed_for_anim(anim_file);

    const f32 pre_x = rec.x();
    const f32 pre_z = rec.z();
    s32 stepped = 0;
    if (custom_spd != 0u) {
        const u8 saved_byte = nm::entrance_style_speed_byte();
        const u8 tuned_byte = (u8)(std::clamp(custom_spd, 1u, 7u) << 5);
        nm::entrance_style_speed_byte() = tuned_byte;
        stepped = orig_ent::step_path(actor);
        nm::entrance_style_speed_byte() = saved_byte;
    } else {
        stepped = orig_ent::step_path(actor);
    }

    // Round 8 Item #14: Look-ahead tangential obstacle avoidance for multi-person entrances & corner
    // climbers (Austin 4-corner, Rock 2-corner) so wrestlers smoothly arc around partners/valets/waiters
    // instead of walking straight into them and waiting for radial collision pushing.
    const s32 my_ph = (actor >= 0 && actor < kMaxEntActors)
                          ? static_cast<s32>(nm::ptr<s32>(nm::addr::entrance_actor_phases)[actor])
                          : 0;
    if (actor >= 0 && actor < kMaxEntActors && (my_ph == 12 || (my_ph >= 4 && my_ph <= 8))) {
        const f32 cur_x = rec.x();
        const f32 cur_z = rec.z();
        const f32 vx = cur_x - pre_x;
        const f32 vz = cur_z - pre_z;
        const f32 spd = std::sqrt(vx * vx + vz * vz);
        if (spd > 0.5f) {
            const f32 ux = vx / spd, uz = vz / spd;
            const s32 n_act = std::clamp(g_ent.group_count, 1, kMaxEntActors);
            f32 steer_x = 0.0f, steer_z = 0.0f;
            auto avoid_body = [&](f32 ox, f32 oz) {
                const f32 dx = ox - cur_x;
                const f32 dz = oz - cur_z;
                const f32 ahead = dx * ux + dz * uz;
                if (ahead < -15.0f || ahead > 115.0f) return;
                const f32 lat = -dx * uz + dz * ux; // signed perpendicular distance
                if (std::fabs(lat) >= 72.0f) return;
                // Curve smoothly to the clearer side (prefer curving toward ring interior when inside ring)
                f32 side = (lat >= 0.0f) ? -1.0f : 1.0f;
                if (std::fabs(lat) < 12.0f && my_ph == 12) {
                    const f32 px_side = -uz, pz_side = ux;
                    side = ((cur_x + px_side * 40.0f) * (cur_x + px_side * 40.0f) +
                            (cur_z + pz_side * 40.0f) * (cur_z + pz_side * 40.0f) <
                            (cur_x - px_side * 40.0f) * (cur_x - px_side * 40.0f) +
                            (cur_z - pz_side * 40.0f) * (cur_z - pz_side * 40.0f)) ? 1.0f : -1.0f;
                }
                const f32 urgency = (1.0f - std::fabs(lat) / 72.0f) * (1.0f - std::max(0.0f, ahead) / 130.0f);
                const f32 push = std::clamp(urgency * spd * 1.45f, 0.0f, spd * 0.95f);
                steer_x += (-uz) * side * push;
                steer_z += ( ux) * side * push;
            };
            for (s32 o = 0; o < n_act; ++o) {
                if (o == actor) continue;
                const s32 oph = static_cast<s32>(nm::ptr<s32>(nm::addr::entrance_actor_phases)[o]);
                if (my_ph == 12 && oph < 12) continue;
                avoid_body(actors[o].x(), actors[o].z());
            }
            if (my_ph == 12) {
                for (s32 wi = 0; wi < 4; ++wi) {
                    if (fullent::g_waiters[wi].initialized) {
                        avoid_body(fullent::g_waiters[wi].x, fullent::g_waiters[wi].z);
                    }
                }
            }
            if (std::fabs(steer_x) > 0.01f || std::fabs(steer_z) > 0.01f) {
                f32 nx = cur_x + steer_x;
                f32 nz = cur_z + steer_z;
                if (my_ph == 12) {
                    nx = std::clamp(nx, -205.0f, 205.0f);
                    nz = std::clamp(nz, -205.0f, 205.0f);
                }
                rec.x() = nx;
                rec.z() = nz;
            }
        }
    }

    enforce_partner_separation(actor, actors, was_point0);
    return stepped;
}

// ---- 4a/b/c. Custom multi-corner path points + continuous stage->ramp hand-off ----
s32 entrances_path_low_flags(s32 path, s32 point) {
    NativePathPt pt{};
    if (fullent::enabled() && lookup_custom_path_point(path, point, pt)) {
        return (s32)(pt.flags & 0xFu);
    }
    return orig_ent::path_low_flags(path, point);
}

// Flags bits 4-7 of a path point, from the native corner paths when applicable.
s32 entrances_path_high_flags(s32 path, s32 point) {
    NativePathPt pt{};
    if (fullent::enabled() && lookup_custom_path_point(path, point, pt)) {
        return (s32)(pt.flags & 0xF0u);
    }
    return orig_ent::path_high_flags(path, point);
}

// Host-struct variant of entrances_read_path_point (no RDRAM scratch buffer needed).
s32 entrances_read_path_point_native(s32 path, s32 point, nm::PathPoint& out) {
    NativePathPt pt{};
    if (fullent::enabled() && lookup_custom_path_point(path, point, pt)) {
        out.x = static_cast<f32>(pt.x);
        out.y = (pt.flags & 0x10u) ? -400.0f : 0.0f;
        out.z = static_cast<f32>(pt.z);
        out.facing_flags = static_cast<f32>(pt.flags & 0xFC0u);
        return (s32)((pt.flags & 0xFu) * 4u);
    }

    const u32 entry = static_cast<u32>(native::scene_path_point(path, point));
    const u16 flags = *P<u16>(entry + 4u);
    out.x = static_cast<f32>(*P<s16>(entry + 0u));
    out.z = static_cast<f32>(*P<s16>(entry + 2u));
    out.y = ((flags & 0x10u) != 0u) ? -400.0f : 0.0f;
    out.facing_flags = static_cast<f32>(static_cast<u32>(flags & 0xFC0u));
    const s32 ret = static_cast<s32>(flags & 0xFu) * 4;

    const s32 pid = path & 0xFF;
    // Ring-only arenas (VPW2 Budokan/Dome/AKI Hall/Stadium): use clean VPW2 corner-aisle walk paths (no steps detours, no stub)
    if (fullent::enabled() && arcade_arenas_no_stage() && (pid == 5 || pid == 6) && point >= 0 && point < 8) {
        const auto& tbl = (pid == 5) ? kNoStagePath5XZ : kNoStagePath6XZ;
        out.x = static_cast<f32>(tbl[point][0]);
        out.z = static_cast<f32>(tbl[point][1]);
    } else if (fullent::enabled() && pid == 5 && point >= 1 && point < 8) {
        // Route Path 5 cleanly around the outside of the (+X, +Z) steel ring steps (points 1..7)
        out.x = static_cast<f32>(kPath5ClearedXZ[point][0]);
        out.z = static_cast<f32>(kPath5ClearedXZ[point][1]);
    }

    // Ring-only arenas fallback for any other ring-walk paths (7..8)
    if (fullent::enabled() && arcade_arenas_no_stage() && (pid == 7 || pid == 8)) {
        float ex = 0.0f, ez = 440.0f;
        (void)arcade_arenas_entrance_start(&ex, &ez);
        if (out.z > ez) {
            out.z = ez;
            if (point == 0) out.x = ex;
        }
    }

    // Dedicated parallel ramp lanes when a tag partner or valet walks out together:
    // Keep Path 5 (+X lane) and Path 6 (-X lane) well separated at the foot of the ramp (pt 1)
    // and Path 7 (-X) / Path 8 (+X) separated along straight ramp approaches so they never converge!
    const bool has_partner_now = (static_cast<s32>(nm::entrance_partner_count()) != 0);
    if (fullent::enabled() && has_partner_now && !arcade_arenas_no_stage()) {
        if ((pid == 5 || pid == 6) && point == 1) {
            out.x = (pid == 5) ? 64.0f : -64.0f;
        } else if ((pid == 7 || pid == 8) && point > 0) {
            // Trio formation: 3rd teammate on Path 8 walks down the center lane (X=0) cleanly
            // behind the front pair (Paths 6 & 5), matching enforce_partner_separation's V-formation.
            if (g_ent.group_count == 3 && pid == 8 && g_cur_step_actor == 2) {
                out.x = 0.0f;
            } else {
                out.x = (pid == 8) ? 58.0f : -58.0f;
            }
        }
    }

    // Continuous hand-off on point 0 of ring-walk paths (5..8):
    // Place actors 0..3 at their exact sub-step 3 exit (x, z) so there is ZERO teleport
    // when sub-step 3 hands off to sub-step 4!
    // During Career Stage Rush, start directly from the stage promo position (front + 96.0f).
    const bool stage_rush = fullent::career_stage_rush_active();
    if ((fullent::enabled() || stage_rush) && !arcade_arenas_no_stage() && point == 0 && pid >= 5 && pid <= 8) {
        const s32 path1_id = static_cast<s32>(static_cast<u32>(nm::ptr<u32>(nm::addr::entrance_walk_path)[1]) & 0xFFu);
        const bool is_actor1 = has_partner_now && (pid == path1_id);
        if (!stage_rush && g_ent.handoff.valid) {
            int idx = (is_actor1 && g_ent.handoff.has_partner) ? 1 : 0;
            if (g_cur_step_actor >= 0 && g_cur_step_actor < kMaxEntActors && g_cur_step_actor < g_ent.handoff.count) {
                idx = g_cur_step_actor;
            }
            out.x = g_ent.handoff.x[idx];
            out.z = g_ent.handoff.z[idx];
        } else {
            f32 ax = 0.0f, front = 0.0f;
            if (rs::entrance_stage(&ax, &front) && front > out.z) {
                const f32 lane = has_partner_now ? ((pid == 5 || pid == 8) ? 58.0f : -58.0f) : 0.0f;
                out.x = ax + lane;
                out.z = front + (stage_rush ? 96.0f : 60.0f);
            }
        }
    }
    // Elevated hanamichi (VPW2 Dome Road): keep every waypoint (including pt 0 handoff) strictly on the X=[-100,+100] walkway
    if (fullent::enabled() && is_elevated_hanamichi() && (pid == 7 || pid == 8)) {
        const bool is_tag = static_cast<s32>(nm::entrance_partner_count()) != 0;
        if (point != 0) out.x = is_tag ? ((pid == 7) ? -48.0f : 48.0f) : 0.0f;
        else out.x = std::clamp(out.x, -100.0f, 100.0f);
        if (out.z > 1080.0f) out.z = 1080.0f;
    }
    // Hell in a Cell: route straight through the open ramp-side Cell Door (+Z wall, X in [-75, +75],
    // door leaf swung outward on the -X side) onto the +Z apron without clipping the jambs or fence.
    if (fullent::enabled() && native::hiac_in_stock_arena() && (pid == 7 || pid == 8)) {
        if (point != 0) {
            out.x = has_partner_now ? ((pid == 8) ? 34.0f : -22.0f) : 0.0f;
        } else {
            out.x = arcade_arenas_no_stage() ? (has_partner_now ? ((pid == 8) ? 34.0f : -22.0f) : 0.0f)
                                             : std::clamp(out.x, -88.0f, 88.0f);
            if (arcade_arenas_no_stage() && out.z < 465.0f) out.z = 465.0f;
        }
    }
    return ret;
}

// Reads a path point into `out`. Native corner paths are served from their tables; stock
// ring-walk paths are then adjusted: path 5 is rerouted around the ring steps, ring-only
// arenas are clamped inside the barricade, and point 0 becomes the stage hand-off position.
s32 entrances_read_path_point(s32 path, s32 point, P<void> out) {
    NativePathPt pt{};
    const auto out_pos = nm::view::Vec3fView::from(out);
    if (fullent::enabled() && lookup_custom_path_point(path, point, pt)) {
        out_pos.x() = static_cast<f32>(pt.x);
        out_pos.y() = (pt.flags & 0x10u) ? -400.0f : 0.0f;
        out_pos.z() = static_cast<f32>(pt.z);
        out_pos.at<f32>(0x10) = static_cast<f32>(pt.flags & 0xFC0u);
        return (s32)((pt.flags & 0xFu) * 4u);
    }

    const s32 ret = orig_ent::read_path(path, point, out);

    const s32 pid = path & 0xFF;
    // Ring-only arenas (VPW2 Budokan/Dome/AKI Hall/Stadium): use clean VPW2 corner-aisle walk paths (no steps detours, no stub)
    if (fullent::enabled() && arcade_arenas_no_stage() && (pid == 5 || pid == 6) && point >= 0 && point < 8) {
        const auto& tbl = (pid == 5) ? kNoStagePath5XZ : kNoStagePath6XZ;
        out_pos.x() = static_cast<f32>(tbl[point][0]);
        out_pos.z() = static_cast<f32>(tbl[point][1]);
    } else if (fullent::enabled() && pid == 5 && point >= 1 && point < 8) {
        // Route Path 5 cleanly around the outside of the (+X, +Z) steel ring steps (points 1..7)
        out_pos.x() = static_cast<f32>(kPath5ClearedXZ[point][0]);
        out_pos.z() = static_cast<f32>(kPath5ClearedXZ[point][1]);
    }

    // Ring-only arenas fallback for any other ring-walk paths (7..8)
    if (fullent::enabled() && arcade_arenas_no_stage() && (pid == 7 || pid == 8)) {
        float ex = 0.0f, ez = 440.0f;
        (void)arcade_arenas_entrance_start(&ex, &ez);
        const f32 cur_z = out_pos.z();
        if (cur_z > ez) {
            out_pos.z() = ez;
            if (point == 0) out_pos.x() = ex;
        }
    }

    const bool has_partner_now = (static_cast<s32>(nm::entrance_partner_count()) != 0);
    if (fullent::enabled() && has_partner_now && !arcade_arenas_no_stage()) {
        if ((pid == 5 || pid == 6) && point == 1) {
            out_pos.x() = (pid == 5) ? 64.0f : -64.0f;
        } else if ((pid == 7 || pid == 8) && point > 0) {
            if (g_ent.group_count == 3 && pid == 8 && g_cur_step_actor == 2) {
                out_pos.x() = 0.0f;
            } else {
                out_pos.x() = (pid == 8) ? 58.0f : -58.0f;
            }
        }
    }

    // Continuous hand-off on point 0 of ring-walk paths (5..8):
    // Place actors 0..3 at their exact sub-step 3 exit (x, z) so there is ZERO teleport
    // when sub-step 3 hands off to sub-step 4!
    // During Career Stage Rush, start directly from the stage promo position (front + 96.0f).
    const bool stage_rush = fullent::career_stage_rush_active();
    if ((fullent::enabled() || stage_rush) && !arcade_arenas_no_stage() && point == 0 && pid >= 5 && pid <= 8) {
        const s32 path1_id = static_cast<s32>(static_cast<u32>(nm::ptr<u32>(nm::addr::entrance_walk_path)[1]) & 0xFFu);
        const bool is_actor1 = has_partner_now && (pid == path1_id);
        if (!stage_rush && g_ent.handoff.valid) {
            int idx = (is_actor1 && g_ent.handoff.has_partner) ? 1 : 0;
            if (g_cur_step_actor >= 0 && g_cur_step_actor < kMaxEntActors && g_cur_step_actor < g_ent.handoff.count) {
                idx = g_cur_step_actor;
            }
            out_pos.x() = g_ent.handoff.x[idx];
            out_pos.z() = g_ent.handoff.z[idx];
        } else {
            f32 ax = 0.0f, front = 0.0f;
            if (rs::entrance_stage(&ax, &front) && front > static_cast<f32>(out_pos.z())) {
                const f32 lane = has_partner_now ? ((pid == 5 || pid == 8) ? 58.0f : -58.0f) : 0.0f;
                out_pos.x() = ax + lane;
                out_pos.z() = front + (stage_rush ? 96.0f : 60.0f);
            }
        }
    }
    // Elevated hanamichi (VPW2 Dome Road): keep every waypoint (including pt 0 handoff) strictly on the X=[-100,+100] walkway
    if (fullent::enabled() && is_elevated_hanamichi() && (pid == 7 || pid == 8)) {
        const bool is_tag = static_cast<s32>(nm::entrance_partner_count()) != 0;
        if (point != 0) out_pos.x() = is_tag ? ((pid == 7) ? -48.0f : 48.0f) : 0.0f;
        else out_pos.x() = std::clamp(static_cast<f32>(out_pos.x()), -100.0f, 100.0f);
        if (static_cast<f32>(out_pos.z()) > 1080.0f) out_pos.z() = 1080.0f;
    }
    // Hell in a Cell: route straight through the open ramp-side Cell Door onto the +Z apron.
    if (fullent::enabled() && native::hiac_in_stock_arena() && (pid == 7 || pid == 8)) {
        if (point != 0) {
            out_pos.x() = has_partner_now ? ((pid == 8) ? 34.0f : -22.0f) : 0.0f;
        } else {
            out_pos.x() = arcade_arenas_no_stage() ? (has_partner_now ? ((pid == 8) ? 34.0f : -22.0f) : 0.0f)
                                                   : std::clamp(static_cast<f32>(out_pos.x()), -88.0f, 88.0f);
            if (arcade_arenas_no_stage() && static_cast<f32>(out_pos.z()) < 465.0f) out_pos.z() = 465.0f;
        }
    }
    return ret;
}

// ---- 5. step_entrance_lighting (func_80109418) ----
// Preserves all stock entrance lighting (Kane 0x500 red, Undertaker 0x700 dark blue + lightning,
// DX green, etc.) and adds:
//   - Brood crimson-red lighting (0x68, 0x18, 0x18) for Gangrel (0x0408)
//   - Dark-to-bright Lights-Up cue (0x80, 0x80, 0x80) after Kane's ringpost fire / Undertaker's arm raise
void entrances_lighting(void) {
    if (fullent::enabled()) {
        if (g_ent.lights_up_now) {
            native::cam_ease_light_colour(0x80, 0x80, 0x80, 0x10);
            return;
        }
        const s32 entrant = nm::entering_entrant();
        if (entrant >= 0 && entrant < 4) {
            const s32 id   = nm::ptr<s32>(nm::addr::match_slot_superstars)[entrant];
            const s32 cost = nm::ptr<s32>(nm::addr::match_slot_costumes)[entrant];
            const s32 fx   = native::media_entrance_fx(id, cost);
            // The Rock (0x0001): steady bright stadium entrance lighting instead of stock N64's harsh 0.5s dim/bright strobe
            if (id == 0x0001) {
                native::cam_ease_light_colour(0x80, 0x80, 0x7C, 0x10);
                return;
            }
            // Gangrel (Brood): deep crimson red arena lighting when stock fx has no lighting bit
            if (id == 0x0408 && (fx & 0xF00) == 0) {
                native::cam_ease_light_colour(0x68, 0x18, 0x18, 0x10);
                return;
            }
        }
    }
    orig_ent::lighting();
}

// ---- 6. apply_menu_camera (func_800E2388) ----
// Sub-step 3 (stage): Stock No Mercy stage cameras by default, or WWE '13 choreographed stage camera
//                     for superstars with a WWE '13 profile (e.g. The Rock 0x0001) in full-arena mode.
// Sub-step 4 (ramp -> ringside -> ring):
//   - Profiled superstars (e.g. The Rock): Authentic WWE '13 multi-cut camera choreography with dynamic float FOV
//   - All other superstars: WWE '13-style multi-cut TV broadcast camera director
//   - Mathematical Ring-Exclusion Guard & Ringstage Floor Guard prevent ANY clipping!
void entrances_apply_camera(s32 camera) {
    const s32 seq = nm::front_end_sequence();
    const bool inring_intro = arcade_arenas_no_stage() && (seq == 0x1B || seq == 0x1C || seq == 0x1D);
    const bool stage_step = is_stage_step(seq);
    const bool walk_step  = is_ring_walk_step(seq);
    const W13CamProfile profile = wwe13_cam_profile_for_entrant(current_entrant_superstar_id());
    const bool use_stage_move12 = stage_step && fullent::enabled() && ent::in_full_arena_frame();

    if ((!inring_intro && !fullent::enabled() && !fullent::career_stage_rush_active()) ||
        static_cast<s32>(nm::front_end_mode()) != 0 ||
        static_cast<s16>(nm::menu_screen()) != static_cast<s16>(nm::consts::MenuScreenId::kEntrance) ||
        (!inring_intro && !walk_step && !use_stage_move12)) {
        orig_ent::apply_camera(camera);
        return;
    }

    const u32 actors_base = static_cast<u32>(nm::scene_actors());
    if (!is_valid_rdram_ptr(actors_base)) {
        orig_ent::apply_camera(camera);
        return;
    }

    // SceneActor X is mirrored into camera/render space (matching aim_entrance_camera_focus: focus_x = -actor_x).
    const auto actors = nm::view::SceneActorView::from(actors_base);
    const auto actor0 = actors[0];
    const f32 x0 = -static_cast<f32>(actor0.x());
    const f32 y0 =  static_cast<f32>(actor0.y()) + ent::lift_of_place(actor0.field_ptr<f32>(nm::field::SceneActor::x).a);
    const f32 z0 =  static_cast<f32>(actor0.z());
    const s32 phase0 = nm::entrance_actor_phases();
    const s32 path0  = static_cast<s32>(static_cast<u32>(static_cast<s32>(nm::entrance_walk_path())) & 0xFFu);

    // Frame bounding midpoint of ALL active entering teammates (2, 3, or 4 wrestlers!)
    f32 fx = x0, fy = y0, fz = z0, spread = 0.0f;
    const s32 cam_gcnt = std::clamp(std::max(g_ent.group_count, (static_cast<s32>(nm::entrance_partner_count()) != 0) ? 2 : 1), 1, kMaxEntActors);
    if (cam_gcnt >= 2) {
        f32 min_x = x0, max_x = x0, sum_x = x0, sum_z = z0, max_y = y0;
        s32 vis_n = 1;
        for (s32 a = 1; a < cam_gcnt; ++a) {
            const auto act = actors[a];
            if (static_cast<s32>(act.draw_flags()) == 0x80) continue;
            const f32 xa = -static_cast<f32>(act.x());
            const f32 ya =  static_cast<f32>(act.y()) + ent::lift_of_place(act.field_ptr<f32>(nm::field::SceneActor::x).a);
            const f32 za =  static_cast<f32>(act.z());
            if (std::fabs(za - z0) < 420.0f && std::fabs(xa - x0) < 420.0f) {
                sum_x += xa; sum_z += za;
                if (xa < min_x) min_x = xa;
                if (xa > max_x) max_x = xa;
                if (ya > max_y) max_y = ya;
                vis_n++;
            }
        }
        fx = sum_x / static_cast<f32>(vis_n);
        fy = max_y;
        fz = sum_z / static_cast<f32>(vis_n);
        spread = max_x - min_x;
    }

    f32 sx = 0.0f, stage_front = 1800.0f;
    if (!rs::entrance_stage(&sx, &stage_front)) {
        stage_front = 1400.0f;
    }
    const f32 eff_pose_z = ent::stage_pose_z();
    const f32 ramp_top   = std::max({ stage_front, eff_pose_z, 1250.0f });
    const f32 ramp_span = std::max(ramp_top - 430.0f, 550.0f);
    const f32 ramp_t    = (fz - 430.0f) / ramp_span;
    const f32 side      = (path0 == 6) ? 1.0f : -1.0f;

    const bool hiac_ent = native::hiac_in_stock_arena();
    native::HiacDims hiac_hd{};
    if (hiac_ent) native::hiac_get_dims(&hiac_hd);

    // Defaults for this frame's shot; the branches below choose eye, focus and shot id.
    Vec3 want_eye{};
    Vec3 want_focus{ fx, fy + 92.0f, fz };
    f32  want_fov        = 33.0f;
    f32  smooth_eye      = 0.14f;
    f32  smooth_focus    = 0.20f;
    f32  min_floor_clear = 85.0f;
    bool allow_in_ring   = false;
    bool use_custom_fov  = false;
    s32  shot_id         = 0;

    if (inring_intro) {
        if (seq == 0x1B) {
            // Phase 1: World Tour / VPW64 wide establishing ring sweep showing all wrestlers facing across the ring
            const f32 t = std::clamp((f32)g_ent.inring_intro_ticks / 36.0f, 0.0f, 1.0f);
            shot_id    = 60;
            want_eye   = { -340.0f + 180.0f * t, 325.0f - 25.0f * t, -545.0f };
            want_focus = { 0.0f, 125.0f, 0.0f };
            smooth_eye = 0.22f;
        } else if (seq == 0x1C && g_ent.inring_intro_stage == 1) {
            // Phase 2: Authentic World Tour 3-beat unobstructed in-ring hero camera facing the active corner wrestler:
            //   Beat A (approach): medium shot straight along wrestler's facing vector
            //   Beat B (taunt):    smooth low-angle close-up zoom + subtle 28-deg 3/4 orbit framing full pose
            //   Beat C (pullback): smooth ease back to medium distance before cutting cleanly to next wrestler
            const s32 n_men  = std::clamp(static_cast<s32>(nm::scene_men_count()), 1, 4);
            const s32 cur    = std::clamp(g_ent.inring_intro_actor, 0, n_men - 1);
            const auto cur_actor = actors[cur];
            const f32 rx     = -static_cast<f32>(cur_actor.x());
            const f32 ry     =  std::max(static_cast<f32>(cur_actor.y()), 90.0f);
            const f32 rz     =  static_cast<f32>(cur_actor.z());
            const s32 fac    = static_cast<s32>(static_cast<u32>(static_cast<s32>(cur_actor.facing())) & 0xFFFu);
            const f32 base_ang = (f32)fac * (6.283185307f / 4096.0f);

            const bool in_beat_a = !g_ent.inring_taunt_triggered;
            const bool in_beat_c = (g_ent.inring_pullback_tick >= 0);
            const f32  bt = in_beat_a ? 0.0f
                          : in_beat_c ? 1.0f
                          : std::clamp((f32)(g_ent.inring_intro_ticks - 12) / 56.0f, 0.0f, 1.0f);

            // Distance & elevation: medium (295, y+130) -> full-body hero (270->258, y+108->100) -> pullback (295, y+128)
            // Render forward vector for facing angle a is (-sin(a), +cos(a)), placing eye directly in front of face!
            const f32 dist   = in_beat_a ? 295.0f : (in_beat_c ? 295.0f : lerpf(270.0f, 258.0f, bt));
            const f32 eye_h  = in_beat_a ? 130.0f : (in_beat_c ? 128.0f : lerpf(108.0f, 100.0f, bt));
            const f32 foc_h  = in_beat_a ? 112.0f : (in_beat_c ? 112.0f : 116.0f);
            const f32 orbit  = lerpf(-0.16f, 0.26f, bt);  // ~-9 deg -> +15 deg dramatic 3/4 orbit!
            const f32 cam_a  = base_ang + orbit;

            shot_id       = 61 + cur;
            want_eye      = { rx - dist * std::sin(cam_a), ry + eye_h, rz + dist * std::cos(cam_a) };
            want_focus    = { rx, ry + foc_h, rz };
            allow_in_ring = true;
            smooth_eye    = in_beat_a ? 0.25f : 0.12f;
            smooth_focus  = 0.22f;
        } else {
            // Phase 3 & 0x1D Fade-Out: hold clean wide hard-cam ring shot right into the match bell!
            shot_id    = 68;
            want_eye   = { 0.0f, 300.0f, -560.0f };
            want_focus = { 0.0f, 125.0f, 0.0f };
            smooth_eye = 0.22f;
        }
    } else if (use_stage_move12) {
        // Unified Stock No Mercy Move 12 Initial Stage Entrance Camera (all arenas & entrants):
        // Dead-center down the aisle at classic eye-to-low hero angle (ty+192 -> ty+110, Z: pose_z-768 -> pose_z-448),
        // continuous across the entire stage emergence + taunt with ZERO elevated 3/4 drift, ZERO crowd lift,
        // and ZERO discontinuous teleport glitches! Clamped >= 355u so short stages (VPW2 Dome Road) clear the ring.
        // Guard against frame 0-1 of sub-step 3 before actor0 has stepped onto the stage (when actor0 is still at
        // origin (0,0,0) behind the camera, which previously spun the lens backward to the ring and then swept
        // straight down through the ramp floor as actor0 spawned on stage!).
        f32 stx = sx, sty = fy, stz = stage_front, spose_z = ramp_top;
        ent::stage_frame_origin(&stx, &sty, &stz, &spose_z);
        if (spose_z < 500.0f) spose_z = ramp_top;
        const bool actor0_on_stage =
            (static_cast<s32>(actor0.draw_flags()) != 0x80) &&
            (z0 >= std::min(stage_front, spose_z) - 240.0f);
        if (actor0_on_stage) {
            g_ent.stage_ticks++;
        }
        const f32 raw_u = std::clamp(static_cast<f32>(g_ent.stage_ticks) / 140.0f, 0.0f, 1.0f);
        const f32 u = raw_u * raw_u * (3.0f - 2.0f * raw_u);
        const f32 z_start = std::max(spose_z - 768.0f, 355.0f);
        const f32 z_end   = std::max(spose_z - 448.0f, z_start + 60.0f);
        shot_id         = 10;
        want_eye        = { -stx, sty + lerpf(192.0f, 110.0f, u), lerpf(z_start, z_end, u) };
        want_focus      = actor0_on_stage
            ? Vec3{ fx, fy + 104.0f, fz }
            : Vec3{ -stx, sty + 104.0f, spose_z };
        want_fov        = 33.0f;
        smooth_eye      = 0.16f;
        smooth_focus    = 0.22f;
        min_floor_clear = 72.0f;
    } else if (profile == W13CamProfile::TheRock) {
        ChoreoCamEval ev{};
        eval_rock_wwe13_camera(false, actors,
                               x0, y0, z0, fx, fy, fz, spread,
                               phase0, path0, stage_front, ramp_t, ev);
        shot_id         = ev.shot_id;
        want_eye        = ev.eye;
        want_focus      = ev.focus;
        want_fov        = ev.fov;
        smooth_eye      = ev.smooth_eye;
        smooth_focus    = ev.smooth_focus;
        min_floor_clear = ev.min_floor_clear;
        allow_in_ring   = ev.allow_in_ring;
        use_custom_fov  = true;
    } else if (phase0 >= 12) {
        // Inside the ring: dynamic corner-turnbuckle framing OR iconic WWF Hard-Cam.
        // In multi-person entrances, once actor 0 finishes (held_phase / phase 15), smoothly frame
        // any still-taunting teammate (or frame all in-ring teammates together)!
        s32 focus_a = 0;
        if (g_ent.held_phase && cam_gcnt >= 2) {
            const auto phs = nm::ptr<s32>(nm::addr::entrance_actor_phases);
            for (s32 a = 1; a < cam_gcnt; ++a) {
                if (phs[a] >= 12 && phs[a] < 15) { focus_a = a; break; }
            }
        }
        const s32 focus_ir = g_ent.inring_paths[focus_a];
        if (is_corner_path(focus_ir)) {
            const auto fa = actors[focus_a];
            const f32 fax = -static_cast<f32>(fa.x());
            const f32 fay =  static_cast<f32>(fa.y());
            const f32 faz =  static_cast<f32>(fa.z());
            const s32 pt_idx = nm::ptr<s32>(nm::addr::preview_man_animation)[focus_a];
            NativePathPt pt{};
            f32 acx = -180.0f, cz = -180.0f;
            if (lookup_custom_path_point(focus_ir, pt_idx, pt) && (pt.x != 0 || pt.z != 0)) {
                acx = (f32)pt.x;
                cz  = (f32)pt.z;
            }
            const f32 cx = -acx;
            shot_id = 40 + ((cx > 0.0f) ? 1 : 0) + ((cz > 0.0f) ? 2 : 0);
            const s32 fph = static_cast<s32>(nm::ptr<s32>(nm::addr::entrance_actor_phases)[focus_a]);
            // Round 8 Item #15: When climbing/saluting on a turnbuckle (phase 13/14, e.g. Austin 4-corner),
            // elevate focus height to track upper body & raised arms (~295..315) instead of knees (205)!
            f32 corner_focus_y = std::max(fay, 90.0f) + 125.0f;
            f32 corner_eye_y = 285.0f;
            if (fph == 13 || fph == 14) {
                const f32 live_py = nm::ptr<f32>(nm::addr::wrestler_place_y)[focus_a];
                corner_focus_y = std::max(295.0f, live_py + 95.0f);
                corner_eye_y = 268.0f;
            }
            want_eye   = { -cx * 0.55f, corner_eye_y, std::clamp(-cz * 2.75f, -495.0f, 495.0f) };
            want_focus = { fax * 0.65f + cx * 0.35f, corner_focus_y, faz * 0.65f + cz * 0.35f };
        } else {
            shot_id = 30;
            // In Hell in a Cell, stay >= 185u outside the -Z Cell wall so it keeps clean LOS framing
            // with visible partition borders instead of triggering close-proximity full transparency!
            const f32 hc_z = hiac_ent ? -(hiac_hd.out_d + 185.0f) : -505.0f;
            want_eye   = { 0.0f, hiac_ent ? 335.0f : 305.0f, hc_z };
            want_focus = { fx * 0.55f, std::max(fy, 90.0f) + 88.0f, fz * 0.55f };
        }
    } else if (hiac_ent && !arcade_arenas_no_stage() && phase0 < 12 && fz <= hiac_hd.out_d_pos + 360.0f && z0 >= hiac_hd.out_d_pos - 65.0f) {
        // Shot 14 -- Hell in a Cell Door-Entry Broadcast Camera:
        // Positioned 215u OUTSIDE the +Z Cell wall (angled from +X past the -X outward-swinging steel door leaf)
        // so the Cell wall stays 100% solid (never triggers close-proximity transparency fade) and cleanly shows the
        // wrestler walking down the ramp and straight through the open Cell doorway!
        shot_id    = 14;
        want_eye   = { 128.0f, std::max(fy, 35.0f) + 185.0f, hiac_hd.out_d_pos + 215.0f };
        want_focus = { fx * 0.65f, std::max(fy, 25.0f) + 125.0f, std::clamp(fz, hiac_hd.out_d_pos - 70.0f, hiac_hd.out_d_pos + 220.0f) };
        min_floor_clear = 76.0f;
    } else if ((phase0 >= 4 || arcade_arenas_no_stage()) && (z0 <= 430.0f || (z0 <= 490.0f && std::fabs(x0) >= 130.0f))) {
        // Ringside walk, ring steps climb, apron taunt (Triple H / Big Show / Angle), or slide-in.
        // Keep ALL ringside/apron camera eyes strictly inside the +/-530 barricade (+/-485 max) so
        // front-row 3D audience members and raised crowd signs NEVER block or clip into the camera!
        // In Hell in a Cell, stay >= 175u clear of the Cell walls so no wall fades out from close-proximity proximity.
        const bool on_apron = (phase0 >= 10);
        if (hiac_ent) {
            const f32 safe_x = std::max(210.0f, hiac_hd.out_w - 175.0f);
            const f32 safe_z = std::max(220.0f, hiac_hd.out_d_pos - 175.0f);
            shot_id    = 23;
            want_eye   = { (path0 == 6 || x0 > 130.0f) ? safe_x : -safe_x, on_apron ? 265.0f : 240.0f, safe_z };
            want_focus = { x0, on_apron ? (std::max(y0, 90.0f) + 100.0f) : (std::max(y0, 35.0f) + 82.0f), z0 };
        } else if (on_apron && g_ent.inring_path == 13) {
            if (path0 == 6 || x0 > 130.0f) {
                shot_id    = 24;
                want_eye   = { 485.0f, 210.0f, 115.0f };
                want_focus = { x0 - 15.0f, 195.0f, z0 + 15.0f };
            } else if (path0 == 5 || x0 < -130.0f) {
                shot_id    = 25;
                want_eye   = { -485.0f, 210.0f, std::clamp(z0 + 115.0f, -480.0f, 480.0f) };
                want_focus = { x0 + 15.0f, 195.0f, z0 + 15.0f };
            } else {
                shot_id    = 26;
                want_eye   = { std::clamp(x0 + 115.0f, -480.0f, 480.0f), 210.0f, 485.0f };
                want_focus = { x0, 195.0f, z0 - 15.0f };
            }
        } else if (path0 == 6 || x0 > 130.0f) {
            shot_id    = 21;
            want_eye   = { 485.0f, on_apron ? 275.0f : 255.0f, 310.0f };
            want_focus = { x0, on_apron ? (std::max(y0, 90.0f) + 100.0f) : (std::max(y0, 35.0f) + 82.0f), z0 };
        } else if (path0 == 5 || x0 < -130.0f) {
            shot_id    = 22;
            want_eye   = { -485.0f, on_apron ? 275.0f : 255.0f, 310.0f };
            want_focus = { x0, on_apron ? (std::max(y0, 90.0f) + 100.0f) : (std::max(y0, 35.0f) + 82.0f), z0 };
        } else {
            shot_id    = 23;
            want_eye   = { on_apron ? -275.0f : -245.0f, on_apron ? 275.0f : 255.0f, 485.0f };
            want_focus = { x0, on_apron ? (std::max(y0, 90.0f) + 100.0f) : (std::max(y0, 35.0f) + 82.0f), z0 };
        }
    } else if (ramp_t > 0.58f) {
        // Shot 11 -- Upper Ramp: Contrasting Eye-Level Side-View Tracking Shot!
        // Deliberately contrasts with Shot 10's front-on Stock Move 12 stage angle (no redundant elevated 3/4 jib!),
        // staying cleanly inside aisle_x_lim so clamp_ring_guard never shoves the camera up into the stands!
        shot_id = 11;
        f32 amz = 515.0f, aax = 140.0f;
        rs::aisle_bounds(&amz, &aax);
        const f32 side_x = std::clamp(aax - 16.0f, 118.0f, 178.0f);
        const f32 dist_z = 168.0f + spread * 0.65f;
        want_eye   = { fx + side * side_x, fy + 132.0f, fz - dist_z };
        want_focus = { fx, fy + 124.0f, fz + 18.0f };
        min_floor_clear = 76.0f;
    } else if (ramp_t > 0.24f) {
        // Shot 12 -- Mid Ramp: Tight front-tracking Steadicam inside the arena's real ramp aisle!
        // Round 8 Item #15: Frame upper chest/face cleanly across all wrestler heights (including 7-footers
        // like Undertaker/Kane/Big Show whose heads reach fy+195u) without ever cropping at the chest!
        shot_id = 12;
        f32 amz = 515.0f, aax = 140.0f;
        rs::aisle_bounds(&amz, &aax);
        const f32 lane_lim = std::max(115.0f, aax - 32.0f);
        const f32 head_h = 185.0f;
        const f32 dist_z = 278.0f + spread * 0.90f;
        const f32 eye_z  = hiac_ent ? std::max(fz - dist_z, hiac_hd.out_d_pos + 185.0f) : (fz - dist_z);
        want_eye   = { std::clamp(fx - side * 88.0f, -lane_lim, lane_lim), fy + head_h * 0.80f, eye_z };
        want_focus = { fx, fy + head_h * 0.74f, fz - 10.0f };
    } else {
        // Shot 13 -- Lower Ramp: Unobstructed Ringside Low-Angle Approach looking up the ramp!
        shot_id = 13;
        want_eye   = { side * 320.0f, std::max(fy, 25.0f) + 180.0f, 445.0f };
        want_focus = { fx, fy + 135.0f, fz };
    }

    // Ringstage Floor Guard: keep camera eye safely above raised ramp/stage deck (actor X = -eye.x)
    const f32 floor_y = rs::ground_here(-want_eye.x, want_eye.z);
    if (want_eye.y < floor_y + min_floor_clear) {
        const f32 eye_lift = (floor_y + min_floor_clear) - want_eye.y;
        want_eye.y = floor_y + min_floor_clear;
        // Preserve face headroom on sloped ramps when floor guard pushes the camera higher
        if (shot_id == 11 || shot_id == 12 || shot_id == 13 || shot_id == 112) {
            want_focus.y += eye_lift * 0.55f;
        }
    }

    // Mathematical Ring-Exclusion, Barricade & 3D Audience Clearance Guard:
    // - Ring occupies [-280..+280, 0..90, -280..+280].
    // - Barricade sits at +/-530 around ringside and +/-165..190 along the ramp (Z > 515), with 3D fans
    //   and raised signs standing immediately behind those lines (reaching heights up to ~250..275).
    // - Keep low/medium entrance cameras strictly inside the unobstructed floor/aisle corridor, and
    //   ensure any elevated broadcast crane outside the barricade stays high above all fans & signs!
    const bool tight_no_stage = arcade_arenas_no_stage();
    const bool tight_hanamichi = is_elevated_hanamichi();
    f32 arena_mouth_z = 530.0f, arena_aisle_x = 140.0f;
    rs::aisle_bounds(&arena_mouth_z, &arena_aisle_x);
    const f32 ramp_z_thr = std::max(515.0f, arena_mouth_z - 15.0f);
    const f32 aisle_x_lim = std::max(145.0f, arena_aisle_x - 10.0f);
    const f32 ring_lim = std::max(490.0f, arena_mouth_z - 35.0f);
    auto clamp_ring_guard = [&](Vec3& e) {
        if (tight_no_stage) {
            e.x = std::clamp(e.x, -490.0f, 490.0f);
            e.z = std::clamp(e.z, -490.0f, 490.0f);
        } else if (tight_hanamichi) {
            e.x = std::clamp(e.x, -490.0f, 490.0f);
            e.z = std::clamp(e.z, -490.0f, 1080.0f);
        } else if (e.z > ramp_z_thr) {
            // Narrow entrance alley guard (e.g. Royal Rumble garage alley X in [-240, +240] + overhead taxi)
            f32 min_ax = 0.0f, max_ax = 0.0f;
            if (e.z > 1400.0f && rs::walkable_x_span(e.z, &min_ax, &max_ax) && (max_ax - min_ax) < 560.0f) {
                const f32 lo_cam_x = -max_ax + 24.0f;
                const f32 hi_cam_x = -min_ax - 24.0f;
                if (lo_cam_x < hi_cam_x) e.x = std::clamp(e.x, lo_cam_x, hi_cam_x);
                if (e.z > 2250.0f && e.y > 345.0f) e.y = 345.0f;
            } else {
                // Along the ramp: respect each arena's real aisle_x (140 NM / 200 WWE '12/'13).
                const f32 ramp_floor = rs::ground_here(-e.x, e.z);
                if (std::fabs(e.x) > aisle_x_lim && e.y < std::max(ramp_floor, 35.0f) + 295.0f) {
                    e.y = std::max(ramp_floor, 35.0f) + 295.0f;
                }
            }
        } else {
            // Around ringside (Z <= ramp_z_thr): keep low cameras inside the arena's real barricade.
            if (e.y < 290.0f) {
                e.x = std::clamp(e.x, -ring_lim, ring_lim);
                e.z = std::clamp(e.z, -ring_lim, ring_lim);
            } else if ((std::fabs(e.x) > ring_lim + 15.0f || std::fabs(e.z) > ring_lim + 15.0f) && e.y < 305.0f) {
                e.y = 305.0f;
            }
        }
        if (allow_in_ring) {
            e.x = std::clamp(e.x, -215.0f, 215.0f);
            e.z = std::clamp(e.z, -215.0f, 215.0f);
            if (e.y < 155.0f) e.y = 155.0f;
        } else if (std::fabs(e.x) < 430.0f && std::fabs(e.z) < 430.0f && e.y < 220.0f) {
            e.y = 220.0f;
        }
    };
    clamp_ring_guard(want_eye);

    // Cut instantly on a new shot or a large eye/focus jump; otherwise ease toward the wanted camera.
    const f32 jump_eye_sq = (want_eye.x - g_ent.cam_eye.x) * (want_eye.x - g_ent.cam_eye.x) +
                            (want_eye.y - g_ent.cam_eye.y) * (want_eye.y - g_ent.cam_eye.y) +
                            (want_eye.z - g_ent.cam_eye.z) * (want_eye.z - g_ent.cam_eye.z);
    const f32 jump_focus_sq = (want_focus.x - g_ent.cam_focus.x) * (want_focus.x - g_ent.cam_focus.x) +
                              (want_focus.y - g_ent.cam_focus.y) * (want_focus.y - g_ent.cam_focus.y) +
                              (want_focus.z - g_ent.cam_focus.z) * (want_focus.z - g_ent.cam_focus.z);
    if (!g_ent.cam_initialized || shot_id != g_ent.cam_shot_id ||
        jump_eye_sq > 450.0f * 450.0f || jump_focus_sq > 450.0f * 450.0f) {
        g_ent.cam_eye         = want_eye;
        g_ent.cam_focus       = want_focus;
        g_ent.cam_fov         = want_fov;
        g_ent.cam_shot_id     = shot_id;
        g_ent.shot_ticks      = 0;
        g_ent.cam_initialized = true;
    } else {
        g_ent.shot_ticks++;
        g_ent.cam_eye.x   += (want_eye.x   - g_ent.cam_eye.x)   * smooth_eye;
        g_ent.cam_eye.y   += (want_eye.y   - g_ent.cam_eye.y)   * smooth_eye;
        g_ent.cam_eye.z   += (want_eye.z   - g_ent.cam_eye.z)   * smooth_eye;
        g_ent.cam_focus.x += (want_focus.x - g_ent.cam_focus.x) * smooth_focus;
        g_ent.cam_focus.y += (want_focus.y - g_ent.cam_focus.y) * smooth_focus;
        g_ent.cam_focus.z += (want_focus.z - g_ent.cam_focus.z) * smooth_focus;
        g_ent.cam_fov     += (want_fov     - g_ent.cam_fov)     * 0.18f;
        clamp_ring_guard(g_ent.cam_eye);
    }

    // Publish position, look angles and focus to the menu camera, then let the stock code
    // build the matrices (with a custom field of view afterwards when a profile asks for one).
    const auto cam_pos = nm::view::Vec3fView::from(nm::addr::menu_camera);
    cam_pos.x() = g_ent.cam_eye.x;
    cam_pos.y() = g_ent.cam_eye.y;
    cam_pos.z() = g_ent.cam_eye.z;

    const f32 dx = g_ent.cam_focus.x - g_ent.cam_eye.x;
    const f32 dy = g_ent.cam_focus.y - g_ent.cam_eye.y;
    const f32 dz = g_ent.cam_focus.z - g_ent.cam_eye.z;
    const f32 horiz = std::sqrt(dx * dx + dz * dz);
    constexpr f32 kRadToDeg = 57.2957795f;
    const f32 pitch_deg = -std::atan2(dy, std::max(horiz, 1.0f)) * kRadToDeg;
    const f32 yaw_deg   =  std::atan2(dx, dz) * kRadToDeg;

    const auto cam_ang = nm::view::Vec3fView::from(nm::addr::menu_camera_angles);
    cam_ang.x() = pitch_deg;
    cam_ang.y() = yaw_deg;
    cam_ang.z() = 0.0f;
    const auto cam_turn = nm::view::Vec3fView::from(nm::addr::menu_camera_kept_turn);
    cam_turn.x() = pitch_deg;
    cam_turn.y() = yaw_deg;
    cam_turn.z() = 0.0f;
    const auto cam_focus = nm::view::Vec3fView::from(nm::addr::menu_camera_focus);
    cam_focus.x() = g_ent.cam_focus.x;
    cam_focus.y() = g_ent.cam_focus.y;
    cam_focus.z() = g_ent.cam_focus.z;
    nm::camera_focus_blend() = 0x100;

    orig_ent::apply_camera(camera);

    if (use_custom_fov) {
        apply_custom_fov_camera(camera, g_ent.cam_fov, g_ent.cam_eye, g_ent.cam_focus);
    }
}

}  // namespace native
