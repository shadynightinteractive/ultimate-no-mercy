// native_rom_hook_orig_match.cpp -- Clean native C++ original-tier and hook-original
// implementations for match gameplay, arena/stage setup, menus, crowd cues, and Story Mode
// roster selection (20 functions).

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
#include "nm_libultra.h"

bool arcade_arenas_no_crowd();

namespace native {

// Packs a superstar's costume and identity record into the compact 0x44-byte save format:
// copies the 0x17-byte appearance block, 7-bit packs the three name strings (ring name,
// short name, and profile text), and bit-packs the four trailing attribute fields.
void orig_pack_costume_for_save(s32 destination, s32 record) {
    s32 bit_pos = 0;

    native::mem_copy_memory(record + 0x31, destination + 0x2D, 0x17);
    native::tfs_pack_text_7bit(destination, P<u8>((u32)record), 0x14);
    native::tfs_pack_text_7bit(destination + 0x12, P<u8>((u32)(record + 0x15)), 0xA);
    native::tfs_pack_text_7bit(destination + 0x1B, P<u8>((u32)(record + 0x20)), 0x10);

    const s32 packed_bits = destination + 0x29;
    native::mem_zero_bytes(packed_bits, 4);

    const u32 rec_addr = (u32)record;
    native::qcs_pack_bits_native((s32)nm::ref<u16>(rec_addr + 0x48u), (s32)(u8)nm::costume_save_bit_width_0(), packed_bits, bit_pos);
    native::qcs_pack_bits_native((s32)nm::ref<u8>(rec_addr + 0x4Au), (s32)(u8)nm::costume_save_bit_width_1(), packed_bits, bit_pos);
    native::qcs_pack_bits_native((s32)nm::ref<u8>(rec_addr + 0x4Bu), (s32)(u8)nm::costume_save_bit_width_2(), packed_bits, bit_pos);
    native::qcs_pack_bits_native((s32)nm::ref<u8>(rec_addr + 0x4Cu), (s32)(u8)nm::costume_save_bit_width_3(), packed_bits, bit_pos);
}

// Awards spirit meter changes to both the attacker and recipient of a landed move using
// the move record cached on `holder`. Applies the low-stamina comeback bonus and each
// wrestler's personality spirit modifier when active, clamping attacker gain at zero.
void orig_award_move_spirit(P<void> attacker, P<void> man, P<void> holder) {
    const nm::view::WrestlerView atk(attacker);
    const nm::view::WrestlerView holder_v(holder);
    s32 attacker_gain = (s32)(s8)(u8)holder_v.taken_rec_byte(7u);
    if ((s32)atk.state() != 0x49 && (s16)atk.stamina() < 0x31) {
        attacker_gain += 3;
    }
    if (((u8)atk.look_bits() & 2u) != 0u) {
        const s32 personality = (s32)(s8)(u8)nm::view::MatchInfoView(atk.match_info()).personality();
        const s32 adjusted = attacker_gain + (s32)nm::ref<s8>(nm::addr::spirit_bonus_by_personality + (u32)personality);
        attacker_gain = (adjusted < 0) ? 0 : adjusted;
    }
    native::crowd_add_to_spirit(attacker, attacker_gain);

    const nm::view::WrestlerView target(man);
    s32 man_gain = (s32)(s8)(u8)holder_v.taken_rec_byte(8u);
    if (((u8)target.look_bits() & 2u) != 0u) {
        const s32 personality = (s32)(s8)(u8)nm::view::MatchInfoView(target.match_info()).personality();
        man_gain += (s32)nm::ref<s8>(nm::addr::spirit_bonus_by_personality + (u32)personality);
    }
    native::crowd_add_to_spirit(man, man_gain);
}

// Picks the Story Mode challenger cast code for championship `belt` from its three-slot
// challenger table, skipping candidates whose superstar ID already holds the champion or
// partner title slot and falling back to the third entry if both earlier ones are taken.
u32 orig_pick_belt_challenger(s32 belt) {
    const u32 entry_addr = nm::addr::belt_challenger_casts + (u32)(belt * 6);
    const u32 champion_0 = (u32)(u16)nm::story_champion();
    const u32 champion_1 = (u32)(u16)nm::story_partner();

    const u32 first = (u32)nm::ref<u16>(entry_addr);
    const u32 first_id = first & 0xFFFu;
    if (first_id != champion_0 && first_id != champion_1) {
        return first;
    }

    const u32 second = (u32)nm::ref<u16>(entry_addr + 2u);
    const u32 second_id = second & 0xFFFu;
    if (second_id != champion_0 && second_id != champion_1) {
        return second;
    }

    return (u32)nm::ref<u16>(entry_addr + 4u);
}

// Processes any pending story or intro stage build request, then reveals either the main
// ring arena (stages 0-9) or the close-up/backstage scene (stages 10-24) and opens the
// letterbox bars unless `keep_hidden` is set or no valid stage is selected.
void orig_build_pending_scene_stage(s32 keep_hidden) {
    if ((s16)nm::stage_pending() != 0) {
        native::arena_scene_entry((s32)(s16)nm::scene_stage());
        nm::stage_pending() = 0;
    }

    if (keep_hidden != 0) {
        nm::intro_set() = 0x3FF;
        return;
    }

    const s32 wanted = (s32)(s16)nm::scene_stage();
    if (wanted >= nm::consts::kFirstInvalidSceneId) {
        nm::intro_set() = 0x3FF;
        return;
    }

    if (wanted < nm::consts::Area::kFirstBackstageArea) {
        native::scene_show_arena(1);
    } else {
        native::close_scene_show(1);
    }
    nm::intro_set() = 0;
}

// Restores the four announce-table piece bones to their intact translation offsets from
// the active arena table base, unhides each piece, and clears the broken-table state flag.
void orig_func_8001B0B8(void) {
    for (u32 i = 0; i < 4u; ++i) {
        const u32 pos_base = lift_bases.arena_table + 0xB8u + i * nm::consts::RecordSize::kVec3f;
        const s32 tx = nm::ref<s32>(pos_base);
        const s32 ty = nm::ref<s32>(pos_base + 4u);
        const s32 tz = nm::ref<s32>(pos_base + 8u);

        const u32 bone_addr = nm::addr::announce_table_bones + i * nm::consts::RecordSize::kBone;
        native::math_mtx_translate(P<void>(bone_addr + nm::consts::RecordSize::kBoneMatrixOffset), tx, ty, tz);

        const nm::view::BoneView bone(bone_addr);
        bone.hidden() = (u8)((u8)bone.hidden() & static_cast<u8>(~nm::consts::WrestlerFlags::Misc::kBoneHidden));
    }
    nm::break_table_state() = 0;
}

// Initializes the arena geometry for venue `arg0`: sets up ring ropes and then builds
// either a close-up/backstage scene (venues >= 10 except 30) using the relocated close-scene
// transform table or the standard ring arena.
void orig_func_8001B220(s32 arg0) {
    const s32 venue = (s32)(s16)arg0;
    nm::arena_models_built() = 0;
    nm::close_scene_built() = 0;

    native::phys_set_up_ring_ropes(venue);

    if (venue >= nm::consts::Area::kFirstBackstageArea && venue != nm::consts::Area::kPracticeVenue) {
        nm::close_scene_built() = 1;
        native::scene_show_arena(0);

        const s32 close_idx = (s32)(s16)(arg0 - nm::consts::Area::kFirstBackstageArea);
        const u32 vec_base = lift_bases.arena_close + 0x690u + (u32)(close_idx * 0x10);

        nm::camera_area() = (s16)arg0;
        native::close_scene_build(close_idx, 0x3F800000 /* 1.0f */, P<void>(vec_base));
        return;
    }

    nm::arena_models_built() = 1;
    native::ring_build(venue);
}

// Resets the six breakable backstage/close-up scene piece bones to their starting Y rotation
// and position for the current close-up scene, unhides them, restores draw depth biases, and
// clears the break animation counters.
void orig_func_8001F088(void) {
    for (u32 i = 0; i < 6u; ++i) {
        const u32 bone_addr = nm::addr::backstage_break_piece_bones + i * nm::consts::RecordSize::kBone;
        const P<void> matrix(bone_addr + nm::consts::RecordSize::kBoneMatrixOffset);

        const s32 angle_idx = (s32)(s16)nm::closeup_scene_index();
        const f32 angle = (f32)nm::ref<s32>(lift_bases.arena_close + 0x2684u + (u32)(angle_idx * 4));
        native::awa_make_rotation_y(matrix, angle);

        const s32 pos_idx = (s32)(s16)nm::closeup_scene_index();
        const u32 pos_base = lift_bases.arena_close + 0x25D0u + static_cast<u32>(pos_idx) * nm::consts::RecordSize::kVec3f;
        native::math_mtx_set_translation(matrix, nm::ref<s32>(pos_base), nm::ref<s32>(pos_base + 4u), nm::ref<s32>(pos_base + 8u));

        const nm::view::BoneView bone(bone_addr);
        bone.hidden() = (u8)((u8)bone.hidden() & static_cast<u8>(~nm::consts::WrestlerFlags::Misc::kBoneHidden));
        nm::view::DrawObjectView(bone.draw_object()).depth_bias() = (i == 0u || i == 3u) ? 60.0f : 80.0f;
    }

    nm::break_phase() = 0;
    nm::break_frame_count() = 0;
}

// Configures the NUMBER menu screen (screen 9) for Royal Rumble entrant count, tournament
// or match participant count, or PPV card match count, initializing the number spinner row,
// setting its caption label, and resetting list scroll tops.
s32 orig_set_up_number_page(void) {
    const nm::view::MenuRowView rows((u32)nm::number_screen_rows());
    s32 count;
    if (native::ovl_menu_context() == 2) {
        count = 0;
    } else if ((static_cast<u32>(static_cast<s32>(nm::match_type())) & nm::consts::MatchType::kRoyalRumble) != 0u) {
        count = (s32)(s16)nm::mode_number();
    } else {
        count = (s32)(s16)nm::entrant_count();
    }
    native::glc_init_number_row(rows.ptr(), count);

    const u32 match_type = static_cast<u32>(static_cast<s32>(nm::match_type()));
    s32 label = 0x902;
    if ((match_type & nm::consts::MatchType::kRoyalRumble) == 0u) {
        if ((match_type & nm::consts::MatchType::kLayout4Picks) != 0u) {
            label = 0x981;
        } else if (native::ovl_menu_context() == 2) {
            label = 0x900;
        }
    }

    rows[1].label_s() = (s16)label;
    rows[0].list_top() = 0;
    rows[1].list_top() = 0;
    return static_cast<s32>(nm::consts::MenuScreenId::kNumber);
}

// Advances a menu screen's cursor by following the directional link graph (up/down/left/right)
// in the page's row definitions, skipping non-selectable rows until landing on a selectable
// item (scrolling the list window if needed) or returning to the starting cursor row.
u32 orig_move_menu_cursor(P<void> menu, s32 direction) {
    const nm::view::MenuScreenView screen(menu);
    s32 row = (s32)(s16)screen.cursor();

    for (;;) {
        const u32 defs_base = P<void>(nm::view::PageEntryView(screen.page_entry()).defs()).a;
        const nm::view::MenuRowDefView row_def(defs_base + (u32)(row * 0x16));

        s16 pressed = 0;
        if ((direction & 0x800) != 0) {
            row = (s32)(u8)row_def.up();
            pressed = 0x800;
        } else if ((direction & 0x400) != 0) {
            row = (s32)(u8)row_def.down();
            pressed = 0x400;
        } else if ((direction & 0x200) != 0) {
            row = (s32)(u8)row_def.left();
            pressed = 0x200;
        } else if ((direction & 0x100) != 0) {
            row = (s32)(u8)row_def.right();
            pressed = 0x100;
        } else {
            break;
        }

        nm::menu_cursor_direction() = pressed;
        if ((s32)(s16)screen.cursor() == row) {
            break;
        }

        const nm::view::MenuRowView target_row(
            P<void>(screen.rows()).a + static_cast<u32>(row) * nm::consts::RecordSize::kMenuRow);
        if (((u16)target_row.flags() & 0xFu) == 0u) {
            native::agm_scroll_menu_window(menu, row);
            break;
        }
    }

    return (u32)row;
}

// Selects the knockdown / get-up animation ID for wrestler `arg0` based on face-up vs.
// face-down posture, orientation bit, KO/groggy meter state, and (when in lying state 0x4F)
// accumulated punishment count and remaining stamina.
s32 orig_func_8013FEF4(P<void> arg0) {
    const nm::view::WrestlerView w(arg0);
    const bool face_down = ((u16)w.flags_80() & 0x10u) != 0u;
    const bool alt_side = ((u16)w.flags_8a() & 1u) != 0u;

    s32 base_anim;
    if (face_down) {
        base_anim = alt_side ? 0x2FD5 : 0x2FBC;
    } else {
        base_anim = alt_side ? 0x2F7E : 0x2F79;
    }

    s32 variant_offset = 0;
    if (((u8)w.meter_flags() & nm::consts::WrestlerFlags::Misc::kMeterFlagsBit04) != 0u) {
        if (!face_down) {
            base_anim = alt_side ? 0x2F87 : 0x2F86;
        }
    } else if ((s32)w.state() == 0x4F) {
        const s32 punishment = (s32)(s16)w.punishment_count();
        const s32 stamina = (s32)(s16)w.stamina();
        if (punishment >= 0x1E) {
            variant_offset = face_down ? 2 : 3;
        } else if (punishment >= 0x16) {
            variant_offset = 2;
        } else if (punishment >= 0xF && stamina >= 0x40) {
            variant_offset = 1;
        } else if (stamina >= 0x80) {
            variant_offset = 0;
        } else if (stamina >= 0x40) {
            variant_offset = 1;
        } else {
            variant_offset = 2;
        }
    }

    return base_anim + variant_offset;
}

// Adjusts a wrestler's spirit meter by `amount` unless locked by DANGER or SPECIAL flags.
// Reaching 100 triggers SPECIAL (600-frame timer) unless capped at 99 by control bit 0;
// dropping to 0 or below triggers DANGER (300-frame timer).
void orig_add_to_spirit(P<void> wrestler, s32 amount) {
    const nm::view::WrestlerView w(wrestler);
    const u8 blocking_bits = (((u16)w.area_bits() & 0x400u) != 0u) ? 5u : 7u;

    if (((u8)w.meter_flags() & blocking_bits) != 0u) {
        return;
    }

    const s16 new_spirit = (s16)((u32)(u16)(s16)w.spirit() + (u32)amount);
    w.spirit() = new_spirit;

    if (new_spirit >= 100) {
        if (((u8)w.control_flags() & nm::consts::WrestlerFlags::ControlFlags::kManager) != 0u) {
            w.spirit() = 99;
        } else {
            w.spirit() = 100;
            w.special_timer() = 600;
            w.meter_flags() = (u8)((u8)w.meter_flags() | 2u);
        }
    }

    if ((s16)w.spirit() <= 0) {
        w.spirit() = 0;
        w.special_timer() = 300;
        w.meter_flags() = (u8)((u8)w.meter_flags() | 1u);
    }
}

// Copies the 12 active rule rows onto the RULES menu page and, when `apply` is non-zero
// outside card-edit contexts (menu contexts 2 and 3), persists them into the save file slot
// corresponding to the active match type bitmask.
void orig_apply_match_type_rules(s32 apply) {
    for (u32 i = 0; i < 0xCu; ++i) {
        nm::ref<u8>(nm::addr::rules_page_choices + i) = nm::ref<u8>(nm::addr::rule_choices + i);
    }

    if (apply == 0) {
        return;
    }

    const s32 context = native::ovl_menu_context();
    if (context >= 2 && context < 4) {
        return;
    }

    const u32 kind = static_cast<u32>(static_cast<s32>(nm::match_type()));
    s32 slot = -1;
    if ((kind & nm::consts::MatchType::kCategoryContext5) != 0u) {
        slot = 5;
    } else if ((kind & nm::consts::MatchType::kCategoryHandicapOrTripleThreat) != 0u) {
        if ((kind & nm::consts::MatchType::kLayout2Picks) != 0u) {
            slot = 6;
        } else if ((kind & nm::consts::MatchType::kLayout3PicksA) != 0u) {
            slot = 7;
        } else if ((kind & nm::consts::MatchType::kLayout3PicksB) != 0u) {
            slot = 8;
        }
    } else if ((kind & nm::consts::MatchType::kCategoryContext6) != 0u) {
        if ((kind & nm::consts::MatchType::kLayout2Picks) != 0u) {
            slot = 9;
        } else if ((kind & nm::consts::MatchType::kLayout3PicksA) != 0u) {
            slot = 0xB;
        } else if ((kind & nm::consts::MatchType::kLayout3PicksB) != 0u) {
            slot = 0xC;
        } else if ((kind & nm::consts::MatchType::kLayout4Picks) != 0u) {
            slot = 0xA;
        }
    } else {
        if ((kind & nm::consts::MatchType::kRoyalRumble) != 0u) {
            slot = 0xD;
        } else if ((kind & nm::consts::MatchType::kLayout2Picks) != 0u) {
            slot = 0;
        } else if ((kind & nm::consts::MatchType::kLayout3PicksA) != 0u) {
            slot = 2;
        } else if ((kind & nm::consts::MatchType::kLayout3PicksB) != 0u) {
            slot = 3;
        } else if ((kind & nm::consts::MatchType::kLayout4Picks) != 0u) {
            slot = 1;
        } else if ((kind & nm::consts::MatchType::kLayout2PicksAlt) != 0u) {
            slot = 4;
        }
    }

    if (slot >= 0) {
        native::wr_store_rules_in_save(slot);
    }
}

// Tags every queued draw object for frame `frame_index` (converting billboard/flagged model
// float matrices to fixed-point RSP matrices and remapping kind-1 object tags), then submits
// the eight ordered render passes to the graphics task display list.
void orig_queue_frame_draw_passes(s32 frame_index) {
    const s32 frame_s16 = (s32)(s16)frame_index;
    nm::draw_group_count() = 0;

    if ((s16)nm::draw_list_count() != 0) {
        for (u32 i = 0; i < (u32)(s32)(s16)nm::draw_list_count(); ++i) {
            const u32 obj_addr = nm::ref<u32>(nm::addr::frame_draw_list + i * 4u);
            const u32 model_addr = nm::ref<u32>(obj_addr + 4u);
            const u8 model_tag = nm::ref<u8>(model_addr + 0x18u);
            const P<u8> tag_slot(nm::addr::frame_draw_object_tags + i);

            *tag_slot = model_tag;
            if ((model_tag & nm::consts::WrestlerFlags::Misc::kBoneHidden) != 0u) {
                *tag_slot = 0xFFu;
                native::nm_gu_mtx_f2l(model_addr + 0x9Cu, obj_addr + static_cast<u32>(frame_s16) * nm::consts::RecordSize::kMtxF + 0x38u);
            } else if (nm::ref<s32>(obj_addr) == 1) {
                *tag_slot = nm::ref<u8>(nm::addr::draw_kind1_tag_map + (u32)model_tag);
            }
        }
    }

    native::ssd_queue_draw_objects_by_tag(frame_s16, 0, 0);
    native::ssd_queue_draw_objects_by_tag(frame_s16, 0, 1);
    native::ssd_queue_draw_objects_by_tag(frame_s16, 6, 0);
    native::ssd_queue_draw_objects_by_tag(frame_s16, 3, 0);
    native::ssd_queue_draw_objects_by_tag(frame_s16, 4, 1);
    native::ssd_queue_draw_objects_by_tag(frame_s16, 4, 0);
    native::ssd_queue_draw_objects_by_tag(frame_s16, 5, 1);
    native::ssd_queue_draw_objects_by_tag(frame_s16, 5, 0);
}

// Commits the player's selection on the NUMBER menu page: scales and clamps Royal Rumble
// entrant counts to 4..40 before storing team sizes, updates the active PPV card match count
// in card-edit context, or stores tournament/match entrant counts and advances to superstar select.
s32 orig_confirm_number_page(void) {
    const nm::view::MenuRowView row((u32)nm::number_screen_rows());

    if ((static_cast<u32>(static_cast<s32>(nm::match_type())) & nm::consts::MatchType::kRoyalRumble) != 0u) {
        const s32 scaled = (s32)(s8)(u8)row.stored_choice() * 4;
        s16 clamped = (s16)scaled;
        if (scaled < 4) {
            clamped = 4;
        } else if (scaled >= 41) {
            clamped = 40;
        }
        nm::mode_number() = clamped;
        nm::pages_number() = (s8)clamped;
        return native::sls_store_team_sizes(1);
    }

    if (native::ovl_menu_context() == 2) {
        const u32 card_off = (u32)((s32)(s8)nm::card() * 0x36);
        nm::ref<s8>(nm::addr::card_match_count + card_off) = (s8)((u8)row.stored_choice() + 1u);
        return static_cast<s32>(nm::consts::MenuScreenId::kNumber);
    }

    nm::bracket_entrant_a() = 0;
    nm::bracket_entrant_b() = 0;

    const s32 count = (s32)(s8)(u8)row.stored_choice() + 1;
    nm::entrant_count() = (s16)count;
    nm::pages_number() = (s8)count;
    if ((static_cast<u32>(static_cast<s32>(nm::match_type())) & nm::consts::MatchType::kLayout4Picks) != 0u) {
        nm::picks_wanted() = (s16)(count * 2);
    } else {
        nm::picks_wanted() = (s16)count;
    }
    nm::select_state() = 0;
    return 0x1A;
}

// Interprets a confirmed menu action code and returns the resulting next-screen code:
// direct screen IDs (< 0x2B) pass through, 0x400-class actions chain through `rom_do_menu_action`
// while bit 0x400 remains set, and 0x200 pops one menu history entry.
s32 orig_run_menu_action(s32 action, s32 record, s32 item) {
    s32 answer = action;
    if (answer >= static_cast<s32>(nm::consts::kMenuScreenCount)) {
        const s32 kind = answer & 0x7F00;
        if (kind == 0) {
            answer = nm::consts::kNoNextScreen;
        } else if (kind == 0x200) {
            const s32 history = (s32)(s16)nm::screen_history_count();
            if (history > 0) {
                nm::screen_history_count() = (s16)(history - 1);
                nm::menu_sound() = 0x403;
                answer = 0x200;
            } else {
                answer = nm::consts::kNoNextScreen;
            }
        } else if (kind == 0x400) {
            do {
                answer = native::rom_do_menu_action(P<void>((u32)record), answer, item);
            } while ((answer & 0x400) != 0);
        } else {
            answer = 0x2A;
        }
    }

    return answer;
}

// Triggers a crowd reaction sound cue scaled to the active camera area (ring vs. backstage),
// rotating sound 0x46 across three handles with a 20-frame cooldown and preventing overlap
// for other cues; non-positive cue IDs maintain the background ambient crowd loop.
void crowd_audio_cheer(int level, int sound_id);

void orig_play_crowd_cue(s32 cue) {
    const s32 cue_id = (s32)(s16)cue;
    if (::arcade_arenas_no_crowd()) {
        if (cue_id <= 0) {
            native::sls_keep_ambient_sound_playing();
        }
        return;
    }
    const s32 area = (s32)(s16)nm::camera_area();
    const s32 volume = (area < 0x14) ? 0x80 : ((area == 0x14) ? 0x70 : 0x50);

    if (cue_id <= 0) {
        native::sls_keep_ambient_sound_playing();
        return;
    }

    const s32 sound = (s32)nm::ref<s16>(nm::addr::crowd_cue_sounds + (u32)(cue_id * 2));
    if (sound < 0) {
        return;
    }

    if (sound == 0x46) {
        if ((s32)nm::crowd_cue_repeat_timer() < 0) {
            const s32 handle = native::aud_play_sound(0x46, 0x80, 0x80, 0, -1);
            const s32 turn = (s32)(s16)nm::crowd_cue_handle_turn();
            nm::ref<s32>(nm::addr::crowd_cue_rotating_handles + (u32)(turn * 4)) = handle;
            (void)native::chs_set_sound_volume(handle, volume);
            nm::crowd_cue_repeat_timer() = 0x14;
            const s32 next_turn = (s32)(s16)((u16)nm::crowd_cue_handle_turn() + 1u);
            nm::crowd_cue_handle_turn() = (s16)(next_turn % 3);
            crowd_audio_cheer(2, sound);
        }
    } else {
        const u32 handle_addr = nm::addr::sound_handles + (u32)(sound * 4);
        if ((s16)native::aud_sound_is_playing(nm::ref<s32>(handle_addr)) != 1) {
            const s32 handle = native::aud_play_sound(sound, 0x80, 0x80, 0, -1);
            nm::ref<s32>(handle_addr) = handle;
            (void)native::chs_set_sound_volume(handle, volume);
            const int lvl = (sound == 0x49 || sound == 0x4D || sound == 0x4E) ? 3
                          : (sound == 0x48) ? 2 : 1;
            crowd_audio_cheer(lvl, sound);
        }
    }
}

// Allocates the vertex buffer and display list for one side of the ring ropes, creates its
// six segment draw objects spaced along the side, builds the coloured rope vertices, and
// applies the initial rope sag curve.
void orig_build_ring_side_ropes(s32 side, s32 colour) {
    const nm::view::BoneView bone(
        nm::addr::ring_rope_side_bones + static_cast<u32>(side) * nm::consts::RecordSize::kBone);

    const u32 vertices_addr = native::mem_heap_alloc(0x540).a;
    bone.vertices() = (s32)vertices_addr;

    const u32 dl_addr = native::mem_heap_alloc(0xC0).a;
    bone.display_list() = (s32)dl_addr;
    native::gea_write_rope_render_modes(P<void>(dl_addr));

    u32 entry_addr = nm::addr::ring_side_rope_objects + (u32)(side * 0x28);
    s32 centre_x = -187;
    for (s32 i = 0; i < 6; ++i, centre_x += 0x4A, entry_addr += 4u) {
        bone.draw_object() = P<void>(0u);
        native::eng_give_bone_draw_object(bone.ptr(), 0);
        native::qcs_add_to_draw_list_once(bone.ptr());

        const P<void> obj_ptr = bone.draw_object();
        const nm::view::DrawObjectView draw_obj(obj_ptr);
        draw_obj.flags() = 1;
        draw_obj.point_count() = 0x18;
        draw_obj.first_point() = 0;
        draw_obj.centre_x() = (f32)centre_x;
        draw_obj.centre_y() = 200.0f;
        draw_obj.mesh() = (s32)bone.vertices() + i * 0xC0;

        nm::ref<P<void>>(entry_addr) = obj_ptr;
    }

    native::ring_side_rope_points(bone.ptr(), (s32)(s16)colour);
    native::gea_bend_side_ropes((s32)bone.vertices(), side);
}

// Clears all intro and story-scene playback counters, advances the intro script pointer to
// the 0x81 terminator entry when the credits route flag is active, resets the menu camera,
// and restores default stage and colour-mode state.
void orig_reset_scene_state(void) {
    const s32 route_flags = nm::game_loop_route_flags();

    nm::front_end_actor_mode() = 0;
    nm::intro_skippable() = 0;
    nm::intro_tick_count() = 0;
    nm::intro_frame() = 0;
    nm::intro_entry_frames() = 0;
    nm::intro_next_entry() = 0;
    nm::intro_entry_index() = 0;
    nm::credits_start_time() = 0;
    nm::intro_start() = 0;
    nm::intro_entry_end() = 0;
    nm::intro_time() = 0;
    nm::intro_entry_started() = -1;

    if ((route_flags & 4) != 0) {
        s32 idx = nm::intro_entry_index();
        for (;;) {
            const u32 entry_addr = nm::addr::intro_first_flag + (u32)(idx * 0x1C);
            nm::intro_entry_now() = (s32)entry_addr;
            if (nm::ref<u8>(entry_addr) == 0x81u) {
                break;
            }
            idx += 1;
            nm::intro_entry_index() = idx;
        }
        nm::intro_entry_started() = 0;
        nm::intro_fade_level() = 0;
        nm::intro_next_entry() = nm::intro_entry_index();
    } else {
        nm::intro_entry_now() = (s32)nm::addr::intro_first_flag;
        nm::intro_fade_level() = 0;
    }

    nm::intro_scene() = 0;
    nm::scene_arena() = -1;
    (void)native::cam_move_menu(0x101, 0x101);

    nm::ref<s32>(nm::addr::entrance_stream_extra_flag) = 1;
    nm::scene_stage() = 0xFF;
    nm::intro_logo_card_file() = -1;
    nm::ref<s32>(nm::addr::intro_layer_frame_cap) = 0;
    nm::intro_song_choice() = 0;
    nm::built_stage_cage() = 0;
    nm::stage_pending() = 0;
    nm::intro_set_stage() = 0;
    nm::intro_set_now() = 0;
    nm::intro_fade_step() = 0;
    nm::intro_credits_level() = 0xAu;
    native::ui_set_colour_mode(1);
}

// Switches between a main ring arena (venues 0-9) and a close-up/backstage scene (venues >= 10),
// building the target geometry on first entry or rebuilding it in place when already resident.
void orig_func_8001B3E4(s32 arg0) {
    const s32 venue = (s32)(s16)arg0;
    if (venue >= nm::consts::Area::kFirstBackstageArea) {
        native::orig_show_arena(0);

        const s32 close_idx = (s32)(s16)(arg0 - nm::consts::Area::kFirstBackstageArea);
        const u32 vec_base = lift_bases.arena_close + 0x690u + (u32)(close_idx * 0x10);

        const s32 prev_area = (s32)(s16)nm::camera_area();
        nm::camera_area() = (s16)arg0;
        if (prev_area < nm::consts::Area::kFirstBackstageArea && (s8)nm::close_scene_built() == 0) {
            nm::close_scene_built() = 1;
            native::close_scene_build(close_idx, 0x3F800000 /* 1.0f */, P<void>(vec_base));
        } else {
            native::close_scene_rebuild((u32)close_idx, 0x3F800000 /* 1.0f */, P<void>(vec_base));
        }
        return;
    }

    native::phys_show_ring_ropes(1);
    if ((s16)nm::camera_area() >= nm::consts::Area::kFirstBackstageArea) {
        native::close_scene_show(0);
        if ((s8)nm::arena_models_built() == 0) {
            nm::arena_models_built() = 1;
            native::ring_build(venue);
            return;
        }
    }
    native::ring_rebuild((u32)venue);
}

// Randomly selects an available Story Mode superstar from pool `code & 0xF` by shuffling
// the pool's indices in place and returning the first candidate not already cast in the
// current story, falling back to the last shuffled entry if all candidates are in use.
u32 orig_pick_free_story_superstar(s32 code) {
    u8 order[256]{};
    const u32 pool_addr = nm::ref<u32>(nm::addr::story_free_pick_pools + (u32)((code & 0xF) * 4));

    u32 count = 0;
    while (nm::ref<u16>(pool_addr + count * 2u) != 0u) {
        order[count] = (u8)count;
        ++count;
    }

    const s32 count_s = (s32)count;
    for (s32 pass = 0; pass < count_s; ++pass) {
        native::tfs_shuffle_bytes_host(order, count_s);
    }

    for (s32 i = 0; i < count_s; ++i) {
        const u32 idx = (u32)order[i];
        const u32 candidate = (u32)nm::ref<u16>(pool_addr + idx * 2u);
        if (native::sls_superstar_free_for_story((s32)candidate) != 0) {
            return candidate;
        }
    }

    const u32 fallback_idx = (count > 0u) ? (u32)order[count - 1u] : 0u;
    return (u32)nm::ref<u16>(pool_addr + fallback_idx * 2u);
}

}  // namespace native
