#pragma once
// Native 8-slot Story 3D Cutscene actor state (slots 0..3 backed by stock RDRAM globals,
// slots 4..7 backed by native C++ state + RDRAM tail part-state buffer allocated in ssd_allocate_scene_actors).
// Enables up to 8 simultaneous 3D Superstars on screen at once in Story/Career cutscenes
// (and up to 32 unique Superstars across a multi-room scene via SO_BIND).

#include <cstdint>
#include "nm_globals.h"
#include "nm_views.h"

namespace native {

inline constexpr s32 kStorySceneMaxSlots = 8;

struct ScenePlace4 {
    f32 x = 0.0f;
    f32 y = 0.0f;
    f32 z = 0.0f;
    s32 facing = 0x800;
};

struct SceneExtSlot {
    s16 superstar = 0;
    s16 costume = 0;
    s32 actor_mode = -1;
    s32 cast_costume = 0;
    s32 cast_value = 0;
    s16 anim = 0;
    u32 mark = 0;
    s32 walk_path = 0;
    s32 actor_phase = 0;
    s32 preview_anim = 0;
    s16 stream_restart = 0;
    s16 frames_left = 0;
    u8 belt = 0;
    ScenePlace4 place{};
    ScenePlace4 target{};
};

struct SceneDeoverlapSlot {
    bool active = false;
    u32 mark = 0u;
    ScenePlace4 place{};
};

struct SceneExtState {
    SceneExtSlot ext[4]{};           // slots 4..7
    SceneDeoverlapSlot deoverlap[kStorySceneMaxSlots]{}; // per-room de-overlapped positions for slots 0..7
    u32 ext_part_states_rdram = 0u;  // 4 * 0x2A bytes at tail of scene_actors heap block
    u16 cam_focus_mask = 0u;         // 8-bit focus mask for actors 0..7 (bits 4..7 via SO_CAM_FOCUS)
    s32 fe_model_slots = 4;          // number of front-end model slots built by tfs_set_up_front_end_models
};

inline SceneExtState& scene_ext_state() noexcept {
    static SceneExtState s;
    return s;
}

inline void scene_reset_deoverlap() noexcept {
    auto& st = scene_ext_state();
    for (int i = 0; i < kStorySceneMaxSlots; ++i) st.deoverlap[i] = SceneDeoverlapSlot{};
}

inline void scene_reset_ext_slots() noexcept {
    auto& st = scene_ext_state();
    for (int i = 0; i < 4; ++i) st.ext[i] = SceneExtSlot{};
    scene_reset_deoverlap();
    st.cam_focus_mask = 0u;
}

// ---- Accessors: slots 0..3 -> exact stock RDRAM addresses; slots 4..7 -> native SceneExtSlot ----

inline s16 scene_men_superstar_get(s32 slot) {
    if (slot < 4) return *P<s16>(nm::addr::scene_men_superstars + static_cast<u32>(slot * 2));
    if (slot < kStorySceneMaxSlots) return scene_ext_state().ext[slot - 4].superstar;
    return 0;
}
inline void scene_men_superstar_set(s32 slot, s16 v) {
    if (slot < 4) *P<s16>(nm::addr::scene_men_superstars + static_cast<u32>(slot * 2)) = v;
    else if (slot < kStorySceneMaxSlots) scene_ext_state().ext[slot - 4].superstar = v;
}

inline s16 scene_men_costume_get(s32 slot) {
    if (slot < 4) return *P<s16>(nm::addr::scene_men_costumes + static_cast<u32>(slot * 2));
    if (slot < kStorySceneMaxSlots) return scene_ext_state().ext[slot - 4].costume;
    return 0;
}
inline void scene_men_costume_set(s32 slot, s16 v) {
    if (slot < 4) *P<s16>(nm::addr::scene_men_costumes + static_cast<u32>(slot * 2)) = v;
    else if (slot < kStorySceneMaxSlots) scene_ext_state().ext[slot - 4].costume = v;
}

inline s32 scene_actor_mode_get(s32 slot) {
    if (slot < 4) return *P<s32>(nm::addr::actor_modes + static_cast<u32>(slot * 4));
    if (slot < kStorySceneMaxSlots) return scene_ext_state().ext[slot - 4].actor_mode;
    return -1;
}
inline void scene_actor_mode_set(s32 slot, s32 v) {
    if (slot < 4) *P<s32>(nm::addr::actor_modes + static_cast<u32>(slot * 4)) = v;
    else if (slot < kStorySceneMaxSlots) scene_ext_state().ext[slot - 4].actor_mode = v;
}

inline s32 scene_cast_costume_get(s32 slot) {
    if (slot < 4) return *P<s32>(nm::addr::scene_cast_costumes + static_cast<u32>(slot * 4));
    if (slot < kStorySceneMaxSlots) return scene_ext_state().ext[slot - 4].cast_costume;
    return 0;
}
inline void scene_cast_costume_set(s32 slot, s32 v) {
    if (slot < 4) *P<s32>(nm::addr::scene_cast_costumes + static_cast<u32>(slot * 4)) = v;
    else if (slot < kStorySceneMaxSlots) scene_ext_state().ext[slot - 4].cast_costume = v;
}

inline s32 scene_cast_value_get(s32 slot) {
    if (slot < 4) return *P<s32>(nm::addr::scene_cast_values + static_cast<u32>(slot * 4));
    if (slot < kStorySceneMaxSlots) return scene_ext_state().ext[slot - 4].cast_value;
    return 0;
}
inline void scene_cast_value_set(s32 slot, s32 v) {
    if (slot < 4) *P<s32>(nm::addr::scene_cast_values + static_cast<u32>(slot * 4)) = v;
    else if (slot < kStorySceneMaxSlots) scene_ext_state().ext[slot - 4].cast_value = v;
}

inline s16 scene_actor_anim_get(s32 slot) {
    if (slot < 4) return *P<s16>(nm::addr::scene_actor_animations + static_cast<u32>(slot * 2));
    if (slot < kStorySceneMaxSlots) return scene_ext_state().ext[slot - 4].anim;
    return 0;
}
inline void scene_actor_anim_set(s32 slot, s16 v) {
    if (slot < 4) *P<s16>(nm::addr::scene_actor_animations + static_cast<u32>(slot * 2)) = v;
    else if (slot < kStorySceneMaxSlots) scene_ext_state().ext[slot - 4].anim = v;
}

inline u32 scene_actor_mark_get(s32 slot) {
    if (slot < 4) return *P<u32>(nm::addr::actor_marks + static_cast<u32>(slot * 4));
    if (slot < kStorySceneMaxSlots) return scene_ext_state().ext[slot - 4].mark;
    return 0u;
}
inline void scene_actor_mark_set(s32 slot, u32 v) {
    if (slot < 4) *P<u32>(nm::addr::actor_marks + static_cast<u32>(slot * 4)) = v;
    else if (slot < kStorySceneMaxSlots) scene_ext_state().ext[slot - 4].mark = v;
}

inline s32 scene_walk_path_get(s32 slot) {
    if (slot < 4) return *P<s32>(nm::addr::entrance_walk_path + static_cast<u32>(slot * 4));
    if (slot < kStorySceneMaxSlots) return scene_ext_state().ext[slot - 4].walk_path;
    return 0;
}
inline void scene_walk_path_set(s32 slot, s32 v) {
    if (slot < 4) *P<s32>(nm::addr::entrance_walk_path + static_cast<u32>(slot * 4)) = v;
    else if (slot < kStorySceneMaxSlots) scene_ext_state().ext[slot - 4].walk_path = v;
}

inline s32 scene_actor_phase_get(s32 slot) {
    if (slot < 4) return *P<s32>(nm::addr::entrance_actor_phases + static_cast<u32>(slot * 4));
    if (slot < kStorySceneMaxSlots) return scene_ext_state().ext[slot - 4].actor_phase;
    return 0;
}
inline void scene_actor_phase_set(s32 slot, s32 v) {
    if (slot < 4) *P<s32>(nm::addr::entrance_actor_phases + static_cast<u32>(slot * 4)) = v;
    else if (slot < kStorySceneMaxSlots) scene_ext_state().ext[slot - 4].actor_phase = v;
}

inline s32 scene_preview_anim_get(s32 slot) {
    if (slot < 4) return *P<s32>(nm::addr::preview_man_animation + static_cast<u32>(slot * 4));
    if (slot < kStorySceneMaxSlots) return scene_ext_state().ext[slot - 4].preview_anim;
    return 0;
}
inline void scene_preview_anim_set(s32 slot, s32 v) {
    if (slot < 4) *P<s32>(nm::addr::preview_man_animation + static_cast<u32>(slot * 4)) = v;
    else if (slot < kStorySceneMaxSlots) scene_ext_state().ext[slot - 4].preview_anim = v;
}

inline s16 scene_stream_restart_get(s32 slot) {
    if (slot < 4) return *P<s16>(nm::addr::actor_stream_restart + static_cast<u32>(slot * 2));
    if (slot < kStorySceneMaxSlots) return scene_ext_state().ext[slot - 4].stream_restart;
    return 0;
}
inline void scene_stream_restart_set(s32 slot, s16 v) {
    if (slot < 4) *P<s16>(nm::addr::actor_stream_restart + static_cast<u32>(slot * 2)) = v;
    else if (slot < kStorySceneMaxSlots) scene_ext_state().ext[slot - 4].stream_restart = v;
}

inline s16 scene_frames_left_get(s32 slot) {
    if (slot < 4) return *P<s16>(nm::addr::scene_actor_frames_left + static_cast<u32>(slot * 2));
    if (slot < kStorySceneMaxSlots) return scene_ext_state().ext[slot - 4].frames_left;
    return 0;
}
inline void scene_frames_left_set(s32 slot, s16 v) {
    if (slot < 4) *P<s16>(nm::addr::scene_actor_frames_left + static_cast<u32>(slot * 2)) = v;
    else if (slot < kStorySceneMaxSlots) scene_ext_state().ext[slot - 4].frames_left = v;
}

inline u8 scene_cast_belt_get(s32 slot) {
    if (slot < 4) return *P<u8>(nm::addr::story_cast_belts + static_cast<u32>(slot));
    if (slot < kStorySceneMaxSlots) return scene_ext_state().ext[slot - 4].belt;
    return 0u;
}
inline void scene_cast_belt_set(s32 slot, u8 v) {
    if (slot < 4) *P<u8>(nm::addr::story_cast_belts + static_cast<u32>(slot)) = v;
    else if (slot < kStorySceneMaxSlots) scene_ext_state().ext[slot - 4].belt = v;
}

inline u32 scene_part_state_addr(s32 slot) {
    if (slot < 4) return nm::addr::scene_actor_part_states + static_cast<u32>(slot * 0x2A);
    if (slot < kStorySceneMaxSlots && scene_ext_state().ext_part_states_rdram != 0u) {
        return scene_ext_state().ext_part_states_rdram + static_cast<u32>((slot - 4) * 0x2A);
    }
    return nm::addr::scene_actor_part_states;
}

// Current placement (slots 0..3 -> scene_places[0..3]; slots 4..7 -> ext[slot-4].place).
inline ScenePlace4 scene_place_get(s32 slot) {
    if (slot < 4) {
        const auto pl = nm::view::ScenePlaceView::from(nm::addr::scene_places + static_cast<u32>(slot) * 0x10u);
        return { pl.x(), pl.y(), pl.z(), pl.facing() };
    }
    if (slot < kStorySceneMaxSlots) return scene_ext_state().ext[slot - 4].place;
    return {};
}
inline void scene_place_set(s32 slot, const ScenePlace4& p) {
    if (slot < 4) {
        const auto pl = nm::view::ScenePlaceView::from(nm::addr::scene_places + static_cast<u32>(slot) * 0x10u);
        pl.x() = p.x; pl.y() = p.y; pl.z() = p.z; pl.facing() = p.facing;
    } else if (slot < kStorySceneMaxSlots) {
        scene_ext_state().ext[slot - 4].place = p;
    }
}

// Walk-target placement (slots 0..3 -> scene_places[4..7]; slots 4..7 -> ext[slot-4].target).
inline ScenePlace4 scene_target_get(s32 slot) {
    if (slot < 4) {
        const auto pl = nm::view::ScenePlaceView::from(nm::addr::scene_places + static_cast<u32>(slot + 4) * 0x10u);
        return { pl.x(), pl.y(), pl.z(), pl.facing() };
    }
    if (slot < kStorySceneMaxSlots) return scene_ext_state().ext[slot - 4].target;
    return {};
}
inline void scene_target_set(s32 slot, const ScenePlace4& p) {
    if (slot < 4) {
        const auto pl = nm::view::ScenePlaceView::from(nm::addr::scene_places + static_cast<u32>(slot + 4) * 0x10u);
        pl.x() = p.x; pl.y() = p.y; pl.z() = p.z; pl.facing() = p.facing;
    } else if (slot < kStorySceneMaxSlots) {
        scene_ext_state().ext[slot - 4].target = p;
    }
}

inline void scene_put_actor_on_mark(s32 slot, s32 mark, bool is_target) {
    const u32 mark_addr = nm::addr::scene_marks + static_cast<u32>(mark) * 8u;
    ScenePlace4 p{};
    p.x = static_cast<f32>(nm::ref<s16>(mark_addr + 0u));
    p.y = static_cast<f32>(nm::ref<s16>(mark_addr + 2u));
    p.z = static_cast<f32>(nm::ref<s16>(mark_addr + 4u));
    p.facing = static_cast<s32>(nm::ref<u16>(mark_addr + 6u));
    if (is_target) scene_target_set(slot, p);
    else scene_place_set(slot, p);
}

void story_scene_set_speaker_slot(s32 slot);

}  // namespace native
