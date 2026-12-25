// native_rom_match.cpp -- Native C++ ROM match logic, physics, AI, camera, audio, and VI functions (Batch 51).

// A batch of larger game routines lifted from the ROM and kept close to the original control
// flow: moveset unpacking, rope physics, sound driver start-up and channel allocation, the
// VI manager thread, match-end messages, the match camera director, CPU attack choices,
// effect placement, simulated match results and ringside objects. Each impl_* body is
// wrapped by a native::rom_* entry point at the end of the file.
#include <cstdint>
#include "lift_call.h"
#include "lifted_overrides.h"
#include "native_rom_direct.h"
#include "nm_constants.h"
#include "nm_globals.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "native_direct_call.h"
#include "native_weapons.h"

namespace native {
void glb_two_man_ring_camera_pair(u32 mode, u16 slot_a, u16 slot_b);
void gce_special_camera_shot_pair(s32 arg0, u16 slot_a, u16 slot_b);
u64 mem_read_bits_msb_first_host(const u8* buffer, s32 count, s32 go);
} // namespace native

// Assignment proxy that stores an integer or pointer result into a guest general register,
// sign-extended the way the N64 ABI expects.
struct LiftAbiOut {
    gpr& r;
    template <class T> const LiftAbiOut& operator=(T value) const {
        auto v = lift_plain(value);
        static_assert(!std::is_floating_point_v<decltype(v)>, "float in int reg");
        u32 word;
        if constexpr (std::is_class_v<decltype(v)>) word = v.a;
        else word = (u32)v;
        r = (gpr)(int64_t)(s32)word;
        return *this;
    }
};
// Assignment proxy that stores a float result as raw bits into a guest FPU register.
struct LiftAbiOutFloat {
    uint32_t& bits;
    const LiftAbiOutFloat& operator=(f32 value) const { bits = __builtin_bit_cast(uint32_t, value); return *this; }
};
// Assignment proxy that stores a double result into a guest FPU register pair.
struct LiftAbiOutDouble {
    fpr& pair;
    const LiftAbiOutDouble& operator=(f64 value) const {
        const uint64_t bits = __builtin_bit_cast(uint64_t, value);
        pair.u32l = (uint32_t)bits;
        pair.u32h = (uint32_t)(bits >> 32);
        return *this;
    }
};
// Scope guard: saves a guest general register and restores it when the scope ends.
struct LiftAbiKeep {
    gpr& r;
    gpr was;
    explicit LiftAbiKeep(gpr& reg) : r(reg), was(reg) {}
    ~LiftAbiKeep() { r = was; }
};
// Scope guard: saves a guest float register's bits and restores them when the scope ends.
struct LiftAbiKeepFloat {
    uint32_t& bits;
    uint32_t was;
    explicit LiftAbiKeepFloat(uint32_t& b) : bits(b), was(b) {}
    ~LiftAbiKeepFloat() { bits = was; }
};

extern "C" {
  void func_80011AE8(uint8_t* rdram, recomp_context* ctx);
  void func_80027E54(uint8_t* rdram, recomp_context* ctx);
  void func_800E28C0(uint8_t* rdram, recomp_context* ctx);
  void func_800E30D8(uint8_t* rdram, recomp_context* ctx);
  void func_80116130(uint8_t* rdram, recomp_context* ctx);
  void osGetCount_recomp(uint8_t* rdram, recomp_context* ctx);
  void osRecvMesg_recomp(uint8_t* rdram, recomp_context* ctx);
  void osSendMesg_recomp(uint8_t* rdram, recomp_context* ctx);
  void rw_cam_view_a1(uint8_t* rdram, recomp_context* ctx);
  void rw_p1_other_v0(uint8_t* rdram, recomp_context* ctx);
}

// The compiler's division checks, where the N64 code made them: a zero divisor, or the most negative number divided by -1,
// stops the game there, as the original's `break` does (tools/lift/lift.py DIVISION_HELPERS).
static inline void lift_div_check(s32 dividend, s32 divisor) {
    if (divisor == 0 || (divisor == -1 && dividend == (s32)0x80000000)) do_break(0);
}
#define LIFT_DIV_CHECK(p, q) lift_div_check((s32)(p), (s32)(q))
#define LIFT_DIVU_CHECK(q) lift_div_check(0, (s32)(q))


namespace native {
s32 rrcam_outside_focus_mask(s32 base_mask);
}  // namespace native

namespace {

// func_800075DC (unpack_moveset_slots)
// Decodes a packed moveset into the 0x124-entry slot table at arg1 (6 bytes per entry).
// `read_bits` pulls MSB-first bits from the packed bit stream and *arg2 selects the slot-list
// layout: each listed slot reads a move choice plus three flag bits, with the bit width taken
// from the layout.
template <typename ReadBitsFn>
void impl_unpack_moveset_slots_with(s32 arg1, P<s16> arg2, ReadBitsFn&& read_bits) {
    P<s16> desc_ptr;
    s32 first_slot_id;
    s32 choice_bits;
    s32 max_bit_width;
    s32 next_clear_idx;
    s32 choice_shift;
    s32 flags_shift;
    s32 bits_read_hi;
    s32 bits_read_lo;
    s32 bit_width;
    s32 packed_hi;
    s32 clear_idx_hi;
    s32 next_choice_idx;
    s32 next_mask_idx;
    s32 clear_idx;
    s32 choice_idx;
    s32 mask_idx;
    s32 choice_idx_hi;
    s32 has_flag_b;
    s32 has_flag_c;
    u32 packed_lo;
    u32 value_mask;
    u32 choice_bits_val;
    u32 slot_flags;
    P<void> slot_entry;

    // Clear every slot entry, then reset the bit reader.
    clear_idx = 0;
    do {
        clear_idx_hi = clear_idx << 0x10;
        next_clear_idx = clear_idx + 1;
        clear_idx = next_clear_idx;
        slot_entry = ((clear_idx_hi >> 0x10) * 6) + arg1;
        (*P<s16>(slot_entry)) = 0;
        (nm::view::MoveSlotEntryView(slot_entry).flag_2()) = 0;
        (nm::view::MoveSlotEntryView(slot_entry).flag_3()) = 0;
        (nm::view::MoveSlotEntryView(slot_entry).flag_4()) = 0;
    } while ((s32) (s16) next_clear_idx < 0x124);
    read_bits(0, 0);
    desc_ptr = (*P<P<s16>>(P<void>(nm::addr::moveset_slot_lists + static_cast<u32>((*arg2 * 4)))));
    first_slot_id = *desc_ptr;
    max_bit_width = 0;
    // One record per layout row: find the widest choice field among its four columns...
    if (first_slot_id != -1) {
        do {
            choice_idx = 0;
            choice_idx_hi = 0 << 0x10;
            do {
                choice_bits = (*P<s16>((nm::addr::moveset_choice_bit_widths + ((*P<s16>(P<void>(((choice_idx_hi >> 0xF) + desc_ptr)) + (2))) * 2))));
                if ((s32) (s16) max_bit_width < choice_bits) {
                    max_bit_width = choice_bits;
                }
                next_choice_idx = choice_idx + 1;
                choice_idx = next_choice_idx;
                choice_idx_hi = choice_idx << 0x10;
            } while ((s32) (s16) next_choice_idx < 4);
            bit_width = (s32) (s16) max_bit_width;
            // ...read that many bits plus the flags, and split out the choice index and flag bits.
            const u64 bits_read = read_bits(bit_width + 5, 1);
            bits_read_hi = static_cast<s32>(bits_read >> 32);
            bits_read_lo = static_cast<s32>(static_cast<u32>(bits_read));
            value_mask = 0;
            mask_idx = 0;
            packed_hi = bits_read_hi;
            packed_lo = bits_read_lo;
            if (bit_width > 0) {
                do {
                    next_mask_idx = mask_idx + 1;
                    mask_idx = next_mask_idx;
                    value_mask = (value_mask * 2) | 1;
                } while ((s32) (s16) next_mask_idx < bit_width);
            }
            choice_shift = (s32) (s16) max_bit_width;
            if (choice_shift & 0x20) {
                choice_bits_val = (u32) packed_hi >> (choice_shift & 31);
            } else {
                choice_bits_val = packed_lo >> (choice_shift & 31);
                if ((choice_shift << 0x1A) != 0) {
                    choice_bits_val |= packed_hi << (-choice_shift & 31);
                }
            }
            flags_shift = choice_shift + 2;
            // Store the chosen move id, then the three per-slot flags.
            (*P<u16>(((*desc_ptr * 6) + arg1))) = (*P<u16>((((s32) ((packed_lo & value_mask) << 0x10) >> 0xF) + (*P<s32>(P<void>(nm::addr::moveset_choice_tables + static_cast<u32>(((*P<s16>(P<void>((((choice_bits_val & 3) * 2) + desc_ptr)) + (2))) * 4))))))));
            if (flags_shift & 0x20) {
                slot_flags = (u32) packed_hi >> (flags_shift & 31);
            } else {
                slot_flags = packed_lo >> (flags_shift & 31);
                if ((flags_shift << 0x1A) != 0) {
                    slot_flags |= packed_hi << (-flags_shift & 31);
                }
            }
            has_flag_b = slot_flags & 2;
            if (slot_flags & 1) {
                (*P<s8>(P<void>(((*desc_ptr * 6) + arg1)) + (2))) = 1;
                has_flag_b = slot_flags & 2;
            }
            has_flag_c = slot_flags & 4;
            if (has_flag_b != 0) {
                (*P<s8>(P<void>(((*desc_ptr * 6) + arg1)) + (3))) = 1;
                has_flag_c = slot_flags & 4;
            }
            if (has_flag_c != 0) {
                (*P<s8>(P<void>(((*desc_ptr * 6) + arg1)) + (4))) = 1;
            }
            desc_ptr += 0xA;
            max_bit_width = 0;
        } while (*desc_ptr != -1);
    }
}

void impl_unpack_moveset_slots(s32 arg0, s32 arg1, P<s16> arg2) {
    impl_unpack_moveset_slots_with(arg1, arg2, [&](s32 count, s32 go) -> u64 {
        return native::maf_read_bits_msb_first(go ? arg0 : 0, count, go);
    });
}

// func_80022178 (pull_ropes_to_holders)
// For every rope a wrestler is holding (4 sides x 3 ropes), pulls that rope toward the
// holder's hand: a single limb's bone position, or the midpoint of both hands when the
// limb code names two. Coordinates are rotated into the rope side's own frame.
void impl_pull_ropes_to_holders(void) {
    f32 swap_x_side1;
    f32 swap_x_side3;
    f32 pull_z;
    f32 pull_x;
    f32 pull_y;
    f64 half_scale;
    s32 holder_limb;
    s32 holder_slot;
    s32 model_base_off;
    s32 bone_a_off;
    s32 bone_b_off;
    s32 single_bone_off;
    s32 side_idx_hi;
    s32 side_idx;
    s32 holder_off;
    s32 rope_idx;
    s32 side_byte_off;

    half_scale = *(P<f64> )nm::addr::f64_match_half_scale;
    side_idx = 0;
    side_byte_off = 0;
    do {
        rope_idx = 0;
        holder_off = side_byte_off;
        do {
            holder_slot = (*P<s16>(P<void>(nm::addr::rope_holder_slot) + (holder_off)));
            holder_limb = (*P<s16>(P<void>(nm::addr::rope_holder_limb) + (holder_off)));
            // A holder is present: find the world position of the gripping limb(s).
            if (((u32) ~holder_slot >> 0x1F) & (holder_limb != 0)) {
                if ((holder_limb & 3) == 3) {
                    model_base_off = holder_slot * 0xB24;
                    bone_a_off = ((*P<s8>(P<void>(nm::addr::limb_bone_indices + static_cast<u32>((s32) (s16) (holder_limb & ~1))))) * 0x7C) + model_base_off;
                    bone_b_off = ((*P<s8>(P<void>(nm::addr::limb_bone_indices + static_cast<u32>((s32) (s16) (holder_limb & ~2))))) * 0x7C) + model_base_off;
                    pull_x = (f32) ((f64) ((*P<f32>(P<void>(nm::addr::model_bone_world_x) + (bone_a_off))) + (*P<f32>(P<void>(nm::addr::model_bone_world_x) + (bone_b_off)))) * half_scale);
                    pull_z = (f32) ((f64) ((*P<f32>(P<void>(nm::addr::model_bone_world_z) + (bone_a_off))) + (*P<f32>(P<void>(nm::addr::model_bone_world_z) + (bone_b_off)))) * half_scale);
                    pull_y = (f32) ((f64) (((*P<f32>(P<void>(nm::addr::model_bone_world_y) + (bone_a_off))) - 2.0f) + ((*P<f32>(P<void>(nm::addr::model_bone_world_y) + (bone_b_off))) - 2.0f)) * half_scale);
                } else {
                    single_bone_off = ((holder_slot * 0x2C9) + ((*P<s8>(P<void>(nm::addr::limb_bone_indices + static_cast<u32>(holder_limb)))) * 0x1F)) * 4;
                    pull_x = (*P<f32>(P<void>(nm::addr::model_bone_world_x) + (single_bone_off)));
                    pull_z = (*P<f32>(P<void>(nm::addr::model_bone_world_z) + (single_bone_off)));
                    pull_y = (*P<f32>(P<void>(nm::addr::model_bone_world_y) + (single_bone_off))) - 2.0f;
                }
                // Rotate the pull point into this side's rope coordinates.
                if (side_idx != 2) {
                    if (side_idx < 3) {
                        swap_x_side1 = pull_x;
                        if (side_idx == 1) {
                            pull_x = pull_z;
                            pull_z = swap_x_side1;
                        }
                    } else {
                        swap_x_side3 = pull_x;
                        if (side_idx == 3) {
                            pull_x = pull_z;
                            pull_z = -swap_x_side3;
                        }
                    }
                } else {
                    pull_z = -pull_z;
                }
                side_idx_hi = side_idx << 0x10;
                // A ring rope runs along x in [-230, +230] at z = 230: only pull when the gripping limb is physically in reach.
                if (pull_x >= -265.0f && pull_x <= 265.0f && pull_z >= 135.0f && pull_z <= 325.0f) {
                    native::agm_pull_rope_to(side_idx_hi >> 0x10, (s32) (s16) rope_idx, 0, 6, lift_plain(pull_x), lift_plain(pull_z), lift_plain(pull_y));
                }
            }
            rope_idx += 1;
            holder_off += 4;
        } while (rope_idx < 3);
        side_idx += 1;
        side_byte_off += 0xC;
    } while (side_idx < 4);
}

// func_80026F60 (init_sound_driver)
// Starts the sound driver from the config block: frame rate from the TV type,
// audio heap, voice and channel arrays, command ring, sample and effect banks, the audio
// manager, and a reset of every channel (allocating synth voices for channels 4 and up).
void impl_init_sound_driver_host(const nm::SoundDriverConfigHost& cfg) {
    s32 rom_off_flags;
    s32 heap_base;
    s32 dma_cfg_arg;
    s32 sample_bank_tbl;
    s32 sfx_bank_ptr;
    s32 reset_channels_base;
    s32 tv_type;
    s32 heap_size;
    s32 sample_bank_wave;
    s32 mgr_frame_rate;
    s32 voices_buf;
    s32 channels_alloc;
    s32 base_voice_count;
    s32 channels_base;
    s32 cfg_voice_priority;
    s32 frame_rate_div;
    s32 total_channels;
    s32 chan_off;
    s32 chan_idx;
    s32 voice_off;
    s32 frame_rate;

    // Record DMA settings and the channel count (configured voices + 4 reserved).
    rom_off_flags = cfg.rom_off_flags;
    base_voice_count = cfg.voice_count;
    tv_type = nm::tv_type();
    nm::audio_dma_alt_pi_handle() = cfg.alt_pi_handle;
    nm::audio_dma_rom_off_flags() = rom_off_flags;
    nm::sound_channel_count() = base_voice_count + 4;
    // 60 or 50 frames a second by TV type; derive the frame time in microseconds.
    frame_rate = 0x3C;
    if (tv_type == 0) {
        frame_rate = 0x32;
    }
    nm::sound_frame_rate() = frame_rate;
    frame_rate_div = nm::sound_frame_rate();
    LIFT_DIV_CHECK(0xF4240, frame_rate_div);
    heap_base = cfg.heap_base;
    heap_size = cfg.heap_size;
    nm::sound_frame_microseconds() = LIFT_DIV(0xF4240, frame_rate_div);
    // Heap, scheduler, voice and channel storage, command ring.
    native::aud_set_up_heap(heap_base, heap_size);
    native::aud_set_scheduler(cfg.scheduler);
    voices_buf = native::aud_alloc(static_cast<s32>((nm::sound_channel_count() - 4) * 0x1C));
    total_channels = nm::sound_channel_count();
    nm::sound_voices() = voices_buf;
    channels_alloc = native::aud_alloc(total_channels * 0x13C);
    channels_base = channels_alloc;
    dma_cfg_arg = cfg.cmd_ring_size;
    nm::sound_channels() = channels_base;
    nm::ref<s32>(nm::addr::sound_channels_b) = channels_base + 0x4F0;
    nm::state::on_sound_channels_init(static_cast<u32>(channels_base), static_cast<u32>(total_channels));
    native::aud_allocate_command_ring(dma_cfg_arg);
    // Optional sample bank and sound-effect bank.
    sample_bank_tbl = cfg.sample_bank_tbl;
    nm::wave_data_now() = 0;
    nm::default_sample_bank() = 0;
    if (sample_bank_tbl != 0) {
        sample_bank_wave = cfg.sample_bank_wave;
        if (sample_bank_wave != 0) {
            native::misc_set_up_sample_bank(sample_bank_tbl, sample_bank_wave);
        }
    }
    sfx_bank_ptr = cfg.sfx_bank;
    nm::ref<s32>(nm::addr::next_sound_bank) = 0;
    nm::ref<s32>(nm::addr::default_sound_bank) = 0;
    if (sfx_bank_ptr != 0) {
        native::chs_set_up_sound_effect_bank(sfx_bank_ptr);
    }
    // Audio manager, master levels, random seed and the synth player hook.
    mgr_frame_rate = nm::sound_frame_rate();
    nm::sound_event_callback() = 0;
    nm::remembered_reverb_preset() = 2;
    native::agm_create_audio_manager_host(cfg, mgr_frame_rate, 2);
    native::aud_set_sound_levels(3, 0x7FFF);
    nm::sound_handle_counter() = 1;
    nm::sound_random_state() = 0x12345678;
    *(P<s32> )nm::addr::match_init_scratch = 0;
    *(P<s32> )nm::addr::match_tick_callback_ptr = nm::addr::match_tick_callback_fn;
    *(P<s32> )nm::addr::match_scratch_buffer_ptr = nm::addr::match_init_scratch;
    chan_idx = 0;
    native::core_n_al_syn_add_player(nm::addr::match_init_scratch);
    // Reset each channel; channels past the first four get a synth voice.
    if ((s32) nm::sound_channel_count() > 0) {
        voice_off = -0x70;
        chan_off = 0;
        do {
            nm::view::SoundChannelView(static_cast<u32>(chan_off + nm::sound_channels())).voice_playing() = 0u;
            reset_channels_base = nm::sound_channels();
            native::agm_reset_sound_channel(P<s8>(reset_channels_base + chan_off));
            cfg_voice_priority = cfg.voice_priority;
            if (chan_idx >= 4) {
                native::ssd_n_al_syn_alloc_voice_host(P<void>(nm::sound_voices() + voice_off), static_cast<u16>(static_cast<s16>(cfg_voice_priority)), 0, 0);
            }
            voice_off += 0x1C;
            chan_idx += 1;
            chan_off += 0x13C;
        } while (chan_idx < nm::sound_channel_count());
    }
    native::aud_heap_used();
}

void impl_init_sound_driver(P<void> arg0) {
    u32 base = arg0.a;
    nm::SoundDriverConfigHost cfg{};
    cfg.rom_off_flags = *P<s32>(base + 0x00u);
    cfg.voice_count = nm::view::SoundDriverConfigView(base).voice_count();
    cfg.scheduler = nm::view::SoundDriverConfigView(base).scheduler();
    cfg.voice_priority = *P<s32>(base + 0x0Cu);
    cfg.heap_base = nm::view::SoundDriverConfigView(base).heap_base();
    cfg.heap_size = nm::view::SoundDriverConfigView(base).heap_size();
    cfg.sample_bank_tbl = nm::view::SoundDriverConfigView(base).sample_bank_tbl();
    cfg.sample_bank_wave = nm::view::SoundDriverConfigView(base).sample_bank_wave();
    cfg.sfx_bank = nm::view::SoundDriverConfigView(base).sfx_bank();
    cfg.cmd_ring_size = nm::view::SoundDriverConfigView(base).cmd_ring_size();
    cfg.max_updates = *P<s32>(base + 0x28u);
    cfg.output_rate = *P<s32>(base + 0x2Cu);
    cfg.cmd_list_size = *P<s32>(base + 0x30u);
    cfg.extra_samples = *P<s32>(base + 0x34u);
    cfg.dma_buf_count = *P<s32>(base + 0x38u);
    cfg.dma_buf_size = *P<s32>(base + 0x3Cu);
    cfg.alt_pi_handle = nm::view::SoundDriverConfigView(base).alt_pi_handle();
    impl_init_sound_driver_host(cfg);
}

// func_800295AC (find_channel_for_track)
// Picks a sound channel for a track. A negative arg1 first tries the four reserved
// channels; then any idle general channel; then the lowest-priority busy one. If that fails
// it looks for a channel already bound to the same owner/track and finally falls back to a
// channel derived from the track number.
s32 impl_find_channel_for_track(P<void> arg0, s32 arg1) {
    s32 first_chan_flag;
    s32 cand_priority;
    s32 sfx_chan_count;
    s32 low_idx;
    s32 chan_idx;
    s32 scan_idx;
    s32 match_idx;
    s32 chan_count;
    s32 scan_chan_count;
    s32 best_chan;
    s32 best_priority;
    s32 chosen_chan;
    P<void> prio_chan;
    P<void> match_chan;
    P<void> low_chan;
    P<void> chan_ptr;
    P<void> scan_chan_base;

    low_idx = 0;
    // Negative track: use a free reserved channel (0-3) if there is one.
    if (arg1 < 0) {
        low_chan = nm::ref<P<void>>(nm::addr::sound_channels);
        while (low_idx < 4) {
            chosen_chan = low_idx;
            if (nm::view::SoundChannelView(low_chan).script() == 0) {
                return chosen_chan;
            }
            low_idx += 1;
            low_chan += 0x13C;
        }
    }
    // Any idle general channel (4 and up).
    chan_count = nm::sound_channel_count();
    chan_idx = 4;
    chan_ptr = nm::sound_channels_b();
    if (chan_count > 4) {
        while (chan_idx < chan_count) {
            chosen_chan = chan_idx;
            if (nm::view::SoundChannelView(chan_ptr).script() == 0) {
                return chosen_chan;
            }
            chan_idx += 1;
            chan_ptr += 0x13C;
        }
        chan_idx = 4;
        chan_ptr = nm::sound_channels_b();
        chan_count = nm::sound_channel_count();
    }
    // None idle: find the busy channel with the lowest priority.
    best_priority = 0x7FFFFFFF;
    best_chan = 3;
    if (chan_count > 4) {
        prio_chan = chan_ptr;
        do {
            if (nm::view::SoundChannelView(prio_chan).bank() != 0) {
                cand_priority = nm::view::SoundChannelView(prio_chan).priority();
                if (best_priority >= cand_priority) {
                    best_priority = cand_priority;
                    best_chan = chan_idx;
                }
            }
            chan_idx += 1;
            prio_chan += 0x13C;
        } while (chan_idx < chan_count);
    }
    // Nothing stealable: reuse by owner, then by owner + track, else hash the track number.
    if (best_chan < 4) {
        scan_idx = 4;
        scan_chan_count = nm::sound_channel_count();
        scan_chan_base = nm::sound_channels_b();
        if (scan_chan_count > 4) {
            first_chan_flag = nm::view::SoundChannelView(scan_chan_base).bank();
            while (scan_idx < scan_chan_count) {
                if (!((first_chan_flag != 0) || (chosen_chan = scan_idx, (static_cast<u32>(nm::view::SoundChannelView(scan_chan_base).song()) == arg0.a)))) {
                    return chosen_chan;
                }
                scan_idx += 1;
            }
            scan_chan_count = nm::sound_channel_count();
            scan_chan_base = nm::sound_channels_b();
        }
        match_idx = 4;
        if (scan_chan_count > 4) {
            match_chan = scan_chan_base;
            while (match_idx < scan_chan_count) {
                if (!((static_cast<u32>(nm::view::SoundChannelView(match_chan).song()) != arg0.a) || (chosen_chan = match_idx, ((*P<s32>(((arg1 * 4) + (*P<s32>(P<void>(arg0) + 0xC))))) != nm::view::SoundChannelView(match_chan).script_start())))) {
                    return chosen_chan;
                }
                match_idx += 1;
                match_chan += 0x13C;
            }
        }
        sfx_chan_count = nm::sound_channel_count() - 4;
        LIFT_DIV_CHECK(arg1, sfx_chan_count);
        chosen_chan = LIFT_REM(arg1, sfx_chan_count) + 4;
        return chosen_chan;
    }
    return best_chan;
}

// func_80038050 (vi_manager_thread)
// The VI manager thread's endless loop: waits for events on its queue. On a vertical
// retrace (0xD) it swaps the VI context, counts down and notifies the client's queue, and
// advances the 64-bit OS clock from the CPU counter; on a counter event (0xE) it runs the
// timer interrupt handler.
void impl_vi_manager_thread(P<void> arg0) {
    s32 recv_msg = 0;
    s32 client_mq;
    s32 init_vi_ctx;
    s32 next_vi_ret;
    s32 get_count_ret;
    s32 prev_count;
    s32 curr_count;
    s32 init_timer_cnt;
    s32 init_retrace_cnt;
    u32 event_type;
    u32 retrace_left;
    u32 delta_ticks;
    u32 new_time_low;
    P<void> next_vi_ctx;

    // Prime the retrace countdown from the current VI context (at least 1).
    init_vi_ctx = native::util_vi_get_next_context();
    init_retrace_cnt = (*P<u16>(P<void>(init_vi_ctx) + 2));
    *(P<u16> )nm::addr::vi_retrace_countdown = init_retrace_cnt;
    if (init_retrace_cnt == 0) {
        *(P<u16> )nm::addr::vi_retrace_countdown = 1U;
    }
    for (;;) {
        native::os_recv_mesg_native((*P<s32>(P<void>(arg0) + 0xC)), &recv_msg, 1);
        event_type = *P<u16>(static_cast<u32>(recv_msg));
        // Vertical retrace: swap context and, when the countdown expires, message the client.
        if (event_type == 0xD) {
            native::maf_vi_swap_context();
            retrace_left = *(P<u16> )nm::addr::vi_retrace_countdown - 1;
            *(P<u16> )nm::addr::vi_retrace_countdown = retrace_left;
            if (!(retrace_left & 0xFFFF)) {
                next_vi_ret = native::util_vi_get_next_context();
                next_vi_ctx = next_vi_ret;
                client_mq = (nm::view::OSViContextView(next_vi_ctx).message_queue());
                if (client_mq != 0) {
                    native::os_send_mesg(client_mq, (nm::view::OSViContextView(next_vi_ctx).message()), 0);
                }
                *(P<u16> )nm::addr::vi_retrace_countdown = (u16) (nm::view::OSViContextView(next_vi_ctx).retrace_count());
            }
            nm::os_vi_interrupt_count() = (s32) (nm::os_vi_interrupt_count() + 1);
            if (0 != 0) {
                init_timer_cnt = native::os_get_count();
                nm::os_current_time_high() = 0;
                nm::os_current_time_low() = init_timer_cnt;
            }
            // Advance the OS time by the counter ticks elapsed since the last retrace.
            prev_count = nm::os_timer_base_counter();
            get_count_ret = native::os_get_count();
            curr_count = get_count_ret;
            nm::os_timer_base_counter() = curr_count;
            delta_ticks = curr_count - prev_count;
            new_time_low = nm::os_current_time_low() + delta_ticks;
            nm::os_current_time_high() = (s32) (nm::os_current_time_high() + (new_time_low < delta_ticks));
            nm::os_current_time_low() = (s32) new_time_low;
            continue;
        }
        // Counter interrupt: service OS timers.
        if (event_type != 0xE) {
            continue;
        }
        native::ssd_timer_interrupt();
    }
}

// func_800E12F8 (note_match_end_reason)
// Chooses the HUD message announcing how the match ended from the result bits in arg0
// (time limit, count-out, submission, knock-out and so on), queues it, and marks the
// result as shown. Runs once per match (while result_up is 0).
void impl_note_match_end_reason(s32 arg0) {
    s32 msg_id;

    if (nm::result_up() == 0) {
        nm::hud_queued_message_delay() = 0x1E;
        msg_id = 4;
        // Map the result bits to a message id; some results use the count-style message slots.
        if (!(arg0 & 0x8000) && (msg_id = 7, ((arg0 & 0x20000) == 0)) && (msg_id = 2, ((arg0 & 0x680000) == 0)) && (msg_id = 5, ((arg0 & 0x100000) == 0))) {
            if (arg0 & 0x1000) {
                nm::ref<s16>(nm::addr::hud_queued_count_message) = 6;
                nm::hud_queued_message_delay() = 0;
            } else if (arg0 & 0x4000) {
                nm::ref<s16>(nm::addr::hud_queued_count_message) = 0;
            } else {
                msg_id = 1;
                if ((arg0 & 0x2000) || (msg_id = 3, ((arg0 & 0x10000) != 0))) {
                    nm::ref<s16>(nm::addr::hud_queued_count_message) = msg_id;
                }
            }
        } else {
            nm::ref<s16>(nm::addr::hud_queued_count_message) = msg_id;
        }
        // Match decided: fix up the queued message and raise the "result up" flags.
        if (static_cast<u32>(nm::match_result_bits()) & nm::consts::MatchResultBits::kArchiveRecords) {
            if ((nm::ref<s16>(nm::addr::hud_queued_count_message) == 0) && (arg0 & 0x1000)) {
                nm::ref<s16>(nm::addr::hud_queued_count_message) = 6;
                nm::hud_queued_message_delay() = 0;
            }
            if ((static_cast<u32>(nm::match_rules()) & nm::consts::MatchRules::kRule100000) &&
                !(static_cast<u32>(nm::match_result_bits()) & nm::consts::MatchResultBits::kWinnerSlot0)) {
                native::ui_show_hud_message(nm::addr::hud_message_ring_out);
                nm::ref<s16>(nm::addr::hud_queued_count_message) = -1;
            }
            nm::result_up() = 1;
            nm::hud_count_message_pending() = 1;
        }
    }
}

// func_800E2344 (update_match_camera)
// Per-frame match camera director. Gathers the slots to keep in frame (all entrants, or
// just those the view mask allows), lets a move's camera cue start a special shot, then
// runs the right camera: keep-all-in-view, the two-man ring camera, or a special shot.
// arg0 non-zero only refreshes the bookkeeping. Finally eases the shot's height offset.
void impl_update_match_camera(s32 arg0) {
    u16 cam_slots[64] = {};
    f32 target_offset;
    f32 curr_offset;
    f32 next_offset;
    f64 lerp_factor;
    P<s16> entrant_ptr;
    P<s16> vis_entrant_ptr;
    P<s16> alt_entrant_ptr;
    s32 std_shot_id;
    s32 spec_shot_id;
    s32 cam_area;
    s32 new_shot_id;
    s32 cached_match_flags;
    s32 view_mask;
    s32 shot_view_mask;
    s32 alt_mask_ret;
    s32 target_slot;
    s32 cam_cue_ret;
    s32 model_flag;
    s32 vis_slot_idx;
    s32 iter_idx_a;
    s32 iter_idx_b;
    s32 alt_view_mask;
    s32 cam_cue;
    s32 next_vis_slot;
    s32 alt_slot_idx;
    s32 cam_slot_count;
    s32 slot_pos_addr;
    s32 skip_cam_update;
    u32 subj_slot;
    u32 flag_slot;
    u32 owner_slot;
    u32 shot_bits;
    u32 slot_idx;
    u32 slot_limit;
    u32 active_count;
    u32 wide_slot_count;

    slot_limit = nm_slot_count();
    cam_slot_count = nm::consts::Slots::kStockSlotCount;
    // First call of a match: no shot yet.
    if ((s32) nm::camera_shot() == -1) {
        nm::camera_shot() = 0;
        *(P<s16> )nm::addr::match_camera_fade_counter = 0;
    } else {
        *(P<s16> )nm::addr::match_camera_fade_counter = 1;
        // Publish every entrant's mirrored position and build the list of visible slots.
        slot_idx = 0;
        slot_pos_addr = nm::addr::slot_place_x;
        entrant_ptr = (P<s16> )nm::addr::match_slot_entrants;
        do {
            cam_slots[slot_idx] = (u16) slot_idx;
            if (*entrant_ptr >= 0) {
                native::wh_wrestler_place_mirrored(P<void>((u32)slot_pos_addr), (s32) slot_idx);
            }
            slot_pos_addr += 0x14;
            entrant_ptr += 2;
            slot_idx += 1;
        } while (slot_idx < slot_limit);
        cam_slot_count = 0;
        game::camera_slot_mask_any_count();
        view_mask = nm::rw_cam_view();
        vis_entrant_ptr = (P<s16> )nm::addr::match_slot_entrants;
        vis_slot_idx = 0;
        do {
            if ((!(*vis_entrant_ptr < 0)) && ((view_mask >> (vis_slot_idx & 31)) & 1)) {
                cam_slots[cam_slot_count & 0xFFFF] = (u16) vis_slot_idx;
                cam_slot_count += 1;
            }
            next_vis_slot = vis_slot_idx + 1;
            vis_slot_idx = next_vis_slot;
            vis_entrant_ptr += 2;
        } while ((u32) next_vis_slot < slot_limit);
        active_count = cam_slot_count & 0xFFFF;
        shot_view_mask = view_mask;
        // Match kinds with extra men: when controller 1 follows another slot, use the teams mask.
        if (nm::match_flags() & 0x01C00000) {
            if (game::pad1_has_other_slot() != 0) {
                cam_slot_count = 0;
                alt_mask_ret = native::teams_slots_in_play_mask();
                alt_view_mask = alt_mask_ret;
                shot_view_mask = alt_view_mask;
                alt_slot_idx = 0;
                alt_entrant_ptr = (P<s16> )nm::addr::match_slot_entrants;
                do {
                    if ((!(*alt_entrant_ptr < 0)) && (((static_cast<u32>(alt_view_mask) >> (alt_slot_idx & 31)) & 1u) != 0u)) {
                        cam_slots[cam_slot_count & 0xFFFF] = (u16) alt_slot_idx;
                        cam_slot_count += 1;
                    }
                    alt_slot_idx += 1;
                    alt_entrant_ptr += 2;
                } while ((u32) alt_slot_idx < slot_limit);
            }
            active_count = cam_slot_count & 0xFFFF;
        }
        // For each visible wrestler targeting a visible man: take a camera cue from the current
        // animation pose and note whether he is weak (for the model flag).
        if (active_count >= 3U) {
            shot_view_mask = native::rrcam_outside_focus_mask(shot_view_mask);
        }
        if (active_count != 0) {
            iter_idx_a = 0;
            do {
                subj_slot = cam_slots[iter_idx_a];
                if (!((shot_view_mask >> (subj_slot & 31)) & 1)) {
                    iter_idx_a += 1;
                } else {
                    target_slot = native::wh_target_slot_of((s32) subj_slot);
                    iter_idx_b = iter_idx_a;
                    if (!((shot_view_mask >> (target_slot & 31)) & 1)) {
                        iter_idx_a = iter_idx_b + 1;
                    } else {
                        cam_cue_ret = static_cast<s32>(native::movex_anim_pose_now((s32) (s16) cam_slots[iter_idx_a]));
                        cam_cue = cam_cue_ret;
                        if ((nm::camera_shot() == 0) & ((cam_cue & 0xFFFF) != 0)) {
                            new_shot_id = cam_cue + 0x13;
                            if ((u32) ((cam_cue - 8) & 0xFFFF) >= 4U) {
                                owner_slot = cam_slots[iter_idx_a];
                                nm::camera_shot() = new_shot_id;
                                nm::camera_shot() = (s16) (new_shot_id | ((owner_slot + 1) << 8));
                            }
                        }
                        flag_slot = cam_slots[iter_idx_a];
                        iter_idx_a += 1;
                        model_flag = native::wrs_wrestler_is_weak((s32) flag_slot);
                        (*P<s8>(P<void>(nm::addr::slot_model_flag) + flag_slot)) = model_flag;
                    }
                }
            } while ((u32) iter_idx_a < active_count);
        }
    }
    skip_cam_update = arg0 << 0x10;
    // Run the camera unless asked to skip.
    if (skip_cam_update == 0) {
        if (*(P<s16> )nm::addr::match_camera_fade_counter != 0) {
            wide_slot_count = cam_slot_count & 0xFFFF;
            if (((((nm::camera_mode() != 0) && (wide_slot_count = cam_slot_count & 0xFFFF, (*(P<s8> )nm::addr::anim_stream_pause_flag == 0))) || (wide_slot_count >= 3U)) && !(static_cast<u32>(nm::match_flags()) & nm::consts::MatchFlags::kSteelCage) && ((static_cast<u16>(nm::camera_shot()) & 0x3F) < 0x20)) || (cached_match_flags = nm::match_flags(), ((static_cast<u32>(cached_match_flags) & nm::consts::MatchFlags::kBit80000) != 0u))) {
                cam_area = nm::camera_area();
                if (((cam_area < nm::consts::Area::kFirstBackstageArea) | (cam_area == 0x16)) != 0) {
                    native::cfg_match_camera_keep_all_in_view();
                } else {
                    native::gce_frame_camera_on_men();
                }
                nm::camera_shot() = 0;
                nm::ref<s32>(nm::addr::special_shot_random_offset) = 0;
                *(P<s16> )nm::addr::camera_special_shot_mode = 0;
            } else {
                shot_bits = static_cast<u16>(nm::camera_shot());
                // Ordinary shots use the two-man ring camera; cue-driven ones run a special shot once.
                if (((s32) (shot_bits & 0x3F) < 0x14) || !(shot_bits & 0xFF00) || (static_cast<u32>(cached_match_flags) & nm::consts::MatchFlags::kSteelCage)) {
                    std_shot_id = nm::camera_shot();
                    native::glb_two_man_ring_camera_pair(static_cast<u32>((s32) std_shot_id), cam_slots[0], cam_slots[1]);
                    nm::ref<s32>(nm::addr::special_shot_random_offset) = 0;
                    *(P<s16> )nm::addr::camera_special_shot_mode = 0;
                } else {
                    if (*(P<s16> )nm::addr::camera_special_shot_mode == 0) {
                        nm::camera_shot() = (s16) (shot_bits | 0x40);
                    }
                    spec_shot_id = nm::camera_shot();
                    native::gce_special_camera_shot_pair((s32) spec_shot_id, cam_slots[0], cam_slots[1]);
                    nm::camera_shot() = 0;
                    *(P<s16> )nm::addr::camera_special_shot_mode = 1;
                }
            }
        } else {
            nm::ref<s32>(nm::addr::special_shot_random_offset) = 0;
        }
        // Ease the height offset toward its target, snapping to zero when close.
        target_offset = nm::special_shot_random_offset();
        curr_offset = *(P<f32> )nm::addr::camera_shot_height_offset;
        if (target_offset != curr_offset) {
            lerp_factor = *(P<f64> )nm::addr::f64_cam_lerp_factor;
            next_offset = (f32) ((f64) curr_offset + ((f64) (target_offset - curr_offset) * lerp_factor));
            *(P<f32> )nm::addr::camera_shot_height_offset = next_offset;
            if ((f64) native::math_fabsf(static_cast<f32>(next_offset)) < lerp_factor) {
                *(P<s32> )nm::addr::camera_shot_height_offset = 0;
            }
        }
    }
}

// func_800E284C (wrap_radians)
// Wraps an angle in radians into the range 0..2*pi.
f32 impl_wrap_radians(f32 arg0) {
    f32 angle;
    f64 two_pi_hi;
    f64 two_pi_lo;
    f64 angle_d;

    angle = arg0;
    two_pi_hi = nm::f64_2_pi_2();
    angle_d = (f64) angle;
    while (two_pi_hi < angle_d) {
        angle = (f32) (angle_d - two_pi_hi);
        angle_d = (f64) angle;
    }
    if (angle < 0.0f) {
        two_pi_lo = nm::f64_2_pi_3();
        do {
            angle = (f32) ((f64) angle + two_pi_lo);
        } while (angle < 0.0f);
    }
    return angle;
}

// func_800ECA54 (measure_move_reach_step)
// One step of the start-of-match reach calibration for a slot. Each step plays one move or
// animation on a wrestler parked at the ring centre and records how far it carries or
// reaches and on which frame, so the CPU can judge distances. Returns 1 after the last
// of the 17 steps.
s32 impl_measure_move_reach_step(s32 arg0) {
    f32 reach_dist;
    s32 move_id;
    s32 total_frames;
    s32 anim_id;
    s32 step;
    s32 jump_entry_off;
    s32 reach_base_off;
    s32 avg_base_off;
    s32 store_entry_off;
    s32 prev_step;
    s32 next_step;
    s32 entry_off;
    s32 move_tbl_off;
    s32 dive_move_id;
    s32 frame_idx;
    s32 dive_count;
    s32 finished;
    s32 weight_class;
    P<void> wrestler;

    // Park the wrestler at the origin and clear this step's table entry.
    step = nm::reach_measure_step();
    wrestler = (arg0 * static_cast<s32>(nm::consts::RecordSize::kWrestler)) + nm::addr::wrestler_records;
    nm::view::WrestlerView(wrestler).area_bits() = nm::consts::WrestlerFlags::AreaBits::kBit0;
    reach_base_off = arg0 * 0x88;
    nm::view::WrestlerView(P<void>(wrestler)).x() = 0.0f;    nm::view::WrestlerView(P<void>(wrestler)).z() = 0.0f;    nm::view::WrestlerView(wrestler).facing() = 0;
    entry_off = (step * 8) + reach_base_off;
    (*P<s16>(P<void>(nm::addr::reach_state_flags + static_cast<u32>(entry_off)))) = 0;
    move_id = (*P<s16>(P<void>(nm::addr::reach_step_move_ids + static_cast<u32>((step * 2)))));
    nm::animation_sound_events() = 0;
    (*P<s32>(P<void>(nm::addr::reach_state_entries + static_cast<u32>(entry_off)))) = 0;
    // Step 11: average the frame count and travel over the dive moves the wrestler has.
    if (step == 0xB) {
        dive_count = 0;
        dive_move_id = 0x100;
        do {
            native::gameplay_wrestler_set_move((s32) wrestler, arg0, dive_move_id);
            if ((nm::view::WrestlerView(wrestler).move()) != 0) {
                native::ama_start_animation((s32) wrestler, static_cast<u32>(native::movex_anim((s32) wrestler, 0)), 0);
                (*P<s16>(P<void>(nm::addr::reach_state_counter + static_cast<u32>(reach_base_off)))) = (s16) ((*P<u16>(P<void>(nm::addr::reach_state_counter + static_cast<u32>(reach_base_off)))) + (nm::view::WrestlerView(wrestler).window_start_frame()));
                weight_class = static_cast<s8>(static_cast<u8>(nm::view::AbilityProfileView(nm::view::WrestlerView(wrestler).match_info()).stat_12()));
                dive_count += 1;
                (*P<f32>(P<void>(nm::addr::reach_state_distance + static_cast<u32>(reach_base_off)))) = (f32) ((f64) (*P<f32>(P<void>(nm::addr::reach_state_distance + static_cast<u32>(reach_base_off)))) + (2.0 * (f64) (*P<s16>(P<void>((nm::view::WrestlerView(wrestler).move_record())) + (2))) * (f64) (*P<f32>((nm::addr::dive_reach_weight_factors + (weight_class * 4))))));
            }
            dive_move_id += 1;
        } while (dive_move_id < 0x109);
        if (dive_count != 0) {
            avg_base_off = arg0 * 0x88;
            total_frames = (*P<s16>(P<void>(nm::addr::reach_state_counter + static_cast<u32>(avg_base_off))));
            LIFT_DIV_CHECK(total_frames, dive_count);
            (*P<f32>(P<void>(nm::addr::reach_state_distance + static_cast<u32>(avg_base_off)))) = (f32) ((*P<f32>(P<void>(nm::addr::reach_state_distance + static_cast<u32>(avg_base_off)))) / (f32) dive_count);
            (*P<s16>(P<void>(nm::addr::reach_state_counter + static_cast<u32>(avg_base_off)))) = (s16) LIFT_DIV(total_frames, dive_count);
        }
    // Steps 12-13: record the move's timing and doubled travel.
    } else if ((u32) (step - 0xC) < 2U) {
        native::gameplay_wrestler_set_move((s32) wrestler, arg0, (s32) move_id);
        native::ama_start_animation((s32) wrestler, static_cast<u32>(native::movex_anim((s32) wrestler, 0)), 0);
        jump_entry_off = (nm::reach_measure_step() * 8) + reach_base_off;
        (*P<s16>(P<void>(nm::addr::reach_state_flags + static_cast<u32>(jump_entry_off)))) = (s16) (nm::view::WrestlerView(wrestler).window_start_frame());
        const s32 jump_weight_class = static_cast<s8>(static_cast<u8>(nm::view::AbilityProfileView(nm::view::WrestlerView(wrestler).match_info()).stat_12()));
        (*P<f32>(P<void>(nm::addr::reach_state_entries + static_cast<u32>(jump_entry_off)))) = (f32) (2.0 * (f64) (*P<s16>(P<void>((nm::view::WrestlerView(wrestler).move_record())) + (2))) * (f64) (*P<f32>(P<void>(nm::addr::dive_reach_weight_factors + static_cast<u32>(jump_weight_class * 4)))));
    // Steps 15+: adjust the move record unless the animation ends lying down.
    } else if (step >= 0xF) {
        native::gameplay_wrestler_set_move((s32) wrestler, arg0, (s32) move_id);
        native::ama_start_animation((s32) wrestler, static_cast<u32>(native::movex_anim((s32) wrestler, 1)), 0);
        if ((nm::view::WrestlerView(wrestler).end_level()) != 2) {
            move_tbl_off = (move_id * 0x24) + (arg0 * 0x4D10);
            (*P<s32>(P<void>(nm::addr::slot_move_tables) + (move_tbl_off))) = (s32) ((*P<s32>(P<void>(nm::addr::slot_move_tables) + (move_tbl_off))) | 0x02000000);
        }
    // Other steps: pose the animation up to its window frame and measure hand reach.
    } else {
        if (step >= 0xE) {
            anim_id = move_id;
        } else {
            native::gameplay_wrestler_set_move((s32) wrestler, arg0, (s32) move_id);
            anim_id = native::movex_anim((s32) wrestler, 0);
        }
        native::ama_start_animation((s32) wrestler, (s32) anim_id, 0);
        frame_idx = 0;
        if ((s32) (s32) (nm::view::WrestlerView(wrestler).window_start_frame()) > 0) {
            do {
                native::ringstage_pose((s32) wrestler, 0, 0);
                frame_idx += 1;
            } while (frame_idx < (s32) (nm::view::WrestlerView(wrestler).window_start_frame()));
        }
        reach_dist = native::math_distance_xz((s32) (wrestler + 0xFC), static_cast<s32>((arg0 * 0xB24) + (((static_cast<s8>(nm::view::MoveRecordView(nm::view::WrestlerView(wrestler).move_record()).body_point())) * 0x7C) + nm::addr::slot_bone_bounds) + 0x54));
        store_entry_off = ((arg0 * 0x11) + nm::reach_measure_step()) * 8;
        (*P<f32>(P<void>(nm::addr::reach_state_entries + static_cast<u32>(store_entry_off)))) = reach_dist;
        (*P<s16>(P<void>(nm::addr::reach_state_flags + static_cast<u32>(store_entry_off)))) = (s16) (nm::view::WrestlerView(wrestler).window_start_frame());
    }
    // Restore the idle animation and advance to the next step.
    nm::view::WrestlerView(wrestler).area_bits() = 0;
    native::ama_start_animation((s32) wrestler, 0x2DE0, 0);
    prev_step = nm::reach_measure_step();
    nm::animation_sound_events() = 1;
    next_step = prev_step + 1;
    nm::reach_measure_step() = next_step;
    finished = 0;
    if (next_step >= 0x11) {
        nm::reach_measure_step() = 0;
        finished = 1;
    }
    return finished;
}

// func_800F8F48 (ai_choose_attack_kind_at_lying_target)
// CPU choice of how to attack a lying target. On a skill roll picks an attack kind (0-3)
// from the remembered / configured preference or at random, adjusts it outside the ring,
// then acts on it: taunt, pin attempt, special dive, ground move, dive, or pick-up
// (plan 0x13), with extra options when the special is ready.
void impl_ai_choose_attack_kind_at_lying_target_direct(void) {
    s32 rand_raw_a;
    s32 rand_raw_b;
    s32 act_roll;
    s32 ground_pick_ret;
    s32 reuse_roll;
    s32 lying_roll;
    s32 ground_roll;
    s32 pin_try_ret;
    s32 dive_pick_ret;
    s32 list_b_pick_ret;
    s32 reroll_idx;
    s32 special_dive_chance;
    s32 rand_adj_a;
    s32 rand_adj_b;
    s32 attack_kind;
    P<void> ai_wrestler;
    P<void> dive_wrestler;

    act_roll = native::core_chance_in_1000((nm::view::AiRecordView(nm::ai_record_now()).skill_chance()));
    if (act_roll != 0) {
        // Choose the attack kind by the target's stamina band (40% keep the preference).
        if ((nm::view::AiRecordView(nm::ai_record_now()).target_stamina_estimate()) >= 0x64) {
            reuse_roll = native::core_chance_in_1000(0x190);
            if (reuse_roll != 0) {
                attack_kind = nm::ai_remembered_attack_kind();
            } else {
                rand_adj_a = native::math_random_0_to_999();
                rand_raw_a = rand_adj_a;
                if (rand_raw_a < 0) {
                    rand_adj_a = rand_raw_a + 3;
                }
                attack_kind = rand_raw_a - ((rand_adj_a >> 2) * 4);
            }
        }
        if ((nm::view::AiRecordView(nm::ai_record_now()).target_stamina_estimate()) < 0x64) {
            lying_roll = native::core_chance_in_1000(0x190);
            if (lying_roll != 0) {
                attack_kind = nm::ai_kind_chance_lying();
            } else {
                rand_adj_b = native::math_random_0_to_999();
                rand_raw_b = rand_adj_b;
                if (rand_raw_b < 0) {
                    rand_adj_b = rand_raw_b + 3;
                }
                attack_kind = rand_raw_b - ((rand_adj_b >> 2) * 4);
            }
        }
        // Outside the ring a dive (2) is re-rolled into another kind.
        if (((nm::view::WrestlerView(nm::ai_wrestler_now()).area_bits()) & nm::consts::WrestlerFlags::AreaBits::kBit2) && (attack_kind == 2)) {
            reroll_idx = native::math_random_0_to_999() % 3;
            if (reroll_idx != 1) {
                if (reroll_idx < 2) {
                    if (reroll_idx == 0) {
                        attack_kind = 0;
                    }
                } else if (reroll_idx == attack_kind) {
                    attack_kind = 3;
                }
            } else {
                attack_kind = 1;
            }
        }
        ai_wrestler = nm::ai_wrestler_now();
        // Special ready: maybe taunt, use a ground move, pin, or a special dive first.
        if ((nm::view::WrestlerView(ai_wrestler).meter_flags()) & nm::consts::WrestlerFlags::Misc::kMeterFlagsBit04) {
            if ((((nm::view::AiRecordView(nm::ai_record_now()).target_spirit_estimate()) < 0xA) & (attack_kind == 1)) && ((nm::view::WrestlerView(ai_wrestler).special_timer()) < 0x5A)) {
                if (native::core_chance_in_1000(0x64) != 0) {
                    native::ai_set_plan(0x17);
                    return;
                }
                ground_roll = native::core_chance_in_1000(0x12C);
                if ((ground_roll != 0) && (native::glc_ai_pick_ground_move_on_lying_target((s32) (nm::view::WrestlerView(nm::ai_wrestler_now()).slot())) != 0)) {
                    return;
                }
            }
            if (!(((nm::view::WrestlerView(nm::ai_wrestler_now()).special_timer()) >= 0x96) || (native::gea_ai_try_pin() == 0))) {
                return;
            }
            dive_wrestler = nm::ai_wrestler_now();
            if ((((nm::view::WrestlerView(dive_wrestler).special_timer()) >= 0x12D) & (attack_kind == 2)) && ((nm::view::MatchInfoView(nm::view::WrestlerView(dive_wrestler).match_info()).special_move_bits()) & 0x400)) {
                special_dive_chance = 0xC8;
                if ((*P<s32>(P<void>(static_cast<u32>(nm::view::AiRecordView(nm::ai_record_now()).move_list())) + (0x24F8))) & 0x8000) {
                    special_dive_chance = 0x1C2;
                }
                if (native::core_chance_in_1000(special_dive_chance) != 0) {
                    native::ai_set_plan(0x41);
                    return;
                }
            }
            if (native::ai_plan_19_unless_target_taken() != 0) {
                return;
            }
        }
        // Otherwise try a pin, then act on the chosen kind.
        pin_try_ret = native::gea_ai_try_pin();
        if (pin_try_ret == 0) {
            if (attack_kind != 1) {
                if (attack_kind >= 2) {
                    if (attack_kind != 2) {
                        if (attack_kind != 3) {
                            return;
                        }
                        native::ai_plan_19_unless_target_taken();
                    } else {
                        dive_pick_ret = nm_arg<s32>(native::gam_ai_pick_dive_at_lying_target((s32) (nm::view::WrestlerView(nm::ai_wrestler_now()).slot())));
                    }
                } else {
                    if (attack_kind != 0) {
                        return;
                    }
                    list_b_pick_ret = nm_arg<s32>(native::gam_ai_pick_from_move_list_b((s32) (nm::view::WrestlerView(nm::ai_wrestler_now()).slot())));
                }
            } else {
                ground_pick_ret = nm_arg<s32>(native::glc_ai_pick_ground_move_on_lying_target((s32) (nm::view::WrestlerView(nm::ai_wrestler_now()).slot())));
            }
        }
    }
}

// func_8010A084 (ai_pick_taunt_stick_direction)
// Chooses which direction the CPU flicks the stick to taunt: 40% of the time the first of
// the four taunt slots flagged as the special taunt, otherwise a random direction. Writes
// the stick X/Y bytes (+/-0x50) into the AI record.
void impl_ai_pick_taunt_stick_direction(void) {
    P<s16> taunt_id_ptr;
    s32 taunt_move_idx;
    s32 move_list_base;
    s32 pref_roll;
    s32 ai_rec_addr;
    s32 down_ai_rec_x;
    s32 move_flags;
    s32 more_dirs;
    s32 is_vertical_dir;
    s32 horiz_ai_rec_y;
    s32 up_ai_rec_x;
    s32 rand_raw;
    s32 up_ai_rec_y;
    s32 down_ai_rec_y;
    s32 dir_idx;
    s32 taunt_dir;
    s32 rand_adj;
    s32 horiz_ai_rec;
    s32 stick_x;

    // Prefer the taunt whose move record has the special flag.
    taunt_dir = -1;
    pref_roll = native::core_chance_in_1000(0x190);
    if (pref_roll != 0) {
        ai_rec_addr = nm::ref<s32>(nm::addr::ai_record_now);
        dir_idx = 0;
        taunt_id_ptr = (P<s16> )nm::addr::taunt_anim_id_table;
        move_list_base = (nm::view::AiRecordView(ai_rec_addr).move_list());
        for (;;) {
            taunt_move_idx = *taunt_id_ptr;
            move_flags = (*P<s32>(P<void>(((taunt_move_idx * 0x24) + move_list_base)) + (0x20)));
            if ((move_flags & 0x8000) != 0) {
                taunt_dir = dir_idx;
            } else {
                dir_idx += 1;
                more_dirs = dir_idx < 4;
                taunt_id_ptr += 2;
                if (more_dirs != 0) {
                    continue;
                }
            }
            break;
        }
    }
    // No preference: random direction 0-3.
    if (taunt_dir == -1) {
        rand_adj = native::math_random_0_to_999();
        rand_raw = rand_adj;
        if (rand_raw < 0) {
            rand_adj = rand_raw + 3;
        }
        taunt_dir = rand_raw - ((rand_adj >> 2) * 4);
    }
    // 0 = up, 1 = down, 2 = right, 3 = left.
    is_vertical_dir = taunt_dir < 2;
    if (taunt_dir != 1) {
        if (is_vertical_dir == 0) {
            if (taunt_dir == 2) {
                horiz_ai_rec = nm::ref<s32>(nm::addr::ai_record_now);
                stick_x = 0x50;
                nm::view::AiRecordView(horiz_ai_rec).stick_x() = stick_x;
                horiz_ai_rec_y = nm::ref<s32>(nm::addr::ai_record_now);
                nm::view::AiRecordView(horiz_ai_rec_y).special_byte_13() = 0;
            } else {
                stick_x = -0x50;
                if (taunt_dir == 3) {
                    horiz_ai_rec = nm::ref<s32>(nm::addr::ai_record_now);
                    nm::view::AiRecordView(horiz_ai_rec).stick_x() = stick_x;
                    horiz_ai_rec_y = nm::ref<s32>(nm::addr::ai_record_now);
                    nm::view::AiRecordView(horiz_ai_rec_y).special_byte_13() = 0;
                }
            }
        } else if (taunt_dir == 0) {
            up_ai_rec_x = nm::ref<s32>(nm::addr::ai_record_now);
            nm::view::AiRecordView(up_ai_rec_x).stick_x() = 0;
            up_ai_rec_y = nm::ref<s32>(nm::addr::ai_record_now);
            nm::view::AiRecordView(up_ai_rec_y).special_byte_13() = 0x50;
        }
    } else {
        down_ai_rec_x = nm::ref<s32>(nm::addr::ai_record_now);
        nm::view::AiRecordView(down_ai_rec_x).stick_x() = 0;
        down_ai_rec_y = nm::ref<s32>(nm::addr::ai_record_now);
        nm::view::AiRecordView(down_ai_rec_y).special_byte_13() = -0x50;
    }
}

// func_8011C1C8 (directions_to_men_along_side)
// For a wrestler on a ring side (arg0), returns D-pad bits pointing toward every other
// wrestler who is beyond the same side's boundary, ignoring himself, the slot in arg1's
// record and absent slots. Used to turn toward men along that side of the ring.
s32 impl_directions_to_men_along_side(P<void> arg0, P<void> arg1) {
    f64 neg_bound;
    f64 pos_bound;
    f64 coord_val;
    s32 self_slot;
    s32 corner_idx;
    s32 dir_corner;
    s32 slot_limit;
    s32 dir_mask;
    s32 past_bound;
    s32 on_side;
    s32 slot_idx;

    const nm::view::WrestlerView wrestlers(nm::addr::wrestler_records);
    slot_limit = nm_slot_count();
    dir_mask = 0;
    slot_idx = 0;
    self_slot = (nm::view::WrestlerView(arg0).slot());
    pos_bound = *(P<f64> )nm::addr::f64_match_pos_bound;
    neg_bound = *(P<f64> )nm::addr::f64_match_neg_bound;
    do {
        const auto cur = wrestlers[slot_idx];
        // Is this man past the boundary of the side arg0 is on?
        on_side = 0;
        if ((slot_idx != self_slot) && (slot_idx != nm::view::WrestlerView(arg1).slot()) && (cur.superstar_s() != -1) && ((cur.area_bits() & 3u) != 0u)) {
            corner_idx = (nm::view::WrestlerView(arg0).corner());
            if (corner_idx != 1) {
                if (corner_idx < 2) {
                    if (corner_idx == 0) {
                        past_bound = pos_bound < (f64) cur.body_z();
                        if (past_bound) {
                            on_side = 1;
                        }
                    }
                } else if (corner_idx == 2 || corner_idx == 3) {
                    coord_val = (corner_idx == 2)
                        ? (f64) cur.body_z()
                        : (f64) cur.body_x();
                    past_bound = coord_val < neg_bound;
                    if (past_bound) {
                        on_side = 1;
                    }
                }
            } else {
                past_bound = pos_bound < (f64) cur.body_x();
                if (past_bound) {
                    on_side = 1;
                }
            }
            // Yes: add the left/right or up/down bit for where he is relative to arg0.
            if (on_side != 0) {
                dir_corner = (nm::view::WrestlerView(arg0).corner());
                if (dir_corner != 1) {
                    if (dir_corner < 2) {
                        if (dir_corner == 0) {
                            if (!(cur.body_x() < (nm::view::WrestlerView(arg0).body_x()))) {
                                dir_mask |= 0x100;
                            } else {
                                dir_mask |= 0x200;
                            }
                        }
                    } else if (dir_corner != 2) {
                        if (dir_corner == 3) {
                            if (!(cur.body_z() < (nm::view::WrestlerView(arg0).body_z()))) {
                                dir_mask |= 0x800;
                            } else {
                                dir_mask |= 0x400;
                            }
                        }
                    } else if (!((nm::view::WrestlerView(arg0).body_x()) < cur.body_x())) {
                        dir_mask |= 0x200;
                    } else {
                        dir_mask |= 0x100;
                    }
                } else if ((nm::view::WrestlerView(arg0).body_z()) < cur.body_z()) {
                    dir_mask |= 0x800;
                } else {
                    dir_mask |= 0x400;
                }
            }
        }
        slot_idx += 1;
    } while (slot_idx < slot_limit);
    return dir_mask & 0xFFFF;
}

// func_8011D734 (place_effect_records)
// Positions every active effect record at (arg0, arg1) with heading arg2, applying the
// record's animation mode: pulsing, blinking or group-sequenced scale, and spinning or
// swinging rotation.
void impl_place_effect_records(f32 arg0, f32 arg1, f32 arg2) {
    f32 world_x = 0.0f;
    f32 world_y = 0.0f;
    f32 world_z = 0.0f;
    f32 sin_pulse;
    f32 cos_rot;
    f32 sin_swing;
    f32 effect_scale;
    f32 effect_angle;
    f64 scale_factor_b;
    f64 scale_factor_a;
    f64 phase_scale;
    f64 base_scale_d;
    f64 scale_d;
    s32 effect_tick;
    s32 group_count;
    s32 anim_mode;
    s32 group_tick;
    s32 rot_delta;
    s32 rec_idx;
    u32 reverse_dir;
    u32 rec;
    P<void> effect_rec;

    rec = nm::addr::superstar_select_step;
    rec_idx = 0;
    if ((s32) nm::effect_record_count() > 0) {
        phase_scale = *(P<f64> )nm::addr::f64_fx_phase_scale;
        scale_factor_a = *(P<f64> )nm::addr::f64_fx_scale_factor_a;
        scale_factor_b = *(P<f64> )nm::addr::f64_fx_scale_factor_b;
        effect_rec = (P<void> )nm::addr::match_effect_records_base;
        do {
            const auto er = nm::view::EffectRecordView(rec);
            const P<void> def = er.definition();
            effect_tick = er.timer();
            // Skip hidden records; get the record's world position.
            if (!((*P<u8>(def + 2)) & 0x80) && (er.hidden_flag() == 0)) {
                native::math_mtx_transform_point_out(effect_rec, 0.0f, 0.0f, 0.0f, world_x, world_y, world_z);
                effect_scale = 1.0f;
                effect_angle = arg2;
                anim_mode = (*P<u8>(def + 2)) & 0x3F;
                // Per-mode scale / rotation: 1 pulse, 2-4 blink, 5 spin, 6 swing, 7 group chase.
                switch (anim_mode) {
                case 1:
                    sin_pulse = native::math_sinf((f32) ((f64) (((effect_tick * 0x10) & 0x3FF) * 0x168) * phase_scale));
                    base_scale_d = (f64) 1.0f;
                    scale_d = ((f64) sin_pulse * *(P<f64> )nm::addr::f64_fx_pulse_scale * base_scale_d) + base_scale_d;
                    effect_scale = (f32) scale_d;
                    break;
                case 2:
                    if (!((effect_tick + (*P<u8>(def + 3))) & 0x2E)) {
                        scale_d = (f64) 1.0f * scale_factor_a;
                    } else {
                        scale_d = (f64) 1.0f * scale_factor_b;
                    }
                    effect_scale = (f32) scale_d;
                    break;
                case 3:
                    if (!((effect_tick + (*P<u8>(def + 3))) & 0x3E)) {
                        scale_d = (f64) 1.0f * scale_factor_a;
                    } else {
                        scale_d = (f64) 1.0f * scale_factor_b;
                        effect_scale = (f32) scale_d;
                        break;
                    }
                    effect_scale = (f32) scale_d;
                    break;
                case 4:
                    if (!((effect_tick + (*P<u8>(def + 3))) & 0x3E)) {
                        scale_d = (f64) 1.0f * scale_factor_a;
                    } else {
                        scale_d = (f64) 1.0f * scale_factor_b;
                        effect_scale = (f32) scale_d;
                        break;
                    }
                    effect_scale = (f32) scale_d;
                    break;
                case 5:
                case 6:
                    if (anim_mode == 5) {
                        reverse_dir = (*P<u8>(def + 3));
                        rot_delta = LIFT_TRUNC_W_D(((f64) ((effect_tick & 0x7F) * 0x5A0) * *(P<f64> )nm::addr::f64_fx_rot_step));
                    } else {
                        sin_swing = native::math_sinf((f32) ((f64) (((effect_tick * 2) & 0x3FF) * 0x168) * phase_scale));
                        reverse_dir = (*P<u8>(def + 3));
                        rot_delta = LIFT_TRUNC_W_S((sin_swing * 180.0f));
                    }
                    if (reverse_dir != 0) {
                        rot_delta = -rot_delta;
                    }
                    effect_angle += (f32) rot_delta;
                    cos_rot = native::math_cosf((f32) ((f64) rot_delta * *(P<f64> )nm::addr::f64_fx_rot_to_rad));
                    effect_scale = (f32) ((f64) 1.0f * (((f64) cos_rot * *(P<f64> )nm::addr::f64_fx_cos_scale) + *(P<f64> )nm::addr::f64_fx_cos_bias));
                    break;
                case 7:
                    group_count = nm::effect_highest_flag7_group();
                    group_tick = effect_tick + (*P<u8>(def + 3));
                    LIFT_DIV_CHECK(group_tick, group_count);
                    if (LIFT_REM(group_tick, group_count) >= 3) {
                    case 9:
                        scale_d = (f64) 1.0f * scale_factor_b;
                        effect_scale = (f32) scale_d;
                        break;
                    }
                    break;
                }
                // Rebuild the record's matrix with the final angle and scale.
                native::math_gu_position_f((s32) effect_rec, lift_plain(arg0), lift_plain(arg1), lift_plain(effect_angle), lift_plain(effect_scale), world_x, world_y, world_z);
            }
            rec_idx += 1;
            effect_rec += 0xF4;
            rec += 0xF4u;
        } while (rec_idx < nm::effect_record_count());
    }
}

// func_80131860 (step_team_slot)
// Steps a selection cursor from arg0 by arg3 over the team slots, wrapping between -1 and 6
// and skipping arg2 (when non-negative), slot 5, and the unused slots from arg1 up to 4.
s32 impl_step_team_slot(s32 arg0, s32 arg1, s32 arg2, s32 arg3) {
    s32 slot;

    slot = arg0;
    for (;;) {
        slot += arg3;
        if (((u32) ~arg2 >> 0x1F) & (slot == arg2)) {
            continue;
        }
        if (((u32) ~arg2 >> 0x1F) & (slot == 5)) {
            continue;
        }
        if ((slot >= arg1) & (slot < 5)) {
            continue;
        }
        if (slot >= 6) {
            slot = -1;
            continue;
        }
        if (slot < 0) {
            slot = 6;
            continue;
        }
        break;
    }
    return slot;
}

// func_8013697C (fill_extra_slots_with_allies)
// Fills the two extra (run-in) match slots. Each main wrestler's listed ally is used when
// unlocked and not already in the match; with rule bit 0x200 any slot still empty gets a
// random pick: an ally of the opponent by tier (50/30/20%), else anyone from the roster.
void impl_fill_extra_slots_with_allies(void) {
    P<s32> main_star_ptr;
    P<s32> slot_star_out;
    s32 main_star_id;
    s32 tier_pct;
    s32 ally_star_ret;
    s32 slot_free;
    s32 picked_free;
    s32 tier_rand;
    s32 tier_star_ret;
    s32 ally_costume;
    s32 slot_word_off;
    s32 ally_star_id;
    s32 opp_word_off;
    s32 fill_word_off;
    s32 record_off;
    s32 ally_tier;
    s32 picked_costume;
    s32 picked_star;
    s32 tried_tiers;
    s32 ally_idx;
    s32 fill_idx;
    s32 fill_record_off;
    s32 unused_slot_a;
    s32 unused_slot_b;
    P<u16> superstar_out;
    P<u16> fill_star_out;
    P<u8> costume_out;
    P<u8> fill_costume_out;

    ally_idx = 0;
    record_off = 0;
    costume_out = (P<u8> )nm::addr::entrant_costumes_extra_slot;
    superstar_out = (P<u16> )nm::addr::entrant_ids_extra_slot;
    slot_star_out = (P<s32> )nm::addr::match_slot_superstar_2;
    main_star_ptr = (P<s32> )nm::addr::match_slot_superstars;
    *(P<u16> )nm::addr::entrant_ids_extra_slot = 0;
    *(P<u8> )nm::addr::entrant_costumes_extra_slot = 0;
    *(P<s16> )nm::addr::roster_selected_slot_id = 0;
    *(P<s8> )nm::addr::entrant_extra_flag_byte = 0;
    // First choice: each main wrestler's own ally and that ally's costume.
    do {
        ally_star_ret = native::misc_superstar_ability(static_cast<s32>(*main_star_ptr), 0x22);
        ally_star_id = ally_star_ret;
        main_star_id = *main_star_ptr;
        ally_costume = native::misc_superstar_ability(main_star_id, 0x26);
        slot_word_off = ally_idx * 4;
        if ((ally_star_id != 0) && (native::ovl_item_unlock_state(0, (s32) (s16) ally_star_id, 0) & 0xFF)) {
            slot_free = native::wr_superstar_not_in_match_slots(ally_star_id);
            if (slot_free != 0) {
                *slot_star_out = ally_star_id;
                *superstar_out = (u16) ally_star_id;
                (*P<s32>(P<void>(nm::addr::match_slot_costume_2) + (slot_word_off))) = ally_costume;
                *costume_out = (u8) ally_costume;
                (*P<s32>(P<void>(nm::addr::match_slot_controller_2) + (slot_word_off))) = 0;
                native::gta_fill_match_record_from_superstar((s32) *superstar_out, (s32) *costume_out, P<void>(record_off + nm::addr::match_ally_fill_record_base));
            }
        }
        record_off += 0x114;
        costume_out += 1;
        superstar_out += 2;
        slot_star_out += 4;
        ally_idx += 1;
        main_star_ptr += 4;
    } while (ally_idx < 2);
    fill_idx = 0;
    // Run-ins enabled: fill empty slots with weighted random picks.
    if ((s32) nm::match_rules() & 0x200) {
        fill_record_off = 0;
        fill_costume_out = (P<u8> )nm::addr::entrant_costumes_extra_slot;
        fill_star_out = (P<u16> )nm::addr::entrant_ids_extra_slot;
        do {
            if (*fill_star_out == 0) {
                tried_tiers = 0;
                opp_word_off = (fill_idx ^ 1) * 4;
                do {
                    // Roll a tier not tried yet; fall back to a random roster member.
                    for (;;) {
                        tier_rand = native::math_next_random();
                        tier_pct = tier_rand % 100;
                        if ((tier_pct < 0x32) && !(tried_tiers & 1)) {
                            ally_tier = 0;
                            tried_tiers |= 1;
                        } else if ((tier_pct < 0x50) && !(tried_tiers & 2)) {
                            ally_tier = 1;
                            tried_tiers |= 2;
                        } else if ((tier_pct < 0x64) && !(tried_tiers & 4)) {
                            ally_tier = 2;
                            tried_tiers |= 4;
                        } else {
                            ally_tier = 3;
                        }
                        if (ally_tier == 3) {
                            picked_costume = 0;
                            picked_star = nm_arg<s32>(native::roster_ord_to_id(static_cast<s32>(native::math_next_random() % 65)));
                        } else {
                            tier_star_ret = native::misc_superstar_ability((*P<s32>((nm::addr::match_slot_superstars + opp_word_off))), ally_tier + 0x1F);
                            picked_star = tier_star_ret;
                            picked_costume = native::misc_superstar_ability((*P<s32>((nm::addr::match_slot_superstars + opp_word_off))), ally_tier + 0x23);
                        }
                        if (picked_star == 0) {
                            continue;
                        }
                        if (!(native::ovl_item_unlock_state(0, (s32) (s16) picked_star, 0) & 0xFF)) {
                            continue;
                        }
                        break;
                    }
                    picked_free = nm_arg<s32>(native::wr_superstar_not_in_match_slots(picked_star));
                } while (picked_free == 0);
                // Commit the pick to the entrant tables and build its match record.
                fill_word_off = fill_idx * 4;
                *fill_star_out = (u16) picked_star;
                (*P<s32>(P<void>(nm::addr::match_slot_superstar_2) + (fill_word_off))) = (s32) (picked_star & 0xFFFF);
                *fill_costume_out = (u8) picked_costume;
                (*P<s32>(P<void>(nm::addr::match_slot_costume_2) + (fill_word_off))) = (s32) (picked_costume & 0xFF);
                (*P<s32>(P<void>(nm::addr::match_slot_controller_2) + (fill_word_off))) = 0;
                native::gta_fill_match_record_from_superstar((s32) *fill_star_out, (s32) *fill_costume_out, P<void>(fill_record_off + nm::addr::match_ally_fill_record_base));
            }
            fill_record_off += 0x114;
            fill_costume_out += 1;
            fill_idx += 1;
            fill_star_out += 2;
        } while (fill_idx < 2);
    }
}

// func_8013843C (simulate_match_result)
// Invents the result of a match that is not played out (CPU vs CPU): picks the winner, the
// way it ended according to the enabled rules, the match time and random per-slot
// statistics, and flags run-in interference. Always returns 0.
s32 impl_simulate_match_result(void) {
    s32 finish_order[10];
    s32 div60_magic;
    P<s16> stat_a_ptr;
    P<s16> stat_c_ptr;
    P<s16> stat_a_row;
    P<s16> stat_c_row;
    s32 magic_60;
    s32 vote_bucket;
    s32 stat_c_div_hi;
    s32 winner_rand;
    s32 end_menu_ctx;
    s32 menu_ctx;
    s32 draw_rand;
    s32 swap_rand_b;
    s32 fallback_menu_ctx;
    s32 stat_a_rand_ret;
    s32 stat_c_rand_ret;
    s32 slot0_ally;
    s32 slot1_ally;
    s32 swap_idx_b;
    s32 swap_idx_a;
    s32 swap_val_a;
    s32 init_match_type;
    s32 flip_w4;
    s32 flip_w2;
    s32 more_rounds;
    s32 vote_rand;
    s32 is_team_a_vote;
    s32 is_team_b_vote;
    s32 team_a_beats_draw;
    s32 team_b_beats_draw;
    s32 bits_with_co;
    s32 is_multi_or_rumble;
    s32 bits_with_tlimit;
    s32 more_init;
    s32 more_shuffles;
    s32 is_standard_finish;
    s32 cand_finish_off;
    s32 case0_rule_ok;
    s32 bits_case0;
    s32 case1_rule_ok;
    s32 bits_case1;
    s32 case2_rule_ok;
    s32 case3_rules;
    s32 case3_rule_ok;
    s32 case4_rule_ok;
    s32 unused_winner_tmp;
    s32 bits_case4;
    s32 case5_rule_ok;
    s32 bits_case5;
    s32 more_scans;
    s32 limit_secs;
    s32 dur_rand;
    s32 match_mins;
    s32 match_mins_u8;
    s32 more_stat_slots;
    s32 target_rand;
    s32 target_slot_val;
    s32 stat_a_rand;
    s32 stat_a_val;
    s32 stat_b_val;
    s32 stat_c_rand;
    s32 is_three_way;
    s32 more_stat_cols;
    s32 has_run_in_rule;
    s32 slot2_star;
    s32 bits_run_in_a;
    s32 slot3_star;
    s32 bits_run_in_b;
    s32 is_low_winner;
    s32 is_rumble_match;
    s32 flip_w1;
    s32 winner_rand_raw;
    s32 dur_range;
    s32 match_rem_secs;
    s32 winner_idx;
    s32 draw_rand_raw;
    s32 finish_match_type;
    s32 swap_val_b;
    s32 match_secs;
    s32 team_b_wins;
    s32 team_a_wins;
    s32 finish_chosen;
    s32 stat_col;
    s32 round_idx;
    s32 init_idx;
    s32 shuffle_idx;
    s32 scan_idx;
    s32 stat_slot;
    s32 vote_range;
    s32 stat_b_addr;
    s32 draw_votes;
    s32 stat_b_row;
    s32 winner_rand_adj;
    s32 draw_rand_adj;
    s32 finish_flag;
    s32 rule_result_flag;
    s32 fallback_bits;
    s32 time_limit_val;
    s32 count_out_val;
    s32 draw_time_limit;
    s32 draw_count_out;
    s32 case0_time_limit;
    s32 case3_count_out;
    s32 cached_time_limit;
    u32 base_result_bits;
    u32 final_result_bits;
    u32 cur_result_bits;
    u32 cand_finish;
    u32 winner_bit;
    u32 result_bits;
    u32 case23_bits;
    s32 finish_kind_byte;
    s32 limit_mins;

    init_match_type = nm::match_type();
    nm::match_result_bits() = 0;
    is_multi_or_rumble = init_match_type & 0x204;
    team_a_wins = 0;
    // Three- / four-way and Rumble types: pick a winner slot at random.
    if (is_multi_or_rumble != 0) {
        winner_rand = native::math_next_random();
        winner_rand_adj = winner_rand;
        winner_rand_raw = winner_rand_adj;
        if (winner_rand_raw < 0) {
            winner_rand_adj = winner_rand_raw + 3;
        }
        winner_idx = winner_rand_raw - ((winner_rand_adj >> 2) * 4);
        if (winner_idx == 1) {
            winner_bit = 2;
            nm::match_result_bits() = static_cast<s32>(winner_bit);
        } else if (winner_idx == 2) {
            winner_bit = 4;
            nm::match_result_bits() = static_cast<s32>(winner_bit);
        } else if (winner_idx == 0) {
            winner_bit = 8;
            nm::match_result_bits() = static_cast<s32>(nm::consts::MatchResultBits::kWinnerSlot0);
        } else {
            winner_bit = 8;
            nm::match_result_bits() = static_cast<s32>(winner_bit);
        }
        is_three_way = static_cast<s32>(static_cast<u32>(nm::match_type()) & nm::consts::MatchType::kLayout3PicksA);
        // Three-way: also pick which of the other two lost.
        if (is_three_way != 0) {
            cur_result_bits = static_cast<u32>(nm::match_result_bits());
            is_low_winner = cur_result_bits < 3U;
            if (cur_result_bits != 2) {
                if (is_low_winner != 0) {
                    result_bits = nm::consts::MatchResultBits::kWinnerSlotMask;
                    if (cur_result_bits == nm::consts::MatchResultBits::kWinnerSlot0) {
                        flip_w1 = native::math_next_random() & 1;
                        result_bits = 0x20;
                        if (flip_w1 == 0) {
                            result_bits = 0x40;
                        }
                    }
                } else {
                    result_bits = nm::consts::MatchResultBits::kWinnerSlotMask;
                    if (cur_result_bits == 4) {
                        flip_w4 = native::math_next_random() & 1;
                        result_bits = nm::consts::MatchResultBits::kLoserSlot0;
                        if (flip_w4 == 0) {
                            result_bits = 0x20;
                        }
                    }
                }
            } else {
                flip_w2 = native::math_next_random() & 1;
                result_bits = nm::consts::MatchResultBits::kLoserSlot0;
                if (flip_w2 == 0) {
                    result_bits = 0x40;
                }
            }
            nm::match_result_bits() = static_cast<s32>(result_bits);
        }
    } else {
        // Otherwise seven random votes between side A, side B and (when limits allow) a draw.
        team_b_wins = 0;
        draw_votes = 0;
        menu_ctx = native::ovl_menu_context();
        vote_range = 8;
        if ((menu_ctx != 3) && (time_limit_val = nm::time_limit(), vote_range = 0xB, (time_limit_val == 0))) {
            count_out_val = nm::count_out_kind();
            round_idx = 0;
            if (count_out_val == 0) {
                vote_range = 8;
            }
        } else {
            round_idx = 0;
        }
        do {
            vote_rand = native::math_next_random();
            vote_bucket = LIFT_REM(vote_rand, vote_range);
            LIFT_DIV_CHECK(vote_rand, vote_range);
            is_team_a_vote = vote_bucket < 4;
            is_team_b_vote = vote_bucket < 8;
            if (is_team_a_vote != 0) {
                team_a_wins += 1;
            } else if (is_team_b_vote == 0) {
                draw_votes += 1;
            } else {
                team_b_wins += 1;
            }
            round_idx += 1;
            more_rounds = round_idx < 7;
        } while (more_rounds != 0);
        team_a_beats_draw = team_a_wins >= draw_votes;
        result_bits = 0x201;
        if (!((team_a_wins >= team_b_wins) & team_a_beats_draw)) {
            team_b_beats_draw = team_b_wins >= draw_votes;
            result_bits = 0x102;
            if (!((team_b_wins >= team_a_wins) & team_b_beats_draw)) {
                result_bits = 0x1000;
            }
        }
        nm::match_result_bits() = static_cast<s32>(result_bits);
    }
    base_result_bits = static_cast<u32>(nm::match_result_bits());
    // A draw: attribute it to the count-out or the time limit, whichever is enabled.
    if (base_result_bits == 0x1000) {
        draw_rand = native::math_next_random();
        draw_rand_adj = draw_rand;
        draw_rand_raw = draw_rand_adj;
        if (draw_rand_raw < 0) {
            draw_rand_adj = draw_rand_raw + 7;
        }
        if ((s32) ((draw_rand_raw - ((draw_rand_adj >> 3) * 8)) < 4) != 0) {
            draw_time_limit = nm::time_limit();
            if (draw_time_limit == 0) {
                draw_count_out = nm::count_out_kind();
                if (draw_count_out != 0) {
                    bits_with_co = static_cast<s32>(static_cast<u32>(nm::match_result_bits()) | 0x100000u);
                    nm::match_result_bits() = bits_with_co;
                }
            } else {
                bits_with_tlimit = static_cast<s32>(static_cast<u32>(nm::match_result_bits()) | 0x8000u);
                nm::match_result_bits() = bits_with_tlimit;
            }
        } else if ((s32) nm::count_out_kind() != 0) {
            bits_with_co = static_cast<s32>(static_cast<u32>(nm::match_result_bits()) | 0x100000u);
            nm::match_result_bits() = bits_with_co;
        } else {
            cached_time_limit = nm::time_limit();
            if (cached_time_limit != 0) {
                bits_with_tlimit = static_cast<s32>(static_cast<u32>(nm::match_result_bits()) | 0x8000u);
                nm::match_result_bits() = bits_with_tlimit;
            }
        }
    } else {
        // A win: special match types fix the finish; otherwise shuffle the nine finish kinds...
        finish_match_type = nm::match_type();
        finish_flag = 0x40000;
        if ((static_cast<u32>(finish_match_type) & nm::consts::MatchType::kCategoryContext5) != 0u) {
            nm::match_result_bits() = static_cast<s32>(base_result_bits | static_cast<u32>(finish_flag));
        } else if ((static_cast<u32>(finish_match_type) & nm::consts::MatchType::kCategoryContext6) != 0u) {
            finish_flag = 0x01000000;
            nm::match_result_bits() = static_cast<s32>(base_result_bits | static_cast<u32>(finish_flag));
        } else if ((static_cast<u32>(finish_match_type) & nm::consts::MatchType::kLayout2PicksAlt) != 0u) {
            finish_flag = 0x02000000;
            nm::match_result_bits() = static_cast<s32>(base_result_bits | static_cast<u32>(finish_flag));
        } else {
            finish_flag = 0x02000000;
            init_idx = 0;
            do {
                finish_kind_byte = (*P<u8>(P<void>((init_idx) + nm::addr::f64_180_8)));
                finish_order[init_idx] = (s32) finish_kind_byte;
                init_idx += 1;
                more_init = init_idx < 9;
            } while (more_init != 0);
            shuffle_idx = 0;
            for (;;) {
                shuffle_idx += 1;
                swap_idx_a = native::math_next_random() % 9;
                swap_rand_b = native::math_next_random();
                swap_val_a = finish_order[swap_idx_a];
                swap_idx_b = swap_rand_b % 9;
                swap_val_b = finish_order[swap_idx_b];
                finish_order[swap_idx_a] = swap_val_b;
                finish_order[swap_idx_b] = swap_val_a;
                more_shuffles = shuffle_idx < 9;
                if (more_shuffles != 0) {
                    continue;
                }
                break;
            }
            // ...and take the first one the current rules allow.
            finish_order[9] = 6;
            finish_chosen = 0;
            scan_idx = 0;
            for (;;) {
                cand_finish = static_cast<u32>(finish_order[scan_idx]);
                is_standard_finish = cand_finish < 6U;
                cand_finish_off = cand_finish * 4;
                if (is_standard_finish != 0) {
                    switch (cand_finish) {
                    case 0:
                        case0_time_limit = nm::time_limit();
                        if (case0_time_limit != 0) {
                            case0_rule_ok = (s32) nm::match_rules() & 0x20000;
                            if (case0_rule_ok != 0) {
                                bits_case0 = static_cast<s32>(static_cast<u32>(nm::match_result_bits()) | 0x800u);
                                nm::match_result_bits() = bits_case0;
                                finish_chosen = -1;
                            }
                        }
                        break;
                    case 1:
                        case1_rule_ok = (s32) nm::match_rules() & 0x10;
                        if (case1_rule_ok != 0) {
                            bits_case1 = static_cast<s32>(static_cast<u32>(nm::match_result_bits()) | 0x2000u);
                            nm::match_result_bits() = bits_case1;
                            finish_chosen = -1;
                        }
                        break;
                    case 2:
                        case2_rule_ok = (s32) nm::match_rules() & 0x1001;
                        rule_result_flag = 0x10000;
                        if (case2_rule_ok != 0) {
                            case23_bits = static_cast<u32>(nm::match_result_bits());
                            finish_chosen = -1;
                            nm::match_result_bits() = static_cast<s32>(case23_bits | static_cast<u32>(rule_result_flag));
                        } else {
                        }
                        break;
                    case 3:
                        case3_count_out = nm::count_out_kind();
                        if ((case3_count_out != 0) || (case3_rules = nm::match_rules(), case3_rule_ok = static_cast<s32>(static_cast<u32>(case3_rules) & nm::consts::MatchRules::kBit400), (case3_rule_ok != 0))) {
                            case23_bits = static_cast<u32>(nm::match_result_bits());
                            finish_chosen = -1;
                            rule_result_flag = 0x80000;
                            nm::match_result_bits() = static_cast<s32>(case23_bits | static_cast<u32>(rule_result_flag));
                            break;
                        }
                        break;
                    case 4:
                        case4_rule_ok = (s32) nm::match_rules() & 0x20;
                        if (case4_rule_ok != 0) {
                            bits_case4 = static_cast<s32>(static_cast<u32>(nm::match_result_bits()) | 0x4000u);
                            nm::match_result_bits() = bits_case4;
                            finish_chosen = -1;
                        }
                        break;
                    case 5:
                        case5_rule_ok = (s32) nm::match_rules() & 0x2000;
                        if (case5_rule_ok != 0) {
                            bits_case5 = static_cast<s32>(static_cast<u32>(nm::match_result_bits()) | 0x20000u);
                            nm::match_result_bits() = bits_case5;
                            finish_chosen = -1;
                        }
                        break;
                    }
                } else {
                    fallback_menu_ctx = native::ovl_menu_context();
                    if (fallback_menu_ctx != 3) {
                        fallback_bits = 0x1000;
                    } else {
                        fallback_bits = static_cast<s32>(static_cast<u32>(nm::match_result_bits()) | 0x800u);
                    }
                    nm::match_result_bits() = fallback_bits;
                    finish_chosen = -1;
                }
                if (finish_chosen == 0) {
                    scan_idx += 1;
                    more_scans = scan_idx < 0xA;
                    if (more_scans != 0) {
                        continue;
                    }
                }
                break;
            }
        }
    }
    // Match length: the full time limit for time-outs, otherwise random within it.
    cached_time_limit = nm::time_limit();
    limit_mins = (*P<u8>(P<void>(nm::addr::time_limit_minutes + static_cast<u32>(cached_time_limit))));
    limit_secs = limit_mins * 0x3C;
    if (static_cast<u32>(nm::match_result_bits()) & 0x8800u) {
        match_secs = limit_secs;
    } else {
        dur_rand = native::math_next_random();
        dur_range = limit_secs - 0x3C;
        LIFT_DIV_CHECK(dur_rand, dur_range);
        match_secs = LIFT_REM(dur_rand, dur_range) + 0x3C;
    }
    stat_slot = 0;
    stat_c_row = (P<s16> )nm::addr::sim_match_stat_c_table;
    stat_b_row = nm::addr::sim_match_stat_b_table;
    final_result_bits = static_cast<u32>(nm::match_result_bits());
    stat_a_row = (P<s16> )nm::addr::sim_match_stat_a_table;
    nm::result_entry() = 1;
    div60_magic = 0x88888889;
    nm::ref<s16>(nm::addr::result_finish_move) = -1;
    nm::ref<u32>(nm::addr::match_result_entry_bits) = final_result_bits;
    match_mins = match_secs / 60;
    match_rem_secs = match_secs % 60;
    nm::ref<s8>(nm::addr::last_match_minutes) = (s8) match_mins;
    match_mins_u8 = match_mins & 0xFF;
    nm::last_match_seconds() = (s8) match_rem_secs;
    nm::result_time_minutes() = (s16) match_mins_u8;
    nm::result_time_seconds() = match_rem_secs & 0xFF;
    // Random target and statistics for each of the four slots.
    do {
        stat_col = 0;
        target_rand = native::math_next_random();
        stat_c_ptr = stat_c_row;
        stat_b_addr = stat_b_row;
        stat_a_ptr = stat_a_row;
        target_slot_val = target_rand % 255;
        (*P<s8>(P<void>(nm::addr::match_end_target_slots) + (stat_slot))) = (s8) target_slot_val;
        do {
            stat_col += 1;
            stat_a_rand_ret = native::math_next_random();
            stat_a_rand = stat_a_rand_ret;
            magic_60 = div60_magic;
            stat_a_val = stat_a_rand - ((((s32) (MULT_HI(stat_a_rand, magic_60) + stat_a_rand) >> 5) - (stat_a_rand >> 0x1F)) * 0x3C);
            *stat_a_ptr = (s16) stat_a_val;
            stat_b_val = native::math_next_random() % 10;
            (*P<s16>(stat_b_addr)) = (s16) stat_b_val;
            stat_c_rand_ret = native::math_next_random();
            stat_c_rand = stat_c_rand_ret;
            stat_c_div_hi = MULT_HI(stat_c_rand, 0x66666667);
            stat_a_ptr += 2;
            stat_b_addr += 2;
            *stat_c_ptr = (s16) (stat_c_rand - (((stat_c_div_hi >> 2) - (stat_c_rand >> 0x1F)) * 0xA));
            more_stat_cols = stat_col < 4;
            stat_c_ptr += 2;
        } while (more_stat_cols != 0);
        stat_c_row += 8;
        stat_b_row += 8;
        stat_slot += 1;
        more_stat_slots = stat_slot < 4;
        stat_a_row += 8;
    } while (more_stat_slots != 0);
    // Run-ins: flag interference when an extra slot holds someone other than the ally.
    has_run_in_rule = (s32) nm::match_rules() & 0x200;
    if (has_run_in_rule != 0) {
        slot2_star = nm::match_slot_superstar_2();
        if (slot2_star != 0) {
            slot0_ally = native::misc_superstar_ability(nm::match_slot_superstars(), 0x1F);
            if (nm::match_slot_superstar_2() != slot0_ally) {
                bits_run_in_a = static_cast<s32>(static_cast<u32>(nm::match_result_bits()) | 0x10000000u);
                nm::match_result_bits() = bits_run_in_a;
            }
        }
        slot3_star = nm::match_slot_superstar_3();
        if (slot3_star != 0) {
            slot1_ally = native::misc_superstar_ability(nm::match_slot_superstar_1(), 0x1F);
            if (nm::match_slot_superstar_3() != slot1_ally) {
                bits_run_in_b = static_cast<s32>(static_cast<u32>(nm::match_result_bits()) | 0x08000000u);
                nm::match_result_bits() = bits_run_in_b;
            }
        }
    }
    is_rumble_match = static_cast<s32>(static_cast<u32>(nm::match_type()) & nm::consts::MatchType::kRoyalRumble);
    if (is_rumble_match != 0) {
        native::gwm_set_up_rumble_slots();
    }
    end_menu_ctx = native::ovl_menu_context();
    return 0;
}

// func_80140694 (give_wrestler_object)
// Puts an object in a wrestler's hands. Flag 8 re-attaches the ladder he already
// references; flag 4 uses his own signature object; otherwise his favourite object or a
// random unlocked weapon is created at his grab point. Returns 1 if he now holds one.
s32 impl_give_wrestler_object(P<void> arg0, s32 arg1) {
    s8 weapon_pool[0x50] = {};
    s32 holder_slot_a;
    s32 holder_slot_b;
    s32 hand_z;
    s32 sec_weapon_roll;
    s32 is_unlocked;
    s32 pool_rand_ret;
    s32 free_obj_ret;
    s32 held_obj_idx_a;
    s32 hand_x;
    s32 held_obj_idx_b;
    s32 held_obj_idx_c;
    s32 held_obj_idx_e;
    s32 held_obj_idx_f;
    s32 held_obj_kind;
    s32 pool_rand;
    s32 obj_idx;
    s32 held_obj_idx_d;
    s32 new_obj_flags;
    s32 obj_off;
    s32 hand_y;
    s32 tbl_idx;
    s32 pool_count;
    s32 fav_weapon_idx;
    s32 weapon_kind;
    s32 cand_weapon;
    s32 cur_obj_flags;
    s32 wrestler_obj_flags;
    s32 kind_flag_bit;
    P<void> obj_ptr;

    // Flag 8: claim the existing ladder and set the matching held flags.
    if (arg1 & 8) {
        held_obj_idx_a = (nm::view::WrestlerView(arg0).ladder());
        holder_slot_a = (nm::view::WrestlerView(arg0).slot());
        nm::view::MatchObjectView(nm::addr::match_objects + static_cast<u32>(held_obj_idx_a * 0xB4)).held_by() = (s32) holder_slot_a;
        held_obj_idx_b = (nm::view::WrestlerView(arg0).ladder());
        holder_slot_b = (nm::view::WrestlerView(arg0).slot());
        nm::view::MatchObjectView(nm::addr::match_objects + static_cast<u32>(held_obj_idx_b * 0xB4)).last_holder() = (s32) holder_slot_b;
        held_obj_idx_c = (nm::view::WrestlerView(arg0).ladder());
        nm::view::MatchObjectView(nm::addr::match_objects + static_cast<u32>(held_obj_idx_c * 0xB4)).flags() = 0u;
        held_obj_idx_d = (nm::view::WrestlerView(arg0).ladder());
        nm::view::MatchObjectView(nm::addr::match_objects + static_cast<u32>(held_obj_idx_d * 0xB4)).climber_side_0() = -1;
        held_obj_idx_e = (nm::view::WrestlerView(arg0).ladder());
        nm::view::MatchObjectView(nm::addr::match_objects + static_cast<u32>(held_obj_idx_e * 0xB4)).climber_side_1() = -1;
        held_obj_idx_f = (nm::view::WrestlerView(arg0).ladder());
        held_obj_kind = nm::view::MatchObjectView(nm::addr::match_objects + static_cast<u32>(held_obj_idx_f * 0xB4)).kind();
        wrestler_obj_flags = (nm::view::WrestlerView(arg0).held_flags());
        new_obj_flags = wrestler_obj_flags | (*P<u8>(P<void>(nm::addr::object_kind_wrestler_flags + static_cast<u32>(held_obj_kind))));
        nm::view::WrestlerView(arg0).held_flags() = (u8) new_obj_flags;
        return 1;
    }
    // Decide the weapon kind and non-destructive variant: own object, favourite, or an enabled random weapon.
    s32 chosen_entry_idx = -1;
    const u32 cur_mflags = static_cast<u32>(nm::match_flags());
    if (arg1 & 4) {
        fav_weapon_idx = (static_cast<s8>(nm::view::MatchInfoView(nm::view::WrestlerView(arg0).match_info()).own_object_kind()));
        if (fav_weapon_idx == 0) {
            return 0;
        }
        const s32 own_kind = (*P<s8>(P<void>(nm::addr::favorite_weapon_kinds + static_cast<u32>(fav_weapon_idx))));
        if (!native::weapons_pick_for_kind(own_kind, cur_mflags, weapon_kind, chosen_entry_idx)) {
            if (!native::weapons_pick_random(cur_mflags, weapon_kind, chosen_entry_idx)) {
                return 0;
            }
        }
    } else {
        tbl_idx = 0;
        bool picked = false;
        if (((static_cast<s8>(nm::view::MatchInfoView(nm::view::WrestlerView(arg0).match_info()).favourite_object_kind())) != 0) && (sec_weapon_roll = native::core_chance_in_1000(0x320), tbl_idx = 0, (sec_weapon_roll != 0))) {
            const s32 fav_kind = (static_cast<s8>(nm::view::MatchInfoView(nm::view::WrestlerView(arg0).match_info()).favourite_object_kind())) - 1;
            picked = native::weapons_pick_for_kind(fav_kind, cur_mflags, weapon_kind, chosen_entry_idx);
        }
        if (!picked) {
            if (!native::weapons_pick_random(cur_mflags, weapon_kind, chosen_entry_idx)) {
                return 0;
            }
        }
    }
    // Allocate a match object, place it at the grab point and mark the wrestler as armed.
    free_obj_ret = native::tfs_find_free_match_object();
    obj_idx = free_obj_ret;
    if (obj_idx != -1) {
        native::weapons_set_slot(obj_idx, chosen_entry_idx);
        nm::view::WrestlerView(arg0).ladder() = obj_idx;
        obj_off = obj_idx * 0xB4;
        obj_ptr = obj_off + nm::addr::match_objects;
        nm::view::MatchObjectView(obj_ptr).holder() = (s32) weapon_kind;
        nm::view::MatchObjectView(obj_ptr).held_by() = (s32) (nm::view::WrestlerView(arg0).slot());
        nm::view::MatchObjectView(obj_ptr).last_holder() = (s32) (nm::view::WrestlerView(arg0).slot());
        hand_x = (nm::view::WrestlerView(arg0).grab_point_x());
        hand_y = (nm::view::WrestlerView(arg0).grab_point_y());
        hand_z = (nm::view::WrestlerView(arg0).grab_point_z());
        nm::view::MatchObjectView(obj_ptr).x_i() = hand_x;
        nm::view::MatchObjectView(obj_ptr).y_i() = hand_y;
        nm::view::MatchObjectView(obj_ptr).z_i() = hand_z;
        cur_obj_flags = (nm::view::WrestlerView(arg0).held_flags());
        kind_flag_bit = (*P<u8>(P<void>((s32) (weapon_kind + 0x80150000)) + (-0x2080)));
        nm::view::WrestlerView(arg0).held_flags() = (u8) (cur_obj_flags | kind_flag_bit);
        if (!(arg1 & 2)) {
            return 1;
        }
        nm::view::MatchObjectView(obj_ptr).kind() = nm::view::MatchObjectView(obj_ptr).holder();
        return 1;
    }
    return 0;
}

// func_80142CB4 (list_objects_by_distance)
// Lists the loose match objects (present, on the floor, not flagged 0x4000) with their
// ground distance from the position at arg0 into arg1 as {index, distance} pairs, sorted
// nearest first and padded with -1 up to eight entries.
void impl_list_objects_by_distance(s32 arg0, P<void> arg1) {
    f32 outer_dist;
    f32 inner_dist;
    f32 outer_dist_cur;
    P<s32> clear_ptr;
    s32 sort_limit;
    s32 inner_obj_id;
    s32 inner_idx;
    s32 clear_idx;
    s32 obj_idx;
    s32 outer_idx;
    s32 obj_count;
    s32 obj_flags;
    P<void> inner_entry;
    P<void> obj_ptr;
    P<void> out_entry;
    P<void> outer_entry;

    // Mark all eight output entries empty.
    clear_idx = 7;
    clear_ptr = arg1 + 0x38;
    do {
        *clear_ptr = -1;
        clear_idx -= 1;
        clear_ptr -= 8;
    } while (clear_idx >= 0);
    obj_count = 0;
    obj_idx = 0;
    obj_ptr = (P<void> )nm::addr::match_objects;
    out_entry = arg1;
    // Collect candidate objects with their distances.
    do {
        if ((nm::view::MatchObjectView(obj_ptr).kind()) != -1) {
            obj_flags = (nm::view::MatchObjectView(obj_ptr).flags());
            if ((obj_flags & 4) && !(obj_flags & 0x4000)) {
                (*P<s32>(out_entry)) = obj_idx;
                (*P<f32>(P<void>(out_entry) + 4)) = native::math_distance_xz(arg0, (s32) (obj_ptr + 0x44));
                out_entry += 8;
                obj_count += 1;
            }
        }
        obj_idx += 1;
        obj_ptr += 0xB4;
    } while (obj_idx < 7);
    // Selection sort by distance.
    sort_limit = obj_count - 1;
    outer_idx = 0;
    if (sort_limit > 0) {
        outer_entry = arg1;
        do {
            inner_idx = outer_idx + 1;
            if (inner_idx < obj_count) {
                inner_entry = (inner_idx * 8) + arg1;
                do {
                    outer_dist = (*P<f32>(P<void>(outer_entry) + 4));
                    inner_idx += 1;
                    if ((f32) (*P<f32>(P<void>(inner_entry) + 4)) < outer_dist) {
                        inner_obj_id = (*P<s32>(inner_entry));
                        inner_dist = (*P<f32>(P<void>(inner_entry) + 4));
                        outer_dist_cur = (*P<f32>(P<void>(outer_entry) + 4));
                        (*P<s32>(inner_entry)) = (s32) (*P<s32>(outer_entry));
                        (*P<s32>(P<void>(inner_entry) + 4)) = __builtin_bit_cast(s32, lift_plain(outer_dist_cur));
                        (*P<s32>(outer_entry)) = inner_obj_id;
                        (*P<s32>(P<void>(outer_entry) + 4)) = __builtin_bit_cast(s32, lift_plain(inner_dist));
                    }
                    inner_entry += 8;
                } while (inner_idx < obj_count);
            }
            outer_idx += 1;
            outer_entry += 8;
        } while (outer_idx < sort_limit);
    }
}

}  // namespace

namespace native {

// Public entry for impl_unpack_moveset_slots.
void rom_unpack_moveset_slots(s32 moves, s32 slots, P<s16> kind) {
    impl_unpack_moveset_slots(moves, slots, kind);
}

// Host-source overload of rom_unpack_moveset_slots.
void rom_unpack_moveset_slots_host(const u8* moves, s32 slots, P<s16> kind) {
    impl_unpack_moveset_slots_with(slots, kind, [&](s32 count, s32 go) -> u64 {
        return native::mem_read_bits_msb_first_host(go ? moves : nullptr, count, go);
    });
}


// Public entry for impl_pull_ropes_to_holders.
void rom_pull_ropes_to_holders(void) {
    impl_pull_ropes_to_holders();
}

// Public entry for impl_init_sound_driver.
void rom_init_sound_driver_host(const nm::SoundDriverConfigHost& cfg) {
    impl_init_sound_driver_host(cfg);
}

void rom_init_sound_driver(P<void> arg0) {
    impl_init_sound_driver(arg0);
}

// Public entry for impl_find_channel_for_track.
s32 rom_find_channel_for_track(P<void> arg0, s32 arg1) {
    return impl_find_channel_for_track(arg0, arg1);
}

// Public entry for impl_vi_manager_thread.
void rom_vi_manager_thread(P<void> arg0) {
    impl_vi_manager_thread(arg0);
}

// Public entry for impl_note_match_end_reason.
void rom_note_match_end_reason(s32 arg0) {
    impl_note_match_end_reason(arg0);
}

// Public entry for impl_update_match_camera.
void rom_update_match_camera(s32 arg0) {
    impl_update_match_camera(arg0);
}

// Public entry for impl_wrap_radians.
f32 rom_wrap_radians(f32 arg0) {
    return impl_wrap_radians(arg0);
}

// Public entry for impl_measure_move_reach_step.
s32 rom_measure_move_reach_step(s32 slot) {
    return impl_measure_move_reach_step(slot);
}


// Public entry for the lying-target attack chooser.
void rom_ai_choose_attack_kind_at_lying_target(void) {
    impl_ai_choose_attack_kind_at_lying_target_direct();
}
// Second public name for the same lying-target attack chooser.
void rom_ai_choose_attack_kind_at_lying_target_direct(void) {
    impl_ai_choose_attack_kind_at_lying_target_direct();
}

// Public entry for impl_ai_pick_taunt_stick_direction.
void rom_ai_pick_taunt_stick_direction(void) {
    impl_ai_pick_taunt_stick_direction();
}

// Public entry for impl_directions_to_men_along_side.
s32 rom_directions_to_men_along_side(P<void> arg0, P<void> arg1) {
    return impl_directions_to_men_along_side(arg0, arg1);
}

// Public entry for impl_place_effect_records.
void rom_place_effect_records(f32 arg0, f32 arg1, f32 arg2) {
    impl_place_effect_records(arg0, arg1, arg2);
}

// Public entry for impl_step_team_slot.
s32 rom_step_team_slot(s32 arg0, s32 arg1, s32 arg2, s32 arg3) {
    return impl_step_team_slot(arg0, arg1, arg2, arg3);
}

// Public entry for impl_fill_extra_slots_with_allies.
void rom_fill_extra_slots_with_allies(void) {
    impl_fill_extra_slots_with_allies();
}

// Public entry for impl_simulate_match_result.
s32 rom_simulate_match_result(void) {
    return impl_simulate_match_result();
}

// Public entry for impl_give_wrestler_object.
s32 rom_give_wrestler_object(P<void> arg0, s32 arg1) {
    return impl_give_wrestler_object(arg0, arg1);
}

// Public entry for impl_list_objects_by_distance.
void rom_list_objects_by_distance(s32 arg0, P<void> arg1) {
    impl_list_objects_by_distance(arg0, arg1);
}

// Host-buffer variant of list_objects_by_distance (no RDRAM scratch buffer needed).
void rom_list_objects_by_distance_native(s32 pos_addr, nm::ObjectDistanceEntry out[8]) {
    for (s32 i = 0; i < 8; ++i) {
        out[i].index = -1;
        out[i].distance = 0.0f;
    }
    s32 obj_count = 0;
    P<void> obj_ptr = static_cast<P<void>>(nm::addr::match_objects);
    for (s32 obj_idx = 0; obj_idx < 7; ++obj_idx, obj_ptr += 0xB4) {
        if (nm::view::MatchObjectView(obj_ptr).kind() != -1) {
            s32 obj_flags = nm::view::MatchObjectView(obj_ptr).flags();
            if ((obj_flags & 4) && !(obj_flags & 0x4000)) {
                out[obj_count].index = obj_idx;
                out[obj_count].distance = native::math_distance_xz(pos_addr, static_cast<s32>((obj_ptr + 0x44).a));
                obj_count += 1;
            }
        }
    }
    for (s32 outer = 0; outer < obj_count - 1; ++outer) {
        for (s32 inner = outer + 1; inner < obj_count; ++inner) {
            if (out[inner].distance < out[outer].distance) {
                nm::ObjectDistanceEntry tmp = out[inner];
                out[inner] = out[outer];
                out[outer] = tmp;
            }
        }
    }
}

}  // namespace native
