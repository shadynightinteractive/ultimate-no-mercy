// native_rom_lookup_dispatch.cpp -- Clean native C++ overrides for cross-overlay
// dispatch functions (Batch 99: 32 functions, prefix: lkd_).
//
// Overview: front-end routines that call into code living in other overlays, reached through
// the runtime function lookup (nm_lookup_*) rather than a direct call.
//   - Front-end lifecycle: start, per-frame run, close, and the big sequence-step state machine.
//   - Scene actors: per-frame update and the staged model loader.
//   - Menu pages: unlock-aware list rows, moves page, title page, data page actions.
//   - Story mode start/advance, match money, and the per-frame arena update.

#include <algorithm>
#include <cstdint>
#include <vector>
#include "lift_call.h"
#include "lifted_overrides.h"
#include "native_story_rt.h"
#include "native_logic_rumble.h"
#include "native_logic_settings.h"
#include "native_rom_direct.h"
#include "nm_globals.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "native_direct_call.h"
#include "native_story_scene_slots.h"
#include "native_belts.h"
#include "native_caw.h"

extern "C" {
void func_80001E08(uint8_t* rdram, recomp_context* ctx); // multiply_matrices
void func_80036AD0(uint8_t* rdram, recomp_context* ctx); // format_string
void func_80114E50(uint8_t* rdram, recomp_context* ctx); // weapon_entry_at
void func_8011B518(uint8_t* rdram, recomp_context* ctx); // music_entry_at
void func_8011B63C(uint8_t* rdram, recomp_context* ctx); // video_entry_at
}

namespace native {

namespace {

// Saves a general-purpose register on construction and restores it on scope exit.
struct ScopedGprKeep {
    gpr& reg;
    gpr saved;
    explicit ScopedGprKeep(gpr& r) : reg(r), saved(r) {}
    ~ScopedGprKeep() { reg = saved; }
};

constexpr u32 kAddrArenaRingBones = nm::addr::arena_ring_mesh_slots;
constexpr u32 kAddrTitles = nm::addr::title_records;
constexpr u32 kAddrTextPctS = nm::addr::rom_fmt_string;
inline void lkd_copy_guest_cstr(u32 src, u8* dst, size_t cap) {
    if (cap == 0u) return;
    size_t i = 0u;
    while (i + 1u < cap) {
        u8 ch = *P<u8>(src + (u32)i);
        dst[i] = ch;
        if (ch == 0u) return;
        ++i;
    }
    dst[cap - 1u] = 0u;
}

inline void lkd_weapon_entry_at_host(u32 n, u8* out, size_t cap, s32 count, P<s16> unlocked) {
    u32 src;
    if (n >= 0x15u) {
        out[0] = 0xFFu;
        src = nm::addr::rom_label_error;
    } else {
        s32 rem = (s32)n;
        s32 i = 0;
        for (; i < 0x15; ++i) {
            u8 wid = *P<u8>(nm::addr::weapon_list_ids + (u32)i);
            s32 j = 0;
            for (; j < count; ++j) {
                if ((s32)wid == (s32)*P<s16>(unlocked.a + (u32)(j * 2))) {
                    break;
                }
            }
            if (j == count) {
                rem -= 1;
                if (rem < 0) {
                    break;
                }
            }
        }
        out[0] = *P<u8>(nm::addr::weapon_list_ids + (u32)i);
        src = (u32)*P<s32>(nm::addr::weapon_name_pointers + (u32)(i * 4));
    }
    if (cap > 1u) {
        lkd_copy_guest_cstr(src, out + 1u, cap - 1u);
    }
}

inline void lkd_music_or_video_entry_at_host(s32 file_id, s32 n, u8* out, size_t cap, s32 count, P<s16> unlocked) {
    u32 base = (u32)native::qcs_load_page_text_file(file_id);
    u8 total = nm::view::DataTableHeaderView(base).count_byte();
    if (n < 0) {
        out[0] = total;
        return;
    }
    if (n >= (s32)total) {
        native::eng_format_string_host(out, cap, (s32)nm::addr::rom_label_error, 0, 0);
        return;
    }
    u32 cur = base + 9u;
    u32 selected = 0u;
    s32 remaining = n + 1;
    while (remaining != 0) {
        selected = cur;
        u32 p = selected + 1u;
        while (*P<u8>(p) != 0u) {
            p += 1u;
        }
        cur = p + 1u;
        s32 entry_id = *P<u8>(selected);
        bool in_list = false;
        for (s32 i = 0; i < count; ++i) {
            if (*P<s16>(unlocked + (u32)(i * 2)) == entry_id) {
                in_list = true;
                break;
            }
        }
        if (!in_list) {
            remaining -= 1;
        }
    }
    out[0] = *P<u8>(selected);
    if (cap > 1u) {
        lkd_copy_guest_cstr(selected + 1u, out + 1u, cap - 1u);
    }
}

inline void lkd_part_option_entry_host(s32 part, s32 n, s32 arg2, s32 arg3, u8* out, size_t cap, s32 arg5, P<s16> arg6) {
    if (native::caw_game_picker_imported_only()) {
        if (native::caw_list_past_end_host(part, n, 0, arg2, out, cap)) return;
    }
    s32 remaining = arg2;
    s32 file = *P<s16>(nm::addr::page_streak_widget_files + (u32)(part * 2));
    u32 p = (u32)native::qcs_load_page_text_file(file) + 0xAu;
    s32 filter_count = (arg6 != P<s16>(0)) ? arg5 : 0;

    for (s32 skip_group = n - 1; skip_group != -1; --skip_group) {
        while (*P<u8>(p++) != 0u) {}
        u32 sub_count = *P<u8>(p);
        p += 3u;
        for (u32 i = 0; i < sub_count; ++i) {
            do {
                p += 1u;
            } while (*P<u8>(p) != 0u);
            p += 3u;
        }
    }

    while (*P<u8>(p++) != 0u) {}
    u32 entry_count = *P<u8>(p);
    u32 entry_ptr = p + 3u;

    bool found = false;
    u32 src = nm::addr::rom_label_error;
    size_t dst_off = 1u;

    for (u32 j = 0; j < entry_count; ++j) {
        u8 id_byte = *P<u8>(entry_ptr);
        u32 name_ptr = entry_ptr + 1u;
        u32 scan = name_ptr;
        while (*P<u8>(scan) != 0u) {
            scan += 1u;
        }
        u8 mask_byte = nm::view::PartColourPairView(scan).col_a();
        u8 extra_byte = nm::view::PartColourPairView(scan).col_b();
        entry_ptr = scan + 3u;

        if ((arg3 & (s32)mask_byte) != 0) {
            s32 excluded = 0;
            if (arg6 != P<s16>(0)) {
                for (s32 k = 0; k < filter_count; ++k) {
                    if (*P<s16>(arg6 + (k * 2)) == (s32)id_byte) {
                        excluded = 1;
                        break;
                    }
                }
                if (excluded == 0) {
                    u32 list1 = nm::ref<u32>(nm::addr::part_edit_upper_body_choice_list);
                    for (u32 k = 0; k < 0x16u; ++k) {
                        u8 v = *P<u8>(list1 + k);
                        if (v == 0u) break;
                        if (v == extra_byte) {
                            excluded = 1;
                            break;
                        }
                    }
                }
                if (excluded == 0) {
                    u32 list2 = nm::ref<u32>(nm::addr::part_edit_ring_attire_choice_list);
                    for (u32 k = 0; k < 0x16u; ++k) {
                        u8 v = *P<u8>(list2 + k);
                        if (v == 0u) break;
                        if (v == extra_byte) {
                            excluded = 1;
                            break;
                        }
                    }
                }
                if (excluded == 0) {
                    u32 list3 = nm::ref<u32>(nm::addr::part_edit_entrance_attire_choice_list);
                    for (u32 k = 0; k < 0x16u; ++k) {
                        u8 v = *P<u8>(list3 + k);
                        if (v == 0u) break;
                        if (v == extra_byte) {
                            excluded = 1;
                            break;
                        }
                    }
                }
            }
            if ((excluded & 0xFF) == 0) {
                remaining -= 1;
                if (remaining < 0) {
                    out[0] = id_byte;
                    out[1] = extra_byte;
                    src = name_ptr;
                    dst_off = 2u;
                    found = true;
                    break;
                }
            }
        }
    }

    if (!found) {
        if (native::caw_list_past_end_host(part, n, arg2 - remaining, remaining, out, cap)) return;
        out[0] = 0u;
        src = nm::addr::rom_label_error;
        dst_off = 1u;
    }

    if (dst_off < cap) {
        lkd_copy_guest_cstr(src, out + dst_off, cap - dst_off);
    }
}

inline void lkd_move_list_entry_name_host(u8* name_out, size_t cap, s32 n, P<s16> files) {
    if (cap > 0u) name_out[0] = 0u;
    s32 remaining = n;
    for (s32 i = 0; i < 5; ++i) {
        s16 file_idx = *P<s16>(files + (i * 2));
        if (file_idx < 0) {
            continue;
        }
        u32 base = (u32)native::qcs_load_page_text_file((s32)(s16)(file_idx + 0x4B79));
        s32 count = nm::view::DataTableHeaderView(base).count_byte();
        if (remaining >= count) {
            remaining -= count;
            continue;
        }
        u32 p = base + 9u;
        for (s32 skip = 0; skip < remaining; ++skip) {
            u32 s = p + 0xBu;
            while (*P<u8>(s) != 0u) {
                s += 1u;
            }
            p = s + 1u;
        }
        lkd_copy_guest_cstr(p + 0xBu, name_out, cap);
        return;
    }
}

inline s32 lkd_find_move_in_files_host(s32 n, P<s16> files, s32& out_file, s32& out_index) {
    s32 left = n;
    u32 f = (u32)files;
    for (s32 i = 0; i < 5; i++, f += 2) {
        s32 count = static_cast<s32>(native::wh_move_file_count((s32)*P<s16>(f)));
        if (left < count) {
            out_file = (s32)*P<s16>(f);
            out_index = left;
            return i;
        }
        left -= count;
    }
    return 0;
}

// Shared builder for one row of an unlockable-item list (weapons, music, videos): fetches
// the row's entry through `entry_fn`, creates its background picture and name text widgets,
// and returns 1 if the item's unlock state is 1.
template <class EntryFn>
inline s32 lkd_build_unlock_list_row(
    s32 widget,
    s32 row,
    s32 editor,
    EntryFn entry_fn,
    s32 row_height,
    s32 unlock_category) {
    u8 entry_buf[0x40] = {};

    s32 count = nm::view::EditorStateView(editor).unlocked_count();
    s32 unlocked = editor + 0x4E0;
    entry_fn(row, entry_buf, sizeof(entry_buf), count, P<s16>(unlocked));

    native::gla_make_picture_widget(2, widget, 0, 0, 0x64, row_height, (u16)0x4A12, (u16)0x4A11, -1, -1, 0);

    native::gwm_make_text_widget_host(2, widget + 6, 0, 0, 0xA, row_height, entry_buf + 1u, 5u, widget, -1);

    u32 entry_id = entry_buf[0];
    s32 unlock_state = native::ovl_item_unlock_state(unlock_category, (s32)entry_id, 0);
    return ((unlock_state & 0xFF) == 1) ? 1 : 0;
}

// Drops the most recent entry from the screen history (if there is one).
inline void lkd_pop_screen_history() {
    s16 count = nm::screen_history_count();
    if (count > 0) {
        nm::screen_history_count() = (s16)(count - 1);
    }
}

} // namespace

// func_800DEC64 (call_page_hook_8011E028)
// When front-end effects are ready, builds this frame's scene effects for `value`.
void lkd_call_page_hook_8011E028(s32 value) {
    if (nm::front_end_effects_ready() != 0) {
        native::ama_build_scene_effects_frame(value);
    }
}

// func_800DEC8C (call_page_hook_8011E404)
// When front-end effects are ready, sets the effect draw flags to `value`.
void lkd_call_page_hook_8011E404(s32 value) {
    if (nm::front_end_effects_ready() != 0) {
        native::hfs_set_effect_draw_flags(value);
    }
}

// func_800DEA70 (draw_front_end_extras)
// Builds the front-end root bone's world matrices and, when effects are ready, turns the
// effects to face the camera.
void lkd_draw_front_end_extras(void) {
    native::gameplay_scene_world_matrices((s32)nm::addr::front_end_root_bone);
    if (nm::front_end_effects_ready() != 0) {
        native::cam_place_effects_facing();
    }
}

// func_800E9C50 (select_move_row_and_preview)
// Moves the move list to `row` and starts the preview of the move at that row.
void lkd_select_move_row_and_preview(s32 row) {
    native::menu_set_list_row_position(P<void>(static_cast<s32>(nm::move_page_rows()) + 0x440), 9, row);
    u32 list_addr = (u32)nm::move_choice_list() + (u32)(row * 2);
    native::caa_start_move_preview((s32)*P<u16>(list_addr));
}

// func_801370FC (superstar_offered)
// Returns 1 if a superstar can be offered for selection: in the roster, unlocked, and with
// a non-empty name.
s32 lkd_superstar_offered(s32 id) {
    if (native::roster_id_to_ord(id) == 0 ||
        (native::ovl_item_unlock_state(0, (s32)(s16)id, 0) & 0xFF) == 0) {
        return 0;
    }
    s32 name_ptr = native::menu_superstar_name(id, 0);
    s32 length = native::str_length(name_ptr);
    return (length != 0) ? 1 : 0;
}

// Resolves which front-end overlay is currently loaded at 0x80106760 (ovl_b scenes,
// ovl_c menus, or ovl_d editor), falling back to venue_mode if active_overlay is unset.
static inline nm::state::ActiveOverlay lkd_front_end_overlay(void) {
    const nm::state::ActiveOverlay ovl = nm::state::tier2().active_overlay;
    if (ovl == nm::state::ActiveOverlay::OvlB ||
        ovl == nm::state::ActiveOverlay::OvlC ||
        ovl == nm::state::ActiveOverlay::OvlD) {
        return ovl;
    }
    switch (nm::venue_mode()) {
    case 0u: return nm::state::ActiveOverlay::OvlC;
    case 2u: return nm::state::ActiveOverlay::OvlD;
    case 3u: return nm::state::ActiveOverlay::OvlB;
    default: return nm::state::ActiveOverlay::None;
    }
}

static void lkd_close_front_end_impl(void) {
    native::misc_wait_for_graphics_thread();
    native::chs_set_menu_ambience_volume(0);
    switch (lkd_front_end_overlay()) {
    case nm::state::ActiveOverlay::OvlB:
        native::sh_scene_overlay_stop();
        break;
    case nm::state::ActiveOverlay::OvlC:
        native::ovl_menus_overlay_stop();
        break;
    case nm::state::ActiveOverlay::OvlD:
        native::ovl_editor_overlay_stop();
        break;
    default:
        break;
    }
    native::ui_free_sprite_cache(1);
    native::ui_free_text_system();
    native::save_close_image();
    native::ui_free_text_requests();
    if (nm::venue_mode() != 2u) {
        native::util_empty_800DEC5C();
    }
    native::awa_free_move_tables();
    native::menu_free_roster();
    native::lkd_note_locked_weapons();
}

// func_800DA26C (close_front_end)
// Shuts the front end down: stops ambience and overlays, frees sprites, text, save image,
// move tables and roster, and records which weapons are still locked.
void lkd_close_front_end(void) {
    lkd_close_front_end_impl();
}

// func_800E9CA0 (show_move_preview_men)
// Shows the wrestlers used by the move preview: the picked wrestler, plus one or two
// stand-in opponents when the move needs them.
void lkd_show_move_preview_men(void) {
    s32 animation = nm::preview_man_animation();
    nm::actor_mode_3() = -0xD;
    nm::actor_mode_2() = -0xD;
    nm::actor_mode_1() = -0xD;
    nm::actor_modes() = -0xD;
    nm::actor_mode() = -0xD;
    if (animation != 0) {
        native::ovl_set_scene_cast_from_pick(0, (s32)nm::select_cursor_pick(), 0, 6);
        if (nm::entrance_walk_path() != 0) {
            native::ovl_set_scene_cast_superstar(1, 0xA01, 3, 6);
            if ((nm::scene_men_count() & 0x800) != 0) {
                native::ovl_set_scene_cast_superstar(2, 0xA01, 2, 6);
            }
        }
    }
}

// func_80025BA8 (note_locked_weapons)
// Rebuilds the locked-weapon bit mask: one bit per listed weapon (unlock state other than 2)
// that is still locked (state 0).
void lkd_note_locked_weapons(void) {
    s32 listed = 0;
    nm::locked_weapon_bits() = 0;
    for (s32 item = 0; item < 0x1F; ++item) {
        s32 unlock_state = native::ovl_item_unlock_state(5, (s32)(s16)item, 0);
        s32 low = unlock_state & 0xFF;
        if (low != 2) {
            if (low == 0) {
                nm::locked_weapon_bits() = (u16)(nm::locked_weapon_bits() | (u16)(1u << (listed & 31)));
            }
            listed += 1;
        }
    }
}

// func_80114D54 (build_weapon_list_row)
// Builds one row of the weapon list; returns 1 if the weapon's unlock state is 1.
s32 lkd_build_weapon_list_row(s32 widget, s32 row, s32 editor) {
    return lkd_build_unlock_list_row(widget, row, editor,
        [&](s32 r, u8* out, size_t cap, s32 c, P<s16> u) { lkd_weapon_entry_at_host((u32)r, out, cap, c, u); },
        0x12, 5);
}

// func_8011556C (build_music_list_row)
// Builds one row of the music list; returns 1 if the track's unlock state is 1.
s32 lkd_build_music_list_row(s32 widget, s32 row, s32 editor) {
    return lkd_build_unlock_list_row(widget, row, editor,
        [&](s32 r, u8* out, size_t cap, s32 c, P<s16> u) { lkd_music_or_video_entry_at_host(0x4A53, r, out, cap, c, u); },
        0xE, 2);
}

// func_80115668 (build_video_list_row)
// Builds one row of the video list; returns 1 if the video's unlock state is 1.
s32 lkd_build_video_list_row(s32 widget, s32 row, s32 editor) {
    return lkd_build_unlock_list_row(widget, row, editor,
        [&](s32 r, u8* out, size_t cap, s32 c, P<s16> u) { lkd_music_or_video_entry_at_host(0x4A54, r, out, cap, c, u); },
        0xE, 3);
}

// func_800DAAE8 (run_front_end_frame)
// Runs one front-end frame: reads the pads, steps the scene overlay, then either closes
// the front end (when the overlay reports done) or steps effects, camera and drawing.
// Returns the overlay's done flag.
s32 lkd_run_front_end_frame(void) {
    s32 ticks_plus_1 = nm::front_end_frame_ticks() + 1;
    s32 half_ticks = (s32)(ticks_plus_1 + (s32)((u32)ticks_plus_1 >> 31)) >> 1;
    nm::front_end_half_ticks() = half_ticks;

    native::util_always_zero_800DD668();
    native::ctrl_read_front_end();
    s32 done = 0;
    switch (lkd_front_end_overlay()) {
    case nm::state::ActiveOverlay::OvlB:
        done = native::misc_scene_overlay_frame();
        break;
    case nm::state::ActiveOverlay::OvlC:
        done = native::ovl_menus_overlay_frame();
        break;
    case nm::state::ActiveOverlay::OvlD:
        done = native::ovl_editor_overlay_frame();
        break;
    default:
        break;
    }
    if (done != 0) {
        lkd_close_front_end_impl();
    } else {
        u8 venue_mode = nm::venue_mode();
        if (venue_mode != 2u) {
            s32 frame_count = nm::front_end_frame_count();
            native::lkd_call_page_hook_8011E028(frame_count);
            u8 venue_mode_2 = nm::venue_mode();
            if (venue_mode_2 != 2u) {
                native::cam_step_menu(0);
            }
        }
        native::agm_draw_front_end_frame();
    }
    nm::front_end_frame_count() = nm::front_end_frame_count() + 1;
    return done;
}

// func_800E9D48 (place_match_men_models)
// Puts the match's wrestlers on the pre-match line-up as scene cast members and selects
// the line-up layout for the match type (singles, three/four way, tag, handicap).
void lkd_place_match_men_models(void) {
    nm::actor_mode_3() = -7;
    nm::actor_mode_2() = -7;
    nm::actor_mode_1() = -7;
    nm::actor_modes() = -7;
    nm::actor_mode() = -7;

    native::cam_set_actor_light(-1, 0, 0x3E8, 0x3E8, 0xFF, 0x20);

    int rr_humans[4]{};
    int rr_human_count = 0;
    if (native::rumble_random_vs_humans(rr_humans, rr_human_count)) {
        for (int a = 0; a < rr_human_count; ++a) {
            native::ovl_set_scene_cast_from_match_slot(a, rr_humans[a], 0, 6);
        }
        nm::match_men_layout() = (rr_human_count == 1) ? 14 : (rr_human_count == 2) ? 0 : 2;
        return;
    }

    native::ovl_set_scene_cast_from_match_slot(0, 0, 0, 6);
    native::ovl_set_scene_cast_from_match_slot(1, 1, 0, 6);

    s32 match_kind = nm::match_type();
    s32 layout;
    if ((match_kind & 0x80) != 0) {
        if ((match_kind & 1) != 0) {
            native::ovl_set_scene_cast_from_match_slot(2, 2, 0, 6);
            layout = 0xC;
        } else {
            native::ovl_set_scene_cast_from_match_slot(2, 2, 0, 6);
            native::ovl_set_scene_cast_from_match_slot(3, 3, 0, 6);
            layout = ((match_kind & 4) != 0) ? 0xF : 0x13;
        }
    } else {
        if ((match_kind & 0x11) != 0) {
            nm::match_men_layout() = 0;
            return;
        }
        if ((match_kind & 0xC) != 0) {
            native::ovl_set_scene_cast_from_match_slot(2, 2, 0, 6);
            layout = ((match_kind & 4) != 0) ? 2 : 5;
        } else {
            native::ovl_set_scene_cast_from_match_slot(2, 2, 0, 6);
            native::ovl_set_scene_cast_from_match_slot(3, 3, 0, 6);
            layout = 8;
        }
    }
    nm::match_men_layout() = layout;
}

// func_8011C328 (build_part_option_row)
// Builds one row of an editor part-option list; returns 1 if the option's unlock state is 1.
s32 lkd_build_part_option_row(s32 widget, s32 row, P<void> editor) {
    u8 entry_buf[0x40] = {};

    s32 part = nm::part_option_rows_part();
    if (nm::ref<s32>(nm::addr::menu_scroll_state) == 3) {
        native::caw_game_picker_label(part, row, entry_buf, sizeof(entry_buf));
        native::gla_make_picture_widget(2, widget, 0, 0, 0x50, 0xE, 0x4A12, 0x4A11, -1, -1, 0);
        native::gwm_make_text_widget_host(2, widget + 6, 0, 0, 0xA, 0xE, entry_buf, 5, widget, -1);
        return 0;
    }

    s32 editor_word_4dc = nm::view::EditorStateView(editor).unlocked_count();
    s32 group = nm::part_option_rows_group();
    u8 kind_low = nm::part_edit_body_option_kind_low();
    lkd_part_option_entry_host(part, group, row, (s32)kind_low, entry_buf, sizeof(entry_buf), editor_word_4dc, P<s16>(editor.a + 0x4E0u));

    native::gla_make_picture_widget(2, widget, 0, 0, 0x50, 0xE, 0x4A12, 0x4A11, -1, -1, 0);

    native::gwm_make_text_widget_host(2, widget + 6, 0, 0, 0xA, 0xE, entry_buf + 2u, 5, widget, -1);

    s32 page_kind = nm::page_kind();
    u32 entry_id = entry_buf[0];
    if (native::caw_is_part_token(part, (u8)entry_id)) return 0;
    s32 unlock_state = native::ovl_item_unlock_state(4, (s32)(s16)(page_kind - 4), (s32)entry_id);
    return ((unlock_state & 0xFF) == 1) ? 1 : 0;
}

// func_8012D614 (build_arena_rows)
// Fills the arena select rows with the unlocked arenas, hides the unused rows and puts
// the cursor on the remembered (or currently selected) arena.
void lkd_build_arena_rows(void) {
    u32 row_ptr = (u32)nm::page_rows();
    s32 count = 0;

    for (s32 j = 0; j < 0xA; ++j) {
        s32 unlock_state = native::ovl_item_unlock_state(7, (s32)(s16)j, 0);
        if ((unlock_state & 0xFF) != 0) {
            u16 flags = nm::view::MenuRowView(row_ptr).flags();
            nm::view::MenuRowView(row_ptr).label() = (s16)(j + 0x6500);
            nm::view::MenuRowView(row_ptr).flags() = (u16)(flags & 0xFFF0u);
            row_ptr += 0x88u;
            count += 1;
        }
    }
    for (s32 row = count; row < 0xA; ++row) {
        nm::view::MenuRowView(row_ptr).flags() = (u16)(nm::view::MenuRowView(row_ptr).flags() | 1u);
        row_ptr += 0x88u;
    }

    s32 page_memory = nm::page_memory();
    s32 chosen_arena = (page_memory < 0) ? (s32)nm::select_arena() : page_memory;
    if (chosen_arena == 9) {
        if ((native::ovl_item_unlock_state(7, 8, 0) & 0xFF) == 0) {
            chosen_arena -= 1;
        }
    }
    nm::page_cursor() = (s16)chosen_arena;
}

// func_8000ABC8 (unpack_moveset_query)
// Unpacks a moveset and answers a query about it: with `which` set, returns ability
// `index`; otherwise builds the per-move choice table and returns the animation for
// move slot `index`.
s32 lkd_unpack_moveset_query(s32 moveset, s32 which, s32 index) {
    native::mem_zero_bytes(nm::unpacked_slots(), 0x6D8);
    native::mem_zero_bytes(nm::unpacked_abilities(), 0x37);
    native::hooks_roster_unpack(moveset, nm::unpacked_slots(), moveset + 0xB8, nm::unpacked_abilities());
    if (which != 0) {
        return (s32)*P<s16>((u32)nm::unpacked_abilities() + (u32)(index * 2));
    }

    native::ovl_build_slot_lists(0u, 0);
    native::mem_zero_bytes(nm::slot_move_list(), 0x160);

    u32 id_ptr = nm::addr::moveset_query_move_ids;
    do {
        u32 move_id = *P<u8>(id_ptr);
        u16 slot = *P<u16>(nm::addr::moveset_query_slot_of_move + move_id * 2u);
        u32 move_entry = (u32)nm::unpacked_slots() + (u32)slot * 6u;
        s32 mapped = native::ovl_slot_choice_position((s32)move_id, (s32)*P<s16>(move_entry));
        u32 out_base = (u32)nm::slot_move_list();
        *P<s16>(out_base + (u32)(*P<u8>(id_ptr) * 2u)) = (s16)mapped;
        if (nm::view::MoveSlotEntryView(move_entry).flag_2() != 0) {
            u32 cell = out_base + (u32)(*P<u8>(id_ptr) * 2u);
            *P<u16>(cell) = (u16)(*P<u16>(cell) | 0x2000u);
        }
        if (nm::view::MoveSlotEntryView(move_entry).flag_3() != 0) {
            u32 cell = (u32)nm::slot_move_list() + (u32)(*P<u8>(id_ptr) * 2u);
            *P<u16>(cell) = (u16)(*P<u16>(cell) | 0x4000u);
        }
        if (nm::view::MoveSlotEntryView(move_entry).flag_4() != 0) {
            u32 cell = (u32)nm::slot_move_list() + (u32)(*P<u8>(id_ptr) * 2u);
            *P<u16>(cell) = (u16)(*P<u16>(cell) | 0x8000u);
        }
        id_ptr += 1u;
    } while (*P<u8>(id_ptr) != 0u);

    native::mem_zero_bytes(nm::moveset_query_move_list_ptr(), 0x248);
    native::ovl_fill_slot_move_animations(P<u8>(nm::addr::moveset_query_move_ids), nm::moveset_query_move_list_ptr());
    return static_cast<s32>(native::ovl_slot_move_animation(index, nm::moveset_query_move_list_ptr()));
}

// func_800DA0B0 (start_front_end)
// Starts the front end: graphics, roster, fonts, save data, cameras and text tables, then
// resets the scene/actor state used by the menus.
void lkd_start_front_end(void) {
    // Bring up graphics and load everything the menus need from ROM and the save.
    native::util_clear_graphics_task();
    native::misc_wait_for_graphics_thread_80003094();
    native::ama_start_graphics();
    native::ctrl_set_active_controllers(0xF);
    native::gta_set_up_roster();
    native::ssd_load_move_tables();
    native::tfs_init_sprite_cache();
    native::hfs_load_fonts(1);
    native::qcs_open_save_image();
    native::tfs_rebuild_roster_from_save();
    native::roster_pages_from_save_native();
    native::gea_load_titles_from_save();
    native::sh_load_flag_bits_from_save();
    native::misc_load_money_from_save();
    native::cam_set_front_end_cameras((s32)nm::addr::front_end_frame_records);
    if (nm::venue_mode() != 2u) {
        native::ssd_init_front_end_layers();
    }
    native::brc_allocate_text_requests();
    switch (lkd_front_end_overlay()) {
    case nm::state::ActiveOverlay::OvlB:
        native::sh_scene_overlay_start();
        break;
    case nm::state::ActiveOverlay::OvlC:
        native::ovl_menus_overlay_start();
        break;
    case nm::state::ActiveOverlay::OvlD:
        native::ovl_editor_overlay_start();
        break;
    default:
        break;
    }

    // Default scene, actor and light state.
    nm::scene_men_count() = 8;
    nm::actor_light_strength() = 0x80u;
    *P<s32>(nm::addr::menu_selected_slot) = 0;
    nm::actor_mode_3() = -1;
    nm::actor_mode_2() = -1;
    nm::actor_mode_1() = -1;
    nm::actor_modes() = -1;
    nm::scene_cast_costumes() = 0;
    nm::scene_cast_costume_1() = 0;
    nm::scene_cast_costume_2() = 0;
    nm::scene_cast_costume_3() = 0;
    nm::move_preview_flags() = 0;
    nm::menu_camera_angle() = 0;
    nm::scene_light_ambient() = 0x40u;
    nm::last_front_end_controller() = -1;

    // Clear the per-controller button repeat timers and the frame counter.
    u32 record_at = nm::addr::front_end_button_repeat_timers;
    for (s32 i = 0; i < 4; ++i, record_at += 0x10u) {
        for (s32 j = 0xF; j >= 0; --j) {
            *P<s8>(record_at + (u32)j) = 0;
        }
    }

    nm::front_end_frame_count() = 0;
    native::rom_read_microsecond_clock_native();

    for (s32 k = 0; k < 4; ++k) {
        *P<s8>(nm::addr::belt_carrier_titles_3 - (u32)k) = -1;
    }
    native::eng_apply_volume_setting(0x7F);
}

// func_800E8F74 (return_from_save_screen)
// Decides where to go after the save screen closes, based on which request opened it:
// back to the remembered screen, on to the select screen, into a card or title action,
// or simply one step back in the screen history.
void lkd_return_from_save_screen(void) {
    s32 save_request = nm::save_request();
    switch (save_request) {
    // Plain returns to the screen that asked.
    case 0x401:
    case 0x402:
        nm::menu_screen() = (s16)nm::save_screen_kind();
        return;
    // After saving before a match: continue to team size or superstar select.
    case 0x403:
        if (nm::save_state() < 0) {
            nm::page_to_open() = 0;
            lkd_pop_screen_history();
            return;
        }
        nm::page_to_open() = 0;
        {
            s32 pending_screen = native::ovl_menu_context();
            s32 next_screen;
            if (pending_screen == 1 &&
                (nm::match_type() & 0x10000) != 0 &&
                nm::picks_wanted() >= 5) {
                next_screen = native::ama_init_team_size_rows(0);
            } else {
                native::roster_select_init_page(0x1A, 1);
                next_screen = 0x1A;
            }
            nm::page_to_open() = (s16)next_screen;
            nm::front_end_sequence() = 0x71;
            nm::save_screen_kind() = 0;
        }
        return;
    // After saving an edited wrestler: store it and return to a select page.
    case 0x404:
        if (nm::save_state() > 0) {
            native::gta_copy_names_to_all_costumes(static_cast<s32>(nm::save_screen_kind() & 0xFFF));
            native::roster_save_one(static_cast<s32>(nm::save_screen_kind() & 0xFFF));
        }
        nm::menu_screen() = ((nm::save_screen_kind() & 0x8000) != 0) ? (s16)0x1B : (s16)0x1A;
        native::ssd_enter_select_page((s32)nm::menu_screen());
        return;
    // Card and title requests: run the action only if the save went through.
    case 0x407:
        if (nm::save_state() > 0) {
            native::menu_new_card();
            nm::yes_no_sound() = 0x413;
            native::gea_init_card_page();
            return;
        }
        lkd_pop_screen_history();
        return;
    case 0x408:
        if (nm::save_state() <= 0) {
            lkd_pop_screen_history();
            return;
        }
        nm::yes_no_sound() = 0x413;
        return;
    case 0x409:
        if (nm::save_state() > 0) {
            native::wr_vacate_current_title();
            nm::yes_no_sound() = 0x413;
        }
        lkd_pop_screen_history();
        return;
    case 0x40A:
        if (nm::save_state() > 0) {
            native::wr_erase_title(nm::save_screen_kind());
            nm::yes_no_sound() = 0x413;
            return;
        }
        return;
    default:
        lkd_pop_screen_history();
        return;
    }
}

// func_801284EC (build_move_choice_list)
// Builds the list of selectable moves across up to five move files, removing moves that
// are still locked. Returns the number of entries kept.
s32 lkd_build_move_choice_list(P<s16> list, s32 files) {
    s32 total = native::wrs_move_files_total(files);
    // Start with every move index in order, padded with -1.
    s32 i = 0;
    for (; i < total; ++i) {
        *P<s16>(list + i * 2) = (s16)i;
    }
    for (; i < 0x12C; ++i) {
        *P<s16>(list + i * 2) = -1;
    }

    // Mark moves whose unlock state is 0 as removed.
    s32 base_index = 0;
    u32 files_at = (u32)files;
    for (s32 offset = 0; offset < 0xA; offset += 2, files_at += 2u) {
        P<s16> list_at = list;
        s32 slot_idx = 0;
        while (slot_idx < static_cast<s32>(native::wh_move_file_count((s32)*P<s16>(files_at)))) {
            s16 file_id = *P<s16>(files_at);
            if ((native::ovl_item_unlock_state(6, (s32)file_id, (s32)(s16)slot_idx) & 0xFF) == 0) {
                *P<s16>(list_at + base_index * 2) = -1;
            }
            list_at += 2;
            slot_idx += 1;
        }
        s16 file_id = *P<s16>(files_at);
        base_index += static_cast<s32>(native::wh_move_file_count((s32)file_id));
    }

    // Compact the list over the removed entries.
    P<s16> read_at = list;
    P<s16> write_at = list;
    s32 result = 0;
    for (s32 j = 0; j < 0x12C; ++j, read_at += 2) {
        s16 val = *read_at;
        if (val != -1) {
            *write_at = val;
            result += 1;
            write_at += 2;
        }
    }
    return result;
}

// func_8013977C (award_match_money)
// After a match: with `award` set, grants any pending elimination-count unlocks, adds the
// money earned to the player's total and returns the stats screen (0x18); otherwise
// reopens the pending main menu page.
s32 lkd_award_match_money(s32 award) {
    s32 result;
    if (award != 0) {
        native::misc_short_delay();
        // Elimination thresholds 20..100: unlock the linked item if its bit was earned.
        u32 rec_addr = nm::addr::match_unlock_records;
        u32 flag_addr = nm::addr::match_unlock_flag_bits;
        for (s32 threshold = 0x14; threshold < 0x65; threshold += 0xA, rec_addr += 8u, flag_addr += 8u) {
            s32 bit_index = threshold - 1;
            s32 shift;
            u32 hi_word;
            u32 lo_word;
            if (bit_index >= 0x40) {
                shift = 0x7F - bit_index;
                hi_word = nm::kept_elimination_bits_w2();
                lo_word = nm::kept_elimination_bits_w3();
            } else {
                hi_word = nm::kept_elimination_bits_w0();
                lo_word = nm::kept_elimination_bits_w1();
                shift = 0x3F - bit_index;
            }
            if (*P<s16>(rec_addr) == threshold) {
                u32 bit_val;
                if ((shift & 0x20) != 0) {
                    bit_val = hi_word >> (shift & 31);
                } else {
                    bit_val = lo_word >> (shift & 31);
                    if ((shift << 0x1A) != 0) {
                        bit_val |= hi_word << (-shift & 31);
                    }
                }
                if ((bit_val & 1u) != 0) {
                    s32 unlock_state = native::ovl_item_unlock_state(0, (s32)*P<s16>(flag_addr - 5u), 0);
                    if ((unlock_state & 0xFF) == 0) {
                        native::core_set_flag_bit((s32)*P<s8>(flag_addr));
                    }
                }
            }
        }
        // Store flags, then set up the match stats screen and bank the money when Shop is enabled.
        native::misc_store_flag_bits_in_save();
        native::misc_short_delay();
        s32 earned = native::logic_shop_enabled() ? native::wr_match_money_earned() : 0;
        u8 rating = nm::match_rating();
        nm::match_stats_money() = earned;
        nm::match_stats_rating() = (s32)rating;
        u32 rows_addr = static_cast<u32>(nm::match_stats_screen_rows());
        nm::view::MenuRowView(rows_addr).choice() = (earned != 0) ? (s8)0x3C : (s8)0;

        s32 stats_rating = nm::match_stats_rating();
        nm::match_stats_screen_cursor() = 0;
        result = 0x18;
        if (stats_rating == 0x64) {
            native::aud_play_menu_sound(0x7D);
        }
        if (earned != 0) {
            nm::money() = nm::money() + nm::match_stats_money();
            native::gta_store_money_in_save();
        }
    } else {
        native::otf_open_main_menu_page((s32)nm::pending_page_change());
        result = (s32)nm::pending_page_change();
    }

    s32 pending = (s32)nm::pending_page_change();
    nm::page_colour() = (s8)(-pending);
    nm::menu_byte_9461() = (s8)(pending - 2);
    return result;
}

// func_800EEE28 (advance_story)
// Advances story mode after a chart, choice or match according to the story phase.
// Returns the next screen: the story chart (0x17), the rules page (0x15) or the ending.
s32 lkd_advance_story(void) {
    u32 phase = nm::story_phase();
    s32 screen = 0x17;
    native::caa_build_story_chart();

    auto advance_after_branch = [&]() {
        if (nm::story_next_node() == 0xFFFFu) {
            phase = 0xB;
            s32 ch_node = native::sls_story_chapter_of_node((s32)nm::story_node());
            u8 chapter = nm::story_chapter();
            s32 chapter_bits = (ch_node & 0xF) * 0x10;
            *P<s8>(nm::addr::story_chart_links_by_chapter + (u32)chapter) = (s8)chapter_bits;
            screen = native::hfs_finish_story();
        } else {
            s32 ch1 = native::sls_story_chapter_of_node((s32)nm::story_node());
            s32 ch2 = native::sls_story_chapter_of_node((s32)nm::story_next_node());
            u8 chapter = nm::story_chapter();
            s32 ch2_low = ch2 & 0xF;
            *P<s8>(nm::addr::story_chart_links_by_chapter + (u32)chapter) = (s8)(((ch1 & 0xF) * 0x10) | ch2_low);
            u16 next_node = nm::story_next_node();
            phase = 2;
            native::story_set_node((s32)next_node);
            nm::story_chapter() = (u8)((s32)nm::story_chapter() + 1);
        }
    };

    u16 story_phase = nm::story_phase();
    switch (story_phase) {
    case 0: {
        u16 node = nm::story_node();
        phase = 0;
        native::story_set_node((s32)node);
        break;
    }
    case 4:
        nm::story_phase() = 5;
        if (native::sls_story_choice_condition() == 0) {
            screen = 0x15;
            native::ovl_set_up_story_match();
            native::wr_reinit_rules_page();
        } else {
            phase = (u32)native::ama_check_story_retries();
            if (phase == 7u && !native::logic_story_money_enabled() && nm::story_scene() == 0u) {
                advance_after_branch();
            }
        }
        break;
    case 5: {
        s32 result_bits = nm::match_result_bits();
        phase = 2;
        if (result_bits != 0) {
            phase = (u32)native::ama_check_story_retries();
            if (phase == 7u && !native::logic_story_money_enabled() && nm::story_scene() == 0u) {
                advance_after_branch();
            }
        }
        break;
    }
    case 9:
        advance_after_branch();
        break;
    default:
        break;
    }

    if (screen == 0x17) {
        native::brc_centre_story_chart_on_node();
        native::ssd_set_story_phase((s32)phase);
        native::nameplate_font(6);
    }
    return screen;
}

// func_800EBC40 (set_story_slot_extras)
// Sets the per-slot "extras" (spirit rate and body-part health) for story matches, for one
// slot or all four: from the story level tables, from the champion's stored extras, or
// reset to defaults. With `champions` set the direction is reversed and the champions'
// extras are saved from the slots instead.
void lkd_set_story_slot_extras(s32 slot, u32 levels, s32 champions, s32 player) {
    s32 start_slot = (slot < 0) ? 0 : slot;
    s32 end_slot = (slot < 0) ? 4 : (slot + 1);
    if (start_slot >= end_slot) {
        return;
    }

    u32 first_idx = (levels >> 8) & 0xFu;
    u32 health_idx = (levels >> 0xC) & 0xFu;
    u32 slot_extra_addr = nm::addr::slot_extras + (u32)(start_slot * 8);
    u32 superstar_addr = nm::addr::match_slot_superstars + (u32)(start_slot * 4);

    for (s32 s = start_slot; s < end_slot; ++s, slot_extra_addr += 8u, superstar_addr += 4u) {
        s32 entry = *P<s32>(superstar_addr);
        if (entry <= 0) {
            continue;
        }
        if (champions != 0) {
            u32 dst = 0u;
            if (entry == (s32)nm::story_champion()) {
                dst = nm::addr::story_champion + 0x18u;
            } else if (entry == (s32)nm::view::StoryChampRecView(nm::addr::story_champion).id()) {
                dst = nm::addr::story_champion + 0x20u;
            }
            if (dst != 0u) {
                u32 node_ptr = nm::ref<u32>(nm::addr::story_node_now);
                if ((nm::view::StoryNodeFlagsView(node_ptr).word_10() & 1u) == 0) {
                    native::ovl_reset_pick_extra(P<void>(slot_extra_addr));
                }
                native::mem_copy_memory((s32)slot_extra_addr, (s32)dst, 8);
            }
        } else if ((levels & 0xFF00u) != 0u) {
            u8 first_val = *P<u8>(nm::addr::story_level_first_extras + first_idx);
            u8 health_val = *P<u8>(nm::addr::story_level_part_healths + health_idx);
            auto dst_view = nm::view::SlotExtrasView(slot_extra_addr);
            dst_view.spirit_rate() = static_cast<s8>(first_val);
            dst_view.stat_1() = static_cast<s8>(health_val);
            dst_view.stat_2() = static_cast<s8>(health_val);
            dst_view.stat_3() = static_cast<s8>(health_val);
            dst_view.stat_4() = static_cast<s8>(health_val);
            dst_view.stat_5() = static_cast<s8>(health_val);
            dst_view.flags_6() = 0;
            dst_view.flags_7() = 0;
        } else if (player >= 0) {
            u32 src = nm::addr::story_champion_slot_extras + (u32)(player * 8);
            native::mem_copy_memory((s32)src, (s32)slot_extra_addr, 8);
        } else {
            native::ovl_reset_pick_extra(P<void>(slot_extra_addr));
        }
    }
}

// func_80128274 (build_move_choice_row)
// Builds one row of the move choice list: background picture chosen by which move file the
// move belongs to, plus its name text. Returns 1 if the move's unlock state is 1.
s32 lkd_build_move_choice_row(s32 widget, s32 row) {
    u8 move_name[0x50] = {};
    s32 file_val_32 = 0;
    s32 idx_val_32 = 0;

    s32 n = native::wh_move_choice_at(row);
    lkd_move_list_entry_name_host(move_name, sizeof(move_name), n, P<s16>(nm::addr::move_slot_file_ids));

    s32 move_in_files = lkd_find_move_in_files_host(n, P<s16>(nm::addr::move_slot_file_ids), file_val_32, idx_val_32);

    s32 positive_count = 0;
    for (s32 i = 0; i < 5; ++i) {
        if (*P<s16>(nm::addr::move_slot_file_ids + (u32)(i * 2)) > 0) {
            positive_count += 1;
        }
    }

    s32 file_0_is_zero = (nm::move_slot_file_ids() == 0) ? 1 : 0;
    s32 adjusted = move_in_files - file_0_is_zero;
    s32 picture_file;
    s32 palette_file;
    if (adjusted >= 0) {
        s32 tier = (adjusted + 4) - positive_count;
        switch (tier) {
        case 0:
            picture_file = 0x4A1E;
            palette_file = 0x4A1D;
            break;
        case 1:
            picture_file = 0x4A20;
            palette_file = 0x4A1F;
            break;
        case 2:
            picture_file = 0x4A12;
            palette_file = 0x4A11;
            break;
        case 3:
            picture_file = 0x4A22;
            palette_file = 0x4A21;
            break;
        default:
            picture_file = 0x4A12;
            palette_file = 0x4A19;
            break;
        }
    } else {
        picture_file = 0x4A1E;
        palette_file = 0x4A1D;
    }

    native::gla_make_picture_widget(2, widget, 0, 0, 0x90, 0x10, picture_file, palette_file, -1, -1, 0);

    native::gwm_menu_widget_command(2, widget, 0xA, 0, 0, 0);

    s32 widget_plus_6 = widget + 6;
    native::gwm_make_text_widget_host(2, widget_plus_6, 0, -1, 0xA, 0xC, move_name, 0x85, widget, -1);

    native::gwm_menu_widget_command(2, widget_plus_6, 0xA, -0x64, 0, 0);

    s16 file_val = (s16)file_val_32;
    s16 idx_val = (s16)idx_val_32;
    s32 unlock_state = native::ovl_item_unlock_state(6, (s32)file_val, (s32)idx_val);
    return ((unlock_state & 0xFF) == 1) ? 1 : 0;
}

// func_800E6EBC (update_front_end_actors)
// Per-frame update of the front-end scene actors, dispatched on the front-end actor mode
// (intro, entrance, menu, editor, story scene). Also applies the screen tint and rotates
// the per-frame light request among the four actors.
void lkd_update_front_end_actors(void) {
    s16 r = nm::light_colour_red();
    s16 g = nm::light_colour_green();
    s16 b = nm::light_colour_blue();
    nm::actor_load_lock() = 0;
    native::ui_set_screen_tint((s32)r, (s32)g, (s32)b, 0xFF);

    u32 fe_actor_mode = nm::ref<u32>(nm::addr::front_end_actor_mode);
    switch (fe_actor_mode) {
    case 0u:
        native::agm_update_intro_actors();
        break;
    case 1u: {
        nm::actors_load_at_once() = 1;
        s32 active_n = 1;
        native::gwm_update_entrance_actor(0, nm::actor_modes(), nm::scene_cast_costumes());
        for (s32 a = 1; a < 4; ++a) {
            const s32 am = *P<s32>(nm::addr::actor_modes + (u32)(a * 4));
            if (am >= 0) {
                const s32 cost = *P<s32>(nm::addr::scene_cast_costumes + (u32)(a * 4));
                native::gwm_update_entrance_actor(a, am, cost);
                active_n = a + 1;
            }
        }
        native::hfs_place_other_entrance_actors(active_n);
        break;
    }
    case 2u: {
        s32 actor_mode = nm::actor_mode();
        nm::actors_load_at_once() = (actor_mode == -9 || actor_mode == -0xE) ? 0 : 1;
        for (s32 actor = 0; actor < 4; ++actor) {
            s32 mode = *P<s32>(nm::addr::actor_modes + (u32)(actor * 4));
            s32 costume = *P<s32>(nm::addr::scene_cast_costumes + (u32)(actor * 4));
            native::gwm_update_entrance_actor(actor, mode, costume);
        }
        break;
    }
    case 3u: {
        s32 actor_mode = nm::actor_mode();
        nm::actors_load_at_once() = (actor_mode == -0xD || actor_mode == -7) ? 1 : 0;
        for (s32 actor = 0; actor < 4; ++actor) {
            s32 mode = *P<s32>(nm::addr::actor_modes + (u32)(actor * 4));
            s32 costume = *P<s32>(nm::addr::scene_cast_costumes + (u32)(actor * 4));
            native::rom_update_menu_actor(actor, mode, costume);
        }
        break;
    }
    case 4u: {
        s32 actor_mode = nm::actor_mode();
        nm::actors_load_at_once() = (actor_mode == -0xD || actor_mode == -0x10) ? 1 : 0;
        for (s32 k = 0; k < 4; ++k) {
            native::ovl_update_editor_actor(k);
        }
        break;
    }
    case 5u:
        for (s32 i = 0; i < native::kStorySceneMaxSlots; ++i) {
            native::gam_update_story_scene_actor(i);
        }
        break;
    default:
        break;
    }

    s32 actor_0_mode = nm::actor_mode();
    const u32 light_mask = (fe_actor_mode == 5u) ? 7u : 3u;
    u32 actor_slot_addr = (u32)nm::ref<s32>(nm::addr::scene_actors) + (u32)((nm::front_end_frame_count() & light_mask) * 0x318u);
    nm::view::SceneActorView(actor_slot_addr).light_request() = 1;
    nm::actor_mode_last_frame() = actor_0_mode;
}

// func_800E6AB8 (step_actor_model_load)
// Staged model loader for one scene actor. While a load is counting down it runs one step
// per call; otherwise it checks whether the wanted superstar, costume or looks changed and,
// if so, rebuilds the model and starts a new countdown.
void lkd_step_actor_model_load(s32 actor) {
    s32 looks_changed = 0;
    s32 with_part3 = 1;
    u32 record = (u32)nm::ref<s32>(nm::addr::scene_actors) + (u32)(actor * 0x318);

    if (nm::actor_load_lock() != 0) {
        return;
    }

    // A load is in progress: run its next step (moveset, then two texture passes).
    if (nm::view::SceneActorView(record).load_countdown() != 0) {
        u32 countdown = static_cast<u16>(nm::view::SceneActorView(record).load_countdown());
        nm::actor_load_lock() = 1;
        s32 next_countdown = (s32)(countdown - 1u);
        nm::view::SceneActorView(record).load_countdown() = (s16)next_countdown;
        s32 step = (s32)(s16)next_countdown;
        if (step == 0) {
            native::wh_run_slot_load_step((s32)(s16)actor, 1);
        } else if (step == 1) {
            native::wh_run_slot_load_step((s32)(s16)actor, 0);
        } else if (step == 2) {
            native::maf_load_actor_moveset((s32)record);
        }
        if (nm::view::SceneActorView(record).load_countdown() == 0) {
            nm::view::SceneActorView(record).loaded_superstar() = static_cast<u16>(nm::view::SceneActorView(record).wanted_superstar());
        }
        return;
    }

    // Idle: take the newly requested superstar and flags, and see what changed.
    s32 actor_mode = nm::actor_mode();
    if (actor_mode == -0x13) {
        return;
    }

    u16 mode_val_26e = static_cast<u16>(nm::view::SceneActorView(record).mode_value_26e());
    nm::view::SceneActorView(record).wanted_superstar() = static_cast<u16>(nm::view::SceneActorView(record).mode_value_268());
    nm::view::SceneActorView(record).item_flags() = mode_val_26e;

    if (actor_mode < -0xC) {
        if (actor == 0 || nm::venue_mode() == 2u) {
            with_part3 = ((nm::editor_preview_flags() & 3) != 0) ? 1 : 0;
            looks_changed = nm_arg<s32>(native::tfs_actor_looks_changed((s32)record, with_part3));
        }
    } else if ((u32)(actor_mode + 2) < 2u || (u32)(actor_mode + 8) < 2u) {
        with_part3 = 0;
    }

    bool superstar_diff = (nm::view::SceneActorView(record).loaded_superstar() != nm::view::SceneActorView(record).wanted_superstar());
    bool costume_or_looks = (nm::view::SceneActorView(record).costume() != (s16)(nm::view::SceneActorView(record).item_flags() & 3u)) || (looks_changed != 0);
    bool show_req = ((nm::view::SceneActorView(record).show_request() & 1u) != 0u);

    // Something changed: fetch the looks, rebuild the model and start the load countdown.
    if (superstar_diff || costume_or_looks || show_req) {
        u16 item_flags = nm::view::SceneActorView(record).item_flags();
        s16 wanted_superstar = nm::view::SceneActorView(record).wanted_superstar();
        nm::view::SceneActorView(record).loaded_superstar() = 0xFFFFu;
        nm::view::SceneActorView(record).costume() = (s16)(item_flags & 3u);

        if (wanted_superstar >= 0) {
            if ((nm::view::SceneActorView(record).item_flags() & 0x4000u) != 0u) {
                native::eng_load_actor_looks_cleared((s32)record);
            } else {
                s32 actor_mode_2 = nm::actor_mode();
                if (actor_mode_2 == -0xC) {
                    native::misc_load_actor_looks_for_scene((s32)record);
                } else if (actor_mode_2 == -6) {
                    native::eng_load_actor_looks_b(P<void>(record));
                } else if (actor_mode_2 >= -0xC || (nm::view::SceneActorView(record).show_request() & 1u) != 0u) {
                    u16 show_request = nm::view::SceneActorView(record).show_request();
                    if ((show_request & 2u) == 0u) {
                        s16 ws = nm::view::SceneActorView(record).wanted_superstar();
                        s16 cost = nm::view::SceneActorView(record).costume();
                        nm::view::SceneActorView(record).show_request() = (u16)(show_request & 0xFFFEu);
                        s32 roster_rec = native::mn_superstar_roster_record((s32)ws, (s32)cost);
                        native::parts_unpack(roster_rec + 0x31, (s32)(record + 0x2AFu));
                        s16 ws2 = nm::view::SceneActorView(record).wanted_superstar();
                        s16 cost2 = nm::view::SceneActorView(record).costume();
                        nm::view::SceneActorView(record).wanted_size() = (u16)nm_arg<s32>(native::core_superstar_size((s32)ws2, (s32)cost2));
                    }
                }
            }
            native::qcs_copy_actor_looks((s32)record, with_part3);
            nm::state::on_rdram_write_range(record + 0x270u, 0x3Fu);
            nm::view::SceneActorView(record).built_size() = static_cast<u16>(nm::view::SceneActorView(record).wanted_size());
        }

        s32 actor_s16 = (s32)(s16)actor;
        nm::view::SceneActorView(record).draw_flags() = 0x80;
        native::skel_show(actor_s16, 0x80);
        if (nm::view::SceneActorView(record).wanted_superstar() >= 0) {
            const s32 wanted_id = static_cast<s32>(nm::view::SceneActorView(record).wanted_superstar());
            const s32 wanted_cos = static_cast<s32>(nm::view::SceneActorView(record).costume());
            // Update slot superstar & costume BEFORE building the model so ScopedPartOverrides,
            // parts_model_post_host (folder/HD/WWE '13 models), and Rice hi-res textures see the
            // new entrant instead of the previous entrant sharing scene actor slot 0.
            native::wh_set_slot_loaded_id(actor_s16, wanted_id);
            if (actor_s16 >= 0 && actor_s16 < 16) {
                *P<s8>(nm::addr::model_slot_costumes + static_cast<u32>(actor_s16)) = static_cast<s8>(wanted_cos);
            }
            native::gwm_set_match_object_model(actor_s16, actor_s16, -1, 0);
            s16 built_size = nm::view::SceneActorView(record).built_size();
            nm::model_build_area_change() = 0;
            native::gwm_build_model_from_looks(actor_s16, (s32)(record + 0x270u), (s32)built_size);
            nm::view::SceneActorView(record).load_countdown() = (nm::venue_mode() == 2u) ? (s16)2 : (s16)3;
        }
        // Attach entrance championship belt AFTER building the model so ssd_set_belt_model
        // reads the current entrant's freshly built model_slot_body_type.
        native::gam_set_actor_belt(actor);
    }
}

// func_80143390 (init_moves_page)
// Sets up the moves page of the editor: copies the edited moveset, recounts KO/blood moves
// and lays out the rows.
void lkd_init_moves_page(void) {
    u32 menu_row = static_cast<u32>(nm::move_page_rows());
    u32 dst = nm::ref<u32>(nm::addr::edited_moveset);
    u32 src = nm::ref<u32>(nm::addr::editor_moves);

    nm::view::MenuRowView(menu_row)[6u].flags() = (u16)(nm::view::MenuRowView(menu_row)[6u].flags() | 1u);
    nm::view::MenuRowView(menu_row)[8u].flags() = (u16)(nm::view::MenuRowView(menu_row)[8u].flags() | 1u);
    nm::view::MenuRowView(menu_row)[7u].flags() = (u16)(nm::view::MenuRowView(menu_row)[7u].flags() | 1u);

    for (s32 i = 0; i < 0xB0; ++i, src += 2u, dst += 2u) {
        *P<u16>(dst) = *P<u16>(src);
    }

    native::wrs_count_ko_blood_moves();
    u32 abilities = nm::ref<u32>(nm::addr::editor_abilities);
    native::ovl_build_slot_lists((u32)*P<u16>(abilities), (s32)nm::view::AbilitiesRecordView(abilities).word_c());

    // Opened on a specific move slot: show only the slot list, positioned on that slot.
    u16 moving_group = nm::view::MenuScreenView(nm::addr::moves_page_screen_record).moving();
    if (moving_group != 0u) {
        u32 row_at = menu_row;
        for (s32 j = 0; j < 6; ++j, row_at += 0x88u) {
            u32 def1 = static_cast<u32>(P<void>(nm::view::MenuRowView(row_at).def()).a);
            nm::view::MenuRowView(row_at).flags() = (u16)(nm::view::MenuRowView(row_at).flags() | 1u);
            u32 def2 = static_cast<u32>(P<void>(nm::view::MenuRowView(row_at).def()).a);
            nm::view::MenuRowView(row_at).x() = (f32)nm::view::MenuRowDefView(def1).x();
            nm::view::MenuRowView(row_at).y() = (f32)nm::view::MenuRowDefView(def2).y();
        }
        nm::view::MenuRowView(menu_row)[9u].flags() = (u16)(nm::view::MenuRowView(menu_row)[9u].flags() | 1u);
        nm::view::MenuRowView(menu_row)[10u].flags() = (u16)(nm::view::MenuRowView(menu_row)[10u].flags() | 1u);

        u32 row_7 = menu_row + 0x3B8u;
        nm::view::MenuRowView(row_7).label() = 0x5A00;
        nm::view::MenuRowView(row_7).kind_data() = 0x20;
        s32 slot_count_raw = native::wrs_list_group_slots(0x20);
        nm::view::MenuRowView(row_7).list_count() = (s16)slot_count_raw;
        s32 slot_count = (s32)(s16)slot_count_raw;

        s32 k = 0;
        if (slot_count > 0) {
            u16 target_slot = (u16)(nm::view::MenuScreenView(nm::addr::moves_page_screen_record).moving() & 0x3FFFu);
            u32 group_slot_at = nm::ref<u32>(nm::addr::group_slots);
            while (k < slot_count) {
                if (*P<u8>(group_slot_at) == target_slot) {
                    break;
                }
                k += 1;
                group_slot_at += 1u;
            }
        }
        s32 pos = (k < (s32)nm::view::MenuRowView(row_7).list_count()) ? k : 0;
        native::menu_set_list_row_position((s32)row_7, 6, pos);

        u32 def3 = static_cast<u32>(P<void>(nm::view::MenuRowView(row_7).def()).a);
        nm::view::MenuRowView(row_7).flags() = (u16)(nm::view::MenuRowView(row_7).flags() & 0xFFDCu);
        u32 def4 = static_cast<u32>(P<void>(nm::view::MenuRowView(row_7).def()).a);
        nm::view::MenuRowView(row_7).x() = (f32)nm::view::MenuRowDefView(def3).x();
        u32 def5 = static_cast<u32>(P<void>(nm::view::MenuRowView(row_7).def()).a);
        nm::view::MenuRowView(row_7).y() = (f32)nm::view::MenuRowDefView(def4).y();
        nm::view::MenuRowView(row_7).word_5c() = nm::view::MenuRowDefView(def5).word_4();
        nm::moves_page_cursor() = 7;
        return;
    }

    // Normal entry: show the six category rows and the exit row(s).
    u32 row_at = menu_row;
    for (s32 j = 0; j < 6; ++j, row_at += 0x88u) {
        u32 def6 = static_cast<u32>(P<void>(nm::view::MenuRowView(row_at).def()).a);
        nm::view::MenuRowView(row_at).flags() = (u16)(nm::view::MenuRowView(row_at).flags() & 0xFFFCu);
        u32 def7 = static_cast<u32>(P<void>(nm::view::MenuRowView(row_at).def()).a);
        nm::view::MenuRowView(row_at).x() = (f32)nm::view::MenuRowDefView(def6).x();
        nm::view::MenuRowView(row_at).y() = (f32)nm::view::MenuRowDefView(def7).y();
    }

    nm::moves_page_cursor() = 0;
    nm::view::MenuRowView(menu_row)[9u].flags() = (u16)(nm::view::MenuRowView(menu_row)[9u].flags() & 0xFFF0u);
    if (native::menu_cursor_pick_not_edit_buffer() != 0) {
        u32 def9 = static_cast<u32>(P<void>(nm::view::MenuRowView(nm::view::MenuRowView(menu_row)[9u].addr()).def()).a);
        u32 def10 = static_cast<u32>(P<void>(nm::view::MenuRowView(nm::view::MenuRowView(menu_row)[10u].addr()).def()).a);
        nm::view::MenuRowView(nm::view::MenuRowView(menu_row)[9u].addr()).label() = 0x63F;
        s32 x9 = *P<s16>(def9);
        s32 x10 = *P<s16>(def10);
        nm::view::MenuRowView(menu_row)[10u].flags() = (u16)(nm::view::MenuRowView(menu_row)[10u].flags() | 1u);
        nm::view::MenuRowView(menu_row)[9u].x() = (f32)((x9 + x10) / 2);
        return;
    }

    u32 def9 = static_cast<u32>(P<void>(nm::view::MenuRowView(nm::view::MenuRowView(menu_row)[9u].addr()).def()).a);
    nm::view::MenuRowView(nm::view::MenuRowView(menu_row)[9u].addr()).label() = 0x642;
    s32 x9 = *P<s16>(def9);
    nm::view::MenuRowView(menu_row)[10u].flags() = (u16)(nm::view::MenuRowView(menu_row)[10u].flags() & 0xFFF0u);
    nm::view::MenuRowView(menu_row)[9u].x() = (f32)x9;
}

// func_80015540 (place_slot_ground_parts)
// Places the ground-hugging extra parts of a model slot (such as feet shadows): each is
// stretched and turned from its bone toward a ground point and set at ring or floor height.
// Parts with no kind, or on an unloaded slot, are hidden.
void lkd_place_slot_ground_parts(s32 bones, s32 slot, f32 ring_y, f32 floor_y) {
    f32 target_x = 0.0f;
    f32 target_z = 0.0f;

    u32 part = (u32)bones + 0xDCu;
    s32 slot_s16 = (s32)(s16)slot;
    s32 slot_offset = slot_s16 * 0xB24;
    s32 record_at = slot_offset + 0x7C;
    u32 extra_bone = nm::addr::model_slot_extra_part_bones + (u32)(slot_s16 * 0x1810);

    for (u32 i = 1u; i < 0x14u; ++i) {
        u8 kind = *P<u8>(nm::addr::extra_part_kinds + i);
        if (kind != 0u && *P<u8>(nm::addr::model_slot_loaded + (u32)slot_s16) != 0u) {
            // Find the ground point this part reaches toward, by part kind.
            switch (kind) {
            case 1u: {
                s32 x = *P<s32>(nm::addr::slot_bone_max_x + (u32)record_at);
                s32 y = *P<s32>(nm::addr::slot_bone_centre_y + (u32)record_at);
                s32 z = *P<s32>(nm::addr::slot_bone_centre_z + (u32)record_at);
                f32 unused_y = 0.0f;
                native::math_mtx_transform_point_out(P<void>(extra_bone + 0x5Cu), nm_arg<f32>(x), nm_arg<f32>(y), nm_arg<f32>(z), target_x, unused_y, target_z);
                target_x = -target_x;
                break;
            }
            case 2u: {
                f32 pz = *P<f32>(nm::addr::slot_bone_second_place_z + (u32)record_at);
                target_x = *P<f32>(nm::addr::slot_bone_second_place_x + (u32)record_at);
                target_z = pz;
                break;
            }
            case 3u: {
                s32 x = *P<s32>(nm::addr::slot_bone_centre_x + (u32)record_at);
                s32 y = *P<s32>(nm::addr::slot_bone_centre_y + (u32)record_at);
                s32 z = *P<s32>(nm::addr::slot_bone_max_z + (u32)record_at);
                f32 unused_y = 0.0f;
                native::math_mtx_transform_point_out(P<void>(extra_bone + 0x5Cu), nm_arg<f32>(x), nm_arg<f32>(y), nm_arg<f32>(z), target_x, unused_y, target_z);
                target_x = -target_x;
                break;
            }
            case 4u: {
                f32 pz = *P<f32>(nm::addr::slot_bone_3_second_place_z + (u32)slot_offset);
                target_x = *P<f32>(nm::addr::slot_bone_3_second_place_x + (u32)slot_offset);
                target_z = pz;
                break;
            }
            default:
                break;
            }

            // Direction and length from the bone to that point give the turn and stretch.
            f32 world_z = *P<f32>(nm::addr::model_bone_world_z + (u32)record_at);
            f32 world_x = *P<f32>(nm::addr::model_bone_world_x + (u32)record_at);
            f32 dz = target_z - world_z;
            f32 dx = target_x - world_x;
            target_z = dz;
            target_x = dx;

            f32 angle = native::math_atan2f(dz, dx);
            f32 angle_deg = (f32)((f64)angle * (nm::f64_180_over_pi()));
            f32 root = native::math_sqrtf(static_cast<f32>((dx * dx) + (dz * dz)));
            f32 stretch_f = root * (*P<f32>(nm::addr::extra_part_stretch_factors + i * 4u));
            s32 stretch_raw;
            if (stretch_f >= 2.1474836e9f) {
                stretch_raw = LIFT_TRUNC_W_S(stretch_f - 2.1474836e9f) | (s32)0x80000000u;
            } else {
                stretch_raw = LIFT_TRUNC_W_S(stretch_f);
            }

            u32 min_stretch = *P<u8>(nm::addr::extra_part_min_stretch + i);
            s32 stretch = stretch_raw;
            if ((u32)(stretch & 0xFF) < min_stretch) {
                stretch = (s32)min_stretch;
            }

            // Pick ring height or floor height depending on venue and position.
            u8 venue_mode = nm::venue_mode();
            f32 target_y;
            if (venue_mode == 1u) {
                s32 inside = native::phys_inside_area_bounds(*P<f32>(nm::addr::model_bone_world_x + (u32)record_at), *P<f32>(nm::addr::model_bone_world_z + (u32)record_at));
                target_y = ring_y;
                if ((inside << 0x10) == 0) {
                    if (native::floor_zone_at(*P<f32>(nm::addr::model_bone_world_x + (u32)record_at),
                            *P<f32>(nm::addr::model_bone_world_z + (u32)record_at),
                            P<s32>(0)) == 0.0f) {
                        target_y = floor_y;
                    }
                }
            } else if (venue_mode == 2u) {
                target_y = floor_y;
                s32 inside = native::phys_inside_area_bounds(*P<f32>(nm::addr::model_bone_world_x + (u32)record_at), *P<f32>(nm::addr::model_bone_world_z + (u32)record_at));
                if ((inside << 0x10) != 0) {
                    target_y = ring_y;
                }
            } else {
                target_y = floor_y;
                s32 inside = native::phys_inside_area_bounds(*P<f32>(nm::addr::model_bone_world_x + (u32)record_at), *P<f32>(nm::addr::model_bone_world_z + (u32)record_at));
                if ((inside << 0x10) != 0 && (ring_y - 20.0f) <= *P<f32>(nm::addr::model_bone_world_y + (u32)record_at)) {
                    target_y = ring_y;
                }
            }

            // Build scale * rotation and place it under the bone.
            f64 scale_unit = nm::f64_0p015625();
            nm::view::ModelPartView(part).commands_b() = nm::view::ModelPartView(extra_bone).commands_b();
            f32 sx = (f32)((f64)(f32)(stretch & 0xFF) * scale_unit);
            f32 sz = (f32)((f64)(f32)(*P<u8>(nm::addr::extra_part_min_stretch + i)) * scale_unit);
            f32 scale_mtx[4][4];
            f32 turn_mtx[4][4];
            native::math_mtx_scale_native(scale_mtx, sx, 1.0f, sz);
            native::awa_make_rotation_y_native(turn_mtx, angle_deg);

            u32 dst_mat = part + 0x1Cu;
            native::math_mtx_write_f(dst_mat, turn_mtx);
            native::math_mtx_mul_f_to_rdram(scale_mtx, dst_mat, dst_mat);
            f32 neg_x = -(*P<f32>(nm::addr::model_bone_world_x + (u32)record_at));
            native::math_mtx_set_translation((s32)dst_mat, __builtin_bit_cast(s32, neg_x), __builtin_bit_cast(s32, target_y), *P<s32>(nm::addr::model_bone_world_z + (u32)record_at));
        } else {
            nm::view::ModelPartView(part).commands_b() = (u8)(nm::view::ModelPartView(part).commands_b() | 0x80u);
        }

        part += 0xDCu;
        record_at += 0x7C;
        extra_bone += 0xDCu;
    }
}

// func_800ED28C (start_new_story)
// Starts a new story for the chosen belt with the first pick as the hero. Works out
// whether he already holds the belt (a defence) or must face the holder or a rival, then
// enters the first story node. Returns the story chart screen (0x17).
s32 lkd_start_new_story(void) {
    native::nameplate_font(6);
    if (nm::story_phase() == 0xBu) {
        native::ssd_set_story_phase(0xB);
        return 0x17;
    }

    // Reset story progress and cast.
    u8 belt = nm::story_belt();
    nm::story_chapter() = 1u;
    nm::story_money() = 0;
    nm::story_retries_used() = 0u;
    nm::story_championship() = belt;

    u32 entry_at = nm::addr::story_phase + 0x16u;
    for (s32 i = 0; i < 8; ++i, entry_at += 2u) {
        *P<s8>(nm::addr::story_cast_costumes + (u32)i) = 0;
        *P<s16>(entry_at) = 0;
    }

    // The first pick is the hero; tag and belt-6 stories also get a partner.
    u16 pick0 = nm::select_picks();
    u8 pick0_costume = nm::select_pick_costume();
    u8 champ_kind = nm::story_championship();
    nm::story_champion() = pick0;
    nm::story_cast_costumes() = pick0_costume;

    if (champ_kind == 1u) {
        u8 p1_costume = nm::select_pick_costume_1();
        nm::story_partner() = nm::select_pick_1();
        nm::story_partner_costume() = p1_costume;
    } else if (champ_kind == 6u) {
        s32 sub = static_cast<s32>(native::tfs_story_substitute_superstar(((s32)pick0 & 0xFFF) | ((s32)pick0_costume << 0xC), 0)) & 0xFFFF;
        nm::story_partner() = (u16)(sub & 0xFFF);
        nm::story_partner_costume() = (u8)((sub >> 0xC) & 3);
    }

    native::ovl_reset_pick_extra(P<void>(nm::addr::story_champion_slot_extras));
    native::ovl_reset_pick_extra(P<void>(nm::addr::story_champion_slot_extras_1));

    // Decide between a title defence and a challenge, and find the opposing side.
    u8 ck = nm::story_championship();
    u32 first_node;
    if (ck < 7u) {
        s32 holder = native::tfs_cleared_title_holder((s32)ck);
        bool is_defence = false;
        if (nm::story_championship() == 1u) {
            u16 hero = nm::story_champion();
            if ((holder & 0xFFF) == (s32)hero) {
                is_defence = true;
            } else {
                if ((holder & 0xFFF) == (s32)nm::story_partner()) {
                    holder = ((s32)hero & 0xFFF) | ((s32)nm::story_cast_costumes() << 0xC);
                } else {
                    holder = native::tfs_cleared_title_holder(7);
                    if ((holder & 0xFFF) == (s32)nm::story_partner()) {
                        holder = ((s32)nm::story_champion() & 0xFFF) | ((s32)nm::story_cast_costumes() << 0xC);
                    }
                }
                is_defence = ((holder & 0xFFF) == (s32)nm::story_champion());
            }
        } else {
            is_defence = ((holder & 0xFFF) == (s32)nm::story_champion());
        }

        if (is_defence) {
            u8 hero_cost = nm::story_cast_costumes();
            u16 partner = nm::story_partner();
            u8 partner_cost = nm::story_partner_costume();
            u8 ck_def = nm::story_championship();
            nm::story_participant() = nm::story_champion();
            nm::story_participant_costume() = hero_cost;
            nm::story_partner_participant() = partner;
            nm::story_partner_participant_costume() = partner_cost;
            first_node = native::story_active_direct()
                ? static_cast<u32>(native::story_first_node_for_belt(static_cast<s32>(ck_def)))
                : static_cast<u32>(*P<u16>(nm::addr::story_championship_defence_nodes + (u32)ck_def * 0x1Cu));
        } else {
            s32 partner_packed = 0;
            s32 holder2 = native::tfs_cleared_title_holder((s32)nm::story_championship());
            if (holder2 != 0) {
                u8 ck2 = nm::story_championship();
                if (ck2 == 1u) {
                    partner_packed = native::tfs_cleared_title_holder(7);
                } else if (ck2 == 6u) {
                    partner_packed = static_cast<s32>(native::tfs_story_substitute_superstar(holder2, 0)) & 0xFFFF;
                }
            } else {
                s32 challenger = static_cast<s32>(native::hooks_story_rival((s32)nm::story_championship()));
                u8 ck2 = nm::story_championship();
                holder2 = challenger & 0xFFFF;
                if (ck2 == 1u) {
                    partner_packed = static_cast<s32>(native::hooks_story_rival(7)) & 0xFFFF;
                } else if (ck2 == 6u) {
                    partner_packed = static_cast<s32>(native::tfs_story_substitute_superstar(holder2, 0)) & 0xFFFF;
                }
            }

            nm::story_participant() = (u16)(holder2 & 0xFFF);
            nm::story_participant_costume() = (u8)((holder2 >> 0xC) & 3);
            if (partner_packed != 0) {
                nm::story_partner_participant() = (u16)(partner_packed & 0xFFF);
                nm::story_partner_participant_costume() = (u8)((partner_packed >> 0xC) & 3);
            }
            first_node = native::story_first_node_for_belt((s32)nm::story_championship());
        }
    } else {
        first_node = native::story_first_node_for_belt((s32)ck);
    }

    // Enter the first node and rebuild the chart.
    native::story_set_node((s32)first_node);
    native::ssd_set_story_phase(2);
    native::mem_zero_bytes((s32)nm::addr::story_chapter_men, 0x64);

    for (s32 k = 0; k < 10; ++k) {
        *P<s8>(nm::addr::story_chart_links_9 - (u32)k) = (s8)0xFF;
    }
    native::caa_build_story_chart();
    return 0x17;
}

// func_8013B5F8 (layout_title_page_rows)
// Lays out the title (belt) select rows: one per title that suits the match type, greyed
// out when locked or unavailable in this context, with the cursor on the remembered title.
// Returns 0xC when there are rows to show, otherwise `arg0`.
s32 lkd_layout_title_page_rows(s32 arg0) {
    s32 selected_title = 0;
    if (native::ovl_menu_context() == 7) {
        return arg0;
    }

    native::gea_load_titles_from_save();
    native::belts_sync_to_save_store();
    const u32 rows_base = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::menu_records)[12].rows()).a);
    u32 table_addr = nm::addr::pak_page_step;
    const bool is_tag_match = (nm::match_type() & 2) != 0;
    const bool is_large_tag = is_tag_match && native::menus_is_large_tag_match();
    const s32 ctx_now = native::ovl_menu_context();

    std::vector<native::TitlePageEntry> entries;
    entries.reserve(24);
    u32 imported_style_addr = 0u;

    // 1. Stock WWF No Mercy title table (None + singles or tag titles filtered by match type).
    do {
        u16 label_val = *P<u16>(table_addr);
        const u32 style_addr = nm::addr::menu_row_styles + (u32)nm::view::TitleTableEntryView(table_addr).w2() * 0xCu;
        if (label_val != 0x850Fu && imported_style_addr == 0u) {
            imported_style_addr = style_addr;
        }
        bool include_row = false;
        if (table_addr == nm::addr::pak_page_step) {
            include_row = true;
        } else if (is_tag_match) {
            include_row = !is_large_tag && (label_val == 0x8511u);
        } else {
            include_row = (label_val != 0x8511u);
        }

        if (include_row) {
            native::TitlePageEntry e;
            e.label = label_val;
            e.style_addr = style_addr;
            if (label_val == 0x850Fu) {
                e.title_idx = -1;
                e.locked = false;
            } else {
                u16 title_idx = nm::view::TitleTableEntryView(table_addr).w4();
                s16 title_idx_s16 = nm::view::TitleTableEntryView(table_addr).w4_s();
                e.title_idx = static_cast<s32>(title_idx_s16);
                s32 unlock_state = native::ovl_item_unlock_state(8, (s32)title_idx_s16, 0);
                if ((unlock_state & 0xFF) != 0) {
                    u32 title_off = (u32)title_idx * 0x34u;
                    if (nm::view::TitleRecordView(kAddrTitles + title_off).state_s() != 0) {
                        e.locked = !(ctx_now == 3 && (nm::view::TitleRecordView(kAddrTitles + title_off).state() & 1u) != 0u);
                    } else if (ctx_now == 2) {
                        u8 card_count = nm::card_match_count();
                        u32 card_at = nm::addr::card_entries;
                        e.locked = false;
                        for (s32 j = 0; j < (s32)card_count; ++j, card_at += 0x22u) {
                            if (nm::view::PresetRecordView(card_at).title_slot() == (s32)title_idx) {
                                e.locked = true;
                                break;
                            }
                        }
                    } else {
                        e.locked = false;
                    }
                } else {
                    e.locked = true;
                }
            }
            entries.push_back(e);
        }
        table_addr += 6u;
    } while ((s32)table_addr < (s32)nm::addr::keyboard_blank_char);

    if (imported_style_addr == 0u) {
        imported_style_addr = nm::addr::menu_row_styles;
    }

    // 2. Imported AKI championships (WCW / VPW), filtered by singles vs. tag match type.
    const auto& imported = native::belts_imported_list();
    for (size_t i = 0; i < imported.size() && i < 32u; ++i) {
        const auto& b = imported[i];
        if (b.is_tag != is_tag_match) continue;
        if (is_large_tag && b.is_tag) continue;
        native::TitlePageEntry e;
        e.label = static_cast<u16>(native::kImportedBeltLabelBase + static_cast<u16>(i));
        e.style_addr = imported_style_addr;
        e.title_idx = native::kImportedBeltBase + static_cast<s32>(i);
        e.locked = false;
        if (ctx_now == 2) {
            u8 card_count = nm::card_match_count();
            u32 card_at = nm::addr::card_entries;
            for (s32 j = 0; j < (s32)card_count; ++j, card_at += 0x22u) {
                if (nm::view::PresetRecordView(card_at).title_slot() == e.title_idx) {
                    e.locked = true;
                    break;
                }
            }
        }
        entries.push_back(e);
    }

    // Choose the title to start on and compute the visible 8-row window + cursor.
    if (is_large_tag) {
        selected_title = -1;
        nm::title_on_the_line() = -1;
        nm::remembered_title() = -1;
        native::belts_sync_active_from_title_index(-1);
    } else if (ctx_now == 2) {
        selected_title = nm::remembered_title();
    } else {
        s32 rem = nm::remembered_title();
        if (rem >= 0) {
            selected_title = rem;
        } else {
            s32 setting_title = *P<s8>(nm::ref<u32>(nm::addr::match_type_settings) + 1u);
            selected_title = (setting_title >= 0) ? setting_title : -1;
        }
    }

    int target_pos = 0;
    if (selected_title >= 0) {
        for (int i = 0; i < static_cast<int>(entries.size()); ++i) {
            if (entries[static_cast<size_t>(i)].title_idx == selected_title) {
                target_pos = i;
                break;
            }
        }
    }
    if (target_pos >= static_cast<int>(entries.size()) || entries[static_cast<size_t>(target_pos)].locked) {
        target_pos = 0;
    }

    const int max_scroll = std::max(0, static_cast<int>(entries.size()) - 8);
    int initial_scroll = 0;
    if (target_pos >= 8) {
        initial_scroll = std::min(target_pos - 7, max_scroll);
    }
    const int initial_cursor = std::clamp(target_pos - initial_scroll, 0, 7);

    native::belts_title_page_set_entries(std::move(entries), initial_scroll);
    const bool has_rows = native::belts_title_page_apply_window(rows_base, initial_scroll);
    nm::view::MenuScreenView(nm::addr::menu_records)[12].cursor() = static_cast<s16>(initial_cursor);

    return has_rows ? 0xC : arg0;
}

// func_8001BDDC (update_arena)
// Per-frame arena update: ring bounce, visibility of ring-side pieces and crowd rows,
// cage shake, then world matrices and the arena's own animated parts.
void lkd_update_arena(void) {
    u32 wrestler_count = static_cast<u32>(nm_slot_count());

    // Ring bounce: ease toward the target, then rebound at 30% until it dies out.
    f64 threshold_0p1 = nm::f64_0p1();
    f32 diff = nm::ring_bounce_target() - nm::ring_bounce_current();
    f32 magnitude = native::math_fabsf(diff);
    s32 crowd_alpha = 0xFF;

    if (threshold_0p1 < (f64)magnitude) {
        nm::ring_bounce_current() = nm::ring_bounce_current() + nm::ring_bounce_step();
    } else {
        f32 bounced = (f32)(-((f64)(nm::ring_bounce_target()) * (nm::f64_0p3())));
        nm::ring_bounce_target() = bounced;
        f32 magnitude_2 = native::math_fabsf(bounced);
        if ((f64)magnitude_2 < threshold_0p1) {
            nm::ring_bounce_target() = 0.0f;
            nm::ring_bounce_current() = 0.0f;
            nm::ring_bounce_step() = 0.0f;
        } else {
            f32 new_diff = nm::ring_bounce_target() - nm::ring_bounce_current();
            nm::ring_bounce_step() = (f32)((f64)new_diff * (nm::f64_0p16666666666666666()));
        }
    }

    // Demote ring-side pieces that are far behind the ring in depth.
    if (nm::arena_area() != 0x1E) {
        if ((nm::arena_ring_bone_3_hidden() & 0x80u) == 0u) {
            f64 dist_400 = nm::f64_400();
            for (u32 idx = 0u; idx < 0xAu; ++idx) {
                f32 ring_depth = *P<f32>(nm::ref<u32>(nm::addr::ring_object) + 0x20u);
                u32 byte_off = (idx + 3u) * 0xDCu;
                u32 entry_obj = *P<u32>(nm::addr::ring_object + byte_off);
                f32 entry_depth = nm::view::DrawObjectView(entry_obj).float_20();
                if ((f64)entry_depth < ((f64)ring_depth - dist_400)) {
                    *P<s8>(nm::addr::arena_stage_hidden + byte_off) = 5;
                    nm::view::DrawObjectView(entry_obj).depth_bias() = 500.0f;
                    *P<s32>(*P<u32>(nm::addr::ring_object + byte_off)) = 0;
                } else {
                    *P<s8>(nm::addr::arena_stage_hidden + byte_off) = 0;
                    nm::view::DrawObjectView(entry_obj).depth_bias() = 25000.0f;
                    *P<s32>(*P<u32>(nm::addr::ring_object + byte_off)) = 1;
                }
            }
            if ((nm::match_flags() & 0x100000) != 0 && nm::venue_mode() == 3u) {
                nm::arena_extra_piece_hidden() = (u8)(nm::arena_extra_piece_hidden() | 0x80u);
            }
        }
    }

    native::math_mtx_set_translation((s32)nm::addr::arena_ring_bone_matrix, 0, __builtin_bit_cast(s32, static_cast<f32>(nm::ring_bounce_current())), 0);
    native::gameplay_scene_world_matrices((s32)kAddrArenaRingBones);

    // Crowd/stage visibility from camera distance, or from climb height in a cage match.
    if (nm::arena_stage_objects_pool() != 0) {
        nm::Vec3f eye = native::cam_read_eye_native();
        f32 cam_x = eye.x;
        f32 cam_z = eye.z;
        f32 cam_dist = native::math_sqrtf(static_cast<f32>((cam_x * cam_x) + (cam_z * cam_z)));
        u8 venue_mode = nm::venue_mode();
        f32 visibility = cam_dist;

        if (venue_mode == 1u) {
            s32 cage_state = native::sls_cage_wall_climber_in_quadrant_2();
            if (cage_state == 2) {
                *P<s32>(nm::addr::arena_venue_mode) = (s32)venue_mode;
            }
            if (*P<s32>(nm::addr::arena_venue_mode) != 0 || cage_state != 0) {
                f32 max_y = 0.0f;
                s32 w_idx = 0;
                do {
                    f32 wy = *P<f32>(nm::addr::wrestler_place_y + (u32)((w_idx & 0xFFFF) * 0xB24));
                    if (max_y < wy) {
                        max_y = wy;
                    }
                    w_idx += 1;
                } while ((u32)(w_idx & 0xFFFF) < wrestler_count);

                f32 rel_y = max_y - 100.0f;
                f32 ratio = rel_y * 0.0033333334f;
                f64 ratio_d = (f64)ratio;
                visibility = ratio;
                if (LIFT_BRANCH(ratio_d < 0.0)) {
                    visibility = 0.0f;
                } else if (nm::f64_1_5() < ratio_d) {
                    visibility = 1.0f;
                }
                if (*P<s32>(nm::addr::arena_venue_mode) == 0) {
                    f32 alpha_f = visibility * 255.0f;
                    if (alpha_f >= 2.1474836e9f) {
                        crowd_alpha = LIFT_TRUNC_W_S(alpha_f - 2.1474836e9f) | (s32)0x80000000u;
                    } else {
                        crowd_alpha = LIFT_TRUNC_W_S(alpha_f);
                    }
                }
            } else {
                visibility = 0.0f;
            }
        } else if (cam_dist < 600.0f) {
            visibility = 0.0f;
        }

    // Cage shake: jitter the stage bones while anyone is on the cage wall.
        s16 shake_frames = nm::arena_shake_frames();
        s32 shake_delta = 0;
        nm::arena_shake_offset() = 0;
        if (shake_frames != 0) {
            shake_delta = (((s32)shake_frames & 2) * 2) - 2;
            f32 shake_f = (f32)(s32)(s8)shake_delta;
            u32 bone_at = nm::addr::stage_set_bones;
            u32 mat_at = nm::addr::stage_set_bone_matrix;
            for (u32 b = 0u; b < 7u; ++b) {
                bone_at += 0xDCu;
                native::math_mtx_set_translation((s32)mat_at, 0, __builtin_bit_cast(s32, shake_f), 0);
                mat_at = bone_at + 0x1Cu;
            }
            nm::arena_shake_frames() = (s16)((u16)nm::arena_shake_frames() - 1u);
            u32 mask = (u32)native::phys_slots_on_cage_wall_mask();
            nm::audio_active_mask() = (u16)mask;
            if ((mask & 1u) != 0u) {
                nm::audio_active_mask() = 1u;
            } else if ((mask & 2u) != 0u) {
                nm::audio_active_mask() = 2u;
            }
            if (nm::audio_active_mask() != 0u) {
                nm::arena_shake_offset() = (s16)(s32)(s8)shake_delta;
            }
        }

    // Hide the crowd rows or raise them toward the target level.
        s32 target_alpha = crowd_alpha & 0xFF;
        if (visibility == 0.0f) {
            u8 hidden = nm::arena_crowd_bone_hidden();
            nm::crowd_lift_a() = 0u;
            nm::arena_crowd_bone_hidden() = (u8)(hidden | 0x80u);
        } else {
            u8 cur_lift_a = nm::crowd_lift_a();
            s32 cur_lift_low = (s32)cur_lift_a;
            if (target_alpha != cur_lift_low || (s32)(s8)shake_delta != (s32)nm::crowd_lift_b()) {
                u8 vm2 = nm::venue_mode();
                nm::arena_crowd_bone_hidden() = (u8)(nm::arena_crowd_bone_hidden() & 0x7Fu);
                if (vm2 != 3u && (cur_lift_low + 8) < target_alpha) {
                    crowd_alpha = cur_lift_low + 8;
                }
                s8 lift_b = nm::crowd_lift_b();
                native::awa_lift_crowd_rows((s32)nm::addr::arena_stage_set_parts_group, crowd_alpha & 0xFF, (s32)lift_b);
                nm::crowd_lift_a() = (u8)crowd_alpha;
                nm::crowd_lift_b() = (s8)shake_delta;
            }
        }
    }

    // Rebuild matrices and run the arena's screens, stage set, table and light flares.
    if (nm::arena_area() != 0x1E) {
        if ((nm::match_flags() & 0x10000) != 0) {
            native::gameplay_scene_world_matrices((s32)nm::addr::stage_set_bones);
            native::gameplay_scene_world_matrices((s32)nm::addr::arena_crowd_bone);
        }
        if ((nm::match_flags() & 0x100000) != 0) {
            native::gameplay_scene_world_matrices((s32)nm::addr::arena_extra_piece_bone);
        }
        native::awa_animate_arena_screens();
        native::wh_draw_stage_set();
        native::table_frame();
        if (nm::venue_mode() != 3u) {
            native::arena_light_flares_draw();
        }
    }

    nm::arena_frame_count() = nm::arena_frame_count() + 1u;
}

// func_8013CDC0 (data_page_action)
// Handles an action on the data page (edit wrestlers / titles): opening lists, picking,
// copying or swapping entries, backing out, and leaving with or without saving.
// Returns the next page step (0xD to stay, 0x200 to leave) or an editor screen.
s32 lkd_data_page_action(s32 action) {
    u32 page_rows = static_cast<u32>(nm::data_page_rows());
    u16 row4_kind = nm::view::MenuRowView(page_rows)[4u].kind_data();
    u16 row_label = nm::view::MenuRowView(page_rows + (u32)row4_kind * 0x88u).label();

    // Shared endings: stay on the page, or leave it with a sound.
    auto finish_stay = [&](s32 act) -> s32 {
        if ((act ^ 7) != 0) {
            lkd_pop_screen_history();
        }
        return 0xD;
    };

    auto finish_exit = [&](s32 sound) -> s32 {
        lkd_pop_screen_history();
        nm::menu_sound() = sound;
        return 0x200;
    };

    // Opens the grid for the row under the cursor and resets its cursor state.
    auto enter_sub_action = [&]() -> s32 {
        u32 rows_9 = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::data_page_screen_record).rows()).a);
        u16 cursor_u16 = nm::view::ScreenRecordView(nm::addr::data_page_screen_record).field_4_u();
        nm::view::MenuRowView(rows_9)[4u].kind_data() = cursor_u16;

        s16 cursor_s16 = nm::view::ScreenRecordView(nm::addr::data_page_screen_record).field_4();
        u32 rows_base = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::data_page_screen_record).rows()).a);
        u16 active_label = nm::view::MenuRowView(rows_base)[cursor_s16].label();

        for (s32 j = 0; j < 3; ++j) {
            u32 flag_addr = page_rows + (u32)j * 0x88u + 0x4Au;
            *P<u16>(flag_addr) = (u16)(*P<u16>(flag_addr) | 2u);
        }

        u16 moving = nm::view::MenuScreenView(nm::addr::data_page_screen_record).moving();
        s32 label_not_edit = (active_label != 0x631u) ? 1 : 0;
        nm::page_word_b() = 0;
        nm::page_word_a() = 0;
        nm::keyboard_mode() = -1;
        nm::field_label() = -1;

        if (((moving ^ 1u) & 1u) != 0u && label_not_edit != 0) {
            nm::page_word_b() = -1;
            for (s32 k = 0; k < 7; ++k) {
                s32 state = native::hfs_title_state(k, 1);
                if (state == 0) {
                    nm::page_word_b() = k;
                    break;
                }
            }
            if (nm::page_word_b() < 0) {
                nm::page_word_a() = 1;
                nm::page_word_b() = 0;
            }
        }

        s32 word_a = nm::page_word_a();
        u32 rows_10 = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::data_page_screen_record).rows()).a);
        nm::data_page_cursor() = static_cast<s16>(word_a + 6);
        nm::view::MenuRowView(rows_10)[4u].flags() = (u16)(nm::view::MenuRowView(rows_10)[4u].flags() | 2u);

        u32 rows_11 = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::data_page_screen_record).rows()).a);
        nm::view::MenuRowView(rows_11)[5u].flags() = (u16)(nm::view::MenuRowView(rows_11)[5u].flags() | 2u);

        u32 rows_2 = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::data_page_screen_record).rows()).a);
        nm::view::MenuRowView(rows_2)[8u].flags() = (u16)(nm::view::MenuRowView(rows_2)[8u].flags() & 0xFFFCu);

        if ((nm::view::MenuScreenView(nm::addr::data_page_screen_record).moving() & 1u) != 0u) {
            nm::view::MenuRowView(rows_2)[8u].label() = 0x3141u;
        } else {
            s32 word_a_x7 = nm::page_word_a() * 7;
            nm::view::MenuRowView(rows_2)[8u].label() = (u16)(word_a_x7 + 0x7800 + nm::page_word_b());
            s32 word_a_4 = nm::page_word_a();
            u32 rows_3 = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::data_page_screen_record).rows()).a);
            nm::view::MenuRowView(nm::view::MenuRowView(rows_3)[9u].addr()).label() = (s16)((word_a_4 * 7) + 0x7900 + nm::page_word_b());
        }

        nm::view::MenuRowView(rows_2)[8].list_top() = 0;
        if ((nm::view::MenuScreenView(nm::addr::data_page_screen_record).moving() & 1u) == 0u) {
            nm::menu_overlay_active_slot() = -1;
        }
        return finish_stay(action);
    };

    if (action < 0x63A) {
        // 0x636..0x639: fill the list with one group of superstars.
        if (action >= 0x636) {
            u32 row_8 = page_rows + 0x440u;
            s32 count = native::roster_superstars_list(action - 0x636);
            nm::view::MenuRowView(row_8).kind_data() = (u16)count;
            u16 kd = nm::view::MenuRowView(row_8).kind_data();
            nm::view::MenuRowView(row_8).label() = 0x3300;
            nm::view::MenuRowView(row_8).list_top() = 0;
            nm::view::MenuRowView(row_8).list_count() = (s16)((s32)kd - 8);
            return finish_stay(action);
        }

        // Action 5: confirm on the grid (edit, or first/second pick of a copy or swap).
        if (action == 5) {
            if ((nm::data_page_tab() & 1u) != 0u) {
                if (row_label == 0x631u) {
                    s32 superstar;
                    if (nm::page_word_a() != 0) {
                        s32 wb = nm::page_word_b();
                        superstar = wb + 0xB01;
                    } else {
                        s32 wb = nm::page_word_b();
                        superstar = wb + 0xA01;
                    }
                    native::sh_set_pick(nm::picks_placed(), superstar, 0);
                    s32 placed = nm::picks_placed();
                    nm::select_state() = 4;
                    nm::menu_sound() = 0x413;
                    s32 new_placed = placed + 1;
                    nm::picks_placed() = new_placed;
                    return native::gea_open_superstar_editor(placed);
                }

                s32 km = nm::keyboard_mode();
                if (km < 0) {
                    s32 wa = nm::page_word_a();
                    nm::keyboard_mode() = (wa * 0x12) + nm::page_word_b();
                    native::gcf_refresh_data_page(0x400);
                } else {
                    s32 wa = nm::page_word_a();
                    s32 wb = nm::page_word_b();
                    native::agm_copy_or_swap_edit_superstars(km, (wa * 0x12) + wb, (s32)row_label);
                    nm::keyboard_mode() = -1;
                }
                nm::menu_sound() = 0x402;
                return finish_stay(action);
            }

            s32 title_slot = (nm::page_word_a() * 7) + nm::page_word_b();
            if (row_label != 0x631u) {
                if (row_label != 0x633u) {
                    s32 km = nm::keyboard_mode();
                    if (km < 0) {
                        nm::keyboard_mode() = title_slot;
                        native::gcf_refresh_data_page(0x400);
                    } else {
                        native::brc_copy_or_swap_titles(km, title_slot, (s32)row_label);
                        nm::keyboard_mode() = -1;
                    }
                }
            }
            nm::menu_sound() = 0x413;
            return finish_stay(action);
        }

        // Actions 6-7: back out one level (drop a pending pick, close the grid, or the tab).
        if (action >= 5 && action < 8) {
            s32 km = nm::keyboard_mode();
            if (km >= 0) {
                if ((nm::view::MenuScreenView(nm::addr::data_page_screen_record).moving() & 1u) != 0u) {
                    s32 cur_km = nm::keyboard_mode();
                    s32 q = cur_km / 18;
                    s32 r = cur_km % 18;
                    nm::page_word_a() = q;
                    nm::page_word_b() = r;
                } else {
                    s32 cur_km = nm::keyboard_mode();
                    s32 q = cur_km / 7;
                    s32 r = cur_km % 7;
                    nm::page_word_a() = q;
                    nm::page_word_b() = r;
                }
                nm::keyboard_mode() = -1;
                nm::menu_sound() = 0x403;
                return finish_stay(action);
            }

            if (nm::field_label() >= 0) {
                nm::view::MenuRowView(page_rows)[6u].flags() = (u16)(nm::view::MenuRowView(page_rows)[6u].flags() & 0xFFFDu);
                nm::view::MenuRowView(page_rows)[7u].flags() = (u16)(nm::view::MenuRowView(page_rows)[7u].flags() & 0xFFFDu);

                u32 rows_4 = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::data_page_screen_record).rows()).a);
                s32 new_label = (s32)(nm::view::MenuRowView(rows_4)[8u].label() & 0xFF7Fu);
                nm::view::MenuRowView(nm::view::MenuRowView(rows_4)[8u].addr()).label() = (s16)new_label;
                native::menu_start_row_slide((s32)(rows_4 + 0x440u), 3, 0x50, 0xA0);

                u32 rows_7 = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::data_page_screen_record).rows()).a);
                u32 def8 = static_cast<u32>(P<void>(nm::view::MenuRowView(nm::view::MenuRowView(rows_7)[8u].addr()).def()).a);
                s16 def8_y = nm::view::MenuRowDefView(def8).y();
                nm::view::MenuRowView(rows_4)[9u].y() = (f32)def8_y;
                native::menu_start_row_slide((s32)(rows_4 + 0x4C8u), 0, 0x30, 0xC0);

                u32 rows_12 = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::data_page_screen_record).rows()).a);
                nm::view::MenuRowView(rows_12)[4u].flags() = (u16)(nm::view::MenuRowView(rows_12)[4u].flags() | 2u);
                u32 rows_13 = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::data_page_screen_record).rows()).a);
                nm::view::MenuRowView(rows_13)[5u].flags() = (u16)(nm::view::MenuRowView(rows_13)[5u].flags() | 2u);

                s32 fl = nm::field_label();
                nm::menu_sound() = 0x413;
                nm::field_label() = -1;
                nm::data_page_cursor() = static_cast<s16>(fl + 6);
                return finish_stay(action);
            }

            u16 kind4 = nm::view::MenuRowView(page_rows)[4u].kind_data();
            nm::data_page_cursor() = static_cast<s16>(kind4);
            u32 row_scan = page_rows;
            for (s32 i = 0; i < 3; ++i, row_scan += 0x88u) {
                nm::view::MenuRowView(row_scan).flags() = (u16)(nm::view::MenuRowView(row_scan).flags() & 0xFFF0u);
            }
            for (s32 i = 3; i < 8; ++i, row_scan += 0x88u) {
                nm::view::MenuRowView(row_scan).flags() = (u16)(nm::view::MenuRowView(row_scan).flags() & 0xFFFDu);
            }

            u32 rows_5 = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::data_page_screen_record).rows()).a);
            s32 new_flags = (s32)(nm::view::MenuRowView(rows_5)[8u].flags() | 2u);
            nm::view::MenuRowView(nm::view::MenuRowView(rows_5)[8u].addr()).flags() = (s16)new_flags;
            native::mn_set_row_layer((s32)(rows_5 + 0x440u), 2);

            u16 flags4 = nm::view::MenuRowView(rows_5)[4u].flags();
            u16 flags5 = nm::view::MenuRowView(rows_5)[5u].flags();
            nm::view::MenuRowView(nm::view::MenuRowView(rows_5)[4u].addr()).label() = 0x642;
            nm::menu_sound() = 0x403;
            nm::view::MenuRowView(rows_5)[4u].flags() = (u16)(flags4 & 0xFFFDu);
            nm::view::MenuRowView(rows_5)[5u].flags() = (u16)(flags5 & 0xFFFDu);
            return finish_stay(action);
        }

        return enter_sub_action();
    }

    // 0x642: leave the page, saving whatever was changed.
    if (action == 0x642) {
        u16 tab = nm::data_page_tab();
        if ((tab & 0x20u) == 0u) {
            nm::save_request() = 0;
        }
        s32 tab_bit6 = (s32)(tab & 0x40u);
        if (nm::save_request() != 0) {
            native::util_empty_800E4BEC();
            native::title_save_screen(static_cast<s32>(nm::save_request() | 0x200), 0);
        } else if (tab_bit6 != 0) {
            s32 tab_bit0 = (s32)(tab & 1u);
            if (tab_bit0 != 0) {
                for (s32 slot = 0xA01; slot < 0xA11; ++slot) {
                    native::roster_save_one(slot);
                }
                native::ovl_empty_800E4514();
            } else {
                native::ssd_write_titles_to_save();
            }
        }
        return finish_exit(0x402);
    }

    if (action < 0x643) {
        if (action != 0x63F) {
            return enter_sub_action();
        }
        s32 tab_low = (s32)(nm::data_page_tab() & 0xFu);
        if (tab_low == 0) {
            native::lkd_data_page_action(7);
            return finish_stay(action);
        }
        return finish_exit(0x403);
    }

    if (action == 0x643) {
        native::wr_reload_titles();
        native::sh_empty_8013B57C();
        return finish_exit(0x403);
    }

    return enter_sub_action();
}

// func_800EA774 (run_front_end_sequence_step)
// Runs one step of the front-end sequence state machine. Each case is a numbered step:
// most fade the screen, wait on a timer or a prompt, and then move to the next step or
// hand over to another screen or front-end mode. Any queued menu sound is played at the end.
void lkd_run_front_end_sequence_step(s32 arg0) {
    if (nm::front_end_timer() >= 0x7FFF) {
        nm::front_end_timer() = 0x7FFF;
    }
    native::util_always_zero_800DD668();

    nm::yes_no_sound() = -1;
    nm::message_shown() = 0;

    auto advance_sequence = []() {
        s32 seq = nm::front_end_sequence();
        nm::front_end_timer() = 0;
        nm::front_end_sequence() = seq + 1;
    };

    auto exit_to_pending_page = []() {
        s8 pending = nm::pending_page_change();
        nm::front_end_mode() = -1;
        nm::front_end_sequence() = 0;
        nm::screen_fade() = 0xFF;
        nm::return_screen() = (s16)pending;
    };

    switch (arg0) {
    // 0x61-0x62: fade and show a message page.
    case 0x61:
        nm::entrance_other_actor_superstar_0() = -1;
        nm::entrance_other_actor_superstar_1() = -1;
        nm::entrance_other_actor_superstar_2() = -1;
        nm::entrance_other_actor_superstar_3() = -1;
        nm::screen_fade() = -0x100;
        nm::yes_no_sound() = 0x40C;
        nm::front_end_sequence() = 0x62;
        nm::front_end_timer() = 0;
        break;

    case 0x62: {
        s32 kind = nm::save_screen_kind();
        nm::entrance_other_actor_superstar_0() = -1;
        nm::entrance_other_actor_superstar_1() = -1;
        nm::entrance_other_actor_superstar_2() = -1;
        nm::entrance_other_actor_superstar_3() = -1;
        s32 page = (kind != 0) ? 0x12 : 0x11;
        native::gta_show_message_page(static_cast<u32>(page));
        break;
    }

    // 0x46-0x4F: save problem screens, then return to whoever asked.
    case 0x46: {
        s32 timer = nm::front_end_timer();
        if (timer == 1) {
            nm::yes_no_sound() = 0x40C;
        }
        if (timer >= 0x10) {
            s32 seq = nm::front_end_sequence();
            nm::front_end_timer() = 0;
            nm::yes_no_choice() = 1;
            nm::front_end_sequence() = seq + 1;
        } else {
            nm::screen_fade() = timer * -8;
        }
        break;
    }

    case 0x47:
    case 0x48:
    case 0x49:
    case 0x4A:
    case 0x4B:
    case 0x4C:
    case 0x4D:
    case 0x4E:
        if (native::gce_run_save_problem_screen() != 0) {
            nm::front_end_sequence() = 0x4F;
            nm::front_end_timer() = 0;
        }
        break;

    case 0x4F:
        if (nm::save_state() == -2) {
            nm::front_end_sequence() = 0x50;
            nm::front_end_timer() = 0;
            nm::save_state() = 0;
        } else {
            s32 timer = nm::front_end_timer();
            if (timer >= 0x10) {
                native::lkd_return_from_save_screen();
                s16 page = nm::page_to_open();
                nm::screen_fade() = 0;
                if (page == 0) {
                    nm::front_end_sequence() = 0;
                }
                nm::front_end_timer() = 0;
            } else {
                if (timer == 1) {
                    nm::yes_no_sound() = 0x414;
                }
                nm::screen_fade() = (timer * 8) - 0x80;
            }
        }
        break;

    // 0x50-0x55: Controller Pak note list with its delete / new-save prompts.
    case 0x50: {
        s32 note_state = native::core_find_game_note_locked(0);
        s32 save_state = nm::save_state();
        nm::pak_notes_state() = note_state;
        nm::pak_notes_pak() = 0;
        if (save_state != 0) {
            native::misc_free_pak_notes();
        }
        nm::screen_fade() = -0x80;
        s32 channel = nm::pak_notes_pak();
        native::glc_read_pak_notes(channel);
        nm::save_request() = (native::util_pak_notes_used() != 0) ? 0 : -1;
        advance_sequence();
        break;
    }

    case 0x51: {
        s32 pstate = nm::pak_notes_state();
        if (pstate != 0xA && pstate != 3 && pstate != 4 && pstate != 0xB) {
            native::caa_draw_pak_notes_list(0);
        }
        advance_sequence();
        break;
    }

    case 0x52: {
        s32 pstate = nm::pak_notes_state();
        if (pstate == 0xA || pstate == 3 || pstate == 4 || pstate == 0xB) {
            nm::front_end_sequence() = 0x47;
            nm::save_state() = -2;
            nm::front_end_timer() = 0;
            nm::save_screen_kind() = 0;
            nm::save_request() = pstate | 0x100;
        } else {
            native::gcf_run_pak_notes_screen();
        }
        break;
    }

    case 0x53:
        native::brc_ask_delete_pak_note();
        break;

    case 0x54:
        native::eng_ask_to_create_new_save();
        break;

    case 0x55: {
        s32 timer = nm::front_end_timer();
        if (timer >= 0x18) {
            nm::screen_fade() = 0;
            nm::front_end_sequence() = 0;
            nm::front_end_timer() = 0;
        } else {
            nm::screen_fade() = (timer * 8) - 0xC0;
        }
        break;
    }

    // Fades that hand over to another front-end mode.
    case 0x1:
        if (native::chs_step_fade_toward(-0xFF, 0x10) == 0) {
            s32 codes = native::ssd_entrance_match_codes();
            s8 mctx = nm::menu_context();
            nm::entrance_match_code_word() = (u16)codes;
            s32 next_mode = -2;
            if (mctx == 8) {
                u32 node_ptr = nm::ref<u32>(nm::addr::story_node_now);
                next_mode = ((nm::view::StoryNodeFlagsView(node_ptr).word_10() & 8u) != 0u) ? -2 : -9;
            }
            nm::front_end_mode() = next_mode;
            nm::return_screen() = 0x2A;
        }
        break;

    case 0x69:
        nm::entrant_word() = -1;
        if (native::chs_step_fade_toward(-0xFF, 0x20) == 0) {
            nm::front_end_mode() = -5;
            nm::return_screen() = 0x2A;
            nm::front_end_sequence() = 0;
        }
        break;

    case 0x6B:
        if (native::chs_step_fade_toward(0xFF, 0x20) == 0) {
            s32 next_mode = nm::save_screen_kind();
            nm::save_screen_kind() = 0;
            nm::return_screen() = 0;
            nm::front_end_sequence() = 0;
            nm::front_end_mode() = next_mode;
        }
        break;

    case 0x23:
        if (native::chs_step_fade_toward(-0xFF, 0x10) == 0) {
            nm::front_end_mode() = -4;
            nm::return_screen() = 0xF;
            nm::match_result_bits() = 0;
        }
        break;

    // 0x3E-0x45: notice sprite, then on to screen 0x15.
    case 0x3E:
        nm::front_end_sequence() = 0x3F;
        nm::front_end_timer() = 0;
        break;

    case 0x3F:
        native::hooks_sprite_request(0xA00, 0xF0, 0x78, 0, 4);
        if (nm::front_end_timer() == 5) {
            native::aud_play_menu_sound(0x400);
        }
        if (native::hooks_page_wait(0) != 0) {
            nm::front_end_sequence() = 0x45;
            nm::front_end_timer() = 0;
            nm::menu_screen() = 0x15;
        }
        break;

    case 0x45:
        nm::front_end_sequence() = 0;
        nm::front_end_timer() = 0;
        nm::menu_screen() = 0x15;
        break;

    // 0x5D-0x60: pre-match line-up models.
    case 0x5D:
        if (nm::save_state() != 0) {
            nm::entrance_walk_path() = 0;
            nm::entrance_walk_direction() = 0;
            nm::entrance_walk_word_2() = 0;
            nm::entrance_walk_word_3() = 0;
        }
        native::lkd_place_match_men_models();
        if (nm::front_end_timer() >= 8) {
            nm::front_end_sequence() = 0;
            nm::front_end_timer() = 0;
        }
        break;

    case 0x5E:
        native::lkd_place_match_men_models();
        break;

    case 0x5F:
        native::lkd_place_match_men_models();
        nm::front_end_sequence() = 0x60;
        nm::front_end_timer() = 0;
        break;

    case 0x60:
        native::lkd_place_match_men_models();
        if (native::ovl_unwritten_flag_80149FA8() == 0) {
            s32 req = nm::save_request();
            if (req == -2) {
                nm::entrance_walk_path() = 0;
                nm::entrance_walk_direction() = 0;
                nm::entrance_walk_word_2() = 0;
                nm::entrance_walk_word_3() = 0;
                nm::front_end_sequence() = 0x23;
            } else {
                nm::actor_mode_3() = -1;
                nm::actor_mode_2() = -1;
                nm::actor_mode_1() = -1;
                nm::actor_modes() = -1;
                nm::actor_mode() = -1;
                if (req >= 0) {
                    nm::menu_screen() = (s16)req;
                }
                nm::front_end_sequence() = 0;
            }
            nm::front_end_timer() = 0;
            nm::save_request() = 0;
        }
        break;

    // 0x59-0x5C: move preview (start, show, browse with up/down, leave).
    case 0x59: {
        s32 req = nm::save_request();
        nm::actor_mode_3() = -0xD;
        nm::actor_mode_2() = -0xD;
        nm::actor_mode_1() = -0xD;
        nm::actor_modes() = -0xD;
        nm::actor_mode() = -0xD;
        nm::menu_camera_angle() = 0;
        nm::move_preview_flags() = 0;
        nm::front_end_sequence() = 0x5A;
        nm::front_end_timer() = 0;

        s32 move_id;
        if (req < 0) {
            move_id = nm::save_screen_kind();
        } else {
            u32 list_addr = (u32)nm::move_choice_list() + (u32)(nm::save_screen_kind() * 2);
            move_id = (s32)*P<u16>(list_addr);
        }
        native::caa_start_move_preview(move_id);
        native::menu_set_model_costume_looks(1, 0xA01, 7);
        native::menu_set_model_costume_looks(2, 0xA01, 6);
        nm::yes_no_sound() = 0x401;
        break;
    }

    case 0x5A:
        if (nm::front_end_timer() >= 8) {
            native::lkd_show_move_preview_men();
            nm::front_end_sequence() = 0x5B;
            nm::front_end_timer() = 0;
        }
        break;

    case 0x5B: {
        native::lkd_show_move_preview_men();
        s32 prev_kind = nm::save_screen_kind();
        if (nm::save_request() > 0) {
            if ((nm::pad_repeat() & 0x800u) != 0u && prev_kind != 0) {
                nm::save_screen_kind() = prev_kind - 1;
            } else if ((nm::pad_repeat() & 0x400u) != 0u) {
                s32 cur_kind = nm::save_screen_kind();
                if (cur_kind < (nm::save_request() - 1)) {
                    nm::save_screen_kind() = cur_kind + 1;
                }
            }
            s32 new_kind = nm::save_screen_kind();
            if (prev_kind != new_kind) {
                native::lkd_select_move_row_and_preview(new_kind);
                nm::yes_no_sound() = 0x404;
            }
        }
        if (native::ovl_unwritten_flag_80149FA8() == 0 &&
            nm::save_screen_kind() == prev_kind) {
            if ((nm::pad_pressed() & 0xD002u) != 0u) {
                nm::front_end_sequence() = 0x5C;
                nm::front_end_timer() = 0;
                nm::yes_no_sound() = 0x403;
            } else if ((nm::pad_held() & 0x2000u) != 0u) {
                nm::scene_fade_value() = 0xA0;
            } else {
                nm::scene_fade_value() = 0;
            }
        }
        break;
    }

    case 0x5C: {
        native::lkd_show_move_preview_men();
        s32 timer = nm::front_end_timer();
        nm::scene_fade_value() = 0;
        if (timer >= 8) {
            s32 next_screen = nm::save_state();
            nm::front_end_sequence() = 0;
            nm::front_end_timer() = 0;
            nm::menu_screen() = (s16)next_screen;
            lkd_pop_screen_history();
            s32 req = nm::save_request();
            nm::actor_mode_3() = -1;
            nm::actor_mode_2() = -1;
            nm::actor_mode_1() = -1;
            nm::actor_modes() = -1;
            nm::actor_mode() = -1;
            s32 arg = (req < 0) ? 3 : 1;
            native::ssd_open_move_list(arg);
        }
        break;
    }

    // 0x56-0x58: dim the screen, wait for a button, restore.
    case 0x56:
        if (native::chs_step_fade_toward(-0x80, 0x10) == 0) {
            advance_sequence();
        }
        break;

    case 0x57:
        if ((nm::pad_pressed() & 0xD002u) != 0u) {
            advance_sequence();
        }
        break;

    case 0x58:
        if (native::chs_step_fade_toward(0, 0x10) == 0) {
            nm::front_end_sequence() = 0;
            nm::front_end_timer() = 0;
        }
        break;

    // 0x64-0x68: reveal a text page and wait for it to be dismissed.
    case 0x64:
        nm::yes_no_sound() = 0x40C;
        nm::front_end_sequence() = 0x65;
        nm::save_request() = 1;
        break;

    case 0x65: {
        if ((nm::pad_held() & 0x2000u) == 0u) {
            nm::save_request() = 0;
        }
        s32 text_id = nm::save_screen_kind();
        native::ui_reveal_text_page(text_id);
        if (nm::front_end_timer() >= 8) {
            nm::front_end_sequence() = 0x66;
        }
        break;
    }

    case 0x66: {
        s32 text_id = nm::save_screen_kind();
        native::ui_reveal_text_page(text_id);
        bool dismiss = false;
        if (nm::save_request() != 0) {
            dismiss = ((nm::pad_held() & 0x2000u) == 0u);
        } else if ((nm::pad_pressed() & 0xF000u) != 0u) {
            dismiss = true;
        }
        if (dismiss) {
            nm::front_end_sequence() = 0x68;
            native::brc_slide_frame_overlay_rows();
            nm::yes_no_sound() = 0x414;
        }
        break;
    }

    case 0x68:
        if (nm::front_end_timer() >= 4) {
            nm::screen_fade() = 0;
            nm::front_end_sequence() = 0;
            nm::front_end_timer() = 0;
        }
        break;

    // 0x2F-0x36: end of a league: standings, tie message, playoff.
    case 0x2F:
        if (native::chs_step_fade_toward(-0xC0, 0x10) == 0) {
            s32 st = nm::save_state();
            nm::front_end_sequence() = 0x30;
            nm::front_end_timer() = 0;
            nm::league_end_question_done() = ((st & 1) != 0) ? 0 : 1;
            native::brc_rank_entrants_by_points(P<void>(nm::addr::league_standings_rows));
            nm::save_request() = nm_arg<s32>(native::pmc_league_result());
        }
        break;

    case 0x30: {
        s32 res = native::pmc_run_league_end_question();
        if (res != 0) {
            if (res < 0) {
                native::ovl_menu_context();
                u32 match_off = (u32)(nm::bracket_match() * 8);
                nm::bracket_entrant_a() = (s16)*P<s8>(nm::addr::bracket_match_entrant_a + match_off);
                nm::front_end_sequence() = 0x36;
                nm::bracket_entrant_b() = (s16)*P<s8>(nm::addr::bracket_match_entrant_b + match_off);
            } else {
                s32 req = nm::save_request();
                if (req >= 0) {
                    if ((nm::save_state() & 2) != 0) {
                        native::util_empty_800EA46C();
                        nm::front_end_sequence() = 0x33;
                        nm::front_end_timer() = 0;
                        break;
                    }
                    native::ovl_put_winner_in_first_slots(req);
                    s32 kind = nm::save_screen_kind();
                    s16 cur_screen = nm::menu_screen();
                    nm::menu_screen() = (s16)native::rom_after_match_next_screen(3, 0, kind, 0, (s32)cur_screen);
                    nm::front_end_sequence() = 0;
                } else {
                    nm::menu_screen() = (s16)native::mn_go_to_screen_40(0x31);
                    nm::front_end_sequence() = 0x31;
                    nm::front_end_timer() = 0;
                    break;
                }
            }
            nm::front_end_timer() = 0;
        }
        break;
    }

    case 0x31:
        native::sh_draw_league_tie_message();
        if (native::chs_step_fade_toward(-0xFF, 0x10) == 0) {
            if (native::hooks_page_wait(0) != 0) {
                if ((nm::save_state() & 2) != 0) {
                    native::util_empty_800EA46C();
                }
                nm::front_end_sequence() = 0x32;
                nm::front_end_timer() = 0;
            }
        }
        break;

    case 0x32:
        if (nm::front_end_timer() >= 0x20) {
            if ((nm::save_state() & 8) != 0) {
                if (nm::menu_screen() < 0) {
                    nm::menu_screen() = 0xF;
                }
            } else {
                nm::menu_screen() = (s16)native::gcf_start_league_playoff(P<u8>(nm::addr::league_standings_rows));
            }
            if (nm::front_end_sequence() == 0x32) {
                nm::front_end_sequence() = 0x36;
            }
            nm::front_end_timer() = 0;
        }
        break;

    case 0x33:
        if (native::chs_step_fade_toward(-0xFF, 0x10) == 0) {
            s32 st = nm::save_state();
            nm::front_end_sequence() = 0x34;
            nm::front_end_timer() = 0;
            nm::save_state() = st | 8;
        }
        break;

    case 0x34:
        native::ovl_draw_league_playoff_names();
        if (native::hooks_page_wait(0) != 0) {
            nm::front_end_sequence() = 0x32;
            nm::front_end_timer() = 0;
        }
        break;

    case 0x36:
        if (native::chs_step_fade_toward(0, 0x10) == 0) {
            nm::front_end_sequence() = 0;
            nm::front_end_timer() = 0;
        }
        break;

    // Story page and scene panel transitions.
    case 0x29:
    case 0x2C:
        native::ovl_run_story_page_frame();
        if (native::chs_step_fade_toward(0xFF, 0x10) == 0) {
            nm::front_end_mode() = -8;
            nm::return_screen() = 0x17;
            nm::save_request() = 0;
        }
        break;

    case 0x2A: {
        s32 req = nm::save_request();
        if (req == 0) {
            if (native::chs_step_fade_toward(-0xFF, 0x10) == 0) {
                nm::save_request() = 1;
            }
        } else if (req == 1) {
            native::util_set_scene_panel_set(0xA);
            if (native::hooks_page_wait(0) != 0) {
                nm::save_request() = 2;
            }
        } else if (req == 2) {
            native::util_set_scene_panel_set(0xA);
            if (native::chs_step_fade_toward(-0x1FF, 0x10) == 0) {
                exit_to_pending_page();
            }
        }
        break;
    }

    case 0x6D:
        native::util_set_scene_panel_set(0xB);
        if (native::chs_step_fade_toward(0xFF, 8) == 0) {
            nm::return_screen() = 0;
            nm::front_end_mode() = -3;
            nm::front_end_sequence() = 0;
            nm::front_end_timer() = 0;
        }
        break;

    case 0x6F: {
        s32 fade = nm::screen_fade() + 8;
        nm::screen_fade() = fade;
        if (fade >= 0) {
            nm::screen_fade() = 0;
            nm::front_end_sequence() = 0;
        }
        break;
    }

    // 0x70-0x75: fades between menu pages, setting the page colour for the new page.
    case 0x70:
        if (nm::front_end_timer() >= 6) {
            s32 fade = nm::screen_fade();
            if (fade < -0xFF) {
                nm::front_end_timer() = 0;
                nm::front_end_sequence() = 0;
            }
            nm::screen_fade() = fade - 0x10;
        }
        if (nm::front_end_timer() == 0) {
            nm::front_end_mode() = -7;
        }
        break;

    case 0x71: {
        s32 fade = nm::screen_fade() - 0x40;
        nm::screen_fade() = fade;
        if (fade < -0xFE) {
            s16 page = nm::page_to_open();
            s32 colour;
            if (page == 0x17) {
                nm::menu_byte_9461() = -1;
                colour = -3;
            } else if ((page >= 0x19 && page < 0x1C) || page == 0x1D) {
                nm::menu_byte_9461() = -1;
                colour = -1;
            } else {
                s32 ctx_val = native::ovl_menu_context();
                if (ctx_val == 2 && nm::card_page_set_up() != 0) {
                    nm::menu_byte_9461() = -1;
                    colour = -1;
                } else {
                    s8 pending = nm::pending_page_change();
                    colour = -(s32)pending;
                    nm::menu_byte_9461() = (s8)(pending - 2);
                }
            }
            nm::page_colour() = (s8)colour;
            s32 seq = nm::front_end_sequence();
            nm::front_end_timer() = 0;
            nm::menu_screen() = 0x29;
            nm::front_end_sequence() = seq + 1;
        }
        break;
    }

    case 0x72: {
        s32 timer = nm::front_end_timer();
        if (timer == 1) {
            s16 page = nm::page_to_open();
            nm::menu_sound() = -1;
            nm::actor_mode_3() = -1;
            nm::actor_mode_2() = -1;
            nm::actor_mode_1() = -1;
            nm::actor_modes() = -1;
            if (page != 0x17) {
                if (page == 0x19) {
                    u8 v = nm::venue();
                    native::nameplate_font((s32)v);
                } else {
                    native::hfs_load_fonts(0);
                }
            }
        } else if (timer == 2) {
            nm::menu_screen() = nm::page_to_open();
        } else if (nm::front_end_timer() >= 6) {
            s32 fade = nm::screen_fade() + 0x40;
            nm::screen_fade() = fade;
            if (fade > 0) {
                nm::screen_fade() = 0;
                nm::front_end_timer() = 0;
                nm::front_end_sequence() = 0;
            }
        }
        break;
    }

    case 0x74: {
        s32 fade = nm::screen_fade() - 0x40;
        nm::screen_fade() = fade;
        if (fade < -0xFE) {
            s8 colour;
            if (nm::page_to_open() == 0xF) {
                if (nm::card_mode() != 1u) {
                    nm::menu_context() = 2;
                    native::gea_init_card_page();
                }
                colour = -1;
                nm::menu_byte_9461() = -1;
            } else {
                s8 pending = nm::pending_page_change();
                native::otf_open_main_menu_page((s32)pending);
                colour = -2;
                nm::menu_byte_9461() = 0;
            }
            nm::page_colour() = colour;
            s16 page = nm::page_to_open();
            nm::front_end_sequence() = 0x73;
            nm::menu_screen() = page;
        }
        break;
    }

    case 0x73: {
        s32 fade = nm::screen_fade() + 0x40;
        nm::screen_fade() = fade;
        if (fade > 0) {
            s16 page = nm::page_to_open();
            nm::screen_fade() = 0;
            nm::front_end_timer() = 0;
            nm::front_end_sequence() = 0;
            nm::page_to_open() = 0;
            nm::menu_screen() = page;
        }
        break;
    }

    case 0x75: {
        s32 fade = nm::screen_fade();
        if (fade >= 0) {
            s32 next_fade = fade + 8;
            nm::screen_fade() = next_fade;
            if (next_fade >= 0xFF) {
                advance_sequence();
            }
        } else {
            s32 next_fade = fade - 8;
            nm::screen_fade() = next_fade;
            if (next_fade < -0xFE) {
                advance_sequence();
            }
        }
        break;
    }

    default:
        native::ama_store_options_in_save();
        exit_to_pending_page();
        break;
    }

    s32 yes_no_sound = nm::yes_no_sound();
    if (yes_no_sound >= 0) {
        s32 sound = (s32)(s16)yes_no_sound;
        native::aud_play_menu_sound(sound);
    } else {
    }
}

} // namespace native
