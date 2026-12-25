// native_rom_weapons_rules.cpp -- Clean native C++ weapons, match objects, ladder,
// announce table, pin count, rumble queue/countdown, match rules, and title belts (Batch 65: 55 functions).
// Main groups: controller rumble state/queue, match object and ladder helpers, HUD pin count and
// Royal Rumble countdown, rules packing and save access, title belt records, ladder wrestler
// states, and small match-setup/menu flow helpers.

#include <cstdint>
#include "lift_call.h"
#include "lifted_overrides.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "native_belts.h"
#include "native_weapons.h"
#include "nm_globals.h"
#include "native_direct_call.h"

extern "C" {
void func_800E2B44(uint8_t* rdram, recomp_context* ctx); // load_rules_preset
}

namespace {

constexpr u32 kAddrTitles = nm::addr::title_records;                       // stride 0x34
constexpr u32 kAddrMatchObjects = nm::addr::match_objects;                 // stride 0xB4

constexpr u32 kMatchObjectStride = 0xB4u;
constexpr u32 kTitleStride = 0x34u;

} // namespace

namespace native {

// func_80005D34 (start_rumble)
// Marks a controller's rumble as running if it is currently idle.
void wr_start_rumble(s32 channel) {
    const s32 ch = static_cast<s32>(static_cast<s16>(channel));
    const auto states = nm::ptr<s8>(nm::addr::rumble_states);
    if (states[ch] == 0) {
        states[ch] = 1;
    }
}

// func_80005D64 (stop_rumble)
// Stops a running rumble on a controller and resets its timer to -1.
void wr_stop_rumble(s32 channel) {
    const s32 ch = static_cast<s32>(static_cast<s16>(channel));
    const auto states = nm::ptr<s8>(nm::addr::rumble_states);
    if (states[ch] == 1) {
        states[ch] = 0;
        nm::ptr<s8>(nm::addr::rumble_timers)[ch] = -1;
    }
}

// func_80005DA4 (reset_all_rumble)
// Clears rumble state and timers for all four controllers and stores value as each motor's reinit flag.
void wr_reset_all_rumble(s32 value) {
    const auto states = nm::ptr<s8>(nm::addr::rumble_states);
    const auto reinit = nm::ptr<s8>(nm::addr::rumble_motor_reinit);
    const auto timers = nm::ptr<s8>(nm::addr::rumble_timers);
    for (s32 i = 0; i < 4; ++i) {
        states[i] = 0;
        reinit[i] = static_cast<s8>(value);
        timers[i] = -1;
    }
}

// func_800182C0 (clear_rumble_queue)
// Empties all four rumble queue entries and stops rumble on every controller.
void wr_clear_rumble_queue(void) {
    for (u32 i = 0; i < 4u; ++i) {
        const auto ent = nm::view::RumbleEntryView(nm::addr::rumble_queue + i * 4u);
        ent.b0() = 0;
        ent.b1() = 0;
        ent.b2() = 0;
        ent.b3() = 0;
        wr_stop_rumble(static_cast<s32>(i));
    }
}

// func_80018480 (queue_rumble)
// Queues a rumble pattern (pulse count, on time, off time) for a controller port; negative
// ports are ignored. Ports whose slot model flag is set get a slightly longer pattern.
void wr_queue_rumble(s32 port, s32 pulses, s32 on, s32 off) {
    const s32 p = static_cast<s32>(static_cast<s8>(port));
    if (p < 0) return;
    const s32 low = pulses & 0x7F;
    s32 n = low;
    s32 on_f = on;
    s32 off_f = off;
    if (nm::ptr<u8>(nm::addr::slot_model_flag)[p] != 0u) {
        if (low >= 2) {
            n = low + 1;
            on_f = on + 1;
            off_f = off + 1;
        } else {
            n = low + 2;
        }
    }
    const auto ent = nm::view::RumbleEntryView(nm::addr::rumble_queue + static_cast<u32>(p * 4));
    ent.b0() = static_cast<s8>(n);
    ent.b1() = static_cast<s8>(on_f);
    ent.b2() = static_cast<s8>(off_f);
    ent.b3() = 0;
}

// func_8001B158 (hide_announce_table)
// Hides the four announce-table bones and marks the table state as 2.
void wr_hide_announce_table(void) {
    for (u32 i = 0; i < 4u; ++i) {
        const u32 addr = nm::addr::announce_table_bone_flags + i * nm::consts::RecordSize::kBone;
        nm::ref<u8>(addr) |= nm::consts::WrestlerFlags::Misc::kBoneHidden;
    }
    native::table2_show(false);
    nm::break_table_state() = 2;
}

// func_8002360C (set_object_texture_animation)
// Selects a texture animation for a match object and restarts it from frame 0.
void wr_set_object_texture_animation(s32 object, s32 animation) {
    const s32 obj = static_cast<s32>(static_cast<s16>(object));
    const u32 off = static_cast<u32>(obj * 0x608);
    nm::ref<s8>(nm::addr::object_texture_anim_number + off) = static_cast<s8>(animation);
    nm::ref<s8>(nm::addr::object_texture_anim_frame + off) = 0;
    nm::ref<s8>(nm::addr::match_object_texture_timer + off) = 0;
    nm::ptr<s8>(nm::addr::object_texture_animations)[obj] = static_cast<s8>(animation);
}

// func_80025674 (set_ladder_legs_target)
// Starts the ladder legs swinging toward a fold target at the given rate, first clamping the
// current leg angle to 0..9.5.
void wr_set_ladder_legs_target(s32 fold, s32 rate) {
    const f32 ang = nm::ladder_legs_angle();
    nm::ladder_legs_swinging() = 1;
    nm::ladder_legs_fold() = static_cast<s16>(fold & 0xFF);
    nm::ladder_legs_rate() = static_cast<u8>(rate);
    if (ang > 9.5f) {
        nm::ladder_legs_angle() = 9.5f;
    } else if (ang < 0.0f) {
        nm::ladder_legs_angle() = 0.0f;
    }
}

// func_800E0158 (hide_pin_count)
// Hides the HUD pin-count object and its popup, unless already hidden or the count reached 3.
void wr_hide_pin_count(void) {
    const auto obj = nm::view::DrawObjectView(nm::hud_pin_count_object());
    const s32 flags = obj.flags();
    if ((flags & static_cast<s32>(nm::consts::WrestlerFlags::Misc::kDrawObjectHidden)) == 0 && nm::referee_count() < 3) {
        obj.flags() = flags | static_cast<s32>(nm::consts::WrestlerFlags::Misc::kDrawObjectHidden);
        const auto obj2 = nm::view::DrawObjectView(nm::hud_popup_2());
        obj2.flags() = obj2.flags() | static_cast<s32>(nm::consts::WrestlerFlags::Misc::kDrawObjectHidden);
    }
}

// func_800E07EC (clear_rumble_countdown)
// Forgets which Royal Rumble countdown number is shown, so the next one is redrawn.
void wr_clear_rumble_countdown(void) {
    nm::rumble_countdown_shown() = -1;
}

// func_800E07FC (show_rumble_countdown)
// Shows a Royal Rumble countdown number (0..11): plays its sound for the last few counts,
// swaps in the number picture and unhides the number and panel objects. No-op if already shown.
void crowd_audio_cheer(int level, int sound_id);

void wr_show_rumble_countdown(s32 number) {
    const s32 idx = static_cast<s32>(static_cast<s16>(number));
    if (idx == static_cast<s32>(nm::rumble_countdown_shown()) || idx >= 12) return;

    nm::rumble_countdown_shown() = static_cast<s8>(number);
    if (idx < 4) {
        native::aud_play_menu_sound(static_cast<s32>(static_cast<s16>(nm::ptr<s16>(nm::addr::rumble_countdown_sounds)[idx])));
        if (idx == 0) {
            native::aud_play_menu_sound(0x46);
            native::crowd_audio_cheer(3, 0x46);
        }
    }
    const s32 shown = static_cast<s32>(nm::rumble_countdown_shown());
    native::core_set_part_picture_pointers(static_cast<s32>(nm::addr::rumble_countdown_part), static_cast<s32>(nm::addr::rumble_countdown_pictures + static_cast<u32>(shown * 8)));
    const auto num_obj = nm::view::DrawObjectView(nm::rumble_countdown_number_object());
    num_obj.flags() = num_obj.flags() & ~static_cast<s32>(nm::consts::WrestlerFlags::Misc::kDrawObjectHidden);
    const auto panel_obj = nm::view::DrawObjectView(nm::rumble_countdown_panel_object());
    panel_obj.flags() = panel_obj.flags() & ~static_cast<s32>(nm::consts::WrestlerFlags::Misc::kDrawObjectHidden);
}

// func_800E2110 (free_match_scene)
// Tears down the match scene: frees every wrestler model slot, match objects, ringside objects,
// the venue, animation streams, HUD and name boxes, and clears the rumble queue and greyscale mode.
void wr_free_match_scene(void) {
    const u32 count = static_cast<u32>(nm_slot_count());
    native::sh_call_wait_for_graphics_thread();
    const auto slot_flags = nm::ptr<s8>(nm::addr::slot_model_flag);
    u32 slot = 0;
    do {
        native::hfs_free_model_slot(static_cast<s32>(static_cast<s16>(slot)));
        slot_flags[static_cast<s32>(slot)] = 0;
        ++slot;
    } while (slot < count);
    native::htm_free_match_object_models();
    native::phys_free_ringside_objects();
    native::menu_free_bone_mesh_and_list(static_cast<s32>(nm::addr::overlay_quad_bone));
    wr_clear_rumble_queue();
    native::core_free_venue();
    native::pmc_free_animation_streams();
    native::htm_free_match_hud();
    native::mn_close_name_boxes();
    nm::greyscale_mode() = 0u;
}

// func_800E27A0 (pack_rules)
// Packs a rules page into a 4-byte bitfield: a 4-bit kind first, then each field listed for
// that kind (row index, bit width) taken from rows.
void wr_pack_rules(s32 packed, s32 rows, s32 kind) {
    s32 bit_pos = 0;
    u32 entry_at = nm::ptr<u32>(nm::addr::rules_field_lists)[kind];
    native::mem_zero_bytes(packed, 4);
    s32 value = kind;
    s32 bits = 4;
    for (;;) {
        native::qcs_pack_bits_native(value, bits, packed, bit_pos);
        const auto entry = nm::view::CharPairView(entry_at);
        bits = static_cast<s32>(entry.c1());
        if (bits == 0) break;
        const u32 row_addr = static_cast<u32>(rows) + static_cast<u32>(entry.c0());
        if (const u8* p = nm::state::preset_rules_byte_ptr(row_addr)) {
            value = static_cast<s32>(*p);
        } else {
            value = static_cast<s32>(static_cast<u8>(nm::ref<u8>(row_addr)));
        }
        entry_at += 2u;
    }
}

// func_800E2BC0 (apply_rules_preset)
// Loads a rules preset into the rules page choices.
void wr_apply_rules_preset(s32 preset) {
    native::nm_load_rules_preset(preset, static_cast<s32>(nm::addr::rules_page_choices));
}

// func_800E3534 (load_rules_from_save)
// Unpacks the saved rules word for a slot into the rules page choices.
void wr_load_rules_from_save(s32 slot) {
    const u32 src = static_cast<P<void>>(nm::save_image()).a + static_cast<u32>(slot * 4) + 0x6E28u;
    native::qcs_unpack_rules(static_cast<s32>(src), static_cast<s32>(nm::addr::rules_page_choices));
}

// func_800E3568 (store_rules_in_save)
// Packs the rules page choices into the save image for a slot, using that slot's rules kind.
void wr_store_rules_in_save(s32 slot) {
    const u32 dst = static_cast<P<void>>(nm::save_image()).a + static_cast<u32>(slot * 4) + 0x6E28u;
    wr_pack_rules(static_cast<s32>(dst), static_cast<s32>(nm::addr::rules_page_choices),
                  static_cast<s32>(static_cast<u8>(nm::ptr<u8>(nm::addr::rules_slot_kinds)[slot])));
}

// func_800E35A8 (title_reign_entry)
// Returns the reign entry inside a title record: entry 0 is the record itself, 1..6 are 8 bytes
// apart, and 7+ maps to offset 0x28. A negative entry means the current holder's.
P<void> wr_title_reign_entry(P<void> title, s32 entry) {
    s32 idx = entry;
    if (idx < 0) idx = static_cast<s32>(nm::view::TitleRecordView(title.a).holder_u());
    if (idx == 0) return title;
    if (idx < 7) return P<void>(title.a + static_cast<u32>(idx * 8 - 8));
    return P<void>(title.a + 0x28u);
}

// func_800E665C (set_title_holder)
// Stores the champion and partner (as roster ordinals) and their costumes in a title record,
// then writes the titles to the save.
void wr_set_title_holder(s32 title, s32 champion, s32 costume, s32 partner, u8 partner_costume) {
    const u32 rec = kAddrTitles + static_cast<u32>(title) * kTitleStride;
    nm::view::TitleRecordView(rec).holder() = static_cast<s8>(native::roster_id_to_ord(champion & 0xFFFF));
    nm::view::TitleRecordView(rec).partner() = static_cast<s8>(native::roster_id_to_ord(partner & 0xFFFF));
    nm::view::TitleRecordView(rec).holder_costume() = static_cast<s8>(costume);
    nm::view::TitleRecordView(rec).partner_costume() = partner_costume;
    native::ssd_write_titles_to_save();
}

// func_8010A05C (tournament_match_result)
// Returns the stored result of a tournament bracket match.
s32 wr_tournament_match_result(s32 match) {
    return static_cast<s32>(static_cast<s8>(nm::ref<s8>(nm::addr::bracket_match_result + static_cast<u32>(match * 8))));
}

// func_8010AC9C (send_match_kind_intro_code)
// For match kinds 5-7, checks the entrant's ring intro code and calls the intro-code stub when it is not 0xB3.
void wr_send_match_kind_intro_code(s32 entrant) {
    const u32 kind = static_cast<u32>(nm::entrance_match_code_word()) >> 8;
    s32 idx = -1;
    if (kind == 5u) idx = entrant + 0xA;
    else if (kind == 6u) idx = entrant + 0xC;
    else if (kind == 7u) idx = entrant + 0x10;
    if (idx >= 0 && nm::ptr<u8>(nm::addr::ring_intro_codes)[idx] != 0xB3u) {
        native::util_always_minus_one_80018220();
    }
}

// func_8010AE38 (match_slot_costume_menus)
// Returns the costume chosen for a match slot (menu-side accessor).
s32 wr_match_slot_costume_menus(s32 slot) {
    return nm::ptr<s32>(nm::addr::match_slot_costumes)[slot];
}

// func_8010CAFC (match_slot_superstar)
// Returns the superstar id chosen for a match slot.
s32 wr_match_slot_superstar(s32 slot) {
    return nm::ptr<s32>(nm::addr::match_slot_superstars)[slot];
}

// func_8010CB10 (match_slot_costume)
// Returns the costume chosen for a match slot.
s32 wr_match_slot_costume(s32 slot) {
    return nm::ptr<s32>(nm::addr::match_slot_costumes)[slot];
}

// func_801144E4 (free_match_memory)
// Frees the match's big memory block and the record buffer.
void wr_free_match_memory(void) {
    native::mem_heap_free(P<void>(static_cast<u32>(nm::match_big_block())));
    native::mem_heap_free(P<void>(static_cast<u32>(nm::record_buffer())));
}

// func_80116378 (stop_pin_count)
// Cancels the pin count: no pinned man, count 0, and resets the slot's pin clock.
void wr_stop_pin_count(s32 slot) {
    nm::pin_count_man() = -1;
    nm::pin_count() = 0;
    native::sh_set_clock(static_cast<s32>(nm::addr::pin_count_clocks + static_cast<u32>(slot * 0xC)), 0, 0);
}

// func_80119C20 (empty_match_end_hook)
// Intentionally empty match-end hook.
void wr_empty_match_end_hook(void) {}

// func_80120398 (exempt_from_rule_400)
// Returns 1 if the wrestler is exempt from match rule 0x400: flagged by control or match flags,
// or the rule is simply off.
s32 wr_exempt_from_rule_400(P<void> wrestler) {
    const auto w = nm::view::wrestler(wrestler);
    if ((w.control_flags() & (nm::consts::WrestlerFlags::ControlFlags::kManager | nm::consts::WrestlerFlags::ControlFlags::kRunIn)) != 0u) return 1;
    if ((w.match_flags() & nm::consts::WrestlerFlags::SlotMatchFlags::kEliminated) != 0u) return 1;
    return ((nm::match_rules() & static_cast<s32>(nm::consts::MatchRules::kBit400)) == 0) ? 1 : 0;
}

// func_80122480 (call_weapon_disqualification)
// With rule 0x2000 on: when an attacker with area bit 0 set hits a man who is neither himself nor
// his partner (both having control flag 0x10), records the foul. Under match flag 0x80000 it is only
// noted on both wrestlers; otherwise the attacker gets match flag 0x400 and sound 1 plays.
void wr_call_weapon_disqualification(P<void> attacker_ptr, P<void> man_ptr) {
    if ((nm::match_rules() & 0x2000) == 0) return;
    const auto attacker = nm::view::wrestler(attacker_ptr);
    const auto man = nm::view::wrestler(man_ptr);
    if ((attacker.area_bits() & nm::consts::WrestlerFlags::AreaBits::kBit0) == 0u) return;
    const s16 man_slot = man.slot();
    if (attacker.partner_slot_c() == static_cast<s32>(man_slot)) return;
    if (attacker.slot() == man_slot) return;
    if ((attacker.control_flags() & man.control_flags() & nm::consts::WrestlerFlags::ControlFlags::kInPlay) == 0u) return;

    if ((nm::match_flags() & static_cast<s32>(nm::consts::MatchFlags::kBit80000)) != 0) {
        attacker.flags_8c() = static_cast<u16>(attacker.flags_8c() | 0x1000u);
        man.flags_8c() = static_cast<u16>(man.flags_8c() | 0x2000u);
        attacker.fouled_slot() = static_cast<s32>(man_slot);
        return;
    }
    attacker.match_flags() = static_cast<u16>(attacker.match_flags() | 0x400u);
    attacker.fouled_slot() = static_cast<s32>(man_slot);
    native::aud_play_menu_sound(1);
}

// func_8012AC9C (wrestler_state_172_climb_ladder_rung)
// Wrestler state 172: plays the climb animation while attached to the ladder; when it ends, moves up one rung.
void wr_state_172_climb_ladder_rung(P<void> step_ptr) {
    const auto step = nm::view::step_ctx(step_ptr);
    if (native::maf_attach_to_ladder(step.his_record()) != 0) return;
    native::ama_start_animation(step.his_record(), 0x32A9, 6);
    if (native::maf_on_animation_ending(static_cast<s32>(step.addr()), 0) != 0) {
        const auto w = nm::view::wrestler(step.his_record());
        const s32 rung = w.rung() + 1;
        w.rung() = rung;
    }
}

// func_8012ACFC (wrestler_state_173_descend_ladder_rung)
// Wrestler state 173: plays the descend animation while attached to the ladder; when it ends, moves down one rung.
void wr_state_173_descend_ladder_rung(P<void> step_ptr) {
    const auto step = nm::view::step_ctx(step_ptr);
    if (native::maf_attach_to_ladder(step.his_record()) != 0) return;
    native::ama_start_animation(step.his_record(), 0x32AA, 6);
    if (native::maf_on_animation_ending(static_cast<s32>(step.addr()), 0) != 0) {
        const auto w = nm::view::wrestler(step.his_record());
        const s32 rung = w.rung() - 1;
        w.rung() = rung;
    }
}

// func_8012B5DC (wrestler_state_186_reverses_ladder_top_strike)
// Wrestler state 186: plays the ladder-top strike reversal, then changes to state 0xB7.
void wr_state_186_reverses_ladder_top_strike(P<void> step_ptr) {
    const auto step = nm::view::step_ctx(step_ptr);
    if (native::maf_attach_to_ladder(step.his_record()) != 0) return;
    native::ama_start_animation(step.his_record(), 0x32C1, 6);
    if (native::maf_on_animation_ending(static_cast<s32>(step.addr()), 0) != 0) {
        native::wh_change_state(static_cast<s32>(static_cast<P<void>>(step.his_record()).a), 0xB7);
    }
}

// func_8012B638 (wrestler_state_187_ladder_top_strike_reversed)
// Wrestler state 187: plays the reversed-strike animation and moves to state 0x5C when it ends.
void wr_state_187_ladder_top_strike_reversed(P<void> step_ptr) {
    const auto step = nm::view::step_ctx(step_ptr);
    if (native::maf_attach_to_ladder(step.his_record()) != 0) return;
    native::ama_start_animation(step.his_record(), 0x32C2, 6);
    native::maf_on_animation_ending(static_cast<s32>(step.addr()), 0x5C);
}

// func_8012D5A4 (all_titles_have_holders)
// Reloads the titles and returns 1 only if all seven have a holder (state set, bit 2 clear)
// and superstar 0xC00 has an empty name.
s32 wr_all_titles_have_holders(void) {
    native::gea_load_titles_from_save();
    for (u32 i = 0; i < 7u; ++i) {
        const s16 state = nm::view::TitleRecordView(kAddrTitles + i * kTitleStride).state_s();
        if (state == 0 || (state & 2) != 0) return 0;
    }
    const u32 name = static_cast<u32>(native::menu_superstar_name(0xC00, 0));
    return (native::str_length(P<u8>(name)) == 0) ? 1 : 0;
}

// func_8012E270 (next_page_after_title_choice)
// Picks the menu page that follows the title choice, based on the current menu context.
s32 wr_next_page_after_title_choice(void) {
    const u32 c = static_cast<u32>(native::ovl_menu_context());
    switch (c) {
    case 0: case 2: case 4: case 5: case 6:
        return static_cast<s32>(nm::consts::MenuScreenId::kRules);
    case 1:
        return native::agm_init_player_page();
    default:
        return native::hooks_number_setup();
    }
}

// func_80131BB4 (match_scene_bit_18)
// Returns bit 18 of the scene word.
s32 wr_match_scene_bit_18(void) {
    return static_cast<s32>((static_cast<u32>(static_cast<s32>(nm::scene_word())) >> 18) & 1u);
}

// func_80132628 (store_remembered_match_settings)
// In the exhibition-style menu contexts, applies the rules and stores the remembered player,
// page number and title into the match type settings for the remembered slot.
void wr_store_remembered_match_settings(void) {
    const s8 slot = nm::remembered_settings_slot();
    if (slot < 0) return;
    const s32 c = native::ovl_menu_context();
    if ((c >= 0 && c < 2) || (c >= 3 && c < 7)) {
        native::hooks_rules_apply(1);
        const auto settings = nm::view::ColourRgb8View(nm::match_type_settings());
        settings.r() = static_cast<u8>(static_cast<s8>(nm::remembered_player()));
        settings.b() = static_cast<u8>(static_cast<s8>(nm::pages_number()));
        settings.g() = static_cast<u8>(static_cast<s8>(nm::remembered_title()));
        if (static_cast<s8>(settings.g()) < -1) {
            settings.g() = 0xFFu;
        }
        native::misc_store_remembered_choice(static_cast<s32>(nm::remembered_settings_slot()));
    }
}

// func_80133ABC (flag_unwinnable_rules)
// Checks whether the chosen rules leave no way to win (skipped in menu contexts 0 and 1) and
// sets or clears warning bit 4 on rules row 12. Returns the check result.
s32 wr_flag_unwinnable_rules(void) {
    const s32 c = native::ovl_menu_context();
    s32 unwinnable = 0;
    if (c >= 2 || c < 0) {
        unwinnable = native::awa_rules_leave_no_way_to_win(static_cast<s32>(nm::addr::rule_choices));
    }
    const auto row12 = nm::view::menu_row(static_cast<P<void>>(nm::rules_page_rows()).a + 12u * nm::consts::RecordSize::kMenuRow);
    const u16 cur = row12.flags();
    row12.flags() = (unwinnable != 0) ? static_cast<u16>(cur | 4u) : static_cast<u16>(cur & 0xFFFBu);
    return unwinnable;
}

// func_80133FBC (reinit_rules_page)
// Re-initializes the rules page.
void wr_reinit_rules_page(void) {
    native::caa_init_rules_page();
}

// func_801340A0 (close_rules_choice_list)
// Commits the highlighted rules row's choice, re-lays out the rows, reopens the row choice list
// and refreshes the unwinnable-rules warning.
void wr_close_rules_choice_list(void) {
    const auto row = nm::view::menu_row(static_cast<P<void>>(nm::rules_page_rows()).a + static_cast<u32>(nm::rules_screen_cursor()) * nm::consts::RecordSize::kMenuRow);
    if (row.kind_data() != 0u) {
        const u32 rule_idx = static_cast<u32>(static_cast<u16>(nm::ref<u16>(nm::addr::option_row_rule_index + static_cast<u32>(row.label_index()) * 0xAu)));
        nm::ptr<u8>(nm::addr::rule_choices)[static_cast<s32>(rule_idx)] = row.stored_choice();
        native::sh_empty_80133FD8();
        nm::rules_screen_moving() = static_cast<u16>(native::gea_layout_rules_rows(0));
        row.kind_data() = 1u;
    }
    native::glc_open_row_choice_list(static_cast<s32>(nm::consts::MenuScreenId::kRules));
    wr_flag_unwinnable_rules();
}

// func_80134830 (rumble_eligible)
// Returns 0 if the superstar does not exist or occupies a created-wrestler slot, otherwise -1.
s32 wr_rumble_eligible(s32 id) {
    if (native::core_superstar_exists(id) == 0) return 0;
    return (native::wrs_caw_slot_number(id) == 0) ? -1 : 0;
}

// func_80136934 (superstar_not_in_match_slots)
// Returns 1 if the superstar is in none of the four match slots, else 0.
s32 wr_superstar_not_in_match_slots(s32 id) {
    const auto slots = nm::ptr<s32>(nm::addr::match_slot_superstars);
    for (s32 i = 0; i < 4; ++i) {
        if (id == slots[i]) return 0;
    }
    return 1;
}

// func_80139554 (record_card_match_result)
// Fills the current card entry's result record; for entry type 2 (unless result 5) also stores
// the winning entrant's id and costume.
void wr_record_card_match_result(s32 result) {
    const u32 rec = nm::addr::card_entries + static_cast<u32>(static_cast<s32>(nm::card_preset()) * 0x22);
    const auto card_rec = nm::view::CardAudienceRecView(rec);
    native::eng_fill_result_record(static_cast<s32>(rec + 0x1Cu), result);
    if (card_rec.flags_e() == 2u && result != 5) {
        const s32 ent = nm::ref<s32>(nm::addr::slot_result_entrant + static_cast<u32>((result - 1) * static_cast<s32>(nm::consts::RecordSize::kResultsColumn)));
        card_rec.entrant_20() = nm::ptr<u16>(nm::addr::entrant_ids)[ent];
        card_rec.costume_1e() = static_cast<s8>(static_cast<u8>(nm::ptr<u8>(nm::addr::entrant_costumes)[ent]) + 1u);
    }
}

// func_8013998C (match_money_earned)
// Computes prize money from the match rating (triangular scale plus bonuses at 50, 70 and 100)
// and the three bonus counters.
s32 wr_match_money_earned(void) {
    const s32 r = static_cast<s32>(nm::match_rating());
    s32 money = ((r * (r + 1)) >> 1) * 10;
    if (r >= 50) money += 5000;
    if (r >= 70) money += 8000;
    if (r == 100) money += 1000000;
    return money
        + static_cast<s32>(nm::match_bonus_count_1()) * 300
        + static_cast<s32>(nm::match_bonus_count_2()) * 200
        + static_cast<s32>(nm::match_bonus_count_3()) * 200;
}

// func_80139D24 (go_to_after_match_screen)
// Stores the post-match save state/screen/request, clears the match flags (and in menu context 2
// restores the card's venue), then switches to screen 0x23.
s32 wr_go_to_after_match_screen(s32 kind, s32 screen, s32 value) {
    if (native::ovl_menu_context() == 2) {
        const u8 v = nm::ref<u8>(nm::addr::card_venue + static_cast<u32>(static_cast<s32>(nm::card()) * 0x36));
        nm::venue() = v;
        nm::match_venue() = v;
    }
    nm::match_flags() = 0;
    nm::save_state() = kind;
    nm::save_screen_kind() = screen;
    nm::save_request() = value;
    return nm_arg<s32>(native::mn_go_to_screen_40(0x23));
}

// func_8013B0A4 (find_special_match_entry)
// Searches the special match table (4-byte entries, ended by a zero second byte) for an entry
// whose first byte equals key; returns a null pointer if absent.
P<u8> wr_find_special_match_entry(s32 key) {
    u32 at = nm::addr::special_match_table;
    if (nm::view::CharPairView(at).c1() == 0u) return P<u8>(0u);
    while (static_cast<s32>(nm::view::CharPairView(at).c0()) != key) {
        at += 4u;
        if (nm::view::CharPairView(at).c1() == 0u) return P<u8>(0u);
    }
    return P<u8>(at);
}

// func_8013B0E4 (special_match_entry_for_slot_0)
// Finds the special match table entry listing match slot 0's superstar; returns its address or 0.
s32 wr_special_match_entry_for_slot_0(void) {
    const s32 ord = native::roster_id_to_ord(nm::match_slot_superstars());
    u32 at = nm::addr::special_match_table;
    u32 listed = static_cast<u32>(nm::view::CharPairView(at).c1());
    while (listed != 0u) {
        if (static_cast<s32>(listed) == ord) return static_cast<s32>(at);
        at += 4u;
        listed = static_cast<u32>(nm::view::CharPairView(at).c1());
    }
    return 0;
}

// func_8013B44C (reload_titles)
// Clears all title records and reloads them from the save.
void wr_reload_titles(void) {
    nm::state::zero_all_titles();
    native::mem_zero_bytes(static_cast<s32>(kAddrTitles + 0x16Cu), 0x16C);
    native::gea_load_titles_from_save();
}

// func_8013B988 (set_match_title_from_label)
// Sets the title on the line from a menu label (0x850F means none) and returns the next page:
// the team-size rows for large team matches, otherwise page 0x1A.
s32 wr_set_match_title_from_label(s32 label) {
    const u16 lbl = static_cast<u16>(label & 0xFFFF);
    s32 title = -1;
    if (lbl == 0x850Fu) {
        title = -1;
    } else if (lbl >= native::kImportedBeltLabelBase && lbl < native::kImportedBeltLabelBase + 32u) {
        title = native::kImportedBeltBase + static_cast<s32>(lbl - native::kImportedBeltLabelBase);
        if (!native::belts_is_imported_index(title)) title = -1;
    } else {
        title = static_cast<s32>(lbl & 0xFu);
    }
    nm::title_on_the_line() = title;
    nm::remembered_title() = static_cast<s8>(title);
    native::belts_sync_active_from_title_index(title);
    if ((nm::match_type() & static_cast<s32>(nm::consts::MatchType::kMultiPlayLabel8524)) != 0 && nm::picks_wanted() >= 5) {
        return native::ama_init_team_size_rows(0);
    }
    return 0x1A;
}

// func_8013BA00 (continue_without_title)
// Clears the title and reign selections, queues the confirm sound and returns the next page.
s32 wr_continue_without_title(void) {
    nm::title_on_the_line() = -1;
    nm::title_reign_entry() = -1;
    native::belts_clear_active_match_title();
    const s32 next = wr_next_page_after_title_choice();
    nm::menu_sound() = 0x402;
    return next;
}

// func_8013BA38 (vacate_current_title)
// Wipes the selected title record, logs the vacate action, saves the titles and steps the
// screen history back by one.
void wr_vacate_current_title(void) {
    const s32 title = nm::title_on_the_line();
    if (!nm::state::zero_title_at(kAddrTitles + static_cast<u32>(title) * kTitleStride)) {
        native::mem_zero_bytes(static_cast<s32>(kAddrTitles + static_cast<u32>(title) * kTitleStride), 0x34);
    }
    native::gla_title_history_action(0xD);
    native::sh_empty_8013B57C();
    native::ssd_write_titles_to_save();
    nm::title_history_screen_cursor() = 8u;
    const s16 cnt = nm::screen_history_count();
    if (cnt > 0) nm::screen_history_count() = static_cast<s16>(cnt - 1);
}

// func_8013C174 (pick_title_reign_entry)
// Tail fragment using the caller's live s0: for action 0xC, loads the entry's reign count plus
// one (capped at 99) for editing and returns -1; otherwise clears it and returns 0.
s32 wr_pick_title_reign_entry(s32 entry) {
    const s32 in_s0 = 0;
    const s32 title = nm::title_on_the_line();
    const P<void> rec = wr_title_reign_entry(P<void>(kAddrTitles + static_cast<u32>(title) * kTitleStride), entry - 1);
    if (in_s0 == 0xC) {
        const u16 count = static_cast<u16>(nm::view::TitleHistoryRecordView(rec.a).days());
        nm::edited_reign_count() = (count < 99u) ? static_cast<u16>(count + 1u) : count;
        return -1;
    }
    nm::edited_reign_count() = 0u;
    return 0;
}

// func_8013CD50 (erase_title)
// Zeroes a title record and flags the matching data-page tab as changed.
s32 wr_erase_title(s32 title) {
    const u16 bit = (title >= 7) ? 0x20u : 0x40u;
    nm::data_page_tab() = static_cast<u16>(nm::data_page_tab() | bit);
    if (!nm::state::zero_title_at(kAddrTitles + static_cast<u32>(title) * kTitleStride)) {
        native::mem_zero_bytes(static_cast<s32>(kAddrTitles + static_cast<u32>(title) * kTitleStride), 0x34);
    }
    return 0;
}

// func_801400C4 (reset_match_object)
// Zeroes a match object record and sets its holder, kind and link fields to -1.
void wr_reset_match_object(s32 index) {
    native::weapons_clear_slot(index);
    const auto obj = nm::view::match_object(kAddrMatchObjects + static_cast<u32>(index) * kMatchObjectStride);
    nm::state::zero_match_object_at(obj.addr());
    obj.holder() = -1;
    obj.kind() = -1;
    obj.held_by() = -1;
    obj.last_holder() = -1;
    obj.link_10() = -1;
    obj.climber_side_0() = -1;
    obj.climber_side_1() = -1;
}

// func_801426CC (take_held_object)
// Transfers the object the holder is carrying to the taker, including the held flags.
void wr_take_held_object(P<void> taker_ptr, P<void> holder_ptr) {
    const auto taker = nm::view::wrestler(taker_ptr);
    const auto holder = nm::view::wrestler(holder_ptr);
    const s32 obj_idx = holder.ladder();
    const s32 taker_slot = static_cast<s32>(taker.slot());
    taker.ladder() = obj_idx;
    const auto obj = nm::view::match_object(kAddrMatchObjects + static_cast<u32>(obj_idx) * kMatchObjectStride);
    obj.held_by() = taker_slot;
    obj.last_holder() = taker_slot;
    taker.held_flags() = holder.held_flags();
    holder.held_flags() = 0u;
}

// func_801445F8 (play_object_sound)
// Plays one of a match object's sounds (chosen by its kind and 'which') at a wrestler slot
// (slot ids of 100+ play at slot 0); returns the sound id.
s32 wr_play_object_sound(u32 slot, s32 object, s32 which) {
    const s32 mask = (slot < 100u) ? -1 : 0;
    const s32 kind = nm::view::match_object(kAddrMatchObjects + static_cast<u32>(object) * kMatchObjectStride).kind();
    const u8 sound = nm::ptr<u8>(nm::addr::match_object_sound_rows)[kind * 5 + which];
    native::gce_play_wrestler_sound(static_cast<s32>(static_cast<s16>(slot & static_cast<u32>(mask))), static_cast<s32>(sound));
    return static_cast<s32>(sound);
}

} // namespace native
