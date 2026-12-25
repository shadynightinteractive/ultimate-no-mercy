// native_rom_sixman_b.cpp -- Clean native C++ implementations of six-man engine stubs,
// match slot helpers, matrix conversion, boot entry, and display list utilities in
// namespace game (24 functions).

#include <cstdint>
#include "lift_call.h"
#include "lift_bases.h"
#include "lifted_overrides.h"
#include "native_rom_direct.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "nm_globals.h"
#include "native_direct_call.h"
#include "nm_libultra.h"

extern "C" {
void osInitialize_recomp(uint8_t* rdram, recomp_context* ctx);
}

namespace game {

// Populates match slots 4..fill_to-1 for multi-man Royal Rumble matches (ring size >= 6
// in Multi Play or arcade Rumble, capped at the entrant count and 32) and records the
// active match wrestler count for the next match overlay.
void fill_rumble_slots_past_four(void) {
    s32 ring_size = static_cast<s32>(static_cast<u8>(nm::six_rumble_ring()));
    const s32 entrant_total = static_cast<s32>(nm::mode_number());
    if (entrant_total < ring_size) {
        ring_size = entrant_total;
    }
    const s32 fill_to =
        (ring_size >= nm::consts::Slots::kMaxWideSlots) ? nm::consts::Slots::kMaxWideSlots : ring_size;

    s32 match_count = nm::consts::Slots::kStockSlotCount;
    const s32 match_type_val = nm::match_type();
    const u8 context = static_cast<u8>(nm::menu_context());
    if (ring_size >= 5 &&
        (static_cast<u32>(match_type_val) & nm::consts::MatchType::kRoyalRumble) != 0u &&
        (static_cast<u32>(match_type_val) & nm::consts::MatchType::kNoWideRumbleFillMask) == 0u &&
        (context == static_cast<u8>(nm::consts::MenuContext::kMultiPlay) ||
         context == static_cast<u8>(nm::consts::MenuContext::kContext7))) {
        for (s32 entrant = nm::consts::Slots::kFirstWideSlot; entrant < fill_to; ++entrant) {
            const u32 slot_word_off = static_cast<u32>(entrant - nm::consts::Slots::kFirstWideSlot) * 4u;
            const u32 entrant_half_off = static_cast<u32>(entrant) * 2u;
            const u32 entrant_byte_off = static_cast<u32>(entrant);

            const u16 superstar = nm::ref<u16>(nm::addr::entrant_ids + entrant_half_off);
            const u8 costume = nm::ref<u8>(nm::addr::entrant_costumes + entrant_byte_off);
            const u8 difficulty = nm::ref<u8>(nm::addr::entrant_difficulty + entrant_byte_off);

            nm::ref<s32>(nm::addr::match_slot_superstar_4 + slot_word_off) = static_cast<s32>(superstar);
            nm::ref<s32>(nm::addr::match_slot_costume_4 + slot_word_off) = static_cast<s32>(costume);
            nm::ref<s32>(nm::addr::match_slot_controller_4 + slot_word_off) = 0;
            nm::ref<s16>(nm::addr::slot_difficulty + entrant_half_off) = static_cast<s16>(difficulty);
        }
        match_count = fill_to;
    }

    nm::six_match_count() = match_count;
}

// Acquires the Royal Rumble walk-in sequence lock for any wrestler count.
// Hidden register ABI:
//   in:  his_bit (a0), ctx->r3 (v1 = game lock word), ctx->r17 (s1 = wrestler record)
//   out: ctx->r2 (v0 = bitmask of other wrestlers currently holding the lock)
// For slots 4+, tracks per-slot ownership in rw_seq_lock and sets this slot's wide bit
// only when no other wrestler holds the lock.
void take_sequence_lock_any_count(recomp_context* ctx, s32 his_bit, s32 arg1) {
    (void)arg1;
    const u32 wrestler = 0u;
    const s32 lock_word = static_cast<s32>(ctx->r3);

    if ((his_bit & 0x1000) == 0) {
        const s32 holders = lock_word & (his_bit ^ 0x300F);
        nm_tail_r2(ctx, holders);
        return;
    }

    const s32 slot = static_cast<s32>(nm::view::WrestlerView(wrestler).slot());
    const u32 wide_bit = 1u << (static_cast<u32>(slot) & 31u);
    const u32 wide_word =
        ((lock_word & 0x1000) != 0) ? static_cast<u32>(static_cast<s32>(nm::rw_seq_lock())) : 0u;

    const s32 holders = static_cast<s32>((wide_word & ~wide_bit) | (static_cast<u32>(lock_word) & 0x200Fu));
    nm_tail_r2(ctx, holders);
    if (holders == 0) {
        nm::rw_seq_lock() = static_cast<s32>(wide_word | wide_bit);
    }
}

// Clears the four controller ports' 4-byte rumble queues (16 bytes total) and resets
// the per-slot human and model flags across all active match slots (count in ctx->r28 / gp).
void clear_pad_rumble_and_slot_bytes(void) {
    const s32 slot_count = nm_slot_count();

    for (u32 i = 0; i < 16u; ++i) {
        nm::ref<s8>(nm::addr::rumble_queue + i) = 0;
    }

    for (s32 slot = 0; slot < slot_count; ++slot) {
        const u32 offset = static_cast<u32>(slot);
        nm::ref<s8>(nm::addr::slot_human_flags + offset) = 0;
        nm::ref<s8>(nm::addr::slot_model_flag + offset) = 0;
    }
}

// Builds a packed 16-bit slot mask over all active match slots (count in ctx->r28 / gp):
// bits 6..11 mark wrestlers in state 0xC4, and bits 0..5 mark wrestlers in state 0xBD
// at phase 3. Empty slots (superstar == 0xFFFF) are skipped.
s32 slots_in_states_c4_bd_mask(void) {
    const s32 slot_count = nm_slot_count();
    if (slot_count <= 0) {
        return 0;
    }

    u32 mask = 0u;
    const auto wrestlers = nm::view::WrestlerView(nm::addr::wrestler_records);
    for (s32 slot = 0; slot < slot_count && slot < 6; ++slot) {
        const auto w = wrestlers[slot];
        if (static_cast<u16>(w.superstar()) == 0xFFFFu) {
            continue;
        }
        const s32 state = w.state();
        const u32 shift = static_cast<u32>(slot) & 31u;
        if (state == 0xC4) {
            mask |= (0x40u << shift);
        }
        if (state == 0xBD && static_cast<s32>(w.phase()) == 3) {
            mask |= (1u << shift);
        }
    }
    return static_cast<s32>(mask & 0xFFFFu);
}

// Returns 0 if any present wrestler in the same corner group as `wrestler` (across
// ctx->r28 / gp slots) is in a blocking state (state 0x18 with phase < 5, states 0x0A,
// 0x1C, or 0x74, or posture bit 0x08), and 1 otherwise.
s32 group_free_of_blocking_states(P<void> wrestler) {
    const s32 slot_count = nm_slot_count();
    const auto wrestlers = nm::view::WrestlerView(nm::addr::wrestler_records);
    const auto target_wrestler = nm::view::WrestlerView(wrestler);

    for (s32 slot = 0; slot < slot_count; ++slot) {
        const auto other = wrestlers[slot];
        if (static_cast<u16>(other.superstar()) == 0xFFFFu) {
            continue;
        }
        if (static_cast<u16>(other.corner()) != static_cast<u16>(target_wrestler.corner())) {
            continue;
        }
        const s32 state = other.state();
        if (state == 0x18 && static_cast<s32>(other.phase()) < 5) {
            return 0;
        }
        if (state == 0x0A || state == 0x1C || state == 0x74 ||
            (static_cast<u8>(other.posture()) & 0x08u) != 0u) {
            return 0;
        }
    }
    return 1;
}

// Releases the Royal Rumble walk-in sequence lock for any wrestler count.
// Hidden register ABI:
//   in:  ctx->r2 (v0 = game lock word), ctx->r3 (v1 = his bit), ctx->r17 (s1 = wrestler record)
//   out: ctx->r2 (v0 = updated lock word, cleared of 0x1000 only once rw_seq_lock reaches 0)
void release_sequence_lock_any_count(recomp_context* ctx, s32 arg0, s32 arg1) {
    (void)arg0;
    (void)arg1;
    const u32 wrestler = 0u;
    const s32 lock_word = static_cast<s32>(ctx->r2);
    const s32 his_bit = static_cast<s32>(ctx->r3);

    if ((his_bit & 0x1000) == 0) {
        nm_tail_r2(ctx, lock_word & ~his_bit);
        return;
    }

    const s32 slot = static_cast<s32>(nm::view::WrestlerView(wrestler).slot());
    const u32 wide_bit = 1u << (static_cast<u32>(slot) & 31u);
    const s32 wide_word = static_cast<s32>(static_cast<u32>(static_cast<s32>(nm::rw_seq_lock())) & ~wide_bit);
    nm::rw_seq_lock() = wide_word;
    if (wide_word == 0) {
        nm_tail_r2(ctx, lock_word & ~his_bit);
    }
}

// Converts a 4x4 single-precision float matrix into the RSP's 16.16 fixed-point Mtx
// layout (all 16 integer halves in the first 32 bytes, followed by all 16 fractional
// halves in the second 32 bytes).
void gu_mtx_float_to_fixed(P<void> float_matrix, P<void> fixed_matrix) {
    u32 src = float_matrix.a;
    u32 dst = fixed_matrix.a;

    for (u32 pair = 0; pair < 8u; ++pair) {
        const u32 fixed_0 = static_cast<u32>(LIFT_TRUNC_W_S(nm::ref<f32>(src) * 65536.0f));
        const u32 fixed_1 = static_cast<u32>(LIFT_TRUNC_W_S(nm::ref<f32>(src + 4u) * 65536.0f));
        nm::ref<u32>(dst) = (fixed_0 & 0xFFFF0000u) | (fixed_1 >> 16);
        nm::ref<u32>(dst + 0x20u) = (fixed_0 << 16) | (fixed_1 & 0xFFFFu);
        src += 8u;
        dst += 4u;
    }
}

// Returns an 8-bit bitmask indicating which present wrestlers (across ctx->r28 / gp slots,
// scanned from the highest slot down) are currently in camera view (control_flags bit 0x10
// set and bit 0x08 clear).
s32 slots_in_view_mask(void) {
    const s32 slot_count = nm_slot_count();
    if (slot_count <= 0) {
        return 0;
    }

    u32 mask = 0u;
    const auto wrestlers = nm::view::WrestlerView(nm::addr::wrestler_records);
    for (s32 slot = slot_count - 1; slot >= 0; --slot) {
        mask <<= 1;
        const auto w = wrestlers[slot];
        if (static_cast<u16>(w.superstar()) != 0xFFFFu) {
            const u8 flags = w.control_flags();
            if ((flags & 0x08u) == 0u) {
                mask |= (static_cast<u32>(flags) >> 4) & 1u;
            }
        }
    }
    return static_cast<s32>(mask);
}

// Increments both the self cell [a][a] and the pair cell [a][b] (saturating at 0xFFFF)
// in hit-stat matrix `matrix` (0..2), where a and b are the wrestler and opponent slot
// indices.
void count_hit_stat_native(P<void> wrestler, P<void> other, u32 matrix) {
    if (matrix >= 3u) {
        return;
    }

    const auto wrestler_view = nm::view::WrestlerView(wrestler);
    const auto other_view = nm::view::WrestlerView(other);
    const u32 matrix_half_off = matrix << 10;

    const u32 self_model = static_cast<u32>(static_cast<s32>(wrestler_view.slot()));
    const u32 own_cell_addr =
        nm::addr::rw_hit_stat_matrices + (self_model << 6) + ((matrix_half_off + self_model) * 2u);
    const u16 own_val = nm::ref<u16>(own_cell_addr);
    if (own_val != 0xFFFFu) {
        nm::ref<u16>(own_cell_addr) = static_cast<u16>(own_val + 1u);
    }

    const u32 attacker_model = static_cast<u32>(static_cast<s32>(wrestler_view.slot()));
    const u32 target_model = static_cast<u32>(static_cast<s32>(other_view.slot()));
    const u32 pair_offset = ((attacker_model << 5) + matrix_half_off + target_model) * 2u;
    const u32 pair_cell_addr = nm::addr::rw_hit_stat_matrices + pair_offset;

    const u16 pair_val = nm::ref<u16>(pair_cell_addr);
    if (pair_val != 0xFFFFu) {
        nm::ref<u16>(pair_cell_addr) = static_cast<u16>(pair_val + 1u);
    }
}

// Increments both the self cell [a][a] and the pair cell [a][b] (saturating at 0xFFFF)
// in hit-stat matrix `matrix` (0..2), where a and b are the wrestler and opponent slot
// indices.
// Hidden register ABI:
//   out: ctx->r2 (v0 = RDRAM address of the [a][b] cell when matrix < 3; unchanged otherwise)
void count_hit_stat(recomp_context* ctx, P<void> wrestler, P<void> other, u32 matrix) {
    if (matrix >= 3u) {
        return;
    }

    const auto wrestler_view = nm::view::WrestlerView(wrestler);
    const auto other_view = nm::view::WrestlerView(other);
    const u32 matrix_half_off = matrix << 10;

    const u32 self_model = static_cast<u32>(static_cast<s32>(wrestler_view.slot()));
    const u32 own_cell_addr =
        nm::addr::rw_hit_stat_matrices + (self_model << 6) + ((matrix_half_off + self_model) * 2u);
    const u16 own_val = nm::ref<u16>(own_cell_addr);
    if (own_val != 0xFFFFu) {
        nm::ref<u16>(own_cell_addr) = static_cast<u16>(own_val + 1u);
    }

    const u32 attacker_model = static_cast<u32>(static_cast<s32>(wrestler_view.slot()));
    const u32 target_model = static_cast<u32>(static_cast<s32>(other_view.slot()));
    const u32 pair_offset = ((attacker_model << 5) + matrix_half_off + target_model) * 2u;
    const u32 pair_cell_addr = nm::addr::rw_hit_stat_matrices + pair_offset;
    nm_tail_r2(ctx, pair_cell_addr);

    const u16 pair_val = nm::ref<u16>(pair_cell_addr);
    if (pair_val != 0xFFFFu) {
        nm::ref<u16>(pair_cell_addr) = static_cast<u16>(pair_val + 1u);
    }
}

// Clears row `model` across all three hit-stat matrices (0x800 bytes apart, 32 halfwords
// per row) for all active match columns (count in ctx->r28 / gp).
void clear_hit_stat_row(s32 model) {
    const s32 slot_count = nm_slot_count();
    if (slot_count <= 0) {
        return;
    }

    const u32 row_base = nm::addr::rw_hit_stat_matrices + (static_cast<u32>(model) << 6);
    for (s32 col = 0; col < slot_count; ++col) {
        const u32 col_off = static_cast<u32>(col) * 2u;
        nm::ref<s16>(row_base + col_off) = 0;
        nm::ref<s16>(row_base + 0x0800u + col_off) = 0;
        nm::ref<s16>(row_base + 0x1000u + col_off) = 0;
    }
}

// Sets replay snapshot enable bits in `scene_word`: always ORs in 0xF8 for slots 0..3,
// adds 0x00800000 when at least 5 wrestlers are active, and adds 0x01000000 when 6 or
// more wrestlers are active.
s32 replay_snap_bits_any_count(s32 scene_word) {
    const s32 slot_count = nm_slot_count();
    u32 bits = static_cast<u32>(scene_word) | 0x000000F8u;
    if (slot_count >= 5) {
        bits |= 0x00800000u;
        if (slot_count >= 6) {
            bits |= 0x01000000u;
        }
    }
    return static_cast<s32>(bits);
}

// Returns 1 if player 1's controller (controller index 1) is assigned to any match slot
// in the range 1..slot_count-1, and 0 otherwise.
s32 pad1_has_other_slot(void) {
    const s32 slot_count = nm_slot_count();
    const u32 end_addr = nm::addr::match_slot_controllers + static_cast<u32>(slot_count) * 4u;
    for (u32 pad_addr = nm::addr::match_slot_controller_1; pad_addr < end_addr; pad_addr += 4u) {
        if (nm::ref<s32>(pad_addr) == 1) {
            return 1;
        }
    }
    return 0;
}

// Returns true when another prop entry can be appended to the contact list (safe below 31-entry owner bounds at +0x4E4).
bool contact_list_has_room(s32 count) {
    return count < 28;
}

void contact_list_cap(recomp_context* ctx) {
    if (static_cast<s32>(ctx->r20) >= 28) {
        ctx->f0.u32l = ctx->f2.u32l;
        ctx->f0.u32h = ctx->f2.u32h;
    }
}

// Loads the current frame's display-list base or size word from `frame_entry`.
// When five or more wrestlers are active in the match, redirects the lookup to the
// expanded six-man display-list table at the same slot offset.
s32 frame_display_list_base(u32 frame_entry) {
    constexpr u32 kSixDisplayListDelta =
        nm::addr::six_display_list_table - nm::addr::graphics_task_record_ptrs;
    const u32 entry_addr =
        (nm::six_current_count() >= 5) ? (frame_entry + kSixDisplayListDelta) : frame_entry;
    return nm::ref<s32>(entry_addr);
}

// Loads a slot's replay-worthy bitmask from rw_slot_replay_bits into ctx->r4 (a0) using
// byte offset ctx->r2 (v0 = slot * 4). For slots 6 and above (offset >= 0x18), also sets
// the slot's individual bit in the wide replay-worthy bitmask rw_rp_worthy.
void mark_replay_worthy_wide_slot(recomp_context* ctx, s32 arg0) {
    (void)arg0;
    const s32 replay_bit = mark_replay_worthy_wide_slot_native(static_cast<s32>(ctx->r2));
    ctx->r4 = static_cast<gpr>(static_cast<int64_t>(replay_bit));
}

// Resets instant-replay state at match start and partitions the match scratch allocation
// into one 0x1C20-byte sample ring per wrestler (count in ctx->r28 / gp), placing the
// prop sample rings immediately after the wrestler rings.
void start_replay_rings(void) {
    const s32 slot_count = nm_slot_count();
    const s32 block = nm::match_big_block();

    nm::scene_word() = 0;
    nm::replay_frame() = 0;
    nm::replay_wrestler_rings() = block;
    nm::replay_prop_rings() = block + static_cast<s32>(static_cast<u32>(slot_count) * 0x1C20u);
}

// Game entry point invoked after boot BSS initialization: initializes the OS runtime,
// sets the audio DAC frequency to 28800 Hz, and creates and starts boot thread 1.
void game_main(recomp_context* ctx, s32 arg) {
    constexpr u32 kBootIdleThreadEntry = nm::addr::os_boot_entry + 0x70u;

    ::osInitialize_recomp(lift_rdram, ctx);
    native::os_ai_set_frequency(0x7080);
    native::os_create_thread(
        nm::addr::game_thread_1,
        1,
        kBootIdleThreadEntry,
        arg,
        nm::addr::game_thread_1_stack_top,
        8);
    native::os_start_thread(nm::addr::game_thread_1);
}

// Loop terminator for match HUD portrait buffer initialization. Because the caller
// zeroes slot 0 before invoking this helper without populating ctx->r3, zeroes slots
// 1..slot_count-1 directly (count in ctx->r28 / gp) and returns 0 in ctx->r2 (v0).
s32 below_slot_count_x8(void) {
    const s32 slot_count = nm_slot_count();
    for (s32 slot = 1; slot < slot_count; ++slot) {
        const u32 offset = static_cast<u32>(slot) * 8u;
        nm::ref<s32>(nm::addr::hud_player_picture_copies + offset) = 0;
        nm::ref<s32>(nm::addr::player_hud_picture_palettes + offset) = 0;
    }
    return 0;
}

// Wraps a round-robin wrestler slot index in ctx->r2 (v0) modulo the active match count
// in ctx->r28 (gp): subtracts slot_count when index >= slot_count, leaving v0 unchanged
// otherwise.
void wrap_slot_index(recomp_context* ctx) {
    const u32 index = static_cast<u32>(ctx->r2);
    const u32 slot_count = static_cast<u32>(nm_slot_count());
    if (index >= slot_count) {
        nm_tail_r2(ctx, index - slot_count);
    }
}

// Computes the end pointer of a 0x20-byte-per-slot table starting at `arg1` (a1) for the
// active wrestler count in ctx->r28 (gp), writing the result into ctx->r9 (t1).
void slot_table_end_0x20(recomp_context* ctx, s32 arg1) {
    const u32 count_bytes = static_cast<u32>(nm_slot_count()) << 5;
    const s32 table_end = static_cast<s32>(static_cast<u32>(arg1) + count_bytes);
    ctx->r9 = static_cast<gpr>(static_cast<int64_t>(table_end));
}

// Appends a G_SETENVCOLOR (0xFB000000) display-list command with packed RGBA `color` at
// the menu display-list cursor passed in ctx->r3 (v1) and advances menu_display_list by 8.
void add_env_color_command(recomp_context* ctx, s32 color) {
    const u32 cursor = static_cast<u32>(ctx->r3);
    nm::menu_display_list() = P<void>(cursor + 8u);
    auto cmd = nm::view::GfxView(cursor);
    cmd.w0_u() = 0xFB000000u;
    cmd.w1() = color;
}

// Returns 1 if byte `offset` is strictly below the end of the active wrestler records
// array (slot_count * 0x358, count in ctx->r28 / gp), and 0 otherwise.
s32 below_wrestler_records_end(s32 offset) {
    const s32 records_end = static_cast<s32>(static_cast<u32>(nm_slot_count()) * 0x358u);
    return (offset < records_end) ? 1 : 0;
}

// No-op stub retained for overlay E dispatch compatibility.
void empty_800EE554(void) {
}

// No-op stub retained for overlay 5 dispatch compatibility.
void empty_801278D4(void) {
}

}  // namespace game
