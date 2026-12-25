// native_bones.cpp -- native per-frame wrestler skeleton & animation overrides migrated from
// mod/recomp/hooks_recomp.c:
//   1. bones_build_skeleton (func_80012BE0): builds 19 bone matrices per wrestler per frame.
//   2. bones_anim_step      (func_80013234): applies a full animation keyframe directly.
//   3. bones_anim_blend     (func_800132D8): advances next keyframe via func_80012B24 and blends.
//   4. bones_anim_settle    (func_80012F48): eases bone angles into a newly started move.
//   5. bones_anim_drive     (func_80012130): per-frame animation driver and root transform update.
//
// Each entry calls directly into the bit-exact native N64 math implementation in
// src/main/arcade_bones.cpp, eliminating per-frame MIPS trampoline round-trips on the
// animation hot path. Registered in tools/lift/native_overrides.json ("tier": "native").
#include <cstdint>
#include "lifted_overrides.h"
#include "nm_bones_bridge.h"
#include "nm_tier2_state.h"

bool nm_bones_read_native_place(std::uint32_t pos, float out_xyz[3], std::uint32_t* out_yaw) {
    if (auto* sa = nm::state::scene_actor_at(pos - 0x254u)) {
        out_xyz[0] = sa->x;
        out_xyz[1] = sa->y;
        out_xyz[2] = sa->z;
        *out_yaw = static_cast<std::uint32_t>(sa->facing);
        return true;
    }
    if (auto* w = nm::state::wrestler_at(pos - 0xFCu)) {
        out_xyz[0] = w->x;
        out_xyz[1] = w->y;
        out_xyz[2] = w->z;
        *out_yaw = static_cast<std::uint32_t>(w->facing);
        return true;
    }
    return false;
}

bool nm_bones_write_native_place(std::uint32_t pos, const float xyz[3]) {
    if (auto* sa = nm::state::scene_actor_at(pos - 0x254u)) {
        sa->x = xyz[0];
        sa->y = xyz[1];
        sa->z = xyz[2];
        return true;
    }
    if (auto* w = nm::state::wrestler_at(pos - 0xFCu)) {
        w->x = xyz[0];
        w->y = xyz[1];
        w->z = xyz[2];
        return true;
    }
    return false;
}

// Direct C++ skeleton & animation entrypoints defined in src/main/arcade_bones.cpp.
void arcade_bones_build_skeleton(uint8_t* rdram, int slot);
void arcade_bones_anim_step(uint8_t* rdram, int slot);
void arcade_bones_anim_blend(uint8_t* rdram, int slot, int n);
void arcade_bones_anim_settle(uint8_t* rdram, int slot, int n, int flags);
void arcade_bones_drive_native(uint8_t* rdram,
                               int slot, uint32_t move, uint32_t frame, uint32_t pos,
                               uint32_t p5, uint32_t flags, int32_t rx, int32_t rz);
void arcade_bones_drive_host(uint8_t* rdram,
                             int slot, uint32_t move, uint32_t frame,
                             float pos_xyz[3], uint32_t yaw,
                             uint32_t p5, uint32_t flags, int32_t rx, int32_t rz);

namespace native {

// func_80012BE0 override: rebuild the bone matrices for one wrestler slot this frame.
// arg0 is the slot index (truncated to 16 bits); ctx is unused.
void bones_build_skeleton(s32 arg0) {
    arcade_bones_build_skeleton(lift_rdram, static_cast<s16>(arg0));
}

// func_80013234 override: apply the slot's current animation keyframe to its bones directly.
void bones_anim_step(s32 arg0) {
    arcade_bones_anim_step(lift_rdram, static_cast<s16>(arg0));
}

// func_800132D8 override: wait for the slot's animation stream read to finish, then blend the
// bones toward the next keyframe. arg1 is the blend step count passed through to the bone code.
void bones_anim_blend(s32 arg0, s32 arg1) {
    const s16 slot = static_cast<s16>(arg0);
    native::wrs_wait_animation_stream_read(static_cast<s32>(slot));
    arcade_bones_anim_blend(lift_rdram, slot, static_cast<s16>(arg1));
}

// func_80012F48 override: ease the slot's bone angles into a newly started move.
// arg1 is the step count (16-bit) and arg2 the settle flags (8-bit).
void bones_anim_settle(s32 arg0, s32 arg1, s32 arg2) {
    arcade_bones_anim_settle(lift_rdram, static_cast<s16>(arg0), static_cast<s16>(arg1), static_cast<s8>(arg2));
}

// func_80012130 override: per-frame animation driver for a wrestler slot. Forwards the move id,
// frame, two guest pointers (position data and arg4), flags and the root x/z values unchanged.
void bones_anim_drive(u32 arg0, s32 arg1, u32 arg2,
                      P<void> arg3, P<void> arg4, u8 arg5, s32 arg6, s32 arg7) {
    arcade_bones_drive_native(lift_rdram,
                              static_cast<s16>(arg0),
                              static_cast<u32>(arg1),
                              arg2,
                              arg3.a,
                              arg4.a,
                              static_cast<u32>(arg5),
                              arg6,
                              arg7);
}

// Host-placement variant of bones_anim_drive: reads and updates pos_xyz[3] directly on the host
// stack without allocating a guest RDRAM stack frame.
void bones_anim_drive_host(u32 arg0, s32 arg1, u32 arg2,
                           f32 pos_xyz[3], u32 yaw, P<void> arg4, u8 arg5, s32 arg6, s32 arg7) {
    arcade_bones_drive_host(lift_rdram,
                            static_cast<s16>(arg0),
                            static_cast<u32>(arg1),
                            arg2,
                            pos_xyz,
                            yaw,
                            arg4.a,
                            static_cast<u32>(arg5),
                            arg6,
                            arg7);
}

}  // namespace native
