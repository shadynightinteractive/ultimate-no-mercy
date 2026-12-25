// native_menu_loop.cpp -- native C++ override of func_80111158 (ovl_c menu main state loop).
// Incorporates:
//   - aki_quickmatch title-screen attract hook (native::aki_qm_on_title)
//   - extended Superstar Select pages table (native::roster_pages_tab_addr)
//   - costume variant stepping on Type arrows (native::sel_type_step)
// Replaces mod/gen/patches.py func_80111158 and aki_quickmatch hook on func_80111158.
//
// The loop runs once per frame while the front-end menus are up. Each call it: keeps the
// backdrop/music/fade going, runs any scripted front-end sequence, and otherwise reads
// the pad for the focused menu row -- stepping option widgets, running the per-screen
// page logic, confirming or moving the cursor, handling "back", switching screens and
// refreshing the wrestler preview models. A screen is a 0x138-byte record; each of its
// rows is 0x88 bytes. Pad bits follow the console layout (0x800/0x400 up/down,
// 0x200/0x100 left/right, 0x20/0x10 shoulder L/R, low nibble = C buttons).

#include <cstdint>
#include "lifted_overrides.h"
#include "native_direct_call.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "nm_globals.h"
#include "native_aki_mods.h"
#include "native_roster.h"
#include "native_variants.h"

namespace {

// Lets the code read and assign a CPU argument register like a plain s32 (pointer
// values are stored as their emulated address).
struct CtxReg {
    gpr& r;
    operator s32() const { return static_cast<s32>(r); }
    CtxReg& operator=(s32 v) { r = static_cast<gpr>(v); return *this; }
    template <class T> CtxReg& operator=(P<T> p) { r = static_cast<gpr>(static_cast<s32>(p.a)); return *this; }
};

}  // namespace

namespace native {

// Native override of func_80111158: one frame of the front-end menu state machine (see the file overview). The many
// lift_out_aN assignments mirror the argument registers exactly as the original code
// left them, so callees that still read those registers see the same values.
void menus_main_loop(void) {
    native::aki_qm_on_title();
    s32 stack_arg_10 = 0;
    s32 lift_out_a0 = 0; (void)lift_out_a0;
    s32 lift_out_a1 = 0; (void)lift_out_a1;
    s32 lift_out_a2 = 0; (void)lift_out_a2;
    s32 lift_out_a3 = 0; (void)lift_out_a3;
    // Backdrop and screen state.
    s32 initial_screen;
    s32 menu_context_id;
    s32 card_page_ready;
    s32 show_backdrop;
    s32 backdrop_screen;
    s32 current_screen;
    s32 screen_addr;
    s32 initial_cursor;
    P<void> active_row;
    s32 noop_status;
    s32 wobble_tick;
    s32 fade_value;
    s32 next_fade_value;
    s32 fe_sequence;
    s32 pre_step_screen;

    // Phase 1: tick gate and fade transition.
    s32 pending_match_result;
    s32 next_screen;
    s32 row_step_allowed;
    s32 fade_sfx_id;

    // Phase 2a: widget value stepping.
    s32 prev_choice;
    s32 widget_kind;
    s32 pad_lr_repeat;
    s32 stepped_choice;
    s32 pad_c_repeat;
    s32 pad_inc_pressed;
    s32 pad_wrap_repeat;
    s32 dec_choice;
    s32 wrap_row_flags;
    s32 inc_choice;
    s32 profile_num_val;
    s32 profile_num_label;
    s32 profile_num_data;
    s32 pad_ud_repeat;
    s32 new_choice;
    s32 choice_row_flags;
    u32 choice_flags_u16;
    s32 choice_max;
    u32 choice_min;

    // Phase 2b: per-screen input handling.
    s32 input_screen;
    s32 main_pad_repeat;
    s32 page_idx;
    s32 left_nav_screen;
    P<s32> left_page_ptr;
    s32 checked_left_page;
    s32 right_nav_screen;
    P<s32> right_page_ptr;
    s32 checked_right_page;
    s32 title_idle_ticks;
    s32 title_sprite_status;
    s32 attract_count;
    s32 attract_screen_kind;
    s32 next_attract_count;
    s32 countdown_choice;
    s32 screen40_seq;
    s32 select_list_screen;
    u32 select_cursor_u16;
    s32 select_cursor_s16;
    s32 is_prev_page_arrow;
    s32 page_dir_mask;
    s32 page_step_dir;
    s32 page_step_result;
    s32 stepped_select_screen;
    s32 shown_roster_page;
    s32 post_step_cursor;
    P<void> post_step_rows;
    u32 costume_pad_pressed;
    s32 prev_costume;
    u32 superstar_kind_data;
    s32 costume_step_dir;
    s32 next_costume;
    s32 random_select_screen;
    s32 random_selected_slot;
    s32 select_shoulder_pad;
    s32 tournament_pad_repeat;
    u32 costume_pad_repeat;
    s32 edit_costume_dir;
    s32 vs_card_sequence;
    s32 unwritten_flag;
    s32 vs_screen_cursor;
    s32 data_pic_status;
    s32 data_page_flags;
    u32 data_slot_idx;
    s32 data_grid_stride;
    s32 data_pad_repeat;
    P<void> data_rows_ptr;
    s32 data_slot_bound;
    s32 data_slot_word;
    P<void> data_rows_update_ptr;
    s32 data_slot_high_word;
    s32 data_leave_screen;
    s32 data_refresh_pad;
    s32 data_refresh_screen;
    s32 data_notice_id;
    s32 data_text_id;

    // Phase 2c: confirm and cursor movement.
    s32 confirmed_screen;
    s32 confirm_prev_screen;
    s32 cursor_move_screen;
    s32 roster_cursor_pad;
    s32 menu_cursor_pad;
    s32 moved_cursor;
    s32 cursor_sfx_screen;
    s32 cursor_sfx_id;
    s32 moved_cursor_x16;
    P<void> moved_rows_base;
    P<void> moved_row;
    P<void> moved_row_def;
    s32 moved_row_def_kind;
    P<void> slide_row;

    // Phase 3a: back-navigation and screen transition.
    s32 back_target_screen;
    s32 back_cur_screen;
    s32 back_screen_x4;
    s32 back_cursor;
    s32 back_rows_addr;
    s32 is_screen_changed;
    s32 target_screen_addr;
    s32 main_page_id;
    s32 sound_mode;
    P<void> card_rows_disabled;
    P<void> card_rows_enabled;

    // Phase 3b: per-frame update and final sound.
    s32 update_cursor;
    s32 update_rows_addr;
    u32 update_screen_u16;
    s32 focused_row_addr;
    s32 update_screen_offset;
    s32 select_match_type;
    s32 preview_sync_state;
    s32 active_pick_slot;
    s32 prev_row_superstar;
    s32 prev_free_costume_ret;
    s32 prev_free_costume;
    s32 focused_row_superstar;
    s32 focused_free_costume;
    u32 focused_label_base;
    u32 focused_costume_bits;
    u32 active_label_base;
    s32 preview_actor_mode;
    s32 preview_slot_idx;
    s32 saved_select_cursor;
    s32 cast_superstar_id;
    u32 cast_costume_u16;
    s32 cast_loop_flag;
    s32 cast_costume_flags;
    s32 cast_costume_arg;
    s32 profile_pick_slot;
    s32 edit_pick_slot;
    s32 show_second_model;
    s32 placed_pick_count;
    s32 last_pick_slot;
    s32 parts_cursor;
    s32 parts_actor_mode;
    s32 synced_actor_mode;
    s32 parts_pick_slot;
    s32 is_head_view_mode;
    s32 head_view_mask;
    s32 parts_cast_flags;
    s32 tourn_phase;
    u32 bracket_cursor_u16;
    s32 bracket_col_choice;
    s32 bracket_rows_addr;
    s32 bracket_col;
    s32 bracket_match_id;
    s32 prompt_text_id;
    s32 prompt_text_pos;
    s32 editor_heap_ptr;
    s32 queued_sfx_id;
    s32 clamped_sfx_id;

    // ---- Per-frame housekeeping (runs every call) ----
    // Free stale screen-39 slots, then decide whether the menu backdrop is shown: yes for
    // screens below 0x19 other than 0x0A; never while the card page is set up in menu
    // context 2.
    native::wrs_release_stale_screen_39_slots();
    initial_screen = nm::menu_screen();
    nm::select_name_panel_flash_on() = 0;
    if ((initial_screen > 0) && (nm::menu_backdrop_shown() != 0)) {
        menu_context_id = native::ovl_menu_context();
        if ((menu_context_id != 2) || (card_page_ready = nm::card_page_set_up(), show_backdrop = 0, lift_out_a0 = 0, (card_page_ready == 0))) {
            backdrop_screen = nm::menu_screen();
            if (backdrop_screen < 0x19) {
                show_backdrop = 1;
                lift_out_a0 = 1;
                if (backdrop_screen != 0xA) {

                } else {
                    show_backdrop = 0;
                    lift_out_a0 = 0;
                }
            } else {
                show_backdrop = 0;
                lift_out_a0 = 0;
                if (backdrop_screen == static_cast<s32>(nm::consts::MenuScreenId::kRules)) {
                    show_backdrop = 1;
                    lift_out_a0 = 1;
                }
            }
        }
        native::menu_show_backdrop(show_backdrop);
        native::brc_step_menu_backdrop();
    }
    // Locate the current screen record and its focused row.
    current_screen = nm::menu_screen();
    lift_out_a0 = (s32) nm::screen_history_count();
    lift_out_a1 = 0x1A4;
    screen_addr = (current_screen * 0x138) + nm::addr::menu_records;
    initial_cursor = (nm::view::MenuScreenView(screen_addr).cursor());
    lift_out_a3 = (s32) initial_cursor;
    lift_out_a2 = 0x28;
    active_row = (nm::view::MenuScreenView(screen_addr).rows()) + (initial_cursor * static_cast<s32>(nm::consts::RecordSize::kMenuRow));
    noop_status = native::util_always_zero_800DD668();
    lift_out_a0 = nm::picks_placed();
    lift_out_a1 = 0x1B0;
    lift_out_a2 = 0x28;
    native::util_always_zero_800DD668();
    // Bind the menu controller, advance the wobble counter, keep the screen music playing.
    native::ctrl_set_menu_input_controller();
    lift_out_a0 = nm::addr::wobble_counter;
    wobble_tick = nm::ref<u16>(nm::addr::wobble_counter);
    nm::actor_mode() = -1;
    nm::ref<u16>(nm::addr::wobble_counter) = wobble_tick + 1;
    native::ama_play_menu_screen_music();
    // Step the scene fade down by 0x10 per frame until it reaches zero.
    fade_value = nm::scene_fade_value();
    next_fade_value = fade_value - 0x10;
    if (fade_value != 0) {
        nm::scene_fade_value() = next_fade_value;
        if (next_fade_value < 0) {
            nm::scene_fade_value() = 0;
        }
    }
    // A scripted front-end sequence takes priority: advance it and do nothing else.
    fe_sequence = nm::front_end_sequence();
    lift_out_a0 = fe_sequence;
    if (fe_sequence != 0) {
        nm::front_end_timer() = (s32) (nm::front_end_timer() + 1);
        native::lkd_run_front_end_sequence_step(fe_sequence);
    // ---- Normal menu mode ----
    } else if (nm::front_end_mode() == 0) {
        pre_step_screen = nm::menu_screen();
        // Screens that need work before input is read (title row tweak, select-screen slide,
        // keyboard text picture, VS/save screens stepping their sequence).
        switch (pre_step_screen) {
        case 0:
            nm::view::MenuRowView(nm::view::MenuScreenView(screen_addr).rows())[1].alpha() = 0xFFu;
            break;
        case 26:
        case 27:
            native::hfs_step_select_half_slide();
            break;
        case 30:
            lift_out_a0 = 0x39;
            lift_out_a1 = 0;
            native::tfs_menu_text_picture(0x39, 0);
            break;
        case 25:
        case 29:
            if ((nm::view::MenuScreenView(screen_addr).moving()) != 0) {
                lift_out_a0 = 0x5E;
                native::lkd_run_front_end_sequence_step(0x5E);
            }
            break;
        }
        // Input is processed only when the focused row is ready (flag bit 0 or fully opaque)
        // and the screen's ease value and ease step are both zero (not sliding).
        if ((((nm::view::MenuRowView(active_row).flags()) & 1) || ((nm::view::MenuRowView(active_row).alpha()) == 0xFF)) && ((static_cast<s16>(nm::view::MenuScreenView(screen_addr).ease_value())) == 0) && ((static_cast<s16>(nm::view::MenuScreenView(screen_addr).ease_step())) == 0)) {
            pending_match_result = nm::match_result();
            nm::scene_arena() = -1;
            next_screen = nm::consts::kNoNextScreen;

            // Phase 1: check whether the active menu tick proceeds.
            if (pending_match_result != 0) {
                native::caa_advance_tournament_after_result();
                next_screen = nm::menu_screen();
            } else {
                lift_out_a0 = (s32) active_row;
                row_step_allowed = native::gcf_menu_row_step_allowed((s32) active_row);
                if (row_step_allowed == 0) {
                    return;
                }
                if (((nm::view::MenuRowView(active_row).flags()) & 0x90) == 0x10) {
                    next_screen = nm::menu_screen();
                }
            }

            // Shared terminal fade transition with SFX.
            auto trigger_fade_transition = [&](s32 sfx_id) {
                fade_sfx_id = sfx_id;
                lift_out_a0 = sfx_id;
                nm::page_to_open() = next_screen;
                nm::front_end_sequence() = 0x71;
                native::aud_play_menu_sound(fade_sfx_id);
            };

            // Phase 2: widget value stepping and per-screen input handling.
            if (next_screen < 0) {
                if ((static_cast<s16>(nm::view::MenuRowView(active_row).bar_velocity()) == 0) && ((nm::view::MenuRowView(active_row).flags()) & 0xFF00)) {
                    prev_choice = (nm::view::MenuRowView(active_row).choice());
                    widget_kind = (nm::view::MenuRowDefView(nm::view::MenuRowView(active_row).def()).anim_flags()) & 0xF;
                    // Option widgets, by kind: 3/4/8 step with left/right, 2 with L/R or C-up/C-down,
                    // 6 wraps between 0 and its maximum, 23 is the profile number field, 5 steps with
                    // up/down.
                    switch (widget_kind) {
                    case 8:
                    case 3:
                    case 4:
                        if ((widget_kind != 8) || (native::menu_cursor_pick_not_edit_buffer() >= 0)) {
                            pad_lr_repeat = nm::pad_repeat();
                            if (pad_lr_repeat & 0x100) {
                                stepped_choice = (u8) (static_cast<u8>(nm::view::MenuRowView(active_row).choice())) + 1;
                                nm::view::MenuRowView(active_row).choice() = stepped_choice;
                            } else if (pad_lr_repeat & 0x200) {
                                stepped_choice = (u8) (static_cast<u8>(nm::view::MenuRowView(active_row).choice())) - 1;
                                nm::view::MenuRowView(active_row).choice() = stepped_choice;
                            }
                        }
                        break;
                    case 2:
                        if ((nm::view::MenuRowView(active_row).kind_data()) == 0) {
                            pad_c_repeat = nm::pad_repeat();
                            if (pad_c_repeat & 0x28) {
                                stepped_choice = (u8) (static_cast<u8>(nm::view::MenuRowView(active_row).choice())) - 1;
                                nm::view::MenuRowView(active_row).choice() = stepped_choice;
                            } else {
                                pad_inc_pressed = pad_c_repeat & 0x14;
                                if (pad_inc_pressed != 0) {
                                    stepped_choice = (u8) (static_cast<u8>(nm::view::MenuRowView(active_row).choice())) + 1;
                                    nm::view::MenuRowView(active_row).choice() = stepped_choice;
                                }
                            }
                        }
                        break;
                    case 6:
                        pad_wrap_repeat = nm::pad_repeat();
                        if (pad_wrap_repeat & 0x200) {
                            dec_choice = (u8) (static_cast<u8>(nm::view::MenuRowView(active_row).choice())) - 1;
                            nm::view::MenuRowView(active_row).choice() = dec_choice;
                            if (dec_choice & 0x80) {
                                stepped_choice = ((u16) (nm::view::MenuRowView(active_row).flags()) >> 8) & 0xF;
                                nm::view::MenuRowView(active_row).choice() = stepped_choice;
                            }
                        } else if (pad_wrap_repeat & 0x100) {
                            wrap_row_flags = (nm::view::MenuRowView(active_row).flags());
                            inc_choice = (u8) (static_cast<u8>(nm::view::MenuRowView(active_row).choice())) + 1;
                            nm::view::MenuRowView(active_row).choice() = inc_choice;
                            if ((u32) ((wrap_row_flags >> 8) & 0xF) < (u32) (s32) (s8) inc_choice) {
                                nm::view::MenuRowView(active_row).choice() = 0;
                            }
                        }
                        break;
                    case 23:
                        profile_num_val = (nm::view::MenuRowView(active_row).list_top());
                        lift_out_a0 = (s32) profile_num_val;
                        profile_num_label = (nm::view::MenuRowView(active_row).label());
                        lift_out_a1 = (s32) profile_num_label;
                        profile_num_data = (nm::view::MenuRowView(active_row).kind_data());
                        lift_out_a2 = (s32) profile_num_data;
                        nm::view::MenuRowView(active_row).list_top() = native::ama_step_profile_number_field((s32) profile_num_val, (s32) profile_num_label, (s32) profile_num_data);
                        break;
                    case 5:
                        if ((nm::view::MenuRowView(active_row).list_top()) == 0) {
                            pad_ud_repeat = nm::pad_repeat();
                            if (pad_ud_repeat & 0x400) {
                                stepped_choice = (u8) (static_cast<u8>(nm::view::MenuRowView(active_row).choice())) - 1;
                                nm::view::MenuRowView(active_row).choice() = stepped_choice;
                            } else {
                                pad_inc_pressed = pad_ud_repeat & 0x800;
                                if (pad_inc_pressed != 0) {
                                    stepped_choice = (u8) (static_cast<u8>(nm::view::MenuRowView(active_row).choice())) + 1;
                                    nm::view::MenuRowView(active_row).choice() = stepped_choice;
                                }
                            }
                        }
                        break;
                    }
                    // If the value changed, clamp it to the row's min/max (packed in the row flags; 0xF0
                    // in the high byte means "no clamp"), wrapping past either end, and queue the tick sound.
                    new_choice = (nm::view::MenuRowView(active_row).choice());
                    lift_out_a1 = (s32) new_choice;
                    lift_out_a2 = (s32) new_choice;
                    if (prev_choice != new_choice) {
                        choice_row_flags = (nm::view::MenuRowView(active_row).flags());
                        lift_out_a0 = (s32) choice_row_flags;
                        choice_flags_u16 = choice_row_flags & 0xFFFF;
                        if ((choice_row_flags & 0xFF00) != 0xF000) {
                            choice_max = (choice_flags_u16 >> 8) & 0xF;
                            lift_out_a0 = choice_max;
                            choice_min = choice_flags_u16 >> 0xC;
                            if (choice_max < new_choice) {
                                nm::view::MenuRowView(active_row).stored_choice() = (s8) choice_min;
                            } else if (new_choice < (s32) choice_min) {
                                nm::view::MenuRowView(active_row).stored_choice() = (s8) choice_max;
                            } else {
                                nm::view::MenuRowView(active_row).stored_choice() = new_choice;
                            }
                        } else {
                            nm::view::MenuRowView(active_row).stored_choice() = new_choice;
                        }
                        next_screen = nm::menu_screen();
                        nm::menu_sound() = 0x404;
                    }
                }

                // Per-screen input handling. `next_screen` stays negative while nothing has happened;
                // 0x200 is the "go back" code handled in phase 3.
                if (next_screen < 0) {
                    input_screen = nm::menu_screen();
                    switch (input_screen) {
                    // Main menu pages 2..4: left/L and right/R flip to the neighbouring page.
                    case 2:
                    case 3:
                    case 4:
                        main_pad_repeat = nm::pad_repeat();
                        page_idx = 2;
                        if (main_pad_repeat & 0x220) {
                            left_nav_screen = nm::menu_screen();
                            lift_out_a0 = (s32) left_nav_screen;
                            lift_out_a2 = 1;
                            lift_out_a1 = 0x40A;
                            left_page_ptr = (P<s32> )nm::addr::menu_left_page_table;
                            do {
                                checked_left_page = page_idx;
                                page_idx += 1;
                                if (checked_left_page == left_nav_screen) {
                                    next_screen = *left_page_ptr;
                                    nm::page_colour() = 1;
                                    nm::menu_sound() = 0x40A;
                                    nm::view::MenuScreenView(nm::addr::menu_records)[next_screen].cursor() = 0;
                                    nm::menu_byte_9461() = next_screen + 1;
                                }
                                left_page_ptr += 4;
                            } while (page_idx < 5);
                        } else {
                            lift_out_a2 = 1;
                            if (main_pad_repeat & 0x110) {
                                right_nav_screen = nm::menu_screen();
                                lift_out_a0 = (s32) right_nav_screen;
                                lift_out_a1 = 0x40A;
                                right_page_ptr = (P<s32> )nm::addr::menu_right_page_table;
                                do {
                                    checked_right_page = page_idx;
                                    page_idx += 1;
                                    if (checked_right_page == right_nav_screen) {
                                        next_screen = *right_page_ptr;
                                        nm::page_colour() = 1;
                                        nm::menu_sound() = 0x40A;
                                        nm::view::MenuScreenView(nm::addr::menu_records)[next_screen].cursor() = 0;
                                        nm::menu_byte_9461() = (s8) (next_screen - 2);
                                    }
                                    right_page_ptr += 4;
                                } while (page_idx < 5);
                            }
                        }
                        break;
                    // Options page.
                    case 18:
                        next_screen = native::htm_options_page_run();
                        break;
                    // Rules page.
                    case static_cast<s32>(nm::consts::MenuScreenId::kRules):
                        next_screen = native::brc_rules_page_run();
                        break;
                    // Title screen: count idle frames; after 900 of them start the attract sequence
                    // (alternating between a demo match set-up and the other attract screen).
                    case 0:
                        title_idle_ticks = nm::title_idle();
                        lift_out_a0 = 0xF;
                        if ((title_idle_ticks >= 0) && (lift_out_a1 = 0xF0, lift_out_a2 = 0xC8, lift_out_a3 = 0, nm::title_idle() = (s32) (title_idle_ticks + 1), title_sprite_status = native::hooks_sprite_request(0xF, 0xF0, 0xC8, 0, 0xC01), ((nm::title_idle() < 0x384) == 0))) {
                            attract_count = nm::attract_counter();
                            lift_out_a0 = (s32) attract_count;
                            if (attract_count & 1) {
                                attract_screen_kind = -0xA;
                            } else {
                                nm::attract_counter() = static_cast<u8>(native::hooks_demo_setup((s32) attract_count));
                                attract_screen_kind = -6;
                            }
                            nm::save_screen_kind() = attract_screen_kind;
                            next_attract_count = nm::attract_counter();
                            nm::front_end_sequence() = 0x6B;
                            nm::return_screen() = 0;
                            nm::title_idle() = -1;
                            nm::attract_counter() = (u8) (next_attract_count + 1);
                            return;
                        }
                        break;
                    // Screen 24: the focused row's value counts down by one each frame, ticking until zero.
                    case 24:
                        countdown_choice = (u8) (static_cast<u8>(nm::view::MenuRowView(active_row).choice())) - 1;
                        nm::view::MenuRowView(active_row).choice() = countdown_choice;
                        if ((countdown_choice << 0x18) > 0) {
                            nm::menu_sound() = 0x41F;
                        } else {
                            nm::view::MenuRowView(active_row).choice() = 0;
                        }
                        break;
                    // Screen 40: immediately starts the front-end sequence stored in the screen record.
                    case 40:
                        screen40_seq = (nm::view::MenuScreenView(screen_addr).moving());
                        nm::front_end_timer() = 0;
                        nm::front_end_sequence() = (s32) screen40_seq;
                        return;
                    // Screen 6: grey out rows that need more controllers than are plugged in.
                    case static_cast<s32>(nm::consts::MenuScreenId::kPlayer):
                        lift_out_a0 = static_cast<s32>(nm::consts::MenuScreenId::kPlayer);
                        lift_out_a1 = 0;
                        native::agm_disable_rows_needing_more_controllers(static_cast<s32>(nm::consts::MenuScreenId::kPlayer), 0);
                        break;
                    // Team size page (only for the first four rows).
                    case 8:
                        if ((nm::view::MenuScreenView(screen_addr).cursor()) < 4) {
                            next_screen = nm_arg<s32>(native::ama_team_size_page_run());
                        }
                        break;
                    // Superstar Select (two halves, screens 26/27).
                    case 26:
                    case 27:
                        // Cursor on the name list row: hand input to the page-list handler.
                        if (((nm::view::MenuScreenView(screen_addr).cursor()) == 9) && ((nm::view::MenuRowView(active_row).label()) & 0x80)) {
                            select_list_screen = nm::menu_screen();
                            lift_out_a0 = (s32) select_list_screen;
                            next_screen = nm_arg<s32>(native::sls_select_page_list_input((s32) select_list_screen));
                        } else {
                            if (nm::select_state() == 2) {
                                lift_out_a0 = 0xF35E;
                                lift_out_a1 = 0x152;
                                lift_out_a2 = 0x78;
                                lift_out_a3 = 0x30;
                                native::hooks_sprite_request(0xF35E, 0x152, 0x78, 0x30, 0xC00);
                            }
                            // Cursor on a page arrow (rows 10/11): step the roster page, repoint the current page
                            // entry in the extended pages table and restart the half-slide.
                            select_cursor_u16 = (u16) (static_cast<u16>(nm::view::MenuScreenView(screen_addr).cursor()));
                            lift_out_a0 = select_cursor_u16 << 0x10;
                            if ((u32) (select_cursor_u16 - 0xA) < 2U) {
                                select_cursor_s16 = (s32) (s16) select_cursor_u16;
                                is_prev_page_arrow = select_cursor_s16 == 0xA;
                                page_dir_mask = -is_prev_page_arrow;
                                nm::select_half_sliding() = 1;
                                page_step_dir = page_dir_mask | 1;
                                lift_out_a0 = page_step_dir;
                                page_step_result = native::roster_select_step_page(page_step_dir);
                                stepped_select_screen = page_step_result;
                                if (stepped_select_screen == nm::menu_screen()) {
                                    // Single-page screen (no page switch occurred): restore cursor onto the 3x3 grid
                                    // instead of locking on off-grid arrow row 0xA/0xB.
                                    nm::select_half_sliding() = 0;
                                    const s32 raw_cur = static_cast<s32>(nm::select_cursor());
                                    const s32 want_row = (raw_cur < 0) ? 0 : (raw_cur > 8 ? 8 : raw_cur);
                                    const s32 safe_row = native::brc_nearest_selectable_row(want_row, screen_addr);
                                    const s16 restored = static_cast<s16>((safe_row >= 0 && safe_row < 9) ? safe_row : 0);
                                    nm::view::MenuScreenView(screen_addr).cursor() = restored;
                                    active_row = nm::view::MenuScreenView(screen_addr).rows() + (restored * static_cast<s32>(nm::consts::RecordSize::kMenuRow));
                                } else {
                                    shown_roster_page = nm::select_shown_page();
                                    lift_out_a0 = static_cast<s32>(native::roster_pages_tab_addr());
                                    *(P<s32> )nm::addr::current_roster_page_ptr = (shown_roster_page * 0x38) + static_cast<s32>(native::roster_pages_tab_addr());
                                    post_step_cursor = (nm::view::MenuScreenView(screen_addr).cursor());
                                    post_step_rows = (nm::view::MenuScreenView(screen_addr).rows());
                                    lift_out_a0 = (s32) post_step_rows;
                                    next_screen = stepped_select_screen;
                                    nm::screen_changed() = 1;
                                    nm::menu_sound() = 0x407;
                                    nm::actor_modes() = -1;
                                    nm::actor_mode_1() = -1;
                                    active_row = post_step_rows + (post_step_cursor * static_cast<s32>(nm::consts::RecordSize::kMenuRow));
                                }
                            // C-left/C-right: step the costume (including extra costume variants; skipped on Level 0 pack grid).
                            } else if (!native::roster_sel_in_pack_grid() && !(nm::select_state() & 0x80) && (costume_pad_pressed = nm::pad_pressed(), ((costume_pad_pressed & 3) != 0))) {
                                prev_costume = nm::select_costume();
                                lift_out_a1 = (s32) prev_costume;
                                if (costume_pad_pressed & 1) {
                                    superstar_kind_data = (nm::view::MenuRowView(active_row).kind_data());
                                    lift_out_a0 = (s32) superstar_kind_data;
                                    costume_step_dir = 1;
                                    lift_out_a2 = 1;
                                } else {
                                    superstar_kind_data = (nm::view::MenuRowView(active_row).kind_data());
                                    lift_out_a0 = (s32) superstar_kind_data;
                                    costume_step_dir = -1;
                                    lift_out_a2 = -1;
                                }
                                next_costume = native::sel_type_step(static_cast<u32>(superstar_kind_data), static_cast<s32>(prev_costume), static_cast<s32>(costume_step_dir), active_row.a);
                                nm::select_costume() = next_costume;
                                if (prev_costume != nm::select_costume()) {
                                    *(P<s32> )nm::addr::menu_loop_flag = 0;
                                    nm::menu_sound() = 0x401;
                                }
                                next_screen = nm::menu_screen();
                            // Z button: toggle Favorite on the highlighted wrestler (persisted to content/custom_groups.json).
                            } else if (!native::roster_sel_in_pack_grid() && !(nm::select_state() & 0x80) && (nm::pad_pressed() & 0x2000)) {
                                const u16 fav_wid = static_cast<u16>(nm::view::MenuRowView(active_row).kind_data() & 0x0FFF);
                                next_screen = nm::menu_screen();
                                if (fav_wid != 0u) {
                                    const bool now_fav = native::roster_sel_toggle_favorite(fav_wid, &next_screen);
                                    nm::menu_sound() = now_fav ? 0x402 : 0x403;
                                }
                            // C-up: pick a random wrestler (not allowed in menu context 0xC).
                            } else if (nm::pad_pressed() & 8) {
                                if (native::ovl_menu_context() != 0xC) {
                                    random_select_screen = native::roster_select_random();
                                    random_selected_slot = *(P<s32> )nm::addr::menu_selected_slot;
                                    next_screen = random_select_screen;
                                    nm::menu_sound() = 0x40A;
                                    (*P<s32>(P<void>(nm::addr::actor_modes + static_cast<u32>((random_selected_slot * 4))))) = -1;
                                }
                            } else if (native::roster_select_has_multiple_pages()) {
                                // L/R shoulder: jump the cursor to the previous/next page arrow (only when >1 page exists).
                                select_shoulder_pad = nm::pad_repeat();
                                if (select_shoulder_pad & 0x20) {
                                    next_screen = nm::menu_screen();
                                    nm::view::MenuScreenView(screen_addr).cursor() = 0xA;
                                } else if (select_shoulder_pad & 0x10) {
                                    next_screen = nm::menu_screen();
                                    nm::view::MenuScreenView(screen_addr).cursor() = 0xB;
                                }
                            }
                        }
                        break;
                    // Tournament bracket page (input held off while the bracket is still sliding).
                    case 10:
                        if ((nm::select_slide_speed() == 0) && (nm::bracket_scroll_speed() == 0)) {
                            tournament_pad_repeat = nm::pad_repeat();
                            lift_out_a0 = (s32) tournament_pad_repeat;
                            next_screen = native::htm_tournament_page_run((s32) tournament_pad_repeat);
                        } else {
                            next_screen = nm::menu_screen();
                        }
                        break;
                    // Card page.
                    case 15:
                        next_screen = native::ama_card_page_run();
                        break;
                    // Edit screen 31: left/right (d-pad or C buttons) shows the previous/next costume.
                    case 31:
                        if ((nm::view::MenuRowView(nm::view::MenuScreenView(screen_addr).rows())[7].kind_data() == 0) && ((costume_pad_repeat = nm::pad_repeat(), edit_costume_dir = -1, lift_out_a0 = -1, ((costume_pad_repeat & 0x22) != 0)) || (edit_costume_dir = 1, lift_out_a0 = 1, ((costume_pad_repeat & 0x11) != 0)))) {
                            native::chs_show_edit_costume(edit_costume_dir);
                            next_screen = nm::menu_screen();
                        }
                        break;
                    // Profile page.
                    case 32:
                        if ((((nm::view::MenuRowDefView(nm::view::MenuRowView(active_row).def()).action()) == 0x424) && ((nm::view::MenuRowView(active_row).kind_data()) != 0)) || ((nm::view::MenuRowView(nm::view::MenuScreenView(screen_addr).rows())[8].kind_data()) != 0)) {
                            next_screen = nm_arg<s32>(native::gam_profile_page_run(lift_out_a3));
                        }
                        break;
                    // Moves page.
                    case 34:
                        lift_out_a0 = -1;
                        lift_out_a1 = -1;
                        native::qcs_move_choice_name(-1, -1);
                        next_screen = native::gam_moves_page_run();
                        break;
                    // Parameters page (rows 0x12..0x14 use the generic handling instead).
                    case 35:
                        if ((u32) ((u16) (static_cast<u16>(nm::view::MenuScreenView(screen_addr).cursor())) - 0x12) >= 3U) {
                            next_screen = nm_arg<s32>(native::gcf_parameters_page_run());
                        }
                        break;
                    // Move choice page.
                    case 36:
                        lift_out_a0 = -1;
                        lift_out_a1 = -1;
                        native::qcs_move_choice_name(-1, -1);
                        next_screen = native::glc_menu_move_choice_page_run();
                        break;
                    // Screens 17/19: option rows stepped with the generic option-row handler; screen 19
                    // runs its own routine while its "moving" flag is set.
                    case 19:
                    case 17:
                        if ((input_screen == 19) && ((nm::view::MenuScreenView(screen_addr).moving()) != 0)) {
                            next_screen = nm_arg<s32>(native::pmc_screen_19_run());
                        } else if (((nm::view::MenuRowDefView(nm::view::MenuRowView(active_row).def()).action()) == 0x424) && ((nm::view::MenuRowView(active_row).kind_data()) != 0)) {
                            lift_out_a0 = (s32) active_row;
                            if (native::brc_step_option_row_choice((s32) active_row) != 0) {
                                next_screen = nm::menu_screen();
                            }
                        }
                        break;
                    // VS card (screen 25): the first frame starts the intro sequence; afterwards rows
                    // that need more controllers are disabled once the cursor has left row 0.
                    case 25:
                        if ((nm::view::MenuScreenView(screen_addr).moving()) == 0) {
                            vs_card_sequence = 0x69;
                            if (!(nm::match_flags() & 0x08000000)) {
                                vs_card_sequence = 0x5D;
                            }
                            nm::front_end_sequence() = vs_card_sequence;
                            next_screen = 0x19;
                            nm::save_state() = 0;
                            nm::view::MenuScreenView(screen_addr).moving() = 1U;
                        } else {
                            unwritten_flag = native::ovl_unwritten_flag_80149FA8();
                            if (unwritten_flag != 0) {
                                next_screen = 0x19;
                            } else {
                                vs_screen_cursor = (nm::view::MenuScreenView(screen_addr).cursor());
                                lift_out_a0 = 0x19;
                                if (vs_screen_cursor != 0) {
                                    lift_out_a1 = 0;
                                    native::agm_disable_rows_needing_more_controllers(0x19, 0);
                                }
                            }
                            if (nm::menu_context() == static_cast<s8>(nm::consts::MenuContext::kMultiEntrantList)) {
                                native::ovl_run_story_page_frame();
                            }
                        }
                        break;
                    // Screen 29: start its sequence once.
                    case 29:
                        if ((nm::view::MenuScreenView(screen_addr).moving()) == 0) {
                            next_screen = 0x1D;
                            nm::front_end_sequence() = 0x5D;
                            nm::save_state() = -2;
                            nm::view::MenuScreenView(screen_addr).moving() = 1U;
                        }
                        break;
                    // Results table page (only from row 5).
                    case 28:
                        if ((nm::view::MenuScreenView(screen_addr).cursor()) == 5) {
                            next_screen = nm_arg<s32>(native::wrs_results_table_page_run());
                        }
                        break;
                    // Button layout page.
                    case 20:
                        next_screen = native::gcf_button_layout_page_run();
                        break;
                    // Name-entry keyboard page.
                    case 30:
                        next_screen = native::gla_keyboard_page_run();
                        break;
                    // Data (controller pak) page: draw its text pictures, then either move the slot cursor
                    // around the slot grid or run the normal page actions.
                    case 13:
                        lift_out_a0 = 0x4D;
                        lift_out_a1 = 0;
                        native::tfs_menu_text_picture(0x4D, 0);
                        lift_out_a0 = 0x4C;
                        lift_out_a1 = 0;
                        native::tfs_menu_text_picture(0x4C, 0);
                        lift_out_a0 = 0x4593;
                        lift_out_a1 = 0;
                        data_pic_status = native::tfs_menu_text_picture(0x4593, 0);
                        data_page_flags = (nm::view::MenuScreenView(screen_addr).moving());
                        // Slot grid active: up/down move by one, C-up/C-down by a whole row; clamp to the
                        // valid slot range and tick when the slot changes.
                        if (data_page_flags & 2) {
                            data_slot_idx = nm::view::MenuRowView(nm::view::MenuScreenView(screen_addr).rows())[8].label_index();
                            data_grid_stride = 8;
                            lift_out_a0 = 8;
                            if (data_page_flags & 1) {
                                data_grid_stride = 4;
                                lift_out_a0 = 4;
                            }
                            data_pad_repeat = nm::pad_repeat();
                            if (data_pad_repeat & 0x800) {
                                data_slot_idx -= 1;
                                next_screen = 0xD;
                            } else if (data_pad_repeat & 0x400) {
                                data_slot_idx += 1;
                                next_screen = 0xD;
                            } else if (data_pad_repeat & 8) {
                                data_slot_idx -= data_grid_stride;
                                next_screen = 0xD;
                            } else if (data_pad_repeat & 4) {
                                data_slot_idx += data_grid_stride;
                                next_screen = 0xD;
                            }
                            data_rows_ptr = (nm::view::MenuScreenView(screen_addr).rows());
                            lift_out_a0 = (s32) data_rows_ptr;
                            data_slot_bound = nm::view::MenuRowView(data_rows_ptr)[8].list_top();
                            if ((data_slot_bound >= (s32) data_slot_idx) || (data_slot_bound = nm::view::MenuRowView(data_rows_ptr)[8].list_count(), (((s32) data_slot_idx < data_slot_bound) == 0))) {
                                data_slot_idx = data_slot_bound;
                            }
                            data_slot_word = nm::view::MenuRowView(data_rows_ptr)[8].label();
                            if (data_slot_idx != (data_slot_word & 0xFF)) {
                                nm::view::MenuRowView(data_rows_ptr)[8].label() = (u16) (data_slot_word & 0xFF00);
                                data_rows_update_ptr = (nm::view::MenuScreenView(screen_addr).rows());
                                lift_out_a0 = (s32) data_rows_update_ptr;
                                data_slot_high_word = nm::view::MenuRowView(data_rows_update_ptr)[8].label();
                                nm::menu_sound() = 0x404;
                                nm::view::MenuRowView(data_rows_update_ptr)[8].label() = (u16) (data_slot_high_word | data_slot_idx);
                            }
                        // Not in the grid: check for a leave request; rows 6/7 refresh or start a pak action.
                        } else {
                            data_leave_screen = native::mn_data_page_leave_code();
                            next_screen = data_leave_screen;
                            if ((u32) ((u16) (static_cast<u16>(nm::view::MenuScreenView(screen_addr).cursor())) - 6) < 2U) {
                                if (next_screen < 0) {
                                    data_refresh_pad = nm::pad_repeat();
                                    lift_out_a0 = (s32) data_refresh_pad;
                                    data_refresh_screen = native::gcf_refresh_data_page((s32) data_refresh_pad);
                                    data_notice_id = nm::view::MenuRowView(nm::view::MenuScreenView(screen_addr).rows())[8].list_top();
                                    next_screen = data_refresh_screen;
                                    if (data_notice_id & ~1) {
                                        data_text_id = data_notice_id | 0x7900;
                                        lift_out_a0 = data_text_id;
                                        lift_out_a1 = 0;
                                        lift_out_a2 = 0x29;
                                        lift_out_a3 = 0;
                                        native::misc_request_text(data_text_id, 0, 0x29, 0, 1);
                                    }
                                } else {
                                    lift_out_a0 = 7;
                                    native::lkd_data_page_action(7);
                                    next_screen = 0xD;
                                }
                            }
                        }
                        break;
                    // Screen 14.
                    case 14:
                        next_screen = native::agm_screen_14_run();
                        break;
                    default:
                        break;
                    }

                    // Generic selection confirm and cursor movement.
                    // Nothing screen-specific happened: let the generic code confirm the focused row.
                    if (next_screen < 0) {
                        lift_out_a0 = screen_addr;
                        lift_out_a1 = (s32) active_row;
                        confirmed_screen = native::menus_confirm_item(screen_addr, P<void>((u32) active_row));
                        next_screen = confirmed_screen;
                        // Confirm produced a new screen. Some destinations (0x17, 8, the VS card, entering
                        // Superstar Select) fade out first; the fade sequence opens the page afterwards.
                        if (next_screen >= 0) {
                            confirm_prev_screen = nm::menu_screen();
                            if ((next_screen != confirm_prev_screen) && (nm::screen_changed() != 0)) {
                                if (next_screen == 0x17) {
                                    trigger_fade_transition(0x402);
                                    return;
                                } else if (next_screen < 0x18) {
                                    fade_sfx_id = 0x402;
                                    lift_out_a0 = 0x402;
                                    if (next_screen == 8 ||
                                        ((confirm_prev_screen == 0x1A || confirm_prev_screen == 0x1B) && next_screen == 3)) {
                                        trigger_fade_transition(0x402);
                                        return;
                                    }
                                } else if ((next_screen < 0x1C) && (next_screen >= 0x19)) {
                                    if (next_screen == 0x19) {
                                        lift_out_a0 = 1;
                                        native::gea_init_vs_card(1);
                                        trigger_fade_transition(0x402);
                                        return;
                                    }
                                    lift_out_a0 = (s32) next_screen;
                                    if ((u32) ((confirm_prev_screen - 0x1A) & 0xFFFF) >= 2U) {
                                        lift_out_a1 = 1;
                                        native::roster_select_init_page((s32) next_screen, 1);
                                        trigger_fade_transition(0x402);
                                        return;
                                    }
                                }
                            }
                        // No confirm: move the cursor (Superstar Select has its own grid movement), play the
                        // move sound and start the newly focused row's slide-in.
                        } else {
                            cursor_move_screen = nm::menu_screen();
                            if ((cursor_move_screen < 0x1C) && (cursor_move_screen >= 0x1A)) {
                                roster_cursor_pad = nm::pad_repeat();
                                lift_out_a1 = (s32) roster_cursor_pad;
                                lift_out_a0 = screen_addr;
                                moved_cursor = nm_arg<s32>(native::roster_select_move_cursor(screen_addr, (s32) roster_cursor_pad));
                            } else {
                                menu_cursor_pad = nm::pad_repeat();
                                lift_out_a1 = (s32) menu_cursor_pad;
                                lift_out_a0 = screen_addr;
                                moved_cursor = nm_arg<s32>(native::menus_move_cursor(screen_addr, (s32) menu_cursor_pad));
                            }
                            if ((nm::view::MenuScreenView(screen_addr).cursor()) != moved_cursor) {
                                cursor_sfx_screen = nm::menu_screen();
                                if (cursor_sfx_screen != static_cast<s32>(nm::consts::MenuScreenId::kRules)) {
                                    cursor_sfx_id = ((cursor_sfx_screen >= 0x1A) && (cursor_sfx_screen < 0x1C)) ? 0x406 : 0x401;
                                    lift_out_a0 = cursor_sfx_id;
                                    native::aud_play_menu_sound(cursor_sfx_id);
                                } else if (nm::page_editable() != 0) {
                                    cursor_sfx_id = 0x401;
                                    lift_out_a0 = 0x401;
                                    native::aud_play_menu_sound(cursor_sfx_id);
                                }
                                moved_cursor_x16 = moved_cursor * 0x10;
                                moved_rows_base = (nm::view::MenuScreenView(screen_addr).rows());
                                nm::view::MenuScreenView(screen_addr).cursor() = (s16) moved_cursor;
                                moved_row = moved_rows_base + ((moved_cursor_x16 + moved_cursor) * 8);
                                moved_row_def = nm::view::MenuRowView(moved_row).def();
                                if (!((*P<u16>(P<void>(moved_row_def) + 0x14)) & 0x700)) {
                                    moved_row_def_kind = (*P<s16>(P<void>(moved_row_def) + 0x12));
                                    slide_row = moved_row;
                                    lift_out_a0 = (s32) slide_row;
                                    if ((moved_row_def_kind != 0x424) || (nm::view::MenuRowView(moved_row).kind_data() == 0)) {
                                        lift_out_a1 = 6;
                                        lift_out_a2 = 0x90;
                                        lift_out_a3 = 0x60;
                                        native::menu_start_row_slide((s32) slide_row, 6, 0x90, 0x60);
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // Phase 3: back-navigation check and screen transition / per-frame update.
            // Back was requested (code 0x200): pop the screen history. Leaving the VS card or
            // Superstar Select for a different kind of screen goes through the fade.
            if ((next_screen == 0x200) && (next_screen = nm::consts::kNoNextScreen, (nm::screen_history_count() > 0))) {
                lift_out_a0 = screen_addr;
                back_target_screen = native::roster_select_back(P<void>((u32) screen_addr));
                back_cur_screen = nm::menu_screen();
                next_screen = back_target_screen;
                if ((back_cur_screen == 0x19) || ((back_cur_screen == 8) && ((nm::view::MenuScreenView(screen_addr).moving()) != 0))) {
                    fade_sfx_id = 0x403;
                    lift_out_a0 = 0x403;
                    if (next_screen != 0x19) {
                        trigger_fade_transition(0x403);
                        return;
                    }
                } else if ((back_cur_screen >= 0x1A) && (back_cur_screen < 0x1C)) {
                    fade_sfx_id = 0x403;
                    lift_out_a0 = 0x403;
                    if ((u32) (next_screen - 0x1A) >= 2U) {
                        trigger_fade_transition(0x403);
                        return;
                    }
                }
                // Re-read the screen record and focused row after going back.
                back_cur_screen = nm::menu_screen();
                back_screen_x4 = back_cur_screen * 4;
                screen_addr = ((((back_screen_x4 + back_cur_screen) * 8) - back_cur_screen) * 8) + nm::addr::menu_records;
                back_cursor = (nm::view::MenuScreenView(screen_addr).cursor());
                back_rows_addr = (static_cast<s32>(P<void>(nm::view::MenuScreenView(screen_addr).rows()).a));
                lift_out_a0 = back_rows_addr;
                active_row = back_rows_addr + (back_cursor * static_cast<s32>(nm::consts::RecordSize::kMenuRow));
            }

            // ---- Screen change: run the destination's one-time set-up, then switch ----
            if ((next_screen >= 0) && (next_screen != nm::menu_screen())) {
                is_screen_changed = nm::screen_changed();
                lift_out_a0 = (s32) is_screen_changed;
                target_screen_addr = (next_screen * 0x138) + nm::addr::menu_records;
                lift_out_a1 = target_screen_addr;
                if (is_screen_changed != 0) {
                    // Main menu pages reset the screen history; the other cases initialise their page
                    // (match, arena list, select, sound options, card, rules, buttons, parts, moves, VS
                    // card, championship list, dialog).
                    switch (next_screen) {
                    case 2:
                    case 3:
                    case 4:
                        main_page_id = next_screen;
                        lift_out_a0 = next_screen;
                        native::otf_open_main_menu_page(main_page_id);
                        nm::screen_history_count() = 0;
                        break;
                    case static_cast<s32>(nm::consts::MenuScreenId::kMatchType):
                        native::menus_init_match_page();
                        break;
                    case static_cast<s32>(nm::consts::MenuScreenId::kArena):
                        native::lkd_build_arena_rows();
                        nm::view::MenuScreenView(screen_addr).moving() = 0U;
                        *(P<s32> )nm::addr::frontend_screen_bone_state = 0;
                        break;
                    case 14:
                        native::gta_init_menu_screen_14();
                        break;
                    case 26:
                    case 27:
                        lift_out_a0 = (s32) next_screen;
                        lift_out_a1 = 0;
                        native::roster_select_init_page((s32) next_screen, 0);
                        break;
                    case 17:
                        native::maf_init_menu_screen_17();
                        sound_mode = nm::sound_mode_option();
                        *(P<s32> )nm::addr::menu_sound_state = (s32) sound_mode;
                        if (sound_mode == 0) {
                            lift_out_a0 = 1;
                            native::sh_set_stereo(1);
                        } else {
                            lift_out_a0 = 0;
                            native::sh_set_stereo(0);
                        }
                        break;
                    case 37:
                        if (nm::card_matches_in_use() == 0) {
                            card_rows_disabled = (*P<P<void>>(P<void>(target_screen_addr) + 0x14));
                            (*P<u16>(P<void>(card_rows_disabled) + 0x1E2)) = (u16) ((*P<u16>(P<void>(card_rows_disabled) + 0x1E2)) | 1);
                        } else {
                            card_rows_enabled = (*P<P<void>>(P<void>(target_screen_addr) + 0x14));
                            (*P<u16>(P<void>(card_rows_enabled) + 0x1E2)) = (u16) ((*P<u16>(P<void>(card_rows_enabled) + 0x1E2)) & 0xFFF0);
                        }
                        break;
                    case static_cast<s32>(nm::consts::MenuScreenId::kRules):
                        native::caa_init_rules_page();
                        break;
                    case 20:
                        native::ctrl_init_button_layout_page();
                        break;
                    case 33:
                        native::gea_init_parts_page();
                        break;
                    case 34:
                        native::lkd_init_moves_page();
                        break;
                    case 25:
                        lift_out_a0 = 1;
                        native::gea_init_vs_card(1);
                        nm::save_screen_kind() = 0;
                        break;
                    case 22:
                        native::hfs_init_championship_list();
                        break;
                    case static_cast<s32>(nm::consts::MenuScreenId::kEntrance):
                        nm::view::MenuScreenView(nm::addr::menu_records)[42].cursor() = 0;
                        break;
                    }
                }
                nm::menu_screen() = next_screen;
            // ---- Same screen: per-frame update of the current page ----
            } else {
                update_cursor = (nm::view::MenuScreenView(screen_addr).cursor());
                update_rows_addr = (static_cast<s32>(P<void>(nm::view::MenuScreenView(screen_addr).rows()).a));
                lift_out_a0 = update_rows_addr;
                update_screen_u16 = static_cast<u16>(nm::menu_screen());
                focused_row_addr = update_rows_addr + (update_cursor * static_cast<s32>(nm::consts::RecordSize::kMenuRow));
                update_screen_offset = (s32) (s16) (update_screen_u16 - 0xA);
                // The switch value is the screen number minus 10.
                switch (update_screen_offset) {
                // Superstar Select: keep the 3D preview in step with the focused wrestler.
                case 16:
                case 17:
                    if ((nm::view::MenuRowDefView(nm::view::MenuRowView(active_row).def()).action()) == 0x41F) {
                        // Work out which pick slot is being chosen (team matches count picks already placed).
                        select_match_type = nm::match_type();
                        preview_sync_state = 0;
                        lift_out_a0 = 0;
                        if (static_cast<u32>(select_match_type) & nm::consts::MatchType::kLayout4Picks) {
                            active_pick_slot = nm::picks_placed() - nm::select_current_team_first_pick();
                        } else {
                            active_pick_slot = nm::select_state() == 0x82;
                        }
                        if (*(P<s32> )nm::addr::menu_selected_slot != active_pick_slot) {
                            *(P<s32> )nm::addr::menu_selected_slot = active_pick_slot;
                            preview_sync_state = -1;
                            lift_out_a0 = -1;
                        }
                        // Focus moved to another wrestler: reset both rows' costume bits to the first costume
                        // that is still free and force the preview to reload.
                        if ((active_row != focused_row_addr) && ((nm::view::MenuRowDefView(nm::view::MenuRowView(focused_row_addr).def()).action()) == 0x41F)) {
                            prev_row_superstar = (nm::view::MenuRowView(active_row).kind_data());
                            if (!(prev_row_superstar & 0xF000)) {
                                lift_out_a0 = (s32) prev_row_superstar;
                                prev_free_costume_ret = native::gta_first_free_costume((s32) prev_row_superstar);
                                prev_free_costume = prev_free_costume_ret;
                                if (prev_free_costume >= 0) {
                                    nm::view::MenuRowView(active_row).label() = (u16) (((nm::view::MenuRowView(active_row).label()) & 0xFFFC) | prev_free_costume);
                                }
                            }
                            focused_row_superstar = (nm::view::MenuRowView(focused_row_addr).kind_data());
                            if (!(focused_row_superstar & 0xF000)) {
                                lift_out_a0 = (s32) focused_row_superstar;
                                focused_free_costume = native::gta_first_free_costume((s32) focused_row_superstar);
                                nm::select_costume() = focused_free_costume;
                                focused_label_base = (nm::view::MenuRowView(focused_row_addr).label()) & 0xFFFC;
                                nm::view::MenuRowView(focused_row_addr).label() = focused_label_base;
                                focused_costume_bits = (u16) nm::ref<u16>(nm::addr::select_costume);
                                nm::view::MenuRowView(focused_row_addr).label() = (u16) (focused_label_base | focused_costume_bits);
                            } else {
                                nm::select_costume() = 0;
                            }
                            preview_sync_state = -1;
                            lift_out_a0 = -1;
                            *(P<s32> )nm::addr::menu_loop_flag = 0;
                        // Same wrestler: write the chosen costume into the row label and keep counting frames.
                        } else {
                            lift_out_a1 = nm::addr::select_costume;
                            if (!native::roster_sel_in_pack_grid() && nm::select_costume() >= 0) {
                                active_label_base = (nm::view::MenuRowView(active_row).label()) & 0xFFFC;
                                nm::view::MenuRowView(active_row).label() = active_label_base;
                                nm::view::MenuRowView(active_row).label() = (u16) (active_label_base | ((u16) nm::ref<u16>(nm::addr::select_costume) & 3));
                            }
                            *(P<s32> )nm::addr::menu_loop_flag = (s32) (*(P<s32> )nm::addr::menu_loop_flag + 1);
                            if (preview_sync_state == 0) {
                                preview_sync_state = 1;
                                lift_out_a0 = 1;
                            }
                        }
                        // Set the preview actor mode (-1 when a change was flagged above, otherwise -2) and
                        // cast the focused wrestler into the menu scene unless the row's ID has any of the
                        // 0xF000 bits set (Level 0 Game/Pack tile).
                        preview_actor_mode = -2;
                        if (preview_sync_state <= 0) {
                            preview_slot_idx = *(P<s32> )nm::addr::menu_selected_slot;
                            preview_actor_mode = -1;
                        } else {
                            preview_slot_idx = *(P<s32> )nm::addr::menu_selected_slot;
                        }
                        nm::actor_mode() = preview_actor_mode;
                        (*P<s32>(P<void>(nm::addr::actor_modes + static_cast<u32>((preview_slot_idx * 4))))) = preview_actor_mode;
                        saved_select_cursor = (nm::view::MenuScreenView(screen_addr).cursor());
                        if (saved_select_cursor < 9) {
                            nm::select_cursor() = saved_select_cursor;
                        }
                        cast_superstar_id = (nm::view::MenuRowView(active_row).kind_data());
                        lift_out_a0 = 0;
                        if (!(cast_superstar_id & 0xF000)) {
                            cast_costume_u16 = (u16) nm::ref<u16>(nm::addr::select_costume);
                            lift_out_a1 = (s32) cast_superstar_id;
                            cast_loop_flag = *(P<s32> )nm::addr::menu_loop_flag;
                            lift_out_a3 = cast_loop_flag;
                            cast_costume_flags = cast_costume_u16 | 0x1F00;
                            cast_costume_arg = (s32) (s16) cast_costume_flags;
                            lift_out_a2 = cast_costume_arg;
                            *(P<s32> )nm::addr::menu_loop_flag = nm_arg<s32>(native::ovl_set_scene_cast_superstar(0, (s32) cast_superstar_id, cast_costume_arg, cast_loop_flag));
                        } else if (native::roster_sel_in_pack_grid()) {
                            nm::actor_mode_3() = -1;
                            nm::actor_mode_2() = -1;
                            nm::actor_mode_1() = -1;
                            nm::actor_modes() = -1;
                            if (preview_sync_state > 0) {
                                nm::select_name_panel_flash_on() = 1;
                                native::misc_request_text(0x00403100 | (static_cast<s32>(cast_superstar_id) & 0xFF), 0, 0, 0, 4);
                            }
                        }
                    // Focused row is not a wrestler pick row: set every preview actor mode to -2.
                    } else {
                        nm::actor_mode_3() = -2;
                        nm::actor_mode_2() = -2;
                        nm::actor_mode_1() = -2;
                        nm::actor_modes() = -2;
                        nm::actor_mode() = -2;
                    }
                    nm::view::MenuRowView(nm::frame_overlay_rows())[9].label_s() = (s16) (nm::picks_placed() | 0x8200);
                    break;
                // Screen 32 (profile): show the pick being viewed.
                case 22:
                    lift_out_a0 = 0;
                    nm::actor_mode_3() = -0xF;
                    nm::actor_mode_2() = -0xF;
                    nm::actor_mode_1() = -0xF;
                    nm::actor_modes() = -0xF;
                    profile_pick_slot = (nm::view::MenuScreenView(screen_addr).moving());
                    lift_out_a1 = (s32) profile_pick_slot;
                    lift_out_a2 = 0;
                    nm::actor_mode() = -0xF;
                    *(P<s32> )nm::addr::menu_loop_flag = 6;
                    lift_out_a3 = 6;
                    native::ovl_set_scene_cast_from_pick(0, (s32) profile_pick_slot, 0, 6);
                    break;
                // Screen 31 (edit): show the pick being edited, plus the last placed pick as a
                // second model when the screen asks for it.
                case 21:
                    lift_out_a0 = 0;
                    nm::actor_mode_3() = -0xF;
                    nm::actor_mode_2() = -0xF;
                    nm::actor_mode_1() = -0xF;
                    nm::actor_modes() = -0xF;
                    edit_pick_slot = (nm::view::MenuScreenView(screen_addr).moving());
                    lift_out_a1 = (s32) edit_pick_slot;
                    lift_out_a2 = 0;
                    nm::actor_mode() = -0xF;
                    *(P<s32> )nm::addr::menu_loop_flag = 6;
                    lift_out_a3 = 6;
                    native::ovl_set_scene_cast_from_pick(0, (s32) edit_pick_slot, 0, 6);
                    show_second_model = nm::view::MenuRowView(nm::view::MenuScreenView(screen_addr).rows())[7].kind_data();
                    lift_out_a0 = 1;
                    if (show_second_model != 0) {
                        placed_pick_count = nm::picks_placed();
                        lift_out_a2 = 0;
                        lift_out_a3 = 6;
                        last_pick_slot = placed_pick_count - 1;
                        lift_out_a1 = last_pick_slot;
                        native::ovl_set_scene_cast_from_pick(1, last_pick_slot, 0, 6);
                        *(P<s32> )nm::addr::menu_selected_slot = 2;
                    } else {
                        *(P<s32> )nm::addr::menu_selected_slot = 0;
                    }
                    break;
                // Screen 33 (parts): the camera/actor mode depends on the focused part row; the head
                // view passes a different cast flag.
                case 23:
                    parts_cursor = (nm::view::MenuScreenView(screen_addr).cursor());
                    lift_out_a0 = (s32) parts_cursor;
                    *(P<s32> )nm::addr::menu_loop_flag = 6;
                    if (parts_cursor < 0xB) {
                        parts_actor_mode = -0x14 - static_cast<s32>(nm::view::MenuRowView(nm::view::MenuScreenView(screen_addr).rows())[parts_cursor].label_index());
                    } else {
                        parts_actor_mode = -0xF;
                    }
                    nm::actor_mode() = parts_actor_mode;
                    synced_actor_mode = nm::actor_mode();
                    lift_out_a0 = 0;
                    lift_out_a3 = 6;
                    nm::actor_mode_3() = synced_actor_mode;
                    nm::actor_mode_2() = synced_actor_mode;
                    nm::actor_mode_1() = synced_actor_mode;
                    nm::actor_modes() = synced_actor_mode;
                    parts_pick_slot = (nm::view::MenuScreenView(screen_addr).moving());
                    lift_out_a1 = (s32) parts_pick_slot;
                    is_head_view_mode = synced_actor_mode == -0x19;
                    head_view_mask = -is_head_view_mode;
                    parts_cast_flags = head_view_mask & 0xF8;
                    lift_out_a2 = parts_cast_flags;
                    native::ovl_set_scene_cast_from_pick(0, (s32) parts_pick_slot, parts_cast_flags, 6);
                    break;
                // Screen 10 (tournament bracket): scroll the bracket to the current match or to the
                // column under the cursor, and show the match prompt text.
                case 0:
                    tourn_phase = nm::tournament_phase();
                    if (tourn_phase != 0) {
                        if (tourn_phase == 1) {
                            native::gcf_scroll_bracket_to_match();
                        }
                    } else {
                        bracket_cursor_u16 = (u16) (static_cast<u16>(nm::view::MenuScreenView(screen_addr).cursor()));
                        if ((u32) (bracket_cursor_u16 - 1) < 8U) {
                            (nm::view::MenuRowView(nm::view::MenuScreenView(screen_addr).rows()).choice()) = 0;
                        } else if ((u32) (bracket_cursor_u16 - 9) < 8U) {
                            bracket_col_choice = 6;
                            if (nm::entrant_count() == 9) {
                                bracket_rows_addr = (static_cast<s32>(P<void>(nm::view::MenuScreenView(screen_addr).rows()).a));
                                bracket_col_choice = 5;
                            } else {
                                bracket_rows_addr = (static_cast<s32>(P<void>(nm::view::MenuScreenView(screen_addr).rows()).a));
                            }
                            nm::view::MenuRowView(bracket_rows_addr).choice() = bracket_col_choice;
                        }
                        bracket_col = (nm::view::MenuRowView(nm::view::MenuScreenView(screen_addr).rows()).choice());
                        lift_out_a0 = (s32) bracket_col;
                        native::menu_scroll_bracket_to_column((s32) bracket_col);
                    }
                    if ((nm::view::MenuRowView(nm::view::MenuScreenView(screen_addr).rows())[1].flags()) & 0xFu) {
                        bracket_match_id = nm::bracket_match();
                        lift_out_a0 = bracket_match_id;
                        if (bracket_match_id >= 0) {
                            stack_arg_10 = 1;
                            prompt_text_id = bracket_match_id | 0x2200;
                            lift_out_a0 = prompt_text_id;
                            lift_out_a1 = 0;
                            prompt_text_pos = 0x24;
                            lift_out_a2 = 0x24;
                            lift_out_a3 = 0;
                            native::misc_request_text(prompt_text_id, 0, prompt_text_pos, 0, stack_arg_10);
                        }
                    }
                    break;
                // Screen 16: three text pictures.
                case 6:
                    lift_out_a0 = 0x51;
                    lift_out_a1 = 0;
                    native::tfs_menu_text_picture(0x51, 0);
                    lift_out_a0 = 0x50;
                    lift_out_a1 = 0;
                    native::tfs_menu_text_picture(0x50, 0);
                    lift_out_a0 = 0x52;
                    lift_out_a1 = 0;
                    native::tfs_menu_text_picture(0x52, 0);
                    break;
                // Screen 17: free the editor's temporary heap copy if one is still allocated.
                case 7:
                    editor_heap_ptr = nm::superstar_editor_heap_copy_6();
                    lift_out_a0 = editor_heap_ptr;
                    if (editor_heap_ptr != 0) {
                        native::mem_heap_free(editor_heap_ptr);
                        nm::superstar_editor_heap_copy_6() = 0;
                    }
                    break;
                // Screen 19: apply the stereo/mono choice live.
                case 9:
                    if ((static_cast<s8>(nm::view::MenuRowView(nm::view::MenuScreenView(screen_addr).rows()).stored_choice())) == 0) {
                        lift_out_a0 = 1;
                        native::sh_set_stereo(1);
                    } else {
                        lift_out_a0 = 0;
                        native::sh_set_stereo(0);
                    }
                    break;
                // Screen 29: prompt text while no sequence is running.
                case 19:
                    if (nm::front_end_sequence() == 0) {
                        stack_arg_10 = 4;
                        prompt_text_id = 0x2280;
                        lift_out_a0 = 0x2280;
                        lift_out_a1 = 0;
                        prompt_text_pos = 0xC8;
                        lift_out_a2 = 0xC8;
                        lift_out_a3 = 0;
                        native::misc_request_text(prompt_text_id, 0, prompt_text_pos, 0, stack_arg_10);
                    }
                    break;
                // Screen 23: story page update routine in the front-end overlay.
                case 13:
                    native::ovl_run_story_page_frame();
                    break;
                // Screen 42: final hand-off -- build the match records, store options and
                // remembered settings in the save, and start front-end sequence 1.
                case 32:
                    nm::actor_mode_3() = -1;
                    nm::actor_mode_2() = -1;
                    nm::actor_mode_1() = -1;
                    nm::actor_modes() = -1;
                    nm::front_end_sequence() = 1;
                    if (native::ovl_menu_context() != static_cast<s32>(nm::consts::MenuContext::kContext7)) {
                        lift_out_a0 = 0;
                        native::hooks_build_match_records();
                    }
                    native::ama_store_options_in_save();
                    if (native::ovl_menu_context() != 3) {
                        native::wr_store_remembered_match_settings();
                    }
                    nm::front_end_timer() = 0;
                    native::util_empty_8011290C();
                    break;
                }
            }
        }
        // Play whatever menu sound was queued this frame, then clear the queue.
        // Kept outside the fade/ease input gate so sub-page transitions (e.g. Arena
        // category enter/back) never stall their SFX until the ease-in completes.
        queued_sfx_id = nm::menu_sound();
        lift_out_a0 = queued_sfx_id;
        if (queued_sfx_id >= 0) {
            clamped_sfx_id = (s32) (s16) queued_sfx_id;
            lift_out_a0 = clamped_sfx_id;
            native::aud_play_menu_sound(clamped_sfx_id);
        }
        nm::menu_sound() = -1;
    }
}
}  // namespace native
