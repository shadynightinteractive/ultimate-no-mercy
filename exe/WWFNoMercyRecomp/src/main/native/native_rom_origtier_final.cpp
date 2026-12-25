// native_rom_origtier_final.cpp -- Clean native C++ overrides for the final 22
// relocated-table functions in lifted_origtier.inc (Batch 100, prefix: otf_).

//
// Contents, by theme:
//   - wrestler state handlers (step machines keyed on the wrestler's phase): changing arena
//     area, teetering at an edge, slamming a man into a prop, and going through / over the ropes;
//   - wall collision: the push-out worker, wall probes, breakable-object wall relinking and
//     thrown-object collision;
//   - front-end pages: menu state reset, main menu page setup, the stable naming pages and
//     wrestler-select page helpers and drawing.
// State handlers receive a step context whose "his_record" (offset 0x2C) is the acting wrestler
// and "target_record" (offset 0x30) the opponent. Float arguments such as radii are often passed
// as raw IEEE bit patterns (0x3F800000 = 1.0, 0x40000000 = 2.0, 0x40800000 = 4.0).
#include <cstdint>
#include <cstring>
#include "lift_call.h"
#include "lift_bases.h"
#include "lifted_overrides.h"
#include "native_rom_direct.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "nm_globals.h"
#include "native_direct_call.h"
#include "native_logic_rumble.h"
#include "native_roster.h"
#include "native_hiac.h"
#include "../crowd_brawl_layout.h"

#ifndef LIFT_BASES_FIXED
extern LiftBases lift_bases;
#endif

extern "C" {
void func_80118A20(uint8_t* rdram, recomp_context* ctx); // end_match_with_result
}

namespace native {

namespace {

// Saves a recompiler register on construction and restores it when the scope ends.
struct OtfRegGuard {
    gpr& reg;
    gpr saved;
    explicit OtfRegGuard(gpr& r) : reg(r), saved(r) {}
    ~OtfRegGuard() { reg = saved; }
};

// Store a signed word in a recompiler register (sign-extended to 64 bits).
inline void otf_out(gpr& reg, s32 v) { reg = (gpr)(int64_t)v; }
// Store an unsigned word in a recompiler register using MIPS 32-bit sign-extension.
inline void otf_out(gpr& reg, u32 v) { reg = (gpr)(int64_t)(s32)v; }
// Store a guest pointer in a recompiler register.
template <class T> inline void otf_out(gpr& reg, P<T> v) { reg = (gpr)(int64_t)(s32)v.a; }

// Raw bit pattern of a float.
inline s32 otf_f32_bits(f32 v) {
    s32 bits;
    std::memcpy(&bits, &v, 4);
    return bits;
}

// Float from a raw bit pattern.
inline f32 otf_bits_f32(s32 bits) {
    f32 v;
    std::memcpy(&v, &bits, 4);
    return v;
}

} // namespace

// func_800EB0DC (wrestler_state_190_change_area)
// Wrestler state 190: walking from one arena area to another. Phase 0 moves along the stored
// velocity until the travel timer runs out (then shows the model and, in the main areas, sets
// up the walk down the aisle); later phases chain the arrival animations.
void otf_wrestler_state_190_change_area(P<void> arg0, s32 arg3) {
    // Count the travel timer down; when it underflows, advance to the next phase.
    auto advance_timer = [&]() {
        s32 w = static_cast<s32>(P<void>(nm::view::StepContextView(arg0).his_record()).a);
        s32 next_timer = (s32)static_cast<u16>(nm::view::WrestlerView(w).flight_frames()) - 1;
        nm::view::WrestlerView(w).flight_frames() = (u16)next_timer;
        if (next_timer & 0x8000) {
            s32 w2 = static_cast<s32>(P<void>(nm::view::StepContextView(arg0).his_record()).a);
            s32 next_step = nm::view::WrestlerView(w2).phase() + 1;
            nm::view::WrestlerView(w2).phase() = next_step;
        }
    };

    // Start a walk animation, move by the stored velocity and tick the timer.
    auto start_walk_and_advance = [&](s32 anim_id) {
        s32 w = static_cast<s32>(P<void>(nm::view::StepContextView(arg0).his_record()).a);
        native::ama_start_animation(w, (u32)anim_id, 0);
        s32 w2 = static_cast<s32>(P<void>(nm::view::StepContextView(arg0).his_record()).a);
        native::qcs_move_wrestler_by(w2, w2 + 0x288);
        advance_timer();
    };

    // Dispatch on the wrestler's phase.
    s32 w_init = static_cast<s32>(P<void>(nm::view::StepContextView(arg0).his_record()).a);
    s32 step = nm::view::WrestlerView(w_init).phase();
    s32 scaled = step * 4;
    if ((u32)step < 7U) {
        switch (step) {
        case 0: {
            s32 w0 = static_cast<s32>(P<void>(nm::view::StepContextView(arg0).his_record()).a);
            native::qcs_move_wrestler_by(w0, w0 + 0x288);
            s32 w1 = static_cast<s32>(P<void>(nm::view::StepContextView(arg0).his_record()).a);
            s32 next_timer = (s32)static_cast<u16>(nm::view::WrestlerView(w1).flight_frames()) - 1;
            nm::view::WrestlerView(w1).flight_frames() = (u16)next_timer;
            if (next_timer & 0x8000) {
                s32 w2 = static_cast<s32>(P<void>(nm::view::StepContextView(arg0).his_record()).a);
                native::gta_show_model((s32)nm::view::WrestlerView(w2).slot(), 0);
            }
            s32 w3 = static_cast<s32>(P<void>(nm::view::StepContextView(arg0).his_record()).a);
            s32 bit0 = (s32)nm::view::WrestlerView(w3).state_counter() & 1;
            if (bit0 != 0) {
                s32 in_main_areas = (nm::match_area() < 0xA);
                if (in_main_areas != 0) {
                    native::pmc_turn_toward(w3, 0, 0x38, 0);
                    f32 walk_len = native::caa_walk_step_length(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(arg0).his_record()).a)), 8);
                    s32 w4 = static_cast<s32>(P<void>(nm::view::StepContextView(arg0).his_record()).a);
                    s32 facing = nm::view::WrestlerView(w4).facing();
                    s32 vel_ptr = w4 + 0x288;
                    native::math_vector_from_angle(facing, walk_len, vel_ptr);
                    s32 w5 = static_cast<s32>(P<void>(nm::view::StepContextView(arg0).his_record()).a);
                    nm::view::WrestlerView(w5).zone_override() = (s32)LIFT_BASE(arena_zone_aisle, nm::addr::arena_zone_aisle_default, nm::addr::arena_zone_aisle_default);
                    s32 w6 = static_cast<s32>(P<void>(nm::view::StepContextView(arg0).his_record()).a);
                    native::eng_push_out_of_walls(w6, 0x3F800000, 0, 2);
                }
            }
            break;
        }
        case 1: {
            s32 anim = native::cfg_pick_movement_file((s32)arg0, 5, 0);
            s32 w1 = static_cast<s32>(P<void>(nm::view::StepContextView(arg0).his_record()).a);
            native::ama_start_animation(w1, anim, 0);
            s32 w2 = static_cast<s32>(P<void>(nm::view::StepContextView(arg0).his_record()).a);
            native::qcs_move_wrestler_by(w2, w2 + 0x288);
            s32 w3 = static_cast<s32>(P<void>(nm::view::StepContextView(arg0).his_record()).a);
            native::eng_push_out_of_walls(w3, 0x3F800000, 0, 0xFFFFE);
            advance_timer();
            break;
        }
        case 2: {
            s32 anim = native::cfg_pick_movement_file((s32)arg0, 6, 0);
            s32 w1 = static_cast<s32>(P<void>(nm::view::StepContextView(arg0).his_record()).a);
            native::ama_start_animation(w1, anim, 1);
            s32 w2 = static_cast<s32>(P<void>(nm::view::StepContextView(arg0).his_record()).a);
            native::eng_push_out_of_walls(w2, 0x40000000, 0, 0xFFFFE);
            native::maf_on_animation_ending((s32)arg0, 0);
            break;
        }
        case 3:
            start_walk_and_advance(0x2F0A);
            break;
        case 4: {
            s32 w1 = static_cast<s32>(P<void>(nm::view::StepContextView(arg0).his_record()).a);
            native::ama_start_animation(w1, 0x2F10, 2);
            s32 w2 = static_cast<s32>(P<void>(nm::view::StepContextView(arg0).his_record()).a);
            native::eng_push_out_of_walls(w2, 0x40000000, 0, 0xFFFFE);
            native::maf_on_animation_ending((s32)arg0, 0);
            break;
        }
        case 5:
            start_walk_and_advance(0x2F0B);
            break;
        case 6: {
            s32 w1 = static_cast<s32>(P<void>(nm::view::StepContextView(arg0).his_record()).a);
            native::ama_start_animation(w1, 0x2F11, 2);
            s32 w2 = static_cast<s32>(P<void>(nm::view::StepContextView(arg0).his_record()).a);
            native::eng_push_out_of_walls(w2, 0x40000000, 0, 0xFFFFE);
            native::maf_on_animation_ending((s32)arg0, 0x200);
            break;
        }
        }
    } else {
    }
}

// func_800EB334 (wrestler_state_193_teeter_at_edge)
// Wrestler state 193: teetering at an edge before falling. Keeps the wrestler clear of others
// and of walls, plays the teeter animations in sequence, then applies the move's damage and
// plays the fall and its recovery.
void otf_wrestler_state_193_teeter_at_edge(P<void> arg0) {
    P<void> w = nm::view::StepContextView(arg0).his_record();
    // Collision upkeep; the push-out radius depends on the phase and the zone in use.
    s32 before_end = (nm::view::WrestlerView(w).phase() < 5);
    if (before_end == 0) {
        native::wh_find_touching_wrestler((s32)w, 0x40800000);
        s32 zone = nm::view::WrestlerView(w).zone_override();
        if (zone == 0) {
            s32 early_frame = (nm::view::WrestlerView(w).anim_frame() < 0xB);
            if (early_frame == 0) {
                native::eng_push_out_of_walls((s32)w, 0x40000000, 0, 2);
            }
        } else {
            native::eng_push_out_of_walls((s32)w, 0x3F800000, 0, 2);
        }
    } else {
        native::wh_find_touching_wrestler((s32)w, 0x40800000);
        native::eng_push_out_of_walls((s32)w, 0x40800000, 0, 2);
    }

    // Phase sequence: start, two chained teeter animations, wait, damage + fall, finish.
    s32 step = nm::view::WrestlerView(w).phase();
    s32 scaled = step * 4;
    if ((u32)step < 6U) {
        switch (step) {
        case 0: {
            s32 flags84 = (s32)nm::view::WrestlerView(w).state_counter();
            s32 wall = static_cast<s32>(P<void>(nm::view::WrestlerView(w).nearest_wall()).a);
            nm::view::WrestlerView(w).pull_wall() = P<void>(wall);            native::ama_start_animation((s32)w, static_cast<u32>((-(flags84 & 1) & 0x32F5) | 0x32F4), 3);
            s32 next_step = nm::view::WrestlerView(w).phase() + 1;
            nm::view::WrestlerView(w).phase() = next_step;
            break;
        }
        case 1:
        case 2: {
            s32 rem = (s32)nm::view::WrestlerView(w).anim_frames_left();
            if (rem <= 0) {
                s32 cur_anim = (s32)nm::view::WrestlerView(w).anim_file();
                native::ama_start_animation((s32)w, cur_anim + 2, 3);
                s32 next_step = nm::view::WrestlerView(w).phase() + 1;
                nm::view::WrestlerView(w).phase() = next_step;
            }
            break;
        }
        case 3:
            native::maf_on_animation_ending((s32)arg0, 0);
            break;
        case 4: {
            native::cfg_apply_move_damage(static_cast<s32>(P<void>(nm::view::StepContextView(arg0).target_record()).a), (s32)w);
            s32 flag_2000 = nm::view::WrestlerView(w).hit_flags() & 0x2000;
            s32 base_anim = (flag_2000 != 0) ? 0x32FA : 0x32FC;
            s32 flags84 = (s32)nm::view::WrestlerView(w).state_counter();
            native::ama_start_animation((s32)w, base_anim + (flags84 & 1), 3);
            if (((s32)nm::view::WrestlerView(w).area_bits() & 0x40) != 0) {
                nm::view::WrestlerView(w).zone_override() = (s32)LIFT_BASE(arena_zone_plane, nm::addr::arena_zone_plane_default, nm::addr::arena_zone_plane_default);
            }
            s32 next_step = nm::view::WrestlerView(w).phase() + 1;
            nm::view::WrestlerView(w).flags_80() = 4;
            nm::view::WrestlerView(w).phase() = next_step;
            break;
        }
        case 5:
            if (native::maf_on_animation_ending((s32)arg0, 0x200) != 0) {
                // Keep a wrestler knocked off one announce table out of the adjacent intact table.
                if (nm::view::WrestlerView(w).y() < 80.0f && native::arena_table2_rec_top() != 0u) {
                    const f32 wx = nm::view::WrestlerView(w).x();
                    const f32 wz = nm::view::WrestlerView(w).z();
                    const f32 split_x = native::hiac_table_split_x();
                    const f32 t1_hi = static_cast<f32>(nm::consts::AnnounceTables::kTable1ColX + nm::consts::AnnounceTables::kColHalfWidth);
                    const f32 t2_lo = static_cast<f32>(native::hiac_table2_col_x() - nm::consts::AnnounceTables::kColHalfWidth);
                    const nm::Vec3f rtop{wx, 10000.0f, wz}, rbot{wx, -10000.0f, wz};
                    if (native::table2_is_intact() &&
                        native::maf_segment_hits_wall_quad_native(rtop, rbot, P<void>(native::arena_table2_rec_top()), nullptr, nullptr, 0) != 0) {
                        nm::view::WrestlerView(w).x() = std::max(split_x, t2_lo - 24.0f);
                    } else if ((((s32)nm::backstage_intact_bits() & 4) != 0) &&
                        native::maf_segment_hits_wall_quad_native(rtop, rbot, P<void>((s32)LIFT_BASE(arena_rec_top, nm::addr::arena_rec_top_default, nm::addr::arena_rec_top_default)), nullptr, nullptr, 0) != 0) {
                        nm::view::WrestlerView(w).x() = std::min(split_x, t1_hi + 24.0f);
                    }
                }
            }
            break;
        }
    } else {
    }
}

// func_8010A458 (reset_menu_state)
// Reset the front end when the menus start. Clears menu globals, then either goes to a main
// page (fresh pick/entrant state, default rules) or, after a match, selects the results or
// follow-up screen; finally starts the matching menu camera move and loads the backdrop.
void otf_reset_menu_state(void) {
    // Clear general front-end state.
    nm::front_end_actor_mode() = 3;
    nm::menu_sound() = -1;
    nm::camera_focus_blend() = 0;
    nm::picks_placed() = 0;
    nm::screen_history_count() = 0;
    nm::screen_changed() = 1;
    nm::front_end_controller() = 0;
    nm::title_idle() = 0;
    nm::scene_fade_value() = 0;
    nm::page_to_open() = 0;
    nm::select_state() = 0;
    nm::menu_music_song() = -1;
    native::maf_reset_remembered_choices(0);

    // Returning to the title or a main page (0, 2, 3, 4): start from a clean selection state.
    s32 ret_screen = (s32)nm::return_screen();
    if ((((ret_screen == 0) | (ret_screen == 2)) != 0) || ((u32)((ret_screen - 3) & 0xFFFF) < 2U)) {
        if (ret_screen == 0) {
            nm::pending_page_change() = 2;
            nm::menu_screen() = 0;
            nm::select_shown_page() = 0;
            nm::menu_main_page_change_ready() = 1;
        } else {
            nm::menu_screen() = (s16)ret_screen;
            nm::pending_page_change() = (s8)ret_screen;
        }
        s32 shown_page = (s32)nm::select_shown_page();
        nm::screen_fade() = 0xFF;
        nm::card_page_set_up() = 0;
        nm::select_cursor() = 0;
        nm::select_costume() = 0;
        nm::bracket_entrant_b() = 0;
        nm::bracket_entrant_a() = 0;
        nm::entrant_count() = 8;
        nm::menu_context() = 0;
        nm::match_type() = 0;
        *P<s32>(nm::addr::current_roster_page_ptr) = (shown_page * 0x38) + (s32)LIFT_BASE(roster_pages_tab, nm::addr::roster_pages_table, nm::addr::roster_pages_table);
        for (s32 off = 0x24C; off >= 0; off -= 0xC) {
            *P<s16>(P<void>(0x800B0000u + (u32)off) - 0x6A60) = -1;
        }
        native::wr_apply_rules_preset(0x4B);
        native::eng_clear_picks();
        native::util_clear_entrant_list();
        native::gce_set_up_match_slots(0);
        nm::picks_wanted() = 8;
        nm::match_result_bits() = 0;
    } else {
        // Returning from a match: decide between results pages and the normal after-match screen.
        s32 flags = nm::match_flags();
        nm::save_screen_kind() = 0;
        nm::save_state() = 0;
        nm::save_request() = 0;
        nm::front_end_timer() = 0;
        nm::front_end_sequence() = 0;
        nm::card_audience_change_index() = -1;
        nm::screen_fade() = (flags & 0x08000000) ? 0 : 0xFF;

        bool use_after_match = true;
        if (nm::match_result_bits() != 0) {
            native::util_empty_8010A894();
            nm::match_winner() = native::ssd_story_match_rating();
            s32 result_bits = nm::match_result_bits();
            s32 finish_code = native::hfs_match_finish_code(result_bits);
            s32 post_flags = nm::match_flags();
            nm::results_panel_end_code() = finish_code;

            bool show_results = ((post_flags & 0x08000000) == 0) ||
                (((nm::match_type() & 0x80000) != 0) && (nm::entrant_count() == 2));
            if (show_results) {
                s32 match_type = nm::match_type();
                if ((match_type & 0x20) == 0) {
                    if ((match_type & 0x200) != 0) {
                        if (native::ovl_menu_context() != 8) {
                            s32 winner = native::gam_find_title_match_winner();
                            nm::menu_screen() = (s16)native::hfs_init_results_table_page(winner);
                            use_after_match = false;
                        }
                    } else {
                        native::gam_find_title_match_winner();
                        s32 res_screen = native::glc_init_results_page();
                        nm::front_end_sequence() = 0x5D;
                        nm::menu_screen() = (s16)res_screen;
                        nm::save_state() = -2;
                        nm::front_end_timer() = 0;
                        nm::view::MenuScreenView(nm::addr::menu_records)[static_cast<s32>(static_cast<s16>(res_screen))].moving() = 1u;
                        use_after_match = false;
                    }
                }
            }
        }
        if (use_after_match) {
            nm::menu_screen() = (s16)native::glc_screen_after_match();
        }
    }

    // Camera move and menu byte for the page being opened.
    s32 cam_case = (s32)(s16)(static_cast<u16>(nm::menu_screen()) - 2);
    switch (cam_case) {
    case 0:
        native::cam_start_menu_move(0x32, 0x34);
        nm::menu_byte_9461() = 0;
        break;
    case 1:
    case 21:
    case 22:
        native::cam_start_menu_move(0x32, 0x35);
        nm::menu_byte_9461() = 1;
        break;
    case 2:
        native::cam_start_menu_move(0x32, 0x36);
        nm::menu_byte_9461() = 2;
        break;
    default:
        native::cam_start_menu_move(0xC, 1);
        nm::menu_byte_9461() = -1;
        break;
    }

    // Hide overlay rows and make sure the menu backdrop is loaded once.
    nm::scene_arena() = -1;
    native::menu_hide_frame_overlay_rows();
    if (nm::menu_backdrop_shown() == 0) {
        native::ssd_load_menu_backdrop();
        native::menu_show_backdrop(0);
        nm::menu_backdrop_shown() = (s8)((u8)nm::ref<u8>(nm::addr::menu_backdrop_shown) + 1);
    }
}

// func_8010C650 (count_pickable_on_select_page)
// Count the superstars on select page arg0 that can be picked: not the current title holder,
// offered in this mode, and with a free costume.
s32 otf_count_pickable_on_select_page(s32 arg0) {
    s32 page_off = arg0 * 0x38;
    s32 count = (s32)*P<u16>(P<void>(page_off + (s32)LIFT_BASE(roster_pages_tab, nm::addr::roster_pages_table, 0x800B0000)) - 0x664C);
    s32 idx = 0;
    s32 pickable = 0;
    if (count > 0) {
        do {
            s32 superstar = static_cast<s32>(native::mn_select_page_superstar(arg0, idx));
            if ((native::qcs_not_current_title_holder(superstar) != 0) &&
                (native::lkd_superstar_offered(superstar) != 0)) {
                pickable += (s32)((u32)~native::gta_first_free_costume(superstar) >> 0x1F);
            }
            idx += 1;
        } while (idx < (s32)*P<u16>(P<void>(page_off + (s32)LIFT_BASE(roster_pages_tab, nm::addr::roster_pages_table, 0x800B0000)) - 0x664C));
    }
    return pickable;
}

// func_8011929C (stables_name_page_enter)
// Open the stable naming page: build a two-column grid of up to twelve stable name widgets,
// clamp the cursor, highlight the selected entry and create the gliding cursor frame.
void otf_stables_name_page_enter(s32 arg0) {
    // Page box and the list of stable boxes to show.
    native::brc_flip_widget_pool();
    native::hfs_glide_page_box_to(0, 0x3C, 0x140, 0x8C);

    P<s8> box_ptr = P<s8>(nm::addr::profile_field_value_min);
    native::ssd_list_stable_boxes(arg0, nm::addr::profile_field_value_min);

    u32 idx = 0;
    // One text widget per stable; the first entry differs only in its last layout value.
    for (;;) {
        s32 box_val = (s32)*box_ptr;
        if (box_val < 0) {
            break;
        }
        s32 row = (s32)(idx + (idx >> 0x1F)) >> 1;
        s32 pos_x = ((s32)(idx - (u32)(row * 2)) * 0x78) + 0x64;
        s32 row_y = row * 0x14;
        s32 pos_y = row_y + 0x50;

        s32 stable_id;
        u32 widget_id;
        s32 last_layout;
        if (idx == 0) {
            stable_id = (s32)nm::ref<s8>(nm::addr::profile_field_value_min);
            widget_id = 0;
            last_layout = -1;
        } else {
            stable_id = (s32)*box_ptr;
            widget_id = idx;
            last_layout = 0;
        }
        s32 name_ptr = (stable_id * 0x38) + (s32)LIFT_BASE(roster_pages_tab, nm::addr::roster_pages_table, nm::addr::roster_pages_table_name);
        native::gla_make_text_and_picture_widget(1, (s32)widget_id, pos_x, pos_y, 8, 0xA, name_ptr, 5u, 0, 0, 0x64, 0xC, 0x4A10u, 0x4A0Fu, -1, last_layout);
        idx += 1;
        s32 under_12 = ((s32)idx < 0xC);
        box_ptr += 1;
        if (under_12 == 0) {
            break;
        }
    }

    // Record the list range and clamp the remembered cursor.
    u32 cursor_page = static_cast<u32>(nm::view::EditorStateView(arg0).page());
    s32 cur_sel = nm::view::EditorPageView(cursor_page).cursor();
    s32 last_idx = (s32)idx - 1;
    nm::page_list_widget() = 0;
    nm::page_list_last_widget() = last_idx;
    nm::ref<u32>(nm::addr::parameter_points_left) = idx;
    s32 in_range = (cur_sel < (s32)idx);
    if (in_range == 0) {
        nm::view::EditorPageView(cursor_page).cursor() = last_idx;
    }

    // Highlight the selection and build the cursor picture at its grid position.
    native::gwm_menu_widget_command(1, 0, 0x10, 0xA, 0, 3);

    s32 base_widget = nm::page_list_widget();
    native::gwm_menu_widget_command(1, base_widget, 0x17, 0, 0, 3);

    s32 base_widget2 = nm::page_list_widget();
    s32 sel2 = nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(arg0).page())).cursor();
    native::gwm_menu_widget_command(1, base_widget2 + sel2, 0x17, 1, 0, 0);

    s32 sel3 = nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(arg0).page())).cursor();
    f32 cursor_xf = (f32)(((sel3 - (((s32)(sel3 + ((u32)sel3 >> 0x1F)) >> 1) * 2)) * 0x78) + 0x64);
    s32 sel4 = nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(arg0).page())).cursor();
    s32 cursor_xi = LIFT_TRUNC_W_S(cursor_xf);
    s32 cursor_yi_raw = (((s32)(sel4 + ((u32)sel4 >> 0x1F)) >> 1) * 0x14) + 0x50;
    f32 cursor_yf = (f32)cursor_yi_raw;
    s32 cursor_yi = LIFT_TRUNC_W_S(cursor_yf);
    native::gla_make_picture_widget(0, 0xA, cursor_xi, cursor_yi, 0x94, 0x20, 0x4A02, 0x4A01, -1, -1, 1);

    native::gwm_menu_widget_command(0, 0xA, 9, -0xFF0100, 0, 0);

    native::gwm_menu_widget_command(0, 0xA, 0x1A, 0, 0, 0);

    native::gwm_menu_widget_command(0, 0xA, 0, 5, 0x64, 0);

    // Hide the preview actor while this page is up and apply a short input delay.
    P<s32> state_ptr(static_cast<u32>(nm::view::EditorStateView(arg0).next_screen_words()));
    nm::view::EditorStateView(arg0).actor_draw_flags() = 0x80;
    *state_ptr = -0x12;
    nm::page_input_delay() = 0xA;
}

// func_80119658 (stables_name_page_run)
// Run the stable naming page: the d-pad moves through the two-column grid with wrap-around,
// A opens name entry for the highlighted stable, B returns to the previous page and saves.
void otf_stables_name_page_run(P<void> arg0) {
    u32 cur_ptr = static_cast<u32>(nm::view::EditorStateView(arg0).page());
    s32 buttons = (s32)nm::view::EditorStateView(arg0).repeating();
    s32 prev_sel = nm::view::EditorPageView(cur_ptr).cursor();
    s32 streak_dir = 0;

    // Direction input (down, up, left, right) with wrapping inside the list.
    if ((buttons & 0x400) != 0) {
        nm::view::EditorPageView(cur_ptr).cursor() = prev_sel + 2;
        u32 p = static_cast<u32>(nm::view::EditorStateView(arg0).page());
        s32 count = nm::parameter_points_left();
        s32 val = nm::view::EditorPageView(p).cursor();
        streak_dir = 2;
        if (!(val < count)) {
            nm::view::EditorPageView(p).cursor() = val & 1;
        }
    }
    if (((s32)nm::view::EditorStateView(arg0).repeating() & 0x800) != 0) {
        u32 p1 = static_cast<u32>(nm::view::EditorStateView(arg0).page());
        nm::view::EditorPageView(p1).cursor() = nm::view::EditorPageView(p1).cursor() - 2;
        u32 p2 = static_cast<u32>(nm::view::EditorStateView(arg0).page());
        s32 val = nm::view::EditorPageView(p2).cursor();
        if (val < 0) {
            s32 count = nm::parameter_points_left();
            s32 odd = val & 1;
            nm::view::EditorPageView(p2).cursor() = ((count & 1) != 0) ? (count - (odd + 1)) : (count + (odd - 2));
        }
        streak_dir = 0;
    }
    if (((s32)nm::view::EditorStateView(arg0).repeating() & 0x200) != 0) {
        u32 p1 = static_cast<u32>(nm::view::EditorStateView(arg0).page());
        nm::view::EditorPageView(p1).cursor() = nm::view::EditorPageView(p1).cursor() - 1;
        u32 p2 = static_cast<u32>(nm::view::EditorStateView(arg0).page());
        u32 shifted = (u32)(nm::view::EditorPageView(p2).cursor() + 2);
        if ((u32)(((s32)(shifted + (shifted >> 0x1F)) >> 1) * 2) == (shifted - 1U)) {
            nm::view::EditorPageView(p2).cursor() = (s32)shifted;
        }
        u32 p3 = static_cast<u32>(nm::view::EditorStateView(arg0).page());
        s32 count = nm::parameter_points_left();
        s32 val = nm::view::EditorPageView(p3).cursor();
        streak_dir = 3;
        if (!(val < count)) {
            nm::view::EditorPageView(p3).cursor() = val - 1;
        }
    }
    if (((s32)nm::view::EditorStateView(arg0).repeating() & 0x100) != 0) {
        u32 p1 = static_cast<u32>(nm::view::EditorStateView(arg0).page());
        nm::view::EditorPageView(p1).cursor() += 1;
        u32 p2 = static_cast<u32>(nm::view::EditorStateView(arg0).page());
        s32 val = nm::view::EditorPageView(p2).cursor();
        if (((val + 2) & 1) == 0) {
            nm::view::EditorPageView(p2).cursor() = val - 2;
            p2 = static_cast<u32>(nm::view::EditorStateView(arg0).page());
        }
        s32 count = nm::parameter_points_left();
        s32 val2 = nm::view::EditorPageView(p2).cursor();
        streak_dir = 1;
        if (!(val2 < count)) {
            nm::view::EditorPageView(p2).cursor() = val2 - 1;
        }
    }

    u32 sel_ptr = static_cast<u32>(nm::view::EditorStateView(arg0).page());
    s32 new_sel = nm::view::EditorPageView(sel_ptr).cursor();
    // Selection changed: sound, move the highlight, glide the cursor and spawn four streaks.
    if (new_sel != prev_sel) {
        native::menu_play_sound_panned(0x401, 0x80);
        s32 base_w = nm::page_list_widget();
        native::gwm_menu_widget_command(1, base_w + prev_sel, 0x17, 0, 0, 0);

        s32 base_w2 = nm::page_list_widget();
        s32 cur = nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(arg0).page())).cursor();
        native::gwm_menu_widget_command(1, base_w2 + cur, 0x17, 1, 0, 0);

        s32 cur3 = nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(arg0).page())).cursor();
        f32 glide_x = (f32)(((cur3 - (((s32)(cur3 + ((u32)cur3 >> 0x1F)) >> 1) * 2)) * 0x78) + 0x64);
        s32 cur4 = nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(arg0).page())).cursor();
        s32 pos_y = (((s32)(cur4 + ((u32)cur4 >> 0x1F)) >> 1) * 0x14) + 0x50;
        f32 glide_y = (f32)pos_y;
        native::gwm_widget_glide_to(0, 0xA, 2, glide_x, glide_y, 0);

        f32 fx0 = glide_x;
        f32 fy0 = glide_y;
        native::gcf_spawn_page_streak(LIFT_TRUNC_W_S(fx0), LIFT_TRUNC_W_S(fy0) - 8, 0, streak_dir);

        f32 fx1 = glide_x;
        f32 fy1 = glide_y;
        native::gcf_spawn_page_streak(LIFT_TRUNC_W_S(fx1), LIFT_TRUNC_W_S(fy1) + 8, 0, streak_dir);

        f32 fx2 = glide_x;
        f32 fy2 = glide_y;
        native::gcf_spawn_page_streak(LIFT_TRUNC_W_S(fx2) - 0x32, LIFT_TRUNC_W_S(fy2), 1, streak_dir);

        f32 fx3 = glide_x;
        native::gcf_spawn_page_streak(LIFT_TRUNC_W_S(fx3) + 0x32, LIFT_TRUNC_W_S(glide_y), 1, streak_dir);
    }

    // Confirm starts name entry; cancel goes back and stores the roster pages.
    s32 pressed = (s32)nm::view::EditorStateView(arg0).pressed();
    s32 confirm = pressed & 0x8000;
    if (confirm != 0) {
        native::menu_play_sound_panned(0x402, 0x80);
        s32 idx = nm::view::EditorPageView(static_cast<u32>(nm::view::EditorStateView(arg0).page())).cursor();
        s32 stable_id = (s32)*P<s8>(nm::addr::profile_field_value_min + static_cast<u32>(idx));
        *P<s32>(nm::addr::stable_select_page_index) = stable_id;
        native::menu_start_name_entry(nm::addr::stable_name_entry_prompt_a, static_cast<s32>((stable_id * 0x38) + (s32)LIFT_BASE(roster_pages_tab, nm::addr::roster_pages_table, nm::addr::roster_pages_table_name)), 1, 0xE, 0xA);
        P<s32> next_page = P<s32>(arg0 + 0x5C);
        nm::view::EditorStateView(arg0).page() = static_cast<s32>(next_page.a);
        if (next_page.a != 0) {
            nm::view::EditorStateView(arg0).saved_page_number() = nm::view::EditorStateView(arg0).page_number();
        }
    } else {
        s32 cancel = pressed & 0x4000;
        if (cancel != 0) {
            native::menu_play_sound_panned(0x403, 0x80);
            u32 p = static_cast<u32>(nm::view::EditorStateView(arg0).page());
            s32 back_page = nm::view::EditorPageView(p).back_page();
            nm::view::EditorStateView(arg0).page() = back_page;
            native::mn_store_roster_pages_and_save();
        }
    }

    // Keep the preview actor hidden on this page.
    s32 state_ptr = static_cast<s32>(nm::view::EditorStateView(arg0).next_screen_words());
    nm::view::EditorStateView(arg0).actor_draw_flags() = 0x80;
    *P<s32>(P<void>(state_ptr)) = -0x12;
}

// func_8011B5B0 (wrestler_state_13_15_slam_man_into_prop)
// Wrestler states 13 and 15: slamming a carried opponent into a prop or wall. Phase 0 sets up
// the slide, the collision zone and the animation for the kind of prop; phase 1 slides into
// place while holding the opponent at a fixed distance in front; phase 2 plays the impact out.
void otf_wrestler_state_13_15_slam_man_into_prop(P<void> arg0) {
    // Phase 2: push both men out of walls together and finish when the animation ends.
    auto run_step_2 = [&]() {
        P<void> w = P<void>(nm::view::StepContextView(arg0).his_record());
        const u16 sc_cur = static_cast<u16>(nm::view::WrestlerView(w).state_counter());
        const bool is_crowd_throwback = (sc_cur & 0x400u) != 0u;
        if (!is_crowd_throwback) {
            s32 radius_bits = (((s32)sc_cur & 0x3FC) != 0) ? 0x41400000 : 0x40800000;
            P<void> w_a = P<void>(nm::view::StepContextView(arg0).his_record());
            P<void> w_b = P<void>(nm::view::StepContextView(arg0).target_record());
            native::misc_push_out_of_walls_carrying_until_frame((s32)w_a, (s32)w_b, 0, radius_bits, 0, 0xFFFFE);
        }
        if (native::maf_on_animation_ending((s32)arg0, 0) != 0 && is_crowd_throwback) {
            const s32 att_slot = static_cast<s32>(nm::view::WrestlerView(w).slot());
            native::crowd_anim_set_slot(att_slot, native::CrowdAnimKind::kNone);
        }
    };

    // Phase 1: advance the slide, turn the opponent to face the attacker and keep him at the
    // stored distance, then fall through to the phase 2 handling.
    auto run_step_1 = [&](P<void> w_cur) {
        if (native::chs_step_timed_slide((s32)w_cur, 0) != 0) {
            P<void> w1 = P<void>(nm::view::StepContextView(arg0).his_record());
            nm::view::WrestlerView(w1).phase() = nm::view::WrestlerView(w1).phase() + 1;
        }
        P<void> w2 = P<void>(nm::view::StepContextView(arg0).his_record());
        s32 opp_angle = native::math_add_angles(nm::view::WrestlerView(w2).facing(), 0x800);
        nm::view::WrestlerView(nm::view::StepContextView(arg0).target_record()).facing() = opp_angle;

        P<void> w3 = P<void>(nm::view::StepContextView(arg0).his_record());
        nm::Vec3f local_off{0.0f, 0.0f, nm::view::WrestlerView(w3).body_part_health_5()};

        P<void> w4 = P<void>(nm::view::StepContextView(arg0).his_record());
        s32 angle = nm::view::WrestlerView(w4).facing();
        nm::Vec3f w4_pos = native::math_read_vec3(static_cast<u32>(w4.a) + 0xFCu);
        nm::Vec3f target_pos{0.0f, 0.0f, 0.0f};
        native::math_rotate_offset_xz_native(&w4_pos, local_off, angle, target_pos);

        P<void> opp1 = P<void>(nm::view::StepContextView(arg0).target_record());
        target_pos.y = nm::view::WrestlerView(opp1).y();

        P<void> opp2 = P<void>(nm::view::StepContextView(arg0).target_record());
        nm::Vec3f opp2_pos = native::math_read_vec3(static_cast<u32>(opp2.a) + 0xFCu);
        nm::Vec3f move_delta = native::math_vec3_sub_native(opp2_pos, target_pos);
        native::qcs_move_wrestler_by_vec((s32)P<void>(nm::view::StepContextView(arg0).target_record()), move_delta);
        run_step_2();
    };

    // Dispatch on phase; only phase 0 continues below.
    s32 anim_id = 0;
    P<void> w_init = P<void>(nm::view::StepContextView(arg0).his_record());
    s32 step = nm::view::WrestlerView(w_init).phase();
    s32 lt2 = (step < 2);

    if (step == 1) {
        run_step_1(w_init);
        return;
    }
    if (lt2 == 0) {
        if (step == 2) {
            run_step_2();
        }
        return;
    }
    if (step != 0) {
        return;
    }

    // Phase 0: remember the distance, copy the attacker's flags to the opponent, start the slide.
    f32 dist = native::math_distance_xz((s32)(w_init + 0xFC), static_cast<s32>((P<void>(nm::view::StepContextView(arg0).target_record()) + 0xFC).a));
    nm::view::WrestlerView(nm::view::StepContextView(arg0).his_record()).body_part_health_5() = dist;
    P<void> w_a = P<void>(nm::view::StepContextView(arg0).his_record());
    P<void> w_b = P<void>(nm::view::StepContextView(arg0).target_record());
    nm::view::WrestlerView(w_b).state_counter() = nm::view::WrestlerView(w_a).state_counter();

    P<void> w_c = P<void>(nm::view::StepContextView(arg0).his_record());
    P<void> w_d = P<void>(nm::view::StepContextView(arg0).target_record());
    s32 field78 = nm::view::WrestlerView(w_c).grab_flags();
    nm::view::WrestlerView(w_d).grab_flags() = field78;

    P<void> w_e = P<void>(nm::view::StepContextView(arg0).his_record());
    native::glc2_start_placement_slide((s32)w_e, 0, 0);

    P<void> w_f = P<void>(nm::view::StepContextView(arg0).his_record());
    s32 side_mask = native::phys_wall_side_mask_for_direction(nm::view::WrestlerView(w_f).word_348() + 0x18);
    nm::view::WrestlerView(nm::view::StepContextView(arg0).his_record()).dive_side_mask() = (u16)side_mask;

    // Choose the wall zone list and animation from the state bits and the wall's side.
    P<void> w_g = P<void>(nm::view::StepContextView(arg0).his_record());
    s32 flags84 = (s32)nm::view::WrestlerView(w_g).state_counter();
    if ((flags84 & 0x400) != 0) {
        // Native In-Crowd Fighting: throw opponent seamlessly back over the corner barricade onto ringside floor.
        nm::view::WrestlerView(w_g).zone_override() = (s32)LIFT_BASE(arena_zone_plane, nm::addr::arena_zone_plane_default, nm::addr::arena_zone_plane_default);
        anim_id = 0x2EDB;
        const s32 att_slot = static_cast<s32>(nm::view::WrestlerView(w_g).slot());
        const s32 vic_slot = static_cast<s32>(nm::view::WrestlerView(nm::view::StepContextView(arg0).target_record()).slot());
        native::crowd_anim_set_slot(att_slot, native::CrowdAnimKind::kThrowBackAttacker);
        native::crowd_anim_set_slot(vic_slot, native::CrowdAnimKind::kThrowBackVictim);
    } else if ((flags84 & 3) != 0) {
        if (((s32)nm::view::WrestlerView(w_g).dive_side_mask() & 0x300) != 0) {
            nm::view::WrestlerView(w_g).zone_override() = nm::addr::dive_zone_override_sides_a;
        }
        P<void> w_h = P<void>(nm::view::StepContextView(arg0).his_record());
        if (((s32)nm::view::WrestlerView(w_h).dive_side_mask() & 0xC00) != 0) {
            nm::view::WrestlerView(w_h).zone_override() = nm::addr::dive_zone_override_sides_b;
        }
        P<void> w_i = P<void>(nm::view::StepContextView(arg0).his_record());
        anim_id = (((s32)nm::view::WrestlerView(w_i).state_counter() & 1) != 0) ? 0x2EDB : 0x2EDD;
    } else if ((flags84 & 0x3FC) != 0) {
        if ((flags84 & 0x28) != 0) {
            nm::view::WrestlerView(w_g).zone_override() = nm::addr::rom_label_preview;
        } else if ((flags84 & 0xC0) != 0) {
            if (((s32)nm::view::WrestlerView(w_g).dive_side_mask() & 0x300) != 0) {
                nm::view::WrestlerView(w_g).zone_override() = nm::addr::arena_zone_b784;
            }
            P<void> w_h = P<void>(nm::view::StepContextView(arg0).his_record());
            if (((s32)nm::view::WrestlerView(w_h).dive_side_mask() & 0xC00) != 0) {
                nm::view::WrestlerView(w_h).zone_override() = nm::addr::arena_zone_b804;
            }
        } else if ((flags84 & 0x300) != 0) {
            bool use_d8 = false;
            if ((flags84 & 0x100) != 0) {
                s32 wall = static_cast<s32>(P<void>(nm::view::WrestlerView(w_g).nearest_wall()).a);
                s32 kind = (s32)static_cast<s16>(nm::view::WallRecordView(wall).wall_number());
                s32 is_c6 = (kind == 0xC6);
                use_d8 = (((kind == 0xC4) | is_c6) != 0);
            } else {
                s32 wall = static_cast<s32>(P<void>(nm::view::WrestlerView(w_g).nearest_wall()).a);
                s32 kind = (s32)static_cast<s16>(nm::view::WallRecordView(wall).wall_number());
                if (kind != 0xC9) {
                    use_d8 = (kind != 0xCB);
                }
            }
            nm::view::WrestlerView(w_g).zone_override() = use_d8 ? nm::addr::arena_zone_c6d8 : nm::addr::arena_zone_c658;
        } else {
            if (((s32)nm::view::WrestlerView(w_g).dive_side_mask() & 0x300) != 0) {
                const u32 t2_t28 = native::arena_table2_zone_t28();
                nm::view::WrestlerView(w_g).zone_override() = (t2_t28 != 0u && nm::view::WrestlerView(w_g).x() >= 0.0f)
                    ? (s32)t2_t28
                    : (s32)LIFT_BASE(arena_zone_t28, nm::addr::arena_zone_t28_default, nm::addr::arena_zone_t28_default);
            }
            P<void> w_h = P<void>(nm::view::StepContextView(arg0).his_record());
            if (((s32)nm::view::WrestlerView(w_h).dive_side_mask() & 0xC00) != 0) {
                nm::view::WrestlerView(w_h).zone_override() = (s32)LIFT_BASE(arena_zone_t30, nm::addr::arena_zone_t30_default, nm::addr::arena_zone_t30_default);
            }
        }
        P<void> w_i = P<void>(nm::view::StepContextView(arg0).his_record());
        s32 alt_mask = (s32)nm::view::WrestlerView(w_i).state_counter() & 0x14C;
        anim_id = (-(s32)(alt_mask != 0) & 0x32EE) | 0x32EC;
    }

    // Share the zone with the opponent, start the animation and continue with phase 1.
    P<void> w_j = P<void>(nm::view::StepContextView(arg0).his_record());
    P<void> opp_j = P<void>(nm::view::StepContextView(arg0).target_record());
    s32 zone = nm::view::WrestlerView(w_j).zone_override();
    nm::view::WrestlerView(opp_j).zone_override() = zone;

    P<void> w_k = P<void>(nm::view::StepContextView(arg0).his_record());
    native::ama_start_animation((s32)w_k, anim_id, 2);

    P<void> w_l = P<void>(nm::view::StepContextView(arg0).his_record());
    s32 next_step = nm::view::WrestlerView(w_l).phase() + 1;
    nm::view::WrestlerView(w_l).phase() = next_step;
    run_step_1(P<void>(nm::view::StepContextView(arg0).his_record()));
}

static s8 g_table_hop_src[nm::consts::Slots::kMaxWideSlots] = {};

// func_8011E748 (wrestler_state_110_go_through_ropes)
// Wrestler state 110: leaving the ring through the ropes (or onto the cage). Phase 0 starts
// the approach, phase 1 slides into position and picks the exit animation for where he is
// going, phase 2 chains the follow-up animation, phases 3-4 play out with collision upkeep.
void otf_wrestler_state_110_go_through_ropes(P<void> arg0, s32 arg3) {
    P<void> w = nm::view::StepContextView(arg0).his_record();

    // Start an animation and advance to the next phase.
    auto start_anim_and_advance = [&](P<void> target, s32 anim, s32 mode, s32 a3_val) {
        native::ama_start_animation((s32)target, anim, mode);
        s32 next_step = nm::view::WrestlerView(w).phase() + 1;
        nm::view::WrestlerView(w).phase() = next_step;
    };

    // Phase 1: finish the placement slide, then choose the wall zone and exit animation: cage
    // wall, a backstage-style area, a weapon carry, or the normal rope exit by ability and stamina.
    auto run_step_1 = [&]() {
        s32 flags80 = (s32)nm::view::WrestlerView(w).flags_80() | 1;
        nm::view::WrestlerView(w).flags_80() = (u16)flags80;
        if (native::chs_step_timed_slide((s32)w, 0) == 0) {
            return;
        }
        s32 flags82 = (s32)nm::view::WrestlerView(w).area_bits();
        s32 mask_3c0 = flags82 & 0x3C0;
        if ((flags82 & 0x400) != 0) {
            s32 wall = static_cast<s32>(P<void>(nm::view::WrestlerView(w).nearest_wall()).a);
            u32 side_mask = (u32)native::phys_wall_side_mask_for_direction(wall + 0x18);
            nm::view::WrestlerView(w).dive_side_mask() = (u16)side_mask;
            if ((s32)(side_mask & 0x300) != 0) {
                nm::view::WrestlerView(w).zone_override() = nm::addr::arena_dive_zone_override_a;
            }
            if (((s32)nm::view::WrestlerView(w).dive_side_mask() & 0xC00) != 0) {
                nm::view::WrestlerView(w).zone_override() = nm::addr::arena_dive_zone_override_b;
            }
            P<void> w_cur = nm::view::StepContextView(arg0).his_record();
            nm::view::WrestlerView(w_cur).phase() = 3;
            return;
        }
        if (mask_3c0 != 0) {
            native::ama_start_animation((s32)w, 0x32D9, 2);
            s32 side_mask = native::phys_wall_side_mask_for_direction(static_cast<s32>(P<void>(nm::view::WrestlerView(w).nearest_wall()).a) + 0x18);
            s32 cur_flags82 = (s32)nm::view::WrestlerView(w).area_bits();
            nm::view::WrestlerView(w).dive_side_mask() = (u16)side_mask;
            if ((cur_flags82 & 0x40) != 0) {
                const s32 hop_slot = static_cast<s32>(nm::view::WrestlerView(w).slot());
                if (hop_slot >= 0 && hop_slot < nm::consts::Slots::kMaxWideSlots) {
                    g_table_hop_src[hop_slot] = (nm::view::WrestlerView(w).x() >= 0.0f) ? +1 : -1;
                }
                if ((side_mask & 0x300) != 0) {
                    const u32 t2_t28 = native::arena_table2_zone_t28();
                    nm::view::WrestlerView(w).zone_override() = (t2_t28 != 0u && nm::view::WrestlerView(w).x() >= 0.0f)
                        ? (s32)t2_t28
                        : (s32)LIFT_BASE(arena_zone_t28, nm::addr::arena_zone_t28_default, nm::addr::arena_zone_t28_default);
                }
                if (((s32)nm::view::WrestlerView(w).dive_side_mask() & 0xC00) != 0) {
                    nm::view::WrestlerView(w).zone_override() = (s32)LIFT_BASE(arena_zone_t30, nm::addr::arena_zone_t30_default, nm::addr::arena_zone_t30_default);
                }
            } else if ((cur_flags82 & 0x80) != 0) {
                nm::view::WrestlerView(w).zone_override() = nm::addr::rom_label_preview;
            }
            nm::view::WrestlerView(w).phase() = 3;
            return;
        }
        s32 wall = static_cast<s32>(P<void>(nm::view::WrestlerView(w).nearest_wall()).a);
        u32 side_mask = (u32)native::phys_wall_side_mask_for_direction(wall + 0x18);
        nm::view::WrestlerView(w).dive_side_mask() = (u16)side_mask;
        if ((s32)(side_mask & 0x300) != 0) {
            nm::view::WrestlerView(w).zone_override() = nm::addr::arena_rope_exit_zone_a;
        }
        if (((s32)nm::view::WrestlerView(w).dive_side_mask() & 0xC00) != 0) {
            nm::view::WrestlerView(w).zone_override() = nm::addr::arena_rope_exit_zone_b;
        }
        s32 has_weapon = (s32)nm::view::WrestlerView(w).held_flags() & 1;
        bool weapon_rope_anim = false;
        if (has_weapon != 0) {
            u32 f84 = nm::view::WrestlerView(w).state_counter();
            s32 bit0 = (s32)(f84 & 1U);
            if (bit0 != 0) {
                weapon_rope_anim = true;
            }
        }
        if (weapon_rope_anim) {
            s32 anim = native::pmc_held_weapon_kind(w) + 0x30BA;
            native::ama_start_animation((s32)w, anim, 2);
            nm::view::WrestlerView(w).phase() = 3;
        } else {
            s32 stats = static_cast<s32>(P<void>(nm::view::WrestlerView(w).match_info()).a);
            s32 bits34 = nm::view::MatchInfoView(stats).ability_bits();
            s32 b10000 = bits34 & 0x10000;
            s32 anim_id = 0x2F53;
            if (b10000 == 0) {
                s32 b80000 = bits34 & 0x80000;
                anim_id = 0x2F61;
                if (b80000 == 0) {
                    s32 stamina = native::wh_effective_stamina((s32)w);
                    s32 low = (stamina < 0x80);
                    anim_id = 0x2F4D;
                    if (low == 0) {
                        s32 stats2 = static_cast<s32>(P<void>(nm::view::WrestlerView(w).match_info()).a);
                        s32 heavy = nm::view::MatchInfoView(stats2).ability_bits() & 0x38000;
                        if (heavy != 0) {
                            anim_id = 0x2F50;
                        }
                    }
                }
            }
            start_anim_and_advance(w, anim_id, 2, anim_id);
        }
    };

    // Mark the wrestler as in transit unless he is on the cage wall.
    s32 init_flags82 = (s32)nm::view::WrestlerView(w).area_bits();
    if ((init_flags82 & 0x400) == 0) {
        nm::view::WrestlerView(w).area_bits() = (u16)(init_flags82 | 0x1000);
    }

    // Dispatch on phase.
    s32 step = nm::view::WrestlerView(w).phase();
    s32 scaled = step * 4;
    if ((u32)step < 5U) {
        switch (step) {
        case 0: {
            s32 bit2 = (s32)nm::view::WrestlerView(w).area_bits() & 2;
            if (bit2 != 0) {
                s32 mask_c = (s32)nm::view::WrestlerView(w).state_counter() & 0xC;
                if (mask_c != 0) {
                    s32 dir60 = nm::view::WrestlerView(w).zone_index();
                    nm::view::WrestlerView(w).area_bits() = 4U;
                    s32 odd = dir60 & 1;
                    s32 is_even = (odd == 0);
                    native::ama_start_animation((s32)w, is_even + 0x2E33, 2);
                    nm::view::WrestlerView(w).phase() = 4;
                } else {
                    native::ama_start_animation((s32)w, 0x2F60, 2);
                    s32 dir60 = nm::view::WrestlerView(w).zone_index();
                    nm::view::WrestlerView(w).phase() = 3;
                    nm::view::WrestlerView(w).corner() = (s16)dir60;
                }
            } else {
                if (native::wr_exempt_from_rule_400((s32)w) != 0) {
                    nm::view::WrestlerView(w).state_counter() = (u16)((s32)nm::view::WrestlerView(w).state_counter() | 1);
                } else {
                    native::cfg_release_held_object((s32)w, 0);
                }
                s32 anim_id;
                if ((nm::match_flags() & 0x10000) != 0) {
                    nm::view::WrestlerView(w).area_bits() = 0x400U;
                    anim_id = 0x3203;
                } else {
                    anim_id = native::cfg_pick_movement_file((s32)arg0, 1, 0);
                }
                native::ama_start_animation((s32)w, anim_id, 2);
                s32 opp = static_cast<s32>(P<void>(nm::view::StepContextView(arg0).target_record()).a);
                native::glc2_start_placement_slide((s32)w, opp, 0);
                nm::view::WrestlerView(w).phase() = nm::view::WrestlerView(w).phase() + 1;
                run_step_1();
            }
            break;
        }
        case 1:
            run_step_1();
            break;
        case 2: {
            native::eng_push_out_of_walls((s32)w, 0x41000000, 0, 0xFFFFE);
            s32 rem = (s32)nm::view::WrestlerView(w).anim_frames_left();
            if (rem <= 0) {
                s32 bit94 = (s32)nm::view::WrestlerView(w).match_flags() & 1;
                s32 delta = 2;
                bool check_enter = false;
                if (bit94 == 0 ||
                    native::logic_rr_revenge_may_enter(static_cast<s32>(nm::view::WrestlerView(w).slot())) != 0) {
                    if (native::wr_exempt_from_rule_400((s32)w) == 0) {
                        check_enter = true;
                    } else {
                        u32 input20 = nm::view::StepContextView(arg0).controls_held();
                        s32 bit8 = (s32)(input20 & 8U);
                        delta = 2;
                        if (bit8 == 0) {
                            check_enter = true;
                        }
                    }
                }
                if (check_enter) {
                    s32 may_enter = native::gcf_may_enter_ring((s32)w);
                    delta = 1;
                    if (may_enter == 0) {
                        s32 e9_bits = (s32)nm::view::WrestlerView(w).control_flags() & 3;
                        delta = 2;
                        if (e9_bits == 0) {
                            delta = 1;
                        }
                    }
                }
                start_anim_and_advance(w, (s32)nm::view::WrestlerView(w).anim_file() + delta, 0, delta);
            }
            break;
        }
        case 3: {
            s32 bit200 = (s32)nm::view::WrestlerView(w).area_bits() & 0x200;
            if (bit200 == 0) {
                s32 side_mask = (s32)nm::view::WrestlerView(w).dive_side_mask();
                native::sh_keep_apart_from_others_masked((s32)w, side_mask, 0x40800000);
            }
            s32 mask_4c7 = (s32)nm::view::WrestlerView(w).area_bits() & 0x4C7;
            if (mask_4c7 != 0) {
                native::eng_push_out_of_walls((s32)w, 0x40800000, 0, 2);
            }
            // If hopping down (0x32D9) from one announce table toward the center gap, prevent clipping
            // into the OTHER intact table (never touch the source table he is hopping off of).
            if (nm::view::WrestlerView(w).anim_file() == 0x32D9 && nm::view::WrestlerView(w).y() < 80.0f &&
                native::arena_table2_rec_top() != 0u) {
                const s32 hop_slot = static_cast<s32>(nm::view::WrestlerView(w).slot());
                const s8 src_tbl = (hop_slot >= 0 && hop_slot < nm::consts::Slots::kMaxWideSlots) ? g_table_hop_src[hop_slot] : 0;
                const f32 wx = nm::view::WrestlerView(w).x();
                const f32 wz = nm::view::WrestlerView(w).z();
                const f32 split_x = native::hiac_table_split_x();
                const f32 t1_hi = static_cast<f32>(nm::consts::AnnounceTables::kTable1ColX + nm::consts::AnnounceTables::kColHalfWidth);
                const f32 t2_lo = static_cast<f32>(native::hiac_table2_col_x() - nm::consts::AnnounceTables::kColHalfWidth);
                const nm::Vec3f rtop{wx, 10000.0f, wz}, rbot{wx, -10000.0f, wz};
                if (src_tbl < 0 && native::table2_is_intact() && wx > split_x && wx < t2_lo + 60.0f &&
                    native::maf_segment_hits_wall_quad_native(rtop, rbot, P<void>(native::arena_table2_rec_top()), nullptr, nullptr, 0) != 0) {
                    nm::view::WrestlerView(w).x() = std::max(split_x, t2_lo - 24.0f);
                } else if (src_tbl > 0 && (((s32)nm::backstage_intact_bits() & 4) != 0) && wx < split_x && wx > t1_hi - 60.0f &&
                    native::maf_segment_hits_wall_quad_native(rtop, rbot, P<void>((s32)LIFT_BASE(arena_rec_top, nm::addr::arena_rec_top_default, nm::addr::arena_rec_top_default)), nullptr, nullptr, 0) != 0) {
                    nm::view::WrestlerView(w).x() = std::min(split_x, t1_hi + 24.0f);
                }
            }
            if (native::maf_on_animation_ending((s32)arg0, 0) != 0) {
                s32 bit400 = (s32)nm::view::WrestlerView(w).area_bits() & 0x400;
                if (bit400 != 0) {
                    native::crowd_add_to_spirit((s32)w, -0xA);
                }
            }
            break;
        }
        case 4:
            native::maf_on_animation_ending((s32)arg0, 0);
            break;
        }
    } else {
    }
}

// func_8011EBC0 (wrestler_state_111_climb_into_ring)
// Wrestler state 111: climbing into the ring (or back from another area). Mirrors state 110:
// phase 0 chooses how he gets in, phase 1 slides into position and selects the animation and
// wall zone for the area he is entering, later phases chain and finish the animations.
void otf_wrestler_state_111_climb_into_ring(s32 arg0, s32 arg3) {
    s32 init_s1 = 0;

    P<void> w = P<void>(nm::view::StepContextView(arg0).his_record());

    // Start an animation and advance to the next phase.
    auto start_anim_and_advance = [&](P<void> target, s32 anim, s32 mode) {
        native::ama_start_animation((s32)target, anim, mode);
        s32 next_step = nm::view::WrestlerView(w).phase() + 1;
        nm::view::WrestlerView(w).phase() = next_step;
    };

    // Destination unavailable: put the wrestler on the floor in the standing state.
    auto fallback_floor_state = [&]() {
        nm::view::WrestlerView(w).area_bits() = 4U;
        native::ama_set_wrestler_state((s32)w, 1);
    };

    // Phase 1: finish the placement slide, then branch on the destination bits in the state
    // counter (other areas need their intact flag), a turnbuckle climb, or the normal entry.
    auto run_step_1 = [&]() {
        s32 flags80 = (s32)nm::view::WrestlerView(w).flags_80() | 1;
        nm::view::WrestlerView(w).flags_80() = (u16)flags80;
        if (native::chs_step_timed_slide((s32)w, 0) == 0) {
            return;
        }
        s32 flags84 = (s32)nm::view::WrestlerView(w).state_counter();
        if ((flags84 & 1) != 0) {
            const u32 t2_t28 = native::arena_table2_zone_t28();
            const u32 climb_wall = static_cast<u32>(P<void>(nm::view::WrestlerView(w).nearest_wall()).a);
            const f32 split_x = native::hiac_table_split_x();
            const f32 wall_mid_x = climb_wall
                ? 0.5f * static_cast<f32>(static_cast<s32>(nm::ref<s16>(climb_wall + 0u)) + static_cast<s32>(nm::ref<s16>(climb_wall + 6u)))
                : nm::view::WrestlerView(w).x();
            const bool on_table2 = (t2_t28 != 0u && wall_mid_x >= split_x);
            const bool table_intact = on_table2 ? native::table2_is_intact()
                                                : (((s32)nm::backstage_intact_bits() & 4) != 0);
            if (table_intact) {
                nm::view::WrestlerView(w).area_bits() = 0x40U;
                P<void> w_cur = P<void>(nm::view::StepContextView(arg0).his_record());
                native::ama_start_animation((s32)w_cur, 0x32D8, 2);
                s32 wall = static_cast<s32>(P<void>(nm::view::WrestlerView(w).nearest_wall()).a);
                u32 side_mask = (u32)native::phys_wall_side_mask_for_direction(wall + 0x18);
                nm::view::WrestlerView(w).dive_side_mask() = (u16)side_mask;
                if ((s32)(side_mask & 0x300) != 0) {
                    nm::view::WrestlerView(w).zone_override() = on_table2
                        ? (s32)t2_t28
                        : (s32)LIFT_BASE(arena_zone_t28, nm::addr::arena_zone_t28_default, nm::addr::arena_zone_t28_default);
                }
                if (((s32)nm::view::WrestlerView(w).dive_side_mask() & 0xC00) != 0) {
                    nm::view::WrestlerView(w).zone_override() = (s32)LIFT_BASE(arena_zone_t30, nm::addr::arena_zone_t30_default, nm::addr::arena_zone_t30_default);
                }
                nm::view::WrestlerView(w).phase() = 3;
                return;
            }
            fallback_floor_state();
            return;
        }
        if ((flags84 & 2) != 0) {
            nm::view::WrestlerView(w).area_bits() = 0x80U;
            P<void> w_cur = P<void>(nm::view::StepContextView(arg0).his_record());
            native::ama_start_animation((s32)w_cur, 0x32D8, 2);
            s32 wall = static_cast<s32>(P<void>(nm::view::WrestlerView(w).nearest_wall()).a);
            nm::view::WrestlerView(w).dive_side_mask() = (u16)native::phys_wall_side_mask_for_direction(wall + 0x18);
            nm::view::WrestlerView(w).zone_override() = nm::addr::rom_label_preview;
            nm::view::WrestlerView(w).phase() = 3;
            return;
        }
        if ((flags84 & 0x10) != 0) {
            if (((s32)nm::backstage_intact_bits() & 8) != 0) {
                nm::view::WrestlerView(w).area_bits() = 0x100U;
                P<void> w_cur = P<void>(nm::view::StepContextView(arg0).his_record());
                native::ama_start_animation((s32)w_cur, 0x32D8, 2);
                s32 wall = static_cast<s32>(P<void>(nm::view::WrestlerView(w).nearest_wall()).a);
                u32 side_mask = (u32)native::phys_wall_side_mask_for_direction(wall + 0x18);
                nm::view::WrestlerView(w).dive_side_mask() = (u16)side_mask;
                if ((s32)(side_mask & 0x300) != 0) {
                    nm::view::WrestlerView(w).zone_override() = nm::addr::arena_zone_b784;
                }
                if (((s32)nm::view::WrestlerView(w).dive_side_mask() & 0xC00) != 0) {
                    nm::view::WrestlerView(w).zone_override() = nm::addr::arena_zone_b804;
                }
                nm::view::WrestlerView(w).phase() = 3;
                return;
            }
            fallback_floor_state();
            return;
        }
        s32 mask_c = flags84 & 0xC;
        if ((flags84 & 0x20) != 0) {
            if (((s32)nm::backstage_intact_bits() & 0x10) != 0) {
                nm::view::WrestlerView(w).area_bits() = 0x200U;
                P<void> w_cur = P<void>(nm::view::StepContextView(arg0).his_record());
                native::ama_start_animation((s32)w_cur, 0x32D8, 2);
                s32 wall = static_cast<s32>(P<void>(nm::view::WrestlerView(w).nearest_wall()).a);
                s32 kind = (s32)static_cast<s16>(nm::view::WallRecordView(wall).wall_number());
                s32 is_d8 = (s32)(kind == 0xC4) | (s32)(kind == 0xC6);
                nm::view::WrestlerView(w).zone_override() = (is_d8 != 0) ? nm::addr::arena_zone_c6d8 : nm::addr::arena_zone_c658;
                nm::view::WrestlerView(w).phase() = 3;
                return;
            }
            fallback_floor_state();
            return;
        }
        if (mask_c != 0) {
            native::eng_set_phase((s32)w, 4);
            return;
        }
        s32 wall = static_cast<s32>(P<void>(nm::view::WrestlerView(w).nearest_wall()).a);
        u32 side_mask = (u32)native::phys_wall_side_mask_for_direction(wall + 0x18);
        nm::view::WrestlerView(w).dive_side_mask() = (u16)side_mask;
        if ((s32)(side_mask & 0x300) != 0) {
            nm::view::WrestlerView(w).zone_override() = nm::addr::arena_rope_exit_zone_a;
        }
        if (((s32)nm::view::WrestlerView(w).dive_side_mask() & 0xC00) != 0) {
            nm::view::WrestlerView(w).zone_override() = nm::addr::arena_rope_exit_zone_b;
        }
        s32 has_weapon = (s32)nm::view::WrestlerView(w).held_flags() & 1;
        if ((has_weapon != 0) && (native::gcf_may_enter_ring((s32)w) != 0)) {
            nm::view::WrestlerView(w).area_bits() = 1U;
            s32 anim = native::pmc_held_weapon_kind(w) + 0x30B6;
            native::ama_start_animation((s32)w, anim, 2);
            nm::view::WrestlerView(w).phase() = 3;
        } else {
            s32 stats = static_cast<s32>(P<void>(nm::view::WrestlerView(w).match_info()).a);
            s32 b80000 = nm::view::MatchInfoView(stats).ability_bits() & 0x80000;
            s32 anim = (b80000 != 0) ? 0x2F64 : 0x2F57;
            start_anim_and_advance(w, anim, 2);
        }
    };

    // Dispatch on phase.
    s32 step = nm::view::WrestlerView(w).phase();
    s32 scaled = step * 4;
    if ((u32)step < 6U) {
        switch (step) {
        case 0: {
            s32 flags82 = (s32)nm::view::WrestlerView(w).area_bits();
            if ((flags82 & 2) != 0) {
                s32 stats = static_cast<s32>(P<void>(nm::view::WrestlerView(w).match_info()).a);
                nm::view::WrestlerView(w).area_bits() = 1U;
                s32 bits34 = nm::view::MatchInfoView(stats).ability_bits();
                s32 anim_id = init_s1;
                if ((bits34 & 0x10000) != 0) {
                    anim_id = 0x2F5C;
                } else if ((bits34 & 0x80000) != 0) {
                    anim_id = 0x2F5F;
                } else {
                    s32 masked = bits34 & 0x78000;
                    if (masked == 0) {
                        anim_id = 0x2F5A;
                    } else {
                        s32 stamina = native::wh_effective_stamina((s32)w);
                        s32 low = (stamina < 0x80);
                        if (low != 0) {
                            anim_id = 0x2F5A;
                        } else {
                            s32 stats2 = static_cast<s32>(P<void>(nm::view::WrestlerView(w).match_info()).a);
                            s32 bits34_2 = nm::view::MatchInfoView(stats2).ability_bits();
                            if ((bits34_2 & 0x8000) != 0) {
                                anim_id = 0x2F5B;
                            }
                            if ((bits34_2 & 0x20000) != 0) {
                                anim_id = 0x2F5D;
                            }
                            s32 b40000 = bits34_2 & 0x40000;
                            if (b40000 != 0) {
                                anim_id = 0x2F5E;
                            }
                        }
                    }
                }
                native::ama_start_animation((s32)w, anim_id, 2);
                s32 wall = static_cast<s32>(P<void>(nm::view::WrestlerView(w).nearest_wall()).a);
                u32 side_mask = (u32)native::phys_wall_side_mask_for_direction(wall + 0x18);
                nm::view::WrestlerView(w).dive_side_mask() = (u16)side_mask;
                if ((s32)(side_mask & 0x300) != 0) {
                    nm::view::WrestlerView(w).zone_override() = nm::addr::arena_rope_exit_zone_a;
                }
                if (((s32)nm::view::WrestlerView(w).dive_side_mask() & 0xC00) != 0) {
                    nm::view::WrestlerView(w).zone_override() = nm::addr::arena_rope_exit_zone_b;
                }
                nm::view::WrestlerView(w).phase() = 3;
                break;
            }
            if ((flags82 & 0x400) != 0) {
                s32 flags84 = (s32)nm::view::WrestlerView(w).state_counter();
                nm::view::WrestlerView(w).area_bits() = 1U;
                s32 new_flags84 = flags84 | 0x40;
                nm::view::WrestlerView(w).state_counter() = (u16)new_flags84;
                native::ama_start_animation((s32)w, 0x3205, 0xE);
                if ((nm::view::WrestlerView(w).zone_index() & 1) != 0) {
                    nm::view::WrestlerView(w).dive_side_mask() = 0xC00U;
                    nm::view::WrestlerView(w).zone_override() = nm::addr::dive_zone_override_sides_b;
                } else {
                    nm::view::WrestlerView(w).dive_side_mask() = 0x300U;
                    nm::view::WrestlerView(w).zone_override() = nm::addr::dive_zone_override_sides_a;
                }
                nm::view::WrestlerView(w).phase() = 3;
                break;
            }
            s32 mask_33 = (s32)nm::view::WrestlerView(w).state_counter() & 0x33;
            if (mask_33 != 0) {
                s32 has_weapon = (s32)nm::view::WrestlerView(w).held_flags() & 1;
                if (has_weapon != 0) {
                    s32 obj_off = nm::view::WrestlerView(w).ladder() * 0xB4;
                    s32 obj_kind = nm::view::MatchObjectView(nm::addr::match_objects + static_cast<u32>(obj_off)).kind();
                    if (obj_kind == 0x19) {
                        native::cfg_release_held_object((s32)w, 0);
                    }
                }
            } else {
                s32 mask_c = (s32)nm::view::WrestlerView(w).state_counter() & 0xC;
                nm::view::WrestlerView(w).area_bits() = 2U;
                if ((mask_c != 0) || (native::gcf_may_enter_ring((s32)w) == 0)) {
                    native::cfg_release_held_object((s32)w, 0);
                }
            }
            s32 anim = native::cfg_pick_movement_file(arg0, 1, 0);
            native::ama_start_animation((s32)w, anim, 0);
            native::glc2_start_placement_slide((s32)w, 0, 0);
            nm::view::WrestlerView(w).phase() = nm::view::WrestlerView(w).phase() + 1;
            run_step_1();
            break;
        }
        case 1:
            run_step_1();
            break;
        case 2: {
            s32 side_mask = (s32)nm::view::WrestlerView(w).dive_side_mask();
            native::sh_keep_apart_from_others_masked((s32)w, side_mask, 0x40800000);
            native::eng_push_out_of_walls((s32)w, 0x40800000, 0, 0xFFFFE);
            s32 rem = (s32)nm::view::WrestlerView(w).anim_frames_left();
            if (rem <= 0) {
                s32 bit8 = (s32)nm::view::StepContextView(arg0).controls_held() & 8;
                s32 delta = 1;
                if (bit8 != 0) {
                    if (native::gcf_may_enter_ring((s32)w) != 0) {
                        s32 stats = static_cast<s32>(P<void>(nm::view::WrestlerView(w).match_info()).a);
                        nm::view::WrestlerView(w).area_bits() = 1U;
                        u32 bits = (u16)*P<u16>(P<void>(stats) + nm::field::MatchInfo::ability_bits);
                        s32 neg = -(s32)(bits & 1U);
                        delta = neg | 2;
                    } else {
                        delta = 1;
                    }
                }
                start_anim_and_advance(w, (s32)nm::view::WrestlerView(w).anim_file() + delta, 0);
            }
            break;
        }
        case 3: {
            s32 flags82 = (s32)nm::view::WrestlerView(w).area_bits();
            s32 bit200 = flags82 & 0x200;
            if ((flags82 & 0x3C3) != 0) {
                if (bit200 == 0) {
                    s32 side_mask = (s32)nm::view::WrestlerView(w).dive_side_mask();
                    native::sh_keep_apart_from_others_masked((s32)w, side_mask, 0x40800000);
                }
                s32 radius_bits = 0x41000000;
                s32 bit40 = (s32)nm::view::WrestlerView(w).state_counter() & 0x40;
                if (bit40 != 0) {
                    radius_bits = 0x40800000;
                }
                native::eng_push_out_of_walls((s32)w, radius_bits, 0, 0xFFFFE);
            } else {
            }
            if (native::maf_on_animation_ending(arg0, 0) != 0) {
                s32 flags8A = (s32)nm::view::WrestlerView(w).flags_8a();
                s32 cleared = flags8A & 0x7FFF;
                if ((flags8A & 0x8000) != 0) {
                    nm::view::WrestlerView(w).flags_8a() = (u16)cleared;
                    nm::view::WrestlerView(w).area_bits() = 4U;
                    nm::view::WrestlerView(w).y() = 0.0f;                } else {
                }
            }
            break;
        }
        case 4: {
            native::ama_start_animation((s32)w, 0x2E30, 2);
            s32 rem = (s32)nm::view::WrestlerView(w).anim_frames_left();
            s32 matched = 0;
            if (rem <= 0) {
                s32 stick = (s32)nm::view::StepContextView(arg0).controls_held() & 0xF00;
                s32 is_bit4 = (s32)nm::view::WrestlerView(w).state_counter() & 4;
                s32 tbl = ((s32)(is_bit4 == 0) * 6) + nm::addr::dive_contact_offset_table;
                s32 tries = 0;
                for (;;) {
                    s32 entry = (s32)*P<u16>(P<void>(tbl));
                    tries += 1;
                    if (stick == entry) {
                        matched = 1;
                        break;
                    }
                    s32 more = (tries < 3);
                    tbl += 2;
                    if (more == 0) {
                        break;
                    }
                }
                start_anim_and_advance(w, matched + 0x2E31, 1);
            }
            break;
        }
        case 5:
            native::maf_on_animation_ending(arg0, 0);
            break;
        }
    } else {
    }
}

// func_8011F4AC (draw_select_page_name)
// Draw the name of a wrestler-select page (or one of two fixed captions in menu context 12)
// into the box given by the row's layout, offset by (arg4, arg5). arg0 is the display-list cursor.
void otf_draw_select_page_name(P<s32> arg0, P<void> arg1, s32 arg3, s32 arg4, s32 arg5) {
    P<void> widget_data = nm::view::MenuRowView(arg1).style();
    u32 dl_cursor = *P<u32>(arg0.a);
    P<void> box = *P<P<void>>(widget_data + 4);

    s32 pic;
    if (native::ovl_menu_context() == 0xC) {
        if ((arg3 & 1) == 0) {
            pic = native::ui_text_id_picture(0xF1C9, 0x8230);
        } else {
            pic = native::ui_text_id_picture(0xF1CA, 0x8230);
        }
    } else {
        pic = native::tfs_menu_text_picture(native::roster_select_page_name_addr(arg3), 0x8230);
    }

    if (pic != 0) {
        s32 span_x0 = (s32)nm::view::ALEnvMixerView(box).dry_amount() + arg4;
        s32 span_y0 = (s32)nm::view::ALEnvMixerView(box).wet_amount() + arg5;
        s32 span_x1 = (s32)nm::view::ALEnvMixerView(box).ltgt() + arg4;
        s32 span_y1 = (s32)static_cast<s16>(nm::view::ALEnvMixerView(box).rratl()) + arg5;
        native::awa_load_shared_palette_dl(dl_cursor);
        s32 dl = static_cast<s32>(dl_cursor);
        dl_cursor += 8u;
        native::ui_write_grey_prim_colour(dl, 0, (s32)nm::view::MenuRowView(arg1).alpha());
        s32 span_w = native::qcs_narrow_span_to_width_native(P<void>(pic), span_x0, span_x1, 0xA0);
        native::rom_draw_menu_picture_in_span_dl(dl_cursor, P<void>(pic), span_x0, span_x1, span_y0, span_y1, 4, span_w);
    }
    *P<u32>(arg0.a) = dl_cursor;
}

// func_8011FDE8 (wrestler_state_154_155_through_ropes_running)
// Wrestler states 154/155: going through the ropes at a run. Phase 0 picks the animation and
// wall zone from the wall he is running at, phase 1 slides or turns into line, phase 2 plays the
// crossing and updates which area he is in.
void otf_wrestler_state_154_155_through_ropes_running(P<void> arg0) {
    P<void> w = P<void>(nm::view::StepContextView(arg0).his_record());

    // Phase 1: either a timed placement slide, or a turn toward the target heading over a few frames.
    auto run_step_1 = [&]() {
        s32 bit0 = (s32)nm::view::WrestlerView(w).state_counter() & 1;
        if (bit0 != 0) {
            if (native::chs_step_timed_slide((s32)w, 0) != 0) {
                s32 next_step = nm::view::WrestlerView(w).phase() + 1;
                nm::view::WrestlerView(w).phase() = next_step;
            }
        } else {
            s32 diff = native::math_angle_difference(nm::view::WrestlerView(w).slide_turn(), nm::view::WrestlerView(w).facing());
            s32 timer = (s32)nm::view::WrestlerView(w).flight_frames();
            s32 new_angle = native::math_add_angles(nm::view::WrestlerView(w).facing(), static_cast<s32>(LIFT_DIV(diff, timer)));
            u32 cur_timer = static_cast<u16>(nm::view::WrestlerView(w).flight_frames());
            nm::view::WrestlerView(w).facing() = new_angle;
            s32 next_timer = (s32)cur_timer - 1;
            nm::view::WrestlerView(w).flight_frames() = (s16)next_timer;
            if ((next_timer << 0x10) <= 0) {
                nm::view::WrestlerView(w).phase() = nm::view::WrestlerView(w).phase() + 1;
            }
            s32 zone = nm::view::WrestlerView(w).zone_override();
            if (zone != 0) {
                s32 bit2 = (s32)nm::view::WrestlerView(w).state_counter() & 2;
                if (bit2 == 0) {
                    native::eng_push_out_of_walls((s32)w, 0x40C00000, 0, 0x2E);
                }
            }
        }
    };

    // Phase 2: collision upkeep, switch area at the animation's crossing frame, finish at the end.
    s32 step = nm::view::WrestlerView(w).phase();
    s32 lt2 = (step < 2);
    if (step == 1) {
        run_step_1();
        return;
    }

    if (lt2 == 0) {
        if (step == 2) {
            if (nm::view::WrestlerView(w).zone_override() == 0) {
                s32 bit2 = (s32)nm::view::WrestlerView(w).state_counter() & 2;
                bool push = false;
                if (bit2 == 0) {
                    push = true;
                } else {
                    s32 frame_cur = (s32)nm::view::WrestlerView(w).anim_frame();
                    s32 early = (frame_cur < 0xD);
                    if (early == 0) {
                        push = true;
                    }
                }
                if (push) {
                    s32 side_mask = (s32)nm::view::WrestlerView(w).dive_side_mask();
                    native::sh_keep_apart_from_others_masked((s32)w, static_cast<s32>(side_mask), 0x40800000);
                    native::eng_push_out_of_walls((s32)w, 0x40000000, 0, 0x2E);
                }
            } else {
                s32 radius_bits = 0x40C00000;
                s32 bit2 = (s32)nm::view::WrestlerView(w).state_counter() & 2;
                if (bit2 != 0) {
                    radius_bits = 0x40000000;
                }
                native::eng_push_out_of_walls((s32)w, radius_bits, 0, 0x2E);
            }

            s32 cur_anim = (s32)nm::view::WrestlerView(w).anim_file();
            if (cur_anim == 0x2E4D) {
                if (!(nm::view::WrestlerView(w).anim_frame() < 0x11)) {
                    nm::view::WrestlerView(w).area_bits() = 1U;
                    cur_anim = (s32)nm::view::WrestlerView(w).anim_file();
                }
            }
            if (cur_anim == 0x2E4C) {
                if (!(nm::view::WrestlerView(w).anim_frame() < 0x15)) {
                    nm::view::WrestlerView(w).area_bits() = 4U;
                }
            }
            const s32 leap_slot = static_cast<s32>(nm::view::WrestlerView(w).slot());
            const bool was_table_leap = (cur_anim == 0x32DB) && native::table_leap_slot_active(leap_slot);
            const bool was_crowd_vault = native::crowd_anim_is_vault(native::crowd_anim_slot_kind(leap_slot));
            if (native::maf_on_animation_ending((s32)arg0, 0) != 0) {
                s32 flags8A = (s32)nm::view::WrestlerView(w).flags_8a();
                s32 cleared = flags8A & 0x7FFF;
                if (was_table_leap) {
                    native::table_leap_set_slot(leap_slot, false);
                    nm::view::WrestlerView(w).flags_8a() = (u16)cleared;
                    nm::view::WrestlerView(w).area_bits() = 0x40U;
                } else if (was_crowd_vault) {
                    const u32 vw = native::crowd_anim_slot_wall(leap_slot);
                    const bool landed_in_crowd = (vw != 0u)
                        ? ((nm::view::WallRecordView(vw).flags() & crowd_brawl::kWallBarricadeOuter) == 0u)
                        : crowd_brawl::is_in_crowd_area(nm::view::WrestlerView(w).x(), nm::view::WrestlerView(w).z());
                    native::crowd_slot_set_crowd_side(leap_slot, landed_in_crowd);
                    native::crowd_anim_set_slot(leap_slot, native::CrowdAnimKind::kNone);
                    nm::view::WrestlerView(w).zone_override() = 0;
                    nm::view::WrestlerView(w).flags_8a() = (u16)cleared;
                    nm::view::WrestlerView(w).area_bits() = 4U;
                    nm::view::WrestlerView(w).y() = 0.0f;
                    native::eng_push_out_of_walls((s32)w, 0x40000000, 0, 0xFFFFE);
                } else if ((flags8A & 0x8000) != 0) {
                    nm::view::WrestlerView(w).flags_8a() = (u16)cleared;
                    nm::view::WrestlerView(w).area_bits() = 4U;
                    nm::view::WrestlerView(w).y() = 0.0f;
                }
            }
        }
        return;
    }

    if (step != 0) {
        return;
    }

    // Phase 0: choose animation and zone by slide flag, wall kind and state (155 = inward).
    const s32 p0_slot_init = static_cast<s32>(nm::view::WrestlerView(w).slot());
    native::table_leap_set_slot(p0_slot_init, false);
    s32 anim_id;
    s32 anim_mode;
    const native::CrowdAnimKind crowd_vk = native::crowd_anim_slot_kind(p0_slot_init);
    const bool is_crowd_vault = native::crowd_anim_is_vault(crowd_vk);
    if (is_crowd_vault) {
        P<void> wall_bar = nm::view::WrestlerView(w).nearest_wall();
        const f32 nx = nm::view::WallRecordView(wall_bar).normal_x();
        const f32 nz = nm::view::WallRecordView(wall_bar).normal_z();
        const f32 ax = static_cast<f32>(nm::ref<s16>(wall_bar.a + 0u));
        const f32 az = static_cast<f32>(nm::ref<s16>(wall_bar.a + 4u));
        const f32 bx = static_cast<f32>(nm::ref<s16>(wall_bar.a + 6u));
        const f32 bz = static_cast<f32>(nm::ref<s16>(wall_bar.a + 10u));
        const f32 sdx = bx - ax, sdz = bz - az;
        const f32 sl2 = sdx * sdx + sdz * sdz;
        f32 t_seg = (sl2 > 1e-3f) ? (((nm::view::WrestlerView(w).x() - ax) * sdx + (nm::view::WrestlerView(w).z() - az) * sdz) / sl2) : 0.5f;
        if (t_seg < 0.20f) t_seg = 0.20f;
        if (t_seg > 0.80f) t_seg = 0.80f;
        const f32 px = ax + sdx * t_seg;
        const f32 pz = az + sdz * t_seg;
        // Standing (0x2F5B: hands plant on rail at Z=-38u, legs swing over at Z=-47u, lands at Z=-130u) -> start 30u before rail face.
        // Running  (0x32E6: left hand plants at Z=-75u, hurdle clears at Z=-75u, lands at Z=-168u) -> start 56u before rail face.
        const bool is_run_vault = (crowd_vk == native::CrowdAnimKind::kVaultRun);
        const f32 approach_d = is_run_vault ? 56.0f : 30.0f;
        const f32 start_x = px + nx * approach_d;
        const f32 start_z = pz + nz * approach_d;
        nm::view::WrestlerView(w).x() = start_x;
        nm::view::WrestlerView(w).z() = start_z;
        // When climbing FROM ringside INTO the crowd, aim squarely into the open corner pocket so the climber
        // also avoids front-row spectators; when climbing back to ringside, cross perpendicular to the rail.
        const bool entering_crowd = (nm::view::WallRecordView(wall_bar).flags() & crowd_brawl::kWallBarricadeOuter) == 0u;
        s32 vault_ang;
        if (entering_crowd) {
            f32 land_x = 0.0f, land_z = 0.0f;
            crowd_brawl::corner_landing_target(px, pz, land_x, land_z);
            vault_ang = native::math_angle_of_vector(land_x - start_x, land_z - start_z);
        } else {
            vault_ang = native::math_angle_of_vector(-nx, -nz);
        }
        nm::view::WrestlerView(w).facing() = vault_ang;
        nm::view::WrestlerView(w).slide_turn() = vault_ang;
        nm::view::WrestlerView(w).flight_frames() = 1;
        nm::view::WrestlerView(w).zone_override() = (s32)LIFT_BASE(arena_zone_plane, nm::addr::arena_zone_plane_default, nm::addr::arena_zone_plane_default);
        nm::view::WrestlerView(w).area_bits() = 4U;
        nm::view::WrestlerView(w).state_counter() = (u16)(nm::view::WrestlerView(w).state_counter() | 2);
        anim_id = is_run_vault ? 0x32E6 : 0x2F5B;
        anim_mode = 2;
    } else if (((s32)nm::view::WrestlerView(w).state_counter() & 1) != 0) {
        s32 new_flags82 = (s32)nm::view::WrestlerView(w).area_bits() | 2;
        nm::view::WrestlerView(w).area_bits() = (u16)new_flags82;
        native::glc2_start_placement_slide((s32)w, 0, 0);
        P<void> wall = nm::view::WrestlerView(w).nearest_wall();
        u32 side_mask = (u32)native::phys_wall_side_mask_for_direction(static_cast<s32>((wall + 0x18).a));
        nm::view::WrestlerView(w).dive_side_mask() = (u16)side_mask;
        if ((s32)(side_mask & 0x300) != 0) {
            nm::view::WrestlerView(w).zone_override() = nm::addr::arena_rope_exit_zone_a;
        }
        if (((s32)nm::view::WrestlerView(w).dive_side_mask() & 0xC00) != 0) {
            nm::view::WrestlerView(w).zone_override() = nm::addr::arena_rope_exit_zone_b;
        }
        anim_id = (nm::view::WrestlerView(w).state() == 0x9B) ? 0x2E51 : 0x2E4F;
        anim_mode = 2;
    } else {
        P<void> wall0 = nm::view::WrestlerView(w).nearest_wall();
        nm::view::WrestlerView(w).flight_frames() = 3;
        u32 side_mask = (u32)native::phys_wall_side_mask_for_direction(static_cast<s32>((wall0 + 0x18).a));
        P<void> wall1 = nm::view::WrestlerView(w).nearest_wall();
        nm::view::WrestlerView(w).dive_side_mask() = (u16)side_mask;
        if (((s32)nm::view::WallRecordView(wall1).kind() & 0x30E8) != 0) {
            if (nm::view::WrestlerView(w).state() == 0x9B) {
                s32 kind = (s32)static_cast<s16>(nm::view::WallRecordView(wall1).wall_number());
                if (kind == 0xA6) {
                    nm::view::WrestlerView(w).area_bits() = 0x80U;
                    nm::view::WrestlerView(w).zone_override() = nm::addr::rom_label_preview;
                } else if ((u32)((kind - 0xC4) & 0xFFFF) < 4U) {
                    P<void> wall2 = nm::view::WrestlerView(w).nearest_wall();
                    nm::view::WrestlerView(w).area_bits() = 0x200U;
                    s32 kind2 = (s32)static_cast<s16>(nm::view::WallRecordView(wall2).wall_number());
                    if (((kind2 == 0xC4) | (s32)(kind2 == 0xC6)) != 0) {
                        nm::view::WrestlerView(w).zone_override() = nm::addr::arena_zone_c6d8;
                    } else {
                        nm::view::WrestlerView(w).zone_override() = nm::addr::arena_zone_c658;
                    }
                } else if ((u32)((kind - 0x9C) & 0xFFFF) < 4U) {
                    nm::view::WrestlerView(w).area_bits() = 0x100U;
                    if (((s32)nm::view::WrestlerView(w).dive_side_mask() & 0x300) != 0) {
                        nm::view::WrestlerView(w).zone_override() = nm::addr::arena_zone_b784;
                    }
                    s32 c00 = (s32)nm::view::WrestlerView(w).dive_side_mask() & 0xC00;
                    if (c00 != 0) {
                        nm::view::WrestlerView(w).zone_override() = nm::addr::arena_zone_b804;
                    }
                } else {
                    nm::view::WrestlerView(w).area_bits() = 0x40U;
                    if (((s32)nm::view::WrestlerView(w).dive_side_mask() & 0x300) != 0) {
                        const u32 t2_t28 = native::arena_table2_zone_t28();
                        const s32 wsum_x = static_cast<s32>(nm::ref<s16>(wall1.a + 0u)) + static_cast<s32>(nm::ref<s16>(wall1.a + 6u));
                        nm::view::WrestlerView(w).zone_override() = (t2_t28 != 0u && wsum_x >= 0)
                            ? (s32)t2_t28
                            : (s32)LIFT_BASE(arena_zone_t28, nm::addr::arena_zone_t28_default, nm::addr::arena_zone_t28_default);
                    }
                    if (((s32)nm::view::WrestlerView(w).dive_side_mask() & 0xC00) != 0) {
                        nm::view::WrestlerView(w).zone_override() = (s32)LIFT_BASE(arena_zone_t30, nm::addr::arena_zone_t30_default, nm::addr::arena_zone_t30_default);
                    }
                    s32 has_weapon = (s32)nm::view::WrestlerView(w).held_flags() & 1;
                    if (has_weapon != 0) {
                        s32 obj_off = nm::view::WrestlerView(w).ladder() * 0xB4;
                        s32 obj_kind = nm::view::MatchObjectView(nm::addr::match_objects + static_cast<u32>(obj_off)).kind();
                        if (obj_kind == 0x19) {
                            native::cfg_release_held_object((s32)w, 0);
                        }
                    }
                }
                anim_id = 0x32DA;
            } else {
                s32 flags84 = (s32)nm::view::WrestlerView(w).state_counter();
                s32 flags82 = (s32)nm::view::WrestlerView(w).area_bits();
                nm::view::WrestlerView(w).state_counter() = (u16)(flags84 | 2);
                bool table_to_table = false;
                if ((flags82 & 0x40) != 0) {
                    nm::view::WrestlerView(w).zone_override() = (s32)LIFT_BASE(arena_zone_plane, nm::addr::arena_zone_plane_default, nm::addr::arena_zone_plane_default);
                    if (native::arena_table2_rec_top() != 0u) {
                        const f32 wx = nm::view::WrestlerView(w).x();
                        const s32 c0x = static_cast<s32>(nm::ref<s16>(wall1.a + 0u));
                        const s32 c1x = static_cast<s32>(nm::ref<s16>(wall1.a + 6u));
                        const s32 wall_mid_x = (c0x + c1x) / 2;
                        // Trigger the native same-height table-to-table leap ONLY on the inner edge facing
                        // the OTHER intact announce table; front/back/outer edges stay 100% stock floor leaps.
                        const bool is_side_wall = (c0x == c1x || ((c0x - c1x) >= -16 && (c0x - c1x) <= 16));
                        const f32 split_x = native::hiac_table_split_x();
                        const f32 t1_hi = static_cast<f32>(nm::consts::AnnounceTables::kTable1ColX + nm::consts::AnnounceTables::kColHalfWidth);
                        const f32 t2_lo = static_cast<f32>(native::hiac_table2_col_x() - nm::consts::AnnounceTables::kColHalfWidth);
                        if (is_side_wall && wx < split_x && static_cast<f32>(wall_mid_x) > t1_hi - 40.0f && static_cast<f32>(wall_mid_x) < split_x + 12.0f && native::table2_is_intact()) {
                            table_to_table = true;
                        } else if (is_side_wall && wx >= split_x && static_cast<f32>(wall_mid_x) > split_x - 12.0f && static_cast<f32>(wall_mid_x) < t2_lo + 40.0f && (((s32)nm::backstage_intact_bits() & 4) != 0)) {
                            table_to_table = true;
                        }
                    }
                }
                const s32 p0_slot = static_cast<s32>(nm::view::WrestlerView(w).slot());
                if (table_to_table) {
                    native::table_leap_set_slot(p0_slot, true);
                    nm::view::WrestlerView(w).area_bits() = 0x40U;
                } else {
                    native::table_leap_set_slot(p0_slot, false);
                    nm::view::WrestlerView(w).area_bits() = 4U;
                }
                anim_id = 0x32DB;
            }
        } else {
            if ((s32)(side_mask & 0x300) != 0) {
                nm::view::WrestlerView(w).zone_override() = nm::addr::dive_zone_override_sides_a;
            }
            if (((s32)nm::view::WrestlerView(w).dive_side_mask() & 0xC00) != 0) {
                nm::view::WrestlerView(w).zone_override() = nm::addr::dive_zone_override_sides_b;
            }
            s32 new_flags82;
            if (nm::view::WrestlerView(w).state() == 0x9B) {
                anim_id = 0x2E4D;
                new_flags82 = ((s32)nm::view::WrestlerView(w).area_bits() & 0xFFFB) | 3;
            } else {
                anim_id = 0x2E4C;
                new_flags82 = ((s32)nm::view::WrestlerView(w).area_bits() & 0xFFFE) | 6;
            }
            nm::view::WrestlerView(w).area_bits() = (u16)new_flags82;
        }
        anim_mode = 3;
    }

    native::ama_start_animation((s32)w, anim_id, anim_mode);
    // Stock 0x32DB / 0x2F5B / 0x32E6 end_level defaults to floor-drop or ring-entry; keep end_level=0 for
    // table-to-table leaps (y=90, area_bits=0x40) and crowd barricade climbs (y=0, area_bits=4).
    if ((anim_id == 0x32DB && native::table_leap_slot_active(static_cast<s32>(nm::view::WrestlerView(w).slot()))) || is_crowd_vault) {
        nm::view::WrestlerView(w).end_level() = 0u;
    }
    s32 next_step = nm::view::WrestlerView(w).phase() + 1;
    nm::view::WrestlerView(w).phase() = next_step;
    run_step_1();
}

// func_801213A0 (select_pick_rename_stable)
// Select-screen handler for renaming a stable. After a confirmed pick, starts name entry for the
// stable in the selected box. Otherwise A confirms, B backs out; returns 1 when nothing happened.
s32 otf_select_pick_rename_stable(P<void> arg0) {
    if (nm::select_confirmed() == 1) {
        s32 stable_id = native::editor_box_page_id(nm::select_box());
        if (stable_id >= 0 && stable_id < 12) {
            native::menu_start_name_entry(nm::addr::stable_name_entry_prompt_b, static_cast<s32>((stable_id * 0x38) + (s32)LIFT_BASE(roster_pages_tab, nm::addr::roster_pages_table, nm::addr::roster_pages_table_name)), 1, 0xE, 0xA);
        } else {
            native::menu_start_name_entry(nm::addr::stable_name_entry_prompt_b, static_cast<s32>(LIFT_BASE(roster_pages_tab, nm::addr::roster_pages_table, nm::addr::roster_pages_table_name)), 1, 0xE, 0xA);
        }
        nm::superstar_select_next_page() = (s32)(arg0 + 0x5C);
        nm::superstar_select_back_page() = 0;
        nm::superstar_select_step() = 3;
        return 0;
    }

    s32 pressed = (s32)nm::view::StableRenameRecView(arg0).we();
    s32 confirm = pressed & 0x8000;
    if (confirm != 0) {
        native::menu_play_sound_panned(0x402, 0x80);
        nm::select_confirmed() = 1;
        return 0;
    }

    s32 cancel = pressed & 0x4000;
    if (cancel == 0) {
        return 1;
    }

    native::menu_play_sound_panned(0x403, 0x80);
    s32 cur_page = nm::view::StableRenameRecView(arg0).w18();
    s32 back_page = *P<s32>(P<void>(cur_page) + 4);
    nm::superstar_select_next_page() = 0;
    nm::superstar_select_step() = 3;
    nm::superstar_select_back_page() = back_page;
    return 0;
}

// func_801221C4 (make_select_box_title)
// Create or update the title strip above a select box: the stable name (or a formatted
// "box n" header) with left/right arrows. Bits of arg3 choose fade-out (4), build (default),
// and the direction of the slide (2, 8, 0x10).
void otf_make_select_box_title(s32 arg0, s32 arg1, s32 arg2, s32 arg3) {
    u8 title_buf[0x40];

    // Widget ids and the stable shown in this box.
    s32 is_alt = arg2 & 0xFF;
    s32 title_widget = (is_alt != 0) ? 0x39 : 0x3A;
    s32 stable_id = native::editor_box_page_id(arg0);
    s32 arrow_widget = (-(is_alt == 0) & 0x3F) | 0x3D;

    // Title text: formatted header for an empty box / custom Edit Superstar page, otherwise the stable's logical page name.
    if (stable_id == -5 || stable_id == -6) {
        const char* txt = (stable_id == -5) ? "NO MERCY PLUS 1" : "NO MERCY PLUS 2";
        std::strncpy(reinterpret_cast<char*>(title_buf), txt, sizeof(title_buf) - 1);
        title_buf[sizeof(title_buf) - 1] = 0;
    } else if (stable_id == -3 || stable_id == -4) {
        s32 box_num = (stable_id == -3) ? 1 : 2;
        native::eng_format_string_host(title_buf, sizeof(title_buf), nm::addr::fmt_title_card_header, box_num, arg3);
    } else if (stable_id < 0) {
        s32 box_num = (arg0 != 0) ? 2 : 1;
        native::eng_format_string_host(title_buf, sizeof(title_buf), nm::addr::fmt_title_card_header, box_num, arg3);
    } else {
        native::editor_box_page_title(stable_id, reinterpret_cast<char*>(title_buf), sizeof(title_buf));
    }

    // Fade the existing widgets out, or build the title text and both arrows.
    s32 tail_widget;
    s32 tail_cmd;
    s32 tail_val;
    if (arg3 & 4) {
        native::gwm_menu_widget_command(0, title_widget, 0x12, 5, 0, 0);
        native::gwm_menu_widget_command(1, arrow_widget, 0x12, 5, 0, 0);
        tail_widget = arrow_widget + 1;
        tail_cmd = 0x12;
        tail_val = 5;
    } else {
        native::gwm_make_text_widget_host(0, title_widget, 0x58, 0x4B, 8, 0xC, title_buf, 0x1025, -1, -1);
        native::gwm_menu_widget_command(0, title_widget, 8, -0x6E00E0, 0, 0);
        native::gwm_menu_widget_command(0, title_widget, 0x10, 0xA, 0, 0);
        native::gla_make_picture_widget(1, arrow_widget, 0x1C, 0x4B, 0x10, 0x10, 0x49EC, 0x49EB, -1, -1, 0);
        s32 right_arrow = arrow_widget + 1;
        native::gla_make_picture_widget(1, right_arrow, 0x94, 0x4B, 0x10, 0x10, 0x49EE, 0x49ED, -1, -1, 0);
        native::gwm_menu_widget_command(1, arrow_widget, 0x10, 0xA, 0, 0);
        tail_widget = right_arrow;
        tail_cmd = 0x10;
        tail_val = 0xA;
    }
    native::gwm_menu_widget_command(1, tail_widget, tail_cmd, tail_val, 0, 0);

    // Optional slide: glide out by the offset, or place offset and glide back in.
    s32 slide_dx = -((arg3 & 8) != 0) & 0x64;
    if (arg3 & 0x10) {
        slide_dx = -0x64;
    }
    if (slide_dx != 0) {
        if (arg3 & 4) {
            f32 glide_y = (f32)0x4B;
            native::gwm_widget_glide_to(0, title_widget, 5, (f32)(0x58 - slide_dx), glide_y, 0);
            native::gwm_widget_glide_to(1, arrow_widget, 5, (f32)(0x58 - (slide_dx + 0x3C)), glide_y, 0);
            native::gwm_widget_glide_to(1, arrow_widget + 1, 5, (f32)(0x58 - (slide_dx - 0x3C)), glide_y, 0);
        }
        if (arg3 & 2) {
            f32 x0 = (f32)0x58;
            f32 y0 = (f32)0x4B;
            f32 dxf = (f32)slide_dx;
            s32 tx0 = LIFT_TRUNC_W_S(x0 + dxf);
            native::gwm_menu_widget_command(0, title_widget, 2, tx0, LIFT_TRUNC_W_S(y0), 0);
            native::gwm_widget_glide_to(0, title_widget, 5, x0, y0, 0);

            f32 x1 = (f32)0x1C;
            s32 tx1 = LIFT_TRUNC_W_S(x1 + dxf);
            native::gwm_menu_widget_command(1, arrow_widget, 2, tx1, LIFT_TRUNC_W_S(y0), 0);
            native::gwm_widget_glide_to(1, arrow_widget, 5, x1, y0, 0);

            s32 right_arrow = arrow_widget + 1;
            f32 x2 = (f32)0x94;
            s32 tx2 = LIFT_TRUNC_W_S(x2 + dxf);
            native::gwm_menu_widget_command(1, right_arrow, 2, tx2, LIFT_TRUNC_W_S(y0), 0);
            native::gwm_widget_glide_to(1, right_arrow, 5, x2, y0, 0);
        }
    }
}

// func_8012CB8C (push_out_of_walls_worker)
// Core wall collision for a wrestler. Builds a bounding sphere from his position or selected
// body points (arg8 mask), finds the nearest one or two walls it penetrates in his zone's wall
// lists, and, when arg9 is set, pushes him (and carried men arg1/arg2, extra points arg5/arg6)
// back out by the depth divided by arg3. Returns the side bits (0xF00) of the walls hit.
s32 otf_push_out_of_walls_worker(P<void> arg0, s32 arg1, s32 arg2, f32 arg3,
    P<void> arg4, s32 arg5, s32 arg6, u16 arg7, s32 arg8, s32 arg9) {
    nm::Vec3f bbox_min{};
    nm::Vec3f bbox_max{};
    nm::Vec3f center{};
    nm::Vec3f push_d{0.0f, 0.0f, 0.0f};
    f32 hit_depth = 0.0f;
    s32 carried_a = arg1;
    s32 carried_b = arg2;

    // Collision is skipped entirely until the match start flag 0x10 is set.
    u32 side_filter = arg7;
    s32 start_flags = (s32)nm::match_start_flags();
    if ((start_flags & 0x10) == 0) {
        return 0;
    }
    // Hell in a Cell: bypass ground-level arena/cell walls while climbing, fighting on the roof, or falling.
    if (native::hiac_skip_stock_walls(arg0.a)) {
        return 0;
    }

    // Sphere centre and radius: apron position, cage-wall body point, or a box around body points.
    f32 radius;
    s32 mode_bits = nm::view::WrestlerView(arg0).flags_80_word() & 3;
    if (mode_bits == 2) {
        center.x = nm::view::WrestlerView(arg0).x();
        center.y = nm::view::WrestlerView(arg0).y();
        center.z = nm::view::WrestlerView(arg0).z();
        center.y = (f32)((f64)center.y + *P<f64>(nm::addr::f64_center_y_offset));
        radius = 30.0f;
        if (((s32)nm::view::WrestlerView(arg0).flags_8a() & 0x800) != 0) {
            s32 dir60 = nm::view::WrestlerView(arg0).zone_index();
            if (dir60 == 0 || dir60 == 2) {
                center.x = nm::view::WrestlerView(arg0).body_x();
            } else if (dir60 == 1 || dir60 == 3) {
                center.z = nm::view::WrestlerView(arg0).body_z();
            }
        }
    } else if (((s32)nm::view::WrestlerView(arg0).area_bits() & 0x400) != 0) {
        center.x = nm::view::WrestlerView(arg0).body_x();
        center.y = nm::view::WrestlerView(arg0).body_y();
        center.z = nm::view::WrestlerView(arg0).body_z();
        radius = 30.0f;
    } else {
        bbox_min.x = nm::view::WrestlerView(arg0).body_x();
        bbox_min.y = nm::view::WrestlerView(arg0).body_y();
        bbox_min.z = nm::view::WrestlerView(arg0).body_z();
        bbox_max.x = nm::view::WrestlerView(arg0).body_x();
        bbox_max.y = nm::view::WrestlerView(arg0).body_y();
        bbox_max.z = nm::view::WrestlerView(arg0).body_z();

        s32 pad_bit = arg8 & 2;
        if (pad_bit != 0) {
            f64 pad = *P<f64>(nm::addr::f64_wall_pad_margin);
            bbox_max.x = (f32)((f64)bbox_max.x + pad);
            bbox_min.x = (f32)((f64)bbox_min.x - pad);
            bbox_min.y = (f32)((f64)bbox_min.y - pad);
            bbox_max.y = (f32)((f64)bbox_max.y + pad);
            bbox_min.z = (f32)((f64)bbox_min.z - pad);
            bbox_max.z = (f32)((f64)bbox_max.z + pad);
        }

        s32 bit = 4;
        const auto w = nm::view::WrestlerView(arg0);
        for (s32 i = 2; i < 0x14; i += 1, bit *= 2) {
            if ((arg8 & bit) != 0) {
                const u32 pt_idx = static_cast<u32>((i - 1) * 3);
                f32 px0 = w.body_pt(pt_idx + 0u);
                if (px0 < bbox_min.x) {
                    bbox_min.x = px0;
                }
                f32 px1 = w.body_pt(pt_idx + 0u);
                if (bbox_max.x < px1) {
                    bbox_max.x = px1;
                }
                f32 py0 = w.body_pt(pt_idx + 1u);
                if (py0 < bbox_min.y) {
                    bbox_min.y = py0;
                }
                f32 py1 = w.body_pt(pt_idx + 1u);
                if (bbox_max.y < py1) {
                    bbox_max.y = py1;
                }
                f32 pz0 = w.body_pt(pt_idx + 2u);
                if (pz0 < bbox_min.z) {
                    bbox_min.z = pz0;
                }
                f32 pz1 = w.body_pt(pt_idx + 2u);
                if (bbox_max.z < pz1) {
                    bbox_max.z = pz1;
                }
            }
        }

        f64 half = *P<f64>(nm::addr::f64_wall_half_extent);
        radius = (f32)((f64)(bbox_max.z - bbox_min.z) * half);
        f32 half_x = (f32)((f64)(bbox_max.x - bbox_min.x) * half);
        center.x = (f32)((f64)(bbox_min.x + bbox_max.x) * half);
        center.y = (f32)((f64)(bbox_min.y + bbox_max.y) * half);
        center.z = (f32)((f64)(bbox_min.z + bbox_max.z) * half);
        if (radius < half_x) {
            radius = half_x;
        }
        if (((s32)nm::view::WrestlerView(arg0).area_bits() & 0x340) != 0) {
            radius = 30.0f;
        }
        s32 state_id = nm::view::WrestlerView(arg0).state();
        if (state_id == 0x49) {
            s32 sub_step = nm::view::WrestlerView(arg0).phase();
            if (sub_step == 1) {
                radius = 30.0f;
            }
        }
        center.y = (f32)((f64)nm::view::WrestlerView(arg0).y() + nm::ref<f64>(nm::addr::row_effect_piece_kind_tables));
    }

    // Pick the wall list for where the wrestler is, unless a zone override is set.
    s32 zone_list = nm::view::WrestlerView(arg0).zone_override();
    if (zone_list == 0) {
        s32 flags82 = (s32)nm::view::WrestlerView(arg0).area_bits();
        s32 bit2 = flags82 & 2;
        if ((flags82 & 1) != 0) {
            zone_list = nm::addr::arena_ring_wall_list;
        } else if (bit2 != 0) {
            s32 off = nm::view::WrestlerView(arg0).zone_index() * 4;
            zone_list = *P<s32>(nm::addr::wall_list_by_zone_a + static_cast<u32>(off));
        } else if ((flags82 & 4) != 0) {
            s32 area = nm::match_area();
            s32 is_ring_area = (area < 0xA);
            s32 row = (is_ring_area == 0) ? (area - 9) : 0;
            s32 quad = native::math_quadrant_of_vector(P<void>((s32)(arg0 + 0x120)));
            s32 row_base = (row * 0x10) + (s32)LIFT_BASE(arena_zone_table, nm::addr::ring_zone_table, nm::addr::ring_zone_table);
            s32 entry_ptr = (quad * 4) + row_base;
            zone_list = *P<s32>(P<void>(entry_ptr));
        } else {
            s32 bit80 = flags82 & 0x80;
            if ((flags82 & 0x40) != 0) {
                const u32 t2_top = native::arena_table2_zone_top();
                zone_list = (t2_top != 0u && nm::view::WrestlerView(arg0).x() >= 0.0f)
                    ? (s32)t2_top
                    : (s32)LIFT_BASE(arena_zone_top, nm::addr::arena_zone_top_default, nm::addr::arena_zone_top_default);
            } else {
                s32 bit100 = flags82 & 0x100;
                if (bit80 != 0) {
                    zone_list = nm::addr::arena_backstage_wall_list_a;
                } else {
                    s32 bit400 = flags82 & 0x400;
                    if (bit100 != 0) {
                        zone_list = nm::addr::arena_backstage_wall_list_b;
                    } else {
                        if (bit400 != 0) {
                            s32 quad = native::math_quadrant_of_vector(P<void>((s32)(arg0 + 0x120)));
                            s32 off = quad * 4;
                            zone_list = *P<s32>(nm::addr::wall_list_by_zone_b + static_cast<u32>(off));
                        } else {
                            zone_list = nm::addr::arena_backstage_wall_list_c;
                        }
                    }
                }
            }
        }
    }

    // Pass 1: nearest penetrated wall. Pass 2 (after applying it): the next nearest other wall.
    // Native In-Crowd Fighting: enforce strict side-of-barricade ownership so grapples, suplexes, and throws
    // near the 34u-thick barricade can NEVER flip to the opposite barricade face or tunnel over top_y=100.
    const s32 w_slot = static_cast<s32>(nm::view::WrestlerView(arg0).slot());
    const u16 w_ab = static_cast<u16>(nm::view::WrestlerView(arg0).area_bits());
    const bool crowd_side_filter = native::arena_crowd_brawl_active() &&
                                   ((w_ab & 4u) != 0u) && ((w_ab & 1u) == 0u) &&
                                   (native::crowd_anim_slot_kind(w_slot) == native::CrowdAnimKind::kNone);
    const bool w_on_crowd = crowd_side_filter ? native::crowd_slot_on_crowd_side(w_slot) : false;
    auto is_inner_bar = [](u16 wfl) -> bool {
        return ((wfl & 0x1020u) == 0x1020u) && ((wfl & crowd_brawl::kWallBarricadeOuter) == 0u);
    };
    auto is_outer_bar = [](u16 wfl) -> bool {
        return (wfl & crowd_brawl::kWallBarricadeOuter) != 0u;
    };
    const bool hiac_side_filter = native::hiac_is_active();
    auto skip_wall_for_side = [&](s32 wall) -> bool {
        if (hiac_side_filter) {
            const u16 wid = nm::view::WallRecordView(static_cast<u32>(wall)).wall_number();
            if (native::hiac_should_skip_wall(w_slot, wid)) return true;
        }
        if (!crowd_side_filter) return false;
        const u16 wfl = nm::view::WallRecordView(static_cast<u32>(wall)).flags();
        if (!w_on_crowd) {
            return is_outer_bar(wfl) || ((wfl & crowd_brawl::kWallCrowdPeople) != 0u);
        }
        return is_inner_bar(wfl);
    };
    auto collide_wall_owned = [&](s32 wall, const nm::Vec3f& pt, f32 rad, f32& out_pen, bool& out_deep_bar) -> s32 {
        out_deep_bar = false;
        const u32 wu = static_cast<u32>(wall);
        const u16 wfl = nm::view::WallRecordView(wu).flags();
        const bool owned_bar = crowd_side_filter && (w_on_crowd ? is_outer_bar(wfl) : is_inner_bar(wfl));
        if (!owned_bar) {
            return native::phys_collide_with_wall_records_vec(wall, pt, rad, out_pen);
        }
        // Owned barricade segment collision (inner face for ringside, outer face for crowd):
        // Use true 2D segment distance + exact barricade polygon containment so approaching convex/concave
        // barricade corners NEVER triggers false negative-projection teleports against neighboring or
        // perpendicular segments (e.g. south back wall firing while walking near the SE/SW corner), while
        // still recovering immediately if a grapple/suplex carries a wrestler across to the wrong side.
        if (pt.y < -20.0f || pt.y > 240.0f) return 0;
        const nm::Vec3f normal = native::math_read_vec3(wu + 0x18u);
        const nm::Vec3f c0 = native::math_short_vec_to_float_native(P<void>(wu));
        const nm::Vec3f c1 = native::math_short_vec_to_float_native(P<void>(wu + 0x6u));
        const f32 dx = c1.x - c0.x;
        const f32 dz = c1.z - c0.z;
        const f32 dd = dx * dx + dz * dz;
        const f32 t_raw = (dd > 1e-3f) ? (((pt.x - c0.x) * dx + (pt.z - c0.z) * dz) / dd) : 0.0f;
        const f32 t_clamp = (t_raw < 0.0f) ? 0.0f : ((t_raw > 1.0f) ? 1.0f : t_raw);
        const f32 qx = c0.x + dx * t_clamp;
        const f32 qz = c0.z + dz * t_clamp;
        const f32 dist_seg = std::sqrt((pt.x - qx) * (pt.x - qx) + (pt.z - qz) * (pt.z - qz));
        const f32 proj = (pt.x - c0.x) * normal.x + (pt.z - c0.z) * normal.z;
        const bool wrong_side = native::arena_point_on_wrong_side_of_barricade(pt.x, pt.z, w_on_crowd);
        if (!wrong_side) {
            // Legitimately on owned side: collide smoothly with front face only when sphere touches segment.
            if (proj < 0.0f || dist_seg >= rad) return 0;
            const f32 pen = (t_raw >= 0.0f && t_raw <= 1.0f) ? (rad - proj) : (rad - dist_seg);
            if (pen <= 0.0f) return 0;
            out_pen = pen;
            out_deep_bar = false;
            return 1;
        }
        // Crossed to the wrong side of the barricade (grapple/suplex tunnel): push straight back across
        // the nearest owned barricade segment immediately (eff_soft = 1.0).
        if (proj >= rad || proj < -180.0f || dist_seg >= 180.0f) return 0;
        if (!(t_raw >= -0.15f && t_raw <= 1.15f) && dist_seg >= rad + 24.0f) return 0;
        out_pen = (proj < 0.0f) ? (rad + dist_seg) : (rad - proj);
        out_deep_bar = true;
        return 1;
    };

    s32 hit_mask = 0;
    s32 best1 = 0;
    s32 best2 = 0;
    bool best1_deep_bar = false;
    bool best2_deep_bar = false;

    // Round 8 Item #4: When a wrestler inside the Hell in a Cell is executing a ring exit/slide/entry
    // animation (states 0x6E, 0x6F, 0x70, 0x9A, 0x9B) that sets zone_override to stock rope planes,
    // ALSO scan the active HIAC inner walls from arena_zone_table so large outward root motion
    // (e.g. 0x2E4C running slide-out) physically stops at closed Cell walls instead of clipping outside!
    const bool hiac_check_inner_override =
        hiac_side_filter && (nm::view::WrestlerView(arg0).zone_override() != 0) &&
        !native::hiac_slot_is_outside_cell(w_slot) && !native::hiac_slot_is_on_roof(w_slot);
    auto scan_hiac_inner_extra = [&](const nm::Vec3f& test_pt, s32 exclude_wall,
                                     s32& io_best, f32& io_best_dist, bool& io_deep) {
        if (!hiac_check_inner_override) return;
        const s32 quad = native::math_quadrant_of_vector(P<void>((s32)(arg0 + 0x120)));
        const s32 row_base = (s32)LIFT_BASE(arena_zone_table, nm::addr::ring_zone_table, nm::addr::ring_zone_table);
        s32 zl = *P<s32>(P<void>(row_base + quad * 4));
        if (zl == 0) return;
        P<void> sp = *P<P<void>>(P<void>(zl));
        while (sp.a != 0) {
            s32 wrec = *P<s32>(sp);
            for (;;) {
                const u16 wid = nm::view::WallRecordView(static_cast<u32>(wrec)).wall_number();
                const bool is_hiac_inner =
                    (wid >= native::kHiacWallIdBase && wid < native::kHiacWallIdOuterBase) ||
                    (wid >= native::kHiacWallIdSideInBase && wid < native::kHiacWallIdSideOutBase);
                if (is_hiac_inner && wrec != exclude_wall && !skip_wall_for_side(wrec)) {
                    f32 pen = 0.0f;
                    if (native::phys_collide_with_wall_records_vec(wrec, test_pt, std::max(radius, 34.0f), pen) != 0) {
                        if (pen < io_best_dist) {
                            io_best_dist = pen;
                            io_best = wrec;
                            io_deep = true;
                        }
                    }
                }
                s32 lw = nm::view::PairWordView(sp).second();
                if (wrec == lw) break;
                wrec = *P<s32>(P<void>(wrec) + 0x2C);
            }
            zl += 4;
            sp = *P<P<void>>(P<void>(zl));
        }
    };

    s32 zone_head = zone_list;
    f32 best1_dist = 10000.0f;
    P<void> span1 = *P<P<void>>(P<void>(zone_list));
    while (span1.a != 0) {
        s32 wall = *P<s32>(span1);
        for (;;) {
            if (!skip_wall_for_side(wall)) {
                bool deep_bar = false;
                if (collide_wall_owned(wall, center, radius, hit_depth, deep_bar) != 0) {
                    if (hit_depth < best1_dist) {
                        best1_dist = hit_depth;
                        best1 = wall;
                        best1_deep_bar = deep_bar;
                    }
                }
            }
            s32 last_wall = nm::view::PairWordView(span1).second();
            if (wall == last_wall) {
                break;
            }
            wall = *P<s32>(P<void>(wall) + 0x2C);
        }
        zone_list += 4;
        span1 = *P<P<void>>(P<void>(zone_list));
    }
    if (hiac_check_inner_override) {
        scan_hiac_inner_extra(center, 0, best1, best1_dist, best1_deep_bar);
        // Also test animated pelvis (body_x, body_z) so outward slide/flip animations stop flush on the steel mesh
        const auto wv_hi = nm::view::WrestlerView(arg0);
        const nm::Vec3f body_pt{ wv_hi.body_x(), center.y, wv_hi.body_z() };
        scan_hiac_inner_extra(body_pt, 0, best1, best1_dist, best1_deep_bar);
        if (best1 != 0 && best1_deep_bar) side_filter = 0xF00U;
    }

    if (best1 != 0) {
        s32 zone_iter = zone_head;
        s32 m1 = (s32)*P<u16>(P<void>(best1) + 0x26) & 0xF00;
        hit_mask = m1;
        push_d = native::math_vec3_scale_native(native::math_read_vec3(static_cast<u32>(best1 + 0x18)), best1_dist);
        center = native::math_vec3_add_native(center, push_d);

        f32 best2_dist = 10000.0f;
        P<void> span2 = *P<P<void>>(P<void>(zone_iter));
        while (span2.a != 0) {
            s32 wall = *P<s32>(span2);
            for (;;) {
                if (wall != best1 && !skip_wall_for_side(wall)) {
                    bool deep_bar = false;
                    if (collide_wall_owned(wall, center, radius, hit_depth, deep_bar) != 0) {
                        if (hit_depth < best2_dist) {
                            best2_dist = hit_depth;
                            best2 = wall;
                            best2_deep_bar = deep_bar;
                        }
                    }
                }
                s32 last_wall = nm::view::PairWordView(span2).second();
                if (wall == last_wall) {
                    break;
                }
                wall = *P<s32>(P<void>(wall) + 0x2C);
            }
            zone_iter += 4;
            span2 = *P<P<void>>(P<void>(zone_iter));
        }

        if (best2 != 0) {
            s32 m2 = (s32)*P<u16>(P<void>(best2) + 0x26) & 0xF00;
            hit_mask |= m2;
            const nm::Vec3f push2_vec = native::math_vec3_scale_native(native::math_read_vec3(static_cast<u32>(best2 + 0x18)), best2_dist);
            push_d = native::math_vec3_add_native(push_d, push2_vec);
        }
    }

    // Apply the push, limited to the allowed sides, to the wrestler and anything moving with him.
    // When deeply penetrating an owned barricade wall during a grapple/throw, resolve 100% immediately (soft=1.0).
    const f32 eff_soft = (best1_deep_bar || best2_deep_bar) ? 1.0f : arg3;
    if (arg9 != 0) {
        if ((side_filter & 0xFFFFU) == 0U) {
            side_filter = 0xF00U;
        }
        s32 has_best1 = (best1 != 0);
        s32 unmasked_hit = (s32)((hit_mask & 0xFFFF) == 0) & has_best1;
        s32 filtered = (s32)((u32)hit_mask & side_filter);
        if (unmasked_hit != 0) {
            f32 z_push = push_d.z;
            hit_mask = 0xF00;
            push_d.x /= eff_soft;
            push_d.z = z_push / eff_soft;
        } else {
            s32 x_mask = filtered & 0x300;
            if (x_mask == 0) {
                push_d.x = 0.0f;
            } else {
                push_d.x /= eff_soft;
            }
            s32 z_mask = (s32)((u32)hit_mask & side_filter) & 0xC00;
            if (z_mask == 0) {
                push_d.z = 0.0f;
            } else {
                push_d.z /= eff_soft;
            }
        }
        push_d.y /= eff_soft;
        native::qcs_move_wrestler_by_vec((s32)arg0, push_d);

        bool move_carried = false;
        if (arg4.a == 0) {
            move_carried = true;
        } else {
            s32 cur_frame = (s32)nm::view::WrestlerView(arg0).anim_frame();
            u32 limit_frame = nm::view::MoveRecordView(arg4).byte_11();
            s32 past_limit = ((s32)limit_frame < cur_frame);
            if (past_limit == 0) {
                move_carried = true;
            }
        }
        if (move_carried) {
            if (carried_a != 0) {
                native::qcs_move_wrestler_by_vec(carried_a, push_d);
            }
            if (carried_b != 0) {
                native::qcs_move_wrestler_by_vec(carried_b, push_d);
            }
        }
        auto add_push_to = [&](u32 addr) {
            const nm::Vec3f v = native::math_vec3_add_native(native::math_read_vec3(addr), push_d);
            const auto dst = nm::view::Vec3fView(addr);
            dst.x() = v.x;
            dst.y() = v.y;
            dst.z() = v.z;
        };
        if (arg5 != 0) {
            add_push_to(static_cast<u32>(arg5));
            add_push_to(static_cast<u32>(arg5 + 0xC));
            add_push_to(static_cast<u32>(arg5 + 0x18));
        }
        if (arg6 != 0) {
            add_push_to(static_cast<u32>(arg6));
        }
    }

    // Record the nearest and second wall; with two hits the one more square to his facing wins.
    if (best1 != 0) {
        if (best2 == 0) {
            nm::view::WrestlerView(arg0).nearest_wall() = P<void>(best1);
            nm::view::WrestlerView(arg0).second_wall() = P<void>(best1);
            return hit_mask & 0xFFFF;
        }
        const nm::Vec3f facing_vec = native::math_vector_from_angle_native(nm::view::WrestlerView(arg0).facing(), 1.0f);
        f32 cos1 = native::math_vec3_cos_between_native(facing_vec, native::math_read_vec3(static_cast<u32>(best1 + 0x18)));
        f32 abs1 = native::misc_abs_float(cos1);
        f32 cos2 = native::math_vec3_cos_between_native(facing_vec, native::math_read_vec3(static_cast<u32>(best2 + 0x18)));
        f32 abs2 = native::misc_abs_float(cos2);
        if (!(abs2 <= abs1)) {
            nm::view::WrestlerView(arg0).nearest_wall() = P<void>(best2);
            nm::view::WrestlerView(arg0).second_wall() = P<void>(best1);
        } else {
            nm::view::WrestlerView(arg0).nearest_wall() = P<void>(best1);
            nm::view::WrestlerView(arg0).second_wall() = P<void>(best2);
        }
    }
    return hit_mask & 0xFFFF;
}

// func_8012D2EC (open_main_menu_page)
// Open one of the main menu pages (2, 3 or 4): reset selection and match setup globals, find
// the first select page with a pickable superstar, enable the page's rows (locking the first
// row of page 3 when every title has a holder) and queue the page change.
void otf_open_main_menu_page(s32 arg0) {
    // Reset selection state and find the first usable select page.
    native::mn_reset_menu_record_words();
    nm::select_cursor() = 0;
    nm::select_shown_page() = 0;
    while (native::otf_select_page_has_pick((s32)nm::select_shown_page()) == 0) {
        nm::select_shown_page() = (s16)((u16)nm::ref<u16>(nm::addr::select_shown_page) + 1U);
    }

    s32 shown_page = (s32)nm::select_shown_page();
    nm::bracket_entrant_a() = 0;
    nm::bracket_entrant_b() = 0;
    nm::match_type() = 0;
    nm::picks_placed() = 0;
    nm::entrant_list_count() = 0;
    *P<s32>(nm::addr::current_roster_page_ptr) = (shown_page * 0x38) + (s32)LIFT_BASE(roster_pages_tab, nm::addr::roster_pages_table, nm::addr::roster_pages_table);

    native::save_clear_screen_history();

    // Clear per-page cursors and match flags.
    P<void> page_rec = P<void>((arg0 * 0x138) + nm::addr::menu_records);
    s32 rows_base = static_cast<s32>(P<void>(nm::view::MenuScreenView(page_rec).rows()).a);
    s32 cur_screen = (s32)nm::menu_screen();

    nm::view::MenuRowView(static_cast<P<void>>(nm::view::MenuScreenView(nm::addr::menu_records)[26].rows()))[9].help_text() = 0u;
    P<void> menu_b = nm::view::MenuScreenView(nm::addr::menu_records)[27].rows();
    nm::select_state() = 0;
    nm::match_flags() = 0;
    nm::title_on_the_line() = -1;
    nm::view::MenuScreenView(nm::addr::menu_records)[26].cursor() = 0;
    nm::view::MenuRowView(menu_b)[9].kind_data_s() = 0;
    nm::view::MenuScreenView(nm::addr::menu_records)[27].cursor() = 0;

    s32 update_cam_byte = 0;
    if ((((cur_screen == 0) | (cur_screen == 2)) == 0) && ((u32)((cur_screen - 3) & 0xFFFF) >= 2U)) {
        update_cam_byte = 1;
    }

    // Rows per page, and the camera byte when coming from outside the main pages.
    s32 row_count = 0;
    switch (arg0) {
    case 2:
        row_count = 7;
        if (update_cam_byte != 0) {
            nm::menu_byte_9461() = 0;
        }
        break;
    case 3:
        row_count = 2;
        if (update_cam_byte != 0) {
            nm::menu_byte_9461() = 1;
        }
        break;
    case 4:
        row_count = 2;
        if (update_cam_byte != 0) {
            nm::menu_byte_9461() = 2;
        }
        break;
    default:
        break;
    }

    // Cover appended custom main-menu rows (Career Mode, Survivor Series, Lumberjack, Roster Groups)
    // in addition to the stock row count so all rows reset their transition flags cleanly.
    const s32 actual_count = static_cast<s32>(static_cast<u8>(
        nm::view::PageEntryView(nm::view::MenuScreenView(page_rec).page_entry()).count()));
    if (actual_count > row_count && row_count != 0) {
        row_count = actual_count;
    }

    if (row_count != 0) {
        nm::view::MenuRowView rows_view(rows_base);
        for (s32 i = 0; i < row_count; i += 1) {
            const auto row_flags = rows_view[i].flags();
            bool locked = false;
            if ((arg0 == 3) && (i == 0)) {
                if (native::wr_all_titles_have_holders() != 0) {
                    locked = true;
                    row_flags = static_cast<u16>(static_cast<u16>(row_flags) | 8U);
                }
            }
            if (!locked) {
                row_flags = static_cast<u16>(static_cast<u16>(row_flags) & 0xFFF0U);
            }
        }
    }

    // Remember the cursor, move it off a disabled row, and queue the page.
    nm::view::MenuScreenView(nm::addr::menu_records)[arg0].cursor() = static_cast<s16>(nm::view::MenuScreenView(page_rec).cursor());
    if ((nm::view::MenuRowView(nm::view::MenuScreenView(page_rec).rows())[static_cast<s32>(nm::view::MenuScreenView(page_rec).cursor())].flags() & 0xFU) != 0U) {
        nm::view::MenuScreenView(page_rec).cursor() = (u16)nm_arg<s32>(native::menus_move_cursor((s32)page_rec, 0x400));
    }

    nm::pending_page_change() = (s8)arg0;
    nm::menu_context() = 0;
    nm::card_page_set_up() = 0;
    native::hfs_load_fonts(0);
}

// func_8012D58C (find_wall_at_body_offset)
// Probe for a wall along a segment from the wrestler's body (or apron position) to that
// point plus offset arg1. On a hit stores it as his nearest wall and returns its side bits.
s32 otf_find_wall_at_body_offset(P<void> arg0, s32 arg1) {
    nm::Vec3f seg_start{};

    // Segment start: apron position (snapped to the rope line if flagged) or the body point.
    const auto w = nm::view::WrestlerView(arg0);
    if (((s32)w.area_bits() & 2) != 0) {
        seg_start.x = w.x();
        seg_start.y = (f32)((f64)w.y() + *P<f64>(nm::addr::f64_seg_start_y_offset_a));
        seg_start.z = w.z();
        if (((s32)w.flags_8a() & 0x800) != 0) {
            s32 dir60 = w.zone_index();
            s32 lt2 = (dir60 < 2);
            if (dir60 == 1) {
                seg_start.z = w.body_z();
            } else {
                if (lt2 == 0) {
                    if (dir60 == 2) {
                        seg_start.x = w.body_x();
                    } else if (dir60 == 3) {
                        seg_start.z = w.body_z();
                    }
                } else if (dir60 == 0) {
                    seg_start.x = w.body_x();
                }
            }
        }
    } else {
        seg_start.x = w.body_x();
        seg_start.y = (f32)((f64)w.y() + *P<f64>(nm::addr::f64_seg_start_y_offset_b));
        seg_start.z = w.body_z();
    }

    const nm::Vec3f seg_end = native::math_vec3_add_native(seg_start, native::math_read_vec3(static_cast<u32>(arg1)));

    // Pick the wall list for where the wrestler is, unless a zone override is set.
    s32 zone_list = nm::view::WrestlerView(arg0).zone_override();
    if (zone_list == 0) {
        s32 flags82 = (s32)nm::view::WrestlerView(arg0).area_bits();
        s32 bit2 = flags82 & 2;
        if ((flags82 & 1) != 0) {
            zone_list = nm::addr::arena_ring_wall_list;
        } else if (bit2 != 0) {
            s32 off = nm::view::WrestlerView(arg0).zone_index() * 4;
            zone_list = *P<s32>(nm::addr::wall_list_by_zone_a + static_cast<u32>(off));
        } else if ((flags82 & 4) != 0) {
            s32 area = nm::match_area();
            s32 is_ring = (area < 0xA);
            s32 row = (is_ring == 0) ? (area - 9) : 0;
            s32 quad = native::math_quadrant_of_vector((s32)(arg0 + 0x120));
            s32 entry_ptr = (quad * 4) + ((row * 0x10) + (s32)LIFT_BASE(arena_zone_table, nm::addr::ring_zone_table, nm::addr::ring_zone_table));
            zone_list = *P<s32>(P<void>(entry_ptr));
        } else {
            s32 bit80 = flags82 & 0x80;
            if ((flags82 & 0x40) != 0) {
                const u32 t2_top = native::arena_table2_zone_top();
                zone_list = (t2_top != 0u && nm::view::WrestlerView(arg0).x() >= 0.0f)
                    ? (s32)t2_top
                    : (s32)LIFT_BASE(arena_zone_top, nm::addr::arena_zone_top_default, nm::addr::arena_zone_top_default);
            } else {
                s32 bit100 = flags82 & 0x100;
                if (bit80 != 0) {
                    zone_list = nm::addr::arena_backstage_wall_list_a;
                } else {
                    s32 bit400 = flags82 & 0x400;
                    if (bit100 != 0) {
                        zone_list = nm::addr::arena_backstage_wall_list_b;
                    } else {
                        if (bit400 != 0) {
                            s32 off = nm::view::WrestlerView(arg0).zone_index() * 4;
                            zone_list = *P<s32>(nm::addr::wall_list_by_zone_b + static_cast<u32>(off));
                        } else {
                            zone_list = nm::addr::arena_backstage_wall_list_c;
                        }
                    }
                }
            }
        }
    }

    // Walk every wall span of the list until the segment hits one.
    P<void> span = *P<P<void>>(P<void>(zone_list));
    s32 hit_wall = 0;
    while (span.a != 0 && hit_wall == 0) {
        s32 wall = *P<s32>(span);
        for (;;) {
            if (native::maf_segment_hits_wall_quad_native(seg_start, seg_end, P<void>(wall), nullptr, nullptr, 0) != 0) {
                hit_wall = wall;
                break;
            }
            s32 last_wall = nm::view::PairWordView(span).second();
            if (wall == last_wall) {
                break;
            }
            wall = nm::view::WallRecordView(wall).next();
        }
        zone_list += 4;
        if (hit_wall == 0) {
            span = *P<P<void>>(P<void>(zone_list));
        }
    }

    if (hit_wall == 0) {
        return 0;
    }
    nm::view::WrestlerView(arg0).nearest_wall() = P<void>(hit_wall);
    nm::view::WrestlerView(arg0).second_wall() = P<void>(hit_wall);
    return (s32)nm::view::WallRecordView(hit_wall).kind() & 0xF00;
}

// func_8012DCC0 (relink_walls_for_broken_object)
// After breakable object arg0 (0-6) is destroyed, repoint the affected wall-zone slots at
// the "broken" wall lists so collision matches the new scenery.
void otf_relink_walls_for_broken_object(u32 arg0) {
    u32 scaled = arg0 * 4U;
    if (arg0 < 7U) {
        switch (arg0) {
        case 0:
            *P<s32>(nm::addr::wall_zone_slot_ptr_0) = nm::addr::wall_zone_default_0;
            *P<s32>(nm::addr::wall_zone_slot_ptr_1) = nm::addr::tag_apron_wall_zone_1;
            break;
        case 1:
            *P<s32>(nm::addr::wall_zone_slot_ptr_2) = nm::addr::wall_zone_default_2;
            *P<s32>(nm::addr::wall_zone_slot_ptr_3) = nm::addr::tag_apron_wall_zone_3;
            *P<s32>(nm::addr::arena_wall_zone_ptr_0) = nm::addr::tag_apron_wall_zone_3;
            break;
        case 2:
            *P<s32>(LIFT_BASE(arena_brk_at, nm::addr::arena_brk_wall_slot, nm::addr::arena_brk_wall_slot)) = (s32)LIFT_BASE(arena_brk_val, nm::addr::arena_brk_wall_value, nm::addr::arena_brk_wall_value);
            *P<s32>(LIFT_BASE(arena_brk_zone, nm::addr::arena_brk_zone_default, nm::addr::arena_brk_zone_default)) = 0;
            break;
        case 3:
            *P<s32>(nm::addr::arena_broken_wall_slot_b) = nm::addr::arena_broken_wall_list_b;
            *P<s32>(nm::addr::arena_wall_zone_ptr_1) = nm::addr::arena_broken_wall_list_b;
            *P<s32>(nm::addr::arena_wall_zone_ptr_3) = 0;
            *P<s32>(nm::addr::arena_wall_zone_ptr_2) = 0;
            break;
        case 4:
            *P<s32>(nm::addr::arena_wall_list_slot_0) = nm::addr::arena_broken_wall_list;
            *P<s32>(nm::addr::arena_wall_list_slot_1) = nm::addr::arena_broken_wall_list;
            *P<s32>(nm::addr::arena_wall_zone_ptr_4) = 0;
            break;
        case 5:
            *P<s32>(nm::addr::arena_wall_list_slot_2) = nm::addr::arena_broken_wall_list;
            *P<s32>(nm::addr::arena_wall_list_slot_3) = nm::addr::arena_broken_wall_list;
            break;
        case 6:
            *P<s32>(nm::addr::arena_wall_list_slot_4) = nm::addr::arena_broken_wall_list;
            *P<s32>(nm::addr::arena_wall_list_slot_5) = nm::addr::arena_broken_wall_list;
            break;
        }
    } else {
    }
}

// func_80136244 (select_page_name_of_superstar)
// Name string of the wrestler-select page that lists superstar id arg0 (null if not listed).
// Ids of 0xB01 and above return a separately stored name pointer instead.
P<void> otf_select_page_name_of_superstar(s32 arg0) {
    if (arg0 >= 0xB01) {
        return *P<P<void>>(nm::addr::arena_active_wall_root_ptr);
    }
    P<u16> page = P<u16>(LIFT_BASE(roster_pages_tab, nm::addr::roster_pages_table, nm::addr::roster_pages_table));
    for (s32 page_idx = 0; page_idx < 0xC; page_idx += 1, page += 0x38) {
        s32 count = (s32)*P<u16>(P<void>(page) + 0x24);
        P<u16> slot = page;
        for (s32 i = 0; i < count; i += 1, slot += 4) {
            if ((s32)*slot == arg0) {
                return P<void>(page) + 0x26;
            }
        }
    }
    return P<void>(0u);
}

// func_801371EC (select_page_has_pick)
// -1 when select page arg0 has at least one pickable superstar. In select state 0x82 a page
// with fewer than nine entries also counts; otherwise 0.
s32 otf_select_page_has_pick(s32 arg0) {
    s32 page_off = arg0 * 0x38;
    s32 count = (s32)*P<u16>(P<void>(page_off + (s32)LIFT_BASE(roster_pages_tab, nm::addr::roster_pages_table, 0x800B0000)) - 0x664C);
    s32 idx = 0;
    if (count > 0) {
        for (;;) {
            s32 superstar = static_cast<s32>(native::mn_select_page_superstar(arg0, idx));
            if ((native::qcs_not_current_title_holder(superstar) != 0) &&
                (native::lkd_superstar_offered(superstar) != 0) &&
                (native::gta_first_free_costume(superstar) >= 0)) {
                return -1;
            }
            idx += 1;
            if (idx >= (s32)*P<u16>(P<void>(page_off + (s32)LIFT_BASE(roster_pages_tab, nm::addr::roster_pages_table, 0x800B0000)) - 0x664C)) {
                break;
            }
        }
    }
    if (nm::select_state() == 0x82) {
        return -(s32)((u16)*P<u16>(P<void>((arg0 * 0x38) + (s32)LIFT_BASE(roster_pages_tab, nm::addr::roster_pages_table, 0x800B0000)) - 0x664C) < 9U);
    }
    return 0;
}

// func_80137318 (offered_index_on_page)
// Position of superstar arg1 among the offered, non-title-holder entries of select page arg0
// (0 if not found).
s32 otf_offered_index_on_page(s32 arg0, s32 arg1) {
    P<void> page = P<void>((arg0 * 0x38) + (s32)LIFT_BASE(roster_pages_tab, nm::addr::roster_pages_table, nm::addr::roster_pages_table));
    s32 visible_idx = 0;
    s32 idx = 0;
    if ((s32)nm::view::OfferedPageRecView(page).w24() > 0) {
        do {
            s32 superstar = static_cast<s32>(native::mn_select_page_superstar(arg0, idx));
            if (native::lkd_superstar_offered(superstar) != 0) {
                if (native::qcs_not_current_title_holder(superstar) != 0) {
                    if (superstar == arg1) {
                        return visible_idx;
                    }
                    visible_idx += 1;
                }
            }
            idx += 1;
        } while (idx < (s32)nm::view::OfferedPageRecView(page).w24());
    }
    return 0;
}

// func_80139D80 (dive_lands_on_table_top)
// Check whether a dive from the area marked 0x40 will land on the surface below: casts a
// vertical ray through the landing point and, on a hit, sets the per-frame height step so the
// dive ends at that surface. Returns 1 when it does.
s32 otf_dive_lands_on_table_top(P<void> arg0, P<void> arg1) {
    if ((nm::view::WrestlerView(arg1).area_bits() & 0x40U) != 0U) {
        const auto w0 = nm::view::WrestlerView(arg0);
        const f32 lx = static_cast<f32>(w0.landing_x());
        const f32 lz = static_cast<f32>(w0.landing_z());
        const nm::Vec3f ray_top{lx, 10000.0f, lz};
        const nm::Vec3f ray_bot{lx, -10000.0f, lz};
        const bool hit_t1 = (((s32)nm::backstage_intact_bits() & 4) != 0) &&
            native::maf_segment_hits_wall_quad_native(ray_top, ray_bot, P<void>((s32)LIFT_BASE(arena_rec_top, nm::addr::arena_rec_top_default, nm::addr::arena_rec_top_default)), nullptr, nullptr, 0) != 0;
        const u32 t2_rec = native::arena_table2_rec_top();
        const bool hit_t2 = (t2_rec != 0u && native::table2_is_intact()) &&
            native::maf_segment_hits_wall_quad_native(ray_top, ray_bot, P<void>(t2_rec), nullptr, nullptr, 0) != 0;
        if (hit_t1 || hit_t2) {
            f32 cur_y = nm::view::WrestlerView(arg0).y();
            f64 base_y = *P<f64>(nm::addr::f64_dive_table_base_y);
            f64 target_h = *P<f64>(nm::addr::f64_dive_table_target_h);
            s32 frames_left = (s32)nm::view::WrestlerView(arg0).flight_frames();
            nm::view::WrestlerView(arg0).area_bits() = 0x40;
            nm::view::WrestlerView(arg0).dive_height_step() = (f32)((target_h - ((f64)cur_y - base_y)) / (f64)(f32)frames_left);
            return 1;
        }
    }
    return 0;
}

// func_80140FD4 (collide_object_with_walls)
// Collide a thrown or moving match object with the walls. Sweeps each shape point from the
// object's origin to its new position, pushing the points back on a hit, writes the corrected
// movement to arg1, and applies bounce, damping and impact sound when a solid wall was struck.
void otf_collide_object_with_walls(s32 arg0, s32 arg1) {
    nm::Vec3f world_pts[16]{};

    // Build the list of world-space shape points (plus the object's own position as the last one).
    const s32 obj_index = arg0;
    const s32 shape_off = arg0 * 0x8C;
    const s32 shape_pt_count = (s32)*P<s8>(nm::addr::object_shape_kind_entry + static_cast<u32>(shape_off));
    const P<void> obj = P<void>((arg0 * 0xB4) + nm::addr::match_objects);
    const nm::Vec3f obj_vel{
        nm::view::Vec3fView(obj + 0x60).x(),
        nm::view::Vec3fView(obj + 0x60).y(),
        nm::view::Vec3fView(obj + 0x60).z(),
    };

    for (s32 i = 0; i < shape_pt_count; ++i) {
        const u32 pt_src = static_cast<u32>(shape_off) + nm::addr::object_shape_points + static_cast<u32>(i * 0xC);
        const nm::Vec3f raw{
            -nm::view::Vec3fView(pt_src).x(),
            nm::view::Vec3fView(pt_src).y(),
            nm::view::Vec3fView(pt_src).z(),
        };
        world_pts[i] = native::math_vec3_add_native(raw, obj_vel);
    }

    {
        const nm::Vec3f obj_xyz{
            nm::view::MatchObjectView(obj).x(),
            nm::view::MatchObjectView(obj).y(),
            nm::view::MatchObjectView(obj).z(),
        };
        world_pts[shape_pt_count] = native::math_vec3_add_native(obj_xyz, obj_vel);
    }

    // Sweep origin: the kept position for held/placed objects, else the current one.
    nm::Vec3f origin{};
    if ((nm::view::MatchObjectView(obj).flags() & 0x30U) != 0U) {
        origin = {
            nm::view::MatchObjectView(obj).kept_x(),
            nm::view::MatchObjectView(obj).kept_y(),
            nm::view::MatchObjectView(obj).kept_z(),
        };
    } else {
        origin = {
            nm::view::MatchObjectView(obj).x(),
            nm::view::MatchObjectView(obj).y(),
            nm::view::MatchObjectView(obj).z(),
        };
    }

    // Reuse output delta_out (unconditionally overwritten below) as 4-byte out-param for floor_zone_at.
    native::floor_zone_at(origin.x, origin.z, P<s32>(arg1));
    P<s32> zone_list(*P<s32>(arg1));

    // Wall mask and zone list; ladders (kind 0x19) use alternative zone lists.
    s32 solid_hits = 0;
    s32 wall_mask = 1;
    if (nm::view::MatchObjectView(obj).kind() == 0x19) {
        wall_mask = 3;
        if (zone_list == P<s32>(LIFT_BASE(arena_zone_fix0, nm::addr::arena_zone_fix0_default, nm::addr::arena_zone_fix0_default))) {
            zone_list = P<s32>(LIFT_BASE(arena_zone_fix4, nm::addr::arena_zone_fix4_default, nm::addr::arena_zone_fix4_default));
        }
        if (zone_list == P<s32>(LIFT_BASE(arena_zone_fix1, nm::addr::arena_zone_fix1_default, nm::addr::arena_zone_fix1_default))) {
            zone_list = P<s32>(LIFT_BASE(arena_zone_fix5, nm::addr::arena_zone_fix5_default, nm::addr::arena_zone_fix5_default));
        }
        if (zone_list == P<s32>(LIFT_BASE(arena_zone_fix2, nm::addr::arena_zone_fix2_default, nm::addr::arena_zone_fix2_default))) {
            zone_list = P<s32>(LIFT_BASE(arena_zone_fix6, nm::addr::arena_zone_fix6_default, nm::addr::arena_zone_fix6_default));
        }
        if (zone_list == P<s32>(LIFT_BASE(arena_zone_fix3, nm::addr::arena_zone_fix3_default, nm::addr::arena_zone_fix3_default))) {
            zone_list = P<s32>(LIFT_BASE(arena_zone_fix7, nm::addr::arena_zone_fix7_default, nm::addr::arena_zone_fix7_default));
        }
    }

    // For each point: up to three successive wall hits, then shift the remaining points.
    const P<void> obj_pos = obj + 0x44;
    if (zone_list.a != 0) {
        const s32 total_pts = shape_pt_count + 1;
        for (s32 pt_idx = 0; pt_idx < total_pts; ++pt_idx) {
            nm::Vec3f probe = world_pts[pt_idx];
            s32 hit_walls[3] = {0, 0, 0};
            for (s32 hit_idx = 0; hit_idx < 3; ++hit_idx) {
                P<s32> zone_ptr = zone_list;
                hit_walls[hit_idx] = 0;
                s32 span = *zone_ptr;
                while (span != 0 && hit_walls[hit_idx] == 0) {
                    s32 wall = *P<s32>(P<void>(span));
                    for (;;) {
                        nm::Vec3f push_vec{};
                        if (native::maf_segment_hits_wall_quad_native(origin, probe, P<void>(wall), &push_vec, nullptr, wall_mask) != 0) {
                            hit_walls[hit_idx] = wall;
                            probe = native::math_vec3_add_native(probe, push_vec);
                            break;
                        }
                        if (wall == *P<s32>(P<void>(span) + 4)) {
                            break;
                        }
                        wall = nm::view::WallRecordView(wall).next();
                    }
                    if (hit_walls[hit_idx] == 0) {
                        zone_ptr += 4;
                        span = *zone_ptr;
                    }
                }
                if (hit_walls[hit_idx] == 0) {
                    break;
                }
                solid_hits += (s32)*P<u16>(P<void>(hit_walls[hit_idx]) + 0x26) & 1;
            }

            if (hit_walls[0] != 0) {
                const nm::Vec3f shift = native::math_vec3_sub_native(world_pts[pt_idx], probe);
                for (s32 k = pt_idx; k < total_pts; ++k) {
                    world_pts[k] = native::math_vec3_add_native(world_pts[k], shift);
                }
            }
        }
    }

    // Resulting movement, then the object's reaction to hitting something solid.
    const nm::Vec3f obj_pos_vec{
        nm::view::Vec3fView(obj_pos).x(),
        nm::view::Vec3fView(obj_pos).y(),
        nm::view::Vec3fView(obj_pos).z(),
    };
    const nm::Vec3f delta = native::math_vec3_sub_native(obj_pos_vec, world_pts[shape_pt_count]);
    nm::view::Vec3fView(arg1).x() = delta.x;
    nm::view::Vec3fView(arg1).y() = delta.y;
    nm::view::Vec3fView(arg1).z() = delta.z;

    if ((nm::view::MatchObjectView(obj).kind() != 0x19) && ((nm::view::MatchObjectView(obj).flags() & 4U) != 0U)) {
        if (solid_hits == 0) {
            nm::view::MatchObjectView(obj).flags() = 8U;
        }
    } else if (solid_hits != 0) {
        s32 flags20 = (s32)nm::view::MatchObjectView(obj).flags();
        if ((flags20 & 0x400) != 0) {
            if (((flags20 & 0x800) == 0) && ((nm::view::MatchObjectView(obj).flags_w() & 0x01400000) != 0x01400000)) {
                native::wr_play_object_sound(nm::view::MatchObjectView(obj).last_holder(), obj_index, 2);
            }
            nm::view::MatchObjectView(obj).flags() = (u16)((s32)nm::view::MatchObjectView(obj).flags() | 0x800);
            nm::view::MatchObjectView(obj).velocity_y() = -10.0f;
            return;
        }
        f32 vx = nm::view::MatchObjectView(obj).velocity_x();
        f64 damp = *P<f64>(nm::addr::f64_wall_push_damp);
        f32 vz = nm::view::MatchObjectView(obj).velocity_z();
        s32 obj_kind = nm::view::MatchObjectView(obj).kind();
        nm::view::MatchObjectView(obj).flags() = (u16)(flags20 | 0x400);
        f32 bounce_div = (obj_kind == 0x19) ? 10.0f : 5.0f;
        nm::view::MatchObjectView(obj).velocity_x() = (f32)((f64)vx * damp);
        nm::view::MatchObjectView(obj).velocity_z() = (f32)((f64)vz * damp);
        f32 bounce_vy = native::misc_abs_float(nm::view::MatchObjectView(obj).velocity_y() / bounce_div);
        s32 snd_id = nm::view::MatchObjectView(obj).last_holder();
        nm::view::MatchObjectView(obj).velocity_y() = bounce_vy;
        nm::view::MatchObjectView(obj).unknown_80() = -1.75f;
        native::wr_play_object_sound(snd_id, obj_index, 2);
    }
}

// func_80116328 (end_match_from_pause_menu)
// End the match with no winners or losers recorded when the player quits from the pause menu.
void otf_end_match_from_pause_menu(void) {
    static constexpr s32 empty_slots[4] = {-1, -1, -1, -1};
    native::crowd_match_end_native(empty_slots, empty_slots, 0x1400, 1);
    nm::match_ended_from_pause() = 1;
}

// func_80120D98_ovl_c (draw_select_superstar_card_ovl_c)
// Draw a superstar's card on the select screen: backing picture(s), record/stats text, the
// select page name for regular roster ids, and the superstar's name. arg4 selects the wide
// layout; arg3 is a vertical offset and dl the display-list cursor.
void otf_draw_select_superstar_card_ovl_c_dl(u32& dl, P<void> arg1, s32 arg2, s32 arg3, s32 arg4) {
    // Dim colour, combine mode and the vertical span of the card.
    P<void> layout_hdr = nm::view::MenuRowView(arg1).style();
    P<void> coords = *P<P<void>>(layout_hdr + 4);
    s32 superstar_id = native::roster_ord_to_id(arg2);

    u32 dl_start = dl;
    u32 dl_after_prim = dl_start + 8u;
    dl = dl_after_prim;
    native::ui_write_grey_prim_colour(static_cast<s32>(dl_start), (s32)nm::view::MenuRowView(arg1).unlit(), (s32)nm::view::MenuRowView(arg1).alpha());
    nm::view::Quad4iView(dl_after_prim).w1() = 0x112CFE7F;
    nm::view::Quad4iView(dl_after_prim).w2() = (s32)0xFA000000u;
    nm::view::Quad4iView(dl_after_prim).w0() = (s32)0xFC5196A3u;
    nm::view::Quad4iView(dl_after_prim).w3() = 0x80;
    s32 span_y0 = (s32)nm::view::RowStylePointView(coords)[1].y() + arg3;
    dl = dl_after_prim + 0x10u;
    s32 span_y1 = (s32)nm::view::RowStylePointView(coords)[10].y() + arg3;
    s32 span_x0 = 0;
    s32 span_x1 = 0;

    // Backing: six alternating pieces in the wide layout, a single picture otherwise.
    if (arg4 != 0) {
        P<void> piece = coords;
        for (s32 i = 0; i < 6; i += 1, piece += 8) {
            span_x0 = (s32)nm::view::CaptionPieceView(piece).w8();
            span_x1 = (s32)nm::view::CaptionPieceView(piece).w10();
            s32 pic_id = (i & 1) ? 0x4591 : 0x4590;
            native::eng_draw_picture_in_quad_dl(dl, pic_id, span_x0, span_x1, span_y0, span_y1);
        }
    } else {
        span_x0 = (s32)nm::view::RowStylePointView(coords)[0].x();
        span_x1 = (s32)nm::view::RowStylePointView(coords)[9].x();
        native::eng_draw_picture_in_quad_dl(dl, 0x4A, span_x0, span_x1, span_y0, span_y1);
    }

    // Restore the colour, then draw the stats text (and page name in the narrow layout).
    u32 dl_reset = dl;
    dl = dl_reset + 8u;
    native::ui_write_grey_prim_colour(static_cast<s32>(dl_reset), 0, (s32)nm::view::MenuRowView(arg1).alpha());
    native::awa_load_shared_palette_dl(dl);

    s32 entry_rec = nm::superstar_extra_data_block() + (arg2 * 0xA);
    if (arg4 != 0) {
        span_x0 = (s32)nm::view::RowStylePointView(coords)[0].x();
        span_x1 = (s32)nm::view::RowStylePointView(coords)[7].x();
        native::qcs_draw_styled_text_in_span_dl(dl, native::gta_record_stats_text(entry_rec, 1), 0x30, span_x0, span_x1, span_y0, span_y1, 0, 0x90);
        span_x0 = (s32)nm::view::RowStylePointView(coords)[1].x();
        span_x1 = (s32)nm::view::RowStylePointView(coords)[0].x();
    } else {
        span_x0 = (s32)nm::view::RowStylePointView(coords)[12].x();
        span_x1 = (s32)nm::view::RowStylePointView(coords)[6].x();
        native::qcs_draw_styled_text_in_span_dl(dl, native::gta_record_stats_text(entry_rec, 0), 0x30, span_x0, span_x1, span_y0, span_y1, 0, 0x80);
        if ((superstar_id & 0xF00) < 0xD00) {
            span_x0 = (s32)nm::view::RowStylePointView(coords)[13].x();
            span_x1 = (s32)nm::view::RowStylePointView(coords)[9].x();
            s32 page_name = (native::mn_superstar_select_page(superstar_id) * 0x38) +
                            (s32)LIFT_BASE(roster_pages_tab, nm::addr::roster_pages_table, nm::addr::roster_pages_table_name);
            native::qcs_draw_styled_text_in_span_dl(dl, page_name, 0x30, span_x0, span_x1, span_y0, span_y1, 0, 0x60);
        }
        span_x0 = (s32)nm::view::RowStylePointView(coords)[0].x();
        span_x1 = (s32)nm::view::RowStylePointView(coords)[3].x();
    }

    // Finally the superstar's name.
    native::qcs_draw_styled_text_in_span_dl(dl, native::menu_superstar_name(superstar_id, 0), 0x30, span_x0, span_x1, span_y0, span_y1, 0, 0x80);
}

void otf_draw_select_superstar_card_ovl_c(P<s32> arg0, P<void> arg1, s32 arg2, s32 arg3, s32 arg4) {
    u32 dl = static_cast<u32>(*arg0);
    otf_draw_select_superstar_card_ovl_c_dl(dl, arg1, arg2, arg3, arg4);
    *arg0 = static_cast<s32>(dl);
}

} // namespace native
