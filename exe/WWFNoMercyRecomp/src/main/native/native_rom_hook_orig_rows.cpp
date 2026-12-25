// native_rom_hook_orig_rows.cpp -- Clean native C++ hook-original implementations
// for menu row rendering, Start-button skip-ahead confirmation, and per-frame menu row updates (3 functions).

#include <cstdint>
#include "lift_call.h"
#include "lift_bases.h"
#include "lifted_overrides.h"
#include "native_rom_direct.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "nm_globals.h"
#include "nm_constants.h"
#include "native_direct_call.h"
#include "nm_career_ui.h"
#include "nm_groups_ui.h"
#include "nm_libultra.h"

namespace native {
namespace {

// KSEG0 base address subtracted when converting an RDRAM pointer to a physical RDP display-list address.
constexpr u32 kKseg0Base = nm::consts::Memory::kRdramBase;

// Read-only double-precision animation constants in the menu overlay relative to nm::addr::f64_26.
constexpr u32 kRowYOffsetAddr          = nm::addr::f64_26 - 0x80u;
constexpr u32 kRowScaleFactorAddr      = nm::addr::f64_26 - 0x78u;
constexpr u32 kAlphaFadeInStepAddr     = nm::addr::f64_26 - 0x70u;
constexpr u32 kAlphaFadeOutStepAddr    = nm::addr::f64_26 - 0x68u;
constexpr u32 kSlideScalePosAddr       = nm::addr::f64_26 - 0x60u;
constexpr u32 kSlideScaleNegAddr       = nm::addr::f64_26 - 0x58u;
constexpr u32 kSlideBounceScaleAddr    = nm::addr::f64_26 - 0x50u;
constexpr u32 kAnimKind5RotScaleAddr   = nm::addr::f64_26 - 0x48u;
constexpr u32 kAnimKind38RotScaleAddr  = nm::addr::f64_26 - 0x40u;
constexpr u32 kAnimDefaultRotScaleAddr = nm::addr::f64_26 - 0x38u;

// Converts a single-precision float to an unsigned byte matching MIPS float-to-u32 truncation.
inline u8 float_to_u8_mips(f32 value) {
    if (value >= 2.1474836e9f) {
        return static_cast<u8>(LIFT_TRUNC_W_S(value - 2.1474836e9f) | static_cast<s32>(kKseg0Base));
    }
    return static_cast<u8>(LIFT_TRUNC_W_S(value));
}

}  // namespace

// Dispatches rendering of a single menu row into the display list referenced by `display_list`,
// selecting a specialized drawer by the high byte of the row's label (`label & 0xFF00`) or
// falling back to a picture block drawn on the row's wobbling quad. Appends a gSPDisplayList call
// to the row style's own display list unless the chosen drawer suppressed it, then writes back
// the updated display-list cursor.
void orig_draw_menu_row(s32 display_list, P<void> row, s32 arg2, s32 arg3) {
    const Ref<P<void>> dl_cursor(static_cast<u32>(display_list));

    const nm::view::MenuRowView row_view(row);

    const u16 label = row_view.label();
    const s32 label_low_byte = static_cast<s32>(label & 0xFFu);
    const u32 label_kind = static_cast<u32>(label & 0xFF00u);

    auto emit_end_dl = [&]() {
        const P<void> cur = dl_cursor;
        const nm::view::GfxView end_gfx(cur);
        end_gfx.w0_u() = 0xDF000000u;
        end_gfx.w1_u() = 0u;
        dl_cursor = P<void>(cur.a + nm::consts::RecordSize::kGfx);
    };

    if (native::career_hub_is_open() || native::groups_ui_is_open()) {
        emit_end_dl();
        return;
    }

    bool skip_row_dl = false;

    switch (label_kind) {
    case 0x0600u:
        native::maf_draw_text_button_row(P<s32>((&dl_cursor).a), row, label_low_byte);
        emit_end_dl();
        skip_row_dl = true;
        break;
    case 0x0700u:
        native::cfg_draw_player_setup_row(P<P<void>>((&dl_cursor).a), row);
        break;
    case 0x0800u:
        native::htm_draw_row_number(P<P<void>>((&dl_cursor).a), row);
        break;
    case 0x0900u:
        native::hfs_draw_number_caption_row(P<s32>((&dl_cursor).a), row);
        break;
    case 0x0B00u:
        native::htm_draw_title_logo_row(P<P<s32>>((&dl_cursor).a));
        skip_row_dl = true;
        break;
    case 0x0C00u:
        native::hfs_draw_scroll_bar_row(P<P<void>>((&dl_cursor).a), row);
        break;
    case 0x1000u:
        native::gce_draw_league_table_row(P<P<void>>((&dl_cursor).a), row);
        break;
    case 0x1100u:
        native::cfg_draw_two_sides_row(P<P<s32>>((&dl_cursor).a), row);
        break;
    case 0x1200u:
        native::caa_draw_bracket_row(P<P<s32>>((&dl_cursor).a), row);
        break;
    case 0x1300u:
        native::gam_draw_entrant_menu_row(P<P<void>>((&dl_cursor).a), row);
        break;
    case 0x1400u:
        native::cfg_draw_row_kind_14(P<P<void>>((&dl_cursor).a), row);
        break;
    case 0x1500u:
        native::maf_draw_order_row_marker(P<P<void>>((&dl_cursor).a), row);
        break;
    case 0x2100u:
        native::qcs_draw_vs_card_title_row(P<P<void>>((&dl_cursor).a), row);
        break;
    case 0x2400u:
        native::mn_draw_row_kind_24(P<s32>((&dl_cursor).a));
        break;
    case 0x3000u:
        native::photos_vs_screen_panel((&dl_cursor).a, row.a, arg2, arg3);
        break;
    case 0x3100u:
        native::menu_draw_row_kind_31(P<s32>((&dl_cursor).a), row);
        break;
    case 0x3200u:
        native::maf_draw_select_cursor_row(P<P<void>>((&dl_cursor).a), row, label_low_byte);
        break;
    case 0x3300u:
        native::gea_draw_row_kind_33(P<s32>((&dl_cursor).a), row);
        break;
    case 0x3400u:
        native::gea_draw_row_kind_34(P<s32>((&dl_cursor).a), row);
        break;
    case 0x5100u:
        native::ovl_draw_profile_row(P<P<s32>>((&dl_cursor).a), row);
        break;
    case 0x5500u:
        native::gea_draw_text_list_row(P<P<void>>((&dl_cursor).a), row, label_low_byte);
        break;
    case 0x5700u:
        native::maf_draw_text_list_box_row(P<P<void>>((&dl_cursor).a), row, label_low_byte);
        break;
    case 0x5800u:
    case 0x5900u:
    case 0x5A00u:
    case 0x5B00u:
        native::gce_draw_moves_page_row(P<s32>((&dl_cursor).a), row, label_low_byte);
        break;
    case 0x5C00u:
        native::ovl_draw_parameter_group_row(P<s32>((&dl_cursor).a), row);
        skip_row_dl = true;
        break;
    case 0x6200u:
        native::mn_draw_nothing_row();
        skip_row_dl = true;
        break;
    case 0x6400u:
        native::cfg_draw_button_layout_row(P<P<void>>((&dl_cursor).a), row);
        break;
    case 0x6500u:
        native::gea_draw_arena_row(P<P<void>>((&dl_cursor).a), row, label_low_byte);
        skip_row_dl = true;
        break;
    case 0x6800u:
        native::maf_draw_row_kind_68(P<P<void>>((&dl_cursor).a), row);
        break;
    case 0x6900u:
    case 0x6C00u:
        native::agm_draw_place_row(P<P<void>>((&dl_cursor).a), row);
        break;
    case 0x6A00u:
        native::htm_draw_team_size_row(P<P<void>>((&dl_cursor).a), row);
        break;
    case 0x6B00u:
        native::mn_draw_row_kind_6b();
        break;
    case 0x6D00u:
        native::mn_draw_row_kind_6d(P<s32>((&dl_cursor).a));
        break;
    case 0x7300u:
        native::cfg_draw_results_table_row(P<P<void>>((&dl_cursor).a), row);
        break;
    case 0x7400u:
        native::htm_draw_results_heading_row(P<s32>((&dl_cursor).a), row);
        break;
    case 0x7500u:
        native::tfs_draw_row_kind_75(P<P<void>>((&dl_cursor).a), row);
        break;
    case 0x7900u:
        native::chs_draw_row_kind_79(P<s32>((&dl_cursor).a), row);
        break;
    case 0x7B00u:
        native::hfs_draw_row_kind_7b(P<P<void>>((&dl_cursor).a), row);
        break;
    case 0x7C00u:
        native::gce_draw_keyboard_keys_row(P<P<s32>>((&dl_cursor).a), row);
        break;
    case 0x7D00u:
        native::rom_draw_keyboard_panel_row(P<P<void>>((&dl_cursor).a), row);
        break;
    case 0x8100u:
        native::gea_draw_framed_row(P<P<void>>((&dl_cursor).a), row);
        break;
    case 0x8300u:
        native::awa_draw_row_kind_83(P<P<void>>((&dl_cursor).a), row);
        break;
    case 0x8500u:
        native::photos_championship_panel(P<s32>((&dl_cursor).a), row, label_low_byte);
        emit_end_dl();
        skip_row_dl = true;
        break;
    case 0x8600u:
        native::htm_draw_option_row(P<P<void>>((&dl_cursor).a), row, label_low_byte);
        break;
    case 0x8700u:
        native::caa_draw_screen_39_slot_row(P<s32>((&dl_cursor).a), row, label_low_byte);
        emit_end_dl();
        skip_row_dl = true;
        break;
    case 0x8800u:
        native::maf_draw_row_kind_88(P<P<s32>>((&dl_cursor).a), row);
        break;
    case 0xF000u:
    case 0xF100u:
    case 0xF200u:
    case 0xF300u: {
        u32 text_id = static_cast<u32>(static_cast<u16>(row_view.label()));
        s32 text_style = 0;
        if (text_id <= 0xF0CDu) {
            const u32 table_off = (text_id - 0xF000u) * 4u;
            text_style = static_cast<s32>(static_cast<u16>(nm::ref<u16>(nm::addr::menu_row_text_label_styles + table_off)));
            text_id = static_cast<u32>(static_cast<u16>(nm::ref<u16>(nm::addr::menu_row_text_label_ids + table_off)));
        }
        const P<void> style = row_view.style();
        const s32 wobble_phase = static_cast<s32>(static_cast<s16>(row_view.wobble_phase()));
        const s32 row_style_points = static_cast<s32>(P<void>(nm::view::RowStyleView(style).points()).a);
        native::qcs_draw_row_text_label(
            P<s32>((&dl_cursor).a),
            static_cast<s32>(row.a),
            row_style_points,
            static_cast<s32>(text_id),
            text_style,
            wobble_phase);
        skip_row_dl = true;
        break;
    }
    case 0xFF00u:
        emit_end_dl();
        break;
    case 0x5400u:
    case 0x6600u:
    case 0x6700u:
    case 0x7800u:
    case 0x7A00u:
    case 0x8200u:
    case 0x8400u:
        // Intentionally draw nothing and fall through to the row style's display list.
        break;
    default: {
        const u32 pic_index = static_cast<u32>(static_cast<u16>(row_view.label()));
        const s32 pic_id = static_cast<s32>(static_cast<u16>(nm::ref<u16>(nm::addr::text_item_pictures + pic_index * 2u)));
        const s32 picture_block = native::gta_load_menu_picture_block(P<s32>((&dl_cursor).a), pic_id);
        const P<void> style = row_view.style();
        const s32 style_points = static_cast<s32>(P<void>(nm::view::RowStyleView(style).points()).a);
        native::eng_draw_row_wobbling_quad(P<s32>((&dl_cursor).a), row, style_points, picture_block);
        break;
    }
    }

    if (!skip_row_dl) {
        const u32 style_dl = nm::view::RowStyleView(row_view.style()).at<u32>(0);
        if (style_dl != 0u) {
            const P<void> cur = dl_cursor;
            const nm::view::GfxView call_gfx(cur);
            call_gfx.w0_u() = nm::consts::Gbi::kOpDE << 24;
            call_gfx.w1_u() = style_dl - kKseg0Base;
            dl_cursor = P<void>(cur.a + nm::consts::RecordSize::kGfx);
        }
    }
}

// Handles Start-button confirmation and skip-ahead navigation for the active menu screen `record`:
// runs the row's action on title and top-level menus, applies remembered match setup choices to
// jump straight to the VS card (or team-size/save screen) from match setup pages, handles
// tournament/card-edit/controller pages, and returns the resulting action or screen ID.
s32 orig_menu_start_skip_ahead(P<void> record, s32 action) {
    const nm::view::MenuScreenView screen_view(record);
    const s32 cursor = static_cast<s32>(static_cast<s16>(screen_view.cursor()));
    s32 screen = static_cast<s32>(static_cast<s16>(nm::menu_screen()));
    const nm::view::MenuRowView row = nm::view::MenuRowView(P<void>(screen_view.rows()).a)[cursor];

    auto run_row_action = [&]() -> s32 {
        const nm::view::MenuRowDefView def_view(row.def());
        return native::rom_do_menu_action(
            record,
            static_cast<s32>(static_cast<s16>(def_view.action())),
            static_cast<s32>(row.addr()));
    };

    auto push_current_screen = [&]() {
        native::save_push_screen_history(
            static_cast<s32>(static_cast<s16>(nm::menu_screen())),
            static_cast<s32>(static_cast<s16>(screen_view.cursor())));
    };

    if (static_cast<u32>(screen) >= 0x1Eu) {
        return screen;
    }

    switch (screen) {
    case 8:
    case 11:
    case 13:
    case 14:
    case 16:
    case 17:
    case 18:
    case 19:
    case 20:
    case 22:
    case 23:
    case 24:
    case 26:
    case 27:
        return screen;

    case 2:
    case 3:
    case 4:
    case 28:
    case 29: {
        const s32 next_screen = run_row_action();
        push_current_screen();
        return next_screen;
    }

    case 10:
        if (action == 0x44A) {
            if (static_cast<s16>(nm::select_slide_speed()) != 0 ||
                static_cast<s16>(nm::bracket_scroll_speed()) != 0) {
                const s32 history_count = static_cast<s32>(static_cast<s16>(nm::screen_history_count()));
                if (history_count > 0) {
                    nm::screen_history_count() = static_cast<s16>(history_count - 1);
                }
                return screen;
            }
            const s32 tourney_action =
                native::gce_tournament_page_action(static_cast<s32>(static_cast<u16>(row.label())));
            const s32 row_label = static_cast<s32>(static_cast<u16>(row.label()));
            if (row_label >= 0x623 && row_label < 0x625) {
                push_current_screen();
            }
            if (static_cast<s32>(nm::menu_sound()) < 0) {
                nm::menu_sound() = 0x413;
            }
            return tourney_action;
        }
        return screen;

    case 15: {
        const s32 cur = static_cast<s32>(static_cast<s16>(screen_view.cursor()));
        if (cur == 6) {
            native::save_push_screen_history(static_cast<s32>(static_cast<s16>(nm::menu_screen())), 6);
            screen = run_row_action();
        } else if (cur >= 9 && cur < 0xC) {
            screen = native::gce_card_page_edit_action(
                static_cast<s32>(static_cast<u16>(row.label()) & 0xFF7Fu));
        } else {
            screen_view.cursor() = 9;
        }
        return screen;
    }

    case 1:
        return run_row_action();

    case 0:
        native::media_play_song(0, 0, 0x50);
        nm::title_idle() = 0;
        if ((static_cast<u16>(nm::pad_held()) & 0x2000u) != 0u) {
            nm::front_end_sequence() = 0x50;
            nm::front_end_timer() = 0;
            nm::save_state() = 1;
            return screen;
        }
        return run_row_action();

    case 25:
        if (static_cast<s32>(static_cast<s16>(nm::view::MenuRowDefView(row.def()).action())) == 0x44F) {
            nm::vs_card_cursor() = 0;
            native::ctrl_set_slot_controllers_from_player_option(
                static_cast<s32>(static_cast<u16>(row.label())));
            native::gea_init_vs_card(0);
            return screen;
        }
        push_current_screen();
        native::gce_set_match_flags_from_kind();
        return static_cast<s32>(nm::consts::MenuScreenId::kEntrance);

    case static_cast<s32>(nm::consts::MenuScreenId::kArena):
    case static_cast<s32>(nm::consts::MenuScreenId::kPlayer):
    case static_cast<s32>(nm::consts::MenuScreenId::kMatchType):
    case static_cast<s32>(nm::consts::MenuScreenId::kNumber):
    case static_cast<s32>(nm::consts::MenuScreenId::kTitle):
    case static_cast<s32>(nm::consts::MenuScreenId::kRules): {
        const u32 context = static_cast<u32>(native::ovl_menu_context());
        if (context >= 8u) {
            return screen;
        }

        switch (context) {
        case 0u:
        case static_cast<u32>(nm::consts::MenuContext::kMultiPlay):
        case 3u:
        case static_cast<u32>(nm::consts::MenuContext::kHandicapOrTripleThreat):
        case static_cast<u32>(nm::consts::MenuContext::kCageLadderHardcoreA):
        case static_cast<u32>(nm::consts::MenuContext::kCageLadderHardcoreB): {
            constexpr s32 kArenaScreen = static_cast<s32>(nm::consts::MenuScreenId::kArena);
            constexpr s32 kPlayerScreen = static_cast<s32>(nm::consts::MenuScreenId::kPlayer);
            constexpr s32 kMatchTypeScreen = static_cast<s32>(nm::consts::MenuScreenId::kMatchType);
            constexpr s32 kNumberScreen = static_cast<s32>(nm::consts::MenuScreenId::kNumber);
            constexpr s32 kTitleScreen = static_cast<s32>(nm::consts::MenuScreenId::kTitle);
            constexpr s32 kRulesScreen = static_cast<s32>(nm::consts::MenuScreenId::kRules);
            const u16 screen_u16 = static_cast<u16>(static_cast<s16>(nm::menu_screen()));
            const s32 rel_screen = static_cast<s32>(static_cast<s16>(static_cast<u16>(
                screen_u16 - static_cast<u16>(nm::consts::MenuScreenId::kArena))));
            if (static_cast<u32>(rel_screen) < 0x11u) {
                switch (rel_screen) {
                case kArenaScreen - kArenaScreen:
                    nm::select_arena() = static_cast<u8>(static_cast<u8>(row.label_index()) & 0xFu);
                    break;
                case kPlayerScreen - kArenaScreen:
                    native::ctrl_set_pick_controllers_and_reset_select(
                        static_cast<s32>(static_cast<u16>(row.label())));
                    nm::remembered_player() = static_cast<s8>(static_cast<u16>(screen_view.cursor()));
                    break;
                case kMatchTypeScreen - kArenaScreen:
                    native::eng_clear_picks();
                    native::menus_set_match_type();
                    if (static_cast<s32>(static_cast<s8>(nm::remembered_choices())) !=
                        static_cast<s32>(static_cast<s16>(screen_view.cursor()))) {
                        native::maf_reset_remembered_choices(2);
                    }
                    nm::remembered_choices() = static_cast<s8>(static_cast<u16>(screen_view.cursor()));
                    break;
                case kNumberScreen - kArenaScreen:
                    native::hooks_number_confirm();
                    break;
                case kTitleScreen - kArenaScreen:
                    native::wr_set_match_title_from_label(
                        static_cast<s32>(static_cast<u16>(row.label())));
                    break;
                case kRulesScreen - kArenaScreen:
                    if (native::ovl_menu_context() == 3 && native::mn_previous_screen(0) == 0x12u) {
                        return 0x200;
                    }
                    native::hooks_rules_apply(0);
                    nm::remembered_choice_3() = 1;
                    break;
                default:
                    break;
                }
            }

            native::caa_apply_remembered_match_settings();
            if (native::awa_rules_leave_no_way_to_win(P<void>(nm::addr::rules_page_choices)) == 0) {
                screen = 0x1A;
                if ((static_cast<u32>(static_cast<s32>(nm::match_type())) &
                     nm::consts::MatchType::kMultiPlayLabel8524) != 0u &&
                    static_cast<s32>(static_cast<s16>(nm::picks_wanted())) >= 5) {
                    screen = native::ama_init_team_size_rows(0);
                } else if ((static_cast<u32>(static_cast<s32>(nm::match_type())) &
                            (nm::consts::MatchType::kRoyalRumble | nm::consts::MatchType::kMultiPlayLabel8522)) ==
                           (nm::consts::MatchType::kRoyalRumble | nm::consts::MatchType::kMultiPlayLabel8522) &&
                           (static_cast<u32>(static_cast<s32>(nm::match_type())) &
                            (nm::consts::MatchType::kMultiPlayLabel8523 | nm::consts::MatchType::kMultiPlayLabel8524)) == 0u &&
                           static_cast<s32>(static_cast<s16>(nm::picks_wanted())) == 0) {
                    native::gce_set_up_match_slots(1);
                    native::hooks_match_finalize(0);
                    nm::entrant_list_count() = static_cast<s32>(static_cast<s16>(nm::mode_number()));
                    screen = 0x19;
                }
            } else {
                native::title_save_screen(0x403, 0x1A);
            }
            push_current_screen();
            return screen;
        }

        case static_cast<u32>(nm::consts::MenuContext::kContext7):
            if (static_cast<s32>(static_cast<s16>(nm::menu_screen())) ==
                static_cast<s32>(nm::consts::MenuScreenId::kArena)) {
                nm::select_arena() = static_cast<u8>(static_cast<u8>(row.label_index()) & 0xFu);
            }
            native::caa_init_rules_page();
            native::gce_set_match_flags_from_kind();
            push_current_screen();
            return 0x1A;

        case 2u: {
            if (static_cast<u16>(nm::card_mode()) == 2u) {
                native::gce_set_match_flags_from_kind();
                push_current_screen();
                return 0x19;
            }
            const s32 cur_screen = static_cast<s32>(static_cast<s16>(nm::menu_screen()));
            if (cur_screen != static_cast<s32>(nm::consts::MenuScreenId::kArena) &&
                cur_screen != static_cast<s32>(nm::consts::MenuScreenId::kNumber)) {
                if (cur_screen == static_cast<s32>(nm::consts::MenuScreenId::kMatchType)) {
                    native::menus_set_match_type();
                    if (static_cast<s32>(static_cast<s8>(nm::remembered_choices())) !=
                        static_cast<s32>(static_cast<s16>(screen_view.cursor()))) {
                        native::maf_reset_remembered_choices(3);
                    }
                    nm::remembered_choices() = static_cast<s8>(static_cast<u16>(screen_view.cursor()));
                } else if (cur_screen == static_cast<s32>(nm::consts::MenuScreenId::kTitle)) {
                    native::wr_set_match_title_from_label(
                        static_cast<s32>(static_cast<u16>(row.label())));
                }
                native::hooks_rules_apply(1);
                if (native::awa_rules_leave_no_way_to_win(P<void>(nm::addr::rules_page_choices)) == 0) {
                    native::gce_set_match_flags_from_kind();
                    screen = 0x1A;
                } else {
                    native::title_save_screen(0x403, 0x1A);
                }
                push_current_screen();
                return screen;
            }
            return screen;
        }

        default:
            return screen;
        }
    }

    default:
        return screen;
    }
}

// Host-struct implementation of orig_update_menu_row: steps a menu row's per-frame visual state
// and writes its 3D placement transform into `place` without touching an RDRAM scratch buffer.
void orig_update_menu_row_host(P<void> row, s32 flags, nm::MenuRowPlacement* place, f32 scale, P<void> style) {
    const nm::view::MenuRowView row_view(row);
    const P<void> linked_row = row_view.linked_row_70();

    place->x = static_cast<f32>(row_view.x());
    place->y = static_cast<f32>(
        static_cast<f64>(static_cast<f32>(row_view.y())) - static_cast<f64>(nm::ref<f64>(kRowYOffsetAddr)));
    place->z = static_cast<f32>(static_cast<s16>(nm::view::MenuScreenView(style).z_offset_10()));

    const s32 row_scale_raw = static_cast<s32>(static_cast<s16>(row_view.word_5c_s()));
    place->angle_c = 0;
    place->angle_10 = 0;
    place->angle_14 = 0;
    place->word_18 =
        static_cast<f32>(static_cast<f64>(row_scale_raw) * static_cast<f64>(nm::ref<f64>(kRowScaleFactorAddr)));

    if ((static_cast<u16>(row_view.flags()) & 1u) != 0u || static_cast<s8>(nm::page_colour()) != 0) {
        row_view.alpha() = 0u;
        return;
    }

    const u16 label = row_view.label();
    const u16 label_kind = static_cast<u16>(label & 0xFF00u);
    const u32 choice_anim_scale =
        static_cast<u32>(native::menu_scale_by_row_animation(row, static_cast<s32>(static_cast<s8>(row_view.choice()))));
    const s32 stored_anim_scale =
        native::menu_scale_by_row_animation(row, static_cast<s32>(static_cast<s8>(row_view.stored_choice_s())));

    const u16 initial_flags = row_view.flags();
    const u8 anim_kind = static_cast<u8>(static_cast<u8>(nm::view::MenuRowDefView(row_view.def()).anim_flags()) & 0xFu);
    const s32 bar_accel = (anim_kind == 1u || anim_kind == 5u) ? 3 : 2;
    row_view.flags() = static_cast<u16>(initial_flags & 0xFFFEu);

    f32 target_alpha;
    if ((initial_flags & 2u) != 0u) {
        target_alpha = 0.0f;
    } else if ((initial_flags & 4u) != 0u && (flags & 1) != 0) {
        target_alpha = 128.0f;
    } else {
        target_alpha = ((flags & 0x11) != 0) ? 255.0f : 0.0f;
    }

    const u8 cur_alpha = row_view.alpha();
    if (static_cast<f32>(cur_alpha) != target_alpha) {
        const u8 fade_step = static_cast<u8>(static_cast<u8>(row_view.fade_step_59()) + 8u);
        row_view.fade_step_59() = fade_step;
        if (static_cast<f32>(static_cast<s32>(cur_alpha)) < target_alpha) {
            const f32 next_alpha = static_cast<f32>(
                static_cast<f64>(static_cast<s32>(cur_alpha)) +
                static_cast<f64>(static_cast<s32>(static_cast<s8>(fade_step))) *
                    static_cast<f64>(nm::ref<f64>(kAlphaFadeInStepAddr)));
            if (target_alpha < next_alpha) {
                row_view.alpha() = float_to_u8_mips(target_alpha);
                row_view.fade_step_59() = 0u;
            } else {
                row_view.alpha() = float_to_u8_mips(next_alpha);
            }
        } else {
            const f32 next_alpha = static_cast<f32>(
                static_cast<f64>(static_cast<s32>(cur_alpha)) -
                static_cast<f64>(static_cast<s32>(static_cast<s8>(fade_step))) *
                    static_cast<f64>(nm::ref<f64>(kAlphaFadeOutStepAddr)));
            if (next_alpha < target_alpha) {
                row_view.alpha() = float_to_u8_mips(target_alpha);
                row_view.fade_step_59() = 0u;
            } else {
                row_view.alpha() = float_to_u8_mips(next_alpha);
            }
        }
    }

    s32 next_wobble = 0;
    row_view.unlit() = 0x80u;
    if (linked_row.a != 0u) {
        next_wobble = static_cast<s32>(static_cast<s16>(nm::view::MenuRowView(linked_row).wobble_phase()));
    } else if (label_kind == 0x8100u) {
        next_wobble = static_cast<s32>(static_cast<s16>(row_view.wobble_phase()));
        row_view.unlit() = 0u;
    } else if ((flags & 0x10) != 0) {
        row_view.unlit() = 0u;
    } else if (static_cast<u8>(row_view.alpha()) == 0xFFu && (flags & 0xA) != 0) {
        const s32 cur_wobble = static_cast<s32>(static_cast<s16>(row_view.wobble_phase()));
        row_view.unlit() = 0u;
        next_wobble = (cur_wobble + 1) & 0xFF;
    }

    const u8 updated_alpha = row_view.alpha();
    row_view.wobble_phase() = static_cast<s16>(next_wobble);
    if (updated_alpha == 0u) {
        if ((static_cast<u8>(nm::view::MenuRowDefView(row_view.def()).anim_flags()) & 0xFu) != 0u) {
            const u8 saved_choice = row_view.stored_choice();
            row_view.value() = static_cast<s8>(saved_choice);
            row_view.choice() = static_cast<s8>(saved_choice);
        }
        row_view.bar_position() = static_cast<s16>(choice_anim_scale);
        row_view.bar_velocity() = 0;
        row_view.slide_speed() = 0u;
        row_view.slide_offset() = 0;
        return;
    }

    if ((static_cast<u16>(nm::view::MenuRowDefView(row_view.def()).flags()) & 0x200u) == 0u) {
        const s32 initial_slide = static_cast<s32>(static_cast<s16>(row_view.slide_offset()));
        const f32 initial_slide_f = static_cast<f32>(initial_slide);
        u16 slide_flags;

        if (linked_row.a != 0u &&
            (static_cast<u16>(nm::view::MenuRowView(linked_row).flags()) & 0x10u) != 0u) {
            row_view.slide_offset() = static_cast<s16>(nm::view::MenuRowView(linked_row).slide_offset());
            slide_flags = row_view.flags();
        } else {
            slide_flags = row_view.flags();
            if ((slide_flags & 0x10u) != 0u) {
                if ((slide_flags & 0x80u) == 0u) {
                    const s32 speed_s = static_cast<s32>(static_cast<s8>(static_cast<u8>(row_view.slide_speed())));
                    const u16 offset_u = static_cast<u16>(static_cast<s16>(row_view.slide_offset()));
                    const s32 next_offset = (initial_slide_f < 0.0f)
                        ? (static_cast<s32>(offset_u) + speed_s)
                        : (static_cast<s32>(offset_u) - speed_s);
                    row_view.slide_offset() = static_cast<s16>(next_offset);

                    const s32 updated_offset = static_cast<s32>(static_cast<s16>(row_view.slide_offset()));
                    if ((initial_slide_f < 0.0f && updated_offset < 0) ||
                        (initial_slide_f > 0.0f && updated_offset > 0)) {
                        const u32 offset_16 = static_cast<u32>(static_cast<u16>(static_cast<s16>(row_view.slide_offset())));
                        if (((offset_16 + 0x7Fu) & 0xFFFFu) >= 0xFFu) {
                            row_view.slide_speed() = 2u;
                        } else if (((offset_16 + 0x3Fu) & 0xFFFFu) >= 0x7Fu) {
                            row_view.slide_speed() = static_cast<u8>(static_cast<u8>(row_view.slide_speed()) + 1u);
                        } else {
                            row_view.slide_speed() = static_cast<u8>(static_cast<u8>(row_view.slide_speed()) - 1u);
                        }
                    } else {
                        row_view.slide_speed() = 0u;
                        row_view.slide_offset() = 0;
                    }
                } else {
                    const s32 next_offset =
                        static_cast<s32>(static_cast<u16>(static_cast<s16>(row_view.slide_offset()))) +
                        static_cast<s32>(static_cast<s8>(static_cast<u8>(row_view.slide_speed())));
                    row_view.slide_offset() = static_cast<s16>(next_offset);

                    if ((next_offset & 0x8000) != 0) {
                        const s32 updated_offset = static_cast<s32>(static_cast<s16>(row_view.slide_offset()));
                        row_view.slide_speed() = static_cast<u8>(static_cast<u8>(row_view.slide_speed()) + 8u);
                        if (updated_offset < -0x14) {
                            row_view.slide_offset() = -0x14;
                            row_view.slide_speed() = 0u;
                        }
                    } else if (initial_slide_f < 0.0f) {
                        row_view.slide_speed() = 0u;
                        row_view.slide_offset() = 0;
                    } else {
                        row_view.slide_speed() = static_cast<u8>(static_cast<u8>(row_view.slide_speed()) - 1u);
                    }
                }

                if (static_cast<s16>(row_view.slide_offset()) == 0 &&
                    static_cast<s8>(static_cast<u8>(row_view.slide_speed())) == 0) {
                    row_view.flags() = static_cast<u16>(static_cast<u16>(row_view.flags()) & 0xFFEFu);
                }
                slide_flags = row_view.flags();
            }
        }

        if ((slide_flags & 0x80u) != 0u) {
            if (static_cast<s16>(row_view.slide_offset()) == 0 &&
                static_cast<s8>(static_cast<u8>(row_view.slide_speed())) == 0) {
                row_view.flags() = static_cast<u16>(slide_flags & 0xFF7Fu);
            }
        } else {
            const nm::view::MenuRowDefView def_view(row_view.def());
            s32 target_x;
            s32 target_y;
            if ((static_cast<u8>(def_view.anim_flags()) & 0x20u) != 0u) {
                target_x = static_cast<s32>(static_cast<s16>(row_view.list_top()));
                target_y = static_cast<s32>(static_cast<s16>(row_view.list_count()));
            } else {
                target_x = static_cast<s32>(static_cast<s16>(def_view.x()));
                target_y = static_cast<s32>(static_cast<s16>(def_view.y()));
            }

            s32 interp_t = static_cast<s32>(static_cast<s16>(row_view.slide_offset()));
            if (interp_t > 0 || initial_slide_f > 0.0f) {
                const nm::view::MenuRowDefView cur_def(row_view.def());
                if ((static_cast<u8>(cur_def.anim_flags()) & 0x20u) == 0u) {
                    const f64 delta_scale =
                        static_cast<f64>((static_cast<s32>(static_cast<u16>(cur_def.word_4())) -
                                          static_cast<s32>(static_cast<s16>(row_view.word_5c_s()))) *
                                         interp_t) *
                        static_cast<f64>(nm::ref<f64>(kSlideScalePosAddr));
                    place->word_18 =
                        static_cast<f32>(static_cast<f64>(place->word_18) + delta_scale);
                }
            } else {
                const bool is_neg = (interp_t < 0) || (initial_slide_f < 0.0f);
                interp_t += 0x7F;
                if (is_neg) {
                    const s32 row_scale = static_cast<s32>(static_cast<s16>(row_view.word_5c_s()));
                    const s32 def_scale =
                        static_cast<s32>(static_cast<u16>(nm::view::MenuRowDefView(row_view.def()).word_4()));
                    const f32 new_scale = static_cast<f32>(
                        static_cast<f64>(place->word_18) +
                        static_cast<f64>((def_scale - row_scale) * interp_t) *
                            static_cast<f64>(nm::ref<f64>(kSlideScaleNegAddr)));
                    place->word_18 = new_scale;
                    if ((static_cast<u8>(nm::view::MenuRowDefView(row_view.def()).anim_flags()) & 0x20u) != 0u) {
                        const s32 speed_s = static_cast<s32>(static_cast<s8>(static_cast<u8>(row_view.slide_speed())));
                        if (speed_s != 0) {
                            const f64 base_scale = static_cast<f64>(new_scale);
                            const f64 extra =
                                static_cast<f64>(speed_s - 6) *
                                static_cast<f64>(nm::ref<f64>(kSlideBounceScaleAddr)) *
                                base_scale;
                            place->word_18 = static_cast<f32>(extra + base_scale);
                        }
                    }
                } else {
                    interp_t = 0;
                }
            }

            const f32 target_x_f = static_cast<f32>(target_x);
            const f32 interp_t_f = static_cast<f32>(interp_t);
            place->x = static_cast<f32>(
                place->x +
                ((target_x_f - static_cast<f32>(row_view.x())) * interp_t_f * 0.007874016f));

            const f32 target_y_f = static_cast<f32>(target_y);
            place->y = static_cast<f32>(
                place->y +
                ((target_y_f - static_cast<f32>(row_view.y())) * interp_t_f * 0.007874016f));

            if (static_cast<s16>(row_view.slide_offset()) == 0) {
                const u16 snap_flags = row_view.flags();
                if ((snap_flags & 0x40u) != 0u) {
                    const nm::view::MenuRowDefView snap_def(row_view.def());
                    row_view.flags() = static_cast<u16>(snap_flags & 0xFFBFu);
                    row_view.x() = target_x_f;
                    row_view.y() = target_y_f;
                    row_view.word_5c_s() = static_cast<s16>(static_cast<u16>(snap_def.word_4()));
                    const nm::view::MenuRowDefView post_def(row_view.def());
                    if ((static_cast<u8>(post_def.anim_flags()) & 0x10u) != 0u &&
                        static_cast<u16>(row_view.kind_data()) == 2u) {
                        row_view.kind_data() = 0u;
                    }
                }
                const u16 cur_label = row_view.label();
                if ((cur_label & 0xFF00u) == 0x3200u && (cur_label & 0x40u) != 0u) {
                    row_view.label() = static_cast<u16>(cur_label & 0xFF1Fu);
                }
                const u16 hide_flags = row_view.flags();
                if ((hide_flags & 0x20u) != 0u) {
                    row_view.flags() = static_cast<u16>((hide_flags & 0xFFDFu) | 1u);
                    row_view.alpha() = 0u;
                }
            }
        }
    }

    if ((static_cast<u8>(nm::view::MenuRowDefView(row_view.def()).anim_flags()) & 0xFu) != 0u) {
        const s32 bar_vel = static_cast<s32>(static_cast<s16>(row_view.bar_velocity()));
        if (bar_vel != 0) {
            row_view.bar_position() = static_cast<s16>(
                static_cast<u16>(static_cast<s16>(row_view.bar_position())) + static_cast<u16>(bar_vel));
            const s32 next_vel = (bar_vel < 0) ? (bar_vel - bar_accel) : (bar_vel + bar_accel);
            row_view.bar_velocity() = static_cast<s16>(next_vel);

            const s32 updated_vel = static_cast<s32>(static_cast<s16>(row_view.bar_velocity()));
            const s32 cur_bar = static_cast<s32>(static_cast<s16>(row_view.bar_position()));
            if ((updated_vel < 0 && cur_bar < static_cast<s32>(choice_anim_scale)) ||
                (updated_vel > 0 && static_cast<s32>(choice_anim_scale) < cur_bar)) {
                const u8 saved_choice = row_view.stored_choice();
                row_view.bar_position() = static_cast<s16>(stored_anim_scale);
                row_view.bar_velocity() = 0;
                row_view.value() = static_cast<s8>(saved_choice);
                row_view.choice() = static_cast<s8>(saved_choice);
                if (row == P<void>(nm::vs_card_rows())) {
                    row_view.alpha() = float_to_u8_mips(target_alpha);
                }
            }
        } else {
            const s32 val = static_cast<s32>(static_cast<s8>(row_view.value()));
            const s32 ch = static_cast<s32>(static_cast<s8>(row_view.choice()));
            if (val != ch) {
                const u16 limit_flags = row_view.flags();
                row_view.bar_velocity() = (val >= ch) ? static_cast<s16>(-1) : static_cast<s16>(1);
                const s32 max_limit = static_cast<s32>((limit_flags >> 8) & 0xFu);
                const s32 min_limit = static_cast<s32>((limit_flags >> 12) & 0xFu);
                if (max_limit == min_limit) {
                    row_view.stored_choice() = static_cast<u8>(static_cast<s8>(row_view.choice()));
                } else {
                    const s32 cur_choice = static_cast<s32>(static_cast<s8>(row_view.choice()));
                    if (max_limit < cur_choice) {
                        row_view.stored_choice() = static_cast<u8>(min_limit);
                    } else if (cur_choice >= min_limit) {
                        row_view.stored_choice() = static_cast<u8>(cur_choice);
                    } else {
                        row_view.stored_choice() = static_cast<u8>(max_limit);
                    }
                }
            }
        }
    }

    place->word_18 = static_cast<f32>(place->word_18 * scale);

    const u8 final_anim_flags = nm::view::MenuRowDefView(row_view.def()).anim_flags();
    const u8 final_anim_kind = static_cast<u8>(final_anim_flags & 0xFu);
    if (final_anim_kind == 1u) {
        if ((final_anim_flags & 0x40u) != 0u) {
            place->y = static_cast<f32>(
                place->y +
                static_cast<f32>(static_cast<s16>(row_view.bar_position())));
        }
        if ((static_cast<u8>(nm::view::MenuRowDefView(row_view.def()).anim_flags()) & 0x80u) != 0u) {
            place->x = static_cast<f32>(
                place->x +
                static_cast<f32>(static_cast<s16>(row_view.bar_position())));
        }
    } else if (final_anim_kind == 5u) {
        const s32 bar_lo = static_cast<s32>(static_cast<u8>(row_view.bar_position_lo()));
        const s32 angle_delta = LIFT_TRUNC_W_D(
            static_cast<f64>(bar_lo * 0xB4) * static_cast<f64>(nm::ref<f64>(kAnimKind5RotScaleAddr)));
        if ((final_anim_flags & 0x40u) != 0u) {
            place->angle_c = nm_arg<s32>(
                static_cast<f32>(nm_arg<f32>(place->angle_c) - static_cast<f32>(angle_delta)));
        }
        if ((static_cast<u8>(nm::view::MenuRowDefView(row_view.def()).anim_flags()) & 0x80u) != 0u) {
            place->angle_10 = nm_arg<s32>(
                static_cast<f32>(nm_arg<f32>(place->angle_10) - static_cast<f32>(angle_delta)));
        }
    } else {
        const u8 kind_check =
            static_cast<u8>(static_cast<u8>(nm::view::MenuRowDefView(row_view.def()).anim_flags()) & 0xFu);
        f64 rot_f;
        if (kind_check == 3u || kind_check == 8u) {
            const s32 phase = ((static_cast<s32>(static_cast<s16>(row_view.bar_position())) * 2) & 0xFF) * 0xB4;
            rot_f = static_cast<f64>(phase) * static_cast<f64>(nm::ref<f64>(kAnimKind38RotScaleAddr));
        } else {
            const s32 bar_lo = static_cast<s32>(static_cast<u8>(row_view.bar_position_lo()));
            rot_f = static_cast<f64>(bar_lo * 0xB4) * static_cast<f64>(nm::ref<f64>(kAnimDefaultRotScaleAddr));
        }
        const s32 angle_delta = LIFT_TRUNC_W_D(rot_f);
        if ((static_cast<u8>(nm::view::MenuRowDefView(row_view.def()).anim_flags()) & 0x40u) != 0u) {
            place->angle_c = nm_arg<s32>(
                static_cast<f32>(nm_arg<f32>(place->angle_c) + static_cast<f32>(angle_delta)));
        }
        if ((static_cast<u8>(nm::view::MenuRowDefView(row_view.def()).anim_flags()) & 0x80u) != 0u) {
            place->angle_10 = nm_arg<s32>(
                static_cast<f32>(nm_arg<f32>(place->angle_10) + static_cast<f32>(angle_delta)));
        }
    }
}

// Steps a menu row's per-frame visual state and writes its 3D placement transform into `place`:
// populates base position and scale from `row` and `style`, eases alpha fade toward the highlight
// target, updates wobble phase and slide interpolation (inheriting from any linked sibling row),
// advances animated bar/value transitions with min/max wrapping, and applies final scale and
// animation-kind rotation or axis offsets.
void orig_update_menu_row(P<void> row, s32 flags, P<void> place, f32 scale, P<void> style) {
    nm::MenuRowPlacement host_place{};
    orig_update_menu_row_host(row, flags, &host_place, scale, style);
    const nm::view::PlacementView place_view(place);
    place_view.x() = host_place.x;
    place_view.y() = host_place.y;
    place_view.z() = host_place.z;
    place_view.angle_c() = host_place.angle_c;
    place_view.angle_10() = host_place.angle_10;
    place_view.angle_14() = host_place.angle_14;
    place_view.word_18() = host_place.word_18;
}

}  // namespace native
