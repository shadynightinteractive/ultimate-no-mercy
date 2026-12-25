// native_rom_short_helpers.cpp -- Clean native C++ short wrappers, sound-script opcodes,
// scheduler/OS helpers, pick/pak accessors, and combat stubs (Batch 72: 80 functions).
//
// Most of these are one- or two-line routines from the original game: empty hooks and
// constant-return stubs, sound-script opcodes that flip one channel setting, thin
// wrappers that forward to a bigger native routine with fixed arguments, and small
// accessors for the wrestler-select picks and controller-pak note table.

#include <cstdint>
#include "lift_call.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "lifted_overrides.h"
#include "nm_globals.h"
#include "native_direct_call.h"

extern "C" {
void osCreateThread_recomp(uint8_t* rdram, recomp_context* ctx);
void osStartThread_recomp(uint8_t* rdram, recomp_context* ctx);
void osSendMesg_recomp(uint8_t* rdram, recomp_context* ctx);
}

namespace {

// Signal-processor status and program-counter hardware registers.
constexpr u32 kAddrSpStatusReg = 0xA4040010u;
constexpr u32 kAddrSpPcReg = 0xA4080000u;

// Tiny typed read/write helpers for emulated RAM addresses.
inline s32 rd_s32(u32 a) { return *P<s32>(a); }
inline u32 rd_u32(u32 a) { return *P<u32>(a); }
inline void wr_s32(u32 a, s32 v) { *P<s32>(a) = v; }
inline void wr_u32(u32 a, u32 v) { *P<u32>(a) = v; }

} // namespace

namespace native {

// func_80124688 (empty_80124688)
// Empty hook; does nothing.
void sh_empty_80124688(void) {}

// func_8012FD8C (always_minus_one_8012FD8C)
// Stub that always returns -1.
s32 sh_always_minus_one_8012FD8C(void) { return -1; }

// func_80130170 (end_pose_is_lying)
// Returns 1 when the wrestler's end pose is one of the lying-down poses (0x14..0x2F).
s32 sh_end_pose_is_lying(P<void> wrestler) {
    u32 ep = (u32)nm::view::WrestlerView(wrestler).end_pose();
    return ((u32)(ep - 0x14u) < 0x1Cu) ? 1 : 0;
}

// func_801312C4 (always_minus_one_801312C4)
// Stub that always returns -1.
s32 sh_always_minus_one_801312C4(void) { return -1; }

// func_80131BA0 (scene_word_bit_1_set)
// Returns 1 if bit 1 of the scene word is set, else 0.
s32 sh_scene_word_bit_1_set(void) { return (nm::scene_word() & 2) != 0 ? 1 : 0; }

// func_80133FD8 (empty_80133FD8)
// Empty hook; does nothing.
void sh_empty_80133FD8(void) {}

// func_80135178 (always_zero_80135178)
// Stub that always returns 0.
s32 sh_always_zero_80135178(void) { return 0; }

// func_80135E74 (empty_80135E74)
// Empty hook; does nothing.
void sh_empty_80135E74(void) {}

// func_801388D0 (empty_801388D0)
// Empty hook; does nothing.
void sh_empty_801388D0(void) {}

// func_8013B09C (always_minus_one_8013B09C)
// Stub that always returns -1.
s32 sh_always_minus_one_8013B09C(void) { return -1; }

// func_8013B57C (empty_8013B57C)
// Empty hook; does nothing.
void sh_empty_8013B57C(void) {}

// func_8013DD9C (field_kind)
// Looks up the kind byte for an edit field. `label` (low 7 bits) indexes a table of
// 3-byte entries.
u32 sh_field_kind(s32 label) { return (u32)*P<u8>(nm::addr::appearance_marker_screen_y + (u32)((label & 0x7F) * 3)); }

// func_8013DDB8 (field_max_length)
// Looks up the maximum text length for an edit field from the same 3-byte-entry table.
u32 sh_field_max_length(s32 label) { return (u32)*P<u8>(nm::addr::edit_field_max_lengths + (u32)((label & 0x7F) * 3)); }

// func_8013DDD4 (field_extra)
// Looks up the extra byte for an edit field from the same 3-byte-entry table.
u32 sh_field_extra(s32 label) { return (u32)*P<u8>(nm::addr::edit_field_extras + (u32)((label & 0x7F) * 3)); }

// func_801407C0 (empty_801407C0)
// Empty hook; does nothing.
void sh_empty_801407C0(void) {}

// func_801425B0 (always_zero_801425B0)
// Stub that always returns 0.
s32 sh_always_zero_801425B0(void) { return 0; }

// func_80145050 (empty_80145050)
// Empty hook; does nothing.
void sh_empty_80145050(void) {}

// func_80145058 (empty_80145058)
// Empty hook; does nothing.
void sh_empty_80145058(void) {}

// func_8001092C (reset_mesh_pool)
// Resets a mesh pool so it holds no points and no commands.
void sh_reset_mesh_pool(P<void> pool) {
    nm::view::MeshPoolView(pool.a).points_used_s() = 0;
    nm::view::MeshPoolView(pool.a).commands_used_s() = 0;
}

// func_80029D40 (script_glide_off)
// Sound-script opcode: turns pitch glide off. Returns the script pointer unchanged.
s32 sh_script_glide_off(P<void> channel, s32 script) {
    nm::view::SoundChannelView(channel).glide_frames() = 0;
    return script;
}

// func_8002A0B4 (script_next_note_has_length)
// Sound-script opcode: flags that the next note carries its own length byte.
s32 sh_script_next_note_has_length(P<void> channel, s32 script) {
    nm::view::SoundChannelView(channel).next_note_has_length() = 1;
    return script;
}

// func_8002A0C4 (script_set_transpose)
// Sound-script opcode: reads one byte as the channel transpose; returns the script
// pointer advanced past it.
P<void> sh_script_set_transpose(P<void> channel, P<u8> script) {
    nm::view::SoundChannelView(channel.a).transpose() = *script;
    return P<void>(script.a + 1u);
}

// func_8002A0D4 (script_ignore_transpose)
// Sound-script opcode: makes the channel ignore transpose.
s32 sh_script_ignore_transpose(P<void> channel, s32 script) {
    nm::view::SoundChannelView(channel).ignore_transpose() = 1;
    return script;
}

// func_8002A158 (script_tie_on)
// Sound-script opcode: turns note tie on.
s32 sh_script_tie_on(P<void> channel, s32 script) {
    nm::view::SoundChannelView(channel).tie() = 1;
    return script;
}

// func_8002A168 (script_tie_off)
// Sound-script opcode: turns note tie off.
s32 sh_script_tie_off(P<void> channel, s32 script) {
    nm::view::SoundChannelView(channel).tie() = 0;
    return script;
}

// func_8002A208 (script_gate_off)
// Sound-script opcode: clears the gate-on frame count (gating off).
s32 sh_script_gate_off(P<void> channel, s32 script) {
    nm::view::SoundChannelView(channel).gate_on_frames() = 0;
    return script;
}

// func_8002A214 (script_velocity_per_note_on)
// Sound-script opcode: velocity is supplied with every note from now on.
s32 sh_script_velocity_per_note_on(P<void> channel, s32 script) {
    nm::view::SoundChannelView(channel).velocity_per_note() = 1;
    return script;
}

// func_8002A224 (script_velocity_per_note_off)
// Sound-script opcode: stop reading a velocity with every note.
s32 sh_script_velocity_per_note_off(P<void> channel, s32 script) {
    nm::view::SoundChannelView(channel).velocity_per_note() = 0;
    return script;
}

// func_8002A2B0 (script_drum_map_off)
// Sound-script opcode: clears the channel's drum-map pointer (word at +0x84).
s32 sh_script_drum_map_off(P<void> channel, s32 script) {
    nm::view::SoundChannelView(channel.a).drum_map() = 0;
    return script;
}

// func_8002A434 (script_set_level)
// Sound-script opcode: reads one byte as the channel level; returns the advanced
// script pointer.
P<void> sh_script_set_level(P<void> channel, P<u8> script) {
    nm::view::SoundChannelView(channel.a).level() = *script;
    return P<void>(script.a + 1u);
}

// func_8002A550 (script_set_auto_pan_speed)
// Sound-script opcode: reads one byte as the auto-pan speed; returns the advanced
// script pointer.
P<void> sh_script_set_auto_pan_speed(P<void> channel, P<u8> script) {
    nm::view::SoundChannelView(channel.a).auto_pan_speed() = *script;
    return P<void>(script.a + 1u);
}

// func_8002A614 (script_note_length_off)
// Sound-script opcode: turns the fixed note length off.
s32 sh_script_note_length_off(P<void> channel, s32 script) {
    nm::view::SoundChannelView(channel).fixed_note_length() = 0;
    return script;
}

// func_800DA2F0 (request_area_change)
// Flags an area change as pending and records which area to switch to.
void sh_request_area_change(s32 area) {
    nm::area_change_pending() = 1;
    wr_s32(nm::addr::area_change_target, area);
}

// func_8000E768 (set_bone_byte_1a)
// Stores `mode` (0..3) with the top bit set into the draw object's byte 0x1A; other
// values are ignored.
void sh_set_bone_byte_1a(P<void> object, s32 mode) {
    if ((u32)(mode & 0xFF) < 4u) {
        nm::view::DrawObjectView(object.a).byte_1a() = (s8)(mode | 0x80);
    }
}

// func_80017160 (set_hand_pose)
// Sets the hand pose for a model slot. Poses of 0x14 and above are rejected.
void sh_set_hand_pose(s32 slot, s32 pose) {
    if ((s32)(s16)pose < 0x14) {
        *P<s8>(nm::addr::model_slot_hand_pose + (u32)(s32)(s16)slot) = (s8)pose;
    }
}

// func_80027B3C (set_default_sample_bank)
// Makes `bank` the default sample bank, but only if it is non-null and its word at
// +0x10 is negative (the marker of a valid, loaded bank).
void sh_set_default_sample_bank(P<void> bank) {
    if (bank.a != 0u && rd_s32(bank.a + 0x10u) < 0) {
        wr_u32(nm::addr::default_sample_bank, bank.a);
    }
}

// func_8002A074 (script_vibrato_off)
// Sound-script opcode: turns vibrato off (zero period and zero word at +0x68).
s32 sh_script_vibrato_off(P<void> channel, s32 script) {
    nm::view::SoundChannelView(channel).vibrato_period() = 0;
    nm::view::SoundChannelView(channel).vibrato_value() = 0.0f;
    return script;
}

// func_800EE548 (empty_800EE548)
// Retired unreachable split fragment (sole caller save_story_value_code is native).
void sh_empty_800EE548(void) {
}

// func_80137F84 (count_legal_man_time)
// Adds one frame to the wrestler's legal-man time. Only counts when match flag 0x2000
// is set, rule bit 0x40 is clear, and the wrestler has control flag 0x10.
void sh_count_legal_man_time(P<void> wrestler) {
    if ((nm::match_flags() & 0x2000) && !(nm::match_rules() & 0x40) && (nm::view::WrestlerView(wrestler).control_flags() & 0x10u)) {
        nm::view::WrestlerView(wrestler).legal_time() = (u16)(static_cast<u16>(nm::view::WrestlerView(wrestler).legal_time()) + 1u);
    }
}

// func_80138E80 (set_clock)
// Sets a clock record to the given minutes and seconds and zeroes its third word.
void sh_set_clock(P<void> clock, s32 minutes, s32 seconds) {
    wr_s32(clock.a + 0u, minutes);
    wr_s32(clock.a + 4u, seconds);
    wr_s32(clock.a + 8u, 0);
}

// func_80027B14 (set_current_wave_data)
// Selects `bank` as the current wave data if it is a valid loaded bank (same test as
// the default sample bank), then returns whichever wave data is now current.
P<void> sh_set_current_wave_data(P<void> bank) {
    if (bank.a != 0u && rd_s32(bank.a + 0x10u) < 0) {
        wr_u32(nm::addr::wave_data_now, bank.a);
    }
    return P<void>(rd_u32(nm::addr::wave_data_now));
}

// func_800331A4 (al_fx_param)
// Audio effect parameter setter: parameter 1 is stored into the effect's first word,
// anything else is ignored. Always returns 0.
s32 sh_al_fx_param(P<s32> fx, s32 param_id, s32 param) {
    if (param_id == 1) {
        *fx = param;
    }
    return 0;
}

// func_800E0DD4 (stub_800E0DD4)
// Stub: reads its argument and returns 0.
s32 sh_stub_800E0DD4(P<s32> arg0) {
    (void)*arg0;
    return 0;
}

// func_800E0DEC (stub_800E0DEC)
// Stub: reads its argument and returns 0.
s32 sh_stub_800E0DEC(P<s32> arg0) {
    (void)*arg0;
    return 0;
}

// func_800E514C (pak_note_text)
// Returns the address of the name text for controller-pak note `index` (0x50-byte
// records, text at +0x20), or a shared empty string for an unused slot.
s32 sh_pak_note_text(s32 index) {
    if (index < rd_s32(nm::addr::pak_notes_used)) {
        return rd_s32(nm::addr::pak_notes) + index * 0x50 + 0x20;
    }
    return (s32)nm::addr::pak_note_empty_text;
}

// func_800E518C (pak_note_size)
// Returns the first word (size) of controller-pak note `index`, or 0 for an unused slot.
s32 sh_pak_note_size(s32 index) {
    if (index < rd_s32(nm::addr::pak_notes_used)) {
        return rd_s32(rd_u32(nm::addr::pak_notes) + (u32)(index * 0x50));
    }
    return 0;
}

// func_8010ADC4 (pick_superstar)
// Returns the wrestler ID stored in select-screen pick `i` (0..49), or 0 if out of range.
s32 sh_pick_superstar(u32 i) {
    return (i < 0x32u) ? (s32)*P<s16>(nm::addr::select_picks + i * 0xCu) : 0;
}

// func_80000590 (add_scheduler_client)
// Registers a client with the main scheduler.
void sh_add_scheduler_client(s32 client, s32 queue) {
    native::eng_scheduler_add_client((s32)nm::addr::main_scheduler, client, queue);
}

// func_800030D8 (call_wait_for_graphics_thread)
// Forwards to the wait-for-graphics-thread routine.
void sh_call_wait_for_graphics_thread(void) {
    native::misc_wait_for_graphics_thread();
}

// func_80003714 (set_stereo)
// Sets stereo/mono output. The audio routine wants a "mono" flag, so the low 16 bits
// of `stereo` are inverted (0 -> mono on).
void sh_set_stereo(s32 stereo) {
    native::aud_set_mono_sound(static_cast<s32>(((stereo << 16) == 0) ? 1 : 0));
}

// func_8000D230 (mirror_part_picture)
// Mirrors the picture attached to a model part (pointer at part+0x20).
void sh_mirror_part_picture(P<void> part) {
    native::caa_mirror_picture(P<void>(rd_s32(part.a + 0x20u)));
}

// func_80013FD4 (set_model_part_picture)
// Sets a model part's texture and palette, sign-extending both IDs from 16 bits.
void sh_set_model_part_picture(s32 part, s32 texture, s32 palette) {
    native::misc_set_part_picture(part, (s32)(s16)texture, (s32)(s16)palette);
}

// func_80026830 (start_main_thread)
// Creates the main game thread (id 6, priority 8) with `argument` and starts it.
void sh_start_main_thread(s32 argument) {
    native::os_create_thread(
        (s32)nm::addr::main_game_thread, 6, (s32)nm::addr::fn_main_game_thread, argument, (s32)nm::addr::main_game_thread_stack_top, 8);
    native::os_start_thread((s32)nm::addr::main_game_thread);
}

// func_8002E674 (n_free_param)
// Returns an audio update record to the synth's free-parameter list (pushed on the
// list head at synth+0x2C).
void sh_n_free_param(P<s32> update) {
    u32 synth = rd_u32(nm::addr::n_synth);
    wr_u32(update.a, rd_u32(synth + 0x2Cu));
    wr_u32(synth + 0x2Cu, update.a);
}

// func_8002F440 (pi_release_access)
// Releases the peripheral-interface lock by posting to its access queue.
void sh_pi_release_access(void) {
    native::os_send_mesg((s32)nm::addr::pi_access_queue, 0, 0);
}

// func_800340C8 (free_param)
// Returns a parameter record to the audio-library globals' free list (head at +0x2C).
void sh_free_param(P<s32> param) {
    u32 al = rd_u32(nm::addr::al_globals);
    wr_u32(param.a, rd_u32(al + 0x2Cu));
    wr_u32(al + 0x2Cu, param.a);
}

// func_80037400 (si_release_access)
// Releases the serial-interface lock by posting to its access queue.
void sh_si_release_access(void) {
    native::os_send_mesg((s32)nm::addr::si_access_queue, 0, 0);
}

// func_8003C3A0 (after_pre_nmi)
// Runs after the pre-reset notification: points the signal processor's start address
// at 0 and passes the result through in v0.
void sh_after_pre_nmi(void) {
    native::sh_set_signal_processor_start(0);
}

// func_8003E310 (set_signal_processor_start)
// Writes the signal-processor program counter. Only allowed while the processor is
// halted (status bit 0); returns 0 on success, -1 if it is still running.
s32 sh_set_signal_processor_start(s32 address) {
    if (rd_s32(kAddrSpStatusReg) & 1) {
        wr_s32(kAddrSpPcReg, address);
        return 0;
    }
    return -1;
}

// func_800DA078 (front_end_load_settings)
// Front-end entry point for loading settings: restores the flag bits from the save.
void sh_front_end_load_settings(void) {
    native::sh_load_flag_bits_from_save();
}

// func_800DA094 (front_end_store_settings)
// Front-end entry point for storing settings: writes the flag bits into the save.
void sh_front_end_store_settings(void) {
    native::misc_store_flag_bits_in_save();
}

// func_800E1520 (show_prize_grab_message)
// Shows the "prize grab" message on the HUD.
void sh_show_prize_grab_message(void) {
    native::ui_show_hud_message((s32)nm::addr::hud_prize_grab_message);
}

// func_800E2C7C (load_flag_bits_from_save)
// Copies the 25 flag-bit bytes out of the save image (offset 0x6B67) into live memory.
void sh_load_flag_bits_from_save(void) {
    native::mem_copy_memory(rd_s32(nm::addr::save_image) + 0x6B67, (s32)nm::addr::flag_bits, 0x19);
}

// func_800E4420 (load_remembered_choices)
// Copies the 0x60 bytes of remembered menu choices out of the save image (offset 0x6BD0).
void sh_load_remembered_choices(void) {
    native::mem_copy_memory(rd_s32(nm::addr::save_image) + 0x6BD0, (s32)nm::addr::saved_remembered_choices, 0x60);
}

// func_800E5D50 (free_scene_actors)
// Frees the heap block that holds the scene actors.
void sh_free_scene_actors(void) {
    native::mem_heap_free(P<void>(rd_s32(nm::addr::scene_actors)));
    nm::state::on_scene_actors_free();
}

// func_800EA1F4 (draw_league_tie_message)
// Draws the league standings with the tie message: the first line depends on whether
// a save request is pending, the second on the save state bits.
void sh_draw_league_tie_message(void) {
    s32 msg1 = (rd_s32(nm::addr::save_request) != -1) ? 0xF65F : 0xF65E;
    s32 msg2 = (s32)*P<u16>(nm::addr::league_tie_second_lines + (u32)(rd_s32(nm::addr::save_state) & 6));
    native::gam_draw_league_standings(rd_s32(nm::addr::front_end_timer) + 0x80, msg1, msg2);
}

// func_80106760 (scene_overlay_start)
// Starts the scene overlay.
void sh_scene_overlay_start(void) {
    native::pmc_start_scene_overlay();
}

// func_8010677C (scene_overlay_stop)
// Stops the scene overlay.
void sh_scene_overlay_stop(void) {
    native::sh_stop_scene_overlay();
}

// func_801067FC (ovl_d_call_main)
// Overlay entry point: runs one frame of the editor and returns its result.
s32 sh_ovl_d_call_main(void) {
    return native::gce_run_editor_frame();
}

// func_801068DC (stop_scene_overlay)
// Scene overlay shutdown: frees the ringside objects.
void sh_stop_scene_overlay(void) {
    native::phys_free_ringside_objects();
}

// func_8010ABD8 (set_pick)
// Writes a select-screen pick (wrestler ID and costume) into 12-byte slot `i`.
void sh_set_pick(s32 i, s32 superstar, s32 costume) {
    u32 off = (u32)(i * 0xC);
    *P<s16>(nm::addr::select_picks + off) = (s16)superstar;
    *P<s8>(nm::addr::select_pick_costume + off) = (s8)costume;
}

// func_8010AC34 (store_pick)
// Same body as sh_set_pick: stores a wrestler ID and costume in pick slot `i`.
void sh_store_pick(s32 i, s32 superstar, s32 costume) {
    u32 off = (u32)(i * 0xC);
    *P<s16>(nm::addr::select_picks + off) = (s16)superstar;
    *P<s8>(nm::addr::select_pick_costume + off) = (s8)costume;
}

// func_8012C070 (keep_apart_from_others_masked)
// Pushes the wrestler apart from others within `radius`, restricted to the sides
// given in the low 16 bits of `sides`. Returns the worker's result.
s32 sh_keep_apart_from_others_masked(s32 wrestler, s32 sides, s32 radius) {
    return native::gce_touch_and_push_worker(wrestler, 0, nm_arg<f32>(radius), sides & 0xFFFF, -1, 1);
}

// func_8012C0A0 (keep_apart_from_others)
// Pushes the wrestler apart from all others within `radius` (no side mask).
s32 sh_keep_apart_from_others(s32 wrestler, s32 radius) {
    return native::gce_touch_and_push_worker(wrestler, 0, nm_arg<f32>(radius), 0, -1, 2);
}

// func_8012E198 (opposite_direction_index)
// Returns the 8-way direction index of the angle directly opposite `angle`
// (angle + half a turn; 0x1000 units = full circle).
s32 sh_opposite_direction_index(s32 angle) {
    return nm_arg<s32>(native::math_angle_octant(angle + 0x800));
}

// func_8012E1E4 (direction_to)
// Returns the 8-way direction index of the angle from `a` towards `b`.
s32 sh_direction_to(s32 a, s32 b) {
    s32 ang = native::math_angle_to(a, b);
    return nm_arg<s32>(native::math_angle_octant(ang));
}

// func_80132AC0 (clear_previous_controls)
// Clears the previous-frame held and pressed buttons for a control slot.
void sh_clear_previous_controls(s32 slot) {
    const nm::view::ControlHistoryView ch(nm::addr::control_histories + static_cast<u32>(slot * 0x38));
    ch.held_prev() = 0u;
    ch.pressed_prev() = 0u;
}

// func_8013E500 (release_field_text)
// Releases the texture used by an edit field's text (0x34 size argument) and passes
// the result through in v0.
void sh_release_field_text(s32 text) {
    native::ui_release_text_texture(text, 0x34);
}

// func_800005E0 (send_graphics_task)
// Sends a graphics task to the scheduler's graphics queue (blocking send).
void sh_send_graphics_task(s32 task) {
    s32 q = native::util_scheduler_graphics_queue();
    native::os_send_mesg(q, task, 1);
}

// func_80005C28 (release_shared_lock)
// Restarts the controller query on the serial event queue and clears the
// shared-lock-taken flag.
void sh_release_shared_lock(void) {
    native::input_cont_start_query((s32)nm::addr::si_event_queue);
    nm::shared_lock_taken() = 0;
}

} // namespace native
