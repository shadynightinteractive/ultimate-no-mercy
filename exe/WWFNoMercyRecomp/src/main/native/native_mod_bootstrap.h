#pragma once
// Native C++ bootstrap for nomercy_arcade data tables and shared state.
// Replaces the boot-time MIPS arcade_on_share_cb callback so zero MIPS instructions
// are linked, JIT-compiled, or executed.

namespace native {

void bootstrap_arcade_data();

// Direct native C++ share binders (one per native module, replacing recomp_arcade_*_share exports).
void bind_arena_rt_share(const unsigned int* ptrs);
void bind_audio_dma_share(const unsigned int* ptrs);
void bind_bigshow_share(const unsigned int* ptrs);
void bind_files_share(const unsigned int* ptrs);
void bind_hands_share(const unsigned int* ptrs);
void bind_lj_share(const unsigned int* ptrs);
void bind_logic_core_share(const unsigned int* ptrs);
void bind_logic_menus_share(const unsigned int* ptrs);
void bind_logic_rt_share(const unsigned int* ptrs);
void bind_logic_rumble_share(const unsigned int* ptrs);
void bind_logic_settings_share(const unsigned int* ptrs);
void bind_media_share(const unsigned int* ptrs);
void bind_movex_share(const unsigned int* ptrs);
void bind_parts_share(const unsigned int* ptrs);
void bind_roster_share(const unsigned int* ptrs);
void bind_rumble_share(const unsigned int* ptrs);
void bind_save_share(const unsigned int* ptrs);
void bind_skel_pal_share(const unsigned int* ptrs);
void bind_slots_share(const unsigned int* ptrs);
void bind_story_rt_share(const unsigned int* ptrs);
void bind_story_share(const unsigned int* ptrs);
void bind_teams_share(const unsigned int* ptrs);
void bind_tm_rt_share(const unsigned int* ptrs);
void bind_tron_share(const unsigned int* ptrs);
void bind_var_share(const unsigned int* ptrs);
void gameplay_mark_shared();

} // namespace native
