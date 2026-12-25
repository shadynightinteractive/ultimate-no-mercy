// native_rom_bones_rules_combat.cpp -- Clean native C++ bone/mesh/hand/morph rendering,
// flash/pak/VI/controller I/O, tournament/rules/data-page menus, effects, and wrestler
// combat/corner/tag/double-team helpers (Batch 81: 80 functions).
//
// Overview: medium-sized routines from several engine areas, grouped roughly as:
//   - Models: bone/part setup, pose and hand meshes, morph shapes, body-part radii.
//   - System IO: flash save pages, Controller Pak requests, VI init, controller init data.
//   - Menus: data page, rules page, option rows, tournament brackets, widgets, backdrop.
//   - Drawing helpers: display-list snippets for pictures, effects, text and screen flashes.
//   - Match logic: wrestler state handlers, corner/tag/double-team checks, running moves.

#include <cstdint>
#include "lift_call.h"
#include "lifted_overrides.h"
#include "native_rom_direct.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "nm_globals.h"
#include <cstdio>
#include "native_direct_call.h"

extern "C" {
void osFlashWriteArray_recomp(uint8_t* rdram, recomp_context* ctx);
void osFlashWriteBuffer_recomp(uint8_t* rdram, recomp_context* ctx);
void osRecvMesg_recomp(uint8_t* rdram, recomp_context* ctx);
void func_80040130(uint8_t* rdram, recomp_context* ctx); // unsigned_divide_64
void func_800DA494(uint8_t* rdram, recomp_context* ctx); // read_microsecond_clock
void func_800E5660(uint8_t* rdram, recomp_context* ctx); // save_to_controller_pak
}

namespace native {

// Game addresses used by this file, re-exported from nm::addr under local names.
namespace brc_addr {
    constexpr u32 tv_type = nm::addr::tv_type;                        // s32
    constexpr u32 shared_files = nm::addr::shared_files;                   // P<void>
    constexpr u32 morph_shapes_off = nm::addr::morph_shapes_off;               // s32
    constexpr u32 extra_part_kinds = nm::addr::extra_part_kinds;               // u8[]
    constexpr u32 extra_part_parent_bones = nm::addr::extra_part_parent_bones;        // u8[]
    constexpr u32 hand_picture_part_ids = nm::addr::hand_picture_part_ids;          // s8[4]
    constexpr u32 hand_meshes_loaded = nm::addr::hand_meshes_loaded;             // s32
    constexpr u32 n_synth = nm::addr::n_synth;                        // P<void>
    constexpr u32 vi_contexts = nm::addr::vi_contexts;                    // base
    constexpr u32 vi_contexts_0_retrace_count = nm::addr::vi_contexts_0_retrace_count;    // s16
    constexpr u32 vi_contexts_0_frame_buffer = nm::addr::vi_contexts_0_frame_buffer;     // s32
    constexpr u32 vi_contexts_1 = nm::addr::vi_contexts_1;                  // base
    constexpr u32 vi_contexts_1_retrace_count = nm::addr::vi_contexts_1_retrace_count;    // s16
    constexpr u32 vi_contexts_1_frame_buffer = nm::addr::vi_contexts_1_frame_buffer;     // s32
    constexpr u32 vi_contexts_1_mode = nm::addr::vi_contexts_1_mode;             // s32
    constexpr u32 vi_current_context = nm::addr::vi_current_context;             // P<void>
    constexpr u32 vi_next_context = nm::addr::vi_next_context;                // P<void>
    constexpr u32 vi_init_mode_ntsc = nm::addr::vi_init_mode_ntsc;              // base
    constexpr u32 vi_init_mode_pal = nm::addr::vi_init_mode_pal;               // base
    constexpr u32 vi_init_mode_mpal = nm::addr::vi_init_mode_mpal;              // base
    constexpr u32 f64_1000 = nm::addr::f64_1000;                       // f64
    constexpr u32 f64_90 = nm::addr::f64_90;                         // f64
    constexpr u32 f64_90_2 = nm::addr::f64_90_2;                       // f64
    constexpr u32 f64_1_13 = nm::addr::f64_1_13;                       // f64
    constexpr u32 f64_8 = nm::addr::f64_8;                          // f64
    constexpr u32 f64_65535 = nm::addr::f64_65535;                      // f64
    constexpr u32 f64_2_pow_31_3 = nm::addr::f64_2_pow_31_3;                 // f64
    constexpr u32 camera_matrix = nm::addr::camera_matrix;                  // f32[16]
    constexpr u32 flash_header_last_page = nm::addr::flash_header_last_page;         // s16
    constexpr u32 flash_header_generation = nm::addr::flash_header_generation;        // s32 / u32
    constexpr u32 flash_header_write_count = nm::addr::flash_header_write_count;       // u32
    constexpr u32 flash_read_buffer = nm::addr::flash_read_buffer;              // s16
    constexpr u32 flash_read_page_kind = nm::addr::flash_read_page_kind;           // s16
    constexpr u32 flash_read_page_data = nm::addr::flash_read_page_data;           // u32
    constexpr u32 flash_read_page_write_count = nm::addr::flash_read_page_write_count;    // u32
    constexpr u32 flash_write_buffer = nm::addr::flash_write_buffer;             // s16
    constexpr u32 flash_write_page_checksum = nm::addr::flash_write_page_checksum;      // s32
    constexpr u32 flash_io_message = nm::addr::flash_io_message;               // base
    constexpr u32 flash_message_queue = nm::addr::flash_message_queue;            // base
    constexpr u32 flash_received_message = nm::addr::flash_received_message;         // base
    constexpr u32 wide_character_table = nm::addr::wide_character_table;           // u8[]
    constexpr u32 wide_character_second_bytes = nm::addr::wide_character_second_bytes;    // u8[]
    constexpr u32 mesh_file_buffer = nm::addr::mesh_file_buffer;               // base
    constexpr u32 mesh_header_point_count = nm::addr::mesh_header_point_count;        // u8
    constexpr u32 mesh_header_triangle_count = nm::addr::mesh_header_triangle_count;     // u8
    constexpr u32 morph_points_a = nm::addr::morph_points_a;                 // s32[]
    constexpr u32 sound_channel_count = nm::addr::sound_channel_count;            // s32
    constexpr u32 sound_channels = nm::addr::sound_channels;                 // s32
    constexpr u32 rule_choices = nm::addr::rule_choices;                   // s8[]
    constexpr u32 story_node = nm::addr::story_node;                     // u16
    constexpr u32 pif_ram_buffer = nm::addr::pif_ram_buffer;                 // base
    constexpr u32 front_end_timer = nm::addr::front_end_timer;                // s32
    constexpr u32 front_end_actor_mode = nm::addr::front_end_actor_mode;           // s32
    constexpr u32 animation_sound_events = nm::addr::animation_sound_events;         // s16
    constexpr u32 save_screen_kind = nm::addr::save_screen_kind;               // s32
    constexpr u32 controller_channels = nm::addr::controller_channels;            // u8
    constexpr u32 titles = nm::addr::title_records;                         // base (stride 0x34)
    constexpr u32 bracket_match_result = nm::addr::bracket_match_result;           // s8[] (stride 8)
    constexpr u32 bracket_match_entrant_a = nm::addr::bracket_match_entrant_a;        // s8[] (stride 8)
    constexpr u32 bracket_match_entrant_b = nm::addr::bracket_match_entrant_b;        // s8[] (stride 8)
    constexpr u32 entrance_match_code_word = nm::addr::entrance_match_code_word;       // u16
    constexpr u32 entrance_match_standing_code = nm::addr::entrance_match_standing_code;   // u8
    constexpr u32 pif_last_command = nm::addr::pif_last_command;               // u8
    constexpr u32 tournament_entry_superstars = nm::addr::tournament_entry_superstars;    // u16[] (stride 0x18)
    constexpr u32 tournament_entry_partner_superstars = nm::addr::tournament_entry_partner_superstars; // u16[] (stride 0x18)
    constexpr u32 tournament_entry_costumes = nm::addr::tournament_entry_costumes;      // u8[] (stride 0x18)
    constexpr u32 tournament_entry_partner_costumes = nm::addr::tournament_entry_partner_costumes;   // u8[] (stride 0x18)
    constexpr u32 tournament_kind = nm::addr::tournament_kind;                // s32
    constexpr u32 entrant_costumes = nm::addr::entrant_costumes;               // u8[]
    constexpr u32 save_request = nm::addr::save_request;                   // s32
    constexpr u32 save_state = nm::addr::save_state;                     // s32
    constexpr u32 story_belt = nm::addr::story_belt;                     // u8
    constexpr u32 wobble_counter = nm::addr::wobble_counter;                 // s16
    constexpr u32 entrant_count = nm::addr::entrant_count;                  // s16
    constexpr u32 bracket_entrant_a = nm::addr::bracket_entrant_a;              // s16
    constexpr u32 bracket_entrant_b = nm::addr::bracket_entrant_b;              // s16
    constexpr u32 select_picks = nm::addr::select_picks;                   // u16[]
    constexpr u32 select_pick_costume = nm::addr::select_pick_costume;            // u8[]
    constexpr u32 select_pick_1 = nm::addr::select_pick_1;                  // u16[]
    constexpr u32 select_pick_costume_1 = nm::addr::select_pick_costume_1;          // u8[]
    constexpr u32 entrant_standings = nm::addr::entrant_standings;              // u8[]
    constexpr u32 entrant_order = nm::addr::entrant_order;                  // u8[]
    constexpr u32 entrant_difficulty = nm::addr::entrant_difficulty;             // s8[]
    constexpr u32 pak_pif_buffer = nm::addr::pak_pif_buffer;                 // base
    constexpr u32 pak_pif_status = nm::addr::pak_pif_status;                 // s32
    constexpr u32 entrant_ids = nm::addr::entrant_ids;                    // u16[]
    constexpr u32 card_matches_in_use = nm::addr::card_matches_in_use;            // s16[] (stride 0x22)
    constexpr u32 front_end_clock_high = nm::addr::front_end_clock_high;           // s32
    constexpr u32 front_end_clock_low = nm::addr::front_end_clock_low;            // s32
    constexpr u32 front_end_clock_before_high = nm::addr::front_end_clock_before_high;    // s32
    constexpr u32 front_end_clock_before_low = nm::addr::front_end_clock_before_low;     // s32
    constexpr u32 front_end_sprite_display_list = nm::addr::front_end_sprite_display_list;  // base
    constexpr u32 slot_choice_lists = nm::addr::slot_choice_lists;              // s32
    constexpr u32 f64_3 = nm::addr::f64_3;                          // f64
    constexpr u32 menu_camera_path_points = nm::addr::menu_camera_path_points;        // base
    constexpr u32 pak_notes_pak = nm::addr::pak_notes_pak;                  // s32
    constexpr u32 save_problem_bit9_kept = nm::addr::save_problem_bit9_kept;         // s32
    constexpr u32 number_digits_buffer = nm::addr::number_digits_buffer;           // s8[]
    constexpr u32 front_end_controller = nm::addr::front_end_controller;           // s32
    constexpr u32 effect_group = nm::addr::effect_group;                   // s32
    constexpr u32 actor_mode = nm::addr::actor_mode;                     // s32
    constexpr u32 entrance_extra_56ec = nm::addr::entrance_stream_extra_flag;            // s32
    constexpr u32 move_preview_flags = nm::addr::move_preview_flags;             // s32
    constexpr u32 sprite_fades = nm::addr::sprite_fades;                   // s32
    constexpr u32 story_chart_rows = nm::addr::story_chart_rows;               // u8
    constexpr u32 chart_scroll_target_x = nm::addr::chart_scroll_target_x;          // s16
    constexpr u32 camera_focus_blend = nm::addr::camera_focus_blend;             // s32
    constexpr u32 chart_scroll_target_y = nm::addr::chart_scroll_target_y;          // s16
    constexpr u32 text_req_extra_6154 = nm::addr::text_req_extra_6154;            // s32
    constexpr u32 entrant_word = nm::addr::entrant_word;                   // s32
    constexpr u32 story_chart_row_nodes = nm::addr::story_chart_row_nodes;          // u8[]
    constexpr u32 slot_lists = nm::addr::slot_lists;                     // s32
    constexpr u32 text_items = nm::addr::text_items;                     // s32
    constexpr u32 actor_modes = nm::addr::actor_modes;                    // s32
    constexpr u32 actor_mode_1 = nm::addr::actor_mode_1;                   // s32
    constexpr u32 actor_mode_2 = nm::addr::actor_mode_2;                   // s32
    constexpr u32 actor_mode_3 = nm::addr::actor_mode_3;                   // s32
    constexpr u32 text_req_extra_6514 = nm::addr::text_req_extra_6514;            // s32
    constexpr u32 intro_set = nm::addr::intro_set;                      // s32
    constexpr u32 pad_pressed = nm::addr::pad_pressed;                    // u16
    constexpr u32 pad_repeat = nm::addr::pad_repeat;                     // u16
    constexpr u32 ring_intro_codes_by_rule_byte = nm::addr::ring_intro_codes_by_rule_byte;  // u8[]
    constexpr u32 ring_intro_codes_by_match_kind = nm::addr::ring_intro_codes_by_match_kind; // u8[]
    constexpr u32 ring_intro_codes_by_time_limit = nm::addr::ring_intro_codes_by_time_limit; // u8[]
    constexpr u32 effect_finish_display_list = nm::addr::effect_finish_display_list;     // base
    constexpr u32 used_camera_shots = nm::addr::used_camera_shots;              // s32
    constexpr u32 used_camera_shots_extra = nm::addr::used_camera_shots_extra;        // s32
    constexpr u32 hit_sound_record_values = nm::addr::hit_sound_record_values;        // s16[]
    constexpr u32 fixed_spot_x = nm::addr::fixed_spot_x;                   // s32[]
    constexpr u32 fixed_spot_y = nm::addr::fixed_spot_y;                   // s32[]
    constexpr u32 fixed_spot_z = nm::addr::fixed_spot_z;                   // s32[]
    constexpr u32 fixed_spot_alt_x = nm::addr::fixed_spot_alt_x;               // s32[]
    constexpr u32 fixed_spot_alt_y = nm::addr::fixed_spot_alt_y;               // s32[]
    constexpr u32 fixed_spot_alt_z = nm::addr::fixed_spot_alt_z;               // s32[]
    constexpr u32 body_part_radius_scales = nm::addr::body_part_radius_scales;        // f32[]
    constexpr u32 picture_cache_small_use_order = nm::addr::picture_cache_small_use_order;  // s16[6]
    constexpr u32 picture_cache_large_use_order = nm::addr::picture_cache_large_use_order;  // s16[3]
    constexpr u32 menu_row_style_33 = nm::addr::menu_row_style_33;              // base
    constexpr u32 menu_row_style_61 = nm::addr::menu_row_style_61;              // base
    constexpr u32 corner_points = nm::addr::corner_points;                  // base (stride 0xC)
    constexpr u32 corner_angles = nm::addr::corner_angles;                  // s32[]
    constexpr u32 corner_angles_2 = nm::addr::corner_angles_2;                // s32[]
    constexpr u32 keep_apart_state_words = nm::addr::keep_apart_state_words;         // s32[]
    constexpr u32 f64_0p12566370964050294 = nm::addr::f64_0p12566370964050294;        // f64
    constexpr u32 option_row_table = nm::addr::option_row_table;               // base (stride 0xA)
    constexpr u32 option_row_rule_index = nm::addr::option_row_rule_index;          // u16[] (stride 0xA)
    constexpr u32 tournament_place_table_base = nm::addr::tournament_place_table_base;    // P<void>[]
    constexpr u32 f64_75p26911943162372 = nm::addr::f64_75p26911943162372;          // f64
    constexpr u32 f64_175p26911943162372 = nm::addr::f64_175p26911943162372;         // f64
    constexpr u32 menu_backdrop_frame_sequence = nm::addr::menu_backdrop_frame_sequence;   // u8[]
    constexpr u32 option_row_choice_texts = nm::addr::option_row_choice_texts;        // base (stride 0x14)
    constexpr u32 f64_0p5_28 = nm::addr::f64_0p5_28;                     // f64
    constexpr u32 rule_index_by_label_8 = nm::addr::rule_index_by_label_8;          // s8[]
    constexpr u32 menu_backdrop_object_b = nm::addr::menu_backdrop_object_b;         // base
    constexpr u32 menu_backdrop_part_pools = nm::addr::menu_backdrop_part_pools;       // s32[]
    constexpr u32 menu_backdrop_object_a = nm::addr::menu_backdrop_object_a;         // base
    constexpr u32 backdrop_object_c_bone = nm::addr::backdrop_object_c_bone;         // base
    constexpr u32 backdrop_object_c_matrix = nm::addr::backdrop_object_c_matrix;       // base
    constexpr u32 backdrop_turn_flags = nm::addr::backdrop_turn_flags;            // u16
    constexpr u32 backdrop_turn_frames = nm::addr::backdrop_turn_frames;           // u16
    constexpr u32 backdrop_turn_step = nm::addr::backdrop_turn_step;             // u16
    constexpr u32 backdrop_frame_counter = nm::addr::backdrop_frame_counter;         // u32
    constexpr u32 page_editable = nm::addr::page_editable;                  // s8
    constexpr u32 keyboard_grid_column = nm::addr::keyboard_grid_column;           // s32
    constexpr u32 keyboard_grid_row = nm::addr::keyboard_grid_row;              // s32
    constexpr u32 entrant_swap_row_x = nm::addr::entrant_swap_row_x;             // s32
    constexpr u32 entrant_swap_target_y = nm::addr::entrant_swap_target_y;          // s32
    constexpr u32 page_word_a = nm::addr::page_word_a;                    // s32
    constexpr u32 page_word_b = nm::addr::page_word_b;                    // s32
    constexpr u32 field_label = nm::addr::field_label;                    // s32
    constexpr u32 keyboard_mode = nm::addr::keyboard_mode;                  // s32
    constexpr u32 profile_preview_state = nm::addr::profile_preview_state;          // s32
    constexpr u32 data_page_screen_record = nm::addr::data_page_screen_record;        // base
    constexpr u32 data_page_cursor = nm::addr::data_page_cursor;               // s16
    constexpr u32 data_page_tab = nm::addr::data_page_tab;                  // u16
    constexpr u32 data_page_rows = nm::addr::data_page_rows;                 // P<void>
    constexpr u32 rules_screen_record = nm::addr::rules_screen_record;            // base
    constexpr u32 rules_screen_cursor = nm::addr::rules_screen_cursor;            // s16
    constexpr u32 rules_screen_moving = nm::addr::rules_screen_moving;            // u16
    constexpr u32 rules_page_rows = nm::addr::rules_page_rows;                // P<void>
    constexpr u32 frame_overlay_rows = nm::addr::frame_overlay_rows;             // P<void>
    constexpr u32 menu_sound = nm::addr::menu_sound;                     // s32
    constexpr u32 widget_double_pool = nm::addr::widget_double_pool;             // P<s32>[2]
    constexpr u32 widget_pool_half = nm::addr::widget_pool_half;               // u8
    constexpr u32 body_part_radii_part_1 = nm::addr::body_part_radii_part_1;         // f32[]
    constexpr u32 body_part_radii_0_height = nm::addr::body_part_radii_0_height;       // f32[]
    constexpr u32 model_slot_hand_pose = nm::addr::model_slot_hand_pose;           // s8[]
    constexpr u32 model_slot_hand_part_marks = nm::addr::model_slot_hand_part_marks;     // s8[]
    constexpr u32 hand_picture_copy_lengths = nm::addr::hand_picture_copy_lengths;      // s32[]
    constexpr u32 hand_picture_copy_targets = nm::addr::hand_picture_copy_targets;      // s32[]
    constexpr u32 hand_kept_pictures = nm::addr::hand_kept_pictures;             // s32[]
    constexpr u32 slot_extras = nm::addr::slot_extras;                    // s8[]
    constexpr u32 slot_difficulty = nm::addr::slot_difficulty;                // s16[]
    constexpr u32 slot_bone_max_x = nm::addr::slot_bone_max_x;                // f32[]
    constexpr u32 slot_bone_max_z = nm::addr::slot_bone_max_z;                // f32[]
    constexpr u32 slot_bone_min_x = nm::addr::slot_bone_min_x;                // f32[]
    constexpr u32 slot_bone_min_z = nm::addr::slot_bone_min_z;                // f32[]
    constexpr u32 match_slot_superstars = nm::addr::match_slot_superstars;          // s32[]
    constexpr u32 model_slot_part_pictures = nm::addr::model_slot_part_pictures;       // s32[]
    constexpr u32 model_part_picture_data = nm::addr::model_part_picture_data;        // s32[]
    constexpr u32 match_slot_controllers = nm::addr::match_slot_controllers;         // s32[]
    constexpr u32 match_slot_costumes = nm::addr::match_slot_costumes;            // s32[]
    constexpr u32 title_on_the_line = nm::addr::title_on_the_line;              // s32
} // namespace brc_addr

// Upper half of an address rounded the way a MIPS lui/addiu pair splits it (carry from the
// low 16 bits included).
static inline s32 brc_hi(u32 a) {
    return (s32)((a + 0x8000u) & 0xFFFF0000u);
}

// func_80106FFC (import_gb_superstar)
// Converts a superstar imported from the Game Boy game into a save record: copies the two
// name fields, derives the two size fields from the GB digits (clamped), and rebuilds the
// packed appearance from the GB looks.
void brc_import_gb_superstar(s32 index, s32 record) {
    u32 gb = (u32)native::save_gb_buffer() + (u32)((index << 7) + 0x40);
    native::mem_copy_memory((s32)(gb + 2), record, 0x10);
    native::mem_copy_memory((s32)(gb + 0x12), record + 0x15, 0xB);

    u32 rec = (u32)record;
    nm::view::SuperstarProfileView(rec).voice() = 0;
    nm::view::SuperstarProfileView(rec).weight_b() = static_cast<u8>(0x33);

    s32 h = (s32)nm::view::AppearanceView(gb).front_hair() + (((s32)nm::view::AppearanceView(gb).face() - 0x35) * 12) +
            (((s32)nm::view::AppearanceView(gb).hair_colour() - 0x30) * 10) + 0xD0;
    nm::view::SuperstarProfileView(rec).weight_a() = ((u32)(h & 0xFF) >= 0x24U) ? (s8)0x23 : (s8)h;

    s32 w = (s32)nm::view::AppearanceView(gb).photo() + (((s32)nm::view::AppearanceView(gb).hat() - 0x31) * 100) +
            (((s32)nm::view::AppearanceView(gb).hat_colour() - 0x30) * 10) + 0xFFD0;
    nm::view::SuperstarProfileView(rec).height() = ((u32)(w & 0xFFFF) >= 0x1F4U) ? (s16)0x1F3 : (s16)w;

    s32 blk = static_cast<s32>(native::mem_heap_alloc(0x3F).a);
    native::mem_zero_bytes(blk, 0x3F);
    s32 packed = record + 0x31;
    native::parts_unpack(packed, blk);
    native::htm_looks_from_gb_superstar(blk, (s32)gb);
    native::gea_pack_looks(blk, packed);
    native::mem_heap_free(blk);
}

// func_8010A860 (reset_entrance_sequence)
// Resets all state for a new entrance sequence: actor modes, timers, camera shots, belt
// flags and crowd, and picks the first sequence step (0x2C when a title is on the line).
void brc_reset_entrance_sequence(void) {
    s32 title = *P<s32>(brc_addr::title_on_the_line);
    *P<s32>(brc_addr::effect_group) = 0xFF;
    *P<s32>(brc_addr::actor_mode_3) = -1;
    *P<s32>(brc_addr::actor_mode_2) = -1;
    *P<s32>(brc_addr::actor_mode_1) = -1;
    *P<s32>(brc_addr::actor_modes) = -1;
    *P<s32>(brc_addr::actor_mode) = -1;
    *P<s32>(brc_addr::move_preview_flags) = -1;
    *P<s32>(brc_addr::camera_focus_blend) = 0;
    *P<s32>(brc_addr::front_end_timer) = 0;
    *P<s32>(brc_addr::save_screen_kind) = 0;
    *P<s32>(brc_addr::save_state) = 0;
    *P<s32>(brc_addr::save_request) = 0;

    s32 step = (title < 0) ? native::pick_entrance_step(2, 0) : 0x2C;
    nm::front_end_sequence() = step;
    *P<s32>(brc_addr::entrant_word) = 0;
    *P<s32>(brc_addr::entrance_extra_56ec) = -1;
    *P<s32>(brc_addr::used_camera_shots) = 0;
    *P<s32>(brc_addr::used_camera_shots_extra) = 0;
    native::ama_reset_entrant_belt_flags();
    *P<s16>(brc_addr::animation_sound_events) = 1;
    native::crowd_cue(0);
    *P<s32>(brc_addr::front_end_actor_mode) = 1;
}

// func_8010E660 (wrestler_state_59_61_65_man_in_corner_answer)
// Handler for states 59/61/65 (the man in the corner answering a move): first starts
// the animation that follows the attacker's, then waits for it to end.
void brc_wrestler_state_59_61_65_man_in_corner_answer(P<void> step) {
    u32 st = (u32)step;
    u32 his = (u32)nm::view::StepContextView(st).his_record();
    s32 phase = nm::view::WrestlerView(his).phase();
    if (phase != 0) {
        if (phase == 1) {
            native::maf_on_animation_ending((s32)st, 0x200);
        }
        return;
    }
    u32 tgt = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(st).target_record()).a);
    s32 file = (s32)nm::view::WrestlerView(tgt).anim_file() + 1;
    native::ama_start_animation((s32)his, file, 2);
    his = (u32)nm::view::StepContextView(st).his_record();
    s32 next_phase = nm::view::WrestlerView(his).phase() + 1;
    nm::view::WrestlerView(his).phase() = next_phase;
}

// func_80110620 (touch_picture_cache_slot)
// Moves a picture cache slot to the front of its most-recently-used order (6 small slots
// or 3 large ones).
void brc_touch_picture_cache_slot(s32 slot, s32 large) {
    s16 tmp[7];
    u32 order = (large != 0) ? brc_addr::picture_cache_large_use_order : brc_addr::picture_cache_small_use_order;
    s32 count = (large != 0) ? 3 : 6;

    tmp[0] = (s16)slot;
    s32 dst_idx = 1;
    u32 src = order;
    for (s32 i = 0; i < count; i++, src += 2) {
        s16 cur = *P<s16>(src);
        if ((s32)cur != slot) {
            tmp[dst_idx++] = cur;
        }
    }
    for (s32 i = 0; i < count; i++) {
        *P<s16>(order + (u32)(i * 2)) = tmp[i];
    }
}

// func_80110880 (whipped_corner_counter_input)
// While being whipped toward a corner, lets the runner try a counter on an A, B, L or R
// press when he is at the right distance from the corner. A successful roll sets a run
// flag chosen by which button was used. Always returns 0.
s32 brc_whipped_corner_counter_input(P<void> runner, P<void> whipper, s32 buttons) {
    u32 r = (u32)runner;
    u32 w = (u32)whipper;
    if (!(nm::view::WrestlerView(r).area_bits() & 1U) || (nm::view::WrestlerView(r).control_flags() & 1U)) {
        return 0;
    }
    u32 mi = (u32)nm::view::WrestlerView(r).match_info();
    if (!(nm::view::MatchInfoView(mi).ability_bits() & 0x2000)) {
        return 0;
    }
    f32 dist = native::math_distance_xz((s32)(r + 0x120), (s32)(brc_addr::corner_points + (u32)((s32)nm::view::WrestlerView(r).corner() * 0xC)));
    if (!(nm::view::WrestlerView(r).run_flags() & 0x20U)) {
        return 0;
    }
    if (!(nm::view::WrestlerView(r).meter_flags() & 4U) && (nm::view::WrestlerView(w).meter_flags() & 4U)) {
        return 0;
    }
    if (((s32)nm::view::WrestlerView(r).word_84() & 0x10088) != 8 || !(buttons & 0xC030)) {
        return 0;
    }
    f64 d = (f64)dist;
    if (d >= *P<f64>(brc_addr::f64_75p26911943162372) && d <= *P<f64>(brc_addr::f64_175p26911943162372)) {
        nm::view::WrestlerView(r).state_counter() = (s16)(nm::view::WrestlerView(r).state_counter() | 1U);
        if (native::gla_roll_chance_by_kind((s32)r, 0, 3) != 0) {
            u16 flag = (buttons & 0x8000) ? 0x800U : 0x400U;
            nm::view::WrestlerView(r).run_flags() |= flag;
        }
    }
    return 0;
}

// func_8012A964 (draw_wobbling_text_picture)
// Draws a menu text picture centred at (arg2, arg3), optionally wobbling (style bit 0) and
// narrowed to 80 or 120 pixels (style bit 0x8000).
void brc_draw_wobbling_text_picture(P<P<void>> display_list, s32 text, s32 arg2, s32 arg3, s32 style) {
    s32 x0 = arg2 - 0x18;
    s32 x1 = arg2 + 0x18;
    s32 y0 = arg3 - 8;
    s32 y1 = arg3 + 8;

    u32 gfx = (u32)*display_list;
    nm::view::GfxView(gfx).w0() = (s32)0xE7000000U;
    nm::view::GfxView(gfx).w1() = 0;
    u32 dl = gfx + 8u;

    s32 pic = native::tfs_menu_text_picture(text, style & 0xFFFE);
    if (pic != 0) {
        if (style & 1) {
            native::core_add_table_wobble_native((s32)*P<s16>(brc_addr::wobble_counter), x0, x1, y0, y1);
        }
        s32 width = (style & 0x8000) ? 0x78 : 0x50;
        s32 flags = native::qcs_narrow_span_to_width_native(pic, x0, x1, width);
        native::rom_draw_menu_picture_in_span_dl(dl, pic, x0, x1, y0, y1, 4, flags);
        *display_list = P<void>(dl);
    }
}

// func_8013C4D4 (show_data_page_panels_tab_1)
// Switches the data page to tab 1: reconfigures rows 6-8, resets the keyboard and cursor
// state, and returns the next page step (0xD).
s32 brc_show_data_page_panels_tab_1(void) {
    u32 rows = static_cast<u32>(nm::data_page_rows());
    nm::data_page_tab() = 1u;
    u32 row8 = rows + 0x440;
    u32 def8 = (u32)nm::view::MenuRowView(row8).def();
    nm::view::MenuRowView(row8).kind_data() = 1;
    nm::view::MenuRowView(row8).list_top() = 0;
    nm::view::MenuRowView(row8).flags() |= 1U;
    nm::view::MenuRowView(row8).style() = P<void>((s32)brc_addr::menu_row_style_61);    nm::view::MenuRowView(row8).y() = (f32)nm::view::MenuRowDefView(def8).y();

    nm::view::MenuRowView(rows)[6].label_s() = 0x7A80;
    u32 row7 = rows + 7 * 0x88;
    nm::view::MenuRowView(row7).label() = 0x7A81;
    nm::view::MenuRowView(row7).kind_data() = 8;
    nm::view::MenuRowView(row7).flags() &= 0xFFFBU;

    *P<s32>(brc_addr::keyboard_grid_column) = 1;
    *P<s32>(brc_addr::keyboard_mode) = -1;
    *P<s32>(brc_addr::field_label) = -1;
    *P<s32>(brc_addr::page_word_b) = -1;
    *P<s32>(brc_addr::page_word_a) = -1;
    nm::data_page_cursor() = 0;
    *P<s32>(brc_addr::entrant_swap_target_y) = 0;
    *P<s32>(brc_addr::entrant_swap_row_x) = 0;
    *P<s32>(brc_addr::keyboard_grid_row) = 0;
    return 0xD;
}

// func_80141520 (start_profile_preview)
// Starts or stops one of two profile previews and returns the resulting preview state
// (-1, 0 or 1). `which` selects the direction of the switch.
s32 brc_start_profile_preview(s32 which) {
    s32 st = *P<s32>(brc_addr::profile_preview_state);
    if (which == 0) {
        if (st >= 0) {
            if (st > 0) {
                native::util_empty_80018248();
                *P<s32>(brc_addr::profile_preview_state) = 0;
            }
            if (native::util_always_zero_80018210() != 0) {
                *P<s32>(brc_addr::profile_preview_state) = -1;
            }
            st = *P<s32>(brc_addr::profile_preview_state);
        }
    } else {
        if (st <= 0) {
            if (st < 0) {
                native::util_empty_80018218();
                *P<s32>(brc_addr::profile_preview_state) = 0;
            }
            if (native::util_always_zero_80018240() != 0) {
                *P<s32>(brc_addr::profile_preview_state) = 1;
            }
            st = *P<s32>(brc_addr::profile_preview_state);
        }
    }
    return st;
}

// func_80004054 (write_flash_page)
// Writes the flash write buffer to `page`: stamps its checksum, writes, then reads the
// page back and compares. Returns 0 on success, -1 on any failure or a bad page number.
s32 brc_write_flash_page(s32 page) {
    if ((u32)(page & 0xFFFF) >= 0x3FEU) {
        return static_cast<s32>(-1);
    }
    *P<s32>(brc_addr::flash_write_page_checksum) = native::mem_block_checksum(P<s32>((s32)brc_addr::flash_write_buffer));
    native::rom_os_writeback_dcache();
    while (native::os_flash_write_buffer((s32)brc_addr::flash_io_message, 0, (s32)brc_addr::flash_write_buffer, (s32)brc_addr::flash_message_queue) != 0) {
    }
    ::osRecvMesg(lift_rdram, static_cast<int32_t>(brc_addr::flash_message_queue), static_cast<int32_t>(brc_addr::flash_received_message), 0);
    s32 p16 = (s32)(s16)page;
    if (native::os_flash_write_array(p16) == 0 &&
        native::hfs_read_flash_page(p16) == 0) {
        s32 diff = native::gcf_compare_bytes((s32)brc_addr::flash_write_buffer, (s32)brc_addr::flash_read_buffer, 0x80);
        return static_cast<s32>(((diff != 0) ? -1 : 0));
    }
    return static_cast<s32>(-1);
}

// func_8000D514 (load_pose_mesh)
// Loads a pose mesh file into `entry`, allocating its points and triangle commands from
// `pool` and converting the file data into them.
void brc_load_pose_mesh(P<void> entry, s32 pool, s32 file) {
    native::files_read_native(file & 0xFFFF, (s32)brc_addr::mesh_file_buffer);

    u8 pt_cnt = (u8)(*P<u8>(brc_addr::mesh_header_point_count) & 0x7FU);
    *P<u8>(brc_addr::mesh_header_point_count) = pt_cnt;
    u8 tri_cnt = *P<u8>(brc_addr::mesh_header_triangle_count);

    u32 e = (u32)entry;
    nm::view::PoseMeshView(e).loaded() = 1;
    nm::view::PoseMeshView(e).point_count() = pt_cnt;
    nm::view::PoseMeshView(e).pool() = pool;
    nm::view::PoseMeshView(e).triangle_count() = tri_cnt;

    if ((s8)pt_cnt > 0) {
        nm::view::PoseMeshView(e).points() = nm_arg<s32>(native::eng_alloc_pool_points(pool, (s32)(s8)pt_cnt & 0xFFFF));
    }
    s32 tri_s8 = (s32)(s8)static_cast<u8>(nm::view::PoseMeshView(e).triangle_count());
    if (tri_s8 > 0) {
        nm::view::PoseMeshView(e).commands() = nm_arg<s32>(native::eng_alloc_pool_commands(P<void>(nm::view::PoseMeshView(e).pool()), static_cast<s32>((((u32)tri_s8 >> 1) + 5U) & 0xFFFFU)));
    }
    if (((s8)pt_cnt > 0 && nm::view::PoseMeshView(e).points() == 0) ||
        (tri_s8 > 0 && nm::view::PoseMeshView(e).commands() == 0)) {
        std::fprintf(stderr, "[mesh_pool] overflow loading pose mesh file 0x%04X (need %d pts, %d tris) -- skipping part\n",
                     unsigned(file & 0xFFFF), (int)(s8)pt_cnt, (int)tri_s8);
        nm::view::PoseMeshView(e).point_count() = 0;
        nm::view::PoseMeshView(e).triangle_count() = 0;
        nm::view::PoseMeshView(e).points() = 0;
        nm::view::PoseMeshView(e).commands() = 0;
        return;
    }
    if ((s8)static_cast<u8>(nm::view::PoseMeshView(e).point_count()) > 0) {
        native::ssd_convert_mesh_points(P<s16>(nm::view::PoseMeshView(e).points()), (s32)brc_addr::mesh_file_buffer);
    }
    if ((s8)static_cast<u8>(nm::view::PoseMeshView(e).triangle_count()) > 0) {
        native::agm_write_pose_mesh_triangle_list((s32)e, (s32)brc_addr::mesh_file_buffer);
    }
}

// func_80015388 (set_up_slot_extra_parts)
// Sets up the 20 extra-part bones of a model slot. Parts with a kind get their mesh,
// shared picture and a depth bias; parts without one are hidden.
void brc_set_up_slot_extra_parts(s32 bones, s32 parts) {
    native::misc_set_up_bone(bones, parts, 4, 0, 0, 0);
    *P<s32>((u32)bones + 4) = bones + ((s32)*P<u8>(brc_addr::extra_part_parent_bones) * 0xDC);

    s32 bone_at = bones + 0xDC;
    s32 part_at = parts + 0x34;
    for (u32 i = 1U; i < 0x14U; i++, bone_at += 0xDC, part_at += 0x34) {
        native::misc_set_up_bone(bone_at, part_at, 4, 0, 0, 0);
        if (*P<u8>(brc_addr::extra_part_kinds + i) == 0) {
            *P<s8>((u32)bone_at + 0x18) = (s8)0x80;
        } else {
            s32 next_bone = bone_at + ((s32)*P<u8>(brc_addr::extra_part_parent_bones + i) * 0xDC);
            native::brc_set_up_bone_part(bone_at, part_at, 0, 0x10EC, 0, 0, next_bone);
            native::misc_set_part_shared_picture(part_at, 0x10ED, 0x10F4);
            native::htm_write_part_texture_commands_prim(part_at, 0xB0);
            u32 draw_obj = (u32)*P<P<void>>((u32)bone_at + 0x14);
            nm::view::DrawObjectView(draw_obj).depth_bias() = 50.0f;
        }
    }
    *P<s32>((u32)bones + 0x105C) = 0;
}

// func_80018808 (fill_part_picture_entries)
// For each listed part, writes its picture id and the shared colour pair into a 4-byte
// entry (a zero picture clears the entry).
void brc_fill_part_picture_entries(P<void> colours, P<s16> entries, P<s16> pictures, P<s8> parts) {
    if (entries == P<s16>(0) || pictures == P<s16>(0)) {
        return;
    }
    u32 col = (u32)colours;
    u32 ent = (u32)entries;
    u32 pic = (u32)pictures;
    u32 prt = (u32)parts;
    while (*P<s8>(prt) != 0) {
        s16 pval = *P<s16>(pic);
        if (pval != 0) {
            *P<s16>(ent) = pval;
            nm::view::PartByte23View(ent).b2() = nm::view::PartColourPairView(col).col_a();
            nm::view::PartByte23View(ent).b3() = nm::view::PartColourPairView(col).col_b();
        } else {
            *P<s16>(ent) = 0;
        }
        prt += 1;
        pic += 2;
        ent += 4;
    }
}

// func_8002C4E8 (n_al_envmixer_param)
// Parameter handler for the n_audio envelope mixer: 4 resets the voice, 3 queues a
// parameter block, 9 starts motion; anything else is passed to the load stage.
s32 brc_n_al_envmixer_param(P<void> filter, s32 param_id, P<s32> param) {
    u32 f = (u32)filter;
    if (param_id == 4) {
        nm::view::NPVoiceView(f).em_first() = 1;        nm::view::NPVoiceView(f).motion() = 0;        nm::view::NPVoiceView(f).volume() = 1;        nm::view::NPVoiceView(f).segment_end() = 0;        nm::view::NPVoiceView(f).rs_delta() = 0.0f;        nm::view::NPVoiceView(f).rs_first() = 1;        nm::view::NPVoiceView(f).unity_pitch() = 0;        native::gea_n_al_load_param((s32)f, 4, (s32)param);
        return 0;
    }
    if (param_id == 3) {
        u32 tail = (u32)*P<P<s32>>(f + 0x80);
        if (tail == 0) {
            *P<P<s32>>(f + 0x7C) = param;
        } else {
            *P<P<s32>>(tail) = param;
        }
        *P<P<s32>>(f + 0x80) = param;
        return 0;
    }
    if (param_id == 9) {
        nm::view::NPVoiceView(f).motion() = 1;        return 0;
    }
    native::gea_n_al_load_param((s32)f, param_id, (s32)param);
    return 0;
}

// func_800DB420 (draw_small_picture)
// Draws a small palettised picture at (x, y), emitting the texture setup and a closing
// pipe sync around the tiled draw.
void brc_draw_small_picture(P<P<void>> display_list, P<void> picture, s32 palette, s32 x, s32 y) {
    u32 gfx = *P<u32>(display_list.a);
    u32 pic = picture.a;

    nm::view::GfxView(gfx)[0].w0() = (s32)0xFD100000U;
    nm::view::GfxView(gfx)[0].w1() = (s32)((u32)palette - 0x80000000U);
    nm::view::GfxView(gfx)[1].w0() = (s32)0xE8000000U;
    nm::view::GfxView(gfx)[1].w1() = 0;
    nm::view::GfxView(gfx)[2].w0() = (s32)0xF5000100U;
    nm::view::GfxView(gfx)[2].w1() = 0x07000000;
    nm::view::GfxView(gfx)[3].w0() = (s32)0xE6000000U;
    nm::view::GfxView(gfx)[3].w1() = 0;
    nm::view::GfxView(gfx)[4].w0() = (s32)0xF0000000U;
    nm::view::GfxView(gfx)[4].w1() = 0x0703C000;
    nm::view::GfxView(gfx)[5].w0() = (s32)0xE7000000U;
    nm::view::GfxView(gfx)[5].w1() = 0;
    u32 dl = gfx + 0x30u;

    s32 w = (s32)nm::view::SmallPictureHeaderView(pic).width_minus1();
    s32 h = (s32)nm::view::SmallPictureHeaderView(pic).height_minus1();
    native::rom_draw_picture_tiled_dl(dl, (s32)(pic - 0x80000000u + 0x8u), 2, 0, static_cast<u32>(w + 1), 0x80, 0x10, 0, 0, w, h + 1, nm_arg<f32>(x), nm_arg<f32>(y));

    nm::view::GfxView(dl).w0() = (s32)0xE7000000U;
    nm::view::GfxView(dl).w1() = 0;
    *P<u32>(display_list.a) = dl + 0x8u;
}

// func_800DD1EC (allocate_text_requests)
// Allocates and clears the sprite fade and text request tables (96 fades, 64 requests)
// and resets the scene overlay state.
void brc_allocate_text_requests(void) {
    s32 fades = static_cast<s32>(native::mem_heap_alloc(0x480).a);
    *P<s32>(brc_addr::sprite_fades) = fades;
    s32 items = static_cast<s32>(native::mem_heap_alloc(0x500).a);
    *P<s32>(brc_addr::text_items) = items;

    u32 req = (u32)fades + 0x474;
    for (s32 left = 0x5F; left >= 0; left--, req -= 0xC) {
        *P<s32>(req) = 0;
    }
    u32 rec = (u32)items;
    for (s32 i = 0; i < 0x40; i++, rec += 0x14) {
        nm::view::TextRequestView(rec).text() = (s32)(rec + 8);
        nm::view::TextRequestView(rec).style() = 1;
        nm::view::TextRequestView(rec).word_8() = 0;
        nm::view::TextRequestView(rec).word_10() = 0;
    }
    *P<s32>(brc_addr::entrant_word) = 0;
    *P<s32>(brc_addr::text_req_extra_6154) = 0;
    *P<s32>(brc_addr::text_req_extra_6514) = 0;
    *P<s32>(brc_addr::intro_set) = 0;
    native::core_reset_scene_overlays();
}

// func_800DE424 (flash_screen_colour)
// Fills the screen with a flash colour. Channel values under 0x80 count as off; others
// use their low 7 bits doubled. Nothing is drawn when all three are off.
void brc_flash_screen_colour(P<s32> display_list, P<s16> colour) {
    // During entrances, skip the back-layer full-screen flash quad: it sits behind the
    // audience layer (depth_bias +32767) and silhouettes the crowd on strobe pulses while
    // 3D entrance lighting (ent_light_) already drives the flash across the arena and wrestlers.
    if (nm::front_end_mode() == 0 && nm::menu_screen() == 42) {
        return;
    }
    u32 dl = static_cast<u32>(*display_list);

    s16 rgb[3];
    u8 alpha = 0;
    u32 src = colour.a;
    for (s32 i = 0; i < 3; i++, src += 2) {
        s16 c = *P<s16>(src);
        if (c < 0x80) {
            rgb[i] = 0;
        } else {
            rgb[i] = (s16)((c & 0x7F) * 2);
            alpha = 0xFF;
        }
    }
    if (rgb[0] != 0 || rgb[1] != 0 || rgb[2] != 0) {
        native::ui_fill_screen_with_colour_dl(dl, (s32)rgb[0], (s32)rgb[1], (s32)rgb[2], alpha);
    }
    *display_list = static_cast<s32>(dl);
}

// func_800DE954 (palette_brightest_and_grey)
// Scans a 16-colour RGBA5551 palette for the largest R, G and B and returns them as an
// RGBA8888 colour. With `make_grey` set each entry is also replaced by a weighted luminance.
s32 brc_palette_brightest_and_grey(P<u16> palette, s32 make_grey, f32 brightness) {
    s32 max_r = 0;
    s32 max_g = 0;
    s32 max_b = 0;
    u32 p = (u32)palette;
    for (s32 i = 0; i < 0x10; i++, p += 2) {
        u32 v = (u32)*P<u16>(p) << 16;
        s32 r = (s32)(v >> 27);
        s32 g = ((s32)v >> 22) & 0x1F;
        s32 b = ((s32)v >> 17) & 0x1F;
        if (r > max_r) max_r = r;
        if (g > max_g) max_g = g;
        if (b > max_b) max_b = b;
        if (make_grey != 0) {
            s32 lum = LIFT_TRUNC_W_S(((f32)r + ((f32)g * 0.7f) + ((f32)b * 0.4f)) * brightness * 8.0f);
            *P<u16>(p) = (u16)(lum | ~0xFF);
        }
    }
    return (max_r << 19) | (max_g << 11) | (s32)0xFF000000U | (max_b * 8);
}

// func_800E0AF0 (load_menu_picture_rows)
// Loads `row_count` rows of a menu text picture, starting at `first_row`, as a texture
// block. Returns the picture, or 0 if it is not available.
s32 brc_load_menu_picture_rows_dl(u32& dl, s32 first_row, s32 row_count, s32 text) {
    const nm::PictureData d = native::menu_text_picture_data_native(text);
    if (d.picture == 0) {
        return 0;
    }
    u32 p = (u32)d.picture;
    s32 w = (s32)nm::view::PictureFileView(p).width();
    s32 bits = (s32)nm::view::PictureFileView(p).bits();
    s32 bit_off = w * first_row * bits;
    if (bit_off < 0) bit_off += 7;
    s32 px = d.pixels + (bit_off >> 3);
    native::htm_load_ci_texture_block_dl(dl, static_cast<s32>((bits == 8) ? 1 : 0), (s32)nm::view::PictureFileView(p).width(), row_count, px, d.palette);
    return d.picture;
}

s32 brc_load_menu_picture_rows(P<s32> display_list, s32 first_row, s32 row_count, s32 text) {
    u32 dl = static_cast<u32>(*display_list);
    const s32 ret = brc_load_menu_picture_rows_dl(dl, first_row, row_count, text);
    if (ret != 0) {
        *display_list = static_cast<s32>(dl);
    }
    return ret;
}

// func_800E17EC (path_value_at)
// Evaluates an animation path at `at_time` into `out`: linear for two points, spline
// otherwise. Returns 0 (and the last value) when the time is past the end, else -1.
s32 brc_path_value_at(P<void> path, s32 count, s32 at_time, P<f32> out, s32 channel) {
    u32 p = (u32)path;
    s32 i = 0;
    while (i < count && (s32)*P<s16>(p + (u32)(i * 4) + 2) < at_time) {
        i++;
    }
    if (i == count) {
        *out = (f32)*P<s16>(p + (u32)(count * 4) - 4);
        return 0;
    }
    f32 val;
    if (count == 2) {
        s32 y0 = (s32)*P<s16>(p);
        s32 y1 = (s32)nm::view::FramePanelRecView(p).y();
        s32 t1 = (s32)nm::view::FramePanelRecView(p).w();
        val = (f32)((f64)y0 + ((f64)((y1 - y0) * at_time) / (f64)t1));
    } else {
        val = native::brc_path_spline_value(at_time, (s32)p, count, (s32)(brc_addr::menu_camera_path_points + (u32)(channel << 8)));
    }
    *out = val;
    return -1;
}

// func_800E80E0 (slot_choice_row_less_lists)
// Converts a row number in a slot's combined choice lists into an index that does not
// count the list separators before it.
s32 brc_slot_choice_row_less_lists(s32 slot, s32 row) {
    u32 sl = (u32)*P<s32>(brc_addr::slot_lists);
    u32 cl = (u32)*P<s32>(brc_addr::slot_choice_lists);
    s32 count = 0;
    for (s32 list_slot = 0; list_slot < 4; list_slot++) {
        u8 idx = *P<u8>(sl + (u32)(slot * 4 + list_slot));
        u16 len = *P<u16>(cl + (u32)(idx * 4) + 4);
        for (s32 i = 0; i < (s32)len; i++) {
            if (count >= row) {
                return count - list_slot;
            }
            count++;
        }
    }
    return 0;
}

// func_800F1634 (number_digits_text)
// Writes the decimal digits of |number| into a shared buffer and returns its address.
s32 brc_number_digits_text(s32 number) {
    s32 val = (number < 0) ? -number : number;
    s32 div = 1;
    if (val != 0) {
        do {
            div *= 10;
        } while (LIFT_DIV(val, div) != 0);
    }
    if (div >= 10) {
        div /= 10;
    }
    u32 out = brc_addr::number_digits_buffer;
    while (div > 0) {
        s32 q = LIFT_DIV(val, div);
        s32 hi = (s32)(((s64)q * 0x66666667LL) >> 32);
        s32 digit = q - (((hi >> 2) - (q >> 31)) * 10);
        *P<s8>(out++) = (s8)(digit + '0');
        div /= 10;
    }
    *P<s8>(out) = 0;
    return (s32)brc_addr::number_digits_buffer;
}

// func_8010EEE8 (place_at_fixed_spot)
// Places a wrestler at fixed spot `spot` (using the alternate set when flag 1 of flags_8a
// is set), optionally sets his facing, and returns that facing.
s32 brc_place_at_fixed_spot(P<void> wrestler, s32 spot, s32 set_facing) {
    u32 w = (u32)wrestler;
    u32 off = (u32)(spot * 0xC);
    s32 facing;
    if (nm::view::WrestlerView(w).flags_8a() & 1U) {
        nm::view::WrestlerView(w).x_bits() = *P<s32>(brc_addr::fixed_spot_alt_x + off);
        nm::view::WrestlerView(w).y_bits() = *P<s32>(brc_addr::fixed_spot_alt_y + off);
        nm::view::WrestlerView(w).z_bits() = *P<s32>(brc_addr::fixed_spot_alt_z + off);
        facing = *P<s32>(brc_addr::corner_angles + (u32)(spot * 4));
    } else {
        nm::view::WrestlerView(w).x_bits() = *P<s32>(brc_addr::fixed_spot_x + off);
        nm::view::WrestlerView(w).y_bits() = *P<s32>(brc_addr::fixed_spot_y + off);
        nm::view::WrestlerView(w).z_bits() = *P<s32>(brc_addr::fixed_spot_z + off);
        facing = *P<s32>(brc_addr::corner_angles_2 + (u32)(spot * 4));
    }
    if (set_facing != 0) {
        nm::view::WrestlerView(w).facing() = facing;
    }
    return facing;
}

// Host-buffer mirror of misc_measure_text / gam_measure_text_lines_host.
static s32 brc_measure_host_text(const u8* str, s32 style, s32 max_lines) {
    s32 step_bytes = 0;
    s32 stopped = 0;
    s32 byte_pos = 0;
    s32 line_x = 0;
    s32 single_line = style & 1;
    s32 char_w = 0;
    const u8* cur = str;

    for (;;) {
        u8 ch = *cur;
        char_w = 4;
        switch (ch) {
        case 0x24: // '$'
            char_w = 0x14;
            step_bytes = 2;
            break;
        case 0x25: // '%'
            step_bytes = 4;
            if (cur[1] == ch) {
                char_w = native::agm_character_pixel_width_char(ch, style & 0xFFFF);
                step_bytes = 2;
            }
            break;
        case 0x40: // '@'
            char_w = 0;
            step_bytes = 2;
            break;
        case 0x23: // '#'
            step_bytes = 2;
            char_w = native::core_digit_value((s32)cur[1]);
            break;
        case 0x0A: // '\n'
            if (single_line == 0) {
                char_w = 0;
                line_x = 0;
                step_bytes = 1;
            } else {
                stopped = 1;
            }
            break;
        default: {
            char_w = native::agm_character_pixel_width_char(ch, style & 0xFFFF);
            u8 hi = (u8)(ch & 0xF0u);
            step_bytes = (hi == 0x80u || hi == 0x90u || hi == 0xE0u || hi == 0xF0u) ? 2 : 1;
            break;
        }
        }

        if (byte_pos < max_lines && (((*cur == 0u) ? 1 : 0) | stopped) == 0) {
            cur += step_bytes;
            byte_pos += step_bytes;
            line_x += char_w;
            continue;
        }
        break;
    }

    return (line_x & 0xFFFF) | (char_w << 16);
}

// func_80113590 (format_signed_number_padded)
// Formats a number with an optional +/- sign, left-padded with space escapes to `width`
// pixels, into `out`. Returns the end of the written text.
s32 brc_format_signed_number_padded(s32 out, s32 value, s32 sign, s32 max_lines, s32 width) {
    u8 buf[128]{};
    s32 len = 0;
    s32 opts = 0;
    if (sign > 0) {
        buf[0] = (sign == 2) ? static_cast<u8>('+') : static_cast<u8>('-');
        len = 1;
        opts = 0xC0;
    }
    len += native::glc_format_number_host(buf + len, value, opts);
    if (sign < 0) {
        u32 src = static_cast<u32>(sign);
        while (len < 127) {
            u8 ch = *P<u8>(src++);
            buf[len] = ch;
            if (ch == 0u) {
                break;
            }
            ++len;
        }
        buf[len] = 0u;
    }
    s32 text_w = brc_measure_host_text(buf, 0, max_lines) & 0xFFFF;
    s32 after_pad = static_cast<s32>(native::awa_write_space_escapes(out, width - text_w).a);
    u32 dst = static_cast<u32>(after_pad);
    for (s32 i = 0; i <= len; ++i) {
        *P<u8>(dst + static_cast<u32>(i)) = buf[i];
    }
    return static_cast<s32>(dst + static_cast<u32>(len));
}

// func_8011AC58 (move_point_toward)
// Moves a 3D point toward a target by `step_length` units, snapping to the target when
// it is closer than that.
void brc_move_point_toward(P<void> point, P<void> target, s32 step_length) {
    u32 p = (u32)point;
    u32 t = (u32)target;
    f32 px, py, pz, tx, ty, tz;
    nm::state::read_vec3f(p, px, py, pz);
    nm::state::read_vec3f(t, tx, ty, tz);
    f32 dx = tx - px;
    f32 dy = ty - py;
    f32 dz = tz - pz;
    f32 dist = native::math_sqrtf(static_cast<f32>(dx * dx + dy * dy + dz * dz));
    if (dist == 0.0f) {
        return;
    }
    f32 step = (f32)step_length;
    if (dist < step) {
        nm::state::write_vec3f(p, tx, ty, tz);
    } else {
        nm::state::write_vec3f(p, px + (dx * step) / dist, py + (dy * step) / dist, pz + (dz * step) / dist);
    }
}

// func_80126418 (draw_bracket_match_entrant)
// Draws one entrant plate of a bracket match. The line's direction decides which entrant
// and which end points are used; the plate is flagged when that entrant lost.
void brc_draw_bracket_match_entrant(P<s32> arg0, s32 menu_row, P<void> line, P<void> points, P<void> match, s32 flags) {
    u32 ln = (u32)line;
    u32 pts = (u32)points;
    u32 m = (u32)match;
    s16 x0 = nm::view::VertexView(ln).x();
    s16 x2 = nm::view::VertexView(ln).z();
    s8 res = nm::view::TournamentMatchRecView(m).slot();
    s8 entrant;
    s32 lose_res;

    if ((x0 < 0 && x0 < x2) || (x0 > 0 && x2 < x0)) {
        nm::view::BracketLinePointsView(pts).x0() = static_cast<u16>(nm::view::VertexView(ln).z());        nm::view::BracketLinePointsView(pts).y0() = static_cast<u16>(nm::view::VertexView(ln).y());        nm::view::BracketLinePointsView(pts).x1() = static_cast<u16>(nm::view::VertexView(ln).x());        entrant = nm::view::TournamentMatchRecView(m).entrant_a();
        lose_res = 2;
    } else {
        nm::view::BracketLinePointsView(pts).x0() = static_cast<u16>(nm::view::VertexView(ln).x());        nm::view::BracketLinePointsView(pts).y0() = nm::view::VertexView(ln).flag();        nm::view::BracketLinePointsView(pts).x1() = static_cast<u16>(nm::view::VertexView(ln).z());        entrant = nm::view::TournamentMatchRecView(m).entrant_b();
        lose_res = 1;
    }
    s32 fl = flags;
    if ((s32)res == lose_res) {
        fl |= 0x200;
    }
    native::rom_draw_bracket_entrant_plate(arg0, P<void>((u32)menu_row), P<void>(pts), (s32)entrant, (u32)fl);
}

// func_8012EEB4 (begin_tournament_from_picks)
// Starts a tournament from the current picks: two entrants go to seeding or a one-on-one
// select, three or more start the bracket. Returns the next screen.
s32 brc_begin_tournament_from_picks(void) {
    s32 screen = (s32)nm::menu_screen();
    native::gwm_init_tournament_entrants();
    s32 ec = (s32)*P<s16>(brc_addr::entrant_count);
    if (ec == 2) {
        if (*P<s32>(brc_addr::tournament_kind) & 0x80) {
            native::awa_set_seeding_page_labels(4);
            return screen;
        }
        native::gce_set_match_flags_from_kind();
        nm::match_flags() &= (s32)0xF7FFFFFFU;
        return native::gta_start_one_on_one_select();
    }
    if (ec >= 3) {
        s32 next = native::tfs_start_tournament();
        if (*P<s32>(brc_addr::tournament_kind) & 0x80) {
            next = native::caa_next_tournament_match();
        }
        return next;
    }
    return screen;
}

// func_80133668 (step_option_row_choice)
// Steps an option row's choice from the pad: up/down (also L/R and C-Up/C-Down) step with
// wrap, left/right jump by 8 on lists of nine or more. Returns -1 and plays a sound when
// the choice changed, else 0.
s32 brc_step_option_row_choice(P<void> row) {
    u32 r = (u32)row;
    if (nm::view::MenuRowView(r).slide_offset() != 0) {
        return 0;
    }
    u32 opt = brc_addr::option_row_table + (u32)(nm::view::MenuRowView(r).label_index() * 0xA);
    u16 rep = *P<u16>(brc_addr::pad_repeat);
    if (rep & 0x828U) {
        u8 c = (u8)(static_cast<u8>(nm::view::MenuRowView(r).choice()) - 1U);
        if (c & 0x80U) {
            c = (u8)(nm::view::OptionRowChoiceView(opt).current() - 1U);
        }
        nm::view::MenuRowView(r).choice() = c;
    } else if (rep & 0x414U) {
        u8 c = (u8)(static_cast<u8>(nm::view::MenuRowView(r).choice()) + 1U);
        if ((s32)(s8)c >= (s32)nm::view::OptionRowChoiceView(opt).count()) {
            c = 0;
        }
        nm::view::MenuRowView(r).choice() = c;
    } else if (nm::view::OptionRowChoiceView(opt).count() >= 9U) {
        if ((rep & 0x200U) && nm::view::MenuRowView(r).choice() >= 8) {
            nm::view::MenuRowView(r).choice() = (u8)(nm::view::MenuRowView(r).choice() - 8);
        } else if ((rep & 0x100U) && nm::view::MenuRowView(r).choice() < 8) {
            u8 c8 = (u8)(nm::view::MenuRowView(r).choice() + 8);
            u16 cnt = nm::view::OptionRowChoiceView(opt).count();
            nm::view::MenuRowView(r).choice() = ((s32)(s8)c8 < (s32)cnt) ? c8 : (u8)(cnt - 1U);
        }
    }
    if (static_cast<s8>(nm::view::MenuRowView(r).stored_choice()) != nm::view::MenuRowView(r).choice()) {
        *P<s32>(brc_addr::menu_sound) = 0x404;
        nm::view::MenuRowView(r).stored_choice() = nm::view::MenuRowView(r).choice();
        return -1;
    }
    return 0;
}

// func_8013C88C (show_data_page_card_list)
// Switches the data page to the card list: restyles row 8, counts the card matches in
// use to size the list, and returns the next page step (0xD).
s32 brc_show_data_page_card_list(void) {
    u32 row8 = static_cast<u32>(nm::data_page_rows()) + 0x440;
    nm::view::MenuRowView(row8).style() = P<void>((s32)brc_addr::menu_row_style_33);    nm::view::MenuRowView(row8).y() = 0.0f;    nm::view::MenuRowView(row8).label() = 0x3400;
    nm::view::MenuRowView(row8).flags() &= 0xFFF0U;

    s32 i = 0;
    while (i < 0x19 && nm::view::PresetRecordView(nm::addr::card_entries + static_cast<u32>(i * 0x22)).superstar(0) != 0) {
        i++;
    }
    nm::view::MenuRowView(row8).kind_data() = (s16)i;
    nm::view::MenuRowView(row8).list_top() = 0;
    nm::view::MenuRowView(row8).list_count() = (i < 5) ? 0 : (s16)(i - 4);
    nm::data_page_cursor() = 4;
    return 0xD;
}

// func_8013CC3C (copy_or_swap_titles)
// Copies title record `a` over `b`, or swaps them when action is 0x632, and marks the
// affected list halves for redraw.
void brc_copy_or_swap_titles(s32 a, s32 b, s32 action) {
    u32 rec_a = brc_addr::titles + static_cast<u32>(a * 0x34);
    u32 rec_b = brc_addr::titles + static_cast<u32>(b * 0x34);
    nm::native_data::TitleRecord ta{};
    nm::state::read_title_record_raw(rec_a, ta);
    if (action == 0x632) {
        nm::native_data::TitleRecord tb{};
        nm::state::read_title_record_raw(rec_b, tb);
        nm::state::write_title_record_raw(rec_a, tb);
        nm::state::write_title_record_raw(rec_b, ta);
        nm::data_page_tab() = static_cast<u16>(nm::data_page_tab() | ((a >= 7) ? 0x20U : 0x40U));
    } else {
        nm::state::write_title_record_raw(rec_b, ta);
    }
    const auto scr_cur = nm::view::ScreenRecordView(brc_addr::data_page_screen_record).cursor();
    scr_cur = static_cast<u16>(static_cast<u16>(scr_cur) | ((b >= 7) ? 0x20U : 0x40U));
}

// func_80142834 (step_widget_glow)
// Pulses a widget's glow: advances its phase, sets alpha to 223 +/- 32 and writes it
// into every vertex.
void brc_step_widget_glow(P<void> widget) {
    u32 w = (u32)widget;
    f32 step = (f32)((f64)nm::view::WidgetView(w).fade_step() + *P<f64>(brc_addr::f64_0p12566370964050294));
    if (step >= 6.2831855f) {
        step -= 6.2831855f;
    }
    nm::view::WidgetView(w).fade_step() = step;
    f32 s = native::math_sinf(step);
    nm::view::WidgetView(w).alpha() = (s * 32.0f) + 223.0f;

    u32 v = (u32)*P<P<void>>(w + nm::field::Widget::vertices);
    s32 vcnt = (s32)nm::view::WidgetView(w).vertex_count();
    for (s32 i = 0; i < vcnt; i++, v += 0x10) {
        f32 a = nm::view::WidgetView(w).alpha();
        if (a >= 2.1474836e9f) {
            nm::view::VtxView(v).a_() = (s8)(LIFT_TRUNC_W_S(a - 2.1474836e9f) | (s32)0x80000000U);
        } else {
            nm::view::VtxView(v).a_() = (s8)LIFT_TRUNC_W_S(a);
        }
    }
}

// func_801453D4 (slide_frame_overlay_rows)
// Starts the slide-in of frame overlay rows 13-15 (13 and 14 only if not hidden).
void brc_slide_frame_overlay_rows(void) {
    u32 rows = static_cast<u32>(nm::frame_overlay_rows());
    u32 r15 = rows + 15 * 0x88;
    native::menu_start_row_slide((s32)r15, 1, 0x30, 0xC0);
    nm::view::MenuRowView(r15).x() = (f32)nm::view::MenuRowView(r15).list_top();
    nm::view::MenuRowView(r15).y() = (f32)nm::view::MenuRowView(r15).list_count();

    u32 r13 = rows + 13 * 0x88;
    if (!(nm::view::MenuRowView(r13).flags() & 1U)) {
        native::menu_start_row_slide((s32)r13, 1, 0x30, 0xC0);
        nm::view::MenuRowView(r13).x() = (f32)nm::view::MenuRowView(r13).list_top();
        nm::view::MenuRowView(r13).y() = (f32)nm::view::MenuRowView(r13).list_count();
        nm::view::MenuRowView(r13).word_5c() = static_cast<u16>(nm::view::MenuRowView(r13).word_78());
    }
    u32 r14 = rows + 14 * 0x88;
    if (!(nm::view::MenuRowView(r14).flags() & 1U)) {
        native::menu_start_row_slide((s32)r14, 1, 0x30, 0xC0);
        nm::view::MenuRowView(r14).x() = (f32)nm::view::MenuRowView(r14).list_top();
        nm::view::MenuRowView(r14).y() = (f32)nm::view::MenuRowView(r14).list_count();
        nm::view::MenuRowView(r14).word_5c() = static_cast<u16>(nm::view::MenuRowView(r14).word_78());
    }
}

// func_801463F0 (step_menu_backdrop)
// Animates the menu backdrop: cycles its part pool every other frame, applies any pending
// quarter turn, and rebuilds the world matrices of its three objects.
void brc_step_menu_backdrop(void) {
    u32 fc = *P<u32>(brc_addr::backdrop_frame_counter) + 1U;
    *P<u32>(brc_addr::backdrop_frame_counter) = fc;
    if ((fc & 1U) == 0) {
        u32 seq_idx = (fc >> 1) - ((fc / 98U) * 0x31U);
        u8 pool_idx = *P<u8>(brc_addr::menu_backdrop_frame_sequence + seq_idx);
        s32 pool = *P<s32>(brc_addr::menu_backdrop_part_pools + (u32)pool_idx * 4U);
        native::util_set_word_10((s32)brc_addr::menu_backdrop_object_b, pool);
    }
    u16 tflags = *P<u16>(brc_addr::backdrop_turn_flags);
    if (tflags & 0xF0U) {
        u16 rem = (u16)(*P<u16>(brc_addr::backdrop_turn_frames) - 1U);
        *P<u16>(brc_addr::backdrop_turn_frames) = rem;
        if (rem == 0) {
            *P<u16>(brc_addr::backdrop_turn_flags) = (u16)(tflags & 0xFF0FU);
        }
        s32 step_deg = (s32)rem * (s32)*P<u16>(brc_addr::backdrop_turn_step);
        s32 deg = (*P<u16>(brc_addr::backdrop_turn_flags) & 1U) ? (0x5A - step_deg) : step_deg;
        native::agm_make_rotation_xyz((s32)brc_addr::backdrop_object_c_matrix, 0.0f, (f32)deg, 0.0f);
        native::math_mtx_set_translation((s32)brc_addr::backdrop_object_c_matrix, 0x440E8000, 0, -0x3BD10000);
    }
    native::gameplay_scene_world_matrices((s32)brc_addr::menu_backdrop_object_a);
    native::gameplay_scene_world_matrices((s32)brc_addr::menu_backdrop_object_b);
    native::gameplay_scene_world_matrices((s32)brc_addr::backdrop_object_c_bone);
}

// func_8000214C (point_is_left_of_on_screen)
// Returns 1 if the first point projects further left on screen than the second, using the
// camera matrix.
s32 brc_point_is_left_of_on_screen(P<void> point, P<void> point_2) {
    u32 cm = brc_addr::camera_matrix;
    f32 m0 = nm::view::MtxFView(cm).m00(), m2 = nm::view::MtxFView(cm).m02();
    f32 m4 = nm::view::MtxFView(cm).m10(), m6 = nm::view::MtxFView(cm).m12();
    f32 m8 = nm::view::MtxFView(cm).m20(), m10 = nm::view::MtxFView(cm).m22();
    f32 m12 = nm::view::MtxFView(cm).m30(), m14 = nm::view::MtxFView(cm).m32();
    f64 add = *P<f64>(brc_addr::f64_1000);

    u32 p1 = (u32)point, p2 = (u32)point_2;
    f32 x1 = nm::view::Vec3fView(p1).x(), y1 = nm::view::Vec3fView(p1).y(), z1 = nm::view::Vec3fView(p1).z();
    f32 x2 = nm::view::Vec3fView(p2).x(), y2 = nm::view::Vec3fView(p2).y(), z2 = nm::view::Vec3fView(p2).z();

    f32 sx1 = (m0 * x1 + m4 * y1 + m8 * z1 + m12) / (f32)((f64)(m2 * x1 + m6 * y1 + m10 * z1 + m14) + add);
    f32 sx2 = (m0 * x2 + m4 * y2 + m8 * z2 + m12) / (f32)((f64)(m2 * x2 + m6 * y2 + m10 * z2 + m14) + add);
    return (sx1 < sx2) ? 1 : 0;
}

// func_800043D0 (find_flash_header)
// Scans every flash page for save headers and keeps the newest (highest generation, then
// write count). Returns 0 if one was found, else -1.
s32 brc_find_flash_header(void) {
    s32 result = -1;
    native::mem_zero_bytes((s32)brc_addr::flash_header_last_page, 0x80);
    for (s32 page = 0; page < 0x3FE; page++) {
        if (native::hfs_read_flash_page(page) == 0 &&
            native::qcs_flash_header_is_valid((s32)brc_addr::flash_read_page_data) == 0 &&
            *P<s16>(brc_addr::flash_read_page_kind) == 0x4000) {
            u32 pg_gen = *P<u32>(brc_addr::flash_read_page_data);
            u32 cur_gen = *P<u32>(brc_addr::flash_header_generation);
            if (cur_gen < pg_gen ||
                (pg_gen == cur_gen && *P<u32>(brc_addr::flash_header_write_count) < *P<u32>(brc_addr::flash_read_page_write_count))) {
                native::mem_copy_memory((s32)(brc_addr::flash_read_page_data - 8), (s32)(brc_addr::flash_header_generation - 8), 0x80);
                result = 0;
            }
        }
    }
    return result;
}

// func_8000BDF0 (release_shared_file)
// Drops one reference to a shared file; when nothing else still holds it, it is unlinked and freed.
void brc_release_shared_file(s32 data) {
    u32 cur = (u32)*P<P<void>>(brc_addr::shared_files);
    u32 prev = 0;
    while (cur != 0 && static_cast<s32>(P<void>(nm::view::SharedFileView(cur).data()).a) != data) {
        prev = cur;
        cur = (u32)*P<P<void>>(cur + 0);
    }
    if (cur == 0) {
        return;
    }
    u16 users = (u16)(static_cast<u16>(nm::view::SharedFileView(cur).users()) - 1U);
    nm::view::SharedFileView(cur).users() = static_cast<s16>(users);    if (users == 0) {
        P<void> next = *P<P<void>>(cur + 0);
        if (prev == 0) {
            *P<P<void>>(brc_addr::shared_files) = next;
        } else {
            *P<P<void>>(prev + 0) = next;
        }
        s32 blk = static_cast<s32>(P<void>(nm::view::SharedFileView(cur).data()).a);
        native::mem_heap_free(blk);
        nm::view::SharedFileView(cur).data() = P<void>(0);        native::mem_heap_free((s32)cur);
    }
}

// func_8000C58C (set_up_bone_part)
// Binds a model part to a bone: loads its mesh, creates the bone's draw object from the
// part's points and commands, adds it to the draw list and links the bone into the skeleton.
void brc_set_up_bone_part(P<void> bone, P<void> part, s32 pool, s32 mesh, s32 parent_bone, s32 child_bone, s32 next_bone) {
    u32 b = (u32)bone;
    u32 p = (u32)part;
    nm::view::ModelPartView(p).pool() = pool;
    native::sls_load_mesh((s32)p, (s32)(s16)mesh);

    nm::view::BoneView(b).part_flag_6() = nm::view::ModelPartView(p).flag_6();
    nm::view::BoneView(b).vertices() = nm::view::ModelPartView(p).points();
    native::eng_give_bone_draw_object((s32)b, (s32)nm::view::ModelPartView(p).point_count());

    u32 dobj = (u32)nm::view::BoneView(b).draw_object();
    nm::view::DrawObjectView(dobj).flags() = 1;
    nm::view::DrawObjectView(dobj).mesh() = nm::view::ModelPartView(p).points();
    nm::view::DrawObjectView(dobj).point_count() = (s16)(s8)static_cast<u8>(nm::view::ModelPartView(p).point_count());
    nm::view::DrawObjectView(dobj).first_point() = (s16)(s8)static_cast<u8>(nm::view::ModelPartView(p).first_point());

    s32 cmds = nm::view::ModelPartView(p).commands();
    if (cmds != 0) {
        nm::view::DrawObjectView(dobj).pool() = cmds;
    } else {
        s32 tri_cmds = nm::view::ModelPartView(p).triangle_commands();
        if (tri_cmds != 0) {
            nm::view::DrawObjectView(dobj).pool() = tri_cmds;
        }
    }
    native::qcs_add_to_draw_list_once((s32)b);
    nm::view::BoneView(b).parent() = P<void>(parent_bone);    nm::view::BoneView(b).child() = P<void>(child_bone);    nm::view::BoneView(b).next() = P<void>(next_bone);}

// func_800151A0 (set_bone_drawn_by_side)
// Chooses when a bone is drawn relative to the ring: always (4) backstage or above the
// ring interior, otherwise by which ring side it is on and whether that side faces the camera.
void brc_set_bone_drawn_by_side(P<void> bone, f32 x, f32 y, f32 z) {
    s32 area = (s32)nm::camera_area();
    s32 side_bits;
    if (area >= 0xA && area != 0x1E) {
        side_bits = 4;
    } else {
        bool inside_inner = (native::math_fabsf(x) < 224.0f) &&
                            (native::math_fabsf(z) < 224.0f);
        bool inside_upper = !inside_inner &&
                            (*P<f64>(brc_addr::f64_90) <= (f64)y) &&
                            (native::math_fabsf(x) < 230.0f) &&
                            (native::math_fabsf(z) < 230.0f);
        if (inside_inner || inside_upper) {
            side_bits = 4;
        } else {
            s32 side = (((f64)(x + z) < 0.0) ? 2 : 0) | (((f64)(x - z) < 0.0) ? 1 : 0);
            if (*P<f64>(brc_addr::f64_90_2) <= (f64)y &&
                (s16)native::phys_inside_area_bounds(x, z) != 0) {
                side_bits = (native::cam_ring_side_faces_camera(side) == 0) ? 1 : 2;
            } else {
                side_bits = nm_arg<s32>(native::cam_ring_side_faces_camera(side));
            }
        }
    }
    nm::view::BoneView(bone).hidden() = (s8)side_bits;
}

// func_800266E4 (write_bits)
// Host-cursor variant: writes `count` bits of `value` at a bit cursor. Returns the bits of
// space left, or -1 if the write would overflow the buffer.
s32 brc_write_bits_native(nm::BitCursor& cursor, s32 value, s32 count) {
    if (count != 0) {
        s32 bit = (s32)cursor.bit;
        u16 byte = cursor.byte;
        u32 nbytes = (u32)(bit + count + 7) >> 3;
        if ((u32)cursor.size < (u32)byte + nbytes) {
            return -1;
        }
        u32 v = (u32)value << (bit & 31);
        u32 dst = cursor.data + (u32)byte;
        for (u32 i = 0; i < nbytes; i++, dst += 1) {
            *P<u8>(dst) = (u8)(*P<u8>(dst) | (v & 0xFFU));
            v >>= 8;
        }
        cursor.byte = (u16)(byte + ((u32)(bit + count) >> 3));
        cursor.bit = (u8)((bit + count) & 7);
    }
    return ((((s32)cursor.size - (s32)cursor.byte) * 8) + 8) - (s32)cursor.bit;
}

// func_800266E4 (write_bits)
// Writes `count` bits of `value` at a bit cursor. Returns the bits of space left, or -1
// if the write would overflow the buffer.
s32 brc_write_bits(P<void> cursor, s32 value, s32 count) {
    u32 c = (u32)cursor;
    if (count != 0) {
        s32 bit = (s32)nm::view::BitCursorView(c).bit();
        u16 byte = nm::view::BitCursorView(c).byte();
        u32 nbytes = (u32)(bit + count + 7) >> 3;
        if ((u32)nm::view::BitCursorView(c).size() < (u32)byte + nbytes) {
            return -1;
        }
        u32 v = (u32)value << (bit & 31);
        u32 dst = (u32)nm::view::BitCursorView(c).data() + (u32)byte;
        for (u32 i = 0; i < nbytes; i++, dst += 1) {
            *P<u8>(dst) = (u8)(*P<u8>(dst) | (v & 0xFFU));
            v >>= 8;
        }
        nm::view::BitCursorView(c).byte() = (u16)(byte + ((u32)(bit + count) >> 3));
        nm::view::BitCursorView(c).bit() = (u8)((bit + count) & 7);
    }
    return ((((s32)nm::view::BitCursorView(c).size() - (s32)nm::view::BitCursorView(c).byte()) * 8) + 8) - (s32)nm::view::BitCursorView(c).bit();
}

// func_8002DE18 (n_allocate_pvoice)
// Finds a physical voice for the synthesizer: a free one if available, otherwise the
// lowest-priority active voice at or below `priority`. Returns 1 if a voice was stolen.
s32 brc_n_allocate_pvoice_host(u32* out_pv, s32 priority) {
    u32 synth = (u32)*P<P<void>>(brc_addr::n_synth);
    P<void> pv = *P<P<void>>(synth + 0x14);
    if (pv == P<void>(0)) {
        pv = *P<P<void>>(synth + 0x4);
    }
    if (pv != P<void>(0)) {
        if (out_pv != nullptr) {
            *out_pv = pv.a;
        }
        native::menu_unlink_from_list((s32)(u32)pv);
        native::core_al_link((s32)(u32)pv, P<P<void>>((s32)((u32)*P<P<void>>(brc_addr::n_synth) + 0xC)));
        return 0;
    }
    u32 cur = (u32)*P<P<void>>(synth + 0xC);
    s32 found = 0;
    u32 prio = static_cast<u32>(priority);
    while (cur != 0) {
        u32 v = (u32)*P<P<void>>(cur + 8);
        if ((s32)(s16)prio >= (s32)nm::view::ALPVoiceView(v).offset() && nm::view::NPVoiceView(cur).offset() == 0) {
            if (out_pv != nullptr) {
                *out_pv = cur;
            }
            found = 1;
            prio = (u32)nm::view::ALPVoiceView(v).offset_u();
        }
        cur = (u32)*P<P<void>>(cur + 0);
    }
    return found;
}

s32 brc_n_allocate_pvoice(P<P<void>> out, u32 priority) {
    u32 pv_addr = 0;
    s32 stolen = brc_n_allocate_pvoice_host(&pv_addr, static_cast<s32>(priority));
    if (pv_addr != 0) {
        *out = P<void>(pv_addr);
    }
    return stolen;
}

// func_8003B320 (pfs_request_one_channel)
// Builds a PIF command block that sends one status-type command to a single controller
// channel (earlier channels are skipped with zero bytes).
void brc_pfs_request_one_channel(s32 channel, s32 command) {
    *P<s8>(brc_addr::pif_last_command) = (s8)0xFE;
    *P<s32>(brc_addr::pak_pif_status) = 1;
    u32 dst = brc_addr::pak_pif_buffer;
    for (s32 i = 0; i < channel; i++, dst += 1) {
        *P<s8>(dst) = 0;
    }
    nm::view::PifCmdPacketView(dst).tx_len() = 1;    nm::view::PifCmdPacketView(dst).rx_len() = 3;    nm::view::PifCmdPacketView(dst).cmd() = static_cast<u8>((s8)command);    nm::view::PifCmdPacketView(dst).arg0() = (s8)0xFF;    nm::view::PifCmdPacketView(dst).arg1() = -1;    nm::view::PifCmdPacketView(dst).arg2() = -1;    nm::view::PifCmdPacketView(dst).byte_6_s() = (s8)0xFE;
}

// func_8003E600 (vi_init)
// Initializes the video interface: clears both VI contexts, selects the mode for the
// console's TV type, waits for the top of the frame and blanks the display.
void brc_vi_init(void) {
    native::mem_zero_bytes((s32)brc_addr::vi_contexts, 0x60);
    s32 tv = *P<s32>(brc_addr::tv_type);
    *P<s32>(brc_addr::vi_current_context) = (s32)brc_addr::vi_contexts;
    *P<s16>(brc_addr::vi_contexts_1_retrace_count) = 1;
    *P<s16>(brc_addr::vi_contexts_0_retrace_count) = 1;
    *P<P<void>>(brc_addr::vi_next_context) = P<void>(brc_addr::vi_contexts_1);
    s32 fb = brc_hi(brc_addr::tv_type);
    *P<s32>(brc_addr::vi_contexts_1_frame_buffer) = fb;
    *P<s32>(brc_addr::vi_contexts_0_frame_buffer) = fb;

    u32 mode = (tv == 0) ? brc_addr::vi_init_mode_pal
             : ((tv == 2) ? brc_addr::vi_init_mode_mpal : brc_addr::vi_init_mode_ntsc);
    *P<s32>(brc_addr::vi_contexts_1_mode) = (s32)mode;

    u32 nxt = (u32)*P<P<void>>(brc_addr::vi_next_context);
    u32 nxt_mode = (u32)*P<P<void>>(nxt + 8);
    *P<s16>(nxt) = 0x20;
    nm::view::AcmdView(nxt).w3() = nm::view::PairWordView(nxt_mode).second();

    while (*P<u32>(0xA4400010U) >= 0xBU) {
    }
    *P<s32>(0xA4400000U) = 0;
    native::maf_vi_swap_context();
}

// func_80040280 (s64_to_float)
// Converts a signed 64-bit integer (high/low words) to a float by normalising the
// mantissa and building the IEEE bits directly.
f32 brc_s64_to_float(u32 high, u32 low, s32 arg2) {
    (void)arg2;
    if ((high | low) == 0) {
        return 0.0f;
    }
    u32 lo = low;
    u32 hi = high;
    u32 sign = 0;
    if (hi & 0x80000000U) {
        lo = ~lo + 1U;
        hi = ~hi + (lo == 0 ? 1U : 0U);
        sign = 0x80000000U;
    }
    s32 exp = 0xB6;
    if (hi & 0xFF000000U) {
        do {
            hi >>= 1;
            exp++;
        } while (hi & 0xFF000000U);
    } else {
        while (!(hi & 0x800000U)) {
            hi = (hi << 1) | (lo >> 31);
            lo <<= 1;
            exp--;
        }
    }
    u32 bits = (hi & 0x7FFFFFU) | ((u32)exp << 23) | sign;
    return __builtin_bit_cast(f32, bits);
}

// func_800E9788 (ask_delete_pak_note)
// Shows the "delete this note?" prompt for the selected Controller Pak note. On yes the
// note is deleted and the note list reloaded; cancel returns to the note list.
void brc_ask_delete_pak_note(void) {
    s32 note = *P<s32>(brc_addr::save_request);
    s32 txt = native::sh_pak_note_text(note);
    native::hooks_sprite_request(txt, 0x60, 0x38, 0x30, 1);

    s32 sz = native::sh_pak_note_size(*P<s32>(brc_addr::save_request));
    if (sz < 0) sz += 0xFF;
    native::ui_request_string(static_cast<s32>((sz >> 8) + (*P<s32>(brc_addr::save_request) << 24)), 0x17C, 0x38, 0x30, 0x101);
    native::hooks_sprite_request(0xF5C5, 0xF0, 0x64, 0x30, 0xC00);

    s32 ans = native::hfs_run_yes_no_choice(0xF5C2, 6);
    if (ans == -1) {
        nm::front_end_sequence() = 0x52;
        return;
    }
    if (ans == 1) {
        native::gta_delete_pak_note_at(*P<s32>(brc_addr::save_request));
        native::misc_free_pak_notes();
        native::glc_read_pak_notes(*P<s32>(brc_addr::pak_notes_pak));
        *P<s32>(brc_addr::save_request) = (native::util_pak_notes_used() != 0) ? 0 : -1;
        nm::front_end_sequence() = 0x52;
    }
}

// func_800EA474 (wrestler_state_108_grapple_shove)
// State 108 handler (shoved out of a grapple): keeps the wrestler out of walls, starts
// the shove animation and then waits for it to end.
void brc_wrestler_state_108_grapple_shove(P<void> step) {
    u32 st = (u32)step;
    native::eng_push_out_of_walls(static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a), 0x3F800000, 0, 2);

    u32 his = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a);
    s32 phase = nm::view::WrestlerView(his).phase();
    if (phase != 0) {
        if (phase == 1) {
            native::maf_on_animation_ending((s32)st, 0);
        }
        return;
    }
    native::ama_start_animation((s32)his, 0x2E69, 3);
    his = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a);
    s32 np = nm::view::WrestlerView(his).phase() + 1;
    nm::view::WrestlerView(his).phase() = np;
}

// func_800EC6B4 (centre_story_chart_on_node)
// Sets the story chart's scroll target so the current story node is centred, clamped to
// the chart's bounds.
void brc_centre_story_chart_on_node(void) {
    s32 place = native::sls_story_chapter_of_node((s32)*P<u16>(brc_addr::story_node));
    s32 row = place >> 4;
    u32 count = (u32)*P<u8>(brc_addr::story_chart_row_nodes + (u32)row);
    s32 sx = 0;
    if (count >= 6U) {
        sx = ((((place & 0xF) * 2) + 1) - (s32)count) * 0x10;
        s32 lim = ((s32)count - 6) * 0x10;
        if (sx < -lim) sx = -lim;
        if (sx > lim) sx = lim;
    }
    s32 sy = (row << 5) - 0x40;
    if (sy < 0) sy = 0;
    s32 max_y = ((s32)*P<u8>(brc_addr::story_chart_rows) << 5) - 0x90;
    if (sy > max_y) sy = max_y;
    *P<s16>(brc_addr::chart_scroll_target_x) = (s16)sx;
    *P<s16>(brc_addr::chart_scroll_target_y) = (s16)sy;
}

// func_8010B6A4 (set_entrance_flag_80104CFC)
// Sets the front-end controller value to 5 during the entrance steps that use it, else 0.
void brc_set_entrance_flag_80104CFC(void) {
    s32 seq = nm::front_end_sequence();
    bool match = (seq >= 3 && seq <= 7) || (seq >= 9 && seq <= 13) ||
                 (seq >= 15 && seq <= 19) || (seq >= 21 && seq <= 28) ||
                 (seq >= 31 && seq <= 34);
    *P<s32>(brc_addr::front_end_controller) = match ? 5 : 0;
}

// func_801109D8 (try_running_ground_strike)
// While running with B held: if a downed opponent in the same area is within reach and
// roughly ahead, switches to the running ground strike state (0x62). Returns 1 if started.
s32 brc_try_running_ground_strike(P<void> step) {
    s32 reach_angle = 0;
    u32 st = (u32)step;
    if (!(nm::view::StepContextView(st).controls_held() & 0x4000U)) {
        return 0;
    }
    u32 his = (u32)nm::view::StepContextView(st).his_record();
    u32 tgt = (u32)nm::view::StepContextView(st).target_record();
    if (!(nm::view::WrestlerView(his).area_bits() & nm::view::WrestlerView(tgt).area_bits() & 0x3C5U)) {
        return 0;
    }
    if (!(nm::view::WrestlerView(tgt).flags_80() & 8U)) {
        return 0;
    }
    if (native::agm_within_reach_native((s32)his, P<void>(tgt), 130.0f, &reach_angle, 0) == 0) {
        return 0;
    }
    his = (u32)nm::view::StepContextView(st).his_record();
    s32 diff = native::math_angle_difference(reach_angle, nm::view::WrestlerView(his).facing());
    s32 mag = native::math_iabs(diff);
    if (mag < 0x200) {
        native::wh_change_state((s32)nm::view::StepContextView(st).his_record(), 0x62);
        return 1;
    }
    return 0;
}

// func_801117E4 (try_hop_over_lying_man)
// While running, checks for hopping over a lying man on C-Down. Returns 1 to hop, 2 if
// this man was already hopped, 0 otherwise.
s32 brc_try_hop_over_lying_man(P<void> runner, P<void> man, s32 buttons) {
    u32 r = (u32)runner;
    u32 m = (u32)man;
    u16 rflags = nm::view::WrestlerView(r).run_flags();
    if ((rflags & 0x20U) || !(buttons & 4) ||
        !(nm::view::WrestlerView(r).area_bits() & nm::view::WrestlerView(m).area_bits() & 0x3C5U) ||
        !(nm::view::WrestlerView(m).flags_80() & 8U)) {
        return 0;
    }
    if (nm::view::WrestlerView(r).last_hopped() == (s32)nm::view::WrestlerView(m).slot()) {
        return 2;
    }
    s32 heading = (rflags & 0x2000U) ? nm::view::WrestlerView(r).run_heading() : nm::view::WrestlerView(r).facing();
    s32 ang = native::math_angle_to((s32)(r + 0x120), (s32)(m + 0x120));
    s32 diff = native::math_angle_difference(ang, heading);
    if (native::math_iabs(diff) < 0x2AA) {
        nm::view::WrestlerView(r).last_hopped() = (s32)nm::view::WrestlerView(m).slot();
        if (nm::view::WrestlerView(r).run_flags() & 0x2000U) {
            nm::view::WrestlerView(r).facing() = nm::view::WrestlerView(r).run_heading();
        }
        return 1;
    }
    return 0;
}

// func_8011C004 (fill_quad_vertices_from_spans)
// Fills four quad vertices from X and Y spans with texture coordinates (s0,t0)-(s1,t1).
void brc_fill_quad_vertices_from_spans(P<void> vtx, P<void> xs, P<void> ys, s32 s0, s32 t0, s32 s1, s32 t1) {
    u32 v = (u32)vtx;
    u16 x0 = nm::view::SpanEndPairView(xs).lo(), x1 = nm::view::SpanEndPairView(xs).hi();
    u16 y0 = nm::view::SpanEndPairView(ys).lo(), y1 = nm::view::SpanEndPairView(ys).hi();
    s16 sf0 = (s16)(s0 << 5), sf1 = (s16)(s1 << 5);
    s16 tf0 = (s16)(t0 << 5), tf1 = (s16)(t1 << 5);

    nm::view::VertexView(nm::view::VertexView(v)[0].addr()).x() = x0; nm::view::VertexView(nm::view::VertexView(v)[0].addr()).y() = y0; nm::view::VertexView(v)[0].z() = 0; nm::view::VertexView(v)[0].s() = sf0; nm::view::VertexView(v)[0].t() = tf0;
    nm::view::VertexView(nm::view::VertexView(v)[1].addr()).x() = x1; nm::view::VertexView(nm::view::VertexView(v)[1].addr()).y() = y0; nm::view::VertexView(v)[1].z() = 0; nm::view::VertexView(v)[1].s() = sf1; nm::view::VertexView(v)[1].t() = tf0;
    nm::view::VertexView(nm::view::VertexView(v)[2].addr()).x() = x0; nm::view::VertexView(nm::view::VertexView(v)[2].addr()).y() = y1; nm::view::VertexView(v)[2].z() = 0; nm::view::VertexView(v)[2].s() = sf0; nm::view::VertexView(v)[2].t() = tf1;
    nm::view::VertexView(nm::view::VertexView(v)[3].addr()).x() = x1; nm::view::VertexView(nm::view::VertexView(v)[3].addr()).y() = y1; nm::view::VertexView(v)[3].z() = 0; nm::view::VertexView(v)[3].s() = sf1; nm::view::VertexView(v)[3].t() = tf1;
}

// func_8011C084 (fill_quad_vertices_from_spans_copy)
// Variant of the quad fill with the texture axes swapped (texture rotated a quarter turn).
void brc_fill_quad_vertices_from_spans_copy(P<void> vtx, P<void> xs, P<void> ys, s32 arg3, s32 arg4, s32 arg5, s32 arg6) {
    u32 v = (u32)vtx;
    u16 x0 = nm::view::SpanEndPairView(xs).lo(), x1 = nm::view::SpanEndPairView(xs).hi();
    u16 y0 = nm::view::SpanEndPairView(ys).lo(), y1 = nm::view::SpanEndPairView(ys).hi();
    s16 s_a3 = (s16)(arg3 << 5), s_a5 = (s16)(arg5 << 5);
    s16 t_a4 = (s16)(arg4 << 5), t_a6 = (s16)(arg6 << 5);

    nm::view::VertexView(nm::view::VertexView(v)[0].addr()).x() = x0; nm::view::VertexView(nm::view::VertexView(v)[0].addr()).y() = y0; nm::view::VertexView(v)[0].z() = 0; nm::view::VertexView(v)[0].s() = s_a5; nm::view::VertexView(v)[0].t() = t_a4;
    nm::view::VertexView(nm::view::VertexView(v)[1].addr()).x() = x1; nm::view::VertexView(nm::view::VertexView(v)[1].addr()).y() = y0; nm::view::VertexView(v)[1].z() = 0; nm::view::VertexView(v)[1].s() = s_a5; nm::view::VertexView(v)[1].t() = t_a6;
    nm::view::VertexView(nm::view::VertexView(v)[2].addr()).x() = x0; nm::view::VertexView(nm::view::VertexView(v)[2].addr()).y() = y1; nm::view::VertexView(v)[2].z() = 0; nm::view::VertexView(v)[2].s() = s_a3; nm::view::VertexView(v)[2].t() = t_a4;
    nm::view::VertexView(nm::view::VertexView(v)[3].addr()).x() = x1; nm::view::VertexView(nm::view::VertexView(v)[3].addr()).y() = y1; nm::view::VertexView(v)[3].z() = 0; nm::view::VertexView(v)[3].s() = s_a3; nm::view::VertexView(v)[3].t() = t_a6;
}

// func_8011CC08 (wrestler_state_209_shoved_through_door)
// State 209 handler (shoved through a door): plays the stumble animation, then the
// follow-up once it is nearly finished.
void brc_wrestler_state_209_shoved_through_door(P<void> step) {
    u32 st = (u32)step;
    u32 his = (u32)*P<P<void>>(st + 0x2C);
    s32 phase = nm::view::WrestlerView(his).phase();
    if (phase != 0) {
        if (phase == 1) {
            native::ama_start_animation((s32)his, 0x2F0B, 1);
        }
        return;
    }
    native::ama_start_animation((s32)his, 0x2F09, 2);
    his = (u32)*P<P<void>>(st + 0x2C);
    s32 left_lt2 = (nm::view::WrestlerView(his).anim_frames_left() < 2) ? 1 : 0;
    if (left_lt2 != 0) {
        s32 np = nm::view::WrestlerView(his).phase() + 1;
        nm::view::WrestlerView(his).phase() = np;
    }
}

// func_8012C164 (keep_apart_by_state)
// Looks up how the wrestler's current state keeps bodies apart (paired state and mode
// from a per-state flag word) and applies it for this frame.
void brc_keep_apart_by_state(P<void> step) {
    u32 st = (u32)step;
    u32 his = static_cast<u32>(P<void>(nm::view::StepContextView(st).his_record()).a);
    if (nm::view::WrestlerView(his).flags_8c() & 0x200U) {
        return;
    }
    s32 state = nm::view::WrestlerView(his).state();
    s32 word = *P<s32>(brc_addr::keep_apart_state_words + (u32)(state * 4));
    s32 paired = -1;
    if (word < 0) paired = state - 1;
    if (word & 0x40000000) paired = state + 1;

    s32 mode = ((word & 0x20000000) == 0) ? -1 : 3;
    if (word & 0x10000000) mode = 1;
    if (word & 0x04000000) {
        if ((s32)nm::view::WrestlerView(his).window_end_frame() >= (s32)nm::view::WrestlerView(his).anim_frame()) {
            mode = 1;
        } else {
            u8 ep = nm::view::WrestlerView(his).end_pose();
            mode = 3;
            if ((u32)((s32)ep - 0x14) < 0x1CU || ep == 2U) {
                nm::view::WrestlerView(his).flags_8a() |= 0x6000U;
            }
        }
    }
    native::gea_keep_apart_for_phase((s32)st, paired, mode, word);
}

// func_8012ED50 (copy_picks_to_entry_records)
// Copies the selection picks into the tournament entry records, with partners when the
// tournament is for tag teams.
void brc_copy_picks_to_entry_records(void) {
    s32 n = (s32)nm::mode_number();
    if (n <= 0) {
        return;
    }
    bool tag = (nm::match_type() & 2) != 0;
    u32 off1 = 0, off2 = 0, rec_off = 0;
    for (s32 i = 0; i < n; i++, off1 += 0xC, off2 += 0x18, rec_off += 0x18) {
        if (tag) {
            *P<u16>(brc_addr::tournament_entry_superstars + rec_off) = *P<u16>(brc_addr::select_picks + off2);
            *P<u8>(brc_addr::tournament_entry_costumes + rec_off) = *P<u8>(brc_addr::select_pick_costume + off2);
            *P<u16>(brc_addr::tournament_entry_partner_superstars + rec_off) = *P<u16>(brc_addr::select_pick_1 + off2);
            *P<u8>(brc_addr::tournament_entry_partner_costumes + rec_off) = *P<u8>(brc_addr::select_pick_costume_1 + off2);
        } else {
            *P<u16>(brc_addr::tournament_entry_superstars + rec_off) = *P<u16>(brc_addr::select_picks + off1);
            *P<u8>(brc_addr::tournament_entry_costumes + rec_off) = *P<u8>(brc_addr::select_pick_costume + off1);
            *P<u8>(brc_addr::tournament_entry_partner_costumes + rec_off) = 0;
            *P<u16>(brc_addr::tournament_entry_partner_superstars + rec_off) = 0;
        }
    }
}

// func_8012F344 (award_tournament_places)
// Writes final tournament standings: the winner gets first place and each bracket loser
// the place for the round he lost in.
void brc_award_tournament_places(P<void> winner) {
    u32 tbl = (u32)*P<P<void>>(brc_addr::tournament_place_table_base + (u32)(*P<s32>(brc_addr::tournament_kind) * 4));
    s32 ec = (s32)*P<s16>(brc_addr::entrant_count);
    s32 win_idx = (s32)(u32)winner;
    if (ec == 2) {
        s32 ea = (s32)*P<s16>(brc_addr::bracket_entrant_a);
        s32 eb = (s32)*P<s16>(brc_addr::bracket_entrant_b);
        s32 loser;
        if (win_idx == ea) {
            *P<u8>(brc_addr::entrant_standings + (u32)win_idx) = nm::view::BytePairView(tbl).b0();
            loser = eb;
        } else {
            *P<u8>(brc_addr::entrant_standings + (u32)eb) = nm::view::BytePairView(tbl).b0();
            loser = ea;
        }
        *P<u8>(brc_addr::entrant_standings + (u32)loser) = nm::view::BytePairView(tbl).b1();
        return;
    }
    u8 ord_w = *P<u8>(brc_addr::entrant_order + (u32)win_idx);
    *P<u8>(brc_addr::entrant_standings + (u32)ord_w) = nm::view::BytePairView(tbl).b0();
    for (s32 m = ec - 2; m >= 0; m--) {
        u32 moff = (u32)(m * 8);
        s8 loser_ent = (*P<s8>(brc_addr::bracket_match_result + moff) == 1)
            ? *P<s8>(brc_addr::bracket_match_entrant_b + moff)
            : *P<s8>(brc_addr::bracket_match_entrant_a + moff);
        u8 ord = *P<u8>(brc_addr::entrant_order + (u32)(s32)loser_ent);
        *P<u8>(brc_addr::entrant_standings + (u32)ord) = *P<u8>(tbl + (u32)(ec - (m + 1)));
    }
}

// func_80133FE0 (apply_changed_rule_rows)
// Applies the first changed rule row to the stored rule choices (re-laying out the rows
// if it affects the layout), then flags rule sets that cannot produce a winner.
s32 brc_apply_changed_rule_rows(void) {
    s32 count = (s32)static_cast<u16>(nm::rules_screen_moving());
    u32 row = static_cast<u32>(nm::rules_page_rows());
    for (s32 i = 0; i < count; i++, row += 0x88) {
        u16 rule_idx = *P<u16>(brc_addr::option_row_rule_index + (u32)(nm::view::MenuRowView(row).label_index() * 0xA));
        s8 stored = static_cast<s8>(nm::view::MenuRowView(row).stored_choice());
        if (*P<s8>(brc_addr::rule_choices + (u32)rule_idx) != stored) {
            *P<s8>(brc_addr::rule_choices + (u32)rule_idx) = stored;
            if (nm::view::MenuRowView(row).kind_data() == 0) {
                native::sh_empty_80133FD8();
                nm::view::ScreenRecordView(brc_addr::rules_screen_record).cursor() = (u16)native::gea_layout_rules_rows(-1);
            }
            break;
        }
        count = (s32)nm::view::ScreenRecordView(brc_addr::rules_screen_record).cursor();
    }
    return nm_arg<s32>(native::wr_flag_unwinnable_rules());
}

// func_8013765C (nearest_selectable_row)
// Finds the selectable row nearest to `row` among the nine rows, searching outward in
// both directions. Returns -1 if none is selectable.
s32 brc_nearest_selectable_row(s32 row, P<void> record) {
    u32 rows = static_cast<u32>(nm::view::MenuScreenView(record).rows());
    if (!(nm::view::MenuRowView(rows)[row].flags() & 0xFU)) {
        return row;
    }
    s32 above = row;
    s32 below = row;
    for (;;) {
        above--;
        below++;
        if (above >= 0 && !(nm::view::MenuRowView(rows)[above].flags() & 0xFU)) {
            return above;
        }
        if (below < 9 && !(nm::view::MenuRowView(rows)[below].flags() & 0xFU)) {
            return below;
        }
        if (above < 0 && below >= 9) {
            return -1;
        }
    }
}

// func_80138FF4 (flip_widget_pool)
// Switches to the other half of the widget pool and resets all 65 widgets in it.
void brc_flip_widget_pool(void) {
    u32 other = (u32)(*P<u8>(brc_addr::widget_pool_half) ^ 1U);
    *P<u8>(brc_addr::widget_pool_half) = (u8)other;
    u32 rec = (u32)*P<P<s32>>(brc_addr::widget_double_pool + other * 4U);
    for (s32 i = 0; i < 0x41; i++, rec += 0x13C) {
        nm::view::WidgetView(rec).first_child() = P<void>(0);        nm::view::WidgetView(rec).next() = P<void>(0);        nm::view::WidgetView(rec).effects() = 0;
        nm::view::WidgetView(rec).mode() = (s8)0x80;
        u32 cmds = (u32)nm::view::WidgetView(rec).display_list();
        nm::view::GfxView(cmds).w0() = (s32)0xDF000000U;
        nm::view::GfxView(cmds).w1() = 0;
        u32 w1c = (u32)nm::view::WidgetView(rec).draw_object();
        if (w1c != 0) {
            nm::view::DrawObjectView(w1c).depth_bias_i() = 0;
        }
        native::sls_release_widget_picture((s32)(rec + 0xE4));
    }
}

// func_8013F450 (rules_page_run)
// Runs the rules page: left/right change the rule under the cursor (wrapping). Returns
// 0x15 after a change, -1 otherwise or when the page is read-only.
s32 brc_rules_page_run(void) {
    if (*P<s8>(brc_addr::page_editable) == 0) {
        *P<s32>(brc_addr::menu_sound) = -1;
        return -1;
    }
    u32 row = static_cast<u32>(nm::rules_page_rows()) + (u32)((s32)static_cast<s16>(nm::rules_screen_cursor()) * 0x88);
    u16 lbl = nm::view::MenuRowView(row).label();
    s8 rule_idx = *P<s8>(brc_addr::rule_index_by_label_8 + (u32)((s32)lbl + (s32)0xFFFF79F8U));
    u32 opt = brc_addr::option_row_choice_texts + (u32)((lbl & 0xFFU) * 0x14U);
    u16 pad = (u16)(*P<u16>(brc_addr::pad_pressed) | *P<u16>(brc_addr::pad_repeat));
    if (pad & 0x200U) {
        u8 c = (u8)(*P<u8>(brc_addr::rule_choices + (u32)(s32)rule_idx) - 1U);
        if (c & 0x80U) {
            c = (u8)(nm::view::OptionRowChoiceView(opt).max_val() - 1U);
        }
        *P<s8>(brc_addr::rule_choices + (u32)(s32)rule_idx) = (s8)c;
        *P<s32>(brc_addr::menu_sound) = 0x405;
        return 0x15;
    }
    if (pad & 0x100U) {
        u8 c = (u8)(*P<u8>(brc_addr::rule_choices + (u32)(s32)rule_idx) + 1U);
        if ((s32)(s8)c >= (s32)nm::view::OptionRowChoiceView(opt).word_4()) {
            c = 0;
        }
        *P<s8>(brc_addr::rule_choices + (u32)(s32)rule_idx) = (s8)c;
        *P<s32>(brc_addr::menu_sound) = 0x405;
        return 0x15;
    }
    return -1;
}

// func_80007E7C (to_wide_characters)
// Converts up to `max_chars` single-byte characters to the game's two-byte wide form.
// Returns the end of the output.
P<u8> brc_to_wide_characters(P<u8> destination, P<u8> text, s32 max_chars) {
    u32 dst = (u32)destination;
    u32 src = (u32)text;
    s32 lim = max_chars & 0xFF;
    for (s32 i = 0; i < lim; ) {
        s32 idx = native::gta_character_index((s32)*P<u8>(src));
        u32 off = (u32)(idx * 2);
        nm::view::BytePairView(dst).b0() = *P<u8>(brc_addr::wide_character_table + off);
        nm::view::BytePairView(dst).b1() = *P<u8>(brc_addr::wide_character_second_bytes + off);
        src += 1;
        dst += 2;
        if (*P<u8>(src) == 0) {
            break;
        }
        i++;
    }
    *P<u8>(dst) = 0;
    return P<u8>(dst);
}

// func_80008968 (draw_escape_name_into_texture)
// Draws the short name of the superstar referred to by a text escape code into a text
// texture, glyph by glyph. Returns the width drawn.
s32 brc_draw_escape_name_into_texture(s32 escape, s32 arg1, s32 x, s32 arg3, s32 arg4, s32 style) {
    s32 id = native::sls_escape_name_superstar(escape);
    s32 costume = native::sls_escape_name_costume(escape);
    s32 name = native::menu_superstar_short_name(id, costume);
    s32 cx = x;
    s32 width = 0;
    while (*P<u8>((u32)name) != 0) {
        s32 gw = native::maf_draw_glyph_into_texture(name, arg1, cx, arg3, arg4, style);
        name += native::gta_character_size(name);
        cx += (style & 2) ? -gw : gw;
        width += gw;
    }
    return width;
}

// func_8000DEC4 (draw_hand_pose)
// Draws a hand in a given pose: copies the pose's vertices into the next of three
// rotating buffers, builds a display list for it and attaches it to the hand bone.
void brc_draw_hand_pose(P<void> hand, P<void> bone, P<void> pose_mesh, P<void> picture) {
    u32 h = (u32)hand;
    u32 b = (u32)bone;
    u32 pm = (u32)pose_mesh;
    u32 pic = (u32)picture;

    s32 idx = (s32)(s16)(nm::view::HandPoseStateView(h).index_u() + 1U) % 3;
    nm::view::HandPoseStateView(h).index_u() = (u16)idx;
    s32 vdst = *P<s32>(h + (u32)(idx * 4) + 8);
    native::mem_copy_memory(nm::view::HandPieceMeshView(pm).vertices(), vdst, (s32)nm::view::HandPieceMeshView(pm).point_count() * 0x10);

    s16 cur_idx = nm::view::HandPoseStateView(h).index();
    u32 dl = (u32)*P<s32>(h + (u32)((s32)cur_idx * 4) + 0x18);
    nm::view::GfxView(dl)[0].w0() = (s32)0xDE000000U;
    nm::view::GfxView(dl)[0].w1() = (s32)((u32)nm::view::TextTextureView(pic).byte_size() - 0x80000000U);
    nm::view::GfxView(dl)[1].w0() = (s32)0xDE000000U;
    nm::view::GfxView(dl)[1].w1() = (s32)((u32)nm::view::HandPieceMeshView(pm).display_list() - 0x80000000U);
    nm::view::GfxView(dl)[2].w0() = (s32)0xDF000000U;
    nm::view::GfxView(dl)[2].w1() = 0;

    nm::view::BoneView(b).vertices() = vdst;
    native::eng_give_bone_draw_object((s32)b, (s32)nm::view::HandPieceMeshView(pm).point_count());
    u32 dobj = (u32)*P<P<void>>(b + 0x14);
    nm::view::DrawObjectView(dobj).mesh() = vdst;
    nm::view::DrawObjectView(dobj).point_count() = (s16)(s8)static_cast<u8>(nm::view::HandPieceMeshView(pm).point_count());
    nm::view::DrawObjectView(dobj).first_point() = (s16)(s8)nm::view::HandPieceMeshView(pm).first_point();
    nm::view::DrawObjectView(dobj).pool() = *P<s32>(h + (u32)((s32)nm::view::HandPoseStateView(h).index() * 4) + 0x18);
    native::qcs_add_to_draw_list_once((s32)b);
}

// func_80017190 (keep_hand_pictures)
// Saves a slot's four hand-related part pictures so hand poses can be swapped later, and
// resets the slot's hand pose state.
void brc_keep_hand_pictures(s32 slot) {
    if (*P<s32>(brc_addr::hand_meshes_loaded) == 0) {
        return;
    }
    s32 sl = (s32)(s16)slot;
    u32 slot_off = (u32)(sl * 0x5B0);
    u32 rec_off = (u32)(sl * 0x50);
    u32 mark = brc_addr::model_slot_hand_part_marks + (u32)(sl * 4);
    for (u32 i = 0; i < 4U; i++, rec_off += 0x14, mark += 1) {
        s32 part_id = (s32)*P<s8>(brc_addr::hand_picture_part_ids + i);
        u32 part_off = (u32)(part_id * 0x34) + slot_off;
        native::mem_copy_memory(*P<s32>(brc_addr::model_slot_part_pictures + part_off), *P<s32>(brc_addr::hand_picture_copy_targets + rec_off), *P<s32>(brc_addr::hand_picture_copy_lengths + rec_off));
        native::mem_copy_memory(*P<s32>(brc_addr::model_part_picture_data + part_off), *P<s32>(brc_addr::hand_kept_pictures + rec_off), 0x200);
        *P<s8>(brc_addr::model_slot_hand_pose + (u32)sl) = 0;
        *P<s8>(mark) = -1;
    }
}

// func_80027778 (stop_sound_over)
// Fades out every channel playing sound `handle` over `frames` frames. Returns how many
// channels were affected.
s32 brc_stop_sound_over(s32 handle, s32 frames) {
    if (handle == 0) {
        return 0;
    }
    s32 fade = (frames == 0) ? 1 : frames;
    s32 n = *P<s32>(brc_addr::sound_channel_count);
    u32 ch = (u32)*P<s32>(brc_addr::sound_channels);
    s32 count = 0;
    for (s32 i = 0; i < n; i++, ch += 0x13C) {
        if (nm::view::SoundChannelView(ch).handle() == handle && nm::view::SoundChannelView(ch).stop_countdown() == -1) {
            if (!(nm::view::SoundChannelView(ch).flags() & 1)) {
                nm::view::SoundChannelView(ch).fade_frames() = fade;
                nm::view::SoundChannelView(ch).stop_countdown() = frames;
            } else {
                nm::view::SoundChannelView(ch).fade_frames() = 1;
                nm::view::SoundChannelView(ch).stop_countdown() = 0;
                nm::view::SoundChannelView(ch).flags() &= ~1;
            }
            count++;
        }
    }
    return count;
}

// func_800DA4DC (wait_graphics_count_frames)
// Waits for the graphics thread and returns how many frames elapsed since the previous
// call, measured with the microsecond clock.
s32 brc_wait_graphics_count_frames(void) {
    s32 bhi = *P<s32>(brc_addr::front_end_clock_high);
    s32 blo = *P<s32>(brc_addr::front_end_clock_low);
    *P<s32>(brc_addr::front_end_clock_before_high) = bhi;
    *P<s32>(brc_addr::front_end_clock_before_low) = blo;

    native::misc_wait_for_graphics_thread_80003094();
    native::rom_read_microsecond_clock_native();

    s32 nhi = *P<s32>(brc_addr::front_end_clock_high);
    s32 nlo = *P<s32>(brc_addr::front_end_clock_low);
    s32 ohi = *P<s32>(brc_addr::front_end_clock_before_high);
    s32 olo = *P<s32>(brc_addr::front_end_clock_before_low);

    u32 elapsed_lo = (u32)(nlo - olo) + 0x208DU;
    s32 carry = (elapsed_lo < 0x208DU) ? 1 : 0;
    s32 borrow = ((u32)nlo < (u32)olo) ? 1 : 0;
    s32 elapsed_hi = (nhi - ohi) - borrow + carry;
    const u64 elapsed = (static_cast<u64>(static_cast<u32>(elapsed_hi)) << 32) | static_cast<u64>(elapsed_lo);
    return static_cast<s32>(static_cast<u32>(elapsed / 0x411AULL));
}

// func_800DEF28 (path_spline_value)
// Evaluates a cubic spline through animation path points at `at_time`, using precomputed
// second derivatives in `scratch`.
f32 brc_path_spline_value(s32 at_time, s32 points, s32 count, s32 scratch) {
    s32 hi = count - 1;
    s32 lo = 0;
    while (lo < hi) {
        s32 mid = (lo + hi) / 2;
        if (((s32)*P<s16>((u32)points + (u32)(mid * 4) + 2) & 0xFFFE) >= at_time) {
            hi = mid;
        } else {
            lo = mid + 1;
        }
    }
    s32 seg = lo - (lo > 0 ? 1 : 0);
    u32 pt = (u32)points + (u32)(seg * 4);
    u32 sc = (u32)scratch + (u32)(seg * 8);

    f64 s0 = nm::view::SplineScratchView(sc).d0();
    f64 s1 = nm::view::SplineScratchView(sc).d1();
    s32 t0 = (s32)nm::view::VertexView(pt).y() & 0xFFFE;
    s32 t1 = (s32)static_cast<s16>(nm::view::VertexView(pt).flag()) & 0xFFFE;
    f64 dt = (f64)(at_time - t0);
    f64 span = (f64)(t1 - t0);
    s32 y0 = (s32)nm::view::VertexView(pt).x();
    s32 y1 = (s32)nm::view::VertexView(pt).z();
    f64 c3 = *P<f64>(brc_addr::f64_3);

    return (f32)((((((((s1 - s0) * dt) / span) + (s0 * c3)) * dt) +
                   (((f64)(f32)(y1 - y0) / span) - (((2.0 * s0) + s1) * span))) * dt) + (f64)(f32)y0);
}

// func_800E8A60 (ask_to_save_to_pak)
// Asks whether to save to the Controller Pak. Returns 1 on cancel, -1 after a successful
// save, 0 on "no" or after a failed save (which also queues the error screen).
s32 brc_ask_to_save_to_pak(void) {
    native::gta_show_message_page(0);
    s32 choice = native::hfs_run_yes_no_choice(0xF5C2, 7);
    if (choice == -1) {
        return 1;
    }
    if (choice == 1) {
        s32 res = native::ctrl_save_to_controller_pak(0);
        *P<s32>(brc_addr::save_request) = res;
        if (res != 0) {
            nm::front_end_sequence() = 0x47;
            *P<s32>(brc_addr::save_request) = res | ((*P<s32>(brc_addr::save_problem_bit9_kept) != 0) ? 0x200 : 0x100);
            return 0;
        }
        return -1;
    }
    return 0;
}

// func_800EE4D4 (hit_sound_for_record)
// Chooses the impact sound for a wall/object record from its kind, wall number and flags.
s32 brc_hit_sound_for_record(P<void> record) {
    u32 r = (u32)record;
    u16 kind = nm::view::WallRecordView(r).kind();
    u16 wnum = nm::view::WallRecordView(r).wall_number();
    s32 sound;
    if (kind & 8U) {
        if ((u32)(wnum - 0x19U) < 3U || (wnum >= 970U && wnum <= 972U)) {
            sound = 1;
        } else if ((u32)(wnum - 0x2EU) < 3U || (u32)(wnum - 0x33U) < 3U) {
            sound = 2;
        } else {
            sound = 0;
        }
    } else if ((kind & 0x10U) ||
               (u32)(wnum - 0xC4U) < 4U ||
               (u32)(wnum - 0x172U) < 3U ||
               (u32)(wnum - 0x97U) < 2U ||
               (u32)(wnum - 0x9CU) < 4U) {
        sound = 1;
    } else {
        sound = (nm::view::WallRecordView(r).flags() & 0x2000U) ? 0 : 3;
    }
    return (s32)*P<s16>(brc_addr::hit_sound_record_values + (u32)(sound * 2));
}

// func_800EF384 (put_superstar_in_match_slot)
// Puts a superstar (id in the low 12 bits, costume in the next 4) into a match slot as a
// CPU entrant with default extras and difficulty; 0 empties the slot.
void brc_put_superstar_in_match_slot(s32 slot, u32 superstar) {
    u32 off4 = (u32)(slot * 4);
    u32 off2 = (u32)(slot * 2);
    u32 off8 = (u32)(slot * 8);
    if (superstar == 0) {
        *P<s32>(brc_addr::match_slot_superstars + off4) = -1;
        *P<s16>(brc_addr::entrant_ids + off2) = -1;
        *P<s32>(brc_addr::match_slot_costumes + off4) = 0;
    } else {
        s32 id = (s32)(superstar & 0xFFFU);
        s32 costume = (s32)((superstar >> 12) & 0xFU);
        *P<s32>(brc_addr::match_slot_superstars + off4) = id;
        *P<s16>(brc_addr::entrant_ids + off2) = (s16)id;
        *P<s32>(brc_addr::match_slot_costumes + off4) = costume;
        *P<s8>(brc_addr::entrant_costumes + (u32)slot) = (s8)costume;
        u32 ex = brc_addr::slot_extras + off8;
        nm::view::SlotExtrasView(ex).spirit_rate() = 0x64;        nm::view::SlotExtrasView(ex).stat_1() = 0x32;        nm::view::SlotExtrasView(ex).stat_2() = 0x32;        nm::view::SlotExtrasView(ex).stat_3() = 0x32;        nm::view::SlotExtrasView(ex).stat_4() = 0x32;        nm::view::SlotExtrasView(ex).stat_5() = 0x32;        nm::view::SlotExtrasView(ex).flags_6() = 0;        nm::view::SlotExtrasView(ex).flags_7() = 0;        *P<s16>(brc_addr::slot_difficulty + off2) = 3;
        *P<s8>(brc_addr::entrant_difficulty + (u32)slot) = 3;
    }
    *P<s32>(brc_addr::match_slot_controllers + off4) = 0;
}

// func_8010AD7C (send_match_rule_codes)
// Sends the ring announcer's match-description cues one per call (rules, match kind, time
// limit, closing cue). Returns 0 when all have been sent, -1 while still going.
s32 brc_send_match_rule_codes(void) {
    if (!(native::util_always_minus_one_80018220() & 0x8000)) {
        return -1;
    }
    s32 counter = *P<s32>(brc_addr::save_screen_kind);
    u32 code = 0xB3U;
    if (counter == 0) {
        code = (u32)*P<u8>(brc_addr::ring_intro_codes_by_rule_byte + (u32)*P<u8>(brc_addr::entrance_match_standing_code));
    } else if (counter == 1) {
        code = (u32)*P<u8>(brc_addr::ring_intro_codes_by_match_kind + (u32)(*P<u16>(brc_addr::entrance_match_code_word) >> 8));
    } else if (counter == 2) {
        code = (u32)*P<u8>(brc_addr::ring_intro_codes_by_time_limit + (u32)(s32)nm::time_limit());
    } else if (counter == 3) {
        code = 0x73U;
    }
    *P<s32>(brc_addr::save_screen_kind) = counter + 1;
    if (code != 0xB3U) {
        native::util_always_minus_one_80018220();
    }
    return (*P<s32>(brc_addr::save_screen_kind) >= 5) ? 0 : -1;
}

// func_801166BC (load_results_box_texture)
// Emits the display-list commands that load the results box texture.
void brc_load_results_box_texture(P<s32> display_list) {
    u32 g = (u32)*display_list;
    nm::view::GfxView(g)[0].w0() = (s32)0xFD500000U;
    nm::view::GfxView(g)[0].w1() = 0x00148BEC;
    nm::view::GfxView(g)[1].w0() = (s32)0xF5500000U;
    nm::view::GfxView(g)[1].w1() = 0x07000000;
    nm::view::GfxView(g)[2].w0() = (s32)0xE6000000U;
    nm::view::GfxView(g)[2].w1() = 0;
    nm::view::GfxView(g)[3].w0() = (s32)0xF3000000U;
    nm::view::GfxView(g)[3].w1() = 0x0707F800;
    nm::view::GfxView(g)[4].w0() = (s32)0xE7000000U;
    nm::view::GfxView(g)[4].w1() = 0;
    nm::view::GfxView(g)[5].w0() = (s32)0xF5400200U;
    nm::view::GfxView(g)[5].w1() = 0;
    nm::view::GfxView(g)[6].w0() = (s32)0xF2000000U;
    nm::view::GfxView(g)[6].w1() = 0x0003C07C;
    *display_list = (s32)(g + 0x38);
}

// func_8011CF50 (draw_effect_record)
// Draws one effect record, either as a burst or as a tinted sprite, wrapped in the
// effect setup and finish display lists.
void brc_draw_effect_record(P<P<void>> list, P<void> record) {
    u32 gfx = (u32)*list;
    u32 rec = (u32)record;

    nm::view::GfxView(gfx).w0() = (s32)0xDE000000U;
    nm::view::GfxView(gfx).w1() = (s32)brc_addr::front_end_sprite_display_list;
    *list = P<void>(gfx + 0x8u);

    u32 def = static_cast<u32>(P<void>(nm::view::EffectRecordView(rec).definition()).a);
    if (*P<u8>(def) >= 3U) {
        if (nm::view::EffectRecordView(rec).timer() >= 0) {
            native::gce_draw_effect_burst(list, (s32)rec);
        }
    } else {
        native::ssd_pick_effect_colour((s32)rec);
        u32 g2 = (u32)*list;
        nm::view::GfxView(g2).w0() = (s32)0xFB000000U;
        nm::view::GfxView(g2).w1() = (s32)(((u32)nm::view::EffectRecordView(rec).colour_r() << 24) |
                                  ((u32)nm::view::EffectRecordView(rec).colour_g() << 16) |
                                  ((u32)nm::view::EffectRecordView(rec).colour_b() << 8) |
                                  (u32)nm::view::EffectRecordView(rec).colour_a());
        *list = P<void>(g2 + 0x8u);
        native::caa_draw_effect_record_sprite((s32)list.a, (s32)rec, 0);
    }
    u32 g4 = (u32)*list;
    nm::view::GfxView(g4)[0].w0() = (s32)0xDE000000U;
    nm::view::GfxView(g4)[0].w1() = (s32)brc_addr::effect_finish_display_list;
    nm::view::GfxView(g4)[1].w0() = (s32)0xDF000000U;
    nm::view::GfxView(g4)[1].w1() = 0;
    *list = P<void>(g4 + 0x10u);
}

// func_80120560 (compute_body_part_radii)
// Computes collision radii for a wrestler's 19 body parts from each bone's bounding box,
// and sets his overall height to 180.
void brc_compute_body_part_radii(P<void> wrestler) {
    s32 slot = (s32)nm::view::WrestlerView((u32)wrestler).slot();
    u32 dst = brc_addr::body_part_radii_part_1 + (u32)(slot * 0x70);
    u32 rec = (u32)(slot * 0xB24) + 0x7C;
    f64 half = *P<f64>(brc_addr::f64_0p5_28);
    for (s32 part = 1; part < 0x14; part++, rec += 0x7C, dst += 4) {
        f32 dx = native::misc_abs_float(*P<f32>(brc_addr::slot_bone_max_x + rec) - *P<f32>(brc_addr::slot_bone_min_x + rec));
        f32 dz = native::misc_abs_float(*P<f32>(brc_addr::slot_bone_max_z + rec) - *P<f32>(brc_addr::slot_bone_min_z + rec));
        f32 m = (dx > dz) ? dx : dz;
        f64 scale = (f64)*P<f32>(brc_addr::body_part_radius_scales + (u32)(part * 4)) * half;
        *P<f32>(dst) = (f32)((f64)m * scale);
    }
    *P<f32>(brc_addr::body_part_radii_0_height + (u32)(slot * 0x70)) = 180.0f;
}

// func_8012A308 (step_double_team_join)
// Moves a partner into position to join a double-team move: slides and turns for ten
// frames, then snaps to the join spot. Returns 1 when in place.
s32 brc_step_double_team_join(P<void> step) {
    u32 st = (u32)step;
    u32 his = (u32)nm::view::StepContextView(st).his_record();

    if (nm::view::WrestlerView(his).flight_frames() < 0xA) {
        native::qcs_move_wrestler_by((s32)his, (s32)(his + 0x288));
        his = (u32)nm::view::StepContextView(st).his_record();
        s32 nf = native::math_add_angles(nm::view::WrestlerView(his).facing(), nm::view::WrestlerView(his).slide_turn());
        nm::view::WrestlerView(nm::view::StepContextView(st).his_record()).facing() = nf;
        his = (u32)nm::view::StepContextView(st).his_record();
        native::misc_push_out_of_walls_with_point((s32)his, (s32)his, static_cast<s32>(P<void>(nm::view::StepContextView(st).other_record_3()).a), 0x40800000, (s32)((u32)nm::view::StepContextView(st).target_record() + 0x2A0), 0xFFFFE);
        his = (u32)nm::view::StepContextView(st).his_record();
        nm::view::WrestlerView(his).flight_frames() = (s16)(static_cast<u16>(nm::view::WrestlerView(his).flight_frames()) + 1U);
        return 0;
    }
    nm::view::WrestlerView(his).facing() = nm::view::WrestlerView(his).join_heading();
    u32 tgt = (u32)nm::view::StepContextView(st).target_record();
    u32 his_now = (u32)nm::view::StepContextView(st).his_record();
    const nm::Vec3f tgt_origin = native::math_read_vec3(tgt + 0x2A0u);
    const nm::Vec3f his_off = native::math_read_vec3(his_now + 0x2A0u);
    nm::Vec3f tgt_pt{0.0f, 0.0f, 0.0f};
    native::math_rotate_offset_xz_native(&tgt_origin, his_off, nm::view::WrestlerView(tgt).facing(), tgt_pt);
    tgt_pt.y = nm::view::WrestlerView(his_now).y();
    const nm::Vec3f his_pos = native::math_read_vec3(his_now + 0xFCu);
    const nm::Vec3f off_pt = native::math_vec3_sub_native(his_pos, tgt_pt);
    native::qcs_move_wrestler_by_vec((s32)his_now, off_pt);
    return 1;
}

// func_8012CFA0 (move_preview_actor_during)
// Spreads a positional offset for an editor preview actor evenly across the frames of
// his animation's movement window.
void brc_move_preview_actor_during(P<void> editor, s32 actor, f32 dx, f32 dy, f32 dz) {
    nm::AnimDetails det{};
    u32 ed = (u32)editor;
    u32 off = (u32)(actor * 0x318);
    u32 base = (u32)static_cast<s32>(nm::view::EditorStateView(ed).actors());
    native::movex_anim_details_native(det, (s32)nm::view::SceneActorView(base + off).wanted_animation());

    u8 f14 = det.byte_at(0x04u);
    u8 f22 = det.byte_at(0x12u);
    u8 f23 = det.byte_at(0x13u);
    s32 span = ((f23 < f14) ? ((s32)f23 - (s32)f22) : ((s32)f14 - (s32)f22)) + 1;
    if (span >= 2) {
        u32 sa = (u32)static_cast<s32>(nm::view::EditorStateView(ed).actors()) + off;
        s32 cur_frame = (s32)nm::view::SceneActorView(sa).frame();
        if (cur_frame >= (s32)f22 && cur_frame <= (s32)f23) {
            f32 inv = 1.0f / (f32)span;
            nm::view::SceneActorView(sa).x() += dx * inv;
            nm::view::SceneActorView(sa).y() += dy * inv;
            nm::view::SceneActorView(sa).z() += dz * inv;
        }
    }
}

// func_80138BE0 (tag_man_entry_check)
// Returns 1 if a tag partner's entry into the ring is acceptable right now.
s32 brc_tag_man_entry_check(P<void> wrestler) {
    u32 w = (u32)wrestler;
    if (nm::view::WrestlerView(w).control_flags() & 0x10U) {
        return 1;
    }
    u16 tb = nm::view::WrestlerView(w).tag_bits();
    if (tb & 0xC0U) {
        return static_cast<s32>((tb & 0x400U) ? 0 : 1);
    }
    if (native::glc_tag_man_may_roam((s32)w) != 0) {
        return 1;
    }
    return static_cast<s32>((native::glc_non_legal_man_already_in_ring((s32)w) != 0) ? 1 : 0);
}

// func_801394BC (choose_belt_and_go_to_select)
// Clears the picks, records the chosen belt (0..6) and returns the superstar select
// screen id (0x1A).
s32 brc_choose_belt_and_go_to_select(u32 choice) {
    native::eng_clear_picks();
    *P<s32>(brc_addr::title_on_the_line) = -1;
    if (choice <= 6U) {
        *P<s8>(brc_addr::story_belt) = (s8)choice;
    }
    return 0x1A;
}

// func_80145FC4 (rank_entrants_by_points)
// Ranks entrants by points into (place, entrant) pairs; entrants with equal points share
// a place.
void brc_rank_entrants_by_points(P<void> places) {
    s32 pts[32]{};
    s32 ord[32]{};
    native::agm_sort_entrants_by_points_native(ord, pts, (s32)*P<s16>(brc_addr::entrant_count));

    s32 ec = (s32)*P<s16>(brc_addr::entrant_count);
    s32 rank = 1;
    s32 cur_pts = pts[0];
    u32 dst = (u32)places;
    for (s32 i = 0; i < ec; i++, dst += 2) {
        s32 p = pts[i];
        if (p < cur_pts) {
            cur_pts = p;
            rank = i + 1;
        }
        nm::view::S8PairView(dst).first() = (s8)rank;
        nm::view::S8PairView(dst).second() = (s8)ord[i];
        ec = (s32)*P<s16>(brc_addr::entrant_count);
    }
}

// func_80010BD8 (free_morph_shapes)
// Frees both sets of morph shape buffers once and marks morph shapes as off.
void brc_free_morph_shapes(void) {
    s32 count = nm_slot_count();
    if (count > 4) {
        count = 4;
    }
    if (*P<s32>(brc_addr::morph_shapes_off) != 0) {
        return;
    }
    u32 base = brc_addr::morph_points_a;
    for (u32 i = 0; i < 2U; i++, base += 0x10) {
        s32 j = 0;
        do {
            u32 slot = base + (u32)((s32)(s16)j * 4);
            s32 blk = *P<s32>(slot);
            if (blk != 0) {
                native::mem_heap_free(blk);
                *P<s32>(slot) = 0;
            }
            j++;
        } while ((s32)(s16)j < count);
    }
    *P<s32>(brc_addr::morph_shapes_off) = 1;
}

// func_8002C7AC (n_envmixer_rate)
// Computes the envelope mixer's per-sample volume ramp from `volume` to `target` over
// `count` samples; returns the whole part and writes the fractional part.
s32 brc_n_envmixer_rate(f64 volume, f64 target, s32 count, P<s16> rate_fraction) {
    if (count == 0) {
        if (volume <= target) {
            *rate_fraction = (s16)0xFFFF;
            return 0x7FFF;
        }
        *rate_fraction = 0;
        return -0x8000;
    }
    f64 one = *P<f64>(brc_addr::f64_1_13);
    f64 to = (target < one) ? one : target;
    f64 from = (volume <= 0.0) ? one : volume;
    f64 step = (to - from) * (one / (f64)count) * *P<f64>(brc_addr::f64_8);
    s32 whole = LIFT_TRUNC_W_D(step);
    f64 rem1 = (step - (f64)(s32)(s16)whole) + one;
    s32 adj = LIFT_TRUNC_W_D(rem1);
    f64 frac = (rem1 - (f64)(s32)(s16)adj) * *P<f64>(brc_addr::f64_65535);
    f64 lim = *P<f64>(brc_addr::f64_2_pow_31_3);
    if (frac < lim) {
        *rate_fraction = (s16)LIFT_TRUNC_W_D(frac);
    } else {
        *rate_fraction = (s16)(LIFT_TRUNC_W_D(frac - lim) | (s32)0x80000000U);
    }
    return (s32)(s16)(whole - 1 + adj);
}

// func_8003490C (cont_get_init_data)
// Decodes the PIF reply to a controller status request into the per-channel status
// records and a bit pattern of which controllers responded.
void brc_cont_get_init_data(P<s8> pattern, P<s16> data) {
    s32 channels = (s32)*P<u8>(brc_addr::controller_channels);
    u32 src = brc_addr::pif_ram_buffer;
    u32 dst = (u32)data;
    s32 pat = 0;
    for (s32 i = 0; i < channels; i++, src += 8, dst += 4) {
        u32 err = ((u32)nm::view::PifContReplyView(src).b2() & 0xC0U) >> 4;
        nm::view::OSContStatusView(dst).err_no() = (s8)err;
        if (err == 0) {
            nm::view::OSContStatusView(dst).type() = (s16)((u32)nm::view::PifContReplyView(src).b4() | ((u32)nm::view::PifContReplyView(src).b5() << 8));
            nm::view::OSContStatusView(dst).status() = nm::view::PifContReplyView(src).b6();
            pat |= 1 << (i & 31);
        }
    }
    *pattern = (s8)pat;
}

} // namespace native
