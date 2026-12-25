// native_rom_tournament_fx_save.cpp -- Clean native C++ tournament/league/bracket/story,
// scene effects/particles, flash/save/moveset packing, audio/synth, and wrestler ladder/dive
// helpers (Batch 80: 80 functions).
// Main groups: tournament, league and bracket page logic; story save and scene/entrance setup;
// front-end scene effects and particles; save-image, preset and moveset packing; menu row and
// text drawing helpers; and audio synth and wrestler ladder/dive helpers.

#include <cstdint>
#include "lift_call.h"
#include "lifted_overrides.h"
#include "native_rom_direct.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "nm_globals.h"
#include "native_direct_call.h"
#include "native_story_scene_slots.h"
#include "../arcade_name_art.h"

extern "C" {
void osVirtualToPhysical_recomp(uint8_t* rdram, recomp_context* ctx);
void func_80147A20(uint8_t* rdram, recomp_context* ctx); // bracket_match_points
}

namespace native {

// Local aliases for the emulated-memory addresses this file touches (types noted per entry).
namespace tfs_addr {
    constexpr u32 text_texture_total = nm::addr::text_texture_total;               // s32
    constexpr u32 ambient_sound_handle = nm::addr::ambient_sound_handle;             // s32
    constexpr u32 body_picture_kind_map = nm::addr::body_picture_kind_map;            // u8[]
    constexpr u32 body_picture_head_map_alt = nm::addr::body_picture_head_map_alt;        // u8[]
    constexpr u32 body_picture_head_map = nm::addr::body_picture_head_map;            // u8[]
    constexpr u32 body_picture_hair_map = nm::addr::body_picture_hair_map;            // u8[]
    constexpr u32 body_picture_hair_map_alt = nm::addr::body_picture_hair_map_alt;        // u8[]
    constexpr u32 body_picture_tables = nm::addr::body_picture_tables;              // s32[]
    constexpr u32 body_part_picture_lists = nm::addr::body_part_picture_lists;          // s32[]
    constexpr u32 descriptor_body_picture_parts = nm::addr::descriptor_body_picture_parts;    // base
    constexpr u32 backstage_piece_places = nm::addr::backstage_piece_places;           // s32[]
    constexpr u32 backstage_piece_places_y = nm::addr::backstage_piece_places_y;         // s32[]
    constexpr u32 backstage_piece_places_z = nm::addr::backstage_piece_places_z;         // s32[]
    constexpr u32 n_synth = nm::addr::n_synth;                          // P<void>
    constexpr u32 f64_16384 = nm::addr::f64_16384;                        // f64
    constexpr u32 f64_1_15 = nm::addr::f64_1_15;                         // f64
    constexpr u32 f64_0p5_6 = nm::addr::f64_0p5_6;                        // f64
    constexpr u32 f64_0p5_7 = nm::addr::f64_0p5_7;                        // f64
    constexpr u32 flash_header_last_page = nm::addr::flash_header_last_page;           // s16
    constexpr u32 flash_header_generation = nm::addr::flash_header_generation;          // s32
    constexpr u32 flash_write_buffer = nm::addr::flash_write_buffer;               // base
    constexpr u32 sound_handles = nm::addr::sound_handles;                    // s32[]
    constexpr u32 crowd_cue_rotating_handles = nm::addr::crowd_cue_rotating_handles;       // s32[]
    constexpr u32 backstage_break_piece_bones = nm::addr::backstage_break_piece_bones;      // base
    constexpr u32 backstage_break_piece_hidden = nm::addr::backstage_break_piece_hidden;     // u8[]
    constexpr u32 break_frame_count = nm::addr::break_frame_count;                // u32
    constexpr u32 break_phase = nm::addr::break_phase;                      // u16
    constexpr u32 sound_channel_count = nm::addr::sound_channel_count;              // s32
    constexpr u32 sound_channels = nm::addr::sound_channels;                   // s32
    constexpr u32 story_node = nm::addr::story_node;                       // u16
    constexpr u32 story_money = nm::addr::story_money;                      // s32
    constexpr u32 story_champion = nm::addr::story_champion;                   // u16[]
    constexpr u32 story_cast_costumes = nm::addr::story_cast_costumes;              // u8[]
    constexpr u32 story_chapter_men = nm::addr::story_chapter_men;                // base
    constexpr u32 animation_sound_events = nm::addr::animation_sound_events;           // s16
    constexpr u32 tournament_phase = nm::addr::tournament_phase;                 // s32
    constexpr u32 bracket_half_b = nm::addr::bracket_half_b;                   // s32
    constexpr u32 bracket_half_a = nm::addr::bracket_half_a;                   // s32
    constexpr u32 result_reveal_phase = nm::addr::result_reveal_phase;              // s32
    constexpr u32 result_reveal_progress = nm::addr::result_reveal_progress;           // s32
    constexpr u32 bracket_match = nm::addr::bracket_match;                    // s32
    constexpr u32 tournament_current_match_record = nm::addr::tournament_current_match_record;  // s32
    constexpr u32 titles = nm::addr::title_records;                           // base (stride 0x34)
    constexpr u32 tournament_match_records = nm::addr::tournament_match_records;         // u8[]
    constexpr u32 bracket_match_entrant_a = nm::addr::bracket_match_entrant_a;          // s8[]
    constexpr u32 bracket_match_entrant_b = nm::addr::bracket_match_entrant_b;          // s8[]
    constexpr u32 entrant_count = nm::addr::entrant_count;                    // s16
    constexpr u32 bracket_entrant_a = nm::addr::bracket_entrant_a;                // s16
    constexpr u32 bracket_entrant_b = nm::addr::bracket_entrant_b;                // s16
    constexpr u32 pak_pif_buffer = nm::addr::pak_pif_buffer;                   // base
    constexpr u32 card = nm::addr::card;                             // s8
    constexpr u32 entrant_ids = nm::addr::entrant_ids;                      // u16[]
    constexpr u32 card_presets_dst = nm::addr::card_entries;                 // base
    constexpr u32 letterbox_bar_edges = nm::addr::letterbox_bar_edges;              // u8[]
    constexpr u32 costume_save_bit_width_0 = nm::addr::costume_save_bit_width_0;         // u8
    constexpr u32 costume_save_bit_width_1 = nm::addr::costume_save_bit_width_1;         // u8
    constexpr u32 costume_save_bit_width_2 = nm::addr::costume_save_bit_width_2;         // u8
    constexpr u32 costume_save_bit_width_3 = nm::addr::costume_save_bit_width_3;         // u8
    constexpr u32 save_image = nm::addr::save_image;                       // P<void>
    constexpr u32 moves_slots_without_marks = nm::addr::moves_slots_without_marks;        // u8[]
    constexpr u32 moveset_move_slot_widths = nm::addr::moveset_move_slot_widths;         // u8[] (stride 5)
    constexpr u32 slot_choice_lists = nm::addr::slot_choice_lists;                // P<u16>
    constexpr u32 story_substitute_ids = nm::addr::story_substitute_ids;             // u16[] (stride 4)
    constexpr u32 story_substitute_replacements = nm::addr::story_substitute_replacements;    // u16[] (stride 4)
    constexpr u32 scene_cast_values = nm::addr::scene_cast_values;                // s32
    constexpr u32 scene_cast_value_1 = nm::addr::scene_cast_value_1;               // s32
    constexpr u32 choice_list_kept_choice = nm::addr::choice_list_kept_choice;          // u16[]
    constexpr u32 sprite_cache = nm::addr::sprite_cache_entries;                     // base (stride 0x10)
    constexpr u32 sprite_cache_pictures = nm::addr::sprite_cache_pictures;            // base (stride 0x10)
    constexpr u32 sprite_cache_keeps = nm::addr::sprite_cache_keeps;               // s32[] (stride 0x10)
    constexpr u32 effect_particles_init_arg = nm::addr::front_end_root_bone;        // base
    constexpr u32 effect_group = nm::addr::effect_group;                     // s32
    constexpr u32 light_colour_red = nm::addr::light_colour_red;                 // s16
    constexpr u32 light_colour_green = nm::addr::light_colour_green;               // s16
    constexpr u32 light_colour_blue = nm::addr::light_colour_blue;                // s16
    constexpr u32 light_colour_excess = nm::addr::light_colour_excess;              // u16
    constexpr u32 actor_mode = nm::addr::actor_mode;                       // s32
    constexpr u32 scene_effects_extra_0 = nm::addr::entrance_stream_extra_flag;            // s32
    constexpr u32 streamed_picture_buffer = nm::addr::streamed_picture_buffer;          // s32
    constexpr u32 vs_backdrop_tile_files = nm::addr::vs_backdrop_tile_files;           // s32[] (stride 0x10)
    constexpr u32 vs_backdrop_tile_pictures = nm::addr::vs_backdrop_tile_pictures;        // s32[] (stride 0x10)
    constexpr u32 front_end_level = nm::addr::front_end_level;                  // s32
    constexpr u32 vs_tile_buffer = nm::addr::vs_tile_buffer;                   // s32
    constexpr u32 slot_lists = nm::addr::slot_lists;                       // s32
    constexpr u32 entrance_walk_path = nm::addr::entrance_walk_path;               // s32
    constexpr u32 entrance_walk_direction = nm::addr::entrance_walk_direction;          // s32
    constexpr u32 entrance_walk_step_count = nm::addr::entrance_walk_word_2;         // s32
    constexpr u32 entrance_walk_extra = nm::addr::entrance_walk_word_3;              // s32
    constexpr u32 scene_effects_extra_1 = nm::addr::frontend_screen_bone_state;            // s32
    constexpr u32 actor_modes = nm::addr::actor_modes;                      // s32
    constexpr u32 actor_mode_1 = nm::addr::actor_mode_1;                     // s32
    constexpr u32 actor_mode_2 = nm::addr::actor_mode_2;                     // s32
    constexpr u32 actor_mode_3 = nm::addr::actor_mode_3;                     // s32
    constexpr u32 scene_arena = nm::addr::scene_arena;                      // s32
    constexpr u32 button_row_label_set = nm::addr::button_row_label_set;             // u16
    constexpr u32 actor_marks = nm::addr::actor_marks;                      // s32
    constexpr u32 actor_mark_1 = nm::addr::actor_mark_1;                     // s32
    constexpr u32 entrance_special_walk_paths = nm::addr::entrance_special_walk_paths;      // u8[]
    constexpr u32 entrance_walk_superstar_list = nm::addr::entrance_walk_superstar_list;     // s32[] (stride 8)
    constexpr u32 entrance_walk_superstar_list_path = nm::addr::entrance_walk_superstar_list_path;// s32[] (stride 8)
    constexpr u32 scene_effects_default_emitter = nm::addr::scene_effects_default_emitter;    // base
    constexpr u32 scene_effects_bank = nm::addr::scene_effects_bank;               // s32
    constexpr u32 f64_0p01745327777777778_3 = nm::addr::f64_0p01745327777777778_3;        // f64
    constexpr u32 f64_144 = nm::addr::f64_144;                          // f64
    constexpr u32 entering_entrant = nm::addr::entering_entrant;                 // s32
    constexpr u32 frame_picture = nm::addr::frame_picture;                    // u16
    constexpr u32 menu_empty_text = nm::addr::menu_empty_text;                  // base
    constexpr u32 effect_particles = nm::addr::effect_particles;                 // base (stride 0x178)
    constexpr u32 menu_row_styles = nm::addr::menu_row_styles;                  // base (stride 0xC)
    constexpr u32 menu_row_style_61 = nm::addr::menu_row_style_61;                // base
    constexpr u32 menu_row_style_76 = nm::addr::menu_row_style_76;                // base
    constexpr u32 weight_special_formats = nm::addr::weight_special_formats;           // s32[4]
    constexpr u32 text_pct_dlbs = nm::addr::text_pct_dlbs;                    // char[]
    constexpr u32 text_weight_dashes = nm::addr::text_weight_dashes;               // char[]
    constexpr u32 object_bump_body_points = nm::addr::object_bump_body_points;          // s8[]
    constexpr u32 row_kind_75_pic_table = nm::addr::f64_0p5_24;            // u16[]
    constexpr u32 effect_particle_emitter = nm::addr::effect_particle_emitter;          // s32
    constexpr u32 scene_effects_state = nm::addr::scene_effects_state;              // s32
    constexpr u32 f64_100_3 = nm::addr::f64_100_3;                        // f64
    constexpr u32 f64_350 = nm::addr::f64_350;                          // f64
    constexpr u32 button_row_label_sets = nm::addr::button_row_label_sets;            // u16[]
    constexpr u32 button_row_label_sets_high = nm::addr::button_row_label_sets_high;       // u16[]
    constexpr u32 data_page_tab_row_labels = nm::addr::data_page_tab_row_labels;         // u16[]
    constexpr u32 effect_records_base = nm::addr::superstar_select_step;              // P<void>[] (stride 0xF4)
    constexpr u32 effect_records_timer = nm::addr::effect_records_timer;             // s16[] (stride 0xF4)
    constexpr u32 preview_anim_states = nm::addr::preview_anim_states;              // s16[]
    constexpr u32 preview_anim_one_short = nm::addr::preview_anim_one_short;           // s8
    constexpr u32 pak_page_step = nm::addr::pak_page_step;                    // s32
    constexpr u32 f64_1p25_6 = nm::addr::f64_1p25_6;                       // f64
    constexpr u32 effect_record_count = nm::addr::effect_record_count;              // s16
    constexpr u32 effect_group_set = nm::addr::effect_group_set;                 // s16
    constexpr u32 effect_texture_files = nm::addr::effect_texture_files;             // s16[16]
    constexpr u32 effect_texture_use_order = nm::addr::effect_texture_use_order;         // s16[16]
    constexpr u32 player_hud_source_pictures = nm::addr::player_hud_source_pictures;       // s32[]
    constexpr u32 card_presets = nm::addr::card_presets;                     // u8[]
    constexpr u32 card_preset_subtitle = nm::addr::card_preset_subtitle;             // u8[]
    constexpr u32 card_venue = nm::addr::card_venue;                       // u8[]
    constexpr u32 card_match_count = nm::addr::card_match_count;                 // u8[]
    constexpr u32 keyboard_grid_column = nm::addr::keyboard_grid_column;             // s32
    constexpr u32 keyboard_grid_row = nm::addr::keyboard_grid_row;                // s32
    constexpr u32 entrant_swap_row_x = nm::addr::entrant_swap_row_x;               // s32
    constexpr u32 entrant_swap_target_y = nm::addr::entrant_swap_target_y;            // s32
    constexpr u32 page_word_a = nm::addr::page_word_a;                      // s32
    constexpr u32 page_word_b = nm::addr::page_word_b;                      // s32
    constexpr u32 field_label = nm::addr::field_label;                      // s32
    constexpr u32 keyboard_mode = nm::addr::keyboard_mode;                    // s32
    constexpr u32 menu_vertex_cursor = nm::addr::menu_vertex_cursor;               // s32
    constexpr u32 screen_history_count = nm::addr::screen_history_count;             // s16
    constexpr u32 bracket_cursor = nm::addr::bracket_cursor;                   // s16
    constexpr u32 bracket_widgets = nm::addr::bracket_widgets;                  // P<void>
    constexpr u32 data_page_cursor = nm::addr::data_page_cursor;                 // s16
    constexpr u32 data_page_rows = nm::addr::data_page_rows;                   // P<void>
    constexpr u32 card_page_cursor = nm::addr::card_page_cursor;                 // s16
    constexpr u32 card_screen_rows = nm::addr::card_screen_rows;                 // P<void>
    constexpr u32 options_screen_rows = nm::addr::options_screen_rows;              // s32
    constexpr u32 measure_whole_cursor = nm::addr::measure_whole_cursor;             // s32
    constexpr u32 measure_tenths_cursor = nm::addr::measure_tenths_cursor;            // s32
    constexpr u32 match_objects = nm::addr::match_objects;                    // base (stride 0xB4)
    constexpr u32 backstage_intact_bits = nm::addr::backstage_intact_bits;            // u8
    constexpr u32 player_hud_slots = nm::addr::player_hud_slots;                 // u8[]
    constexpr u32 hud_player_picture_copies = nm::addr::hud_player_picture_copies;        // s32[]
    constexpr u32 control_histories = nm::addr::control_histories;                // base (stride 0x38)
    constexpr u32 wrestlers = nm::addr::wrestler_records;                        // base (stride 0x358)
    constexpr u32 model_slot_picture_blocks = nm::addr::model_slot_picture_blocks;        // s32[] (stride 8)
    constexpr u32 model_slot_picture_blocks_second = nm::addr::model_slot_picture_blocks_second; // s32[] (stride 8)
    constexpr u32 match_slot_superstars = nm::addr::match_slot_superstars;            // s32[]
    constexpr u32 match_slot_superstar_1 = nm::addr::match_slot_superstar_1;           // s32
    constexpr u32 match_slot_superstar_2 = nm::addr::match_slot_superstar_2;           // s32
    constexpr u32 model_slot_head_part_picture = nm::addr::model_slot_head_part_picture;     // s32[] (stride 0x5B0)
    constexpr u32 match_slot_costumes = nm::addr::match_slot_costumes;              // s32[]
} // namespace tfs_addr

// Upper 16 bits of an address rounded for a signed low half (the MIPS %hi relocation value).
static inline s32 tfs_hi(u32 a) {
    return (s32)((a + 0x8000u) & 0xFFFF0000u);
}

// func_801458B4 (head_to_head_result)
// If the match result slot is still empty, records which of a/b ranks first (1 or 2, swapped
// by flag) and returns 1; otherwise returns 0.
s32 tfs_head_to_head_result_host(const u16* results, s32 a, s32 b, s32 flag) {
    if (results == nullptr || results[0] != 0u) {
        return 0;
    }
    u16 val;
    if (a < b) {
        val = (flag != 0) ? 2U : 1U;
    } else {
        val = (flag == 0) ? 2U : 1U;
    }
    const_cast<u16*>(results)[0] = val;
    return 1;
}

s32 tfs_head_to_head_result(s32 results, s32 a, s32 b, s32 flag) {
    u16 entry = *P<u16>(static_cast<u32>(results));
    s32 changed = tfs_head_to_head_result_host(&entry, a, b, flag);
    if (changed != 0) {
        *P<u16>(static_cast<u32>(results)) = entry;
    }
    return changed;
}

// func_80010800 (palette_channel_to_ia16)
// Converts a 16-colour palette in place to intensity/alpha entries taken from one colour channel
// (0 = red, 1 = green, other = blue), brightening the intensity with a squared curve.
void tfs_palette_channel_to_ia16(P<u16> palette, s32 channel) {
    u32 ch = (u32)(channel & 0xFF);
    u32 p = (u32)palette;
    for (u32 i = 0; i < 0x10U; i++, p += 2) {
        u16 raw = *P<u16>(p);
        u32 comp;
        if (ch == 1U) {
            comp = (u32)raw >> 3;
        } else if (ch == 0U) {
            comp = (u32)raw >> 8;
        } else {
            comp = (u32)raw * 4U;
        }
        s32 intensity = (s32)(comp & 0xF8U);
        s32 alpha = intensity;
        if (intensity & 0xFFFF) {
            alpha = intensity + 7;
            s32 inv = 0xFF - intensity;
            intensity = 0xFF - (s32)(((u32)((inv * inv) & 0xFFFF)) >> 8);
        }
        *P<u16>(p) = (u16)(intensity | (alpha << 8));
    }
}

// func_800172D4 (run_model_look_event)
// Handles a model look event: 1 and 2 start a fade in/out, 3 and 4 copy one of the slot's two
// saved head pictures back onto the head part. Other events are ignored.
void tfs_run_model_look_event(s32 slot, s32 event) {
    s32 ev = (s32)(s16)event;
    if (ev == 1) {
        native::wrs_set_slot_fade(0, 0.25f, 1);
        return;
    }
    if (ev == 2) {
        native::wrs_set_slot_fade(0, -0.25f, 1);
        return;
    }
    s32 sl = (s32)(s16)slot;
    s32 src = 0;
    if (ev == 3) {
        src = *P<s32>(tfs_addr::model_slot_picture_blocks_second + (u32)(sl * 8));
    } else if (ev == 4) {
        src = *P<s32>(tfs_addr::model_slot_picture_blocks + (u32)(sl * 8));
    } else {
        return;
    }
    if (src != 0) {
        s32 dst = *P<s32>(tfs_addr::model_slot_head_part_picture + (u32)(sl * 0x5B0));
        native::mem_copy_memory(src, dst, 0x808);
    }
}

// func_8001EFB0 (reset_backstage_break_pieces)
// Puts the nine breakable backstage pieces back at their rest positions, unrotated and visible,
// and resets the break phase and frame counter.
void tfs_reset_backstage_break_pieces(void) {
    u32 node = tfs_addr::backstage_break_piece_bones;
    u32 hidden = tfs_addr::backstage_break_piece_hidden;
    u32 off = 0;
    for (u32 piece = 0; piece < 9U; piece++, node += 0xDC, hidden += 0xDC, off += 0xC) {
        s32 mtx = (s32)(node + 0x1C);
        native::agm_make_rotation_xyz(mtx, 0.0f, 0.0f, 0.0f);
        native::math_mtx_set_translation(mtx, *P<s32>(tfs_addr::backstage_piece_places + off), *P<s32>(tfs_addr::backstage_piece_places_y + off), *P<s32>(tfs_addr::backstage_piece_places_z + off));
        *P<u8>(hidden) &= 0x7FU;
    }
    *P<s16>(tfs_addr::break_phase) = 0;
    *P<s32>(tfs_addr::break_frame_count) = 0;
}

// func_800DA2EC (set_up_front_end_models)
// Prepares the front end's 3D scene: animation streams, scene actors, match object models and
// up to eight hidden wrestler slot models, plus the arena when a venue mode is set.
void tfs_set_up_front_end_models(void) {
    const s32 saved_slots = nm::state::tier1().six_man.active_slot_count;
    const s32 fe_slots = (saved_slots > native::kStorySceneMaxSlots) ? saved_slots : native::kStorySceneMaxSlots;
    nm::state::tier1().six_man.active_slot_count = fe_slots;
    native::scene_ext_state().fe_model_slots = fe_slots;
    native::agm_init_animation_streams();
    *P<s16>(tfs_addr::animation_sound_events) = 0;
    native::ssd_allocate_scene_actors();
    native::cfg_load_match_object_models();
    for (s32 slot = 0; slot < fe_slots; slot++) {
        native::maf_build_slot_model(slot, 0, 0);
        native::skel_show(slot, 0x80);
    }
    nm::state::tier1().six_man.active_slot_count = saved_slots;
    if (nm::venue_mode() != 0) {
        native::arena_build_entry((s32)nm::venue());
    }
    native::ui_set_colour_mode(1);
    native::scene_show_arena(0);
}

// func_800E430C (load_presets_from_save)
// Loads the card presets from the save image: two 7-bit packed names, three preset bytes, and
// for each of the 15 entries its header byte, rules and packed preset.
void tfs_load_presets_from_save(s32 names) {
    u32 img = (u32)*P<P<void>>(tfs_addr::save_image);
    native::mem_zero_bytes(names, 0x36);
    nm::state::zero_presets(15u);
    native::chs_unpack_text_7bit(names, (s32)(img + 0x6E60), 0x14);
    native::chs_unpack_text_7bit(P<s8>(names + 0x16), (s32)(img + 0x6E72), 0x14);

    nm::view::PresetNames3View(names).b2c() = nm::view::SaveImageView(img).preset_byte_0();
    nm::view::PresetNames3View(names).b2d() = nm::view::SaveImageView(img).preset_byte_1();
    nm::view::PresetNames3View(names).b2e() = nm::view::SaveImageView(img).preset_byte_2();

    u32 saved = img + 0x6E84;
    u32 preset = tfs_addr::card_presets_dst;
    for (s32 i = 0; i < 0xF; i++, saved += 0xE, preset += 0x22) {
        nm::view::PresetRecordView(preset).title_slot_u() = static_cast<u8>(*P<u8>(saved));
        native::qcs_unpack_rules((s32)(saved + 0xA), (s32)(preset + 0xF));
        native::ama_unpack_preset((s32)(saved + 1), (s32)preset);
    }
}

// func_800E86EC (slot_ko_blood_bits)
// Returns 0x6000 if the move slot has an animation and is not in the list of slots without
// marks; otherwise 0.
s32 tfs_slot_ko_blood_bits(s32 slot) {
    if (native::wrs_slot_choice_animation(slot, -1) == 0) {
        return 0;
    }
    u32 p = tfs_addr::moves_slots_without_marks;
    for (;;) {
        u8 listed = *P<u8>(p);
        if (listed == 0) {
            return 0x6000;
        }
        if ((s32)listed == slot) {
            return 0;
        }
        p += 1;
    }
}

// func_800EB9C0 (shuffle_words)
// Shuffles an array of 32-bit words with 'count' random swaps.
void tfs_shuffle_words_host(s32* words, s32 count) {
    if (count <= 0) {
        return;
    }
    for (s32 swaps = 0; swaps < count; swaps++) {
        s32 r1 = native::math_next_random();
        s32 r2 = native::math_next_random();
        s32 a = LIFT_REM(r1, count);
        s32 b = LIFT_REM(r2, count);
        s32 tmp = words[a];
        words[a] = words[b];
        words[b] = tmp;
    }
}

void tfs_shuffle_words(s32 words, s32 count) {
    if (count <= 0) {
        return;
    }
    for (s32 swaps = 0; swaps < count; swaps++) {
        s32 r1 = native::math_next_random();
        s32 r2 = native::math_next_random();
        u32 a = (u32)words + (u32)(LIFT_REM(r1, count) * 4);
        u32 b = (u32)words + (u32)(LIFT_REM(r2, count) * 4);
        s32 tmp = *P<s32>(a);
        *P<s32>(a) = *P<s32>(b);
        *P<s32>(b) = tmp;
    }
}

// func_800EBA98 (shuffle_bytes)
// Shuffles an array of bytes with 'count' random swaps.
void tfs_shuffle_bytes_host(u8* bytes, s32 count) {
    if (count <= 0) {
        return;
    }
    for (s32 swaps = 0; swaps < count; swaps++) {
        s32 r1 = native::math_next_random();
        s32 a = LIFT_REM(r1, count);
        s32 r2 = native::math_next_random();
        s32 b = LIFT_REM(r2, count);
        u8 tmp = bytes[a];
        bytes[a] = bytes[b];
        bytes[b] = tmp;
    }
}

void tfs_shuffle_bytes(s32 bytes, s32 count) {
    if (count <= 0) {
        return;
    }
    for (s32 swaps = 0; swaps < count; swaps++) {
        s32 r1 = native::math_next_random();
        u32 a = (u32)bytes + (u32)LIFT_REM(r1, count);
        s32 r2 = native::math_next_random();
        u32 b = (u32)bytes + (u32)LIFT_REM(r2, count);
        u8 tmp = *P<u8>(a);
        *P<u8>(a) = *P<u8>(b);
        *P<u8>(b) = tmp;
    }
}

// func_800ECFFC (save_story_progress)
// Writes the current story state (node, cast with costumes, money, chapter data, nodes seen)
// into the saved story record and saves immediately.
void tfs_save_story_progress(void) {
    s32 rec = native::save_saved_story_record();
    u32 r = (u32)rec;
    *P<u16>(r) = *P<u16>(tfs_addr::story_node);
    for (s32 i = 0; i < 8; i++) {
        u16 champ = *P<u16>(tfs_addr::story_champion + (u32)(i * 2));
        u8 costume = *P<u8>(tfs_addr::story_cast_costumes + (u32)i);
        *P<s16>(r + 2 + (u32)(i * 2)) = (s16)((champ & 0xFFFU) | ((u32)costume << 0xC));
    }
    nm::view::StorySaveTextRecView(r).word_12_s() = (s16)*P<s32>(tfs_addr::story_money);
    native::mem_copy_memory((s32)tfs_addr::story_chapter_men, rec + 0x14, 0x64);
    native::mem_copy_memory((s32)(tfs_addr::story_money + 0x2C), rec + 0x78, 0x10);
    native::mem_copy_memory((s32)(tfs_addr::story_money + 0xA4), rec + 0x88, 0xA);
    native::mem_copy_memory((s32)(tfs_addr::story_money + 0xAE), rec + 0x92, 0x31);
    native::save_write_now();
}

// func_801099A8 (pick_entrance_path_by_superstar)
// Chooses the entrance walk path for the entering superstar from the special-path list
// (default index 0) and resets the walk step count, direction and extra word.
void tfs_pick_entrance_path_by_superstar(void) {
    s32 entrant = *P<s32>(tfs_addr::entering_entrant);
    s32 sup = *P<s32>(tfs_addr::match_slot_superstars + (u32)(entrant * 4));
    s32 index = 0;
    for (s32 i = 0; i < 6; i++) {
        if (*P<s32>(tfs_addr::entrance_walk_superstar_list + (u32)(i * 8)) == sup) {
            index = *P<s32>(tfs_addr::entrance_walk_superstar_list_path + (u32)(i * 8));
            break;
        }
    }
    u8 path = *P<u8>(tfs_addr::entrance_special_walk_paths + (u32)index);
    *P<s32>(tfs_addr::entrance_walk_step_count) = 0x1E;
    *P<s32>(tfs_addr::entrance_walk_direction) = -1;
    *P<s32>(tfs_addr::entrance_walk_extra) = -1;
    *P<s32>(tfs_addr::entrance_walk_path) = (s32)path;
}

// func_80109EA8 (map_move_query)
// Runs a stage taunt query and maps the result through a (key, value) table; the terminating
// key-0 entry supplies the default.
u32 tfs_map_move_query(s32 id, s32 query, P<u16> table) {
    s32 val = native::entrance_stage_taunt_query(id, query);
    u32 cur = (u32)table;
    for (;;) {
        u16 key = *P<u16>(cur);
        if (key == 0 || (s32)key == val) {
            return (u32)nm::view::SceneTextRecView(cur).w2();
        }
        cur += 4;
    }
}

// func_80120530 (draw_row_kind_75)
// Draws a kind-0x75 row: loads rows of the picture chosen by the row's kind data and draws them
// as one of two quads depending on bit 0 of the label.
void tfs_draw_row_kind_75(P<P<void>> display_list, P<void> row) {
    u32 gfx = *P<u32>(display_list.a);
    u32 r = (u32)row;
    u16 kind_data = nm::view::MenuRowView(r).kind_data();

    nm::view::GfxView(gfx).w0() = (s32)0xFC5196A3U;
    nm::view::GfxView(gfx).w1() = 0x112CFE7F;
    gfx += 0x8u;

    u16 pic_id = *P<u16>(tfs_addr::row_kind_75_pic_table + (u32)((kind_data >> 1) & 6U));
    native::brc_load_menu_picture_rows_dl(gfx, (s32)((kind_data & 3U) << 6), 0x40, (s32)pic_id);

    if (nm::view::MenuRowView(r).label() & 1U) {
        nm::view::GfxView(gfx).w0() = 0x07000206;
        nm::view::GfxView(gfx).w1() = 0x604;
    } else {
        nm::view::GfxView(gfx).w0() = 0x07080A0E;
        nm::view::GfxView(gfx).w1() = 0x80E0C;
    }
    *display_list = P<void>(gfx + 0x8u);
}

// func_801264E8 (draw_bracket_final_plates)
// Draws the two entrant plates of the bracket's final match, highlighting them when 'match' is
// the final.
void tfs_draw_bracket_final_plates(P<s32> arg0, s32 menu_row, s32 match, s32 flags) {
    s16 points[6]{};

    u8 ec_lo = nm::view::CharPairView(tfs_addr::entrant_count).c1();
    native::gce_bracket_match_points_native(P<void>((s32)tfs_addr::tournament_phase), (s32)(s8)(ec_lo - 4), points, flags);
    s32 ec_m2 = (s32)*P<s16>(tfs_addr::entrant_count) - 2;
    s8 ent_a = *P<s8>(tfs_addr::bracket_match_entrant_a + (u32)(ec_m2 * 8));
    native::rom_draw_bracket_entrant_plate_xy(arg0, P<void>((u32)menu_row), points[4], points[5], (s32)ent_a, static_cast<u32>(flags | ((match == ec_m2) << 8)));

    u8 ec_lo2 = nm::view::CharPairView(tfs_addr::entrant_count).c1();
    native::gce_bracket_match_points_native(P<void>((s32)tfs_addr::tournament_phase), (s32)(s8)(ec_lo2 - 3), points, 0);
    s32 ec_m2_b = (s32)*P<s16>(tfs_addr::entrant_count) - 2;
    s8 ent_b = *P<s8>(tfs_addr::bracket_match_entrant_b + (u32)(ec_m2_b * 8));
    native::rom_draw_bracket_entrant_plate_xy(arg0, P<void>((u32)menu_row), points[4], points[5], (s32)ent_b, static_cast<u32>(flags | ((match == ec_m2_b) << 8)));
}

// func_8012C6BC (preview_animation_done)
// Returns 1 when a preview actor's animation has reached its last frame (one frame early if the
// one-short flag was set, or after 10 frames in preview state 1). Always 0 while actor 0 is in
// state 0x1C. Clears the one-short flag.
s32 tfs_preview_animation_done(P<void> editor, s32 actor) {
    if (*P<s16>(tfs_addr::preview_anim_states) == 0x1C) {
        return 0;
    }
    u8 one_short = *P<u8>(tfs_addr::preview_anim_one_short);
    s16 state = *P<s16>(tfs_addr::preview_anim_states + (u32)(actor * 2));
    *P<u8>(tfs_addr::preview_anim_one_short) = 0U;

    u32 actors = (u32)static_cast<s32>(nm::view::EditorStateView(editor).actors());
    u32 rec = actors + (u32)(actor * 0x318);
    if (state == 1 && nm::view::SceneActorView(rec).frame() >= 0xA) {
        return 1;
    }
    s32 cur_frame = (s32)nm::view::SceneActorView(rec).frame();
    s32 total = (s32)(s16)native::movex_anim_frames((s32)nm::view::SceneActorView(rec).animation());
    return (cur_frame >= (total - (one_short != 0))) ? 1 : 0;
}

// func_8012EC60 (set_button_row_labels)
// Applies a set of three button-row labels to the bracket, options or card screen (chosen by
// the set number); a zero label hides its row.
void tfs_set_button_row_labels(s32 set) {
    *P<s16>(tfs_addr::button_row_label_set) = (s16)set;
    u32 labels;
    u32 first_row;
    if (set & 0x80) {
        labels = tfs_addr::button_row_label_sets_high + (u32)((set & 0x7F) * 6);
        first_row = static_cast<u32>(nm::bracket_widgets()) + 0xAA0;
    } else {
        labels = tfs_addr::button_row_label_sets + (u32)((set & 0x7F) * 6);
        if (set >= 0x10 && set < 0x12) {
            first_row = static_cast<u32>(nm::options_screen_rows()) + 0x440;
        } else {
            first_row = static_cast<u32>(nm::card_screen_rows()) + 0x4C8;
        }
    }
    u32 row_flags = first_row + 0x4A;
    for (s32 i = 0; i < 3; i++, row_flags += 0x88, labels += 2) {
        u16 lbl = *P<u16>(labels);
        if (lbl != 0) {
            *P<u16>(row_flags) = (u16)(*P<u16>(row_flags) & 0xFFF0U);
            nm::view::RowFlagsTailView(row_flags).label() = lbl;
        } else {
            *P<u16>(row_flags) = (u16)(*P<u16>(row_flags) | 2U);
        }
    }
}

// func_80133278 (pak_page_back)
// Leaves a pak page: once the old widgets are gone, rebuilds the page frame widgets, slides the
// frame pieces back in and returns the editor to the page's back page.
void tfs_pak_page_back(P<void> editor) {
    u32 ed = (u32)editor;
    nm::view::EditorStateView(ed).actor_draw_flags() = 0x80;
    s32 gone = native::awa_wait_menu_widgets_gone() & 0xFF;
    if (gone == 0) {
        return;
    }
    native::htm_build_page_frame_widgets(0);
    native::gwm_menu_widget_command(0, 0, 0x10, 0xA, 0x64, 0);
    native::gwm_menu_widget_command(0, 0, 0, 0, 0, 0);
    native::gwm_menu_widget_command(0, 8, 0, 0, -0x64, 1);
    native::gwm_menu_widget_command(0, 0x37, 0, 0x8000, -0x64, 0);
    native::gwm_menu_widget_command(0, 4, 0, 0, -0x64, 0);
    native::gwm_menu_widget_command(0, 5, 0, 0x8000, -0x64, 0);
    native::gwm_menu_widget_command(0, 6, 0, 0x8000, -0x64, 0);
    native::gwm_menu_widget_command(0, 7, 0, 0x8000, -0x64, 0);

    u32 page = (u32)nm::view::EditorStateView(ed).page();
    s32 back_page = nm::view::EditorPageView(page).back_page();
    *P<s32>(tfs_addr::pak_page_step) = 0;
    nm::view::EditorStateView(ed).page() = back_page;
}

// func_80139B48 (set_card_progress_buttons)
// Works out how far the current card has been set up (preset, venue, subtitle, matches) and
// re-enters the card screen with the cursor on the next step.
void tfs_set_card_progress_buttons(void) {
    u32 row = static_cast<u32>(nm::card_screen_rows()) + (u32)((s32)static_cast<s16>(nm::card_page_cursor()) * 0x88);
    nm::view::MenuRowView(row).flags() = (u16)(nm::view::MenuRowView(row).flags() & 0xFFF0U);

    s32 card_off = (s32)*P<s8>(tfs_addr::card) * 0x36;
    s32 cursor = 0;
    if (*P<u8>(tfs_addr::card_presets + (u32)card_off) != 0) {
        cursor = 1;
        if (*P<u8>(tfs_addr::card_venue + (u32)card_off) < 0xAU) {
            cursor = 2;
            if (*P<u8>(tfs_addr::card_preset_subtitle + (u32)card_off) != 0) {
                cursor = 3;
                if (*P<u8>(tfs_addr::card_match_count + (u32)card_off) != 0) {
                    native::tfs_set_button_row_labels(0x506);
                    cursor = 9;
                }
            }
        }
    }
    s16 hist = *P<s16>(tfs_addr::screen_history_count);
    if (hist > 0) {
        *P<s16>(tfs_addr::screen_history_count) = (s16)(hist - 1);
    }
    native::save_push_screen_history(0xF, cursor);
}

// func_8013C400 (show_data_page_title_panels)
// Sets up the data page's title panel rows, resets the page's cursor and keyboard state, and
// returns page 0xD.
s32 tfs_show_data_page_title_panels(void) {
    u32 rows = static_cast<u32>(nm::data_page_rows());
    u32 row8 = rows + 0x440;
    u32 def8 = (u32)nm::view::MenuRowView(row8).def();
    nm::view::MenuRowView(row8).kind_data() = 1;
    nm::view::MenuRowView(row8).list_top() = 0;
    nm::view::MenuRowView(row8).flags() = (u16)(nm::view::MenuRowView(row8).flags() | 1U);
    nm::view::MenuRowView(row8).style() = P<void>((s32)tfs_addr::menu_row_style_61);    nm::view::MenuRowView(row8).y() = (f32)nm::view::MenuRowDefView(def8).y();

    nm::view::MenuRowView(rows)[6].label_s() = 0x7A00;
    u32 row7 = rows + 7 * 0x88;
    nm::view::MenuRowView(row7).label() = 0x7A01;
    nm::view::MenuRowView(row7).kind_data() = 8;
    nm::view::MenuRowView(row7).flags() = (u16)(nm::view::MenuRowView(row7).flags() & 0xFFFBU);

    *P<s32>(tfs_addr::keyboard_grid_column) = 1;
    *P<s32>(tfs_addr::keyboard_mode) = -1;
    *P<s32>(tfs_addr::field_label) = -1;
    *P<s32>(tfs_addr::page_word_b) = -1;
    *P<s32>(tfs_addr::page_word_a) = -1;
    nm::data_page_cursor() = 0;
    *P<s32>(tfs_addr::entrant_swap_target_y) = 0;
    *P<s32>(tfs_addr::entrant_swap_row_x) = 0;
    *P<s32>(tfs_addr::keyboard_grid_row) = 0;
    return 0xD;
}

// func_801457E8 (count_head_to_head_losses)
// Tail fragment using the caller's live t2 as the result index: recounts each entrant group's
// head-to-head losses from the results table.
void tfs_count_head_to_head_losses(s32 results, P<s32> group) {
    s32 idx = 0;
    s32 ec = (s32)*P<s16>(tfs_addr::entrant_count);
    if (ec <= 0) {
        return;
    }
    u32 res_ptr = (u32)results + (u32)(idx * 2);
    u32 g = (u32)group;
    for (s32 i = 0; i < (s32)*P<s16>(tfs_addr::entrant_count); i++, g += 0x10) {
        nm::view::HeadToHeadGroupView(g).losses() = 0;
        for (s32 j = 0; j < (s32)*P<s16>(tfs_addr::entrant_count); j++) {
            if (idx >= 0) {
                s32 gv = *P<s32>(g);
                if ((gv < j && *P<u16>(res_ptr) == 2U) || (j < gv && *P<u16>(res_ptr) == 1U)) {
                    nm::view::HeadToHeadGroupView(g).losses() += 1;
                }
            }
        }
    }
}

// func_800279C4 (set_sound_tempo)
// Sets the tempo scale (clamped to 1..0x100, 0x80 = normal) on every channel owned by a sound
// handle; returns how many channels were changed.
s32 tfs_set_sound_tempo(s32 handle, s32 scale) {
    if (handle == 0) {
        return 0;
    }
    s32 s = scale;
    if (s <= 0) {
        s = 1;
    } else if (s >= 0x101) {
        s = 0x100;
    }
    s32 n = *P<s32>(tfs_addr::sound_channel_count);
    s32 count = 0;
    u32 ch = (u32)*P<s32>(tfs_addr::sound_channels);
    for (s32 i = 0; i < n; i++, ch += 0x13C) {
        if (nm::view::SoundChannelView(ch).handle() == handle) {
            u16 base = static_cast<u16>(nm::view::SoundChannelView(ch).base_tempo());
            count++;
            nm::view::SoundChannelView(ch).tempo_scale() = (s16)s;
            nm::view::SoundChannelView(ch).clock_step() = (s16)((s32)((u32)base * (u32)s) >> 7);
        }
    }
    return count;
}

// func_800308F0 (init_lpfilter)
// Initializes a low-pass filter record: clears its state and builds the coefficient table as
// successive powers of the halved cutoff value in 1.14 fixed point.
void tfs_init_lpfilter(P<void> lp) {
    u32 p = (u32)lp;
    s32 half0 = (s32)*P<s16>(p);
    nm::view::LpFilterRecView(p).w2c() = 1;
    s32 h = half0 >> 1;
    nm::view::LpFilterRecView(p).w2() = (s16)(0x4000 - h);
    for (s32 i = 7; i >= 0; i--) {
        *P<s16>(p + 8 + (u32)(i * 2)) = 0;
    }
    f64 scale = *P<f64>(tfs_addr::f64_16384);
    f64 ratio = (f64)(s32)(s16)h / scale;
    nm::view::LpFilterRecView(p).w18() = (s16)h;
    f64 cur = ratio;
    for (s32 i = 0; i < 7; i++) {
        cur *= ratio;
        *P<s16>(p + 0x1A + (u32)(i * 2)) = (s16)LIFT_TRUNC_W_D(cur * scale);
    }
}

// func_80037430 (cont_address_crc)
// Computes the 5-bit CRC that accompanies an 11-bit Controller Pak block address.
s32 tfs_cont_address_crc(s32 address) {
    s32 crc = 0;
    s32 addr16 = address & 0xFFFF;
    for (u32 bit = 0x400U; bit != 0; bit >>= 1) {
        crc *= 2;
        if (addr16 & (s32)bit) {
            if (crc & 0x20) {
                crc ^= 0x14;
            } else {
                crc += 1;
            }
        } else if (crc & 0x20) {
            crc ^= 0x15;
        }
    }
    for (s32 i = 0; i < 5; i++) {
        crc *= 2;
        if (crc & 0x20) {
            crc ^= 0x15;
        }
    }
    return crc & 0x1F;
}

// func_800DE058 (draw_letterbox_bars)
// Draws the top and bottom letterbox bars at the given opacity; the bar edges come from a table
// indexed by level / 256.
void tfs_draw_letterbox_bars(P<P<void>> display_list, s32 level) {
    u32 gfx = *P<u32>(display_list.a);

    nm::view::GfxView(gfx)[0].w0() = (s32)0xE7000000U;
    nm::view::GfxView(gfx)[0].w1() = 0;
    nm::view::GfxView(gfx)[1].w0() = (s32)0xFCFFFFFFU;
    nm::view::GfxView(gfx)[1].w1() = (s32)0xFFFDF6FBU;
    nm::view::GfxView(gfx)[2].w0() = (s32)0xFA000000U;
    nm::view::GfxView(gfx)[2].w1() = level & 0xFF;
    gfx += 0x18u;

    s32 rounded = (level < 0) ? (level + 0xFF) : level;
    u32 off = (u32)((rounded >> 8) * 2);
    native::hfs_draw_screen_rectangle_dl(gfx, 0, 0, 0x1DF, (s32)*P<u8>(tfs_addr::letterbox_bar_edges + off));
    native::hfs_draw_screen_rectangle_dl(gfx, 0, (s32)nm::view::CharPairView(tfs_addr::letterbox_bar_edges + off).c1(), 0x1DF, 0xEF);
    *display_list = P<void>(gfx);
}

// func_800DEA00 (copy_player_hud_picture)
// Copies the pixel data of a player's HUD source picture (file 0x348 sized) into that player's
// private copy.
void tfs_copy_player_hud_picture(s32 player) {
    const nm::FileInfo info = native::files_info_native(0x348u);

    u32 p_lo = (u32)(player & 0xFF);
    u32 byte_len = static_cast<u32>(info.size) - 8U;
    u8 hud_slot = *P<u8>(tfs_addr::player_hud_slots + p_lo * 0xCU);
    u32 src = (u32)*P<s32>(tfs_addr::player_hud_source_pictures + (u32)(((hud_slot >> 1) & 1u) * 8u)) + 8;
    u32 dst = (u32)*P<s32>(tfs_addr::hud_player_picture_copies + p_lo * 8U) + 8;
    u32 words = byte_len >> 2;
    for (u32 i = 0; i < words; i++, src += 4, dst += 4) {
        *P<s32>(dst) = *P<s32>(src);
    }
}

// func_800DF3BC (menu_text_picture)
// Returns the picture for a text id: negative ids come from the generated-text cache, others
// from the sprite cache. Bumps the entry's keep count; returns 0 if absent or still loading.
s32 tfs_menu_text_picture(s32 text, s32 style) {
    if (text == -1) {
        return 0;
    }
    s32 entry = (text < 0)
        ? native::awa_cached_text_picture(text, style & 0xFFFF)
        : native::files_sprite_cache_slot(text);
    if (entry == 0) {
        return 0;
    }
    const nm::view::SpriteCacheEntryView sc(static_cast<u32>(entry));
    if ((sc.flags() & 1) == 0) {
        s32 pic = static_cast<s32>(P<void>(sc.picture()).a);
        sc.keep() += 1;
        arcade_name_art_propagate_pic(text, pic);
        return pic;
    }
    return 0;
}

// func_800DF694 (age_sprite_cache)
// Ages all 128 sprite cache entries by one frame (keep count capped at 2), frees those that
// expire and then frees released text textures.
void tfs_age_sprite_cache(void) {
    *P<s32>(tfs_addr::text_texture_total) = 0;
    u32 entry = tfs_addr::sprite_cache;
    for (s32 i = 0; i < 0x80; i++, entry += 0x10) {
        const nm::view::SpriteCacheEntryView sc(entry);
        if (sc.file() != -1) {
            s32 na = sc.keep() - 1;
            if (na >= 3) {
                na = 2;
            }
            sc.keep() = na;
            if (na < 0) {
                native::ui_free_sprite_entry((s32)entry);
            }
        }
    }
    native::chs_free_released_text_textures();
}

// func_800E6540 (actor_looks_changed)
// Returns 1 if an actor's wanted looks differ from its built looks (20 three-byte parts plus the
// size). With with_part3 clear, part 3's first byte only counts when non-zero.
s32 tfs_actor_looks_changed(P<void> record, s32 with_part3) {
    u32 r = (u32)record;
    u32 a = r + 0x270;
    u32 b = r + 0x2AF;
    s32 diffs = 0;
    for (s32 i = 0; i < 0x14; i++, a += 3, b += 3) {
        if (with_part3 == 0 && i == 3) {
            diffs += (*P<s8>(a) != 0);
        } else {
            diffs += (*P<s8>(b) != *P<s8>(a));
        }
        diffs += (nm::view::S8Off12View(b).b1() != nm::view::S8Off12View(a).b1());
        diffs += (nm::view::S8Off12View(b).b2() != nm::view::S8Off12View(a).b2());
    }
    diffs += (nm::view::SceneActorView(r).wanted_size() != nm::view::SceneActorView(r).built_size());
    return (diffs != 0) ? 1 : 0;
}

// func_800E7558 (slot_choice)
// Returns the index-th move choice available to a move slot, walking the slot's (up to four)
// choice lists in order; 0 if the index is past the end.
u32 tfs_slot_choice(s32 slot, s32 index) {
    u32 slot_lists = (u32)*P<s32>(tfs_addr::slot_lists);
    u32 lists = (u32)*P<P<u16>>(tfs_addr::slot_choice_lists);
    s32 left = index;
    for (s32 list_slot = 0; list_slot < 4; list_slot++) {
        u8 list_idx = *P<u8>(slot_lists + (u32)(slot * 4 + list_slot));
        u32 entry = lists + (u32)(list_idx * 4);
        u16 count = static_cast<u16>(nm::view::MoveListEntryView(entry).word_4());
        if (left < (s32)count) {
            u16 header = *P<u16>(lists);
            u16 start = nm::view::MoveListEntryView(entry).kind();
            u32 offset = (u32)(((s32)header * 2 + (s32)start + 1) * 2 + left * 2);
            return (u32)*P<u16>(lists + offset);
        }
        left -= (s32)count;
    }
    return 0U;
}

// func_800EB8B0 (clear_links_to_man)
// Removes every other wrestler's team links (partner / man) to the given wrestler, and clears
// flag 4 on those left with no links.
void tfs_clear_links_to_man(P<void> wrestler) {
    s32 count = nm_slot_count();
    s32 my_slot = (s32)nm::view::WrestlerView((u32)wrestler).slot();
    const nm::view::WrestlerView wrestlers(nm::addr::wrestler_records);
    s32 i = 0;
    do {
        const nm::view::WrestlerView w = wrestlers[i];
        if (static_cast<s16>(w.superstar()) != -1) {
            if (w.team_partner_slot() == my_slot) {
                w.team_partner_slot() = -1;
            }
            if (w.team_man_slot() == my_slot) {
                w.team_man_slot() = -1;
            }
            if (w.team_partner_slot() == -1 && w.team_man_slot() == -1) {
                w.flags_88() = static_cast<u16>(w.flags_88() & 0xFFFBu);
            }
        }
        i++;
    } while (i < count);
}

// func_800EBE94 (superstar_in_story_list)
// Returns 0 if the superstar id is in the entrant id list (which != 0) or among the first four
// story cast members (which == 0); otherwise -1.
s32 tfs_superstar_in_story_list(s32 id, s32 which) {
    if (which != 0) {
        for (s32 i = 0; i < 0x65; i++) {
            if ((s32)*P<u16>(tfs_addr::entrant_ids + (u32)(i * 2)) == id) {
                return 0;
            }
        }
        return -1;
    }
    for (s32 i = 0; i < 4; i++) {
        if ((s32)*P<u16>(tfs_addr::story_champion + (u32)(i * 2)) == id) {
            return 0;
        }
    }
    return -1;
}

// func_800ED860 (story_tag_side_code)
// Translates a match side code into the story player's point of view for three-way and tag
// match types, based on which match slot holds the story superstar.
s32 tfs_story_tag_side_code(s32 code) {
    s32 mt = nm::match_type();
    if (mt & 4) {
        s32 champ = (s32)*P<u16>(tfs_addr::story_champion);
        if (*P<s32>(tfs_addr::match_slot_superstars) == champ && (code & 3) == 1) {
            return 1;
        }
        if (*P<s32>(tfs_addr::match_slot_superstar_1) == champ && (code & 3) == 2) {
            return 1;
        }
        if (*P<s32>(tfs_addr::match_slot_superstar_2) == champ && (code & 3) == 3) {
            return 1;
        }
        return 2;
    }
    if ((mt & 8) && *P<s32>(tfs_addr::match_slot_superstar_2) == (s32)*P<u16>(tfs_addr::story_champion)) {
        if (code == 1) {
            return 2;
        }
        if (code == 2) {
            return 1;
        }
    }
    return code;
}

// func_8010A0B4 (set_league_pair_result)
// Records the result between league entrants a and b, flipping win/loss when b < a. Returns 4
// for a == b, 0 for out-of-range entrants, otherwise the stored result.
s32 tfs_set_league_pair_result(s32 a, u32 b, s32 result) {
    if (a == (s32)b) {
        return 4;
    }
    if (a < 0) {
        return 0;
    }
    s32 ec = (s32)*P<s16>(tfs_addr::entrant_count);
    if (a >= ec || (b >> 31) != 0 || (s32)b >= ec) {
        return 0;
    }
    s32 res = result;
    if ((s32)b < a) {
        if (res == 1) {
            res = 2;
        } else if (res == 2) {
            res = 1;
        }
    }
    native::eng_fill_result_record((s32)(tfs_addr::tournament_match_records - 8), res);
    return res;
}

// func_8010B130 (show_winner_names)
// Sets up the winner presentation: puts the winner (and partner in tag matches) into the scene
// cast and requests the heading and name text sprites.
void tfs_show_winner_names(s32 cast_flags, s32 highlight) {
    s32 style = (highlight != 0) ? 0x8430 : 0x8030;
    *P<s32>(tfs_addr::actor_mode_3) = -8;
    *P<s32>(tfs_addr::actor_mode_2) = -8;
    *P<s32>(tfs_addr::actor_mode_1) = -8;
    *P<s32>(tfs_addr::actor_modes) = -8;
    *P<s32>(tfs_addr::actor_mode) = -8;

    native::hooks_sprite_request(0xF5E2, 0xF0, 0x14, 0x8030, 0x802);
    native::wh_copy_slot_to_scene_cast(0, 0, cast_flags);
    *P<s32>(tfs_addr::scene_cast_values) = 0x31CA;

    if (nm::match_type() & 2) {
        native::wh_copy_slot_to_scene_cast(1, 1, cast_flags);
        *P<s32>(tfs_addr::actor_marks) = 0x1A;
        *P<s32>(tfs_addr::actor_mark_1) = 0x1B;
        *P<s32>(tfs_addr::scene_cast_value_1) = 0x31CB;
        s32 n0 = native::wh_slot_superstar_name(0);
        native::hooks_sprite_request(n0, 0xF0, 0xAA, style, 0x802);
        s32 n1 = native::wh_slot_superstar_name(1);
        native::hooks_sprite_request(n1, 0xF0, 0xC2, style, 0x802);
        return;
    }
    s32 n0 = native::wh_slot_superstar_name(0);
    native::hooks_sprite_request(n0, 0xF0, 0xB6, style, 0x802);
    *P<s32>(tfs_addr::actor_marks) = 0x19;
}

// func_8011B40C (set_spin_matrix)
// Fills four corner points with positions on a circle of fixed radius at angle, +90, +180 and
// +270 degrees.
void tfs_set_spin_matrix(P<void> matrix, s32 angle) {
    f64 d2r = *P<f64>(tfs_addr::f64_0p01745327777777778_3);
    f64 radius = *P<f64>(tfs_addr::f64_144);
    f32 a0 = (f32)((f64)angle * d2r);
    f32 a1 = (f32)((f64)(angle + 0x5A) * d2r);
    f32 a2 = (f32)((f64)(angle + 0xB4) * d2r);
    f32 a3 = (f32)((f64)(angle + 0x10E) * d2r);
    u32 m = (u32)matrix;

    nm::view::RowStylePointView(m)[0].x() = (s16)LIFT_TRUNC_W_S((f32)((f64)native::math_sinf(a0) * radius));
    nm::view::RowStylePointView(m)[2].x() = (s16)LIFT_TRUNC_W_S((f32)((f64)native::math_sinf(a1) * radius));
    nm::view::RowStylePointView(m)[6].x() = (s16)LIFT_TRUNC_W_S((f32)((f64)native::math_sinf(a2) * radius));
    nm::view::RowStylePointView(m)[4].x() = (s16)LIFT_TRUNC_W_S((f32)((f64)native::math_sinf(a3) * radius));
    nm::view::RowStylePointView(m)[0].y() = (s16)LIFT_TRUNC_W_S((f32)((f64)native::math_cosf(a0) * radius));
    nm::view::RowStylePointView(m)[2].y() = (s16)LIFT_TRUNC_W_S((f32)((f64)native::math_cosf(a1) * radius));
    nm::view::RowStylePointView(m)[6].y() = (s16)LIFT_TRUNC_W_S((f32)((f64)native::math_cosf(a2) * radius));
    nm::view::RowStylePointView(m)[4].y() = (s16)LIFT_TRUNC_W_S((f32)((f64)native::math_cosf(a3) * radius));
}

// Host-buffer variant of tfs_format_weight_text.
s32 tfs_format_weight_text_host(u32 weight, u8* out, size_t cap, s32 arg3) {
    if (weight < 0x1F4U) {
        return native::eng_format_string_host(out, cap, (s32)tfs_addr::text_pct_dlbs, (s32)(weight + 0x64U), arg3);
    }
    if ((u32)(weight - 0x1F4U) < 4U) {
        s32 fmt = *P<s32>(tfs_addr::weight_special_formats + (weight - 0x1F4U) * 4U);
        return native::eng_format_string_host(out, cap, fmt, (s32)weight, arg3);
    }
    return native::eng_format_string_host(out, cap, (s32)tfs_addr::text_weight_dashes, (s32)weight, arg3);
}

// func_8011B46C (format_weight_text)
// Formats a weight value as text into out: values below 500 print as (value + 100) lbs, 500-503
// use special format strings, anything else prints the dashes format. Returns out.
s32 tfs_format_weight_text(u32 weight, s32 out, s32 arg3) {
    if (weight < 0x1F4U) {
        native::eng_format_string(out, (s32)tfs_addr::text_pct_dlbs, (s32)(weight + 0x64U), arg3);
        return out;
    }
    if ((u32)(weight - 0x1F4U) < 4U) {
        s32 fmt = *P<s32>(tfs_addr::weight_special_formats + (weight - 0x1F4U) * 4U);
        native::eng_format_string(out, fmt, (s32)weight, arg3);
        return out;
    }
    native::eng_format_string(out, (s32)tfs_addr::text_weight_dashes, (s32)weight, arg3);
    return out;
}

// Direct-DL helper for draw_quad_from_spans taking corner coordinates directly.
void tfs_draw_quad_from_spans_dl(u32& dl, s32 x0, s32 x1, s32 y0, s32 y1, s32 s0, s32 t0, s32 s1, s32 t1) {
    u32 cmds = dl;
    s32 vcur = *P<s32>(tfs_addr::menu_vertex_cursor);
    nm::view::GfxView(cmds)[0].w0() = 0x01004008;
    s32 phys = native::os_virtual_to_physical(vcur);
    s32 verts = *P<s32>(tfs_addr::menu_vertex_cursor);
    nm::view::GfxView(cmds)[0].w1() = phys;
    *P<s32>(tfs_addr::menu_vertex_cursor) = verts + 0x10;
    native::awa_fill_quad_vertices(P<void>(static_cast<u32>(verts)), x0, y0, x1, static_cast<u16>(y1), s0, t0, s1, t1);

    nm::view::GfxView(cmds)[1].w0() = 0x07000206;
    nm::view::GfxView(cmds)[1].w1() = 0x604;
    *P<s32>(tfs_addr::menu_vertex_cursor) += 0x30;
    dl = cmds + 0x10u;
}

// func_8011CA60 (draw_quad_from_spans)
// Emits one textured quad from an x span and y span with the given texture coordinates, taking
// its four vertices from the menu vertex buffer.
void tfs_draw_quad_from_spans(P<P<s32>> display_list, s32 xs, s32 ys, s32 s0, s32 t0, s32 s1, s32 t1) {
    u32 dl = *P<u32>(display_list.a);
    s32 x0 = nm::view::QuadSpanView(static_cast<u32>(xs)).start();
    s32 x1 = nm::view::QuadSpanView(static_cast<u32>(xs)).end();
    s32 y0 = nm::view::QuadSpanView(static_cast<u32>(ys)).start();
    s32 y1 = nm::view::QuadSpanView(static_cast<u32>(ys)).end();
    tfs_draw_quad_from_spans_dl(dl, x0, x1, y0, y1, s0, t0, s1, t1);
    *P<u32>(display_list.a) = dl;
}

// func_8011D640 (init_scene_effects)
// Resets the front end's scene effects: effect record objects, neutral light colour, no group
// or arena, default particle emitter, empty texture slots and particle objects.
void tfs_init_scene_effects(void) {
    native::hfs_init_effect_record_objects();
    *P<s32>(tfs_addr::front_end_level) = 0xFF;
    *P<s16>(tfs_addr::light_colour_excess) = 0x80;
    *P<s16>(tfs_addr::light_colour_blue) = 0x80;
    *P<s16>(tfs_addr::light_colour_green) = 0x80;
    *P<s16>(tfs_addr::light_colour_red) = 0x80;
    *P<s32>(tfs_addr::effect_group) = -1;
    *P<s32>(tfs_addr::scene_effects_extra_1) = 0;
    *P<s32>(tfs_addr::scene_arena) = -1;
    *P<s32>(tfs_addr::scene_effects_state) = -1;
    *P<s32>(tfs_addr::scene_effects_extra_0) = 0;
    *P<s32>(tfs_addr::effect_particle_emitter) = (s32)tfs_addr::scene_effects_default_emitter;
    for (s32 i = 0; i < 0x10; i++) {
        *P<s16>(tfs_addr::effect_texture_files + (u32)(i * 2)) = 0;
        *P<s16>(tfs_addr::effect_texture_use_order + (u32)(i * 2)) = (s16)i;
    }
    native::gea_init_effect_particle_objects((s32)tfs_addr::effect_particles_init_arg);
    native::awa_reset_effect_texture_cache();
    *P<s32>(tfs_addr::scene_effects_bank) = 0;
}

// func_801288B4 (find_list_entry)
// Finds the 6-byte list entry whose key equals value; returns the first entry if none matches.
s32 tfs_find_list_entry(P<void> list, s32 value) {
    u32 l = (u32)list;
    s32 count = (s32)nm::view::U16Triple2View(l).w6();
    if (count > 0) {
        u32 rec = (u32)*P<P<u16>>(l + 0);
        for (s32 i = 0; i < count; ) {
            u16 key = *P<u16>(rec);
            i++;
            if ((s32)key == value) {
                return static_cast<s32>((s32)rec);
            }
            rec += 6;
        }
    }
    return static_cast<s32>((s32)(u32)*P<P<u16>>(l + 0));
}

// func_8012AD5C (wrestler_state_175_climb_to_ladder_top)
// Wrestler state 175: plays the climb-to-top animation on the ladder; when it ends, raises his
// situation level and sets the on-top place bit (0x10).
void tfs_wrestler_state_175_climb_to_ladder_top(P<void> step) {
    u32 st = (u32)step;
    if (native::maf_attach_to_ladder(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a))) != 0) {
        return;
    }
    native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a)), 0x32BB, 6);
    if (native::maf_on_animation_ending((s32)st, 0) != 0) {
        u32 his = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a);
        nm::view::WrestlerView(his).rung() += 1;
        u16 bits = (u16)(nm::view::WrestlerView(his).area_bits() | 0x10U);
        nm::view::WrestlerView(his).area_bits() = bits;
    }
}

// func_8012ADCC (wrestler_state_176_leave_ladder_top)
// Wrestler state 176: plays the step-down-from-top animation; when it ends, lowers his
// situation level and clears the on-top place bit.
void tfs_wrestler_state_176_leave_ladder_top(P<void> step) {
    u32 st = (u32)step;
    if (native::maf_attach_to_ladder(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a))) != 0) {
        return;
    }
    native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a)), 0x32BC, 6);
    if (native::maf_on_animation_ending((s32)st, 0) != 0) {
        u32 his = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a);
        nm::view::WrestlerView(his).rung() -= 1;
        u16 bits = (u16)(nm::view::WrestlerView(his).area_bits() & 0xFFEFU);
        nm::view::WrestlerView(his).area_bits() = bits;
    }
}

// func_80139E74 (finish_dive)
// Finishes a dive: adds the move's crowd reaction and, if the diver ends lying down, applies the
// landing move's damage to himself (x1.25 when dive flag 0x80 is set), then picks his next state.
void tfs_finish_dive(P<void> diver) {
    u32 d = (u32)diver;
    s32 mr = static_cast<s32>(P<void>(nm::view::WrestlerView(d).move_record()).a);
    native::crowd_add_to_spirit((s32)d, (s32)*P<s8>((u32)mr + 0x18));
    if (native::gta_apply_lying_end_pose((s32)d) != 0) {
        native::wrs_set_current_move((s32)d, 0x19);
        native::wh_copy_move_to_other((s32)d, (s32)d);
        s32 df = (s32)(nm::view::WrestlerView(d).dive_flags() & 0x80U);
        if (df != 0) {
            s32 sc = (s32)nm::view::WrestlerView(d).move_damage_scale();
            s32 nsc = LIFT_TRUNC_W_D((f64)sc * *P<f64>(tfs_addr::f64_1p25_6));
            nm::view::WrestlerView(d).move_damage_scale() = (s8)nsc;
        }
        native::cfg_apply_move_damage((s32)d, (s32)d);
    }
    native::gcf_state_after_animation((s32)d);
}

// func_8013C30C (set_data_page_tab_rows)
// Fills the data page's six rows with the labels and help texts of the given tab (tab 2 lays the
// first four out side by side); rows without a label are disabled.
void tfs_set_data_page_tab_rows(s32 tab) {
    u32 entry = tfs_addr::data_page_tab_row_labels + (u32)(tab * 0x18);
    u32 row = static_cast<u32>(nm::data_page_rows());
    s32 row_x = -0x4E;
    for (s32 i = 0; i < 6; i++, row += 0x88, entry += 4, row_x += 0x34) {
        u16 lbl = nm::view::U16PairView(entry).first();
        if (lbl != 0) {
            nm::view::MenuRowView(row).flags() = (u16)(nm::view::MenuRowView(row).flags() & 0xFFF0U);
            nm::view::MenuRowView(row).label() = lbl;
            nm::view::MenuRowView(row).help_text() = nm::view::U16PairView(entry).second();
            if (i < 4 && tab == 2) {
                nm::view::MenuRowView(row).x() = (f32)row_x;
                nm::view::MenuRowView(row).style() = P<void>((s32)tfs_addr::menu_row_style_76);            } else {
                u32 def = nm::view::MenuRowView(row).def_u();
                nm::view::MenuRowView(row).x() = (f32)nm::view::MenuRowDefView(def).x();
                nm::view::MenuRowView(row).style() = P<void>((s32)(tfs_addr::menu_row_styles + (u32)(nm::view::MenuRowDefView(def).style() * 0xC)));            }
        } else {
            nm::view::MenuRowView(row).flags() = (u16)(nm::view::MenuRowView(row).flags() | 1U);
        }
    }
}

// func_801409B8 (find_free_match_object)
// Returns the first unused match object slot (0-5), skipping slots 4 and 5 while the backstage
// props they are reserved for are still intact; -1 if none is free.
s32 tfs_find_free_match_object(void) {
    s32 area = nm::match_area();
    u8 intact = *P<u8>(tfs_addr::backstage_intact_bits);
    s32 found = -1;
    for (s32 i = 0; i < 6; i++) {
        if (nm::view::MatchObjectView(tfs_addr::match_objects + (u32)(i * 0xB4)).holder() != -1) {
            continue;
        }
        if (area < 0xA) {
            if (i == 4 && (intact & 1U)) continue;
            if (i == 5 && (intact & 2U)) continue;
            if (found == -1) found = i;
        } else {
            if (area == 0x18 && ((i == 4 && (intact & 0x20U)) || (i == 5 && (intact & 0x40U)))) {
                continue;
            }
            if (found == -1) found = i;
        }
    }
    return found;
}

// func_80141608 (step_choice_list)
// Stores value into the kept-choice slot selected by the C-button bits (or 'current'); if the
// value was already kept in another slot, the two slots swap contents.
void tfs_step_choice_list(s32 buttons, u32 value, s32 current) {
    s32 found = -1;
    for (s32 i = 0; i < 4; i++) {
        if ((u32)*P<u16>(tfs_addr::choice_list_kept_choice + (u32)(i * 2)) == value) {
            found = i;
        }
    }
    s32 choice = current;
    if (buttons & 8) choice = 0;
    else if (buttons & 4) choice = 1;
    else if (buttons & 2) choice = 2;
    else if (buttons & 1) choice = 3;

    u32 slot = tfs_addr::choice_list_kept_choice + (u32)(choice * 2);
    u16 prev = *P<u16>(slot);
    *P<u16>(slot) = (u16)value;
    if (found >= 0) {
        *P<u16>(tfs_addr::choice_list_kept_choice + (u32)(found * 2)) = prev;
    }
}

// func_80144260 (play_object_bump_sound)
// Plays the bump sound of the first match object found next to one of the wrestler's listed body points.
void tfs_play_object_bump_sound(P<void> wrestler) {
    u32 p = tfs_addr::object_bump_body_points;
    s8 hand = *P<s8>(p);
    if (hand == -1) {
        return;
    }
    u32 w = (u32)wrestler;
    do {
        s32 obj = native::ssd_find_object_to_pick_up((s32)(w + (u32)(hand * 0xC) + 0x114), 0.0f);
        p += 1;
        if (obj != -1) {
            native::wr_play_object_sound((s32)nm::view::WrestlerView(w).slot(), obj, 3);
            return;
        }
        hand = *P<s8>(p);
    } while ((s32)hand != -1);
}

// func_80146FE8 (reset_effect_segments)
// Clears the "done" state (2) of each segment in a chained effect segment list, then zeroes
// the first (mode 0) or second (mode 1) word of each of 'count' points.
void tfs_reset_effect_segments(P<void> segments, P<void> points, s32 count, s32 mode) {
    u32 seg = (u32)segments;
    u8 cont;
    do {
        if (nm::view::EffectSegmentView(seg).b12() == 2U) {
            nm::view::EffectSegmentView(seg).b12() = 0U;
        }
        cont = nm::view::EffectSegmentView(seg).b13();
        seg += 0x14;
    } while (cont == 1U);

    s32 bytes = count * 0x10;
    if (count > 0) {
        u32 pt = (u32)points;
        s32 end = (s32)(pt + (u32)bytes);
        do {
            if (mode == 0) *P<s32>(pt) = 0;
            if (mode == 1) nm::view::PairWordView(pt).second() = 0;
            pt += 0x10;
            s32 again = ((s32)pt < end) ? 1 : 0;
        } while ((s32)pt < end);
    }
}

// func_80004534 (write_flash_header)
// Writes the save header to the next flash page, erasing a sector when a new one is entered and
// moving on to the following page if a write fails. Gives up when pages run out, the sector is
// too far from first_page, or an erase fails. Returns the last write status (-1 on failure).
s32 tfs_write_flash_header(s32 first_page) {
    s32 result = -1;
    for (;;) {
        s32 next_page = native::save_next_flash_write_page();
        s32 page16 = (s32)(s16)next_page;
        if (page16 == -1) {
            break;
        }
        if ((next_page & 0x7F) == 0) {
            s32 dist = (s32)(s16)native::save_flash_sector_distance((s32)(s16)first_page, page16);
            if (dist >= 4) {
                break;
            }
            if (native::save_erase_flash_sector(page16) == -1) {
                break;
            }
        }
        nm::view::FlashHeaderView(tfs_addr::flash_header_generation).crc_b_s() = (s16)next_page;
        native::mem_copy_memory((s32)tfs_addr::flash_header_last_page, (s32)tfs_addr::flash_write_buffer, 0x80);
        result = native::brc_write_flash_page(page16);
        if (result != -1) {
            break;
        }
    }
    return (s32)(s16)result;
}

// func_800083BC (pack_text_7bit)
// Packs 'count' characters of text into a zeroed bit stream at 7 bits per character.
void tfs_pack_text_7bit(s32 packed, P<u8> text, s32 count) {
    nm::BitCursor cursor{};
    s32 bits_plus_7 = count * 7 + 7;
    s32 bytes = ((bits_plus_7 < 0) ? (bits_plus_7 + 7) : bits_plus_7) >> 3;
    native::mn_init_bit_cursor_native(cursor, packed, bytes & 0xFF);
    native::mem_zero_bytes(packed, bytes);
    u32 src = (u32)text;
    for (s32 i = 0; i < count; i++, src += 1) {
        native::brc_write_bits_native(cursor, (s32)*P<u8>(src), 7);
    }
}

// func_8000DDA4 (allocate_triple_pool)
// Allocates a pool's vertex and command memory and splits each into three equal sub-buffers.
void tfs_allocate_triple_pool(P<void> pool) {
    u32 p = (u32)pool;
    nm::view::OSViContextView(p).state() = 1;
    nm::view::OSViContextView(p).retrace_count() = 0;
    s32 pts = native::eng_alloc_pool_points(0, 0xC0);
    nm::view::OSViContextView(p).frame_buffer() = pts;
    for (u32 i = 0; i < 3U; i++) {
        *P<s32>(p + 0x8 + i * 4U) = pts + (s32)(i << 0xA);
    }
    s32 cmds = native::eng_alloc_pool_commands(0, 0xC);
    nm::view::OSViContextView(p).message() = cmds;
    for (u32 j = 0; j < 3U; j++) {
        *P<s32>(p + 0x18 + j * 4U) = cmds + (s32)(j << 5);
    }
}

// func_8000DE40 (free_triple_pool)
// Frees a pool allocated by tfs_allocate_triple_pool and clears its pointers; no-op if not allocated.
void tfs_free_triple_pool(P<void> pool) {
    u32 p = (u32)pool;
    if (nm::view::OSViContextView(p).state() == 0) {
        return;
    }
    nm::view::OSViContextView(p).state() = 0U;
    native::mem_heap_free(P<void>(nm::view::OSViContextView(p).frame_buffer()));
    nm::view::OSViContextView(p).frame_buffer() = 0;
    for (u32 i = 0; i < 3U; i++) {
        *P<s32>(p + 0x8 + i * 4U) = 0;
    }
    native::mem_heap_free(P<void>(nm::view::OSViContextView(p).message()));
    nm::view::OSViContextView(p).message() = 0;
    for (u32 j = 0; j < 3U; j++) {
        *P<s32>(p + 0x18 + j * 4U) = 0;
    }
}

// func_800176E8 (stop_tracked_sounds)
// Fades out the ambient sound and stops every tracked sound handle and the four crowd cue handles.
void tfs_stop_tracked_sounds(void) {
    s32 amb = *P<s32>(tfs_addr::ambient_sound_handle);
    if (amb != 0) {
        native::brc_stop_sound_over(amb, 0x1E);
        *P<s32>(tfs_addr::ambient_sound_handle) = 0;
    }
    for (u32 i = 0; i < 0xB5U; i++) {
        native::brc_stop_sound_over(*P<s32>(tfs_addr::sound_handles + i * 4U), 2);
    }
    for (u32 j = 0; j < 4U; j++) {
        native::brc_stop_sound_over(*P<s32>(tfs_addr::crowd_cue_rotating_handles + j * 4U), 2);
    }
}

// func_8002B80C (move_bytes)
// Overlap-safe byte copy (memmove): copies backwards when the source lies below the destination.
void tfs_move_bytes(u32 destination, u32 source, s32 length) {
    if (source < destination) {
        u32 d = destination + (u32)length;
        u32 s = source + (u32)length;
        for (s32 rem = length; rem != 0; rem--) {
            *P<u8>(--d) = *P<u8>(--s);
        }
    } else {
        u32 d = destination;
        u32 s = source;
        for (s32 rem = length; rem != 0; rem--) {
            *P<u8>(d++) = *P<u8>(s++);
        }
    }
}

// func_8002E870 (n_al_main_bus_pull)
// Audio main-bus stage: clears the mix buffers, calls the upstream stage through its function
// pointer, then appends the two commands that mix into the output. Returns the next command slot.
s32 tfs_n_al_main_bus_pull(P<void> commands) {
    u32 synth = (u32)*P<P<void>>(tfs_addr::n_synth);
    u32 cmd = (u32)commands;
    nm::view::AcmdView(cmd).w0() = 0x020004E0;
    nm::view::AcmdView(cmd).w1() = 0x2E0;

    u32 rec30 = (u32)nm::view::NSynthView(synth).record_30();
    u32 fn = static_cast<u32>(nm::view::PairWordView(rec30).second());
    s32 sample_offset = nm::view::NSynthView(synth).next_call_time();
    u32 out = static_cast<u32>(native::dispatch_n_al_syn_pull(fn, sample_offset, static_cast<s32>(cmd + 8u)));
    nm::view::Quad4iView(out).w0() = 0x0C007FFF;
    nm::view::Quad4iView(out).w1() = 0x07C004E0;
    nm::view::Quad4iView(out).w2() = 0x0C007FFF;
    nm::view::Quad4iView(out).w3() = 0x09300650;

    return static_cast<s32>(out + 0x10u);
}

// func_800325E8 (frexp_double)
// Splits a double into a mantissa in [0.5, 1) with the original sign and a power-of-two
// exponent stored in *exponent (frexp); zero returns zero with exponent 0.
f64 tfs_frexp_double(f64 value, P<s32> exponent) {
    *exponent = 0;
    if (value == 0.0) {
        return value;
    }
    f64 m = (value > 0.0) ? value : -value;
    f64 one = *P<f64>(tfs_addr::f64_1_15);
    if (one <= m) {
        f64 half = *P<f64>(tfs_addr::f64_0p5_6);
        do {
            m *= half;
            *exponent += 1;
        } while (one <= m);
    }
    f64 lo = *P<f64>(tfs_addr::f64_0p5_7);
    if (m < lo) {
        do {
            m *= 2.0;
            *exponent -= 1;
        } while (m < lo);
    }
    return (value > 0.0) ? m : -m;
}

// Host-buffer variant of tfs_read_cont_status_reply: decodes one controller's status reply
// from the PIF buffer into the 4 big-endian OSContStatus bytes [type_hi, type_lo, status, err_no].
void tfs_read_cont_status_reply_host(s32 channel, u8 out[4]) {
    u32 src = tfs_addr::pak_pif_buffer + (u32)((channel > 0) ? channel : 0);
    u8 b1 = nm::view::PifContReplyView(src).b1();
    u8 b3 = nm::view::PifContReplyView(src).b3();
    u8 b4 = nm::view::PifContReplyView(src).b4();
    u8 b5 = nm::view::PifContReplyView(src).b5();

    u32 err = (u32)(b1 & 0xC0U) >> 4;
    out[3] = (u8)err;
    if (err == 0) {
        out[0] = b4;
        out[1] = b3;
        out[2] = b5;
    }
}

// func_8003B3B4 (read_cont_status_reply)
// Decodes one controller's status reply from the PIF buffer into an OSContStatus (error bits,
// and the type and status when there is no error).
void tfs_read_cont_status_reply(s32 channel, P<void> cont_status) {
    u8 raw[4]{};
    tfs_read_cont_status_reply_host(channel, raw);

    u32 st = (u32)cont_status;
    nm::view::OSContStatusView(st).err_no() = (s8)raw[3];
    if (raw[3] == 0) {
        nm::view::OSContStatusView(st).type() = (s16)((u32)raw[1] | ((u32)raw[0] << 8));
        nm::view::OSContStatusView(st).status() = raw[2];
    }
}

// func_800E28C8 (unpack_saved_superstar)
// Unpacks a saved superstar record: the raw appearance bytes, three 7-bit packed names, and the
// bit-packed height, weight and voice fields.
void tfs_unpack_saved_superstar(s32 saved, s32 record) {
    s32 bit_pos = 0;

    native::mem_copy_memory(saved + 0x2D, record + 0x31, 0x17);
    native::chs_unpack_text_7bit(record, saved, 0x14);
    native::chs_unpack_text_7bit(P<s8>(record + 0x15), saved + 0x12, 0xA);
    native::chs_unpack_text_7bit(P<s8>(record + 0x20), saved + 0x1B, 0x10);

    s32 buf = saved + 0x29;
    u32 r = (u32)record;
    nm::view::SuperstarProfileView(r).height() = (s16)native::gta_unpack_bits_native((s32)*P<u8>(tfs_addr::costume_save_bit_width_0), buf, bit_pos);
    nm::view::SuperstarProfileView(r).weight_a() = (s8)native::gta_unpack_bits_native((s32)*P<u8>(tfs_addr::costume_save_bit_width_1), buf, bit_pos);
    nm::view::SuperstarProfileView(r).weight_b_s() = (s8)native::gta_unpack_bits_native((s32)*P<u8>(tfs_addr::costume_save_bit_width_2), buf, bit_pos);
    nm::view::SuperstarProfileView(r).voice() = (s8)nm_arg<s32>(native::gta_unpack_bits_native((s32)*P<u8>(tfs_addr::costume_save_bit_width_3), buf, bit_pos));
}

// func_800E77D8 (pack_or_unpack_moveset_moves)
// Packs (packing != 0) or unpacks the 0xB0 moves of a moveset to or from a bit stream; each
// move uses its slot's bit width plus three flag bits kept in the move word's top bits.
void tfs_pack_or_unpack_moveset_moves(P<u16> moves, s32 packed, s32 packing) {
    s32 bit = 0;

    u32 mv = (u32)moves;
    s32 end = (s32)(mv + 0x160);
    u32 slot_def = tfs_addr::moveset_move_slot_widths;
    do {
        if (packing != 0) {
            native::qcs_pack_bits_native((s32)*P<u16>(mv), (s32)*P<u8>(slot_def), packed, bit);
            native::qcs_pack_bits_native((s32)(*P<u16>(mv) >> 0xD), 3, packed, bit);
        } else {
            u16 lo = (u16)native::gta_unpack_bits_native((s32)*P<u8>(slot_def), packed, bit);
            *P<u16>(mv) = lo;
            s32 hi = native::gta_unpack_bits_native(3, packed, bit);
            *P<u16>(mv) = (u16)(lo | ((hi & 7) << 0xD));
        }
        mv += 2;
        slot_def += 5;
    } while ((s32)mv < end);
}

// func_800EEC9C (try_climb_cage_from_ring)
// Cage matches only: lets a wrestler inside the ring start climbing the cage (state 0xC8) when
// the climb button is pressed, or when pushing toward the nearest wall with A/B while the
// target is on the cage and far away or high up. Returns 1 if the climb started.
s32 tfs_try_climb_cage_from_ring(P<void> step) {
    if (!(nm::match_flags() & 0x10000)) {
        return 0;
    }
    u32 st = (u32)step;
    u32 his = (u32)nm::view::StepContextView(st).his_record();
    if (!(nm::view::WrestlerView(his).area_bits() & 1U)) {
        return 0;
    }
    u16 pressed = nm::view::StepContextView(st).controls_pressed();
    if (pressed & 1U) {
        native::wh_change_state((s32)his, 0xC8);
        return 1;
    }
    if (!(pressed & 0xC000U)) {
        return 0;
    }
    u32 tgt = (u32)nm::view::StepContextView(st).target_record();
    if (!(nm::view::WrestlerView(tgt).area_bits() & 0x400U)) {
        return 0;
    }
    bool far_or_high = (*P<f64>(tfs_addr::f64_100_3) < (f64)nm::view::WrestlerView(his).target_distance()) ||
                       (*P<f64>(tfs_addr::f64_350) < (f64)nm::view::WrestlerView(tgt).y());
    u32 wall = (u32)nm::view::WrestlerView(his).nearest_wall();
    if (far_or_high && (nm::view::WallRecordView(wall).kind() & (nm::view::StepContextView(st).controls_held() & 0xF00U))) {
        native::wh_change_state((s32)his, 0xC8);
        return 1;
    }
    return 0;
}

// func_8010D3B0 (match_kind_text_id)
// Returns the text id naming the current match kind for the active menu context and match type bits.
s32 tfs_match_kind_text_id(void) {
    s32 mt = nm::match_type();
    s32 mc = native::ovl_menu_context();
    if (mc == 1) {
        return 0x719;
    }
    if (mc == 4) {
        if (mt & 1) return 0x721;
        return (mt & 4) ? 0x725 : 0x72C;
    }
    if (mt & 2) return 0x711;
    if (mt & 4) return 0x704;
    return (mt & 8) ? 0x70B : 0x700;
}

// func_80117230 (team_name_text)
// Returns a cached text record with the current player's team name (or pair of short names in
// tag matches), filling it on first use; the shared empty text if no record is available.
s32 tfs_team_name_text(P<void> pair) {
    u32 pr = (u32)pair;
    s32 key = ((s32)nm::view::U16PairView(pr).first() + (s32)nm::view::U16PairView(pr).second()) << 16;
    s32 tex = native::gta_make_text_texture(key, 0x1B);
    if (tex == 0) {
        return (s32)tfs_addr::menu_empty_text;
    }
    u32 off = (u32)(nm::current_player() * 4);
    s32 first = native::menu_superstar_short_name(*P<s32>(tfs_addr::match_slot_superstars + off), *P<s32>(tfs_addr::match_slot_costumes + off));
    s32 second = 0;
    if (nm::match_type() & 2) {
        u32 off2 = (u32)(nm::current_player() * 4);
        second = native::menu_superstar_short_name(nm::view::PairWordView(tfs_addr::match_slot_superstars + off2).second(), nm::view::PairWordView(tfs_addr::match_slot_costumes + off2).second());
    }
    if (*P<u8>((u32)tex) == 0xFFU) {
        native::chs_write_team_or_pair_name(tex, (s32)pr, first, second);
    }
    return tex;
}

// func_8011B6A8 (start_effect_particle)
// Starts a particle in the first free slot of the 32-particle pool with the given position, kind,
// rate, speed, life and fade. Returns -1 on success, 0 if the pool is full.
s32 tfs_start_effect_particle(s32 x, s32 y, s32 z, s32 kind, s32 rate, s32 speed, s32 life, s32 fade) {
    u32 pt = tfs_addr::effect_particles;
    for (s32 i = 0; i < 0x20; i++, pt += 0x178) {
        if (nm::view::EffectParticleView(pt).age() < 0) {
            nm::view::EffectParticleView(pt).y_x6() = (s16)(y * 6);
            nm::view::EffectParticleView(pt).age() = 0;
            nm::view::EffectParticleView(pt).rate() = (s16)rate;
            nm::view::EffectParticleView(pt).speed() = (s16)speed;
            nm::view::EffectParticleView(pt).x() = (s16)x;
            nm::view::EffectParticleView(pt).z() = (s16)z;
            nm::view::EffectParticleView(pt).kind() = (s16)kind;
            nm::view::EffectParticleView(pt).word_168() = 0x320;
            nm::view::EffectParticleView(pt).fade() = (s16)fade;
            nm::view::EffectParticleView(pt).life() = (s16)life;
            nm::view::EffectParticleView(pt).fade_level() = 0.0f;            return -1;
        }
    }
    return 0;
}

// func_8011DC30 (trigger_effect_group)
// Triggers the group-controlled effect records: a negative group stops them all, otherwise those
// belonging to 'group' restart their timers. Group 0xFF only sets the group-set flag.
void tfs_trigger_effect_group(s32 group) {
    if (group == 0xFF) {
        *P<s16>(tfs_addr::effect_group_set) = 1;
        return;
    }
    s32 count = (s32)*P<s16>(tfs_addr::effect_record_count);
    *P<s16>(tfs_addr::effect_group_set) = 0;
    u32 rec = tfs_addr::effect_records_base;
    for (s32 i = 0; i < count; i++, rec += 0xF4u) {
        const auto er = nm::view::EffectRecordView(rec);
        u32 def = static_cast<u32>(P<void>(er.definition()).a);
        if (nm::view::PartColourPairView(def).col_b() & 0x20U) {
            if (group < 0) {
                er.timer() = -1;
            } else if ((s32)nm::view::PartColourPairView(def).col_a() == group) {
                er.timer() = 0;
            }
        }
    }
    *P<s32>(tfs_addr::effect_group) = (group < 0) ? 0 : group;
}

// func_8011ECC0 (draw_frame_round_spans)
// Draws a menu frame around the rectangle given by two spans, using the current frame picture.
void tfs_draw_frame_round_spans(P<P<void>> display_list, s32 phase, P<void> second_span, P<void> first_span) {
    u32 gfx = *P<u32>(display_list.a);
    s32 pic = (s32)*P<u16>(tfs_addr::frame_picture);
    if (native::gta_load_menu_picture_block_dl(gfx, pic) != 0) {
        s32 top = nm::view::Span2iView(first_span).start() - 4;
        s32 bottom = nm::view::Span2iView(first_span).end() + 4;
        s32 left = nm::view::Span2iView(second_span).start() - 4;
        s32 right = nm::view::Span2iView(second_span).end() + 4;
        native::core_add_table_wobble_native(phase, left, right, top, bottom);

        const s32 xs[4] = { left, left + 0xC, right - 0xC, right };
        const s32 ys[4] = { top, top + 0xC, bottom - 0xC, bottom };

        s32 vtx_cur = nm::menu_vertex_cursor();
        nm::view::GfxView(gfx).w0() = 0x01010020;
        nm::view::GfxView(gfx).w1() = native::os_virtual_to_physical(vtx_cur);
        for (s32 i = 0; i < 4; ++i) {
            for (s32 j = 0; j < 4; ++j) {
                s32 vtx = nm::menu_vertex_cursor();
                nm::menu_vertex_cursor() = vtx + 0x10;
                s32 tex_t = (s32)*P<u8>(nm::addr::menu_frame_tex_coords + (u32)i);
                s32 tex_s = (s32)*P<u8>(nm::addr::menu_frame_tex_coords + (u32)j);
                native::ovl_init_sprite_rect(vtx, xs[j], ys[i], tex_s, tex_t);
            }
        }
        gfx += 0x8u;
        nm::view::GfxView(gfx).w0() = (s32)0xDE000000U;
        nm::view::GfxView(gfx).w1() = 0x14A930;
        *display_list = P<void>(gfx + 0x8u);
    }
}

// func_8012B17C (wrestler_state_180_grab_man_on_ladder)
// Wrestler state 180: plays the grab animation for his side of the ladder (chosen by place bit
// 2), keeps him out of walls and handles the animation ending.
void tfs_wrestler_state_180_grab_man_on_ladder(P<void> step) {
    u32 st = (u32)step;
    u32 his = (u32)*P<P<void>>(st + 0x2C);
    s32 bit1 = (s32)(nm::view::WrestlerView(his).area_bits() & 2U);
    s32 file = (bit1 != 0) ? 0x32B7 : 0x32B6;
    s32 kind = (bit1 != 0) ? 2 : 3;
    native::ama_start_animation((s32)his, file, kind);

    his = (u32)*P<P<void>>(st + 0x2C);
    native::eng_push_out_of_walls((s32)his, 0x40800000, 0, 0xFFFFE);
    native::maf_on_animation_ending((s32)st, 0);
}

// func_80130718 (start_tournament)
// Starts a tournament: splits nine or more entrants into two bracket halves, lays out the
// bracket, initializes the matches and page state, and returns the bracket page (0xA).
s32 tfs_start_tournament(void) {
    u16 ec_u16 = *P<u16>(tfs_addr::entrant_count);
    s32 ec = (s32)(s16)ec_u16;
    *P<s32>(tfs_addr::tournament_phase) = 0;
    if (ec >= 9) {
        s32 half = ec / 2;
        *P<s32>(tfs_addr::bracket_half_a) = half;
        *P<s32>(tfs_addr::bracket_half_b) = half + (s32)(ec_u16 & 1U);
    } else {
        *P<s32>(tfs_addr::bracket_half_b) = ec;
        *P<s32>(tfs_addr::bracket_half_a) = 0;
    }
    native::caa_layout_bracket_page(0);
    native::agm_init_tournament_matches();

    *P<s32>(tfs_addr::tournament_current_match_record) = (s32)tfs_addr::tournament_match_records;
    *P<s16>(tfs_addr::bracket_entrant_b) = -1;
    *P<s16>(tfs_addr::bracket_entrant_a) = -1;
    *P<s32>(tfs_addr::bracket_match) = -1;
    *P<s32>(tfs_addr::result_reveal_progress) = 0;
    *P<s32>(tfs_addr::result_reveal_phase) = 0;
    *P<s32>(tfs_addr::measure_tenths_cursor) = -1;
    *P<s32>(tfs_addr::keyboard_grid_row) = -1;
    *P<s32>(tfs_addr::measure_whole_cursor) = -1;
    *P<s32>(tfs_addr::keyboard_grid_column) = -1;
    *P<s32>(tfs_addr::page_word_a) = 0;
    nm::bracket_cursor() = 0x14;
    native::tfs_set_button_row_labels(0x83);
    return 0xA;
}

// func_80132A48 (push_control_history)
// Shifts a slot's held/pressed control history down one frame, stores the newest sample, and
// updates the combined (current | previous) words.
void tfs_push_control_history(s32 slot) {
    u32 ch = tfs_addr::control_histories + (u32)(slot * 0x38);
    for (s32 i = 8; i >= 0; i--) {
        u32 p = ch + (u32)(i * 2);
        nm::view::ControlHistoryView(p).held_prev() = nm::view::ControlHistoryView(p).held_history();
        nm::view::ControlHistoryView(p).pressed_prev() = nm::view::ControlHistoryView(p).pressed_history();
    }
    u16 held = nm::view::ControlHistoryView(ch).held();
    u16 pressed = nm::view::ControlHistoryView(ch).pressed();
    u16 prev_held = nm::view::ControlHistoryView(ch).held_prev();
    u16 prev_pressed = nm::view::ControlHistoryView(ch).pressed_prev();

    nm::view::ControlHistoryView(ch).held_history() = held;    nm::view::ControlHistoryView(ch).pressed_history() = pressed;    nm::view::ControlHistRecView(ch).w36() = prev_held;
    nm::view::ControlHistoryView(ch).stick_x() = (s16)(held | prev_held);    nm::view::ControlHistoryView(ch).stick_y() = (s16)(pressed | prev_pressed);}

// func_8013FE48 (end_knockdown_by_input)
// Ends a knockdown: finishes the animation, then (when he may roam or is outside) the held
// button picks the follow-up state (B: 0x22, A: 0x50); the default is state 0x30.
void tfs_end_knockdown_by_input(P<void> step) {
    u32 st = (u32)step;
    u32 his = (u32)nm::view::StepContextView(st).his_record();
    nm::view::WrestlerView(his).flags_8a() &= 0xFF7FU;
    native::wrs_finish_animation_file((s32)nm::view::StepContextView(st).his_record());
    s32 roam = native::glc_tag_man_may_roam((s32)nm::view::StepContextView(st).his_record());
    if (roam != 0 || (nm::view::WrestlerView(nm::view::StepContextView(st).his_record()).area_bits() & 4U)) {
        u16 held = nm::view::StepContextView(st).controls_held();
        if (held & 0x4000U) {
            native::wh_change_state((s32)nm::view::StepContextView(st).his_record(), 0x22);
            nm::view::WrestlerView(nm::view::StepContextView(st).his_record()).phase() = 1;
            return;
        }
        if (held & 0x8000U) {
            native::wh_change_state((s32)nm::view::StepContextView(st).his_record(), 0x50);
            nm::view::WrestlerView(nm::view::StepContextView(st).his_record()).phase() = 1;
            return;
        }
    }
    native::wh_change_state((s32)nm::view::StepContextView(st).his_record(), 0x30);
}

// func_801439C0 (wrestler_state_144_catch_thrown_weapon)
// Wrestler state 144: plays the catch animation matching the height the thrown weapon arrived
// at, keeping him out of walls.
void tfs_wrestler_state_144_catch_thrown_weapon(P<void> step) {
    u32 st = (u32)step;
    native::eng_push_out_of_walls(static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a), 0x40800000, 0, 0xFFFFE);

    s8 h = nm::view::WrestlerView(nm::view::StepContextView(st).his_record()).thrown_hit_height();
    s32 file = (h == 0) ? 0x30AA : ((h == 2) ? 0x30AB : 0x30AC);
    native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a)), file, 3);
    native::maf_on_animation_ending((s32)st, 0);
}

// func_80145964 (sort_standings_descending)
// Sorts the 16-byte standings records by the given word field, largest first.
void tfs_sort_standings_descending(s32 field, s32 records) {
    s32 field_off = field * 4;
    for (s32 i = 0; i < (s32)*P<s16>(tfs_addr::entrant_count) - 1; i++) {
        s32 rec_i = records + i * 0x10;
        for (s32 j = i; j < (s32)*P<s16>(tfs_addr::entrant_count); j++) {
            s32 rec_j = records + j * 0x10;
            if (*P<s32>((u32)(rec_i + field_off)) < *P<s32>((u32)(rec_j + field_off))) {
                native::core_swap_16_bytes(rec_i, rec_j);
            }
        }
    }
}

// func_80145A48 (sort_standings_ascending)
// Sorts the 16-byte standings records by the given word field, smallest first.
void tfs_sort_standings_ascending(s32 field, s32 records) {
    s32 field_off = field * 4;
    for (s32 i = 0; i < (s32)*P<s16>(tfs_addr::entrant_count) - 1; i++) {
        s32 rec_i = records + i * 0x10;
        for (s32 j = i; j < (s32)*P<s16>(tfs_addr::entrant_count); j++) {
            s32 rec_j = records + j * 0x10;
            if (*P<s32>((u32)(rec_j + field_off)) < *P<s32>((u32)(rec_i + field_off))) {
                native::core_swap_16_bytes(rec_i, rec_j);
            }
        }
    }
}

// func_80145D98 (league_has_unplayed_match)
// Returns 1 if any pair of league entrants has not yet had its match, else 0.
s32 tfs_league_has_unplayed_match(void) {
    for (s32 i = 0; i < (s32)*P<s16>(tfs_addr::entrant_count) - 1; i++) {
        for (s32 b = i; b < (s32)*P<s16>(tfs_addr::entrant_count); b++) {
            if (native::misc_check_league_pair(i, b) == 0) {
                return 1;
            }
        }
    }
    return 0;
}

// func_800188FC (set_descriptor_body_pictures)
// Looks up the body picture set for a body kind, head and hair combination (alternate maps for
// variants 6+), stores it in the model descriptor and fills the body part picture entries.
void tfs_set_descriptor_body_pictures(P<void> descriptor, P<void> looks, s32 variant, s32 kind) {
    u32 d = (u32)descriptor;
    u32 l = (u32)looks;
    s8 k_idx = (s8)*P<u8>(tfs_addr::body_picture_kind_map + (u32)(s32)(s16)kind);
    s8 head = nm::view::LooksView(l).head();
    s8 hair = nm::view::LooksView(l).hair();
    s8 h_idx;
    s8 hr_idx;
    if ((s32)(s16)variant < 6) {
        h_idx = (s8)*P<u8>(tfs_addr::body_picture_head_map + (u32)(s32)head);
        hr_idx = (s8)*P<u8>(tfs_addr::body_picture_hair_map + (u32)(s32)hair);
    } else {
        h_idx = (s8)*P<u8>(tfs_addr::body_picture_head_map_alt + (u32)(s32)head);
        hr_idx = (s8)*P<u8>(tfs_addr::body_picture_hair_map_alt + (u32)(s32)hair);
    }
    u32 tbl0 = (u32)*P<s32>(tfs_addr::body_picture_tables + (u32)((s32)k_idx * 4));
    u32 tbl1 = (u32)*P<s32>(tbl0 + (u32)((s32)h_idx * 4));
    u32 pic_rec = (u32)*P<s32>(tbl1 + (u32)((s32)hr_idx * 4));

    nm::view::CostumeDescriptorView(d).part_slot_a8_u() = nm::view::PartPicTripleView(pic_rec).p0();
    nm::view::CostumeDescriptorView(d).mesh_slot_28() = nm::view::PartPicTripleView(pic_rec).p1();
    nm::view::CostumeDescriptorView(d).part_slot_a0() = nm::view::PartPicTripleView(pic_rec).p2();

    u32 colours = (nm::view::CostumeDescriptorView(d).skin_color() & 0x40U) ? (l + 0x36) : (l + 9);
    s32 part_list = *P<s32>(tfs_addr::body_part_picture_lists + (u32)((s32)(s16)kind * 4));
    native::brc_fill_part_picture_entries((s32)colours, (s32)(d + 0x240), part_list, (s32)tfs_addr::descriptor_body_picture_parts);
}

// func_8002E160 (n_al_syn_start_voice)
// Queues a start-voice parameter (type 0xE) carrying the wave table on the voice's physical
// voice, timed at the current synth time plus the voice offset.
void tfs_n_al_syn_start_voice(P<void> voice, s32 wave) {
    u32 v = (u32)voice;
    s32 pv = nm::view::ALVoiceView(v).pvoice();
    if (pv == 0) {
        return;
    }
    s32 upd = static_cast<s32>(native::core_n_alloc_param().a);
    if (upd == 0) {
        return;
    }
    u32 synth = (u32)*P<s32>(tfs_addr::n_synth);
    s32 cur_time = nm::view::NSynthView(synth).current_time();
    s32 pv_now = nm::view::ALVoiceView(v).pvoice();
    s32 voff = nm::view::NPVoiceView(pv_now).offset();

    u32 u = (u32)upd;
    nm::view::ALParamView(u).type() = 0xE;
    nm::view::ALParamView(u).data() = wave;
    nm::view::ALParamView(u).next() = P<void>(0);    nm::view::ALParamView(u).delta() = cur_time + voff;
    u16 unity = nm::view::ALVoiceView(v).unity_pitch();
    nm::view::ALParamView(u).unity() = unity;
    native::brc_n_al_envmixer_param(P<void>(nm::view::ALVoiceView(v).pvoice()), 3, upd);
}

// func_800DF1F0 (init_sprite_cache)
// Empties the 128-entry sprite cache and the 40 VS backdrop tile entries and allocates the tile
// and streamed-picture buffers.
void tfs_init_sprite_cache(void) {
    for (s32 i = 0; i < 0x80; i++) {
        const nm::view::SpriteCacheEntryView sc(tfs_addr::sprite_cache + static_cast<u32>(i * 0x10));
        sc.file() = -1;
        sc.picture() = P<void>(0u);
        sc.flags() = 0;
    }
    for (s32 j = 0; j < 0x28; j++) {
        u32 off = (u32)(j * 0x10);
        *P<s32>(tfs_addr::vs_backdrop_tile_files + off) = -1;
        *P<s32>(tfs_addr::vs_backdrop_tile_pictures + off) = 0;
        nm::view::AudioDmaRecordView(tfs_addr::vs_backdrop_tile_pictures + off).word_8() = 0;
    }
    *P<s32>(tfs_addr::vs_tile_buffer) = static_cast<s32>(native::mem_heap_alloc(0x9620).a);
    *P<s32>(tfs_addr::streamed_picture_buffer) = nm_arg<s32>(native::mem_heap_alloc(0x9360));
}

// func_800E0BC4 (set_menu_text_texture_from_row)
// Selects a text picture as the current texture, starting at pixel row 'row' of the picture.
// Returns the picture, or 0 if it is not available.
s32 tfs_set_menu_text_texture_from_row(P<s32> display_list, s32 row, s32 text) {
    u32 gfx = static_cast<u32>(*display_list);

    const nm::PictureData pd = native::menu_text_picture_data_native(text);
    if (pd.picture == 0) {
        return 0;
    }
    u32 p = (u32)pd.picture;
    s32 w = (s32)nm::view::PictureFileView(p).width();
    s32 bits = (s32)nm::view::PictureFileView(p).bits();
    s32 bit_off = w * row * bits;
    if (bit_off < 0) {
        bit_off += 7;
    }
    s32 row_tex = pd.pixels + (bit_off >> 3);
    native::gea_set_ci_texture_as_16bit_dl(gfx, static_cast<s32>((bits == 8) ? 1 : 0), (s32)nm::view::PictureFileView(p).width(), row_tex, pd.palette);
    *display_list = static_cast<s32>(gfx);
    return pd.picture;
}

// func_800E347C (rebuild_roster_from_save)
// Unpacks all four costumes of roster ordinals 1..0x53 from the save image, and copies the saved
// movesets for ordinals 0x41 and up.
void tfs_rebuild_roster_from_save(void) {
    s32 saved_sup = *P<s32>(tfs_addr::save_image);
    s32 moveset_off = 0x23F0;
    for (s32 ordinal = 1; ordinal < 0x54; ordinal++, moveset_off += 0xDC, saved_sup += 0x114) {
        s32 saved_costume = saved_sup;
        for (s32 i = 0; i < 4; i++, saved_costume += 0x44) {
            s32 dst = native::roster_record(ordinal, i);
            native::tfs_unpack_saved_superstar(saved_costume, dst);
        }
        s32 moveset_dst = native::roster_moves(ordinal);
        if (ordinal >= 0x41) {
            native::wh_copy_moveset(*P<s32>(tfs_addr::save_image) + moveset_off, moveset_dst);
        }
    }
}

// func_800EBEF8 (story_substitute_superstar)
// Maps a superstar id through the story substitution table. The table's final entry supplies a
// default, with a second default used when the first is already in the story list.
u32 tfs_story_substitute_superstar(s32 id, s32 which) {
    s32 lo12 = id & 0xFFF;
    s32 target = (lo12 == 0x704) ? (id & 0x1FFF) : lo12;
    u32 id_at = tfs_addr::story_substitute_ids;
    u32 rep_at = tfs_addr::story_substitute_replacements;
    for (;;) {
        u16 entry = *P<u16>(id_at);
        if (entry == 0) {
            if (native::tfs_superstar_in_story_list((s32)*P<u16>(rep_at), which) == 0) {
                return (u32)nm::view::AiPlanEntryView(rep_at).w4();
            }
            return (u32)*P<u16>(rep_at);
        }
        if ((s32)entry == target) {
            return (u32)*P<u16>(rep_at);
        }
        id_at += 4;
        rep_at += 4;
    }
}

// func_800ED15C (cleared_title_holder)
// If story mode has cleared the title, returns its holder (or the partner, for title 7) as
// superstar id with the costume in bits 12+; otherwise 0.
s32 tfs_cleared_title_holder(s32 title) {
    s32 index = (title == 7) ? 1 : title;
    if (native::save_story_title_cleared(index) == 0) {
        return 0;
    }
    u32 rec = tfs_addr::titles + (u32)(index * 0x34);
    s32 sup;
    u32 costume;
    if (title == 7) {
        sup = native::roster_ord_to_id((s32)nm::view::TitleRecordView(rec).partner());
        costume = (u32)nm::view::TitleRecordView(rec).partner_costume();
    } else {
        sup = native::roster_ord_to_id((s32)nm::view::TitleRecordView(rec).holder());
        costume = (u32)nm::view::TitleRecordView(rec).holder_costume();
    }
    return (sup & 0xFFF) | (s32)(costume << 0xC);
}

// func_800F0BA4 (measure_big_font_text)
// Measures a string in the big font and fills in the text record's width, 16-pixel-aligned
// pitch, height (25) and byte size.
void tfs_measure_big_font_text(P<void> record) {
    u32 r = (u32)record;
    u32 s = (u32)*P<P<u8>>(r + 0x0);
    s32 width = 0;
    s32 max_w = 0;
    for (;;) {
        u8 ch = *P<u8>(s);
        if (ch == 0) {
            break;
        }
        s += 1;
        width += static_cast<s32>(native::mn_big_font_glyph_width((s32)ch));
        if (width > max_w) {
            max_w = width;
        }
    }
    nm::view::TextTextureView(r).height() = 0x19;
    s32 pitch = (max_w + 0x12) & ~0xF;
    s16 h = nm::view::TextTextureView(r).height();
    nm::view::TextTextureView(r).pitch() = (s16)pitch;
    nm::view::TextTextureView(r).width() = (s16)(max_w + 1);
    nm::view::TextTextureView(r).byte_size() = ((s32)(s16)pitch * (s32)h) >> 1;
}

} // namespace native
