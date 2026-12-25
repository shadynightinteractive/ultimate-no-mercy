// nm_rdram_sync_draft.h -- DRAFT field-by-field RDRAM <-> native record synchronisation for the
// twelve core Phase C / Phase D records of ref/nm_native_structs_draft.h.
//
// WHAT THIS HEADER DOES
//   For each record it provides three free functions in namespace nm::sync:
//
//       void pull(const uint8_t* rdram, uint32_t guest_addr, nm::native_data::<Record>& out) noexcept;
//       void push(uint8_t* rdram, uint32_t guest_addr, const nm::native_data::<Record>& in) noexcept;
//       bool matches(const uint8_t* rdram, uint32_t guest_addr, const nm::native_data::<Record>& cur) noexcept;
//
//   pull    copies the record at N64 address `guest_addr` out of game memory into a native struct.
//   push    writes a native struct back into game memory at `guest_addr`.
//   matches reports whether game memory and the native struct hold the same bits. It compares raw
//           bytes / halfwords / words with std::memcmp, so -0.0f differs from +0.0f and a NaN
//           payload matches only the identical payload. No float is ever compared as a number.
//
// MEMORY MODEL (ground truth: ref/lift_mem.h, the plain build's lift_read8 / lift_read16 /
// lift_read32 and their write twins)
//   * `rdram` points at the byte the game calls address 0x80000000. The offset of an address is
//     `addr & 0x1FFFFFFFu`, which equals lift_mem.h's `addr - 0x80000000u` for every 0x80000000-
//     based address and also accepts the same memory named through the 0xA0000000 mirror.
//   * Game memory holds each 32-bit word in HOST order. A 32-bit value is read at its own offset;
//     a 16-bit value at `offset ^ 2`; an 8-bit value at `offset ^ 3`. The XOR is applied to the
//     ABSOLUTE address, exactly as lift_mem.h does, so a record does not have to start on a word
//     boundary for byte fields to land correctly. 16-bit fields must sit on even addresses and
//     32-bit fields on multiples of four, as on the N64 (lift_mem.h: "the N64 only allows aligned
//     access here").
//   * Big-endian hosts: there a host-order word already is the N64 byte order, so the XOR
//     constants collapse to zero (kByteXor / kHalfXor below). The same source is therefore correct
//     on little-endian and big-endian hosts; it is not tied to an x86 build.
//   * f32 fields move as the raw IEEE-754 bits of their word. GuestPtr<T> fields move as the raw
//     32-bit N64 address; nothing is translated to a host pointer.
//
// NO GLOBAL STATE
//   Nothing here touches `lift_rdram` or any other global. Every function takes the memory base as
//   a parameter, so the same code serves the live build (pass the real base) and unit tests (pass
//   a small mock buffer). The caller guarantees that [offset, offset + record size) lies inside
//   the buffer; record_fits() below is a ready-made check.
//
// FIELD COVERAGE -- EVERY BYTE OF EVERY RECORD IS HANDLED
//   * Each record has ONE field list, for_each_field(op, record). pull, push and matches are the
//     same list run with three different operations, so they can never drift apart.
//   * Named fields use the exact offsets of ref/nm_native_structs_draft.h, which pins each of them
//     with static_assert(offsetof(...)). The self-test (test_rdram_sync.cpp) additionally checks
//     every offset listed here, gaps included, against the member's real address.
//   * GAP BYTES ARE COPIED, NOT SKIPPED. A `gap_XXX` std::array<u8, N> member holds bytes that no
//     view field in ref/ names; they are not known to be padding. pull / push move them verbatim
//     in N64 byte order (gap[i] is the byte at record offset XXX + i, i.e. what lift_read8 returns
//     for that address) and matches compares them. A pull followed by a push therefore restores
//     the record bit for bit, including bytes nobody has named yet.
//   * Alias accessors (two view fields over the same bytes) are not members of the native structs;
//     the member that owns the bytes carries them, so they are synchronised exactly once.
//   * A compile-time check per record proves the list is contiguous from offset 0, has no holes
//     and no overlaps, and ends at sizeof(record).
//
// RECORD EXTENTS
//   Each record's kBytes below is sizeof(the native struct). Where a record stride is proven by a
//   call site in ref/, the citation is given; StepContext's stride is not proven in ref/, so its
//   extent is the named-field lower bound and bytes beyond it (if any exist) are not touched.
//
// This header is a draft: nothing in the build includes it yet.
// `#pragma once` plus a classic guard. The pragma is only issued when this file is included from
// another file, so a stand-alone syntax check of the header itself stays free of warnings.
#if defined(__INCLUDE_LEVEL__) && __INCLUDE_LEVEL__ > 0
#pragma once
#endif
#ifndef NM_RDRAM_SYNC_DRAFT_H
#define NM_RDRAM_SYNC_DRAFT_H

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>

#include "nm_native_structs_draft.h"

namespace nm::sync {

// -------------------------------------------------------------------------------------------------
// Address and byte-order helpers (ref/lift_mem.h, plain build)
// -------------------------------------------------------------------------------------------------

// Offset mask: turns an N64 address into an offset from the start of game memory.
inline constexpr std::uint32_t kAddressMask = 0x1FFFFFFFu;

// Where a byte / halfword sits inside its host-order word. Little-endian host: ^3 and ^2, as in
// ref/lift_mem.h. Big-endian host: the word image already is N64 order, so no flip.
inline constexpr std::uint32_t kByteXor = (std::endian::native == std::endian::little) ? 3u : 0u;
inline constexpr std::uint32_t kHalfXor = (std::endian::native == std::endian::little) ? 2u : 0u;
static_assert(std::endian::native == std::endian::little || std::endian::native == std::endian::big,
              "mixed-endian hosts are not supported");

constexpr std::uint32_t rdram_offset(std::uint32_t addr) noexcept { return addr & kAddressMask; }
constexpr std::uint32_t byte_index(std::uint32_t addr) noexcept { return rdram_offset(addr) ^ kByteXor; }
constexpr std::uint32_t half_index(std::uint32_t addr) noexcept { return rdram_offset(addr) ^ kHalfXor; }
constexpr std::uint32_t word_index(std::uint32_t addr) noexcept { return rdram_offset(addr); }

// True when a record of `bytes` bytes at `guest_addr` lies wholly inside a buffer of `rdram_bytes`.
// The byte and halfword flips stay inside the record's own words, so the bound is rounded out to
// whole words.
constexpr bool record_fits(std::size_t rdram_bytes, std::uint32_t guest_addr, std::size_t bytes) noexcept {
    const std::size_t first = static_cast<std::size_t>(rdram_offset(guest_addr)) & ~std::size_t{3};
    const std::size_t last = (static_cast<std::size_t>(rdram_offset(guest_addr)) + bytes + 3u) & ~std::size_t{3};
    return last <= rdram_bytes && first <= last;
}

inline std::uint8_t read8(const std::uint8_t* rdram, std::uint32_t addr) noexcept {
    return rdram[byte_index(addr)];
}
inline std::uint16_t read16(const std::uint8_t* rdram, std::uint32_t addr) noexcept {
    std::uint16_t v;
    std::memcpy(&v, rdram + half_index(addr), sizeof v);
    return v;
}
inline std::uint32_t read32(const std::uint8_t* rdram, std::uint32_t addr) noexcept {
    std::uint32_t v;
    std::memcpy(&v, rdram + word_index(addr), sizeof v);
    return v;
}
inline float read_f32(const std::uint8_t* rdram, std::uint32_t addr) noexcept {
    const std::uint32_t bits = read32(rdram, addr);
    float v;
    std::memcpy(&v, &bits, sizeof v);
    return v;
}
inline void write8(std::uint8_t* rdram, std::uint32_t addr, std::uint8_t v) noexcept {
    rdram[byte_index(addr)] = v;
}
inline void write16(std::uint8_t* rdram, std::uint32_t addr, std::uint16_t v) noexcept {
    std::memcpy(rdram + half_index(addr), &v, sizeof v);
}
inline void write32(std::uint8_t* rdram, std::uint32_t addr, std::uint32_t v) noexcept {
    std::memcpy(rdram + word_index(addr), &v, sizeof v);
}
inline void write_f32(std::uint8_t* rdram, std::uint32_t addr, float v) noexcept {
    std::uint32_t bits;
    std::memcpy(&bits, &v, sizeof bits);
    write32(rdram, addr, bits);
}

// -------------------------------------------------------------------------------------------------
// The three operations a field list can be run with
// -------------------------------------------------------------------------------------------------
namespace detail {

template <class T>
inline constexpr bool is_scalar_field =
    std::is_arithmetic_v<T> && (sizeof(T) == 1 || sizeof(T) == 2 || sizeof(T) == 4);

// Game memory -> native struct.
struct PullOp {
    const std::uint8_t* rdram;
    std::uint32_t base;

    template <class T, std::enable_if_t<is_scalar_field<T>, int> = 0>
    void operator()(std::uint32_t off, T& field) const noexcept {
        if constexpr (sizeof(T) == 1) {
            const std::uint8_t raw = read8(rdram, base + off);
            std::memcpy(&field, &raw, 1);
        } else if constexpr (sizeof(T) == 2) {
            const std::uint16_t raw = read16(rdram, base + off);
            std::memcpy(&field, &raw, 2);
        } else {
            const std::uint32_t raw = read32(rdram, base + off);
            std::memcpy(&field, &raw, 4);
        }
    }
    template <class T>
    void operator()(std::uint32_t off, nm::native_data::GuestPtr<T>& field) const noexcept {
        field.addr = read32(rdram, base + off);
    }
    template <class T, std::size_t N, std::enable_if_t<is_scalar_field<T>, int> = 0>
    void operator()(std::uint32_t off, std::array<T, N>& arr) const noexcept {
        for (std::size_t i = 0; i < N; ++i) (*this)(off + static_cast<std::uint32_t>(i * sizeof(T)), arr[i]);
    }
};

// Native struct -> game memory.
struct PushOp {
    std::uint8_t* rdram;
    std::uint32_t base;

    template <class T, std::enable_if_t<is_scalar_field<T>, int> = 0>
    void operator()(std::uint32_t off, const T& field) const noexcept {
        if constexpr (sizeof(T) == 1) {
            std::uint8_t raw;
            std::memcpy(&raw, &field, 1);
            write8(rdram, base + off, raw);
        } else if constexpr (sizeof(T) == 2) {
            std::uint16_t raw;
            std::memcpy(&raw, &field, 2);
            write16(rdram, base + off, raw);
        } else {
            std::uint32_t raw;
            std::memcpy(&raw, &field, 4);
            write32(rdram, base + off, raw);
        }
    }
    template <class T>
    void operator()(std::uint32_t off, const nm::native_data::GuestPtr<T>& field) const noexcept {
        write32(rdram, base + off, field.addr);
    }
    template <class T, std::size_t N, std::enable_if_t<is_scalar_field<T>, int> = 0>
    void operator()(std::uint32_t off, const std::array<T, N>& arr) const noexcept {
        for (std::size_t i = 0; i < N; ++i) (*this)(off + static_cast<std::uint32_t>(i * sizeof(T)), arr[i]);
    }
};

// Bit-for-bit comparison of game memory with a native struct. `same` only ever goes from true to
// false; every field is compared as raw bytes with std::memcmp.
struct MatchOp {
    const std::uint8_t* rdram;
    std::uint32_t base;
    bool same = true;

    template <class T, std::enable_if_t<is_scalar_field<T>, int> = 0>
    void operator()(std::uint32_t off, const T& field) noexcept {
        if constexpr (sizeof(T) == 1) {
            const std::uint8_t raw = read8(rdram, base + off);
            same = same && std::memcmp(&raw, &field, 1) == 0;
        } else if constexpr (sizeof(T) == 2) {
            const std::uint16_t raw = read16(rdram, base + off);
            same = same && std::memcmp(&raw, &field, 2) == 0;
        } else {
            const std::uint32_t raw = read32(rdram, base + off);
            same = same && std::memcmp(&raw, &field, 4) == 0;
        }
    }
    template <class T>
    void operator()(std::uint32_t off, const nm::native_data::GuestPtr<T>& field) noexcept {
        const std::uint32_t raw = read32(rdram, base + off);
        same = same && std::memcmp(&raw, &field.addr, 4) == 0;
    }
    template <class T, std::size_t N, std::enable_if_t<is_scalar_field<T>, int> = 0>
    void operator()(std::uint32_t off, const std::array<T, N>& arr) noexcept {
        for (std::size_t i = 0; i < N; ++i) (*this)(off + static_cast<std::uint32_t>(i * sizeof(T)), arr[i]);
    }
};

// Compile-time audit of a field list: fields must follow one another with no hole and no overlap,
// starting at offset 0. `end` is the offset just past the last field.
struct CoverageOp {
    std::size_t end = 0;
    std::size_t fields = 0;
    bool contiguous = true;

    template <class T>
    constexpr void operator()(std::uint32_t off, const T&) noexcept {
        contiguous = contiguous && static_cast<std::size_t>(off) == end;
        end = static_cast<std::size_t>(off) + sizeof(T);
        ++fields;
    }
};

}  // namespace detail

// -------------------------------------------------------------------------------------------------
// Wrestler: 226 members, 0x358 bytes (ref/nm_native_structs_draft.h:91).
// Extent: ref/nm_views.h:2222 (WrestlerView::kStride); ref/native_rom_hook_orig_ring.cpp:560 (mem_zero_bytes of one record).
// -------------------------------------------------------------------------------------------------
template <class Op, class Record,
          std::enable_if_t<std::is_same_v<std::remove_const_t<Record>, nm::native_data::Wrestler>, int> = 0>
constexpr void for_each_field(Op& op, Record& s) {
    op(0x000u, s.link_slot);                // s32, word
    op(0x004u, s.partner_slot);             // s32, word
    op(0x008u, s.target_slot);              // s32, word
    op(0x00Cu, s.partner_slot_c);           // s32, word
    op(0x010u, s.last_hopped);              // s32, word
    op(0x014u, s.state);                    // s32, word
    op(0x018u, s.phase);                    // s32, word
    op(0x01Cu, s.prev_state);               // s32, word
    op(0x020u, s.prev_phase);               // s32, word
    op(0x024u, s.travel_angle);             // s32, word
    op(0x028u, s.run_heading);              // s32, word
    op(0x02Cu, s.wanted_facing);            // s32, word
    op(0x030u, s.team_partner_slot);        // s32, word
    op(0x034u, s.team_man_slot);            // s32, word
    op(0x038u, s.move_tally_index);         // s32, word
    op(0x03Cu, s.ladder);                   // s32, word
    op(0x040u, s.side);                     // s32, word
    op(0x044u, s.contact_44);               // s32, word
    op(0x048u, s.rung);                     // s32, word
    op(0x04Cu, s.apron_turn_steps);         // s32, word
    op(0x050u, s.dive_target);              // s32, word
    op(0x054u, s.out_of_place_count);       // s32, word
    op(0x058u, s.unknown_58);               // s32, word
    op(0x05Cu, s.state_file);               // s32, word
    op(0x060u, s.zone_index);               // s32, word
    op(0x064u, s.body_quadrant);            // s32, word
    op(0x068u, s.touching);                 // u32, word
    op(0x06Cu, s.fouled_slot);              // s32, word
    op(0x070u, s.reversal_flags);           // s32, word
    op(0x074u, s.hit_flags);                // s32, word
    op(0x078u, s.grab_flags);               // s32, word
    op(0x07Cu, s.reversed_move_bits);       // s32, word
    op(0x080u, s.flags_80);                 // u16, halfword (^2)
    op(0x082u, s.area_bits);                // u16, halfword (^2)
    op(0x084u, s.state_counter);            // u16, halfword (^2)
    op(0x086u, s.run_flags);                // u16, halfword (^2)
    op(0x088u, s.flags_88);                 // u16, halfword (^2)
    op(0x08Au, s.flags_8a);                 // u16, halfword (^2)
    op(0x08Cu, s.flags_8c);                 // u16, halfword (^2)
    op(0x08Eu, s.flags_8e);                 // u16, halfword (^2)
    op(0x090u, s.flags_90);                 // u16, halfword (^2)
    op(0x092u, s.aftermath_bits);           // u16, halfword (^2)
    op(0x094u, s.match_flags);              // u16, halfword (^2)
    op(0x096u, s.tag_bits);                 // u16, halfword (^2)
    op(0x098u, s.apron_stick_bits);         // u16, halfword (^2)
    op(0x09Au, s.dive_side_mask);           // u16, halfword (^2)
    op(0x09Cu, s.break_flags);              // u16, halfword (^2)
    op(0x09Eu, s.slot);                     // s16, halfword (^2)
    op(0x0A0u, s.superstar);                // u16, halfword (^2)
    op(0x0A2u, s.anim_frames_left);         // s16, halfword (^2)
    op(0x0A4u, s.anim_frame);               // s16, halfword (^2)
    op(0x0A6u, s.anim_file);                // s16, halfword (^2)
    op(0x0A8u, s.state_steps);              // u16, halfword (^2)
    op(0x0AAu, s.stamina);                  // s16, halfword (^2)
    op(0x0ACu, s.stamina_max);              // s16, halfword (^2)
    op(0x0AEu, s.spirit);                   // s16, halfword (^2)
    op(0x0B0u, s.special_timer);            // s16, halfword (^2)
    op(0x0B2u, s.slide_steps);              // s16, halfword (^2)
    op(0x0B4u, s.down_timer);               // s16, halfword (^2)
    op(0x0B6u, s.spirit_floor);             // s16, halfword (^2)
    op(0x0B8u, s.unknown_b8);               // s16, halfword (^2)
    op(0x0BAu, s.times_pinned);             // s16, halfword (^2)
    op(0x0BCu, s.unknown_bc);               // s16, halfword (^2)
    op(0x0BEu, s.punishment_count);         // s16, halfword (^2)
    op(0x0C0u, s.meter_bit5_timer);         // s16, halfword (^2)
    op(0x0C2u, s.gap_0c2);                  // gap, 2 byte(s), copied verbatim
    op(0x0C4u, s.unknown_c4);               // s32, word
    op(0x0C8u, s.rest_counter);             // u16, halfword (^2)
    op(0x0CAu, s.lying_hit_total);          // s16, halfword (^2)
    op(0x0CCu, s.corner);                   // s16, halfword (^2)
    op(0x0CEu, s.recovery_level);           // s16, halfword (^2)
    op(0x0D0u, s.flight_frames);            // s16, halfword (^2)
    op(0x0D2u, s.turn_steps);               // s16, halfword (^2)
    op(0x0D4u, s.gap_0d4);                  // gap, 2 byte(s), copied verbatim
    op(0x0D6u, s.move_value);               // s16, halfword (^2)
    op(0x0D8u, s.rumble_entrant);           // u16, halfword (^2)
    op(0x0DAu, s.unknown_da);               // u16, halfword (^2)
    op(0x0DCu, s.legal_time);               // s16, halfword (^2)
    op(0x0DEu, s.tag_stamina);              // s16, halfword (^2)
    op(0x0E0u, s.climb_hold_steps);         // u16, halfword (^2)
    op(0x0E2u, s.ended_pose);               // s8, byte (^3)
    op(0x0E3u, s.timed_flag);               // s8, byte (^3)
    op(0x0E4u, s.roll_factor);              // s8, byte (^3)
    op(0x0E5u, s.lying_hit_count);          // u8, byte (^3)
    op(0x0E6u, s.gap_0e6);                  // gap, 1 byte(s), copied verbatim
    op(0x0E7u, s.hurt_part);                // s8, byte (^3)
    op(0x0E8u, s.unknown_e8);               // s8, byte (^3)
    op(0x0E9u, s.control_flags);            // u8, byte (^3)
    op(0x0EAu, s.dive_flags);               // u8, byte (^3)
    op(0x0EBu, s.grapple_flags);            // u8, byte (^3)
    op(0x0ECu, s.posture);                  // u8, byte (^3)
    op(0x0EDu, s.attack_input);             // u8, byte (^3)
    op(0x0EEu, s.meter_flags);              // u8, byte (^3)
    op(0x0EFu, s.held_flags);               // u8, byte (^3)
    op(0x0F0u, s.tie_up_bits);              // u8, byte (^3)
    op(0x0F1u, s.run_in_bits);              // u8, byte (^3)
    op(0x0F2u, s.tag_flags);                // u8, byte (^3)
    op(0x0F3u, s.look_bits);                // u8, byte (^3)
    op(0x0F4u, s.turnbuckle_bits);          // u8, byte (^3)
    op(0x0F5u, s.state_byte_f5);            // u8, byte (^3)
    op(0x0F6u, s.state_bits_f6);            // u8, byte (^3)
    op(0x0F7u, s.cage_bits);                // u8, byte (^3)
    op(0x0F8u, s.rumble_index);             // u8, byte (^3)
    op(0x0F9u, s.byte_f9);                  // u8, byte (^3)
    op(0x0FAu, s.gap_0fa);                  // gap, 2 byte(s), copied verbatim
    op(0x0FCu, s.x);                        // f32, raw IEEE-754 bits
    op(0x100u, s.y);                        // f32, raw IEEE-754 bits
    op(0x104u, s.z);                        // f32, raw IEEE-754 bits
    op(0x108u, s.angle_108);                // s32, word
    op(0x10Cu, s.facing);                   // s32, word
    op(0x110u, s.angle_110);                // s32, word
    op(0x114u, s.body_quad_x);              // f32, raw IEEE-754 bits
    op(0x118u, s.pos_y_118);                // f32, raw IEEE-754 bits
    op(0x11Cu, s.body_quad_z);              // f32, raw IEEE-754 bits
    op(0x120u, s.body_pts);                 // f32[81], body/grab/target points
    op(0x264u, s.walk_target_x);            // f32, raw IEEE-754 bits
    op(0x268u, s.walk_target_y);            // f32, raw IEEE-754 bits
    op(0x26Cu, s.walk_target_z);            // f32, raw IEEE-754 bits
    op(0x270u, s.walk_mid_x);               // f32, raw IEEE-754 bits
    op(0x274u, s.walk_mid_y);               // f32, raw IEEE-754 bits
    op(0x278u, s.walk_mid_z);               // f32, raw IEEE-754 bits
    op(0x27Cu, s.walk_end_x);               // f32, raw IEEE-754 bits
    op(0x280u, s.walk_end_y);               // f32, raw IEEE-754 bits
    op(0x284u, s.walk_end_z);               // f32, raw IEEE-754 bits
    op(0x288u, s.slide_x);                  // f32, raw IEEE-754 bits
    op(0x28Cu, s.dive_height_step);         // f32, raw IEEE-754 bits
    op(0x290u, s.slide_z);                  // f32, raw IEEE-754 bits
    op(0x294u, s.gap_294);                  // gap, 4 byte(s), copied verbatim
    op(0x298u, s.slide_turn);               // s32, word
    op(0x29Cu, s.gap_29c);                  // gap, 4 byte(s), copied verbatim
    op(0x2A0u, s.landing_x);                // f32, raw IEEE-754 bits
    op(0x2A4u, s.landing_y);                // f32, raw IEEE-754 bits
    op(0x2A8u, s.landing_z);                // f32, raw IEEE-754 bits
    op(0x2ACu, s.word_2ac);                 // s32, word
    op(0x2B0u, s.join_heading);             // s32, word
    op(0x2B4u, s.word_2b4);                 // s32, word
    op(0x2B8u, s.target_distance);          // f32, raw IEEE-754 bits
    op(0x2BCu, s.walk_progress);            // f32, raw IEEE-754 bits
    op(0x2C0u, s.walk_progress_step);       // f32, raw IEEE-754 bits
    op(0x2C4u, s.body_part_health);         // f32[6], body-part health
    op(0x2DCu, s.vertical_speed);           // f32, raw IEEE-754 bits
    op(0x2E0u, s.gravity);                  // f32, raw IEEE-754 bits
    op(0x2E4u, s.match_info);               // GuestPtr, raw 32-bit N64 address
    op(0x2E8u, s.anim_rec);                 // u8[0x1A], anim details block
    op(0x302u, s.file_frames);              // s16, halfword (^2)
    op(0x304u, s.move_owner);               // s8, byte (^3)
    op(0x305u, s.gap_305);                  // gap, 1 byte(s), copied verbatim
    op(0x306u, s.move_306);                 // u16, halfword (^2)
    op(0x308u, s.move_index);               // s16, halfword (^2)
    op(0x30Au, s.move);                     // s16, halfword (^2)
    op(0x30Cu, s.move_variant);             // u16, halfword (^2)
    op(0x30Eu, s.move_30e);                 // u16, halfword (^2)
    op(0x310u, s.move_record);              // GuestPtr, raw 32-bit N64 address
    op(0x314u, s.taken_move_owner);         // u8, byte (^3)
    op(0x315u, s.gap_315);                  // gap, 1 byte(s), copied verbatim
    op(0x316u, s.taken_move_306);           // u16, halfword (^2)
    op(0x318u, s.taken_move_index);         // u16, halfword (^2)
    op(0x31Au, s.taken_move);               // u16, halfword (^2)
    op(0x31Cu, s.taken_move_variant);       // u16, halfword (^2)
    op(0x31Eu, s.taken_move_30e);           // u16, halfword (^2)
    op(0x320u, s.taken_rec);                // u8[0x1C], copied MoveRecord bytes 0x00..0x1B
    op(0x33Cu, s.alt_damage_move_id);       // s16, halfword (^2)
    op(0x33Eu, s.gap_33e);                  // gap, 2 byte(s), copied verbatim
    op(0x340u, s.taken_record_flags);       // s32, word
    op(0x344u, s.move_tally);               // s32, word
    op(0x348u, s.nearest_wall);             // GuestPtr, raw 32-bit N64 address
    op(0x34Cu, s.second_wall);              // GuestPtr, raw 32-bit N64 address
    op(0x350u, s.zone_override);            // s32, word
    op(0x354u, s.pull_wall);                // GuestPtr, raw 32-bit N64 address
}

// -------------------------------------------------------------------------------------------------
// MatchInfo: 22 members, 0x40 bytes (ref/nm_native_structs_draft.h:411).
// Extent: ref/nm_constants.h:85 (kMatchInfo); ref/native_rom_hook_orig_ring.cpp:587 (table index * kMatchInfo).
// -------------------------------------------------------------------------------------------------
template <class Op, class Record,
          std::enable_if_t<std::is_same_v<std::remove_const_t<Record>, nm::native_data::MatchInfo>, int> = 0>
constexpr void for_each_field(Op& op, Record& s) {
    for (std::uint32_t i = 0u; i < 0x1Bu; ++i) { op(i, s.bytes_00_1a[i]); }
    op(0x01Bu, s.pad_1b);
    op(0x01Cu, s.move_word_0);
    op(0x01Eu, s.param_1e);
    op(0x01Fu, s.param_1f);
    op(0x020u, s.move_word_1);
    op(0x022u, s.param_22);
    op(0x023u, s.param_23);
    op(0x024u, s.param_24);
    op(0x025u, s.param_25);
    op(0x026u, s.param_26);
    op(0x027u, s.param_27);
    op(0x028u, s.ai_word_0);
    op(0x02Au, s.ai_word_1);
    op(0x02Cu, s.ai_word_2);
    op(0x02Eu, s.ai_word_3);
    op(0x030u, s.ai_byte_0);
    op(0x031u, s.ai_byte_1);
    op(0x032u, s.ai_byte_2);
    op(0x033u, s.ai_byte_3);
    op(0x034u, s.ability_bits);
    op(0x038u, s.move_bits);
    op(0x03Cu, s.special_move_bits);
    op(0x03Eu, s.extra_byte);
    op(0x03Fu, s.pad_3f);
}

// -------------------------------------------------------------------------------------------------
// StepContext: 15 members, 0x40 bytes (ref/nm_native_structs_draft.h:451).
// Extent: named extent only; record stride not proven in ref/ (lower bound).
// -------------------------------------------------------------------------------------------------
template <class Op, class Record,
          std::enable_if_t<std::is_same_v<std::remove_const_t<Record>, nm::native_data::StepContext>, int> = 0>
constexpr void for_each_field(Op& op, Record& s) {
    op(0x000u, s.slot);                     // s32, word
    op(0x004u, s.target_slot);              // s32, word
    op(0x008u, s.gap_008);                  // gap, 12 byte(s), copied verbatim
    op(0x014u, s.taunt_input);              // s32, word
    op(0x018u, s.gap_018);                  // gap, 8 byte(s), copied verbatim
    op(0x020u, s.controls_held);            // u16, halfword (^2)
    op(0x022u, s.controls_pressed);         // u16, halfword (^2)
    op(0x024u, s.stick_heading);            // s32, word
    op(0x028u, s.word_28);                  // u16, halfword (^2)
    op(0x02Au, s.gap_02a);                  // gap, 2 byte(s), copied verbatim
    op(0x02Cu, s.his_record);               // GuestPtr, raw 32-bit N64 address
    op(0x030u, s.target_record);            // GuestPtr, raw 32-bit N64 address
    op(0x034u, s.other_record_1);           // GuestPtr, raw 32-bit N64 address
    op(0x038u, s.other_record_2);           // GuestPtr, raw 32-bit N64 address
    op(0x03Cu, s.other_record_3);           // GuestPtr, raw 32-bit N64 address
}

// -------------------------------------------------------------------------------------------------
// AiRecord: 54 members, 0xB0 bytes (ref/nm_native_structs_draft.h:480).
// Extent: ref/native_ringstage_cpu.inc:43 (ai_records + slot * 0xB0).
// -------------------------------------------------------------------------------------------------
template <class Op, class Record,
          std::enable_if_t<std::is_same_v<std::remove_const_t<Record>, nm::native_data::AiRecord>, int> = 0>
constexpr void for_each_field(Op& op, Record& s) {
    op(0x000u, s.plan);                     // s32, word
    op(0x004u, s.plan_step);                // s32, word
    op(0x008u, s.plan_substep);             // s32, word
    op(0x00Cu, s.buttons_held);             // u16, halfword (^2)
    op(0x00Eu, s.buttons_pressed);          // u16, halfword (^2)
    op(0x010u, s.built_buttons);            // u16, halfword (^2)
    op(0x012u, s.gap_012);                  // gap, 1 byte(s), copied verbatim
    op(0x013u, s.special_byte_13);          // s8, byte (^3)
    op(0x014u, s.special_byte_14);          // s8, byte (^3)
    op(0x015u, s.gap_015);                  // gap, 3 byte(s), copied verbatim
    op(0x018u, s.step_counter);             // s32, word
    op(0x01Cu, s.difficulty);               // s32, word
    op(0x020u, s.skill_chance);             // s32, word
    op(0x024u, s.own_situation);            // s32, word
    op(0x028u, s.body_part_estimate_0);
    op(0x02Cu, s.body_part_estimate_1);
    op(0x030u, s.body_part_estimate_2);
    op(0x034u, s.body_part_estimate_3);
    op(0x038u, s.body_part_estimate_4);
    op(0x03Cu, s.own_stamina_estimate);     // s16, halfword (^2)
    op(0x03Eu, s.own_spirit_estimate);      // s16, halfword (^2)
    op(0x040u, s.own_quadrant);             // s16, halfword (^2)
    op(0x042u, s.own_vector_quadrant);      // s16, halfword (^2)
    op(0x044u, s.own_last_state);           // s16, halfword (^2)
    op(0x046u, s.gap_046);                  // gap, 2 byte(s), copied verbatim
    op(0x048u, s.target_situation);         // s32, word
    op(0x04Cu, s.target_stamina_estimate);  // s16, halfword (^2)
    op(0x04Eu, s.target_spirit_estimate);   // s16, halfword (^2)
    op(0x050u, s.target_down_time);         // s16, halfword (^2)
    op(0x052u, s.target_corner);            // s16, halfword (^2)
    op(0x054u, s.target_vector_quadrant);   // s16, halfword (^2)
    op(0x056u, s.target_state_at_plan);     // s16, halfword (^2)
    op(0x058u, s.gap_058);                  // gap, 4 byte(s), copied verbatim
    op(0x05Cu, s.word_5c);                  // s16, halfword (^2)
    op(0x05Eu, s.punishment_countdown);     // s16, halfword (^2)
    op(0x060u, s.estimate_of_68);           // f32, raw IEEE-754 bits
    op(0x064u, s.heading);                  // s32, word
    op(0x068u, s.target_distance);          // f32, raw IEEE-754 bits
    op(0x06Cu, s.corner_distance);          // f32, raw IEEE-754 bits
    op(0x070u, s.corner_distance_1);        // f32, raw IEEE-754 bits
    op(0x074u, s.corner_distance_2);        // f32, raw IEEE-754 bits
    op(0x078u, s.corner_distance_3);        // f32, raw IEEE-754 bits
    op(0x07Cu, s.reach_distance);           // f32, raw IEEE-754 bits
    op(0x080u, s.ai_flags);                 // u8, byte (^3)
    op(0x081u, s.gap_081);                  // gap, 1 byte(s), copied verbatim
    op(0x082u, s.place_bits);               // u16, halfword (^2)
    op(0x084u, s.choice_bits);              // u16, halfword (^2)
    op(0x086u, s.follow_up_plan);           // s16, halfword (^2)
    op(0x088u, s.move_list);                // s32, word
    op(0x08Cu, s.level_values);             // s32, word
    op(0x090u, s.reading_90);               // f32, raw IEEE-754 bits
    op(0x094u, s.gap_094);                  // gap, 6 byte(s), copied verbatim
    op(0x09Au, s.plan_counter_9a);          // s16, halfword (^2)
    op(0x09Cu, s.plan_step_count);          // s32, word
    op(0x0A0u, s.plan_distance);            // f32, raw IEEE-754 bits
    op(0x0A4u, s.plan_point_x);             // f32, raw IEEE-754 bits
    op(0x0A8u, s.plan_point_y);             // s32, word
    op(0x0ACu, s.plan_point_z);             // f32, raw IEEE-754 bits
}

// -------------------------------------------------------------------------------------------------
// MenuRow: 34 members, 0x88 bytes (ref/nm_native_structs_draft.h:811).
// Extent: ref/nm_views.h:1090 (MenuRowView::kStride).
// -------------------------------------------------------------------------------------------------
template <class Op, class Record,
          std::enable_if_t<std::is_same_v<std::remove_const_t<Record>, nm::native_data::MenuRow>, int> = 0>
constexpr void for_each_field(Op& op, Record& s) {
    op(0x000u, s.gap_000);                  // gap, 8 byte(s), copied verbatim
    op(0x008u, s.row_word_8);               // s32, word
    op(0x00Cu, s.gap_00c);                  // gap, 12 byte(s), copied verbatim
    op(0x018u, s.row_word_18);              // s32, word
    op(0x01Cu, s.gap_01c);                  // gap, 36 byte(s), copied verbatim
    op(0x040u, s.x);                        // f32, raw IEEE-754 bits
    op(0x044u, s.y);                        // f32, raw IEEE-754 bits
    op(0x048u, s.slide_offset);             // s16, halfword (^2)
    op(0x04Au, s.flags);                    // u16, halfword (^2)
    op(0x04Cu, s.choice);                   // s8, byte (^3)
    op(0x04Du, s.value);                    // s8, byte (^3)
    op(0x04Eu, s.stored_choice);            // u8, byte (^3)
    op(0x04Fu, s.slide_speed);              // u8, byte (^3)
    op(0x050u, s.bar_position);             // s16, halfword (^2)
    op(0x052u, s.gap_052);                  // gap, 2 byte(s), copied verbatim
    op(0x054u, s.wobble_phase);             // s16, halfword (^2)
    op(0x056u, s.alpha);                    // u8, byte (^3)
    op(0x057u, s.unlit);                    // u8, byte (^3)
    op(0x058u, s.gap_058);                  // gap, 2 byte(s), copied verbatim
    op(0x05Au, s.help_text);                // u16, halfword (^2)
    op(0x05Cu, s.word_5c);                  // u16, halfword (^2)
    op(0x05Eu, s.layer);                    // u16, halfword (^2)
    op(0x060u, s.label);                    // u16, halfword (^2)
    op(0x062u, s.kind_data);                // u16, halfword (^2)
    op(0x064u, s.def);                      // GuestPtr, raw 32-bit N64 address
    op(0x068u, s.style);                    // GuestPtr, raw 32-bit N64 address
    op(0x06Cu, s.draw_object);              // s32, word
    op(0x070u, s.gap_070);                  // gap, 4 byte(s), copied verbatim
    op(0x074u, s.list_top);                 // s16, halfword (^2)
    op(0x076u, s.list_count);               // s16, halfword (^2)
    op(0x078u, s.word_78);                  // s16, halfword (^2)
    op(0x07Au, s.word_7a);                  // s16, halfword (^2)
    op(0x07Cu, s.word_7c);                  // u16, halfword (^2)
    op(0x07Eu, s.gap_07e);                  // gap, 10 byte(s), copied verbatim
}

// -------------------------------------------------------------------------------------------------
// MenuScreen: 18 members, 0x138 bytes (ref/nm_native_structs_draft.h:911).
// Extent: ref/native_rom_hook_orig_menus.cpp:655 (menu_records + screen_idx * 0x138).
// -------------------------------------------------------------------------------------------------
template <class Op, class Record,
          std::enable_if_t<std::is_same_v<std::remove_const_t<Record>, nm::native_data::MenuScreen>, int> = 0>
constexpr void for_each_field(Op& op, Record& s) {
    op(0x000u, s.page_entry);               // GuestPtr, raw 32-bit N64 address
    op(0x004u, s.cursor);                   // s16, halfword (^2)
    op(0x006u, s.cleared_at_start);         // s16, halfword (^2)
    op(0x008u, s.gap_008);                  // gap, 2 byte(s), copied verbatim
    op(0x00Au, s.moving);                   // u16, halfword (^2)
    op(0x00Cu, s.x_offset);                 // s16, halfword (^2)
    op(0x00Eu, s.ease_value);               // u16, halfword (^2)
    op(0x010u, s.gap_010);                  // gap, 2 byte(s), copied verbatim
    op(0x012u, s.ease_step);                // u16, halfword (^2)
    op(0x014u, s.rows);                     // GuestPtr, raw 32-bit N64 address
    op(0x018u, s.gap_018);                  // gap, 64 byte(s), copied verbatim
    op(0x058u, s.bone);                     // u8, byte (^3)
    op(0x059u, s.gap_059);                  // gap, 3 byte(s), copied verbatim
    op(0x05Cu, s.draw_state);               // s32, word
    op(0x060u, s.gap_060);                  // gap, 20 byte(s), copied verbatim
    op(0x074u, s.matrix);                   // u8, byte (^3)
    op(0x075u, s.gap_075);                  // gap, 191 byte(s), copied verbatim
    op(0x134u, s.draw_state_134);           // s32, word
}

// -------------------------------------------------------------------------------------------------
// HudSprite: 10 members, 0x18 bytes (ref/nm_native_structs_draft.h:952).
// Extent: ref/nm_views.h:848 (HudSpriteView::kStride).
// -------------------------------------------------------------------------------------------------
template <class Op, class Record,
          std::enable_if_t<std::is_same_v<std::remove_const_t<Record>, nm::native_data::HudSprite>, int> = 0>
constexpr void for_each_field(Op& op, Record& s) {
    op(0x000u, s.x);                        // s16, halfword (^2)
    op(0x002u, s.y);                        // s16, halfword (^2)
    op(0x004u, s.anchor_x);                 // f32, raw IEEE-754 bits
    op(0x008u, s.anchor_y);                 // f32, raw IEEE-754 bits
    op(0x00Cu, s.scale_x);                  // f32, raw IEEE-754 bits
    op(0x010u, s.scale_y);                  // f32, raw IEEE-754 bits
    op(0x014u, s.red);                      // u8, byte (^3)
    op(0x015u, s.green);                    // u8, byte (^3)
    op(0x016u, s.blue);                     // u8, byte (^3)
    op(0x017u, s.alpha);                    // u8, byte (^3)
}

// -------------------------------------------------------------------------------------------------
// TitleRecord: 38 scalar members (6 x 6 history fields + holder_u + state), 0x34 bytes.
// -------------------------------------------------------------------------------------------------
template <class Op, class Record,
          std::enable_if_t<std::is_same_v<std::remove_const_t<Record>, nm::native_data::TitleRecord>, int> = 0>
constexpr void for_each_field(Op& op, Record& s) {
    for (u32 i = 0; i < 6u; ++i) {
        const u32 base = i * 8u;
        op(base + 0x0u, s.entries[i].holder);
        op(base + 0x2u, s.entries[i].b2);
        op(base + 0x3u, s.entries[i].b3);
        op(base + 0x4u, s.entries[i].b4);
        op(base + 0x5u, s.entries[i].b5);
        op(base + 0x6u, s.entries[i].days);
    }
    op(0x030u, s.holder_u);                 // u16, halfword (^2)
    op(0x032u, s.state);                    // u16, halfword (^2)
}

// -------------------------------------------------------------------------------------------------
// PresetRecord: 15 members (with superstar[4] expanded), 0x22 bytes.
// -------------------------------------------------------------------------------------------------
template <class Op, class Record,
          std::enable_if_t<std::is_same_v<std::remove_const_t<Record>, nm::native_data::PresetRecord>, int> = 0>
constexpr void for_each_field(Op& op, Record& s) {
    op(0x000u, s.title_slot);
    op(0x001u, s.pad_01);
    op(0x002u, s.superstars[0]);
    op(0x004u, s.superstars[1]);
    op(0x006u, s.superstars[2]);
    op(0x008u, s.superstars[3]);
    op(0x00Au, s.costumes);
    op(0x00Eu, s.mode);
    op(0x00Fu, s.rules_bytes);
    op(0x01Bu, s.pad_1b);
    op(0x01Cu, s.arena);
    op(0x01Du, s.rules);
    op(0x01Eu, s.kind);
    op(0x01Fu, s.pad_1f);
    op(0x020u, s.flags);
}

// -------------------------------------------------------------------------------------------------
// SceneActor: 70 members, 0x318 bytes (ref/nm_native_structs_draft.h:1054).
// Extent: ref/nm_views.h:1782 (SceneActorView::kStride).
// -------------------------------------------------------------------------------------------------
template <class Op, class Record,
          std::enable_if_t<std::is_same_v<std::remove_const_t<Record>, nm::native_data::SceneActor>, int> = 0>
constexpr void for_each_field(Op& op, Record& s) {
    op(0x000u, s.moveset_flags);            // s32, word
    op(0x004u, s.gap_004);                  // gap, 584 byte(s), copied verbatim
    op(0x24Cu, s.move_slot_0);              // u16, halfword (^2)
    op(0x24Eu, s.move_slot_1);              // u16, halfword (^2)
    op(0x250u, s.move_slot_2);              // u16, halfword (^2)
    op(0x252u, s.move_flags);               // u16, halfword (^2)
    op(0x254u, s.x);                        // f32, raw IEEE-754 bits
    op(0x258u, s.y);                        // f32, raw IEEE-754 bits
    op(0x25Cu, s.z);                        // f32, raw IEEE-754 bits
    op(0x260u, s.facing);                   // s32, word
    op(0x264u, s.wanted_superstar);         // s16, halfword (^2)
    op(0x266u, s.loaded_superstar);         // s16, halfword (^2)
    op(0x268u, s.mode_value_268);           // s16, halfword (^2)
    op(0x26Au, s.item_flags);               // u16, halfword (^2)
    op(0x26Cu, s.costume);                  // s16, halfword (^2)
    op(0x26Eu, s.mode_value_26e);           // s16, halfword (^2)
    op(0x270u, s.built_looks);              // u8, byte (^3)
    op(0x271u, s.gap_271);                  // gap, 56 byte(s), copied verbatim
    op(0x2A9u, s.built_weapon);             // s8, byte (^3)
    op(0x2AAu, s.gap_2aa);                  // gap, 2 byte(s), copied verbatim
    op(0x2ACu, s.built_photo);              // s8, byte (^3)
    op(0x2ADu, s.gap_2ad);                  // gap, 2 byte(s), copied verbatim
    op(0x2AFu, s.wanted_looks);             // u8, byte (^3)
    op(0x2B0u, s.gap_2b0);                  // gap, 2 byte(s), copied verbatim
    op(0x2B2u, s.wanted_ring_attire);       // u8, byte (^3)
    op(0x2B3u, s.wanted_ring_attire_colour_1);// s8, byte (^3)
    op(0x2B4u, s.wanted_ring_attire_colour_2);// s8, byte (^3)
    op(0x2B5u, s.wanted_upper_body);        // s8, byte (^3)
    op(0x2B6u, s.gap_2b6);                  // gap, 2 byte(s), copied verbatim
    op(0x2B8u, s.wanted_entrance_attire);   // s8, byte (^3)
    op(0x2B9u, s.gap_2b9);                  // gap, 23 byte(s), copied verbatim
    op(0x2D0u, s.wanted_left_elbow);        // s8, byte (^3)
    op(0x2D1u, s.wanted_left_elbow_colour); // s8, byte (^3)
    op(0x2D2u, s.wanted_left_elbow_2);      // s8, byte (^3)
    op(0x2D3u, s.wanted_right_elbow);       // s8, byte (^3)
    op(0x2D4u, s.wanted_right_elbow_colour);// s8, byte (^3)
    op(0x2D5u, s.wanted_right_elbow_2);     // s8, byte (^3)
    op(0x2D6u, s.gap_2d6);                  // gap, 3 byte(s), copied verbatim
    op(0x2D9u, s.wanted_left_knee);         // s8, byte (^3)
    op(0x2DAu, s.wanted_left_knee_colour);  // s8, byte (^3)
    op(0x2DBu, s.wanted_left_knee_2);       // s8, byte (^3)
    op(0x2DCu, s.wanted_right_knee);        // s8, byte (^3)
    op(0x2DDu, s.wanted_right_knee_colour); // s8, byte (^3)
    op(0x2DEu, s.wanted_right_knee_2);      // s8, byte (^3)
    op(0x2DFu, s.gap_2df);                  // gap, 9 byte(s), copied verbatim
    op(0x2E8u, s.weapon);                   // s8, byte (^3)
    op(0x2E9u, s.wanted_looks_3a);          // s8, byte (^3)
    op(0x2EAu, s.wanted_looks_3b);          // s8, byte (^3)
    op(0x2EBu, s.wanted_photo);             // s8, byte (^3)
    op(0x2ECu, s.gap_2ec);                  // gap, 2 byte(s), copied verbatim
    op(0x2EEu, s.built_size);               // s16, halfword (^2)
    op(0x2F0u, s.wanted_size);              // s16, halfword (^2)
    op(0x2F2u, s.animation);                // s16, halfword (^2)
    op(0x2F4u, s.anim_file);                // s16, halfword (^2)
    op(0x2F6u, s.frame);                    // s16, halfword (^2)
    op(0x2F8u, s.start_frame);              // s16, halfword (^2)
    op(0x2FAu, s.length);                   // s16, halfword (^2)
    op(0x2FCu, s.load_countdown);           // s16, halfword (^2)
    op(0x2FEu, s.wanted_animation);         // s16, halfword (^2)
    op(0x300u, s.anim_change);              // s16, halfword (^2)
    op(0x302u, s.last_file);                // u16, halfword (^2)
    op(0x304u, s.show_request);             // u16, halfword (^2)
    op(0x306u, s.gap_306);                  // gap, 2 byte(s), copied verbatim
    op(0x308u, s.draw_flags);               // s32, word
    op(0x30Cu, s.light_request);            // s16, halfword (^2)
    op(0x30Eu, s.gap_30e);                  // gap, 2 byte(s), copied verbatim
    op(0x310u, s.light_310);                // u8, byte (^3)
    op(0x311u, s.light_311);                // u8, byte (^3)
    op(0x312u, s.light_dir_x);              // s16, halfword (^2)
    op(0x314u, s.light_dir_y);              // s16, halfword (^2)
    op(0x316u, s.light_dir_z);              // s16, halfword (^2)
}

// -------------------------------------------------------------------------------------------------
// MatchObject: 46 members, 0xB4 bytes (ref/nm_native_structs_draft.h:560).
// Extent: ref/native_rom_match.cpp:2110 (object index * 0xB4).
// -------------------------------------------------------------------------------------------------
template <class Op, class Record,
          std::enable_if_t<std::is_same_v<std::remove_const_t<Record>, nm::native_data::MatchObject>, int> = 0>
constexpr void for_each_field(Op& op, Record& s) {
    op(0x000u, s.holder);                   // s32, word
    op(0x004u, s.kind);                     // s32, word
    op(0x008u, s.held_by);                  // s32, word
    op(0x00Cu, s.last_holder);              // s32, word
    op(0x010u, s.link_10);                  // s32, word
    op(0x014u, s.climber_side_0);           // s32, word
    op(0x018u, s.climber_side_1);           // s32, word
    op(0x01Cu, s.tip_count);                // s32, word
    op(0x020u, s.flags);                    // u16, halfword (^2)
    op(0x022u, s.gap_022);                  // gap, 2 byte(s), copied verbatim
    op(0x024u, s.wobble_time);              // s32, word
    op(0x028u, s.wobble_x);                 // f32, raw IEEE-754 bits
    op(0x02Cu, s.wobble_y);                 // f32, raw IEEE-754 bits
    op(0x030u, s.wobble_z);                 // f32, raw IEEE-754 bits
    op(0x034u, s.kept_angle_34);            // s32, word
    op(0x038u, s.kept_angle_38);            // s32, word
    op(0x03Cu, s.kept_angle_3c);            // s32, word
    op(0x040u, s.kept_angle_40);            // s32, word
    op(0x044u, s.x);                        // f32, raw IEEE-754 bits
    op(0x048u, s.y);                        // f32, raw IEEE-754 bits
    op(0x04Cu, s.z);                        // f32, raw IEEE-754 bits
    op(0x050u, s.angle_50);                 // s32, word
    op(0x054u, s.angle_54);                 // s32, word
    op(0x058u, s.angle_58);                 // s32, word
    op(0x05Cu, s.angle_5c);                 // s32, word
    op(0x060u, s.velocity_x);               // f32, raw IEEE-754 bits
    op(0x064u, s.velocity_y);               // f32, raw IEEE-754 bits
    op(0x068u, s.velocity_z);               // f32, raw IEEE-754 bits
    op(0x06Cu, s.spin_6c);                  // s32, word
    op(0x070u, s.spin_70);                  // s32, word
    op(0x074u, s.spin_74);                  // s32, word
    op(0x078u, s.spin);                     // f32, raw IEEE-754 bits
    op(0x07Cu, s.gravity);                  // f32, raw IEEE-754 bits
    op(0x080u, s.unknown_80);               // f32, raw IEEE-754 bits
    op(0x084u, s.unknown_84);               // f32, raw IEEE-754 bits
    op(0x088u, s.spin_step_88);             // f32, raw IEEE-754 bits
    op(0x08Cu, s.spin_step_8c);             // f32, raw IEEE-754 bits
    op(0x090u, s.spin_step_90);             // s32, word
    op(0x094u, s.spin_94);                  // s32, word
    op(0x098u, s.effect_speed_98);          // f32, raw IEEE-754 bits
    op(0x09Cu, s.effect_speed_9c);          // f32, raw IEEE-754 bits
    op(0x0A0u, s.effect_speed_a0);          // f32, raw IEEE-754 bits
    op(0x0A4u, s.effect_speed_a0_step);     // f32, raw IEEE-754 bits
    op(0x0A8u, s.kept_x);                   // f32, raw IEEE-754 bits
    op(0x0ACu, s.kept_y);                   // f32, raw IEEE-754 bits
    op(0x0B0u, s.kept_z);                   // f32, raw IEEE-754 bits
}

// -------------------------------------------------------------------------------------------------
// WallRecord: 17 members, 0x30 bytes (ref/nm_native_structs_draft.h:677).
// Extent: ref/native_arena_walls.cpp:67 (REC_SIZE = 0x30u).
// -------------------------------------------------------------------------------------------------
template <class Op, class Record,
          std::enable_if_t<std::is_same_v<std::remove_const_t<Record>, nm::native_data::WallRecord>, int> = 0>
constexpr void for_each_field(Op& op, Record& s) {
    op(0x000u, s.corner_x);                 // s16, halfword (^2)
    op(0x002u, s.corner0_y);                // u16, halfword (^2)
    op(0x004u, s.gap_004);                  // gap, 4 byte(s), copied verbatim
    op(0x008u, s.corner1_y);                // u16, halfword (^2)
    op(0x00Au, s.gap_00a);                  // gap, 4 byte(s), copied verbatim
    op(0x00Eu, s.corner2_y);                // u16, halfword (^2)
    op(0x010u, s.gap_010);                  // gap, 4 byte(s), copied verbatim
    op(0x014u, s.corner3_y);                // u16, halfword (^2)
    op(0x016u, s.gap_016);                  // gap, 2 byte(s), copied verbatim
    op(0x018u, s.normal_x);                 // f32, raw IEEE-754 bits
    op(0x01Cu, s.normal_y);                 // f32, raw IEEE-754 bits
    op(0x020u, s.normal_z);                 // f32, raw IEEE-754 bits
    op(0x024u, s.wall_number);              // u16, halfword (^2)
    op(0x026u, s.kind);                     // u16, halfword (^2)
    op(0x028u, s.flags);                    // u16, halfword (^2)
    op(0x02Au, s.gap_02a);                  // gap, 2 byte(s), copied verbatim
    op(0x02Cu, s.next);                     // s32, word
}

// -------------------------------------------------------------------------------------------------
// RopePush: 11 members, 0x28 bytes (ref/nm_native_structs_draft.h:654).
// Extent: ref/native_rom_sixman_a.cpp:586 ((side * 3 + strand) * 0x28u).
// -------------------------------------------------------------------------------------------------
template <class Op, class Record,
          std::enable_if_t<std::is_same_v<std::remove_const_t<Record>, nm::native_data::RopePush>, int> = 0>
constexpr void for_each_field(Op& op, Record& s) {
    op(0x000u, s.kind);                     // s16, halfword (^2)
    op(0x002u, s.frames);                   // s16, halfword (^2)
    op(0x004u, s.place);                    // s32, word
    op(0x008u, s.current_y);                // f32, raw IEEE-754 bits
    op(0x00Cu, s.current_z);                // f32, raw IEEE-754 bits
    op(0x010u, s.gap_010);                  // gap, 4 byte(s), copied verbatim
    op(0x014u, s.target_y);                 // f32, raw IEEE-754 bits
    op(0x018u, s.target_z);                 // f32, raw IEEE-754 bits
    op(0x01Cu, s.gap_01c);                  // gap, 4 byte(s), copied verbatim
    op(0x020u, s.step_y);                   // f32, raw IEEE-754 bits
    op(0x024u, s.step_z);                   // f32, raw IEEE-754 bits
}


// -------------------------------------------------------------------------------------------------
// EditorPage (0x14 bytes)
// -------------------------------------------------------------------------------------------------
template <class Op, class Record,
          std::enable_if_t<std::is_same_v<std::remove_const_t<Record>, nm::native_data::EditorPage>, int> = 0>
constexpr void for_each_field(Op& op, Record& s) {
    op(0x000u, s.cursor);
    op(0x004u, s.back_page);
    op(0x008u, s.enter);
    op(0x00Cu, s.leave);
    op(0x010u, s.run);
}

// -------------------------------------------------------------------------------------------------
// EditorState (0xCC8 bytes)
// -------------------------------------------------------------------------------------------------
template <class Op, class Record,
          std::enable_if_t<std::is_same_v<std::remove_const_t<Record>, nm::native_data::EditorState>, int> = 0>
constexpr void for_each_field(Op& op, Record& s) {
    op(0x000u, s.edit_kind);
    op(0x004u, s.stick_x);
    op(0x008u, s.stick_y);
    op(0x00Cu, s.held);
    op(0x00Eu, s.pressed);
    op(0x010u, s.released);
    op(0x012u, s.changed);
    op(0x014u, s.slow_repeat);
    op(0x016u, s.repeating);
    op(0x018u, s.page);
    op(0x01Cu, s.page_number);
    for (std::uint32_t i = 0u; i < 28u; ++i) {
        const std::uint32_t base = 0x020u + i * 0x14u;
        op(base + 0x00u, s.pages[i].cursor);
        op(base + 0x04u, s.pages[i].back_page);
        op(base + 0x08u, s.pages[i].enter);
        op(base + 0x0Cu, s.pages[i].leave);
        op(base + 0x10u, s.pages[i].run);
    }
    op(0x250u, s.music);
    op(0x252u, s.gap_252);
    op(0x258u, s.superstar);
    op(0x25Cu, s.costume);
    op(0x260u, s.state_260);
    op(0x264u, s.state_264);
    op(0x268u, s.gap_268);
    op(0x2B0u, s.profile_weight);
    op(0x2B2u, s.profile_height);
    op(0x2B3u, s.profile_music_flag);
    op(0x2B4u, s.profile_video_flag);
    op(0x2B5u, s.gap_2b5);
    for (std::uint32_t i = 0u; i < 139u; ++i) { op(0x2F6u + i * 2u, s.move_slots_arr[i]); }
    op(0x40Cu, s.gap_40c);
    for (std::uint32_t i = 0u; i < 20u; ++i) { op(0x40Eu + i * 1u, s.move_slot_flags_arr[i]); }
    for (std::uint32_t i = 0u; i < 12u; ++i) { op(0x422u + i * 2u, s.move_slots_422_arr[i]); }
    op(0x43Au, s.weapon_entry);
    for (std::uint32_t i = 0u; i < 10u; ++i) { op(0x43Cu + i * 1u, s.move_ratings_arr[i]); }
    op(0x446u, s.gap_446);
    for (std::uint32_t i = 0u; i < 8u; ++i) { op(0x448u + i * 4u, s.move_params_arr[i]); }
    for (std::uint32_t i = 0u; i < 4u; ++i) { op(0x468u + i * 1u, s.ally_slots_arr[i]); }
    op(0x46Cu, s.gap_46c);
    op(0x4B4u, s.select_weight);
    op(0x4B6u, s.select_flag);
    op(0x4B7u, s.gap_4b7);
    op(0x4BCu, s.actors);
    op(0x4C0u, s.next_screen_words);
    for (std::uint32_t i = 0u; i < 4u; ++i) { op(0x4C4u + i * 4u, s.actor_draw_flags_arr[i]); }
    op(0x4D4u, s.money);
    op(0x4D8u, s.mall_discount);
    op(0x4D9u, s.gap_4d9);
    op(0x4DCu, s.unlocked_count);
    op(0x4E0u, s.gap_4e0);
    op(0xC5Au, s.ability_0);
    op(0xC5Cu, s.ability_slot_c5c);
    op(0xC5Eu, s.ability_2);
    op(0xC60u, s.ability_3);
    op(0xC62u, s.gap_c62);
    op(0xC66u, s.ability_6);
    op(0xC68u, s.ability_7);
    op(0xC6Au, s.ability_8);
    op(0xC6Cu, s.gap_c6c);
    op(0xC6Eu, s.ability_10);
    op(0xC70u, s.ability_11);
    op(0xC72u, s.ability_12);
    op(0xC74u, s.ability_13);
    op(0xC76u, s.ability_14);
    op(0xC78u, s.ability_slot_c78);
    op(0xC7Au, s.ability_16);
    op(0xC7Cu, s.gap_c7c);
    op(0xC7Eu, s.ability_18);
    op(0xC80u, s.gap_c80);
    op(0xC82u, s.ability_20);
    op(0xC84u, s.ability_21);
    op(0xC86u, s.ability_22);
    op(0xC88u, s.ability_23);
    op(0xC8Au, s.ability_24);
    op(0xC8Cu, s.ability_25);
    op(0xC8Eu, s.ability_26);
    op(0xC90u, s.ability_27);
    op(0xC92u, s.ability_28);
    op(0xC94u, s.ability_29);
    op(0xC96u, s.ability_30);
    op(0xC98u, s.ability_31);
    op(0xC9Au, s.ability_32);
    op(0xC9Cu, s.ability_33);
    op(0xC9Eu, s.ability_34);
    op(0xCA0u, s.ability_35);
    op(0xCA2u, s.gap_ca2);
    op(0xCA4u, s.ability_37);
    op(0xCA6u, s.gap_ca6);
    op(0xCA8u, s.ability_slot_ca8);
    op(0xCAAu, s.gap_caa);
    op(0xCC6u, s.edit_mode);
    op(0xCC7u, s.gap_cc7);
}

// -------------------------------------------------------------------------------------------------
// SoundChannel (0x13C bytes)
// -------------------------------------------------------------------------------------------------
template <class Op, class Record,
          std::enable_if_t<std::is_same_v<std::remove_const_t<Record>, nm::native_data::SoundChannel>, int> = 0>
constexpr void for_each_field(Op& op, Record& s) {
    op(0x000u, s.flags);
    op(0x004u, s.script);
    op(0x008u, s.wave_table);
    op(0x00Cu, s.clock);
    op(0x010u, s.stop_countdown);
    op(0x014u, s.level_track_clock);
    op(0x018u, s.bend_track_clock);
    op(0x01Cu, s.fade_frames);
    op(0x020u, s.vibrato_depth);
    op(0x024u, s.bend);
    op(0x028u, s.last_pitch);
    op(0x02Cu, s.note_pitch);
    op(0x030u, s.pitch_offset);
    op(0x034u, s.bend_track);
    op(0x038u, s.level_track);
    op(0x03Cu, s.note_end);
    op(0x040u, s.note_start);
    op(0x044u, s.handle);
    op(0x048u, s.priority);
    op(0x04Cu, s.glide_from);
    op(0x050u, s.glide_pitch);
    op(0x054u, s.release_time);
    op(0x058u, s.attack_rate);
    op(0x05Cu, s.decay_rate);
    op(0x060u, s.release_rate);
    op(0x064u, s.time_scale);
    op(0x068u, s.vibrato_value);
    op(0x06Cu, s.bend_range);
    op(0x070u, s.bend_value);
    op(0x074u, s.song);
    op(0x078u, s.bank);
    op(0x07Cu, s.wave_data);
    op(0x080u, s.script_start);
    op(0x084u, s.drum_map);
    op(0x088u, s.bend_track_base);
    op(0x08Cu, s.level_track_base);
    op(0x090u, s.fine_tune);
    op(0x094u, s.auto_pan_clock);
    op(0x098u, s.tempo_scale);
    op(0x09Au, s.note_length);
    op(0x09Cu, s.clock_step);
    op(0x09Eu, s.volume);
    op(0x0A0u, s.last_volume);
    op(0x0A2u, s.level_track_counter);
    op(0x0A4u, s.bend_track_counter);
    op(0x0A6u, s.sound);
    op(0x0A8u, s.base_tempo);
    op(0x0AAu, s.frames_played);
    op(0x0ACu, s.fixed_note_length);
    op(0x0AEu, s.instrument);
    op(0x0B0u, s.pan_scale);
    op(0x0B2u, s.hold_time);
    op(0x0B4u, s.release_gap);
    op(0x0B6u, s.vibrato_delay);
    op(0x0B7u, s.next_note_has_length);
    op(0x0B8u, s.glide_frames);
    op(0x0B9u, s.transpose);
    op(0x0BAu, s.ignore_transpose);
    op(0x0BBu, s.velocity);
    op(0x0BCu, s.level);
    op(0x0BDu, s.pan);
    op(0x0BEu, s.last_pan);
    op(0x0BFu, s.envelope_time_scale);
    op(0x0C0u, s.envelope_start);
    op(0x0C1u, s.envelope_peak);
    op(0x0C2u, s.envelope_sustain);
    op(0x0C3u, s.envelope_stage);
    op(0x0C4u, s.envelope_level);
    op(0x0C5u, s.envelope_counter);
    op(0x0C6u, s.attack_frames);
    op(0x0C7u, s.decay_frames);
    op(0x0C8u, s.release_frames);
    op(0x0C9u, s.voice_playing);
    op(0x0CAu, s.script_reverb);
    op(0x0CBu, s.reverb_send);
    op(0x0CCu, s.last_reverb);
    op(0x0CDu, s.release_level);
    op(0x0CEu, s.gate_on_frames);
    op(0x0CFu, s.gate_off_frames);
    op(0x0D0u, s.gate_timer);
    op(0x0D1u, s.gate_state);
    op(0x0D2u, s.velocity_per_note);
    op(0x0D3u, s.fixed_velocity);
    op(0x0D4u, s.auto_pan_speed);
    op(0x0D5u, s.vibrato_period);
    op(0x0D6u, s.envelope_hold);
    op(0x0D7u, s.tie);
    op(0x0D8u, s.gate_on_level);
    op(0x0D9u, s.auto_pan_fraction);
    op(0x0DAu, s.auto_pan_direction);
    op(0x0DBu, s.loop_depth);
    op(0x0DCu, s.vibrato_rate);
    op(0x0E0u, s.loop_return);
    op(0x0F0u, s.loop_level_track);
    op(0x100u, s.loop_bend_track);
    op(0x110u, s.loop_level_track_counter);
    op(0x118u, s.loop_bend_track_counter);
    op(0x120u, s.loop_count);
    op(0x124u, s.loop_level);
    op(0x128u, s.loop_bend_value);
    op(0x138u, s.gap_138);
}

// -------------------------------------------------------------------------------------------------
// IntroLayer (0xF0 bytes)
// -------------------------------------------------------------------------------------------------
template <class Op, class Record,
          std::enable_if_t<std::is_same_v<std::remove_const_t<Record>, nm::native_data::IntroLayer>, int> = 0>
constexpr void for_each_field(Op& op, Record& r) {
    op(0x000u, r.gap_000);
    op(0x0DCu, r.picture);
    op(0x0E0u, r.x);
    op(0x0E2u, r.y);
    op(0x0E4u, r.scale);
    op(0x0E6u, r.frame);
    op(0x0E8u, r.shown);
    op(0x0E9u, r.frame_count);
    op(0x0EAu, r.y_pos);
    op(0x0ECu, r.loop_frame);
    op(0x0EEu, r.angle);
}

// -------------------------------------------------------------------------------------------------
// EffectRecord (0xF4 bytes)
// -------------------------------------------------------------------------------------------------
template <class Op, class Record,
          std::enable_if_t<std::is_same_v<std::remove_const_t<Record>, nm::native_data::EffectRecord>, int> = 0>
constexpr void for_each_field(Op& op, Record& r) {
    op(0x000u, r.definition);
    op(0x004u, r.sprite);
    op(0x008u, r.gap_008);
    op(0x020u, r.bone_hidden);
    op(0x021u, r.gap_021);
    op(0x0E4u, r.burst_x);
    op(0x0E6u, r.burst_e6);
    op(0x0E8u, r.burst_y);
    op(0x0EAu, r.gap_0ea);
    op(0x0ECu, r.timer);
    op(0x0EEu, r.hidden_flag);
    op(0x0EFu, r.colour_index);
    op(0x0F0u, r.colour_r);
    op(0x0F1u, r.colour_g);
    op(0x0F2u, r.colour_b);
    op(0x0F3u, r.colour_a);
}

// -------------------------------------------------------------------------------------------------
// EffectParticle (0x178 bytes)
// -------------------------------------------------------------------------------------------------
template <class Op, class Record,
          std::enable_if_t<std::is_same_v<std::remove_const_t<Record>, nm::native_data::EffectParticle>, int> = 0>
constexpr void for_each_field(Op& op, Record& r) {
    op(0x000u, r.gap_000);
    op(0x160u, r.age);
    op(0x162u, r.speed);
    op(0x164u, r.life);
    op(0x166u, r.rate);
    op(0x168u, r.word_168);
    op(0x16Au, r.fade);
    op(0x16Cu, r.x);
    op(0x16Eu, r.z);
    op(0x170u, r.y_x6);
    op(0x172u, r.kind);
    op(0x174u, r.fade_level);
}

// -------------------------------------------------------------------------------------------------
// Compile-time coverage audit: each list is contiguous from 0 and ends at sizeof(record), so every
// byte of every record is synchronised and no byte is synchronised twice.
// -------------------------------------------------------------------------------------------------
namespace detail {
template <class Record>
constexpr CoverageOp coverage_of() {
    Record probe{};
    CoverageOp op;
    for_each_field(op, probe);
    return op;
}
template <class Record>
inline constexpr bool covers_whole_record =
    coverage_of<Record>().contiguous && coverage_of<Record>().end == sizeof(Record);
}  // namespace detail

static_assert(detail::covers_whole_record<nm::native_data::Wrestler>, "Wrestler: field list has a hole, an overlap or a wrong end");
static_assert(detail::coverage_of<nm::native_data::Wrestler>().fields == 169u, "Wrestler: member count changed in the native draft");
static_assert(sizeof(nm::native_data::Wrestler) == 0x358u, "Wrestler: extent changed in the native draft");
static_assert(detail::covers_whole_record<nm::native_data::MatchInfo>, "MatchInfo: field list has a hole, an overlap or a wrong end");
static_assert(detail::coverage_of<nm::native_data::MatchInfo>().fields == 51u, "MatchInfo: member count changed in the native draft");
static_assert(sizeof(nm::native_data::MatchInfo) == 0x40u, "MatchInfo: extent changed in the native draft");
static_assert(detail::covers_whole_record<nm::native_data::StepContext>, "StepContext: field list has a hole, an overlap or a wrong end");
static_assert(detail::coverage_of<nm::native_data::StepContext>().fields == 15u, "StepContext: member count changed in the native draft");
static_assert(sizeof(nm::native_data::StepContext) == 0x40u, "StepContext: extent changed in the native draft");
static_assert(detail::covers_whole_record<nm::native_data::AiRecord>, "AiRecord: field list has a hole, an overlap or a wrong end");
static_assert(detail::coverage_of<nm::native_data::AiRecord>().fields == 58u, "AiRecord: member count changed in the native draft");
static_assert(sizeof(nm::native_data::AiRecord) == 0xB0u, "AiRecord: extent changed in the native draft");
static_assert(detail::covers_whole_record<nm::native_data::MenuRow>, "MenuRow: field list has a hole, an overlap or a wrong end");
static_assert(detail::coverage_of<nm::native_data::MenuRow>().fields == 34u, "MenuRow: member count changed in the native draft");
static_assert(sizeof(nm::native_data::MenuRow) == 0x88u, "MenuRow: extent changed in the native draft");
static_assert(detail::covers_whole_record<nm::native_data::MenuScreen>, "MenuScreen: field list has a hole, an overlap or a wrong end");
static_assert(detail::coverage_of<nm::native_data::MenuScreen>().fields == 18u, "MenuScreen: member count changed in the native draft");
static_assert(sizeof(nm::native_data::MenuScreen) == 0x138u, "MenuScreen: extent changed in the native draft");
static_assert(detail::covers_whole_record<nm::native_data::HudSprite>, "HudSprite: field list has a hole, an overlap or a wrong end");
static_assert(detail::coverage_of<nm::native_data::HudSprite>().fields == 10u, "HudSprite: member count changed in the native draft");
static_assert(sizeof(nm::native_data::HudSprite) == 0x18u, "HudSprite: extent changed in the native draft");
static_assert(detail::covers_whole_record<nm::native_data::TitleRecord>, "TitleRecord: field list has a hole, an overlap or a wrong end");
static_assert(detail::coverage_of<nm::native_data::TitleRecord>().fields == 38u, "TitleRecord: member count changed in the native draft");
static_assert(sizeof(nm::native_data::TitleRecord) == 0x34u, "TitleRecord: extent changed in the native draft");
static_assert(detail::covers_whole_record<nm::native_data::PresetRecord>, "PresetRecord: field list has a hole, an overlap or a wrong end");
static_assert(detail::coverage_of<nm::native_data::PresetRecord>().fields == 15u, "PresetRecord: member count changed in the native draft");
static_assert(sizeof(nm::native_data::PresetRecord) == 0x22u, "PresetRecord: extent changed in the native draft");
static_assert(detail::covers_whole_record<nm::native_data::SceneActor>, "SceneActor: field list has a hole, an overlap or a wrong end");
static_assert(detail::coverage_of<nm::native_data::SceneActor>().fields == 71u, "SceneActor: member count changed in the native draft");
static_assert(sizeof(nm::native_data::SceneActor) == 0x318u, "SceneActor: extent changed in the native draft");
static_assert(detail::covers_whole_record<nm::native_data::MatchObject>, "MatchObject: field list has a hole, an overlap or a wrong end");
static_assert(detail::coverage_of<nm::native_data::MatchObject>().fields == 46u, "MatchObject: member count changed in the native draft");
static_assert(sizeof(nm::native_data::MatchObject) == 0xB4u, "MatchObject: extent changed in the native draft");
static_assert(detail::covers_whole_record<nm::native_data::WallRecord>, "WallRecord: field list has a hole, an overlap or a wrong end");
static_assert(detail::coverage_of<nm::native_data::WallRecord>().fields == 17u, "WallRecord: member count changed in the native draft");
static_assert(sizeof(nm::native_data::WallRecord) == 0x30u, "WallRecord: extent changed in the native draft");
static_assert(detail::covers_whole_record<nm::native_data::RopePush>, "RopePush: field list has a hole, an overlap or a wrong end");
static_assert(detail::coverage_of<nm::native_data::RopePush>().fields == 11u, "RopePush: member count changed in the native draft");
static_assert(sizeof(nm::native_data::RopePush) == 0x28u, "RopePush: extent changed in the native draft");
static_assert(detail::covers_whole_record<nm::native_data::EditorPage>, "EditorPage: field list has a hole, an overlap or a wrong end");
static_assert(detail::covers_whole_record<nm::native_data::EditorState>, "EditorState: field list has a hole, an overlap or a wrong end");
static_assert(detail::covers_whole_record<nm::native_data::SoundChannel>, "SoundChannel: field list has a hole, an overlap or a wrong end");
static_assert(detail::coverage_of<nm::native_data::SoundChannel>().fields == 101u, "SoundChannel: member count changed in the native draft");
static_assert(sizeof(nm::native_data::SoundChannel) == 0x13Cu, "SoundChannel: extent changed in the native draft");
static_assert(detail::covers_whole_record<nm::native_data::IntroLayer>, "IntroLayer: field list has a hole, an overlap or a wrong end");
static_assert(detail::coverage_of<nm::native_data::IntroLayer>().fields == 11u, "IntroLayer: member count changed in the native draft");
static_assert(sizeof(nm::native_data::IntroLayer) == 0xF0u, "IntroLayer: extent changed in the native draft");
static_assert(detail::covers_whole_record<nm::native_data::EffectRecord>, "EffectRecord: field list has a hole, an overlap or a wrong end");
static_assert(detail::coverage_of<nm::native_data::EffectRecord>().fields == 16u, "EffectRecord: member count changed in the native draft");
static_assert(sizeof(nm::native_data::EffectRecord) == 0xF4u, "EffectRecord: extent changed in the native draft");
static_assert(detail::covers_whole_record<nm::native_data::EffectParticle>, "EffectParticle: field list has a hole, an overlap or a wrong end");
static_assert(detail::coverage_of<nm::native_data::EffectParticle>().fields == 12u, "EffectParticle: member count changed in the native draft");
static_assert(sizeof(nm::native_data::EffectParticle) == 0x178u, "EffectParticle: extent changed in the native draft");



// Bytes each record occupies in game memory, as synchronised by this header.
template <class Record>
inline constexpr std::uint32_t kBytes = static_cast<std::uint32_t>(sizeof(Record));

// -------------------------------------------------------------------------------------------------
// Generic entry points (used by the per-record overloads below)
// -------------------------------------------------------------------------------------------------
template <class Record>
inline void pull_record(const std::uint8_t* rdram, std::uint32_t guest_addr, Record& out) noexcept {
    detail::PullOp op{rdram, guest_addr};
    for_each_field(op, out);
}
template <class Record>
inline void push_record(std::uint8_t* rdram, std::uint32_t guest_addr, const Record& in) noexcept {
    detail::PushOp op{rdram, guest_addr};
    for_each_field(op, in);
}
template <class Record>
inline bool record_matches(const std::uint8_t* rdram, std::uint32_t guest_addr, const Record& cur) noexcept {
    detail::MatchOp op{rdram, guest_addr};
    for_each_field(op, cur);
    return op.same;
}

// -------------------------------------------------------------------------------------------------
// Public API: pull / push / matches for the twelve records
// -------------------------------------------------------------------------------------------------
inline void pull(const std::uint8_t* rdram, std::uint32_t guest_addr, nm::native_data::Wrestler& out) noexcept { pull_record(rdram, guest_addr, out); }
inline void push(std::uint8_t* rdram, std::uint32_t guest_addr, const nm::native_data::Wrestler& in) noexcept { push_record(rdram, guest_addr, in); }
inline bool matches(const std::uint8_t* rdram, std::uint32_t guest_addr, const nm::native_data::Wrestler& cur) noexcept { return record_matches(rdram, guest_addr, cur); }

inline void pull(const std::uint8_t* rdram, std::uint32_t guest_addr, nm::native_data::MatchInfo& out) noexcept { pull_record(rdram, guest_addr, out); }
inline void push(std::uint8_t* rdram, std::uint32_t guest_addr, const nm::native_data::MatchInfo& in) noexcept { push_record(rdram, guest_addr, in); }
inline bool matches(const std::uint8_t* rdram, std::uint32_t guest_addr, const nm::native_data::MatchInfo& cur) noexcept { return record_matches(rdram, guest_addr, cur); }

inline void pull(const std::uint8_t* rdram, std::uint32_t guest_addr, nm::native_data::StepContext& out) noexcept { pull_record(rdram, guest_addr, out); }
inline void push(std::uint8_t* rdram, std::uint32_t guest_addr, const nm::native_data::StepContext& in) noexcept { push_record(rdram, guest_addr, in); }
inline bool matches(const std::uint8_t* rdram, std::uint32_t guest_addr, const nm::native_data::StepContext& cur) noexcept { return record_matches(rdram, guest_addr, cur); }

inline void pull(const std::uint8_t* rdram, std::uint32_t guest_addr, nm::native_data::AiRecord& out) noexcept { pull_record(rdram, guest_addr, out); }
inline void push(std::uint8_t* rdram, std::uint32_t guest_addr, const nm::native_data::AiRecord& in) noexcept { push_record(rdram, guest_addr, in); }
inline bool matches(const std::uint8_t* rdram, std::uint32_t guest_addr, const nm::native_data::AiRecord& cur) noexcept { return record_matches(rdram, guest_addr, cur); }

inline void pull(const std::uint8_t* rdram, std::uint32_t guest_addr, nm::native_data::MenuRow& out) noexcept { pull_record(rdram, guest_addr, out); }
inline void push(std::uint8_t* rdram, std::uint32_t guest_addr, const nm::native_data::MenuRow& in) noexcept { push_record(rdram, guest_addr, in); }
inline bool matches(const std::uint8_t* rdram, std::uint32_t guest_addr, const nm::native_data::MenuRow& cur) noexcept { return record_matches(rdram, guest_addr, cur); }

inline void pull(const std::uint8_t* rdram, std::uint32_t guest_addr, nm::native_data::MenuScreen& out) noexcept { pull_record(rdram, guest_addr, out); }
inline void push(std::uint8_t* rdram, std::uint32_t guest_addr, const nm::native_data::MenuScreen& in) noexcept { push_record(rdram, guest_addr, in); }
inline bool matches(const std::uint8_t* rdram, std::uint32_t guest_addr, const nm::native_data::MenuScreen& cur) noexcept { return record_matches(rdram, guest_addr, cur); }

inline void pull(const std::uint8_t* rdram, std::uint32_t guest_addr, nm::native_data::HudSprite& out) noexcept { pull_record(rdram, guest_addr, out); }
inline void push(std::uint8_t* rdram, std::uint32_t guest_addr, const nm::native_data::HudSprite& in) noexcept { push_record(rdram, guest_addr, in); }
inline bool matches(const std::uint8_t* rdram, std::uint32_t guest_addr, const nm::native_data::HudSprite& cur) noexcept { return record_matches(rdram, guest_addr, cur); }

inline void pull(const std::uint8_t* rdram, std::uint32_t guest_addr, nm::native_data::TitleRecord& out) noexcept { pull_record(rdram, guest_addr, out); }
inline void push(std::uint8_t* rdram, std::uint32_t guest_addr, const nm::native_data::TitleRecord& in) noexcept { push_record(rdram, guest_addr, in); }
inline bool matches(const std::uint8_t* rdram, std::uint32_t guest_addr, const nm::native_data::TitleRecord& cur) noexcept { return record_matches(rdram, guest_addr, cur); }

inline void pull(const std::uint8_t* rdram, std::uint32_t guest_addr, nm::native_data::PresetRecord& out) noexcept { pull_record(rdram, guest_addr, out); }
inline void push(std::uint8_t* rdram, std::uint32_t guest_addr, const nm::native_data::PresetRecord& in) noexcept { push_record(rdram, guest_addr, in); }
inline bool matches(const std::uint8_t* rdram, std::uint32_t guest_addr, const nm::native_data::PresetRecord& cur) noexcept { return record_matches(rdram, guest_addr, cur); }

inline void pull(const std::uint8_t* rdram, std::uint32_t guest_addr, nm::native_data::SceneActor& out) noexcept { pull_record(rdram, guest_addr, out); }
inline void push(std::uint8_t* rdram, std::uint32_t guest_addr, const nm::native_data::SceneActor& in) noexcept { push_record(rdram, guest_addr, in); }
inline bool matches(const std::uint8_t* rdram, std::uint32_t guest_addr, const nm::native_data::SceneActor& cur) noexcept { return record_matches(rdram, guest_addr, cur); }

inline void pull(const std::uint8_t* rdram, std::uint32_t guest_addr, nm::native_data::MatchObject& out) noexcept { pull_record(rdram, guest_addr, out); }
inline void push(std::uint8_t* rdram, std::uint32_t guest_addr, const nm::native_data::MatchObject& in) noexcept { push_record(rdram, guest_addr, in); }
inline bool matches(const std::uint8_t* rdram, std::uint32_t guest_addr, const nm::native_data::MatchObject& cur) noexcept { return record_matches(rdram, guest_addr, cur); }

inline void pull(const std::uint8_t* rdram, std::uint32_t guest_addr, nm::native_data::WallRecord& out) noexcept { pull_record(rdram, guest_addr, out); }
inline void push(std::uint8_t* rdram, std::uint32_t guest_addr, const nm::native_data::WallRecord& in) noexcept { push_record(rdram, guest_addr, in); }
inline bool matches(const std::uint8_t* rdram, std::uint32_t guest_addr, const nm::native_data::WallRecord& cur) noexcept { return record_matches(rdram, guest_addr, cur); }

inline void pull(const std::uint8_t* rdram, std::uint32_t guest_addr, nm::native_data::RopePush& out) noexcept { pull_record(rdram, guest_addr, out); }
inline void push(std::uint8_t* rdram, std::uint32_t guest_addr, const nm::native_data::RopePush& in) noexcept { push_record(rdram, guest_addr, in); }
inline bool matches(const std::uint8_t* rdram, std::uint32_t guest_addr, const nm::native_data::RopePush& cur) noexcept { return record_matches(rdram, guest_addr, cur); }


inline void pull(const std::uint8_t* rdram, std::uint32_t guest_addr, nm::native_data::EditorPage& out) noexcept { pull_record(rdram, guest_addr, out); }
inline void push(std::uint8_t* rdram, std::uint32_t guest_addr, const nm::native_data::EditorPage& in) noexcept { push_record(rdram, guest_addr, in); }
inline bool matches(const std::uint8_t* rdram, std::uint32_t guest_addr, const nm::native_data::EditorPage& cur) noexcept { return record_matches(rdram, guest_addr, cur); }

inline void pull(const std::uint8_t* rdram, std::uint32_t guest_addr, nm::native_data::EditorState& out) noexcept { pull_record(rdram, guest_addr, out); }
inline void push(std::uint8_t* rdram, std::uint32_t guest_addr, const nm::native_data::EditorState& in) noexcept { push_record(rdram, guest_addr, in); }
inline bool matches(const std::uint8_t* rdram, std::uint32_t guest_addr, const nm::native_data::EditorState& cur) noexcept { return record_matches(rdram, guest_addr, cur); }

inline void pull(const std::uint8_t* rdram, std::uint32_t guest_addr, nm::native_data::SoundChannel& out) noexcept { pull_record(rdram, guest_addr, out); }
inline void push(std::uint8_t* rdram, std::uint32_t guest_addr, const nm::native_data::SoundChannel& in) noexcept { push_record(rdram, guest_addr, in); }
inline bool matches(const std::uint8_t* rdram, std::uint32_t guest_addr, const nm::native_data::SoundChannel& cur) noexcept { return record_matches(rdram, guest_addr, cur); }

inline void pull(const std::uint8_t* rdram, std::uint32_t guest_addr, nm::native_data::IntroLayer& out) noexcept { pull_record(rdram, guest_addr, out); }
inline void push(std::uint8_t* rdram, std::uint32_t guest_addr, const nm::native_data::IntroLayer& in) noexcept { push_record(rdram, guest_addr, in); }
inline bool matches(const std::uint8_t* rdram, std::uint32_t guest_addr, const nm::native_data::IntroLayer& cur) noexcept { return record_matches(rdram, guest_addr, cur); }

inline void pull(const std::uint8_t* rdram, std::uint32_t guest_addr, nm::native_data::EffectRecord& out) noexcept { pull_record(rdram, guest_addr, out); }
inline void push(std::uint8_t* rdram, std::uint32_t guest_addr, const nm::native_data::EffectRecord& in) noexcept { push_record(rdram, guest_addr, in); }
inline bool matches(const std::uint8_t* rdram, std::uint32_t guest_addr, const nm::native_data::EffectRecord& cur) noexcept { return record_matches(rdram, guest_addr, cur); }

inline void pull(const std::uint8_t* rdram, std::uint32_t guest_addr, nm::native_data::EffectParticle& out) noexcept { pull_record(rdram, guest_addr, out); }
inline void push(std::uint8_t* rdram, std::uint32_t guest_addr, const nm::native_data::EffectParticle& in) noexcept { push_record(rdram, guest_addr, in); }
inline bool matches(const std::uint8_t* rdram, std::uint32_t guest_addr, const nm::native_data::EffectParticle& cur) noexcept { return record_matches(rdram, guest_addr, cur); }
}  // namespace nm::sync

#endif  // NM_RDRAM_SYNC_DRAFT_H
