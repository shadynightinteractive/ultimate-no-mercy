// batch101_b.cpp -- Clean native C++ overrides for 22 overlay/menu/story/editor functions (prefix: ovl_).

//
// File: native_rom_overlays_b.cpp. Functions here replace code that lives in the game's RAM
// overlays (_ovl_a.._ovl_d): story match setup and story page flow, the edit-mode preview
// actors, scene casting with belts, the move preview, and the profile row renderer.
// The anonymous namespace holds small ABI helpers shared by these overrides.
#include <cstdint>
#include <cstring>
#include <type_traits>
#include "lift_call.h"
#include "lift_bases.h"
#include "lifted_overrides.h"
#include "native_rom_direct.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "nm_globals.h"
#include "native_direct_call.h"
#include "native_logic_settings.h"
#include "nm_career_engine.h"
#include "nm_story_state.h"

#ifndef LIFT_BASES_FIXED
extern LiftBases lift_bases;
#endif

extern "C" {
void rw_run_overlay(uint8_t* rdram, recomp_context* ctx);
}

namespace native {

void six_rw_run_overlay_native(s32 arg0);

namespace {

// Assigns a value to a recompiler register with MIPS sign-extension; rejects floats at compile time.
struct LiftAbiOut {
    gpr& r;
    template <class T>
    const LiftAbiOut& operator=(T value) const {
        auto v = lift_plain(value);
        static_assert(!std::is_floating_point_v<decltype(v)>, "a float written into an integer register");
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

// Upper 16 bits of an address as used by a MIPS lui/addiu pair (rounds for a negative low half).
constexpr u32 ovl_hi(u32 address) {
    return (address + 0x8000u) & 0xFFFF0000u;
}

// Big-endian 32-bit load from a possibly unaligned guest address (the MIPS lwl/lwr idiom).
inline u32 ovl_unaligned_load32(P<void> base, s32 offset) {
    const u32 addr = base.a + (u32)offset;
    const u32 shift = (addr & 3u) * 8u;
    const u32 first = nm::ref<u32>(addr & ~3u);
    const u32 last = nm::ref<u32>((addr + 3u) & ~3u);
    return shift == 0u ? first : (first << shift) | (last >> (32u - shift));
}

// Big-endian 32-bit store to a possibly unaligned guest address, one byte at a time.
inline void ovl_unaligned_store32(P<void> base, s32 offset, u32 value) {
    const u32 addr = base.a + (u32)offset;
    nm::ref<u8>(addr) = (u8)(value >> 24);
    nm::ref<u8>(addr + 1u) = (u8)(value >> 16);
    nm::ref<u8>(addr + 2u) = (u8)(value >> 8);
    nm::ref<u8>(addr + 3u) = (u8)value;
}

constexpr u32 kTitlesAddr = nm::addr::title_records;
constexpr u32 kProfileRowButtonTable = nm::addr::profile_row_button_table;

// EditorState field offsets beyond +0x16.
constexpr int kEditorSuperstar = 0x258;
constexpr int kEditorCostume = 0x25C;
constexpr int kEditorWeight = 0x2B0;
constexpr int kEditorHeight = 0x2B2;
constexpr int kEditorMusicChoice = 0x2B3;
constexpr int kEditorVideo = 0x2B4;
constexpr int kEditorPreviewActors = 0x4BC;
constexpr int kEditorNextScreenWords = 0x4C0;

} // namespace

// func_800007AC (call_overlay_entry)
// Run the overlay entry identified by arg0; the remaining arguments are unused.
void ovl_call_overlay_entry(s32 arg0, s32 arg1, s32 arg2, s32 arg3) {
    (void)arg1;
    (void)arg2;
    (void)arg3;
    native::six_rw_run_overlay_native(arg0);
}

// func_800E74B8_ovl_a (slot_choice_position)
// Position of choice id arg1 within the combined choice lists assigned to slot arg0 (four
// lists are searched in order). Returns 0 when the id is not found.
s32 ovl_slot_choice_position(s32 arg0, s32 arg1) {
    const P<u16> slot_choice_lists = *P<P<u16>>(nm::addr::slot_choice_lists);
    const u32 list_header = *slot_choice_lists;
    const s32 slot_lists = nm::slot_lists();
    s32 result = 0;

    for (s32 i = 0; i < 4; ++i) {
        const u32 list_index = *P<u8>(P<void>(slot_lists + (arg0 * 4) + i));
        const P<void> desc = P<void>(slot_choice_lists) + (s32)(list_index * 4u);
        const s32 start_idx = (s32)nm::view::IntroPicSpecView(desc).pic_id();
        const s32 count = (s32)nm::view::IntroPicSpecView(desc).pal_id();
        if (count != 0) {
            P<u16> entry_at = slot_choice_lists + (s32)(((list_header * 2u) + (u32)(start_idx + 1)) * 2u);
            for (s32 j = 0; j < count; ++j) {
                if ((s32)*entry_at == arg1) {
                    return result;
                }
                result += 1;
                entry_at += 2;
            }
        }
    }
    return 0;
}

// func_800E7BF8_ovl_a (slot_move_animation)
// Animation id for a slot's current move position, read from the given animation table.
u32 ovl_slot_move_animation(s32 slot, s32 animations) {
    const u32 pos = *P<u16>(nm::addr::slot_move_positions + (u32)(slot * 2));
    return *P<u16>(P<void>((s32)(pos * 2u) + animations));
}

// func_800EA474_ovl_a (draw_league_playoff_names)
// Request the two league play-off heading sprites and the two entrant name texts beneath them.
void ovl_draw_league_playoff_names(void) {
    native::hooks_sprite_request(0xF664, 0xF0, 0x50, 0x8030, 0xC22);

    const s32 text_first = native::ovl_entrant_name_text(0);
    native::misc_request_text(text_first, 0xF0, 0x78, 0x8030, 0xC22);

    native::hooks_sprite_request(0xF665, 0xF0, 0x96, 0x8030, 0xC22);

    const s32 text_second = native::ovl_entrant_name_text(1);
    native::misc_request_text(text_second, 0xF0, 0xB4, 0x8030, 0xC22);
}

// func_800EE640_ovl_a (set_up_story_match)
// Configure the next match from the current story node: match type flags from the node's match
// kind, the cast or Rumble entrant list, packed slot records for the chapter, which slots wear
// the title on the line, the venue, extra flags and the rules preset.
void ovl_set_up_story_match(void) {
    // Clear this chapter's packed slot record.
    const s32 story_chapter_times_10 = (s32)nm::story_chapter() * 0xA;
    const P<s16> chapter_slots = P<s16>(nm::addr::story_chapter + 0x3Eu + (u32)story_chapter_times_10);
    nm::view::FramePanelRecView(chapter_slots).w() = 0;
    nm::view::FramePanelRecView(chapter_slots).y() = 0;
    nm::view::FramePanelRecView(chapter_slots).x() = 0;
    *P<s16>(P<void>(chapter_slots) + 0) = 0;

    // Match kind -> special type flags (first switch) and team layout flags (second switch).
    // special_kind marks kinds whose third and fourth men are run-ins.
    const s32 story_node_now = nm::story_node_now();
    const s32 match_kind_a = (s32)*P<u8>(P<void>(story_node_now) + 0xD);
    s32 special_kind = 0;
    const u32 match_kind_minus_4 = (u32)(match_kind_a - 4);
    s32 match_type_val = 0;
    if (match_kind_minus_4 < 0x10u) {
        switch (match_kind_a) {
        case 4:
            match_type_val = 0x10;
            break;
        case 5:
        case 6:
        case 7:
        case 8:
            match_type_val = 0x40;
            break;
        case 10:
        case 11:
        case 12:
            match_type_val = 0x80;
            break;
        case 17:
            match_type_val = 0x100;
            break;
        case 14:
        case 15:
        case 18:
        case 19:
            special_kind = -1;
            break;
        default:
            break;
        }
    }

    const s32 story_node_now_2 = nm::story_node_now();
    const s32 match_kind_b = (s32)*P<u8>(P<void>(story_node_now_2) + 0xD);
    if ((u32)match_kind_b < 0x14u) {
        switch (match_kind_b) {
        case 0:
        case 5:
        case 10:
        case 14:
        case 15:
        case 17:
            match_type_val |= 1;
            break;
        case 1:
        case 6:
            match_type_val |= 2;
            break;
        case 2:
        case 7:
        case 11:
            match_type_val |= 4;
            break;
        case 3:
        case 8:
        case 12:
        case 16:
        case 18:
        case 19:
            match_type_val |= 8;
            break;
        case 9:
        case 13:
            match_type_val |= 0x200;
            break;
        default:
            break;
        }
    }

    // Reset the match slots, team sizes and the 101-entry entrant list.
    const s32 story_node_now_3 = nm::story_node_now();
    nm::match_type() = match_type_val;
    const s32 match_kind_c = (s32)*P<u8>(P<void>(story_node_now_3) + 0xD);
    u32 count = *P<u8>(nm::addr::story_match_kind_man_counts + (u32)(match_kind_c & 0xFF));
    *P<u8>(P<void>(chapter_slots) + 8) = (u8)match_kind_c;
    nm::match_slot_superstar_3() = -1;
    nm::match_slot_superstar_2() = -1;
    nm::match_slot_superstar_1() = -1;
    nm::match_slot_superstars() = -1;
    nm::team_sizes_3() = 0;
    nm::team_sizes_2() = 0;
    nm::team_sizes_1() = 0;
    nm::team_sizes() = 0;

    P<s16> entrant_fill = P<s16>(nm::addr::entrant_ids_100);
    for (s32 rem = 0x64; rem >= 0; --rem) {
        *entrant_fill = (s16)0xFFFF;
        entrant_fill -= 2;
    }

    // Five or more men means a Rumble-style list; otherwise cast each part of the node.
    if ((s32)count >= 5) {
        if (nm::state::story_rt().active) {
            count = native::story_setup_custom_rumble(static_cast<uint16_t>(nm::story_node()));
        } else {
            const s32 story_node_now_4 = nm::story_node_now();
            count = (u32)nm_arg<s32>(native::bigshow_story_rumble((s32)*P<u16>(P<void>(story_node_now_4) + 6)));
        }
    } else {
        const s32 story_node_now_5 = nm::story_node_now();
        u32 part_index = *P<u16>(P<void>(story_node_now_5) + 6);
        if ((s32)count > 0) {
            const s32 part_offset = (s32)(part_index * 0xCu);
            P<void> record_at = P<void>(nm::addr::story_cast_part_words + (u32)part_offset);
            P<s32> condition_at = P<s32>(nm::addr::story_man_run_in_conditions);
            for (s32 i = 0;;) {
                native::hooks_story_part((s32)part_index, i);
                const s32 is_run_in = (special_kind != 0) & (i >= 2);
                if (is_run_in != 0) {
                    const s32 code_arg = (s32)nm::view::CharPairView(record_at).c1();
                    *condition_at = nm_arg<s32>(native::save_story_value_code(code_arg));
                }
                condition_at += 4;
                i += 1;
                record_at += 0xC;
                const s32 loop_again = i < (s32)count;
                part_index += 1;
                if (loop_again == 0) {
                    break;
                }
            }
        }
        if (nm::state::story_rt().active) {
            native::story_apply_node_slot_overrides(static_cast<uint16_t>(nm::story_node()));
        }
    }

    // Blank unused slots and pack each slot's superstar and costume into the chapter record.
    nm::entrant_list_count() = (s32)count;
    P<s16> slot_pack_at = chapter_slots;
    P<s32> superstar_at = P<s32>(nm::addr::match_slot_superstars);
    P<s32> costume_at = P<s32>(nm::addr::match_slot_costumes);
    P<s32> controller_at = P<s32>(nm::addr::match_slot_controllers);
    for (s32 j = 0; j < 4; ++j) {
        if (*superstar_at <= 0) {
            *controller_at = -1;
            *costume_at = -1;
            *superstar_at = -1;
        }
        superstar_at += 4;
        costume_at += 4;
        controller_at += 4;
        const u32 byte_offset = (u32)((j & 3) * 4);
        const s32 slot_superstar = *P<s32>(nm::addr::match_slot_superstars + byte_offset);
        const s32 slot_costume = *P<s32>(nm::addr::match_slot_costumes + byte_offset);
        *slot_pack_at = (s16)((slot_superstar & 0xFFF) | (slot_costume << 0xC));
        slot_pack_at += 2;
    }

    // Normalise the entrant list: empty ids among the used entries and everything after them
    // become 0xFFFF.
    s32 k = 0;
    if ((s32)count > 0) {
        P<u16> entrant_at = P<u16>(nm::addr::entrant_ids);
        while (k < (s32)count) {
            if (*entrant_at == 0u) {
                *entrant_at = 0xFFFFu;
            }
            k += 1;
            entrant_at += 2;
        }
    }
    if (k < 0x65) {
        P<s16> entrant_at = P<s16>(nm::addr::entrant_ids + (u32)(k * 2));
        while (k < 0x65) {
            *entrant_at = (s16)0xFFFF;
            k += 1;
            entrant_at += 2;
        }
    }

    // Title on the line: mark the slots holding the current champion (or tag partner), or use
    // fixed slots for the championship 7 case.
    const s32 story_node_now_6 = nm::story_node_now();
    nm::story_cast_belts_3() = 0;
    nm::story_cast_belts_2() = 0;
    nm::story_cast_belts_1() = 0;
    nm::story_cast_belts() = 0;
    const s32 belt_nibble = (s32)*P<u8>(P<void>(story_node_now_6) + 0xC) & 0xF;
    const s32 title_index = belt_nibble - 1;
    nm::title_on_the_line() = title_index;
    if (title_index >= 0) {
        if ((s32)nm::story_championship() != 7) {
            const P<void> champ_holder_ptr = P<void>(nm::addr::story_championship + 0x1Fu);
            P<s32> slot_superstar_at = P<s32>(nm::addr::match_slot_superstars);
            for (s32 s = 0; s < 4; ++s) {
                const s32 champ_holder = (s32)*P<u16>(P<void>(nm::addr::story_championship) + 0x1F);
                const s32 slot_superstar = *slot_superstar_at;
                bool is_holder = (slot_superstar == champ_holder);
                if (!is_holder) {
                    const u32 champ_kind = *P<u8>(champ_holder_ptr - 0x1F);
                    if (champ_kind == 1u) {
                        const u32 partner_holder = nm::view::SceneTextRecView(champ_holder_ptr).w2();
                        is_holder = ((u32)slot_superstar == partner_holder);
                    }
                }
                if (is_holder) {
                    const s32 belt_value = nm::title_on_the_line() + 1;
                    *P<s8>(nm::addr::story_cast_belts + (u32)s) = (s8)belt_value;
                }
                slot_superstar_at += 4;
            }
        } else {
            if ((nm::match_type() & 2) != 0) {
                nm::story_cast_belts_2() = (s8)belt_nibble;
                nm::story_cast_belts_3() = (s8)belt_nibble;
            } else {
                nm::story_cast_belts_1() = (s8)belt_nibble;
            }
        }
    }

    // Venue and place from the node, extra-flag bits, rules preset, then build the match slots.
    const s32 story_node_now_7 = nm::story_node_now();
    const s32 venue_nibble = (s32)*P<u8>(P<void>(story_node_now_7) + 0xA) & 0xF;
    nm::venue() = static_cast<u8>(venue_nibble);
    const s32 place = native::save_story_match_place(venue_nibble, static_cast<s32>(((u8)*P<u8>(P<void>(story_node_now_7) + 0xA) >> 4) & 7));

    const s32 story_node_now_8 = nm::story_node_now();
    nm::match_venue() = static_cast<u8>(place);
    if (((s32)*P<u8>(P<void>(story_node_now_8) + 0xA) & 0x80) != 0) {
        nm::story_match_extra_flags() = 1u;
    } else {
        nm::story_match_extra_flags() = 0u;
    }
    if (special_kind != 0) {
        nm::story_match_extra_flags() = (u16)((s32)nm::story_match_extra_flags() | 2);
    }

    const s32 story_node_now_9 = nm::story_node_now();
    native::wr_apply_rules_preset((s32)*P<u8>(P<void>(story_node_now_9) + 0xE));
    if (nm::state::story_rt().active) {
        const uint16_t cur_node = static_cast<uint16_t>(nm::story_node());
        native::career_arm_node_match(cur_node);
        // Optional match-start show opening (only for ring/arena matches, never backstage).
        if (place < 0x14) {
            native::story_try_arm_node_show_opening(cur_node, /*for_scene=*/false);
        }
    }
    native::gce_set_up_match_slots(0);
}

// func_800EF258_ovl_a (run_story_page_frame)
// Per-frame logic of the story page, keyed by story phase: selects which panel set is
// shown, scrolls the story chart, toggles the text box on up/down, and advances after the
// result screen.
void ovl_run_story_page_frame(void) {

    // Show a panel set and flip the text box state when up/down auto-repeats.
    auto handle_toggle_panel = [&](s32 panel_set) {
        (void)native::util_set_scene_panel_set(panel_set);
        const s32 up_or_down_repeat = (s32)nm::pad_repeat() & 0xC00;
        if (up_or_down_repeat != 0) {
            const s32 next_state = (s32)*P<u16>(nm::addr::text_box_state) ^ 1;
            *P<u16>(nm::addr::text_box_state) = (u16)next_state;
        }
    };

    // Dispatch on the story phase.
    const s32 story_phase = (s32)nm::story_phase();
    nm::story_page_word() = 8;
    const s32 story_phase_times_4 = story_phase * 4;
    if ((u32)story_phase < 0xCu) {
        switch (story_phase) {
        case 0:
            nm::story_page_word() = 0xF;
            native::util_set_scene_panel_set(1);
            native::maf_scroll_story_chart();
            break;
        case 1:
            handle_toggle_panel(2);
            break;
        case 2:
            native::maf_scroll_story_chart();
            [[fallthrough]];
        case 3:
            native::util_set_scene_panel_set(3);
            break;
        case 4:
        case 5:
            native::util_set_scene_panel_set(5);
            break;
        case 6:
            handle_toggle_panel(8);
            break;
        case 7:
            if (!native::logic_story_money_enabled()) {
                native::ssd_set_story_phase(8);
                if (nm::story_scene() != 0u) {
                    const s32 fe = nm::front_end_sequence();
                    if ((fe < 0x29 || fe > 0x2E) && fe != 0x22) {
                        native::gea_fill_cast_names((s32)nm::story_scene());
                    }
                } else {
                    nm::story_phase() = 9u;
                    (void)native::lkd_advance_story();
                }
                break;
            }
            if (native::chs_story_result_screen() != 0) {
                native::ssd_set_story_phase(8);
            }
            [[fallthrough]];
        case 8:
            if (!native::logic_story_money_enabled()) {
                if (nm::story_scene() != 0u) {
                    const s32 fe = nm::front_end_sequence();
                    if ((fe < 0x29 || fe > 0x2E) && fe != 0x22) {
                        native::gea_fill_cast_names((s32)nm::story_scene());
                    }
                } else {
                    nm::story_phase() = 9u;
                    (void)native::lkd_advance_story();
                }
                break;
            }
            native::util_set_scene_panel_set(6);
            break;
        case 10:
            native::util_set_scene_panel_set(9);
            break;
        case 11:
            if (!native::logic_story_money_enabled()) {
                nm::front_end_sequence() = 0x6D;
                break;
            }
            native::util_set_scene_panel_set(0xB);
            if (native::chs_story_result_screen() != 0) {
                nm::front_end_sequence() = 0x6D;
            } else {
            }
            break;
        default:
            break;
        }
    } else {
    }
}

// func_80106760_ovl_c (menus_overlay_start)
// Entry point of the menus overlay: start the menu system.
void ovl_menus_overlay_start(void) {
    native::menu_start_menus();
}

// func_80106760_ovl_d (editor_overlay_start)
// Entry point of the editor overlay: start the edit-mode scene.
void ovl_editor_overlay_start(void) {
    native::ovl_start_editor_scene();
}

// func_8010677C_ovl_d (editor_overlay_stop)
// Exit point of the editor overlay.
void ovl_editor_overlay_stop(void) {
    (void)native::util_set_three_800A10B0();
}

// func_801067B4_ovl_d (start_editor_scene)
// Set up the edit-mode scene: root bone, editor venue and the starting menu camera paths.
void ovl_start_editor_scene(void) {
    native::eng_init_bone(P<void>(nm::addr::menu_root_bone), 0, 0, 0, 0);
    native::mn_set_editor_venue();
    native::cam_set_menu_paths(P<P<s32>>(nm::addr::menu_start_camera_moves));
}

// func_8010684C_ovl_d (update_editor_actor)
// Per-frame update of an edit-mode preview actor: advance model loading, choose the wanted
// animation (a weapon hold pose when previewing weapons, the idle stand otherwise), restart
// the animation stream when the model becomes drawable, and attach or remove the weapon model.
void ovl_update_editor_actor(s32 actor) {

    const s32 scene_actors_base = *P<s32>(nm::addr::scene_actors);
    const P<void> actor_ptr(scene_actors_base + (actor * 0x318));

    // Model loading: all at once when requested, otherwise one step per frame.
    if (nm::actors_load_at_once() != 0) {
        do {
            nm::actor_load_lock() = 0;
            native::lkd_step_actor_model_load(actor);
        } while (nm::view::SceneActorView(actor_ptr).load_countdown() != 0);
    } else {
        native::lkd_step_actor_model_load(actor);
    }

    // Actor 0: when its load completes, ask the part editor to recheck.
    if (actor == 0) {
        if (nm::editor_actor_load_finishing() != 0) {
            native::mn_set_part_edit_recheck_flag();
            nm::editor_actor_load_finishing() = 0;
        } else {
            const s32 load_countdown = (s32)nm::view::SceneActorView(actor_ptr).load_countdown();
            if (load_countdown == 1) {
                nm::editor_actor_load_finishing() = load_countdown;
            }
        }
    }

    // Weapon preview: pick the hold animation for the weapon's kind.
    bool handled_weapon_preview = false;
    s32 actor_mode = 0;
    if ((nm::editor_preview_flags() & 2) != 0) {
        actor_mode = nm::actor_mode();
        if (actor_mode != -0x13) {
            const s32 weapon_id = (s32)nm::view::SceneActorView(actor_ptr).weapon();
            const s32 weapon_kind = (s32)*P<s8>(nm::addr::editor_weapon_hold_kinds + (u32)weapon_id);
            switch (weapon_kind) {
            case 0:
                nm::view::SceneActorView(actor_ptr).wanted_animation() = 0x3089;
                break;
            case 1:
                nm::view::SceneActorView(actor_ptr).wanted_animation() = 0x3073;
                break;
            case 2:
                nm::view::SceneActorView(actor_ptr).wanted_animation() = 0x306C;
                break;
            case 3:
                nm::view::SceneActorView(actor_ptr).wanted_animation() = 0x307A;
                break;
            case 4:
                nm::view::SceneActorView(actor_ptr).wanted_animation() = 0x446C;
                break;
            case 5:
                nm::view::SceneActorView(actor_ptr).wanted_animation() = 0x446E;
                break;
            case 6:
                nm::view::SceneActorView(actor_ptr).wanted_animation() = 0x446B;
                break;
            case 7:
                nm::view::SceneActorView(actor_ptr).wanted_animation() = 0x3202;
                break;
            default:
                break;
            }
            nm::view::SceneActorView(actor_ptr).anim_change() = 0;
            handled_weapon_preview = true;
        }
    } else {
        actor_mode = nm::actor_mode();
    }

    // No weapon preview: fall back to the standing animation.
    s32 wanted_anim = 0;
    if (!handled_weapon_preview && (actor_mode != -0x10) && ((nm::editor_preview_flags() & 2) == 0)) {
        wanted_anim = (s32)nm::view::SceneActorView(actor_ptr).wanted_animation();
        if (wanted_anim != 0x3089) {
            nm::view::SceneActorView(actor_ptr).wanted_animation() = 0x3089;
            nm::view::SceneActorView(actor_ptr).anim_change() = 0;
            nm::view::SceneActorView(actor_ptr).frame() = 0;
            wanted_anim = (s32)nm::view::SceneActorView(actor_ptr).wanted_animation();
        }
    } else {
        wanted_anim = (s32)nm::view::SceneActorView(actor_ptr).wanted_animation();
    }

    // Apply an animation change, then manage visibility and (re)start the animation stream.
    if ((s32)nm::view::SceneActorView(actor_ptr).animation() != wanted_anim) {
        const u16 prev_file = static_cast<u16>(nm::view::SceneActorView(actor_ptr).anim_file());
        nm::view::SceneActorView(actor_ptr).animation() = (s16)wanted_anim;
        nm::view::SceneActorView(actor_ptr).frame() = 0;
        nm::view::SceneActorView(actor_ptr).last_file() = prev_file;
    }

    if ((nm::view::SceneActorView(actor_ptr).mode_value_268() < 0) ||
        (nm::view::SceneActorView(actor_ptr).loaded_superstar() < 0)) {
        nm::view::SceneActorView(actor_ptr).draw_flags() = 0x80;
    } else if (nm::view::SceneActorView(actor_ptr).load_countdown() == 0) {
        if (nm::view::SceneActorView(actor_ptr).draw_flags() == 0x80) {
            const s32 cur_animation = (s32)nm::view::SceneActorView(actor_ptr).animation();
            const u32 anim_file_id = (u32)static_cast<s32>(native::ssd_actor_animation_file(P<void>((s32)actor_ptr.a), cur_animation));
            nm::view::SceneActorView(actor_ptr).anim_file() = (u16)anim_file_id;
            const s32 new_length = native::movex_anim_frames((s32)(s16)anim_file_id);
            const s32 stream_file = (s32)nm::view::SceneActorView(actor_ptr).anim_file();
            nm::view::SceneActorView(actor_ptr).frame() = 0;
            const s32 start_frame = (s32)nm::view::SceneActorView(actor_ptr).frame();
            nm::view::SceneActorView(actor_ptr).length() = (s16)new_length;
            nm::view::SceneActorView(actor_ptr).start_frame() = 0;
            native::chs_start_animation_stream((s32)(s16)actor, stream_file, start_frame);
            nm::view::SceneActorView(actor_ptr).light_request() = 1;
        }
        native::ovl_set_editor_actor_draw_flags(actor);
    }

    // Attach the previewed weapon model, or clear it when not previewing.
    if ((nm::editor_preview_flags() & 2) != 0) {
        const s32 actor_id = (s32)(s16)actor;
        const s32 weapon_model = (s32)(s16)((s32)(s8)static_cast<u8>(nm::view::SceneActorView(actor_ptr).built_weapon()) - 1);
        native::gwm_set_match_object_model(actor_id, actor_id, weapon_model, 0);
        native::cfg_update_match_object_models();
        return;
    }

    const s32 actor_id = (s32)(s16)actor;
    native::gwm_set_match_object_model(actor_id, actor_id, -1, 0);
}

// func_801091F0_ovl_c (menu_context)
// Current menu context value.
s32 ovl_menu_context(void) {
    return (s32)nm::menu_context();
}

// func_8010B254_ovl_c (set_scene_cast_superstar)
// Assign a superstar to a scene actor. For modes 6 and up the cast is recorded (name flash
// in mode -2), and a "champion" flag request shows the story belt only if the save data says
// this superstar and costume hold it. Returns the effective mode (clamped to 6).
s32 ovl_set_scene_cast_superstar(s32 actor, s32 superstar, s32 flags, s32 mode) {
    s32 result_mode = mode;
    *P<s32>(nm::addr::actor_modes + (u32)(actor * 4)) = -1;
    s32 cast_flags = flags;

    if (result_mode >= 6) {
        const s32 current_actor_mode = nm::actor_mode();
        if (current_actor_mode != -1) {
            if (current_actor_mode == -2) {
                nm::select_name_panel_flash_on() = 1;
                const s32 ordinal = native::roster_id_to_ord(superstar);
                native::misc_request_text(ordinal | (((cast_flags & 3) << 0x10) | 0x3100), 0, 0, 0, 4);
            }
            result_mode = 6;
            // Belt request: resolve against the title holder / partner stored in the save.
            if ((cast_flags & 0x1F00) == 0x1F00) {
                cast_flags &= ~0x1F00;
                native::ssd_set_belt_model(0, 0, -1);
                nm::belt_carrier_titles() = -1;
                const s32 context = native::ovl_menu_context();
                if (context == 8) {
                    const s32 story_belt_s8 = (s32)*P<s8>(nm::addr::story_belt);
                    if (story_belt_s8 < 7) {
                        if ((native::ovl_item_unlock_state(8, story_belt_s8, 0) & 0xFF) != 0) {
                            native::gea_load_titles_from_save();
                            const u32 title_offset = (u32)(story_belt_s8 * 0x34);
                            const s32 holder = native::roster_ord_to_id((s32)nm::view::TitleRecordView(kTitlesAddr + title_offset).holder());
                            if ((holder == superstar) &&
                                ((s32)nm::view::TitleRecordView(kTitlesAddr + title_offset).holder_costume() == (cast_flags & 3))) {
                                native::ssd_set_belt_model(0, 0, story_belt_s8);
                            } else {
                                const s32 partner = native::roster_ord_to_id((s32)nm::view::TitleRecordView(kTitlesAddr + title_offset).partner());
                                if ((partner == superstar) &&
                                    ((s32)nm::view::TitleRecordView(kTitlesAddr + title_offset).partner_costume() == (cast_flags & 3))) {
                                    native::ssd_set_belt_model(0, 0, story_belt_s8);
                                }
                            }
                        }
                    }
                }
            }
            const u32 actor_offset = (u32)(actor * 4);
            *P<s32>(nm::addr::actor_modes + actor_offset) = superstar;
            *P<s32>(nm::addr::scene_cast_costumes + actor_offset) = cast_flags;
        }
    }
    return result_mode;
}

// func_8010B468_ovl_c (set_scene_cast_from_match_slot)
// Cast a scene actor from a match slot, merging the slot's costume word into `flags`.
s32 ovl_set_scene_cast_from_match_slot(s32 actor, s32 slot, s32 flags, s32 mode) {

    const u32 slot_offset = (u32)(slot * 4);
    const s32 slot_belt_flags = *P<s32>(nm::addr::match_slot_costumes + slot_offset);
    const s32 superstar = *P<s32>(nm::addr::match_slot_superstars + slot_offset);
    const s32 combined_flags = slot_belt_flags | flags;
    return nm_arg<s32>(native::ovl_set_scene_cast_superstar(actor, superstar, combined_flags, mode));
}

// func_801100B4_ovl_c (put_winner_in_first_slots)
// Copy the winning entrant's superstar, costume and controller into the first match slot(s):
// taken from the later slots in a two-entrant bracket match, otherwise from the pick tables
// (two picks per entrant in tag matches). Also sets the slot difficulty from the options.
void ovl_put_winner_in_first_slots(s32 entrant) {
    const s32 match_type = nm::match_type();
    if (((match_type & 0x80000) != 0) && ((s32)nm::entrant_count() == 2)) {
        if (entrant != 0) {
            if ((match_type & 2) != 0) {
                const s32 costume_2 = nm::match_slot_costume_2();
                const s32 superstar_3 = nm::match_slot_superstar_3();
                const s32 costume_3 = nm::match_slot_costume_3();
                const s32 controller_2 = nm::match_slot_controller_2();
                nm::match_slot_superstars() = nm::match_slot_superstar_2();
                nm::match_slot_costumes() = costume_2;
                nm::match_slot_superstar_1() = superstar_3;
                nm::match_slot_costume_1() = costume_3;
                nm::match_slot_controllers() = controller_2;
            } else {
                const s32 costume_1 = nm::match_slot_costume_1();
                const s32 controller_1 = nm::match_slot_controller_1();
                nm::match_slot_superstars() = nm::match_slot_superstar_1();
                nm::match_slot_costumes() = costume_1;
                nm::match_slot_controllers() = controller_1;
            }
        }
    } else if ((nm::match_type() & 2) != 0) {
        const s32 first_pick = entrant * 2;
        nm::match_slot_superstars() = native::sh_pick_superstar(first_pick);
        const s32 second_pick = first_pick + 1;
        nm::match_slot_costumes() = native::mn_pick_costume(first_pick);
        nm::match_slot_superstar_1() = native::sh_pick_superstar(second_pick);
        nm::match_slot_costume_1() = native::mn_pick_costume(second_pick);
        nm::match_slot_controllers() = nm_arg<s32>(native::ctrl_pick_controller(first_pick));
    } else {
        nm::match_slot_superstars() = native::sh_pick_superstar(entrant);
        nm::match_slot_costumes() = native::mn_pick_costume(entrant);
        nm::match_slot_controllers() = native::ctrl_pick_controller(entrant);
        nm::match_slot_superstar_1() = 0;
    }
    nm::slot_difficulty() = (s16)nm::option_9468();
}

// func_8011B190_ovl_c (step_move_preview_actor)
// Step one actor of the move preview. The lead actor (0) decides when the sequence loops or
// alternates steps; partners follow its frame. Picks the animation for the current step and
// restarts the animation stream when the frame position was changed.
void ovl_step_move_preview_actor(s32 actor) {

    const P<void> lead_actor = nm::scene_actors();
    s32 step_index = nm::scene_men_count() & 0xF;
    const u32 actor_offset = (u32)(actor * 4);
    const s32 actor_phase = *P<s32>(nm::addr::entrance_actor_phases + actor_offset);
    const P<void> actor_ptr = lead_actor + (actor * 0x318);
    s32 wanted_anim = (s32)nm::view::SceneActorView(actor_ptr).wanted_animation();

    // Phase below -1: restart this actor at its mark.
    if (actor_phase < -1) {
        native::hfs_place_preview_actor_on_turn(actor, 0);
        step_index = 0;
        nm::view::SceneActorView(actor_ptr).frame() = 0;
        *P<s32>(nm::addr::entrance_actor_phases + actor_offset) = 0;
    // Lead actor: at the end of the animation choose the next step or restart the sequence.
    } else if (actor == 0) {
        const s32 cur_frame = (s32)nm::view::SceneActorView(actor_ptr).frame();
        const s32 cur_length = (s32)nm::view::SceneActorView(actor_ptr).length();
        nm::move_preview_men_count() = step_index;
        if (cur_frame >= cur_length) {
            if ((nm::move_preview_flags() & 0x01000000) != 0) {
                step_index ^= 1;
            } else if (nm::preview_man_animation_2() != 0) {
                const s32 next_step = step_index + 1;
                step_index = (next_step < 3) ? next_step : 0;
            }
            if (nm::view::SceneActorView(actor_ptr).frame() ==
                nm::view::SceneActorView(actor_ptr).length()) {
                if (step_index == 0) {
                    native::hfs_place_preview_actor_on_turn(actor, 0);
                    native::agm_place_preview_actor_by_camera(actor, 0);
                }
                nm::view::EntrancePhaseTriadView(nm::addr::entrance_actor_phases).p2() = 1;
                nm::view::EntrancePhaseTriadView(nm::addr::entrance_actor_phases).p1() = 1;
                *P<s32>(nm::addr::entrance_actor_phases) = 1;
            } else {
                nm::scene_men_count() = (nm::scene_men_count() & 0xFF0) + step_index;
            }
        }
    // Other actors: wait at the end of a shorter animation, never run ahead of the lead.
    } else {
        const s32 cur_frame = (s32)nm::view::SceneActorView(actor_ptr).frame();
        const s32 cur_length = (s32)nm::view::SceneActorView(actor_ptr).length();
        if (cur_frame >= cur_length) {
            if ((actor_phase == 0) && (cur_length < (s32)nm::view::SceneActorView(lead_actor).length())) {
                if (cur_frame == cur_length) {
                    native::hfs_place_preview_actor_on_turn(actor, 1);
                } else {
                    native::mn_set_preview_actor_angle(actor);
                    *P<s32>(nm::addr::entrance_actor_phases + actor_offset) = -1;
                    wanted_anim = -9;
                }
            }
        } else {
            const s32 lead_frame = (s32)nm::view::SceneActorView(lead_actor).frame();
            if (lead_frame < cur_frame) {
                nm::view::SceneActorView(actor_ptr).frame() = (s16)lead_frame;
            }
        }
    }

    // Countdown phases reposition the actor; phase 0 selects the animation for the step.
    const s32 phase_after = *P<s32>(nm::addr::entrance_actor_phases + actor_offset);
    if (phase_after > 0) {
        *P<s32>(nm::addr::entrance_actor_phases + actor_offset) = phase_after - 1;
        const bool has_anim_2 = (nm::preview_man_animation_2() != 0);
        if ((has_anim_2 && (step_index == 2)) || (step_index == 0)) {
            native::hfs_place_preview_actor_on_turn(actor, 0);
        }
    } else if (phase_after == 0) {
        if (step_index != 0) {
            if ((nm::move_preview_flags() & 0x01000000) != 0) {
                wanted_anim = nm::preview_man_animation() + 1;
            } else {
                wanted_anim = nm::preview_man_animation_2() + actor + ((step_index - 1) * 2);
            }
        } else {
            wanted_anim = nm::preview_man_animation() + actor;
        }
    }

    // Commit an animation change, or resync the stream after a frame jump.
    if ((s32)nm::view::SceneActorView(actor_ptr).wanted_animation() != wanted_anim) {
        nm::view::SceneActorView(actor_ptr).wanted_animation() = (s16)wanted_anim;
        nm::view::SceneActorView(actor_ptr).anim_change() = (step_index != 0) ? 1 : 0;
        return;
    }

    const s32 frame_now = (s32)nm::view::SceneActorView(actor_ptr).frame();
    if (frame_now != (s32)nm::view::SceneActorView(actor_ptr).start_frame()) {
        const s32 anim_file = (s32)nm::view::SceneActorView(actor_ptr).anim_file();
        const s32 stream_frame = (s32)nm::view::SceneActorView(actor_ptr).frame();
        nm::view::SceneActorView(actor_ptr).start_frame() = (s16)frame_now;
        native::chs_start_animation_stream((s32)(s16)actor, anim_file, stream_frame);
    }
}

// func_8011BF68_ovl_c (init_sprite_rect)
// Initialise a sprite vertex: position, z = 0, and texture coordinates in 10.5 fixed point.
void ovl_init_sprite_rect(P<void> rect, s32 x, s32 y, s32 tex_s, s32 tex_t) {
    nm::view::VertexView(rect).x() = (s16)x;
    nm::view::VertexView(rect).y() = (s16)y;
    nm::view::VertexView(rect).z() = 0;
    nm::view::VertexView(rect).s() = (s16)(tex_s << 5);
    nm::view::VertexView(rect).t() = (s16)(tex_t << 5);
}

// func_8011C3E4_ovl_b (draw_burst_sprite_frame)
// Draw one frame of a burst effect sprite; frames 0x13 and above use the second sprite sheet.
// arg0 points at the display-list cursor, which is advanced.
void ovl_draw_burst_sprite_frame(P<s32> arg0, s32 arg1) {
    s32 frame_idx = arg1;
    u32 dl_cursor = static_cast<u32>(*arg0);
    u32 sprite = 0u;
    if (frame_idx >= 0x13) {
        sprite = nm::addr::effect_kind_10_sprite;
        frame_idx -= 0x13;
    } else {
        sprite = nm::addr::effect_kind_4_sprite;
    }
    native::awa_draw_effect_sprite_frame_dl(dl_cursor, static_cast<u32>(frame_idx), P<void>(sprite));
    *arg0 = static_cast<s32>(dl_cursor);
}

// func_8011E274_ovl_d (reload_roster_record_into_editor)
// Rebuild the roster record of the superstar being edited and copy it back into the editor:
// bit 0 of `parts` reloads names, weight, height, music, video and photo; bit 1 reloads the
// unpacked looks into the preview actor and requests a rebuild.
void ovl_reload_roster_record_into_editor(P<void> editor, s32 parts) {
    u8 rec[0x4E]{};
    u8 unpacked_looks[0x40]{};

    // Build the record from the roster files and unpack its looks into host memory.
    native::menu_load_roster_files();
    native::roster_build_record_host((s32)*P<s32>(editor + kEditorSuperstar), (s32)*P<s32>(editor + kEditorCostume), rec);
    native::menu_free_roster_files();

    // Stage the 0x17-byte packed looks block briefly through editor+0x268 so parts_unpack_host
    // sees every folder/built-in/extended key hook without needing RDRAM stack scratch.
    const u32 stage_addr = editor.a + 0x268u;
    u8 saved_stage[0x17];
    for (u32 i = 0; i < 0x17u; ++i) {
        saved_stage[i] = *P<u8>(stage_addr + i);
        *P<u8>(stage_addr + i) = rec[0x31u + i];
    }
    native::parts_unpack_host(static_cast<s32>(stage_addr), unpacked_looks);
    for (u32 i = 0; i < 0x17u; ++i) {
        *P<u8>(stage_addr + i) = saved_stage[i];
    }

    auto copy_cstr_to_rdram = [](const u8* src, u32 dst) {
        for (u32 i = 0;; ++i) {
            *P<u8>(dst + i) = src[i];
            if (src[i] == 0u) break;
        }
    };

    // Names and profile values.
    if ((parts & 1) != 0) {
        copy_cstr_to_rdram(rec + 0x00u, editor.a + 0x268u);
        copy_cstr_to_rdram(rec + 0x15u, editor.a + 0x27Du);
        copy_cstr_to_rdram(rec + 0x20u, editor.a + 0x288u);

        const u16 weight_val = static_cast<u16>((static_cast<u32>(rec[0x48u]) << 8) | static_cast<u32>(rec[0x49u]));
        const P<void> preview_actors = P<void>(nm::view::EditorStateView(editor).actors());
        nm::view::EditorStateView(editor).profile_weight() = weight_val;
        nm::view::EditorStateView(editor).profile_height() = rec[0x4Au];
        nm::view::EditorStateView(editor).profile_music_flag() = rec[0x4Bu];
        nm::view::EditorStateView(editor).profile_video_flag() = rec[0x4Cu];
        nm::view::SceneActorView(preview_actors).wanted_photo() = unpacked_looks[0x3Cu];
        const P<void> preview_actors_reload = *P<P<void>>(editor + kEditorPreviewActors);
        nm::view::SceneActorView(preview_actors_reload).built_photo() = unpacked_looks[0x3Cu];
    }

    // Looks: copy 0x3F bytes into the preview actor's wanted looks while preserving its photo.
    if ((parts & 2) != 0) {
        const P<void> preview_actors_2 = *P<P<void>>(editor + kEditorPreviewActors);
        const u32 dst_addr = preview_actors_2.a + nm::field::SceneActor::wanted_looks;
        const u8 saved_photo = static_cast<u8>(nm::view::SceneActorView(preview_actors_2).wanted_photo());

        for (u32 i = 0; i < 0x3Fu; ++i) {
            *P<u8>(dst_addr + i) = unpacked_looks[i];
        }
        nm::state::on_rdram_write_range(dst_addr, 0x3Fu);

        const P<void> preview_actors_w = *P<P<void>>(editor + kEditorPreviewActors);
        nm::view::SceneActorView(preview_actors_w).wanted_photo() = saved_photo;
        const P<void> preview_actors_b = *P<P<void>>(editor + kEditorPreviewActors);
        nm::view::SceneActorView(preview_actors_b).built_photo() = saved_photo;
        const P<s32> next_screen_words = *P<P<s32>>(editor + kEditorNextScreenWords);
        *next_screen_words = -0xF;
    }
}

// func_80127DCC_ovl_c (draw_profile_row)
// Draw one row of the superstar profile page: resolve the row's text by row kind, draw its
// button label with dimming and slide fade, then the value text or the sliding field.
// Advances the display-list cursor at *gfx.
void ovl_draw_profile_row(P<P<s32>> gfx, P<void> row) {
    s32 x_span_left = 0;
    s32 x_span_right = 0;
    s32 y_span_top = 0;
    s32 y_span_bottom = 0;
    u32 dl_cursor = *P<u32>(gfx.a);
    s32 btn_table_idx = 0;
    s32 quad_h = 0;
    s32 field_right_x = 0;
    s32 text_flags = 0x8030;

    const P<void> style = nm::view::MenuRowView(row).style();
    const s32 label = (s32)nm::view::MenuRowView(row).label();
    s32 profile_field = -1;
    const P<void> style_points = nm::view::RowStyleView(style).points();
    const s32 row_kind = label & 0xFF7F;
    s32 text_ptr = 0;

    // Work out the text and the profile field index for this row kind.
    bool recognized = true;
    if ((u32)(row_kind - 0x510D) < 4u) {
        text_ptr = nm_arg<s32>(native::glc_card_info_text(row_kind));
    } else {
        switch (row_kind) {
        case 0x5100: {
            const s32 kind_data = (s32)nm::view::MenuRowView(row).kind_data();
            text_ptr = native::menu_superstar_name(kind_data & 0xFFF, static_cast<s32>((kind_data >> 0xC) & 3));
            break;
        }
        case 0x5101:
            text_ptr = nm::edit_costume_record();
            break;
        case 0x5102:
            text_ptr = (s32)nm::addr::profile_name_buffer;
            break;
        case 0x5103:
            text_ptr = (s32)nm::addr::profile_short_name_text;
            break;
        case 0x5104: {
            const s32 list_top = (s32)nm::view::MenuRowView(row).list_top();
            text_ptr = list_top | (s32)0xC0000000u;
            if (list_top >= 0x60) {
                text_ptr = nm_arg<s32>(native::story_card_text(0xF316));
            } else {
                text_flags |= 0x800;
            }
            profile_field = 0;
            break;
        }
        case 0x5105: {
            const s32 list_top = (s32)nm::view::MenuRowView(row).list_top();
            text_ptr = list_top | (s32)0xC0000000u;
            if (list_top >= 0x19B) {
                text_ptr = nm_arg<s32>(native::story_card_text(0xF316));
            } else {
                text_flags |= 0x840;
            }
            profile_field = 1;
            break;
        }
        case 0x5106:
            profile_field = 2;
            break;
        case 0x5107:
            profile_field = 3;
            break;
        case 0x5108:
            profile_field = 4;
            break;
        case 0x5109:
            profile_field = 5;
            break;
        case 0x510A:
            profile_field = 6;
            break;
        default:
            recognized = false;
            break;
        }
    }

    if (!recognized) {
        return;
    }

    // Profile fields: fetch the choice text and the slide blend while the row is sliding.
    s32 slide_blend = 0;
    if (profile_field >= 0) {
        if ((profile_field != 6) && (text_ptr == 0)) {
            const s32 choice_text_id = static_cast<s32>(native::ui_profile_choice_text_id(profile_field, (s32)nm::view::MenuRowView(row).list_top()));
            text_ptr = nm_arg<s32>(native::story_card_text(choice_text_id));
        }
        if (nm::view::MenuRowView(row).kind_data() != 0u) {
            slide_blend = -(s32)nm::view::MenuRowView(row).slide_offset();
            if (slide_blend <= 0) {
                slide_blend += 0x7F;
            }
        }
    }

    // Row geometry from the style points; the field grows in over 20 steps.
    const s32 field_progress = native::sh_field_kind(row_kind);
    if (field_progress == 0) {
        return;
    }

    const s32 pt4_x = (s32)*P<s16>(style_points + nm::field::RowStylePoint::x + (4 * 8));
    const s32 btn_entry = (s32)*P<u16>(kProfileRowButtonTable + (u32)((row_kind & 0x7F) * 2));
    x_span_left = pt4_x;
    y_span_top = (s32)*P<s16>(style_points + nm::field::RowStylePoint::y + (4 * 8));
    const s32 pt5_x = (s32)*P<s16>(style_points + nm::field::RowStylePoint::x + (5 * 8));
    x_span_right = pt5_x;
    y_span_bottom = (s32)*P<s16>(style_points + nm::field::RowStylePoint::y + (5 * 8));
    if (field_progress < 0x14) {
        x_span_right = pt4_x + (((pt5_x - pt4_x) * field_progress) / 20);
    }
    field_right_x = x_span_right;

    // Button label: combine mode, optional dim colour, picture, quad, label text.
    if (btn_entry != 0) {
        nm::view::Span2iView(dl_cursor).start() = (s32)0xFC5196A3u;
        nm::view::Span2iView(dl_cursor).end() = 0x112CFE7F;
        const s32 pt2_x = (s32)*P<s16>(style_points + nm::field::RowStylePoint::x + (2 * 8));
        dl_cursor += 8u;
        x_span_left = pt2_x;
        const s32 quad_w = (s32)nm::view::ALEnvMixerView(style_points).cvol_l();
        const s32 unlit = (s32)nm::view::MenuRowView(row).unlit();
        btn_table_idx = (btn_entry & 0xFF) * 2;
        quad_h = (s32)nm::view::ALEnvMixerView(style_points).cvol_r();

        if (unlit != 0) {
            u32 level = 0;
            s32 prim_alpha = 0;
            if ((nm::view::MenuRowView(row).label() & 0x80u) != 0u) {
                const s32 slide_offset = (s32)nm::view::MenuRowView(row).slide_offset();
                level = nm::view::MenuRowView(row).unlit();
                const s32 alpha = (s32)nm::view::MenuRowView(row).alpha();
                if (slide_offset <= 0) {
                    prim_alpha = (alpha * (slide_offset + 0x7F)) / 127;
                } else {
                    prim_alpha = (alpha * slide_offset) / 127;
                }
            } else {
                level = nm::view::MenuRowView(row).unlit();
                prim_alpha = (s32)nm::view::MenuRowView(row).alpha();
            }
            native::ui_write_grey_prim_colour(P<void>(dl_cursor), (s32)level, prim_alpha);
            dl_cursor += 8u;
        }

        const u32 btn_tex_id = *P<u16>(nm::addr::button_label_texts + (u32)(btn_table_idx * 2));
        (void)native::gta_load_menu_picture_block_dl(dl_cursor, (s32)btn_tex_id);
        if (slide_blend == 0) {
            native::core_add_table_wobble_native((s32)nm::view::MenuRowView(row).wobble_phase(), x_span_left, x_span_right, y_span_top, y_span_bottom);
        }
        native::tfs_draw_quad_from_spans_dl(dl_cursor, x_span_left, x_span_right, y_span_top, y_span_bottom, 0, 0, quad_w, quad_h);

        if (nm::view::MenuRowView(row).unlit() != 0u) {
            s32 prim_alpha = 0;
            if ((nm::view::MenuRowView(row).label() & 0x80u) != 0u) {
                const s32 slide_offset = (s32)nm::view::MenuRowView(row).slide_offset();
                const s32 alpha = (s32)nm::view::MenuRowView(row).alpha();
                if (slide_offset > 0) {
                    prim_alpha = (alpha * slide_offset) / 127;
                } else {
                    prim_alpha = (alpha * (slide_offset + 0x7F)) / 127;
                }
            } else {
                prim_alpha = (s32)nm::view::MenuRowView(row).alpha();
            }
            native::ui_write_grey_prim_colour(P<void>(dl_cursor), 0, prim_alpha);
            dl_cursor += 8u;
        }

        u32 row_text_index = 0;
        bool draw_row_text = false;
        if (row_kind == 0x5100) {
            const s32 kind_data_2 = (s32)nm::view::MenuRowView(row).kind_data();
            row_text_index = (u32)(((kind_data_2 >> 0xC) & 3) + 0xF072);
            draw_row_text = true;
        } else {
            row_text_index = *P<u16>(nm::addr::button_label_row_text_indexes + (u32)(btn_table_idx * 2));
            if (row_text_index != 0u) {
                draw_row_text = true;
            }
        }
        if (draw_row_text) {
            native::menu_draw_row_text_from_table_dl(dl_cursor, (s32)row.a, (s32)style_points.a, (s32)row_text_index, 0);
        }

        native::ui_write_grey_prim_colour(P<void>(dl_cursor), 0, (s32)nm::view::MenuRowView(row).alpha());
        dl_cursor += 8u;
    }

    // Value text: the sliding field row while animating, else the text picture in its span.
    s32 text_span_w = (s32)nm::view::ALEnvMixerView(style_points).rratm();
    if (field_progress < 0x14) {
        text_span_w = (text_span_w * field_progress) / 20;
    }

    if (slide_blend != 0) {
        *P<u32>(gfx.a) = dl_cursor;
        native::gcf_draw_profile_field_row(P<s32>(gfx.a), P<void>((s32)row.a), slide_blend, profile_field, field_right_x, text_span_w);
        dl_cursor = *P<u32>(gfx.a);
    } else if (text_ptr != 0) {
        const s32 picture = native::tfs_menu_text_picture(text_ptr, text_flags);
        if (picture != 0) {
            native::awa_load_shared_palette_dl(dl_cursor);
            x_span_right -= 4;
            x_span_left = (s32)*P<s16>(style_points + nm::field::RowStylePoint::x + (4 * 8));
            native::rom_draw_menu_picture_in_span_dl(dl_cursor, P<void>(picture), x_span_left, x_span_right, y_span_top, y_span_bottom, 0, text_span_w);
        }
    }

    *P<u32>(gfx.a) = dl_cursor;
}

// func_8012CED4_ovl_d (preview_actor_at_event_frame)
// 1 when the preview actor is exactly one frame past its wanted animation's event frame
// (animations without an event frame return 0).
s32 ovl_preview_actor_at_event_frame(P<void> editor, s32 actor) {
    const s32 actor_offset = actor * 0x318;
    const P<void> actor_ptr_a((u32)actor_offset + (u32)*P<s32>(editor + kEditorPreviewActors));
    nm::AnimDetails animation_record{};
    native::movex_anim_details_native(animation_record, (s32)nm::view::SceneActorView(actor_ptr_a).wanted_animation());

    s32 result = 0;
    const u8 event_frame = animation_record.byte_at(0x08u);
    if ((event_frame != 0u) && (event_frame != 0xFFu)) {
        const P<void> actor_ptr_b((u32)actor_offset + (u32)*P<s32>(editor + kEditorPreviewActors));
        result = ((s32)nm::view::SceneActorView(actor_ptr_b).frame() == ((s32)event_frame + 1)) ? 1 : 0;
    }
    return result;
}

// func_80144FE0_ovl_d (empty_80144FE0)
// Empty stub kept for address traceability; the original function did nothing.
void ovl_empty_80144FE0(void) {
}

} // namespace native
