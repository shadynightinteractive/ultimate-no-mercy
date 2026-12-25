#pragma once
// Shared geometry layout for Native In-Crowd Fighting in WWE '13 curved-barricade arenas.
// Used identically by:
//   - native_arena_walls.cpp (4-corner vaultable barricade, solid lower-bowl half-wall,
//     intact crowd-section forcefields around the 4 natural corner openings & outer concourse, floor quad)
//   - wwe13_stands.cpp (keeps front row intact right behind straight barricades; only clears stray seats inside corner aisles)
//   - arcade_view.cpp (crowd recoil / parting when wrestlers are Irish-whipped into crowd sections)
//
// Coordinates are in NM Gameplay space (nm_gx, nm_gz), where render_x == -nm_gx and render_z == +nm_gz.
// Because the arena layout is symmetric in X (uses |x|), |nm_gx| == |render_x|.

#include <cmath>
#include <cstdint>

bool arcade_arenas_stock_shell_active();

namespace crowd_brawl {

// WallRecord::flags() bits reserved exclusively for in-crowd fighting (verified unused in stock NM).
static constexpr uint16_t kWallCrowdPeople    = 0x2000u;  // Crowd-section forcefield: stop before impact + stumble + fans recoil
static constexpr uint16_t kWallBarricadeVault = 0x4000u;  // 4 rounded barricade corners ONLY: C-Up vault & strong-whip/topple-over
static constexpr uint16_t kWallBarricadeOuter = 0x8000u;  // Crowd-side outer face of the barricade (vault back to ringside)

// Measured WWE '13 lower-bowl concrete half-wall (RAW '98 draw[12] inner face sits at |x| = 1579.5).
// Placed 24.5u inside the mesh face (matching wrestler body radius) so shoulders/limbs never clip into
// the concrete half-wall and crash solidly (flags & 1) when Irish-whipped into it.
static constexpr int kHalfWallX   = 1555;   // Solid East/West lower-bowl concrete half-wall (flags & 1!)
static constexpr int kOuterNorthZ = 1225;   // North (+Z) concourse turn meeting East/West solid half-wall
static constexpr int kOuterSouthZ = -1135;  // South (-Z) concourse turn meeting East/West solid half-wall
static constexpr int kSouthRow1Z  = -975;   // South (-Z) front-row crowd forcefield (Row 1 chairs intact at z=-989..-993)
static constexpr int kConcourseInX = 1396;  // Back edge of East/West floor seating (Row 7 ends at |x|=1393.8 -> 159u concourse!)
static constexpr int kRampFlankX  = 265;    // Ramp side seal separating +Z crowd from entrance ramp (|x| <= 200)

// Barricade wall thickness (NM units) for generating the paired crowd-side outer barricade face.
static constexpr int kBarricadeThickSide  = 34;  // +-X sides, corners, and -Z back (actual mesh ~28.4u -> 64u center-to-center)
static constexpr int kBarricadeThickNorth = 68;  // +Z stage-side barricade (actual mesh ~66.7u)

// Seat-carving predicate ONLY for non-Halftime-Heat generic stands.w13d floor quads whose dense grid
// might place a stray spectator inside the natural corner openings or outer concourse.
// NEVER carves Row 1 behind the straight +-X, +Z, or -Z barricades (front row stays right up against the barricade!).
inline bool in_walkway(float nm_x, float nm_z) {
    const float ax = std::fabs(nm_x);
    // 1. East & West outer concourse alleys between back of side seating (Row 7 at |x|=1394) and solid half-wall (|x|=1555)
    if (ax >= 1400.0f && ax <= 1595.0f && nm_z >= -1120.0f && nm_z <= 1210.0f) return true;
    // 2. NE & NW natural diagonal corner openings & inter-section aisles (between side block and +Z ramp-flank block)
    if (ax >= 540.0f && ax <= 1485.0f && nm_z >= 560.0f && nm_z <= 1220.0f) {
        // Linear interpolation of the open diagonal corridor between East Side top edge and +Z block bottom edge
        const float z_lo = (ax <= 745.0f)  ? (500.0f + (ax - 540.0f) * (695.0f - 500.0f) / 205.0f)
                         : (ax <= 1045.0f) ? (695.0f + (ax - 745.0f) * (840.0f - 695.0f) / 300.0f)
                         : (ax <= 1355.0f) ? (840.0f + (ax - 1045.0f) * (900.0f - 840.0f) / 310.0f)
                                           : (900.0f - (ax - 1355.0f) * (900.0f - 655.0f) / 130.0f);
        const float z_hi = (ax <= 695.0f)  ? (740.0f + (ax - 540.0f) * (840.0f - 740.0f) / 155.0f)
                         : (ax <= 1195.0f) ? (840.0f + (ax - 695.0f) * (1040.0f - 840.0f) / 500.0f)
                                           : (1040.0f + (ax - 1195.0f) * (1220.0f - 1040.0f) / 290.0f);
        if (nm_z > z_lo && nm_z < z_hi) return true;
    }
    // 3. SE & SW natural corner openings & wide inter-section aisles (between side block and -Z outer block)
    if (ax >= 540.0f && ax <= 1485.0f && nm_z >= -1110.0f && nm_z <= -510.0f) {
        const float z_hi = (ax <= 745.0f)  ? (-505.0f - (ax - 540.0f) * (695.0f - 505.0f) / 205.0f)
                         : (ax <= 1045.0f) ? (-695.0f - (ax - 745.0f) * (842.0f - 695.0f) / 300.0f)
                         : (ax <= 1355.0f) ? (-842.0f + (ax - 1045.0f) * (842.0f - 820.0f) / 310.0f)
                                           : (-820.0f + (ax - 1355.0f) * (820.0f - 740.0f) / 130.0f);
        const float z_lo = (ax <= 1200.0f) ? -970.0f
                                           : (-970.0f - (ax - 1200.0f) * (1080.0f - 970.0f) / 285.0f);
        if (nm_z > z_lo && nm_z < z_hi) return true;
    }
    // 4. Narrow south corridor strictly behind the announce-table outer barricade (z in [-968, -892])
    if (ax <= 560.0f && nm_z >= -968.0f && nm_z <= -892.0f) return true;
    return false;
}

// Fast test: is a floor wrestler at NM gameplay (x, z) outside the ringside barricade in the crowd area?
// Supports both WWE '13 curved-barricade arenas AND classic No Mercy arenas when 3D crowd is active (QA-19).
inline bool is_in_crowd_area(float nm_gx, float nm_gz) {
    const float ax = std::fabs(nm_gx);
    if (arcade_arenas_stock_shell_active()) {
        if (nm_gz >= 525.0f && ax <= 185.0f) return false;  // Stock entrance ramp / stage
        if (ax >= 546.0f) return true;
        if (nm_gz <= -706.0f) return true;
        if (nm_gz >= 546.0f && ax > 185.0f) return true;
        // Outside 45-degree beveled corners (+-455..+-530)
        if (ax >= 460.0f && nm_gz >= 460.0f && (ax + nm_gz) >= 995.0f) return true;
        if (ax >= 460.0f && nm_gz <= -620.0f && (ax - nm_gz) >= 1155.0f) return true;
        return false;
    }
    if (nm_gz >= 620.0f && ax <= 255.0f) return false;  // Entrance ramp / stage
    if (ax >= 642.0f) return true;
    if (nm_gz <= -868.0f) return true;
    if (nm_gz >= 655.0f && ax > 255.0f) return true;
    // Outside curved corners (approx circle radius ~630 near corners)
    if (ax >= 520.0f && nm_gz <= -625.0f) return true;
    if (ax >= 520.0f && nm_gz >= 595.0f) return true;
    return false;
}

// Guaranteed-open corner fighting pocket landing center for each of the 4 corners (NE/NW/SE/SW).
// Used when toppling or vaulting a wrestler over a corner barricade so they always land cleanly
// inside the open corner aisle and never clip into Row 1 front-row seats/spectators.
inline void corner_landing_target(float nm_gx, float nm_gz, float& out_x, float& out_z) {
    const float sx = (nm_gx >= 0.0f) ? 1.0f : -1.0f;
    if (arcade_arenas_stock_shell_active()) {
        if (nm_gz >= 0.0f) {
            out_x = sx * 595.0f;
            out_z = 595.0f;
        } else {
            out_x = sx * 595.0f;
            out_z = -755.0f;
        }
        return;
    }
    if (nm_gz >= 0.0f) {
        out_x = sx * 695.0f;
        out_z = 725.0f;
    } else {
        out_x = sx * 710.0f;
        out_z = -790.0f;
    }
}

}  // namespace crowd_brawl
