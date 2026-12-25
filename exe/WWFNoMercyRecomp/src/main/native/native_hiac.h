#pragma once

// native_hiac.h -- Isolated Hell in a Cell (HIAC) match module for Ultimate No Mercy.
//
// Self-contained prototype scoped to stock WWF No Mercy ring arenas. All external
// hook points are guarded by NM_ENABLE_HIAC so this feature can be developed, tested,
// or cleanly disabled/paused without affecting any other match type or release branch.

#ifndef NM_ENABLE_HIAC
#define NM_ENABLE_HIAC 1
#endif

#include <cstdint>

namespace native {

struct HiacDims {
    float half_w = 430.0f;       // expanded left/right Cell half-width (No Mercy: 430, WWE '13: 475)
    float half_d = 415.0f;       // commentary-side (-Z) Cell half-depth (No Mercy: 415, WWE '13: 460)
    float half_d_pos = 395.0f;   // ramp-side (+Z) Cell half-depth (wider outside ramp clearance!)
    float in_w   = 425.0f;       // inner wall collision half-width
    float in_d   = 410.0f;       // inner wall collision -Z half-depth
    float in_d_pos = 390.0f;     // inner wall collision +Z half-depth
    float out_w  = 437.0f;       // outer wall collision half-width
    float out_d  = 422.0f;       // outer wall collision -Z half-depth
    float out_d_pos = 402.0f;    // outer wall collision +Z half-depth
    float roof_w = 418.0f;       // roof perimeter collision half-width
    float roof_d = 403.0f;       // roof perimeter collision -Z half-depth
    float roof_d_pos = 383.0f;   // roof perimeter collision +Z half-depth
    float roof_y = 470.0f;       // roof elevation (No Mercy: 470, WWE '13: 510)
    float panel_half_w = 215.0f; // center breakable panel half-X
    float panel_half_d = 207.5f; // center breakable panel -Z half-Z
    float panel_half_d_pos = 197.5f; // center breakable panel +Z half-Z (matches divz[3]=HDP*0.5!)
    float door_x0 = -75.0f;      // ramp-side +Z door (open during entrances, locked in match; breakout bay #0)
    float door_x1 =  75.0f;
    float door_h  = 215.0f;
    float breach_x0 = 295.0f;    // commentary-table-side (-Z) narrower 4th structural bay [+295..+HW] clearing Table 2 (+278)
    float breach_x1 = 430.0f;
    float breach_h  = 235.0f;
    float side_panel_z0 = -165.0f; // unused (left/right crowd-facing panels disabled in Round 9 Item 3)
    float side_panel_z1 =  -25.0f;
    float outer_max_x = 505.0f;  // outer barricade X limit
    float outer_min_z = -665.0f; // outer barricade -Z (announce table) limit
    float outer_max_z = 505.0f;  // outer barricade +Z (ramp) limit
    float outer_ramp_max_z = 720.0f; // open ramp aisle +Z limit when |X| < ramp_mouth_w
    float ramp_mouth_w = 140.0f;
    float table_front_z = -455.0f;
    bool  wwe13_scale = false;   // true when using WWE '13 larger Cell geometry/dimensions
};

struct HiacRenderSnapshot {
    bool active = false;
    bool is_entrance = false;
    bool door_open = false;
    bool breach_open = false;
    bool breach_left_open = false;
    bool side_open[4] = { false, false, false, false }; // 0=+Z door, 1=+X right, 2=-Z comm right, 3=-X left
    bool any_on_roof = false;
    bool any_on_ground = false;
    bool any_in_ring_under_roof = false; // QA10 Item 4: true ONLY when a legal competitor is inside ring under roof
    bool any_climbing = false;
    bool wwe13_style = false;
    bool classic_textures = false;
    int32_t cell_style = 0;            // 0 = AUTO, 1 = CLASSIC NM, 2 = WWE '13 (forced regardless of arena)
    float door_angle_deg = 0.0f;       // 0 = closed, up to 115 deg swung outward
    float breach_rattle = 0.0f;
    float breach_left_rattle = 0.0f;
    float side_rattle[4] = { 0, 0, 0, 0 }; // 0=+Z door, 1=+X right, 2=-Z comm right, 3=-X left
    uint8_t panel_hp[4] = { 3, 3, 3, 3 }; // 3 = intact, 2 = stressed, 1 = heavily sagging, 0 = broken hole
    float panel_rattle[4] = { 0, 0, 0, 0 };
    float wall_rattle[4] = { 0, 0, 0, 0 }; // 0=+Z, 1=+X, 2=-Z, 3=-X
    float max_wrestler_y = 0.0f;
    float cam_eye[3] = { 0, 0, 0 };
    float cam_at[3] = { 0, 0, 0 };
    float focus_pos[3] = { 0, 90.0f, 0 }; // player-prioritized active wrestler focus pos (game coords)
    int climbing_wall = -1;               // 0=+Z, 1=+X, 2=-Z, 3=-X, or -1 if nobody climbing
    int solid_wall = -1;                  // 0..3: wall kept 100% opaque during OMG!/crash breakout so door never fades before impact
    float door_blast_t = 0.0f;            // seconds since explosive OMG! door break (drives flying padlock/chain & latch sparks)
    float breach_left_blast_t = 0.0f;     // seconds since explosive OMG! -Z LEFT breach break
    float side_blast_t[4] = { 0, 0, 0, 0 }; // seconds since breakout on each side (0=door, 1=+X, 2=-Z right, 3=-X) for flying panels & sparks
    // Cell geometry constants mirrored for 3D renderer (game-space coordinates; renderer negates X).
    float half_w = 430.0f;
    float half_d = 415.0f;
    float half_d_pos = 395.0f;
    float roof_y = 470.0f;
    float panel_half_w = 210.0f;     // QA10 Item 5: 4 breakable center roof panels aligned cleanly over ring!
    float panel_half_d = 210.0f;
    float panel_half_d_pos = 210.0f;
    float door_x0 = -75.0f;
    float door_x1 =  75.0f;
    float door_h = 215.0f;
    float breach_x0 = 295.0f;
    float breach_x1 = 430.0f;
    float breach_h = 235.0f;
    float side_panel_z0 = -165.0f;
    float side_panel_z1 =  -25.0f;
};

#if NM_ENABLE_HIAC

// Master enable check.
constexpr bool hiac_enabled() { return true; }

// Menu selection arm/disarm state (armed from Exhibition -> "Hell in a Cell", disarmed on any other mode/menu).
void hiac_set_armed(bool on);
bool hiac_is_armed();

// True when HIAC is armed AND the currently selected/loaded venue is a stock WWF No Mercy ring arena.
bool hiac_in_stock_arena();

// True while a live Hell in a Cell match is actively running in a stock WWF No Mercy ring arena.
bool hiac_is_active();

// Announce Table 2 placement helpers (tables stay at their original stock positions in both normal
// and Hell in a Cell matches; the 4-partition Cell places the narrower right-side breach panel
// cleanly to the right of Table 2 at [+295..+half_w]).
int   hiac_table2_col_x();
float hiac_table2_render_x();
float hiac_table_split_x();

// True while the Hell in a Cell structure is visible before/during entrances (show opening, stage,
// ramp walk, in-ring intros) with the ramp-side Cell Door swung wide open.
bool hiac_is_entrance_active();

// Runtime-built 2096-byte 128x32 CI4 TEX0 label "Hell in a Cell" sliced from WWF No Mercy's
// own Exhibition menu lettering (same font & palette as Cage Match).
const uint8_t* hiac_label_picture();

// Raw per-port pad capture (called from native_targeting / pad pipeline so climb & door inputs read clean buttons).
void hiac_pad_hook(const uint16_t ob[4], const uint8_t ox[4], const uint8_t oy[4]);

// Rules hook called from gce_set_match_flags_from_kind() when HIAC is armed.
void hiac_on_rules_apply();

// Per-frame match logic tick (called from native_logic_core.cpp alongside targeting_frame()).
void hiac_frame_tick();

// Elevation hooks for ringstage_pose() and ringstage shadow placement.
float hiac_pose_lift(uint32_t wrestler_addr);
float hiac_shadow_y(int slot, float default_y);
bool hiac_shadow_override(int slot, float* out_y);

// True when HIAC owns this wrestler's state/animation step (climbing, roof mount/dismount, falling, crash landing)
// so stock idle/walk dispatch does not overwrite authentic steel cage climb/fall animations.
bool hiac_owns_wrestler_state(uint32_t wrestler_addr);

// True during brief heavy-impact hit-stop frames (e.g. Throw Off Cell tabletop crunch, OMG! steel door smash)
// so glc_pose_all_wrestlers() holds the wrestler's animation pose cleanly without advancing frames.
bool hiac_pose_frozen(int slot);

// True when stock ring/apron/barricade wall collision should be bypassed for this wrestler
// (e.g., while climbing the Cell wall, mounting/dismounting, or falling off/through the Cell).
bool hiac_skip_stock_walls(uint32_t wrestler_addr);

// True when this slot is currently outside the Cell perimeter or fighting on the Cell roof.
bool hiac_slot_is_outside_cell(int slot);
bool hiac_slot_is_on_roof(int slot);
bool hiac_door_is_open();
bool hiac_breach_is_open();
bool hiac_breach_left_is_open();

// Authentic Cell wall impact shake & metallic clank hook: called ONLY from real stock wall impacts
// (Irish whip into Cell wall, close-range face-smash into Cell wall, wall-crash stagger reactions).
void hiac_on_wall_impact(uint32_t wall_addr, int slot, float intensity = 1.0f);

// Native Wall-Groggy & Strong-Strike Crash-Through hooks (matching In-Crowd Fighting's barricade groggy):
// Irish-whipping an opponent into the closed commentary-side corner panel (-Z) OR closed ramp-side Cell door (+Z)
// puts them slumped groggy against the steel mesh (0x2F14 -> 0x2F18); any strong strike or running strike
// blasts them straight through the wall/door onto the outside ringside floor via kCrashThroughWall!
bool hiac_wall_is_breakable_bay(uint16_t wall_id);
void hiac_wall_groggy_mark(int slot, uint32_t wall_addr);
bool hiac_wall_groggy_active(int slot, uint32_t* out_wall);
void hiac_wall_groggy_clear(int slot);
bool hiac_try_crash_through_wall(uint32_t victim_rec, uint32_t wall_addr);
bool hiac_try_omg4_wall_break_from_step(uint32_t step_addr);
// Round 8 Item #19: Intercept roof-edge diving attacks BEFORE stock state-1 strike/grapple consumes A/B!
bool hiac_try_roof_dive_from_step(uint32_t step_addr);
// Intercept roof-hole C-Up climb-down BEFORE stock gce_try_c_up_at_ropes fires apron-climb on the roof!
bool hiac_try_roof_hole_descent_from_step(uint32_t step_addr);

// Native impact-frame roof panel durability hook (called from maf_break_backstage_object_at_impact):
// Qualifies strong grapples/slams using WWF No Mercy's own impact_frame (same class as table breaks),
// breaking intact roof squares on the 3rd qualifying slam (or immediately on a Special/Finisher).
void hiac_on_roof_impact(uint32_t wrestler_addr);

// Round 8 Items #7 & #19: Stock WWF No Mercy 600-frame Instant Replay bridge for HIAC OMG moments.
void hiac_replay_record_frame(int frame_idx);
void hiac_replay_begin_step(int frame_idx);
void hiac_replay_end();
bool hiac_replay_active();
float hiac_replay_lift(int slot);
int hiac_replay_anim_kind_raw(int slot);

// Secondary Announce Table (Table 2) 600-frame Instant Replay bridge (implemented in native_arena_copies.cpp):
// Records Table 2 intact state per frame and replays intact -> slow-mo smash on exact impact frame, then
// restores the live post-match broken/intact state when Instant Replay finishes.
void table2_replay_record_frame(int frame_idx);
void table2_replay_step(int frame_idx, int fading);
void table2_replay_loop_reset();
void table2_replay_end();

// Unified HIAC wall ownership filter used by otf_push_out_of_walls_worker and all AI/whip wall raycasts:
//   - OnRoof: tests ONLY roof-perimeter containment walls (916..919), blocking ordinary walk-off cleanly.
//   - InsideCell: tests inner Cell walls (900..907), skipping open Door/Breach, outer walls, and roof walls.
//   - OutsideCell: tests outer Cell walls (908..915), skipping open Door/Breach, inner walls, and roof walls.
bool hiac_should_skip_wall(int slot, uint16_t wall_id);

// Native CPU steering hook called right after rs::ai_after_step() in native_ringstage_cpu.inc.
void hiac_ai_after_step();

// True when two wrestler slots are on the same vertical combat plane (both ground/ring OR both on roof).
// Prevents ground wrestlers from ghost-colliding, striking, or grappling roof wrestlers 470u overhead.
bool hiac_same_plane(int slot_a, int slot_b);

// Broadcast camera elevation/framing override when climbing, on the Cell roof, or falling.
void hiac_apply_camera();

// Arena-aware active Cell geometry dimensions (No Mercy expanded default vs WWE '13 stadium scale).
void hiac_get_dims(HiacDims* out);

// Independent Options 3-way Cell style setting:
//   0 = AUTO (WWE '13 on WWE '12/'13 arenas, Classic No Mercy on stock/AKI arenas)
//   1 = CLASSIC NM (forced Classic No Mercy Steel Cage look on all arenas)
//   2 = WWE '13 (forced WWE '13 Hell in a Cell look on all arenas)
void hiac_set_cell_style(int32_t style);
int32_t hiac_cell_style();
// Native Options toggle for Hell in a Cell special/cinematic camera angles (wall-break, roof-break,
// throw-off-cell, roof-dive): true = cinematic angles ON (default), false = stock straight-on camera only.
void hiac_set_special_cams(bool on);
bool hiac_special_cams();
inline void hiac_set_classic_textures(bool classic) { hiac_set_cell_style(classic ? 1 : 0); }
inline bool hiac_classic_textures() { return hiac_cell_style() == 1; }

// Native collision geometry bridge (implemented in native_arena_walls.cpp):
// Toggles the live Cell Door, commentary-side OMG! Wall Breach, and broken roof-panel hole records.
void arena_hiac_set_door_open(bool open);
void arena_hiac_set_breach_open(bool open);
void arena_hiac_set_breach_left_open(bool open);
void arena_hiac_set_side_panel_open(int side, bool open); // 0=+Z door, 1=+X right, 2=-Z comm right, 3=-X left, 4=-Z comm left
void arena_hiac_set_panel_broken(int panel_id, bool broken);

// Reserved wall record IDs for Hell in a Cell perimeter, door, breach, side panels, roof-edge, and roof-hole walls.
// Inner faces: 1100..1107 + 1136..1141 (normals point inward toward ring).
// Outer faces: 1108..1115 + 1142..1147 (normals point outward toward ringside / ramp).
// Roof edges:  1116..1119 (non-crash soft containment).
// Roof holes:  1120..1135 (4 panels x 4 edges).
constexpr uint16_t kHiacWallIdBase          = 1100u;
constexpr uint16_t kHiacWallIdDoorIn        = 1104u;
constexpr uint16_t kHiacWallIdBreachIn      = 1106u;
constexpr uint16_t kHiacWallIdBreachLeftIn  = 1107u;
constexpr uint16_t kHiacWallIdOuterBase     = 1108u;
constexpr uint16_t kHiacWallIdDoorOut       = 1112u;
constexpr uint16_t kHiacWallIdBreachOut     = 1114u;
constexpr uint16_t kHiacWallIdBreachLeftOut = 1115u;
constexpr uint16_t kHiacWallIdRoofBase    = 1116u;
constexpr uint16_t kHiacWallIdHoleBase    = 1120u;
constexpr uint16_t kHiacWallIdSideInBase  = 1136u; // 1136=+X segA, 1137=+X panel, 1138=+X segB, 1139=-X segA, 1140=-X panel, 1141=-X segB
constexpr uint16_t kHiacWallIdPxPanelIn   = 1137u;
constexpr uint16_t kHiacWallIdNxPanelIn   = 1140u;
constexpr uint16_t kHiacWallIdSideOutBase = 1142u; // 1142=+X segA, 1143=+X panel, 1144=+X segB, 1145=-X segA, 1146=-X panel, 1147=-X segB
constexpr uint16_t kHiacWallIdPxPanelOut  = 1143u;
constexpr uint16_t kHiacWallIdNxPanelOut  = 1146u;
constexpr uint16_t kHiacWallIdHoleEnd    = 1136u;
constexpr uint16_t kHiacWallIdEnd        = 1136u;

// Thread-safe render snapshot for arcade_view.cpp::draw_hiac_3d().
bool hiac_get_render_snapshot(HiacRenderSnapshot* out);

// Direct native C++ instant match boot for --hiac-qa=<climb|autoclimb|roof|ring>:
// initializes engine tables/save/roster once and configures Austin vs Rock in RAW IS WAR
// Hell in a Cell so cfg_run_game_loop() jumps straight into gce_run_match() with zero menus.
bool hiac_direct_boot_prepare();

#else

constexpr bool hiac_enabled() { return false; }
inline void hiac_set_armed(bool) {}
inline bool hiac_is_armed() { return false; }
inline bool hiac_in_stock_arena() { return false; }
inline bool hiac_is_active() { return false; }
inline bool hiac_is_entrance_active() { return false; }
inline const uint8_t* hiac_label_picture() { return nullptr; }
inline void hiac_pad_hook(const uint16_t[4], const uint8_t[4], const uint8_t[4]) {}
inline void hiac_on_rules_apply() {}
inline void hiac_frame_tick() {}
inline float hiac_pose_lift(uint32_t) { return 0.0f; }
inline float hiac_shadow_y(int, float default_y) { return default_y; }
inline bool hiac_shadow_override(int, float*) { return false; }
inline bool hiac_owns_wrestler_state(uint32_t) { return false; }
inline bool hiac_pose_frozen(int) { return false; }
inline bool hiac_skip_stock_walls(uint32_t) { return false; }
inline bool hiac_slot_is_outside_cell(int) { return false; }
inline bool hiac_slot_is_on_roof(int) { return false; }
inline bool hiac_door_is_open() { return false; }
inline bool hiac_breach_is_open() { return false; }
inline bool hiac_breach_left_is_open() { return false; }
inline void hiac_on_wall_impact(uint32_t, int, float = 1.0f) {}
inline bool hiac_wall_is_breakable_bay(uint16_t) { return false; }
inline void hiac_wall_groggy_mark(int, uint32_t) {}
inline bool hiac_wall_groggy_active(int, uint32_t*) { return false; }
inline void hiac_wall_groggy_clear(int) {}
inline bool hiac_try_crash_through_wall(uint32_t, uint32_t) { return false; }
inline bool hiac_try_omg4_wall_break_from_step(uint32_t) { return false; }
inline bool hiac_try_roof_dive_from_step(uint32_t) { return false; }
inline bool hiac_try_roof_hole_descent_from_step(uint32_t) { return false; }
inline void hiac_on_roof_impact(uint32_t) {}
inline bool hiac_should_skip_wall(int, uint16_t) { return false; }
inline void hiac_ai_after_step() {}
inline bool hiac_same_plane(int, int) { return true; }
inline void hiac_apply_camera() {}
inline void hiac_get_dims(HiacDims* out) { if (out) *out = HiacDims{}; }
inline void hiac_set_cell_style(int32_t) {}
inline int32_t hiac_cell_style() { return 0; }
inline void hiac_set_special_cams(bool) {}
inline bool hiac_special_cams() { return true; }
inline void hiac_set_classic_textures(bool) {}
inline bool hiac_classic_textures() { return false; }
inline void arena_hiac_set_door_open(bool) {}
inline void arena_hiac_set_breach_open(bool) {}
inline void arena_hiac_set_breach_left_open(bool) {}
inline void arena_hiac_set_panel_broken(int, bool) {}
inline bool hiac_get_render_snapshot(HiacRenderSnapshot* out) { if (out) out->active = false; return false; }
inline bool hiac_direct_boot_prepare() { return false; }

#endif

} // namespace native
