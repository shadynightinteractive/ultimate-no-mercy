// native_targeting.h -- native 3D target indicator and Hold-Focus circular aim pad.
//
// Owns:
//   - Targeting options (all default to OFF while testing; persisted in enhancements.json):
//       triangle_mode   : 0 = OFF, 1 = ON SWITCH (3s fade), 2 = ALWAYS ON
//       triangle_solid  : 0 = TRANSPARENT, 1 = SOLID
//       triangle_scope  : 0 = ALWAYS, 1 = 3+, 2 = 6+, 3 = 10+
//       mp_style        : 0 = COLOR + P#, 1 = COLOR ONLY, 2 = SHAPES, 3 = SHAPES + P#
//       aim_pad_on      : 0 = OFF, 1 = ON
//       aim_pad_scope   : 0 = ALWAYS, 1 = 3+, 2 = 6+, 3 = 10+
//   - Per-port Hold-to-Aim circular ground pad state machine (tap C-Right = normal switch;
//     hold C-Right = move 3D circular pad around camera view across ring & ringside floor,
//     turn wrestler's head toward pad, subtly shade hovered target, release to lock or revert).
//   - Thread-safe 3D render snapshot consumed by arcade_view.cpp (D3D12 & Vulkan).
#pragma once

#include <cstdint>

namespace native {

struct TargetingSettings {
    int32_t triangle_mode  = 0;  // 0=OFF, 1=ON SWITCH, 2=ALWAYS ON
    int32_t triangle_solid = 0;  // 0=TRANSPARENT, 1=SOLID
    int32_t triangle_scope = 1;  // 0=ALWAYS, 1=3+, 2=6+, 3=10+
    int32_t mp_style       = 0;  // 0=COLOR + P#, 1=COLOR ONLY, 2=SHAPES, 3=SHAPES + P#
    int32_t aim_pad_on     = 0;  // 0=OFF, 1=ON
    int32_t aim_pad_scope  = 1;  // 0=ALWAYS, 1=3+, 2=6+, 3=10+
};

struct TargetingTriangleRender {
    bool active = false;
    int32_t port = 0;            // 0..3 (P1..P4)
    int32_t owner_slot = -1;
    int32_t target_slot = -1;
    float fallback_x = 0.0f;     // Renderer world space (-gx, gy, gz)
    float fallback_y = 0.0f;
    float fallback_z = 0.0f;
    float alpha = 0.0f;          // 0..1
    float pop = 0.0f;            // 0..1 drop-in bob & switch highlight
    int32_t style = 0;           // 0..3
    bool show_pnum = false;      // true when 2+ humans & style shows P#
    int32_t shared_idx = 0;      // side-by-side split index on shared target
    int32_t shared_total = 1;
};

struct TargetingAimPadRender {
    bool active = false;
    int32_t port = 0;            // 0..3 (P1..P4)
    int32_t owner_slot = -1;
    int32_t hover_slot = -1;     // -1 when over empty mat/floor, 0..15 when locked onto a wrestler
    float wx = 0.0f;             // Renderer world space (-gx, gy, gz)
    float wy = 0.0f;
    float wz = 0.0f;
    float radius = 34.0f;
    float lock_pulse = 0.0f;     // 0..1
    float alpha = 0.0f;
    bool show_pnum = false;
};

struct TargetingSlotTint {
    float r = 0.0f;
    float g = 0.0f;
    float b = 0.0f;
    float strength = 0.0f;       // 0 = none; ~0.18..0.24 subtle player-color shade when hovered
};

constexpr int32_t kTargetingMaxSlots = 32;

struct TargetingRenderState {
    bool match_active = false;
    int32_t human_count = 0;
    float time_sec = 0.0f;
    TargetingTriangleRender triangles[4]{};
    TargetingAimPadRender pads[4]{};
    TargetingSlotTint slot_tint[kTargetingMaxSlots]{};
};

// Player color palette (P1 Red, P2 Blue, P3 Yellow, P4 Green).
void targeting_player_rgb(int32_t port, float* r, float* g, float* b);

// Updates the live targeting settings (called by native_logic_settings.cpp).
void targeting_set_settings(const TargetingSettings& s);

// Per-poll controller hook (called right before pads_out in Regular & Arcade modes).
// Handles tap vs hold on C-Right (Change Focus) for human players 0..3.
void targeting_pad_hook(uint16_t ob[4], uint8_t ox[4], uint8_t oy[4], bool match_live, bool arc_controls);

// Per-frame match update (tracks target switches, updates Aim Pad height/hover, publishes 3D snapshot).
void targeting_frame();

// Head-tracking override query for caa_aim_head_at_target: returns true and fills game-world
// (gx, gy, gz) look point when wrestler `slot` is actively moving the circular Focus Aim Pad.
bool targeting_head_aim_point(int32_t slot, float* out_gx, float* out_gy, float* out_gz);

// Thread-safe copy of the latest 3D targeting render state for arcade_view.cpp.
void targeting_get_render_state(TargetingRenderState* out);

}  // namespace native
