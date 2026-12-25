#pragma once
// Shared 3D floor seating & folding-chair layout for Stock WWF No Mercy arenas (venues 0..9)
// when Full 3D Crowd ("STOCK NM ARENAS: 3D STADIUM") is active.
//
// Used identically by:
//   - wwe13_stands.cpp (places 3D AKI spectators + ringside/ramp sign holders 1:1 on every chair)
//   - arcade_view.cpp  (emits matching Halftime Heat 3D folding-chair strips at the exact same rows)
//
// Coordinates are in WWF No Mercy world space (X right, Z toward stage):
//   - Stock No Mercy guardrail: East/West |X| = 530 (Z in [-690, +530]),
//     South Z = -690 (X in [-530, +530]), North Z = +530 (|X| in [140, 530]).
//   - Entrance aisle guardrail: |X| ~= 140..175 running from Z = +530 back to its 90-degree
//     return barricade at Z ~= 1720..1740 (or earlier on closer-stage arenas at front_z = 1470).
//   - Lower-bowl stadium concrete half-wall: |X| ~= 1579.5.

#include <algorithm>
#include <cmath>
#include <vector>

namespace stock_crowd {

struct ChairRow {
    float ax, az;       // Strip start endpoint in NM coords (u = 0)
    float bx, bz;       // Strip end endpoint in NM coords (u = len / kChairStep)
    float fx, fz;       // Unit forward-facing vector in NM coords
    bool is_front;      // Ringside/ramp front rows (placed in high-detail ringside groups)
    bool is_row0;       // Front-most row immediately behind the guardrail (no signs to prevent clipping)
};

struct ChairSpot {
    float nmx, nmz;     // Chair center in NM coords
    float fx, fz;       // Unit forward-facing vector in NM coords
    bool is_front;
    bool allow_sign;    // False on Row 0, beveled corners, aisle-edge & back-barricade seats
};

struct StageBounds {
    float front_z;      // Front Z of the stock entrance stage deck
    float x_lo;         // Leftmost X of stage deck (negative)
    float x_hi;         // Rightmost X of stage deck (positive)
};

// Matches Halftime Heat d[33]/d[34] folding-chair native texture pitch (~87 NM units/chair).
static constexpr float kChairStep = 87.0f;
static constexpr float kRowPitch  = 94.0f;
// Chair texture places the seat pan center at fractional u = 0.30 inside each [k, k+1) tile.
static constexpr float kSeatUCenter = 0.30f;
// Stock No Mercy entrance-aisle barricade turns 90 degrees outward around Z ~= 1720..1740.
// Stopping chair centers at Z <= 1650 keeps chair backrests (Z + 36 <= 1686) cleanly in front
// of that barricade wall with zero clipping and no fans past the barricade.
static constexpr float kAisleBarricadeMaxRowZ = 1650.0f;

// Measured stock WWF No Mercy venue stage footprints (from stagecollide 0..9).
inline StageBounds stage_bounds_for_venue(int venue) {
    static constexpr StageBounds kStages[10] = {
        { 2290.0f, -1040.0f, 1060.0f },  // 0: RAW IS WAR
        { 2030.0f,  -960.0f,  980.0f },  // 1: NO MERCY
        { 2410.0f,  -760.0f,  600.0f },  // 2: SMACKDOWN!
        { 1470.0f,  -540.0f,  540.0f },  // 3: KING OF THE RING
        { 1470.0f,  -700.0f,  700.0f },  // 4: SUMMERSLAM
        { 1470.0f,  -760.0f,  760.0f },  // 5: SURVIVOR SERIES
        { 1830.0f,  -220.0f,  220.0f },  // 6: ROYAL RUMBLE
        { 2030.0f, -1000.0f, 1000.0f },  // 7: WRESTLEMANIA
        { 1470.0f,  -760.0f,  760.0f },  // 8: BACKLASH
        { 1340.0f,  -700.0f,  220.0f },  // 9: ARMAGEDDON (clears helicopter & sandbags)
    };
    if (venue >= 0 && venue < 10) return kStages[venue];
    return kStages[0];
}

// Maximum North/ramp row Z: stops cleanly in front of BOTH the 90-degree entrance-aisle return
// barricade (Z ~= 1720..1740) and the venue's stage front (1470 on closer-stage PPVs).
inline float max_north_row_z(int venue) {
    const StageBounds sb = stage_bounds_for_venue(venue);
    return std::min(sb.front_z - 95.0f, kAisleBarricadeMaxRowZ);
}

// Builds the unified floor chair row list for a stock No Mercy arena (venues 0..9) (QA-17):
//   - Rows start cleanly behind No Mercy's original square guardrail (|X|=530, Z=-690, Z=+530)
//     with no second barricade in between.
//   - Leaves 4 WWE '13-style diagonal corner access aisles (NE/NW/SE/SW) directly behind stock
//     No Mercy's 45-degree beveled guardrail corners (+-492.5, +492.5) and (+-492.5, -652.5),
//     connecting seamlessly to wide East/West outer concourses (|X| in [1360, 1555]) and a
//     South behind-tables walkway (Z in [-855, -725]) for both visual authenticity and 3D crowd fighting.
inline std::vector<ChairRow> build_rows(int venue) {
    std::vector<ChairRow> rows;
    const float max_north_z = max_north_row_z(venue);

    // Helper: push a row oriented so tangent T = (bx-ax, bz-az)/L satisfies T x F = +Y
    // (i.e. T = (-fz, +fx)), matching Halftime Heat d[33]/d[34] quad winding & UV orientation.
    auto add_row = [&](float cx, float cz, float fx, float fz, float s_lo, float s_hi, bool front, bool row0) {
        const float len = s_hi - s_lo;
        if (len < kChairStep * 0.9f) return;
        const float tx = -fz;
        const float tz =  fx;
        rows.push_back({
            cx + tx * s_lo, cz + tz * s_lo,
            cx + tx * s_hi, cz + tz * s_hi,
            fx, fz, front, row0
        });
    };

    // 1. East (+X) and West (-X) ringside sections:
    //    8 rows (|X| = 608 .. 1266, backrest at ~1302) leave a spacious ~250u East/West outer concourse
    //    before the 3D padded lower-bowl divider wall (|X| = 1579.5).
    //    Row ends step back clear of the 45-degree beveled corners (Z = +455 / -615) and flare smoothly
    //    outward on deeper rows, opening wide NE/NW and SE/SW diagonal corner access aisles!
    for (int r = 0; r < 8; ++r) {
        const float rx = 608.0f + float(r) * kRowPitch;
        const float z_north = std::min(710.0f,  405.0f + float(r) * 44.0f);
        const float z_south = std::max(-775.0f, -565.0f - float(r) * 30.0f);
        const bool front = (r < 3);
        const bool row0  = (r == 0);
        // East (+X): F = (-1, 0), T = (0, -1) -> s runs from -z_north to -z_south.
        add_row(+rx, 0.0f, -1.0f, 0.0f, -z_north, -z_south, front, row0);
        // West (-X): F = (+1, 0), T = (0, +1) -> s runs from z_south to z_north.
        add_row(-rx, 0.0f, +1.0f, 0.0f,  z_south,  z_north, front, row0);
    }

    // 2. South (-Z) ringside & far floor sections (behind announce table / Z = -690 guardrail):
    //    Leave a clean South behind-tables corridor (Z in [-855, -725]) connecting SE & SW corner
    //    aisles behind JR & King, starting Row 0 at Z = -895 (standing fans at -858).
    //    Rows 0..2 taper along the SE/SW diagonal aisle edges so both southern corners open cleanly
    //    into the East/West outer concourses.
    for (int r = 0; r < 16; ++r) {
        const float rz = -895.0f - float(r) * kRowPitch;
        float half_w = (rz < -2000.0f) ? 1320.0f : 1350.0f;
        if (r == 0) half_w = 540.0f;
        else if (r == 1) half_w = 820.0f;
        else if (r == 2) half_w = 1100.0f;
        const bool front = (r < 3);
        const bool row0  = (r == 0);
        // South (-Z): F = (0, +1), T = (-1, 0) -> s runs from -half_w (X=+half_w) to +half_w (X=-half_w).
        add_row(0.0f, rz, 0.0f, +1.0f, -half_w, +half_w, front, row0);
    }

    // 3. North (+Z) ringside & entrance-aisle sections:
    //    No Mercy guardrail sits at Z = +530 with entrance aisle |X| <= 175.
    //    Front rows hug [225, 420] directly behind the straight +Z rail, then flare outward along
    //    the NE/NW diagonal corner aisle edge so wide corner walkways connect (+-492.5, +492.5)
    //    straight to the East/West outer concourses (|X| in [1360, 1555])!
    const StageBounds sb = stage_bounds_for_venue(venue);
    const float outer_wing_max_z = (sb.front_z >= 2000.0f)
        ? std::min(sb.front_z - 160.0f, 2130.0f)
        : max_north_z;
    for (int r = 0; ; ++r) {
        const float rz = 608.0f + float(r) * kRowPitch;
        if (rz > outer_wing_max_z) break;
        const float outer_x = std::min(1350.0f, 415.0f + float(r) * 140.0f);
        const bool ring_front = (r < 3);
        const bool row0       = (r == 0);
        // North (+Z): F = (0, -1), T = (+1, 0) -> s is directly X.
        if (rz <= max_north_z) {
            add_row(0.0f, rz, 0.0f, -1.0f, -outer_x, -225.0f, ring_front, row0);
            add_row(0.0f, rz, 0.0f, -1.0f,  225.0f, +outer_x, ring_front, row0);
        } else {
            add_row(0.0f, rz, 0.0f, -1.0f, -1350.0f, -660.0f, false, false);
            add_row(0.0f, rz, 0.0f, -1.0f,   660.0f, +1350.0f, false, false);
        }
    }

    return rows;
}

// Expands every chair row into individual seat positions matching Halftime Heat's u = k + 0.30 center.
inline std::vector<ChairSpot> build_spots(int venue) {
    const auto rows = build_rows(venue);
    const float max_north_z = max_north_row_z(venue);
    std::vector<ChairSpot> out;
    out.reserve(1400);
    for (const ChairRow& row : rows) {
        const float dx = row.bx - row.ax;
        const float dz = row.bz - row.az;
        const float len = std::sqrt(dx * dx + dz * dz);
        if (len < 10.0f) continue;
        const float du = len / kChairStep;
        const int n_max = int(std::ceil(du));
        for (int ki = 0; ki <= n_max; ++ki) {
            const float uc = float(ki) + kSeatUCenter;
            if (uc < 0.08f || uc > du - 0.08f) continue;
            const float t = uc / du;
            const float x = row.ax + dx * t;
            const float z = row.az + dz * t;
            // Promote fans hugging the entrance aisle edges (|X| <= 460) and front ringside rows
            // into high-detail ringside groups.
            const bool near_aisle = (z >= 560.0f && z <= max_north_z && std::fabs(x) <= 460.0f);
            const bool is_front = row.is_front || near_aisle;
            // Keep signs strictly off Row 0, beveled guardrail corners, the innermost aisle-edge column,
            // and the back barricade row so held/lowered signs NEVER clip into No Mercy's guardrails.
            const bool near_aisle_rail = (z >= 520.0f && std::fabs(x) < 350.0f);
            const bool near_back_rail  = (z > max_north_z - 55.0f);
            const bool near_north_bevel = (z > 320.0f && z < 720.0f && (std::fabs(x) + z) < 1160.0f);
            const bool near_south_bevel = (z < -480.0f && z > -880.0f && (std::fabs(x) - z) < 1320.0f);
            const bool near_ann_cam    = (z < -680.0f && z > -1040.0f && std::fabs(x) <= 460.0f);
            const bool allow_sign = !row.is_row0 && !near_aisle_rail && !near_back_rail &&
                                    !near_north_bevel && !near_south_bevel && !near_ann_cam;
            out.push_back({ x, z, row.fx, row.fz, is_front, allow_sign });
        }
    }
    return out;
}

}  // namespace stock_crowd
