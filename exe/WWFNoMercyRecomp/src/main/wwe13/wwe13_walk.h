// wwe13_walk -- a folder arena's own walk, made from its own pieces when the game makes the arena (wwe13scale, 2026-11-30).
//
// The same making as No Mercy's own arenas get from their models at build time (mod gen/arenas_collide.py: the walkable
// ground, the edges traced into walls; the ringstage part of gen/arenas_walls.py: the door at the stage's back, the raised
// ground as floor strips, the arrival, the QA crash target), here natively from the triangles of a WWE '13 stage at the
// men's true scale: the aisle's parts (its ramp, rails, stage and set) and the crowd. Its result goes into the arena's own
// arena.json ("walk") and is played by native/native_arena_walls.cpp (the walls and floors, spliced into the arena's own copies
// of the barricade) and mod src/arena_ringstage.c (the map: the man's lift, the CPU's way round, the arrival).
// tools/wwe13/walk_twin.py checks it against the Python it ports, on the same triangles.
#pragma once
#include <array>
#include <string>
#include <vector>
#include "json/json.hpp"

namespace wwe13_walk {

// Current walk schema version written into arena.json ("walk": {"version": kWalkVersion, ...}).
// v5: stage entrance/Rumble arrival ("arrive") is always centered on the walkable X=0 stage deck
//     in front of any screen/prop, independent of side-wing backstage exit doors.
constexpr int kWalkVersion = 5;

// Upgrades an existing v1..v4 arena.json "walk" object in-place to kWalkVersion (v5).
// Returns true if the walk object was modified and should be persisted back to arena.json.
bool upgrade_walk_to_current(nlohmann::json& walk);

using Tri = std::array<std::array<double, 3>, 3>;   // (No Mercy's world: x, y up, z toward the stage)

// The walk's numbers (the defaults are arenas_collide's; an arena's recipe may give its own).
struct Params {
    int mouth_z = 530;     // the barricade's face across the aisle: where the walk starts (arenas_collide MOUTH_Z)
    int aisle_x = 140;     // the aisle's half width at the mouth (AISLE_X)
    int door_line = 800;   // the aisle walkable between the barricades up to here, whatever stands by it (DOOR_LINE)
    int door_id = 0;       // the stage area's door record (arenas_walls DOOR_ID of the based-on arena); 0 none
    int x_max = 0;         // optional |x| clip for flat-floor stages (0: full X0..X1 = +-2400)
};

// set: the aisle's parts; crowd: the crowd's; screen_walls: optional low-Y vertical movie screen triangles.
// out: the walk (see wwe13_walk.cpp). False (with why) when no walk comes out.
bool make(const std::vector<Tri>& set, const std::vector<Tri>& crowd, const Params& p, nlohmann::json& out, std::string& why,
          const std::vector<Tri>* screen_walls = nullptr);

}  // namespace wwe13_walk
