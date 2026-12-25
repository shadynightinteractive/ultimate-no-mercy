// native_rom_quads_combat_save.cpp -- Clean native C++ quad vertex builders, wrestler
// movement/grapple/double-team/recovery, save/flash/rules, and sound/menu helpers (Batch 78: 80 functions).
// Main groups: menu list/search and drawing helpers, wrestler movement and grapple steps,
// audio driver pieces (voices, envelope volume, sound scripts), Controller Pak / flash / PI
// access, save image set-up and rule unpacking, and the coloured quad vertex fillers.

#include <cstddef>
#include <cstdint>
#include "lift_call.h"
#include "lift_bases.h"
#include "lifted_overrides.h"
#include "native_belts.h"
#include "native_rom_direct.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "nm_globals.h"
#include "native_direct_call.h"
#include "native_story_scene_slots.h"
#include "../arcade_hd_overlay.h"
#include "../arcade_name_art.h"

extern "C" {
void osSetIntMask_recomp(uint8_t* rdram, recomp_context* ctx);
void osVirtualToPhysical_recomp(uint8_t* rdram, recomp_context* ctx);
void func_80003BD0(uint8_t* rdram, recomp_context* ctx); // file_info
void func_8011649C(uint8_t* rdram, recomp_context* ctx); // draw_vs_card
} // extern "C"

namespace native {

nm::FileInfo files_read_host(s32 file_arg, u8* dst, size_t cap);
void roster_moves_pre_host(const u8* moves, uint32_t slots, uint32_t abil_out);
void roster_moves_post();
void orig_unpack_moveset_host(const u8* moves, s32 slots, const u8* abilities, s32 abilities_out);

namespace {

constexpr u32 kAddrTitles = nm::addr::title_records;                        // stride 0x34
constexpr u32 kAddrMenuScreens = nm::addr::menu_records;                   // stride 0x138
constexpr u32 kAddrWrestlers = nm::addr::wrestler_records;                     // stride 0x358

} // namespace

// func_800E834C (find_in_choice_list)
// Finds a choice in the sorted choice list. Returns its row, or the row just before the first
// larger value when absent (the list length if every entry is smaller).
s32 qcs_find_in_choice_list(s32 choice) {
    s32 count = nm::sorted_choice_list_count();
    s32 row = 0;
    if (count > 0) {
        P<u16> entry = nm::ref<P<u16>>(nm::addr::sorted_choice_list);
        for (; row < count; ++row, entry += 2) {
            u16 val = *entry;
            if ((s32)val == choice) {
                return row;
            }
            if (choice < (s32)val) {
                return row - 1;
            }
        }
    }
    return row;
}

// func_800E83A0 (move_choice_name)
// Returns a pointer to a move's name text, or 0 if the name files are not loaded or both
// arguments are negative. With index < 0 the slot's own name is returned; otherwise the move is
// taken from the slot's choice (or the plain choice list when slot < 0) and looked up in its bank.
s32 qcs_move_choice_name(u32 slot, u32 index) {
    if (native::menu_load_move_name_files() == 0) {
        return 0;
    }
    if ((s32)slot < 0 && (s32)index < 0) {
        return 0;
    }
    if ((s32)index < 0) {
        s32 bank = nm::move_slot_names_file();
        return bank + (s32)*P<u16>((u32)bank + slot * 2u);
    }
    s32 move = ((s32)slot >= 0)
        ? static_cast<s32>(native::wh_slot_choice_move((s32)slot, (s32)index))
        : (s32)*P<u16>((u32)nm::choice_moves() + index * 2u);
    s32 bank = *P<s32>(nm::addr::move_name_banks + (u32)((move >> 9) * 4));
    return bank + (s32)*P<u16>((u32)bank + (u32)((move & 0x1FF) * 2));
}

// func_800E867C (find_moves_page_entry)
// Searches the moves page entries for the one whose slot position equals `value`. Returns 1 if
// it lies at or after the 0x72 marker entry, 0 if before it, and -1 if not found.
s32 qcs_find_moves_page_entry(s32 value) {
    s32 count = nm::moves_page_entry_count();
    s32 past_72 = 0;
    for (s32 i = 0; i < count; ++i) {
        u8 entry = *P<u8>(nm::addr::moves_page_entry_bytes + (u32)i);
        if (entry == 0x72u) {
            past_72 = 1;
        }
        if (value == (s32)*P<u16>(nm::addr::slot_move_positions + (u32)entry * 2u)) {
            return past_72;
        }
    }
    return -1;
}

// func_80108574 (init_menu_records)
// Builds the menu rows and the menu bone chain, then links all 0x2B menu screen records to the
// root bone and to each other and resets their per-record words.
void qcs_init_menu_records(void) {
    nm::menu_row_count() = 0;
    native::menus_build_rows();
    native::eng_init_bone((s32)nm::addr::menu_root_bone, 0, 0, 0, 0);
    nm::view::BoneView(nm::addr::menu_root_bone).next_4() = native::pmc_build_menu_bone_chain((s32)nm::addr::menu_root_bone, (s32)nm::addr::menu_screen_0_bone);
    u32 next_bone = nm::addr::menu_screen_1_bone;
    for (s32 i = 0; i < 0x2B; ++i, next_bone += 0x138u) {
        u32 off = (u32)(i * 0x138);
        *P<s32>(nm::addr::menu_screen_0_bone + off) = (s32)nm::addr::menu_root_bone;
        if (i < 0x2A) {
            *P<s32>(nm::addr::menu_screen_next_bone + off) = (s32)next_bone;
        }
    }
    native::mn_reset_menu_record_words();
}

// func_8010972C (start_select_half_slide)
// Starts sliding between the two select-screen halves (screens 0x1A/0x1B). The slide direction
// comes from how far `page` is from the shown page (wrapping past 6). Returns the other screen.
s32 qcs_start_select_half_slide(s32 page) {
    s32 cur = nm::menu_screen();
    nm::select_half_sliding() = 1;
    s32 other = (cur == 0x1A) ? 0x1B : 0x1A;
    s32 diff = page - nm::select_shown_page();
    u16 slide = ((diff >= 6) || (diff < -6)) ? 0x0060u : (u16)(s16)-0x60;
    nm::ref<u16>(nm::addr::select_slide_offset) = slide;
    s32 cur2 = nm::menu_screen();
    nm::view::MenuScreenView(kAddrMenuScreens)[other].x_offset() = 0;
    nm::view::MenuScreenView(kAddrMenuScreens)[cur2].x_offset() = static_cast<s16>(nm::ref<u16>(nm::addr::select_slide_offset));
    return other;
}

// func_8010CD78 (show_page_box)
// Shows or hides the page box: slides widgets 4-7 and fades widget 0 in, or resets them and fades it out.
void qcs_show_page_box(s32 show) {
    if (show & 0xFF) {
        native::gwm_menu_widget_command(0, 4, 0, 0, 0, 0);
        native::gwm_menu_widget_command(0, 5, 0, 0, -0x64, 0);
        native::gwm_menu_widget_command(0, 6, 0, 0, -0x64, 0);
        native::gwm_menu_widget_command(0, 7, 0, 0, -0x64, 0);
        native::gwm_menu_widget_command(0, 0, 0x10, 0xA, 0, 0);
        native::gwm_menu_widget_command(0, 0, 0, 0, 0x64, 0);
    } else {
        native::gwm_menu_widget_command(0, 4, 0, 0x80, 0, 0);
        native::gwm_menu_widget_command(0, 5, 0, 0x80, 0, 0);
        native::gwm_menu_widget_command(0, 6, 0, 0x80, 0, 0);
        native::gwm_menu_widget_command(0, 7, 0, 0x80, 0, 0);
        native::gwm_menu_widget_command(0, 0, 0xF, 5, 0, 0);
    }
}

// func_80113BDC (copy_trimmed_name)
// Copies a name without its trailing padding into out and zero-terminates it.
void qcs_copy_trimmed_name(P<u8> out, s32 text) {
    s32 len = native::menu_trimmed_name_length(text);
    for (s32 i = 0; i < len; ++i) {
        *P<u8>(out + i) = *P<u8>((u32)text + (u32)i);
    }
    *P<u8>(out + (len > 0 ? len : 0)) = 0;
}

// func_8011750C (draw_league_table_line)
// Draws one league table line at row y: the entrant's name (from bits 4-7 of n) and, unless
// colour bits 0x700 are set, the rank number (low nibble of n) and the entrant's standing.
void qcs_draw_league_table_line(P<s32> display_list, s32 n, s32 y, s32 colour) {
    u32 dl = static_cast<u32>(*display_list);
    s32 entrant = (n >> 4) & 0xF;
    s32 y16 = (s32)(s16)y;
    s32 name_tex = native::ovl_entrant_name_text(entrant);
    native::sls_draw_text_with_effect_dl(dl, name_tex, 0x96, y16, 0xFF, static_cast<u16>(colour & 0xFFFF), 0x20);
    if (!(colour & 0x700)) {
        native::sls_draw_text_with_effect_dl(dl, (s32)((u32)(n & 0xF) | 0xC0000000u), 0x72, y16, 0xFF, static_cast<u16>((colour | 0x8C0) & 0xFFFF), 0x120);
        native::sls_draw_text_with_effect_dl(dl, (s32)((u32)*P<u8>(nm::addr::entrant_standings + (u32)entrant) | 0xC0000000u), 0x17C, y16, 0xFF, static_cast<u16>((colour | 0xC0) & 0xFFFF), 0x20);
    }
    *display_list = static_cast<s32>(dl);
}

// func_8011AB30 (place_intro_set_object)
// Positions the intro set object from placement table entry `placement` (x, y, z and a
// final word, fixed yaw 0xC00) and resets the ladder legs target.
void qcs_place_intro_set_object(s32 placement) {
    u32 src = nm::addr::intro_set_object_placements + (u32)(placement * 8);
    nm::ObjectPlacement place{};
    place.x = (f32)nm::view::VertexView(src).x();
    place.y = (f32)nm::view::VertexView(src).y();
    place.z = (f32)nm::view::VertexView(src).z();
    place.rot_x = 0xC00;
    place.rot_y = 0;
    place.rot_z = 0;
    place.turn_y = (s32)static_cast<s16>(nm::view::VertexView(src).flag());
    native::gwm_set_match_object_model_native(6, -1, 0x19, &place);
    native::wr_set_ladder_legs_target(0, 1);
}

// func_8011CF14 (tick_rest_recovery)
// Rest recovery tick. Mode 0 clears the counter. Mode 1 counts frames and, every 0x3C frames
// (0x5A while look bit 2 is set), adds the matching recovery amount to stamina.
void qcs_tick_rest_recovery(P<void> wrestler, s32 mode) {
    if (mode == 0) {
        nm::view::WrestlerView(wrestler).rest_counter() = 0u;
        return;
    }
    if (mode != 1) {
        return;
    }
    P<void> info = nm::view::WrestlerView(wrestler).match_info();
    s32 frames;
    s32 amount;
    if (nm::view::WrestlerView(wrestler).look_bits() & 2u) {
        frames = 0x5A;
        amount = static_cast<s8>(nm::view::MatchInfoView(info).rest_recovery_bleeding());
    } else {
        frames = 0x3C;
        amount = static_cast<s8>(nm::view::MatchInfoView(info).rest_recovery());
    }
    u16 next = (u16)(nm::view::WrestlerView(wrestler).rest_counter() + 1u);
    nm::view::WrestlerView(wrestler).rest_counter() = next;
    if ((s16)next >= frames) {
        nm::view::WrestlerView(wrestler).rest_counter() = 0u;
        native::glc_add_to_stamina((s32)wrestler.a, amount, 1);
    }
}

// Direct-DL helper for draw_styled_text_in_span taking span endpoints directly.
void qcs_draw_styled_text_in_span_dl(u32& dl, s32 text, s32 style, s32 x0, s32 x1, s32 y0, s32 y1, s32 flags, s32 width) {
    {
        ArcadeMenuNameTag tag{};
        if (arcade_name_art_lookup_text(text, &tag)) {
            const std::filesystem::path menu_art = arcade_name_art_menu(tag.sup, tag.costume, tag.is_short);
            if (!menu_art.empty()) {
                const int align = (flags & 0x8000) ? 0 : ((flags & 0x4000) ? 1 : -1);
                arcade_hd::OverlayCmd c;
                c.path = menu_art;
                arcade_name_art_fit_rect(float(x0), float(x1), float(y0), float(y1),
                                         arcade_name_art_png_aspect(menu_art), align,
                                         &c.x0, &c.x1, &c.y0, &c.y1);
                c.alpha = 1.0f;
                c.rgb = 1.0f;
                c.flags = arcade_hd::USE_RSP_MTX;
                nm::view::GfxView(dl).w0_u() = arcade_hd::G_EX_HD_OVERLAY;
                nm::view::GfxView(dl).w1_u() = arcade_view_queue_hd_overlay(c);
                dl += 8u;
                return;
            }
        }
    }
    s32 pic = native::caa_draw_styled_text_dl(dl, text, style);
    if (pic != 0) {
        s32 drawn_w = width;
        if (flags & 0x8000) {
            drawn_w = qcs_narrow_span_to_width_native(P<void>(static_cast<u32>(pic)), x0, x1, width);
        } else if (flags & 0x4000) {
            if (width == 0) {
                drawn_w = 0;
            } else {
                s32 used = nm::view::TextTextureView(static_cast<u32>(pic)).width();
                if (used < width) {
                    s32 w = x1 - x0;
                    x0 = x0 + (w - LIFT_DIV(w * used, width));
                    drawn_w = nm::view::TextTextureView(static_cast<u32>(pic)).width();
                } else {
                    drawn_w = width;
                }
            }
        }
        (void)native::rom_draw_menu_picture_in_span_dl(dl, P<void>(static_cast<u32>(pic)), x0, x1, y0, y1, flags & 0xFF, drawn_w);
    }
}

// func_8011D5C8 (draw_styled_text_in_span)
// Renders styled text to a picture and draws it in the given x/y spans. Flag 0x8000 narrows
// the span around its centre to fit the text; 0x4000 uses the right-aligned narrowing instead.
void qcs_draw_styled_text_in_span(P<s32> display_list, s32 text, s32 style, s32 xs, s32 ys, s32 flags, s32 width) {
    u32 dl = static_cast<u32>(*display_list);
    s32 x0 = nm::view::QuadSpanView(static_cast<u32>(xs)).start();
    s32 x1 = nm::view::QuadSpanView(static_cast<u32>(xs)).end();
    s32 y0 = nm::view::QuadSpanView(static_cast<u32>(ys)).start();
    s32 y1 = nm::view::QuadSpanView(static_cast<u32>(ys)).end();
    qcs_draw_styled_text_in_span_dl(dl, text, style, x0, x1, y0, y1, flags, width);
    *display_list = static_cast<s32>(dl);
}

// func_8011FD20 (walk_toward_angle)
// Walks a wrestler one step toward `angle`: turns, moves by the walk step, picks and plays the
// matching movement animation, then separates from others and walls. Returns the wall-hit flags.
s32 qcs_walk_toward_angle(P<void> step, s32 angle) {
    f32 step_len = native::caa_walk_step_length(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 2);
    native::pmc_turn_toward(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), angle, 0x155, 0);
    nm::Vec3f vec = native::math_vector_from_angle_native(angle, step_len);
    native::qcs_move_wrestler_by_vec(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), vec);
    s32 vec_ang = native::math_angle_of_vector(vec.x, vec.z);
    s32 mv = native::cfg_pick_movement_file(P<void>((s32)step.a), 0, vec_ang);
    native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), mv, 3);
    native::sh_keep_apart_from_others(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x40000000);
    s32 hits = native::eng_push_out_of_walls(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x3F800000, 0, 2);
    return static_cast<s32>((hits & 0xFFFF));
}

// func_80122ABC (draw_row_text_label)
// Looks up a text id and draws it as a row label picture with the given style and wobble.
void qcs_draw_row_text_label_dl(u32& dl, s32 arg1, s32 arg2, s32 text_id, s32 style, s32 wobble) {
    (void)arg1;
    s32 text = native::story_card_text(text_id);
    native::hfs_draw_label_text_picture_dl(dl, P<void>(static_cast<u32>(arg2)), text, style, wobble);
}

void qcs_draw_row_text_label(P<s32> display_list, s32 arg1, s32 arg2, s32 text_id, s32 style, s32 wobble) {
    u32 dl = static_cast<u32>(*display_list);
    qcs_draw_row_text_label_dl(dl, arg1, arg2, text_id, style, wobble);
    *display_list = static_cast<s32>(dl);
}

// Host-vector mirror of otf_find_wall_at_body_offset.
static s32 qcs_find_wall_at_body_offset_vec(P<void> wrestler, const nm::Vec3f& offset) {
    nm::Vec3f seg_start{};
    const auto w = nm::view::WrestlerView(wrestler);
    if (((s32)w.area_bits() & 2) != 0) {
        seg_start.x = w.x();
        seg_start.y = (f32)((f64)w.y() + *P<f64>(nm::addr::f64_seg_start_y_offset_a));
        seg_start.z = w.z();
        if (((s32)w.flags_8a() & 0x800) != 0) {
            s32 dir60 = w.zone_index();
            if (dir60 == 1 || dir60 == 3) {
                seg_start.z = w.body_z();
            } else if (dir60 == 0 || dir60 == 2) {
                seg_start.x = w.body_x();
            }
        }
    } else {
        seg_start.x = w.body_x();
        seg_start.y = (f32)((f64)w.y() + *P<f64>(nm::addr::f64_seg_start_y_offset_b));
        seg_start.z = w.body_z();
    }

    const nm::Vec3f seg_end = native::math_vec3_add_native(seg_start, offset);

    s32 zone_list = nm::view::WrestlerView(wrestler).zone_override();
    if (zone_list == 0) {
        s32 flags82 = (s32)nm::view::WrestlerView(wrestler).area_bits();
        if ((flags82 & 1) != 0) {
            zone_list = nm::addr::arena_ring_wall_list;
        } else if ((flags82 & 2) != 0) {
            s32 off = nm::view::WrestlerView(wrestler).zone_index() * 4;
            zone_list = *P<s32>(nm::addr::wall_list_by_zone_a + static_cast<u32>(off));
        } else if ((flags82 & 4) != 0) {
            s32 area = nm::match_area();
            s32 row = (area < 0xA) ? 0 : (area - 9);
            s32 quad = native::math_quadrant_of_vector((s32)(wrestler + 0x120).a);
            s32 entry_ptr = (quad * 4) + ((row * 0x10) + (s32)LIFT_BASE(arena_zone_table, nm::addr::ring_zone_table, nm::addr::ring_zone_table));
            zone_list = *P<s32>(P<void>(entry_ptr));
        } else if ((flags82 & 0x40) != 0) {
            const u32 t2_top = native::arena_table2_zone_top();
            zone_list = (t2_top != 0u && nm::view::WrestlerView(wrestler).x() >= 0.0f)
                ? (s32)t2_top
                : (s32)LIFT_BASE(arena_zone_top, nm::addr::arena_zone_top_default, nm::addr::arena_zone_top_default);
        } else if ((flags82 & 0x80) != 0) {
            zone_list = nm::addr::arena_backstage_wall_list_a;
        } else if ((flags82 & 0x100) != 0) {
            zone_list = nm::addr::arena_backstage_wall_list_b;
        } else if ((flags82 & 0x400) != 0) {
            s32 off = nm::view::WrestlerView(wrestler).zone_index() * 4;
            zone_list = *P<s32>(nm::addr::wall_list_by_zone_b + static_cast<u32>(off));
        } else {
            zone_list = nm::addr::arena_backstage_wall_list_c;
        }
    }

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
    nm::view::WrestlerView(wrestler).nearest_wall() = P<void>(hit_wall);
    nm::view::WrestlerView(wrestler).second_wall() = P<void>(hit_wall);
    return (s32)nm::view::WallRecordView(hit_wall).kind() & 0xF00;
}

// func_80125F5C (grab_blocked_by_wall)
// Returns 1 when a grab should be stopped by scenery: the grabber is at area bit 4, a wall lies
// 80 units ahead, and that wall's kind or number matches the area the target is in.
s32 qcs_grab_blocked_by_wall(P<void> step) {
    P<void> his = nm::view::StepContextView(step).his_record();
    if (!(nm::view::WrestlerView(his).area_bits() & 4u)) {
        return 0;
    }
    const nm::Vec3f ahead = native::math_vector_from_angle_native(nm::view::WrestlerView(his).facing(), 80.0f);
    s32 hit = qcs_find_wall_at_body_offset_vec(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), ahead);
    if (!(hit & 0xFFFF)) {
        return 0;
    }
    P<void> target = nm::view::StepContextView(step).target_record();
    u16 t_area = nm::view::WrestlerView(target).area_bits();
    P<void> wall = nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).nearest_wall();
    if ((t_area & 0x001u) && (nm::view::WallRecordView(wall).kind() & 0x10u)) {
        return 1;
    }
    const u32 wall_num = static_cast<u32>(nm::view::WallRecordView(wall).wall_number());
    if ((t_area & 0x040u) && (((wall_num - 0x19u) < 3u) || (wall_num >= 970u && wall_num <= 972u))) {
        return 1;
    }
    if ((t_area & 0x080u) && (static_cast<s16>(nm::view::WallRecordView(wall).wall_number()) == 0xA6)) {
        return 1;
    }
    if ((t_area & 0x100u) && ((u32)(nm::view::WallRecordView(wall).wall_number() - 0x9Cu) < 4u)) {
        return 1;
    }
    if ((t_area & 0x200u) && ((u32)(nm::view::WallRecordView(wall).wall_number() - 0xC4u) < 4u)) {
        return 1;
    }
    return 0;
}

// func_8012E2D8 (relative_facing_flags)
// Describes how two wrestlers face each other. Bit 1/2: a faces toward/away from b; bit 4/8: b faces
// toward/away from a.
s32 qcs_relative_facing_flags(P<void> a, P<void> b) {
    s32 ang = native::math_angle_to((s32)(a + 0x120).a, (s32)(b + 0x120).a);
    s32 da = native::math_angle_difference(nm::view::WrestlerView(a).facing(), ang);
    s32 flags = (native::math_iabs(da) >= 0x401) ? 2 : 1;
    s32 opp = native::math_add_angles(ang, 0x800);
    s32 db = native::math_angle_difference(nm::view::WrestlerView(b).facing(), opp);
    flags |= (native::math_iabs(db) >= 0x401) ? 8 : 4;
    return flags & 0xFFFF;
}

// func_801300F0 (set_place_from_end_level)
// Rewrites a wrestler's area bits from the end level of the move just finished
// (1 = ring, 2 = bit 4 the floor, 3 = bit 2 the apron, 6 = bit 0x400, 7 = bit 0x20); other levels leave
// them alone.
void qcs_set_place_from_end_level(P<void> wrestler) {
    u16 bits = nm::view::WrestlerView(wrestler).area_bits();
    switch (nm::view::WrestlerView(wrestler).end_level()) {
        case 1: nm::view::WrestlerView(wrestler).area_bits() = (u16)((bits & 0xF800u) | 0x001u); break;
        case 2: nm::view::WrestlerView(wrestler).area_bits() = (u16)((bits & 0xF800u) | 0x004u); break;
        case 3: nm::view::WrestlerView(wrestler).area_bits() = (u16)((bits & 0xF800u) | 0x002u); break;
        case 6: nm::view::WrestlerView(wrestler).area_bits() = (u16)((bits & 0xF800u) | 0x400u); break;
        case 7: nm::view::WrestlerView(wrestler).area_bits() = (u16)((bits & 0xFBE0u) | 0x020u); break;
        default: break;
    }
}

// func_80131BD0 (move_wrestler_by)
// Translates a wrestler by a vector: the root position and each of the 19 body points.
void qcs_move_wrestler_by(s32 wrestler, s32 delta) {
    s32 pos = wrestler + 0xFC;
    native::math_vec3_add(pos, delta, pos);
    for (s32 pt = 1, off = 0x120; pt < 0x14; ++pt, off += 0xC) {
        s32 p = wrestler + off;
        native::math_vec3_add(p, delta, p);
    }
}

// Native-vector overload of qcs_move_wrestler_by (no RDRAM scratch delta needed).
void qcs_move_wrestler_by_vec(s32 wrestler, const nm::Vec3f& delta) {
    f32 x, y, z;
    u32 pos = static_cast<u32>(wrestler + 0xFC);
    nm::state::read_vec3f(pos, x, y, z);
    nm::state::write_vec3f(pos, x + delta.x, y + delta.y, z + delta.z);
    for (s32 pt = 1, off = 0x120; pt < 0x14; ++pt, off += 0xC) {
        u32 p = static_cast<u32>(wrestler + off);
        nm::state::read_vec3f(p, x, y, z);
        nm::state::write_vec3f(p, x + delta.x, y + delta.y, z + delta.z);
    }
}

// func_801350D4 (copy_all_costumes)
// Copies all four costumes from one wrestler id to another using the stock copy-flags block.
void qcs_copy_all_costumes(s32 to_id, s32 from_id) {
    for (s32 i = 0; i < 4; ++i) {
        native::rom_copy_superstar_costume(to_id, i, from_id, i, static_cast<s32>(nm::addr::copy_all_costumes_flags));
    }
}

// func_801361C0 (wrestler_state_169_tag_partner)
// State 169 (tagging a partner): keeps the wrestler clear of others and walls and, on phase 0,
// starts animation 0x329D and arms the animation-ending handler.
void qcs_wrestler_state_169_tag_partner(P<void> step) {
    native::wh_find_touching_wrestler(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x40800000);
    native::eng_push_out_of_walls(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x40800000, 0, 0xFFFFE);
    s32 his = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(his).phase();
    if (phase == 0) {
        native::ama_start_animation(his, 0x329D, 3);
        native::maf_on_animation_ending((s32)step.a, 0);
    }
}

// func_8013E9B4 (commit_measure_entry)
// Commits the height/weight style entry typed on the on-screen keyboard: stores the whole or
// tenths part from the page cursor, rebuilds the combined value and its text, then either moves
// on to the tenths stage or parks the cursor on the final key.
void qcs_commit_measure_entry(void) {
    if (nm::keyboard_mode() != 0) {
        nm::measure_tenths_cursor() = nm::page_word_a() * 10;
    } else {
        nm::measure_whole_cursor() = nm::page_word_a() + nm::page_word_b() * 6;
    }
    nm::measure_value() = ((nm::measure_whole_cursor() * 8) + (nm::measure_tenths_cursor() / 10)) & 0xFF;
    native::sh_release_field_text((s32)nm::addr::keyboard_buffer);
    native::mem_zero_bytes((s32)nm::addr::keyboard_buffer, 0x15);
    native::awa_format_eighths_number((s32)nm::addr::keyboard_buffer, nm::measure_value(), 1);
    if (nm::keyboard_mode() != 0) {
        nm::page_word_a() = 0xF;
        nm::page_word_b() = 5;
        return;
    }
    nm::keyboard_mode() = 1;
    native::menu_keyboard_cursor_from_value();
}

// func_80141FFC (apply_part_choices_to_model)
// Copies the 13 part choices from the parts page into the preview actor's looks, including the
// main colour and, for two-colour parts, the second colour.
void qcs_apply_part_choices_to_model(void) {
    s32 looks = native::util_actor_looks(0);
    native::mem_zero_bytes(looks, 0x3F);
    P<void> rec(nm::addr::parts_page_part_colour_index);
    for (s32 i = 0; i < 0xD; ++i, rec += 0xA) {
        u32 dst = (u32)looks + (u32)nm::view::PartChoiceApplyRecView(rec).b2() * 3u;
        nm::view::ColourRgb8View(dst).r() = *P<u8>(nm::addr::part_choices + (u32)i);
        s8 mode = nm::view::PartChoiceApplyRecView(rec).b1();
        if (mode != 0) {
            s8 cidx = *P<s8>(rec);
            nm::view::ColourRgb8View(dst).g() = *P<u8>(nm::addr::colour_table + (u32)(s32)*P<s8>(nm::addr::part_colours + (u32)(s32)cidx));
            if (mode == 2) {
                nm::view::ColourRgb8View(dst).b() = *P<u8>(nm::addr::colour_table + (u32)(s32)*P<s8>(nm::addr::part_second_colours + (u32)(s32)cidx));
            }
        }
    }
    nm::part_second_colour_part_13() = 2;
}

// func_80000DB0 (scheduler_remove_client)
// Unlinks a client from the scheduler's singly linked client list, with interrupts masked.
void qcs_scheduler_remove_client(P<void> sc, s32 client) {
    native::os_set_int_mask();
    u32 cur = nm::view::OSSchedView(sc).current_audio_task_u();
    u32 prev = 0;
    while (cur != 0u) {
        if ((s32)cur == client) {
            u32 next = *P<u32>(cur);
            if (prev != 0u) {
                *P<u32>(prev) = next;
            } else {
                nm::view::OSSchedView(sc).current_audio_task_u() = next;
            }
            break;
        }
        prev = cur;
        cur = *P<u32>(cur);
    }
    native::os_set_int_mask();
}

// func_80004368 (flash_header_is_valid)
// Checks a flash page for the save header: magic 0x80721 plus two 8-byte signature strings.
// Returns 0 if valid, -1 otherwise.
s32 qcs_flash_header_is_valid(P<void> page) {
    if (nm::view::FlashValidRecView(page).w10() != 0x80721) {
        return -1;
    }
    for (u32 i = 0; i < 8u; ++i) {
        if (*P<u8>(page + (s32)i + 8) != *P<u8>(nm::addr::flash_header_string_a + i)) {
            return -1;
        }
        if (*P<u8>(page + (s32)i + 0x18) != *P<u8>(nm::addr::flash_header_string_b + i)) {
            return -1;
        }
    }
    return 0;
}

// func_800276F8 (count_playing_sounds)
// Counts active sound channels. Bit 0 of `which` counts channels that have a bank, bit 1 those without.
s32 qcs_count_playing_sounds(s32 which) {
    s32 total = nm::sound_channel_count();
    P<void> ch((u32)nm::sound_channels());
    s32 count = 0;
    for (s32 i = 0; i < total; ++i, ch += 0x13C) {
        if (nm::view::SoundChannelView(ch).script() != 0) {
            if (nm::view::SoundChannelView(ch).bank() != 0) {
                if (which & 1) {
                    ++count;
                }
            } else if (which & 2) {
                ++count;
            }
        }
    }
    return count;
}

// func_80027D6C (sound_source_word_8)
// For the channel playing `handle`, returns a word from its song record (or its bank when no
// song is set). Returns 0 for a null or unknown handle.
s32 qcs_sound_source_word_8(s32 handle) {
    if (handle == 0) {
        return 0;
    }
    s32 total = nm::sound_channel_count();
    P<void> ch((u32)nm::sound_channels());
    for (s32 i = 0; i < total; ++i, ch += 0x13C) {
        if (nm::view::SoundChannelView(ch).handle() == handle) {
            P<void> src(static_cast<u32>(nm::view::SoundChannelView(ch).song()));
            if (src.a == 0) {
                src = P<void>(static_cast<u32>(nm::view::SoundChannelView(ch).bank()));
            }
            return nm::view::ALVoiceView(src).pvoice();
        }
    }
    return 0;
}

// func_8002DEF0 (n_al_syn_set_fx_mix)
// Queues an effects-mix parameter change (clamped to 0x7F) for a synth voice at the current time.
void qcs_n_al_syn_set_fx_mix(P<void> voice, s32 amount) {
    P<void> pvoice = nm::view::NPVoiceView(voice).voice();
    if (pvoice.a == 0u) {
        return;
    }
    s32 update = static_cast<s32>(native::core_n_alloc_param().a);
    if (update == 0) {
        return;
    }
    s32 cur_time = nm::view::NSynthView(nm::n_synth()).current_time();
    s32 offset = nm::view::NPVoiceView(pvoice).offset();
    s32 amt = ((u32)(amount & 0xFF) >= 0x80u) ? 0x7F : (amount & 0xFF);
    nm::view::ALParamView(update).type() = 0x10;
    nm::view::ALParamView(update).delta() = cur_time + offset;
    nm::view::ALParamView(update).data() = amt;
    nm::view::ALParamView(update).next() = P<void>(0);
    native::brc_n_al_envmixer_param(P<void>((s32)pvoice.a), 3, update);
}

// func_8002E0B0 (n_al_syn_set_vol)
// Queues a volume change for a synth voice, ramped over `duration` converted to samples.
void qcs_n_al_syn_set_vol(P<void> voice, s32 volume, s32 duration) {
    P<void> pvoice = nm::view::NPVoiceView(voice).voice();
    if (pvoice.a == 0u) {
        return;
    }
    s32 update = static_cast<s32>(native::core_n_alloc_param().a);
    if (update == 0) {
        return;
    }
    s32 cur_time = nm::view::NSynthView(nm::n_synth()).current_time();
    s32 offset = nm::view::NPVoiceView(pvoice).offset();
    nm::view::ALParamView(update).type() = 0xB;
    nm::view::ALParamView(update).data() = (s32)(s16)volume;
    nm::view::ALParamView(update).delta() = cur_time + offset;
    *P<s32>((u32)update + 0x10u) = native::util_n_time_to_samples(duration);
    *P<s32>((u32)update + 0x00u) = 0;
    native::brc_n_al_envmixer_param(P<void>((s32)pvoice.a), 3, update);
}

// func_8003296C (al_get_vol)
// Computes an envelope volume after `samples` samples: volume times rate^(samples/8), with the
// rate given as a 16.16 fixed-point pair and the power taken by repeated squaring.
f32 qcs_al_get_vol(f32 volume, s32 samples, s32 rate_m, s32 rate_l) {
    s32 steps = samples >> 3;
    if (steps == 0) {
        return volume;
    }
    f32 factor = 1.0f;
    f32 rate = ((f32)(rate_m << 16) + (f32)(rate_l & 0xFFFF)) / 65536.0f;
    for (s32 i = 0; i < 32; ++i) {
        if (steps & 1) {
            factor *= rate;
        }
        steps >>= 1;
        if (steps == 0) {
            break;
        }
        rate *= rate;
    }
    return volume * factor;
}

// func_8003B440 (pfs_select_bank)
// Selects a Controller Pak memory bank by writing 32 copies of the bank number to address
// block 0x400; records the active bank on success and returns the status.
s32 qcs_pfs_select_bank(P<void> pfs, s32 bank) {
    u8 buf[32];
    for (s32 i = 0; i < 0x20; ++i) {
        buf[i] = static_cast<u8>(bank);
    }
    s32 status = native::gcf_cont_ram_write_host(static_cast<s32>(P<void>(nm::view::OSPfsView(pfs).queue()).a), nm::view::OSPfsView(pfs).channel(), 0x400, buf, 0);
    if (status == 0) {
        nm::view::OSPfsView(pfs).activebank() = (s8)bank;
    }
    return status;
}

// func_8003C3C0 (pi_copy_bus_timings)
// Reads the eight PI bus timing registers and copies them into the two cartridge domain handles.
void qcs_pi_copy_bus_timings(void) {
    s32 lat1 = *P<s32>(0xA4600014u);
    s32 pls1 = *P<s32>(0xA4600018u);
    s32 pgs1 = *P<s32>(0xA460001Cu);
    s32 rel1 = *P<s32>(0xA4600020u);
    s32 lat2 = *P<s32>(0xA4600024u);
    s32 pls2 = *P<s32>(0xA4600028u);
    s32 pgs2 = *P<s32>(0xA460002Cu);
    s32 rel2 = *P<s32>(0xA4600030u);
    nm::pi_domain1_handle_type() = 7;
    nm::pi_domain2_handle_type() = 7;
    nm::pi_domain1_handle_latency() = (s8)lat1;
    nm::pi_domain1_handle_pulse() = (s8)pls1;
    nm::pi_domain1_handle_page_size() = (s8)pgs1;
    nm::pi_domain1_handle_release() = (s8)rel1;
    nm::pi_domain2_handle_latency() = (s8)lat2;
    nm::pi_domain2_handle_pulse() = (s8)pls2;
    nm::pi_domain2_handle_page_size() = (s8)pgs2;
    nm::pi_domain2_handle_release() = (s8)rel2;
}

// func_800DF4F0 (keep_text_texture_in_cache)
// Pins a text texture in the sprite cache. An existing entry gets its use count raised; otherwise
// a free entry is claimed. Returns the cached texture, or frees the texture and returns 0 when full.
s32 qcs_keep_text_texture_in_cache(s32 texture) {
    s32 entry = native::ui_find_sprite_cache_entry(texture);
    if (entry == 0) {
        entry = native::ui_find_sprite_cache_entry(-1);
        if (entry == 0) {
            native::awa_free_text_texture(texture);
            return 0;
        }
        const nm::view::SpriteCacheEntryView sc(static_cast<u32>(entry));
        sc.file() = texture;
        sc.picture() = P<void>(texture);
        sc.keep() = 2;
        sc.flags() = sc.flags() | 2;
    } else {
        const nm::view::SpriteCacheEntryView sc(static_cast<u32>(entry));
        sc.keep() = sc.keep() + 1;
    }
    return static_cast<s32>(P<void>(nm::view::SpriteCacheEntryView(static_cast<u32>(entry)).picture()).a);
}

// func_800E35E4 (title_use_in_save)
// Reports how a title id is used in the save: 0x10 if any of 15 saved records uses it, 1 if it
// is the saved progress title, 2 if it is the saved story's championship, else 0.
s32 qcs_title_use_in_save(s32 id) {
    P<void> img = nm::save_image();
    for (s32 i = 0; i < 0xF; ++i) {
        if (*P<u8>(img + 0x6E84 + i * 0xE) == (u8)id) {
            return 0x10;
        }
    }
    if ((s32)*P<u8>((nm::save_image()) + 0x6F91) == id) {
        return 1;
    }
    return (native::save_story_node_championship() == id) ? 2 : 0;
}

// func_8010ACA0 (fade_out_editor_side_widgets)
// Fades out the widgets beside the editor's main list (and the alias pair if it is showing).
void qcs_fade_out_editor_side_widgets(void) {
    for (s32 i = 0; i < 6; ++i) {
        native::gwm_menu_widget_command(0, i + 0x17, 0xF, 5, 0, 0);
        native::gwm_menu_widget_command(0, i + 0x1D, 0xF, 5, 0, 0);
    }
    native::gwm_menu_widget_command(0, 0x23, 0xF, 5, 0, 3);
    native::gwm_menu_widget_command(0, 0x2D, 0xF, 5, 0, 0);
    native::gwm_menu_widget_command(0, 0x2E, 0xF, 5, 0, 0);
    native::gwm_menu_widget_command(0, 0x2B, 0x12, 5, 0, 0);
    native::gwm_menu_widget_command(0, 0x33, 0x12, 5, 0, 0);
    native::gwm_menu_widget_command(0, 0x2F, 0x12, 5, 0, 0);
    native::gwm_menu_widget_command(0, 0x4C, 0x12, 5, 0, 0);
    if (native::gwm_menu_widget_command(0, 0x36, 0x16, 0, 0, 0) != 0) {
        native::gwm_menu_widget_command(0, 0x36, 0xF, 5, 0, 0);
        native::gwm_menu_widget_command(0, 0x35, 0xF, 5, 0, 0);
    }
}

// func_8010EC30 (fighting_style_page_leave)
// Leaving the fighting style page: fades out every visible widget 0..12 and widget 0x39.
void qcs_fighting_style_page_leave(void) {
    for (s32 i = 0; i < 0xD; ++i) {
        if (native::gwm_menu_widget_command(1, i, 0x16, 0, 0, 0) != 0) {
            native::gwm_menu_widget_command(1, i, 0xF, 5, 0, 1);
        }
    }
    native::gwm_menu_widget_command(1, 0x39, 0xF, 5, 0, 0);
}

// func_80111F18 (advance_move_tallies)
// Advances each wrestler's move tally ring index (wrapping at 30) and clears the new entry.
// The wrestler count is read from ctx->r28.
void qcs_advance_move_tallies(void) {
    s32 count = nm_slot_count();
    const nm::view::WrestlerView wrestlers(nm::addr::wrestler_records);
    s32 i = 0;
    do {
        const nm::view::WrestlerView w = wrestlers[i];
        s32 next = w.move_tally_index() + 1;
        if (next >= 0x1E) {
            next = 0;
        }
        w.move_tally_index() = next;
        u32 base = (u32)static_cast<s32>(w.move_tally()) + (u32)(next * 2);
        nm::view::S8PairView(base).first() = 0;
        nm::view::S8PairView(base).second() = 0;
        ++i;
    } while (i < count);
}

// func_801177C8 (reset_picture_cache)
// Empties the picture cache: clears the 6 small and 3 large file slots and resets their use order.
void qcs_reset_picture_cache(void) {
    for (s32 i = 0; i < 6; ++i) {
        *P<s16>(nm::addr::picture_cache_small_files + (u32)(i * 2)) = 0;
        *P<s16>(nm::addr::picture_cache_small_use_order + (u32)(i * 2)) = (s16)i;
    }
    for (s32 j = 0; j < 3; ++j) {
        *P<s16>(nm::addr::picture_cache_large_files + (u32)(j * 2)) = 0;
        *P<s16>(nm::addr::picture_cache_large_use_order + (u32)(j * 2)) = (s16)j;
    }
}

// func_80118E54 (place_intro_layer_rotated)
// Positions an intro layer at (x, y) plus an offset rotated by the layer's angle; the
// horizontal result is stretched by 1.5.
void qcs_place_intro_layer_rotated(P<void> layer, s32 x, s32 y, s32 dx, s32 dy) {
    f64 scale = nm::f64_0p0017453277777777778_6();
    f32 s = native::math_sinf((f32)((f64)nm::view::IntroLayerView(layer).angle() * scale));
    f32 c = native::math_cosf((f32)((f64)nm::view::IntroLayerView(layer).angle() * scale));
    f32 fdx = (f32)dx;
    f32 fdy = (f32)dy;
    nm::view::IntroLayerView(layer).y() = (s16)LIFT_TRUNC_W_S((f32)y + (fdy * c - fdx * s));
    nm::view::IntroLayerView(layer).x() = (s16)LIFT_TRUNC_W_S((f32)x + ((fdx * c + fdy * s) * 1.5f));
}

// Native-span helper for narrow_span_to_width operating directly on x0/x1 references.
s32 qcs_narrow_span_to_width_native(P<void> picture, s32& x0, s32& x1, s32 full) {
    if (full == 0) {
        return 0;
    }
    s32 width = nm::view::TextTextureView(picture).width();
    if (width < full) {
        s32 left = x0;
        s32 right = x1;
        s32 sw = right - left;
        s32 scaled = sw * width;
        s32 cut = sw - LIFT_DIV(scaled, full);
        s32 half = cut / 2;
        x0 = left + half;
        x1 = right - half;
        return nm::view::TextTextureView(picture).width();
    }
    return full;
}

// func_8011CD58 (narrow_span_to_width)
// If the text picture is narrower than `full`, shrinks the span symmetrically to the picture's
// share of the width and returns the picture width; otherwise returns `full` (0 stays 0).
s32 qcs_narrow_span_to_width(P<void> picture, P<void> span, s32 full) {
    if (full == 0) {
        return 0;
    }
    if (nm::view::TextTextureView(picture).width() < full) {
        s32 x0 = nm::view::QuadSpanView(span).start();
        s32 x1 = nm::view::QuadSpanView(span).end();
        s32 res = qcs_narrow_span_to_width_native(picture, x0, x1, full);
        nm::view::QuadSpanView(span).start() = x0;
        nm::view::QuadSpanView(span).end() = x1;
        return res;
    }
    return full;
}

// func_8012499C (new_superstar_defaults)
// Fills a newly created wrestler with defaults: name, short name and nickname, height/weight and
// media values, preset looks, and the default moveset and parameters read from files 0x28C/0x28B.
void qcs_new_superstar_defaults(P<void> editor) {
    u8 packed_moveset_buf[0xB8]{};
    u8 packed_params_buf[0x50]{};

    s32 name_len = native::str_length((s32)nm::addr::new_superstar_default_name) + 1;
    native::mem_copy_memory((s32)nm::addr::new_superstar_default_name, (s32)(editor + 0x268).a, name_len);
    name_len = native::str_length((s32)nm::addr::new_superstar_default_name) + 1;
    native::mem_copy_memory((s32)nm::addr::new_superstar_default_name, (s32)(editor + 0x27D).a, name_len);
    s32 nick_len = native::str_length((s32)nm::addr::new_superstar_default_nickname) + 1;
    native::mem_copy_memory((s32)nm::addr::new_superstar_default_nickname, (s32)(editor + 0x288).a, nick_len);

    P<s32> next_words(static_cast<u32>(nm::view::EditorStateView(editor).next_screen_words()));
    nm::view::EditorStateView(editor).profile_height_s() = 0xF;
    nm::view::EditorStateView(editor).profile_weight() = 0x8C;
    nm::view::EditorStateView(editor).profile_music_flag_s() = 0x33;
    nm::view::EditorStateView(editor).profile_video_flag_s() = 0;
    *next_words = -0xF;

    native::hfs_fill_preset_looks(static_cast<s32>(nm::view::EditorStateView(editor).actors()) + 0x2AF, 1);
    (void)native::files_read_host(0x28C, packed_moveset_buf, sizeof(packed_moveset_buf));
    (void)native::files_read_host(0x28B, packed_params_buf, sizeof(packed_params_buf));
    const u32 slots_addr = (editor + 0x580).a;
    const u32 abil_addr = (editor + 0xC58).a;
    native::roster_moves_pre_host(packed_moveset_buf, slots_addr, abil_addr);
    nm::state::on_rdram_pre_access_range(slots_addr, 0x6D8u);
    nm::state::on_rdram_pre_access_range(abil_addr, 0x70u);
    native::orig_unpack_moveset_host(packed_moveset_buf, static_cast<s32>(slots_addr),
                                     packed_params_buf, static_cast<s32>(abil_addr));
    native::roster_moves_post();
    nm::state::on_rdram_write_range(slots_addr, 0x6D8u);
    nm::state::on_rdram_write_range(abil_addr, 0x70u);
    native::htm_reset_move_slots_from_moveset((s32)editor.a);
    native::maf_abilities_to_move_slot_fields((s32)editor.a);
}

// func_80126FFC (subcategory_first_slot)
// Sums the slot counts of the move subcategory records that precede (category, sub), giving
// that subcategory's first slot; the third argument is added to the result.
s32 qcs_subcategory_first_slot(s32 category, s32 sub, s32 unused_a2) {
    u32 rec = nm::addr::move_subcategories;
    s32 slots = 0;
    while ((s32)*P<u8>(rec) != category || (s32)nm::view::MoveSubcatRecView(rec).b1() != sub) {
        slots += (s32)nm::view::MoveSubcatRecView(rec).b22();
        rec += 0x23u;
    }
    return static_cast<s32>((slots + unused_a2));
}

// func_8012712C (try_join_double_team)
// Lets `partner` join a double-team move when all three wrestlers share an area, `man` is in the
// tie-up state 0x52 with grab flag 0x800 and has taken at most 10 slide steps. The move variant
// depends on which of target and partner are behind. Returns 1 if the move started.
s32 qcs_try_join_double_team(P<void> partner, P<void> man) {
    P<void> target(kAddrWrestlers + (u32)(nm::view::WrestlerView(man).target_slot() * 0x358));
    if (!(nm::view::WrestlerView(man).area_bits() & nm::view::WrestlerView(target).area_bits() & nm::view::WrestlerView(partner).area_bits() & 0x3C5u)) {
        return 0;
    }
    if (nm::view::WrestlerView(man).state() != 0x52 || !(nm::view::WrestlerView(man).grab_flags() & 0x800) || nm::view::WrestlerView(man).slide_steps() >= 0xB) {
        return 0;
    }
    s32 flags;
    if (nm::view::WrestlerView(target).grab_flags() & 0x80) {
        flags = (nm::view::WrestlerView(partner).grab_flags() & 0x80) ? 0x2000 : 0x4000;
    } else {
        flags = (nm::view::WrestlerView(partner).grab_flags() & 0x80) ? 0x4000 : 0x1000;
    }
    native::agm_start_double_team_move((s32)target.a, (s32)partner.a, (s32)man.a, flags);
    return 1;
}

// func_801281FC (step_grapple_tie_up_attacker)
// One step of the attacker's slide into a grapple tie-up. While steps remain it moves and turns
// the attacker (dragging the target clear of walls) and returns 0; when done it snaps to the
// wanted facing, stores the tie-up step count and returns 1.
s32 qcs_step_grapple_tie_up_attacker(P<void> step) {
    P<void> his = nm::view::StepContextView(step).his_record();
    if (nm::view::WrestlerView(his).slide_steps() >= nm::view::WrestlerView(his).turn_steps()) {
        nm::view::WrestlerView(his).facing() = nm::view::WrestlerView(his).wanted_facing();
        s32 steps = native::wh_grapple_tie_up_steps(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)));
        nm::view::WrestlerView(nm::view::StepContextView(step).his_record()).slide_steps() = (s16)steps;
        return 1;
    }
    native::qcs_move_wrestler_by((s32)his.a, (s32)(his + 0x288).a);
    his = nm::view::StepContextView(step).his_record();
    s32 facing = native::math_add_angles(nm::view::WrestlerView(his).facing(), nm::view::WrestlerView(his).slide_turn());
    his = nm::view::StepContextView(step).his_record();
    nm::view::WrestlerView(his).facing() = facing;
    if (nm::view::WrestlerView(his).grab_flags() & 0x800) {
        native::core_push_out_of_walls_carrying(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), 0, 0x41800000, 0xFFFFE);
    }
    his = nm::view::StepContextView(step).his_record();
    nm::view::WrestlerView(his).slide_steps() = (s16)(static_cast<u16>(nm::view::WrestlerView(his).slide_steps()) + 1u);
    return 0;
}

// func_801373E4 (not_current_title_holder)
// Returns 0 if the wrestler id is one of the two holders of the title on the line, else 1
// (also 1 when no title is at stake).
s32 qcs_not_current_title_holder(s32 id) {
    s32 title = nm::title_on_the_line();
    if (title < 0) {
        return 1;
    }
    u16 h0_id = 0u, h1_id = 0u;
    u8 h0_cos = 0u, h1_cos = 0u;
    if (native::belts_get_holder(title, h0_id, h0_cos, h1_id, h1_cos)) {
        if (h0_id != 0u && static_cast<s32>(h0_id) == id) {
            return 0;
        }
        if (h1_id != 0u && static_cast<s32>(h1_id) == id) {
            return 0;
        }
    }
    return 1;
}

// func_8013C80C (show_data_page_tab_2_list)
// Switches the data page to tab 2 and sets up its scrolling wrestler list row. Returns screen code 0xD.
s32 qcs_show_data_page_tab_2_list(void) {
    nm::data_page_tab() = 2u;
    P<void> row((u32)(static_cast<s32>(nm::data_page_rows()) + 0x440));
    nm::view::MenuRowView(row).label() = 0x3300;
    nm::view::MenuRowView(row).style() = P<void>((s32)nm::addr::menu_row_style_62);    nm::view::MenuRowView(row).y() = 0.0f;    nm::view::MenuRowView(row).flags() = (u16)(nm::view::MenuRowView(row).flags() & 0xFFF0u);
    s32 count = native::roster_superstars_list(0);
    nm::view::MenuRowView(row).kind_data() = (u16)count;
    nm::view::MenuRowView(row).list_top() = 0;
    nm::view::MenuRowView(row).list_count() = (s16)(nm::view::MenuRowView(row).kind_data() - 8u);
    nm::data_page_cursor() = 0;
    return 0xD;
}

// func_8013EDB0 (text_is_not_blank)
// Returns 1 if the string contains any character other than the keyboard's blank character.
s32 qcs_text_is_not_blank(P<u8> text) {
    s32 pos = 0;
    while (*P<u8>(text + pos) != 0u) {
        ++pos;
    }
    u8 blank = nm::keyboard_blank_char();
    while (pos > 0) {
        if (*P<u8>(text + (pos - 1)) != blank) {
            return 1;
        }
        --pos;
    }
    return 0;
}

// func_8000161C (add_to_draw_list_once)
// Appends a bone's draw object to this frame's draw list unless it is already there.
void qcs_add_to_draw_list_once(P<void> bone) {
    s32 count = nm::draw_list_count();
    s32 obj = static_cast<s32>(P<void>(nm::view::BoneView(bone).draw_object()).a);
    for (u32 i = 0; i < (u32)count; ++i) {
        if (*P<s32>(nm::addr::frame_draw_list + i * 4u) == obj) {
            return;
        }
    }
    count = nm::draw_list_count();
    *P<s32>(nm::addr::frame_draw_list + (u32)(count * 4)) = obj;
    nm::draw_list_count() = (s16)(count + 1);
}

// func_800082A8 (pack_bits)
// ORs the low `bits` bits of value into a bit buffer at *position and advances the position.
void qcs_pack_bits_native(s32 value, s32 bits, s32 buffer, s32& position) {
    s32 bit = position;
    s32 byte_idx = (bit < 0 ? (bit + 7) : bit) >> 3;
    u32 shifted = ((u32)value & ((1u << (bits & 31)) - 1u)) << (bit & 7);
    u32 dst = (u32)(buffer + byte_idx);
    if (shifted & 0x000000FFu) nm::view::ColourRgba8View(dst).r() = (u8)(nm::view::ColourRgba8View(dst).r() | shifted);
    if (shifted & 0x0000FF00u) nm::view::ColourRgba8View(dst).g() = (u8)(nm::view::ColourRgba8View(dst).g() | (shifted >> 8));
    if (shifted & 0x00FF0000u) nm::view::ColourRgba8View(dst).b() = (u8)(nm::view::ColourRgba8View(dst).b() | (shifted >> 16));
    if (shifted & 0xFF000000u) nm::view::ColourRgba8View(dst).alpha() = (u8)(nm::view::ColourRgba8View(dst).alpha() | (shifted >> 24));
    position = bit + bits;
}

void qcs_pack_bits(s32 value, s32 bits, s32 buffer, P<s32> position) {
    s32 bit = *position;
    qcs_pack_bits_native(value, bits, buffer, bit);
    *position = bit;
}

// func_80009DD0 (outline_text_texture)
// Draws an outline around a text texture. Mode 0x10 runs six passes with colours 6..1; mode
// 0x20 runs two passes and mode 0x30 one pass with the current outline colour.
void qcs_outline_text_texture(s32 picture, s32 scratch, s32 mode) {
    if (mode == 0x10) {
        for (s32 p = 6; p > 0; --p) {
            native::ssd_outline_text_texture_once(picture, scratch, p);
        }
        return;
    }
    if (mode == 0x20) {
        native::ssd_outline_text_texture_once(picture, scratch, (s32)nm::text_outline_colour());
        native::ssd_outline_text_texture_once(picture, scratch, (s32)nm::text_outline_colour());
    } else if (mode == 0x30) {
        native::ssd_outline_text_texture_once(picture, scratch, (s32)nm::text_outline_colour());
    }
}

// func_8001089C (allocate_mesh_pool)
// (Re)allocates a mesh pool's vertex buffer (16 bytes each) and command buffer (8 bytes each),
// freeing any previous buffers and resetting the used counts.
void qcs_allocate_mesh_pool(P<void> pool, s32 vertex_count, s32 command_count) {
    s32 pts = nm::view::MeshPoolView(pool).points();
    if (pts != 0) {
        native::mem_heap_free(pts);
        nm::view::MeshPoolView(pool).points() = 0;
    }
    nm::view::MeshPoolView(pool).points_used() = 0;
    nm::view::MeshPoolView(pool).point_room() = (s16)vertex_count;
    nm::view::MeshPoolView(pool).points() = static_cast<s32>(native::mem_heap_alloc((vertex_count & 0xFFFF) * 0x10));
    s32 cmds = nm::view::MeshPoolView(pool).commands();
    if (cmds != 0) {
        native::mem_heap_free(cmds);
        nm::view::MeshPoolView(pool).commands() = 0;
    }
    nm::view::MeshPoolView(pool).commands_used() = 0;
    nm::view::MeshPoolView(pool).command_room() = (s16)command_count;
    nm::view::MeshPoolView(pool).commands() = nm_arg<s32>(native::mem_heap_alloc((command_count & 0xFFFF) * 8));
}

// func_800119A4 (load_animation_file_headers)
// One-time load of the first four bytes of each of the 0x169B animation files (ids from 0x2DD9)
// into a heap table of header pairs.
void qcs_load_animation_file_headers(void) {
    if (nm::anim_headers_need_load() == 0) {
        return;
    }
    nm::anim_headers() = static_cast<s32>(native::mem_heap_alloc(0x5A6C).a);
    s32 tmp = static_cast<s32>(native::mem_heap_alloc(4).a);
    for (u32 idx = 0; idx < 0x169Bu; ++idx) {
        const nm::FileInfo info = native::files_info_native((idx + 0x2DD9u) & 0xFFFFu);
        native::sls_read_from_rom(info.rom_start, tmp, 4);
        u32 dst = (u32)nm::anim_headers() + idx * 4u;
        nm::view::U16PairView(dst).first() = nm::view::U16PairView(tmp).first();
        nm::view::U16PairView(dst).second() = nm::view::U16PairView(tmp).second();
    }
    native::mem_heap_free(tmp);
    nm::anim_headers_need_load() = 0;
}

// func_80027DD0 (sound_instrument_table)
// Returns the instrument table for the channel playing `handle`, from its song record or,
// without a song, from its bank. Returns 0 for a null or unknown handle.
s32 qcs_sound_instrument_table(s32 handle) {
    if (handle == 0) {
        return 0;
    }
    s32 total = nm::sound_channel_count();
    P<void> ch((u32)nm::sound_channels());
    for (s32 i = 0; i < total; ++i, ch += 0x13C) {
        if (nm::view::SoundChannelView(ch).handle() == handle) {
            P<void> song(static_cast<u32>(nm::view::SoundChannelView(ch).song()));
            if (song.a == 0) {
                return *P<s32>(P<void>(static_cast<u32>(nm::view::SoundChannelView(ch).bank())) + 0x14);
            }
            return nm::view::SoundSongRecView(song).w20();
        }
    }
    return 0;
}

// func_8002A174 (script_loop_start)
// Sound script "loop start": pushes the loop count byte, the script position after it, and the
// channel's current level/bend tracks and values onto the channel's loop stack. Returns the next script position.
s32 qcs_script_loop_start(P<void> channel, s32 script) {
    u8 depth = nm::view::SoundChannelView(channel).loop_depth();
    s32 next = script + 1;
    u32 idx = static_cast<u32>(depth);
    auto chv = nm::view::SoundChannelView(channel);

    chv.loop_count_at(idx) = *P<u8>((u32)script);
    chv.loop_return_at(idx) = next;
    chv.loop_level_track_at(idx) = chv.level_track();
    chv.loop_bend_track_at(idx) = chv.bend_track();
    chv.loop_level_at(idx) = chv.level();
    chv.loop_bend_value_at(idx) = chv.bend_value();
    chv.loop_level_track_counter_at(idx) = chv.level_track_counter();
    chv.loop_bend_track_counter_at(idx) = chv.bend_track_counter();
    chv.loop_depth() = (u8)(depth + 1u);

    return static_cast<s32>(next);
}

// func_8002A5A4 (script_sound_event)
// Sound script event command: advances past the event payload; sound_event_callback (0x8008D2C0)
// is initialized to 0 and aud_set_event_callback (func_80027E48) has no callers in the ROM.
s32 qcs_script_sound_event(P<void> channel, P<void> script) {
    u8 event_byte = nm::view::BytePairView(script).b0();
    P<void> next = script + 2 + ((nm::view::BytePairView(script).b1() & 0x80u) ? 1 : 0);
    if ((nm::view::SoundChannelView(channel).flags() & 3) == 2) {
        (void)nm::sound_event_callback();
        (void)event_byte;
    }
    return static_cast<s32>(next.a);
}

// func_8003D160 (pi_raw_start_dma)
// Starts a raw PI DMA once the interface is idle. Direction 0 reads from the cartridge, 1 writes
// to it; any other direction returns -1.
s32 qcs_pi_raw_start_dma(s32 direction, s32 cart_address, s32 dram, s32 size) {
    while (*P<s32>(0xA4600010u) & 3) {}
    *P<s32>(0xA4600000u) = native::os_virtual_to_physical(dram);
    *P<s32>(0xA4600004u) = (*P<s32>(nm::addr::os_rom_base) | cart_address) & 0x1FFFFFFF;
    if (direction == 0) {
        *P<s32>(0xA460000Cu) = size - 1;
        return 0;
    }
    if (direction == 1) {
        *P<s32>(0xA4600008u) = size - 1;
        return 0;
    }
    return -1;
}

// func_800DA3F4 (average_model_depth)
// Averages one float field of the draw objects of up to four model slots that are not hidden;
// returns 0x7FFFFFFF when none qualify.
s32 qcs_average_model_depth(void) {
    s32 total = 0;
    s32 counted = 0;
    P<void> rec(nm::addr::model_slot_extra_part_bones);
    const s32 fe_actor_count = (nm::front_end_actor_mode() == 5 && native::scene_ext_state().fe_model_slots > 4)
        ? native::scene_ext_state().fe_model_slots : 4;
    for (s32 i = 0; i < fe_actor_count; ++i, rec += 0x1810) {
        if (!(nm::view::ModelPartView(rec).commands_b() & 0x80u)) {
            P<void> obj = *P<P<void>>(rec + 0x14);
            if (obj.a != 0) {
                ++counted;
                total += LIFT_TRUNC_W_S(nm::view::MatchObjectView(obj).wobble_x());
            }
        }
    }
    if (counted != 0) {
        return LIFT_DIV(total, counted);
    }
    return 0x7FFFFFFF;
}

// func_800DCBF0 (clear_hud_message_and_sprites)
// Clears the HUD message and its timer, hides the four message sprites and frees their buffers.
void qcs_clear_hud_message_and_sprites(void) {
    nm::hud_message() = 0;
    nm::hud_message_timer() = 0;
    u32 part = nm::addr::hud_sprite_parts;
    u32 obj_off = 0;
    for (u32 i = 0; i < 4u; ++i, part += 0x34u, obj_off += 0xDCu) {
        P<s32> sprite_obj = *P<P<s32>>(nm::addr::hud_message_sprite_draw_objects + obj_off);
        *sprite_obj = *sprite_obj | 0x80;
        native::sls_free_part_buffers((s32)part);
    }
}

// func_800DDAE4 (date_text)
// Returns text for a packed date: a fixed "unset" string for 0, otherwise a cached text texture
// that is formatted on first use (an empty string if no texture is available).
s32 qcs_date_text(s32 date, s32 pad) {
    if (date == 0) {
        return (s32)nm::addr::date_text_unset;
    }
    s32 rec = native::gta_make_text_texture(date, static_cast<s32>((pad != 0) ? 2 : 1));
    if (rec == 0) {
        return (s32)nm::addr::front_end_empty_text;
    }
    if (*P<u8>((u32)rec) == 0xFFu) {
        native::pmc_format_date(rec, date & 0xFFFF, pad);
    }
    return rec;
}

// func_800E2838 (unpack_rules)
// Unpacks a bit-packed rule set: a 4-bit rules kind into rows[0], then each field listed for
// that kind (row index, bit width) into its row.
void qcs_unpack_rules(s32 packed, P<s8> rows) {
    s32 pos = 0;
    auto write_rule_byte = [](u32 addr, s32 v) {
        if (u8* p = nm::state::preset_rules_byte_ptr(addr)) {
            *p = static_cast<u8>(v);
        } else {
            *P<s8>(addr) = static_cast<s8>(v);
        }
    };
    s32 kind = native::gta_unpack_bits_native(4, packed, pos);
    write_rule_byte(rows.a, kind);
    P<u8> entry = *P<P<u8>>(nm::addr::rules_field_lists + (u32)((kind & 0xFF) * 4));
    while (nm::view::CharPairView(entry).c1() != 0u) {
        s32 val = native::gta_unpack_bits_native((s32)nm::view::CharPairView(entry).c1(), packed, pos);
        write_rule_byte((rows + (s32)*entry).a, val);
        entry += 2;
    }
}

// func_800E49FC (open_save_image)
// Allocates the save block (save image, pak buffer and Game Boy buffer), builds the roster,
// opens the flash save and loads it; creates a new save or fills defaults when loading reports so.
void qcs_open_save_image(void) {
    nm::pak_note_number() = 0;
    nm::pak_channel() = -1;
    s32 block = static_cast<s32>(native::mem_heap_alloc(0x9F40).a);
    nm::pak_buffer() = block + 0x7800;
    nm::save_image_block() = block;
    nm::ref<s32>(nm::addr::save_image) = block;
    nm::gb_save_buffer() = block + 0x9B00;
    native::roster_build_all();
    native::misc_free_pak_notes();
    native::save_open_flash(nm::ref<s32>(nm::addr::save_image), 0x7170);
    s32 res = native::agm_load_save_from_flash();
    native::sh_load_flag_bits_from_save();
    native::misc_load_money_from_save();
    if (res == -1) {
        native::core_create_new_save();
    } else if (res == 1) {
        native::htm_fill_save_with_defaults();
    }
}

// func_800E65E8 (copy_actor_looks)
// Copies a record's 21 edited part looks (3 bytes each) to its applied looks; part 3's model
// byte is zeroed unless with_part3 is set.
void qcs_copy_actor_looks(s32 record, s32 with_part3) {
    P<u8> src((u32)(record + 0x2AF));
    P<u8> dst((u32)(record + 0x270));
    for (s32 part = 0; part < 0x15; ++part, src += 3, dst += 3) {
        *dst = (with_part3 == 0 && part == 3) ? 0u : *src;
        nm::view::PartColourPairView(dst).col_a() = nm::view::PartColourPairView(src).col_a();
        nm::view::PartColourPairView(dst).col_b() = nm::view::PartColourPairView(src).col_b();
    }
}

// func_800E801C (list_page_groups)
// Lists which move groups of a moves page have any slots, storing their indices and the count.
// Returns the count.
P<void> qcs_list_page_groups(s32 page) {
    u32 off = (u32)(page * 4);
    nm::ref<u32>(nm::addr::moves_page_group_count) = 0u;
    s32 count = *P<u8>(nm::addr::move_page_group_counts + off);
    for (s32 i = 0; i < count; ++i) {
        s32 n = native::wrs_list_group_slots((s32)*P<u8>(nm::addr::move_page_first_groups + off) + i);
        if (n != 0) {
            u32 cur = nm::ref<u32>(nm::addr::moves_page_group_count);
            *P<s8>(nm::addr::moves_page_used_groups + cur) = (s8)i;
            nm::ref<u32>(nm::addr::moves_page_group_count) = cur + 1u;
        }
        count = *P<u8>(nm::addr::move_page_group_counts + off);
    }
    return nm::moves_page_group_count();
}

// func_800F0D04 (tick_slot_clock)
// Runs a per-slot clock (ticks at 30 per second, seconds, minutes) while the AI's wrestler is at
// area bit 4 without match flag 1; resets the clock otherwise.
void qcs_tick_slot_clock(s32 slot) {
    P<void> w = nm::ai_wrestler_now();
    u32 clk = nm::addr::slot_clocks + (u32)(slot * 3);
    if ((nm::view::WrestlerView(w).area_bits() & 4u) && !(nm::view::WrestlerView(w).match_flags() & 1u)) {
        u8 ticks = (u8)(nm::view::SlotClockView(clk).ticks() + 1u);
        nm::view::SlotClockView(clk).ticks() = ticks;        if ((s8)ticks >= 30) {
            nm::view::SlotClockView(clk).ticks() = 0u;            nm::view::SlotClockView(clk).seconds() = (u8)(nm::view::SlotClockView(clk).seconds() + 1u);        }
        if (static_cast<s8>(nm::view::SlotClockView(clk).seconds()) >= 60) {
            nm::view::SlotClockView(clk).seconds() = 0u;            nm::view::SlotClockView(clk).minutes() = (u8)(nm::view::SlotClockView(clk).minutes() + 1u);        }
    } else {
        nm::view::SlotClockView(clk).minutes() = 0u;        nm::view::SlotClockView(clk).seconds() = 0u;        nm::view::SlotClockView(clk).ticks() = 0u;    }
}

// func_800F0E78 (count_recent_states)
// Counts how many of a slot's most recent states (at most 16) equal `value`. Mode 0 returns
// the count; other modes return 0 in practice (mode 1 yields the count's sign bit).
u32 qcs_count_recent_states(s32 slot, s32 value, s32 count, s32 mode) {
    s32 capped = (count >= 17) ? 16 : count;
    u32 matches = 0;
    if (capped > 0) {
        u32 base = nm::addr::wrestler_state_histories + (u32)(slot << 5);
        s16 v16 = (s16)value;
        for (s32 i = 0; i < capped; ++i) {
            if (*P<s16>(base + (u32)(i * 2)) == v16) {
                ++matches;
            }
        }
    }
    if (mode == 0) {
        return matches;
    }
    return (mode == 1) ? (matches >> 31) : 0u;
}

// func_801084CC (load_page_text_file)
// Loads a page text file into the shared buffer unless it is already the loaded one, recording
// its id and size. Returns the buffer address.
s32 qcs_load_page_text_file(s32 file) {
    if (nm::page_text_file() != (s16)file) {
        s32 file16 = file & 0xFFFF;
        const nm::FileInfo info = native::files_info_native(static_cast<u32>(file16));
        u32 dst = nm::addr::page_text_file + 8u;
        native::files_read_native(file16, (s32)dst);
        nm::page_text_file() = (s16)file;
        nm::page_text_file_size() = info.size;
    }
    return static_cast<s32>(nm::addr::page_text_file);
}

// func_80109CDC (set_entrant_belt_flags)
// Clears the belt flags of all entrants, then (outside match type 0x100000) flags the entering
// entrant, and the partner where applicable, as carrying the title on the line.
void qcs_set_entrant_belt_flags(void) {
    nm::entrant_belt_flags_3() = 0;
    nm::entrant_belt_flags_2() = 0;
    nm::view::PairWordView(nm::addr::entrant_belt_flags).second() = 0;
    nm::entrant_belt_flags() = 0;
    if (nm::match_type() & 0x100000) {
        return;
    }
    s32 title = nm::title_on_the_line();
    u32 off = (u32)(nm::entering_entrant() * 4);
    if ((u32)(title - 7) < 3u) {
        s32 flags = ((title + 0x11) & 0x1F) << 8;
        *P<s32>(nm::addr::entrant_belt_flags + off) = flags;
        if (title >= 8) {
            *P<s32>(nm::addr::entrant_belt_flags + 4u + off) = flags;
        }
    } else if ((u32)title < 0x17u) {
        *P<s32>(nm::addr::entrant_belt_flags + off) = 0x100;
        if (nm::match_type() & 2) {
            *P<s32>(nm::addr::entrant_belt_flags + 4u + off) = 0x100;
        }
    }
}

// func_80113314 (match_title_text)
// Returns the text for a match title label. Label kinds 0x200 and 0x400 are looked up by the
// title on the line; other labels index the general table.
s32 qcs_match_title_text(s32 label) {
    s32 kind = label & 0xF00;
    if ((kind == 0x200 || kind == 0x400) && native::belts_active_is_non_wwf()) {
        return native::belts_active_title_rdram(kind == 0x400);
    }
    u16 text_id;
    if (kind == 0x200) {
        text_id = *P<u16>(nm::addr::title_label_200_text_ids + (u32)(nm::title_on_the_line() * 2));
    } else if (kind == 0x400) {
        text_id = *P<u16>(nm::addr::title_label_400_text_ids + (u32)(nm::title_on_the_line() * 2));
    } else {
        text_id = *P<u16>(nm::addr::match_title_label_texts + (u32)(label * 2));
    }
    return nm_arg<s32>(native::story_card_text((s32)text_id));
}

// func_8011345C (write_short_name_from_digits)
// Reads a three-character wrestler id (each character minus '0', combined as hex nibbles) and
// copies that wrestler's short name to dest. Returns the position after the last character.
P<u8> qcs_write_short_name_from_digits(P<u8> dest, P<void> digits) {
    s32 id = (((s32)nm::view::ColourRgb8View(digits).r() - 0x30) << 8)
           + (((s32)nm::view::ColourRgb8View(digits).g() - 0x30) << 4)
           + ((s32)nm::view::ColourRgb8View(digits).b() - 0x30);
    s32 src = native::menu_superstar_short_name(id, 0);
    P<u8> out = dest;
    for (u32 p = (u32)src;; ++p) {
        u8 ch = *P<u8>(p);
        if (ch == 0u) {
            break;
        }
        *out = ch;
        out += 1;
    }
    return out;
}

// func_801159A8 (split_option_number)
// Splits an option number into a group and a 1-10 position within it. 0 stays 0 and 0x1F becomes
// position 0xB of group 0.
void qcs_split_option_number(P<s32> number, P<s32> group) {
    s32 val = *number;
    if (val == 0) {
        *group = 0;
        return;
    }
    if (val == 0x1F) {
        *group = 0;
        *number = 0xB;
        return;
    }
    s32 v = val - 1;
    *group = v / 10;
    *number = (v % 10) + 1;
}

// func_80115B34 (draw_picture_band)
// Loads one 16-row band of a menu picture and emits a 32x16 textured rectangle centred on (x, y).
void qcs_draw_picture_band(P<P<void>> display_list, s32 band, s32 x, s32 y) {
    u32 gfx = *P<u32>(display_list.a);
    if (native::brc_load_menu_picture_rows_dl(gfx, band * 0x10, 0x20, 0x67) != 0) {
        nm::view::GfxView(gfx)[0].w0() = (s32)(((((u32)((x + 0xF) * 4) & 0xFFFu) << 12) | ((u32)((y + 7) * 4) & 0xFFFu) | 0xE4000000u));
        nm::view::GfxView(gfx)[0].w1() = (s32)(((((u32)((x - 0x10) * 4) & 0xFFFu) << 12) | ((u32)((y - 8) * 4) & 0xFFFu)));
        nm::view::GfxView(gfx)[1].w0() = (s32)0xE1000000u;
        nm::view::GfxView(gfx)[1].w1() = 0;
        nm::view::GfxView(gfx)[2].w0() = (s32)0xF1000000u;
        nm::view::GfxView(gfx)[2].w1() = 0x04000400;
        gfx += 0x18u;
    }
    *display_list = P<void>(gfx);
}

// func_8011BDC4 (fill_red_quad_vertices)
// Fills four 16-byte vertices for an opaque red rectangle from left/top/right/bottom coordinates.
void qcs_fill_red_quad_vertices(P<void> vtx, s32 arg1, s32 arg2, s32 arg3, u16 arg4) {
    for (s32 i = 0; i < 4; ++i) {
        P<void> v = vtx + i * 0x10;
        nm::view::VertexView(v).x() = (s16)((i & 1) ? arg3 : arg1);
        nm::view::VertexView(v).y() = (s16)((i >= 2) ? (s16)arg4 : (s16)arg2);
        nm::view::VertexView(v).z() = 0;
        nm::view::VertexView(v).r() = 0xFFu;
        nm::view::VertexView(v).g() = 0u;
        nm::view::VertexView(v).b() = 0u;
        nm::view::VertexView(v).a_() = 0xFFu;
    }
}

// func_8011BE64 (fill_white_green_quad_vertices)
// Fills a half-transparent quad whose first and last corners are white and the other two green.
void qcs_fill_white_green_quad_vertices(P<void> vtx, s32 arg1, s32 arg2, s32 arg3, u16 arg4) {
    for (s32 i = 0; i < 4; ++i) {
        P<void> v = vtx + i * 0x10;
        u8 rb = (i == 0 || i == 3) ? 0xFFu : 0u;
        nm::view::VertexView(v).x() = (s16)((i & 1) ? arg3 : arg1);
        nm::view::VertexView(v).y() = (s16)((i >= 2) ? (s16)arg4 : (s16)arg2);
        nm::view::VertexView(v).z() = 0;
        nm::view::VertexView(v).r() = rb;
        nm::view::VertexView(v).g() = 0xFFu;
        nm::view::VertexView(v).b() = rb;
        nm::view::VertexView(v).a_() = 0x80u;
    }
}

// func_8011BEE4 (fill_white_quad_vertices)
// Fills an opaque white quad with left/right X values and an individual Y for each vertex.
void qcs_fill_white_quad_vertices(P<void> vtx, s32 arg1, s32 arg2, s32 arg3, s32 arg4, s32 arg5, s32 arg6) {
    const s16 ys[4] = {(s16)arg3, (s16)arg4, (s16)arg5, (s16)arg6};
    for (s32 i = 0; i < 4; ++i) {
        P<void> v = vtx + i * 0x10;
        nm::view::VertexView(v).x() = (s16)((i & 1) ? arg2 : arg1);
        nm::view::VertexView(v).y() = ys[i];
        nm::view::VertexView(v).z() = 0;
        nm::view::VertexView(v).r() = 0xFFu;
        nm::view::VertexView(v).g() = 0xFFu;
        nm::view::VertexView(v).b() = 0xFFu;
        nm::view::VertexView(v).a_() = 0xFFu;
    }
}

// func_8011C128 (fill_diagonal_grey_quad_vertices)
// Fills an opaque grey quad with one brightness on the first/last corners and another on the other two.
void qcs_fill_diagonal_grey_quad_vertices(P<void> vtx, s32 arg1, s32 arg2, s32 arg3, u16 arg4, u8 level_b, u8 level_a) {
    for (s32 i = 0; i < 4; ++i) {
        P<void> v = vtx + i * 0x10;
        u8 lvl = (i == 0 || i == 3) ? level_a : level_b;
        nm::view::VertexView(v).x() = (s16)((i & 1) ? arg3 : arg1);
        nm::view::VertexView(v).y() = (s16)((i >= 2) ? (s16)arg4 : (s16)arg2);
        nm::view::VertexView(v).z() = 0;
        nm::view::VertexView(v).r() = lvl;
        nm::view::VertexView(v).g() = lvl;
        nm::view::VertexView(v).b() = lvl;
        nm::view::VertexView(v).a_() = 0xFFu;
    }
}

// func_8011C244 (fill_diagonal_shaded_quad_vertices)
// Like the diagonal grey quad, but each diagonal also has its own alpha.
void qcs_fill_diagonal_shaded_quad_vertices(P<void> vtx, s32 arg1, s32 arg2, s32 arg3, u16 arg4, u8 arg5, u8 arg6, u8 arg7, u8 arg8) {
    for (s32 i = 0; i < 4; ++i) {
        P<void> v = vtx + i * 0x10;
        bool main_diag = (i == 0 || i == 3);
        u8 lvl = main_diag ? arg5 : arg7;
        u8 alp = main_diag ? arg6 : arg8;
        nm::view::VertexView(v).x() = (s16)((i & 1) ? arg3 : arg1);
        nm::view::VertexView(v).y() = (s16)((i >= 2) ? (s16)arg4 : (s16)arg2);
        nm::view::VertexView(v).z() = 0;
        nm::view::VertexView(v).r() = lvl;
        nm::view::VertexView(v).g() = lvl;
        nm::view::VertexView(v).b() = lvl;
        nm::view::VertexView(v).a_() = alp;
    }
}

// func_8011C49C (fill_coloured_quad_vertices)
// Fills a rectangle of four vertices in a single RGBA colour.
void qcs_fill_coloured_quad_vertices(P<void> vtx, s32 arg1, s32 arg2, s32 arg3, u16 arg4, u8 r, u8 g, u8 b, u8 a) {
    for (s32 i = 0; i < 4; ++i) {
        P<void> v = vtx + i * 0x10;
        nm::view::VertexView(v).x() = (s16)((i & 1) ? arg3 : arg1);
        nm::view::VertexView(v).y() = (s16)((i >= 2) ? (s16)arg4 : (s16)arg2);
        nm::view::VertexView(v).z() = 0;
        nm::view::VertexView(v).r() = r;
        nm::view::VertexView(v).g() = g;
        nm::view::VertexView(v).b() = b;
        nm::view::VertexView(v).a_() = a;
    }
}

// func_8011C524 (fill_top_tinted_quad_vertices)
// Fills a rectangle whose first two vertices use the given colour while the last two are
// white; all four share the given alpha.
void qcs_fill_top_tinted_quad_vertices(P<void> vtx, s32 arg1, s32 arg2, s32 arg3, u16 arg4, u8 r, u8 g, u8 b, u8 a) {
    for (s32 i = 0; i < 4; ++i) {
        P<void> v = vtx + i * 0x10;
        nm::view::VertexView(v).x() = (s16)((i & 1) ? arg3 : arg1);
        nm::view::VertexView(v).y() = (s16)((i >= 2) ? (s16)arg4 : (s16)arg2);
        nm::view::VertexView(v).z() = 0;
        nm::view::VertexView(v).r() = (i < 2) ? r : 0xFFu;
        nm::view::VertexView(v).g() = (i < 2) ? g : 0xFFu;
        nm::view::VertexView(v).b() = (i < 2) ? b : 0xFFu;
        nm::view::VertexView(v).a_() = a;
    }
}

// func_8011FA20 (draw_vs_card_title_row)
// Draws the title row of the versus card. Its alpha is full when the label's low nibble is set,
// otherwise it pulses with the row's wobble phase.
void qcs_draw_vs_card_title_row(P<P<void>> display_list, P<void> row) {
    s32 alpha = (nm::view::MenuRowView(row).label() & 0xFu)
        ? 0xFF
        : (0xFF - *P<s32>(nm::addr::f64_160_28 + (u32)(static_cast<u16>(nm::view::MenuRowView(row).wobble_phase()) & 0xFu) * 4u) * 0x18);
    u32 dl = *P<u32>(display_list.a);
    native::awa_load_shared_palette_dl(dl);
    *P<u32>(display_list.a) = dl;
    native::vs_screen_card(display_list, (s32)nm::view::MenuRowView(row).alpha(), alpha);
    u32 g = *P<u32>(display_list.a);
    nm::view::GfxView(g).w0() = (s32)0xE3000C00u;
    nm::view::GfxView(g).w1() = 0x80000;
    *P<u32>(display_list.a) = g + 8u;
}

// func_80121CE4 (select_backdrop_widgets)
// Shows the select-screen backdrop widget (creating it) or, when hiding, moves the backdrop and
// side widgets back to their off-screen positions.
void qcs_select_backdrop_widgets(s32 show) {
    if (show & 0xFF) {
        native::cfg_make_backdrop_widget(0, 0, 0x4A72, 0x4A71);
        native::gwm_menu_widget_command(0, 0, 0x10, 0xA, 0, 0);
        native::gwm_menu_widget_command(0, 0, 0, 0, 0x64, 0);
    } else {
        native::gwm_menu_widget_command(0, 0, 0x10, 0xA, 0, 0);
        native::gwm_menu_widget_command(0, 0, 0, 0, 0x64, 0);
        native::gwm_menu_widget_command(0, 8, 0, 0, -0x64, 1);
        native::gwm_menu_widget_command(0, 0x37, 0, 0x8000, -0xC8, 0);
        native::gwm_menu_widget_command(0, 0x38, 0, 0x8000, -0xC8, 0);
        native::gwm_menu_widget_command(0, 4, 0, 0, 0, 0);
        native::gwm_menu_widget_command(0, 5, 0, 0x8000, -0x64, 0);
        native::gwm_menu_widget_command(0, 6, 0, 0x8000, -0x64, 0);
        native::gwm_menu_widget_command(0, 7, 0, 0x8000, -0x64, 0);
    }
}

// func_801240AC (cursor_row_title_index)
// Returns which of the 8 title belt rows the menu cursor is on, or -1 if it is on none.
s32 qcs_cursor_row_title_index(void) {
    u32 off = (u32)(nm::menu_screen() * 0x138);
    s32 cursor = nm::view::MenuScreenView(nm::addr::menu_records + off).cursor();
    u32 rows = static_cast<u32>(nm::view::MenuScreenView(nm::addr::menu_records + off).rows());
    u16 label = nm::view::MenuRowView(rows)[cursor].label();
    if (label >= native::kImportedBeltLabelBase && label < native::kImportedBeltLabelBase + 32u) {
        const s32 imp_idx = native::kImportedBeltBase + static_cast<s32>(label - native::kImportedBeltLabelBase);
        if (native::belts_is_imported_index(imp_idx)) return imp_idx;
    }
    for (s32 i = 0; i < 8; ++i) {
        if (*P<u16>(nm::addr::title_belt_row_labels + (u32)(i * 2)) == label) {
            return i;
        }
    }
    return -1;
}

// func_80129E30 (walk_pair_with_move)
// Moves an attacker and the wrestler he carries one walk step together, toward the attacker's
// corner point (move flag 0x1000) or along that side's angle. Move flag 0x10000 selects step kind 8 instead of 2.
void qcs_walk_pair_with_move(P<void> attacker, s32 man) {
    P<void> mv = nm::view::WrestlerView(attacker).move_record();
    s32 walk_flags = (nm::view::MoveRecordView(mv).flags() & 0x10000) ? 8 : 2;
    f32 step_len = native::caa_walk_step_length(P<void>((s32)attacker.a), walk_flags);
    mv = nm::view::WrestlerView(attacker).move_record();
    s32 corner = nm::view::WrestlerView(attacker).corner();
    s32 ang = (nm::view::MoveRecordView(mv).flags() & 0x1000)
        ? native::math_angle_to((s32)(attacker + 0x120).a, (s32)(nm::addr::corner_points + (u32)(corner * 0xC)))
        : *P<s32>(nm::addr::side_angles + (u32)(corner * 4));
    nm::Vec3f vec = native::math_vector_from_angle_native(ang, step_len);
    native::qcs_move_wrestler_by_vec((s32)attacker.a, vec);
    native::qcs_move_wrestler_by_vec(man, vec);
}

} // namespace native
