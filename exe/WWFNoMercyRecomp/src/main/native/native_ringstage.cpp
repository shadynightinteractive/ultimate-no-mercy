// native_ringstage.cpp -- every arena's ring and its stage one fightable area, natively (wwe13crowd step 10 S3, 2026-12-01; notes
// PLAN_step11 11f). The feature: data/ringstage/RINGSTAGE.md, data/stagecollide/COLLISION.md (requirement 2026-11-02: the ring
// area and the close-up stage area as one, no transitions; every stage playable on its ramp, the Revenge and WM 2000 ones too,
// with collision from the models). Until this step it was the mod's (mod/src/arena_ringstage.c and 13 MIPS edits in
// mod/gen/patches.py); now it is the exe's: these game functions are taken over by our own copies of their proved converted
// texts (native_ringstage_copies.inc, written by tools/lift/ringstage_native_copies.py), changed only where the feature changes
// them, and rw_800EDCF4 (the area change) by an override of its converted original. The rs:: helpers below are the feature.
// Two more game functions it changes are hooked by the mod's own features (mod/recomp/hooks_recomp.c), and a native override
// can't share a function with a hook: the CPU's step (func_800F03F0: the Royal Rumble's and Survivor Series' CPU) and arrival in
// an area (func_80115000: the Rumble's match set-up). Their edits stay mod/gen/patches.py's until those features are native,
// calling in here: recomp_arcade_ringstage_ai / _ai_post, and the arrival spots' place recomp_arcade_ringstage_take hands back.
//
// Each arena's walls and floors are its own data, made from its models (the walls: native_arena_walls.cpp). What the walls
// can't do is here: the game keeps a man's y at 0 or 90 by writing those numbers, so his y stays the game's and his pose is
// lifted by the ground under him (func_8012F9CC, one gateway: every bone, the camera and the shadow follow); the count-out as
// in the stage area (none) past the old door line; the door at the back of the stage; the CPU's way round; the camera's blend
// into the stage area's camera up the ramp; a Royal Rumble's entrants from the arena's own back. With no map (the ring alone)
// every function here is what the game does.
//
// The arena's map (its walkable cells and heights: gen/arenas_collide.py, arenas_walls.py write_ringstage -- the game's ten made
// at the first start by the exe's port "ringstage", the arcade's by the ROM importer) is still in the mod's image with the rest
// of the arena data until that data's home is the exe's (PLAN_step11 11e): mod/src/arena.c tells the exe where the table is,
// with the venue and the arcade arena in play, at every ring build -- recomp_arcade_ringstage_take, the one handoff. A folder
// arena's own walk map is made here (native_arena_walls.cpp arena_own_walk_map). The arrival spots are the game's own table,
// read from the ROM, with the arena's first: made here into the place arena.c keeps for func_80115000's edit (below).
//
// The mod's remaining readers ask the exe: the Lumberjack match the floor's height (recomp_arcade_ringstage_ground_at), QA the
// stage's front and its state words (recomp_arcade_ringstage_front, recomp_arcade_ringstage_qa).
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <queue>
#include <span>
#include <string>
#include <vector>
#include "json/json.hpp"
#include "librecomp/game.hpp"
#include "librecomp/helpers.hpp"
#include "librecomp/overlays.hpp"
#include "lifted_overrides.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "native_hiac.h"
#include "../crowd_brawl_layout.h"
#include "nm_views.h"
#include "nm_globals.h"
#include "native_direct_call.h"
#include "native_logic_menus.h"
#include "native_logic_rumble.h"

u32 native_rumble_match_setup_fn();

u32 arena_own_walk_map(u32 based);                       // (native_arena_walls.cpp: the folder arena in play's own walk map, 0 none)
u32 arena_walls_in_play(int which);                      // (native_arena_walls.cpp: the walls in play's word `which`)
bool arena_without_steps();                              // (native_arena_copies.cpp: active arena suppresses steel ring steps)
extern "C" void func_800E30D8(uint8_t* rdram, recomp_context* ctx);   // the stage area's camera (its area-10 case)

void arcade_arenas_take_in_play(int venue, int arcade);   // (src/main/arcade_arenas.cpp: the arena choice -- the folder arena or stock shell in play, at each build)
bool arcade_arenas_no_stage();
bool arcade_arenas_is_wwe12_or_wwe13();       // (src/main/arcade_arenas.cpp: ring-only arena without stage walk map)
float arcade_view_aspect_native();             // (src/main/arcade_view.cpp: live output viewport aspect ratio)
bool arcade_arenas_entrance_start(float* x, float* z); // (src/main/arcade_arenas.cpp: ringside spawn point)
const nlohmann::json* arcade_arenas_walk_in_play();   // (src/main/arcade_arenas.cpp: active arena's walk params, null none)
namespace wt_intro { void step(s32 paused_arg); void reset(); }  // (native_wt_intro.cpp: live-match World Tour / VPW64 intro)
namespace ent { bool in_full_arena_frame(); }                    // (native_entrance.cpp: full-arena entrance / story stage active)
namespace native { int hard_cam_enabled(); }  // (native_logic_settings.cpp: F2 > GAME SETTINGS > CAMERA ANGLE)

namespace rs {
namespace {

// ---- the game's memory ---------------------------------------------------------------------------------------------------------
// Returns the absolute value of floating-point scalar v.
inline f32 abs_f(f32 v) { return v < 0.0f ? -v : v; }

static_assert(nm::view::WrestlerView::kStride == nm::consts::RecordSize::kWrestler,
              "WrestlerView stride must match RecordSize::kWrestler");
// Returns a typed view of wrestler slot s in the six-man wrestler record array.
inline nm::view::WrestlerView wrestler_of(u32 s) { return nm::view::WrestlerView(nm::addr::wrestler_records)[s]; }
constexpr int SLOTS = nm::consts::Slots::kMaxWideSlots;   // every slot the engine has (the Lumberjack match's walk-out brings men 6 .. 31 too)
constexpr f32 RATE = 8.0f;                   // (a pose's lift moves at most this a step: two men in a hold on the ramp, a throw over its edge)
// the map's numbers (gen/arenas_walls.py write_ringstage: the same for every arena)
constexpr int COUNT_Z = 800, NEAR_DIST = 200, MOUTH_Z = 530, AISLE_X = 140, GRID = 40;
constexpr u16 BTN_XPLUS = 256, BTN_XMINUS = 512;
constexpr u32 SPOTS = nm::addr::walk_in_area_start_x, SPOTS_N = 84;   // ovl_e: the arrival spots (s16 x, z, facing by index)
constexpr u32 OVL_E_RAM = nm::addr::overlay_e_vram, OVL_E_ROM = 0x144BE0u;
// Returns the active match wrestler slot count from HUD state, defaulting to 4 if out of range.
int slots_n() {
    const int n = static_cast<int>(static_cast<u8>(nm::hud_player_count()));
    return (n < 1 || n > SLOTS) ? nm::consts::Slots::kStockSlotCount : n;
}

// ---- the arena's map (an XrsArena: s16 x0, z0, w, h; u32 cells; s16 front, own_y, ax, az, qx, qz, crowd_z, crowd_y -- 28 bytes)
struct Map { bool on = false, own_walk = false; int x0 = 0, z0 = 0, w = 0, h = 0, front = 0, own_y = 0, ax = 0, az = 0, qx = 0, qz = 0, crowd_z = 0, crowd_y = 0; std::vector<uint8_t> cells; };
Map ra;                                      // this arena's (the one taken at the ring's build)
int cur_mouth_z = MOUTH_Z, cur_aisle_x = AISLE_X, cur_door_line = COUNT_Z;   // active arena's aisle mouth / width / count-out line
u32 maps = 0, maps_n = 0;                    // arena.c's table: the maps' place and count (the mod's image, until PLAN_step11 11e)
int xarena_base = 7, xarena_n = 0, arcade_k = -1;
// Loads an arena ring-and-stage walk map (XrsArena header and walkable height grid) from RDRAM into m.
bool take_map(u32 at, Map& m) {
    m = Map();
    const u32 cells = nm::ref<u32>(at + 8u);
    if (!cells) return false;
    m.x0 = static_cast<s16>(nm::ref<s16>(at)); m.z0 = static_cast<s16>(nm::ref<s16>(at + 2u));
    m.w = static_cast<s16>(nm::ref<s16>(at + 4u)); m.h = static_cast<s16>(nm::ref<s16>(at + 6u));
    m.front = static_cast<s16>(nm::ref<s16>(at + 12u)); m.own_y = static_cast<s16>(nm::ref<s16>(at + 14u));
    m.ax = static_cast<s16>(nm::ref<s16>(at + 16u)); m.az = static_cast<s16>(nm::ref<s16>(at + 18u));
    m.qx = static_cast<s16>(nm::ref<s16>(at + 20u)); m.qz = static_cast<s16>(nm::ref<s16>(at + 22u));
    m.crowd_z = static_cast<s16>(nm::ref<s16>(at + 24u)); m.crowd_y = static_cast<s16>(nm::ref<s16>(at + 26u));
    if (m.w <= 0 || m.h <= 0) return false;
    m.cells.resize(size_t(m.w) * size_t(m.h));
    for (size_t k = 0; k < m.cells.size(); k++) m.cells[k] = nm::ref<u8>(cells + u32(k));
    m.on = true;
    return true;
}
// Returns the RDRAM address of ring-and-stage map entry a in the arena map table, or 0 if out of bounds.
u32 map_at(int a) { return maps && a >= 0 && u32(a) < maps_n ? maps + 28u * u32(a) : 0u; }
// the ring-and-stage map of venue v's ring world (an arcade arena plays on the base venue)
int map_of_venue(int v) {
    if (arcade_k >= 0 && arcade_k < xarena_n && v == xarena_base) return 10 + arcade_k;
    return v >= 0 && v < 10 ? v : -1;
}

f32 count_z = 1e9f;                          // func_801166B8: a man past this z isn't counted
u32 arrive_block = 0;                        // func_80115000: the arrival spots, the arena's (its first the door at the back of its stage):
                                             //  where arena.c keeps them for that function's edit, which stays the mod's (take)
u32 arrive_at = SPOTS;
s32 ai_area_v = 0;                           // func_800F6154: the area, as the CPU is to see it (ai_think)
f32 h_now[SLOTS];                            // the lift of each man's pose (func_80142B28 / func_80141508: a weapon's height against his)
u32 map_taken = 0;                           // (each map taken: the CPU's way's distances are worked out again on a new one)
u32 dbg[4];                                  // tests: lifts asked, door refused, ai steers, replay lifts
const bool qa = std::getenv("WCW_QA_STATE") != nullptr;

// Returns the walk-map height cell at grid coordinates (i, k), or 255 if out of bounds or unwalkable.
inline int cell_at(int i, int k) { return (i < 0 || k < 0 || i >= ra.w || k >= ra.h) ? 255 : ra.cells[size_t(k) * size_t(ra.w) + size_t(i)]; }
// the ground under a place: the map's heights, between its cells' middles (cells not walkable don't count: a man thrown past an
// edge stands at the edge's height)
f32 ground(f32 x, f32 z) {
    if (!ra.on || z < (f32)ra.z0) return 0.0f;
    f32 fx = (x - (f32)ra.x0) / (f32)GRID - 0.5f, fz = (z - (f32)ra.z0) / (f32)GRID - 0.5f;
    int i = (int)(fx + 1000.0f) - 1000, k = (int)(fz + 1000.0f) - 1000;
    f32 tx = fx - (f32)i, tz = fz - (f32)k, sum = 0.0f, w = 0.0f;
    for (int b = 0; b < 2; b++) for (int a = 0; a < 2; a++) {
        int h = cell_at(i + a, k + b);
        if (h == 255) continue;
        f32 q = (a ? tx : 1.0f - tx) * (b ? tz : 1.0f - tz);
        sum += q * (f32)h; w += q;
    }
    if (w > 0.001f) return 2.0f * sum / w;
    // (off the map: the nearest cell within two)
    int ci = (int)((x - (f32)ra.x0) / (f32)GRID), ck = (int)((z - (f32)ra.z0) / (f32)GRID);
    for (int r = 1; r <= 2; r++) for (int b = -r; b <= r; b++) for (int a = -r; a <= r; a++) {
        int h = cell_at(ci + a, ck + b);
        if (h != 255) return 2.0f * (f32)h;
    }
    return 0.0f;
}
// Returns true when an arena ring-and-stage walk map is loaded and the match is in a ring venue (area < 10).
bool active() { return ra.on && static_cast<s32>(nm::match_area()) < nm::consts::Area::kFirstBackstageArea; }

// ---- the arrival spots and a Royal Rumble's start -------------------------------------------------------------------------------
// The game's table (ovl_e 0x8014638C) from the ROM, as the match overlay brings it in.
s16 rom_spots[SPOTS_N];
bool rom_spots_read = false;
// Reads the stock ovl_e area arrival-spot table (x, z, facing triples) from ROM once on first use.
void read_rom_spots() {
    if (rom_spots_read) return;
    const std::span<const uint8_t> rom = recomp::get_rom();
    const u32 at = OVL_E_ROM + (SPOTS - OVL_E_RAM);
    if (rom.size() < at + 2u * SPOTS_N) { std::fprintf(stderr, "[ringstage] the ROM has no arrival spots at 0x%X\n", at); return; }
    for (u32 i = 0; i < SPOTS_N; i++) rom_spots[i] = (s16)(rom[at + 2u * i] << 8 | rom[at + 2u * i + 1u]);
    rom_spots_read = true;
}
// Where a Royal Rumble's entrants come in (2026-11-15, a playtest: in a Nitro Royal Rumble entrants first appeared behind the
// Nitro stage logo, then phased through it). In a ring venue func_8011D848 puts each at x 0, z = the s16 at 0x801465D0[venue]
// (ovl_e's data; 2600 for venue 7, the venue an arcade arena plays as), facing the ring, and walks him in along x = 0 with no wall
// test. The game draws its stage set behind everything, so on the N64 an entrant behind a piece of the set showed in front of it
// all the same; drawn with depth (the exe's renderer, since 2026-11-09) he is hidden behind it until he walks through it --
// Nitro's 3D stage ends at z 2128 with its logo board standing at z 2214 (x +-84, y 34..202), on his line. So an arcade arena's
// entrants start at its own arrival spot (its map's az: on x 0, 80 in front of the back of its walkable stage -- Nitro's 2050,
// inside the gate), and the game's venues at the game's own. The table is checked for the game's other values first: at
// 0x801465D0 another overlay has code.
constexpr s16 rr_start_rom[10] = { 2450, 2550, 2800, 2250, 2300, 2530, 2350, 2600, 2600, 2170 };
// Patches ovl_e's Royal Rumble entrance Z spawn coordinate for the active venue or arcade arena.
// Pulls the spawn in front of any center-crossing stage prop wall so entrants walk in without clipping.
void rumble_start(int venue, bool arcade) {
    if (venue < 0 || venue >= 10) return;
    const P<s16> rr_start = nm::ptr<s16>(nm::addr::walk_in_ring_area_z);
    for (int v = 0; v < 10; v++) if (v != venue && static_cast<s16>(rr_start[v]) != rr_start_rom[v]) return;
    s16 z = rr_start_rom[venue];
    if (arcade_arenas_no_stage()) {
        float ex = 0.0f, ez = 440.0f;
        (void)arcade_arenas_entrance_start(&ex, &ez);
        z = (s16)ez;
    } else if (arcade && ra.on && ra.ax == 0 && ra.az > 0 && ra.az < z) {
        s16 az = (s16)ra.az;
        // Guard against any center-crossing stage prop wall between front and arrive (e.g. curved HD PPV sets):
        // pull Rumble entrant spawn cleanly in front of the stage wall so entrants never phase through it.
        if (const nlohmann::json* wj = arcade_arenas_walk_in_play(); wj && wj->contains("props") && (*wj)["props"].is_array()) {
            int z_block = 32767;
            for (const auto& lp : (*wj)["props"]) {
                if (!lp.is_array()) continue;
                for (const auto& seg : lp) {
                    if (!seg.is_array() || seg.size() < 4) continue;
                    const int ax_ = seg[0], az_ = seg[1], bx_ = seg[2], bz_ = seg[3];
                    if ((ax_ <= 0 && bx_ >= 0) || (bx_ <= 0 && ax_ >= 0)) {
                        const int z_at = (ax_ != bx_)
                            ? (az_ + (int)std::llround(double(bz_ - az_) * double(0 - ax_) / double(bx_ - ax_)))
                            : std::min(az_, bz_);
                        if (z_at > ra.front && z_at < az) z_block = std::min(z_block, z_at);
                    }
                }
            }
            if (z_block < 32767) {
                az = (s16)std::max(ra.front + 40, z_block - 80);
            }
        }
        z = az;
    }
    rr_start[venue] = z;
}

void reset_steer();

// every ring build: the arena's map, or none (the ring alone)
void take(u32 table, int venue, int arcade) {
    maps = nm::ref<u32>(table); maps_n = nm::ref<u32>(table + 4u);
    xarena_base = nm::ref<s32>(table + 8u); xarena_n = nm::ref<s32>(table + 12u); arrive_block = nm::ref<u32>(table + 16u);
    arcade_k = arcade;
    const int a = map_of_venue(venue);
    const u32 at = map_at(a);
    ra = Map();
    map_taken++;
    if (!arcade_arenas_no_stage() && at && take_map(at, ra)) {
        const u32 own = arena_own_walk_map(at);   // (wwe13scale 2026-11-30: a folder arena's own walk, made from its own pieces)
        if (own && take_map(own, ra)) ra.own_walk = true;
    }
    const nlohmann::json* wj = arcade_arenas_walk_in_play();
    cur_mouth_z = wj ? wj->value("mouth_z", MOUTH_Z) : MOUTH_Z;
    cur_aisle_x = wj ? wj->value("aisle_x", AISLE_X) : AISLE_X;
    cur_door_line = wj ? wj->value("door_line", COUNT_Z) : COUNT_Z;
    count_z = ra.on ? (f32)cur_door_line : 1e9f;
    if (ra.on && arrive_block) {
        read_rom_spots();
        const P<s16> dst = nm::ptr<s16>(arrive_block);
        for (u32 i = 0; i < SPOTS_N; i++) dst[static_cast<s32>(i)] = rom_spots[i];
        dst[0] = static_cast<s16>(ra.ax); dst[1] = static_cast<s16>(ra.az); dst[2] = static_cast<s16>(2048);
    }
    arrive_at = ra.on && arrive_block ? arrive_block : SPOTS;
    for (int i = 0; i < SLOTS; i++) h_now[i] = 0.0f;
    reset_steer();
    rumble_start(arcade_arenas_no_stage() ? venue : xarena_base, arcade_k >= 0 && arcade_k < xarena_n && venue == xarena_base);
    if (qa) std::fprintf(stderr, "[ringstage] taken: venue %d, map %d%s (%dx%d from %d,%d, front %d, arrival %d,%d)\n", venue, a,
                         ra.on ? "" : " none", ra.w, ra.h, ra.x0, ra.z0, ra.front, ra.ax, ra.az);
}

// ---- a man's pose: the lift for this man (func_8012F9CC) ------------------------------------------------------------------------
// Computes the smoothed vertical pose lift for wrestler record man from the walk-map height under him.
// Averages positions for locked grapple pairs so both wrestlers stand at a consistent ramp/stage elevation.
f32 lift(u32 man) {
    if (!active()) return 0.0f;
    const nm::view::WrestlerView w(man);
    const s32 s = static_cast<s16>(w.slot());
    if (s < 0 || s >= SLOTS) return 0.0f;
    if (static_cast<s32>(w.state()) == static_cast<s32>(nm::consts::WrestlerStateId::kWalkIn) && ra.own_y) return 0.0f;   // (a Rumble's entrant coming down the ramp: func_8011D848 gives him its real y itself, where the game has one: RAW's, SmackDown's)
    f32 x = w.x(), z = w.z();
    // two men holding each other stand on one height: their middle's (+0x80 & 1: in a move together, +0x8 the other man)
    if (static_cast<u16>(w.flags_80()) & 1u) {
        const s32 o = w.target_slot();
        if (o >= 0 && o < SLOTS && o != s) {
            const nm::view::WrestlerView ow = wrestler_of(static_cast<u32>(o));
            const f32 oz = ow.z();
            if (abs_f(oz - z) < 300.0f) { z = 0.5f * (z + oz); x = 0.5f * (x + static_cast<f32>(ow.x())); }
        }
    }
    f32 want = ground(x, z), d = want - h_now[s];
    if (d > 60.0f || d < -60.0f) h_now[s] = want;   // (put somewhere else: a new area, a scenario)
    else if (d > RATE) h_now[s] += RATE;
    else if (d < -RATE) h_now[s] -= RATE;
    else h_now[s] = want;
    dbg[0]++;
    return h_now[s];
}

// ---- the frame's camera (func_800E1E60 -> func_800E2344) ------------------------------------------------------------------------
// A play-test review, 2026-11-02, of the fights on the stage: copy the old version's camera angle, a little tighter on the
// wrestler and a little more angled down; a little jerky moving onto the stage. The old stage area's camera is func_800E30D8,
// the area-10 case of its switch (eye = the men's height + 100 + a share of their spread, 400 + a share of it back from the
// nearest man; looking at their middle): the stock game goes there because func_800DAAE4 turns the camera's mode 0x80159074 on
// for any area past 9 (the rig, data/ringstage/scripts/camroute.py; the ring's two men go to func_800E38A4 instead). Here the
// ring's camera runs as ever on its own state, then func_800E30D8, told it's area 10, on a state of its own, and the frame's
// camera is the one blended into the other by how far up the ramp the camera's men are: nothing to jump, wherever they are.
// The ring's special shots (func_800E4B60; the game's func_800E2344 sets 0x80158EA0, or its code past 0x20) are the ring's, whole.
constexpr f32 CAM_BLEND_Z = 500.0f;          // (the blend: over this much of the way, ending
constexpr f32 CAM_BLEND_BACK = 200.0f;       //  this far short of the stage's front: their spread is in that number)
constexpr f32 CAM_BLEND_LOW = 900.0f;        // (and never starting nearer the ring than this)
constexpr f32 CAM_BLEND_STEP = 0.02f;        // (and no faster than this a frame: a man thrown)
f32 cam_deck[18], cam_w;
bool cam_deck_on;
u32 dbg_cam[2];                              // (QA, mode 64: the frame's eye z | looked-at z << 16, their y)
// Experimental Hard Camera (2K broadcast angle): positioned on the +X hard-cam side looking across the ring
// toward -X so the packed audience fills the background, the ramp/stage is on the LEFT (+Z), and JR & King /
// announce tables are on the RIGHT (-Z). Adaptive D-pad rotation in htm_read_slot_controls follows g_hard_cam_live.
f32 g_hard_cam[6]{};
bool g_hard_cam_init = false;
bool g_hard_cam_live = false;
void hard_cam_reset() { g_hard_cam_init = false; g_hard_cam_live = false; }
bool hard_cam_should_run() {
    if (!native::hard_cam_enabled()) return false;
    const s32 mode = static_cast<s32>(nm::front_end_mode());
    if (mode != -2 && mode != -6) return false;
    if (static_cast<u16>(nm::match_frames()) == 0xFFFFu) return false;
    // Entrances, intros, walk-ins, replays, and post-match MUST always use the default camera
    // regardless of the player's Camera Angle option.
    if (static_cast<s32>(nm::match_phase_counter()) != static_cast<s32>(nm::consts::MatchPhase::kLive)) return false;
    if (ent::in_full_arena_frame()) return false;
    if (static_cast<u16>(nm::match_lock_bits()) != 0u) return false;
    if ((static_cast<u32>(nm::scene_word()) & 2u) != 0u) return false;
    if (static_cast<s16>(nm::camera_area()) >= static_cast<s16>(nm::consts::Area::kFirstBackstageArea)) return false;
    if (static_cast<s32>(nm::match_area()) >= nm::consts::Area::kFirstBackstageArea) return false;
    if ((static_cast<u16>(static_cast<s16>(nm::camera_shot())) & 0x3Fu) >= 0x20u ||
        static_cast<s16>(nm::ref<s16>(nm::addr::camera_special_shot_mode)) == 1) {
        return false;
    }
    const u32 slot_limit = static_cast<u32>(nm_slot_count());
    for (u32 s = 0; s < slot_limit && s < 32u; ++s) {
        if (*P<s16>(nm::addr::match_slot_entrants + s * 2u) >= 0) {
            const nm::view::WrestlerView w = wrestler_of(s);
            if (static_cast<s32>(w.state()) == static_cast<s32>(nm::consts::WrestlerStateId::kWalkIn)) {
                return false;
            }
        }
    }
    return true;
}
void hard_cam_step(s32 a) {
    if (!hard_cam_should_run()) {
        g_hard_cam_init = false;
        g_hard_cam_live = false;
        return;
    }
    auto& cam = nm::state::tier1().camera_mode;
    f32* const cam_final = cam.final_cam;
    if ((a & 0xFFFF) != 0) {
        if (g_hard_cam_init) {
            for (s32 k = 0; k < 6; k++) cam_final[k] = g_hard_cam[k];
            nm::ref<f32>(nm::addr::camera_shot_height_offset) = 0.0f;
            g_hard_cam_live = true;
        }
        return;
    }
    // Frame ALL active competing wrestlers across the ring, ringside, ramp, and stage.
    // (Only narrow to Royal Rumble Follow Players when in a Royal Rumble; otherwise keep every active
    // competitor in frame even when one wrestler walks up the ramp while an opponent stays in the ring.)
    const u32 slot_limit = static_cast<u32>(nm_slot_count());
    s32 comp_mask = 0, fallback_mask = 0;
    for (u32 s = 0; s < slot_limit && s < 32u; ++s) {
        if (*P<s16>(nm::addr::match_slot_entrants + s * 2u) >= 0) {
            const nm::view::WrestlerView w = wrestler_of(s);
            if (!(static_cast<u16>(w.match_flags()) & nm::consts::WrestlerFlags::SlotMatchFlags::kEliminated)) {
                fallback_mask |= (1 << s);
                const u8 cf = static_cast<u8>(w.control_flags());
                if ((cf & nm::consts::WrestlerFlags::ControlFlags::kManager) == 0u &&
                    (cf & nm::consts::WrestlerFlags::ControlFlags::kInPlay) != 0u) {
                    comp_mask |= (1 << s);
                }
            }
        }
    }
    s32 slot_mask = (comp_mask != 0) ? comp_mask : fallback_mask;
    if ((slot_mask & 0x3F) == 0) slot_mask |= 0x3F;
    const u32 mf = static_cast<u32>(static_cast<s32>(nm::match_flags()));
    const bool is_rumble = (mf & nm::consts::MatchFlags::kEntrantRotation) != 0u &&
                           (mf & nm::consts::MatchFlags::kSinglesOrTeamHigh) == 0u;
    const s32 active_mask = is_rumble ? native::rrcam_framing_mask(slot_mask)
                                      : native::orig_camera_framing_mask(slot_mask);

    f32 pts[32][3]{};
    f32 min_x = 0.0f, max_x = 0.0f, min_z = 0.0f, max_z = 0.0f, sum_y = 0.0f;
    s32 count = 0;
    for (u32 s = 0; s < slot_limit && s < 32u; ++s) {
        if (*P<s16>(nm::addr::match_slot_entrants + s * 2u) >= 0 && ((active_mask >> s) & 1) != 0) {
            const u32 off = s * 0x14u;
            const f32 px = *P<f32>(nm::addr::slot_place_x + off);
            const f32 py = *P<f32>(nm::addr::slot_place_y + off);
            const f32 pz = *P<f32>(nm::addr::slot_place_z + off);
            pts[count][0] = px;
            pts[count][1] = py;
            pts[count][2] = pz;
            if (count == 0) {
                min_x = max_x = px;
                min_z = max_z = pz;
            } else {
                if (px < min_x) min_x = px;
                if (px > max_x) max_x = px;
                if (pz < min_z) min_z = pz;
                if (pz > max_z) max_z = pz;
            }
            sum_y += py;
            count++;
        }
    }
    f32 mid_x = 0.0f, mid_z = 0.0f, avg_y = 90.0f, span_x = 0.0f, span_z = 0.0f;
    if (count > 0) {
        mid_x = 0.5f * (min_x + max_x);
        mid_z = 0.5f * (min_z + max_z);
        avg_y = sum_y / static_cast<f32>(count);
        span_x = max_x - min_x;
        span_z = max_z - min_z;
    }
    // Gently anchor the ring in frame during tight in-ring action, smoothly releasing to exact midpoint
    // tracking whenever wrestlers move outside/up the ramp or split across ring and ramp/stage.
    const f32 out_dist = std::max(abs_f(mid_x), abs_f(mid_z));
    const f32 out_t = std::clamp((out_dist - 130.0f) / 140.0f, 0.0f, 1.0f);
    const f32 spread_t = std::clamp((std::max(span_z, span_x) - 260.0f) / 240.0f, 0.0f, 1.0f);
    const f32 anchor_t = std::max(out_t, spread_t);
    f32 hc_crowd_t = 0.0f;
    const f32 stage_front = active() ? static_cast<f32>(ra.front) : 1.0e6f;
    if (native::arena_crowd_brawl_active()) {
        const bool stk_cb = arcade_arenas_stock_shell_active();
        const f32 tx_thr = stk_cb ? 515.0f : 575.0f;
        const f32 tz_lo  = stk_cb ? -670.0f : -800.0f;
        const f32 tz_hi  = stk_cb ? 520.0f : 610.0f;
        const f32 tr_hx  = stk_cb ? 185.0f : 250.0f;
        for (u32 s = 0; s < slot_limit && s < 32u; ++s) {
            if (*P<s16>(nm::addr::match_slot_entrants + s * 2u) < 0 || ((active_mask >> s) & 1) == 0) continue;
            const nm::view::WrestlerView wv = wrestler_of(s);
            const f32 px = wv.x(), pz = wv.z(), ax = abs_f(px);
            if (pz >= stage_front) continue; // Stage deck is not crowd brawl; prevents false lift on wide WWE '13 stages.
            if (ax > tx_thr) hc_crowd_t = std::max(hc_crowd_t, std::clamp((ax - tx_thr) / 110.0f, 0.0f, 1.0f));
            if (pz < tz_lo)  hc_crowd_t = std::max(hc_crowd_t, std::clamp((tz_lo - pz) / 110.0f, 0.0f, 1.0f));
            if (pz > tz_hi && ax > tr_hx) hc_crowd_t = std::max(hc_crowd_t, std::clamp((pz - tz_hi) / 100.0f, 0.0f, 1.0f));
        }
    }
    const f32 hc_cs = hc_crowd_t * hc_crowd_t * (3.0f - 2.0f * hc_crowd_t);
    const f32 at_x = mid_x * (0.55f + 0.45f * anchor_t);
    const f32 at_y = avg_y + 28.0f - 18.0f * hc_cs;
    const f32 at_z = mid_z * (0.65f + 0.35f * anchor_t);

    // Smooth stage clearance: stays pure Hard Cam (+X side, controls never flip), gently angles ~19 deg
    // forward (-Z) and lifts slightly on the stage so +X stage wings/pillars on WWE '12/'13 & classic
    // sets stay completely clear of the camera eye.
    const f32 stage_t_raw = active() ? std::clamp((at_z - (stage_front - 420.0f)) / 500.0f, 0.0f, 1.0f) : 0.0f;
    const f32 stage_t = stage_t_raw * stage_t_raw * (3.0f - 2.0f * stage_t_raw);
    const f32 z_tan = 0.34f * stage_t;
    const f32 inv_h = 1.0f / std::sqrt(1.0f + z_tan * z_tan);
    const f32 fwd_hx = -inv_h;
    const f32 fwd_hz =  z_tan * inv_h;
    const f32 right_x = -fwd_hz;
    const f32 right_z =  fwd_hx;

    // Exact per-wrestler 3D frustum distance so ALL active competing wrestlers fit cleanly in frame
    // even when split across the ring and entrance ramp/stage (no 1100u crop ceiling).
    constexpr f32 kTanHalfFovY = 0.2962135f; // tan(33 deg / 2), No Mercy vertical FOV
    const f32 aspect = std::clamp(arcade_view_aspect_native(), 1.30f, 2.00f);
    const f32 tan_hfov = kTanHalfFovY * aspect;
    f32 req_dist = std::max(640.0f, 585.0f + span_z * 0.62f + span_x * 0.65f);
    for (s32 i = 0; i < count; ++i) {
        const f32 dx = pts[i][0] - at_x;
        const f32 dy = (pts[i][1] + 55.0f) - at_y;
        const f32 dz = pts[i][2] - at_z;
        const f32 proj_f = dx * fwd_hx + dz * fwd_hz;
        const f32 proj_r = abs_f(dx * right_x + dz * right_z);
        const f32 dh = (proj_r + 115.0f) / (tan_hfov * 0.86f) - proj_f;
        const f32 dv = (abs_f(dy) + 95.0f) / (kTanHalfFovY * 0.84f) - proj_f;
        if (dh > req_dist) req_dist = dh;
        if (dv > req_dist) req_dist = dv;
    }
    const f32 dist = std::clamp(req_dist, 640.0f, 2800.0f);
    const f32 eye_x = std::max(at_x + dist * inv_h, max_x + 410.0f);
    const f32 base_z_lag = std::clamp(at_z * 0.06f, -45.0f, 45.0f);
    const f32 stage_z_shift = std::min(dist * z_tan * inv_h, 360.0f);
    const f32 eye_z = at_z - base_z_lag * (1.0f - stage_t) - stage_z_shift;
    const f32 bowl_lift = (eye_x > 1350.0f) ? (eye_x - 1350.0f) * 0.35f : 0.0f;
    const f32 w13_sign_clear = arcade_arenas_is_wwe12_or_wwe13() ? 32.0f : 0.0f;
    const f32 stage_lift = (arcade_arenas_is_wwe12_or_wwe13() ? 95.0f : 55.0f) * stage_t;
    const f32 eye_y = std::min(
        at_y + 185.0f + w13_sign_clear + (dist - 640.0f) * 0.32f + bowl_lift + stage_lift + 65.0f * hc_cs,
        at_y + 1180.0f);

    const f32 target[6] = { eye_x, eye_y, eye_z, at_x, at_y, at_z };
    if (!g_hard_cam_init) {
        for (s32 k = 0; k < 6; k++) g_hard_cam[k] = target[k];
        g_hard_cam_init = true;
    } else {
        constexpr f32 kSmooth = 0.16f;
        for (s32 k = 0; k < 6; k++) g_hard_cam[k] += (target[k] - g_hard_cam[k]) * kSmooth;
    }
    for (s32 k = 0; k < 6; k++) cam_final[k] = g_hard_cam[k];
    nm::ref<f32>(nm::addr::camera_shot_height_offset) = 0.0f;
    g_hard_cam_live = true;
}
// Writes a saved 18-float camera state snapshot (current/target eye+at and copy vectors) into native camera state.
void cam_copy_in(const f32* v) {
    auto& cam = nm::state::tier1().camera_mode;
    for (s32 k = 0; k < 12; k++) cam.state[k] = v[k];
    for (s32 k = 0; k < 6; k++) cam.copy[k] = v[12 + k];
}
// Copies the current 18-float match camera state (eye/at vectors and camera copy) into v.
void cam_copy_out(f32* v) {
    const auto& cam = nm::state::tier1().camera_mode;
    for (s32 k = 0; k < 12; k++) v[k] = cam.state[k];
    for (s32 k = 0; k < 6; k++) v[12 + k] = cam.copy[k];
}
// The stage area's camera sits 400 and more back from the men; where the stage starts right behind the crowd's rows (SURVIVOR
// SERIES, KING OF THE RING ..: z 1470, the rows to 1420) that's in among the crowd's boards, the picture all boards (QA
// 2026-11-02 crash_survivor_series). No crowd in the old stage area. Here: as high as it takes to see the men over the rows,
// where its line to them crosses them.
constexpr f32 CAM_AISLE_CLEAR = 180.0f;      // (the aisle's gap between the rows)
constexpr f32 CAM_OVER_MAX = 900.0f;
// Raises the stage camera eye height when its sightline crosses the arena crowd rows outside the aisle gap.
void cam_over_crowd(f32* v) {                // (eye x y z, at x y z)
    f32 cz = (f32)ra.crowd_z, ez = v[2], az = v[5];
    if (cz <= 0.0f || ez >= cz || az <= cz + 10.0f) return;
    f32 t = (cz - ez) / (az - ez), xr = abs_f(v[0] + t * (v[3] - v[0]));
    f32 k = (xr - (CAM_AISLE_CLEAR - 60.0f)) / 60.0f;      // (in the aisle's gap: as it was; coming to the rows: by degrees)
    if (k <= 0.0f) return;
    if (k > 1.0f) k = 1.0f;
    f32 need = v[4] + ((f32)ra.crowd_y + 20.0f - v[4]) * (az - ez) / (az - cz);
    if (need > CAM_OVER_MAX) need = CAM_OVER_MAX;
    if (need > v[1]) v[1] += (need - v[1]) * k;
}
// Runs the ring camera and an isolated area-10 stage camera, smoothly blending between them up the ramp.
// Preserves ring special shots intact and clears crowd rows when framing wrestlers on the stage deck.
void cam_step(s32 a) {
    if (!active()) {
        cam_deck_on = false;
        cam_w = 0.0f;
        native::rom_update_match_camera(a);
        hard_cam_step(a);
        return;
    }
    // (all the way on the stage: its camera mode too, so that the game's special shots are as few as the stage area's --
    //  func_800E2344 takes them from code 0x20 there, from 0x14 in the ring's mode: QA 2026-11-02_114912, the camera thrown
    //  about the deck)
    const s16 mode_was = nm::camera_mode();
    if (cam_w >= 0.999f) nm::camera_mode() = 1;
    native::rom_update_match_camera(a);
    nm::camera_mode() = mode_was;
    if ((a & 0xFFFF) != 0) {
        hard_cam_step(a);
        return;          // (nothing computed: the frame's camera stands)
    }
    auto& cam = nm::state::tier1().camera_mode;
    f32* const cam_final = cam.final_cam;
    f32* const cam_state = cam.state;
    f32 ring_state[18], ring_final[6], deck_final[6];
    for (s32 k = 0; k < 6; k++) ring_final[k] = cam_final[k];
    cam_copy_out(ring_state);
    const bool first = !cam_deck_on;
    if (first) { for (u32 k = 0; k < 18u; k++) cam_deck[k] = ring_state[k]; cam_deck_on = true; }
    cam_copy_in(cam_deck);
    const s16 was = nm::camera_area();
    nm::camera_area() = static_cast<s16>(nm::consts::Area::kFirstBackstageArea);
    native::gce_frame_camera_on_men();
    if (first) {                              // (arrived here: on it, not coming to it)
        for (s32 k = 0; k < 6; k++) cam_state[k] = cam_state[6 + k];
        native::gce_frame_camera_on_men();
    }
    nm::camera_area() = was;
    cam_copy_out(cam_deck);
    for (s32 k = 0; k < 6; k++) deck_final[k] = cam_final[k];
    const f32 deck_z_seen = deck_final[2];
    cam_over_crowd(deck_final);
    // how far up the camera's men are: where the stage camera's own eye is (400 + a share of their spread short of the nearest of
    // the men it frames -- its test of who they are, a tag's partner on the apron not one): the farther from the ring, the more of it
    // Anchor ramp-to-stage camera blend cleanly past cur_mouth_z even on long 2407u WWE '12/'13 ramps
    // so ramp brawling transitions smoothly instead of zooming out aggressively for 1000+ units.
    f32 z0 = std::min((f32)ra.front - CAM_BLEND_BACK - CAM_BLEND_Z, (f32)cur_mouth_z + 340.0f);
    if (z0 < CAM_BLEND_LOW) z0 = CAM_BLEND_LOW;
    f32 t = (deck_z_seen + 400.0f - z0) / CAM_BLEND_Z;
    t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
    t = t * t * (3.0f - 2.0f * t);
    // Native In-Crowd Fighting: also smoothly blend to the unclamped area-10 camera whenever any active wrestler
    // crosses the barricade on +-X, -Z, or +Z corners so the stock ring camera never snaps back to (0,0).
    if (native::arena_crowd_brawl_active()) {
        f32 crowd_t = 0.0f;
        const bool stk_cb = arcade_arenas_stock_shell_active();
        const f32 tx_thr = stk_cb ? 515.0f : 575.0f;
        const f32 tz_lo  = stk_cb ? -670.0f : -800.0f;
        const f32 tz_hi  = stk_cb ? 520.0f : 610.0f;
        const f32 tr_hx  = stk_cb ? 185.0f : 250.0f;
        const f32 stage_front = static_cast<f32>(ra.front);
        const u32 slot_limit = static_cast<u32>(nm_slot_count());
        for (u32 s = 0; s < slot_limit && s < 32u; ++s) {
            if (*P<s16>(nm::addr::match_slot_entrants + s * 2u) < 0) continue;
            const nm::view::WrestlerView wv = wrestler_of(s);
            if (static_cast<u16>(wv.match_flags()) & nm::consts::WrestlerFlags::SlotMatchFlags::kEliminated) continue;
            const u8 wcf = static_cast<u8>(wv.control_flags());
            if ((wcf & nm::consts::WrestlerFlags::ControlFlags::kManager) != 0u ||
                (wcf & nm::consts::WrestlerFlags::ControlFlags::kInPlay) == 0u) continue;
            const f32 px = wv.x(), pz = wv.z(), ax = abs_f(px);
            if (pz >= stage_front) continue; // Stage deck is not crowd brawl; keeps wide WWE '13 stages clean.
            if (ax > tx_thr) crowd_t = std::max(crowd_t, std::clamp((ax - tx_thr) / 110.0f, 0.0f, 1.0f));
            if (pz < tz_lo)  crowd_t = std::max(crowd_t, std::clamp((tz_lo - pz) / 110.0f, 0.0f, 1.0f));
            if (pz > tz_hi && ax > tr_hx) crowd_t = std::max(crowd_t, std::clamp((pz - tz_hi) / 100.0f, 0.0f, 1.0f));
        }
        if (crowd_t > 0.0f) {
            const f32 cs = crowd_t * crowd_t * (3.0f - 2.0f * crowd_t);
            if (cs > t) t = cs;
            // Raise the camera slightly and angle gently downward onto the brawling wrestlers
            // so they remain clearly visible above front-row spectators while staying below arena trusses.
            deck_final[1] += 65.0f * cs;
            const f32 min_eye_y = deck_final[4] + 275.0f;
            if (deck_final[1] < min_eye_y) deck_final[1] += (min_eye_y - deck_final[1]) * cs;
            constexpr f32 max_crowd_eye_y = 545.0f;
            if (deck_final[1] > max_crowd_eye_y) deck_final[1] += (max_crowd_eye_y - deck_final[1]) * cs;
            deck_final[4] -= 22.0f * cs;
        }
    }
    if (first) cam_w = t;
    cam_copy_in(ring_state);
    const f32 d = t - cam_w;
    cam_w = d > CAM_BLEND_STEP ? cam_w + CAM_BLEND_STEP : d < -CAM_BLEND_STEP ? cam_w - CAM_BLEND_STEP : t;
    const bool special_shot = ((static_cast<u16>(static_cast<s16>(nm::camera_shot())) & 0x3Fu) >= 0x20u ||
                               static_cast<s16>(nm::ref<s16>(nm::addr::camera_special_shot_mode)) == 1);
    const f32 w = special_shot ? 0.0f : cam_w;
    for (s32 k = 0; k < 6; k++) cam_final[k] = ring_final[k] + (deck_final[k] - ring_final[k]) * w;
    hard_cam_step(a);
    dbg_cam[0] = (u32)(u16)(s16)cam_final[2] | (u32)(u16)(s16)cam_final[5] << 16;
    dbg_cam[1] = (u32)(u16)(s16)cam_final[1] | (u32)(u16)(s16)cam_final[4] << 16;
}
// (guestref, 2026-11-22: a play-test report, the Guest Referee match's camera was off) The game's frame camera picks its shot by
// the match: for a one-on-one the two-man ring camera on the two competitors (func_800E38A4) and its special shots
// (func_800E4B60). With match flag 0x80000 -- the Guest Referee match, and only it -- it skips all of that (0x800E263C) and keeps
// ONE shot for the whole match: the keep-everyone-in-view shot (func_800E28C0), the referee too: one high, far shot from the same
// side all match, the competitors small in it. So while the frame's camera is worked out, a Guest Referee match the COMPUTER
// referees is shown as the match it is between the competitors -- the camera code sees the match flags without 0x80000 (the
// referee is not one of the men it frames; three and more taking part: the keep-them-in-view shot on the competitors). Nothing
// else sees the flags changed: they are put back as soon as the camera step returns. A match a PLAYER referees keeps the game's
// own camera, which keeps him in view: he has to see himself.
constexpr u32 GR_FLAG = nm::consts::MatchFlags::kBit80000;
// Returns the slot index of the active Guest Referee (present without competitor bit 0x10), or -1 if none.
int referee_slot() {                          // (present, no side of the match: +0xE9 0x10 clear; the Guest Referee match's men are 4 at most)
    for (int s = 0; s < nm::consts::Slots::kStockSlotCount; s++) {
        const nm::view::WrestlerView m = wrestler_of(static_cast<u32>(s));
        const bool present = static_cast<s16>(m.superstar_s()) != -1 &&
                             !(static_cast<u16>(m.match_flags()) & nm::consts::WrestlerFlags::SlotMatchFlags::kEliminated);
        if (present && !(static_cast<u8>(m.control_flags()) & nm::consts::WrestlerFlags::ControlFlags::kInPlay)) return s;
    }
    return -1;
}
// Advances the match camera while temporarily masking the Guest Referee flag when the referee is CPU-controlled.
// Keeps a player-controlled referee framed in view and ticks the World Tour / VPW64 live-match intro afterward.
void camera_step_framed(s32 a) {
    const u32 flags = static_cast<u32>(static_cast<s32>(nm::match_flags()));
    u32 taken = 0;
    if (flags & GR_FLAG) {
        const int r = referee_slot();
        if (r >= 0 && static_cast<s32>(nm::ptr<s32>(nm::addr::match_slot_controllers)[r]) <= 0) {
            nm::match_flags() = static_cast<s32>(flags & ~GR_FLAG);
            taken = GR_FLAG;
        }
    }
    cam_step(a);
    nm::match_flags() = static_cast<s32>(static_cast<u32>(static_cast<s32>(nm::match_flags())) | taken);
    native::hiac_apply_camera();
    wt_intro::step(a);
}

// ---- a man's shadow (func_80014494 -> func_80015540): its height the ground he's lifted by --------------------------------------
u32 dbg_sh_calls, dbg_sh_last;               // (QA, mode bit 32: the shadow's calls and the last height given)
// Adjusts a wrestler's shadow ground elevation to match his current ramp/stage pose lift before placing ground parts.
void shadow(s32 rec, s32 slot, s32 ring_y_bits, s32 y_bits) {
    f32 ring_y = __builtin_bit_cast(f32, ring_y_bits), y = __builtin_bit_cast(f32, y_bits);
    // (func_80015540 takes the ring's height for a floor it finds raised -- the deck: the shadow at 90, under the men. On the ramp
    //  and deck, both his)
    if (active() && slot >= 0 && slot < SLOTS) {
        const nm::view::WrestlerView m = wrestler_of(static_cast<u32>(slot));
        y = (static_cast<s32>(m.state()) == static_cast<s32>(nm::consts::WrestlerStateId::kWalkIn) && ra.own_y) ? static_cast<f32>(m.y()) : h_now[slot];
        if (y > 0.0f) ring_y = y;
    }
    if (native::hiac_is_active()) {
        f32 hy = y;
        if (native::hiac_shadow_override(slot, &hy)) {
            y = hy;
            ring_y = hy;
        }
    }
    dbg_sh_calls++; dbg_sh_last = (u32)(s32)y | (u32)(slot & 15) << 12;
    native::lkd_place_slot_ground_parts(rec, slot, ring_y, y);
}

// ---- the door at the back of the stage (func_80110D7C) --------------------------------------------------------------------------
// A whipped man at a door wall (kind 0x200): no -> he hits it as a wall (the game's own bounce, state 0x15: a door wall has none of
// its own). Going through takes everyone to the next room, so the door at the back of the stage opens only when someone else is
// on the stage too -- a whip from the ring doesn't run a man the whole aisle and out of the arena.
bool door_open_here(u32 man) {
    if (!active()) return true;
    const u32 span = static_cast<u32>(std::clamp<s32>(nm_slot_count(), nm::consts::Slots::kMaxEngineSlotCount, nm::consts::Slots::kMaxWideSlots));
    for (u32 s = 0; s < span; s++) {
        const nm::view::WrestlerView m = wrestler_of(s);
        if (m.addr() == man || static_cast<s16>(m.superstar_s()) == -1) continue;
        if (static_cast<f32>(m.z()) >= (f32)ra.front) return true;
    }
    dbg[1]++;
    return false;
}

// ---- the way back from backstage (rw_800EDCF4, the area change) -----------------------------------------------------------------
// New feature (Ultimate No Mercy): the stages work, 2026-11-20. A man through a door: the next area, both men to state 190. Then:
// from backstage, the door code 0x2000 (the hallway's way out, record 108) is the start venue's stage area, start + 10 -- the old
// stage view, one more door from the ring. Where the ring's world backstage was entered from has its stage one area with it (it
// has a map), the way out is that ring's world: the area asked again (func_800DA2F0); func_80115000 then puts the men at the
// map's arrival spot, by the door at the back of the stage. The ring's world to go back to is the one backstage was entered
// from (ring_from), not the start venue: in the QA's matches 0x8016B340 held 2 whatever the arena, and the way back from RAW IS
// WAR's hallway went to SMACKDOWN's ring (QA stagedoor_* 2026-11-20). The start venue only when backstage was never entered from
// a ring (-1).
s32 ring_from = -1;
u32 dbg_area_back;
// Tracks which ring venue the match entered backstage from and redirects backstage exits back to that ring world.
// Skips the legacy standalone stage area (10-19) whenever the originating ring arena has a unified ring-stage map.
void area_change_after(void) {
    const s32 prev = nm::match_previous_area(), next = nm::match_wanted_area();
    if (prev >= 0 && prev < nm::consts::Area::kFirstBackstageArea && next >= 20) ring_from = prev;
    const s32 back = ring_from >= 0 ? ring_from : static_cast<s32>(nm::match_start_venue()), a = map_of_venue(back);
    const u32 at = map_at(a);
    if (prev >= 20 && next >= nm::consts::Area::kFirstBackstageArea && next < 20 &&
        back >= 0 && back < nm::consts::Area::kFirstBackstageArea && at && static_cast<u32>(nm::ref<u32>(at + 8u))) {
        nm::match_wanted_area() = back;
        native::sh_request_area_change(back);
        dbg_area_back++;
    }
}

// ---- the CPU's way (func_800F03F0, func_800F6154) ------------------------------------------------------------------------------
// The CPU goes straight at his man, and the game has no way round anything (COLLISION.md section 5: a box 300 wide stops him for
// good). With a way straight there on the map he's left to it. Otherwise, once he's done thinking (ai_post), his controller is
// walked along the map's shortest way -- the game's own run and direction bits, so everything else about him is the game's.
bool way_on; f32 way_x, way_z;
constexpr int32_t MAP_INF = 0x3FFFFFFF;
std::vector<int32_t> map_dist;
int map_goal = -1; u32 map_for = 0;        // (the distances worked out last: to that cell, on the map taken that time)

struct SlotSteer {
    int8_t turn_side = 0;      // committed +1/-1 wall-slide chirality
    int8_t lock_oct = -1;      // committed escape octant (0..7)
    uint8_t lock_ticks = 0;    // frames remaining on committed octant
    uint8_t stuck_ticks = 0;   // frames holding D-pad with < 14u net displacement
    f32 anchor_x = 0.0f;
    f32 anchor_z = 0.0f;
};
SlotSteer steer_state[SLOTS];
void reset_steer() {
    for (int i = 0; i < SLOTS; ++i) steer_state[i] = SlotSteer{};
}

// Runs an 8-connected weighted Dijkstra search across walkable map cells to compute center-biased shortest paths to (gi, gk).
// Dynamic sizing removes the old 4096-cell cap on wide WWE '13 stages; wall-adjacent cells incur a small penalty so CPUs walk
// cleanly down the center of stages, ramps, and aisles rather than scraping wall corners or taking horizontal-first ties.
void map_from(int gi, int gk) {
    const int w = ra.w, h = ra.h, n = w * h, goal = gk * w + gi;
    if (w <= 0 || h <= 0 || n <= 0 || n > 65536 || gi < 0 || gi >= w || gk < 0 || gk >= h) return;
    if (map_for == map_taken && map_goal == goal && (int)map_dist.size() == n) return;
    map_for = map_taken; map_goal = goal;
    map_dist.assign(static_cast<size_t>(n), MAP_INF);

    auto cell_penalty = [](int ci, int ck) -> int32_t {
        if (cell_at(ci + 1, ck) == 255 || cell_at(ci - 1, ck) == 255 ||
            cell_at(ci, ck + 1) == 255 || cell_at(ci, ck - 1) == 255) return 6;
        return 0;
    };

    using Node = std::pair<int32_t, int>;
    std::priority_queue<Node, std::vector<Node>, std::greater<Node>> pq;
    map_dist[goal] = 0;
    pq.push({ 0, goal });
    static const int8_t dx[8] = { 0, 1, 1, 1, 0, -1, -1, -1 };
    static const int8_t dz[8] = { -1, -1, 0, 1, 1, 1, 0, -1 };
    static const int32_t step_cost[8] = { 10, 14, 10, 14, 10, 14, 10, 14 };
    while (!pq.empty()) {
        const auto [cur_d, c] = pq.top();
        pq.pop();
        if (cur_d > map_dist[c]) continue;
        const int ck = c / w, ci = c - ck * w;
        for (int j = 0; j < 8; j++) {
            const int i2 = ci + dx[j], k2 = ck + dz[j];
            if (cell_at(i2, k2) == 255) continue;
            // Disallow diagonal corner-cutting across an unwalkable orthogonal cell.
            if (dx[j] != 0 && dz[j] != 0 && (cell_at(ci + dx[j], ck) == 255 || cell_at(ci, ck + dz[j]) == 255)) continue;
            const int e = k2 * w + i2;
            const int32_t nd = cur_d + step_cost[j] + cell_penalty(i2, k2);
            if (nd < map_dist[e]) {
                map_dist[e] = nd;
                pq.push({ nd, e });
            }
        }
    }
}
// Finds the walk-map cell containing (x, z), or the nearest walkable cell within a 3-cell search radius.
bool cell_near(f32 x, f32 z, int* oi, int* ok) {   // (his cell, or the walkable one nearest it within 3: he's kept off the very edge)
    const int ci = (int)((x - (f32)ra.x0) / (f32)GRID), ck = (int)((z - (f32)ra.z0) / (f32)GRID);
    for (int r = 0; r <= 3; r++) for (int b = -r; b <= r; b++) for (int a = -r; a <= r; a++) {
        if (cell_at(ci + a, ck + b) != 255) { *oi = ci + a; *ok = ck + b; return true; }
    }
    return false;
}
// New feature (Ultimate No Mercy): the stages work, 2026-11-20. The map is 40-unit cells and the walls the men meet are traced at
// 20 (gen/arenas_collide.py): by the edges they disagree -- NITRO's map is walkable to x 160 by the aisle and all along z
// 1240..1280 at the stage's front, its walls stand at x 140 and z 1250. A CPU coming down from the stage was walked at a map cell
// behind the front's drop wall and stood there pressing into it (QA stagecpu_monday_nitro 2026-11-20_144931: 6 s at x 173, z
// 1280). So a line he's walked along must clear the walls too (the arena's own look list: every span of its four quadrants'
// lists) by WALL_GAP, as well as the map.
constexpr f32 WALL_GAP = 20.0f;
// Returns the squared 2D XZ distance from point (px, pz) to line segment (ax, az)-(bx, bz).
f32 seg_pt(f32 px, f32 pz, f32 ax, f32 az, f32 bx, f32 bz) {   // (the distance squared, point to segment)
    f32 vx = bx - ax, vz = bz - az, l = vx * vx + vz * vz, t = 0.0f;
    if (l > 0.0f) { t = ((px - ax) * vx + (pz - az) * vz) / l; t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t; }
    f32 qx = ax + t * vx - px, qz = az + t * vz - pz;
    return qx * qx + qz * qz;
}
// Returns true if 2D XZ line segments (ax, az)-(bx, bz) and (cx, cz)-(dx, dz) strictly intersect.
bool seg_meet(f32 ax, f32 az, f32 bx, f32 bz, f32 cx, f32 cz, f32 dx, f32 dz) {   // (do two segments cross?)
    f32 d1 = (bx - ax) * (cz - az) - (bz - az) * (cx - ax), d2 = (bx - ax) * (dz - az) - (bz - az) * (dx - ax);
    f32 d3 = (dx - cx) * (az - cz) - (dz - cz) * (ax - cx), d4 = (dx - cx) * (bz - cz) - (dz - cz) * (bx - cx);
    return ((d1 > 0.0f) != (d2 > 0.0f)) && ((d3 > 0.0f) != (d4 > 0.0f));
}
constexpr int WALL_LOOK = 1;                 // (native_arena_walls.cpp WALL_LOOK: the CPU's look-ahead list, each span once)
// Tests whether the XZ segment from (x0, z0) to (x1, z1) avoids crossing or coming within WALL_GAP of arena collision walls.
// When from_too is false, endpoint proximity is measured from slightly ahead along the segment so standing near a wall corner
// does not reject every outward escape ray.
bool walls_clear(f32 x0, f32 z0, f32 x1, f32 z1, bool from_too) {
    u32 l = arena_walls_in_play(WALL_LOOK);
    if (!l) return true;
    const f32 sx0 = from_too ? x0 : (x0 + 0.15f * (x1 - x0));
    const f32 sz0 = from_too ? z0 : (z0 + 0.15f * (z1 - z0));
    constexpr f32 gap2 = WALL_GAP * WALL_GAP;
    for (u32 s; (s = nm::ref<u32>(l)) != 0u; l += 4u) {
        const nm::view::QuadSpanView span(s);
        u32 r = static_cast<u32>(static_cast<s32>(span.start()));
        const u32 last = static_cast<u32>(static_cast<s32>(span.end()));
        for (int n = 0; r && n < 512; n++) {
            const nm::view::WallRecordView wr(r);
            f32 ax = (f32)static_cast<s16>(wr.corner_x()), az = (f32)static_cast<s16>(wr.at<s16>(4)),
                bx = (f32)static_cast<s16>(wr.at<s16>(6)), bz = (f32)static_cast<s16>(wr.at<s16>(10));
            if ((ax != bx || az != bz) &&
                (seg_meet(x0, z0, x1, z1, ax, az, bx, bz) || (from_too && seg_pt(x0, z0, ax, az, bx, bz) < gap2) ||
                 seg_pt(x1, z1, ax, az, bx, bz) < gap2 || seg_pt(ax, az, sx0, sz0, x1, z1) < gap2 ||
                 seg_pt(bx, bz, sx0, sz0, x1, z1) < gap2)) return false;
            if (r == last) break;
            r = static_cast<u32>(static_cast<s32>(wr.next()));
        }
    }
    return true;
}
// Returns true if every sampled walk-map cell along (x0, z0)-(x1, z1) is walkable and clear of arena walls.
bool clear_line(f32 x0, f32 z0, f32 x1, f32 z1) {   // (the map walkable all the way, and no wall in the way?)
    f32 dx = x1 - x0, dz = z1 - z0, l = abs_f(dx) > abs_f(dz) ? abs_f(dx) : abs_f(dz);
    int n = (int)(l / 20.0f) + 1;
    for (int j = 0; j <= n; j++) {
        f32 t = (f32)j / (f32)n;
        int i = (int)((x0 + t * dx - (f32)ra.x0) / (f32)GRID), k = (int)((z0 + t * dz - (f32)ra.z0) / (f32)GRID);
        if (cell_at(i, k) == 255) return false;
    }
    return walls_clear(x0, z0, x1, z1, true);
}
// (QA mode 1024, the stagestuck work 2026-11-24: why this think left the CPU to the game or walked him -- the trace's "why")
enum { WHY_OFF, WHY_RING, WHY_NEAR, WHY_TO_MOUTH, WHY_CLEAR, WHY_CLEAR_UP, WHY_NOMAP, WHY_NOWAY, WHY_PATH, WHY_EDGE, WHY_EDGE8, WHY_CROWD_PORTAL };
uint8_t ai_why;
bool way_barricade_portal = false;
f32 way_portal_nx = 0.0f, way_portal_nz = 0.0f;
// Plans CPU navigation across the ring, entrance aisle, ramp, stage, and in-crowd walkway.
// Sets ai_area_v so CPUs on or near the stage ignore ring count-out panic and computes the next waypoint when blocked.
void ai_think(u32 self_rec = 0u, u32 tgt_rec = 0u) {
    ai_area_v = nm::match_area();
    way_on = false;
    way_barricade_portal = false;
    ai_why = WHY_OFF;
    if (!active()) return;
    f32 sx = nm::ai_own_x(), sz = nm::ai_own_z(), ox = nm::ai_target_x(), oz = nm::ai_target_z();
    // Native In-Crowd Fighting: route CPU opponents (and run-in wrestlers) cleanly around the crowd concourse
    // and over open corner barricade portals to chase into the crowd, return to ringside/ring, or beat count-out.
    // Managers, valets, guest referees, waiting partners, and same-team tag partners NEVER enter the crowd!
    if (native::arena_crowd_brawl_active()) {
        bool is_non_comp = false;
        bool same_team = false;
        if (self_rec != 0u) {
            const auto sv = nm::view::WrestlerView(self_rec);
            const u8 cf = static_cast<u8>(sv.control_flags());
            const bool is_run_in = (cf & nm::consts::WrestlerFlags::ControlFlags::kRunIn) != 0u ||
                                   (static_cast<u8>(sv.run_in_bits()) & nm::consts::WrestlerFlags::RunInBits::kRunIn) != 0u;
            is_non_comp = (cf & nm::consts::WrestlerFlags::ControlFlags::kManager) != 0u ||
                          (cf & nm::consts::WrestlerFlags::ControlFlags::kBit04) != 0u ||
                          (!is_run_in && (cf & nm::consts::WrestlerFlags::ControlFlags::kInPlay) == 0u);
            if (tgt_rec != 0u) {
                const u32 mf = static_cast<u32>(nm::match_flags());
                if ((mf & (nm::consts::MatchFlags::kTeamLow | nm::consts::MatchFlags::kTeamHigh)) != 0u) {
                    const u8 tcf = static_cast<u8>(nm::view::WrestlerView(tgt_rec).control_flags());
                    same_team = ((cf & nm::consts::WrestlerFlags::ControlFlags::kSideSelect) ==
                                 (tcf & nm::consts::WrestlerFlags::ControlFlags::kSideSelect));
                }
            }
        }
        // Open 11-node crowd concourse graph (shared for both in-crowd chasing and navigating to an exit portal):
        // NE corner -> NE aisle -> East concourse -> SE corner -> South behind-tables -> SW corner -> West concourse -> NW aisle -> NW corner.
        static constexpr f32 kCrowdNodesW13[11][2] = {
            {   650.0f,  710.0f },  // 0: NE corner
            {  1100.0f,  920.0f },  // 1: NE diagonal aisle
            {  1500.0f,  975.0f },  // 2: East concourse north
            {  1500.0f, -940.0f },  // 3: East concourse south
            {   680.0f, -830.0f },  // 4: SE corner
            {     0.0f, -928.0f },  // 5: South behind-tables corridor
            {  -680.0f, -830.0f },  // 6: SW corner
            { -1500.0f, -940.0f },  // 7: West concourse south
            { -1500.0f,  975.0f },  // 8: West concourse north
            { -1100.0f,  920.0f },  // 9: NW diagonal aisle
            {  -650.0f,  710.0f },  // 10: NW corner
        };
        static constexpr f32 kCrowdNodesStock[11][2] = {
            {   595.0f,  595.0f },  // 0: NE corner
            {  1020.0f,  860.0f },  // 1: NE diagonal aisle
            {  1440.0f,  890.0f },  // 2: East concourse north
            {  1440.0f, -820.0f },  // 3: East concourse south
            {   595.0f, -755.0f },  // 4: SE corner
            {     0.0f, -795.0f },  // 5: South behind-tables corridor
            {  -595.0f, -755.0f },  // 6: SW corner
            { -1440.0f, -820.0f },  // 7: West concourse south
            { -1440.0f,  890.0f },  // 8: West concourse north
            { -1020.0f,  860.0f },  // 9: NW diagonal aisle
            {  -595.0f,  595.0f },  // 10: NW corner
        };
        const auto& kCrowdNodes = arcade_arenas_stock_shell_active() ? kCrowdNodesStock : kCrowdNodesW13;
        auto nearest_crowd_node = [&](f32 x, f32 z) -> int {
            int best = 0; f32 bd2 = 1e30f;
            for (int i = 0; i < 11; ++i) {
                const f32 dx = x - kCrowdNodes[i][0], dz = z - kCrowdNodes[i][1];
                const f32 d2 = dx * dx + dz * dz;
                if (d2 < bd2) { bd2 = d2; best = i; }
            }
            return best;
        };
        auto route_crowd_to = [&](f32 gx, f32 gz, bool is_portal, f32 pnx, f32 pnz) {
            if (walls_clear(sx, sz, gx, gz, false)) {
                way_x = gx; way_z = gz; way_on = true;
                way_barricade_portal = is_portal;
                way_portal_nx = pnx; way_portal_nz = pnz;
                ai_why = is_portal ? WHY_CROWD_PORTAL : WHY_PATH;
                return;
            }
            const int is = nearest_crowd_node(sx, sz);
            const int io = nearest_crowd_node(gx, gz);
            int pick = is;
            if (is != io) {
                const int step = (io > is) ? 1 : -1;
                pick = is + step;
                for (int k = is + step; ; k += step) {
                    if (walls_clear(sx, sz, kCrowdNodes[k][0], kCrowdNodes[k][1], false)) pick = k;
                    if (k == io) break;
                }
            }
            way_x = kCrowdNodes[pick][0];
            way_z = kCrowdNodes[pick][1];
            way_on = true;
            way_barricade_portal = false;
            ai_why = WHY_PATH;
        };

        const bool s_crowd = (self_rec != 0u && native::crowd_slot_on_crowd_side(static_cast<s32>(nm::view::WrestlerView(self_rec).slot()))) ||
                             crowd_brawl::is_in_crowd_area(sx, sz);
        const bool o_crowd = (tgt_rec != 0u && native::crowd_slot_on_crowd_side(static_cast<s32>(nm::view::WrestlerView(tgt_rec).slot()))) ||
                             crowd_brawl::is_in_crowd_area(ox, oz);
        const bool count_panic = s_crowd && ((static_cast<s8>(nm::count_out_kind()) != 0 &&
                                 static_cast<s16>(nm::count_out_number()) >= 5) || is_non_comp);
        if (count_panic) {
            ai_area_v = nm::consts::Area::kFirstBackstageArea;
            f32 px = 0.0f, pz = 0.0f, pnx = 0.0f, pnz = 0.0f;
            if (native::arena_find_barricade_portal_toward(sx, sz, 0.0f, 0.0f, true, &px, &pz, &pnx, &pnz)) {
                route_crowd_to(px, pz, true, pnx, pnz);
                return;
            }
        }
        if (s_crowd != o_crowd) {
            if (!s_crowd && o_crowd && (is_non_comp || same_team)) {
                // Valet / manager / ringside partner stays at ringside instead of climbing into the crowd.
                return;
            }
            f32 px = 0.0f, pz = 0.0f, pnx = 0.0f, pnz = 0.0f;
            if (native::arena_find_barricade_portal_toward(sx, sz, ox, oz, s_crowd, &px, &pz, &pnx, &pnz)) {
                if (s_crowd) {
                    // CPU is in the crowd while player is in the ring or at ringside: keep focused on reaching
                    // the open corner portal around crowd-section forcefields and vaulting back to ringside.
                    ai_area_v = nm::consts::Area::kFirstBackstageArea;
                    route_crowd_to(px, pz, true, pnx, pnz);
                    return;
                }
                // CPU is at ringside (or inside ring) chasing player in crowd:
                // If on ringside floor and ring apron sits between CPU and target corner portal, route cleanly around ring first.
                const bool s_on_floor = (self_rec != 0u) && ((nm::view::WrestlerView(self_rec).area_bits() & 4u) != 0u) &&
                                        ((nm::view::WrestlerView(self_rec).area_bits() & 1u) == 0u);
                if (s_on_floor && !walls_clear(sx, sz, px, pz, false)) {
                    const f32 corner_x = (px >= 0.0f) ? 450.0f : -450.0f;
                    const f32 corner_z = (pz >= 0.0f) ? 450.0f : -450.0f;
                    if (abs_f(sx) < 330.0f && (sz * pz < 0.0f)) {
                        way_x = corner_x; way_z = sz;
                    } else if (abs_f(sz) < 330.0f && (sx * px < 0.0f)) {
                        way_x = sx; way_z = corner_z;
                    } else {
                        way_x = corner_x; way_z = corner_z;
                    }
                    way_on = true; way_barricade_portal = false;
                    ai_why = WHY_PATH;
                    return;
                }
                way_x = px; way_z = pz; way_on = true;
                way_barricade_portal = true; way_portal_nx = pnx; way_portal_nz = pnz;
                ai_why = WHY_CROWD_PORTAL;
                return;
            }
        }
        if (s_crowd && o_crowd) {
            // Keep stock AI focused on brawling in the crowd (no random ring-reentry attempts while both are out here).
            ai_area_v = nm::consts::Area::kFirstBackstageArea;
            if (!walls_clear(sx, sz, ox, oz, false)) {
                route_crowd_to(ox, oz, false, 0.0f, 0.0f);
                return;
            }
            ai_why = WHY_NEAR;
            return;
        }
    }
    // his man past the old door line, where the count doesn't run, or him on the stage: as in the stage area, no going back to
    // the ring for the count (func_800F6154)
    if (oz >= (f32)cur_door_line || sz >= (f32)ra.front) ai_area_v = nm::consts::Area::kFirstBackstageArea;
    const bool s_ring = sz < (f32)cur_mouth_z, o_ring = oz < (f32)cur_mouth_z;
    if (s_ring && o_ring) { ai_why = WHY_RING; return; }
    f32 dx = ox - sx, dz = oz - sz;
    if (!s_ring && !o_ring && dx * dx + dz * dz < NEAR_DIST * NEAR_DIST && clear_line(sx, sz, ox, oz)) { ai_why = WHY_NEAR; return; }
    if (s_ring) {                             // by the ring, his man up the aisle: route around the ring apron first if on -Z/side
        if (sz < 340.0f && abs_f(sx) < 420.0f) {
            way_x = (sx >= 0.0f) ? 450.0f : -450.0f;
            way_z = (sz < -340.0f) ? sz : 420.0f;
        } else {
            way_x = 0.0f;
            way_z = abs_f(sx) > cur_aisle_x - 30 ? (f32)(cur_mouth_z - 40) : (f32)(cur_mouth_z + 200);
        }
        way_on = true; ai_why = WHY_TO_MOUTH; return;
    }
    if (!o_ring && clear_line(sx, sz, ox, oz)) {
        // Changed for new features (Ultimate No Mercy): the stages work, 2026-11-20. In the aisle short of the old door line
        // (z 800) with his man up past it, the game's own choice is a ring area's (it walked him back toward the ring), and below
        // the mouth this steering sent him up again: to and fro at z 530 for seconds (QA stagecpu_king_of_the_ring /
        // raw_is_war 2026-11-20: z 526..535 every think, plan 0x21). There: straight at his man, as the line is clear.
        ai_why = WHY_CLEAR;
        if (sz < (f32)cur_door_line && oz >= (f32)cur_door_line) { way_x = ox; way_z = oz; way_on = true; ai_why = WHY_CLEAR_UP; }
        return;
    }
    // on the map, his man elsewhere on it or down by the ring (then the aisle's mouth): shortest 8-way path, farthest visible waypoint
    f32 gx = o_ring ? 0.0f : ox, gz = o_ring ? (f32)cur_mouth_z + 10.0f : oz;
    int gi, gk, si, sk;
    ai_why = WHY_NOMAP;
    const int w = ra.w, n = w * ra.h;
    if (w <= 0 || n <= 0 || n > 65536 || !cell_near(gx, gz, &gi, &gk) || !cell_near(sx, sz, &si, &sk)) return;
    map_from(gi, gk);
    if ((int)map_dist.size() != n) return;
    int32_t d = map_dist[sk * w + si];
    ai_why = WHY_NOWAY;
    if (d >= MAP_INF) return;
    ai_why = WHY_PATH;
    int ci = si, ck = sk;
    int first_ci = si, first_ck = sk;
    f32 bx = sx, bz = sz;
    static const int8_t ax8[8] = { 0, 1, 1, 1, 0, -1, -1, -1 };
    static const int8_t az8[8] = { -1, -1, 0, 1, 1, 1, 0, -1 };
    for (int step = 0; step < 64 && d > 0; step++) {
        int bi = ci, bk = ck;
        int32_t bd = d;
        for (int j = 0; j < 8; j++) {
            const int i2 = ci + ax8[j], k2 = ck + az8[j];
            if (cell_at(i2, k2) == 255) continue;
            if (ax8[j] != 0 && az8[j] != 0 && (cell_at(ci + ax8[j], ck) == 255 || cell_at(ci, ck + az8[j]) == 255)) continue;
            const int32_t dd = map_dist[k2 * w + i2];
            if (dd < bd) { bd = dd; bi = i2; bk = k2; }
        }
        if (bd >= d) break;
        ci = bi; ck = bk; d = bd;
        if (step == 0) { first_ci = ci; first_ck = ck; }
        const f32 nx = (f32)ra.x0 + ((f32)ci + 0.5f) * (f32)GRID;
        const f32 nz = (f32)ra.z0 + ((f32)ck + 0.5f) * (f32)GRID;
        if (clear_line(sx, sz, nx, nz)) {
            bx = nx; bz = nz;
        } else if (bx != sx || bz != sz) {
            break;
        }
    }
    if (bx == sx && bz == sz) {               // (hard by an edge: the next cell's middle)
        bx = (f32)ra.x0 + ((f32)first_ci + 0.5f) * (f32)GRID;
        bz = (f32)ra.z0 + ((f32)first_ck + 0.5f) * (f32)GRID;
        ai_why = WHY_EDGE;
        if (!walls_clear(sx, sz, bx, bz, false)) {
            ai_why = WHY_EDGE8;
            static const f32 ux[8] = { 1.0f, 0.7071f, 0.0f, -0.7071f, -1.0f, -0.7071f, 0.0f, 0.7071f };
            static const f32 uz[8] = { 0.0f, 0.7071f, 1.0f, 0.7071f, 0.0f, -0.7071f, -1.0f, -0.7071f };
            int32_t best = MAP_INF;
            for (int j = 0; j < 8; j++) {
                f32 px = sx + 60.0f * ux[j], pz = sz + 60.0f * uz[j];
                int pi = (int)((px - (f32)ra.x0) / (f32)GRID), pk = (int)((pz - (f32)ra.z0) / (f32)GRID);
                if (cell_at(pi, pk) == 255 || !walls_clear(sx, sz, px, pz, false)) continue;
                const int32_t pd = map_dist[pk * w + pi];
                if (pd < best) { best = pd; bx = px; bz = pz; }
            }
        }
    }
    if (o_ring && d == 0 && abs_f(sx) < (f32)cur_aisle_x + 40.0f && sz < (f32)cur_mouth_z + 180.0f) {
        bx = 0.0f; bz = (f32)cur_mouth_z - 40.0f;
    }
    way_x = bx; way_z = bz;
    way_on = true;
}
s32 qa_plan[2]; uint8_t qa_way[2];           // (QA mode 256: the plan each of the first two CPUs runs, and whether he's walked the map's way)
// (QA mode 1024, the stagestuck work 2026-11-24: each of the first four CPUs' last think -- why, the way he was walked, his man's
//  place as the think saw it, the plan -- for the trace of a man walking in place on the ramp or the stage)
constexpr int QS_N = 4;
uint8_t qs_why[QS_N], qs_way[QS_N]; s16 qs_wx[QS_N], qs_wz[QS_N], qs_ox[QS_N], qs_oz[QS_N]; s32 qs_plan[QS_N];
constexpr f32 STEP_LOOK = 32.0f;             // (how far ahead a step is looked at: a walk is ~7 a step)
constexpr f32 STEP_BODY = 24.0f;             // (clearance around a walking man)
constexpr int8_t oct_x[8] = { 0, 1, 1, 1, 0, -1, -1, -1 }, oct_z[8] = { 1, 1, 0, -1, -1, -1, 0, 1 };
// Maps N64 D-pad directional button bits in b to an 8-way compass octant index (0-7), or -1 if neutral.
int oct_of(u16 b) {                          // (the d-pad's world way: 0x800 +z, 0x400 -z, 0x100 +x, 0x200 -x; -1 none)
    const int x = (b & BTN_XPLUS) ? 1 : (b & BTN_XMINUS) ? -1 : 0, z = (b & 0x800u) ? 1 : (b & 0x400u) ? -1 : 0;
    for (int o = 0; o < 8; o++) if (oct_x[o] == x && oct_z[o] == z && (x || z)) return o;
    return -1;
}
// Converts an 8-way compass octant index o (0-7) back into N64 D-pad directional button bits.
u16 oct_bits(int o) {
    return (u16)((oct_x[o] > 0 ? BTN_XPLUS : oct_x[o] < 0 ? BTN_XMINUS : 0) | (oct_z[o] > 0 ? 0x800u : oct_z[o] < 0 ? 0x400u : 0));
}
// Returns true if stepping in octant o from (x, z) runs head-on into a wall or jams into a 2-wall corner.
// Uses authoritative WallRecord normals (fallback to segment normal if zero) and optionally reports whether every
// blocking wall was a climbable ring apron (kind & 4).
bool step_blocked(f32 x, f32 z, int o, f32 look = STEP_LOOK, f32 body = STEP_BODY, bool* hit_apron_only = nullptr) {
    if (hit_apron_only) *hit_apron_only = false;
    f32 k = (oct_x[o] && oct_z[o]) ? 0.7071f : 1.0f, ux = k * (f32)oct_x[o], uz = k * (f32)oct_z[o];
    f32 ex = x + look * ux, ez = z + look * uz;
    f32 nx0 = 0.0f, nz0 = 0.0f;
    int slides = 0;
    bool blocked = false;
    bool any_non_apron = false;
    const f32 body2 = body * body;
    u32 l = arena_walls_in_play(WALL_LOOK);
    if (!l) return false;
    for (u32 sp; (sp = nm::ref<u32>(l)) != 0u; l += 4u) {
        const nm::view::QuadSpanView span(sp);
        u32 r = static_cast<u32>(static_cast<s32>(span.start()));
        const u32 last = static_cast<u32>(static_cast<s32>(span.end()));
        for (int n = 0; r && n < 512; n++) {
            const nm::view::WallRecordView wr(r);
            f32 ax = (f32)static_cast<s16>(wr.corner_x()), az = (f32)static_cast<s16>(wr.at<s16>(4)),
                bx = (f32)static_cast<s16>(wr.at<s16>(6)), bz = (f32)static_cast<s16>(wr.at<s16>(10));
            f32 dx = bx - ax, dz = bz - az, dd = dx * dx + dz * dz;
            if (dd > 0.0f) {
                f32 nx = wr.normal_x(), nz = wr.normal_z();
                const f32 nlen2 = nx * nx + nz * nz;
                if (nlen2 < 0.01f) {
                    const f32 inv = 1.0f / std::sqrt(dd);
                    nx = dz * inv; nz = -dx * inv;
                } else if (abs_f(nlen2 - 1.0f) > 0.02f) {
                    const f32 inv = 1.0f / std::sqrt(nlen2);
                    nx *= inv; nz *= inv;
                }
                const f32 side = (x - ax) * nx + (z - az) * nz;
                const f32 into = ux * nx + uz * nz;
                if (side > -6.0f && into < -0.08f &&
                    (seg_meet(x, z, ex, ez, ax, az, bx, bz) || seg_pt(ex, ez, ax, az, bx, bz) < body2)) {
                    // When intentionally approaching a corner barricade portal to climb over, don't deflect away from it!
                    if (way_barricade_portal && (static_cast<u16>(wr.flags()) & crowd_brawl::kWallBarricadeVault) != 0u) {
                        if (r == last) break;
                        r = static_cast<u32>(static_cast<s32>(wr.next()));
                        continue;
                    }
                    const bool is_apron = (static_cast<u16>(wr.kind()) & 4u) != 0u;
                    if (into < -0.78f) {
                        blocked = true;
                        if (!is_apron) any_non_apron = true;
                    } else if (slides && (nx0 * nx + nz0 * nz < 0.55f)) {
                        blocked = true;
                        if (!is_apron) any_non_apron = true;
                    } else {
                        if (!slides) { nx0 = nx; nz0 = nz; }
                        if (!is_apron) any_non_apron = true;
                        slides++;
                    }
                }
            }
            if (r == last) break;
            r = static_cast<u32>(static_cast<s32>(wr.next()));
        }
    }
    if (blocked && hit_apron_only) *hit_apron_only = !any_non_apron;
    return blocked;
}
u32 dbg_walk_turned;                         // (QA: the steps a CPU's held way was turned off a wall)
// Picks an unblocked octant near o with per-slot hysteresis so CPUs smoothly round corners instead of oscillating at 30 Hz.
int way_off_walls_slot(s32 slot, f32 x, f32 z, int o, f32 tx, f32 tz, f32 look = STEP_LOOK, f32 body = STEP_BODY) {
    SlotSteer* st = (slot >= 0 && slot < SLOTS) ? &steer_state[slot] : nullptr;
    if (st && st->lock_ticks > 0 && st->lock_oct >= 0 && !step_blocked(x, z, st->lock_oct, look, body)) {
        st->lock_ticks--;
        return st->lock_oct;
    }
    const f32 cross = (f32)oct_z[o] * tx - (f32)oct_x[o] * tz;
    const f32 tlen = std::sqrt(tx * tx + tz * tz);
    int side = (cross > 0.0f) ? 1 : -1;
    if (st && st->turn_side != 0 && abs_f(cross) < 0.18f * tlen) {
        side = st->turn_side;
    }
    for (int pass = 0; pass < 2; ++pass) {
        const f32 l = (pass == 0) ? look : 22.0f;
        const f32 b = (pass == 0) ? body : 15.0f;
        for (int k = 1; k <= 4; k++) for (int j = 0; j < 2; j++) {
            if (k == 4 && j) break;
            const int chosen_side = j ? -side : side;
            const int o2 = (o + chosen_side * k + 8) & 7;
            if (!step_blocked(x, z, o2, l, b)) {
                if (st) {
                    st->turn_side = (int8_t)chosen_side;
                    st->lock_oct = (int8_t)o2;
                    st->lock_ticks = 14;
                }
                return o2;
            }
        }
    }
    return -1;
}
// Computes an outward normal escape octant away from all nearby walls (breaks concave barricade & dual-table corner pockets).
int corner_escape_oct(s32 slot, f32 x, f32 z) {
    u32 l = arena_walls_in_play(WALL_LOOK);
    f32 ex = 0.0f, ez = 0.0f;
    if (l) {
        for (u32 sp; (sp = nm::ref<u32>(l)) != 0u; l += 4u) {
            const nm::view::QuadSpanView span(sp);
            u32 r = static_cast<u32>(static_cast<s32>(span.start()));
            const u32 last = static_cast<u32>(static_cast<s32>(span.end()));
            for (int n = 0; r && n < 512; n++) {
                const nm::view::WallRecordView wr(r);
                f32 ax = (f32)static_cast<s16>(wr.corner_x()), az = (f32)static_cast<s16>(wr.at<s16>(4)),
                    bx = (f32)static_cast<s16>(wr.at<s16>(6)), bz = (f32)static_cast<s16>(wr.at<s16>(10));
                const f32 d2 = seg_pt(x, z, ax, az, bx, bz);
                if (d2 < 75.0f * 75.0f) {
                    f32 nx = wr.normal_x(), nz = wr.normal_z();
                    const f32 nlen2 = nx * nx + nz * nz;
                    if (nlen2 < 0.01f) {
                        const f32 dx = bx - ax, dz = bz - az, dd = dx * dx + dz * dz;
                        if (dd > 0.0f) { const f32 inv = 1.0f / std::sqrt(dd); nx = dz * inv; nz = -dx * inv; }
                    } else {
                        const f32 inv = 1.0f / std::sqrt(nlen2);
                        nx *= inv; nz *= inv;
                    }
                    if ((x - ax) * nx + (z - az) * nz > -12.0f) {
                        const f32 w = 1.0f / (std::sqrt(d2) + 10.0f);
                        ex += nx * w; ez += nz * w;
                    }
                }
                if (r == last) break;
                r = static_cast<u32>(static_cast<s32>(wr.next()));
            }
        }
    }
    int best_o = -1;
    f32 best_dot = -1e9f;
    for (int pass = 0; pass < 2 && best_o < 0; ++pass) {
        const f32 lk = (pass == 0) ? STEP_LOOK : 20.0f;
        const f32 bd = (pass == 0) ? STEP_BODY : 14.0f;
        for (int o = 0; o < 8; ++o) {
            if (step_blocked(x, z, o, lk, bd)) continue;
            const f32 k = (oct_x[o] && oct_z[o]) ? 0.7071f : 1.0f;
            const f32 d = k * ((f32)oct_x[o] * ex + (f32)oct_z[o] * ez);
            if (d > best_dot) { best_dot = d; best_o = o; }
        }
    }
    if (best_o >= 0 && slot >= 0 && slot < SLOTS) {
        SlotSteer& st = steer_state[slot];
        st.turn_side = (st.turn_side != 0) ? (int8_t)(-st.turn_side) : 1;
        st.lock_oct = (int8_t)best_o;
        st.lock_ticks = 18;
    }
    return best_o;
}
// Properly brakes a State 3 (kRunning) CPU using No Mercy's real stop input (buttons_pressed = 0xF00 in Phase 2).
void stop_running(nm::view::WrestlerView man, nm::view::AiRecordView ai) {
    ai.buttons_held() = 0u;
    ai.buttons_pressed() = (static_cast<s32>(man.phase()) == 2) ? 0xF00u : 0u;
}
// Redirects a free-standing CPU's held D-pad direction anywhere off-ring (ringside, ramp, stage, or ring-only arenas)
// if it walks head-on into a wall/corner or stalls in a corner pocket (barricade, dual announce tables, ring steps).
void walk_off_walls(nm::view::WrestlerView man, nm::view::AiRecordView ai) {
    if (static_cast<s32>(nm::match_area()) >= nm::consts::Area::kFirstBackstageArea || !arena_walls_in_play(WALL_LOOK)) return;
    const s32 sl = static_cast<s16>(man.slot());
    if (static_cast<s32>(man.state()) != static_cast<s32>(nm::consts::WrestlerStateId::kIdle) ||
        !(static_cast<u16>(man.area_bits()) & nm::consts::WrestlerFlags::AreaBits::kBit2)) {
        if (sl >= 0 && sl < SLOTS) steer_state[sl].stuck_ticks = 0;
        return;
    }
    const u16 b = ai.buttons_held();
    const int o = oct_of(b);
    if (o < 0) {
        if (sl >= 0 && sl < SLOTS) steer_state[sl].stuck_ticks = 0;
        return;
    }
    const f32 sx = nm::ai_own_x(), sz = nm::ai_own_z();
    const f32 tx = static_cast<f32>(nm::ai_target_x()) - sx;
    const f32 tz = static_cast<f32>(nm::ai_target_z()) - sz;
    const bool at_ringside = !active() || sz < (f32)cur_mouth_z;
    // Don't interfere with active strikes/grapples/guard or close-range ringside combat with clear line of sight.
    if (at_ringside && ((b & 0xC030u) != 0u || (tx * tx + tz * tz < 85.0f * 85.0f))) {
        if (sl >= 0 && sl < SLOTS) steer_state[sl].stuck_ticks = 0;
        return;
    }

    // Active stuck detector: if holding a walk direction for >= 10 frames with < 14u net movement, escape the corner cleanly.
    SlotSteer* st = (sl >= 0 && sl < SLOTS) ? &steer_state[sl] : nullptr;
    if (st) {
        const f32 adx = sx - st->anchor_x, adz = sz - st->anchor_z;
        if (adx * adx + adz * adz >= 14.0f * 14.0f) {
            st->anchor_x = sx; st->anchor_z = sz;
            st->stuck_ticks = 0;
        } else if (++st->stuck_ticks >= 10) {
            const int esc = corner_escape_oct(sl, sx, sz);
            st->stuck_ticks = 0;
            st->anchor_x = sx; st->anchor_z = sz;
            if (esc >= 0) {
                ai.buttons_held() = (u16)((b & (u16)~0x0F00u) | oct_bits(esc));
                dbg_walk_turned++;
                return;
            }
        }
    }

    // Respect an already-committed escape octant so CPUs finish rounding corners cleanly without oscillation.
    if (st && st->lock_ticks > 0 && st->lock_oct >= 0) {
        if (!step_blocked(sx, sz, st->lock_oct)) {
            st->lock_ticks--;
            ai.buttons_held() = (u16)((b & (u16)~0x0F00u) | oct_bits(st->lock_oct));
            dbg_walk_turned++;
            return;
        }
        st->lock_ticks = 0;
    }

    bool apron_only = false;
    if (!step_blocked(sx, sz, o, STEP_LOOK, STEP_BODY, &apron_only)) return;
    // Allow intentional ringside ring re-entry (pressing C-up into the climbable ring apron) unless wedged.
    if (at_ringside && apron_only && (((b | ai.buttons_pressed()) & 8u) != 0u)) return;

    const int o2 = way_off_walls_slot(sl, sx, sz, o, tx, tz);
    ai.buttons_held() = (u16)((b & (u16)~0x0F00u) | (o2 >= 0 ? oct_bits(o2) : 0u));
    dbg_walk_turned++;
}
uint8_t post_tick;
// Applies planned ring-stage steering to the active CPU's held/pressed buttons after the stock AI plan runs.
// Handles exiting the ring into the aisle, straight-line running with real State-3 braking, and hysteresis corner steering.
void ai_after() {
    {   // (QA: what the CPU thought -- state.csv bs_grabs in mode 256)
        const nm::view::WrestlerView cur_man(nm::ai_wrestler_now());
        const nm::view::AiRecordView cur_ai(nm::ai_record_now());
        const s32 sl = static_cast<s16>(cur_man.slot());
        if (sl >= 0 && sl < 2) { qa_plan[sl] = cur_ai.plan(); qa_way[sl] = (uint8_t)way_on; }
        if (sl >= 0 && sl < QS_N) {
            qs_why[sl] = ai_why; qs_way[sl] = (uint8_t)way_on; qs_plan[sl] = cur_ai.plan();
            qs_wx[sl] = (s16)way_x; qs_wz[sl] = (s16)way_z;
            qs_ox[sl] = (s16)static_cast<f32>(nm::ai_target_x()); qs_oz[sl] = (s16)static_cast<f32>(nm::ai_target_z());
        }
    }
    const nm::view::WrestlerView man(nm::ai_wrestler_now());
    const nm::view::AiRecordView ai(nm::ai_record_now());
    const s32 sl = static_cast<s16>(man.slot());
    const s32 st = man.state();
    const u16 where = man.area_bits();
    // Native In-Crowd Fighting: when CPU has a standing front grapple (0x51) in the crowd near an outer
    // corner barricade, periodically (or whenever count-out is ticking) throw the opponent back over the
    // barricade onto ringside via C-Up + D-pad toward the rail!
    if (native::arena_crowd_brawl_active() && st == 0x51 && man.phase() >= 2 && man.phase() <= 4 &&
        (where & 4u) != 0u && (where & 1u) == 0u) {
        const f32 gx = nm::ai_own_x(), gz = nm::ai_own_z();
        const bool in_crowd = native::crowd_slot_on_crowd_side(sl) || crowd_brawl::is_in_crowd_area(gx, gz);
        if (in_crowd) {
            u32 bar_w = 0u; f32 bnx = 0.0f, bnz = 0.0f;
            if (native::arena_find_nearby_vault_barricade(gx, gz, 0.0f, 0.0f, 96.0f, &bar_w, &bnx, &bnz) &&
                (static_cast<u16>(nm::view::WallRecordView(bar_w).flags()) & crowd_brawl::kWallBarricadeOuter) != 0u) {
                const bool urgent_count = (static_cast<s8>(nm::count_out_kind()) != 0 && static_cast<s16>(nm::count_out_number()) >= 4);
                const u32 fnow = static_cast<u32>(static_cast<u16>(nm::match_frames()));
                if (urgent_count || ((fnow + static_cast<u32>(sl) * 17u) % 24u) < 8u) {
                    const f32 ix = -bnx, iz = -bnz;
                    u16 pdir = 0u;
                    if (abs_f(iz) > 0.35f * abs_f(ix)) pdir |= (iz > 0.0f) ? 0x800u : 0x400u;
                    if (abs_f(ix) > 0.35f * abs_f(iz)) pdir |= (ix > 0.0f) ? BTN_XPLUS : BTN_XMINUS;
                    ai.buttons_held() = (u16)(pdir | 8u);
                    ai.buttons_pressed() = 8u;
                    dbg[2]++;
                    return;
                }
            }
        }
    }
    if (!way_on) { walk_off_walls(man, ai); return; }
    if (st != static_cast<s32>(nm::consts::WrestlerStateId::kIdle) && st != 2 &&
        st != static_cast<s32>(nm::consts::WrestlerStateId::kRunning)) return;   // (on his feet and free)
    f32 sx = nm::ai_own_x(), sz = nm::ai_own_z();
    u16 b = 0, pressed = 0;
    if (where & nm::consts::WrestlerFlags::AreaBits::kSideAMask) {
        if (where & 2u) {
            // On the apron: push directly outward away from the ring center + tap C-Up so CPU drops to floor cleanly.
            if (abs_f(sx) >= abs_f(sz)) {
                way_x = (sx >= 0.0f) ? 600.0f : -600.0f;
                way_z = sz;
            } else {
                way_x = sx;
                way_z = (sz >= 0.0f) ? 600.0f : -600.0f;
            }
            b |= 8u;
            if (!(++post_tick & 5u)) pressed = 8u;
        } else if (way_barricade_portal) {
            // Inside the ring chasing a crowd opponent: exit straight through the nearest ring ropes toward the barricade portal!
            if (abs_f(way_x) >= abs_f(way_z)) {
                way_x = (way_x >= 0.0f) ? 400.0f : -400.0f;
                way_z = std::clamp(way_z, -160.0f, 160.0f);
                if (abs_f(sx) > 185.0f) { b |= 8u; if (!(++post_tick & 5u)) pressed = 8u; }
            } else {
                way_x = std::clamp(way_x, -160.0f, 160.0f);
                way_z = (way_z >= 0.0f) ? 400.0f : -400.0f;
                if (abs_f(sz) > 185.0f) { b |= 8u; if (!(++post_tick & 5u)) pressed = 8u; }
            }
        } else {
            // Inside the ring chasing a ramp/stage opponent: exit out the +Z ropes toward the entrance aisle.
            way_x = sx; way_z = 400.0f;
            if (sz > 185.0f) { b |= 8u; if (!(++post_tick & 7u)) pressed = 8u; }
        }
    } else if (!(where & nm::consts::WrestlerFlags::AreaBits::kBit2)) return;
    f32 dx = way_x - sx, dz = way_z - sz, ax = abs_f(dx), az = abs_f(dz);
    const f32 dist = std::sqrt(dx * dx + dz * dz);
    const bool on_floor = (where & nm::consts::WrestlerFlags::AreaBits::kBit2) != 0u;
    const bool returning_from_stage = (sz >= (f32)ra.front && static_cast<f32>(nm::ai_target_z()) < (f32)cur_mouth_z);

    if (az > 0.41f * ax) b |= dz > 0.0f ? 0x800u : 0x400u;   // (up: z up; down: z down -- the game's 0x8014D258 table)
    if (ax > 0.41f * az) b |= dx > 0.0f ? BTN_XPLUS : BTN_XMINUS;

    if (on_floor) {
        // Native In-Crowd Fighting: once at a barricade portal, face into the rail and inject C-Up + D-pad toward wall.
        if (way_barricade_portal && dist < 50.0f &&
            (st == static_cast<s32>(nm::consts::WrestlerStateId::kIdle) || st == static_cast<s32>(nm::consts::WrestlerStateId::kRunning))) {
            const f32 ix = -way_portal_nx, iz = -way_portal_nz;
            u16 pdir = 0u;
            if (abs_f(iz) > 0.35f * abs_f(ix)) pdir |= (iz > 0.0f) ? 0x800u : 0x400u;
            if (abs_f(ix) > 0.35f * abs_f(iz)) pdir |= (ix > 0.0f) ? BTN_XPLUS : BTN_XMINUS;
            ai.buttons_held() = (u16)(pdir | 8u);
            ai.buttons_pressed() = (!(++post_tick & 1u)) ? 8u : 0u;
            dbg[2]++;
            return;
        }
        // Active State 3 (kRunning) monitor: brake with 0xF00 in Phase 2 whenever diverging from waypoint, approaching turn, or blocked.
        if (st == static_cast<s32>(nm::consts::WrestlerStateId::kRunning)) {
            const nm::Vec3f run_dir = native::math_vector_from_angle_native(man.facing(), 1.0f);
            const f32 dot = (dist > 1.0f) ? ((run_dir.x * dx + run_dir.z * dz) / dist) : 0.0f;
            const int run_oct = oct_of((u16)((abs_f(run_dir.z) > 0.41f * abs_f(run_dir.x) ? (run_dir.z > 0.0f ? 0x800u : 0x400u) : 0u) |
                                             (abs_f(run_dir.x) > 0.41f * abs_f(run_dir.z) ? (run_dir.x > 0.0f ? BTN_XPLUS : BTN_XMINUS) : 0u)));
            const bool run_blocked = (run_oct >= 0) && step_blocked(sx, sz, run_oct, 44.0f, STEP_BODY);
            const bool overshoot_x0 = returning_from_stage && abs_f(run_dir.x) > abs_f(run_dir.z) &&
                                      (abs_f(sx) < 180.0f || sx * (sx + run_dir.x * 260.0f) <= 0.0f);
            if (dot < 0.85f || dist < 260.0f || run_blocked || overshoot_x0) {
                stop_running(man, ai);
                dbg[2]++;
                return;
            }
            // Keep running cleanly along the straight stretch.
            ai.buttons_held() = b;
            ai.buttons_pressed() = 0u;
            dbg[2]++;
            return;
        }

        // Only launch a new straight run from kIdle when clearly aligned, unobstructed ahead, and not risking horizontal overshoot on stage.
        if (st == static_cast<s32>(nm::consts::WrestlerStateId::kIdle) && dist > 340.0f) {
            const bool aligned_z = (az > 340.0f && ax < 0.10f * az);
            const bool aligned_x = (ax > 340.0f && az < 0.10f * ax);
            // When returning to the ring from the stage, walk horizontally to the ramp top and only sprint straight down the ramp (-Z).
            const bool allow_run = aligned_z || (aligned_x && !returning_from_stage);
            if (allow_run) {
                const int ro = oct_of(b);
                const f32 inv_d = 1.0f / dist;
                if (ro >= 0 && !step_blocked(sx, sz, ro, 44.0f, STEP_BODY) &&
                    walls_clear(sx, sz, sx + dx * inv_d * 300.0f, sz + dz * inv_d * 300.0f, false)) {
                    b |= 4u;
                }
            }
        }

        // Active stuck detector for stage/aisle steering as well.
        SlotSteer* sst = (sl >= 0 && sl < SLOTS) ? &steer_state[sl] : nullptr;
        if (sst && st == static_cast<s32>(nm::consts::WrestlerStateId::kIdle)) {
            const f32 adx = sx - sst->anchor_x, adz = sz - sst->anchor_z;
            if (adx * adx + adz * adz >= 14.0f * 14.0f) {
                sst->anchor_x = sx; sst->anchor_z = sz;
                sst->stuck_ticks = 0;
            } else if (++sst->stuck_ticks >= 10) {
                const int esc = corner_escape_oct(sl, sx, sz);
                sst->stuck_ticks = 0;
                sst->anchor_x = sx; sst->anchor_z = sz;
                if (esc >= 0) {
                    b = (u16)((b & (u16)~0x0F04u) | oct_bits(esc));
                    ai.buttons_held() = b; ai.buttons_pressed() = 0u;
                    dbg_walk_turned++;
                    dbg[2]++;
                    return;
                }
            }
        }

        // Hysteresis wall deflection along the planned waypoint line.
        const int o = oct_of(b);
        if (sst && sst->lock_ticks > 0 && sst->lock_oct >= 0) {
            if (!step_blocked(sx, sz, sst->lock_oct)) {
                if (o < 0 || step_blocked(sx, sz, o, STEP_LOOK + 8.0f, STEP_BODY + 6.0f)) {
                    sst->lock_ticks--;
                    b = (u16)((b & (u16)~0x0F04u) | oct_bits(sst->lock_oct));
                    dbg_walk_turned++;
                } else {
                    sst->lock_ticks = 0;
                }
            } else {
                sst->lock_ticks = 0;
            }
        } else if (o >= 0 && step_blocked(sx, sz, o)) {
            int o2 = ((f32)oct_x[o] * dz - (f32)oct_z[o] * dx) > 0.0f ? (o + 7) & 7 : (o + 1) & 7;
            if (step_blocked(sx, sz, o2)) o2 = way_off_walls_slot(sl, sx, sz, o, dx, dz);
            else if (sst) { sst->lock_oct = (int8_t)o2; sst->lock_ticks = 10; }
            b = (u16)((b & (u16)~0x0F04u) | (o2 >= 0 ? oct_bits(o2) : 0u));
            dbg_walk_turned++;
        }
    }
    ai.buttons_held() = b; ai.buttons_pressed() = pressed;
    dbg[2]++;
}

// ---- QA (the mod's logic.c qa_ringstage asks: recomp_arcade_ringstage_qa) -------------------------------------------------------
// state.csv's bs_tries the area, bs_grabs the two lifts, bs_step door refused | CPU steers << 16. mode 2: every 15 s of match the
// first two men are put in the aisle by the barricade, on the ground, the first facing the ring and the second facing him -- a
// place the player's own walk gets to, so that the scenario's scripted A and C-down are a real whip up the aisle.
void qa_put(u32 s, f32 x, f32 z, u32 facing) {
    const nm::view::WrestlerView m = wrestler_of(s);
    m.x() = x; m.y() = 0.0f; m.z() = z;
    m.body_x() = x; m.body_y() = 0.0f; m.body_z() = z;
    for (u32 b = 0x12Cu; b < 0x160u; b += nm::consts::RecordSize::kVec3f) {
        const nm::view::Vec3fView pt(m.addr() + b);
        pt.x() = x; pt.y() = 0.0f; pt.z() = z;
    }
    m.facing() = static_cast<s32>(facing);
    m.area_bits() = nm::consts::WrestlerFlags::AreaBits::kBit2;
}
// (QA modes 256 and 512, the stages work 2026-11-20: a walkable place on the map near (x, z): there, or the middle of the nearest
//  walkable cell)
void qa_spot(f32 x, f32 z, f32* ox, f32* oz) {
    int i, k;
    *ox = x; *oz = z;
    if (!ra.on || !cell_near(x, z, &i, &k)) return;
    const int ci = (int)((x - (f32)ra.x0) / (f32)GRID), ck = (int)((z - (f32)ra.z0) / (f32)GRID);
    if (ci == i && ck == k) return;
    *ox = (f32)ra.x0 + ((f32)i + 0.5f) * (f32)GRID; *oz = (f32)ra.z0 + ((f32)k + 0.5f) * (f32)GRID;
}
// (the back of the stage across its middle, x = 0: the far edge of the map's walkable cells there -- where a stage's doorway
//  stands; mode 512's whip goes there whatever the walls' data says)
f32 qa_back_mid() {
    if (!ra.on) return 2000.0f;
    int i = (int)((0.0f - (f32)ra.x0) / (f32)GRID), k = ra.h - 1;
    while (k > 0 && cell_at(i, k) == 255) k--;
    return (f32)ra.z0 + (f32)(k + 1) * (f32)GRID;
}
// Returns true if wrestler slot s is currently in a free standing, walking, or running state (1, 2, or 3).
bool qa_free(u32 s) {
    const s32 st = wrestler_of(s).state();
    return st == static_cast<s32>(nm::consts::WrestlerStateId::kIdle) || st == 2 ||
           st == static_cast<s32>(nm::consts::WrestlerStateId::kRunning);
}
// QA mode 1024 (the stagestuck work, 2026-11-24) -- walking in place on the ramp and the stage, measured on the match's clock (a
// tick: match_frames moves, 30 a second), for the first four men. A man is on the ramp or the stage past the aisle's mouth; he
// walks in place in a tick when he is on his feet and free to walk (state 1 or 2) with a direction held (the buttons
// read_slot_controls gives his man this step: 0x8017DD58 + 0x38 a slot, the d-pad 0x0F00) for more than QS_W ticks running and is
// less than QS_D from where he was QS_W ticks before. state.csv lj_a .. lj_r: lj_a the CPUs' ticks on the ramp / stage, lj_b of
// them walking in place, lj_c / lj_d the same for every man, lj_e the longest stretch in place | its slot << 16, lj_f stretches of
// 30 ticks or more, lj_g ticks seen, lj_h his walk's speed (units a tick x 10), lj_i .. lj_l each slot's ticks in place, lj_m ..
// lj_p each slot's on the ramp / stage, lj_q the CPUs' ticks in place with a direction held in states 1 .. 3, lj_r now: the
// d-pads (4 bits a slot) | in place << 16 | on the ramp << 20. And to the game's log, a man in place 15 ticks running and every 90
// more: "stagestuck:" his place, state, buttons, the CPU's last think (ai: why, the way, his man), the walls he was last pushed off.
constexpr int QS_W = 10;
constexpr f32 QS_D = 12.0f;
constexpr u32 QS_HELD = nm::addr::control_history_held;
f32 qs_px[QS_N][16], qs_pz[QS_N][16];
uint8_t qs_run[QS_N], qs_runl[QS_N]; u16 qs_in_run[QS_N]; uint8_t qs_head; u16 qs_mf = 0xFFFFu;
u32 qs_on[QS_N], qs_in[QS_N], qs_cpu_on, qs_cpu_in, qs_cpu_loose, qs_long, qs_eps, qs_ticks, qs_walk_n, qs_walk_d10;
int qs_put_at = -1;
// Appends a formatted diagnostic summary of an arena collision wall record pointer r to log string o.
void qs_wall(std::string& o, const char* k, u32 r) {
    char b[96];
    o += k;
    if (r < nm::consts::Memory::kRdramBase || r >= nm::consts::Memory::kRdramWatchEnd) { o += "-"; if (r) { std::snprintf(b, sizeof b, "%d", (s32)(r & 0x7FFFFFFFu)); o += b; } return; }
    const nm::view::WallRecordView wr(r);
    std::snprintf(b, sizeof b, "%d(%d,%d..%d,%d fl %u)", static_cast<s16>(static_cast<u16>(wr.wall_number())),
                  static_cast<s16>(wr.corner_x()), static_cast<s16>(wr.at<s16>(4)), static_cast<s16>(wr.at<s16>(6)),
                  static_cast<s16>(wr.at<s16>(10)), static_cast<u16>(wr.kind()));
    o += b;
}
// Logs a detailed diagnostic line to stderr when a wrestler has been walking in place on the ramp or stage.
void qs_trace(int s, nm::view::WrestlerView m, bool cpu, u16 held, s32 st) {
    char b[256];
    std::string o;
    std::snprintf(b, sizeof b, "stagestuck: s%d%s mf %u in place %u at %d,%d h %d st %d/%d place %u held %u face %d tgt %d", s, cpu ? " cpu" : " pad",
                  qs_mf, qs_in_run[s], (s32)static_cast<f32>(m.x()), (s32)static_cast<f32>(m.z()), (s32)h_now[s], st,
                  static_cast<s32>(m.phase()), static_cast<u16>(m.area_bits()), held, static_cast<s32>(m.facing()),
                  static_cast<s32>(m.target_slot()));
    o += b;
    if (cpu) {
        std::snprintf(b, sizeof b, " why %u way %u %d,%d opp %d,%d plan %d", qs_why[s], qs_way[s], qs_wx[s], qs_wz[s], qs_ox[s], qs_oz[s], qs_plan[s]);
        o += b;
    }
    qs_wall(o, " wall ", static_cast<P<void>>(m.nearest_wall()).a); qs_wall(o, " wall2 ", static_cast<P<void>>(m.second_wall()).a);
    std::snprintf(b, sizeof b, " list %d", static_cast<s32>(m.zone_override()));
    o += b;
    std::fprintf(stderr, "[ringstage] %s\n", o.c_str());
}
// Computes a fast Newton-Raphson square root of non-negative float r for QA walk-speed tracking.
f32 qs_sqrt(f32 r) {
    if (r <= 0.0f) return 0.0f;
    f32 g = r > 1.0f ? r * 0.5f : 1.0f;
    for (int k = 0; k < 10; k++) g = 0.5f * (g + r / g);
    return g;
}
// Samples per-tick ramp/stage stuck metrics for the first four slots and writes 18 QA telemetry words to RDRAM.
void qs_measure(u32 lj, u16 mf) {
    if (mf != qs_mf && mf != 0xFFFFu) {
        qs_mf = mf; qs_ticks++; qs_head = (uint8_t)((qs_head + 1u) & 15u);
        int n = slots_n(); if (n > QS_N) n = QS_N;
        for (int s = 0; s < n; s++) {
            const nm::view::WrestlerView m = wrestler_of(static_cast<u32>(s));
            const f32 x = m.x(), z = m.z();
            qs_px[s][qs_head] = x; qs_pz[s][qs_head] = z;
            const bool on = static_cast<s16>(m.superstar_s()) != -1 && z >= (f32)cur_mouth_z && z < 1e6f;
            const bool cpu = (static_cast<u8>(m.control_flags()) & nm::consts::WrestlerFlags::ControlFlags::kBit08) != 0;
            const s32 st = m.state();
            const u16 held = nm::view::ControlHistoryView(nm::addr::control_histories + 0x38u * (u32)s).held();
            const bool walk = on && (st == static_cast<s32>(nm::consts::WrestlerStateId::kIdle) || st == 2) && (held & 0x0F00u),
                       loose = on && st >= static_cast<s32>(nm::consts::WrestlerStateId::kIdle) && st <= static_cast<s32>(nm::consts::WrestlerStateId::kRunning) && (held & 0x0F00u);
            if (on) { qs_on[s]++; if (cpu) qs_cpu_on++; }
            const u32 old = (qs_head + 16u - QS_W) & 15u, prev = (qs_head + 15u) & 15u;
            const f32 ddx = x - qs_px[s][old], ddz = z - qs_pz[s][old];
            const bool still = ddx * ddx + ddz * ddz < QS_D * QS_D;
            qs_runl[s] = loose ? (uint8_t)(qs_runl[s] < 255 ? qs_runl[s] + 1 : 255) : 0;
            if (cpu && qs_runl[s] > QS_W && still) qs_cpu_loose++;
            if (!walk) { qs_run[s] = 0; qs_in_run[s] = 0; continue; }
            if (qs_run[s] < 255) qs_run[s]++;
            if (qs_run[s] >= 2) {
                const f32 px = x - qs_px[s][prev], pz = z - qs_pz[s][prev], d2 = px * px + pz * pz;
                if (d2 < 400.0f) { qs_walk_n++; qs_walk_d10 += (u32)(10.0f * qs_sqrt(d2)); }
            }
            if (qs_run[s] <= QS_W || !still) { qs_in_run[s] = 0; continue; }
            qs_in[s]++; if (cpu) qs_cpu_in++;
            qs_in_run[s]++;
            if (qs_in_run[s] == 30) qs_eps++;
            if (qs_in_run[s] > (qs_long & 0xFFFFu)) qs_long = (u32)qs_in_run[s] | (u32)s << 16;
            if (qs_in_run[s] == 15 || (qs_in_run[s] > 15 && (qs_in_run[s] - 15) % 90 == 0)) qs_trace(s, m, cpu, held, st);
        }
    }
    u32 now = 0;
    for (int s = 0; s < QS_N && s < slots_n(); s++) {
        const nm::view::WrestlerView m = wrestler_of(static_cast<u32>(s));
        now |= (u32)((static_cast<u16>(nm::view::ControlHistoryView(nm::addr::control_histories + 0x38u * (u32)s).held()) >> 8) & 15u) << (4 * s);
        if (qs_in_run[s]) now |= 1u << (16 + s);
        if (static_cast<f32>(m.z()) >= (f32)cur_mouth_z) now |= 1u << (20 + s);
    }
    const u32 w[18] = { qs_cpu_on, qs_cpu_in, qs_on[0] + qs_on[1] + qs_on[2] + qs_on[3], qs_in[0] + qs_in[1] + qs_in[2] + qs_in[3],
                        qs_long, qs_eps, qs_ticks, qs_walk_n ? qs_walk_d10 / qs_walk_n : 0u,
                        qs_in[0], qs_in[1], qs_in[2], qs_in[3], qs_on[0], qs_on[1], qs_on[2], qs_on[3], qs_cpu_loose, now };
    for (u32 k = 0; k < 18u; k++) nm::ref<u32>(lj + 4u * k) = w[k];
}
u32 qa_door_in, qa_door_back, qa_door_ok, qa_door_wait, qa_door_bad;
s32 qa_door_from = -1;                        // (the ring's area the hallway was entered from: the way back must come to it)
s32 qa_area_was = -1;
int qa_roam_at = -1;
// Populates QA telemetry words for ring-stage tests and runs scripted position resets for enabled QA test modes.
void qa_words(u32 q, int mode) {
    nm::ref<u32>(q) = static_cast<u32>(static_cast<s32>(nm::match_area()));
    nm::ref<u32>(q + 4u) = (u32)(s32)h_now[0] | (u32)(s32)h_now[1] << 16;
    nm::ref<u32>(q + 8u) = dbg[1] | dbg[2] << 16;
    if (mode & 32) nm::ref<u32>(q + 8u) = (dbg_sh_calls & 0xFFFFu) | dbg_sh_last << 16;
    if (mode & 64) {                          // (the camera: see dbg_cam)
        nm::ref<u32>(q + 4u) = dbg_cam[0];
        nm::ref<u32>(q + 0x10u) = dbg_cam[1];
    }
    const u16 mf = nm::match_frames();
    const s32 area = nm::match_area();
    // (survivor, 2026-11-27: mode 4096 -- the second man is slot 2, not slot 1: in a tag match slot 1 is slot 0's partner, and the
    //  whip into the doorway needs a man of the other side; QA survivor_door)
    const u32 two = (mode & 4096) ? 2u : 1u;
    // mode 512, the door at the back of the stage and the way back. state.csv rr_put_out: the times the hallway (20) was reached
    // from the ring's world | the times the ring's world was back from backstage << 8; rr_kept_out: of those, the times both men
    // stood on the walkable map, up on the stage, in the ring's world they left, 90 frames after | the times backstage led to a
    // stage area (10-19: the old stage view) << 8
    if (mode & 512) {
        if (qa_area_was >= 0 && qa_area_was < nm::consts::Area::kFirstBackstageArea && area == 20) { qa_door_in++; qa_door_from = qa_area_was; }
        if (qa_area_was >= 20 && area < nm::consts::Area::kFirstBackstageArea) { qa_door_back++; qa_door_wait = 90; }
        if (qa_area_was >= 20 && area >= nm::consts::Area::kFirstBackstageArea && area < 20) qa_door_bad++;
        qa_area_was = area;
        if (qa_door_wait && mf != 0xFFFFu && --qa_door_wait == 0 && area < nm::consts::Area::kFirstBackstageArea && ra.on) {
            bool ok = true;
            for (u32 s = 0; s < 2; s++) {
                const u32 sl = s ? two : 0u;
                const nm::view::WrestlerView w = wrestler_of(sl);
                const f32 x = w.x(), z = w.z();
                const int i = (int)((x - (f32)ra.x0) / (f32)GRID), k = (int)((z - (f32)ra.z0) / (f32)GRID);
                if (cell_at(i, k) == 255 || z < (f32)ra.front - 150.0f || area != qa_door_from) ok = false;
            }
            qa_door_ok += (u32)ok;
        }
        nm::ref<u32>(q + 0x10u) = (qa_door_in & 0xFFu) | (qa_door_back & 0xFFu) << 8 | (qa_door_ok & 0xFFu) << 16 | (qa_door_bad & 0xFFu) << 24;
    }
    if (mode & 256)                           // (bs_grabs: slot 0's CPU plan | slot 1's << 8 | each walked the map's way: << 16, << 17)
        nm::ref<u32>(q + 4u) = ((u32)qa_plan[0] & 0xFFu) | ((u32)qa_plan[1] & 0xFFu) << 8 | (u32)qa_way[0] << 16 | (u32)qa_way[1] << 17;
    if ((mode & 1024) && ra.on && area < nm::consts::Area::kFirstBackstageArea) qs_measure(q + 0x24u, mf);   // (state.csv lj_a ..: QA_STATE + 0x244)
    if (mf == 0xFFFFu) return;
    // mode 2048 (the stagestuck work, 2026-11-24): a fight carried up onto the stage -- once a minute of match, when the first two
    // are both free and both back by the ring, they are put on the stage 100 apart, facing; then left to fight
    if ((mode & 2048) && ra.on && area < nm::consts::Area::kFirstBackstageArea) {
        const int period = (int)(mf / 1800u), t = (int)(mf % 1800u);
        if (t >= 150 && period != qs_put_at && qa_free(0) && qa_free(1) && static_cast<f32>(wrestler_of(0).z()) < (f32)cur_mouth_z &&
            static_cast<f32>(wrestler_of(1).z()) < (f32)cur_mouth_z) {
            f32 a[2], b[2];
            qa_spot(-50.0f, (f32)ra.front + 120.0f, &a[0], &a[1]);
            qa_spot(50.0f, (f32)ra.front + 120.0f, &b[0], &b[1]);
            qa_put(0, a[0], a[1], 1024u);
            qa_put(1, b[0], b[1], 3072u);
            qs_put_at = period;
        }
    }
    // mode 256: CPU against CPU walked up and down the ramp -- every 25 s of match (once both are free to walk) the two are put
    // apart, by turns: by the ring and on the stage, the other way round, at the aisle's end and at the back of the stage, the
    // other way round
    if ((mode & 256) && ra.on && area < nm::consts::Area::kFirstBackstageArea) {
        const int period = (int)(mf / 1500u), t = (int)(mf % 1500u);
        if (t >= 300 && t < 900 && period != qa_roam_at && qa_free(0) && qa_free(1)) {
            f32 ring[2], deck[2], aisle[2], back[2];
            qa_spot(0.0f, 420.0f, &ring[0], &ring[1]);
            qa_spot(0.0f, (f32)ra.front + 120.0f, &deck[0], &deck[1]);
            qa_spot(0.0f, 680.0f, &aisle[0], &aisle[1]);
            qa_spot(0.0f, qa_back_mid() - 120.0f, &back[0], &back[1]);
            const f32* p[4][2] = { { ring, deck }, { deck, ring }, { aisle, back }, { back, aisle } };
            const int k = period & 3;
            qa_put(0, p[k][0][0], p[k][0][1], 0u);
            qa_put(1, p[k][1][0], p[k][1][1], 2048u);
            qa_roam_at = period;
        }
        return;
    }
    if (!(mode & 2) || mf % 900u != 300u) return;
    if ((mode & 512) && area == 20) {         // (the hallway: before its far wall, the way back -- the game's record 108, z -960, x +-180)
        qa_put(0, 0.0f, -710.0f, 0u);
        qa_put(two, 0.0f, -665.0f, 2048u);
        return;
    }
    if (area >= nm::consts::Area::kFirstBackstageArea) return;
    f32 zs[2] = { 690.0f, 645.0f }, x_at = 0.0f;
    const u32 fs[2] = { 2048u, 0u };
    if ((mode & 128) && ra.on) { zs[0] = (f32)ra.qz - 250.0f; zs[1] = (f32)ra.qz - 295.0f; x_at = (f32)ra.qx; }   // (a whip at a wall of the models': a whip sends the man past the whipper)
    if ((mode & 512) && ra.on) { const f32 b = qa_back_mid(); zs[0] = b - 250.0f; zs[1] = b - 295.0f; x_at = 0.0f; }   // (the back of the stage across its middle)
    for (u32 s = 0; s < 2; s++) qa_put(s ? two : 0u, x_at, zs[s], fs[s]);
}

// ---- what the mod asks (RECOMP_IMPORTs) -----------------------------------------------------------------------------------------
// recomp_arcade_ringstage_take(maps, venue, arcade): mod/src/arena.c arena_take, at every ring build -- the one handoff while the
// arena chosen and its data are arena.c's (PLAN_step11 11e moves them into the exe): `maps` points at { the maps' table (XrsArena
// [n], gen/arenas_walls.py write_ringstage), n, the base venue an arcade arena plays on, the arcade arenas' count, where arena.c
// keeps the arena's arrival spots (s16 [84]: func_80115000's edit reads them, and stays the mod's while the mod hooks that
// function) }; venue the ring's venue (30: the ring alone); arcade the arcade arena in play (-1 none). Returns where the arrival
// spots are: the arena's (made here: the game's table, its first entry the arena's spot) or the game's 0x8014638C with no map.
void take_export(uint8_t* rdram, recomp_context* ctx) {
    if (!lift_rdram) lift_rdram = rdram;
    const s32 venue = _arg<1, s32>(rdram, ctx);
    const s32 arcade = _arg<2, s32>(rdram, ctx);
    arcade_arenas_take_in_play(venue, arcade);     // (wwe13crowd step 10 S4: the folder arena / stock shell in play, taken at the build)
    wt_intro::reset();                // arm fresh World Tour / VPW64 match-start intro on every ring build
    hard_cam_reset();                 // snap cleanly when the new arena / match begins
    take(_arg<0, u32>(rdram, ctx), venue, arcade);
    _return<u32>(ctx, arrive_at);
}
// recomp_arcade_ringstage_ai(), recomp_arcade_ringstage_ai_post(): func_800F03F0's edit (the mod's while the mod hooks that
// function) -- his way, once his own and his man's places are taken; his controller walked along it, once his plan has run
void ai_export(uint8_t* rdram, recomp_context* ctx) { (void)ctx; if (!lift_rdram) lift_rdram = rdram; ai_think(); }
// Mod export (recomp_arcade_ringstage_ai_post): applies ring-stage steering after the stock CPU AI step finishes.
void ai_post_export(uint8_t* rdram, recomp_context* ctx) { (void)ctx; if (!lift_rdram) lift_rdram = rdram; ai_after(); }
// recomp_arcade_ringstage_ground_at(x, z): the floor's height at a place by the arena's map (0: no map) -- the Lumberjack match's
// intro camera and its walk-out (mod/src/lumberjack.c), QA's placements (logic.c)
void ground_at_export(uint8_t* rdram, recomp_context* ctx) {
    if (!lift_rdram) lift_rdram = rdram;
    const f32 x = _arg<0, float>(rdram, ctx), z = _arg_float_f14(rdram, ctx);
    _return<float>(ctx, active() ? ground(x, z) : 0.0f);
}
// recomp_arcade_ringstage_front(): the front of the arena's stage (QA: how far up the walker goes)
void front_export(uint8_t* rdram, recomp_context* ctx) { (void)rdram; _return<s32>(ctx, ra.on ? ra.front : 2305); }
// recomp_arcade_ringstage_qa(q, mode): QA's state words (mod/src/logic.c qa_ringstage)
void qa_export(uint8_t* rdram, recomp_context* ctx) {
    if (!lift_rdram) lift_rdram = rdram;
    qa_words(_arg<0, u32>(rdram, ctx), _arg<1, s32>(rdram, ctx));
}

}  // namespace

// ---- what our copies of the game's functions call (native_ringstage_copies.inc) -------------------------------------------------
// Returns the smoothed vertical pose lift for wrestler record man (called by native_ringstage_copies.inc).
f32 pose_lift(u32 man) { return lift(man) + native::hiac_pose_lift(man); }
// Adds the arena walk-map ground height to an instant-replay position sample's Y coordinate (func_8013140C).
void replay_lift(f32 pos[3]) {                // func_8013140C: the recorded place (x, y, z), the same lift
    if (!active()) return;
    pos[1] += ground(pos[0], pos[2]);
    dbg[3]++;
}
// Returns true if the wrestler record at byte offset at is short of the stage count-out line (func_801166B8).
bool counted(s32 at) { return static_cast<f32>(nm::view::WrestlerView(nm::addr::wrestler_records + static_cast<u32>(at)).z()) < count_z; }   // func_801166B8: the man at `at` (slot x 0x358) short of the line
// Forwards shadow ground placement from lifted ring-stage code with ramp/stage elevation applied.
void shadow_call(s32 rec, s32 slot, s32 ring_y, s32 y) { shadow(rec, slot, ring_y, y); }
// Forwards the per-frame match camera update through Guest Referee framing and ring-to-stage blending.
void camera_step(s32 a) { camera_step_framed(a); }
// True when the current live match frame is actively rendered from the 90-degree-rotated Hard Camera (2K) angle.
bool hard_cam_is_live() { return g_hard_cam_live; }
// Returns true if ring-stage mapping is active and slot is a valid wrestler slot index.
bool on_map(s32 slot) { return active() && slot >= 0 && slot < SLOTS; }
// Returns the cached smoothed vertical pose lift for wrestler slot.
f32 lift_of_slot(s32 slot) { return h_now[slot]; }
// Returns the cached smoothed vertical pose lift for wrestler record man, or 0 if out of range.
f32 lift_of(u32 man) { const s32 s = static_cast<s16>(nm::view::WrestlerView(man).slot()); return s >= 0 && s < SLOTS ? h_now[s] : 0.0f; }
// Returns true if the backstage door at the rear of the stage is allowed to open for wrestler record man.
bool door_open(u32 man) { return door_open_here(man); }
// Returns the effective match area ID exposed to CPU AI logic (area 10 when fighting on the stage).
s32 ai_area() { return ai_area_v; }
// ([wwe13crowd step 11] native_entrance.cpp: the entrances' close shots in the arena) the arena's stage, where it has one: its
// arrival line's x and its front's z; and the ground under a place
bool entrance_stage(f32* x, f32* front) {
    if (!ra.on || ra.front <= 0) return false;
    *x = (f32)ra.ax; *front = (f32)ra.front;
    return true;
}
bool entrance_stage_bounds(f32* x, f32* front, f32* arrive_z) {
    if (!ra.on || ra.front <= 0) return false;
    *x = (f32)ra.ax; *front = (f32)ra.front;
    if (arrive_z) *arrive_z = (f32)ra.az;
    return true;
}
bool aisle_bounds(f32* out_mouth_z, f32* out_aisle_x) {
    if (out_mouth_z) *out_mouth_z = (f32)cur_mouth_z;
    if (out_aisle_x) *out_aisle_x = (f32)cur_aisle_x;
    return ra.on;
}
// Returns true and writes the contiguous same-elevation walkable [min_x, max_x] span centered on ra.ax at world Z.
// Stops at walk-map drop-offs (barricades, ringside floor beside a raised stage/ramp) so dynamic show-opening pyro
// stays strictly on the real stage deck & ramp and never fires into crowd seating.
bool walkable_x_span(f32 z, f32* out_min_x, f32* out_max_x) {
    if (!ra.on || ra.w <= 0 || ra.h <= 0) return false;
    const int k = std::clamp(static_cast<int>(std::floor((z - static_cast<f32>(ra.z0)) / static_cast<f32>(GRID))), 0, ra.h - 1);
    const int ci = std::clamp(static_cast<int>(std::floor((static_cast<f32>(ra.ax) - static_cast<f32>(ra.x0)) / static_cast<f32>(GRID))), 0, ra.w - 1);
    const int ch = cell_at(ci, k);
    if (ch == 255) return false;
    auto ok = [&](int i) {
        const int h = cell_at(i, k);
        return h != 255 && std::abs(h - ch) <= 12; // within 24 world units of center deck height
    };
    int first = ci, last = ci;
    while (first > 0 && ok(first - 1)) first--;
    while (last + 1 < ra.w && ok(last + 1)) last++;
    *out_min_x = static_cast<f32>(ra.x0) + (static_cast<f32>(first) + 0.5f) * static_cast<f32>(GRID);
    *out_max_x = static_cast<f32>(ra.x0) + (static_cast<f32>(last) + 0.5f) * static_cast<f32>(GRID);
    return *out_max_x > *out_min_x;
}
// Samples the active arena walk-map ground elevation at world coordinates (x, z).
f32 ground_here(f32 x, f32 z) { return ground(x, z); }
// Samples a folder arena's custom walk-map floor height under wrestler slot, writing out_y if on the map.
bool own_walk_floor(s32 slot, f32* out_y) {
    if (!active() || !ra.own_walk || slot < 0 || slot >= SLOTS) return false;
    const nm::view::WrestlerView m = wrestler_of(static_cast<u32>(slot));
    const f32 z = m.z();
    if (z < (f32)ra.z0) return false;
    *out_y = ground(m.x(), z);
    return true;
}
// Returns the RDRAM address of the active arrival-spot table (arena override block or stock ovl_e table).
u32 arrive_addr() { return arrive_at; }
// Entry point for lifted CPU code to run ring-stage path planning before the stock AI decision step.
void ai_think_step(u32 self_rec = 0u, u32 tgt_rec = 0u) { ai_think(self_rec, tgt_rec); }
// Entry point for lifted CPU code to apply ring-stage button steering after the stock AI decision step.
void ai_after_step() { ai_after(); }

}  // namespace rs

u32 native_gameplay_cpu_pre_fn();
u32 native_gameplay_cpu_post_fn();

namespace native {
void bones_anim_drive_host(u32 arg0, s32 arg1, u32 arg2,
                           f32 pos_xyz[3], u32 yaw, P<void> arg4, u8 arg5, s32 arg6, s32 arg7);
}

#include "native_ringstage_copies.inc"
#include "native_ringstage_arrive.inc"
#include "native_ringstage_cpu.inc"

namespace native {

// rw_800EDCF4 (the six-man engine's area change, which the game's func_800EDCF4 is a tail call to): its converted original, then
// the way back from backstage put right (rs area_change_after)
s32 ringstage_area_change(P<void> wrestler, s32 partner) {
    const s32 r = native::orig_start_area_change_any_count(wrestler, partner);
    rs::area_change_after();
    return r;
}

// func_8011E128 (floor_height_under_wrestler): called by state 163 (Royal Rumble entrants and Run-Ins) and match_frame to place
// a wrestler on the ramp. Stock ovl_e raycasts against the static stock venue's ramp table (0x8014675C); for a folder arena with
// its own walk map (e.g. Raw '98 WWE '13), sample its walk map ground height directly instead of clipping into the ramp.
f32 ringstage_floor_height(s32 slot) {
    f32 y = 0.0f;
    if (rs::own_walk_floor(slot, &y)) return y;
    return native::orig_floor_height_under_wrestler(slot);
}

// Native override for area arrival (func_80115000): places wrestlers at arena arrival spots then runs Royal Rumble setup.
void ringstage_match_arrive(void) {
    ringstage_match_arrive_body();
    native::logic_rr_match_setup();
}

// Native override for the CPU AI step (func_800F03F0): brackets ring-stage CPU logic with pre/post gameplay AI hooks.
void ringstage_cpu_step(s32 arg0) {
    native::logic_cpu_pre(arg0);
    ringstage_cpu_step_body(arg0);
    native::logic_cpu_post();
}

// True while the match camera is actively presenting the Hard Camera (2K) angle so human D-pad inputs rotate 90 deg CW.
bool hard_cam_active_now() {
    return rs::hard_cam_is_live();
}

}  // namespace native

// Direct C++ query returning the active arena walk-map floor height at (x, z), or 0 when no map is active.
float native_ringstage_ground_at(float x, float z) {
    return rs::active() ? rs::ground(x, z) : 0.0f;
}

// Direct C++ query returning the Z coordinate of the active stage front edge (defaults to 2305 without a map).
int native_ringstage_front() {
    return rs::ra.on ? rs::ra.front : 2305;
}

// Direct C++ entry point to bind the active folder arena, reset the match intro, load the walk map, and return arrival spots.
u32 native_ringstage_take(u32 maps, s32 venue, s32 arcade) {
    arcade_arenas_take_in_play(venue, arcade);
    wt_intro::reset();
    rs::hard_cam_reset();
    rs::take(maps, venue, arcade);
    return rs::arrive_at;
}

// Direct C++ entry point to populate ring-stage QA telemetry words and run scripted QA test placements.
void native_ringstage_qa_direct(u32 q, s32 mode) {
    rs::qa_words(q, mode);
}

// Registers all ring-stage base exports (map handoff, ground height, stage front, QA, and CPU AI hooks) with the overlay runtime.
void native_ringstage_register_exports() {
    recomp::overlays::register_base_export("recomp_arcade_ringstage_take", rs::take_export);
    recomp::overlays::register_base_export("recomp_arcade_ringstage_ground_at", rs::ground_at_export);
    recomp::overlays::register_base_export("recomp_arcade_ringstage_front", rs::front_export);
    recomp::overlays::register_base_export("recomp_arcade_ringstage_qa", rs::qa_export);
    recomp::overlays::register_base_export("recomp_arcade_ringstage_ai", rs::ai_export);
    recomp::overlays::register_base_export("recomp_arcade_ringstage_ai_post", rs::ai_post_export);
}
