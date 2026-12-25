// batch101_a.cpp -- Clean native C++ overrides for 21 overlay functions
// across ovl_a, ovl_b, ovl_c, and ovl_d (prefix: ovl_).
// Covers the front-end/menus/editor overlay entry points, unlock-list lookups, moveset slot
// list builders, entrance and scene cast setup, the edit-wrestler main page handler, effect
// texture/record helpers, and the parameter-group row drawer.

#include <cstdint>
#include <cstring>
#include "lift_call.h"
#include "lifted_overrides.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "nm_globals.h"
#include "native_direct_call.h"

namespace fullent {
void cast_extra_group_members(s32 flags);
}

namespace native {

namespace {

constexpr u32 kUnlockListFileIdsAddr = nm::addr::unlock_list_file_ids;
constexpr u32 kTextNameAddr          = nm::addr::label_text_name;
constexpr u32 kTextShortNameAddr     = nm::addr::label_text_short_name;
constexpr u32 kTextAliasAddr         = nm::addr::label_text_alias;

constexpr s32 kRowStylePointStride = 0x8;

// Upper 16 bits of an address as the original lui/addiu pair would load them (rounded for the
// sign-extended low half).
constexpr u32 ovl_hi_addr(u32 address) {
    return (address + 0x8000u) & 0xFFFF0000u;
}

// Writes a value into an integer return register the way the original code did: the 32-bit
// result is sign-extended to 64 bits. Floats are rejected at compile time.
struct OvlAbiOut {
    gpr& r;
    template <class T>
    const OvlAbiOut& operator=(T value) const {
        auto v = lift_plain(value);
        static_assert(!std::is_floating_point_v<decltype(v)>, "float written to integer register");
        u32 word;
        if constexpr (std::is_class_v<decltype(v)>) {
            word = v.a;
        } else {
            word = (u32)v;
        }
        r = (gpr)(int64_t)(s32)word;
        return *this;
    }
};

// Reads a big-endian 32-bit word from an address that may not be 4-byte aligned.
inline u32 ovl_unaligned_load32(u32 base, s32 offset) {
    u32 a = base + (u32)offset;
    u32 shift = (a & 3u) * 8u;
    u32 first = nm::ref<u32>(a & ~3u);
    u32 last = nm::ref<u32>((a + 3u) & ~3u);
    return shift == 0u ? first : (first << shift) | (last >> (32u - shift));
}

// Writes a 32-bit word byte by byte (big-endian) so the address need not be aligned.
inline void ovl_unaligned_store32(u32 base, s32 offset, u32 value) {
    u32 a = base + (u32)offset;
    nm::ref<u8>(a) = (u8)(value >> 24);
    nm::ref<u8>(a + 1u) = (u8)(value >> 16);
    nm::ref<u8>(a + 2u) = (u8)(value >> 8);
    nm::ref<u8>(a + 3u) = (u8)value;
}

} // namespace

// 1. func_800D9960_ovl_a -> game::front_end_overlay_entry
// Front-end overlay entry point: runs the front end.
void ovl_front_end_overlay_entry(void) {
    native::wrs_run_front_end();
}

// 2. func_800D9AB0_ovl_a -> game::item_unlock_state
// Looks up an item in its category's unlock list file. Returns 0 for an invalid category or
// when listed but still locked, 1 when a matching entry's flag bit is set, and 2 when the item
// is negative or not listed at all (always available). Category 4 item 0x10 is redirected to
// category 5 using `second` as the item.
s32 ovl_item_unlock_state(s32 category, s32 item, s32 second) {
    if ((u32)(category & 0xFFFF) >= 9U) {
        return 0;
    }

    s32 item_s16 = (s32)(s16)item;
    if (item_s16 < 0) {
        return 2;
    }

    s32 target_item = item;
    s32 cat_shifted = category << 0x10;
    if (((s32)(s16)category == 4) && (item_s16 == 0x10)) {
        target_item = second;
        cat_shifted = 5 << 0x10;
    }

    s32 file_id = nm::ref<s16>(kUnlockListFileIdsAddr + static_cast<u32>(cat_shifted >> 0xF));
    native::menu_load_item_list_file(file_id);

    P<u8> entry(nm::addr::unlock_list_file_buffer);
    s32 found_locked = 0;

    // Scan 6-byte entries (item, second, flag bit) until the terminator entry.
    for (;;) {
        u8 b0 = entry[0];
        u8 b1 = entry[1];
        u8 b4 = entry[4];
        u8 b2 = entry[2];
        u8 b3 = entry[3];
        u8 b5 = entry[5];
        entry += 6;

        s32 entry_item = ((s32)b0 << 8) | (s32)b1;
        s32 entry_second = ((s32)b2 << 8) | (s32)b3;
        s32 entry_flag = ((s32)b4 << 8) | (s32)b5;

        s32 entry_item_s16 = (s32)(s16)entry_item;
        s32 entry_second_s16 = (s32)(s16)entry_second;

        if (entry_item_s16 == (s32)(s16)target_item) {
            if ((entry_second_s16 == (s32)(s16)second) || (entry_second_s16 == -1)) {
                s32 flag_set = native::core_flag_bit_set(static_cast<u32>((s32)(s16)entry_flag));
                found_locked = 1;
                if ((flag_set & 0xFF) != 0) {
                    return 1;
                }
            }
        }

        if ((entry_item_s16 < 0) && (entry_second_s16 < 0) && ((entry_flag & 0x8000) != 0)) {
            return (found_locked ^ 1) * 2;
        }
    }
}

// 3. func_800E4514_ovl_a -> game::empty_800E4514
// Empty stub kept for address traceability.
void ovl_empty_800E4514(void) {
}

// 4. func_800E76D0_ovl_a -> game::build_slot_lists
// Rebuilds the slot-list table for a moveset kind: clears it, then for every slot allowed for
// that kind copies the slot's four list numbers. Kinds 0-2 walk the zero-terminated slot list
// for that kind; kind 3 walks every slot from 1 up to 0xAF. Out-of-range kinds are treated as 0.
void ovl_build_slot_lists(u32 arg0, s32 option) {

    P<u8> list_ptr(0u);
    s32 kind = (arg0 < 4U) ? (s32)arg0 : 0;

    native::mem_zero_bytes((s32)nm::slot_lists(), 0x2C0);

    u32 slot;
    if (kind >= 3) {
        slot = 1u;
    } else {
        list_ptr = *P<P<u8>>(nm::addr::moveset_kind_slot_lists + (u32)(kind * 4));
        slot = *list_ptr;
    }

    do {
        s32 allowed = native::wh_slot_allowed_for_kind((s32)slot, kind, option);
        if (allowed != 0) {
            for (s32 i = 0; i < 4; ++i) {
                s32 dst_off = (s32)(slot * 4u) + i;
                u8 list_num = *P<u8>(nm::addr::moveset_slot_list_numbers + (u32)((s32)(slot * 5u) + i));
                *P<u8>(P<void>(nm::slot_lists()) + dst_off) = list_num;
            }
        }
        if (kind < 3) {
            list_ptr += 1;
            slot = *list_ptr;
        } else {
            slot += 1u;
        }
    } while ((slot != 0u) && ((s32)slot < 0xB0));
}

// 5. func_800E7B54_ovl_a -> game::fill_slot_move_animations
// For each slot in a zero-terminated list, resolves the slot's chosen move and stores that
// move's animation id at the slot's position in the `animations` array.
void ovl_fill_slot_move_animations(P<u8> slots, s32 animations) {
    P<u8> slot_at = slots;
    do {
        u32 slot = *slot_at;
        s32 choice = (s32)(*P<u16>(P<void>(nm::slot_move_list()) + (s32)(slot * 2u)) & 0xFFFu);
        s32 move_id = static_cast<s32>(native::wh_slot_choice_move((s32)slot, choice));
        u32 slot_after = *slot_at;
        slot_at += 1;
        u16 pos = *P<u16>(nm::addr::slot_move_positions + (u32)(slot_after * 2u));
        u16 anim = *P<u16>(nm::addr::move_animation_table + (u32)(move_id * 2));
        *P<u16>(P<void>(animations) + (s32)((u32)pos * 2u)) = anim;
    } while (*slot_at != 0);
}

// 6. func_8010677C_ovl_c -> game::menus_overlay_stop
// Menus overlay shutdown: frees the menu buffers.
void ovl_menus_overlay_stop(void) {
    native::menu_free_buffers();
}

// 7. func_80106798_ovl_c -> game::menus_overlay_frame
// Menus overlay per-frame entry; returns the menu frame result.
s32 ovl_menus_overlay_frame(void) {
    return native::gce_run_menu_frame();
}

// 8. func_80106798_ovl_d -> game::editor_overlay_frame
// Editor overlay per-frame entry; forwards to the editor overlay main routine.
s32 ovl_editor_overlay_frame(void) {
    return native::sh_ovl_d_call_main();
}

// 9. func_80108494_ovl_d -> game::set_editor_actor_draw_flags
// Copies the stored draw flags for an editor actor into its scene actor record.
void ovl_set_editor_actor_draw_flags(s32 actor) {
    s32 draw_flags = nm::view::EditorStateView(nm::addr::editor_scratch_buf).actor_draw_flags_at(actor);
    nm::view::SceneActorView(P<void>(nm::editor_actors()) + (actor * 0x318)).draw_flags() = draw_flags;
}

// 10. func_80108E28_ovl_b -> game::set_entrance_cast
// Sets up the wrestlers shown in an entrance. Chooses the partner's entrant index from the
// tag-match bit or flags bit 0, casts one or two entries (merging each entrant's belt flags),
// aims the entrance camera, sets the scene's wrestler count, and applies the actor light.
void ovl_set_entrance_cast(s32 flags) {

    s32 match_type_bit1 = nm::match_type() & 2;
    s32 partner_entrant;
    if (match_type_bit1 != 0) {
        partner_entrant = nm::entering_entrant() + 1;
    } else {
        s32 flags_bit0 = flags & 1;
        if (flags_bit0 != 0) {
            partner_entrant = nm::entering_entrant() + 1;
        } else {
            partner_entrant = nm::entering_entrant() + 2;
        }
    }

    // Positive partner count: cast both entrants, then size the scene from the actor phases.
    if (nm::entrance_partner_count() > 0) {
        s32 entrant = nm::entering_entrant();
        s32 entrant_off = entrant * 4;
        s32 belt_flags_0 = *P<s32>(nm::addr::entrant_belt_flags + (u32)entrant_off);
        s32 slot0_flags = flags | belt_flags_0;
        native::wh_cast_entry_from_slot(0, entrant, slot0_flags);

        s32 partner_off = partner_entrant * 4;
        s32 belt_flags_1 = *P<s32>(nm::addr::entrant_belt_flags + (u32)partner_off);
        s32 slot1_flags = flags | belt_flags_1;
        native::wh_cast_entry_from_slot(1, partner_entrant, slot1_flags);

        s32 walk_dir_bit8 = nm::entrance_walk_direction() & 0x100;
        if (walk_dir_bit8 == 0) {
            native::maf_aim_entrance_camera_focus(0x10);
            s32 phase1 = nm::entrance_actor_phase_1();
            s32 phase0 = nm::entrance_actor_phases();
            nm::scene_men_count() = (phase1 < phase0) ? phase0 : phase1;
        } else {
            native::maf_aim_entrance_camera_focus(0);
            nm::scene_men_count() = nm::entrance_actor_phases();
        }
    // Otherwise cast the lead entrant (flags bits 0-1 cleared) and the partner only if one exists.
    } else {
        s32 entrant = nm::entering_entrant();
        s32 belt_flags = *P<s32>(nm::addr::entrant_belt_flags + (u32)(entrant * 4));
        s32 slot0_flags = (flags & ~3) | belt_flags;
        native::wh_cast_entry_from_slot(0, entrant, slot0_flags);

        s32 partner_count = nm::entrance_partner_count();
        if (partner_count != 0) {
            native::wh_cast_entry_from_slot(1, partner_entrant, flags);
        }
        native::maf_aim_entrance_camera_focus(0);
        nm::scene_men_count() = nm::entrance_actor_phases();
    }

    // Cast any 3rd/4th entering teammates for 3- and 4-person entrances (Handicap 1v3, 3v3/4v4 Tag & Survivor Series).
    fullent::cast_extra_group_members(flags);

    native::cam_set_actor_light(-1, 0, 0x3E8, 0, 0xFF, 0x80);
}

// 11. func_80109238_ovl_c -> game::reset_pick_extra
// Resets a pick's extra settings: spirit rate 0xFF (default), the five stats to 0x32, both flag bytes to 0.
void ovl_reset_pick_extra(P<void> record) {
    nm::view::SlotExtrasView(record).spirit_rate() = (s8)0xFF;    nm::view::SlotExtrasView(record).stat_1() = 0x32;    nm::view::SlotExtrasView(record).stat_4() = 0x32;    nm::view::SlotExtrasView(record).stat_2() = 0x32;    nm::view::SlotExtrasView(record).stat_3() = 0x32;    nm::view::SlotExtrasView(record).stat_5() = 0x32;    nm::view::SlotExtrasView(record).flags_6() = 0;    nm::view::SlotExtrasView(record).flags_7() = 0;}

// 12. func_8010AD64_ovl_c -> game::entrant_name_text
// Returns the display text for an entrant: in tag matches the two partners' short names
// joined, otherwise the single pick's name.
s32 ovl_entrant_name_text(s32 entrant) {
    if ((nm::match_type() & 2) != 0) {
        s32 entrant_times_2 = entrant * 2;
        s32 first_short = native::mn_pick_short_name(entrant_times_2);
        s32 second_short = native::mn_pick_short_name(entrant_times_2 | 1);
        return native::menu_name_and_partner_text(first_short, second_short);
    }
    return native::mn_pick_name(entrant);
}

// 13. func_8010AE24_ovl_d -> game::edit_main_page_run
// Per-frame handler for the edit-wrestler main page (name, short name, alias, and the other
// profile rows). Handles the video/music preview, the confirm question, cursor movement with
// its highlight glide, opening the selected row's sub-page, and backing out.
void ovl_edit_main_page_run(P<void> editor) {
    // Small helpers for reading/switching the editor's current page and entering sub-pages
    // while remembering which page number to return to.
    auto editor_page = [&]() -> P<s32> {
        return P<s32>(static_cast<u32>(nm::view::EditorStateView(editor).page()));
    };

    auto set_editor_page = [&](P<s32> next_page) {
        nm::view::EditorStateView(editor).page() = static_cast<s32>(next_page.a);
    };

    auto enter_name_entry = [&](u32 title_addr, P<void> buf_ptr, s32 mode_arg, s32 max_len) {
        native::menu_start_name_entry((s32)title_addr, (s32)buf_ptr, mode_arg, max_len, -1);
        P<s32> next_page = editor + 0x5C;
        set_editor_page(next_page);
        if (next_page != P<s32>(0)) {
            s32 page_num = nm::view::EditorStateView(editor).page_number();
            nm::view::EditorStateView(editor).saved_page_number() = page_num;
        }
    };

    auto enter_page_124 = [&](s32 kind_val) {
        native::qcs_fade_out_editor_side_widgets();
        nm::page_kind() = kind_val;
        P<s32> next_page = editor + 0x124;
        set_editor_page(next_page);
        if (next_page != P<s32>(0)) {
            s32 page_num = nm::view::EditorStateView(editor).page_number();
            nm::view::EditorStateView(editor).page_return_128() = page_num;
        }
    };

    auto enter_page_138 = [&](s32 kind_val) {
        native::qcs_fade_out_editor_side_widgets();
        nm::page_kind() = kind_val;
        P<s32> next_page = editor + 0x138;
        set_editor_page(next_page);
        if (next_page != P<s32>(0)) {
            s32 page_num = nm::view::EditorStateView(editor).page_number();
            nm::view::EditorStateView(editor).page_return_13c() = page_num;
        }
    };

    s32 preview_on = nm::edit_main_video_preview_on();
    s32 streak_dir = 0;

    // Preview mode: keep the chosen music and video running until A or B is pressed.
    if (preview_on != 0) {
        s32 music_choice = nm::view::EditorStateView(editor).profile_music_flag();
        s32 video = nm::view::EditorStateView(editor).profile_video_flag();
        s32 new_music = music_choice + 0x16;
        nm::view::EditorStateView(editor).music() = (s16)new_music;
        native::hooks_menu_video(video);
        s32 pressed = nm::view::EditorStateView(editor).pressed();
        s32 ab_pressed = pressed & 0xC000;
        if (ab_pressed != 0) {
            nm::view::EditorStateView(editor).music() = 0x14;
            native::hooks_menu_video(-1);
            nm::edit_main_video_preview_on() = 0U;
        }
        return;
    }

    // A pending question (reset/exit prompt) takes over the page while it is open.
    s32 mode = nm::reset_choice();
    s32 q_result = native::gla_run_editor_question(mode, (s32)editor);
    s32 q_low_byte = q_result & 0xFF;
    if (q_low_byte != 0) {
        return;
    }

    // START opens the exit question (except in edit kind 7); C-up opens question 5 for roster wrestlers.
    s32 pressed_start = nm::view::EditorStateView(editor).pressed();
    nm::reset_choice() = 0U;
    if ((pressed_start & 0x1000) != 0) {
        if (nm::view::EditorStateView(editor).edit_kind() != 7) {
            native::menu_play_sound_panned(0x402, 0x80);
            nm::reset_choice() = 1U;
            return;
        }
    }

    if ((s32)nm::editor_roster_superstar() != 0) {
        s32 pressed_c = nm::view::EditorStateView(editor).pressed();
        s32 bit3 = pressed_c & 8;
        if (bit3 != 0) {
            native::menu_play_sound_panned(0x402, 0x80);
            nm::reset_choice() = 5U;
            return;
        }
    }

    // D-pad down/up move the cursor with wrap-around.
    P<s32> page = editor_page();
    s32 repeating = nm::view::EditorStateView(editor).repeating();
    s32 orig_cursor = nm::view::EditorPageView(page).cursor();
    if ((repeating & 0x400) != 0) {
        s32 next_cursor = orig_cursor + 1;
        s32 item_count = nm::parameter_points_left();
        nm::view::EditorPageView(page).cursor() = next_cursor;
        streak_dir = 2;
        if (next_cursor >= item_count) {
            P<s32> page2 = editor_page();
            nm::view::EditorPageView(page2).cursor() = 0;
        }
    }

    s32 repeating2 = nm::view::EditorStateView(editor).repeating();
    if ((repeating2 & 0x800) != 0) {
        P<s32> page3 = editor_page();
        s32 prev_cursor = nm::view::EditorPageView(page3).cursor() - 1;
        nm::view::EditorPageView(page3).cursor() = prev_cursor;
        if (prev_cursor < 0) {
            s32 item_count = nm::parameter_points_left();
            P<s32> page4 = editor_page();
            nm::view::EditorPageView(page4).cursor() = item_count - 1;
        }
        streak_dir = 0;
    }

    // Cursor moved: play the tick, glide the highlight, spawn the four streaks and retarget the
    // hint widgets (rows 6 and 7 use the media hint layout).
    P<s32> page5 = editor_page();
    s32 cur_after = nm::view::EditorPageView(page5).cursor();
    if (cur_after != orig_cursor) {
        native::menu_play_sound_panned(0x401, 0x80);
        const s32 glide_frames = 2;
        const f32 glide_x = 155.0f;
        P<s32> page6 = editor_page();
        s32 cursor_now = nm::view::EditorPageView(page6).cursor();
        const f32 glide_y = ((f32)cursor_now * 12.0f) + 106.0f;
        (void)native::gwm_widget_glide_to(0, 0xA, glide_frames, glide_x, glide_y, 0);

        f32 sx1 = glide_x;
        f32 sy1 = glide_y;
        native::gcf_spawn_page_streak(LIFT_TRUNC_W_S(sx1), LIFT_TRUNC_W_S(sy1) - 6, 0, streak_dir);

        f32 sx2 = glide_x;
        f32 sy2 = glide_y;
        native::gcf_spawn_page_streak(LIFT_TRUNC_W_S(sx2), LIFT_TRUNC_W_S(sy2) + 5, 0, streak_dir);

        f32 sx3 = glide_x;
        f32 sy3 = glide_y;
        native::gcf_spawn_page_streak(LIFT_TRUNC_W_S(sx3) - 0x24, LIFT_TRUNC_W_S(sy3), 1, streak_dir);

        f32 sx4 = glide_x;
        native::gcf_spawn_page_streak(LIFT_TRUNC_W_S(sx4) + 0x23, LIFT_TRUNC_W_S(glide_y), 1, streak_dir);

        P<s32> page7 = editor_page();
        s32 cursor_hint = nm::view::EditorPageView(page7).cursor();
        s32 widget34_arg;
        if ((u32)(cursor_hint - 6) < 2U) {
            s32 is_roster = nm::editor_roster_superstar();
            s32 x34;
            if (is_roster != 0) {
                (void)native::gwm_menu_widget_command(0, 0x31, 2, 0x6E, 0xDA, 0);
                x34 = 0x8A;
            } else {
                (void)native::gwm_menu_widget_command(0, 0x31, 2, 0xB4, 0xDA, 0);
                x34 = 0xD0;
            }
            (void)native::gwm_menu_widget_command(0, 0x34, 2, x34, 0xDA, 0);
            (void)native::gwm_menu_widget_command(0, 0x31, 0, 0x8005, 0, 0);
            widget34_arg = 0x8005;
        } else {
            (void)native::gwm_menu_widget_command(0, 0x31, 2, 0xB4, 0xDA, 0);
            (void)native::gwm_menu_widget_command(0, 0x31, 0, 0x80, 0, 0);
            widget34_arg = 0x80;
        }
        native::gwm_menu_widget_command(0, 0x34, 0, widget34_arg, 0, 0);
    }

    // C-left on rows 6/7 starts the video preview.
    s32 pressed_btn = nm::view::EditorStateView(editor).pressed();
    if ((pressed_btn & 2) != 0) {
        P<s32> page8 = editor_page();
        if (nm::view::EditorPageView(page8).cursor() == 6) {
            nm::edit_main_video_preview_on() = 1U;
        }
        P<s32> page9 = editor_page();
        if (nm::view::EditorPageView(page9).cursor() == 7) {
            nm::edit_main_video_preview_on() = 1U;
        }
        return;
    }

    // R and L flip to the neighbouring editor pages.
    s32 repeating3 = nm::view::EditorStateView(editor).repeating();
    s32 rep_bit4 = repeating3 & 0x10;
    s32 rep_bit5 = repeating3 & 0x20;
    if (rep_bit4 != 0) {
        native::menu_play_sound_panned(0x407, 0x80);
        (void)native::gwm_menu_widget_command(0, 0x31, 0x12, 5, 0, 0);
        (void)native::gwm_menu_widget_command(0, 0x34, 0x12, 5, 0, 0);
        P<s32> next_page = editor + 0x84;
        set_editor_page(next_page);
        return;
    }

    s32 pressed_bit15 = pressed_btn & 0x8000;
    if (rep_bit5 != 0) {
        native::menu_play_sound_panned(0x407, 0x80);
        (void)native::gwm_menu_widget_command(0, 0x31, 0x12, 5, 0, 0);
        (void)native::gwm_menu_widget_command(0, 0x34, 0x12, 5, 0, 0);
        P<s32> next_page = editor + 0xD4;
        set_editor_page(next_page);
        return;
    }

    // A opens the selected row unless the editor is view-only.
    bool open_selected = false;
    if (pressed_bit15 != 0) {
        u32 view_only = nm::editor_view_only();
        open_selected = (view_only == 0u);
    }

    if (open_selected) {
        native::menu_play_sound_panned(0x402, 0x80);
        P<s32> page10 = editor_page();
        s32 cur_sel = nm::view::EditorPageView(page10).cursor();
        s32 is_media_item = ((u32)(cur_sel - 6) < 2U) ? 1 : 0;
        if (is_media_item == 0) {
            (void)native::gwm_menu_widget_command(0, 0x31, 0x12, 5, 0, 0);
            native::gwm_menu_widget_command(0, 0x34, 0x12, 5, 0, 0);
        }

        P<s32> page11 = editor_page();
        s32 cur_case = nm::view::EditorPageView(page11).cursor();
        // Rows 0-2 open name entry (name, short name, alias); 3-7 open their sub-pages.
        if ((u32)cur_case < 8U) {
            switch (cur_case) {
            case 0:
                native::qcs_fade_out_editor_side_widgets();
                enter_name_entry(kTextNameAddr, editor + 0x268, 1, 0x14);
                break;
            case 1:
                native::qcs_fade_out_editor_side_widgets();
                enter_name_entry(kTextShortNameAddr, editor + 0x27D, 1, 0xA);
                break;
            case 2:
                native::qcs_fade_out_editor_side_widgets();
                (void)native::gwm_menu_widget_command(0, 0x36, 0xF, 5, 0, 0);
                (void)native::gwm_menu_widget_command(0, 0x35, 0xF, 5, 0, 0);
                enter_name_entry(kTextAliasAddr, editor + 0x288, 0, 0x10);
                break;
            case 3: {
                native::qcs_fade_out_editor_side_widgets();
                P<s32> next_page = editor + 0x1D8;
                set_editor_page(next_page);
                if (next_page != P<s32>(0)) {
                    s32 page_num = nm::view::EditorStateView(editor).page_number();
                    nm::view::EditorStateView(editor).page_return_1dc() = page_num;
                }
                break;
            }
            case 4:
                enter_page_124(0);
                break;
            case 5:
                enter_page_124(1);
                break;
            case 6:
                enter_page_138(2);
                break;
            case 7:
                enter_page_138(3);
                break;
            }
        }
        return;
    }

    // B backs out: edit kind 7 fades the widgets and returns to the previous page, otherwise the
    // exit question (3) is raised.
    s32 pressed_b = nm::view::EditorStateView(editor).pressed();
    s32 pressed_bit14 = pressed_b & 0x4000;
    if (pressed_bit14 != 0) {
        native::menu_play_sound_panned(0x403, 0x80);
        s32 edit_kind = nm::view::EditorStateView(editor).edit_kind();
        if (edit_kind == 7) {
            for (s32 i = 0; i < 6; ++i) {
                (void)native::gwm_menu_widget_command(0, i + 0x17, 0xF, 5, 0, 0);
                (void)native::gwm_menu_widget_command(0, i + 0x1D, 0xF, 5, 0, 0);
            }
            (void)native::gwm_menu_widget_command(0, 0x23, 0xF, 5, 0, 3);
            static constexpr s32 kFadeOutFWidgets[] = {0x2D, 0x2E, 0x36, 0x35};
            for (s32 w : kFadeOutFWidgets) {
                native::gwm_menu_widget_command(0, w, 0xF, 5, 0, 0);
            }
            static constexpr s32 kFadeOut12Widgets[] = {0x31, 0x34, 0x2B, 0x33, 0x2F, 0x4C};
            for (s32 w : kFadeOut12Widgets) {
                native::gwm_menu_widget_command(0, w, 0x12, 5, 0, 0);
            }
            P<s32> page12 = editor_page();
            nm::view::EditorStateView(editor).actor_draw_flags() = 0x80;
            s32 back_page = nm::view::EditorPageView(page12).back_page();
            set_editor_page(P<s32>(back_page));
            native::gwm_menu_widget_command(0, 0x4A, 0x12, 5, 0, 0);
        } else {
            nm::reset_choice() = 3U;
        }
    }
}

// 14. func_8010B428_ovl_c -> game::set_scene_cast_from_pick
// Casts a scene actor from a selection pick, using the pick's wrestler id and costume (OR-ed with flags).
void ovl_set_scene_cast_from_pick(s32 actor, s32 pick, s32 flags, s32 mode) {
    s32 pick_offset = pick * 0xC;
    s32 superstar = (s32)*P<s16>(nm::addr::select_picks + (u32)pick_offset);
    s32 costume = (s32)*P<u8>(nm::addr::select_pick_costume + (u32)pick_offset);
    native::ovl_set_scene_cast_superstar(actor, superstar, costume | flags, mode);
}

// 15. func_8010FE8C_ovl_d -> game::parameters_page_leave
// Leaving the parameters page: resets one widget and fades out two others; returns the last command's result.
s32 ovl_parameters_page_leave(void) {

    (void)native::gwm_menu_widget_command(1, 0x19, 0, 0x80, 0, 0);
    (void)native::gwm_menu_widget_command(1, 0x14, 0xF, 5, 0, 3);
    return nm_arg<s32>(native::gwm_menu_widget_command(1, 0x1C, 0x12, 5, 0, 1));
}

// 16. func_80118064_ovl_c -> game::unwritten_flag_80149FA8
// Returns the front-end skip-step flag.
s32 ovl_unwritten_flag_80149FA8(void) {
    return nm::front_end_skip_step_flag();
}

// 17. func_8011BF68_ovl_b -> game::effect_frame_texture
// Resolves an effect animation file number to its texture. Finds the run containing `file` in
// the run table; packed runs (bit 0x8000) load the file pair directly, otherwise the run's base
// file is a table indexed by the offset within the run. Returns 0 if nothing matches.
s32 ovl_effect_frame_texture(s32 file) {
    u32 run_start = 0;
    s32 base_file = 0;
    s32 idx = 0;
    P<u16> entry_at(nm::addr::effect_texture_file_runs);

    for (;;) {
        u32 entry = *entry_at;
        if (file < (s32)entry) {
            s32 byte_off = idx * 2;
            P<void> run_addr(nm::addr::effect_texture_file_runs + (u32)byte_off);
            base_file = *P<u16>(run_addr - 6);
            run_start = *P<u16>(run_addr - 4);
            break;
        }
        idx += 2;
        entry_at += 4;
        if (idx >= 0xA) {
            break;
        }
    }

    if (base_file == 0) {
        return 0;
    }

    if ((base_file & 0x8000) != 0) {
        s32 tex_file = ((base_file & 0x7FFF) + file) - (s32)run_start;
        (void)native::misc_effect_texture_file(tex_file + 1);
        return native::misc_effect_texture_file(tex_file);
    }

    s32 table = native::misc_effect_texture_file(base_file);
    if (table != 0) {
        return static_cast<s32>(native::mn_table_entry(table, file - (s32)run_start).a);
    }
    return 0;
}

// 18. func_8011D05C_ovl_b -> game::add_effect_records_from_set
// Appends effect records for one definition set entry until the burst list ends or 32 records
// exist. Each record gets its sprite, timer, random colour index, a bone draw object and a
// position matrix built from the burst entry (arg3 offsets Y and zeroes the middle value).
// Returns the number of records added.
s32 ovl_add_effect_records_from_set(P<void> arg0, P<P<u8>> arg1, s32 arg2, s32 arg3) {
    P<P<u8>> record_at = arg1;
    s32 result = 0;
    s32 def_table = nm::view::PairWordView(arg0).second();
    P<u16> burst_entry = *P<P<u16>>(arg0 + 0);
    s32 end_flag = *P<s16>(P<void>(burst_entry) + 6);
    P<u8> def_entry = *P<P<u8>>(P<void>(def_table) + (arg2 * 4));

    if (end_flag == 0) {
        P<void> next_bone = P<void>(arg1) + 0xFC;
        P<s16> burst_end_at = P<s16>(P<void>(burst_entry) + 6);
        P<void> def_meta = P<void>(def_entry) + 1;

        for (;;) {
            P<void> rec(record_at);
            nm::view::EffectRecordView(rec).definition() = def_entry;
            nm::view::EffectRecordView(rec).sprite() =
                P<void>((u32)((s32)(*def_entry) * 0x10) + nm::addr::effect_sprite_records);

            // Definitions flagged 0x20 start with timer -1; all others start at 0.
            if ((nm::view::BytePairView(def_meta).b1() & 0x20u) != 0u) {
                nm::view::EffectRecordView(rec).timer() = -1;
            } else {
                nm::view::EffectRecordView(rec).timer() = 0;
            }

            s32 rnd = native::math_next_random();
            s32 adjusted = (rnd < 0) ? (rnd + 7) : rnd;
            nm::view::EffectRecordView(rec).colour_index() = (s8)(rnd - ((adjusted >> 3) * 8));
            nm::view::EffectRecordView(rec).bone_byte_1a() = 0;

            P<void> bone = rec + 8;
            // Visible sprite: attach vertices and display list, set depth bias, and place it.
            if (*def_entry != 0) {
                P<void> sprite = nm::view::EffectRecordView(rec).sprite();
                nm::view::EffectRecordView(rec).bone_vertices() = nm::view::OSPfsStateView(sprite).game_code();
                u16 vtx_count = nm::view::OSPfsStateView(sprite).company_code();
                nm::view::EffectRecordView(rec).bone_display_list() =
                    (s32)nm::addr::front_end_sprite_display_list;
                nm::view::EffectRecordView(rec).bone_vertex_count() = (s8)vtx_count;

                P<void> draw_obj = nm::view::EffectRecordView(rec).bone_draw_object();
                if ((nm::view::BytePairView(def_meta).b1() & 0x20u) != 0u) {
                    nm::view::DrawObjectView(draw_obj).depth_bias() = 0.0f;                } else {
                    nm::view::DrawObjectView(draw_obj).depth_bias() = -32768.0f;                }

                if (nm::view::BytePairView(def_meta).b1() == 7u) {
                    u8 group = nm::view::BytePairView(def_meta).b0();
                    if (nm::effect_highest_flag7_group() < (s32)group) {
                        nm::effect_highest_flag7_group() = (s16)group;
                    }
                }

                nm::view::EffectRecordView(rec).burst_x() = *burst_entry;
                if (arg3 != 0) {
                    nm::view::EffectRecordView(rec).burst_e6() = 0U;
                } else {
                    nm::view::EffectRecordView(rec).burst_e6() = *P<u16>(P<void>(burst_end_at) - 4);
                }
                nm::view::EffectRecordView(rec).burst_y() =
                    (s16)(*P<u16>(P<void>(burst_end_at) - 2) + (u32)arg3);

                f32 fx = (f32)nm::view::EffectRecordView(rec).burst_x();
                f32 fe6 = (f32)nm::view::EffectRecordView(rec).burst_e6();
                f32 fy = (f32)nm::view::EffectRecordView(rec).burst_y();
                native::math_gu_position_f((s32)(bone + 0x1C), 0.0f, 0.0f, 0.0f, 1.0f, fx, fe6, fy);

                nm::view::EffectRecordView(rec).bone_hidden_u() =
                    static_cast<u8>(nm::view::EffectRecordView(rec).bone_hidden_u() & 0x7Fu);
            // Sprite 0 means an empty record: keep the display list but hide the bone.
            } else {
                nm::view::EffectRecordView(rec).bone_display_list() =
                    (s32)nm::addr::front_end_sprite_display_list;
                nm::view::EffectRecordView(rec).bone_hidden() = (s8)0x80;
            }

            def_meta += 4;
            def_entry += 4;
            burst_end_at += 8;
            burst_entry += 8;

            // Link the record into the bone chain and bump the global record count.
            native::eng_give_bone_draw_object((s32)bone, (s32)nm::view::EffectRecordView(rec).bone_vertex_count());

            u16 count = *P<u16>(nm::addr::effect_record_count);
            result += 1;
            record_at += 0xF4;
            nm::view::EffectRecordView(rec).bone_next() = next_bone;
            u32 next_count = (u32)count + 1u;
            *P<u16>(nm::addr::effect_record_count) = (u16)next_count;
            next_bone += 0xF4;

            if ((s32)(s16)next_count >= 0x20) {
                nm::view::EffectRecordView(rec).bone_next() = P<void>(0);
                break;
            }
            if (*burst_end_at != 0) {
                break;
            }
        }
    }

    return result;
}

// 19. func_8011E748_ovl_c -> game::field_box_rect
// Writes a menu box's rectangle to out: x, y, z from the box table plus a height. For field
// kinds below 0x14 the height is scaled by kind/20 (with the table's rounding bias); otherwise
// the full height is used. The last height computed is also left in v0, as the original did.
void ovl_field_box_rect(s32 box, s32 field, P<void> out) {
    s32 lift_out_v0 = 0;

    s32 box_offset = (box & 0xFF) * 8;
    lift_out_v0 = ovl_hi_addr(nm::addr::menu_box_rects);
    lift_out_v0 = nm::addr::menu_box_rects;
    P<void> rect_entry(nm::addr::menu_box_rects + (u32)box_offset);

    s32 kind = native::sh_field_kind(field);

    nm::view::Quad4iView(out).w0() = (s32)nm::view::VertexView(rect_entry).x();
    nm::view::Quad4iView(out).w1() = (s32)nm::view::VertexView(rect_entry).y();
    nm::view::Quad4iView(out).w2() = (s32)nm::view::VertexView(rect_entry).z();

    if (kind < 0x14) {
        s32 h = (s32)static_cast<s16>(nm::view::VertexView(rect_entry).flag());
        lift_out_v0 = h;
        f64 bias = nm::f64_6_3();
        s32 scaled = LIFT_TRUNC_W_D(((((f64)h + bias) * (f64)kind * nm::f64_0p05()) - bias));
        nm::view::Quad4iView(out).w3() = scaled;
        return;
    }

    s32 h = (s32)static_cast<s16>(nm::view::VertexView(rect_entry).flag());
    lift_out_v0 = h;
    nm::view::Quad4iView(out).w3() = h;
}

// 20. func_8012A648_ovl_c -> game::draw_parameter_group_row
// Draws the rows of a parameter group (label plus current value) into the display list. Items
// are walked from the last down to 0; the selected one wobbles, the others are greyed by the
// row alpha. Values show either a number or a wrestler short name / placeholder text.
void ovl_draw_parameter_group_row(P<s32> gfx, P<void> row) {
    s32 x_span_left = 0;
    s32 x_span_right = 0;
    s32 y_span_top = 0;
    s32 y_span_bottom = 0;
    u32 dl_cursor = static_cast<u32>(*gfx);
    s32 slide = nm::view::MenuRowView(row).slide_offset();
    P<void> style = nm::view::MenuRowView(row).style();
    P<void> saved_points = nm::view::RowStyleView(style).points();
    if (slide <= 0) {
        slide += 0x7F;
    }

    u16 label = nm::view::MenuRowView(row).label();
    u16 kind_data = nm::view::MenuRowView(row).kind_data();
    s32 item_idx = ((-(s32)((label & 1u) == 0u)) & 5) | 4;

    // Kinds 0 and 1 use the per-kind group table; anything else uses the third group entry.
    P<void> group_entry;
    if (kind_data < 2U) {
        group_entry = P<void>(nm::addr::parameter_group_entries + (u32)(kind_data * 8u));
    } else {
        group_entry = P<void>(nm::addr::parameter_group_2_entry);
    }

    if (item_idx >= 0) {
        s32 item_off = item_idx * 4;
        s32 slide_step_y = slide * 0xD;
        P<u16> kept_choice(nm::addr::choice_list_kept_choice + (u32)(item_idx * 2));

        // One pass per item, skipping empty entries and the one at the top of the list.
        do {
            P<void> entry_ptr = P<void>(*P<s32>(group_entry)) + item_off;
            if ((nm::view::U16PairView(entry_ptr).first() != 0u) && (item_idx != (s32)nm::view::MenuRowView(row).list_top())) {
                s32 entry_y_slot = nm::view::U16PairView(entry_ptr).second();
                s32 prod = entry_y_slot * slide_step_y;
                u32 dl = dl_cursor;

                // Emit pipe-sync and render-mode commands, then build the quad spans with the slide offset.
                nm::view::Quad4iView(dl).w0() = (s32)0xE7000000u;
                nm::view::Quad4iView(dl).w1() = 0;
                nm::view::Quad4iView(dl).w2() = (s32)0xE3001001u;
                nm::view::Quad4iView(dl).w3() = 0x8000;

                x_span_left = (s32)nm::view::RowStylePointView(saved_points + (2 * kRowStylePointStride)).x();
                x_span_right = (s32)nm::view::RowStylePointView(saved_points + (3 * kRowStylePointStride)).x();

                s32 y_off = prod / 127;
                y_span_top = (s32)nm::view::RowStylePointView(saved_points + (2 * kRowStylePointStride)).y() + y_off;
                y_span_bottom = (s32)nm::view::RowStylePointView(saved_points + (3 * kRowStylePointStride)).y() + y_off;
                dl_cursor = dl + 0x10u;

                if (item_idx == (s32)nm::view::MenuRowView(row).choice()) {
                    s32 wobble = nm::view::MenuRowView(row).wobble_phase();
                    native::core_add_table_wobble_native(wobble, x_span_left, x_span_right, y_span_top, y_span_bottom);
                } else {
                    s32 alpha = nm::view::MenuRowView(row).alpha();
                    (void)native::ui_write_grey_prim_colour(P<void>(dl_cursor), 0x80, alpha);
                    dl_cursor += 8u;
                }

                s32 picture = nm::view::ParamGroupRecView(group_entry).w4();
                native::eng_draw_picture_in_quad_dl(dl_cursor, picture, x_span_left, x_span_right, y_span_top, y_span_bottom);

                s32 cur_choice = nm::view::MenuRowView(row).choice();
                if (item_idx != cur_choice) {
                    s32 alpha2 = nm::view::MenuRowView(row).alpha();
                    (void)native::ui_write_grey_prim_colour(P<void>(dl_cursor), 0, alpha2);
                    dl_cursor += 8u;
                }

                s32 flags = 0x30;
                native::awa_load_shared_palette_dl(dl_cursor);

                // Choose the value text: a formatted number for kinds 0-1, otherwise a wrestler's short name
                // or a placeholder string.
                u16 kd2 = nm::view::MenuRowView(row).kind_data();
                s32 kd2_below_2 = (kd2 < 2U) ? 1 : 0;
                s32 value_text;
                if (kd2_below_2 != 0) {
                    u32 val = *kept_choice;
                    if ((val & 0x8000u) != 0u) {
                        val |= 0x3F0000u;
                    }
                    value_text = (s32)(val | 0xC0000000u);
                    flags = 0x130;
                } else {
                    u32 ord = *kept_choice;
                    if (ord == 0u) {
                        value_text = nm_arg<s32>(native::story_card_text(0xF315));
                    } else {
                        s32 ss_id = native::roster_ord_to_id((s32)ord);
                        s32 exists = native::core_superstar_exists(ss_id);
                        if (exists != 0) {
                            s32 ss_id2 = native::roster_ord_to_id((s32)*kept_choice);
                            value_text = nm_arg<s32>(native::menu_superstar_short_name(ss_id2, 0));
                        } else {
                            value_text = nm_arg<s32>(native::story_card_text(0xF316));
                        }
                    }
                }

                s32 entries_base = *P<s32>(group_entry);
                s32 choice2 = nm::view::MenuRowView(row).choice();
                s32 label_entry_addr = item_off + entries_base;
                s32 label_str = native::story_card_text((s32)*P<u16>(P<void>(label_entry_addr) + 0));
                s32 group_flags = nm::view::ParamGroupRecView(group_entry).w6();
                *gfx = static_cast<s32>(dl_cursor);
                native::agm_draw_label_and_value_texts(gfx, (s32)row, y_off, label_str, value_text, flags, static_cast<s32>(group_flags | (item_idx == choice2)));
                dl_cursor = static_cast<u32>(*gfx);
            }

            item_off -= 4;
            item_idx -= 1;
            kept_choice -= 2;
        } while (item_idx >= 0);
    }

    // Terminate the display list and hand the advanced cursor back to the caller.
    nm::view::Span2iView(dl_cursor).start() = (s32)0xDF000000u;
    nm::view::Span2iView(dl_cursor).end() = 0;
    *gfx = static_cast<s32>(dl_cursor + 8u);
}

// 21. func_8013D8BC_ovl_c -> game::mask_bit_allowed
// Returns nonzero when `bit` is set in mask; bit 0x15 is always refused in tag matches.
s32 ovl_mask_bit_allowed(s32 mask, s32 bit) {
    if ((bit == 0x15) && ((nm::match_type() & 2) != 0)) {
        return 0;
    }
    return mask & (1 << (bit & 31));
}

} // namespace native
