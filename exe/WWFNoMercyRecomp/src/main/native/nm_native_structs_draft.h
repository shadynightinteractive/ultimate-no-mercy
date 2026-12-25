// nm_native_structs_draft.h -- DRAFT native C++20 layouts for the core game records.
//
// Every struct below is derived mechanically from ref/nm_fields.h (namespace nm::field::<Name>) and
// matches the accessor set of the same-named view in ref/nm_views.h (nm::view::<Name>View).
// Ground truth only: a field appears here if and only if the reference headers name it.
//
// LAYOUT CONTRACT ("bridge layout")
//   * Field order, field width and byte offset are identical to the N64 record. Each named field is
//     pinned with a static_assert(offsetof(...)) so the header fails to compile if a layout drifts.
//   * Bytes that no view field covers are kept as `gap_XXX` std::array<u8, N> members. They are NOT
//     known to be padding: ref/ simply has no accessor for them. Copy them verbatim.
//   * Overlapping accessors (two view fields that read the same bytes with different widths or
//     types) cannot both be members. The first one declared in ref/nm_fields.h is the member; every
//     other one is listed in an `alias:` comment with the exact big-endian relationship.
//
// CONVERSIONS REQUIRED WHEN A RECORD LEAVES RDRAM
//   [ptr]  A `P<T>` field is a 32-bit N64 address (0x80000000-based), not a host pointer. It is
//          kept here as GuestPtr<T> (4 bytes) so offsets stay exact. Replacing it with `T*` widens
//          the field to 8 bytes on a 64-bit host and shifts every later offset; do that only in the
//          final phase, together with removing the offset static_asserts for that struct.
//   [be]   RDRAM stores each 32-bit word in HOST order (ref/lift_mem.h: lift_read8 uses `a ^ 3`,
//          lift_read16 uses `a ^ 2`, lift_read32 uses the address unchanged). So a raw memcpy of an
//          RDRAM record into one of these structs is correct for 32-bit fields only. Every 8-bit and
//          16-bit field must be loaded through its accessor (or from index `off ^ 3` / `off ^ 2`
//          inside the record's host-order image). See rdram_byte_index / rdram_half_index below.
//   [f32]  f32 fields are the raw IEEE-754 bits of the 32-bit word (ref/lift_mem.h lift_load<f32>);
//          aliases that read the same word as s32 are bit casts, never numeric conversions.
//
// `bits(f)` in alias comments means the raw 32-bit pattern of float field f (std::bit_cast<u32>).
//
// Sizes: `static_assert(sizeof ...)` is emitted only where ref/ verifies the record size; the
// citation is in the struct's header comment. Otherwise the extent is a lower bound, marked
// [unverified].
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

namespace nm::native_data {

using s8 = std::int8_t;
using u8 = std::uint8_t;
using s16 = std::int16_t;
using u16 = std::uint16_t;
using s32 = std::int32_t;
using u32 = std::uint32_t;
using f32 = float;
using f64 = double;

static_assert(sizeof(f32) == 4, "f32 must be a 32-bit IEEE-754 single");
static_assert(sizeof(f64) == 8, "f64 must be a 64-bit IEEE-754 double");

// A 32-bit N64 address held inside a record ([ptr] above). `T` documents the pointee named by
// ref/nm_fields.h (P<T>); it is never dereferenced on the host. 0 is the null address.
template <class T>
struct GuestPtr {
    u32 addr;
    constexpr bool null() const { return addr == 0u; }
};
static_assert(sizeof(GuestPtr<void>) == 4, "a game pointer is 4 bytes (ref/lift_mem.h LiftSize<P<U>>)");
static_assert(alignof(GuestPtr<void>) == 4, "a game pointer is word aligned");

// First address of game memory: RDRAM byte 0 (ref/lift_mem.h: "address 0x80000000 is byte 0").
inline constexpr u32 kRdramBase = 0x80000000u;

// [be] helpers: where a big-endian byte / halfword at record offset `off` sits inside the
// host-order word image that RDRAM holds (ref/lift_mem.h lift_read8 / lift_read16). Valid when the
// record itself starts on a 4-byte boundary, which holds for every record below.
constexpr std::size_t rdram_byte_index(std::size_t off) { return off ^ std::size_t{3}; }
constexpr std::size_t rdram_half_index(std::size_t off) { return off ^ std::size_t{2}; }
static_assert(rdram_byte_index(0x84) == 0x87 && rdram_half_index(0x84) == 0x86);

// =============================================================================================
// Simulation core
// =============================================================================================

// ---------------------------------------------------------------------------------------------
// Wrestler  <->  nm::view::WrestlerView (ref/nm_views.h), nm::field::Wrestler (ref/nm_fields.h)
// Size 0x358 bytes: verified by ref/nm_views.h WrestlerView::kStride; ref/native_rom_hook_orig_ring.cpp orig_set_up_match_memory (`mem_zero_bytes(..., 0x358)`).
// Conversions: 5 [ptr] field(s); 104 sub-word field(s) need [be] loads; 16 overlapping alias accessor(s).
// One record per match slot, contiguous from nm::addr::wrestler_records (ref/nm_globals.h); the active count
// is nm_slot_count() (ref/native_direct_call.h), not a constant.
// HAZARD +0x84/+0x86: the original code loads the WORD at +0x84 and masks 0x220; those bits live in the low
// halfword, i.e. run_flags (+0x86), not state_counter (+0x84). Verified: ref/native_rom_hook_orig_hud.cpp
// (comment above the `& 0x220u` test in the state-4 rope rebound step).
// match_info points at a MatchInfo record (0x40 bytes each, from nm::addr::unpacked_movesets):
// ref/native_rom_hook_orig_ring.cpp orig_set_up_match_memory.
// +0x120.. holds the body-point positions copied from the model each frame (root point +0x120..+0x128):
// ref/native_rom_sixman_a.cpp, comment on the body-point copy routine. Several s32/f32 fields named below
// inside that range are views of those same words.
struct Wrestler {
    s32 link_slot;                            // +0x000  s32
    s32 partner_slot;                         // +0x004  s32
    s32 target_slot;                          // +0x008  s32
    //   alias: slot_flag_8 (s16) @ +0x8 == (s16)((target_slot >> 16) & 0xFFFF)  [be] big-endian sub-field of target_slot
    s32 partner_slot_c;                       // +0x00C  s32
    s32 last_hopped;                          // +0x010  s32
    s32 state;                                // +0x014  s32
    s32 phase;                                // +0x018  s32
    s32 prev_state;                           // +0x01C  s32
    s32 prev_phase;                           // +0x020  s32
    s32 travel_angle;                         // +0x024  s32
    s32 run_heading;                          // +0x028  s32
    s32 wanted_facing;                        // +0x02C  s32
    s32 team_partner_slot;                    // +0x030  s32
    s32 team_man_slot;                        // +0x034  s32
    s32 move_tally_index;                     // +0x038  s32
    s32 ladder;                               // +0x03C  s32
    s32 side;                                 // +0x040  s32
    s32 contact_44;                           // +0x044  s32
    s32 rung;                                 // +0x048  s32
    s32 apron_turn_steps;                     // +0x04C  s32
    s32 dive_target;                          // +0x050  s32
    s32 out_of_place_count;                   // +0x054  s32
    s32 unknown_58;                           // +0x058  s32
    s32 state_file;                           // +0x05C  s32
    s32 zone_index;                           // +0x060  s32
    s32 body_quadrant;                        // +0x064  s32
    //   alias: byte_67 (u8) @ +0x67 == (u8)(body_quadrant & 0xFF)  [be] big-endian sub-field of body_quadrant
    u32 touching;                             // +0x068  u32
    s32 fouled_slot;                          // +0x06C  s32
    s32 reversal_flags;                       // +0x070  s32
    s32 hit_flags;                            // +0x074  s32
    s32 grab_flags;                           // +0x078  s32
    s32 reversed_move_bits;                   // +0x07C  s32
    u16 flags_80;                             // +0x080  u16 [be]
    //   alias: flags_80_word (s32) @ +0x80 spans +0x80..+0x83: big-endian word == (flags_80 << 16) | area_bits  [be]
    u16 area_bits;                            // +0x082  u16 [be]
    u16 state_counter;                        // +0x084  u16 [be]
    u16 run_flags;                            // +0x086  u16 [be]
    u16 flags_88;                             // +0x088  u16 [be]
    u16 flags_8a;                             // +0x08A  u16 [be]
    u16 flags_8c;                             // +0x08C  u16 [be]
    u16 flags_8e;                             // +0x08E  u16 [be]
    u16 flags_90;                             // +0x090  u16 [be]
    u16 aftermath_bits;                       // +0x092  u16 [be]
    u16 match_flags;                          // +0x094  u16 [be]
    //   alias: byte_94_s (s8) @ +0x94 == (s8)((match_flags >> 8) & 0xFF)  [be] big-endian sub-field of match_flags
    u16 tag_bits;                             // +0x096  u16 [be]
    u16 apron_stick_bits;                     // +0x098  u16 [be]
    u16 dive_side_mask;                       // +0x09A  u16 [be]
    u16 break_flags;                          // +0x09C  u16 [be]
    s16 slot;                                 // +0x09E  s16 [be]
    //   alias: word_9e (s16) @ +0x9E == slot (duplicate accessor name for the same field)
    u16 superstar;                            // +0x0A0  u16 [be]
    //   alias: superstar_s (s16) @ +0xA0 == superstar (same bytes, other signedness)
    s16 anim_frames_left;                     // +0x0A2  s16 [be]
    s16 anim_frame;                           // +0x0A4  s16 [be]
    s16 anim_file;                            // +0x0A6  s16 [be]
    u16 state_steps;                          // +0x0A8  u16 [be]
    s16 stamina;                              // +0x0AA  s16 [be]
    s16 stamina_max;                          // +0x0AC  s16 [be]
    s16 spirit;                               // +0x0AE  s16 [be]
    s16 special_timer;                        // +0x0B0  s16 [be]
    s16 slide_steps;                          // +0x0B2  s16 [be]
    s16 down_timer;                           // +0x0B4  s16 [be]
    s16 spirit_floor;                         // +0x0B6  s16 [be]
    s16 unknown_b8;                           // +0x0B8  s16 [be]
    s16 times_pinned;                         // +0x0BA  s16 [be]
    s16 unknown_bc;                           // +0x0BC  s16 [be]
    s16 punishment_count;                     // +0x0BE  s16 [be]
    s16 meter_bit5_timer;                     // +0x0C0  s16 [be]
    std::array<u8, 0x2> gap_0c2;  // +0x0C2  no view field in ref/ covers these 2 byte(s); copy verbatim
    s32 unknown_c4;                           // +0x0C4  s32
    u16 rest_counter;                         // +0x0C8  u16 [be]
    s16 lying_hit_total;                      // +0x0CA  s16 [be]
    s16 corner;                               // +0x0CC  s16 [be]
    s16 recovery_level;                       // +0x0CE  s16 [be]
    s16 flight_frames;                        // +0x0D0  s16 [be]
    s16 turn_steps;                           // +0x0D2  s16 [be]
    std::array<u8, 0x2> gap_0d4;  // +0x0D4  no view field in ref/ covers these 2 byte(s); copy verbatim
    s16 move_value;                           // +0x0D6  s16 [be]
    u16 rumble_entrant;                       // +0x0D8  u16 [be]
    u16 unknown_da;                           // +0x0DA  u16 [be]
    s16 legal_time;                           // +0x0DC  s16 [be]
    s16 tag_stamina;                          // +0x0DE  s16 [be]
    u16 climb_hold_steps;                     // +0x0E0  u16 [be]
    s8 ended_pose;                            // +0x0E2  s8 [be]
    s8 timed_flag;                            // +0x0E3  s8 [be]
    s8 roll_factor;                           // +0x0E4  s8 [be]
    u8 lying_hit_count;                       // +0x0E5  u8 [be]
    std::array<u8, 0x1> gap_0e6;  // +0x0E6  no view field in ref/ covers these 1 byte(s); copy verbatim
    s8 hurt_part;                             // +0x0E7  s8 [be]
    s8 unknown_e8;                            // +0x0E8  s8 [be]
    u8 control_flags;                         // +0x0E9  u8 [be]
    u8 dive_flags;                            // +0x0EA  u8 [be]
    u8 grapple_flags;                         // +0x0EB  u8 [be]
    u8 posture;                               // +0x0EC  u8 [be]
    u8 attack_input;                          // +0x0ED  u8 [be]
    u8 meter_flags;                           // +0x0EE  u8 [be]
    u8 held_flags;                            // +0x0EF  u8 [be]
    u8 tie_up_bits;                           // +0x0F0  u8 [be]
    u8 run_in_bits;                           // +0x0F1  u8 [be]
    u8 tag_flags;                             // +0x0F2  u8 [be]
    u8 look_bits;                             // +0x0F3  u8 [be]
    u8 turnbuckle_bits;                       // +0x0F4  u8 [be]
    u8 state_byte_f5;                         // +0x0F5  u8 [be]
    u8 state_bits_f6;                         // +0x0F6  u8 [be]
    u8 cage_bits;                             // +0x0F7  u8 [be]
    u8 rumble_index;                          // +0x0F8  u8 [be]
    u8 byte_f9;                               // +0x0F9  u8 [be] (team_entrant_end / rumble flag)
    std::array<u8, 0x2> gap_0fa;  // +0x0FA  no view field in ref/ covers these 2 byte(s); copy verbatim
    f32 x;                                    // +0x0FC  f32 [f32] raw IEEE-754 bits
    //   alias: x_bits (s32) @ +0xFC == x (bit cast of the same 32-bit word, never a numeric conversion)
    f32 y;                                    // +0x100  f32 [f32] raw IEEE-754 bits
    //   alias: y_bits (s32) @ +0x100 == y (bit cast of the same 32-bit word, never a numeric conversion)
    f32 z;                                    // +0x104  f32 [f32] raw IEEE-754 bits
    s32 angle_108;                            // +0x108  s32
    s32 facing;                               // +0x10C  s32
    s32 angle_110;                            // +0x110  s32
    f32 body_quad_x;                          // +0x114  f32 [f32] raw IEEE-754 bits
    f32 pos_y_118;                            // +0x118  f32 [f32] raw IEEE-754 bits
    f32 body_quad_z;                          // +0x11C  f32 [f32] raw IEEE-754 bits
    std::array<f32, 81> body_pts;             // +0x120..+0x263  27 Vec3f body/grab/target points (body_x=[0], speed_154=[13], grab_x_180=[24], anim_file_1c8/height_1cc=[42..43], grab_point_x=[48], target_x_1ec=[51], grab_1f8=[54])
    f32 walk_target_x;                        // +0x264  f32 [f32] raw IEEE-754 bits
    f32 walk_target_y;                        // +0x268  f32 [f32] raw IEEE-754 bits
    f32 walk_target_z;                        // +0x26C  f32 [f32] raw IEEE-754 bits
    f32 walk_mid_x;                           // +0x270  f32 [f32] raw IEEE-754 bits
    f32 walk_mid_y;                           // +0x274  f32 [f32] raw IEEE-754 bits
    f32 walk_mid_z;                           // +0x278  f32 [f32] raw IEEE-754 bits
    f32 walk_end_x;                           // +0x27C  f32 [f32] raw IEEE-754 bits
    f32 walk_end_y;                           // +0x280  f32 [f32] raw IEEE-754 bits
    f32 walk_end_z;                           // +0x284  f32 [f32] raw IEEE-754 bits
    f32 slide_x;                              // +0x288  f32 [f32] raw IEEE-754 bits
    f32 dive_height_step;                     // +0x28C  f32 [f32] raw IEEE-754 bits
    f32 slide_z;                              // +0x290  f32 [f32] raw IEEE-754 bits
    std::array<u8, 0x4> gap_294;  // +0x294  no view field in ref/ covers these 4 byte(s); copy verbatim
    s32 slide_turn;                           // +0x298  s32
    std::array<u8, 0x4> gap_29c;  // +0x29C  no view field in ref/ covers these 4 byte(s); copy verbatim
    f32 landing_x;                            // +0x2A0  f32 [f32] raw IEEE-754 bits
    f32 landing_y;                            // +0x2A4  f32 [f32] raw IEEE-754 bits
    f32 landing_z;                            // +0x2A8  f32 [f32] raw IEEE-754 bits
    s32 word_2ac;                             // +0x2AC  s32
    s32 join_heading;                         // +0x2B0  s32
    s32 word_2b4;                             // +0x2B4  s32
    f32 target_distance;                      // +0x2B8  f32 [f32] raw IEEE-754 bits
    f32 walk_progress;                        // +0x2BC  f32 [f32] raw IEEE-754 bits
    f32 walk_progress_step;                   // +0x2C0  f32 [f32] raw IEEE-754 bits
    //   alias: body_part_flag (s8) @ +0x2C1 == (s8)((bits(walk_progress_step) >> 16) & 0xFF)  [be] big-endian sub-field of walk_progress_step
    std::array<f32, 6> body_part_health;      // +0x2C4..+0x2DB  6 body-part health floats
    f32 vertical_speed;                       // +0x2DC  f32 [f32] raw IEEE-754 bits
    f32 gravity;                              // +0x2E0  f32 [f32] raw IEEE-754 bits
    GuestPtr<void> match_info;                // +0x2E4  P<void> [ptr] 32-bit N64 address, not a host pointer
    std::array<u8, 0x1A> anim_rec;            // +0x2E8..+0x301  unpacked anim details block written by movex_anim_details
    s16 file_frames;                          // +0x302  s16 [be] (high byte +0x302 also written by movex_anim_details)
    s8 move_owner;                            // +0x304  s8 [be]
    std::array<u8, 0x1> gap_305;  // +0x305  no view field in ref/ covers these 1 byte(s); copy verbatim
    u16 move_306;                             // +0x306  u16 [be]
    s16 move_index;                           // +0x308  s16 [be]
    s16 move;                                 // +0x30A  s16 [be]
    u16 move_variant;                         // +0x30C  u16 [be]
    u16 move_30e;                             // +0x30E  u16 [be]
    GuestPtr<void> move_record;               // +0x310  P<void> [ptr] 32-bit N64 address, not a host pointer
    u8 taken_move_owner;                      // +0x314  u8 [be]
    std::array<u8, 0x1> gap_315;  // +0x315  no view field in ref/ covers these 1 byte(s); copy verbatim
    u16 taken_move_306;                       // +0x316  u16 [be]
    u16 taken_move_index;                     // +0x318  u16 [be]
    u16 taken_move;                           // +0x31A  u16 [be]
    u16 taken_move_variant;                   // +0x31C  u16 [be]
    u16 taken_move_30e;                       // +0x31E  u16 [be]
    //   alias: last_hit_move_id (s16) @ +0x31E == taken_move_30e (same bytes, other signedness)
    std::array<u8, 0x1C> taken_rec;           // +0x320..+0x33B  copied MoveRecord bytes 0x00..0x1B (move_damage_scale=[6], damage_flag_32b=[11], damage_flag_32c=[12], thrown_hit_height=[17], part_state_332=[18..22], unknown_337=[23], alt_damage_scale=[27])
    s16 alt_damage_move_id;                   // +0x33C  s16 [be]
    std::array<u8, 0x2> gap_33e;  // +0x33E  no view field in ref/ covers these 2 byte(s); copy verbatim
    s32 taken_record_flags;                   // +0x340  s32
    s32 move_tally;                           // +0x344  s32
    GuestPtr<void> nearest_wall;              // +0x348  P<void> [ptr] 32-bit N64 address, not a host pointer
    //   alias: word_348 (s32) @ +0x348 == nearest_wall (the same 32-bit word read as a number / as an address)
    GuestPtr<void> second_wall;               // +0x34C  P<void> [ptr] 32-bit N64 address, not a host pointer
    s32 zone_override;                        // +0x350  s32
    GuestPtr<void> pull_wall;                 // +0x354  P<void> [ptr] 32-bit N64 address, not a host pointer
};
static_assert(sizeof(Wrestler) == 0x358, "Wrestler: size must match the RDRAM record");
static_assert(alignof(Wrestler) <= 4, "Wrestler: RDRAM records are at most word aligned");
static_assert(offsetof(Wrestler, link_slot) == 0x0); static_assert(offsetof(Wrestler, partner_slot) == 0x4); static_assert(offsetof(Wrestler, target_slot) == 0x8);
static_assert(offsetof(Wrestler, partner_slot_c) == 0xC); static_assert(offsetof(Wrestler, last_hopped) == 0x10); static_assert(offsetof(Wrestler, state) == 0x14);
static_assert(offsetof(Wrestler, phase) == 0x18); static_assert(offsetof(Wrestler, prev_state) == 0x1C); static_assert(offsetof(Wrestler, prev_phase) == 0x20);
static_assert(offsetof(Wrestler, travel_angle) == 0x24); static_assert(offsetof(Wrestler, run_heading) == 0x28); static_assert(offsetof(Wrestler, wanted_facing) == 0x2C);
static_assert(offsetof(Wrestler, team_partner_slot) == 0x30); static_assert(offsetof(Wrestler, team_man_slot) == 0x34); static_assert(offsetof(Wrestler, move_tally_index) == 0x38);
static_assert(offsetof(Wrestler, ladder) == 0x3C); static_assert(offsetof(Wrestler, side) == 0x40); static_assert(offsetof(Wrestler, contact_44) == 0x44);
static_assert(offsetof(Wrestler, rung) == 0x48); static_assert(offsetof(Wrestler, apron_turn_steps) == 0x4C); static_assert(offsetof(Wrestler, dive_target) == 0x50);
static_assert(offsetof(Wrestler, out_of_place_count) == 0x54); static_assert(offsetof(Wrestler, unknown_58) == 0x58); static_assert(offsetof(Wrestler, state_file) == 0x5C);
static_assert(offsetof(Wrestler, zone_index) == 0x60); static_assert(offsetof(Wrestler, body_quadrant) == 0x64); static_assert(offsetof(Wrestler, touching) == 0x68);
static_assert(offsetof(Wrestler, fouled_slot) == 0x6C); static_assert(offsetof(Wrestler, reversal_flags) == 0x70); static_assert(offsetof(Wrestler, hit_flags) == 0x74);
static_assert(offsetof(Wrestler, grab_flags) == 0x78); static_assert(offsetof(Wrestler, reversed_move_bits) == 0x7C); static_assert(offsetof(Wrestler, flags_80) == 0x80);
static_assert(offsetof(Wrestler, area_bits) == 0x82); static_assert(offsetof(Wrestler, state_counter) == 0x84); static_assert(offsetof(Wrestler, run_flags) == 0x86);
static_assert(offsetof(Wrestler, flags_88) == 0x88); static_assert(offsetof(Wrestler, flags_8a) == 0x8A); static_assert(offsetof(Wrestler, flags_8c) == 0x8C);
static_assert(offsetof(Wrestler, flags_8e) == 0x8E); static_assert(offsetof(Wrestler, flags_90) == 0x90); static_assert(offsetof(Wrestler, aftermath_bits) == 0x92);
static_assert(offsetof(Wrestler, match_flags) == 0x94); static_assert(offsetof(Wrestler, tag_bits) == 0x96); static_assert(offsetof(Wrestler, apron_stick_bits) == 0x98);
static_assert(offsetof(Wrestler, dive_side_mask) == 0x9A); static_assert(offsetof(Wrestler, break_flags) == 0x9C); static_assert(offsetof(Wrestler, slot) == 0x9E);
static_assert(offsetof(Wrestler, superstar) == 0xA0); static_assert(offsetof(Wrestler, anim_frames_left) == 0xA2); static_assert(offsetof(Wrestler, anim_frame) == 0xA4);
static_assert(offsetof(Wrestler, anim_file) == 0xA6); static_assert(offsetof(Wrestler, state_steps) == 0xA8); static_assert(offsetof(Wrestler, stamina) == 0xAA);
static_assert(offsetof(Wrestler, stamina_max) == 0xAC); static_assert(offsetof(Wrestler, spirit) == 0xAE); static_assert(offsetof(Wrestler, special_timer) == 0xB0);
static_assert(offsetof(Wrestler, slide_steps) == 0xB2); static_assert(offsetof(Wrestler, down_timer) == 0xB4); static_assert(offsetof(Wrestler, spirit_floor) == 0xB6);
static_assert(offsetof(Wrestler, unknown_b8) == 0xB8); static_assert(offsetof(Wrestler, times_pinned) == 0xBA); static_assert(offsetof(Wrestler, unknown_bc) == 0xBC);
static_assert(offsetof(Wrestler, punishment_count) == 0xBE); static_assert(offsetof(Wrestler, meter_bit5_timer) == 0xC0); static_assert(offsetof(Wrestler, unknown_c4) == 0xC4);
static_assert(offsetof(Wrestler, rest_counter) == 0xC8); static_assert(offsetof(Wrestler, lying_hit_total) == 0xCA); static_assert(offsetof(Wrestler, corner) == 0xCC);
static_assert(offsetof(Wrestler, recovery_level) == 0xCE); static_assert(offsetof(Wrestler, flight_frames) == 0xD0); static_assert(offsetof(Wrestler, turn_steps) == 0xD2);
static_assert(offsetof(Wrestler, move_value) == 0xD6); static_assert(offsetof(Wrestler, rumble_entrant) == 0xD8); static_assert(offsetof(Wrestler, unknown_da) == 0xDA);
static_assert(offsetof(Wrestler, legal_time) == 0xDC); static_assert(offsetof(Wrestler, tag_stamina) == 0xDE); static_assert(offsetof(Wrestler, climb_hold_steps) == 0xE0);
static_assert(offsetof(Wrestler, ended_pose) == 0xE2); static_assert(offsetof(Wrestler, timed_flag) == 0xE3); static_assert(offsetof(Wrestler, roll_factor) == 0xE4);
static_assert(offsetof(Wrestler, lying_hit_count) == 0xE5); static_assert(offsetof(Wrestler, hurt_part) == 0xE7); static_assert(offsetof(Wrestler, unknown_e8) == 0xE8);
static_assert(offsetof(Wrestler, control_flags) == 0xE9); static_assert(offsetof(Wrestler, dive_flags) == 0xEA); static_assert(offsetof(Wrestler, grapple_flags) == 0xEB);
static_assert(offsetof(Wrestler, posture) == 0xEC); static_assert(offsetof(Wrestler, attack_input) == 0xED); static_assert(offsetof(Wrestler, meter_flags) == 0xEE);
static_assert(offsetof(Wrestler, held_flags) == 0xEF); static_assert(offsetof(Wrestler, tie_up_bits) == 0xF0); static_assert(offsetof(Wrestler, run_in_bits) == 0xF1);
static_assert(offsetof(Wrestler, tag_flags) == 0xF2); static_assert(offsetof(Wrestler, look_bits) == 0xF3); static_assert(offsetof(Wrestler, turnbuckle_bits) == 0xF4);
static_assert(offsetof(Wrestler, state_byte_f5) == 0xF5); static_assert(offsetof(Wrestler, state_bits_f6) == 0xF6); static_assert(offsetof(Wrestler, cage_bits) == 0xF7);
static_assert(offsetof(Wrestler, rumble_index) == 0xF8); static_assert(offsetof(Wrestler, x) == 0xFC); static_assert(offsetof(Wrestler, y) == 0x100);
static_assert(offsetof(Wrestler, z) == 0x104); static_assert(offsetof(Wrestler, angle_108) == 0x108); static_assert(offsetof(Wrestler, facing) == 0x10C);
static_assert(offsetof(Wrestler, angle_110) == 0x110); static_assert(offsetof(Wrestler, body_quad_x) == 0x114); static_assert(offsetof(Wrestler, pos_y_118) == 0x118);
static_assert(offsetof(Wrestler, body_quad_z) == 0x11C); static_assert(offsetof(Wrestler, body_pts) == 0x120); static_assert(offsetof(Wrestler, walk_target_x) == 0x264);
static_assert(offsetof(Wrestler, walk_target_y) == 0x268); static_assert(offsetof(Wrestler, walk_target_z) == 0x26C); static_assert(offsetof(Wrestler, walk_mid_x) == 0x270);
static_assert(offsetof(Wrestler, walk_mid_y) == 0x274); static_assert(offsetof(Wrestler, walk_mid_z) == 0x278); static_assert(offsetof(Wrestler, walk_end_x) == 0x27C);
static_assert(offsetof(Wrestler, walk_end_y) == 0x280); static_assert(offsetof(Wrestler, walk_end_z) == 0x284); static_assert(offsetof(Wrestler, slide_x) == 0x288);
static_assert(offsetof(Wrestler, dive_height_step) == 0x28C); static_assert(offsetof(Wrestler, slide_z) == 0x290); static_assert(offsetof(Wrestler, slide_turn) == 0x298);
static_assert(offsetof(Wrestler, landing_x) == 0x2A0); static_assert(offsetof(Wrestler, landing_y) == 0x2A4); static_assert(offsetof(Wrestler, landing_z) == 0x2A8);
static_assert(offsetof(Wrestler, word_2ac) == 0x2AC); static_assert(offsetof(Wrestler, join_heading) == 0x2B0); static_assert(offsetof(Wrestler, word_2b4) == 0x2B4);
static_assert(offsetof(Wrestler, target_distance) == 0x2B8); static_assert(offsetof(Wrestler, walk_progress) == 0x2BC); static_assert(offsetof(Wrestler, walk_progress_step) == 0x2C0);
static_assert(offsetof(Wrestler, body_part_health) == 0x2C4); static_assert(offsetof(Wrestler, vertical_speed) == 0x2DC); static_assert(offsetof(Wrestler, gravity) == 0x2E0);
static_assert(offsetof(Wrestler, match_info) == 0x2E4); static_assert(offsetof(Wrestler, anim_rec) == 0x2E8); static_assert(offsetof(Wrestler, file_frames) == 0x302);
static_assert(offsetof(Wrestler, move_owner) == 0x304); static_assert(offsetof(Wrestler, move_306) == 0x306); static_assert(offsetof(Wrestler, move_index) == 0x308);
static_assert(offsetof(Wrestler, move) == 0x30A); static_assert(offsetof(Wrestler, move_variant) == 0x30C); static_assert(offsetof(Wrestler, move_30e) == 0x30E);
static_assert(offsetof(Wrestler, move_record) == 0x310); static_assert(offsetof(Wrestler, taken_move_owner) == 0x314); static_assert(offsetof(Wrestler, taken_move_306) == 0x316);
static_assert(offsetof(Wrestler, taken_move_index) == 0x318); static_assert(offsetof(Wrestler, taken_move) == 0x31A); static_assert(offsetof(Wrestler, taken_move_variant) == 0x31C);
static_assert(offsetof(Wrestler, taken_move_30e) == 0x31E); static_assert(offsetof(Wrestler, taken_rec) == 0x320); static_assert(offsetof(Wrestler, alt_damage_move_id) == 0x33C);
static_assert(offsetof(Wrestler, taken_record_flags) == 0x340); static_assert(offsetof(Wrestler, move_tally) == 0x344); static_assert(offsetof(Wrestler, nearest_wall) == 0x348);
static_assert(offsetof(Wrestler, second_wall) == 0x34C); static_assert(offsetof(Wrestler, zone_override) == 0x350); static_assert(offsetof(Wrestler, pull_wall) == 0x354);

// ---------------------------------------------------------------------------------------------
// MatchInfo  <->  nm::view::MatchInfoView (ref/nm_views.h), nm::field::MatchInfo (ref/nm_fields.h)
// Size 0x40 bytes: verified by ref/native_rom_hook_orig_ring.cpp orig_set_up_match_memory (`unpacked_movesets + (j << 6)`).
// Conversions: 0 [ptr] field(s); 14 sub-word field(s) need [be] loads; 1 overlapping alias accessor(s).
// attack_by_part (+0xA) and defence_by_part (+0xF) are single u8 accessors in ref/; whether the following
// gap bytes are further per-part entries is [unverified].
struct MatchInfo {
    std::array<u8, 0x1B> bytes_00_1a;         // +0x000..+0x01A  style_0..7 (walk_row..byte_7), stat_0..13 (own_object_kind..weight_class), trait_0..4 (incl. byte_18)
    u8 pad_1b;                                // +0x01B
    u16 move_word_0;                          // +0x01C  u16 [be]
    u8 param_1e;                              // +0x01E  u8 [be]
    u8 param_1f;                              // +0x01F  u8 [be]
    u16 move_word_1;                          // +0x020  u16 [be]
    u8 param_22;                              // +0x022  u8 [be]
    u8 param_23;                              // +0x023  u8 [be]
    u8 param_24;                              // +0x024  u8 [be]
    u8 param_25;                              // +0x025  u8 [be]
    u8 param_26;                              // +0x026  u8 [be]
    u8 param_27;                              // +0x027  u8 [be]
    u16 ai_word_0;                            // +0x028  u16 [be]
    u16 ai_word_1;                            // +0x02A  u16 [be]
    u16 ai_word_2;                            // +0x02C  u16 [be]
    u16 ai_word_3;                            // +0x02E  u16 [be] (unpacked_moveset_superstar)
    u8 ai_byte_0;                             // +0x030  u8 [be]
    u8 ai_byte_1;                             // +0x031  u8 [be]
    u8 ai_byte_2;                             // +0x032  u8 [be]
    u8 ai_byte_3;                             // +0x033  u8 [be] (unpacked_moveset_costume)
    s32 ability_bits;                         // +0x034  s32
    s32 move_bits;                            // +0x038  s32
    u16 special_move_bits;                    // +0x03C  u16 [be]
    u8 extra_byte;                            // +0x03E  u8 [be]
    u8 pad_3f;                                // +0x03F
};
static_assert(sizeof(MatchInfo) == 0x40, "MatchInfo: size must match the RDRAM record");
static_assert(alignof(MatchInfo) <= 4, "MatchInfo: RDRAM records are at most word aligned");
static_assert(offsetof(MatchInfo, bytes_00_1a) == 0x0); static_assert(offsetof(MatchInfo, move_word_0) == 0x1C);
static_assert(offsetof(MatchInfo, move_word_1) == 0x20); static_assert(offsetof(MatchInfo, ai_word_0) == 0x28);
static_assert(offsetof(MatchInfo, ai_word_3) == 0x2E); static_assert(offsetof(MatchInfo, ai_byte_3) == 0x33);
static_assert(offsetof(MatchInfo, ability_bits) == 0x34); static_assert(offsetof(MatchInfo, move_bits) == 0x38);
static_assert(offsetof(MatchInfo, special_move_bits) == 0x3C); static_assert(offsetof(MatchInfo, extra_byte) == 0x3E);

// ---------------------------------------------------------------------------------------------
// StepContext  <->  nm::view::StepContextView (ref/nm_views.h), nm::field::StepContext (ref/nm_fields.h)
// Size: [unverified] -- ref/ gives no stride; last named field ends at +0x40 (lower bound).
// Conversions: 5 [ptr] field(s); 3 sub-word field(s) need [be] loads; 2 overlapping alias accessor(s).
// his_record / target_record are addresses of Wrestler records: ref/native_rom_hook_orig_hud.cpp
// (`his_ptr = step_ctx.his_record(); WrestlerView wrestler(his_ptr)`, `WrestlerView(step_ctx.target_record())`).
struct StepContext {
    s32 slot;                                 // +0x000  s32
    //   alias: slot_hi (s16) @ +0x2 == (s16)(slot & 0xFFFF)  [be] big-endian sub-field of slot
    s32 target_slot;                          // +0x004  s32
    std::array<u8, 0xC> gap_008;  // +0x008  no view field in ref/ covers these 12 byte(s); copy verbatim
    s32 taunt_input;                          // +0x014  s32
    std::array<u8, 0x8> gap_018;  // +0x018  no view field in ref/ covers these 8 byte(s); copy verbatim
    u16 controls_held;                        // +0x020  u16 [be]
    u16 controls_pressed;                     // +0x022  u16 [be]
    s32 stick_heading;                        // +0x024  s32
    //   alias: buttons (u16) @ +0x26 == (u16)(stick_heading & 0xFFFF)  [be] big-endian sub-field of stick_heading
    u16 word_28;                              // +0x028  u16 [be]
    std::array<u8, 0x2> gap_02a;  // +0x02A  no view field in ref/ covers these 2 byte(s); copy verbatim
    GuestPtr<void> his_record;                // +0x02C  P<void> [ptr] 32-bit N64 address, not a host pointer
    GuestPtr<void> target_record;             // +0x030  P<void> [ptr] 32-bit N64 address, not a host pointer
    GuestPtr<void> other_record_1;            // +0x034  P<void> [ptr] 32-bit N64 address, not a host pointer
    GuestPtr<void> other_record_2;            // +0x038  P<void> [ptr] 32-bit N64 address, not a host pointer
    GuestPtr<void> other_record_3;            // +0x03C  P<void> [ptr] 32-bit N64 address, not a host pointer
};
static_assert(alignof(StepContext) <= 4, "StepContext: RDRAM records are at most word aligned");
static_assert(offsetof(StepContext, slot) == 0x0); static_assert(offsetof(StepContext, target_slot) == 0x4); static_assert(offsetof(StepContext, taunt_input) == 0x14);
static_assert(offsetof(StepContext, controls_held) == 0x20); static_assert(offsetof(StepContext, controls_pressed) == 0x22); static_assert(offsetof(StepContext, stick_heading) == 0x24);
static_assert(offsetof(StepContext, word_28) == 0x28); static_assert(offsetof(StepContext, his_record) == 0x2C); static_assert(offsetof(StepContext, target_record) == 0x30);
static_assert(offsetof(StepContext, other_record_1) == 0x34); static_assert(offsetof(StepContext, other_record_2) == 0x38); static_assert(offsetof(StepContext, other_record_3) == 0x3C);

// ---------------------------------------------------------------------------------------------
// AiRecord  <->  nm::view::AiRecordView (ref/nm_views.h), nm::field::AiRecord (ref/nm_fields.h)
// Size: [unverified] -- ref/ gives no stride; last named field ends at +0xB0 (lower bound).
// Conversions: 0 [ptr] field(s); 23 sub-word field(s) need [be] loads; 2 overlapping alias accessor(s).
struct AiRecord {
    s32 plan;                                 // +0x000  s32
    s32 plan_step;                            // +0x004  s32
    s32 plan_substep;                         // +0x008  s32
    u16 buttons_held;                         // +0x00C  u16 [be]
    //   alias: word_c (s16) @ +0xC == buttons_held (same bytes, other signedness)
    u16 buttons_pressed;                      // +0x00E  u16 [be]
    u16 built_buttons;                        // +0x010  u16 [be]
    std::array<u8, 0x1> gap_012;  // +0x012  no view field in ref/ covers these 1 byte(s); copy verbatim
    s8 special_byte_13;                       // +0x013  s8 [be]
    s8 special_byte_14;                       // +0x014  s8 [be]
    std::array<u8, 0x3> gap_015;  // +0x015  no view field in ref/ covers these 3 byte(s); copy verbatim
    s32 step_counter;                         // +0x018  s32
    s32 difficulty;                           // +0x01C  s32
    s32 skill_chance;                         // +0x020  s32
    s32 own_situation;                        // +0x024  s32
    f32 body_part_estimate_0;                 // +0x028  f32 [f32] raw IEEE-754 bits
    f32 body_part_estimate_1;                 // +0x02C  f32 [f32] raw IEEE-754 bits
    f32 body_part_estimate_2;                 // +0x030  f32 [f32] raw IEEE-754 bits
    f32 body_part_estimate_3;                 // +0x034  f32 [f32] raw IEEE-754 bits
    f32 body_part_estimate_4;                 // +0x038  f32 [f32] raw IEEE-754 bits
    s16 own_stamina_estimate;                 // +0x03C  s16 [be]
    s16 own_spirit_estimate;                  // +0x03E  s16 [be]
    s16 own_quadrant;                         // +0x040  s16 [be]
    s16 own_vector_quadrant;                  // +0x042  s16 [be]
    //   alias: flag_43 (u8) @ +0x43 == (u8)(own_vector_quadrant & 0xFF)  [be] big-endian sub-field of own_vector_quadrant
    s16 own_last_state;                       // +0x044  s16 [be]
    std::array<u8, 0x2> gap_046;  // +0x046  no view field in ref/ covers these 2 byte(s); copy verbatim
    s32 target_situation;                     // +0x048  s32
    s16 target_stamina_estimate;              // +0x04C  s16 [be]
    s16 target_spirit_estimate;               // +0x04E  s16 [be]
    s16 target_down_time;                     // +0x050  s16 [be]
    s16 target_corner;                        // +0x052  s16 [be]
    s16 target_vector_quadrant;               // +0x054  s16 [be]
    s16 target_state_at_plan;                 // +0x056  s16 [be]
    std::array<u8, 0x4> gap_058;  // +0x058  no view field in ref/ covers these 4 byte(s); copy verbatim
    s16 word_5c;                              // +0x05C  s16 [be]
    s16 punishment_countdown;                 // +0x05E  s16 [be]
    f32 estimate_of_68;                       // +0x060  f32 [f32] raw IEEE-754 bits
    s32 heading;                              // +0x064  s32
    f32 target_distance;                      // +0x068  f32 [f32] raw IEEE-754 bits
    f32 corner_distance;                      // +0x06C  f32 [f32] raw IEEE-754 bits
    f32 corner_distance_1;                    // +0x070  f32 [f32] raw IEEE-754 bits
    f32 corner_distance_2;                    // +0x074  f32 [f32] raw IEEE-754 bits
    f32 corner_distance_3;                    // +0x078  f32 [f32] raw IEEE-754 bits
    f32 reach_distance;                       // +0x07C  f32 [f32] raw IEEE-754 bits
    u8 ai_flags;                              // +0x080  u8 [be]
    std::array<u8, 0x1> gap_081;  // +0x081  no view field in ref/ covers these 1 byte(s); copy verbatim
    u16 place_bits;                           // +0x082  u16 [be]
    u16 choice_bits;                          // +0x084  u16 [be]
    s16 follow_up_plan;                       // +0x086  s16 [be]
    s32 move_list;                            // +0x088  s32
    s32 level_values;                         // +0x08C  s32
    f32 reading_90;                           // +0x090  f32 [f32] raw IEEE-754 bits
    std::array<u8, 0x6> gap_094;  // +0x094  no view field in ref/ covers these 6 byte(s); copy verbatim
    s16 plan_counter_9a;                      // +0x09A  s16 [be]
    s32 plan_step_count;                      // +0x09C  s32
    f32 plan_distance;                        // +0x0A0  f32 [f32] raw IEEE-754 bits
    f32 plan_point_x;                         // +0x0A4  f32 [f32] raw IEEE-754 bits
    s32 plan_point_y;                         // +0x0A8  s32
    f32 plan_point_z;                         // +0x0AC  f32 [f32] raw IEEE-754 bits
};
static_assert(sizeof(AiRecord) == 0xB0, "AiRecord: verified stride (docs/PHASE_CD_STRIDES_REPORT.md)");
static_assert(alignof(AiRecord) <= 4, "AiRecord: RDRAM records are at most word aligned");
static_assert(offsetof(AiRecord, plan) == 0x0); static_assert(offsetof(AiRecord, plan_step) == 0x4); static_assert(offsetof(AiRecord, plan_substep) == 0x8);
static_assert(offsetof(AiRecord, buttons_held) == 0xC); static_assert(offsetof(AiRecord, buttons_pressed) == 0xE); static_assert(offsetof(AiRecord, built_buttons) == 0x10);
static_assert(offsetof(AiRecord, special_byte_13) == 0x13); static_assert(offsetof(AiRecord, special_byte_14) == 0x14); static_assert(offsetof(AiRecord, step_counter) == 0x18);
static_assert(offsetof(AiRecord, difficulty) == 0x1C); static_assert(offsetof(AiRecord, skill_chance) == 0x20); static_assert(offsetof(AiRecord, own_situation) == 0x24);
static_assert(offsetof(AiRecord, own_stamina_estimate) == 0x3C); static_assert(offsetof(AiRecord, own_spirit_estimate) == 0x3E); static_assert(offsetof(AiRecord, own_quadrant) == 0x40);
static_assert(offsetof(AiRecord, own_vector_quadrant) == 0x42); static_assert(offsetof(AiRecord, own_last_state) == 0x44); static_assert(offsetof(AiRecord, target_situation) == 0x48);
static_assert(offsetof(AiRecord, target_stamina_estimate) == 0x4C); static_assert(offsetof(AiRecord, target_spirit_estimate) == 0x4E); static_assert(offsetof(AiRecord, target_down_time) == 0x50);
static_assert(offsetof(AiRecord, target_corner) == 0x52); static_assert(offsetof(AiRecord, target_vector_quadrant) == 0x54); static_assert(offsetof(AiRecord, target_state_at_plan) == 0x56);
static_assert(offsetof(AiRecord, word_5c) == 0x5C); static_assert(offsetof(AiRecord, punishment_countdown) == 0x5E); static_assert(offsetof(AiRecord, estimate_of_68) == 0x60);
static_assert(offsetof(AiRecord, heading) == 0x64); static_assert(offsetof(AiRecord, target_distance) == 0x68); static_assert(offsetof(AiRecord, corner_distance) == 0x6C);
static_assert(offsetof(AiRecord, corner_distance_1) == 0x70); static_assert(offsetof(AiRecord, corner_distance_2) == 0x74); static_assert(offsetof(AiRecord, corner_distance_3) == 0x78);
static_assert(offsetof(AiRecord, reach_distance) == 0x7C); static_assert(offsetof(AiRecord, ai_flags) == 0x80); static_assert(offsetof(AiRecord, place_bits) == 0x82);
static_assert(offsetof(AiRecord, choice_bits) == 0x84); static_assert(offsetof(AiRecord, follow_up_plan) == 0x86); static_assert(offsetof(AiRecord, move_list) == 0x88);
static_assert(offsetof(AiRecord, level_values) == 0x8C); static_assert(offsetof(AiRecord, reading_90) == 0x90); static_assert(offsetof(AiRecord, plan_counter_9a) == 0x9A);
static_assert(offsetof(AiRecord, plan_step_count) == 0x9C); static_assert(offsetof(AiRecord, plan_distance) == 0xA0); static_assert(offsetof(AiRecord, plan_point_x) == 0xA4);
static_assert(offsetof(AiRecord, plan_point_y) == 0xA8); static_assert(offsetof(AiRecord, plan_point_z) == 0xAC);

// ---------------------------------------------------------------------------------------------
// MatchObject  <->  nm::view::MatchObjectView (ref/nm_views.h), nm::field::MatchObject (ref/nm_fields.h)
// Size: [unverified] -- ref/ gives no stride; last named field ends at +0xB4 (lower bound).
// Conversions: 0 [ptr] field(s); 1 sub-word field(s) need [be] loads; 5 overlapping alias accessor(s).
struct MatchObject {
    s32 holder;                               // +0x000  s32
    s32 kind;                                 // +0x004  s32
    //   alias: kind_low (s16) @ +0x6 == (s16)(kind & 0xFFFF)  [be] big-endian sub-field of kind
    s32 held_by;                              // +0x008  s32
    //   alias: held_by_low (s16) @ +0xA == (s16)(held_by & 0xFFFF)  [be] big-endian sub-field of held_by
    s32 last_holder;                          // +0x00C  s32
    s32 link_10;                              // +0x010  s32
    s32 climber_side_0;                       // +0x014  s32
    s32 climber_side_1;                       // +0x018  s32
    s32 tip_count;                            // +0x01C  s32
    u16 flags;                                // +0x020  u16 [be]
    //   alias: flags_w (s32) @ +0x20 spans +0x20..+0x23: big-endian word == (flags << 16) plus 2 unnamed gap byte(s)  [be]
    std::array<u8, 0x2> gap_022;  // +0x022  no view field in ref/ covers these 2 byte(s); copy verbatim
    s32 wobble_time;                          // +0x024  s32
    f32 wobble_x;                             // +0x028  f32 [f32] raw IEEE-754 bits
    f32 wobble_y;                             // +0x02C  f32 [f32] raw IEEE-754 bits
    f32 wobble_z;                             // +0x030  f32 [f32] raw IEEE-754 bits
    s32 kept_angle_34;                        // +0x034  s32
    s32 kept_angle_38;                        // +0x038  s32
    s32 kept_angle_3c;                        // +0x03C  s32
    s32 kept_angle_40;                        // +0x040  s32
    f32 x;                                    // +0x044  f32 [f32] raw IEEE-754 bits
    //   alias: x_i (s32) @ +0x44 == x (bit cast of the same 32-bit word, never a numeric conversion)
    f32 y;                                    // +0x048  f32 [f32] raw IEEE-754 bits
    f32 z;                                    // +0x04C  f32 [f32] raw IEEE-754 bits
    //   alias: z_i (s32) @ +0x4C == z (bit cast of the same 32-bit word, never a numeric conversion)
    s32 angle_50;                             // +0x050  s32
    s32 angle_54;                             // +0x054  s32
    s32 angle_58;                             // +0x058  s32
    s32 angle_5c;                             // +0x05C  s32
    f32 velocity_x;                           // +0x060  f32 [f32] raw IEEE-754 bits
    f32 velocity_y;                           // +0x064  f32 [f32] raw IEEE-754 bits
    f32 velocity_z;                           // +0x068  f32 [f32] raw IEEE-754 bits
    s32 spin_6c;                              // +0x06C  s32
    s32 spin_70;                              // +0x070  s32
    s32 spin_74;                              // +0x074  s32
    f32 spin;                                 // +0x078  f32 [f32] raw IEEE-754 bits
    f32 gravity;                              // +0x07C  f32 [f32] raw IEEE-754 bits
    f32 unknown_80;                           // +0x080  f32 [f32] raw IEEE-754 bits
    f32 unknown_84;                           // +0x084  f32 [f32] raw IEEE-754 bits
    f32 spin_step_88;                         // +0x088  f32 [f32] raw IEEE-754 bits
    f32 spin_step_8c;                         // +0x08C  f32 [f32] raw IEEE-754 bits
    s32 spin_step_90;                         // +0x090  s32
    s32 spin_94;                              // +0x094  s32
    f32 effect_speed_98;                      // +0x098  f32 [f32] raw IEEE-754 bits
    f32 effect_speed_9c;                      // +0x09C  f32 [f32] raw IEEE-754 bits
    f32 effect_speed_a0;                      // +0x0A0  f32 [f32] raw IEEE-754 bits
    f32 effect_speed_a0_step;                 // +0x0A4  f32 [f32] raw IEEE-754 bits
    f32 kept_x;                               // +0x0A8  f32 [f32] raw IEEE-754 bits
    f32 kept_y;                               // +0x0AC  f32 [f32] raw IEEE-754 bits
    f32 kept_z;                               // +0x0B0  f32 [f32] raw IEEE-754 bits
};
static_assert(sizeof(MatchObject) == 0xB4, "MatchObject: verified stride (docs/PHASE_CD_STRIDES_REPORT.md)");
static_assert(alignof(MatchObject) <= 4, "MatchObject: RDRAM records are at most word aligned");
static_assert(offsetof(MatchObject, holder) == 0x0); static_assert(offsetof(MatchObject, kind) == 0x4); static_assert(offsetof(MatchObject, held_by) == 0x8);
static_assert(offsetof(MatchObject, last_holder) == 0xC); static_assert(offsetof(MatchObject, link_10) == 0x10); static_assert(offsetof(MatchObject, climber_side_0) == 0x14);
static_assert(offsetof(MatchObject, climber_side_1) == 0x18); static_assert(offsetof(MatchObject, tip_count) == 0x1C); static_assert(offsetof(MatchObject, flags) == 0x20);
static_assert(offsetof(MatchObject, wobble_time) == 0x24); static_assert(offsetof(MatchObject, wobble_x) == 0x28); static_assert(offsetof(MatchObject, wobble_y) == 0x2C);
static_assert(offsetof(MatchObject, wobble_z) == 0x30); static_assert(offsetof(MatchObject, kept_angle_34) == 0x34); static_assert(offsetof(MatchObject, kept_angle_38) == 0x38);
static_assert(offsetof(MatchObject, kept_angle_3c) == 0x3C); static_assert(offsetof(MatchObject, kept_angle_40) == 0x40); static_assert(offsetof(MatchObject, x) == 0x44);
static_assert(offsetof(MatchObject, y) == 0x48); static_assert(offsetof(MatchObject, z) == 0x4C); static_assert(offsetof(MatchObject, angle_50) == 0x50);
static_assert(offsetof(MatchObject, angle_54) == 0x54); static_assert(offsetof(MatchObject, angle_58) == 0x58); static_assert(offsetof(MatchObject, angle_5c) == 0x5C);
static_assert(offsetof(MatchObject, velocity_x) == 0x60); static_assert(offsetof(MatchObject, velocity_y) == 0x64); static_assert(offsetof(MatchObject, velocity_z) == 0x68);
static_assert(offsetof(MatchObject, spin_6c) == 0x6C); static_assert(offsetof(MatchObject, spin_70) == 0x70); static_assert(offsetof(MatchObject, spin_74) == 0x74);
static_assert(offsetof(MatchObject, spin) == 0x78); static_assert(offsetof(MatchObject, gravity) == 0x7C); static_assert(offsetof(MatchObject, unknown_80) == 0x80);
static_assert(offsetof(MatchObject, unknown_84) == 0x84); static_assert(offsetof(MatchObject, spin_step_88) == 0x88); static_assert(offsetof(MatchObject, spin_step_8c) == 0x8C);
static_assert(offsetof(MatchObject, spin_step_90) == 0x90); static_assert(offsetof(MatchObject, spin_94) == 0x94); static_assert(offsetof(MatchObject, effect_speed_98) == 0x98);
static_assert(offsetof(MatchObject, effect_speed_9c) == 0x9C); static_assert(offsetof(MatchObject, effect_speed_a0) == 0xA0); static_assert(offsetof(MatchObject, effect_speed_a0_step) == 0xA4);
static_assert(offsetof(MatchObject, kept_x) == 0xA8); static_assert(offsetof(MatchObject, kept_y) == 0xAC); static_assert(offsetof(MatchObject, kept_z) == 0xB0);

// ---------------------------------------------------------------------------------------------
// MatchRules  <->  nm::view::MatchRulesView (ref/nm_views.h), nm::field::MatchRules (ref/nm_fields.h)
// Size: [unverified] -- ref/ gives no stride; last named field ends at +0x9 (lower bound).
// Conversions: 0 [ptr] field(s); 7 sub-word field(s) need [be] loads; 0 overlapping alias accessor(s).
struct MatchRules {
    std::array<u8, 0x1> gap_000;  // +0x000  no view field in ref/ covers these 1 byte(s); copy verbatim
    u8 pinfall;                               // +0x001  u8 [be]
    u8 submission;                            // +0x002  u8 [be]
    u8 tko;                                   // +0x003  u8 [be]
    u8 rope_break;                            // +0x004  u8 [be]
    u8 dq;                                    // +0x005  u8 [be]
    std::array<u8, 0x1> gap_006;  // +0x006  no view field in ref/ covers these 1 byte(s); copy verbatim
    u8 count_out;                             // +0x007  u8 [be]
    u8 blood;                                 // +0x008  u8 [be]
};
static_assert(alignof(MatchRules) <= 4, "MatchRules: RDRAM records are at most word aligned");
static_assert(offsetof(MatchRules, pinfall) == 0x1); static_assert(offsetof(MatchRules, submission) == 0x2); static_assert(offsetof(MatchRules, tko) == 0x3);
static_assert(offsetof(MatchRules, rope_break) == 0x4); static_assert(offsetof(MatchRules, dq) == 0x5); static_assert(offsetof(MatchRules, count_out) == 0x7);
static_assert(offsetof(MatchRules, blood) == 0x8);

// ---------------------------------------------------------------------------------------------
// RopePush  <->  nm::view::RopePushView (ref/nm_views.h), nm::field::RopePush (ref/nm_fields.h)
// Size: [unverified] -- ref/ gives no stride; last named field ends at +0x28 (lower bound).
// Conversions: 0 [ptr] field(s); 2 sub-word field(s) need [be] loads; 1 overlapping alias accessor(s).
struct RopePush {
    s16 kind;                                 // +0x000  s16 [be]
    s16 frames;                               // +0x002  s16 [be]
    s32 place;                                // +0x004  s32
    //   alias: place_f (f32) @ +0x4 == place (bit cast of the same 32-bit word, never a numeric conversion)
    f32 current_y;                            // +0x008  f32 [f32] raw IEEE-754 bits
    f32 current_z;                            // +0x00C  f32 [f32] raw IEEE-754 bits
    std::array<u8, 0x4> gap_010;  // +0x010  no view field in ref/ covers these 4 byte(s); copy verbatim
    f32 target_y;                             // +0x014  f32 [f32] raw IEEE-754 bits
    f32 target_z;                             // +0x018  f32 [f32] raw IEEE-754 bits
    std::array<u8, 0x4> gap_01c;  // +0x01C  no view field in ref/ covers these 4 byte(s); copy verbatim
    f32 step_y;                               // +0x020  f32 [f32] raw IEEE-754 bits
    f32 step_z;                               // +0x024  f32 [f32] raw IEEE-754 bits
};
static_assert(sizeof(RopePush) == 0x28, "RopePush: verified stride (docs/PHASE_CD_STRIDES_REPORT.md)");
static_assert(alignof(RopePush) <= 4, "RopePush: RDRAM records are at most word aligned");
static_assert(offsetof(RopePush, kind) == 0x0); static_assert(offsetof(RopePush, frames) == 0x2); static_assert(offsetof(RopePush, place) == 0x4);
static_assert(offsetof(RopePush, current_y) == 0x8); static_assert(offsetof(RopePush, current_z) == 0xC); static_assert(offsetof(RopePush, target_y) == 0x14);
static_assert(offsetof(RopePush, target_z) == 0x18); static_assert(offsetof(RopePush, step_y) == 0x20); static_assert(offsetof(RopePush, step_z) == 0x24);

// ---------------------------------------------------------------------------------------------
// WallRecord  <->  nm::view::WallRecordView (ref/nm_views.h), nm::field::WallRecord (ref/nm_fields.h)
// Size: [unverified] -- ref/ gives no stride; last named field ends at +0x30 (lower bound).
// Conversions: 0 [ptr] field(s); 8 sub-word field(s) need [be] loads; 0 overlapping alias accessor(s).
struct WallRecord {
    s16 corner_x;                             // +0x000  s16 [be]
    u16 corner0_y;                            // +0x002  u16 [be]
    std::array<u8, 0x4> gap_004;  // +0x004  no view field in ref/ covers these 4 byte(s); copy verbatim
    u16 corner1_y;                            // +0x008  u16 [be]
    std::array<u8, 0x4> gap_00a;  // +0x00A  no view field in ref/ covers these 4 byte(s); copy verbatim
    u16 corner2_y;                            // +0x00E  u16 [be]
    std::array<u8, 0x4> gap_010;  // +0x010  no view field in ref/ covers these 4 byte(s); copy verbatim
    u16 corner3_y;                            // +0x014  u16 [be]
    std::array<u8, 0x2> gap_016;  // +0x016  no view field in ref/ covers these 2 byte(s); copy verbatim
    f32 normal_x;                             // +0x018  f32 [f32] raw IEEE-754 bits
    f32 normal_y;                             // +0x01C  f32 [f32] raw IEEE-754 bits
    f32 normal_z;                             // +0x020  f32 [f32] raw IEEE-754 bits
    u16 wall_number;                          // +0x024  u16 [be]
    u16 kind;                                 // +0x026  u16 [be]
    u16 flags;                                // +0x028  u16 [be]
    std::array<u8, 0x2> gap_02a;  // +0x02A  no view field in ref/ covers these 2 byte(s); copy verbatim
    s32 next;                                 // +0x02C  s32
};
static_assert(sizeof(WallRecord) == 0x30, "WallRecord: verified stride (docs/PHASE_CD_STRIDES_REPORT.md)");
static_assert(alignof(WallRecord) <= 4, "WallRecord: RDRAM records are at most word aligned");
static_assert(offsetof(WallRecord, corner_x) == 0x0); static_assert(offsetof(WallRecord, corner0_y) == 0x2); static_assert(offsetof(WallRecord, corner1_y) == 0x8);
static_assert(offsetof(WallRecord, corner2_y) == 0xE); static_assert(offsetof(WallRecord, corner3_y) == 0x14); static_assert(offsetof(WallRecord, normal_x) == 0x18);
static_assert(offsetof(WallRecord, normal_y) == 0x1C); static_assert(offsetof(WallRecord, normal_z) == 0x20); static_assert(offsetof(WallRecord, wall_number) == 0x24);
static_assert(offsetof(WallRecord, kind) == 0x26); static_assert(offsetof(WallRecord, flags) == 0x28); static_assert(offsetof(WallRecord, next) == 0x2C);

// ---------------------------------------------------------------------------------------------
// ControlHistory  <->  nm::view::ControlHistoryView (nm_views.h), nm::field::ControlHistory (nm_fields.h)
// Size: 0x38 bytes (verified by tfs_push_control_history / six_layout.h; 32 slots at 0x8017DD30).
struct ControlHistory {
    std::array<u16, 10> held_ring;            // +0x000..+0x013  u16 [be] (0 = held_history, 1 = held_prev)
    std::array<u16, 10> pressed_ring;         // +0x014..+0x027  u16 [be] (0 = pressed_history, 1 = pressed_prev)
    u16 held;                                 // +0x028  u16 [be]
    u16 pressed;                              // +0x02A  u16 [be]
    s16 input_stick_x;                        // +0x02C  s16 [be] (slot_input_stick_x / ControlFrameInput::stick_x)
    s16 input_stick_y;                        // +0x02E  s16 [be] (slot_input_stick_y / ControlFrameInput::stick_y)
    s8 taunt;                                 // +0x030  s8  [be] (control_history_taunt / ControlFrameInput::flag_8)
    u8 pad_031;                               // +0x031  u8
    s16 stick_x;                              // +0x032  s16 [be] (control_history_held_recent / ControlFrameInput::held_recent)
    s16 stick_y;                              // +0x034  s16 [be] (control_history_pressed_recent / ControlFrameInput::pressed_recent)
    u16 w36;                                  // +0x036  u16 [be] (control_history_held_previous / ControlFrameInput::held_prev)
};
static_assert(sizeof(ControlHistory) == 0x38, "ControlHistory: size must match 0x38 RDRAM stride");
static_assert(alignof(ControlHistory) <= 4, "ControlHistory: RDRAM records are at most word aligned");
static_assert(offsetof(ControlHistory, held_ring) == 0x0); static_assert(offsetof(ControlHistory, pressed_ring) == 0x14);
static_assert(offsetof(ControlHistory, held) == 0x28); static_assert(offsetof(ControlHistory, pressed) == 0x2A);
static_assert(offsetof(ControlHistory, input_stick_x) == 0x2C); static_assert(offsetof(ControlHistory, input_stick_y) == 0x2E);
static_assert(offsetof(ControlHistory, taunt) == 0x30); static_assert(offsetof(ControlHistory, stick_x) == 0x32);
static_assert(offsetof(ControlHistory, stick_y) == 0x34); static_assert(offsetof(ControlHistory, w36) == 0x36);

// ---------------------------------------------------------------------------------------------
// SlotExtras  <->  nm::view::SlotExtrasView (ref/nm_views.h), nm::field::SlotExtras (ref/nm_fields.h)
// Size: [unverified] -- ref/ gives no stride; last named field ends at +0x8 (lower bound).
// Conversions: 0 [ptr] field(s); 8 sub-word field(s) need [be] loads; 0 overlapping alias accessor(s).
struct SlotExtras {
    s8 spirit_rate;                           // +0x000  s8 [be]
    s8 stat_1;                                // +0x001  s8 [be]
    s8 stat_2;                                // +0x002  s8 [be]
    s8 stat_3;                                // +0x003  s8 [be]
    s8 stat_4;                                // +0x004  s8 [be]
    s8 stat_5;                                // +0x005  s8 [be]
    s8 flags_6;                               // +0x006  s8 [be]
    s8 flags_7;                               // +0x007  s8 [be]
};
static_assert(alignof(SlotExtras) <= 4, "SlotExtras: RDRAM records are at most word aligned");
static_assert(offsetof(SlotExtras, spirit_rate) == 0x0); static_assert(offsetof(SlotExtras, stat_1) == 0x1); static_assert(offsetof(SlotExtras, stat_2) == 0x2);
static_assert(offsetof(SlotExtras, stat_3) == 0x3); static_assert(offsetof(SlotExtras, stat_4) == 0x4); static_assert(offsetof(SlotExtras, stat_5) == 0x5);
static_assert(offsetof(SlotExtras, flags_6) == 0x6); static_assert(offsetof(SlotExtras, flags_7) == 0x7);

// ---------------------------------------------------------------------------------------------
// MoveRecord  <->  nm::view::MoveRecordView (ref/nm_views.h), nm::field::MoveRecord (ref/nm_fields.h)
// Size: [unverified] -- ref/ gives no stride; last named field ends at +0x68 (lower bound).
// Conversions: 0 [ptr] field(s); 11 sub-word field(s) need [be] loads; 3 overlapping alias accessor(s).
struct MoveRecord {
    std::array<u8, 0x4> gap_000;  // +0x000  no view field in ref/ covers these 4 byte(s); copy verbatim
    s16 reach;                                // +0x004  s16 [be]
    u8 b6;                                    // +0x006  u8 [be]
    s8 byte_7;                                // +0x007  s8 [be]
    std::array<u8, 0x1> gap_008;  // +0x008  no view field in ref/ covers these 1 byte(s); copy verbatim
    u8 b9;                                    // +0x009  u8 [be]
    //   alias: b9_s (s8) @ +0x9 == b9 (same bytes, other signedness)
    u8 b10;                                   // +0x00A  u8 [be]
    //   alias: b10_s (s8) @ +0xA == b10 (same bytes, other signedness)
    std::array<u8, 0x1> gap_00b;  // +0x00B  no view field in ref/ covers these 1 byte(s); copy verbatim
    s8 byte_c;                                // +0x00C  s8 [be]
    u8 body_point;                            // +0x00D  u8 [be]
    std::array<u8, 0x2> gap_00e;  // +0x00E  no view field in ref/ covers these 2 byte(s); copy verbatim
    u8 body_point_10;                         // +0x010  u8 [be]
    //   alias: body_point_10_s (s8) @ +0x10 == body_point_10 (same bytes, other signedness)
    u8 byte_11;                               // +0x011  u8 [be]
    std::array<u8, 0x6> gap_012;  // +0x012  no view field in ref/ covers these 6 byte(s); copy verbatim
    s8 byte_18;                               // +0x018  s8 [be]
    std::array<u8, 0x7> gap_019;  // +0x019  no view field in ref/ covers these 7 byte(s); copy verbatim
    s32 flags;                                // +0x020  s32
    std::array<u8, 0x42> gap_024; // +0x024  no view field in ref/ covers these 66 byte(s); copy verbatim
    s16 word_66;                              // +0x066  s16 [be]
};
static_assert(alignof(MoveRecord) <= 4, "MoveRecord: RDRAM records are at most word aligned");
static_assert(offsetof(MoveRecord, reach) == 0x4); static_assert(offsetof(MoveRecord, b6) == 0x6); static_assert(offsetof(MoveRecord, byte_7) == 0x7);
static_assert(offsetof(MoveRecord, b9) == 0x9); static_assert(offsetof(MoveRecord, b10) == 0xA); static_assert(offsetof(MoveRecord, byte_c) == 0xC);
static_assert(offsetof(MoveRecord, body_point) == 0xD); static_assert(offsetof(MoveRecord, body_point_10) == 0x10); static_assert(offsetof(MoveRecord, byte_11) == 0x11);
static_assert(offsetof(MoveRecord, byte_18) == 0x18); static_assert(offsetof(MoveRecord, flags) == 0x20); static_assert(offsetof(MoveRecord, word_66) == 0x66);

// ---------------------------------------------------------------------------------------------
// Clock  <->  nm::view::ClockView (ref/nm_views.h), nm::field::Clock (ref/nm_fields.h)
// Size: [unverified] -- ref/ gives no stride; last named field ends at +0xC (lower bound).
// Conversions: 0 [ptr] field(s); 0 sub-word field(s) need [be] loads; 0 overlapping alias accessor(s).
struct Clock {
    s32 minutes;                              // +0x000  s32
    s32 seconds;                              // +0x004  s32
    s32 sub_steps;                            // +0x008  s32
};
static_assert(alignof(Clock) <= 4, "Clock: RDRAM records are at most word aligned");
static_assert(offsetof(Clock, minutes) == 0x0); static_assert(offsetof(Clock, seconds) == 0x4); static_assert(offsetof(Clock, sub_steps) == 0x8);

// ---------------------------------------------------------------------------------------------
// SlotClock  <->  nm::view::SlotClockView (ref/nm_views.h), nm::field::SlotClock (ref/nm_fields.h)
// Size: [unverified] -- ref/ gives no stride; last named field ends at +0x3 (lower bound).
// Conversions: 0 [ptr] field(s); 3 sub-word field(s) need [be] loads; 0 overlapping alias accessor(s).
struct SlotClock {
    u8 minutes;                               // +0x000  u8 [be]
    u8 seconds;                               // +0x001  u8 [be]
    u8 ticks;                                 // +0x002  u8 [be]
};
static_assert(sizeof(SlotClock) == 0x3, "SlotClock: size must match 0x3 RDRAM stride");
static_assert(alignof(SlotClock) <= 4, "SlotClock: RDRAM records are at most word aligned");
static_assert(offsetof(SlotClock, minutes) == 0x0); static_assert(offsetof(SlotClock, seconds) == 0x1); static_assert(offsetof(SlotClock, ticks) == 0x2);

// ---------------------------------------------------------------------------------------------
// SpriteCacheEntry  <->  nm::view::SpriteCacheEntryView (nm_views.h), nm::field::SpriteCacheEntry (nm_fields.h)
// Size: 0x10 bytes (verified by ui_find_sprite_cache_entry / tfs_init_sprite_cache; 128 entries at 0x80104D30).
struct SpriteCacheEntry {
    s32 file;                                 // +0x000  s32
    GuestPtr<void> picture;                   // +0x004  P<void> [ptr] 32-bit N64 address
    s32 keep;                                 // +0x008  s32
    s32 flags;                                // +0x00C  s32
};
static_assert(sizeof(SpriteCacheEntry) == 0x10, "SpriteCacheEntry: size must match 0x10 RDRAM stride");
static_assert(alignof(SpriteCacheEntry) <= 4, "SpriteCacheEntry: RDRAM records are at most word aligned");
static_assert(offsetof(SpriteCacheEntry, file) == 0x0); static_assert(offsetof(SpriteCacheEntry, picture) == 0x4);
static_assert(offsetof(SpriteCacheEntry, keep) == 0x8); static_assert(offsetof(SpriteCacheEntry, flags) == 0xC);

// =============================================================================================
// Front end / menus / HUD
// =============================================================================================

// ---------------------------------------------------------------------------------------------
// MenuRow  <->  nm::view::MenuRowView (ref/nm_views.h), nm::field::MenuRow (ref/nm_fields.h)
// Size 0x88 bytes: verified by ref/nm_views.h MenuRowView::kStride.
// Conversions: 2 [ptr] field(s); 20 sub-word field(s) need [be] loads; 18 overlapping alias accessor(s).
// 96 shared row draw-object bones and 43 screen records are built at start-up:
// ref/native_rom_hook_orig_menus.cpp (comment on the menu screen/row construction routine).
struct MenuRow {
    std::array<u8, 0x8> gap_000;  // +0x000  no view field in ref/ covers these 8 byte(s); copy verbatim
    s32 row_word_8;                           // +0x008  s32
    std::array<u8, 0xC> gap_00c;  // +0x00C  no view field in ref/ covers these 12 byte(s); copy verbatim
    s32 row_word_18;                          // +0x018  s32
    std::array<u8, 0x24> gap_01c; // +0x01C  no view field in ref/ covers these 36 byte(s); copy verbatim
    f32 x;                                    // +0x040  f32 [f32] raw IEEE-754 bits
    f32 y;                                    // +0x044  f32 [f32] raw IEEE-754 bits
    s16 slide_offset;                         // +0x048  s16 [be]
    u16 flags;                                // +0x04A  u16 [be]
    //   alias: word_4a (s16) @ +0x4A == flags (same bytes, other signedness)
    //   alias: word_4a_u (u16) @ +0x4A == flags (duplicate accessor name for the same field)
    //   alias: flags_hi (u8) @ +0x4B == (u8)(flags & 0xFF)  [be] big-endian sub-field of flags
    s8 choice;                                // +0x04C  s8 [be]
    //   alias: byte_4c (s8) @ +0x4C == choice (duplicate accessor name for the same field)
    s8 value;                                 // +0x04D  s8 [be]
    u8 stored_choice;                         // +0x04E  u8 [be]
    u8 slide_speed;                           // +0x04F  u8 [be]
    s16 bar_position;                         // +0x050  s16 [be]
    std::array<u8, 0x2> gap_052;  // +0x052  no view field in ref/ covers these 2 byte(s); copy verbatim
    s16 wobble_phase;                         // +0x054  s16 [be]
    u8 alpha;                                 // +0x056  u8 [be]
    //   alias: byte_56 (s8) @ +0x56 == alpha (same bytes, other signedness)
    //   alias: byte_56_u (u8) @ +0x56 == alpha (duplicate accessor name for the same field)
    u8 unlit;                                 // +0x057  u8 [be]
    std::array<u8, 0x2> gap_058;  // +0x058  no view field in ref/ covers these 2 byte(s); copy verbatim
    u16 help_text;                            // +0x05A  u16 [be]
    u16 word_5c;                              // +0x05C  u16 [be]
    //   alias: word_5c_s (s16) @ +0x5C == word_5c (same bytes, other signedness)
    u16 layer;                                // +0x05E  u16 [be]
    u16 label;                                // +0x060  u16 [be]
    //   alias: label_s (s16) @ +0x60 == label (same bytes, other signedness)
    //   alias: label_w (s32) @ +0x60 spans +0x60..+0x63: big-endian word == (label << 16) | kind_data  [be]
    //   alias: label_index (u8) @ +0x61 == (u8)(label & 0xFF)  [be] big-endian sub-field of label
    u16 kind_data;                            // +0x062  u16 [be]
    //   alias: kind_data_s (s16) @ +0x62 == kind_data (same bytes, other signedness)
    //   alias: flag_63 (u8) @ +0x63 == (u8)(kind_data & 0xFF)  [be] big-endian sub-field of kind_data
    GuestPtr<void> def;                       // +0x064  P<void> [ptr] 32-bit N64 address, not a host pointer
    //   alias: def_u (u32) @ +0x64 == def (the same 32-bit word read as a number / as an address)
    GuestPtr<void> style;                     // +0x068  P<void> [ptr] 32-bit N64 address, not a host pointer
    s32 draw_object;                          // +0x06C  s32
    std::array<u8, 0x4> gap_070;  // +0x070  no view field in ref/ covers these 4 byte(s); copy verbatim
    s16 list_top;                             // +0x074  s16 [be]
    //   alias: word_74 (s16) @ +0x74 == list_top (duplicate accessor name for the same field)
    //   alias: byte_75 (u8) @ +0x75 == (u8)(list_top & 0xFF)  [be] big-endian sub-field of list_top
    s16 list_count;                           // +0x076  s16 [be]
    //   alias: byte_77 (u8) @ +0x77 == (u8)(list_count & 0xFF)  [be] big-endian sub-field of list_count
    s16 word_78;                              // +0x078  s16 [be]
    //   alias: field_79 (u8) @ +0x79 == (u8)(word_78 & 0xFF)  [be] big-endian sub-field of word_78
    s16 word_7a;                              // +0x07A  s16 [be]
    //   alias: field_7b (u8) @ +0x7B == (u8)(word_7a & 0xFF)  [be] big-endian sub-field of word_7a
    u16 word_7c;                              // +0x07C  u16 [be]
    std::array<u8, 0xA> gap_07e;    // +0x07E  to the verified record end; no view field in ref/
};
static_assert(sizeof(MenuRow) == 0x88, "MenuRow: size must match the RDRAM record");
static_assert(alignof(MenuRow) <= 4, "MenuRow: RDRAM records are at most word aligned");
static_assert(offsetof(MenuRow, row_word_8) == 0x8); static_assert(offsetof(MenuRow, row_word_18) == 0x18); static_assert(offsetof(MenuRow, x) == 0x40);
static_assert(offsetof(MenuRow, y) == 0x44); static_assert(offsetof(MenuRow, slide_offset) == 0x48); static_assert(offsetof(MenuRow, flags) == 0x4A);
static_assert(offsetof(MenuRow, choice) == 0x4C); static_assert(offsetof(MenuRow, value) == 0x4D); static_assert(offsetof(MenuRow, stored_choice) == 0x4E);
static_assert(offsetof(MenuRow, slide_speed) == 0x4F); static_assert(offsetof(MenuRow, bar_position) == 0x50); static_assert(offsetof(MenuRow, wobble_phase) == 0x54);
static_assert(offsetof(MenuRow, alpha) == 0x56); static_assert(offsetof(MenuRow, unlit) == 0x57); static_assert(offsetof(MenuRow, help_text) == 0x5A);
static_assert(offsetof(MenuRow, word_5c) == 0x5C); static_assert(offsetof(MenuRow, layer) == 0x5E); static_assert(offsetof(MenuRow, label) == 0x60);
static_assert(offsetof(MenuRow, kind_data) == 0x62); static_assert(offsetof(MenuRow, def) == 0x64); static_assert(offsetof(MenuRow, style) == 0x68);
static_assert(offsetof(MenuRow, draw_object) == 0x6C); static_assert(offsetof(MenuRow, list_top) == 0x74); static_assert(offsetof(MenuRow, list_count) == 0x76);
static_assert(offsetof(MenuRow, word_78) == 0x78); static_assert(offsetof(MenuRow, word_7a) == 0x7A); static_assert(offsetof(MenuRow, word_7c) == 0x7C);

// ---------------------------------------------------------------------------------------------
// MenuRowDef  <->  nm::view::MenuRowDefView (ref/nm_views.h), nm::field::MenuRowDef (ref/nm_fields.h)
// Size: [unverified] -- ref/ gives no stride; last named field ends at +0x16 (lower bound).
// Conversions: 0 [ptr] field(s); 14 sub-word field(s) need [be] loads; 0 overlapping alias accessor(s).
struct MenuRowDef {
    s16 x;                                    // +0x000  s16 [be]
    s16 y;                                    // +0x002  s16 [be]
    u16 word_4;                               // +0x004  u16 [be]
    u8 up;                                    // +0x006  u8 [be]
    u8 down;                                  // +0x007  u8 [be]
    u8 left;                                  // +0x008  u8 [be]
    u8 right;                                 // +0x009  u8 [be]
    u16 label;                                // +0x00A  u16 [be]
    u16 help_text;                            // +0x00C  u16 [be]
    u8 style;                                 // +0x00E  u8 [be]
    u8 anim_flags;                            // +0x00F  u8 [be]
    s16 linked_item;                          // +0x010  s16 [be]
    s16 action;                               // +0x012  s16 [be]
    u16 flags;                                // +0x014  u16 [be]
};
static_assert(alignof(MenuRowDef) <= 4, "MenuRowDef: RDRAM records are at most word aligned");
static_assert(offsetof(MenuRowDef, x) == 0x0); static_assert(offsetof(MenuRowDef, y) == 0x2); static_assert(offsetof(MenuRowDef, word_4) == 0x4);
static_assert(offsetof(MenuRowDef, up) == 0x6); static_assert(offsetof(MenuRowDef, down) == 0x7); static_assert(offsetof(MenuRowDef, left) == 0x8);
static_assert(offsetof(MenuRowDef, right) == 0x9); static_assert(offsetof(MenuRowDef, label) == 0xA); static_assert(offsetof(MenuRowDef, help_text) == 0xC);
static_assert(offsetof(MenuRowDef, style) == 0xE); static_assert(offsetof(MenuRowDef, anim_flags) == 0xF); static_assert(offsetof(MenuRowDef, linked_item) == 0x10);
static_assert(offsetof(MenuRowDef, action) == 0x12); static_assert(offsetof(MenuRowDef, flags) == 0x14);

// ---------------------------------------------------------------------------------------------
// MenuScreen  <->  nm::view::MenuScreenView (ref/nm_views.h), nm::field::MenuScreen (ref/nm_fields.h)
// Size: [unverified] -- ref/ gives no stride; last named field ends at +0x138 (lower bound).
// Conversions: 2 [ptr] field(s); 8 sub-word field(s) need [be] loads; 0 overlapping alias accessor(s).
// rows is the address of a MenuRow array indexed by cursor: ref/native_rom_hook_orig_states.cpp
// orig_confirm_match_setup_item (`MenuRowView(screen_view.rows())[cursor]`).
// `bone` (+0x58) and `matrix` (+0x74) are u8 anchors of embedded regions; their extents are [unverified].
struct MenuScreen {
    GuestPtr<void> page_entry;                // +0x000  P<void> [ptr] 32-bit N64 address, not a host pointer
    s16 cursor;                               // +0x004  s16 [be]
    s16 cleared_at_start;                     // +0x006  s16 [be]
    std::array<u8, 0x2> gap_008;  // +0x008  no view field in ref/ covers these 2 byte(s); copy verbatim
    u16 moving;                               // +0x00A  u16 [be]
    s16 x_offset;                             // +0x00C  s16 [be]
    u16 ease_value;                           // +0x00E  u16 [be]
    std::array<u8, 0x2> gap_010;  // +0x010  no view field in ref/ covers these 2 byte(s); copy verbatim
    u16 ease_step;                            // +0x012  u16 [be]
    GuestPtr<void> rows;                      // +0x014  P<void> [ptr] 32-bit N64 address, not a host pointer
    std::array<u8, 0x40> gap_018; // +0x018  no view field in ref/ covers these 64 byte(s); copy verbatim
    u8 bone;                                  // +0x058  u8 [be]
    std::array<u8, 0x3> gap_059;  // +0x059  no view field in ref/ covers these 3 byte(s); copy verbatim
    s32 draw_state;                           // +0x05C  s32
    std::array<u8, 0x14> gap_060; // +0x060  no view field in ref/ covers these 20 byte(s); copy verbatim
    u8 matrix;                                // +0x074  u8 [be]
    std::array<u8, 0xBF> gap_075; // +0x075  no view field in ref/ covers these 191 byte(s); copy verbatim
    s32 draw_state_134;                       // +0x134  s32
};
static_assert(sizeof(MenuScreen) == 0x138, "MenuScreen: verified stride (docs/PHASE_CD_STRIDES_REPORT.md)");
static_assert(alignof(MenuScreen) <= 4, "MenuScreen: RDRAM records are at most word aligned");
static_assert(offsetof(MenuScreen, page_entry) == 0x0); static_assert(offsetof(MenuScreen, cursor) == 0x4); static_assert(offsetof(MenuScreen, cleared_at_start) == 0x6);
static_assert(offsetof(MenuScreen, moving) == 0xA); static_assert(offsetof(MenuScreen, x_offset) == 0xC); static_assert(offsetof(MenuScreen, ease_value) == 0xE);
static_assert(offsetof(MenuScreen, ease_step) == 0x12); static_assert(offsetof(MenuScreen, rows) == 0x14); static_assert(offsetof(MenuScreen, bone) == 0x58);
static_assert(offsetof(MenuScreen, draw_state) == 0x5C); static_assert(offsetof(MenuScreen, matrix) == 0x74); static_assert(offsetof(MenuScreen, draw_state_134) == 0x134);

// ---------------------------------------------------------------------------------------------
// PageEntry  <->  nm::view::PageEntryView (ref/nm_views.h), nm::field::PageEntry (ref/nm_fields.h)
// Size: [unverified] -- ref/ gives no stride; last named field ends at +0x5 (lower bound).
// Conversions: 1 [ptr] field(s); 1 sub-word field(s) need [be] loads; 0 overlapping alias accessor(s).
struct PageEntry {
    GuestPtr<void> defs;                      // +0x000  P<void> [ptr] 32-bit N64 address, not a host pointer
    u8 count;                                 // +0x004  u8 [be]
};
static_assert(alignof(PageEntry) <= 4, "PageEntry: RDRAM records are at most word aligned");
static_assert(offsetof(PageEntry, defs) == 0x0); static_assert(offsetof(PageEntry, count) == 0x4);

// ---------------------------------------------------------------------------------------------
// HudSprite  <->  nm::view::HudSpriteView (ref/nm_views.h), nm::field::HudSprite (ref/nm_fields.h)
// Size 0x18 bytes: verified by ref/nm_views.h HudSpriteView::kStride.
// Conversions: 0 [ptr] field(s); 6 sub-word field(s) need [be] loads; 0 overlapping alias accessor(s).
struct HudSprite {
    s16 x;                                    // +0x000  s16 [be]
    s16 y;                                    // +0x002  s16 [be]
    f32 anchor_x;                             // +0x004  f32 [f32] raw IEEE-754 bits
    f32 anchor_y;                             // +0x008  f32 [f32] raw IEEE-754 bits
    f32 scale_x;                              // +0x00C  f32 [f32] raw IEEE-754 bits
    f32 scale_y;                              // +0x010  f32 [f32] raw IEEE-754 bits
    u8 red;                                   // +0x014  u8 [be]
    u8 green;                                 // +0x015  u8 [be]
    u8 blue;                                  // +0x016  u8 [be]
    u8 alpha;                                 // +0x017  u8 [be]
};
static_assert(sizeof(HudSprite) == 0x18, "HudSprite: size must match the RDRAM record");
static_assert(alignof(HudSprite) <= 4, "HudSprite: RDRAM records are at most word aligned");
static_assert(offsetof(HudSprite, x) == 0x0); static_assert(offsetof(HudSprite, y) == 0x2); static_assert(offsetof(HudSprite, anchor_x) == 0x4);
static_assert(offsetof(HudSprite, anchor_y) == 0x8); static_assert(offsetof(HudSprite, scale_x) == 0xC); static_assert(offsetof(HudSprite, scale_y) == 0x10);
static_assert(offsetof(HudSprite, red) == 0x14); static_assert(offsetof(HudSprite, green) == 0x15); static_assert(offsetof(HudSprite, blue) == 0x16);
static_assert(offsetof(HudSprite, alpha) == 0x17);

// ---------------------------------------------------------------------------------------------
// Widget  <->  nm::view::WidgetView (ref/nm_views.h), nm::field::Widget (ref/nm_fields.h)
// Size: [unverified] -- ref/ gives no stride; last named field ends at +0x139 (lower bound).
// Conversions: 5 [ptr] field(s); 6 sub-word field(s) need [be] loads; 0 overlapping alias accessor(s).
struct Widget {
    GuestPtr<void> first_child;               // +0x000  P<void> [ptr] 32-bit N64 address, not a host pointer
    GuestPtr<void> next;                      // +0x004  P<void> [ptr] 32-bit N64 address, not a host pointer
    std::array<u8, 0xC> gap_008;  // +0x008  no view field in ref/ covers these 12 byte(s); copy verbatim
    s32 vertices;                             // +0x014  s32
    GuestPtr<void> display_list;              // +0x018  P<void> [ptr] 32-bit N64 address, not a host pointer
    GuestPtr<void> draw_object;               // +0x01C  P<void> [ptr] 32-bit N64 address, not a host pointer
    s8 mode;                                  // +0x020  s8 [be]
    s8 unknown_21;                            // +0x021  s8 [be]
    std::array<u8, 0x1> gap_022;  // +0x022  no view field in ref/ covers these 1 byte(s); copy verbatim
    s8 vertex_count;                          // +0x023  s8 [be]
    std::array<u8, 0x80> gap_024; // +0x024  no view field in ref/ covers these 128 byte(s); copy verbatim
    f32 matrix;                               // +0x0A4  f32 [f32] raw IEEE-754 bits
    std::array<u8, 0x3C> gap_0a8; // +0x0A8  no view field in ref/ covers these 60 byte(s); copy verbatim
    GuestPtr<void> picture;                   // +0x0E4  P<void> [ptr] 32-bit N64 address, not a host pointer
    s32 palette;                              // +0x0E8  s32
    f32 x;                                    // +0x0EC  f32 [f32] raw IEEE-754 bits
    f32 y;                                    // +0x0F0  f32 [f32] raw IEEE-754 bits
    f32 angle;                                // +0x0F4  f32 [f32] raw IEEE-754 bits
    f32 scale_x;                              // +0x0F8  f32 [f32] raw IEEE-754 bits
    f32 scale_y;                              // +0x0FC  f32 [f32] raw IEEE-754 bits
    f32 alpha;                                // +0x100  f32 [f32] raw IEEE-754 bits
    s32 effects;                              // +0x104  s32
    f32 step_x;                               // +0x108  f32 [f32] raw IEEE-754 bits
    f32 step_y;                               // +0x10C  f32 [f32] raw IEEE-754 bits
    f32 spin_step;                            // +0x110  f32 [f32] raw IEEE-754 bits
    f32 scale_step_x;                         // +0x114  f32 [f32] raw IEEE-754 bits
    f32 scale_step_y;                         // +0x118  f32 [f32] raw IEEE-754 bits
    f32 fade_step;                            // +0x11C  f32 [f32] raw IEEE-754 bits
    f32 target_x;                             // +0x120  f32 [f32] raw IEEE-754 bits
    f32 target_y;                             // +0x124  f32 [f32] raw IEEE-754 bits
    f32 target_scale_x;                       // +0x128  f32 [f32] raw IEEE-754 bits
    f32 target_scale_y;                       // +0x12C  f32 [f32] raw IEEE-754 bits
    s32 shattering;                           // +0x130  s32
    u16 picture_file;                         // +0x134  u16 [be]
    u16 palette_file;                         // +0x136  u16 [be]
    u8 delay;                                 // +0x138  u8 [be]
};
static_assert(alignof(Widget) <= 4, "Widget: RDRAM records are at most word aligned");
static_assert(offsetof(Widget, first_child) == 0x0); static_assert(offsetof(Widget, next) == 0x4); static_assert(offsetof(Widget, vertices) == 0x14);
static_assert(offsetof(Widget, display_list) == 0x18); static_assert(offsetof(Widget, draw_object) == 0x1C); static_assert(offsetof(Widget, mode) == 0x20);
static_assert(offsetof(Widget, unknown_21) == 0x21); static_assert(offsetof(Widget, vertex_count) == 0x23); static_assert(offsetof(Widget, matrix) == 0xA4);
static_assert(offsetof(Widget, picture) == 0xE4); static_assert(offsetof(Widget, palette) == 0xE8); static_assert(offsetof(Widget, x) == 0xEC);
static_assert(offsetof(Widget, y) == 0xF0); static_assert(offsetof(Widget, angle) == 0xF4); static_assert(offsetof(Widget, scale_x) == 0xF8);
static_assert(offsetof(Widget, scale_y) == 0xFC); static_assert(offsetof(Widget, alpha) == 0x100); static_assert(offsetof(Widget, effects) == 0x104);
static_assert(offsetof(Widget, step_x) == 0x108); static_assert(offsetof(Widget, step_y) == 0x10C); static_assert(offsetof(Widget, spin_step) == 0x110);
static_assert(offsetof(Widget, scale_step_x) == 0x114); static_assert(offsetof(Widget, scale_step_y) == 0x118); static_assert(offsetof(Widget, fade_step) == 0x11C);
static_assert(offsetof(Widget, target_x) == 0x120); static_assert(offsetof(Widget, target_y) == 0x124); static_assert(offsetof(Widget, target_scale_x) == 0x128);
static_assert(offsetof(Widget, target_scale_y) == 0x12C); static_assert(offsetof(Widget, shattering) == 0x130); static_assert(offsetof(Widget, picture_file) == 0x134);
static_assert(offsetof(Widget, palette_file) == 0x136); static_assert(offsetof(Widget, delay) == 0x138);

// ---------------------------------------------------------------------------------------------
// TitleHistoryEntry + TitleRecord  <->  nm::view::TitleRecordView / TitleHistoryRecordView
// Size: 0x34 bytes (6 x 8-byte history entries + u16 holder_u/reign_count + u16 state).
struct TitleHistoryEntry {
    s16 holder;                               // +0x000  s16 [be] (TitleHistoryRecord::holder)
    u8 b2;                                    // +0x002  u8  (entry 0: TitleRecord::holder; TitleHistoryRecord::wins)
    u8 b3;                                    // +0x003  u8  (entry 0: TitleRecord::partner; TitleHistoryRecord::draws)
    u8 b4;                                    // +0x004  u8  (entry 0: TitleRecord::holder_costume; TitleHistoryRecord::losses)
    u8 b5;                                    // +0x005  u8  (entry 0: TitleRecord::partner_costume; TitleHistoryRecord::defenses)
    s16 days;                                 // +0x006  s16 [be] (TitleHistoryRecord::days)
};
static_assert(sizeof(TitleHistoryEntry) == 0x8, "TitleHistoryEntry: must match 8-byte RDRAM stride");

struct TitleRecord {
    std::array<TitleHistoryEntry, 6> entries; // +0x000..+0x02F  6 reign entries (entry 0 = current champion)
    u16 holder_u;                             // +0x030  u16 [be] (reign count; low byte +0x31 = flag_31)
    u16 state;                                // +0x032  u16 [be] (alias: state_s)
};
static_assert(sizeof(TitleRecord) == 0x34, "TitleRecord: verified stride (docs/PHASE_CD_STRIDES_REPORT.md)");
static_assert(alignof(TitleRecord) <= 4, "TitleRecord: RDRAM records are at most word aligned");
static_assert(offsetof(TitleRecord, entries) == 0x0);
static_assert(offsetof(TitleRecord, holder_u) == 0x30);
static_assert(offsetof(TitleRecord, state) == 0x32);

// ---------------------------------------------------------------------------------------------
// PresetRecord  <->  nm::view::PresetRecordView / CardAudienceRecView / ResultRecordView (+0x1C)
// Size: 0x22 bytes (25 slots at 0x800BD5A8..0x800BD8FA; first 15 = 0x1FE exhibition/card presets).
struct PresetRecord {
    s8 title_slot;                            // +0x000  s8  (card_entries; -1 = unused)
    u8 pad_01;                                // +0x001  u8
    std::array<s16, 4> superstars;            // +0x002..+0x009  s16[4] [be] (card_matches_in_use, superstar_1..3)
    std::array<u8, 4> costumes;               // +0x00A..+0x00D  u8[4] (costume_0..3)
    u8 mode;                                  // +0x00E  u8  (PresetRecord::mode / CardAudienceRec::flags_e)
    std::array<u8, 12> rules_bytes;           // +0x00F..+0x01A  u8[12] (card_entry_rules)
    u8 pad_1b;                                // +0x01B  u8
    s8 arena;                                 // +0x01C  s8  (PresetRecord::arena / ResultRecord::b0)
    s8 rules;                                 // +0x01D  s8  (PresetRecord::rules / ResultRecord::b1)
    u8 kind;                                  // +0x01E  u8  (PresetRecord::kind / card_match_result / ResultRecord::b2 / CardAudienceRec::costume_1e)
    u8 pad_1f;                                // +0x01F  u8
    s16 flags;                                // +0x020  s16 [be] (PresetRecord::flags / ResultRecord::word_4 / CardAudienceRec::entrant_20)
};
static_assert(sizeof(PresetRecord) == 0x22, "PresetRecord: size must match 0x22 RDRAM stride");
static_assert(alignof(PresetRecord) <= 4, "PresetRecord: RDRAM records are at most word aligned");
static_assert(offsetof(PresetRecord, title_slot) == 0x0);
static_assert(offsetof(PresetRecord, superstars) == 0x2);
static_assert(offsetof(PresetRecord, costumes) == 0xA);
static_assert(offsetof(PresetRecord, mode) == 0xE);
static_assert(offsetof(PresetRecord, rules_bytes) == 0xF);
static_assert(offsetof(PresetRecord, arena) == 0x1C);
static_assert(offsetof(PresetRecord, rules) == 0x1D);
static_assert(offsetof(PresetRecord, kind) == 0x1E);
static_assert(offsetof(PresetRecord, flags) == 0x20);

// ---------------------------------------------------------------------------------------------
// SceneActor  <->  nm::view::SceneActorView (ref/nm_views.h), nm::field::SceneActor (ref/nm_fields.h)
// Size 0x318 bytes: verified by ref/nm_views.h SceneActorView::kStride.
// Conversions: 0 [ptr] field(s); 51 sub-word field(s) need [be] loads; 1 overlapping alias accessor(s).
struct SceneActor {
    s32 moveset_flags;                        // +0x000  s32
    std::array<u8, 0x248> gap_004; // +0x004  no view field in ref/ covers these 584 byte(s); copy verbatim
    u16 move_slot_0;                          // +0x24C  u16 [be]
    u16 move_slot_1;                          // +0x24E  u16 [be]
    u16 move_slot_2;                          // +0x250  u16 [be]
    u16 move_flags;                           // +0x252  u16 [be]
    f32 x;                                    // +0x254  f32 [f32] raw IEEE-754 bits
    f32 y;                                    // +0x258  f32 [f32] raw IEEE-754 bits
    f32 z;                                    // +0x25C  f32 [f32] raw IEEE-754 bits
    s32 facing;                               // +0x260  s32
    s16 wanted_superstar;                     // +0x264  s16 [be]
    s16 loaded_superstar;                     // +0x266  s16 [be]
    s16 mode_value_268;                       // +0x268  s16 [be]
    u16 item_flags;                           // +0x26A  u16 [be]
    s16 costume;                              // +0x26C  s16 [be]
    s16 mode_value_26e;                       // +0x26E  s16 [be]
    u8 built_looks;                           // +0x270  u8 [be]
    std::array<u8, 0x38> gap_271; // +0x271  no view field in ref/ covers these 56 byte(s); copy verbatim
    s8 built_weapon;                          // +0x2A9  s8 [be]
    std::array<u8, 0x2> gap_2aa;  // +0x2AA  no view field in ref/ covers these 2 byte(s); copy verbatim
    s8 built_photo;                           // +0x2AC  s8 [be]
    //   alias: byte_2ac (s8) @ +0x2AC == built_photo (duplicate accessor name for the same field)
    std::array<u8, 0x2> gap_2ad;  // +0x2AD  no view field in ref/ covers these 2 byte(s); copy verbatim
    u8 wanted_looks;                          // +0x2AF  u8 [be]
    std::array<u8, 0x2> gap_2b0;  // +0x2B0  no view field in ref/ covers these 2 byte(s); copy verbatim
    u8 wanted_ring_attire;                    // +0x2B2  u8 [be]
    s8 wanted_ring_attire_colour_1;           // +0x2B3  s8 [be]
    s8 wanted_ring_attire_colour_2;           // +0x2B4  s8 [be]
    s8 wanted_upper_body;                     // +0x2B5  s8 [be]
    std::array<u8, 0x2> gap_2b6;  // +0x2B6  no view field in ref/ covers these 2 byte(s); copy verbatim
    s8 wanted_entrance_attire;                // +0x2B8  s8 [be]
    std::array<u8, 0x17> gap_2b9; // +0x2B9  no view field in ref/ covers these 23 byte(s); copy verbatim
    s8 wanted_left_elbow;                     // +0x2D0  s8 [be]
    s8 wanted_left_elbow_colour;              // +0x2D1  s8 [be]
    s8 wanted_left_elbow_2;                   // +0x2D2  s8 [be]
    s8 wanted_right_elbow;                    // +0x2D3  s8 [be]
    s8 wanted_right_elbow_colour;             // +0x2D4  s8 [be]
    s8 wanted_right_elbow_2;                  // +0x2D5  s8 [be]
    std::array<u8, 0x3> gap_2d6;  // +0x2D6  no view field in ref/ covers these 3 byte(s); copy verbatim
    s8 wanted_left_knee;                      // +0x2D9  s8 [be]
    s8 wanted_left_knee_colour;               // +0x2DA  s8 [be]
    s8 wanted_left_knee_2;                    // +0x2DB  s8 [be]
    s8 wanted_right_knee;                     // +0x2DC  s8 [be]
    s8 wanted_right_knee_colour;              // +0x2DD  s8 [be]
    s8 wanted_right_knee_2;                   // +0x2DE  s8 [be]
    std::array<u8, 0x9> gap_2df;  // +0x2DF  no view field in ref/ covers these 9 byte(s); copy verbatim
    s8 weapon;                                // +0x2E8  s8 [be]
    s8 wanted_looks_3a;                       // +0x2E9  s8 [be]
    s8 wanted_looks_3b;                       // +0x2EA  s8 [be]
    s8 wanted_photo;                          // +0x2EB  s8 [be]
    std::array<u8, 0x2> gap_2ec;  // +0x2EC  no view field in ref/ covers these 2 byte(s); copy verbatim
    s16 built_size;                           // +0x2EE  s16 [be]
    s16 wanted_size;                          // +0x2F0  s16 [be]
    s16 animation;                            // +0x2F2  s16 [be]
    s16 anim_file;                            // +0x2F4  s16 [be]
    s16 frame;                                // +0x2F6  s16 [be]
    s16 start_frame;                          // +0x2F8  s16 [be]
    s16 length;                               // +0x2FA  s16 [be]
    s16 load_countdown;                       // +0x2FC  s16 [be]
    s16 wanted_animation;                     // +0x2FE  s16 [be]
    s16 anim_change;                          // +0x300  s16 [be]
    u16 last_file;                            // +0x302  u16 [be]
    u16 show_request;                         // +0x304  u16 [be]
    std::array<u8, 0x2> gap_306;  // +0x306  no view field in ref/ covers these 2 byte(s); copy verbatim
    s32 draw_flags;                           // +0x308  s32
    s16 light_request;                        // +0x30C  s16 [be]
    std::array<u8, 0x2> gap_30e;  // +0x30E  no view field in ref/ covers these 2 byte(s); copy verbatim
    u8 light_310;                             // +0x310  u8 [be]
    u8 light_311;                             // +0x311  u8 [be]
    s16 light_dir_x;                          // +0x312  s16 [be]
    s16 light_dir_y;                          // +0x314  s16 [be]
    s16 light_dir_z;                          // +0x316  s16 [be]
};
static_assert(sizeof(SceneActor) == 0x318, "SceneActor: size must match the RDRAM record");
static_assert(alignof(SceneActor) <= 4, "SceneActor: RDRAM records are at most word aligned");
static_assert(offsetof(SceneActor, moveset_flags) == 0x0); static_assert(offsetof(SceneActor, move_slot_0) == 0x24C); static_assert(offsetof(SceneActor, move_slot_1) == 0x24E);
static_assert(offsetof(SceneActor, move_slot_2) == 0x250); static_assert(offsetof(SceneActor, move_flags) == 0x252); static_assert(offsetof(SceneActor, x) == 0x254);
static_assert(offsetof(SceneActor, y) == 0x258); static_assert(offsetof(SceneActor, z) == 0x25C); static_assert(offsetof(SceneActor, facing) == 0x260);
static_assert(offsetof(SceneActor, wanted_superstar) == 0x264); static_assert(offsetof(SceneActor, loaded_superstar) == 0x266); static_assert(offsetof(SceneActor, mode_value_268) == 0x268);
static_assert(offsetof(SceneActor, item_flags) == 0x26A); static_assert(offsetof(SceneActor, costume) == 0x26C); static_assert(offsetof(SceneActor, mode_value_26e) == 0x26E);
static_assert(offsetof(SceneActor, built_looks) == 0x270); static_assert(offsetof(SceneActor, built_weapon) == 0x2A9); static_assert(offsetof(SceneActor, built_photo) == 0x2AC);
static_assert(offsetof(SceneActor, wanted_looks) == 0x2AF); static_assert(offsetof(SceneActor, wanted_ring_attire) == 0x2B2); static_assert(offsetof(SceneActor, wanted_ring_attire_colour_1) == 0x2B3);
static_assert(offsetof(SceneActor, wanted_ring_attire_colour_2) == 0x2B4); static_assert(offsetof(SceneActor, wanted_upper_body) == 0x2B5); static_assert(offsetof(SceneActor, wanted_entrance_attire) == 0x2B8);
static_assert(offsetof(SceneActor, wanted_left_elbow) == 0x2D0); static_assert(offsetof(SceneActor, wanted_left_elbow_colour) == 0x2D1); static_assert(offsetof(SceneActor, wanted_left_elbow_2) == 0x2D2);
static_assert(offsetof(SceneActor, wanted_right_elbow) == 0x2D3); static_assert(offsetof(SceneActor, wanted_right_elbow_colour) == 0x2D4); static_assert(offsetof(SceneActor, wanted_right_elbow_2) == 0x2D5);
static_assert(offsetof(SceneActor, wanted_left_knee) == 0x2D9); static_assert(offsetof(SceneActor, wanted_left_knee_colour) == 0x2DA); static_assert(offsetof(SceneActor, wanted_left_knee_2) == 0x2DB);
static_assert(offsetof(SceneActor, wanted_right_knee) == 0x2DC); static_assert(offsetof(SceneActor, wanted_right_knee_colour) == 0x2DD); static_assert(offsetof(SceneActor, wanted_right_knee_2) == 0x2DE);
static_assert(offsetof(SceneActor, weapon) == 0x2E8); static_assert(offsetof(SceneActor, wanted_looks_3a) == 0x2E9); static_assert(offsetof(SceneActor, wanted_looks_3b) == 0x2EA);
static_assert(offsetof(SceneActor, wanted_photo) == 0x2EB); static_assert(offsetof(SceneActor, built_size) == 0x2EE); static_assert(offsetof(SceneActor, wanted_size) == 0x2F0);
static_assert(offsetof(SceneActor, animation) == 0x2F2); static_assert(offsetof(SceneActor, anim_file) == 0x2F4); static_assert(offsetof(SceneActor, frame) == 0x2F6);
static_assert(offsetof(SceneActor, start_frame) == 0x2F8); static_assert(offsetof(SceneActor, length) == 0x2FA); static_assert(offsetof(SceneActor, load_countdown) == 0x2FC);
static_assert(offsetof(SceneActor, wanted_animation) == 0x2FE); static_assert(offsetof(SceneActor, anim_change) == 0x300); static_assert(offsetof(SceneActor, last_file) == 0x302);
static_assert(offsetof(SceneActor, show_request) == 0x304); static_assert(offsetof(SceneActor, draw_flags) == 0x308); static_assert(offsetof(SceneActor, light_request) == 0x30C);
static_assert(offsetof(SceneActor, light_310) == 0x310); static_assert(offsetof(SceneActor, light_311) == 0x311); static_assert(offsetof(SceneActor, light_dir_x) == 0x312);
static_assert(offsetof(SceneActor, light_dir_y) == 0x314); static_assert(offsetof(SceneActor, light_dir_z) == 0x316);

// ---------------------------------------------------------------------------------------------
// ScenePlace  <->  nm::view::ScenePlaceView (ref/nm_views.h), nm::field::ScenePlace (ref/nm_fields.h)
// Size: [unverified] -- ref/ gives no stride; last named field ends at +0x10 (lower bound).
// Conversions: 0 [ptr] field(s); 0 sub-word field(s) need [be] loads; 0 overlapping alias accessor(s).
struct ScenePlace {
    f32 x;                                    // +0x000  f32 [f32] raw IEEE-754 bits
    f32 y;                                    // +0x004  f32 [f32] raw IEEE-754 bits
    f32 z;                                    // +0x008  f32 [f32] raw IEEE-754 bits
    s32 facing;                               // +0x00C  s32
};
static_assert(alignof(ScenePlace) <= 4, "ScenePlace: RDRAM records are at most word aligned");
static_assert(offsetof(ScenePlace, x) == 0x0); static_assert(offsetof(ScenePlace, y) == 0x4); static_assert(offsetof(ScenePlace, z) == 0x8);
static_assert(offsetof(ScenePlace, facing) == 0xC);

// =============================================================================================
// Scene graph / renderer-facing
// =============================================================================================

// ---------------------------------------------------------------------------------------------
// Bone  <->  nm::view::BoneView (ref/nm_views.h), nm::field::Bone (ref/nm_fields.h)
// Size 0xDC bytes: verified by ref/native_rom_hook_orig_states.cpp (bone flag loops step `i * 0xDCu`); ref/arcade_scene.cpp (`in_slot % 0xDCu`).
// Conversions: 4 [ptr] field(s); 4 sub-word field(s) need [be] loads; 2 overlapping alias accessor(s).
// parent / child / next / draw_object are addresses of other records in RDRAM ([ptr]).
// The bone matrix starts at +0x1C (ref/native_rom_hook_orig_ring.cpp kBoneMtxOffset), so x/y/z below are
// views into that region; the rest of it lies in gap_028. Its exact extent is [unverified].
// `hidden` bit 0x80 is cleared with `& 0x7F` to show a bone: ref/native_rom_hook_orig_states.cpp.
struct Bone {
    GuestPtr<void> parent;                    // +0x000  P<void> [ptr] 32-bit N64 address, not a host pointer
    GuestPtr<void> child;                     // +0x004  P<void> [ptr] 32-bit N64 address, not a host pointer
    //   alias: next_4 (s32) @ +0x4 == child (the same 32-bit word read as a number / as an address)
    GuestPtr<void> next;                      // +0x008  P<void> [ptr] 32-bit N64 address, not a host pointer
    s32 vertices;                             // +0x00C  s32
    s32 display_list;                         // +0x010  s32
    GuestPtr<void> draw_object;               // +0x014  P<void> [ptr] 32-bit N64 address, not a host pointer
    u8 hidden;                                // +0x018  u8 [be]
    //   alias: draw_flags_i (s32) @ +0x18 spans +0x18..+0x1B: big-endian word == (hidden << 24) | (own_display_list << 16) | (part_flag_6 << 8) | vertex_count  [be]
    s8 own_display_list;                      // +0x019  s8 [be]
    u8 part_flag_6;                           // +0x01A  u8 [be]
    s8 vertex_count;                          // +0x01B  s8 [be]
    f32 x;                                    // +0x01C  f32 [f32] raw IEEE-754 bits
    f32 y;                                    // +0x020  f32 [f32] raw IEEE-754 bits
    f32 z;                                    // +0x024  f32 [f32] raw IEEE-754 bits
    std::array<u8, 0xB4> gap_028;    // +0x028  to the verified record end; no view field in ref/
    //   reach: flag_f4 (u8) @ +0xF4 lies past this record (0xDC bytes): it addresses +0x18 of the record 1 place(s) further on in the array.
    //   reach: flag_1d0 (u8) @ +0x1D0 lies past this record (0xDC bytes): it addresses +0x18 of the record 2 place(s) further on in the array.
};
static_assert(sizeof(Bone) == 0xDC, "Bone: size must match the RDRAM record");
static_assert(alignof(Bone) <= 4, "Bone: RDRAM records are at most word aligned");
static_assert(offsetof(Bone, parent) == 0x0); static_assert(offsetof(Bone, child) == 0x4); static_assert(offsetof(Bone, next) == 0x8);
static_assert(offsetof(Bone, vertices) == 0xC); static_assert(offsetof(Bone, display_list) == 0x10); static_assert(offsetof(Bone, draw_object) == 0x14);
static_assert(offsetof(Bone, hidden) == 0x18); static_assert(offsetof(Bone, own_display_list) == 0x19); static_assert(offsetof(Bone, part_flag_6) == 0x1A);
static_assert(offsetof(Bone, vertex_count) == 0x1B); static_assert(offsetof(Bone, x) == 0x1C); static_assert(offsetof(Bone, y) == 0x20);
static_assert(offsetof(Bone, z) == 0x24);

// ---------------------------------------------------------------------------------------------
// DrawObject  <->  nm::view::DrawObjectView (ref/nm_views.h), nm::field::DrawObject (ref/nm_fields.h)
// Size: [unverified] -- ref/ gives no stride; last named field ends at +0x124 (lower bound).
// Conversions: 0 [ptr] field(s); 3 sub-word field(s) need [be] loads; 6 overlapping alias accessor(s).
// [unverified] ref/arcade_scene.cpp describes scene draw items with a kind word at +0, a chain link at +8 and
// one 64-byte matrix per frame slot from +0x38; that matches flags/next_u here, but ref/ never names the
// item type, so the bytes from +0x38 stay an opaque gap.
struct DrawObject {
    s32 flags;                                // +0x000  s32
    s32 word_4;                               // +0x004  s32
    u32 next_u;                               // +0x008  u32
    //   alias: next_i (s32) @ +0x8 == next_u (same bytes, other signedness)
    f32 centre_x;                             // +0x00C  f32 [f32] raw IEEE-754 bits
    f32 centre_y;                             // +0x010  f32 [f32] raw IEEE-754 bits
    //   alias: word_10_u (u32) @ +0x10 == centre_y (bit cast of the same 32-bit word, never a numeric conversion)
    f32 centre_z;                             // +0x014  f32 [f32] raw IEEE-754 bits
    std::array<u8, 0x2> gap_018;  // +0x018  no view field in ref/ covers these 2 byte(s); copy verbatim
    s8 byte_1a;                               // +0x01A  s8 [be]
    std::array<u8, 0x5> gap_01b;  // +0x01B  no view field in ref/ covers these 5 byte(s); copy verbatim
    f32 float_20;                             // +0x020  f32 [f32] raw IEEE-754 bits
    //   alias: word_20_u8 (u8) @ +0x20 == (u8)((bits(float_20) >> 24) & 0xFF)  [be] big-endian sub-field of float_20
    f32 depth_bias;                           // +0x024  f32 [f32] raw IEEE-754 bits
    //   alias: depth_bias_i (s32) @ +0x24 == depth_bias (bit cast of the same 32-bit word, never a numeric conversion)
    s32 depth;                                // +0x028  s32
    //   alias: depth_f (f32) @ +0x28 == depth (bit cast of the same 32-bit word, never a numeric conversion)
    s16 point_count;                          // +0x02C  s16 [be]
    s16 first_point;                          // +0x02E  s16 [be]
    //   alias: tri_count (s16) @ +0x2E == first_point (duplicate accessor name for the same field)
    s32 mesh;                                 // +0x030  s32
    s32 pool;                                 // +0x034  s32
    std::array<u8, 0xE8> gap_038; // +0x038  no view field in ref/ covers these 232 byte(s); copy verbatim
    u32 word_120_u;                           // +0x120  u32
};
static_assert(alignof(DrawObject) <= 4, "DrawObject: RDRAM records are at most word aligned");
static_assert(offsetof(DrawObject, flags) == 0x0); static_assert(offsetof(DrawObject, word_4) == 0x4); static_assert(offsetof(DrawObject, next_u) == 0x8);
static_assert(offsetof(DrawObject, centre_x) == 0xC); static_assert(offsetof(DrawObject, centre_y) == 0x10); static_assert(offsetof(DrawObject, centre_z) == 0x14);
static_assert(offsetof(DrawObject, byte_1a) == 0x1A); static_assert(offsetof(DrawObject, float_20) == 0x20); static_assert(offsetof(DrawObject, depth_bias) == 0x24);
static_assert(offsetof(DrawObject, depth) == 0x28); static_assert(offsetof(DrawObject, point_count) == 0x2C); static_assert(offsetof(DrawObject, first_point) == 0x2E);
static_assert(offsetof(DrawObject, mesh) == 0x30); static_assert(offsetof(DrawObject, pool) == 0x34); static_assert(offsetof(DrawObject, word_120_u) == 0x120);

// ---------------------------------------------------------------------------------------------
// ModelPart  <->  nm::view::ModelPartView (ref/nm_views.h), nm::field::ModelPart (ref/nm_fields.h)
// Size 0x34 bytes: verified by ref/native_rom_hook_orig_ring.cpp kPartStride.
// Conversions: 0 [ptr] field(s); 9 sub-word field(s) need [be] loads; 3 overlapping alias accessor(s).
struct ModelPart {
    u8 loaded;                                // +0x000  u8 [be]
    s8 triangle_count;                        // +0x001  s8 [be]
    s8 point_count;                           // +0x002  s8 [be]
    s8 first_point;                           // +0x003  s8 [be]
    s8 first_group_size;                      // +0x004  s8 [be]
    s8 second_group_size;                     // +0x005  s8 [be]
    u8 flag_6;                                // +0x006  u8 [be]
    std::array<u8, 0x1> gap_007;  // +0x007  no view field in ref/ covers these 1 byte(s); copy verbatim
    s16 texture_width;                        // +0x008  s16 [be]
    s16 texture_height;                       // +0x00A  s16 [be]
    s32 picture_size;                         // +0x00C  s32
    s32 block;                                // +0x010  s32
    s32 points;                               // +0x014  s32
    s32 commands;                             // +0x018  s32
    //   alias: commands_u (u32) @ +0x18 == commands (same bytes, other signedness)
    //   alias: commands_b (u8) @ +0x18 == (u8)((commands >> 24) & 0xFF)  [be] big-endian sub-field of commands
    s32 triangle_commands;                    // +0x01C  s32
    s32 picture;                              // +0x020  s32
    s32 palette;                              // +0x024  s32
    //   alias: palette_u (u32) @ +0x24 == palette (same bytes, other signedness)
    s32 group_a;                              // +0x028  s32
    s32 group_b;                              // +0x02C  s32
    s32 pool;                                 // +0x030  s32
};
static_assert(sizeof(ModelPart) == 0x34, "ModelPart: size must match the RDRAM record");
static_assert(alignof(ModelPart) <= 4, "ModelPart: RDRAM records are at most word aligned");
static_assert(offsetof(ModelPart, loaded) == 0x0); static_assert(offsetof(ModelPart, triangle_count) == 0x1); static_assert(offsetof(ModelPart, point_count) == 0x2);
static_assert(offsetof(ModelPart, first_point) == 0x3); static_assert(offsetof(ModelPart, first_group_size) == 0x4); static_assert(offsetof(ModelPart, second_group_size) == 0x5);
static_assert(offsetof(ModelPart, flag_6) == 0x6); static_assert(offsetof(ModelPart, texture_width) == 0x8); static_assert(offsetof(ModelPart, texture_height) == 0xA);
static_assert(offsetof(ModelPart, picture_size) == 0xC); static_assert(offsetof(ModelPart, block) == 0x10); static_assert(offsetof(ModelPart, points) == 0x14);
static_assert(offsetof(ModelPart, commands) == 0x18); static_assert(offsetof(ModelPart, triangle_commands) == 0x1C); static_assert(offsetof(ModelPart, picture) == 0x20);
static_assert(offsetof(ModelPart, palette) == 0x24); static_assert(offsetof(ModelPart, group_a) == 0x28); static_assert(offsetof(ModelPart, group_b) == 0x2C);
static_assert(offsetof(ModelPart, pool) == 0x30);

// ---------------------------------------------------------------------------------------------
// MeshPool  <->  nm::view::MeshPoolView (ref/nm_views.h), nm::field::MeshPool (ref/nm_fields.h)
// Size: [unverified] -- ref/ gives no stride; last named field ends at +0x10 (lower bound).
// Conversions: 0 [ptr] field(s); 4 sub-word field(s) need [be] loads; 2 overlapping alias accessor(s).
struct MeshPool {
    s32 points;                               // +0x000  s32
    u16 point_room;                           // +0x004  u16 [be]
    u16 points_used;                          // +0x006  u16 [be]
    //   alias: points_used_s (s16) @ +0x6 == points_used (same bytes, other signedness)
    s32 commands;                             // +0x008  s32
    u16 command_room;                         // +0x00C  u16 [be]
    u16 commands_used;                        // +0x00E  u16 [be]
    //   alias: commands_used_s (s16) @ +0xE == commands_used (same bytes, other signedness)
};
static_assert(alignof(MeshPool) <= 4, "MeshPool: RDRAM records are at most word aligned");
static_assert(offsetof(MeshPool, points) == 0x0); static_assert(offsetof(MeshPool, point_room) == 0x4); static_assert(offsetof(MeshPool, points_used) == 0x6);
static_assert(offsetof(MeshPool, commands) == 0x8); static_assert(offsetof(MeshPool, command_room) == 0xC); static_assert(offsetof(MeshPool, commands_used) == 0xE);

// ---------------------------------------------------------------------------------------------
// Vertex  <->  nm::view::VertexView (ref/nm_views.h), nm::field::Vertex (ref/nm_fields.h)
// Size 0x10 bytes: verified by ref/nm_views.h VertexView::kStride.
// Conversions: 0 [ptr] field(s); 10 sub-word field(s) need [be] loads; 0 overlapping alias accessor(s).
struct Vertex {
    s16 x;                                    // +0x000  s16 [be]
    s16 y;                                    // +0x002  s16 [be]
    s16 z;                                    // +0x004  s16 [be]
    u16 flag;                                 // +0x006  u16 [be]
    s16 s;                                    // +0x008  s16 [be]
    s16 t;                                    // +0x00A  s16 [be]
    u8 r;                                     // +0x00C  u8 [be]
    u8 g;                                     // +0x00D  u8 [be]
    u8 b;                                     // +0x00E  u8 [be]
    u8 a;                                     // +0x00F  u8 [be]
};
static_assert(sizeof(Vertex) == 0x10, "Vertex: size must match the RDRAM record");
static_assert(alignof(Vertex) <= 4, "Vertex: RDRAM records are at most word aligned");
static_assert(offsetof(Vertex, x) == 0x0); static_assert(offsetof(Vertex, y) == 0x2); static_assert(offsetof(Vertex, z) == 0x4);
static_assert(offsetof(Vertex, flag) == 0x6); static_assert(offsetof(Vertex, s) == 0x8); static_assert(offsetof(Vertex, t) == 0xA);
static_assert(offsetof(Vertex, r) == 0xC); static_assert(offsetof(Vertex, g) == 0xD); static_assert(offsetof(Vertex, b) == 0xE);
static_assert(offsetof(Vertex, a) == 0xF);

// ---------------------------------------------------------------------------------------------
// Gfx  <->  nm::view::GfxView (ref/nm_views.h), nm::field::Gfx (ref/nm_fields.h)
// Size 0x8 bytes: verified by ref/nm_views.h GfxView::kStride.
// Conversions: 0 [ptr] field(s); 0 sub-word field(s) need [be] loads; 2 overlapping alias accessor(s).
// One 64-bit display-list command as two 32-bit words. Addresses inside w1 may be segment-relative or
// KSEG0 N64 addresses and are resolved by the renderer (ref/arcade_view.cpp seg_addr): they are [ptr] data
// that must keep meaning an RDRAM location for as long as the renderer reads lists out of RDRAM.
struct Gfx {
    s32 w0;                                   // +0x000  s32
    //   alias: w0_u (u32) @ +0x0 == w0 (same bytes, other signedness)
    s32 w1;                                   // +0x004  s32
    //   alias: w1_u (u32) @ +0x4 == w1 (same bytes, other signedness)
};
static_assert(sizeof(Gfx) == 0x8, "Gfx: size must match the RDRAM record");
static_assert(alignof(Gfx) <= 4, "Gfx: RDRAM records are at most word aligned");
static_assert(offsetof(Gfx, w0) == 0x0); static_assert(offsetof(Gfx, w1) == 0x4);

// ---------------------------------------------------------------------------------------------
// GfxCursor  <->  nm::view::GfxCursorView (ref/nm_views.h), nm::field::GfxCursor (ref/nm_fields.h)
// Size: [unverified] -- ref/ gives no stride; last named field ends at +0x4 (lower bound).
// Conversions: 1 [ptr] field(s); 0 sub-word field(s) need [be] loads; 0 overlapping alias accessor(s).
struct GfxCursor {
    GuestPtr<void> next;                      // +0x000  P<void> [ptr] 32-bit N64 address, not a host pointer
};
static_assert(alignof(GfxCursor) <= 4, "GfxCursor: RDRAM records are at most word aligned");
static_assert(offsetof(GfxCursor, next) == 0x0);

// ---------------------------------------------------------------------------------------------
// MtxF  <->  nm::view::MtxFView (ref/nm_views.h), nm::field::MtxF (ref/nm_fields.h)
// Size 0x40 bytes: verified by ref/nm_fields.h nm::field::MtxF (16 f32, m00..m33); ref/arcade_scene.cpp (`item + 0x38 + slot * 64`).
// Conversions: 0 [ptr] field(s); 0 sub-word field(s) need [be] loads; 0 overlapping alias accessor(s).
// Row-major 4x4 single-precision matrix: ref/native_rom_sixman_a.cpp (matrix multiply comment).
// The RSP fixed-point Mtx (16 integer halves then 16 fraction halves) is a different 64-byte layout:
// ref/native_rom_sixman_b.cpp (matrix conversion comment). Do not alias the two.
struct MtxF {
    f32 m00;                                  // +0x000  f32 [f32] raw IEEE-754 bits
    f32 m01;                                  // +0x004  f32 [f32] raw IEEE-754 bits
    f32 m02;                                  // +0x008  f32 [f32] raw IEEE-754 bits
    f32 m03;                                  // +0x00C  f32 [f32] raw IEEE-754 bits
    f32 m10;                                  // +0x010  f32 [f32] raw IEEE-754 bits
    f32 m11;                                  // +0x014  f32 [f32] raw IEEE-754 bits
    f32 m12;                                  // +0x018  f32 [f32] raw IEEE-754 bits
    f32 m13;                                  // +0x01C  f32 [f32] raw IEEE-754 bits
    f32 m20;                                  // +0x020  f32 [f32] raw IEEE-754 bits
    f32 m21;                                  // +0x024  f32 [f32] raw IEEE-754 bits
    f32 m22;                                  // +0x028  f32 [f32] raw IEEE-754 bits
    f32 m23;                                  // +0x02C  f32 [f32] raw IEEE-754 bits
    f32 m30;                                  // +0x030  f32 [f32] raw IEEE-754 bits
    f32 m31;                                  // +0x034  f32 [f32] raw IEEE-754 bits
    f32 m32;                                  // +0x038  f32 [f32] raw IEEE-754 bits
    f32 m33;                                  // +0x03C  f32 [f32] raw IEEE-754 bits
};
static_assert(sizeof(MtxF) == 0x40, "MtxF: size must match the RDRAM record");
static_assert(alignof(MtxF) <= 4, "MtxF: RDRAM records are at most word aligned");
static_assert(offsetof(MtxF, m00) == 0x0); static_assert(offsetof(MtxF, m01) == 0x4); static_assert(offsetof(MtxF, m02) == 0x8);
static_assert(offsetof(MtxF, m03) == 0xC); static_assert(offsetof(MtxF, m10) == 0x10); static_assert(offsetof(MtxF, m11) == 0x14);
static_assert(offsetof(MtxF, m12) == 0x18); static_assert(offsetof(MtxF, m13) == 0x1C); static_assert(offsetof(MtxF, m20) == 0x20);
static_assert(offsetof(MtxF, m21) == 0x24); static_assert(offsetof(MtxF, m22) == 0x28); static_assert(offsetof(MtxF, m23) == 0x2C);
static_assert(offsetof(MtxF, m30) == 0x30); static_assert(offsetof(MtxF, m31) == 0x34); static_assert(offsetof(MtxF, m32) == 0x38);
static_assert(offsetof(MtxF, m33) == 0x3C);

// ---------------------------------------------------------------------------------------------
// Vec3f  <->  nm::view::Vec3fView (ref/nm_views.h), nm::field::Vec3f (ref/nm_fields.h)
// Size 0xC bytes: verified by ref/nm_views.h Vec3fView::kStride.
// Conversions: 0 [ptr] field(s); 0 sub-word field(s) need [be] loads; 4 overlapping alias accessor(s).
struct Vec3f {
    f32 x;                                    // +0x000  f32 [f32] raw IEEE-754 bits
    //   alias: s1 (s16) @ +0x2 == (s16)(bits(x) & 0xFFFF)  [be] big-endian sub-field of x
    f32 y;                                    // +0x004  f32 [f32] raw IEEE-754 bits
    //   alias: s2 (s16) @ +0x4 == (s16)((bits(y) >> 16) & 0xFFFF)  [be] big-endian sub-field of y
    //   alias: y_i (s32) @ +0x4 == y (bit cast of the same 32-bit word, never a numeric conversion)
    f32 z;                                    // +0x008  f32 [f32] raw IEEE-754 bits
    //   alias: z_i (s32) @ +0x8 == z (bit cast of the same 32-bit word, never a numeric conversion)
};
static_assert(sizeof(Vec3f) == 0xC, "Vec3f: size must match the RDRAM record");
static_assert(alignof(Vec3f) <= 4, "Vec3f: RDRAM records are at most word aligned");
static_assert(offsetof(Vec3f, x) == 0x0); static_assert(offsetof(Vec3f, y) == 0x4); static_assert(offsetof(Vec3f, z) == 0x8);

// ---------------------------------------------------------------------------------------------
// Vec3s  <->  nm::view::Vec3sView (ref/nm_views.h), nm::field::Vec3s (ref/nm_fields.h)
// Size: [unverified] -- ref/ gives no stride; last named field ends at +0x14 (lower bound).
// Conversions: 0 [ptr] field(s); 5 sub-word field(s) need [be] loads; 1 overlapping alias accessor(s).
struct Vec3s {
    s16 x;                                    // +0x000  s16 [be]
    s16 y;                                    // +0x002  s16 [be]
    s16 z;                                    // +0x004  s16 [be]
    u16 s3;                                   // +0x006  u16 [be]
    u16 s4;                                   // +0x008  u16 [be]
    //   alias: w8 (s32) @ +0x8 spans +0x8..+0xB: big-endian word == (s4 << 16) plus 2 unnamed gap byte(s)  [be]
    std::array<u8, 0x2> gap_00a;  // +0x00A  no view field in ref/ covers these 2 byte(s); copy verbatim
    s32 wc;                                   // +0x00C  s32
    s32 w10;                                  // +0x010  s32
};
static_assert(alignof(Vec3s) <= 4, "Vec3s: RDRAM records are at most word aligned");
static_assert(offsetof(Vec3s, x) == 0x0); static_assert(offsetof(Vec3s, y) == 0x2); static_assert(offsetof(Vec3s, z) == 0x4);
static_assert(offsetof(Vec3s, s3) == 0x6); static_assert(offsetof(Vec3s, s4) == 0x8); static_assert(offsetof(Vec3s, wc) == 0xC);
static_assert(offsetof(Vec3s, w10) == 0x10);

// ---------------------------------------------------------------------------------------------
// Vec3i  <->  nm::view::Vec3iView (ref/nm_views.h), nm::field::Vec3i (ref/nm_fields.h)
// Size: [unverified] -- ref/ gives no stride; last named field ends at +0x10 (lower bound).
// Conversions: 0 [ptr] field(s); 0 sub-word field(s) need [be] loads; 1 overlapping alias accessor(s).
struct Vec3i {
    s32 x;                                    // +0x000  s32
    s32 y;                                    // +0x004  s32
    s32 z;                                    // +0x008  s32
    //   alias: z_f (f32) @ +0x8 == z (bit cast of the same 32-bit word, never a numeric conversion)
    u32 w_u;                                  // +0x00C  u32
};
static_assert(alignof(Vec3i) <= 4, "Vec3i: RDRAM records are at most word aligned");
static_assert(offsetof(Vec3i, x) == 0x0); static_assert(offsetof(Vec3i, y) == 0x4); static_assert(offsetof(Vec3i, z) == 0x8);
static_assert(offsetof(Vec3i, w_u) == 0xC);

// ---------------------------------------------------------------------------------------------
// Colour  <->  nm::view::ColourView (ref/nm_views.h), nm::field::Colour (ref/nm_fields.h)
// Size: [unverified] -- ref/ gives no stride; last named field ends at +0x4 (lower bound).
// Conversions: 0 [ptr] field(s); 4 sub-word field(s) need [be] loads; 0 overlapping alias accessor(s).
struct Colour {
    u8 alpha;                                 // +0x000  u8 [be]
    u8 red;                                   // +0x001  u8 [be]
    u8 green;                                 // +0x002  u8 [be]
    u8 blue;                                  // +0x003  u8 [be]
};
static_assert(alignof(Colour) <= 4, "Colour: RDRAM records are at most word aligned");
static_assert(offsetof(Colour, alpha) == 0x0); static_assert(offsetof(Colour, red) == 0x1); static_assert(offsetof(Colour, green) == 0x2);
static_assert(offsetof(Colour, blue) == 0x3);


// ---------------------------------------------------------------------------------------------
// EditorPage  <->  nm::view::EditorPageView (nm_views.h), nm::field::EditorPage (nm_fields.h)
// Size 0x14 bytes: 28 entries embedded at +0x020..+0x24F of EditorState (ovl_d BSS).
struct EditorPage {
    s32 cursor;                               // +0x000  s32
    s32 back_page;                            // +0x004  s32
    s32 enter;                                // +0x008  s32
    s32 leave;                                // +0x00C  s32
    s32 run;                                  // +0x010  s32
};
static_assert(sizeof(EditorPage) == 0x14, "EditorPage: size must match the RDRAM record");
static_assert(alignof(EditorPage) <= 4, "EditorPage: RDRAM records are at most word aligned");
static_assert(offsetof(EditorPage, cursor) == 0x0);
static_assert(offsetof(EditorPage, back_page) == 0x4);
static_assert(offsetof(EditorPage, enter) == 0x8);
static_assert(offsetof(EditorPage, leave) == 0xC);
static_assert(offsetof(EditorPage, run) == 0x10);

// ---------------------------------------------------------------------------------------------
// EditorState  <->  nm::view::EditorStateView (nm_views.h), nm::field::EditorState (nm_fields.h)
// Size 0xCC8 bytes: singleton at 0x8014E100..0x8014EDC7 (ovl_d BSS; zeroed by mem_zero_bytes).
struct EditorState {
    s32 edit_kind; // +0x000
    f32 stick_x; // +0x004
    f32 stick_y; // +0x008
    u16 held; // +0x00C
    u16 pressed; // +0x00E
    s16 released; // +0x010
    u16 changed; // +0x012
    u16 slow_repeat; // +0x014
    u16 repeating; // +0x016
    s32 page; // +0x018
    s32 page_number; // +0x01C
    std::array<EditorPage, 28> pages; // +0x020
    s16 music; // +0x250
    std::array<u8, 0x6> gap_252; // +0x252
    s32 superstar; // +0x258
    s32 costume; // +0x25C
    s32 state_260; // +0x260
    s32 state_264; // +0x264
    std::array<u8, 0x48> gap_268; // +0x268
    u16 profile_weight; // +0x2B0
    u8 profile_height; // +0x2B2
    u8 profile_music_flag; // +0x2B3
    u8 profile_video_flag; // +0x2B4
    std::array<u8, 0x41> gap_2b5; // +0x2B5
    std::array<s16, 139> move_slots_arr; // +0x2F6
    std::array<u8, 0x2> gap_40c; // +0x40C
    std::array<s8, 20> move_slot_flags_arr; // +0x40E
    std::array<u16, 12> move_slots_422_arr; // +0x422 (move_slot_0..move_slot_11)
    s16 weapon_entry; // +0x43A
    std::array<s8, 10> move_ratings_arr; // +0x43C
    std::array<u8, 0x2> gap_446; // +0x446
    std::array<s32, 8> move_params_arr; // +0x448
    std::array<u8, 4> ally_slots_arr; // +0x468
    std::array<u8, 0x48> gap_46c; // +0x46C
    s16 select_weight; // +0x4B4
    s8 select_flag; // +0x4B6
    std::array<u8, 0x5> gap_4b7; // +0x4B7
    u32 actors; // +0x4BC
    u32 next_screen_words; // +0x4C0
    std::array<s32, 4> actor_draw_flags_arr; // +0x4C4 (actor_draw_flags[0], actor_flags_4c8[1], [2], [3])
    s32 money; // +0x4D4
    s8 mall_discount; // +0x4D8
    std::array<u8, 0x3> gap_4d9; // +0x4D9
    s32 unlocked_count; // +0x4DC
    std::array<u8, 0x77A> gap_4e0; // +0x4E0
    u16 ability_0; // +0xC5A
    s16 ability_slot_c5c; // +0xC5C
    u16 ability_2; // +0xC5E
    s16 ability_3; // +0xC60
    std::array<u8, 0x4> gap_c62; // +0xC62
    u16 ability_6; // +0xC66
    u16 ability_7; // +0xC68
    s16 ability_8; // +0xC6A
    std::array<u8, 0x2> gap_c6c; // +0xC6C
    u16 ability_10; // +0xC6E
    u16 ability_11; // +0xC70
    u16 ability_12; // +0xC72
    u16 ability_13; // +0xC74
    u16 ability_14; // +0xC76
    u16 ability_slot_c78; // +0xC78
    u16 ability_16; // +0xC7A
    std::array<u8, 0x2> gap_c7c; // +0xC7C
    u16 ability_18; // +0xC7E
    std::array<u8, 0x2> gap_c80; // +0xC80
    u16 ability_20; // +0xC82
    u16 ability_21; // +0xC84
    u16 ability_22; // +0xC86
    u16 ability_23; // +0xC88
    u16 ability_24; // +0xC8A
    u16 ability_25; // +0xC8C
    u16 ability_26; // +0xC8E
    u16 ability_27; // +0xC90
    u16 ability_28; // +0xC92
    u16 ability_29; // +0xC94
    s16 ability_30; // +0xC96
    s16 ability_31; // +0xC98
    s16 ability_32; // +0xC9A
    s16 ability_33; // +0xC9C
    s16 ability_34; // +0xC9E
    s16 ability_35; // +0xCA0
    std::array<u8, 0x2> gap_ca2; // +0xCA2
    s16 ability_37; // +0xCA4
    std::array<u8, 0x2> gap_ca6; // +0xCA6
    s16 ability_slot_ca8; // +0xCA8
    std::array<u8, 0x1C> gap_caa; // +0xCAA
    u8 edit_mode; // +0xCC6
    std::array<u8, 0x1> gap_cc7; // +0xCC7
};
static_assert(sizeof(EditorState) == 0xCC8, "EditorState: size must match the RDRAM record");
static_assert(alignof(EditorState) <= 4, "EditorState: RDRAM records are at most word aligned");
static_assert(offsetof(EditorState, edit_kind) == 0x0);
static_assert(offsetof(EditorState, stick_x) == 0x4);
static_assert(offsetof(EditorState, stick_y) == 0x8);
static_assert(offsetof(EditorState, held) == 0xC);
static_assert(offsetof(EditorState, pressed) == 0xE);
static_assert(offsetof(EditorState, repeating) == 0x16);
static_assert(offsetof(EditorState, page) == 0x18);
static_assert(offsetof(EditorState, page_number) == 0x1C);
static_assert(offsetof(EditorState, pages) == 0x20);
static_assert(offsetof(EditorState, music) == 0x250);
static_assert(offsetof(EditorState, superstar) == 0x258);
static_assert(offsetof(EditorState, costume) == 0x25C);
static_assert(offsetof(EditorState, state_260) == 0x260);
static_assert(offsetof(EditorState, state_264) == 0x264);
static_assert(offsetof(EditorState, profile_weight) == 0x2B0);
static_assert(offsetof(EditorState, profile_height) == 0x2B2);
static_assert(offsetof(EditorState, profile_music_flag) == 0x2B3);
static_assert(offsetof(EditorState, profile_video_flag) == 0x2B4);
static_assert(offsetof(EditorState, move_slots_arr) == 0x2F6);
static_assert(offsetof(EditorState, move_slot_flags_arr) == 0x40E);
static_assert(offsetof(EditorState, move_slots_422_arr) == 0x422);
static_assert(offsetof(EditorState, weapon_entry) == 0x43A);
static_assert(offsetof(EditorState, move_ratings_arr) == 0x43C);
static_assert(offsetof(EditorState, move_params_arr) == 0x448);
static_assert(offsetof(EditorState, ally_slots_arr) == 0x468);
static_assert(offsetof(EditorState, select_weight) == 0x4B4);
static_assert(offsetof(EditorState, select_flag) == 0x4B6);
static_assert(offsetof(EditorState, actors) == 0x4BC);
static_assert(offsetof(EditorState, next_screen_words) == 0x4C0);
static_assert(offsetof(EditorState, actor_draw_flags_arr) == 0x4C4);
static_assert(offsetof(EditorState, money) == 0x4D4);
static_assert(offsetof(EditorState, mall_discount) == 0x4D8);
static_assert(offsetof(EditorState, unlocked_count) == 0x4DC);
static_assert(offsetof(EditorState, ability_0) == 0xC5A);
static_assert(offsetof(EditorState, ability_slot_c5c) == 0xC5C);
static_assert(offsetof(EditorState, ability_2) == 0xC5E);
static_assert(offsetof(EditorState, ability_3) == 0xC60);
static_assert(offsetof(EditorState, ability_6) == 0xC66);
static_assert(offsetof(EditorState, ability_7) == 0xC68);
static_assert(offsetof(EditorState, ability_8) == 0xC6A);
static_assert(offsetof(EditorState, ability_10) == 0xC6E);
static_assert(offsetof(EditorState, ability_11) == 0xC70);
static_assert(offsetof(EditorState, ability_12) == 0xC72);
static_assert(offsetof(EditorState, ability_13) == 0xC74);
static_assert(offsetof(EditorState, ability_14) == 0xC76);
static_assert(offsetof(EditorState, ability_slot_c78) == 0xC78);
static_assert(offsetof(EditorState, ability_16) == 0xC7A);
static_assert(offsetof(EditorState, ability_18) == 0xC7E);
static_assert(offsetof(EditorState, ability_20) == 0xC82);
static_assert(offsetof(EditorState, ability_21) == 0xC84);
static_assert(offsetof(EditorState, ability_22) == 0xC86);
static_assert(offsetof(EditorState, ability_23) == 0xC88);
static_assert(offsetof(EditorState, ability_24) == 0xC8A);
static_assert(offsetof(EditorState, ability_25) == 0xC8C);
static_assert(offsetof(EditorState, ability_26) == 0xC8E);
static_assert(offsetof(EditorState, ability_27) == 0xC90);
static_assert(offsetof(EditorState, ability_28) == 0xC92);
static_assert(offsetof(EditorState, ability_29) == 0xC94);
static_assert(offsetof(EditorState, ability_30) == 0xC96);
static_assert(offsetof(EditorState, ability_31) == 0xC98);
static_assert(offsetof(EditorState, ability_32) == 0xC9A);
static_assert(offsetof(EditorState, ability_33) == 0xC9C);
static_assert(offsetof(EditorState, ability_34) == 0xC9E);
static_assert(offsetof(EditorState, ability_35) == 0xCA0);
static_assert(offsetof(EditorState, ability_37) == 0xCA4);
static_assert(offsetof(EditorState, ability_slot_ca8) == 0xCA8);
static_assert(offsetof(EditorState, edit_mode) == 0xCC6);

// ---------------------------------------------------------------------------------------------
// SoundChannel  <->  nm::view::SoundChannelView (nm_views.h), nm::field::SoundChannel (nm_fields.h)
// Size 0x13C bytes: verified by impl_init_sound_driver_host (`aud_alloc(total_channels * 0x13C)`)
// and agm_reset_sound_channel (zeroes 0x13C bytes).
// Boot-allocated once via aud_alloc (28 channels in default config, up to 64 in host Tier2State).
// +0xE0..+0x137 is a 4-deep sound script loop stack (pushed by qcs_script_loop_start,
// popped/restored by ssd_script_loop_end); +0x138..+0x13B is 4 trailing bytes.
struct SoundChannel {
    s32 flags;                                // +0x000  s32
    s32 script;                               // +0x004  s32
    s32 wave_table;                           // +0x008  s32
    s32 clock;                                // +0x00C  s32
    s32 stop_countdown;                       // +0x010  s32
    s32 level_track_clock;                    // +0x014  s32
    s32 bend_track_clock;                     // +0x018  s32
    s32 fade_frames;                          // +0x01C  s32
    f32 vibrato_depth;                        // +0x020  f32
    f32 bend;                                 // +0x024  f32
    f32 last_pitch;                           // +0x028  f32
    f32 note_pitch;                           // +0x02C  f32
    f32 pitch_offset;                         // +0x030  f32
    s32 bend_track;                           // +0x034  s32
    s32 level_track;                          // +0x038  s32
    s32 note_end;                             // +0x03C  s32
    s32 note_start;                           // +0x040  s32
    s32 handle;                               // +0x044  s32
    s32 priority;                             // +0x048  s32
    f32 glide_from;                           // +0x04C  f32
    f32 glide_pitch;                          // +0x050  f32
    s32 release_time;                         // +0x054  s32
    f32 attack_rate;                          // +0x058  f32
    f32 decay_rate;                           // +0x05C  f32
    f32 release_rate;                         // +0x060  f32
    s32 time_scale;                           // +0x064  s32
    f32 vibrato_value;                        // +0x068  f32
    f32 bend_range;                           // +0x06C  f32
    f32 bend_value;                           // +0x070  f32
    s32 song;                                 // +0x074  s32
    s32 bank;                                 // +0x078  s32
    s32 wave_data;                            // +0x07C  s32
    s32 script_start;                         // +0x080  s32
    s32 drum_map;                             // +0x084  s32
    s32 bend_track_base;                      // +0x088  s32
    s32 level_track_base;                     // +0x08C  s32
    f32 fine_tune;                            // +0x090  f32
    s32 auto_pan_clock;                       // +0x094  s32
    s16 tempo_scale;                          // +0x098  s16
    s16 note_length;                          // +0x09A  s16
    s16 clock_step;                           // +0x09C  s16
    u16 volume;                               // +0x09E  u16
    u16 last_volume;                          // +0x0A0  u16
    u16 level_track_counter;                  // +0x0A2  u16
    u16 bend_track_counter;                   // +0x0A4  u16
    u16 sound;                                // +0x0A6  u16
    s16 base_tempo;                           // +0x0A8  s16
    u16 frames_played;                        // +0x0AA  u16
    s16 fixed_note_length;                    // +0x0AC  s16
    u16 instrument;                           // +0x0AE  u16
    s16 pan_scale;                            // +0x0B0  s16
    s16 hold_time;                            // +0x0B2  s16
    s16 release_gap;                          // +0x0B4  s16
    u8 vibrato_delay;                         // +0x0B6  u8
    u8 next_note_has_length;                  // +0x0B7  u8
    u8 glide_frames;                          // +0x0B8  u8
    s8 transpose;                             // +0x0B9  s8   (alias: transpose_s)
    u8 ignore_transpose;                      // +0x0BA  u8
    u8 velocity;                              // +0x0BB  u8
    u8 level;                                 // +0x0BC  u8   (alias: level_bc, level_bc_s)
    s8 pan;                                   // +0x0BD  s8   (alias: pan_bd)
    s8 last_pan;                              // +0x0BE  s8
    u8 envelope_time_scale;                   // +0x0BF  u8
    u8 envelope_start;                        // +0x0C0  u8
    u8 envelope_peak;                         // +0x0C1  u8
    u8 envelope_sustain;                      // +0x0C2  u8
    u8 envelope_stage;                        // +0x0C3  u8
    u8 envelope_level;                        // +0x0C4  u8
    u8 envelope_counter;                      // +0x0C5  u8
    u8 attack_frames;                         // +0x0C6  u8
    u8 decay_frames;                          // +0x0C7  u8
    u8 release_frames;                        // +0x0C8  u8
    u8 voice_playing;                         // +0x0C9  u8
    u8 script_reverb;                         // +0x0CA  u8   (alias: reverb_amount)
    u8 reverb_send;                           // +0x0CB  u8
    u8 last_reverb;                           // +0x0CC  u8
    u8 release_level;                         // +0x0CD  u8
    u8 gate_on_frames;                        // +0x0CE  u8
    u8 gate_off_frames;                       // +0x0CF  u8
    u8 gate_timer;                            // +0x0D0  u8
    s8 gate_state;                            // +0x0D1  s8
    s8 velocity_per_note;                     // +0x0D2  s8
    u8 fixed_velocity;                        // +0x0D3  u8
    u8 auto_pan_speed;                        // +0x0D4  u8
    u8 vibrato_period;                        // +0x0D5  u8
    u8 envelope_hold;                         // +0x0D6  u8
    s8 tie;                                   // +0x0D7  s8
    u8 gate_on_level;                         // +0x0D8  u8
    u8 auto_pan_fraction;                     // +0x0D9  u8
    u8 auto_pan_direction;                    // +0x0DA  u8
    u8 loop_depth;                            // +0x0DB  u8
    f32 vibrato_rate;                         // +0x0DC  f32
    std::array<s32, 4> loop_return;           // +0x0E0  s32[4]
    std::array<s32, 4> loop_level_track;      // +0x0F0  s32[4]
    std::array<s32, 4> loop_bend_track;       // +0x100  s32[4]
    std::array<u16, 4> loop_level_track_counter; // +0x110  u16[4] (alias: loop_track_0)
    std::array<u16, 4> loop_bend_track_counter;  // +0x118  u16[4] (alias: loop_track_1)
    std::array<u8, 4> loop_count;             // +0x120  u8[4]  (alias: loop_count_0)
    std::array<u8, 4> loop_level;             // +0x124  u8[4]  (alias: loop_count_1)
    std::array<f32, 4> loop_bend_value;       // +0x128  f32[4]
    std::array<u8, 4> gap_138;                // +0x138  u8[4]
};
static_assert(sizeof(SoundChannel) == 0x13C, "SoundChannel: size must match the RDRAM record");
static_assert(alignof(SoundChannel) <= 4, "SoundChannel: RDRAM records are at most word aligned");
static_assert(offsetof(SoundChannel, flags) == 0x0);
static_assert(offsetof(SoundChannel, script) == 0x4);
static_assert(offsetof(SoundChannel, wave_table) == 0x8);
static_assert(offsetof(SoundChannel, clock) == 0xC);
static_assert(offsetof(SoundChannel, stop_countdown) == 0x10);
static_assert(offsetof(SoundChannel, level_track_clock) == 0x14);
static_assert(offsetof(SoundChannel, bend_track_clock) == 0x18);
static_assert(offsetof(SoundChannel, fade_frames) == 0x1C);
static_assert(offsetof(SoundChannel, vibrato_depth) == 0x20);
static_assert(offsetof(SoundChannel, bend) == 0x24);
static_assert(offsetof(SoundChannel, last_pitch) == 0x28);
static_assert(offsetof(SoundChannel, note_pitch) == 0x2C);
static_assert(offsetof(SoundChannel, pitch_offset) == 0x30);
static_assert(offsetof(SoundChannel, bend_track) == 0x34);
static_assert(offsetof(SoundChannel, level_track) == 0x38);
static_assert(offsetof(SoundChannel, note_end) == 0x3C);
static_assert(offsetof(SoundChannel, note_start) == 0x40);
static_assert(offsetof(SoundChannel, handle) == 0x44);
static_assert(offsetof(SoundChannel, priority) == 0x48);
static_assert(offsetof(SoundChannel, glide_from) == 0x4C);
static_assert(offsetof(SoundChannel, glide_pitch) == 0x50);
static_assert(offsetof(SoundChannel, release_time) == 0x54);
static_assert(offsetof(SoundChannel, attack_rate) == 0x58);
static_assert(offsetof(SoundChannel, decay_rate) == 0x5C);
static_assert(offsetof(SoundChannel, release_rate) == 0x60);
static_assert(offsetof(SoundChannel, time_scale) == 0x64);
static_assert(offsetof(SoundChannel, vibrato_value) == 0x68);
static_assert(offsetof(SoundChannel, bend_range) == 0x6C);
static_assert(offsetof(SoundChannel, bend_value) == 0x70);
static_assert(offsetof(SoundChannel, song) == 0x74);
static_assert(offsetof(SoundChannel, bank) == 0x78);
static_assert(offsetof(SoundChannel, wave_data) == 0x7C);
static_assert(offsetof(SoundChannel, script_start) == 0x80);
static_assert(offsetof(SoundChannel, drum_map) == 0x84);
static_assert(offsetof(SoundChannel, bend_track_base) == 0x88);
static_assert(offsetof(SoundChannel, level_track_base) == 0x8C);
static_assert(offsetof(SoundChannel, fine_tune) == 0x90);
static_assert(offsetof(SoundChannel, auto_pan_clock) == 0x94);
static_assert(offsetof(SoundChannel, tempo_scale) == 0x98);
static_assert(offsetof(SoundChannel, note_length) == 0x9A);
static_assert(offsetof(SoundChannel, clock_step) == 0x9C);
static_assert(offsetof(SoundChannel, volume) == 0x9E);
static_assert(offsetof(SoundChannel, last_volume) == 0xA0);
static_assert(offsetof(SoundChannel, level_track_counter) == 0xA2);
static_assert(offsetof(SoundChannel, bend_track_counter) == 0xA4);
static_assert(offsetof(SoundChannel, sound) == 0xA6);
static_assert(offsetof(SoundChannel, base_tempo) == 0xA8);
static_assert(offsetof(SoundChannel, frames_played) == 0xAA);
static_assert(offsetof(SoundChannel, fixed_note_length) == 0xAC);
static_assert(offsetof(SoundChannel, instrument) == 0xAE);
static_assert(offsetof(SoundChannel, pan_scale) == 0xB0);
static_assert(offsetof(SoundChannel, hold_time) == 0xB2);
static_assert(offsetof(SoundChannel, release_gap) == 0xB4);
static_assert(offsetof(SoundChannel, vibrato_delay) == 0xB6);
static_assert(offsetof(SoundChannel, next_note_has_length) == 0xB7);
static_assert(offsetof(SoundChannel, glide_frames) == 0xB8);
static_assert(offsetof(SoundChannel, transpose) == 0xB9);
static_assert(offsetof(SoundChannel, ignore_transpose) == 0xBA);
static_assert(offsetof(SoundChannel, velocity) == 0xBB);
static_assert(offsetof(SoundChannel, level) == 0xBC);
static_assert(offsetof(SoundChannel, pan) == 0xBD);
static_assert(offsetof(SoundChannel, last_pan) == 0xBE);
static_assert(offsetof(SoundChannel, envelope_time_scale) == 0xBF);
static_assert(offsetof(SoundChannel, envelope_start) == 0xC0);
static_assert(offsetof(SoundChannel, envelope_peak) == 0xC1);
static_assert(offsetof(SoundChannel, envelope_sustain) == 0xC2);
static_assert(offsetof(SoundChannel, envelope_stage) == 0xC3);
static_assert(offsetof(SoundChannel, envelope_level) == 0xC4);
static_assert(offsetof(SoundChannel, envelope_counter) == 0xC5);
static_assert(offsetof(SoundChannel, attack_frames) == 0xC6);
static_assert(offsetof(SoundChannel, decay_frames) == 0xC7);
static_assert(offsetof(SoundChannel, release_frames) == 0xC8);
static_assert(offsetof(SoundChannel, voice_playing) == 0xC9);
static_assert(offsetof(SoundChannel, script_reverb) == 0xCA);
static_assert(offsetof(SoundChannel, reverb_send) == 0xCB);
static_assert(offsetof(SoundChannel, last_reverb) == 0xCC);
static_assert(offsetof(SoundChannel, release_level) == 0xCD);
static_assert(offsetof(SoundChannel, gate_on_frames) == 0xCE);
static_assert(offsetof(SoundChannel, gate_off_frames) == 0xCF);
static_assert(offsetof(SoundChannel, gate_timer) == 0xD0);
static_assert(offsetof(SoundChannel, gate_state) == 0xD1);
static_assert(offsetof(SoundChannel, velocity_per_note) == 0xD2);
static_assert(offsetof(SoundChannel, fixed_velocity) == 0xD3);
static_assert(offsetof(SoundChannel, auto_pan_speed) == 0xD4);
static_assert(offsetof(SoundChannel, vibrato_period) == 0xD5);
static_assert(offsetof(SoundChannel, envelope_hold) == 0xD6);
static_assert(offsetof(SoundChannel, tie) == 0xD7);
static_assert(offsetof(SoundChannel, gate_on_level) == 0xD8);
static_assert(offsetof(SoundChannel, auto_pan_fraction) == 0xD9);
static_assert(offsetof(SoundChannel, auto_pan_direction) == 0xDA);
static_assert(offsetof(SoundChannel, loop_depth) == 0xDB);
static_assert(offsetof(SoundChannel, vibrato_rate) == 0xDC);
static_assert(offsetof(SoundChannel, loop_return) == 0xE0);
static_assert(offsetof(SoundChannel, loop_level_track) == 0xF0);
static_assert(offsetof(SoundChannel, loop_bend_track) == 0x100);
static_assert(offsetof(SoundChannel, loop_level_track_counter) == 0x110);
static_assert(offsetof(SoundChannel, loop_bend_track_counter) == 0x118);
static_assert(offsetof(SoundChannel, loop_count) == 0x120);
static_assert(offsetof(SoundChannel, loop_level) == 0x124);
static_assert(offsetof(SoundChannel, loop_bend_value) == 0x128);
static_assert(offsetof(SoundChannel, gap_138) == 0x138);

// ---------------------------------------------------------------------------------------------
// IntroLayer  <->  nm::view::IntroLayerView (nm_views.h), nm::field::IntroLayer (nm_fields.h)
// Size 0xF0 bytes (4 records at 0x8015C908..0x8015CCC7, ovl_b BSS).
// Embedded Bone (+0x00..+0xDB) stays in RDRAM for Classic RT64; simulation tail (+0xDC..+0xEF)
// runs Pure Native in Tier2State::intro_layers.
struct IntroLayer {
    std::array<u8, 0xDC> gap_000;             // +0x000  embedded Bone (remains in RDRAM)
    GuestPtr<void> picture;                   // +0x0DC  P<void> [ptr]
    s16 x;                                    // +0x0E0  s16 [be]
    s16 y;                                    // +0x0E2  s16 [be]
    u16 scale;                                // +0x0E4  u16 [be]
    s16 frame;                                // +0x0E6  s16 [be]
    u8 shown;                                 // +0x0E8  u8 [be]
    u8 frame_count;                           // +0x0E9  u8 [be]
    s16 y_pos;                                // +0x0EA  s16 [be]
    s16 loop_frame;                           // +0x0EC  s16 [be]
    s16 angle;                                // +0x0EE  s16 [be]
};
static_assert(sizeof(IntroLayer) == 0xF0, "IntroLayer: size must match the RDRAM record");
static_assert(alignof(IntroLayer) <= 4, "IntroLayer: RDRAM records are at most word aligned");
static_assert(offsetof(IntroLayer, picture) == 0xDC);
static_assert(offsetof(IntroLayer, x) == 0xE0);
static_assert(offsetof(IntroLayer, y) == 0xE2);
static_assert(offsetof(IntroLayer, scale) == 0xE4);
static_assert(offsetof(IntroLayer, frame) == 0xE6);
static_assert(offsetof(IntroLayer, shown) == 0xE8);
static_assert(offsetof(IntroLayer, frame_count) == 0xE9);
static_assert(offsetof(IntroLayer, y_pos) == 0xEA);
static_assert(offsetof(IntroLayer, loop_frame) == 0xEC);
static_assert(offsetof(IntroLayer, angle) == 0xEE);

// ---------------------------------------------------------------------------------------------
// EffectRecord  <->  nm::view::EffectRecordView (nm_views.h), nm::field::EffectRecord (nm_fields.h)
// Size 0xF4 bytes (32 records at 0x80150640..0x801524BF, ovl_b BSS).
// Embedded Bone (+0x08..+0xE3) stays in RDRAM for Classic RT64 (with bone_hidden at +0x20
// HybridMirrored for native visibility queries); header (+0x00..+0x07) and tail (+0xE4..+0xF3)
// run Pure Native in Tier2State::effect_records.
struct EffectRecord {
    GuestPtr<void> definition;                // +0x000  P<void> [ptr]
    GuestPtr<void> sprite;                    // +0x004  P<void> [ptr]
    std::array<u8, 0x18> gap_008;             // +0x008  embedded Bone header (remains in RDRAM)
    u8 bone_hidden;                           // +0x020  u8 [be] (HybridMirror; alias s8 bone_hidden)
    std::array<u8, 0xC3> gap_021;             // +0x021  remainder of embedded Bone (remains in RDRAM)
    s16 burst_x;                              // +0x0E4  s16 [be]
    s16 burst_e6;                             // +0x0E6  s16 [be]
    s16 burst_y;                              // +0x0E8  s16 [be]
    std::array<u8, 0x2> gap_0ea;              // +0x0EA  unmodeled 2 bytes
    s16 timer;                                // +0x0EC  s16 [be]
    u8 hidden_flag;                           // +0x0EE  u8 [be]
    u8 colour_index;                          // +0x0EF  u8 [be]
    u8 colour_r;                              // +0x0F0  u8 [be]
    u8 colour_g;                              // +0x0F1  u8 [be]
    u8 colour_b;                              // +0x0F2  u8 [be]
    u8 colour_a;                              // +0x0F3  u8 [be]
};
static_assert(sizeof(EffectRecord) == 0xF4, "EffectRecord: size must match the RDRAM record");
static_assert(alignof(EffectRecord) <= 4, "EffectRecord: RDRAM records are at most word aligned");
static_assert(offsetof(EffectRecord, definition) == 0x0);
static_assert(offsetof(EffectRecord, sprite) == 0x4);
static_assert(offsetof(EffectRecord, bone_hidden) == 0x20);
static_assert(offsetof(EffectRecord, burst_x) == 0xE4);
static_assert(offsetof(EffectRecord, burst_e6) == 0xE6);
static_assert(offsetof(EffectRecord, burst_y) == 0xE8);
static_assert(offsetof(EffectRecord, timer) == 0xEC);
static_assert(offsetof(EffectRecord, hidden_flag) == 0xEE);
static_assert(offsetof(EffectRecord, colour_index) == 0xEF);
static_assert(offsetof(EffectRecord, colour_r) == 0xF0);
static_assert(offsetof(EffectRecord, colour_g) == 0xF1);
static_assert(offsetof(EffectRecord, colour_b) == 0xF2);
static_assert(offsetof(EffectRecord, colour_a) == 0xF3);

// ---------------------------------------------------------------------------------------------
// EffectParticle  <->  nm::view::EffectParticleView (nm_views.h), nm::field::EffectParticle (nm_fields.h)
// Size 0x178 bytes (32 records at 0x8014B730..0x8014E62F, ovl_b BSS).
// Embedded Bone (+0x00..+0xDB) and inline double-buffered F3DEX2 display lists (+0xE0..+0x15F)
// stay in RDRAM for Classic RT64; simulation tail (+0x160..+0x177) runs Pure Native in
// Tier2State::effect_particles.
struct EffectParticle {
    std::array<u8, 0x160> gap_000;            // +0x000  embedded Bone & inline DLs (remain in RDRAM)
    s16 age;                                  // +0x160  s16 [be]
    u16 speed;                                // +0x162  u16 [be]
    s16 life;                                 // +0x164  s16 [be]
    u16 rate;                                 // +0x166  u16 [be]
    s16 word_168;                             // +0x168  s16 [be]
    s16 fade;                                 // +0x16A  s16 [be]
    s16 x;                                    // +0x16C  s16 [be]
    s16 z;                                    // +0x16E  s16 [be]
    u16 y_x6;                                 // +0x170  u16 [be]
    s16 kind;                                 // +0x172  s16 [be]
    f32 fade_level;                           // +0x174  f32 [f32]
};
static_assert(sizeof(EffectParticle) == 0x178, "EffectParticle: size must match the RDRAM record");
static_assert(alignof(EffectParticle) <= 4, "EffectParticle: RDRAM records are at most word aligned");
static_assert(offsetof(EffectParticle, age) == 0x160);
static_assert(offsetof(EffectParticle, speed) == 0x162);
static_assert(offsetof(EffectParticle, life) == 0x164);
static_assert(offsetof(EffectParticle, rate) == 0x166);
static_assert(offsetof(EffectParticle, word_168) == 0x168);
static_assert(offsetof(EffectParticle, fade) == 0x16A);
static_assert(offsetof(EffectParticle, x) == 0x16C);
static_assert(offsetof(EffectParticle, z) == 0x16E);
static_assert(offsetof(EffectParticle, y_x6) == 0x170);
static_assert(offsetof(EffectParticle, kind) == 0x172);
static_assert(offsetof(EffectParticle, fade_level) == 0x174);

}  // namespace nm::native_data
