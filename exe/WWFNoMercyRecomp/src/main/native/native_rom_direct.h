// native_rom_direct.h -- Typed direct C++ overloads for raw-wrapper native functions.
// Lets native C++ callers invoke these functions directly without N64 register marshalling
// while preserving the recomp_context* entrypoints used by lifted.cpp.
#pragma once
#include "recomp.h"
#include "lift_mem.h"

namespace nm {

// Plain host mirror of nm::view::PlacementView (offsets 0x00..0x18).
struct MenuRowPlacement {
    f32 x;
    f32 y;
    f32 z;
    s32 angle_c;
    s32 angle_10;
    s32 angle_14;
    f32 word_18;
};

// Plain host mirror of nm::view::ALSynConfigView (offsets 0x00..0x20).
struct ALSynConfigHost {
    s32 max_vvoices;
    s32 max_pvoices;
    s32 max_updates;
    s32 max_fx_buses;
    s32 dma_proc;
    s32 heap;
    s32 output_rate;
    u8 fx_type;
    u32 fx_params;
};

// Plain host mirror of nm::view::SoundDriverConfigView (offsets 0x00..0x40).
struct SoundDriverConfigHost {
    s32 rom_off_flags;
    s32 voice_count;
    s32 scheduler;
    s32 voice_priority;
    s32 heap_base;
    s32 heap_size;
    s32 sample_bank_tbl;
    s32 sample_bank_wave;
    s32 sfx_bank;
    s32 cmd_ring_size;
    s32 max_updates;
    s32 output_rate;
    s32 cmd_list_size;
    s32 extra_samples;
    s32 dma_buf_count;
    s32 dma_buf_size;
    s32 alt_pi_handle;
};

}  // namespace nm

namespace native {

void orig_update_menu_row_host(P<void> row, s32 flags, nm::MenuRowPlacement* place, f32 scale, P<void> style);
void hooks_update_menu_row_host(P<void> row, s32 flags, nm::MenuRowPlacement* place, f32 scale, P<void> style);
void gam_place_and_draw_menu_row_host(P<void> row, const nm::MenuRowPlacement* place, s32 flags, s32 arg3, s32 arg4);
s32 brc_n_allocate_pvoice_host(u32* out_pv, s32 priority);
s32 ssd_n_al_syn_alloc_voice_host(P<void> voice, u16 priority, u16 fx_bus, u8 unity_pitch);
void caa_n_al_syn_new_host(const nm::ALSynConfigHost& cfg);
void eng_n_al_init_host(s32 globals, const nm::ALSynConfigHost& cfg);
void agm_create_audio_manager_host(const nm::SoundDriverConfigHost& settings, s32 fields, s32 flag);
void rom_init_sound_driver_host(const nm::SoundDriverConfigHost& cfg);
s32 eng_next_sample_time_host(s32 syn, u32* out_player);

// One typed overload per function, named for what the game's function does. Those taking a recomp_context*
// still need the caller's context.
void files_info(P<void> info, u32 file);
void rom_animate_intro_layers(s32 arg0);
s32 rom_build_frame(s32 arg0, s32 arg1, s32 arg2);
void rom_centre_draw_object_on_mesh(P<void> arg0);
void rom_draw_card_page_panel(P<P<void>> arg0);
s32 rom_draw_count_out_digit(P<void> arg0, f32 arg1, s32 arg2, s32 arg3);
void rom_draw_header_picture(P<P<s32>> arg0, u32 arg1, u32 arg2, s32 arg3);
void rom_draw_image_in_tiles_scaled(P<P<void>> arg0, s32 arg1, s32 arg2, s32 arg3, s32 arg4, s32 arg5, s32 arg6, s32 arg7, s32 arg8, s32 arg9);
void rom_draw_intro_feature_picture(P<P<void>> arg0, s32 arg1, s32 arg2);
void rom_draw_intro_picture_echo(P<P<void>> arg0, P<void> arg1);
s32 rom_draw_menu_picture_in_span(P<P<s32>> arg0, P<void> arg1, s32 arg2, s32 arg3, s32 arg4, s32 arg5);
void rom_draw_picture_script(P<P<s32>> arg0);
void rom_draw_picture_tiled(P<s32> arg0, s32 arg1, s32 arg2, s32 arg3, u32 arg4, s32 arg6, s32 arg7, s32 arg8, s32 arg9, s32 arg10, s32 arg11, f32 arg12, f32 arg13);
void rom_draw_scroll_bar(P<P<void>> arg0, s32 arg1, s32 arg2, s32 arg3, P<void> arg4, P<void> arg5);
void rom_draw_text_picture_fitted(P<s32> arg0, P<void> arg1, s32 arg2, s32 arg3, s32 arg4, u32 arg5);
void rom_draw_text_texture_stretched(P<s32> arg0, s32 arg1, s32 arg2, s32 arg3, s32 arg4, s32 arg5, s32 arg6, s32 arg7, s32 arg8, s32 arg9);
u32 rom_format_money(s32 arg0, u32 arg1);
void rom_format_price(s32 arg0, s32 arg1, s32 arg2);
void rom_gu_align_f(s32 arg0, f32 arg1, f32 arg2, f32 arg3, f32 arg4);
void rom_gu_look_at_f(s32 arg0, f32 arg1, f32 arg2, f32 arg3, f32 arg4, f32 arg5, f32 arg6, f32 arg7, f32 arg8, f32 arg9);
s32 rom_number_unit_suffix(s32 arg0);
void rom_build_symbol_text(P<void> arg0, s32 arg3);
s32 rom_palette_to_alpha_mask(P<void> arg0, s32 arg1);
void rom_slide_intro_layer(P<void> arg0, s32 arg1);
s32 rom_step_results_table_reveal(s32 arg0);
s32 rom_time_in_window(P<void> arg0, s32 arg1, s32 arg2, s32 arg3, s32 arg4);
s32 rom_write_place_text(s32 arg0, s32 arg1);
s32 rom_write_record_stats_text(s32 arg0, P<void> arg1, s32 arg2);
void rom_ai_choose_attack_kind_at_lying_target_direct(void);
s32 rom_directions_to_men_along_side(P<void> arg0, P<void> arg1);
s32 rom_find_channel_for_track(P<void> arg0, s32 arg1);
void rom_init_sound_driver(P<void> arg0);
void rom_list_objects_by_distance(s32 arg0, P<void> arg1);
void rom_place_effect_records(f32 arg0, f32 arg1, f32 arg2);
s32 rom_step_team_slot(s32 arg0, s32 arg1, s32 arg2, s32 arg3);
f32 rom_wrap_radians(f32 arg0);
void rom_copy_superstar_costume(s32 arg0, s32 arg1, s32 arg2, s32 arg3, P<void> arg4);
void rom_import_gb_superstar_as_c00(P<void> arg0, s32 arg1, P<void> arg2);
void rom_restore_editor_parts(s32 arg0, s32 arg1, s32 arg2, s32 arg3);
s32 rom_story_championship_percent_seen(s32 arg0);
s32 rom_story_node_chapter(s32 arg0);
void rom_sum_move_tally(P<void> arg0, P<s32> arg1, P<s32> arg2);
void rom_draw_bracket_entrant_plate(P<s32> arg0, P<void> arg1, P<void> arg2, s32 arg3, u32 arg4);
s32 rom_after_match_next_screen(s32 arg0, s32 arg1, s32 arg2, s32 arg3, s32 arg4);
s32 rom_give_wrestler_object(P<void> arg0, s32 arg1);
void rom_ai_pick_taunt_stick_direction(void);
s32 rom_simulate_match_result(void);
void rom_read_microsecond_clock(recomp_context* ctx);
s32 rom_pfs_get_status(u32 queue, s32 channel);
void rom_printf_integer_to_text(u32 pft, s8 type);
s32 rom_pfs_read_write_file(u32 pfs, s32 file_no, u8 flag, s32 offset, s32 size, u32 data_buf);
// These four take any arguments and do nothing.
template <class... Args> inline void rom_os_inval_dcache(Args&&...) {}
template <class... Args> inline void rom_os_set_compare(Args&&...) {}
template <class... Args> inline void rom_os_writeback_dcache(Args&&...) {}
template <class... Args> inline void rom_os_writeback_dcache_all(Args&&...) {}

}  // namespace native
