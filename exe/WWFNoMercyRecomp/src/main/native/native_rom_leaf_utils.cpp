// native_rom_leaf_utils.cpp -- Clean native C++ zero-callee leaf utilities,
// accessors, stubs, synth timing conversions, and bit helpers (Batch 71: 80 functions).

#include <cstdint>
#include "lift_call.h"
#include "lifted_overrides.h"
#include "nm_globals.h"
#include "nm_views.h"

namespace {

constexpr u32 kAddrSpStatusReg = 0xA4040010u;

// Reads a signed 32-bit word from guest memory.
inline s32 rd_s32(u32 a) { return *P<s32>(a); }
// Reads an unsigned 32-bit word from guest memory.
inline u32 rd_u32(u32 a) { return *P<u32>(a); }
// Writes a 32-bit word to guest memory.
inline void wr_s32(u32 a, s32 v) { *P<s32>(a) = v; }

// Float-to-int conversion that yields 0x7FFFFFFF when the value is outside the s32 range.
inline s32 trunc_f32_to_s32(f32 x) {
    return (x >= -2147483648.0f && x < 2147483648.0f) ? (s32)x : 0x7FFFFFFF;
}

} // namespace

namespace native {

// func_80000614 (scheduler_value_57404)
// Returns the current vertical-interrupt count.
s32 util_scheduler_vi_count(void) { return rd_s32(nm::addr::vi_count); }

// func_80000620 (game_scheduler)
// Returns the address of the main scheduler object.
s32 util_game_scheduler(void) { return (s32)nm::addr::main_scheduler; }

// func_8000071C (set_rom_read_piece_size)
// Selects the ROM read piece size: entry 0 or 1 of the size table, chosen by bit 0 of `large`.
void util_set_rom_read_piece_size(s32 large) {
    wr_s32(nm::addr::rom_read_piece_size, rd_s32(nm::addr::rom_read_piece_sizes + (u32)((large & 1) * 4)));
}

// func_80000F8C (scheduler_graphics_queue)
// Returns the address of the scheduler's graphics task queue.
s32 util_scheduler_graphics_queue(void) { return (s32)nm::addr::scheduler_gfx_task_queue; }

// func_80003044 (clear_graphics_task)
// Clears the frame record handed to the graphics task.
void util_clear_graphics_task(void) { wr_s32(nm::addr::graphics_task_frame, 0); }

// func_8000399C (volume_setting)
// Returns the high byte of the 16-bit volume level, sign-extended.
s32 util_volume_setting(void) { return (s32)((u32)static_cast<u16>(nm::volume_level()) << 16) >> 24; }

// func_80003A90 (second_volume_setting)
// Returns the high byte of the second 16-bit volume level, sign-extended.
s32 util_second_volume_setting(void) { return (s32)((u32)static_cast<u16>(nm::second_volume_level()) << 16) >> 24; }

// func_800054C0 (transfer_pak_result)
// Returns the last Transfer Pak operation result.
s32 util_transfer_pak_result(void) { return rd_s32(nm::addr::transfer_pak_result); }

// func_800054CC (transfer_pak_status)
// Returns the Transfer Pak status value.
u32 util_transfer_pak_status(void) { return (u32)nm::transfer_pak_status(); }

// func_80007F80 (hex_digit_address)
// Returns the address of the character for the low hex digit of `value`.
s32 util_hex_digit_address(s32 value) { return (s32)(nm::addr::hex_digits + (u32)(value & 0xF)); }

// func_80009644 (no_unit_suffix)
// Returns the address of the "no unit suffix" string used by number formatting.
s32 util_no_unit_suffix(void) { return (s32)nm::addr::number_no_unit_suffix; }

// func_8000964C (empty_8000964C)
// Empty stub; does nothing.
void util_empty_8000964C(void) {}

// func_8000A7D0 (always_zero_8000A7D0)
// Stub that always returns 0.
s32 util_always_zero_8000A7D0(void) { return 0; }

// func_8000D3F0 (set_word_10)
// Stores `value` in the word at offset 0x10 of the object.
void util_set_word_10(P<void> object, s32 value) { wr_s32(object.a + 0x10u, value); }

// func_800173B8 (always_zero_800173B8)
// Stub that always returns 0.
s32 util_always_zero_800173B8(void) { return 0; }

// func_80017C5C (always_zero_80017C5C)
// Stub that always returns 0.
s32 util_always_zero_80017C5C(void) { return 0; }

// func_80018210 (always_zero_80018210)
// Stub that always returns 0.
s32 util_always_zero_80018210(void) { return 0; }

// func_80018218 (empty_80018218)
// Empty stub; does nothing.
void util_empty_80018218(void) {}

// func_80018220 (always_minus_one_80018220)
// Stub that always returns -1.
s32 util_always_minus_one_80018220(void) { return -1; }

// func_80018228 (empty_80018228)
// Empty stub; does nothing.
void util_empty_80018228(void) {}

// func_80018238 (always_minus_one_80018238)
// Stub that always returns -1.
s32 util_always_minus_one_80018238(void) { return -1; }

// func_80018240 (always_zero_80018240)
// Stub that always returns 0.
s32 util_always_zero_80018240(void) { return 0; }

// func_80018248 (empty_80018248)
// Empty stub; does nothing.
void util_empty_80018248(void) {}

// func_80018250 (always_minus_one_80018250)
// Stub that always returns -1.
s32 util_always_minus_one_80018250(void) { return -1; }

// func_8001B080 (start_arena_shake)
// Starts an arena shake lasting the given number of frames.
void util_start_arena_shake(s32 frames) { nm::arena_shake_frames() = (s16)frames; }

// func_8001EB04 (arena_shown)
// Returns 1 if the arena stage is shown (bit 7 of the hidden flag is clear), otherwise 0.
s32 util_arena_shown(void) { return (s32)((nm::ref<u8>(nm::addr::arena_stage_hidden) >> 7) ^ 1u); }

// func_80027B60 (default_sample_bank)
// Returns the default sample bank pointer.
s32 util_default_sample_bank(void) { return rd_s32(nm::addr::default_sample_bank); }

// func_80027D50 (set_bank_wave_data)
// Sets the bank's wave data pointer (word at +0x10).
void util_set_bank_wave_data(P<void> bank, s32 wave_data) { wr_s32(bank.a + 0x10u, wave_data); }

// func_80027D58 (bank_wave_data)
// Returns the bank's wave data pointer (word at +0x10).
s32 util_bank_wave_data(P<void> bank) { return rd_s32(bank.a + 0x10u); }

// func_8002A260 (script_skip_2)
// Sound script no-op that skips a two-byte operand; returns the advanced script pointer.
s32 util_script_skip_2(s32 script) { return script + 2; }

// func_8002A2BC (script_skip_1)
// Sound script no-op that skips a one-byte operand; returns the advanced script pointer.
s32 util_script_skip_1(s32 script) { return script + 1; }

// func_8002DEE0 (n_al_syn_delete)
// Marks the n_audio synthesizer as deleted by zeroing its first word.
void util_n_al_syn_delete(void) { wr_s32(rd_u32(nm::addr::n_synth), 0); }

// func_8002E724 (n_time_to_samples_no_round)
// Converts microseconds to a sample count at the n_audio synth's output rate (word at +0x40), rounding to nearest.
s32 util_n_time_to_samples_no_round(s32 micros) {
    s32 rate = rd_s32(rd_u32(nm::addr::n_synth) + 0x40u);
    f32 v = (f32)(((f64)((f32)micros * (f32)rate) / nm::f64_1000000()) + nm::f64_0p5_4());
    return trunc_f32_to_s32(v);
}

// func_8002E774 (n_time_to_samples)
// Same conversion as above, with the result cleared to a multiple of 16 samples.
s32 util_n_time_to_samples(s32 micros) {
    s32 rate = rd_s32(rd_u32(nm::addr::n_synth) + 0x40u);
    f32 v = (f32)(((f64)((f32)micros * (f32)rate) / nm::f64_1000000_2()) + nm::f64_0p5_5());
    return trunc_f32_to_s32(v) & ~0xF;
}

// func_80034174 (time_to_samples_no_round)
// Converts microseconds to a sample count at the given synth's output rate (word at +0x44), rounding to nearest.
s32 util_time_to_samples_no_round(P<void> synth, s32 microseconds) {
    s32 rate = rd_s32(synth.a + 0x44u);
    f32 v = (f32)(((f64)((f32)microseconds * (f32)rate) / nm::f64_1000000_3()) + nm::f64_0p5_10());
    return trunc_f32_to_s32(v);
}

// func_800341BC (time_to_samples)
// Same conversion as above, with the result cleared to a multiple of 16 samples.
s32 util_time_to_samples(P<void> synth, s32 microseconds) {
    s32 rate = rd_s32(synth.a + 0x44u);
    f32 v = (f32)(((f64)((f32)microseconds * (f32)rate) / nm::f64_1000000_4()) + nm::f64_0p5_11());
    return trunc_f32_to_s32(v) & ~0xF;
}

// func_80034260 (al_syn_delete)
// Marks the given synthesizer as deleted by zeroing its first word.
void util_al_syn_delete(P<s32> synth) { *synth = 0; }

// func_8003C750 (empty_8003C750)
// Empty stub; does nothing.
void util_empty_8003C750(void) {}

// func_8003CF3C (empty_8003CF3C)
// Empty stub; does nothing.
void util_empty_8003CF3C(void) {}

// func_8003E2D0 (signal_processor_busy)
// Returns 1 if any of the SP status bits 0x1C are set, otherwise 0.
s32 util_signal_processor_busy(void) { return (rd_s32(kAddrSpStatusReg) & 0x1C) != 0 ? 1 : 0; }

// func_8003E2F0 (signal_processor_status)
// Returns the raw SP status register.
s32 util_signal_processor_status(void) { return rd_s32(kAddrSpStatusReg); }

// func_8003E300 (set_signal_processor_status)
// Writes the SP status register.
void util_set_signal_processor_status(s32 status) { wr_s32(kAddrSpStatusReg, status); }

// func_8003E710 (vi_get_next_context)
// Returns the current VI context pointer.
s32 util_vi_get_next_context(void) { return rd_s32(nm::addr::vi_current_context); }

// func_8003FDC4 (multiply_64_top_half)
// Returns the upper 32-bit word of a 64-bit multiply: arg0 is taken with arg2 for the carry out of the
// low product, and the cross terms arg1*arg2 and arg0*arg3 are added.
s32 util_multiply_64_top_half(s32 arg0, s32 arg1, s32 arg2, s32 arg3) {
    u32 hi = (u32)(((u64)(u32)arg0 * (u64)(u32)arg2) >> 32);
    return (s32)(hi + (u32)(arg1 * arg2) + (u32)(arg0 * arg3));
}

// func_800DBB80 (empty_800DBB80)
// Empty stub; does nothing.
void util_empty_800DBB80(void) {}

// func_800DD668 (always_zero_800DD668)
// Stub that always returns 0.
s32 util_always_zero_800DD668(void) { return 0; }

// func_800DEC5C (empty_800DEC5C)
// Empty stub; does nothing.
void util_empty_800DEC5C(void) {}

// func_800E144C (empty_800E144C)
// Empty stub; does nothing.
void util_empty_800E144C(void) {}

// func_800E14E8 (empty_800E14E8)
// Empty stub; does nothing.
void util_empty_800E14E8(void) {}

// func_800E1510 (empty_800E1510)
// Empty stub; does nothing.
void util_empty_800E1510(void) {}

// func_800E4504 (empty_800E4504)
// Empty stub; does nothing.
void util_empty_800E4504(void) {}

// func_800E450C (empty_800E450C)
// Empty stub; does nothing.
void util_empty_800E450C(void) {}

// func_800E4B38 (empty_800E4B38)
// Empty stub; does nothing.
void util_empty_800E4B38(void) {}

// func_800E4B78 (read_be32)
// Reads a big-endian 32-bit value from four consecutive bytes.
s32 util_read_be32(P<void> bytes) {
    u32 v = ((u32)*P<u8>(bytes.a) << 24) | ((u32)nm::view::Bytes4View(bytes.a).b1() << 16) |
            ((u32)nm::view::Bytes4View(bytes.a).b2() << 8) | (u32)nm::view::Bytes4View(bytes.a).b3();
    return (s32)v;
}

// func_800E4BEC (empty_800E4BEC)
// Empty stub; does nothing.
void util_empty_800E4BEC(void) {}

// func_800E4C60 (empty_800E4C60)
// Empty stub; does nothing.
void util_empty_800E4C60(void) {}

// func_800E51C8 (pak_notes_used)
// Returns the number of Controller Pak notes in use.
s32 util_pak_notes_used(void) { return rd_s32(nm::addr::pak_notes_used); }

// func_800E51D4 (pak_notes_max)
// Returns the size of the Controller Pak note table.
s32 util_pak_notes_max(void) { return rd_s32(nm::addr::pak_note_table_size); }

// func_800E51E0 (pak_free_space)
// Returns the Controller Pak free space last measured.
s32 util_pak_free_space(void) { return rd_s32(nm::addr::pak_free_space_last); }

// func_800E5F3C (scene_actor_value_2f8)
// Returns the start-frame field of the given scene actor record (0x318 bytes per actor).
s32 util_scene_actor_value_2f8(s32 actor) {
    return (s32)nm::view::SceneActorView(rd_u32(nm::addr::scene_actors) + (u32)(actor * 0x318)).start_frame();
}

// func_800E6DDC (actor_looks)
// Returns the address of the given scene actor's looks block (offset 0x2AF in its record).
s32 util_actor_looks(s32 actor) {
    return rd_s32(nm::addr::scene_actors) + actor * 0x318 + 0x2AF;
}

// func_800E6E04 (set_actor_size)
// Sets the wanted size of the given scene actor.
void util_set_actor_size(s32 actor, s32 size) {
    nm::view::SceneActorView(rd_u32(nm::addr::scene_actors) + (u32)(actor * 0x318)).wanted_size() = (s16)size;
}

// func_800E6E2C (actor_is_hidden)
// Returns non-zero (0x80) if the given scene actor's flag word at +0x308 has the hidden bit set.
s32 util_actor_is_hidden(s32 actor) {
    return static_cast<s32>(nm::view::SceneActorView(rd_u32(nm::addr::scene_actors))[actor].draw_flags()) & 0x80;
}

// func_800E7180 (always_zero_800E7180)
// Stub that always returns 0.
s32 util_always_zero_800E7180(void) { return 0; }

// func_800E8754 (always_zero_800E8754)
// Stub that always returns 0.
s32 util_always_zero_800E8754(void) { return 0; }

// func_800EA46C (empty_800EA46C)
// Empty stub; does nothing.
void util_empty_800EA46C(void) {}

// func_800EF24C (get_word_80102B38)
// Returns the story page word.
s32 util_get_word_80102B38(void) { return rd_s32(nm::addr::story_page_word); }

// func_800F2860 (set_scene_panel_set)
// Sets the scene panel set number.
void util_set_scene_panel_set(s32 set) { nm::scene_panel_set() = (s16)set; }

// func_80106818 (set_three_800A10B0)
// Sets the game loop route flags to 3.
void util_set_three_800A10B0(void) { wr_s32(nm::addr::game_loop_route_flags, 3); }

// func_80107194 (empty_80107194)
// Empty stub; does nothing.
void util_empty_80107194(void) {}

// func_80108A54 (empty_80108A54)
// Empty stub; does nothing.
void util_empty_80108A54(void) {}

// func_80109B7C (always_zero_80109B7C)
// Stub that always returns 0.
s32 util_always_zero_80109B7C(void) { return 0; }

// func_8010A894 (empty_8010A894)
// Empty stub; does nothing.
void util_empty_8010A894(void) {}

// func_8010AE24 (entrant_superstar)
// Returns the Superstar id assigned to the given match slot.
s32 util_entrant_superstar(s32 slot) { return rd_s32(nm::addr::match_slot_superstars + (u32)(slot * 4)); }

// func_8011290C (empty_8011290C)
// Empty stub; does nothing.
void util_empty_8011290C(void) {}

// func_80113568 (get_word_80155660)
// Returns the word stored at 0x80155660.
s32 util_get_word_80155660(void) { return rd_s32(nm::addr::word80155660); }

// func_80113574 (always_zero_80113574)
// Stub that always returns 0.
s32 util_always_zero_80113574(void) { return 0; }

// func_8011357C (always_zero_8011357C)
// Stub that always returns 0.
s32 util_always_zero_8011357C(void) { return 0; }

// func_80113D90 (add_sixty)
// Returns value + 60.
s32 util_add_sixty(s32 value) { return value + 0x3C; }

// func_8011733C (empty_8011733C)
// Empty stub; does nothing.
void util_empty_8011733C(void) {}

} // namespace native
