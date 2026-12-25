// native_tron.h -- shared declarations for the native Titantron & hard-camera renderer (native_tron.cpp).
#pragma once

#include <cstdint>
#include "recomp.h"

namespace native {

// The Titantron and hard camera: a frame's and a scene's hooks, the hard camera built for a slot, the music
// stopped (with a fade), and the direct entries (a story's video, the main step, a video picked, QA).
void tron_frame_begin(uint32_t picture);
void tron_scene_begin(uint32_t gfxp, int32_t slot, int32_t first);
void tron_scene_end(uint32_t gfxp);
void tron_hardcam_build(int32_t slot);
void tron_music_stop(int32_t fade);
void tron_forget_patches();
// Direct native entry: set or clear the story video.
void tron_story_direct(int32_t v);
// Live backstage 3D wrestler Titantron mode for Story Mode cutscenes: renders only the
// actor slots in `actor_mask` from a backstage promo camera onto the arena's Titantron.
void tron_story_live_set(uint32_t actor_mask, int32_t arena);
void tron_story_live_clear();
void tron_story_scene_reset();
uint32_t tron_story_live_mask();
void tron_main_direct(void);
void tron_video_picked_direct(int32_t v);
uint32_t tron_qa_direct();
// Returns the current Titantron live hard-camera eye position in GPU world space (-game_x, y, game_z).
void tron_hardcam_eye(float out_eye[3]);

}  // namespace native

// Registers this file's exports with the runtime (the calls the mod imports).
void arcade_tron_register_exports();
