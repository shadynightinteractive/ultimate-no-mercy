// native_rom_hook_orig_menus.cpp -- Clean native C++ original-tier and hook-original
// implementations for close-up scene cleanup, tag corner handover, menu row setup,
// menu confirmation, menu text/overlay rendering, and match record construction (8 functions).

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
#include "native_roster.h"
#include "nm_custom_groups.h"
#include "nm_libultra.h"
#include "../arcade_hd_overlay.h"
#include "../arcade_pack_logos.h"

namespace native {
namespace {

// Exhibition match-type label/help table entry (4 bytes: u16 label, u16 help_text).
struct ExhibitionMatchLabelView : nm::view::ViewBase {
    using ViewBase::ViewBase;
    static constexpr u32 kStride = 4u;
    template <class I>
    constexpr ExhibitionMatchLabelView operator[](I idx) const {
        return ExhibitionMatchLabelView(a + static_cast<u32>(idx) * kStride);
    }
    Ref<u16> label() const { return at<u16>(0); }
    Ref<u16> help_text() const { return at<u16>(2); }
};

// Menu text draw-queue slot (12 bytes: item pointer, fade level, flags, requested-this-frame).
struct TextQueueSlotView : nm::view::ViewBase {
    using ViewBase::ViewBase;
    static constexpr u32 kStride = 0xCu;
    template <class I>
    constexpr TextQueueSlotView operator[](I idx) const {
        return TextQueueSlotView(a + static_cast<u32>(idx) * kStride);
    }
    Ref<P<void>> item() const { return at<P<void>>(0); }
    Ref<s16> fade() const { return at<s16>(4); }
    Ref<u16> fade_u() const { return at<u16>(4); }
    Ref<u16> flags() const { return at<u16>(6); }
    Ref<s32> requested() const { return at<s32>(8); }
};

// Header of a queued menu text draw group (pointer to entry array and entry count).
struct TextDrawGroupView : nm::view::ViewBase {
    using ViewBase::ViewBase;
    Ref<P<void>> entries() const { return at<P<void>>(0); }
    Ref<u32> count() const { return at<u32>(4); }
};

// Single entry inside a menu text draw group (12 bytes: text/picture id, x, y, extra, style).
struct TextDrawEntryView : nm::view::ViewBase {
    using ViewBase::ViewBase;
    static constexpr u32 kStride = 0xCu;
    template <class I>
    constexpr TextDrawEntryView operator[](I idx) const {
        return TextDrawEntryView(a + static_cast<u32>(idx) * kStride);
    }
    Ref<s32> text_id() const { return at<s32>(0); }
    Ref<s16> x() const { return at<s16>(4); }
    Ref<s16> y() const { return at<s16>(6); }
    Ref<u16> style() const { return at<u16>(0xA); }
};

// Fixed RAM offsets for close-up / backstage scene geometry buffers relative to named globals.
constexpr u32 kClosePrimaryDlAddr = nm::addr::arena_frame_count + 0xECu;
constexpr u32 kClosePrimaryPartsAddr = nm::addr::arena_frame_count + 0xF0u;
constexpr u32 kCloseSecondaryDlAddr = nm::addr::stage_quintet_bones - 0x31Cu;
constexpr u32 kCloseSecondaryPartsAddr = nm::addr::stage_quintet_bones - 0x318u;
constexpr u32 kStageQuintetPartsAddr = nm::addr::stage_quintet_bones + 0x3Du * nm::consts::RecordSize::kBone;
constexpr u32 kBackstageBreakPartsAddr = nm::addr::backstage_break_piece_bones + 0x7C0u;
constexpr u32 kTronAnimParts0Addr = nm::addr::tron_anim_frames_0 + 0x48u;
constexpr u32 kTronAnimParts1Addr = nm::addr::tron_anim_frames_1 + 0x40u;

}  // namespace

// Releases all dynamically allocated close-up / backstage scene geometry for the active
// close-up scene index: primary and optional secondary scene model parts, the 61 stage
// quintet prop meshes, the 9 breakable backstage piece meshes, both animated Titantron
// frame banks, and finally hides the close-up scene.
void orig_func_80020940(void) {
    const s32 initial_scene = (s32)(s16)nm::closeup_scene_index();
    const s32 primary_count = (s32)(s16)P<s16>(lift_bases.arena_close + 0x2334u)[initial_scene];
    native::chs_free_model_parts((s32)kClosePrimaryPartsAddr, (s32)Ref<s32>(kClosePrimaryDlAddr), primary_count);

    const s32 scene_idx = (s32)(s16)nm::closeup_scene_index();
    const s32 has_secondary = (s32)P<s32>(lift_bases.arena_close + 0x2354u)[scene_idx];
    nm::ref<s32>(kClosePrimaryDlAddr) = 0;
    if (has_secondary != 0) {
        const s32 secondary_dl = (s32)Ref<s32>(kCloseSecondaryDlAddr);
        const s32 secondary_count = (s32)(s16)P<s16>(lift_bases.arena_close + 0x23CCu)[scene_idx];
        native::chs_free_model_parts((s32)kCloseSecondaryPartsAddr, secondary_dl, secondary_count);
        nm::ref<s32>(kCloseSecondaryDlAddr) = 0;
    }

    for (u32 i = 0; i < 0x3Du; ++i) {
        native::glc_free_part_meshes(
            P<void>(nm::addr::stage_quintet_bones + i * nm::consts::RecordSize::kBone),
            P<void>(kStageQuintetPartsAddr + i * nm::consts::RecordSize::kModelPart));
    }

    for (u32 i = 0; i < 9u; ++i) {
        native::glc_free_part_meshes(
            P<void>(nm::addr::backstage_break_piece_bones + i * nm::consts::RecordSize::kBone),
            P<void>(kBackstageBreakPartsAddr + i * nm::consts::RecordSize::kModelPart));
    }

    for (u32 i = 0; i < (u32)(u16)P<u16>(lift_bases.arena_close + 0x2738u)[(s32)(s16)nm::closeup_scene_index()]; ++i) {
        const Ref<s32> frame_dl = P<s32>(nm::addr::tron_anim_frames_0)[(s32)i];
        native::chs_free_model_parts((s32)(kTronAnimParts0Addr + i * nm::consts::RecordSize::kModelPart), (s32)frame_dl, 1);
        frame_dl = 0;
    }

    for (u32 i = 0; i < (u32)(u16)P<u16>(lift_bases.arena_close + 0x27CCu)[(s32)(s16)nm::closeup_scene_index()]; ++i) {
        const Ref<s32> frame_dl = P<s32>(nm::addr::tron_anim_frames_1)[(s32)i];
        native::chs_free_model_parts((s32)(kTronAnimParts1Addr + i * nm::consts::RecordSize::kModelPart), (s32)frame_dl, 1);
        frame_dl = 0;
    }

    native::close_scene_show(0);
}

// Populates the Exhibition / Match Type menu page (screen 7) for the active menu context:
// clears the lower 10 match-type bits, selects the context's list of match-type row kinds,
// assigns each visible row's label, help text, and horizontal position, hides unused rows
// up to slot 17, and restores the remembered match-type cursor.
void orig_init_exhibition_page(void) {
    const nm::view::MenuRowView rows((u32)(s32)nm::exhibition_screen_rows());
    nm::match_type() = (s32)nm::match_type() & ~static_cast<s32>(nm::consts::MatchType::kSelectionMask);

    u32 row_list_addr;
    switch ((u32)native::ovl_menu_context()) {
    case 15u: row_list_addr = nm::addr::exhibition_rows_context_15; break;
    case 0u:  row_list_addr = nm::addr::exhibition_rows_context_0; break;
    case static_cast<u32>(nm::consts::MenuContext::kMultiPlay):
        row_list_addr = nm::addr::exhibition_rows_context_1; break;
    case 2u:  row_list_addr = nm::addr::exhibition_rows_context_2; break;
    case static_cast<u32>(nm::consts::MenuContext::kHandicapOrTripleThreat):
        row_list_addr = nm::addr::exhibition_rows_context_4; break;
    case static_cast<u32>(nm::consts::MenuContext::kCageLadderHardcoreA):
    case static_cast<u32>(nm::consts::MenuContext::kCageLadderHardcoreB):
        row_list_addr = nm::addr::exhibition_rows_context_5_6; break;
    case 3u:  row_list_addr = nm::addr::exhibition_rows_context_3; break;
    default:  row_list_addr = nm::addr::exhibition_rows_default; break;
    }

    const P<s8> row_list(row_list_addr);
    const ExhibitionMatchLabelView match_labels(nm::addr::exhibition_match_type_labels);
    s32 row_count = 0;
    while ((s32)(s8)row_list[row_count] >= 0) {
        const s32 kind = (s32)(s8)row_list[row_count];
        const nm::view::MenuRowView row = rows[row_count];
        row.label() = (u16)match_labels[kind].label();
        row.help_text() = (u16)match_labels[(s32)(s8)row_list[row_count]].help_text();

        if (native::ovl_menu_context() != 2) {
            row.x() = 0.0f;
        } else if (row_count < 6) {
            row.x() = -85.0f;
        }

        row.flags() = (u16)((u16)row.flags() & 0xFFF0u);
        ++row_count;
    }

    const nm::view::MenuScreenView screen(nm::addr::exhibition_screen_record);
    if ((s32)(s16)screen.cursor() >= row_count) {
        screen.cursor() = 0;
    }

    for (s32 i = row_count; i < static_cast<s32>(nm::consts::kMatchTypePageLastRow); ++i) {
        const nm::view::MenuRowView row = rows[i];
        row.flags() = (u16)((u16)row.flags() | 1u);
    }

    const s32 remembered = (s32)(s8)nm::remembered_choices();
    nm::match_type_cursor() = (remembered >= 0) ? (s16)remembered : (s16)0;
}

// Steps wrestler state 147 (tag partner entering at the corner): snaps the incoming partner
// to the apron rope line and plays the tag-in climb animation (phase 0), hands over legal-man
// status when the initial climb finishes (phase 1), selects the left or right turnbuckle entry
// animation from the corner angle delta (phase 2), and completes the legal-man handover into
// turnbuckle state 10 once the entry animation ends (phase 3).
void orig_wrestler_state_147_tagged_in_at_corner(P<void> step) {
    const nm::view::StepContextView step_view(step);
    const P<void> his_record = step_view.his_record();
    const s32 phase = nm::view::WrestlerView(his_record).phase();

    auto start_anim_and_advance = [&](P<void> wrestler, u32 anim_file) {
        native::ama_start_animation(wrestler, anim_file, 2);
        native::cfg_release_held_object(step_view.his_record(), 0);
        const nm::view::WrestlerView current(step_view.his_record());
        current.phase() = (s32)current.phase() + 1;
    };

    switch (phase) {
    case 0: {
        native::phys_snap_to_rope_line(his_record, P<void>(his_record.a + 0xFCu));
        const nm::view::WrestlerView w(step_view.his_record());
        const s32 zone_index = w.zone_index();
        w.facing() = (s32)P<s32>(nm::addr::side_angles_2)[zone_index];
        start_anim_and_advance(step_view.his_record(), 0x327Bu);
        break;
    }
    case 1: {
        if (native::maf_on_animation_ending(step, 0) != 0) {
            native::gea_hand_over_legal_man(step_view.his_record());
        }
        break;
    }
    case 2: {
        const nm::view::WrestlerView w(his_record);
        const s32 corner = (s32)(s16)w.corner();
        const s32 facing = w.facing();
        const s32 corner_angle = (s32)P<s32>(nm::addr::corner_angles_2)[corner];
        const s32 angle_delta = native::math_angle_difference(corner_angle, facing);
        const s32 magnitude = native::math_iabs(angle_delta);
        const u32 anim_file = (magnitude >= 0x400) ? 0x327Fu : 0x327Eu;
        start_anim_and_advance(step_view.his_record(), anim_file);
        break;
    }
    case 3: {
        if ((s16)nm::view::WrestlerView(his_record).anim_frames_left() <= 0) {
            native::gea_hand_over_legal_man(his_record);
            native::ama_start_animation(step_view.his_record(), 0x2F3Cu, 2);
            native::wh_change_state((s32)P<void>(step_view.his_record()).a,
                static_cast<s32>(nm::consts::WrestlerStateId::kTurnbuckle));
            nm::view::WrestlerView(step_view.his_record()).phase() = phase;
            nm::view::WrestlerView(step_view.his_record()).slide_steps() = 0;
        }
        break;
    }
    default:
        break;
    }
}

// Processes confirmation, cancel, and L/R tab input for the highlighted menu row `menu_row`
// on screen `arg0`, executing the row's action or back-navigation handler, updating screen
// history and menu sound cues, and returning the resulting next-screen ID (or -1).
s32 orig_confirm_menu_item(s32 arg0, P<void> menu_row) {
    const nm::view::MenuRowView row_view(menu_row);
    const u16 pad_pressed = nm::pad_pressed();

    if ((pad_pressed & 0x9000u) != 0u) {
        const s16 row_action_def = nm::view::MenuRowDefView(row_view.def()).action();
        if (row_action_def >= 0) {
            s32 prev_history = -1;
            s32 action;
            if ((pad_pressed & 0x1000u) != 0u) {
                action = native::hooks_pages_skip(P<void>((u32)arg0), (s32)row_action_def);
            } else {
                prev_history = (s32)(s16)nm::screen_history_count();
                native::save_push_screen_history(
                    (s32)(s16)nm::menu_screen(),
                    (s32)(s16)nm::view::MenuScreenView(arg0).cursor());
                action = (s32)(s16)nm::view::MenuRowDefView(row_view.def()).action();
            }

            const s32 next_screen = native::hooks_menu_action(action, arg0, (s32)menu_row.a);
            const u16 pad_after = nm::pad_pressed();
            nm::screen_changed() = 1;
            if ((pad_after & 0x1000u) == 0u) {
                if ((s32)(s16)nm::screen_history_count() != prev_history && (s32)nm::menu_sound() < 0) {
                    nm::menu_sound() = 0x402;
                }
            }
            return next_screen;
        }
    }

    const u16 pad_active = (u16)(nm::pad_pressed() | nm::pad_repeat());
    if ((pad_active & 0x4000u) != 0u) {
        const s32 back_action = native::rom_menu_back_action(P<void>((u32)arg0), menu_row);
        if (back_action == 0x200 && (s32)(s16)nm::screen_history_count() > 0) {
            nm::menu_sound() = 0x403;
        }
        if (back_action >= 0 && back_action != 0x200) {
            if (back_action != (s32)(s16)nm::menu_screen()) {
                const s32 next_screen = native::hooks_menu_action(back_action, arg0, (s32)menu_row.a);
                nm::screen_changed() = 1;
                return next_screen;
            }
        }
        return back_action;
    }

    s32 next_screen = nm::consts::kNoNextScreen;
    if ((s16)nm::view::MenuRowDefView(row_view.def()).action() >= 0) {
        if ((pad_active & 0x20u) != 0u) {
            next_screen = native::menus_confirm_match_setup(P<void>((u32)arg0), 0);
        } else if ((pad_active & 0x10u) != 0u) {
            next_screen = native::menus_confirm_match_setup(P<void>((u32)arg0), 1);
        }
    }
    return next_screen;
}

// Renders all queued menu text items, screen fades, letterbox bars, scene overlays, VS card,
// and previous-frame backdrop into the display list referenced by `display_list`, stepping
// each text slot's fade alpha and retiring expired requests before terminating the list.
void orig_draw_menu_text_queue(s32 display_list, s32 fade) {
    const Ref<P<void>> dl_cursor(static_cast<u32>(display_list));
    const P<void> start_dl = dl_cursor;

    nm::menu_vertex_buffer_flip() = (s32)nm::menu_vertex_buffer_flip() ^ 1;
    nm::menu_chain_bone_inner_display_list() = (s32)start_dl.a;
    native::cam_position_at_menu_target((s32)nm::addr::menu_chain_bone_inner_matrix);

    s32 fade_level = fade;
    if (fade_level >= 0x100) {
        fade_level = 0xFF;
    }
    if (fade_level < 0) {
        const s32 pre_fade = (fade_level < -0xFF) ? -0x100 : fade_level;
        native::awa_draw_screen_fade(P<s32>((&dl_cursor).a), pre_fade);
    }

    {
        const P<void> cur_dl = dl_cursor;
        const nm::view::GfxView gfx(cur_dl);
        gfx.w0_u() = nm::consts::Gbi::kOpDE << 24;
        gfx.w1_u() = 0x000F36C8u;
        dl_cursor = P<void>(cur_dl.a + nm::consts::RecordSize::kGfx);
    }

    const TextQueueSlotView slots((u32)(s32)nm::sprite_fades());
    for (s32 i = 0; i < 0x60; ++i) {
        const TextQueueSlotView slot = slots[i];
        if (P<void>(slot.item()).a != 0u) {
            const s32 req_fade = (s32)(s16)slot.fade();
            if (req_fade > 0) {
                if ((s32)slot.requested() == 0 && ((u16)slot.flags() & 8u) != 0u) {
                    slot.fade() = 0;
                }
                native::hooks_sprite_draw(
                    &dl_cursor,
                    slot.item(),
                    (s32)(s16)slot.fade(),
                    (s32)(u16)slot.flags());
                const s32 fade_step = native::chs_text_fade_step((s32)(u16)slot.flags(), 0x10u);
                const s32 next_fade = (s32)(u16)slot.fade_u() - fade_step;
                slot.fade() = (s16)next_fade;
                if ((next_fade & 0x8000) != 0) {
                    slot.fade() = 0;
                }
            } else {
                if (req_fade < -4) {
                    native::ui_drop_text_draw_request(slot.ptr());
                }
                slot.fade() = (s16)((u16)slot.fade_u() - 1u);
            }
            slot.requested() = 0;
        }
    }

    auto draw_post_fade = [&]() {
        if (fade_level > 0) {
            native::awa_draw_screen_fade(P<s32>((&dl_cursor).a), fade_level);
        } else if (fade_level < -0xFF) {
            native::awa_draw_screen_fade(P<s32>((&dl_cursor).a), -0x100 - fade_level);
        }
    };

    draw_post_fade();

    const s32 letterbox_level = nm::intro_set();
    if (letterbox_level != 0) {
        native::tfs_draw_letterbox_bars(&dl_cursor, letterbox_level);
    }

    native::gta_draw_scene_overlays(P<s32>((&dl_cursor).a));
    draw_post_fade();

    if ((s32)nm::entrant_word() != 0) {
        native::vs_screen_card(&dl_cursor, 0xFF, 0xFF);
    }

    if ((s32)nm::scene_fade_value() != 0) {
        native::ama_draw_previous_frame_backdrop(&dl_cursor, 0);
    }

    const P<void> cur_dl = dl_cursor;
    const nm::view::GfxView end_gfx(cur_dl);
    end_gfx.w0_u() = 0xDF000000u;
    end_gfx.w1_u() = 0u;
    const P<void> next_dl(cur_dl.a + nm::consts::RecordSize::kGfx);
    dl_cursor = next_dl;
    nm::ref<s32>(nm::addr::scene_front_layer_flag) = 0;
}

// Emits RDP commands for one queued menu text/widget request group `request` at alpha `level`
// and draw `flags` into `*display_list`: sets primitive alpha and white environment colour,
// then dispatches each entry by ID category (direct string, story/menu string ID, picture,
// blinking prompt, zooming picture, league line, results backdrop/panel, superstar profile,
// or fixed scene text table entry) before writing back the updated display list pointer.
void orig_draw_text_request(P<P<void>> display_list, P<void> request, s32 level, s32 flags) {
    const Ref<P<void>> dl_cursor(display_list.a);

    const P<void> start_dl = dl_cursor;
    const nm::view::GfxView init_gfx(start_dl);
    init_gfx[0].w0_u() = 0xFA000000u;
    init_gfx[0].w1() = level & 0xFF;
    init_gfx[1].w0_u() = nm::consts::Gbi::kSetEnvColor;
    init_gfx[1].w1() = -0x100;
    dl_cursor = P<void>(start_dl.a + 2u * nm::consts::RecordSize::kGfx);

    const TextDrawGroupView group(request);
    const TextDrawEntryView entries(group.entries());
    if ((u32)group.count() != 0u) {
        const s32 flags_u16 = flags & 0xFFFF;
        u32 drawn = 0u;
        do {
            const TextDrawEntryView entry = entries[drawn];
            const s32 text = entry.text_id();
            const s32 id = text & 0xEFFFFFFF;

            if (id < 0) {
                native::sls_draw_text_with_effect(
                    P<s32>((&dl_cursor).a),
                    id,
                    (s32)(s16)entry.x(),
                    (s32)(s16)entry.y(),
                    level,
                    (u16)entry.style(),
                    flags_u16);
            } else if ((u32)(id - 0xF0CF) < 0x884u) {
                const s32 text_str = native::story_card_text(id);
                native::sls_draw_text_with_effect(
                    P<s32>((&dl_cursor).a),
                    text_str,
                    (s32)(s16)entry.x(),
                    (s32)(s16)entry.y(),
                    level,
                    (u16)entry.style(),
                    flags_u16);
            } else {
                switch ((u32)(text & 0xFF00)) {
                case 0x0000u:
                    if (id == 0xF) {
                        native::pmc_draw_blink_prompt(P<s32>((&dl_cursor).a));
                    } else {
                        const s32 pic_id = (s32)(u16)P<u16>(nm::addr::text_item_pictures)[id];
                        native::gam_draw_menu_picture_at(
                            &dl_cursor,
                            pic_id,
                            (s32)(s16)entry.x(),
                            (s32)(s16)entry.y(),
                            (s32)(s16)level,
                            flags_u16);
                    }
                    break;
                case 0x0A00u:
                    native::htm_draw_zooming_picture(
                        P<P<s32>>((&dl_cursor).a),
                        text & 0xF,
                        (s32)(s16)entry.x(),
                        (s32)(s16)entry.y(),
                        level);
                    break;
                case 0x1300u:
                    native::qcs_draw_league_table_line(
                        P<s32>((&dl_cursor).a),
                        text & 0xFF,
                        (s32)(s16)entry.y(),
                        (s32)(u16)entry.style());
                    break;
                case 0x1500u:
                    native::ssd_draw_results_backdrop(&dl_cursor, text & 0xFF, (s32)(s16)entry.y());
                    break;
                case 0x2200u:
                    native::cfg_draw_results_panel(&dl_cursor, text & 0xFF, (s32)(s16)entry.y(), (u32)level);
                    break;
                case 0x3100u: {
                    if ((text & 0x00400000) != 0) {
                        const s32 pack_idx = text & 0xFF;
                        std::string pname;
                        bool is_mod = false;
                        s32 wcnt = 0;
                        if (native::roster_sel_pack_info(pack_idx, pname, is_mod, wcnt)) {
                            // Draw native No Mercy name plate at bottom (purple for ROMs, teal for Mods)
                            const s32 plate_id = is_mod ? 0x0A01 : 0x0101;
                            native::roster_select_name_panel(P<s32>((&dl_cursor).a), level, plate_id);
                            u32 dl = static_cast<u32>(static_cast<P<void>>(dl_cursor).a);
                            nm::view::GfxView(dl)[0].w0() = (s32)0xDE000000u;
                            nm::view::GfxView(dl)[0].w1() = 0x000F37B0;
                            nm::view::GfxView(dl)[1].w0() = (s32)0xFA000000u;
                            nm::view::GfxView(dl)[1].w1() = level & 0xFF;
                            dl += 0x10u;
                            native::ssd_draw_text_centred_scaled_dl(
                                dl, native::roster_sel_pack_name_rdram(pack_idx),
                                0x7D, 0xC6, level, 0x8030, 0xA5, 0x12);
                            native::ssd_draw_text_centred_scaled_dl(
                                dl, native::roster_sel_pack_count_rdram(pack_idx),
                                0x110, 0xC6, level, 0x430, 0x6A, 0x12);
                            dl_cursor = P<void>(dl);
                        }
                        break;
                    }
                    const s32 ordinal = text & 0xFF;
                    const s32 wid = (s32)native::roster_ord_to_id(ordinal);
                    native::roster_select_name_panel(
                        P<s32>((&dl_cursor).a),
                        level,
                        wid);
                    native::gam_draw_superstar_profile(
                        &dl_cursor,
                        wid,
                        (s32)(((u32)id >> 16) & 3u),
                        level);
                    if (wid != 0) {
                        const bool is_fav = nm::custom_groups::is_favorite_id(static_cast<u16>(wid & 0x0FFF));
                        u32 dl = static_cast<u32>(static_cast<P<void>>(dl_cursor).a);
                        nm::view::GfxView(dl)[0].w0() = (s32)0xDE000000u;
                        nm::view::GfxView(dl)[0].w1() = 0x000F37B0;
                        nm::view::GfxView(dl)[1].w0() = (s32)0xFA000000u;
                        nm::view::GfxView(dl)[1].w1() = level & 0xFF;
                        dl += 0x10u;
                        native::ssd_draw_text_centred_scaled_dl(
                            dl, native::roster_sel_fav_prompt_rdram(is_fav),
                            0x7D, 0xDC, level, is_fav ? 0xC30 : 0x430, 0x80, 0x0D);
                        dl_cursor = P<void>(dl);
                    }
                    break;
                }
                case 0x7000u:
                    native::util_empty_8011733C();
                    break;
                case 0xF000u: {
                    const u32 table_off = (u32)(id * 4);
                    const s32 text_id = (s32)(u16)Ref<u16>(nm::addr::scene_fixed_text_ids + table_off);
                    const s32 text_str = native::story_card_text(text_id);
                    const u16 table_style = Ref<u16>(nm::addr::scene_fixed_text_styles + table_off);
                    const u16 combined_style = (u16)(table_style | (u16)entry.style());
                    native::sls_draw_text_with_effect(
                        P<s32>((&dl_cursor).a),
                        text_str,
                        (s32)(s16)entry.x(),
                        (s32)(s16)entry.y(),
                        level,
                        combined_style,
                        flags_u16);
                    break;
                }
                default:
                    break;
                }
            }

            ++drawn;
        } while (drawn < (u32)group.count());
    }
}

// Clears the 40-slot match record table and populates each entrant's moveset and attributes
// from either the multi-entrant list (context 8 or Royal Rumble flag 0x200), a 1-on-1 match
// with ally/manager slot filling (marking CPU-controlled slots in `match_flags`), or the
// standard 4-slot match selection array, then clears remaining entrant slots and applies CPU
// difficulty scaling.
void orig_build_match_records(void) {
    native::mem_zero_bytes((s32)nm::addr::entrant_match_records, static_cast<s32>(nm::consts::RecordSize::kMatchRecordTableBytes));

    const P<u16> entrant_ids_u(nm::addr::entrant_ids);
    const P<s16> entrant_ids_s(nm::addr::entrant_ids);
    const P<u8> entrant_costumes_u(nm::addr::entrant_costumes);
    const P<s8> entrant_costumes_s(nm::addr::entrant_costumes);
    const P<s32> slot_superstars(nm::addr::match_slot_superstars);
    const P<s32> slot_costumes(nm::addr::match_slot_costumes);

    u32 record_addr = nm::addr::entrant_match_records;
    s32 filled = 0;

    if (native::ovl_menu_context() == static_cast<s32>(nm::consts::MenuContext::kMultiEntrantList)) {
        for (; filled < (s32)nm::entrant_list_count(); ++filled, record_addr += 0x114u) {
            const u32 entrant_id = (u32)(u16)entrant_ids_u[filled];
            if (entrant_id != 0u) {
                native::gta_fill_match_record_from_superstar(
                    (s32)entrant_id,
                    (s32)(u8)entrant_costumes_u[filled],
                    P<void>(record_addr));
            }
        }
    } else {
        const u32 match_type = static_cast<u32>(static_cast<s32>(nm::match_type()));
        if ((match_type & nm::consts::MatchType::kRoyalRumble) != 0u) {
            for (; filled < (s32)nm::entrant_list_count(); ++filled, record_addr += 0x114u) {
                const u32 superstar = (u32)(u16)entrant_ids_u[filled];
                native::gta_fill_match_record_from_superstar(
                    (s32)superstar,
                    (s32)(u8)entrant_costumes_u[filled],
                    P<void>(record_addr));
            }
        } else if ((match_type & (nm::consts::MatchType::kCategoryHandicapOrTripleThreat |
                                  nm::consts::MatchType::kLayout2Picks)) == nm::consts::MatchType::kLayout2Picks) {
            for (; filled < 2; ++filled, record_addr += 0x114u) {
                const s32 superstar = slot_superstars[filled];
                const s32 costume = slot_costumes[filled];
                entrant_ids_s[filled] = (s16)superstar;
                entrant_costumes_s[filled] = (s8)costume;
                native::gta_fill_match_record_from_superstar(superstar, costume, P<void>(record_addr));
            }

            nm::match_slot_superstar_2() = -1;
            nm::match_slot_superstar_3() = -1;
            native::rom_fill_extra_slots_with_allies();

            if ((s32)nm::match_slot_controllers() <= 0 && (s32)nm::match_slot_superstars() != -1) {
                nm::match_flags() = (s32)nm::match_flags() | static_cast<s32>(nm::consts::MatchFlags::kCpuFilledSlot0);
            }
            if ((s32)nm::match_slot_controller_1() <= 0 && (s32)nm::match_slot_superstar_1() != -1) {
                nm::match_flags() = (s32)nm::match_flags() | static_cast<s32>(nm::consts::MatchFlags::kCpuFilledSlot1);
            }
            if ((s32)nm::match_slot_controller_2() <= 0 && (s32)nm::match_slot_superstar_2() != -1) {
                nm::match_flags() = (s32)nm::match_flags() | static_cast<s32>(nm::consts::MatchFlags::kCpuFilledSlot2);
            }
            if ((s32)nm::match_slot_controller_3() <= 0 && (s32)nm::match_slot_superstar_3() != -1) {
                nm::match_flags() = (s32)nm::match_flags() | static_cast<s32>(nm::consts::MatchFlags::kCpuFilledSlot3);
            }
            filled = nm::consts::Slots::kStockSlotCount;
        } else {
            for (; filled < nm::consts::Slots::kStockSlotCount; ++filled, record_addr += 0x114u) {
                const s32 superstar = slot_superstars[filled];
                if (superstar <= 0) {
                    entrant_ids_s[filled] = static_cast<s16>(nm::consts::Slots::kEmptySuperstar);
                    entrant_costumes_s[filled] = (s8)0xFF;
                } else {
                    const s32 costume = slot_costumes[filled];
                    entrant_ids_s[filled] = (s16)superstar;
                    entrant_costumes_s[filled] = (s8)costume;
                    native::gta_fill_match_record_from_superstar(superstar, costume, P<void>(record_addr));
                }
            }
        }
    }

    for (; filled < 0x65; ++filled) {
        entrant_ids_s[filled] = static_cast<s16>(nm::consts::Slots::kEmptySuperstar);
        entrant_costumes_s[filled] = (s8)0xFF;
    }

    native::chs_apply_difficulty_to_entrants();
}

// Initializes the 96 shared menu row draw-object bones (hidden by default), then constructs
// all 43 menu screen records and their row instances from the screen page-definition table,
// wiring each row's coordinates, style, layer, initial value/flags, and linked sibling row
// before resetting menu background colour state.
void orig_build_menu_rows(void) {
    u32 obj_addr = (u32)(s32)nm::row_object_pool();
    for (s32 i = 0; i < static_cast<s32>(nm::consts::kMenuRowBoneCount); ++i, obj_addr += 0x128u) {
        const nm::view::RowObjectView row_obj(obj_addr);
        row_obj.in_use() = 0;
        native::eng_init_bone(row_obj.ptr(), 3, 0, 0, 0);
        row_obj.bone_vertices() = (s32)nm::addr::menu_row_object_vertices;
        row_obj.bone_display_list() = (s32)nm::addr::menu_row_bone_display_list;
        native::eng_give_bone_draw_object(row_obj.ptr(), 1);
        native::qcs_add_to_draw_list_once(row_obj.ptr());
        row_obj.bone_hidden() = (u8)((u8)row_obj.bone_hidden() | nm::consts::WrestlerFlags::Misc::kBoneHidden);
    }

    for (s32 screen_idx = 0; screen_idx < static_cast<s32>(nm::consts::kMenuScreenCount); ++screen_idx) {
        const nm::view::PageEntryView page_entry(nm::addr::menu_screen_row_definitions + (u32)(screen_idx * 8));
        const nm::view::MenuScreenView screen(nm::addr::menu_records + (u32)(screen_idx * 0x138));

        screen.page_entry() = page_entry.ptr();
        screen.cursor() = 0;
        screen.x_offset() = 0;
        screen.z_offset_10() = 0;
        if (screen_idx == 0) {
            screen.ease_value() = 0u;
            screen.ease_step() = 0u;
        } else {
            screen.ease_value() = 0x88u;
            screen.ease_step() = 0x10u;
        }
        screen.draw_state_134() = 0;

        const u32 screen_rows_addr =
            (u32)(s32)nm::menu_rows() +
            static_cast<u32>((s32)(s16)nm::menu_row_count()) * nm::consts::RecordSize::kMenuRow;
        screen.rows() = P<void>(screen_rows_addr);

        native::eng_init_bone(screen.field_ptr<void>(nm::field::MenuScreen::bone), 3, 0, 0, 0);
        native::math_gu_position_f(
            screen.field_ptr<void>(nm::field::MenuScreen::matrix),
            0.0f,
            0.0f,
            180.0f,
            1.0f,
            0.0f,
            214.0f,
            -900.0f);

        const u32 defs_base = P<void>(page_entry.defs()).a;
        const nm::view::MenuRowView screen_rows(screen_rows_addr);
        for (s32 j = 0; j < (s32)(u8)page_entry.count(); ++j) {
            const nm::view::MenuRowDefView def(defs_base + (u32)(j * 0x16));
            const nm::view::MenuRowView row = screen_rows[j];

            row.slide_offset() = 0;
            row.slide_speed() = 0u;
            row.x() = (f32)(s16)def.x();
            row.y() = (f32)(s16)def.y();
            row.word_5c() = (u16)def.word_4();

            if (((u8)def.anim_flags() & 0x20u) != 0u) {
                row.list_top() = (s16)def.x();
                row.list_count() = (s16)def.y();
            }

            row.bar_position() = 0;
            row.bar_velocity() = 0;
            row.wobble_phase() = 0;
            row.anim_byte_58() = 0;
            row.alpha() = 0u;
            row.fade_step_59() = 0u;
            row.def() = def.ptr();
            row.style() = P<void>(nm::addr::menu_row_styles + (u32)(u8)def.style() * 0xCu);

            native::mn_set_row_layer(row.ptr(), 0);

            row.kind_data() = 0u;
            row.label() = (u16)def.label();

            const u8 def_flags_lo = def.at<u8>(0x15);
            const s8 init_choice = (s8)(def_flags_lo >> 4);
            row.choice() = init_choice;
            row.value() = init_choice;
            row.stored_choice() = (u8)init_choice;
            row.help_text() = (u16)def.help_text();
            row.flags() = (u16)((u32)def_flags_lo << 8);

            const s32 linked_idx = (s32)(s16)def.linked_item();
            if (linked_idx != -1) {
                row.linked_row_70() =
                    P<void>(P<void>(screen.rows()).a + static_cast<u32>(linked_idx) * nm::consts::RecordSize::kMenuRow);
            } else {
                row.linked_row_70() = P<void>(0u);
            }

            row.draw_object() = 0;
            nm::menu_row_count() = (s16)((u16)nm::menu_row_count() + 1u);
        }
    }

    nm::menu_byte_9461() = -1;
    nm::page_colour() = 0;
    nm::page_colour_frames() = 0;
}

}  // namespace native
