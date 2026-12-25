// native_hd.h -- shared declarations for native HD folder model rendering (native_hd.cpp).
#pragma once

#include <cstdint>

namespace native {

// A slot's HD model for this frame, and the frame's end.
void hd_frame(int32_t gslot);
void hd_frame_done();
// Queries: whether the depth buffer is wanted, a display list's original, the debug pose.
int hd_zbuf_wanted();
uint32_t hd_zdl_orig(uint32_t dl);
uint32_t hd_dbg_pose();

}  // namespace native

// Registers this file's exports with the runtime (the calls the mod imports).
void arcade_hd_native_register_exports();
