// native_aki_mods.h -- native C++ implementations of the companion AKI utilities
// (aki_camera, aki_cheats, aki_quickmatch) and QA/Lumberjack camera override.
#pragma once

#include <cstdint>
#include "recomp.h"

namespace native {

// aki_camera: once a frame; when the game builds its camera (the projection's and view's addresses); once built.
void aki_camera_on_frame();
void aki_camera_on_build(uint32_t proj, uint32_t view);
void aki_camera_on_built();

// aki_cheats: once a frame.
void aki_cheats_on_frame();

// aki_quickmatch: at the intro, at the title, after the demo's set-up, once a frame, after a match's init.
void aki_qm_on_intro();
void aki_qm_on_title();
void aki_qm_after_demo_setup();
void aki_qm_on_frame();
void aki_qm_after_match_init();

// The camera-build hook's own entry point.
void hooks_camera_build(int32_t arg1, int32_t arg2);

// The address of the Lumberjack camera override.
uint32_t lumberjack_cam_addr();

}  // namespace native
