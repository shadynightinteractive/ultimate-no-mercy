// native_rom_hook_orig_core.cpp -- Clean native C++ implementations of the core
// original game routines wrapped by native hooks and overrides (Wave 1, blocks 01-20).

#include <cstdint>
#include "lift_call.h"
#include "lifted_overrides.h"
#include "native_rom_direct.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "nm_globals.h"
#include "nm_constants.h"
#include "native_direct_call.h"
#include "nm_libultra.h"

namespace native {

void ssd_read_ability_fields_native_host(nm::AbilityProfile& out, const u8* packed);
void rom_unpack_moveset_slots_host(const u8* moves, s32 slots, P<s16> kind);
u64 mem_read_bits_msb_first_host(const u8* buffer, s32 count, s32 go);

namespace {

// Typed view over a 0x24-byte unpacked move record in the per-slot table or shared record buffer.
struct MoveRecordSlotView : nm::view::MoveRecordView {
    explicit constexpr MoveRecordSlotView(u32 addr) : nm::view::MoveRecordView(addr) {}
    static constexpr u32 kStride = 0x24u;
    template <class I>
    constexpr MoveRecordSlotView operator[](I idx) const {
        return MoveRecordSlotView(a + static_cast<u32>(idx) * kStride);
    }
    Ref<s16> header_word(s32 idx) const { return at<s16>(idx * 2); }
    Ref<s8> param_byte(s32 offset) const { return at<s8>(offset); }
    Ref<s32> raw_word(s32 idx) const { return at<s32>(idx * 4); }
    void clear() const {
        for (s32 i = 0; i < 3; ++i) {
            header_word(i) = 0;
        }
        for (s32 off = 0x06; off <= 0x1A; ++off) {
            param_byte(off) = 0;
        }
        flags() = 0;
    }
    void copy_from(MoveRecordSlotView src) const {
        for (s32 i = 0; i < 9; ++i) {
            raw_word(i) = src.raw_word(i);
        }
    }
};

// Typed view over a 10-byte packed moveset slot-list entry (target slot plus four choice table IDs).
struct MovesetSlotListEntryView : nm::view::ViewBase {
    using ViewBase::ViewBase;
    static constexpr u32 kStride = 0xAu;
    template <class I>
    constexpr MovesetSlotListEntryView operator[](I idx) const {
        return MovesetSlotListEntryView(a + static_cast<u32>(idx) * kStride);
    }
    Ref<s16> move_slot() const { return at<s16>(0x00); }
    Ref<s16> choice_table_id(s32 idx) const { return at<s16>(0x02 + idx * 2); }
};

// Typed view over a 6-byte fixed moveset entry (target slot, choice table ID, entry index).
struct MovesetFixedEntryView : nm::view::ViewBase {
    using ViewBase::ViewBase;
    static constexpr u32 kStride = 0x6u;
    template <class I>
    constexpr MovesetFixedEntryView operator[](I idx) const {
        return MovesetFixedEntryView(a + static_cast<u32>(idx) * kStride);
    }
    Ref<s16> move_slot() const { return at<s16>(0x00); }
    Ref<s16> table_id() const { return at<s16>(0x02); }
    Ref<s16> entry_index() const { return at<s16>(0x04); }
};

// Typed view over a 6-byte derived moveset entry (source slot, target slot or negative count, move ID delta).
struct MovesetDerivedEntryView : nm::view::ViewBase {
    using ViewBase::ViewBase;
    static constexpr u32 kStride = 0x6u;
    template <class I>
    constexpr MovesetDerivedEntryView operator[](I idx) const {
        return MovesetDerivedEntryView(a + static_cast<u32>(idx) * kStride);
    }
    Ref<s16> source_slot() const { return at<s16>(0x00); }
    Ref<s16> target_slot() const { return at<s16>(0x02); }
    Ref<s16> move_id_delta() const { return at<s16>(0x04); }
};

// Typed view over an 8-byte moveset ability-bit entry (slot index at +0x00, bit mask at +0x04).
struct MovesetAbilityBitEntryView : nm::view::ViewBase {
    using ViewBase::ViewBase;
    static constexpr u32 kStride = 0x8u;
    template <class I>
    constexpr MovesetAbilityBitEntryView operator[](I idx) const {
        return MovesetAbilityBitEntryView(a + static_cast<u32>(idx) * kStride);
    }
    Ref<s16> move_slot() const { return at<s16>(0x00); }
    Ref<s32> bit_mask() const { return at<s32>(0x04); }
};

// Converts a decoded AbilityProfile into the 55-entry editor table at `out` (mirrors gce_unpack_abilities).
void unpack_abilities_from_profile(const nm::AbilityProfile& ab, P<u16> out) {
    for (s32 i = 0; i < 0x37; ++i) {
        out[i] = 0u;
    }
    const s32 flag_bits = static_cast<s32>(ab.flags);
    P<u16> out_at = out;
    for (s32 idx = 0; idx < 0x37; ++idx) {
        switch (idx) {
        case 0x0:
            if ((flag_bits & 1) != 0) *out_at = 0u;
            if ((flag_bits & 2) != 0) *out_at = 1u;
            break;
        case 0x1:
            if ((flag_bits & 8) != 0) *out_at = 0u;
            if ((flag_bits & 0x20) != 0) *out_at = 1u;
            if ((flag_bits & 0x10) != 0) *out_at = 2u;
            if ((flag_bits & 0x80) != 0) *out_at = 3u;
            if ((flag_bits & 0x200) != 0) *out_at = 4u;
            break;
        case 0x2:
            if ((flag_bits & 0x400) != 0) *out_at = 0u;
            if ((flag_bits & 0x800) != 0) *out_at = 1u;
            if ((flag_bits & 0x1000) != 0) *out_at = 2u;
            break;
        case 0x3: *out_at = static_cast<u16>(static_cast<s32>(ab.bytes[0x00]) - 1); break;
        case 0x4: *out_at = static_cast<u16>(static_cast<s32>(ab.bytes[0x01])); break;
        case 0x5: *out_at = ((flag_bits & 0x2000) != 0) ? 0u : 1u; break;
        case 0x6: *out_at = 0u; break;
        case 0x7: *out_at = static_cast<u16>(static_cast<s32>(ab.bytes[0x16])); break;
        case 0x8:
            if ((flag_bits & 0xF8000) != 0) {
                if ((flag_bits & 0x8000) != 0) *out_at = 1u;
                if ((flag_bits & 0x10000) != 0) *out_at = 2u;
                if ((flag_bits & 0x20000) != 0) *out_at = 3u;
                if ((flag_bits & 0x40000) != 0) *out_at = 4u;
                if ((flag_bits & 0x80000) != 0) *out_at = 5u;
            } else {
                *out_at = 0u;
            }
            break;
        case 0x9:
            if ((flag_bits & 0x700000) != 0) {
                if ((flag_bits & 0x100000) != 0) *out_at = 0u;
                if ((flag_bits & 0x200000) != 0) *out_at = 1u;
                if ((flag_bits & 0x400000) != 0) *out_at = 2u;
            } else {
                *out_at = 3u;
            }
            break;
        case 0xA: *out_at = static_cast<u16>(static_cast<s32>(ab.bytes[0x17])); break;
        case 0xB: {
            const s8 val = ab.bytes[0x03];
            if (val == 2) *out_at = 0u;
            else if (val == 4) *out_at = 1u;
            else if (val == 6) *out_at = 2u;
            break;
        }
        case 0xC: {
            const s8 val = ab.bytes[0x02];
            if (val == 1) *out_at = 0u;
            else if (val == 2) *out_at = 1u;
            else if (val == 3) *out_at = 2u;
            else if (val == 0) *out_at = 3u;
            break;
        }
        case 0xD: *out_at = static_cast<u16>(static_cast<s32>(ab.bytes[0x05])); break;
        case 0xE: *out_at = static_cast<u16>(static_cast<s32>(ab.bytes[0x07]) - 1); break;
        case 0xF:
            if ((flag_bits & 0x800000) != 0) *out_at = 0u;
            if ((flag_bits & 0x01000000) != 0) *out_at = 1u;
            break;
        case 0x10:
            if ((flag_bits & 0x02000000) != 0) *out_at = 0u;
            if ((flag_bits & 0x04000000) != 0) *out_at = 1u;
            break;
        case 0x11: *out_at = static_cast<u16>(static_cast<s32>(ab.bytes[0x14])); break;
        case 0x12: *out_at = static_cast<u16>(static_cast<s32>(ab.bytes[0x06])); break;
        case 0x13: *out_at = static_cast<u16>(static_cast<s32>(ab.bytes[0x09])); break;
        case 0x14: *out_at = static_cast<u16>(static_cast<s32>(ab.bytes[0x08])); break;
        case 0x15: *out_at = static_cast<u16>(static_cast<s32>(ab.bytes[0x0A])); break;
        case 0x16: *out_at = static_cast<u16>(static_cast<s32>(ab.bytes[0x0B])); break;
        case 0x17: *out_at = static_cast<u16>(static_cast<s32>(ab.bytes[0x0C])); break;
        case 0x18: *out_at = static_cast<u16>(static_cast<s32>(ab.bytes[0x0D])); break;
        case 0x19: *out_at = static_cast<u16>(static_cast<s32>(ab.bytes[0x0E])); break;
        case 0x1A: *out_at = static_cast<u16>(static_cast<s32>(ab.bytes[0x0F])); break;
        case 0x1B: *out_at = static_cast<u16>(static_cast<s32>(ab.bytes[0x10])); break;
        case 0x1C: *out_at = static_cast<u16>(static_cast<s32>(ab.bytes[0x11])); break;
        case 0x1D: *out_at = static_cast<u16>(static_cast<s32>(ab.bytes[0x12])); break;
        case 0x1E: *out_at = static_cast<u16>(static_cast<s32>(ab.bytes[0x13])); break;
        case 0x1F: *out_at = static_cast<u16>(ab.ai_word[0]); break;
        case 0x20: *out_at = static_cast<u16>(ab.ai_word[1]); break;
        case 0x21: *out_at = static_cast<u16>(ab.ai_word[2]); break;
        case 0x22: *out_at = static_cast<u16>(ab.ai_word[3]); break;
        case 0x23: *out_at = static_cast<u16>(static_cast<u8>(ab.ai_byte[0])); break;
        case 0x24: *out_at = static_cast<u16>(static_cast<u8>(ab.ai_byte[1])); break;
        case 0x25: *out_at = static_cast<u16>(static_cast<u8>(ab.ai_byte[2])); break;
        case 0x26: *out_at = static_cast<u16>(static_cast<u8>(ab.ai_byte[3])); break;
        case 0x27: *out_at = ((flag_bits & 0x08000000) != 0) ? 0u : 1u; break;
        case 0x28: *out_at = static_cast<u16>(static_cast<s32>(ab.bytes[0x15])); break;
        case 0x29: *out_at = static_cast<u16>(static_cast<u8>(ab.extra_byte)); break;
        case 0x2A: *out_at = static_cast<u16>(static_cast<s32>(ab.bytes[0x18])); break;
        case 0x2B: *out_at = static_cast<u16>(static_cast<s32>(ab.bytes[0x19])); break;
        case 0x2C: *out_at = static_cast<u16>(static_cast<s32>(ab.bytes[0x1A])); break;
        case 0x2D: *out_at = static_cast<u16>(ab.move_word_0); break;
        case 0x2E: *out_at = static_cast<u16>(static_cast<s32>(ab.param_1e)); break;
        case 0x2F: *out_at = static_cast<u16>(static_cast<s32>(ab.param_1f)); break;
        case 0x30: *out_at = static_cast<u16>(ab.move_word_1); break;
        case 0x31: *out_at = static_cast<u16>(static_cast<s32>(ab.param_22)); break;
        case 0x32: *out_at = static_cast<u16>(static_cast<s32>(ab.param_23)); break;
        case 0x33: *out_at = static_cast<u16>(static_cast<s32>(ab.param_24)); break;
        case 0x34: *out_at = static_cast<u16>(static_cast<s32>(ab.param_25)); break;
        case 0x35: *out_at = static_cast<u16>(static_cast<s32>(ab.param_26)); break;
        case 0x36: *out_at = static_cast<u16>(static_cast<s32>(ab.param_27)); break;
        default: break;
        }
        out_at += 2;
    }
}

// Resolves the six-man engine's active wrestler bitmask for match camera framing.
// Certain match states (flagged in match_flags) fall back to the caller's 16-bit mask;
// otherwise chooses between the full in-play set and the in-view subset, defaulting to
// all slots (-1) when the chosen set is empty.
s32 select_camera_framing_mask(s32 fallback_mask) {
    const s32 match_flags = nm::match_flags();
    if ((match_flags & 0x01C82000) != 0) {
        return fallback_mask;
    }
    const bool use_wide_set =
        ((static_cast<u32>(match_flags) & nm::consts::MatchFlags::kEntrantRotation) != 0u) ||
        ((static_cast<u32>(static_cast<s32>(nm::match_rules())) & nm::consts::MatchRules::kRule100000) != 0u);
    const s32 framing_set = use_wide_set ? nm::rw_cam_play() : nm::rw_cam_view();
    return (framing_set != 0) ? framing_set : -1;
}

}  // namespace

// Returns the RAM address of point `point` (8-byte waypoint record: x, z, flags)
// within story/entrance scene path `path & 0xFF`.
s32 orig_path_point(s32 path, s32 point) {
    const u32 path_base = nm::ref<u32>(nm::addr::scene_path_pointers + static_cast<u32>(path & 0xFF) * 4u);
    return static_cast<s32>(path_base + static_cast<u32>(point) * 8u);
}

// Starts the announce table break sequence by initializing the four-byte
// break-table state block with active flag, zeroed timer, table parameter, and phase.
void orig_func_8001B08C(s32 arg0) {
    const u32 state_base = nm::addr::break_table_state;
    nm::ref<s8>(state_base + 0u) = 1;
    nm::ref<s8>(state_base + 1u) = 0;
    nm::ref<s8>(state_base + 2u) = static_cast<s8>(arg0);
    nm::ref<s8>(state_base + 3u) = 2;
}

// Queues the HUD rope-break banner message during pinfall or submission breaks.
void orig_show_rope_break_message(void) {
    native::ui_show_hud_message(static_cast<s32>(nm::addr::hud_rope_break_message));
}

// Queues the HUD near-fall banner message when a wrestler kicks out of a pinfall.
void orig_show_hud_message_801448E4(void) {
    native::ui_show_hud_message(static_cast<s32>(nm::addr::hud_message_near_fall));
}

// Transitions the front-end state machine into the save/Controller Pak screen
// sequence with the requested operation code and screen kind.
void orig_start_save_screen(s32 what, s32 kind) {
    nm::front_end_sequence() = 0x46;
    nm::front_end_timer() = 0;
    nm::save_state() = 0;
    nm::save_screen_kind() = kind;
    nm::save_request() = what;
}

// Executes CPU plan 0 (idle / no active plan) by delegating to positional AI plan selection.
void orig_ai_plan_0_choose(void) {
    native::glc2_ai_choose_by_place();
}

// Queries move slot `index` from superstar `id`'s unpacked moveset and returns
// the resolved move/animation ID directly.
s32 orig_superstar_move_query(s32 id, s32 index) {
    const s32 moveset = native::wh_superstar_moveset(id);
    return native::lkd_unpack_moveset_query(moveset, 0, index);
}

// Fades out and stops the currently playing background music handle over `frames`.
void orig_stop_music(s32 frames) {
    const s32 music_handle = nm::sound_handle();
    if (music_handle != 0) {
        native::brc_stop_sound_over(music_handle, static_cast<s32>(static_cast<s16>(frames)));
    }
}

// Copies a 0xD8-byte superstar moveset record into save storage in two contiguous chunks:
// 0xB8 bytes of move slots followed by 0x20 bytes of packed abilities.
void orig_copy_moveset_to_save(s32 destination, s32 moveset) {
    native::mem_copy_memory(moveset, destination, 0xB8);
    native::mem_copy_memory(moveset + 0xB8, destination + 0xB8, 0x20);
}

// Loads a game overlay segment from ROM into RAM after cache invalidation and clears
// its BSS region.
void orig_load_overlay(s32 rom_start, s32 rom_end, s32 ram_start,
                       s32 arg3, s32 arg4, s32 arg5, s32 arg6, s32 bss_start, s32 bss_end) {
    (void)arg3;
    (void)arg4;
    (void)arg5;
    (void)arg6;
    native::rom_os_inval_icache();
    native::rom_os_inval_dcache();
    nm::state::tier2().active_overlay = nm::state::ActiveOverlay::None;
    native::sls_read_from_rom(rom_start, ram_start, rom_end - rom_start);
    native::mem_zero_bytes(bss_start, bss_end - bss_start);
    nm::state::on_overlay_load(static_cast<u32>(rom_start), static_cast<u32>(ram_start),
                               static_cast<u32>(bss_start), static_cast<u32>(bss_end));
    nm::state::on_overlay_load_wave5(static_cast<u32>(ram_start), static_cast<u32>(bss_start),
                                     static_cast<u32>(bss_end),
                                     [](u32 addr, auto tag) noexcept {
                                         return lift_rdram ? lift_load<decltype(tag)>(addr) : decltype(tag){};
                                     });
    nm::state::on_overlay_load_tier2(static_cast<u32>(rom_start), static_cast<u32>(bss_start),
                                     static_cast<u32>(bss_end));
}

// Unpacks a superstar's packed ability flags into `abilities_out` and then expands
// their packed moveset into `slots` using those unpacked abilities.
void orig_unpack_moveset(s32 moves, s32 slots, s32 abilities, s32 abilities_out) {
    native::gce_unpack_abilities(abilities, P<u16>(static_cast<u32>(abilities_out)));
    native::rom_unpack_moveset_slots(moves, slots, P<s16>(static_cast<u32>(abilities_out)));
}

// Host-source overload of orig_unpack_moveset.
void orig_unpack_moveset_host(const u8* moves, s32 slots, const u8* abilities, s32 abilities_out) {
    nm::AbilityProfile ab{};
    native::ssd_read_ability_fields_native_host(ab, abilities);
    unpack_abilities_from_profile(ab, P<u16>(static_cast<u32>(abilities_out)));
    native::rom_unpack_moveset_slots_host(moves, slots, P<s16>(static_cast<u32>(abilities_out)));
}

// Host-source overload of in-match moveset unpacking (mirrors hooks_match_moves_body).
void orig_unpack_match_moves_host(s32 arg0, const u8* moves, P<void> arg2) {
    const nm::view::MatchInfoView match_info(arg2);
    const u32 slot_word_offset = static_cast<u32>(arg0 * 0x448);
    const P<s16> slot_move_ids(slot_word_offset + nm::addr::slot_moveset_move_ids);
    const P<s16> slot_variants(slot_word_offset + nm::addr::slot_move_variant_table);
    const P<s8> slot_move_flags(static_cast<u32>(arg0 * 0x224) + nm::addr::slot_move_records);
    const MoveRecordSlotView slot_records(
        static_cast<u32>(arg0 * 0x4D10) + nm::addr::slot_move_record_table);

    for (s32 clear_idx = 0; clear_idx < 0x224; ++clear_idx) {
        slot_records[clear_idx].clear();
        slot_move_flags[clear_idx] = 0;
        slot_move_ids[clear_idx] = 0;
        slot_variants[clear_idx] = 0;
    }

    const MoveRecordSlotView record_buffer(static_cast<u32>(nm::record_buffer()));
    const MovesetSlotListEntryView slot_list(
        (match_info.ability_bits() & 2)
            ? nm::ref<u32>(nm::addr::moveset_slot_lists + 4u)
            : nm::ref<u32>(nm::addr::moveset_slot_lists));
    native::mem_read_bits_msb_first_host(nullptr, 0, 0);

    for (s32 list_idx = 0; slot_list[list_idx].move_slot() != -1; ++list_idx) {
        const MovesetSlotListEntryView entry = slot_list[list_idx];
        s32 bit_width = 0;
        for (s32 choice_idx = 0; choice_idx < 4; ++choice_idx) {
            const s32 table_id = entry.choice_table_id(choice_idx);
            const s32 choice_width = nm::ref<s16>(
                nm::addr::moveset_choice_bit_widths + static_cast<u32>(table_id * 2));
            if (bit_width < choice_width) {
                bit_width = choice_width;
            }
        }
        const u64 bits_result =
            native::mem_read_bits_msb_first_host(moves, bit_width + 5, 1);
        const s32 packed_hi = static_cast<s32>(bits_result >> 32);
        const u32 packed_lo = static_cast<u32>(bits_result);
        s32 mask_hi = 0;
        u32 mask_lo = 0;
        for (s32 mask_bit = 0; mask_bit < bit_width; ++mask_bit) {
            const s32 mask_hi_shifted = (mask_hi * 2) | static_cast<s32>(mask_lo >> 0x1F);
            const u32 mask_lo_shifted = mask_lo * 2u;
            mask_hi = mask_hi_shifted;
            mask_lo = mask_lo_shifted | 1u;
        }
        u32 table_select;
        if (bit_width & 0x20) {
            table_select = static_cast<u32>(packed_hi) >> (bit_width & 31);
        } else {
            table_select = packed_lo >> (bit_width & 31);
            if ((static_cast<u32>(bit_width) << 0x1Au) != 0u) {
                table_select |= static_cast<u32>(packed_hi) << (-bit_width & 31);
            }
        }
        const s32 move_slot = entry.move_slot();
        const s32 chosen_table_id = entry.choice_table_id(static_cast<s32>(table_select & 3u));
        const u32 choice_table = nm::ref<u32>(
            nm::addr::moveset_choice_tables + static_cast<u32>(chosen_table_id * 4));
        const s32 move_id = nm::ref<s16>(choice_table + ((packed_lo & mask_lo) * 2u));
        slot_move_ids[move_slot] = static_cast<s16>(move_id);
        const s32 record_index = nm::ref<s16>(
            nm::addr::match_setup_file_buffer + static_cast<u32>(move_id * 2));
        slot_variants[move_slot] = static_cast<s16>(record_index);
        slot_records[move_slot].copy_from(record_buffer[record_index]);
        const s32 flag_shift = bit_width + 2;
        u32 extra_bits;
        if (flag_shift & 0x20) {
            extra_bits = static_cast<u32>(packed_hi) >> (flag_shift & 31);
        } else {
            extra_bits = packed_lo >> (flag_shift & 31);
            if ((static_cast<u32>(flag_shift) << 0x1Au) != 0u) {
                extra_bits |= static_cast<u32>(packed_hi) << (-flag_shift & 31);
            }
        }
        if (extra_bits & 4u) {
            slot_records[move_slot].flags() = static_cast<s32>(slot_records[move_slot].flags()) | 0x8000;
        }
    }

    const MovesetFixedEntryView fixed_table(nm::addr::mu_fixed);
    for (s32 idx = 0; fixed_table[idx].move_slot() != -1; ++idx) {
        const MovesetFixedEntryView fixed_entry = fixed_table[idx];
        const s32 fixed_move_slot = fixed_entry.move_slot();
        const u32 fixed_table_addr = nm::ref<u32>(
            nm::addr::moveset_choice_tables + static_cast<u32>(static_cast<s32>(fixed_entry.table_id()) * 4));
        const s32 fixed_move_id = nm::ref<s16>(
            fixed_table_addr + static_cast<u32>(static_cast<s32>(fixed_entry.entry_index()) * 2));
        slot_move_ids[fixed_move_slot] = static_cast<s16>(fixed_move_id);
        const s32 fixed_record_index = nm::ref<s16>(
            nm::addr::match_setup_file_buffer + static_cast<u32>(fixed_move_id * 2));
        slot_variants[fixed_move_slot] = static_cast<s16>(fixed_record_index);
        slot_records[fixed_move_slot].copy_from(record_buffer[fixed_record_index]);
    }

    const MovesetDerivedEntryView derived_table(nm::addr::moveset_derived_table);
    for (s32 idx = 0; derived_table[idx].source_slot() != -1; ++idx) {
        const MovesetDerivedEntryView derived_entry = derived_table[idx];
        const s32 derived_target = derived_entry.target_slot();
        if (derived_target <= 0) {
            s32 run_counter = derived_target;
            s32 run_slot = derived_entry.source_slot();
            s32 run_move_id = slot_move_ids[run_slot];
            do {
                run_slot += 1;
                run_move_id += static_cast<s32>(derived_entry.move_id_delta());
                slot_move_ids[run_slot] = static_cast<s16>(run_move_id);
                const s32 run_record_index = nm::ref<s16>(
                    nm::addr::match_setup_file_buffer + static_cast<u32>(run_move_id * 2));
                slot_variants[run_slot] = static_cast<s16>(run_record_index);
                slot_records[run_slot].copy_from(record_buffer[run_record_index]);
                run_counter += 1;
            } while (run_counter < 0);
        } else {
            const s32 derived_move_id =
                static_cast<s32>(slot_move_ids[derived_entry.source_slot()]) +
                static_cast<s32>(derived_entry.move_id_delta());
            slot_move_ids[derived_target] = static_cast<s16>(derived_move_id);
            const s32 derived_record_index = nm::ref<s16>(
                nm::addr::match_setup_file_buffer + static_cast<u32>(derived_move_id * 2));
            slot_variants[derived_target] = static_cast<s16>(derived_record_index);
            slot_records[derived_target].copy_from(record_buffer[derived_record_index]);
        }
    }

    s32 extra_count = 0;
    for (s32 scan_idx = 0; scan_idx < 0x124; ++scan_idx) {
        if (slot_records[scan_idx].flags() & 0x1E00) {
            slot_move_flags[scan_idx] = static_cast<s8>(extra_count);
            const s32 extra_slot = 0x124 + extra_count;
            const s32 extra_move_id = static_cast<s32>(slot_move_ids[scan_idx]) + 1;
            slot_move_ids[extra_slot] = static_cast<s16>(extra_move_id);
            const s32 extra_record_index = nm::ref<s16>(
                nm::addr::match_setup_file_buffer + static_cast<u32>(extra_move_id * 2));
            slot_variants[extra_slot] = static_cast<s16>(extra_record_index);
            slot_records[extra_slot].copy_from(record_buffer[extra_record_index]);
            extra_count += 1;
            if (extra_count >= 0x100) {
                break;
            }
        }
    }

    const MovesetAbilityBitEntryView bits16_table(nm::addr::mu_bits16);
    for (s32 idx = 0; bits16_table[idx].move_slot() != -1; ++idx) {
        const s32 move_slot = bits16_table[idx].move_slot();
        if (slot_move_ids[move_slot] != 0) {
            match_info.special_move_bits() = static_cast<u16>(
                static_cast<u16>(match_info.special_move_bits()) |
                static_cast<u32>(static_cast<s32>(bits16_table[idx].bit_mask())));
        }
    }
    const MovesetAbilityBitEntryView bits32_table(nm::addr::mu_bits32);
    for (s32 idx = 0; bits32_table[idx].move_slot() != -1; ++idx) {
        const s32 move_slot = bits32_table[idx].move_slot();
        if (slot_move_ids[move_slot] != 0) {
            match_info.move_bits() =
                static_cast<s32>(match_info.move_bits()) | static_cast<s32>(bits32_table[idx].bit_mask());
        }
    }

    if (slot_records[0xEB].flags() & 8) {
        match_info.move_bits() = static_cast<s32>(match_info.move_bits()) | 1;
    }
    if (slot_records[0x109].flags() & 0x20) {
        match_info.move_bits() = static_cast<s32>(match_info.move_bits()) | 4;
    }
    if (slot_records[0x10A].flags() & 0x20) {
        match_info.move_bits() = static_cast<s32>(match_info.move_bits()) | 8;
    }
}

// Places story/entrance scene slot `slot` (actor or walk target) onto the world
// coordinates and facing angle defined by scene mark `mark`.
void orig_put_scene_slot_on_mark(s32 slot, s32 mark) {
    const u32 mark_addr = nm::addr::scene_marks + static_cast<u32>(mark) * 8u;
    const auto place = nm::view::ScenePlaceView::from(nm::addr::scene_places + static_cast<u32>(slot) * 0x10u);

    place.x() = static_cast<f32>(nm::ref<s16>(mark_addr + 0u));
    place.y() = static_cast<f32>(nm::ref<s16>(mark_addr + 2u));
    place.z() = static_cast<f32>(nm::ref<s16>(mark_addr + 4u));
    place.facing() = static_cast<s32>(nm::ref<u16>(mark_addr + 6u));
}

// Displays an optional prompt message page and reads the player's confirmation input
// for this frame: 1 for A/B, -1 for Start, or 0 if no confirmation button was pressed.
s32 orig_show_message_and_read_answer(s32 page) {
    nm::message_shown() = 1;
    if (page != 0) {
        native::gta_show_message_page(static_cast<u32>(page));
    }
    const u16 pressed = nm::pad_pressed();
    if ((pressed & 0xC000u) != 0u) {
        return 1;
    }
    return ((pressed & 0x1000u) != 0u) ? -1 : 0;
}

// Populates the 12-byte match rules row buffer `rows` from either a built-in rules
// preset (< 0x4B) or a custom saved rules slot (>= 0x4B) stored in the save image.
void orig_load_rules_preset(s32 preset, s32 rows) {
    if (preset >= 0x4B) {
        const s32 custom_slot = preset - 0x4B;
        const u32 packed_addr = nm::ref<u32>(nm::addr::save_image) + 0x6E28u + static_cast<u32>(custom_slot) * 4u;
        native::qcs_unpack_rules(static_cast<s32>(packed_addr), P<s8>(static_cast<u32>(rows)));
        nm::ref<s8>(static_cast<u32>(rows)) = static_cast<s8>(custom_slot);
        return;
    }
    const u32 preset_addr = nm::addr::rules_presets + static_cast<u32>(preset) * 0xCu;
    native::mem_copy_memory(static_cast<s32>(preset_addr), rows, 0xC);
}

// Switches the active story/entrance scene stage to the stage mapped for `scene`.
// Hides current arena and close-up geometry, schedules a rebuild if the target stage
// or cage state changed, and returns -1 when no valid stage exists (>= 0x19), else 0.
s32 orig_set_scene_stage(s32 scene) {
    native::orig_show_arena(0);
    native::close_scene_show(0);

    const s32 stage = static_cast<s32>(nm::ref<u8>(nm::addr::scene_stage_by_scene + static_cast<u32>(scene)));
    nm::scene_stage() = static_cast<s16>(stage);

    const bool stage_changed = (static_cast<s32>(nm::built_stage()) != stage);
    const bool cage_changed =
        ((nm::match_flags() & static_cast<s32>(nm::consts::MatchFlags::kSteelCage)) !=
         static_cast<s32>(nm::built_stage_cage()));
    if ((stage < nm::consts::kFirstInvalidSceneId) && (stage_changed || cage_changed)) {
        nm::built_stage() = static_cast<s16>(stage);
        nm::built_stage_cage() = 0;
        native::entrance_effect_sets(-1, 0, 0);
        nm::intro_set() = 0x3FF;
        nm::stage_pending() = 1;
    }

    return (static_cast<s32>(nm::scene_stage()) >= nm::consts::kFirstInvalidSceneId) ? -1 : 0;
}

// Returns the camera framing slot mask resolved for the current match state.
s32 orig_camera_framing_mask(s32 arg0) {
    return select_camera_framing_mask(arg0);
}

// Writes the camera framing slot mask for frame_camera_on_men into ABI register `a0` (`ctx->r4`).
void orig_camera_framing_set_a0(recomp_context* ctx, s32 arg0) {
    ctx->r4 = static_cast<gpr>(static_cast<int64_t>(orig_camera_framing_mask(arg0)));
}

// Writes the camera framing slot mask for match_camera_keep_all_in_view into ABI register `a3` (`ctx->r7`).
void orig_camera_framing_set_a3(recomp_context* ctx, s32 arg0) {
    ctx->r7 = static_cast<gpr>(static_cast<int64_t>(orig_camera_framing_mask(arg0)));
}

// Waits until the framebuffer targeted by graphics task `task` is neither the currently
// displayed VI buffer nor the next queued VI buffer, draining stale retrace messages first.
void orig_wait_framebuffer_free(P<void> task) {
    const s32 framebuffer = nm::ref<s32>(task.a + 0xCu);

    while (native::os_recv_mesg(nm::addr::graphics_retrace_queue, 0, 0) != -1) {
    }

    while (native::os_vi_get_current_framebuffer() == framebuffer ||
           native::os_vi_get_next_framebuffer() == framebuffer) {
        native::os_recv_mesg(nm::addr::graphics_retrace_queue, 0, 1);
    }
}

// Builds a 16-bit mask with one bit set for each active wrestler slot (superstar ID != -1)
// across the current match's slot count stored in ABI register `$gp` (`ctx->r28`).
s32 orig_slots_in_play_mask(void) {
    const s32 slot_count = nm_slot_count();
    const auto wrestlers = nm::view::WrestlerView::from(nm::addr::wrestler_records);
    u32 mask = 0u;
    u32 bit = 1u;
    s32 i = 0;

    do {
        if (static_cast<u16>(wrestlers[i].superstar()) != nm::consts::Slots::kEmptySuperstar) {
            mask |= bit;
        }
        bit <<= 1;
        ++i;
    } while (i < slot_count);

    return static_cast<s32>(mask);
}

// Allocates or looks up a menu text item for `text` at (`x`, `y`) by text pointer or key,
// normalizes default text flags in the top nibble, and queues a draw request for this frame.
s32 orig_request_text_item(s32 text, s32 x, s32 y, s32 key, s32 flags) {
    u32 marked = static_cast<u32>(text);
    if ((marked & 0xF0000000u) == 0u) {
        marked |= 0x10000000u;
    }

    const s32 marked_text = static_cast<s32>(marked);
    const s32 item = ((static_cast<u32>(flags) & 0x8000u) != 0u)
                         ? native::sls_text_item_for_text(marked_text, x, y, key)
                         : native::sls_text_item_for_key(marked_text, x, y, key);
    if (item == 0) {
        return 0;
    }
    return native::agm_add_text_draw_request(item, static_cast<u32>(flags));
}

}  // namespace native
