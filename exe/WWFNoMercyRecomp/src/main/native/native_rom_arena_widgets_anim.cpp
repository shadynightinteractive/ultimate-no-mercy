// native_rom_arena_widgets_anim.cpp -- Clean native C++ arena screens/crowd/ladder,
// menu widgets/rows/keyboard/mall/cards, text/font/effects, audio/envmixer, and
// wrestler animation/combat/save helpers (Batch 79: 80 functions).

// Every function keeps its original address tag; the prose under each tag describes what the native
// code does. Game RAM addresses used here are collected in the awa_addr namespace below.
#include <cstdint>
#include "lift_call.h"
#include "lifted_overrides.h"
#include "native_rom_direct.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "nm_globals.h"
#include "native_direct_call.h"
#include "native_hiac.h"

extern "C" {
void __osSiRawStartDma_recomp(uint8_t* rdram, recomp_context* ctx);
void osRecvMesg_recomp(uint8_t* rdram, recomp_context* ctx);
}

namespace native {

namespace awa_addr {
    constexpr u32 colour_tint_frame = nm::addr::colour_tint_frame;             // s16
    constexpr u32 fixed_font_blank_glyph = nm::addr::fixed_font_blank_glyph;        // s32
    constexpr u32 proportional_font_blank_glyph = nm::addr::proportional_font_blank_glyph; // s32
    constexpr u32 degrees_to_radians = nm::addr::degrees_to_radians;            // f32
    constexpr u32 colour_tint_amounts = nm::addr::colour_tint_amounts;           // u8[]
    constexpr u32 colour_tint_signs = nm::addr::colour_tint_signs;             // u8[]
    constexpr u32 fixed_font_glyphs = nm::addr::fixed_font_glyphs;             // base
    constexpr u32 fixed_font_glyphs_alt = nm::addr::fixed_font_glyphs_alt;         // base
    constexpr u32 proportional_font_glyphs = nm::addr::proportional_font_glyphs;      // base
    constexpr u32 arena_screen_root_bone = nm::addr::arena_screen_root_bone;        // base
    constexpr u32 arena_screen_bone_4 = nm::addr::arena_screen_bone_4;           // base
    constexpr u32 arena_screen_bone_5 = nm::addr::arena_screen_bone_5;           // base
    constexpr u32 arena_screen_bone_6 = nm::addr::arena_screen_bone_6;           // base
    constexpr u32 arena_screen_bone_7 = nm::addr::arena_screen_bone_7;           // base
    constexpr u32 arena_screen_pairs_1 = nm::addr::arena_screen_pairs_1;          // s32[]
    constexpr u32 arena_screen_pairs_2 = nm::addr::arena_screen_pairs_2;          // s32[]
    constexpr u32 arena_screen_pairs_3 = nm::addr::arena_screen_pairs_3;          // s32[]
    constexpr u32 arena_screen_pairs_4 = nm::addr::arena_screen_pairs_4;          // s32[]
    constexpr u32 arena_frame_count = nm::addr::arena_frame_count;             // u32
    constexpr u32 ladder_piece_a_matrix = nm::addr::ladder_piece_a_matrix;         // base
    constexpr u32 ladder_leg_matrix_b = nm::addr::ladder_leg_matrix_b;           // base
    constexpr u32 ladder_legs_angle = nm::addr::ladder_legs_angle;             // f32
    constexpr u32 ladder_legs_fold = nm::addr::ladder_legs_fold;              // s16 / u16
    constexpr u32 ladder_legs_rate = nm::addr::ladder_legs_rate;              // u8
    constexpr u32 ladder_legs_swinging = nm::addr::ladder_legs_swinging;          // s8
    constexpr u32 sound_channel_count = nm::addr::sound_channel_count;           // s32
    constexpr u32 sound_channels = nm::addr::sound_channels;                // s32
    constexpr u32 sound_handle_counter = nm::addr::sound_handle_counter;          // s32
    constexpr u32 tournament_venue = nm::addr::tournament_venue;              // s32
    constexpr u32 saved_progress_kind = nm::addr::saved_progress_kind;           // s32
    constexpr u32 front_end_timer = nm::addr::front_end_timer;               // s32
    constexpr u32 text_records = nm::addr::text_records;                  // s32 / P<void>
    constexpr u32 game_loop_route_flags = nm::addr::game_loop_route_flags;         // s32
    constexpr u32 card_current_match = nm::addr::card_current_match;            // s8
    constexpr u32 save_request = nm::addr::save_request;                  // s32
    constexpr u32 entrant_count_low_byte = nm::addr::entrant_count_low_byte;        // u8
    constexpr u32 select_slide_offset = nm::addr::select_slide_offset;           // s16
    constexpr u32 pak_pif_buffer = nm::addr::pak_pif_buffer;                // base
    constexpr u32 pak_pif_status = nm::addr::pak_pif_status;                // s32
    constexpr u32 object_shapes = nm::addr::object_shapes;                 // base (stride 0x8C)
    constexpr u32 rules_page_choices = nm::addr::rules_page_choices;            // u8[]
    constexpr u32 card_entries = nm::addr::card_entries;                  // s8[] (stride 0x22)
    constexpr u32 card_match_result = nm::addr::card_match_result;             // u8[] (stride 0x22)
    constexpr u32 save_image = nm::addr::save_image;                    // P<void>
    constexpr u32 choice_moves = nm::addr::choice_moves;                  // s32
    constexpr u32 slot_choice_lists = nm::addr::slot_choice_lists;             // s32
    constexpr u32 move_records_8 = nm::addr::move_records_8;                // s32
    constexpr u32 save_problem_bit9_kept = nm::addr::save_problem_bit9_kept;        // s32
    constexpr u32 message_shown = nm::addr::message_shown;                 // s32
    constexpr u32 scene_cast_values = nm::addr::scene_cast_values;             // s32[]
    constexpr u32 unpacked_slots = nm::addr::unpacked_slots;                // s32
    constexpr u32 keyboard_buffer = nm::addr::keyboard_buffer;               // u8[]
    constexpr u32 editor_preview_flags = nm::addr::editor_preview_flags;          // s32
    constexpr u32 actor_mode = nm::addr::actor_mode;                    // s32
    constexpr u32 move_table_extra_ptr = nm::addr::moveset_query_move_list_ptr;          // s32
    constexpr u32 superstar_editor_heap_copy_6 = nm::addr::superstar_editor_heap_copy_6;  // s32
    constexpr u32 group_slots = nm::addr::group_slots;                   // s32
    constexpr u32 moveset_copy = nm::addr::moveset_copy;                  // s32
    constexpr u32 part_saved_choice_0 = nm::addr::scene_actor_part_states;           // u8
    constexpr u32 part_saved_choice_1 = nm::addr::part_saved_choice_1;           // u8
    constexpr u32 part_saved_choice_2 = nm::addr::part_saved_choice_2;           // u8
    constexpr u32 part_saved_choice_3 = nm::addr::part_saved_choice_3;           // u8
    constexpr u32 part_saved_choice_4 = nm::addr::part_saved_choice_4;           // u8
    constexpr u32 part_saved_choice_5 = nm::addr::part_saved_choice_5;           // u8
    constexpr u32 part_saved_choice_6 = nm::addr::part_saved_choice_6;           // u8
    constexpr u32 part_saved_choice_7 = nm::addr::part_saved_choice_7;           // u8
    constexpr u32 part_saved_choice_8 = nm::addr::part_saved_choice_8;           // u8
    constexpr u32 part_saved_choice_9 = nm::addr::part_saved_choice_9;           // u8
    constexpr u32 sorted_choice_list = nm::addr::sorted_choice_list;            // s32
    constexpr u32 slot_lists = nm::addr::slot_lists;                    // s32
    constexpr u32 effect_cache_ready = nm::addr::front_end_effects_ready;            // s16
    constexpr u32 slot_lists_saved_copy = nm::addr::slot_lists_saved_copy;         // s32
    constexpr u32 edited_moveset = nm::addr::edited_moveset;                // s32
    constexpr u32 actor_modes = nm::addr::actor_modes;                   // s32[]
    constexpr u32 part_colours = nm::addr::part_colours;                  // u8[]
    constexpr u32 unpacked_abilities = nm::addr::unpacked_abilities;            // s32
    constexpr u32 intro_set = nm::addr::intro_set;                     // s32
    constexpr u32 costume_copies = nm::addr::costume_copies;                // s32
    constexpr u32 entrance_actor_phases = nm::addr::entrance_actor_phases;         // s32[]
    constexpr u32 slot_move_list = nm::addr::slot_move_list;                // s32
    constexpr u32 move_choice_list = nm::addr::move_choice_list;              // s32
    constexpr u32 video_time = nm::addr::video_time;                    // s32
    constexpr u32 intro_set_stages = nm::addr::intro_set_stages;              // u16[]
    constexpr u32 intro_set_stage_effects = nm::addr::intro_set_stage_effects;       // s8[]
    constexpr u32 effect_burst_sprite = nm::addr::effect_burst_sprite;           // s32
    constexpr u32 effect_burst_sprite_vertices = nm::addr::effect_burst_sprite_vertices;  // s32
    constexpr u32 effect_burst_sprite_vertex_count = nm::addr::effect_burst_sprite_vertex_count; // u16
    constexpr u32 entering_entrant = nm::addr::entering_entrant;              // s32
    constexpr u32 entrance_caption_sound_played = nm::addr::entrance_caption_sound_played; // s32
    constexpr u32 entrance_caption_text = nm::addr::entrance_caption_text;         // base
    constexpr u32 entrance_caption_second_text = nm::addr::entrance_caption_second_text;  // u8
    constexpr u32 video_entry = nm::addr::video_entry;                   // s32
    constexpr u32 video_list = nm::addr::video_list;                    // s32
    constexpr u32 palette_channel_shifts = nm::addr::palette_channel_shifts;        // s8[]
    constexpr u32 spirit_chance_table = nm::addr::spirit_chance_table;           // s16[] (pairs)
    constexpr u32 spirit_chance_table_0_chance = nm::addr::spirit_chance_table_0_chance;  // s16[]
    constexpr u32 mall_text_widget_half = nm::addr::mall_text_widget_half;         // u8
    constexpr u32 widget_close_frames = nm::addr::widget_close_frames;           // s32
    constexpr u32 text_grid_built = nm::addr::text_grid_built;               // s32
    constexpr u32 mode_header_records = nm::addr::mode_header_records;           // base (stride 3)
    constexpr u32 mode_header_record_context_12 = nm::addr::mode_header_record_context_12; // base
    constexpr u32 intro_set_now = nm::addr::intro_set_now;                 // s32 / u32
    constexpr u32 intro_set_stage = nm::addr::intro_set_stage;               // s32
    constexpr u32 height_special_formats = nm::addr::height_special_formats;        // s32[4]
    constexpr u32 text_pct_d_pct_d = nm::addr::text_pct_d_pct_d;              // char[]
    constexpr u32 text_height_dashes = nm::addr::text_height_dashes;            // char[]
    constexpr u32 turning_animation_files = nm::addr::turning_animation_files;       // s16[]
    constexpr u32 parts_page_part_table = nm::addr::parts_page_part_table;         // base (stride 0xA)
    constexpr u32 seeding_page_label_sets = nm::addr::seeding_page_label_sets;       // u16[]
    constexpr u32 weapon_page_saved_weapon = nm::addr::weapon_page_saved_weapon;      // s8[3]
    constexpr u32 move_subcategory_count = nm::addr::move_subcategory_count;        // s32
    constexpr u32 mall_category = nm::addr::mall_category;                 // s16
    constexpr u32 mall_shown_money = nm::addr::mall_shown_money;              // s32
    constexpr u32 mall_coin_still = nm::addr::mall_coin_still;               // u8
    constexpr u32 mall_coin_frame = nm::addr::mall_coin_frame;               // u8
    constexpr u32 pause_menu_display_list = nm::addr::pause_menu_display_list;       // s32
    constexpr u32 pause_display_lists = nm::addr::pause_display_lists;           // s32[3]
    constexpr u32 pause_menu_pictures = nm::addr::pause_menu_pictures;           // s32[0x29]
    constexpr u32 effect_texture_cache_blocks = nm::addr::effect_texture_cache_blocks;   // s32[16]
    constexpr u32 effect_resident_texture_ptr = nm::addr::effect_resident_texture_ptr;   // s32
    constexpr u32 effect_texture_files = nm::addr::effect_texture_files;          // s16[16]
    constexpr u32 effect_texture_use_order = nm::addr::effect_texture_use_order;      // s16[16]
    constexpr u32 effect_texture_lru_slot = nm::addr::effect_texture_lru_slot;       // s16
    constexpr u32 effect_texture_cache_slots = nm::addr::effect_texture_cache_slots;    // base
    constexpr u32 lower_name_box_state = nm::addr::lower_name_box_state;          // s16
    constexpr u32 lower_name_box_text = nm::addr::lower_name_box_text;           // s32
    constexpr u32 name_box_pending = nm::addr::name_box_pending;              // s16
    constexpr u32 name_box_ready = nm::addr::name_box_ready;                // s16
    constexpr u32 hud_popup_3 = nm::addr::hud_popup_3;                   // P<s32>[] (offset 0, 0xDC)
    constexpr u32 hud_popup_4 = nm::addr::hud_popup_4;                   // P<s32>[] (offset 0, 0xDC)
    constexpr u32 count_out_number = nm::addr::count_out_number;              // s16
    constexpr u32 count_out_digit_styles = nm::addr::count_out_digit_styles;        // s16[2]
    constexpr u32 text_grid_lines = nm::addr::text_grid_lines;               // s8[]
    constexpr u32 menu_backdrop_part_pools = nm::addr::menu_backdrop_part_pools;      // s32[10]
    constexpr u32 menu_backdrop_part_meshes = nm::addr::menu_backdrop_part_meshes;     // base (stride 0x34)
    constexpr u32 menu_backdrop_pool = nm::addr::menu_backdrop_pool;            // s32
    constexpr u32 menu_backdrop_model_parts = nm::addr::menu_backdrop_model_parts;     // base
    constexpr u32 backdrop_object_c_bone = nm::addr::backdrop_object_c_bone;        // base
    constexpr u32 menu_backdrop_object_c_part = nm::addr::menu_backdrop_object_c_part;   // base
    constexpr u32 card_match_count = nm::addr::card_match_count;              // u8
    constexpr u32 page_word_a = nm::addr::page_word_a;                   // s32
    constexpr u32 page_word_b = nm::addr::page_word_b;                   // s32
    constexpr u32 keyboard_mode = nm::addr::keyboard_mode;                 // s32 / P<void>
    constexpr u32 editor_abilities = nm::addr::editor_abilities;              // s32
    constexpr u32 card_page_cursor = nm::addr::card_page_cursor;              // s16
    constexpr u32 card_mode = nm::addr::card_mode;                     // u16
    constexpr u32 card_screen_rows = nm::addr::card_screen_rows;              // P<void>
    constexpr u32 seeding_page_rows = nm::addr::seeding_page_rows;             // P<void>
    constexpr u32 select_screen_26_x = nm::addr::select_screen_26_x;            // s16
    constexpr u32 select_screen_26_matrix = nm::addr::select_screen_26_matrix;       // base
    constexpr u32 select_screen_27_x = nm::addr::select_screen_27_x;            // s16
    constexpr u32 select_screen_27_matrix = nm::addr::select_screen_27_matrix;       // base
    constexpr u32 effect_resident_texture_buffer = nm::addr::effect_resident_texture_buffer;// base
    constexpr u32 keyboard_page_rows = nm::addr::keyboard_page_rows;            // P<void>
    constexpr u32 editor_looks = nm::addr::editor_looks;                  // s32 / P<void>
    constexpr u32 editor_moves = nm::addr::editor_moves;                  // s32
    constexpr u32 entrant_belt_flags = nm::addr::entrant_belt_flags;            // s32[]
    constexpr u32 match_objects = nm::addr::match_objects;                 // base (stride 0xB4)
    constexpr u32 widget_close_limit = nm::addr::widget_close_limit;            // s8
    constexpr u32 wrestlers = nm::addr::wrestler_records;                     // base (stride 0x358)
    constexpr u32 slot_extras = nm::addr::slot_extras;                   // u8[] (stride 8)
    constexpr u32 match_slot_superstars = nm::addr::match_slot_superstars;         // s32[]
    constexpr u32 match_slot_controllers = nm::addr::match_slot_controllers;        // s32[]
    constexpr u32 match_slot_costumes = nm::addr::match_slot_costumes;           // s32[]
} // namespace awa_addr

// Rounds an address up to the "high half" value a MIPS lui/addiu pair would load (adds 0x8000, keeps
// the top 16 bits).
static inline s32 awa_hi(u32 a) {
    return (s32)((a + 0x8000u) & 0xFFFF0000u);
}

// func_80130108 (show_mall_item_text)
// Shows the description text of a mall item: fetches the entry for the current category, hides the
// previous text widget and fades in a new one, alternating between two widget ids.
void awa_show_mall_item_text(s32 item) {
    s32 file = (s32)*P<s16>(awa_addr::mall_category);
    u8 text[0x100]{};

    u32 data = (u32)native::qcs_load_page_text_file((s32)(s16)file);
    u32 count = (u32)nm::view::DataTableHeaderView(data).count_byte();
    u32 p = data + 9u;
    if (item >= 0 && item < (s32)count) {
        for (s32 skip = 0; skip < item; ++skip) {
            p += 0xAu;
            while (*P<u8>(p++) != 0u) {}
            while (*P<u8>(p++) != 0u) {}
        }
        p += 0xAu;
        while (*P<u8>(p++) != 0u) {}
        size_t pos = 0;
        for (;;) {
            u8 ch = *P<u8>(p++);
            if (pos + 1 < sizeof(text)) {
                text[pos++] = ch;
            }
            if (ch == 0u) {
                break;
            }
        }
        text[sizeof(text) - 1] = 0u;
    }

    u8 half = *P<u8>(awa_addr::mall_text_widget_half);
    s32 prev_widget = (half == 0) ? 0xB : 0xA;
    native::gwm_menu_widget_command(1, prev_widget, 0, 0x80, 0, 0);

    half = *P<u8>(awa_addr::mall_text_widget_half);
    s32 text_widget = (half == 1) ? 0xB : 0xA;
    *P<u8>(awa_addr::mall_text_widget_half) = (u8)(half ^ 1);

    native::gwm_make_text_widget_host(1, text_widget, 0x69, 0xB2, 0x10, 0x10, text, 5, -1, -1);
    native::gwm_menu_widget_command(1, text_widget, 8, -0x69006A, 0, 0);
    native::gwm_menu_widget_command(1, text_widget, 0, 0x8005, 0, 0);
}

// func_80130898 (animation_event_frame)
// Looks through the eight event slots of an animation file's record and returns the frame number of
// the given event, or 0 if it has none.
u32 awa_animation_event_frame(s32 file, s32 event) {
    u32 entry = (u32)native::movex_anim_recpart((s32)(s16)file);
    for (s32 i = 0; i < 8; i++, entry += 2) {
        u8 frame_val = *P<u8>(entry);
        if (frame_val != 0 && (s32)nm::view::CharPairView(entry).c1() == event) {
            return (u32)frame_val;
        }
    }
    return 0U;
}

// func_80142620 (free_spent_effects_and_sync_objects)
// Clears match objects of kinds 0x1F/0x20 whose shape has finished (no holder, no kind), then re-syncs
// the models of all seven match objects.
void awa_free_spent_effects_and_sync_objects(void) {
    u32 obj = awa_addr::match_objects;
    u32 shape = awa_addr::object_shapes;
    for (s32 i = 0; i < 7; i++, obj += 0xB4, shape += 0x8C) {
        s32 kind = nm::view::MatchObjectView(obj).kind();
        if ((u32)(kind - 0x1F) < 2U && *P<u8>(shape) == 1) {
            nm::view::MatchObjectView(obj).holder() = -1;
            nm::view::MatchObjectView(obj).kind() = -1;
            nm::view::MatchObjectView(obj).held_by() = -1;
            nm::view::MatchObjectView(obj).last_holder() = -1;
            nm::view::MatchObjectView(obj).flags() = 0;
        }
        native::pmc_sync_match_object_model(i);
    }
}

// func_80142770 (step_widget_orbit)
// Moves a menu widget along a figure-of-eight path around the screen centre, advancing its angle a
// little each frame; skipped while effect bits 0xC are set.
void awa_step_widget_orbit(P<void> widget) {
    u32 w = (u32)widget;
    if ((nm::view::WidgetView(w).effects() & 0xC) != 0) {
        return;
    }
    f32 angle = nm::view::WidgetView(w).step_x();
    f32 c = native::math_cosf(angle);
    nm::view::WidgetView(w).x() = c;

    angle = nm::view::WidgetView(w).step_x();
    f32 s = native::math_sinf(static_cast<f32>(2.0f * angle));
    f32 x = nm::view::WidgetView(w).x();
    f32 next_angle = nm::view::WidgetView(w).step_x() + 0.03141593f;
    f32 y = s * nm::view::WidgetView(w).step_y();
    nm::view::WidgetView(w).y() = y;
    nm::view::WidgetView(w).step_x() = next_angle;
    nm::view::WidgetView(w).x() = (x * 120.0f) + 160.0f;
    nm::view::WidgetView(w).y() = (y * 60.0f) + 120.0f;
    if (next_angle >= 6.2831855f) {
        nm::view::WidgetView(w).step_x() = next_angle - 6.2831855f;
    }
}

// func_80143378 (wrestler_state_139_drop_weapon)
// Wrestler state 139: keeps him clear of walls, plays the drop animation, releases the held object on
// frame 3 and runs the end-of-animation handling.
void awa_wrestler_state_139_drop_weapon(P<void> step) {
    u32 st = (u32)step;
    s32 his = static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a);
    native::eng_push_out_of_walls(his, 0x40800000, 0, 0xFFFFE);

    his = static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a);
    native::ama_start_animation(his, 0x3066, 3);

    his = static_cast<s32>(P<void>(nm::view::StepContextView(st).his_record()).a);
    s16 anim_frame = nm::view::WrestlerView(his).anim_frame();
    if (anim_frame == 3) {
        native::cfg_release_held_object(his, 1);
    }
    native::maf_on_animation_ending((s32)st, 0);
}

// Host-RGBA helper for awa_set_colour_tint (kind 0/1, slot 0..3).
static void awa_set_colour_tint_rgba(s32 kind, s32 slot, u8 r, u8 g, u8 b, u8 a) {
    u32 s = (u32)(slot & 0xFF);
    u32 k = (u32)(kind & 0xFF);
    if (s >= 4U || k >= 2U) {
        return;
    }
    const u8 rgba[4] = { r, g, b, a };
    u32 tint_a = awa_addr::colour_tint_amounts + (s * 4U);
    u32 tint_b = awa_addr::colour_tint_signs + (s * 4U);
    // Keep both double-buffered tint halves synchronized so colour_tint_frame toggles never expose stale tints.
    for (s32 fi = 0; fi < 2; fi++) {
        s32 frame_off = fi * 0x10;
        for (u32 c = 0; c < 4U; c++) {
            native::ui_split_tint_value(P<s8>(frame_off + (s32)(tint_a + c)), P<s8>(frame_off + (s32)(tint_b + c)), (s32)rgba[c]);
        }
    }
}

// func_80001A04 (reset_colour_tints)
// Resets all colour tints (4 slots x 2 kinds) to neutral grey, full alpha.
void awa_reset_colour_tints(void) {
    for (u32 slot = 0; slot < 4U; slot++) {
        for (u32 kind = 0; kind < 2U; kind++) {
            awa_set_colour_tint_rgba((s32)kind, (s32)slot, 0x80u, 0x80u, 0x80u, 0xFFu);
        }
    }
}

// func_800080B8 (write_space_escapes)
// Writes "#n" spacing escapes that add up to the given number of pixels (at most 35 per escape) and
// returns the end of the text.
P<s8> awa_write_space_escapes(P<s8> destination, s32 pixels) {
    P<s8> out = destination;
    s32 rem = pixels;
    while (rem > 0) {
        s32 chunk = (rem >= 0x23) ? 0x23 : rem;
        out[0] = '#';
        out[1] = (s8)((chunk < 10) ? (chunk + '0') : (chunk + 0x37));
        out += 2;
        rem -= chunk;
    }
    *out = 0;
    return out;
}

// func_80010FD4 (make_rotation_y)
// Builds a 4x4 rotation matrix about the Y axis from an angle in degrees.
void awa_make_rotation_y_native(f32 m[4][4], f32 angle) {
    f32 rad = angle * *P<f32>(awa_addr::degrees_to_radians);
    f32 s = nm_arg<f32>(native::math_sinf(rad));
    f32 c = native::math_cosf(rad);
    m[0][0] = c;    m[0][1] = 0.0f; m[0][2] = -s;   m[0][3] = 0.0f;
    m[1][0] = 0.0f; m[1][1] = 1.0f; m[1][2] = 0.0f; m[1][3] = 0.0f;
    m[2][0] = s;    m[2][1] = 0.0f; m[2][2] = c;    m[2][3] = 0.0f;
    m[3][0] = 0.0f; m[3][1] = 0.0f; m[3][2] = 0.0f; m[3][3] = 1.0f;
}

void awa_make_rotation_y(P<void> matrix, f32 angle) {
    f32 m[4][4];
    awa_make_rotation_y_native(m, angle);
    u32 dst = (u32)matrix;
    for (u32 r = 0; r < 4u; ++r) {
        for (u32 col = 0; col < 4u; ++col) {
            nm::ref<f32>(dst + (r * 4u + col) * 4u) = m[r][col];
        }
    }
}

// func_80027A50 (set_sound_reverb_send)
// Sets the reverb send (clamped to 0..127) on every sound channel playing the given handle; returns
// how many channels matched.
s32 awa_set_sound_reverb_send(s32 handle, s32 amount) {
    if (handle == 0) {
        return 0;
    }
    s32 clamped = amount;
    if (clamped < 0) {
        clamped = 0;
    } else if (clamped >= 0x80) {
        clamped = 0x7F;
    }

    s32 count = 0;
    s32 n = *P<s32>(awa_addr::sound_channel_count);
    u32 ch = (u32)*P<s32>(awa_addr::sound_channels);
    for (s32 i = 0; i < n; i++, ch += 0x13C) {
        if (nm::view::SoundChannelView(ch).handle() == handle) {
            count++;
            nm::view::SoundChannelView(ch).reverb_send() = (s8)clamped;
            nm::view::SoundChannelView(ch).last_reverb() = (s8)0xFF;
        }
    }
    return count;
}

// func_8002FE00 (cont_channel_reset)
// Sends a controller-channel reset through the serial interface: builds the command block for the
// channel, runs the write and read DMA with the queue, and returns the final status.
s32 awa_cont_channel_reset(s32 queue, s32 channel) {
    native::core_si_get_access();
    *P<s32>(awa_addr::pak_pif_status) = 1;

    u32 dst = awa_addr::pak_pif_buffer;
    for (s32 i = 0; i < channel; i++, dst += 1) {
        *P<s8>(dst) = 0;
    }
    *P<s8>(dst) = (s8)0xFD;
    nm::view::CharPairView(dst).c1_s() = (s8)0xFE;

    native::os_si_raw_start_dma(1, (s32)awa_addr::pak_pif_buffer);
    native::os_recv_mesg(queue, 0, 1);
    s32 result = native::os_si_raw_start_dma(0, (s32)awa_addr::pak_pif_buffer);
    native::os_recv_mesg(queue, 0, 1);
    native::sh_si_release_access();
    return result;
}

// func_800DB8AC (set_name_box_superstar)
// Asks the lower name box to show a wrestler's name. A change frees the old text texture first and
// builds the new one on a later call; once the pending name matches, the box is marked ready.
void awa_set_name_box_superstar(s32 superstar, s32 costume) {
    s32 pending = (s32)*P<s16>(awa_addr::name_box_pending);
    s32 target = (s32)(s16)superstar;
    if (pending != target) {
        s32 tex = *P<s32>(awa_addr::lower_name_box_text);
        *P<s16>(awa_addr::lower_name_box_state) = -1;
        *P<s16>(awa_addr::name_box_ready) = 0;
        if (tex != 0) {
            *P<s16>(awa_addr::name_box_pending) = 0x1000;
            native::awa_free_text_texture(tex);
            *P<s32>(awa_addr::lower_name_box_text) = 0;
        } else {
            *P<s16>(awa_addr::name_box_pending) = (s16)superstar;
            s32 name = native::menu_superstar_name(target, (s32)(s16)costume);
            *P<s32>(awa_addr::lower_name_box_text) = native::gam_build_text_texture(name, 0x30);
        }
    } else if (pending >= 0) {
        *P<s16>(awa_addr::name_box_ready) = 1;
    } else {
    }
}

// func_800DD81C (format_minutes_seconds)
// Formats a time in seconds as minutes and seconds with leading zeros (and a hundreds-of-minutes part
// when needed), using the game's unit strings.
void awa_format_minutes_seconds(s32 out, u32 total_seconds) {
    s32 cur = out;
    u32 hundreds_of_mins = total_seconds / 6000U;
    if (hundreds_of_mins != 0) {
        s32 next = static_cast<s32>(native::glc_format_number(cur, (s32)hundreds_of_mins, 0).a);
        cur = native::ui_copy_text_string(next, 0xF1A6);
    }
    s32 mins = (s32)((total_seconds / 60U) - (hundreds_of_mins * 100U));
    if (mins < 10) {
        *P<s8>((u32)cur) = '0';
        cur += 1;
    }
    s32 next2 = static_cast<s32>(native::glc_format_number(cur, mins, 0).a);
    cur = native::ui_copy_text_string(next2, 0xF1A8);
    u32 secs = total_seconds % 60U;
    if ((s32)secs < 10) {
        *P<s8>((u32)cur) = '0';
        cur += 1;
    }
    s32 next3 = static_cast<s32>(native::glc_format_number(cur, (s32)secs, 0).a);
    native::ui_copy_text_string(next3, 0xF1A9);
}

// func_800E3E64 (write_story_and_save)
// Writes the current story/match progress into the save image (match type, progress kind, venue,
// entrant count, picks, story records, rules) and saves.
void awa_write_story_and_save(void) {
    u32 img = (u32)*P<P<void>>(awa_addr::save_image);
    u32 story = img + 0x6F90;
    native::mem_zero_bytes((s32)story, 0x88);

    nm::view::SaveImageView(img).story() = (s8)nm::match_type();
    nm::view::SaveImageView(img).saved_progress_kind() = (s8)*P<s32>(awa_addr::saved_progress_kind);
    nm::view::SaveImageView(img).progress_byte_2() = (s8)*P<s32>(awa_addr::tournament_venue);
    nm::view::SaveImageView(img).entrant_count_less_1() = (s8)(*P<u8>(awa_addr::entrant_count_low_byte) - 1);

    native::agm_store_story_picks((s32)(img + 0x6F98));
    native::pmc_pack_story_records((s32)(img + 0x6FC8));

    s32 mt = nm::match_type();
    s32 kind = 4;
    if (!(mt & 0x40) && !(mt & 0x10)) {
        kind = (mt & 2) != 0;
    }
    native::wr_pack_rules((s32)(story + 4), (s32)awa_addr::rules_page_choices, kind);
    native::gameplay_save_write();
}

// func_800E7404 (free_move_tables)
// Frees the thirteen heap tables used by the move editor.
void awa_free_move_tables(void) {
    static constexpr u32 kTablePtrs[13] = {
        awa_addr::slot_choice_lists,
        awa_addr::choice_moves,
        awa_addr::move_records_8,
        awa_addr::edited_moveset,
        awa_addr::slot_lists,
        awa_addr::group_slots,
        awa_addr::sorted_choice_list,
        awa_addr::move_choice_list,
        awa_addr::unpacked_slots,
        awa_addr::unpacked_abilities,
        awa_addr::slot_move_list,
        awa_addr::move_table_extra_ptr,
        awa_addr::slot_lists_saved_copy,
    };
    for (u32 addr : kTablePtrs) {
        native::mem_heap_free(P<void>(*P<s32>(addr)));
    }
}

// func_800EB77C (set_pair_states)
// Puts attacker and victim into linked states and sets the pairing flags on both records.
void awa_set_pair_states(s32 attacker, s32 attacker_state, s32 man, s32 man_state) {
    native::wrs_put_pair_in_states_linked(attacker, attacker_state, man, man_state);
    u32 a = (u32)attacker;
    u32 m = (u32)man;
    nm::view::WrestlerView(a).flags_80() = (u16)(nm::view::WrestlerView(a).flags_80() | 1U);
    nm::view::WrestlerView(m).flags_80() = (u16)(nm::view::WrestlerView(m).flags_80() | 1U);
    nm::view::WrestlerView(a).flags_88() = (u16)(nm::view::WrestlerView(a).flags_88() | 2U);
    u16 new_m88 = (u16)(nm::view::WrestlerView(m).flags_88() | 2U);
    nm::view::WrestlerView(m).flags_88() = new_m88;
}

// func_8010A960 (step_costume)
// Steps a wrestler's costume number forward or back (wrapping 0..3) to the next one that is not
// already taken; returns the original costume if none is free.
s32 awa_step_costume(s32 id, s32 costume, s32 step) {
    s32 cur = costume;
    if (native::gta_first_free_costume(id) >= 0) {
        for (;;) {
            s32 next = cur + step;
            cur = (next < 4) ? next : 0;
            if (cur < 0) {
                cur = 3;
            }
            if (cur == costume) {
                break;
            }
            if (native::chs_costume_taken(id, cur) == 0) {
                return cur;
            }
        }
    }
    return costume;
}

// func_8010B6F0 (step_keyframe_track)
// Advances the keyframe track timer; at the end of an entry moves to the next one. Returns -1 when the
// track jumps back to its loop point, otherwise 0.
s32 awa_step_keyframe_track(void) {
    s32 track = *P<s32>(awa_addr::video_list);
    if (track == 0) {
        return 0;
    }
    s32 entry = *P<s32>(awa_addr::video_entry);
    u16 key_word = *P<u16>((u32)track + (u32)(entry * 2) + 2);
    s32 t = *P<s32>(awa_addr::video_time) + 1;
    *P<s32>(awa_addr::video_time) = t;
    if (t >= (s32)(key_word & 0xFFFU)) {
        s32 next_entry = entry + 2;
        u32 next_key = (u32)track + (u32)(next_entry * 2);
        s16 next_word = *P<s16>(next_key);
        *P<s32>(awa_addr::video_time) = 0;
        *P<s32>(awa_addr::video_entry) = next_entry;
        if (next_word < 0) {
            *P<s32>(awa_addr::video_entry) = (s32)nm::view::BracketPointRecView(next_key).w2() * 2;
            return -1;
        }
    }
    return 0;
}

// func_80115164 (weapon_page_leave)
// Leaving the weapon page: closes its widgets and restores the preview actor's saved weapon and looks.
void awa_weapon_page_leave(P<void> editor) {
    native::gwm_menu_widget_command(1, 0xC, 0, 0x80, 0, 1);
    native::pmc_close_scroll_list_widgets();

    u32 ed = (u32)editor;
    u32 actor = nm::view::EditorStateView(ed).actors();
    nm::view::EditorStateView(ed).actor_draw_flags() = 0x80;

    s8 b0 = nm::view::S8TripleView(awa_addr::weapon_page_saved_weapon).v0();
    s8 b1 = nm::view::S8TripleView(awa_addr::weapon_page_saved_weapon).v1();
    s8 b2 = nm::view::S8TripleView(awa_addr::weapon_page_saved_weapon).v2();

    nm::view::SceneActorView(actor).weapon() = b0;
    nm::view::SceneActorView(actor).wanted_looks_3a() = b1;
    nm::view::SceneActorView(actor).wanted_looks_3b() = b2;
    *P<s32>(awa_addr::editor_preview_flags) = 0;
}

// func_8011846C (draw_mode_header)
// Draws the mode header picture: kinds 2..4 use fixed pictures, otherwise the picture, position and
// value come from the header record for the current menu context.
void awa_draw_mode_header(P<s32> display_list, s32 kind) {
    s32 picture;
    s32 x;
    s32 header_value;
    if (kind >= 2 && kind < 5) {
        picture = (s32)(s8)(kind - 1);
        x = 0;
        header_value = 0;
    } else {
        u32 rec;
        if (native::ovl_menu_context() == 0xC) {
            rec = awa_addr::mode_header_record_context_12;
        } else {
            s32 mc = native::ovl_menu_context();
            rec = awa_addr::mode_header_records + (u32)(mc * 3);
        }
        picture = (s32)nm::view::S8TripleView(rec).v0();
        x = (s32)nm::view::S8TripleView(rec).v1();
        header_value = (s32)nm::view::S8TripleView(rec).v2();
    }
    native::rom_draw_header_picture(P<P<s32>>(display_list.a), picture, x, header_value);
}

// func_8011ABF0 (set_intro_set)
// Switches the intro sequence to a set: changes the stage (and its match flag) if needed, then places
// the set's object and starts its stage effect unless bit 0x8000 says otherwise.
void awa_set_intro_set(u32 set) {
    u16 entry = *P<u16>(awa_addr::intro_set_stages + ((set & 0x7FU) * 2U));
    s32 entry_val = (s32)entry;
    if (*P<s32>(awa_addr::intro_set_stage) != entry_val) {
        *P<s32>(awa_addr::intro_set_stage) = entry_val;
        if (entry_val != 0) {
            nm::match_flags() = (entry_val & 0x80) ? 0x10000 : 0;
        }
        native::scene_set_stage(entry_val & 0x7F);
    }
    *P<u32>(awa_addr::intro_set_now) = set;
    if (!(set & 0x8000U)) {
        native::qcs_place_intro_set_object((s32)((set >> 8) & 3U));
        s8 eff = *P<s8>(awa_addr::intro_set_stage_effects + ((set >> 0xC) & 3U));
        native::wrs_start_stage_effect((s32)eff);
        if (!(*P<s32>(awa_addr::game_loop_route_flags) & 4)) {
            *P<s32>(awa_addr::intro_set) = 0;
        }
    }
}

// func_8011B190 (reset_effect_texture_cache)
// Resets the 16-slot effect texture cache (blocks, file ids, use order) and reloads the resident
// effect texture.
void awa_reset_effect_texture_cache(void) {
    u32 tex = awa_addr::effect_texture_cache_slots;
    for (s32 slot = 0; slot < 0x10; slot++, tex += 0x800) {
        *P<s32>(awa_addr::effect_texture_cache_blocks + (u32)(slot * 4)) = (s32)tex;
        *P<s16>(awa_addr::effect_texture_files + (u32)(slot * 2)) = 0;
        *P<s16>(awa_addr::effect_texture_use_order + (u32)(slot * 2)) = (s16)slot;
    }
    native::files_read_native(0xF7, (s32)awa_addr::effect_resident_texture_buffer);
    *P<s32>(awa_addr::effect_resident_texture_ptr) = (s32)awa_addr::effect_resident_texture_buffer;
    *P<s16>(awa_addr::effect_cache_ready) = 1;
}

// Host-buffer variant of awa_format_height_text.
s32 awa_format_height_text_host(u32 height, u8* out, size_t cap, s32 a, s32 b) {
    if (height < 0x24U) {
        return native::eng_format_string_host(out, cap, (s32)awa_addr::text_pct_d_pct_d, ((s32)height / 12) + 5, (s32)height % 12);
    }
    if ((u32)(height - 0x24U) < 4U) {
        s32 fmt = *P<s32>(awa_addr::height_special_formats + (height - 0x24U) * 4U);
        return native::eng_format_string_host(out, cap, fmt, a, b);
    }
    return native::eng_format_string_host(out, cap, (s32)awa_addr::text_height_dashes, (s32)height, b);
}

// func_8011B38C (format_height_text)
// Formats a height value as text: feet and inches for the normal range, a special string for the four
// values above it, or a fallback format.
s32 awa_format_height_text(u32 height, s32 out, s32 a, s32 b) {
    if (height < 0x24U) {
        native::eng_format_string(out, (s32)awa_addr::text_pct_d_pct_d, ((s32)height / 12) + 5, (s32)height % 12);
        return out;
    }
    if ((u32)(height - 0x24U) < 4U) {
        s32 fmt = *P<s32>(awa_addr::height_special_formats + (height - 0x24U) * 4U);
        native::eng_format_string(out, fmt, a, b);
        return out;
    }
    native::eng_format_string(out, (s32)awa_addr::text_height_dashes, (s32)height, b);
    return out;
}

// func_8011BF8C (fill_quad_vertices)
// Fills four vertices of a textured screen quad from its corner positions and texture coordinates.
void awa_fill_quad_vertices(P<void> vtx, s32 x0, s32 y0, s32 x1, u16 y1, s32 s0, s32 t0, s32 s1, s32 t1) {
    u32 v = (u32)vtx;
    s16 sf0 = (s16)(s0 << 5);
    s16 sf1 = (s16)(s1 << 5);
    s16 tf0 = (s16)(t0 << 5);
    s16 tf1 = (s16)(t1 << 5);

    nm::view::VertexView(v)[0].x() = (s16)x0;
    nm::view::VertexView(v)[0].y() = (s16)y0;
    nm::view::VertexView(v)[0].z() = 0;
    nm::view::VertexView(v)[0].s() = sf0;
    nm::view::VertexView(v)[0].t() = tf0;

    nm::view::VertexView(v)[1].x() = (s16)x1;
    nm::view::VertexView(v)[1].y() = (s16)y0;
    nm::view::VertexView(v)[1].z() = 0;
    nm::view::VertexView(v)[1].s() = sf1;
    nm::view::VertexView(v)[1].t() = tf0;

    nm::view::VertexView(v)[2].x() = (s16)x0;
    nm::view::VertexView(nm::view::VertexView(v)[2].addr()).y() = y1;
    nm::view::VertexView(v)[2].z() = 0;
    nm::view::VertexView(v)[2].s() = sf0;
    nm::view::VertexView(v)[2].t() = tf1;

    nm::view::VertexView(v)[3].x() = (s16)x1;
    nm::view::VertexView(nm::view::VertexView(v)[3].addr()).y() = y1;
    nm::view::VertexView(v)[3].z() = 0;
    nm::view::VertexView(v)[3].s() = sf1;
    nm::view::VertexView(v)[3].t() = tf1;
}

// func_8011C32C (draw_effect_sprite_80131930)
// Draws the burst effect sprite: links its display list and vertices, loads its texture and emits the
// two triangles.
void awa_draw_effect_sprite_80131930(P<P<void>> list) {
    u32 dl = *P<u32>(list.a);

    nm::view::GfxView(dl)[0].w0() = (s32)0xDE000000U;
    nm::view::GfxView(dl)[0].w1() = *P<s32>(awa_addr::effect_burst_sprite);
    s32 vcnt = (s32)*P<u16>(awa_addr::effect_burst_sprite_vertex_count);
    nm::view::GfxView(dl)[1].w0() = (s32)(((vcnt & 0xFF) << 0xC) | ((vcnt & 0x7F) * 2) | 0x01000000);
    nm::view::GfxView(dl)[1].w1() = *P<s32>(awa_addr::effect_burst_sprite_vertices);
    dl += 0x10u;

    if (native::caa_load_effect_sprite_texture_dl(dl, P<void>(awa_addr::effect_burst_sprite), 0) != 0) {
        nm::view::GfxView(dl).w0() = 0x07000206;
        nm::view::GfxView(dl).w1() = 0x604;
        dl += 0x8u;
    }
    *P<u32>(list.a) = dl;
}

// func_801260FC (moves_subcategory_page_leave)
// Leaving the move subcategory page: closes each subcategory widget and the list widget.
s32 awa_moves_subcategory_page_leave(void) {
    s32 count = *P<s32>(awa_addr::move_subcategory_count);
    for (s32 i = 0; i < count; ) {
        i++;
        native::gwm_menu_widget_command(1, i, 0xF, 5, 0, 0);
        count = *P<s32>(awa_addr::move_subcategory_count);
    }
    return nm_arg<s32>(native::gwm_menu_widget_command(1, 0xA, 0xF, 5, 0, 0));
}

// func_80127AD0 (fade_move_info)
// Fades the five move-info widgets starting at `index` (and widget 8) out when `fade` is set, or shows
// them again.
void awa_fade_move_info(s32 index, s32 fade) {
    if (fade & 0xFF) {
        for (s32 i = 0; i < 5; i++) {
            s32 w = index + i;
            if (native::gwm_menu_widget_command(1, w, 0x16, 0, 0, 0) != 0) {
                native::gwm_menu_widget_command(1, w, 0xF, 5, 0, 0);
            }
        }
        if (native::gwm_menu_widget_command(1, 8, 0x16, 0, 0, 0) != 0) {
            native::gwm_menu_widget_command(1, 8, 0, 0x80, 0, 0);
        }
    } else {
        for (s32 j = 0; j < 5; j++) {
            native::gwm_menu_widget_command(1, index + j, 0, 0x80, 0, 0);
        }
        native::gwm_menu_widget_command(1, 8, 0, 0x80, 0, 0);
    }
}

// func_80128800 (draw_list_string_picture)
// Draws a list row's string as a text picture inside the row's style rectangle, shifted vertically by
// `offset`.
void awa_draw_list_string_picture(P<s32> display_list, P<void> row, s32 text, s32 offset) {
    u32 style = (u32)nm::view::MenuRowView((u32)row).style();
    u32 pts = (u32)*P<P<void>>(style + 0x4);
    u32 dl = static_cast<u32>(*display_list);
    s32 y0 = (s32)nm::view::RowStylePointView(pts)[4].y() + offset;
    s32 y1 = (s32)nm::view::RowStylePointView(pts)[3].y() + offset;

    s32 pic = native::ui_menu_string_picture(text, 0x30);
    if (pic != 0) {
        u32 style2 = (u32)nm::view::MenuRowView((u32)row).style();
        u32 pts2 = (u32)*P<P<void>>(style2 + 0x4);
        s32 x0 = (s32)nm::view::RowStylePointView(pts2)[4].x();
        s32 x1 = (s32)nm::view::RowStylePointView(pts2)[3].x();
        native::rom_draw_menu_picture_in_span_dl(dl, P<void>(pic), x0, x1, y0, y1, 0, 0x30);
    }
    *display_list = static_cast<s32>(dl);
}

// func_80138E90 (mark_dive_at_lying_man)
// Looks for a downed opponent (states 0x79..0x7B, targeting this wrestler) who can be dived onto;
// marks him and returns 1 if found.
s32 awa_mark_dive_at_lying_man(P<void> wrestler) {
    s32 count = nm_slot_count();
    s16 my_slot = nm::view::WrestlerView((u32)wrestler).slot();
    const nm::view::WrestlerView wrestlers(nm::addr::wrestler_records);
    for (s32 i = 0; i < count; i++) {
        const nm::view::WrestlerView w = wrestlers[i];
        if (static_cast<s16>(w.superstar()) != -1 && w.target_slot() == (s32)my_slot) {
            s32 st = w.state();
            if (st >= 0x79 && st < 0x7C) {
                u8 flags = w.dive_flags();
                if ((flags & 2) && (u32)(w.phase() - 2) < 2U && !(flags & 1)) {
                    w.dive_flags() = (u8)(flags | 0x10);
                    return 1;
                }
            }
        }
    }
    return 0;
}

// func_80138EF8 (wait_menu_widgets_gone)
// Waits for all menu widgets to finish closing; after the frame limit it forces them closed. Returns 1
// once none are shown.
s32 awa_wait_menu_widgets_gone(void) {
    s32 frames = *P<s32>(awa_addr::widget_close_frames) + 1;
    s32 limit = (s32)*P<s8>(awa_addr::widget_close_limit);
    *P<s32>(awa_addr::widget_close_frames) = frames;
    if (frames == limit) {
        native::misc_wait_for_graphics_thread();
        native::gwm_menu_widget_command(0, 0, 0, 0x80, 0, 9);
        native::gwm_menu_widget_command(0, 0, 0x2A, 0, 0, 9);
        *P<s32>(awa_addr::widget_close_frames) = (s32)*P<s8>(awa_addr::widget_close_limit) - 2;
        return 0;
    }
    if (native::gea_any_menu_widget_shown() & 0xFF) {
        return 0;
    }
    *P<s32>(awa_addr::widget_close_frames) = 0;
    native::gwm_menu_widget_command(0, 0, 0x29, 0, 0, 9);
    native::mn_set_widget_close_frames(1);
    return 1;
}

// func_8013F538 (try_taunt)
// Taunt input handler: with a taunt pressed (and not blocked by place bits) starts the special taunt
// when available, otherwise the normal taunt state. Returns 1 if a taunt started.
s32 awa_try_taunt(P<void> step) {
    u32 st = (u32)step;
    if (nm::view::StepContextView(st).taunt_input() == 0) {
        return 0;
    }
    u32 his = (u32)nm::view::StepContextView(st).his_record();
    if (nm::view::WrestlerView(his).area_bits() & 0x400U) {
        return 0;
    }
    // HIAC OMG! Cell Wall Break #4: pressing Special near an opponent slumped groggy against an eligible
    // closed breakable Cell wall/door intercepts BEFORE stock whip-Special (0x5E) or taunt (0x1B)!
    if (native::hiac_try_omg4_wall_break_from_step(st)) {
        return 1;
    }
    s32 target = static_cast<s32>(P<void>(nm::view::StepContextView(st).target_record()).a);
    if (native::gam_special_move_available((s32)his, target, 0x5E) != 0) {
        his = (u32)nm::view::StepContextView(st).his_record();
        native::cfg_release_held_object((s32)his, 0);
        his = (u32)nm::view::StepContextView(st).his_record();
        native::wh_change_state((s32)his, 0x50);
        his = (u32)nm::view::StepContextView(st).his_record();
        nm::view::WrestlerView(his).phase() = 3;
        nm::view::WrestlerView(his).grab_flags() = 0x400000;
        return 1;
    }
    his = (u32)nm::view::StepContextView(st).his_record();
    native::wh_change_state((s32)his, 0x1B);
    return 1;
}

// func_801424FC (part_saved_choice)
// Returns the saved choice for an editor part kind (fixed values for a few kinds, 0 for unknown ones).
u32 awa_part_saved_choice(u32 kind) {
    switch (kind) {
    case 1:  return *P<u8>(awa_addr::part_saved_choice_0);
    case 3:  return *P<u8>(awa_addr::part_saved_choice_1);
    case 4:  return *P<u8>(awa_addr::part_saved_choice_2);
    case 6:  return *P<u8>(awa_addr::part_saved_choice_4);
    case 7:  return *P<u8>(awa_addr::part_saved_choice_7);
    case 8:  return *P<u8>(awa_addr::part_saved_choice_5);
    case 9:  return *P<u8>(awa_addr::part_saved_choice_6);
    case 10: return *P<u8>(awa_addr::part_saved_choice_8);
    case 11: return *P<u8>(awa_addr::part_saved_choice_9);
    case 12: return *P<u8>(awa_addr::part_saved_choice_3);
    case 0:
    case 13: return 0x41U;
    case 15: return 0x81U;
    default: return 0U;
    }
}

// func_80142700 (unpack_part_row_colours)
// Copies a part row's selected colour bytes into the editor's colour table, for the colours enabled in
// the row's mask.
void awa_unpack_part_row_colours(P<void> row) {
    u32 r = (u32)row;
    u32 label_index = (u32)nm::view::MenuRowView(r).label_index();
    u32 mask = (u32)(nm::view::MenuRowView(r).kind_data() & 0x3FU);
    u32 entry = awa_addr::parts_page_part_table + (label_index * 0xAU);
    if (nm::view::StorySaveTextRecView(entry).b7() == 0) {
        return;
    }
    u32 src = r + 0x74;
    for (s32 i = 0; i < 6; i++) {
        if ((mask >> i) & 1U) {
            s32 base = (s32)nm::view::StorySaveTextRecView(entry).b6();
            u8 val = *P<u8>(src);
            src += 1;
            *P<u8>(awa_addr::part_colours + (u32)(i + base)) = val;
        }
    }
}

// func_80146574 (free_menu_backdrop)
// Frees the menu backdrop: its main model parts, the ten part pools and the extra object's meshes.
void awa_free_menu_backdrop(void) {
    s32 dl = *P<s32>(awa_addr::menu_backdrop_pool);
    native::chs_free_model_parts((s32)awa_addr::menu_backdrop_model_parts, dl, 0x4E);
    *P<s32>(awa_addr::menu_backdrop_pool) = 0;

    u32 pool_at = awa_addr::menu_backdrop_part_pools;
    u32 part_at = awa_addr::menu_backdrop_part_meshes;
    for (u32 i = 0; i < 10U; i++, pool_at += 4, part_at += 0x34) {
        s32 part_dl = *P<s32>(pool_at);
        native::chs_free_model_parts((s32)part_at, part_dl, 1);
        *P<s32>(pool_at) = 0;
    }
    native::glc_free_part_meshes((s32)awa_addr::backdrop_object_c_bone, (s32)awa_addr::menu_backdrop_object_c_part);
}

// func_80147040 (shift_records_down)
// Shifts an array of 20-byte records down by one, copying count - 1 records from source to
// destination.
void awa_shift_records_down(P<void> destination, P<void> source, s32 count) {
    s32 n = count - 1;
    if (n <= 0) {
        return;
    }
    u32 dst = (u32)destination;
    u32 src = (u32)source;
    for (s32 i = 0; i < n; ) {
        nm::view::Quad4iView(dst).w0() = nm::view::Quad4iView(src).w0();
        nm::view::Quad4iView(dst).w1() = nm::view::Quad4iView(src).w1();
        nm::view::Quad4iView(dst).w2() = nm::view::Quad4iView(src).w2();
        nm::view::Quad4iView(dst).w3() = nm::view::Quad4iView(src).w3();
        nm::view::Quad4iView(dst).w4() = nm::view::Quad4iView(src).w4();
        i++;
        src += 0x14;
        dst += 0x14;
    }
}

// func_80008110 (find_text_record)
// Finds the text record for a text/style pair, or failing that the first free record of the 40; 0 if
// all are in use.
P<void> awa_find_text_record(s32 text, s32 style) {
    u32 base = (u32)*P<s32>(awa_addr::text_records);
    u32 rec = base;
    for (s32 i = 0; i < 0x28; i++, rec += 0x58) {
        if (nm::view::OSScTaskView(rec).msg_q() == text && nm::view::OSScTaskView(rec).msg() == style) {
            return P<void>(rec);
        }
    }
    rec = base;
    for (s32 j = 0; j < 0x28; j++, rec += 0x58) {
        if (nm::view::OSScTaskView(rec).msg_q() == 0) {
            return P<void>(rec);
        }
    }
    return P<void>(0);
}

// Helper for func_800084E0 (font_glyph) taking the character byte directly.
s32 awa_font_glyph_char(u8 ch, s32 style) {
    s32 idx = native::gta_character_index((s32)ch);
    if (style & 0x8000) {
        return (idx >= 0) ? (s32)(awa_addr::proportional_font_glyphs + (u32)(idx * 0x45))
                          : (s32)awa_addr::proportional_font_blank_glyph;
    }
    if (idx < 0) {
        return (s32)awa_addr::fixed_font_blank_glyph;
    }
    u32 table = (style & 0x2000) ? awa_addr::fixed_font_glyphs_alt : awa_addr::fixed_font_glyphs;
    return (s32)(table + (u32)(idx * 0x1E));
}

// func_800084E0 (font_glyph)
// Returns the glyph record for a character in the proportional or fixed font (alternate fixed table
// when style bit 0x2000 is set); a blank glyph for unknown characters.
s32 awa_font_glyph(P<u8> c, s32 style) {
    return awa_font_glyph_char(*c, style);
}

// func_8000A1BC (free_text_texture)
// Frees a text texture record: releases its text record when that lies in the record table, frees the
// texture and clears both pointers.
void awa_free_text_texture(P<void> record) {
    u32 rec = (u32)record;
    u32 str = static_cast<u32>(P<void>(nm::view::TextTextureRecordView(rec).text()).a);
    if (str == 0) {
        return;
    }
    u32 tr_base = *P<u32>(awa_addr::text_records);
    u32 tr_end = tr_base + 0xDC0U;
    if (str >= tr_base) {
        s32 in_range = (str < tr_end) ? 1 : 0;
        if (in_range != 0) {
            native::ui_release_text_record((s32)str);
        }
    } else {
    }
    s32 pic = static_cast<s32>(P<void>(nm::view::TextTextureRecordView(rec).texture()).a);
    native::mem_heap_free(pic);
    nm::view::TextTextureRecordView(rec).texture() = P<void>(0);
    nm::view::TextTextureRecordView(rec).text() = P<void>(0U);
}

// func_8000A3B8 (load_shared_palette)
// Appends the fixed 7-command display list block that loads the shared menu palette.
void awa_load_shared_palette_dl(u32& dl) {
    const u32 g = dl;
    nm::view::GfxView(g)[0].w0() = (s32)0xDE000000U;
    nm::view::GfxView(g)[0].w1() = 0x00045830;
    nm::view::GfxView(g)[1].w0() = (s32)0xFD100000U;
    nm::view::GfxView(g)[1].w1() = 0x00045860;
    nm::view::GfxView(g)[2].w0() = (s32)0xE8000000U;
    nm::view::GfxView(g)[2].w1() = 0;
    nm::view::GfxView(g)[3].w0() = (s32)0xF5000100U;
    nm::view::GfxView(g)[3].w1() = 0x07000000;
    nm::view::GfxView(g)[4].w0() = (s32)0xE6000000U;
    nm::view::GfxView(g)[4].w1() = 0;
    nm::view::GfxView(g)[5].w0() = (s32)0xF0000000U;
    nm::view::GfxView(g)[5].w1() = 0x0703C000;
    nm::view::GfxView(g)[6].w0() = (s32)0xE7000000U;
    nm::view::GfxView(g)[6].w1() = 0;
    dl = g + 0x38u;
}

void awa_load_shared_palette(P<P<s32>> display_list) {
    u32 g = (u32)*display_list;
    awa_load_shared_palette_dl(g);
    *display_list = P<s32>(g);
}

static s32 g_crowd_2d_salute_ticks = 0;

void crowd_2d_salute_pop(s32 ticks) {
    if (ticks > g_crowd_2d_salute_ticks) g_crowd_2d_salute_ticks = ticks;
}

// func_8001D21C (animate_arena_screens)
// Flips the arena's four video screens between their two pictures at different frame rates, then
// updates the screen models' matrices. During a synchronized corner salute pop, raises hands on
// all 4 near 2D crowd rows (frame 1) and flips excitedly before settling back to normal rhythm.
void awa_animate_arena_screens(void) {
    if (g_crowd_2d_salute_ticks > 0) {
        g_crowd_2d_salute_ticks--;
        const u32 fc = *P<u32>(awa_addr::arena_frame_count);
        // Hold raised-hands frame (index 1) for the peak pulse, then quick excited bounce back to normal.
        const u32 idx = (g_crowd_2d_salute_ticks > 16 || ((fc >> 2) & 1U) == 0U) ? 1U : 0U;
        native::util_set_word_10((s32)awa_addr::arena_screen_bone_4, *P<s32>(awa_addr::arena_screen_pairs_1 + idx * 4U));
        native::util_set_word_10((s32)awa_addr::arena_screen_bone_5, *P<s32>(awa_addr::arena_screen_pairs_2 + idx * 4U));
        native::util_set_word_10((s32)awa_addr::arena_screen_bone_6, *P<s32>(awa_addr::arena_screen_pairs_3 + idx * 4U));
        native::util_set_word_10((s32)awa_addr::arena_screen_bone_7, *P<s32>(awa_addr::arena_screen_pairs_4 + idx * 4U));
        native::gameplay_scene_world_matrices((s32)awa_addr::arena_screen_root_bone);
        return;
    }
    u32 fc = *P<u32>(awa_addr::arena_frame_count);
    u32 q15 = fc / 15U;
    if (fc == q15 * 15U) {
        s32 val = *P<s32>(awa_addr::arena_screen_pairs_1 + ((q15 & 1U) * 4U));
        native::util_set_word_10((s32)awa_addr::arena_screen_bone_4, val);
    }
    fc = *P<u32>(awa_addr::arena_frame_count);
    u32 q12 = fc / 12U;
    if (fc == q12 * 12U) {
        s32 val = *P<s32>(awa_addr::arena_screen_pairs_2 + ((q12 & 1U) * 4U));
        native::util_set_word_10((s32)awa_addr::arena_screen_bone_5, val);
        fc = *P<u32>(awa_addr::arena_frame_count);
    }
    u32 q10 = fc / 10U;
    if (fc == q10 * 10U) {
        s32 val = *P<s32>(awa_addr::arena_screen_pairs_3 + ((q10 & 1U) * 4U));
        native::util_set_word_10((s32)awa_addr::arena_screen_bone_6, val);
    }
    fc = *P<u32>(awa_addr::arena_frame_count);
    if ((fc & 7U) == 0) {
        s32 val = *P<s32>(awa_addr::arena_screen_pairs_4 + ((fc >> 1) & 4U));
        native::util_set_word_10((s32)awa_addr::arena_screen_bone_7, val);
    }
    native::gameplay_scene_world_matrices((s32)awa_addr::arena_screen_root_bone);
}

// func_80026798 (read_bits)
// Host-cursor variant: reads `count` bits (LSB first) from a bit cursor and advances it.
u32 awa_read_bits_native(nm::BitCursor& cursor, s32 count) {
    if (count == 0) {
        return 0U;
    }
    u32 data = cursor.data;
    s32 bit = (s32)cursor.bit;
    u16 byte = cursor.byte;

    u32 byte_count = (u32)(bit + count + 7) >> 3;
    u32 value = 0;
    u32 p = data + (u32)byte;
    for (u32 i = 0; i < byte_count; i++, p += 1) {
        value |= (u32)*P<u8>(p) << ((i * 8U) & 31U);
    }
    value = (value >> (bit & 31)) & ~((u32)-1 << (count & 31));
    cursor.bit = (u8)((bit + count) & 7);
    cursor.byte = (u16)(byte + ((u32)(bit + count) >> 3));
    return value;
}

// func_80026798 (read_bits)
// Reads `count` bits (LSB first) from a bit cursor and advances it.
u32 awa_read_bits(P<void> cursor, s32 count) {
    if (count == 0) {
        return 0U;
    }
    u32 c = (u32)cursor;
    u32 data = (u32)nm::view::BitCursorView(c).data();
    s32 bit = (s32)nm::view::BitCursorView(c).bit();
    u16 byte = nm::view::BitCursorView(c).byte();

    u32 byte_count = (u32)(bit + count + 7) >> 3;
    u32 value = 0;
    u32 p = data + (u32)byte;
    for (u32 i = 0; i < byte_count; i++, p += 1) {
        value |= (u32)*P<u8>(p) << ((i * 8U) & 31U);
    }
    value = (value >> (bit & 31)) & ~((u32)-1 << (count & 31));
    nm::view::BitCursorView(c).bit() = (u8)((bit + count) & 7);
    nm::view::BitCursorView(c).byte() = (u16)(byte + ((u32)(bit + count) >> 3));
    return value;
}

// func_80027EB8 (run_sound_command)
// Runs one sound command: opcode 0 or 1 changes a sound's flags, opcode 2 selects a reverb preset.
void awa_run_sound_command(P<void> command) {
    u32 cmd = (u32)command;
    u8 op = nm::view::SoundCmdView(cmd).opcode();
    if (op == 1) {
        s32 handle = nm::view::SoundCmdView(cmd).arg();
        native::aud_change_sound_flags(handle, -2, 0);
    } else if (op == 0) {
        s32 handle = nm::view::SoundCmdView(cmd).arg();
        native::aud_change_sound_flags(handle, -2, 1);
    } else if (op == 2) {
        native::aud_select_reverb_preset(nm::view::SoundCmdView(cmd).arg());
    }
}

// func_800297AC (restart_sound_on_channel)
// Resets a sound channel and starts a sound from a bank on it with the given volume, pan and priority;
// returns the new handle.
s32 awa_restart_sound_on_channel(s32 channel, P<void> bank, s32 sound, s32 volume, s32 pan, s32 priority) {
    native::agm_reset_sound_channel(channel);
    u32 ch = (u32)channel;
    u32 bk = (u32)bank;
    s32 handle = *P<s32>(awa_addr::sound_handle_counter);

    nm::view::SoundChannelView(ch).sound() = (s16)sound;
    nm::view::SoundChannelView(ch).bank() = static_cast<s32>(bank.a);
    nm::view::SoundChannelView(ch).volume() = (s16)volume;
    nm::view::SoundChannelView(ch).pan_scale() = (s16)pan;
    nm::view::SoundChannelView(ch).handle() = handle;
    nm::view::SoundChannelView(ch).priority() = priority;

    s32 wave_data = nm::view::SoundBankView(bk).sound_array();
    *P<s32>(awa_addr::sound_handle_counter) = handle + 1;
    if (wave_data != 0) {
        nm::view::SoundChannelView(ch).wave_data() = wave_data;
    }
    s32 script = *P<s32>(bk + (u32)(sound * 8) + 0x18);
    nm::view::SoundChannelView(ch).script_start() = script;
    nm::view::SoundChannelView(ch).script() = script;
    return nm::view::SoundChannelView(ch).handle();
}

// func_800DDB74 (format_eighths_number)
// Formats a value given in eighths as a decimal number with one fractional part, optionally padded
// with a leading space.
void awa_format_eighths_number(P<s8> destination, s32 value, s32 pad) {
    u32 cur = (u32)destination;
    s32 rounded = (value < 0) ? (value + 7) : value;
    if (pad != 0 && ((rounded >> 3) / 10) == 0) {
        *P<s8>(cur) = ' ';
        cur += 1;
    }
    s32 after_int = static_cast<s32>(native::glc_format_number((s32)cur, rounded >> 3, 0));
    u32 cur2 = (u32)native::ui_copy_text_string(after_int, 0xF1A7);
    s32 eighths = value - ((rounded >> 3) * 8);
    if (((eighths * 10) / 10) == 0) {
        *P<s8>(cur2) = '0';
        cur2 += 1;
    }
    s32 after_frac = static_cast<s32>(native::glc_format_number((s32)cur2, eighths * 10, 0).a);
    native::ui_copy_text_string(after_frac, 0xF1A8);
}

// func_800DE14C (draw_screen_fade)
// Draws the full-screen fade: negative levels fade through black, positive through white, with the
// level as alpha.
void awa_draw_screen_fade(P<s32> display_list, s32 level) {
    u32 dl = static_cast<u32>(*display_list);

    s32 shade;
    s32 alpha;
    if (level < -0xFF) {
        shade = -level - 0x100;
        alpha = 0xFF;
    } else if (level >= 0) {
        shade = 0xFF;
        alpha = level;
    } else {
        shade = 0;
        alpha = -level;
    }
    native::ui_fill_screen_with_colour_dl(dl, shade, shade, shade, static_cast<u8>(alpha));
    *display_list = static_cast<s32>(dl);
}

// func_800EBB28 (set_slide_vector)
// Sets a wrestler's per-frame slide vector to the difference of two points divided by the number of
// steps.
void awa_set_slide_vector_vec(P<void> wrestler, const nm::Vec3f& from, const nm::Vec3f& to, s32 steps) {
    const nm::Vec3f diff = native::math_vec3_sub_native(from, to);
    f32 dx = diff.x;
    f32 dy = diff.y;
    f32 dz = diff.z;
    if (steps != 0) {
        f32 inv = (f32)steps;
        dx /= inv;
        dy /= inv;
        dz /= inv;
    }
    u32 w = (u32)wrestler;
    nm::view::WrestlerView(w).slide_x() = dx;
    nm::view::WrestlerView(w).dive_height_step() = dy;
    nm::view::WrestlerView(w).slide_z() = dz;
}

void awa_set_slide_vector(P<void> wrestler, s32 from, s32 to, s32 steps) {
    awa_set_slide_vector_vec(
        wrestler,
        native::math_read_vec3(static_cast<u32>(from)),
        native::math_read_vec3(static_cast<u32>(to)),
        steps);
}

// func_80109324 (position_select_halves)
// Positions the two halves of the Superstar Select screen, offsetting them horizontally while a page
// slide is in progress.
void awa_position_select_halves(s32 sliding) {
    s32 x27_bits = 0;
    if (sliding != 0) {
        f32 x26 = (f32)((f64)static_cast<s16>(nm::select_screen_26_x()) - (f64)*P<s16>(awa_addr::select_slide_offset));
        native::math_gu_position_f((s32)awa_addr::select_screen_26_matrix, 0.0f, 0.0f, 180.0f, 1.0f, x26, 214.0f, -900.0f);
        f32 x27 = (f32)((f64)static_cast<s16>(nm::select_screen_27_x()) - (f64)*P<s16>(awa_addr::select_slide_offset));
        x27_bits = __builtin_bit_cast(s32, x27);
    } else {
        native::math_gu_position_f((s32)awa_addr::select_screen_26_matrix, 0.0f, 0.0f, 180.0f, 1.0f, 0.0f, 214.0f, -900.0f);
    }
    native::math_gu_position_f((s32)awa_addr::select_screen_27_matrix, 0.0f, 0.0f, 180.0f, 1.0f, nm_arg<f32>(x27_bits), 214.0f, -900.0f);
}

// func_801097E8 (step_scroll_into_range)
// Eases a scroll position back inside [lo, hi] with an accelerating speed, clamping and stopping when
// it arrives.
void awa_step_scroll_into_range(s32 lo, s32 hi, P<s16> pos, P<u16> speed) {
    s32 cur = (s32)*pos;
    if (cur >= lo) {
        if (cur > hi) {
            u32 sp = (u32)*speed - 8U;
            *speed = (u16)sp;
            s16 next = (s16)((u32)(u16)*pos + sp);
            *pos = next;
            if ((s32)next <= hi) {
                *pos = (s16)hi;
                *speed = 0;
            }
        } else {
            *speed = 0;
        }
    } else {
        u32 sp = (u32)*speed + 8U;
        *speed = (u16)sp;
        s16 next = (s16)((u32)(u16)*pos + sp);
        *pos = next;
        if ((s32)next >= lo) {
            *pos = (s16)lo;
            *speed = 0;
        }
    }
}

// func_80120D18 (draw_row_kind_83)
// Draws menu row kind 0x83: sets the combine mode, loads the row's rectangle and the shared palette.
void awa_draw_row_kind_83(P<P<void>> display_list, P<void> row) {
    (void)row;
    u32 gfx = (u32)*display_list;

    nm::view::GfxView(gfx).w0() = (s32)0xFC5196A3U;
    nm::view::GfxView(gfx).w1() = 0x112CFE7F;
    gfx += 0x8u;

    native::awa_load_shared_palette_dl(gfx);
    *display_list = P<void>(gfx);
}

// func_80125270 (costume_copy_page_leave)
// Leaving the costume copy page: closes its header, the six costume widgets and the remaining widgets.
s32 awa_costume_copy_page_leave(void) {
    native::gwm_menu_widget_command(1, 4, 0xF, 5, 0, 3);
    for (s32 i = 0; i < 6; ) {
        native::gwm_menu_widget_command(1, i + 0x10, 0x12, 5, 0, 0);
        i++;
    }
    native::gwm_menu_widget_command(1, 0x16, 0x12, 5, 0, 0);
    return nm_arg<s32>(native::gwm_menu_widget_command(1, 0, 0xF, 5, 0, 3));
}

// func_8012872C (draw_letter_number_label)
// Draws a "letter + number" label for a list entry inside the row's rectangle, shifted vertically by
// `value`.
void awa_draw_letter_number_label(P<s32> display_list, P<void> row, P<void> entry, s32 value) {
    u32 style = (u32)nm::view::MenuRowView((u32)row).style();
    u32 pts = (u32)*P<P<void>>(style + 0x4);
    u32 dl = static_cast<u32>(*display_list);
    s32 y0 = (s32)nm::view::RowStylePointView(pts)[0].y() + value;
    s32 y1 = (s32)nm::view::RowStylePointView(pts)[1].y() + value;

    s32 text_id = (s32)*P<u16>((u32)entry + 2);
    s32 txt = native::eng_letter_number_text(text_id);
    s32 pic = native::tfs_menu_text_picture(txt, 0x30);
    if (pic != 0) {
        u32 style2 = (u32)nm::view::MenuRowView((u32)row).style();
        u32 pts2 = (u32)*P<P<void>>(style2 + 0x4);
        s32 x0 = (s32)nm::view::RowStylePointView(pts2)[5].x();
        s32 x1 = (s32)nm::view::RowStylePointView(pts2)[4].x();
        s32 flags = native::qcs_narrow_span_to_width_native(P<void>(pic), x0, x1, 0x20);
        native::rom_draw_menu_picture_in_span_dl(dl, P<void>(pic), x0, x1, y0, y1, 0, flags);
    }
    *display_list = static_cast<s32>(dl);
}

// func_8012F47C (set_seeding_page_labels)
// Sets the two optional row labels of the seeding page from a label set (hiding rows with no label);
// bit 0x80 also clears a flag on row 16.
void awa_set_seeding_page_labels(s32 set) {
    u32 rows = static_cast<u32>(nm::seeding_page_rows());
    u32 row16_flags = rows + 16 * 0x88 + 0x4A;
    if (set & 0x80) {
        *P<u16>(row16_flags) = (u16)(*P<u16>(row16_flags) & 0xFFF7U);
    } else {
        *P<u16>(row16_flags) = (u16)(*P<u16>(row16_flags) | 8U);
    }

    u32 lbl_at = awa_addr::seeding_page_label_sets + (u32)((set & 0x7F) * 4);
    u32 rec_at = rows + 0x880 + 0xE8; // row 17 label (+0x60), flags at -0x16 (+0x4A)
    for (s32 i = 0; i < 2; i++, rec_at += 0x88, lbl_at += 2) {
        u16 lbl = *P<u16>(lbl_at);
        if (lbl != 0) {
            *P<u16>(rec_at - 0x16) = (u16)(*P<u16>(rec_at - 0x16) & 0xFFF0U);
            *P<u16>(rec_at) = lbl;
        } else {
            *P<u16>(rec_at) = 0xFFFFU;
            *P<u16>(rec_at - 0x16) = (u16)(*P<u16>(rec_at - 0x16) | 1U);
        }
    }
}

// func_801301F4 (facing_after_turning_file)
// If the wrestler is playing one of the turning animations, returns 1 and gives the facing he will
// have afterwards; otherwise 0 and his current facing.
s32 awa_facing_after_turning_file(P<void> wrestler, P<s32> out_facing) {
    u32 w = (u32)wrestler;
    s16 anim_file = nm::view::WrestlerView(w).anim_file();
    u32 entry_at = awa_addr::turning_animation_files;
    for (;;) {
        s16 entry = *P<s16>(entry_at);
        if (entry == 0) {
            if (out_facing != P<s32>(0)) {
                *out_facing = nm::view::WrestlerView(w).facing();
            }
            return 0;
        }
        if (anim_file == entry) {
            break;
        }
        entry_at += 2;
    }
    if (out_facing != P<s32>(0)) {
        *out_facing = native::math_add_angles(nm::view::WrestlerView(w).facing(), nm::view::WrestlerView(w).anim_record_w());
    }
    return 1;
}

// func_80130F08 (mall_money_tick)
// Mall money display: animates the spinning coin and counts the shown money down toward the real
// amount with a tick sound.
void awa_mall_money_tick(P<void> editor) {
    if (*P<u8>(awa_addr::mall_coin_still) == 0) {
        s32 f2 = (s32)(*P<u8>(awa_addr::mall_coin_frame) & 0xFEU);
        native::gla_make_picture_widget(1, 6, 0x100, 0x30, 0x18, 0x18, (s32)(s16)(f2 + 0x49D0), (s32)(s16)(f2 + 0x49CF), -1, -1, 0);
        native::gwm_menu_widget_command(1, 6, 0, 0x8005, -0x3E8, 0);
        u8 nf = (u8)(*P<u8>(awa_addr::mall_coin_frame) + 1);
        *P<u8>(awa_addr::mall_coin_frame) = (nf >= 0x10U) ? 0U : nf;
    }

    s32 diff = *P<s32>((u32)editor + 0x4D4) - *P<s32>(awa_addr::mall_shown_money);
    if (diff < 0) {
        native::menu_play_sound_panned(0x404, 0x80);
        s32 step = native::core_money_count_step(diff);
        s32 shown = *P<s32>(awa_addr::mall_shown_money) - step;
        *P<s32>(awa_addr::mall_shown_money) = shown;
        u8 out_buf[32]{};
        native::rom_format_money_host(shown, out_buf);
        native::gla_make_text_and_picture_widget_host(1, 5, 0x109, 0x50, 0xC, 0xA, out_buf, 5, -0x14, 0, 0x64, 0xE, 0x4A10, 0x4A0F, -1, -1);
        native::gwm_menu_widget_command(1, 5, 0, 0x8005, 0x3E8, 0);
    }
}

// func_80133C44 (rules_page_has_back_row)
// Whether the rules page should offer a Back row: not in menu contexts 7/8, not for match type bit
// 0x100000, not when coming from screens 0x11/0x12, and in context 2 only when the card mode is not 2.
s32 awa_rules_page_has_back_row(void) {
    s32 mc = native::ovl_menu_context();
    if ((u32)(mc - 7) < 2U) {
        return 0;
    }
    if (nm::match_type() & 0x100000) {
        return 0;
    }
    if (native::mn_previous_screen(0) == 0x12) {
        return 0;
    }
    if (native::mn_previous_screen(0) == 0x11) {
        return 0;
    }
    if (mc == 2) {
        return (static_cast<u16>(nm::card_mode()) != 2U) ? 1 : 0;
    }
    return 1;
}

// func_8013E47C (keyboard_char_at_cursor)
// Returns the address of the character under the name-entry keyboard cursor in the current character
// grid (0 if the grid is unavailable).
s32 awa_keyboard_char_at_cursor(void) {
    u32 rows = static_cast<u32>(nm::keyboard_page_rows());
    u32 row8 = rows + 8 * 0x88;
    u16 label = nm::view::MenuRowView(row8).label();
    u16 kind_data = nm::view::MenuRowView(row8).kind_data();
    s32 grid = native::hfs_build_text_grid_for_label((s32)label, (s32)kind_data);
    if (grid == 0) {
        return 0;
    }
    s32 col = *P<s32>(awa_addr::page_word_a);
    s32 idx = col + (*P<s32>(awa_addr::page_word_b) << 6);
    if (nm::view::MenuRowView(row8).label() & 0x80U) {
        idx += 6;
    } else {
        if (col >= 5) {
            idx += 2;
        }
        if (col >= 10) {
            idx += 2;
        }
    }
    return grid + idx;
}

// func_8013EB98 (keyboard_backspace)
// Name-entry backspace: with an empty buffer moves the cursor to the end key; otherwise deletes the
// character before the cursor, or closes up the text at the cursor.
void awa_keyboard_backspace(void) {
    if (*P<u8>(awa_addr::keyboard_buffer) == 0) {
        *P<s32>(awa_addr::page_word_a) = 0xF;
        *P<s32>(awa_addr::page_word_b) = 5;
        return;
    }
    native::sh_release_field_text((s32)awa_addr::keyboard_buffer);
    s32 pos = *P<s32>(awa_addr::keyboard_mode);
    if (*P<u8>(awa_addr::keyboard_buffer + (u32)pos) == 0) {
        pos -= 1;
        *P<s32>(awa_addr::keyboard_mode) = pos;
        *P<u8>(awa_addr::keyboard_buffer + (u32)pos) = 0;
        return;
    }
    u32 ch = awa_addr::keyboard_buffer + (u32)pos;
    if (*P<u8>(ch) != 0) {
        do {
            *P<u8>(ch) = nm::view::CharPairView(ch).c1();
            ch += 1;
        } while (*P<u8>(ch) != 0);
    }
}

// func_80001918 (set_colour_tint)
// Sets one colour tint (kind 0/1, slot 0..3) for the current frame from an RGBA colour, splitting each
// channel into amount and sign.
void awa_set_colour_tint(s32 kind, s32 slot, P<void> colour) {
    u32 s = (u32)(slot & 0xFF);
    u32 k = (u32)(kind & 0xFF);
    if (s >= 4U || k >= 2U) {
        return;
    }
    u32 tint_a = awa_addr::colour_tint_amounts + (s * 4U);
    u32 tint_b = awa_addr::colour_tint_signs + (s * 4U);
    u32 col = (u32)colour;
    // Keep both double-buffered tint halves synchronized so colour_tint_frame toggles never expose stale tints.
    for (s32 fi = 0; fi < 2; fi++) {
        s32 frame_off = fi * 0x10;
        for (u32 c = 0; c < 4U; c++) {
            native::ui_split_tint_value(P<s8>(frame_off + (s32)(tint_a + c)), P<s8>(frame_off + (s32)(tint_b + c)), (s32)*P<u8>(col + c));
        }
    }
}

// Native helper for func_80008694 (hash_text_request) returning hash and length by reference.
void awa_hash_text_request_native(s32 text, u16 flags, s32& out_hash, u16& out_len) {
    u32 c = (u32)text;
    out_hash = 0;
    out_len = 0U;
    if (c & 0x40000000U) {
        return;
    }
    u8 ch = *P<u8>(c);
    if (ch == 0) {
        return;
    }
    for (;;) {
        if ((flags & 1U) && ch == '\n') {
            break;
        }
        u32 cur_byte = (u32)*P<u8>(c);
        u16 len = out_len;
        c += 1;
        s32 hash = out_hash;
        u32 sh = ((cur_byte + (u32)len) & 0xFU) & 31U;
        out_hash = hash + (s32)(cur_byte << sh);
        out_len = (u16)(len + 1U);
        ch = *P<u8>(c);
        if (ch == 0) {
            break;
        }
    }
}

// func_80008694 (hash_text_request)
// Computes the hash and length of a text request's string (stopping at a newline when flag bit 0 is
// set); literal-pointer requests are left at zero.
void awa_hash_text_request(P<void> request) {
    u32 req = (u32)request;
    s32 text = (s32)(u32)nm::view::TextRequestView(req).text();
    u16 flags = nm::view::TextRequestView(req).flags();
    s32 hash = 0;
    u16 len = 0U;
    awa_hash_text_request_native(text, flags, hash, len);
    nm::view::TextRequestView(req).hash() = hash;
    nm::view::TextRequestView(req).length() = len;
}

// func_8001AF80 (lift_crowd_rows)
// Raises or lowers the vertices of a crowd row by `lift`, snapping each to its tier's base height, and
// sets their alpha.
void awa_lift_crowd_rows(P<void> part, s32 alpha, s32 lift) {
    u32 p = (u32)part;
    s8 point_count = nm::view::CrowdRowRecView(p).b2();
    if (point_count <= 0) {
        return;
    }
    u32 v = (u32)nm::view::CrowdRowRecView(p).w14();
    s32 i = 0;
    do {
        s16 y = nm::view::VertexView(v).y();
        if (y >= 0x213) {
            nm::view::VertexView(v).y() = (s16)(lift + 0x21C);
        } else if (y >= 0x1A5) {
            nm::view::VertexView(v).y() = (s16)(lift + 0x1AE);
        } else if (y >= 0x137) {
            nm::view::VertexView(v).y() = (s16)(lift + 0x140);
        } else if (y < 0xBF) {
            nm::view::VertexView(v).y() = (s16)(lift + 0x5A);
        } else {
            nm::view::VertexView(v).y() = (s16)(lift + 0xC8);
        }
        nm::view::VertexView(v).a_() = (s8)alpha;
        i++;
        v += 0x10;
    } while ((s32)(s8)i < (s32)nm::view::CrowdRowRecView(p).b2());
}

// func_800256D8 (step_ladder_legs)
// Animates the ladder's legs opening or folding toward the target angle and rebuilds the two leg
// matrices; stops when the rate counter runs out.
void awa_step_ladder_legs(void) {
    f32 rate = (f32)*P<u8>(awa_addr::ladder_legs_rate);
    f32 angle = *P<f32>(awa_addr::ladder_legs_angle);
    if (*P<u16>(awa_addr::ladder_legs_fold) != 0) {
        angle = angle - (angle / rate);
    } else {
        angle = angle + ((9.5f - angle) / rate);
    }
    *P<f32>(awa_addr::ladder_legs_angle) = angle;

    f32 rot[4][4];
    f32 trans[4][4];
    f32 out[4][4];
    native::agm_make_rotation_xyz((s32)awa_addr::ladder_piece_a_matrix, *P<f32>(awa_addr::ladder_legs_angle), 0.0f, 0.0f);
    native::math_mtx_read_f(awa_addr::ladder_piece_a_matrix, rot);
    native::math_mtx_translate((s32)awa_addr::ladder_piece_a_matrix, 0, 0, 0x42FC0000);
    native::math_mtx_read_f(awa_addr::ladder_piece_a_matrix, trans);
    native::math_mtx_cat_f_native(rot, trans, out);
    native::math_mtx_write_f(awa_addr::ladder_piece_a_matrix, out);

    f32 neg_angle = -*P<f32>(awa_addr::ladder_legs_angle);
    native::agm_make_rotation_xyz((s32)awa_addr::ladder_leg_matrix_b, neg_angle, 0.0f, 180.0f);
    native::math_mtx_read_f(awa_addr::ladder_leg_matrix_b, rot);
    native::math_mtx_translate((s32)awa_addr::ladder_leg_matrix_b, 0, 0, 0x42FC0000);
    native::math_mtx_read_f(awa_addr::ladder_leg_matrix_b, trans);
    native::math_mtx_cat_f_native(rot, trans, out);
    native::math_mtx_write_f(awa_addr::ladder_leg_matrix_b, out);

    u8 next_rate = (u8)(*P<u8>(awa_addr::ladder_legs_rate) - 1);
    *P<u8>(awa_addr::ladder_legs_rate) = next_rate;
    if (next_rate == 0) {
        *P<s8>(awa_addr::ladder_legs_swinging) = 0;
    }
}

// func_80030E2C (al_envmixer_new)
// Initialises an audio envelope mixer filter: installs its handlers, allocates its state block and
// resets its volume and ramp fields.
void awa_al_envmixer_new(s32 mixer, s32 heap) {
    native::misc_al_filter_new(mixer, (s32)nm::addr::fn_al_envmixer_pull, (s32)nm::addr::fn_al_envmixer_param, 4);
    s32 state_blk = native::mem_al_heap_alloc(heap, 1, 0x50);

    u32 m = (u32)mixer;
    nm::view::ALEnvMixerView(m).state() = P<void>(state_blk);    nm::view::ALEnvMixerView(m).first() = 1;
    nm::view::ALEnvMixerView(m).motion() = 0;
    nm::view::ALEnvMixerView(m).volume() = 1;
    nm::view::ALEnvMixerView(m).ltgt() = 1;
    nm::view::ALEnvMixerView(m).rtgt() = 1;
    nm::view::ALEnvMixerView(m).cvol_l() = 1;
    nm::view::ALEnvMixerView(m).cvol_r() = 1;
    nm::view::ALEnvMixerView(m).dry_amount() = 0;
    nm::view::ALEnvMixerView(m).wet_amount() = 0;
    nm::view::ALEnvMixerView(m).lratm() = 1;
    nm::view::ALEnvMixerView(m).lratl() = 0;
    nm::view::ALEnvMixerView(m).delta() = 0;
    nm::view::ALEnvMixerView(m).segment_end() = 0;
    nm::view::ALEnvMixerView(m).pan() = 0;
    nm::view::ALEnvMixerView(m).ctrl_list() = P<void>(0);    nm::view::ALEnvMixerView(m).ctrl_tail() = P<void>(0);    nm::view::ALEnvMixerView(m).sources() = P<void>(0);}

// func_800DAE9C (free_pause_menu)
// Frees the pause menu's three display lists and all of its pictures.
void awa_free_pause_menu(void) {
    *P<s32>(awa_addr::pause_menu_display_list) = 0;
    for (u32 i = 0; i < 3U; i++) {
        u32 slot = awa_addr::pause_display_lists + i * 4U;
        native::mem_heap_free(P<void>(*P<s32>(slot)));
        *P<s32>(slot) = 0;
    }
    for (u32 j = 0; j < 0x29U; j++) {
        u32 slot = awa_addr::pause_menu_pictures + j * 4U;
        native::mem_heap_free(P<void>(*P<s32>(slot)));
        *P<s32>(slot) = 0;
    }
}

// func_800DC52C (palette_main_channel)
// Scans a part's 16-colour palette and returns which of the three colour channels holds the largest
// value.
s32 awa_palette_main_channel(P<void> part) {
    s32 largest = 0;
    u32 largest_ch = 0;
    u32 pal = (u32)*P<P<u16>>((u32)part + 0x24);
    for (u32 i = 0; i < 0x10U; i++, pal += 2) {
        s32 entry = (s32)*P<u16>(pal);
        if (entry == 0xFFFF) {
            continue;
        }
        for (u32 j = 0; j < 3U; j++) {
            s8 sh = *P<s8>(awa_addr::palette_channel_shifts + j);
            s32 val = (entry >> (sh & 31)) & 0x1F;
            if (val > largest) {
                largest = val;
                largest_ch = j;
            }
        }
    }
    return (s32)(largest_ch & 0xFFU);
}

// func_800DF344 (cached_text_picture)
// Builds a text texture and returns its sprite cache entry, creating the entry if needed; frees the
// texture and returns 0 when the cache is full.
s32 awa_cached_text_picture(s32 text, s32 style) {
    s32 tex = native::gam_build_text_texture(text, style & 0xFFFF);
    if (tex == 0) {
        return 0;
    }
    s32 entry = native::ui_find_sprite_cache_entry(tex);
    if (entry != 0) {
        return entry;
    }
    entry = native::ui_find_sprite_cache_entry(-1);
    if (entry != 0) {
        const nm::view::SpriteCacheEntryView sc(static_cast<u32>(entry));
        sc.file() = tex;
        sc.picture() = P<void>(tex);
        sc.keep() = 2;
        sc.flags() = sc.flags() | 2;
        return entry;
    }
    native::awa_free_text_texture(tex);
    return 0;
}

// func_800E0F14 (hide_count_out_number)
// Hides the count-out number on the HUD (both digit popups) when the count is below its limit, and
// resets the count.
void awa_hide_count_out_number(void) {
    s32 limit = (nm::count_out_kind() == 2) ? 0x14 : 0xA;
    if ((s32)*P<s16>(awa_addr::count_out_number) < limit) {
        u32 off = 0;
        for (u32 i = 0; i < 2U; i++, off += 0xDC) {
            *P<s16>(awa_addr::count_out_digit_styles + i * 2U) = -1;
            P<s32> p3 = *P<P<s32>>(awa_addr::hud_popup_3 + off);
            s32 v = *p3;
            if (!(v & 0x80)) {
                *p3 = v | 0x80;
                P<s32> p4 = *P<P<s32>>(awa_addr::hud_popup_4 + off);
                *p4 |= 0x80;
            }
        }
    }
    *P<s16>(awa_addr::count_out_number) = 0;
}

// func_800E8B14 (load_settings_after_message)
// After the message has been shown and the page wait is over, loads all settings from the save; on a
// problem routes to the save-problem sequence. Returns 1 on a problem, -1 when loaded, 0 while
// waiting.
s32 awa_load_settings_after_message(void) {
    *P<s32>(awa_addr::message_shown) = 1;
    if (native::hooks_page_wait(2) == 0) {
        return 0;
    }
    s32 res = native::misc_load_all_settings_from_save();
    *P<s32>(awa_addr::save_request) = res;
    if (res != 0) {
        s32 bit9 = *P<s32>(awa_addr::save_problem_bit9_kept);
        nm::front_end_sequence() = 0x47;
        *P<s32>(awa_addr::save_request) = res | ((bit9 == 0) ? 0x100 : 0x200);
        return 1;
    }
    return -1;
}

// func_800EE55C (swap_match_slots)
// Swaps two match slots: wrestler, costume, controller and the 8-byte extra record.
void awa_swap_match_slots(s32 a, s32 b) {
    u32 ao = (u32)(a * 4);
    u32 bo = (u32)(b * 4);

    s32 s = *P<s32>(awa_addr::match_slot_superstars + ao);
    *P<s32>(awa_addr::match_slot_superstars + ao) = *P<s32>(awa_addr::match_slot_superstars + bo);
    *P<s32>(awa_addr::match_slot_superstars + bo) = s;

    s32 c = *P<s32>(awa_addr::match_slot_costumes + ao);
    *P<s32>(awa_addr::match_slot_costumes + ao) = *P<s32>(awa_addr::match_slot_costumes + bo);
    *P<s32>(awa_addr::match_slot_costumes + bo) = c;

    s32 p = *P<s32>(awa_addr::match_slot_controllers + ao);
    *P<s32>(awa_addr::match_slot_controllers + ao) = *P<s32>(awa_addr::match_slot_controllers + bo);
    *P<s32>(awa_addr::match_slot_controllers + bo) = p;

    u32 extra_a = awa_addr::slot_extras + (u32)(a * 8);
    u32 extra_b = awa_addr::slot_extras + (u32)(b * 8);
    u8 tmp[8];
    for (u32 i = 0; i < 8u; ++i) tmp[i] = *P<u8>(extra_a + i);
    for (u32 i = 0; i < 8u; ++i) *P<u8>(extra_a + i) = *P<u8>(extra_b + i);
    for (u32 i = 0; i < 8u; ++i) *P<u8>(extra_b + i) = tmp[i];
}

// func_80109DA8 (show_entrance_caption)
// Entrance caption: fades the screen, aims the camera, sets the scene cast entry, then shows the first
// caption after 16 frames and the second after 128, each with its sound.
void awa_show_entrance_caption(void) {
    native::ui_step_fade_down();
    native::maf_aim_entrance_camera_focus(0);
    s32 entrant = *P<s32>(awa_addr::entering_entrant);
    s32 belt_flags = *P<s32>(awa_addr::entrant_belt_flags + (u32)(entrant * 4));
    native::mn_set_scene_cast_entry(0, entrant, 0x31D4, belt_flags | 0x40);

    if (*P<u8>(awa_addr::entrance_caption_second_text) != 0 && *P<s32>(awa_addr::front_end_timer) >= 0x80) {
        if (*P<s32>(awa_addr::entrance_caption_sound_played) != 0) {
            native::aud_play_menu_sound(0x49);
            *P<s32>(awa_addr::entrance_caption_sound_played) = 0;
        }
        native::hooks_sprite_request((s32)awa_addr::entrance_caption_second_text, 0xF0, 0xB4, 0x8030, 0x800);
        return;
    }
    if (*P<s32>(awa_addr::front_end_timer) >= 0x10) {
        if (*P<s32>(awa_addr::entrance_caption_sound_played) == 0) {
            native::aud_play_menu_sound(0x48);
            *P<s32>(awa_addr::entrance_caption_sound_played) = 1;
        }
        native::hooks_sprite_request((s32)awa_addr::entrance_caption_text, 0xF0, 0xB4, 0x8030, 0x800);
    }
}

// func_8010AFD4 (step_to_filled_slot)
// Moves a slot cursor to the previous or next slot that has an entrant, wrapping around the four
// slots.
u32 awa_step_to_filled_slot(u32 slot, s32 dir) {
    if (dir < 0) {
        s32 prev = (s32)slot - 1;
        if (prev >= 0) {
            return (u32)prev;
        }
        if (native::ctrl_entrant_controller(3) >= 0) {
            return 3U;
        }
        if (native::ctrl_entrant_controller(2) >= 0) {
            return 2U;
        }
        return (native::ctrl_entrant_controller(1) >= 0) ? 1U : 0U;
    }
    if (slot >= 3U) {
        return 0U;
    }
    s32 next = (s32)slot + 1;
    if (native::ctrl_entrant_controller(next) < 0) {
        return 0U;
    }
    return (u32)next;
}

// func_8010F6EC (move_entrance_actor_by_mode)
// Moves an entrance actor according to the current actor mode: along its path, or onto its mark,
// depending on the mode and the actor's phase.
void awa_move_entrance_actor_by_mode(s32 actor) {
    s32 mode = *P<s32>(awa_addr::actor_mode);
    if (*P<s32>(awa_addr::actor_modes + (u32)(actor * 4)) < 0) {
        return;
    }
    switch (mode) {
    case -10:
    case -4:
        native::entrances_step_path(actor);
        break;
    case -11:
        if (*P<s32>(awa_addr::entrance_actor_phases + (u32)(actor * 4)) >= 3) {
            break;
        }
        [[fallthrough]];
    case -9:
    case -8:
    case -5:
    case -3:
        native::gta_place_actor_on_mark(actor, mode);
        break;
    case -14:
        if (*P<s32>(awa_addr::scene_cast_values + (u32)(actor * 4)) >= 0) {
            native::gta_place_actor_on_mark(actor, mode);
        }
        break;
    default:
        break;
    }
}

// func_80113644 (build_number_grid_lines)
// Builds (once per set) the 6x5 grid of number strings for a number-entry page and returns its
// address.
s32 awa_build_number_grid_lines(s32 set) {
    s32 grid_id = set + 0x700;
    if (*P<s32>(awa_addr::text_grid_built) != grid_id) {
        *P<s32>(awa_addr::text_grid_built) = grid_id;
        s32 text_id = (set * 5) + 0x79E;
        for (s32 i = 0; i < 6; i++) {
            s32 line = (s32)(awa_addr::text_grid_lines + (u32)(i << 6));
            for (s32 j = 0; j < 5; j++, text_id++) {
                line = native::brc_format_signed_number_padded(line, text_id, 0, 4, 0x2C);
            }
            *P<s8>((u32)line) = 0;
        }
    }
    return (s32)awa_addr::text_grid_lines;
}

// func_8011BE78 (cached_effect_texture_file)
// Returns the cache block holding an effect texture file, loading it over the least recently used slot
// when it is not cached.
s32 awa_cached_effect_texture_file(s32 file) {
    for (s32 slot = 0; slot < 0x10; slot++) {
        if ((s32)*P<s16>(awa_addr::effect_texture_files + (u32)(slot * 2)) == file) {
            native::wrs_touch_effect_texture_slot(slot);
            return *P<s32>(awa_addr::effect_texture_cache_blocks + (u32)(slot * 4));
        }
    }
    s32 lru = (s32)*P<s16>(awa_addr::effect_texture_lru_slot);
    s32 block = *P<s32>(awa_addr::effect_texture_cache_blocks + (u32)(lru * 4));
    native::files_read_native(file & 0xFFFF, block);
    *P<s16>(awa_addr::effect_texture_files + (u32)(*P<s16>(awa_addr::effect_texture_lru_slot) * 2)) = (s16)file;
    native::wrs_touch_effect_texture_slot((s32)*P<s16>(awa_addr::effect_texture_lru_slot));
    return block;
}

// func_8011C274 (draw_effect_sprite_frame)
// Draws one frame of an effect sprite: links its display list and vertices, loads the frame's texture
// (frames below 28) and emits the two triangles.
void awa_draw_effect_sprite_frame_dl(u32& dl, u32 frame_index, P<void> sprite) {
    u32 sp = (u32)sprite;

    nm::view::GfxView(dl)[0].w0() = (s32)0xDE000000U;
    nm::view::GfxView(dl)[0].w1() = nm::view::OSPfsStateView(sp).file_size();
    s32 vcnt = (s32)nm::view::OSPfsStateView(sp).company_code();
    nm::view::GfxView(dl)[1].w0() = (s32)(((vcnt & 0xFF) << 0xC) | ((vcnt & 0x7F) * 2) | 0x01000000);
    nm::view::GfxView(dl)[1].w1() = nm::view::OSPfsStateView(sp).game_code();
    dl += 0x10u;

    if (frame_index < 0x1CU) {
        if (native::caa_load_effect_sprite_texture_dl(dl, P<void>(sp), (s32)frame_index) != 0) {
            nm::view::GfxView(dl).w0() = 0x07000206;
            nm::view::GfxView(dl).w1() = 0x604;
            dl += 0x8u;
        }
    }
}

void awa_draw_effect_sprite_frame(P<P<void>> list, u32 frame_index, P<void> sprite) {
    u32 dl = *P<u32>(list.a);
    awa_draw_effect_sprite_frame_dl(dl, frame_index, sprite);
    *P<u32>(list.a) = dl;
}

// func_8012253C (spirit_chance_roll)
// Rolls the spirit-based chance for a wrestler: looks up the chance for his spirit level in the table
// and returns the result of a roll out of 1000.
s32 awa_spirit_chance_roll(P<void> wrestler) {
    u32 w = (u32)wrestler;
    s32 spirit = (s32)nm::view::WrestlerView(w).spirit();
    if (spirit == 0x64 && !(nm::view::WrestlerView(w).meter_flags() & 4U)) {
        spirit = 0x63;
    }
    for (u32 off = 0; ; off += 4) {
        s16 thresh = *P<s16>(awa_addr::spirit_chance_table + off);
        if (thresh == -1) {
            return 0;
        }
        if ((s32)thresh >= spirit) {
            s16 chance = *P<s16>(awa_addr::spirit_chance_table_0_chance + off);
            return native::core_chance_in_1000((s32)chance);
        }
    }
}

// func_8012845C (find_move_in_files)
// Maps the n-th move across up to five move files to its file and index within that file; returns
// which file it was.
s32 awa_find_move_in_files(s32 n, P<s16> files, P<s32> file, P<s32> index) {
    s32 left = n;
    u32 f = (u32)files;
    for (s32 i = 0; i < 5; i++, f += 2) {
        s32 count = static_cast<s32>(native::wh_move_file_count((s32)*P<s16>(f)));
        if (left < count) {
            *file = (s32)*P<s16>(f);
            *index = left;
            return i;
        }
        left -= count;
    }
    return 0;
}

// func_80133270 (rules_leave_no_way_to_win)
// Checks whether the chosen rules leave no way to win (every finish switched off for this match type);
// returns -1 in that case, else 0.
s32 awa_rules_leave_no_way_to_win(P<void> rules) {
    u32 r = (u32)rules;
    if (nm::view::MatchRulesView(r).tko() != 1 || nm::view::MatchRulesView(r).rope_break() != 1 || nm::view::MatchRulesView(r).dq() != 1 ||
        nm::view::MatchRulesView(r).count_out() != 1 || nm::view::MatchRulesView(r).blood() == 1) {
        return 0;
    }
    s32 mt = nm::match_type();
    if (mt & 0x50) {
        return 0;
    }
    if (mt & 0x200) {
        return (nm::view::MatchRulesView(r).submission() != 0) ? -1 : 0;
    }
    return (nm::view::MatchRulesView(r).pinfall() == 5 && nm::view::MatchRulesView(r).submission() >= 2U) ? -1 : 0;
}

// func_801345FC (clear_match_slots)
// Empties the four match slots (wrestler, costume, controller) and resets their extra records.
void awa_clear_match_slots(void) {
    for (s32 i = 0; i < 4; i++) {
        *P<s32>(awa_addr::match_slot_superstars + (u32)(i * 4)) = -1;
        *P<s32>(awa_addr::match_slot_costumes + (u32)(i * 4)) = -1;
        *P<s32>(awa_addr::match_slot_controllers + (u32)(i * 4)) = -1;
        native::ovl_reset_pick_extra((s32)(awa_addr::slot_extras + (u32)(i * 8)));
    }
}

// func_80139608 (set_card_page_buttons)
// Chooses the button row labels of the card page for the selected match: finished match, existing
// entry, or empty.
void awa_set_card_page_buttons(void) {
    u32 rows = static_cast<u32>(nm::card_screen_rows());
    s32 match = native::chs_select_card_match(-2);
    u32 off = (u32)(match * 0x22);
    if (nm::view::PresetRecordView(nm::addr::card_entries + off).kind() != 0) {
        native::tfs_set_button_row_labels(0xB);
        u32 row6 = rows + 6 * 0x88;
        nm::view::MenuRowView(row6).choice() = -1;
        nm::view::MenuRowView(row6).flags() = (u16)(nm::view::MenuRowView(row6).flags() | 8U);
        nm::card_page_cursor() = 9;
        *P<s8>(awa_addr::card_current_match) = (s8)(*P<u8>(awa_addr::card_match_count) - 1);
        return;
    }
    if (nm::view::PresetRecordView(nm::addr::card_entries + off).title_slot() >= 0) {
        native::tfs_set_button_row_labels(0xE);
        nm::card_page_cursor() = 9;
        return;
    }
    native::tfs_set_button_row_labels(0xC);
}

// func_80140D08 (free_superstar_editor)
// Frees the six heap blocks of the superstar editor and clears their pointers.
void awa_free_superstar_editor(void) {
    static constexpr u32 kEditorPtrs[6] = {
        awa_addr::costume_copies,
        awa_addr::moveset_copy,
        awa_addr::editor_abilities,
        awa_addr::editor_moves,
        awa_addr::editor_looks,
        awa_addr::superstar_editor_heap_copy_6,
    };
    for (u32 addr : kEditorPtrs) {
        s32 blk = *P<s32>(addr);
        *P<s32>(addr) = 0;
        native::mem_heap_free(blk);
    }
}

// func_80145030 (copy_row_into_overlay_row)
// Copies a menu row's label, position and layout words into the overlay row and starts its slide-in
// animation.
void awa_copy_row_into_overlay_row(P<void> dst, P<void> src) {
    u32 d = (u32)dst;
    u32 s = (u32)src;

    nm::view::MenuRowView(d).alpha() = (s8)0xFF;
    nm::view::MenuRowView(d).label() = nm::view::MenuRowView(s).label();
    nm::view::MenuRowView(d).flags() = (u16)(nm::view::MenuRowView(d).flags() & 0xFFF0U);
    native::menu_start_row_slide((s32)d, 4, 0x50, 0xA0);

    f32 x = nm::view::MenuRowView(s).x();
    f32 y = nm::view::MenuRowView(s).y();
    nm::view::MenuRowView(d).x() = x;
    nm::view::MenuRowView(d).y() = y;

    u32 src_def = (u32)nm::view::MenuRowView(s).def();
    u16 w5c = nm::view::MenuRowDefView(src_def).word_4();
    nm::view::MenuRowView(d).word_5c() = w5c;
    nm::view::MenuRowView(d).list_top() = (s16)LIFT_TRUNC_W_S(nm::view::MenuRowView(d).x());
    nm::view::MenuRowView(d).list_count() = (s16)LIFT_TRUNC_W_S(nm::view::MenuRowView(d).y());
    nm::view::MenuRowView(d).flags() = (u16)(nm::view::MenuRowView(d).flags() & 0xFFF0U);
    nm::view::MenuRowView(d).word_78() = w5c;
    native::mn_set_row_layer((s32)d, -8);
}

} // namespace native
