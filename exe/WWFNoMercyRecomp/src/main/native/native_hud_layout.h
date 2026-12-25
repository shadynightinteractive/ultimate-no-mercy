// native_hud_layout.h -- Shared 6-place (4:3 / 16:10 / <=6 meters) and 12-place (16:9+ widescreen
// with >6 power meters: 6 across top, 6 across bottom) in-match HUD geometry.
#pragma once

#include <cstdint>
#include "nm_constants.h"
#include "nm_globals.h"
#include "native_slots.h"

double arcade_view_cull_scale();

namespace native {

struct HudPlaceLayout {
    s16 panel_x;
    s16 panel_y;
    s16 plate_x;
    s16 plate_y;
    s16 icon_x;
    s16 place_x;
    s16 place_y;
    s16 bar_x_offset;
    f32 bar_anchor_x;
};

// True when the active output aspect ratio is 16:9 or wider (16:9 -> 4/3 = 1.3333, 21:9 -> 1.75).
// 4:3 (1.0), 16:10 (1.2), and portrait modes remain on the 6-meter layout.
inline bool hud_wide_8_available() {
    return arcade_view_cull_scale() >= 1.33;
}

// Effective number of competitor slots that can display power meters in the current match
// (excludes ringside lumberjacks / extra-slot non-competitors).
inline int hud_effective_meter_slots() {
    if (slots_is_live()) return slots_competitors();
    return static_cast<int>(static_cast<u16>(nm::hud_placed_players()));
}

// True when the expanded widescreen meter layout should be active (>6 meters in 16:9+ widescreen).
// All 1..6-slot matches (Singles, 2v2 Tag, Triple Threat, Fatal 4-Way, 3v3/4v4+ Tag, 6-man) stay on
// the untouched stock 4:3 RDRAM tables directly; only >6 simultaneous-slot matches (e.g., 8..12-man
// Royal Rumbles) enter widescreen layout, and even then places 0..5 stay at exact stock 4:3 coords!
inline bool hud_wide_8_active() {
    return hud_wide_8_available() && hud_effective_meter_slots() > 6;
}

// Tracks whether >10 meters are simultaneously active on screen in 16:9+ widescreen, requiring
// the compact 6-column 12-meter layout. For 1..10 simultaneous meters, places 0..3 NEVER move
// from exact stock WWF No Mercy 4:3 safe-area coordinates (x=48 left, x=335 right, y=20/203)!
inline bool& hud_compact_12_flag() {
    static bool s_compact_12 = false;
    return s_compact_12;
}

inline void hud_set_active_meter_count(int active_meters) {
    hud_compact_12_flag() = hud_wide_8_available() && (active_meters > 10);
}

inline bool hud_compact_12_active() {
    if (!hud_wide_8_available()) return false;
    if (slots_is_live() &&
        (static_cast<u32>(static_cast<s32>(nm::match_flags())) & nm::consts::MatchFlags::kEntrantRotation) != 0u) {
        return hud_compact_12_flag();
    }
    return hud_effective_meter_slots() > 10;
}

inline int hud_max_meters() {
    return hud_wide_8_active() ? 12 : 6;
}

// Returns the HUD quad coordinates for `place`:
// - Classic 6-place mode (`wide_mode == false`): reads the six-man engine's 6-place RDRAM tables directly
//   (places 0..5 across 4:3 width [0, 480]: left x=48, right x=335, center x=192; top y=20, bottom y=203).
// - Stock-Anchored Widescreen 10-place mode (`wide_mode == true && !compact_12`):
//   Populates the EXACT original WWF No Mercy 4:3 safe-area corners FIRST (places 0..3 untouched!),
//   then expands outward into the 16:9 widescreen wings for participants 5..8 (places 4..7),
//   then uses the classic 6-man center columns for participants 9..10 (places 8..9):
//     places  0,  1 (Stock Left,  left-facing):  panel_x =  +48 ([+48,  +144])  <- EXACT STOCK!
//     places  2,  3 (Stock Right, right-facing): panel_x = +335 ([+335, +431])  <- EXACT STOCK!
//     places  4,  5 (Outer-Left,  left-facing):  panel_x =  -68 ([-68,   +28])  <- 16:9 wing (5..6)
//     places  6,  7 (Outer-Right, right-facing): panel_x = +451 ([+451, +547])  <- 16:9 wing (7..8)
//     places  8,  9 (Center,      left-facing):  panel_x = +192 ([+192, +288])  <- classic center (9..10)
// - Compact 12-place mode (`wide_mode == true && compact_12`, ONLY when 11..12 meters are live simultaneously):
//   6 symmetric columns x 2 rows spanning [-80, +560], STILL keeping places 0..3 in the inner-mid 4:3
//   safe columns (+30 / +354), places 4..7 in the outer widescreen wings (-74 / +458), and 8..11 inner-center.
inline HudPlaceLayout hud_place_layout(u32 place, bool wide_mode, bool compact_12 = false) {
    if (!wide_mode) {
        const u32 p = (place >= 6u) ? (place % 6u) : place;
        const u32 off2 = p * 2u;
        HudPlaceLayout l{};
        l.panel_x      = static_cast<s16>(nm::ref<u16>(nm::addr::player_hud_panel_start_x + off2));
        l.panel_y      = static_cast<s16>(nm::ref<u16>(nm::addr::player_hud_panel_start_y + off2));
        l.plate_x      = static_cast<s16>(nm::ref<u16>(nm::addr::player_hud_name_plate_x + off2));
        l.plate_y      = static_cast<s16>(nm::ref<u16>(nm::addr::player_hud_name_plate_y + off2));
        l.icon_x       = static_cast<s16>(nm::ref<u16>(nm::addr::player_hud_icon_x + off2));
        l.place_x      = static_cast<s16>(nm::ref<u16>(nm::addr::hud_panel_place_x + off2));
        l.place_y      = static_cast<s16>(nm::ref<u16>(nm::addr::hud_panel_place_y + off2));
        l.bar_x_offset = static_cast<s16>(nm::ref<u16>(nm::addr::hud_spirit_bar_x_offset + off2));
        l.bar_anchor_x = nm::ref<f32>(nm::addr::hud_spirit_bar_anchor_x + p * 4u);
        return l;
    }

    if (!compact_12 && place < 10u) {
        static constexpr HudPlaceLayout kWide10StockFirst[10] = {
            //  0: Top-Left (EXACT stock 4:3 safe area, left-facing)
            {  48,  20,  45,  35, 142, 106,  28,  29, 0.0f },
            //  1: Bottom-Left (EXACT stock 4:3 safe area, left-facing)
            {  48, 203,  45, 194, 142, 106, 211,  29, 0.0f },
            //  2: Top-Right (EXACT stock 4:3 safe area, right-facing)
            { 335,  20, 332,  35, 276, 373,  28, -26, 1.0f },
            //  3: Bottom-Right (EXACT stock 4:3 safe area, right-facing)
            { 335, 203, 332, 194, 276, 373, 211, -26, 1.0f },
            //  4: Top-Center (EXACT stock 6-man 4:3 safe area, left-facing)
            { 192,  20, 189,  35, 286, 250,  28,  29, 0.0f },
            //  5: Bottom-Center (EXACT stock 6-man 4:3 safe area, left-facing)
            { 192, 203, 189, 194, 286, 250, 211,  29, 0.0f },
            //  6: Top Outer-Right widescreen wing (right-facing, >6 active)
            { 451,  20, 448,  35, 392, 489,  28, -26, 1.0f },
            //  7: Bottom Outer-Right widescreen wing (right-facing, >6 active)
            { 451, 203, 448, 194, 392, 489, 211, -26, 1.0f },
            //  8: Top Outer-Left widescreen wing (left-facing, >6 active)
            { -68,  20, -71,  35,  26, -10,  28,  29, 0.0f },
            //  9: Bottom Outer-Left widescreen wing (left-facing, >6 active)
            { -68, 203, -71, 194,  26, -10, 211,  29, 0.0f },
        };
        return kWide10StockFirst[place];
    }

    static constexpr HudPlaceLayout kWide12Compact[12] = {
        //  0: Top Mid-Left (closest to stock 4:3 Left, left-facing)
        {  30,  20,  27,  35, 124,  88,  28,  29, 0.0f },
        //  1: Bottom Mid-Left (closest to stock 4:3 Left, left-facing)
        {  30, 203,  27, 194, 124,  88, 211,  29, 0.0f },
        //  2: Top Mid-Right (closest to stock 4:3 Right, right-facing)
        { 354,  20, 351,  35, 295, 392,  28, -26, 1.0f },
        //  3: Bottom Mid-Right (closest to stock 4:3 Right, right-facing)
        { 354, 203, 351, 194, 295, 392, 211, -26, 1.0f },
        //  4: Top Inner-Left (left-facing)
        { 134,  20, 131,  35, 228, 192,  28,  29, 0.0f },
        //  5: Bottom Inner-Left (left-facing)
        { 134, 203, 131, 194, 228, 192, 211,  29, 0.0f },
        //  6: Top Outer-Right (right-facing)
        { 458,  20, 455,  35, 399, 496,  28, -26, 1.0f },
        //  7: Bottom Outer-Right (right-facing)
        { 458, 203, 455, 194, 399, 496, 211, -26, 1.0f },
        //  8: Top Outer-Left (left-facing)
        { -74,  20, -77,  35,  20, -16,  28,  29, 0.0f },
        //  9: Bottom Outer-Left (left-facing)
        { -74, 203, -77, 194,  20, -16, 211,  29, 0.0f },
        // 10: Top Inner-Right (right-facing)
        { 250,  20, 247,  35, 191, 288,  28, -26, 1.0f },
        // 11: Bottom Inner-Right (right-facing)
        { 250, 203, 247, 194, 191, 288, 211, -26, 1.0f },
    };
    return kWide12Compact[(place < 12u) ? place : (place % 12u)];
}

}  // namespace native
