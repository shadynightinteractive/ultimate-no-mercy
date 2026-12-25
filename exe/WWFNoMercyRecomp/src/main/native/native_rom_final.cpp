// native_rom_final.cpp -- Final 2 active standalone ROM functions in native C++ (Batch 52b):
//   - func_800EBD2C (fill_contact_list): match wrestler & prop contact list builder & sorter
//   - func_8011F40C (ovl_d_superstar_select_run): CAW / Edit Mode page 2 Superstar Select handler

#include <cstdint>
#include "lift_call.h"
#include "native_direct_call.h"
#include "native_roster.h"
#include "native_hiac.h"
#include "lifted_overrides.h"
#include "nm_constants.h"
#include "nm_globals.h"
#include "nm_fields.h"
#include "nm_views.h"

namespace native {

// ---- func_800EBD2C (fill_contact_list) ----

// Builds the list of things wrestler 'self' can collide with: every other eligible wrestler and
// (unless disabled) solid props. Each 0x28-byte record holds the id, bounds and measured distance;
// the list is finally sorted nearest first. Prop records use id = prop index + 100.
void rom_fill_contact_list(u32 self, u32 list) {
    const s32 slot_cap = nm_slot_count();  // $gp holds active wrestler slot count

    // Clear all 32 contact entries' ID fields to -1.
    for (s32 i = 0; i < 32; ++i) {
        nm::ref<u32>(list + static_cast<u32>(i) * 0x28u) = 0xFFFFFFFFu;
    }

    // Build owner's contact bounds at list + 0x4E4.
    const auto self_w = nm::view::WrestlerView(self);
    const u16 self_f80 = self_w.flags_80();
    const u16 self_f82 = self_w.area_bits();
    const u16 self_f8A = self_w.flags_8a();
    if ((self_f80 & 0x0008u) != 0u || (self_f8A & 0x2000u) != 0u || (self_f82 & 0x0400u) != 0u) {
        native::gwm_wrestler_body_extent(P<void>(self), P<void>(list + 0x4E4u));
    } else {
        nm::ref<u32>(list + 0x4E4u) = 0x42040000u;  // 33.0f
        nm::ref<u32>(list + 0x4E8u) = 0u;
        nm::ref<u32>(list + 0x4ECu) = 0x42040000u;  // 33.0f
        nm::ref<f32>(list + 0x4F0u) = self_w.body_x();
        nm::ref<f32>(list + 0x4F4u) = self_w.body_y();
        nm::ref<f32>(list + 0x4F8u) = self_w.body_z();
        nm::ref<s32>(list + 0x4FCu) = self_w.facing();
    }

    s32 count = 0;
    const s16 self_slot = self_w.slot();

    // Collect contact records for all other active wrestlers.
    // Skip empty slots, self, wrestlers in the early frames of state 0xA3, wrestlers in a
    // different area, and those flagged as non-contactable.
    for (s32 idx = 0; idx < slot_cap; ++idx) {
        const u32 other = nm::addr::wrestler_records + static_cast<u32>(idx) * nm::consts::RecordSize::kWrestler;
        const auto other_w = nm::view::WrestlerView(other);
        if (other_w.superstar() == nm::consts::Slots::kEmptySuperstar) {
            continue;
        }
        if (other_w.slot() == self_slot) {
            continue;
        }
        // Hell in a Cell: strict vertical plane separation between roof (Y=470) and ground/ring (Y=0..90).
        if (native::hiac_is_active() && !native::hiac_same_plane(self_slot, idx)) {
            continue;
        }
        if (other_w.state() == static_cast<s32>(nm::consts::WrestlerStateId::kWalkIn) &&
            other_w.phase() < 0x0F) {
            continue;
        }

        const u16 o_f82 = other_w.area_bits();
        const u16 s_f82 = self_w.area_bits();
        if ((s_f82 & (o_f82 & 0x07FFu)) == 0u && ((s_f82 | o_f82) & 0x1000u) == 0u) {
            continue;
        }

        const u16 o_f8A = other_w.flags_8a();
        if ((o_f8A & 0x0040u) != 0u) {
            continue;
        }
        const u16 o_400 = static_cast<u16>(o_f82 & 0x0400u);
        if (o_400 != 0u && other_w.body_quadrant() != self_w.zone_index()) {
            continue;
        }

        // Record the other wrestler's bounds: measured body extent, or a default 33-unit box.
        const u32 rec = list + static_cast<u32>(count) * 0x28u;
        const u16 o_f80 = other_w.flags_80();
        if ((o_f80 & 0x0008u) != 0u || (o_f8A & 0x2000u) != 0u || o_400 != 0u) {
            native::gwm_wrestler_body_extent(P<void>(other), P<void>(rec + 0x0Cu));
        } else {
            nm::ref<u32>(rec + 0x0Cu) = 0x42040000u;  // 33.0f
            nm::ref<u32>(rec + 0x10u) = 0u;
            nm::ref<u32>(rec + 0x14u) = 0x42040000u;  // 33.0f
            nm::ref<f32>(rec + 0x18u) = other_w.body_x();
            nm::ref<f32>(rec + 0x1Cu) = other_w.body_y();
            nm::ref<f32>(rec + 0x20u) = other_w.body_z();
            nm::ref<s32>(rec + 0x24u) = other_w.facing();
        }

        f32 m[9];
        native::math_measure_between_points_native(native::math_read_vec3(list + 0x4F0u), native::math_read_vec3(rec + 0x18u), m);
        nm::ref<s32>(rec + 0x00u) = idx;
        nm::view::ContactListRecView(rec).dist() = m[4];
        nm::ref<s32>(rec + 0x04u) = static_cast<s32>(m[7]);
        ++count;
    }

    // Collect contact records for solid props (e.g. tables, kind 0x19) if self allows prop contact.
    if ((self_w.area_bits() & 0x0002u) == 0u) {
        for (s32 pi = 0; pi < 7; ++pi) {
            const u32 prop = nm::addr::match_objects + static_cast<u32>(pi) * 0xB4u;
            const auto prop_v = nm::view::MatchObjectView(prop);
            if (prop_v.kind() != 0x19) {
                continue;
            }
            const u16 pflags = prop_v.flags();
            if ((pflags & 0x0004u) == 0u || (pflags & 0x0100u) == 0u) {
                continue;
            }

            // Props count only when vertically close enough to the wrestler.
            f32 prop_y = static_cast<f32>(static_cast<f64>(prop_v.y()) - static_cast<f64>(nm::ref<f64>(nm::addr::f64_contact_prop_y_bias)));
            if ((self_w.area_bits() & 0x1000u) != 0u) {
                prop_y = self_w.y();
            }

            const f32 dy_abs = native::misc_abs_float(static_cast<f32>(prop_y - self_w.y()));
            const f64 dy_d = static_cast<f64>(dy_abs);
            const f64 limit = nm::ref<f64>(nm::addr::f64_contact_dist_limit);
            if (game::contact_list_has_room(count) && dy_d < limit) {
                const u32 rec = list + static_cast<u32>(count) * 0x28u;
                nm::ref<u32>(rec + 0x0Cu) = 0x42700000u;  // 60.0f
                nm::ref<u32>(rec + 0x10u) = 0u;
                nm::ref<u32>(rec + 0x14u) = 0x42700000u;  // 60.0f
                nm::ref<f32>(rec + 0x18u) = prop_v.x();
                nm::ref<f32>(rec + 0x1Cu) = prop_v.y();
                nm::ref<f32>(rec + 0x20u) = prop_v.z();
                nm::ref<u32>(rec + 0x24u) = 0u;

                f32 m[9];
                native::math_measure_between_points_native(native::math_read_vec3(list + 0x4F0u), native::math_read_vec3(rec + 0x18u), m);
                nm::ref<s32>(rec + 0x00u) = pi + 100;
                nm::view::ContactListRecView(rec).dist() = m[4];
                nm::ref<s32>(rec + 0x04u) = static_cast<s32>(m[7]);
                ++count;
            }
        }
    }

    // Sort contact records by ascending distance (+0x08).
    for (s32 i = 0; i < count - 1; ++i) {
        const u32 ri = list + static_cast<u32>(i) * 0x28u;
        for (s32 j = i + 1; j < count; ++j) {
            const u32 rj = list + static_cast<u32>(j) * 0x28u;
            if (nm::view::ContactListRecView(rj).dist() < nm::view::ContactListRecView(ri).dist()) {
                u32 tmp[10];
                const auto ri_w = nm::ptr<u32>(ri);
                const auto rj_w = nm::ptr<u32>(rj);
                for (s32 w = 0; w < 10; ++w) {
                    tmp[w] = ri_w[w];
                }
                for (s32 w = 0; w < 10; ++w) {
                    ri_w[w] = rj_w[w];
                }
                for (s32 w = 0; w < 10; ++w) {
                    rj_w[w] = tmp[w];
                }
            }
        }
    }
}

// ---- func_8011F40C (ovl_d page 2: CAW / Edit Mode Superstar Select run handler) ----

// Per-frame handler for the Superstar Select page. Runs any pending sub-step (hide, build,
// close, rebuild, page hand-off); otherwise handles the preview camera, cursor movement over the
// 3-wide photo grid, box page turns, costume cycling and the info panel.
void rom_ovl_d_superstar_select_run(u32 page) {
    const auto ed = nm::view::EditorStateView(page);

    // Pending sub-steps take the whole frame.
    const s32 sub_mode = nm::superstar_select_step();

    switch (sub_mode) {
        case 1:
            native::chs_select_hide_frame(page);
            return;
        case 2:
            native::gce_build_superstar_select(page);
            return;
        case 3:
            native::hfs_close_superstar_select();
            return;
        case 4:
            native::menu_select_rebuild_frame(page);
            return;
        case 5: {
            const u32 cursor_ptr = static_cast<u32>(nm::superstar_select_next_page());
            if (cursor_ptr != 0u) {
                const auto cur_page = nm::view::EditorPageView(cursor_ptr);
                ed.page() = static_cast<s32>(cursor_ptr);
                if (nm::select_mode() == 3) {
                    cur_page.back_page() = static_cast<s32>(page + 0x34u);
                } else {
                    cur_page.back_page() = ed.page_number();
                }
            } else {
                ed.page() = nm::superstar_select_back_page();
            }
            nm::superstar_select_step() = 0;
            return;
        }
        default:
            break;
    }

    // Keep the current tile highlighted until the player has made a pick.
    if (nm::select_pick_made() == 0) {
        const s32 cur_idx = nm::view::EditorPageView(ed.page()).cursor();
        const u8 side = nm::select_box_half();
        const s32 wid = ed.superstar();
        native::gea_select_box_highlight(cur_idx, static_cast<s32>(side), (s32)1, wid);
    }

    // Update preview camera orbit/zoom from analog stick inputs.
    {
        const auto cam = nm::view::SceneActorView(ed.actors());
        const auto cam_facing = nm::ref<f32>(cam.addr() + nm::field::SceneActor::facing);
        cam_facing = static_cast<f32>(cam_facing) - (ed.stick_x() * 80.0f);
        f32 dist = cam.z() + (ed.stick_y() * 15.0f);
        if (dist > -750.0f) dist = -750.0f;
        if (dist < -930.0f) dist = -930.0f;
        cam.z() = dist;
        const f32 t = (-750.0f - dist) * 0.0055555557f;
        cam.x() = 30.0f - (t * 10.0f);
        cam.y() = 100.0f - (t * 15.0f);
    }

    // Run the pick handler for the current select mode; it reports whether navigation is allowed.
    const s32 edit_mode = nm::select_mode();
    s32 allow_nav = 0;
    switch (edit_mode) {
        case 0: allow_nav = native::gea_select_pick_and_edit(page); break;
        case 1: allow_nav = native::maf_select_pick_ally(page); break;
        case 3: allow_nav = native::gea_select_pick_new_superstar(page); break;
        case 4: allow_nav = native::htm_select_pick_for_clone(page); break;
        case 5: allow_nav = native::cfg_select_pick_change_stable(page); break;
        case 6: allow_nav = native::otf_select_pick_rename_stable(page); break;
        default: break;
    }

    s32 page_dir_flag = 0;
    s32 slide_flag = 0;

    if ((allow_nav & 0xFF) != 0) {
        const auto cur_page = nm::view::EditorPageView(ed.page());
        const s32 prev_idx = cur_page.cursor();
        u16 btn = ed.repeating();

        // D-pad Left (0x200)
        if ((btn & 0x0200u) != 0u) {
            const s32 cur = cur_page.cursor();
            if (cur == (cur / 3) * 3) {
                btn = static_cast<u16>(btn | 0x0020u);
                ed.repeating() = btn;
                page_dir_flag = 1;
                cur_page.cursor() = cur + 2;
            } else {
                cur_page.cursor() = cur - 1;
            }
        }

        // D-pad Right (0x100)
        btn = ed.repeating();
        if ((btn & 0x0100u) != 0u) {
            const s32 cur = cur_page.cursor();
            const s32 page_len = nm::editor_cursor_limit();
            if (((cur / 3) * 3) == (cur - 2) || cur == (page_len - 1)) {
                btn = static_cast<u16>(btn | 0x0010u);
                ed.repeating() = btn;
                page_dir_flag = 2;
                cur_page.cursor() = (cur / 3) * 3;
            } else {
                cur_page.cursor() = cur + 1;
            }
        }

        // D-pad Down (0x400)
        if ((ed.repeating() & 0x0400u) != 0u) {
            s32 cur = cur_page.cursor() + 3;
            const s32 page_len = nm::editor_cursor_limit();
            const s32 row = cur / 3;
            const s32 col = cur % 3;
            const s32 max_row = (page_len - 1) / 3;
            cur = col + ((row <= max_row) ? (row * 3) : 0);
            while (cur >= page_len) {
                --cur;
            }
            cur_page.cursor() = cur;
        }

        // D-pad Up (0x800)
        if ((ed.repeating() & 0x0800u) != 0u) {
            s32 cur = cur_page.cursor() - 3;
            s32 row = (cur >= 0) ? (cur / 3) : -1;
            const s32 page_len = nm::editor_cursor_limit();
            const s32 col = (cur + 3) % 3;
            if (row < 0) {
                row = (page_len - 1) / 3;
            }
            cur = col + row * 3;
            while (cur >= page_len) {
                --cur;
            }
            cur_page.cursor() = cur;
        }

        // Stable-rename mode: keep the cursor inside the list.
        if (nm::select_mode() == 6) {
            const s32 page_len = nm::editor_cursor_limit();
            if (cur_page.cursor() >= page_len) {
                cur_page.cursor() = page_len - 1;
            }
        }

        // Selection moved within current page.
        const s32 new_idx = cur_page.cursor();
        if (new_idx != prev_idx) {
            native::menu_play_sound_panned((s32)0x406, static_cast<u32>((s32)0x80));
            const u8 side = nm::select_box_half();
            if (ed.costume() != 0) {
                const s32 pg = nm::select_box();
                native::roster_edit_photo_tile(prev_idx, (s32)0, pg, (u32)nm::addr::select_boxes, static_cast<s32>(side), (s32)1);
            } else {
                native::gea_select_box_highlight(prev_idx, static_cast<s32>(side), (s32)0, (s32)-1);
            }
            const s32 pg = nm::select_box();
            native::editor_box_ensure_seated(pg, nm::select_held_id());
            const s32 wid = static_cast<s32>(native::editor_box_entry_id(pg, new_idx));
            ed.superstar() = wid;
            ed.costume() = 0;
            native::agm_fill_select_record(P<void>(page), wid, (s32)0, 0);
            const u8 flag623 = nm::select_confirmed_low_byte();
            native::roster_edit_photo_big(new_idx, (s32)0, pg, (u32)nm::addr::select_boxes, (s32)1, static_cast<s32>(flag623));
            ed.state_260() = 8;
        }

        // L / R page turn (0x20 / 0x10).
        const u16 btn2 = ed.repeating();
        const s32 prev_pg = nm::select_box();
        if ((btn2 & 0x0020u) != 0u) {
            s32 next_pg = prev_pg - 1;
            if (next_pg < 0) {
                next_pg = nm::select_box_count() - 1;
            }
            nm::select_box() = next_pg;
            slide_flag = 0x10;
            if (page_dir_flag == 0) page_dir_flag = 1;
        } else if ((btn2 & 0x0010u) != 0u) {
            s32 next_pg = prev_pg + 1;
            if (next_pg >= nm::select_box_count()) {
                next_pg = 0;
            }
            nm::select_box() = next_pg;
            slide_flag = 0x08;
            if (page_dir_flag == 0) page_dir_flag = 1;
        }

        // Page changed: slide the old tiles and title out, the new ones in, and re-clamp the cursor.
        const s32 cur_pg = nm::select_box();
        if (cur_pg != prev_pg) {
            native::menu_play_sound_panned((s32)0x407, static_cast<u32>((s32)0x80));
            native::gwm_menu_widget_command((s32)1, (s32)0x37, (s32)0, (s32)0x80, (s32)0, (s32)1);
            native::gwm_menu_widget_command((s32)1, (s32)0x37, (s32)7, (s32)0, (s32)0, (s32)1);
            nm::page_input_delay() = 10;
            ed.state_260() = 12;

            const u8 old_side = nm::select_box_half();
            for (s32 i = 0; i < 9; ++i) {
                native::gea_select_box_highlight(i, static_cast<s32>(old_side), (s32)0, (s32)-1);
                native::roster_edit_photo_tile(i, (s32)0, prev_pg, (u32)nm::addr::select_boxes, static_cast<s32>(old_side), slide_flag | 4);
            }
            native::otf_make_select_box_title(prev_pg, (u32)nm::addr::select_boxes, static_cast<s32>(old_side), slide_flag | 4);

            native::editor_box_ensure_seated(cur_pg, nm::select_held_id());
            const s32 new_len = static_cast<s32>(native::editor_box_entry_count(cur_pg));
            nm::editor_cursor_limit() = new_len;

            s32 cur_sel = cur_page.cursor();
            if ((page_dir_flag & 0xFF) == 2 && new_len != 0) {
                while (cur_sel >= new_len) {
                    cur_sel -= 3;
                }
            } else if (cur_sel >= new_len) {
                cur_sel = new_len - 1;
            }
            cur_page.cursor() = cur_sel;

            const u8 new_side = static_cast<u8>(old_side ^ 1u);
            nm::select_box_half() = new_side;
            for (s32 i = 0; i < 9; ++i) {
                native::roster_edit_photo_tile(i, (s32)0, cur_pg, (u32)nm::addr::select_boxes, static_cast<s32>(new_side), slide_flag | 2);
            }
            native::otf_make_select_box_title(cur_pg, (u32)nm::addr::select_boxes, static_cast<s32>(new_side), slide_flag | 2);

            const s32 wid = static_cast<s32>(native::editor_box_entry_id(cur_pg, cur_sel));
            ed.superstar() = wid;
            ed.costume() = 0;
            native::agm_fill_select_record(P<void>(page), wid, (s32)0, 0);
            const u8 flag623 = nm::select_confirmed_low_byte();
            native::roster_edit_photo_big(cur_sel, (s32)0, cur_pg, (u32)nm::addr::select_boxes, (s32)1, static_cast<s32>(flag623));
        } else if (nm::superstar_select_info_flag() != 0) {
            // Costume cycling (C-right / C-left at page + 0x0E).
            const s32 prev_cos = ed.costume();
            if ((ed.pressed() & 0x0001u) != 0u) {
                const s32 ban_wid = nm::select_held_box();
                const s32 ban_cos = nm::select_held_row();
                s32 cos = ed.costume();
                do {
                    cos = (cos + 1 >= 4) ? 0 : (cos + 1);
                    ed.costume() = cos;
                } while (ed.superstar() == ban_wid && cos == ban_cos);
            }
            if ((ed.pressed() & 0x0002u) != 0u) {
                const s32 ban_wid = nm::select_held_box();
                const s32 ban_cos = nm::select_held_row();
                s32 cos = ed.costume();
                do {
                    cos = (cos - 1 < 0) ? 3 : (cos - 1);
                    ed.costume() = cos;
                } while (ed.superstar() == ban_wid && cos == ban_cos);
            }
            const s32 new_cos = ed.costume();
            if (new_cos != prev_cos) {
                const s32 cur_sel = cur_page.cursor();
                const s32 wid = ed.superstar();
                const u8 side = nm::select_box_half();
                const u8 flag623 = nm::select_confirmed_low_byte();
                native::menu_play_sound_panned((s32)0x401, static_cast<u32>((s32)0x80));
                native::roster_edit_photo_tile(cur_sel, new_cos, cur_pg, (u32)nm::addr::select_boxes, static_cast<s32>(side), (s32)1);
                native::gea_select_box_highlight(cur_sel, static_cast<s32>(side), (s32)1, wid);
                native::agm_fill_select_record(P<void>(page), wid, new_cos, 0);
                native::roster_edit_photo_big(cur_sel, new_cos, cur_pg, (u32)nm::addr::select_boxes, (s32)1, static_cast<s32>(flag623));
                ed.state_260() = 8;
            }
        }
    }

    // Refresh the info panel (costume arrows hidden when cloning into a flagged slot).
    const u8 cos_arrows = (nm::select_mode() == 4 && (static_cast<u32>(static_cast<s32>(ed.superstar())) & 0x8000u) != 0u)
                              ? 0u
                              : static_cast<u8>(static_cast<s8>(nm::superstar_select_info_flag()));
    native::htm_show_select_info(page, static_cast<s32>(cos_arrows));

    // Skip banned superstar/costume pair (e.g. copy source).
    if (ed.superstar() == nm::select_held_box() &&
        ed.costume() == nm::select_held_row()) {
        s32 cos = ed.costume() + 1;
        if (cos >= 4) cos = 0;
        ed.costume() = cos;
        const s32 cur_sel = nm::view::EditorPageView(ed.page()).cursor();
        const s32 cur_pg = nm::select_box();
        const s32 wid = ed.superstar();
        const u8 side = nm::select_box_half();
        const u8 flag623 = nm::select_confirmed_low_byte();
        native::roster_edit_photo_tile(cur_sel, cos, cur_pg, (u32)nm::addr::select_boxes, static_cast<s32>(side), (s32)1);
        native::gea_select_box_highlight(cur_sel, static_cast<s32>(side), (s32)1, wid);
        native::agm_fill_select_record(P<void>(page), wid, cos, 0);
        native::roster_edit_photo_big(cur_sel, cos, cur_pg, (u32)nm::addr::select_boxes, (s32)1, static_cast<s32>(flag623));
    }

    // A sub-step was requested this frame: set the page and camera values to 0x80.
    if (nm::superstar_select_step() != 0) {
        const auto cam = nm::view::SceneActorView(ed.actors());
        ed.actor_draw_flags() = 0x80;
        cam.draw_flags() = 0x80;
    }
}

}  // namespace native
