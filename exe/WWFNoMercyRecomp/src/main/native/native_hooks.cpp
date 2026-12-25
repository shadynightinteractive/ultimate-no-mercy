// native_hooks.cpp -- native wrappers replacing mod RECOMP_HOOK / RECOMP_HOOK_RETURN entries
// on proved game functions in lifted.cpp and lifted_changed.inc (Batch 31+):
//   func_800FD970 -> hooks_plan0_choose      (native::orig_ai_plan_0_choose + sv_on_plan0_done)
//   func_8010DD38 -> hooks_scene_request     (100% native invalid-scene >= 25 guard + native::orig_build_pending_scene_stage)
//   func_800037BC -> hooks_music_stop        (tron_on_music_stop + native::orig_stop_music)
//   func_80005EFC -> hooks_roster_unpack     (roster_moves_pre/post + native::orig_unpack_moveset)
//   func_800DD5A4 -> hooks_sprite_request    (qa_sprite_request + native::orig_request_text_item)
//   func_800E8A14 -> hooks_page_wait         (arcade_story_page confirm + native::orig_show_message_and_read_answer)
//   func_800E299C -> hooks_pack_record       (bigshow_pack_pre/post + native::orig_pack_costume_for_save)
//   func_800E2AC0 -> hooks_pack_moves        (bigshow_pack_pre/post + native::orig_copy_moveset_to_save)
//   func_800E2B44 -> hooks_load_rules_preset (qa_preset_pre/post + native::orig_load_rules_preset)
//   func_800EBF70 -> hooks_story_rival       (bigshow_story_tables + native::orig_pick_belt_challenger)
//   func_800EC268 -> hooks_story_pick        (bigshow_story_tables + native::orig_pick_free_story_superstar)
//   func_800EC554 -> hooks_story_part        (bigshow_story_tables + native::orig_cast_story_part)
#include <cstdint>
#include <type_traits>
#include "lifted_overrides.h"
#include "native_rom_direct.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "native_direct_call.h"
#include "nm_globals.h"
#include "native_aki_mods.h"
#include "native_draw.h"
#include "native_hd.h"
#include "native_logic_core.h"
#include "native_logic_menus.h"
#include "native_logic_rt.h"
#include "native_logic_rumble.h"
#include "native_roster.h"
#include "native_slots.h"
#include "native_tron.h"
#include "native_hiac.h"
#include "nm_render_scene.h"

void arcade_media_stop_song_override(int fade_ticks);

namespace native {
void bigshow_story_tables(void);
void bigshow_pack_pre(s32 moves, u32 src);
void bigshow_pack_post();
void media_video_picked_direct(s32 v);
}

namespace arcade_view {
void frame_begin();
void frame_take(uint8_t* rdram);
void capture_frame(uint8_t* rdram, uint32_t end);
}

extern "C" {
void func_800005E0(uint8_t* rdram, recomp_context* ctx);
void func_80006154(uint8_t* rdram, recomp_context* ctx);
void func_800159FC(uint8_t* rdram, recomp_context* ctx);
void func_80034440(uint8_t* rdram, recomp_context* ctx);
void func_800DBB80(uint8_t* rdram, recomp_context* ctx);
void func_800DDA6C(uint8_t* rdram, recomp_context* ctx);
void func_800E0158(uint8_t* rdram, recomp_context* ctx);
void func_800E1454(uint8_t* rdram, recomp_context* ctx);
void func_80115000(uint8_t* rdram, recomp_context* ctx);
void func_801163C4(uint8_t* rdram, recomp_context* ctx);
void func_801166B8(uint8_t* rdram, recomp_context* ctx);
void func_80116AC4(uint8_t* rdram, recomp_context* ctx);
void func_80116CDC(uint8_t* rdram, recomp_context* ctx);
void func_80117F28(uint8_t* rdram, recomp_context* ctx);
void func_80119C28(uint8_t* rdram, recomp_context* ctx);
void func_8011D400(uint8_t* rdram, recomp_context* ctx);
void func_801308FC(uint8_t* rdram, recomp_context* ctx);
void func_8013140C(uint8_t* rdram, recomp_context* ctx);
void func_80138E80(uint8_t* rdram, recomp_context* ctx);
void func_8014012C(uint8_t* rdram, recomp_context* ctx);
void func_80142620(uint8_t* rdram, recomp_context* ctx);
void osVirtualToPhysical_recomp(uint8_t* rdram, recomp_context* ctx);
void rw_dlbase_s2(uint8_t* rdram, recomp_context* ctx);
void rw_dlbase_v0_v1(uint8_t* rdram, recomp_context* ctx);
}

int arcade_heap_test_native();
void arcade_scene_dropped_native(int32_t scene);

#include "native_hooks_bodies.inc"

namespace {

// Truncates a 32-bit float to a signed 8-bit integer matching MIPS trunc.w.s behavior for match-end stat packing.
inline s8 trunc_s8_f32(f32 f) {
    if (f >= 2147483648.0f) {
        return static_cast<s8>(static_cast<u32>(static_cast<s32>(f - 2147483648.0f)) | 0x80000000u);
    }
    return static_cast<s8>(static_cast<s32>(f));
}

// Native match state-machine body (func_80114514): handles pre-match initialization (phase 0), opening countdown
// and model reveal (phase 1), live match simulation and finish checks (phase 2), winner resolution (phase 3),
// and post-match replay/skip handling plus end-of-match stat packing (phase 4).
void hooks_match_step_body(void) {
    const s32 gp_slots = nm_slot_count();
    const u32 phase = nm::match_phase_counter();
    switch (static_cast<nm::consts::MatchPhase>(phase)) {
    case nm::consts::MatchPhase::kPreMatchInit:
        if (nm::match_start_flags() & nm::consts::MatchWords::kStartAgain) {
            nm::match_lock_bits() &= static_cast<u16>(~nm::consts::MatchWords::kLockLatePhase);
            game::start_replay_rings();
            native::gce_set_up_match_objects(0);
        } else {
            native::gla_update_match_wrestlers_step(0);
            nm::result_entry() = 0;
            nm::match_lock_bits() = 0u;
            nm::match_ended_from_pause() = 0;
            game::start_replay_rings();
            native::sh_set_clock(P<void>(nm::addr::match_minutes), 0, 0);
            native::sh_set_clock(P<void>(nm::addr::match_clock), 0, 0);
            (void)native::ringstage_count_out(0);
            native::gce_set_up_match_objects(0);
            native::awa_free_spent_effects_and_sync_objects();
        }
        native::wr_hide_pin_count();
        native::ringstage_match_arrive();
        nm::ref<s32>(nm::addr::match_phase_timer) = 0x1E;
        nm::match_start_flags() &= 0xE7u;
        nm::match_phase_counter() += 1u;
        return;

    case nm::consts::MatchPhase::kCountdownAndReveal: {
        s32 timer = nm::ref<s32>(nm::addr::match_phase_timer);
        if (timer == 0x1E) {
            const nm::view::WrestlerView wrestlers(nm::addr::wrestler_records);
            s32 slot = 0;
            do {
                const nm::view::WrestlerView wrestler = wrestlers[slot];
                if (wrestler.superstar() == nm::consts::Slots::kEmptySuperstar) {
                    if (wrestler.control_flags() & nm::consts::WrestlerFlags::ControlFlags::kRunIn) {
                        native::gta_show_model(static_cast<s32>(static_cast<s16>(slot)), 0);
                    }
                } else if (wrestler.state() == static_cast<s32>(nm::consts::WrestlerStateId::kWalkIn)) {
                    native::gta_show_model(static_cast<s32>(static_cast<s16>(slot)), 0);
                }
                slot += 1;
            } while (slot < gp_slots);
            timer = nm::ref<s32>(nm::addr::match_phase_timer);
        }
        if (timer == 0x1C) {
            nm::match_start_flags() |= 0x10u;
        }
        native::gla_update_match_wrestlers_step(1);
        const s32 next_timer = nm::ref<s32>(nm::addr::match_phase_timer) - 1;
        nm::ref<s32>(nm::addr::match_phase_timer) = next_timer;
        if (next_timer < 0) {
            const u8 f_or8 = static_cast<u8>(nm::match_start_flags() | 8u);
            const u8 f_clr4 = static_cast<u8>(f_or8 & 0xFBu);
            nm::match_start_flags() = f_clr4;
            if (f_or8 & nm::consts::MatchWords::kStartAgain) {
                nm::match_start_flags() = static_cast<u8>(f_or8 & 0xF9u);
            } else {
                nm::match_start_flags() = static_cast<u8>(f_clr4 | 1u);
                native::ui_set_hud_count(9, 0);
                native::ui_show_hud_count_message();
            }
            nm::match_phase_counter() += 1u;
        }
        return;
    }

    case nm::consts::MatchPhase::kLive:
        if (static_cast<u32>(nm::scene_word()) & 2u) {
            native::ringstage_replay_pose();
            return;
        }
        native::hooks_rumble_frame();
        native::gla_update_match_wrestlers_step(1);
        native::glc_run_pin_count();
        if ((native::gam_tick_match_clock() == 0) &&
            (native::ringstage_count_out(2) == 0) &&
            (native::story_count_out_check(8) == 0) &&
            (native::story_count_out_check(0x40) == 0) &&
            (native::story_count_out_check(0x20) == 0) &&
            (native::story_count_out_check(0x10) == 0) &&
            (native::story_count_out_check(0x100) == 0) &&
            (native::story_count_out_check(0x200) == 0) &&
            (native::story_count_out_check(0x400) == 0) &&
            (native::story_count_out_check(0x800) == 0) &&
            (native::story_count_out_check(0x1000) == 0)) {
            return;
        }
        nm::match_phase_counter() += 1u;
        return;

    case nm::consts::MatchPhase::kWinnerResolution: {
        // Round 9 Item 11: Clear any walk-in/run-in sequence locks and abort unfinished run-in
        // walk-ins (state 0xA3) at match end so record_replay_frame & kPostMatch can NEVER hang!
        nm::match_lock_bits() &= static_cast<u16>(~(0x300Fu | nm::consts::MatchWords::kLockLatePhase));
        {
            const nm::view::WrestlerView wrestlers(nm::addr::wrestler_records);
            for (s32 s = 0; s < gp_slots; ++s) {
                const auto ws = wrestlers[s];
                if (ws.superstar() == nm::consts::Slots::kEmptySuperstar) continue;
                if (static_cast<s32>(ws.state()) == static_cast<s32>(nm::consts::WrestlerStateId::kWalkIn)) {
                    native::wh_change_state(static_cast<s32>(ws.addr()),
                        static_cast<s32>(nm::consts::WrestlerStateId::kIdle));
                }
            }
        }
        const s32 win = native::six_rw_80119C28();
        const u8 f99 = nm::match_fade_flags();
        nm::match_winner_override() = win;
        if (f99 & 0x10u) {
            nm::ref<s32>(nm::addr::match_phase_delay) = 0x96;
        } else {
            nm::match_fade_flags() = static_cast<u8>(f99 | nm::consts::MatchWords::kFadeBit40);
            nm::ref<s32>(nm::addr::match_phase_delay) = 0;
        }
        native::gla_update_match_wrestlers_step(1);
        nm::match_phase_counter() += 1u;
        return;
    }

    case nm::consts::MatchPhase::kPostMatch: {
        static s32 s_post_replay_wait = 0;
        if (nm::ref<s32>(nm::addr::match_phase_delay) == 0) {
            s_post_replay_wait = 0;
        }
        // Keep stale run-in/walk-in lock bits cleared throughout post-match so finish replay always runs.
        nm::match_lock_bits() &= static_cast<u16>(~(0x300Fu | nm::consts::MatchWords::kLockLatePhase));
        const u8 f99 = nm::match_fade_flags();
        if (!(f99 & 0x10u)) {
            if ((f99 & 0x20u) && nm::match_area() < nm::consts::Area::kFirstBackstageArea) {
                const s32 win_idx = nm::match_winner_slot();
                const u32 val = static_cast<u32>(nm::ptr<u32>(nm::addr::rumble_walk_in_shot_bits)[win_idx]) | 0x20u;
                nm::camera_shot() = static_cast<s16>(val);
            }
            if (static_cast<u32>(nm::scene_word()) & 2u) {
                native::ringstage_replay_pose();
            } else {
                native::gla_update_match_wrestlers_step(1);
            }
        } else {
            native::gla_update_match_wrestlers_step(1);
        }
        const s32 post_t = nm::ref<s32>(nm::addr::match_phase_delay) + 1;
        nm::ref<s32>(nm::addr::match_phase_delay) = post_t;
        if (post_t == 0x5A) {
            native::util_empty_800DBB80();
        }
        const s32 cur_t = nm::ref<s32>(nm::addr::match_phase_delay);
        if (cur_t >= 0x5B) {
            if (static_cast<u32>(nm::match_flags()) & nm::consts::MatchFlags::kBit2000000) {
                if (cur_t >= 0xB5) {
                    nm::ref<s32>(nm::addr::match_phase_delay) = 0x7530;
                }
            } else {
                if (cur_t >= 0x10F) {
                    const u32 sw_now = static_cast<u32>(nm::scene_word());
                    if ((sw_now & 0x100u) != 0u) {
                        // Round 9 Item 11: If the winner was prevented from reaching state 0x1B Phase 6
                        // (e.g., interrupted by a valet/interferer or on the Cell roof), kick off the
                        // finish replay once; if replay still fails to start after 45 frames, exit cleanly.
                        if ((sw_now & 2u) == 0u) {
                            nm::scene_word() = static_cast<s32>(sw_now | 1u);
                            nm::match_fade_flags() &= 0xDFu;
                            s_post_replay_wait++;
                        } else {
                            s_post_replay_wait = 0;
                        }
                        nm::ref<s32>(nm::addr::match_phase_delay) = (s_post_replay_wait >= 45) ? 0x7530 : 0x10F;
                    } else {
                        nm::ref<s32>(nm::addr::match_phase_delay) = 0x7530;
                    }
                }
                for (s32 pad = 0; pad < 4; pad++) {
                    if (nm::ref<u16>(nm::addr::controller_pressed + static_cast<u32>(pad) * 0xCu) & 0xD00Fu) {
                        const u32 f7c = static_cast<u32>(nm::scene_word());
                        if (!(f7c & 2u) && (f7c & 0x100u)) {
                            nm::scene_word() = static_cast<s32>(f7c | 1u);
                            nm::match_fade_flags() &= 0xDFu;
                        } else {
                            nm::ref<s32>(nm::addr::match_phase_delay) = 0x7530;
                        }
                    }
                }
            }
        }
        if (nm::ref<s32>(nm::addr::match_phase_delay) >= 0x7530) {
            nm::match_fade_flags() |= 0x80u;
            if (nm::match_ended_from_pause() == 0) {
                const nm::view::WrestlerView wrestlers(nm::addr::wrestler_records);
                s32 slot = 0;
                do {
                    const nm::view::WrestlerView wrestler = wrestlers[slot];
                    const nm::view::SlotExtrasView extras(nm::addr::slot_extras + static_cast<u32>(slot) * 8u);
                    extras.spirit_rate() = static_cast<s8>(static_cast<s16>(wrestler.stamina()));
                    extras.stat_1() = trunc_s8_f32(wrestler.body_part_health());
                    extras.stat_4() = trunc_s8_f32(wrestler.body_part_health_1());
                    extras.stat_2() = trunc_s8_f32(wrestler.body_part_health_2());
                    extras.stat_3() = trunc_s8_f32(wrestler.body_part_health_3());
                    extras.stat_5() = trunc_s8_f32(wrestler.body_part_health_4());
                    const s8 hurt_part = wrestler.hurt_part();
                    extras.flags_6() = static_cast<s8>((wrestler.look_bits() & nm::consts::WrestlerFlags::LookBits::kEndEvent) ? 1 : 0);
                    extras.flags_7() = hurt_part;
                    slot += 1;
                } while (slot < gp_slots);
            }
        }
        return;
    }

    default:
        return;
    }
}

}  // namespace

namespace native {

// Wraps CPU AI plan-0 decision selection (func_800FD970) and runs post-choice Survivor Series hook logic.
void hooks_plan0_choose(void) {
    native::orig_ai_plan_0_choose();
    native::logic_sv_plan0_done();
}

// Guards pending arena/stage scene transitions (func_8010DD38) by dropping invalid scene IDs (>= 25) before stage build.
void hooks_scene_request(s32 keep_hidden) {
    if (nm::stage_pending() != 0) {
        if (arcade_heap_test_native() == 9) {
            nm::scene_stage() = 255;
        }
        const s16 wanted = nm::scene_stage();
        if (wanted >= nm::consts::kFirstInvalidSceneId) {
            arcade_scene_dropped_native(wanted);
            nm::stage_pending() = 0;
        }
    }
    native::orig_build_pending_scene_stage(keep_hidden);
}

// Notifies the TitanTron media subsystem before fading out or stopping background music (func_800037BC).
void hooks_music_stop(s32 frames) {
    ::arcade_media_stop_song_override(frames);
    native::tron_music_stop(frames);
    native::orig_stop_music(frames);
}

// Brackets moveset unpacking (func_80005EFC) with extended-roster pre/post hooks for added Superstars.
void hooks_roster_unpack(s32 moves, s32 slots, s32 abilities, s32 abilities_out) {
    native::roster_moves_pre(static_cast<u32>(moves), static_cast<u32>(slots), static_cast<u32>(abilities_out));
    nm::state::on_rdram_pre_access_range(static_cast<u32>(slots), 0x6D8u);
    nm::state::on_rdram_pre_access_range(static_cast<u32>(abilities_out), 0x70u);
    native::orig_unpack_moveset(moves, slots, abilities, abilities_out);
    native::roster_moves_post();
    nm::state::on_rdram_write_range(static_cast<u32>(slots), 0x6D8u);
    nm::state::on_rdram_write_range(static_cast<u32>(abilities_out), 0x70u);
}

// Intercepts menu/HUD text sprite requests (func_800DD5A4) for QA telemetry before queuing the stock text item.
s32 hooks_sprite_request(s32 text, s32 x, s32 y, s32 key, s32 flags) {
    native::logic_qa_sprite_request(static_cast<u32>(text));
    return native::orig_request_text_item(text, x, y, key, flags);
}

// Wraps dialog message waits (func_800E8A14), injecting an A-button press when automated story-page confirm is active.
s32 hooks_page_wait(s32 page) {
    if (native::logic_story_page()) {
        nm::pad_pressed() |= 0x8000u;
    }
    return native::orig_show_message_and_read_answer(page);
}

// Brackets costume record save-packing (func_800E299C) with extended-Superstar pre/post translation hooks.
void hooks_pack_record(s32 destination, s32 record) {
    native::bigshow_pack_pre(0, static_cast<u32>(record));
    native::orig_pack_costume_for_save(destination, record);
    native::bigshow_pack_post();
}

// Brackets moveset save-copying (func_800E2AC0) with extended-Superstar pre/post translation hooks.
void hooks_pack_moves(s32 destination, s32 moveset) {
    native::bigshow_pack_pre(1, static_cast<u32>(moveset));
    native::orig_copy_moveset_to_save(destination, moveset);
    native::bigshow_pack_post();
}

// Wraps match-rules preset loading (func_800E2B44) with QA preset pre/post hooks.
void hooks_load_rules_preset(s32 preset, s32 rows) {
    native::logic_qa_preset_pre(preset, static_cast<u32>(rows));
    native::orig_load_rules_preset(preset, rows);
    native::logic_qa_preset_post();
}

// Refreshes extended Championship/Story tables before selecting a title challenger (func_800EBF70).
u32 hooks_story_rival(s32 belt) {
    native::bigshow_story_tables();
    return native::orig_pick_belt_challenger(belt);
}

// Refreshes extended Story casting tables before picking an unassigned Superstar for a story slot (func_800EC268).
u32 hooks_story_pick(s32 code) {
    native::bigshow_story_tables();
    return native::orig_pick_free_story_superstar(code);
}

// Refreshes extended Story casting tables before assigning a Superstar to a storyline role (func_800EC554).
void hooks_story_part(s32 part, s32 slot) {
    native::bigshow_story_tables();
    native::orig_cast_story_part(part, slot);
}

// ---- Batch 32: remaining 15 proved lifted_changed.inc hooked functions ----

// Loads a game overlay into RAM and notifies native logic afterward so overlay-dependent patches can be applied.
void hooks_load_overlay(s32 rom_start, s32 rom_end, s32 ram_start,
                        s32 arg3, s32 arg4, s32 arg5, s32 arg6, s32 bss_start, s32 bss_end) {
    native::orig_load_overlay(rom_start, rom_end, ram_start, arg3, arg4, arg5, arg6, bss_start, bss_end);
    native::logic_overlay_loaded();
}

// Brackets frame draw-pass queueing with view capture, HD texture frame lifecycle, and TitanTron hard-cam setup.
void hooks_frame_take(s32 frame_index) {
    arcade_view::frame_take(lift_rdram);
    native::hd_frame(frame_index);
    native::tron_hardcam_build(frame_index);
    native::orig_queue_frame_draw_passes(frame_index);
    native::hd_frame_done();
}

// Updates stock in-match HUD panels and applies Royal Rumble HUD adjustments afterward.
void hooks_update_hud(void) {
    native::orig_update_hud_panels();
    native::logic_rr_hud();
}

// Brackets per-row menu layout and animation updates with custom menu-row pre/post hooks.
void hooks_update_menu_row(P<void> row, s32 flags, P<void> place, f32 scale, P<void> style) {
    native::logic_row_update(row.a);
    native::orig_update_menu_row(row, flags, place, scale, style);
    native::logic_row_update_done();
}

// Host-struct overload of hooks_update_menu_row using a caller-owned nm::MenuRowPlacement.
void hooks_update_menu_row_host(P<void> row, s32 flags, nm::MenuRowPlacement* place, f32 scale, P<void> style) {
    native::logic_row_update(row.a);
    native::orig_update_menu_row_host(row, flags, place, scale, style);
    native::logic_row_update_done();
}

// Prepares custom entrant-count page state before the menu skips ahead across match setup screens.
s32 hooks_pages_skip(P<void> record, s32 action) {
    native::logic_number_setup();
    return native::orig_menu_start_skip_ahead(record, action);
}

// Dispatches a confirmed menu action and notifies native menu logic afterward for non-negative action IDs.
s32 hooks_menu_action(s32 action, s32 record, s32 item) {
    const s32 next = native::orig_run_menu_action(action, record, item);
    if (action >= 0) {
        native::logic_menu_action_done(action);
    }
    return next;
}

// Records QA sprite-draw telemetry for a text request before emitting its draw commands to the display list.
void hooks_sprite_draw(P<P<void>> display_list, P<void> request, s32 level, s32 flags) {
    native::logic_qa_sprite_draw(request.a, level);
    native::orig_draw_text_request(display_list, request, level, flags);
}

// Updates custom menu sprite overlays before flushing the stock menu text queue to the display list.
void hooks_menu_sprites(s32 display_list, s32 fade) {
    native::logic_menu_sprites();
    native::orig_draw_menu_text_queue(display_list, fade);
}

// Runs the ring-void out-of-bounds guard and custom Royal Rumble frame logic before stock run-in and entrance checks.
void hooks_rumble_frame(void) {
    native::logic_ring_void_guard();
    native::logic_rr_frame();
    native::orig_start_run_ins_and_rumble_entrances();
}

// Notifies the native media subsystem of the chosen preview clip before showing the stock menu video preview.
void hooks_menu_video(s32 video) {
    native::media_video_picked_direct(video);
    native::orig_show_menu_video_preview(video);
}

// Brackets participant-count number-page initialization with custom menu setup pre/post hooks.
s32 hooks_number_setup(void) {
    native::logic_number_setup();
    const s32 r = native::orig_set_up_number_page();
    native::logic_number_setup_done();
    return r;
}

// Runs stock participant-count confirmation and notifies native menu logic to commit the chosen count.
s32 hooks_number_confirm(void) {
    const s32 r = native::orig_confirm_number_page();
    native::logic_number_confirm_done();
    return r;
}

// Brackets match-type rule application with Survivor Series pre/post overrides and preset-completion hooks.
void hooks_rules_apply(s32 apply) {
    native::survivor_rules_apply_pre_direct(apply);
    native::orig_apply_match_type_rules(apply);
    native::survivor_rules_apply_post_direct();
    native::logic_rules_preset_done();
}

// Wraps match creation from character-select picks with Royal Rumble pre/post finalization hooks.
s32 hooks_match_finalize(s32 keep_slots) {
    native::logic_rr_finalize_pre();
    const s32 r = native::orig_set_up_match_from_picks(keep_slots);
    native::logic_rr_finalize_post();
    return r;
}

// Builds stock match wrestler records and applies extended slot-table fixups afterward for multi-wrestler matches.
void hooks_build_match_records(void) {
    native::orig_build_match_records();
    native::slots_on_records();
}

// ---- Batch 33: frame display list begin/end (func_80002BB4/80002DE4) + match moves unpack (func_8013CBAC) ----

// Begins a frame's RDP/RSP display list (func_80002BB4): notifies view/draw/TitanTron subsystems, selects the
// active display-list buffer (including six-plus wrestler mode), optionally emits screen-clear fill strips, and sets initial render state.
s32 hooks_frame_list_begin(u32 picture, s32 clear) {
    if (static_cast<s16>(clear) != 0) arcade_view::frame_begin();
    native::dl_big_begin();
    native::draw_frame_begin(picture);
    native::tron_frame_begin(picture);

    const s32 slot = nm::colour_tint_frame();
    u32 dl = (nm::six_current_count() >= 5)
        ? static_cast<u32>(nm::ptr<u32>(nm::addr::six_display_list_table)[slot])
        : static_cast<u32>(nm::ptr<u32>(nm::addr::graphics_task_record_ptrs)[slot]);
    auto put = [&](u32 w0, u32 w1) {
        const nm::view::GfxView cmd(dl);
        cmd.w0_u() = w0;
        cmd.w1_u() = w1;
        dl += nm::consts::RecordSize::kGfx;
    };

    put(0xDB060000u, 0u);
    const s32 seg1_vaddr = nm::graphics_rom_block();
    const u32 seg1_phys = static_cast<u32>(native::os_virtual_to_physical(seg1_vaddr));
    put(0xDB060004u, seg1_phys);
    put(0xDB0E0000u, static_cast<u32>(nm::ref<u16>(picture + 4u)));
    put(0xDE000000u, 0x01000010u);

    if ((clear << 16) != 0) {
        put(0xFF1001DFu, static_cast<u32>(nm::ref<u32>(picture)) - nm::consts::Memory::kRdramBase);
        put(0xE3000A01u, 0x00300000u);
        put(0xE200001Cu, 0u);
        put(0xF7000000u, 0x00010001u);
        for (u32 t3 = 0u; t3 < 0x50u; t3++) {
            const u32 y0 = (t3 * 3u) & 0x3FFu;
            const u32 y1 = ((t3 + 1u) * 3u - 1u) & 0x3FFu;
            put(0xF677C000u | (y1 << 2), y0 << 2);
        }
        put(0xE7000000u, 0u);
    }

    put(0xD7000002u, 0xFFFFFFFFu);
    put(0xD9C0F9FAu, 0u);
    put(0xD9FFFFFFu, 0x00200404u);
    put(0xE3000A01u, 0u);
    put(0xE3001001u, 0x00008000u);
    return static_cast<s32>(dl);
}

// Finalizes and submits the frame display list (func_80002DE4) after capturing view telemetry and closing extended DL buffers.
void hooks_frame_list_end(P<s32> arg0, s32 arg1, s32 arg2, s32 arg3) {
    arcade_view::capture_frame(lift_rdram, static_cast<u32>(arg1));
    native::dl_big_end();
    hooks_frame_list_end_body(arg0, arg1, arg2, arg3);
    native::dl_big_done();
}

// Brackets in-match moveset unpacking (func_8013CBAC) with extended-roster pre/post hooks for added Superstars.
void hooks_match_moves_unpack(s32 arg0, s32 arg1, P<void> arg2) {
    native::roster_match_moves_pre(arg0, static_cast<u32>(arg1), arg2.a);
    hooks_match_moves_body(arg0, arg1, arg2);
    native::roster_match_moves_post();
}

// ---- Batch 34: match logic step (func_80114514) — final non-companion hook ----

// Executes the native match state-machine step (func_80114514) and runs per-frame native match logic hooks afterward.
void hooks_match_step(void) {
    hooks_match_step_body();
    native::logic_match_step();
}

// ---- Batch 49: final 4 hooked functions (func_800012B0, func_80106AB0, func_800EF478, func_80113E30) ----

// Captures a renderer-agnostic SceneFrame snapshot from authoritative native C++ state when
// Enhanced Native GPU mode or diagnostic scene capture is active (zero cost in Classic RT64 mode).
static void publish_native_render_scene() {
    if (!nm::render::scene_capture_active()) return;
    auto& br = nm::render::bridge();
    auto& frame = br.begin_publish();
    const auto& t2 = nm::state::tier2();

    frame.in_match = (t2.active_overlay == nm::state::ActiveOverlay::OvlE);
    frame.match_phase = static_cast<u32>(nm::match_phase_counter());
    frame.match_frames = static_cast<u16>(nm::match_frames());

    frame.arena.venue_id = static_cast<u8>(nm::match_venue());
    frame.arena.venue_mode = static_cast<u8>(nm::venue_mode());
    frame.arena.match_area = static_cast<s32>(nm::match_area());
    frame.arena.match_flags = static_cast<s32>(nm::match_flags());
    frame.arena.cage_active = (static_cast<u32>(frame.arena.match_flags) & nm::consts::MatchFlags::kSteelCage) != 0u;
    for (std::size_t i = 0u; i < nm::state::kRopePushCount; ++i) {
        const auto& rp = t2.rope_push[i];
        auto& dst = frame.arena.ropes[i];
        dst.side = static_cast<u8>(i / 3u);
        dst.strand = static_cast<u8>(i % 3u);
        dst.kind = rp.kind;
        dst.frames = rp.frames;
        dst.current_y = rp.current_y;
        dst.current_z = rp.current_z;
    }

    const auto& cam_mode = nm::state::tier1().camera_mode;
    if (frame.in_match) {
        frame.camera.pos = { cam_mode.final_cam[0], cam_mode.final_cam[1], cam_mode.final_cam[2] };
        frame.camera.target = { cam_mode.final_cam[3], cam_mode.final_cam[4], cam_mode.final_cam[5] };
    } else {
        frame.camera.pos = { cam_mode.rendered_eye[0], cam_mode.rendered_eye[1], cam_mode.rendered_eye[2] };
        frame.camera.target = { cam_mode.rendered_target[0], cam_mode.rendered_target[1], cam_mode.rendered_target[2] };
    }
    frame.camera.area = cam_mode.camera_area;
    frame.camera.mode = cam_mode.camera_mode;
    frame.camera.shot = cam_mode.camera_shot;
    frame.camera.shake_offset = static_cast<s16>(nm::arena_shake_offset());
    frame.camera.valid = true;

    if (frame.in_match) {
        const s32 slots = nm_slot_count();
        const std::size_t n = (slots > 0 && static_cast<std::size_t>(slots) <= nm::state::kWrestlerCount)
            ? static_cast<std::size_t>(slots)
            : nm::state::kWrestlerCount;
        for (std::size_t i = 0u; i < n; ++i) {
            const auto& w = t2.wrestlers[i];
            if (static_cast<s16>(w.superstar) == -1) continue;
            nm::render::RenderWrestler rw{};
            rw.slot = static_cast<s32>(w.slot);
            rw.superstar_id = w.superstar;
            rw.state = w.state;
            rw.pos = { w.x, w.y, w.z };
            rw.facing = w.facing;
            rw.spirit = w.spirit;
            rw.meter_flags = w.meter_flags;
            rw.match_flags = w.match_flags;
            rw.visible = true;
            br.attach_staged_bones(rw);
            frame.wrestlers.push_back(rw);
        }
        for (std::size_t i = 0u; i < nm::state::kMatchObjectCount; ++i) {
            const auto& mo = t2.match_objects[i];
            if (mo.kind == 0) continue;
            nm::render::RenderProp rp{};
            rp.index = static_cast<s32>(i);
            rp.kind = mo.kind;
            rp.holder = mo.holder;
            rp.flags = mo.flags;
            rp.pos = { mo.x, mo.y, mo.z };
            rp.angle_x = mo.angle_50;
            rp.angle_y = mo.angle_54;
            rp.angle_z = mo.angle_58;
            rp.visible = true;
            frame.props.push_back(rp);
        }
    } else if (t2.active_overlay == nm::state::ActiveOverlay::OvlB) {
        for (std::size_t i = 0u; i < nm::state::kEffectRecordCount; ++i) {
            const auto& er = t2.effect_records[i];
            if (er.definition.addr == 0u || er.bone_hidden != 0u || er.hidden_flag != 0u) continue;
            nm::render::RenderEffect re{};
            re.kind = static_cast<s32>(er.colour_index);
            re.pos = { static_cast<f32>(er.burst_x), static_cast<f32>(er.burst_e6), static_cast<f32>(er.burst_y) };
            re.scale = 1.0f;
            re.color_rgba = (static_cast<u32>(er.colour_r) << 24) |
                            (static_cast<u32>(er.colour_g) << 16) |
                            (static_cast<u32>(er.colour_b) << 8) |
                            static_cast<u32>(er.colour_a);
            re.visible = true;
            frame.effects.push_back(re);
        }
        for (std::size_t i = 0u; i < nm::state::kEffectParticleCount; ++i) {
            const auto& ep = t2.effect_particles[i];
            if (ep.age < 0) continue;
            const auto& wp = t2.effect_particle_world_pos[i];
            nm::render::RenderEffect re{};
            re.kind = static_cast<s32>(ep.kind);
            re.pos = { wp[0], wp[1], wp[2] };
            re.scale = 1.0f;
            const u8 a = static_cast<u8>(ep.fade_level > 0 ? (ep.fade_level < 255 ? ep.fade_level : 255) : 0);
            re.color_rgba = 0xFFFFFF00u | static_cast<u32>(a);
            re.visible = (a != 0u);
            frame.effects.push_back(re);
        }
    } else if (t2.active_overlay == nm::state::ActiveOverlay::OvlD) {
        for (u32 i = 0u; i < nm::state::kWidgetCount; ++i) {
            const auto& w = t2.widgets[i];
            if (static_cast<u8>(w.mode) == 0x80u) continue;
            if (w.picture.addr == 0u && i != nm::state::kWidgetPoolCount) continue;
            nm::render::RenderWidget rw{};
            rw.id = static_cast<std::int32_t>(i);
            rw.kind = static_cast<std::int16_t>(w.picture_file);
            rw.x = w.x;
            rw.y = w.y;
            rw.scale_x = w.scale_x;
            rw.scale_y = w.scale_y;
            const float a_clamped = (w.alpha < 0.0f) ? 0.0f : (w.alpha > 255.0f ? 255.0f : w.alpha);
            rw.alpha = static_cast<std::uint8_t>(a_clamped);
            rw.visible = true;
            frame.widgets.push_back(rw);
        }
    }

    br.finish_publish();
}

// Runs per-frame native logic, AKI camera, cheat, and quick-match updates before waiting for a free framebuffer (func_800012B0).
void hooks_frame_submit(P<void> arg0) {
    native::logic_frame(arg0.a);
    native::aki_camera_on_frame();
    native::aki_cheats_on_frame();
    native::aki_qm_on_frame();
    publish_native_render_scene();
    native::orig_wait_framebuffer_free(arg0);
}

// Updates quick-match intro handling before advancing the scene overlay frame (func_80106AB0).
s32 hooks_intro_frame(void) {
    native::aki_qm_on_intro();
    return native::orig_run_scene_overlay_frame();
}

// Initializes an attract-mode demo match (func_800EF478) and applies post-setup native logic, QA demo flags, and quick-match hooks.
s32 hooks_demo_setup(s32 arg0) {
    native::hiac_set_armed(false);
    const s32 demo_kept = native::orig_set_up_demo_match(arg0);
    native::logic_demo_setup_done();
    native::logic_qa_demo_flags();
    native::aki_qm_after_demo_setup();
    return demo_kept;
}

// Allocates and initializes match memory (func_80113E30), then runs extended wrestler-slot and quick-match post-init hooks.
void hooks_match_memory_setup(s32 arg0) {
    native::orig_set_up_match_memory(arg0);
    // Attach extended N64 heap regions (HEAP_MID + HEAP_HIGH) immediately so frame-0 direct match
    // boots (e.g. --hiac-qa=roof with all 21 Revenge+WM2000 custom weapon pools) never exhaust the 3.18 MB base heap.
    native::logic_heap_service();
    native::slots_on_memory();
    native::aki_qm_after_match_init();
}

}  // namespace native
