// native_save.h -- shared declarations for the native save sanitizer & sidecar manager (native_save.cpp).
#pragma once

#include "recomp.h"

namespace native {

// The save sanitizer (sanitize, restore, the removal report and its frame) and the sidecar manager (loaded,
// read, the vacate due, its frame).
void save_sanitize(void);
void save_restore(void);
void save_removal_report(void);
void save_removal_frame(void);
void save_sidecar_loaded();
int save_sidecar_read();
int save_vacate_due();
void save_sidecar_frame(void);

}  // namespace native

// Registers this file's exports with the runtime (the calls the mod imports).
void arcade_save_register_exports();
