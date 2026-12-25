// native_input.cpp -- native N64 controller & rumble libultra overrides migrated from
// mod/recomp/hooks_recomp.c:
//   1. input_cont_start_read  (func_800344F0 / osContStartReadData)
//   2. input_cont_start_query (func_80034590 / osContStartQuery)
//   3. input_cont_get_query   (func_80034570 / osContGetQuery)
//   4. input_motor_init       (func_800399D4 / osMotorInit)
//   5. input_motor_control    (func_80039890 / __osMotorAccess)
//
// Each entry routes directly to the host PC controller layer (arcade_cont.cpp) with zero
// MIPS trampoline overhead. Registered in tools/lift/native_overrides.json ("tier": "native").
// Note: osContGetReadData (func_80034618) remains patched in hooks_recomp.c while it still
// drives mod-side per-frame heap/roster/pad services.
#include <cstdint>
#include "lifted_overrides.h"
#include "nm_views.h"
#include "native_logic_core.h"
#include "native_logic_rt.h"
#include "native_logic_settings.h"

// Shared host controller entrypoints defined in src/main/arcade_cont.cpp.
void arcade_cont_ask();
void arcade_cont_read(uint8_t* rdram, int32_t data);
void arcade_cont_status(uint8_t* rdram, int32_t data);
void arcade_cont_motor(int channel, int on);

u32 native_gameplay_heap_service_fn();
u32 native_gameplay_roster_service_fn();
u32 native_gameplay_pad_hook_fn();

namespace {

// libultra OSPfs motor status and error constants
constexpr u32 PFS_MOTOR_INITIALIZED = 0x08u;  // OSPfs.status flag set by osMotorInit
constexpr s32 PFS_ERR_NOPACK        = 5;      // Returned when motor handle is uninitialized

}  // namespace

namespace native {

// func_800344F0 (osContStartReadData)
// Starts a controller read. The host layer is simply asked to poll; always reports success.
s32 input_cont_start_read(s32 arg0) {
    (void)arg0;
    arcade_cont_ask();
    return 0;
}

// func_80034590 (osContStartQuery)
// Starts a controller status query; like the read start, it just polls the host layer.
s32 input_cont_start_query(s32 arg0) {
    (void)arg0;
    arcade_cont_ask();
    return 0;
}

// func_80034570 (osContGetQuery)
// Fills the status array at arg0 with the connection state of the host controllers.
void input_cont_get_query(s32 arg0) {
    arcade_cont_status(lift_rdram, arg0);
}

// Probes rumble motor availability without requiring a guest OSPfs buffer.
s32 input_motor_init_native(s32 queue, s32 channel) {
    (void)queue;
    (void)channel;
    return 0;
}

// func_800399D4 (osMotorInit)
// Initializes a rumble handle: stores the message queue (arg0) and port (arg2) in the OSPfs
// at arg1 and marks it motor-initialized. No real pak probing is done.
s32 input_motor_init(s32 arg0, P<void> arg1, s32 arg2) {
    const auto pfs = nm::view::OSPfsView(arg1);
    pfs.queue() = P<void>(arg0);
    pfs.channel() = arg2;
    pfs.activebank() = 0xFFu;
    pfs.status() = static_cast<s32>(PFS_MOTOR_INITIALIZED);
    return input_motor_init_native(arg0, arg2);
}

// func_80039890 (__osMotorAccess)
// Turns rumble on or off (arg1) for the port recorded in the handle; returns the no-pack
// error if the handle was never initialized.
s32 input_motor_control(P<void> arg0, s32 arg1) {
    const auto pfs = nm::view::OSPfsView(arg0);
    if ((static_cast<u32>(static_cast<s32>(pfs.status())) & PFS_MOTOR_INITIALIZED) == 0u) {
        return PFS_ERR_NOPACK;
    }
    const s32 channel = pfs.channel();
    arcade_cont_motor(channel, arg1);
    return 0;
}

// osContGetReadData replacement: copies host pad state into the game's pad array at arg0,
// then runs the per-frame mod services (heap, roster, pad hook).
void input_cont_get_read(P<u16> arg0) {
    arcade_cont_read(lift_rdram, static_cast<int32_t>(arg0.a));
    native::logic_heap_service();
    native::logic_arcade_roster_service(1);
    native::logic_pad_hook();
}

}  // namespace native
