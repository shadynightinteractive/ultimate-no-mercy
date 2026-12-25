// nm_host_bridge.h -- Typed host-boundary bridge and centralized guest RDRAM
// address registry for host/engine subsystems outside src/main/native/.
//
// Inventory source: docs/RDRAM_BOUNDARY_ADDRESSES.md Sections 3 & 4.1.
//
// Host subsystems (arcade_view.cpp, arcade_scene.cpp, arcade_bones.cpp,
// arcade_arenas.cpp, arcade_packs.cpp, arcade_menus.cpp, crash_report.cpp,
// main.cpp) read all 8 mutable Tier 1 scalars directly from native host state
// (nm::state::tier1()) with zero RDRAM reads. Remaining GPU/scene/lighting
// scalars pass an explicit `const uint8_t* rdram` pointer through the N64
// word-swapped layout:
//   * 8-bit  : (addr & 0x1FFFFFFFu) ^ 3u
//   * 16-bit : (addr & 0x1FFFFFFFu) ^ 2u
//   * 32-bit : (addr & 0x1FFFFFFFu)
#pragma once

#include <cstdint>
#include <cstring>
#include "nm_native_state.h"

namespace nm::host {

using u8 = std::uint8_t;
using s16 = std::int16_t;
using u16 = std::uint16_t;
using s32 = std::int32_t;
using u32 = std::uint32_t;

// Guest KSEG0 addresses cross-checked against nm::addr::* and
// nm::consts::Memory::* in native_struct_checks.cpp.
namespace addr {
constexpr u32 colour_tint_frame = 0x80043610u;
constexpr u32 front_end_mode = 0x800457A0u;
constexpr u32 menu_screen = 0x800457A4u;
constexpr u32 audio_active_mask = 0x8009FDE0u;
constexpr u32 match_venue = 0x800A10F1u;
constexpr u32 front_end_sequence = 0x800A872Cu;
constexpr u32 arena_shake_offset = 0x800A9352u;
constexpr u32 light_colour_red = 0x801056D4u;
constexpr u32 light_colour_green = 0x801056D6u;
constexpr u32 light_colour_blue = 0x801056D8u;
constexpr u32 match_frames = 0x801532C0u;
constexpr u32 scene_word = 0x80162A7Cu;
}  // namespace addr

// Core N64 KSEG0 memory bounds, boot-time overlay patch targets, and extended
// RDRAM regions shared across host subsystems.
namespace mem_addr {
// Base of N64 KSEG0 RDRAM (matches nm::consts::Memory::kRdramBase).
constexpr u32 rdram_base = 0x80000000u;
// Lowest readable / boot-load guest address (matches nm::addr::rdram_min and
// nm::consts::Memory::kRdramMin).
constexpr u32 rdram_min = 0x80000400u;
// Match overlay (ovl_e) descriptor BSS-end word patched at boot by main.cpp
// (nm::addr::overlay_descriptor_3_word_4 + 0x10).
constexpr u32 ovl_e_bss_end_slot = 0x80052E2Cu;
// Stock match-overlay BSS-end sentinel matched before patching to
// SIX_OVLE_BSS_END (matches nm::addr::player_hud_slots).
constexpr u32 stock_ovl_e_bss_end = 0x8016B9F0u;
// Upper bound of low 8 MB RDRAM accepted by the hardware write-watch
// (matches nm::consts::Memory::kRdramWatchEnd).
constexpr u32 rdram_watch_end = 0x80800000u;
// Start of extended mod/pack RAM guarded read-only during QA runs.
constexpr u32 mod_ram_base = 0x81000000u;
// Start of the 128 MB host-loaded content pack region in extended RDRAM.
constexpr u32 content_base = 0x88000000u;
// Ceiling of the content pack region / base of the game heap's second region
// (matches nm::consts::Memory::kHeapSecondRegionBase).
constexpr u32 content_top = 0x90000000u;
// Upper bound of guest addresses accepted as readable by host subsystems
// (matches nm::consts::Memory::kReadableEnd).
constexpr u32 readable_end = 0xA0000000u;
}  // namespace mem_addr

// Renderer boundary addresses read by arcade_view.cpp.
namespace view_addr {
// Combined 4x4 float camera matrix (matches nm::addr::camera_matrix).
constexpr u32 camera_matrix = 0x80062BA8u;
// Hard-cam Titantron matrix ring bounds (HC_MTX..HC_DL, 64-byte slots).
constexpr u32 tron_matrix_ring_start = 0x80680000u;
constexpr u32 tron_matrix_ring_end = 0x806A0000u;
// Titantron render-target / 64x32 RGBA16 video picture (TRON_IMG).
constexpr u32 tron_picture = 0x806C0000u;
// Titantron masked-sign render-target address tag (mask_compose).
constexpr u32 tron_masked_picture = 0x806C4000u;
// Primary Titantron CI8 video frame base (matches nm::addr::tron_frame).
constexpr u32 tron_frame = 0x806E8100u;
// Double-buffered Titantron CI8 video frame base (matches nm::addr::tron_frame_b).
constexpr u32 tron_frame_b = 0x806EA000u;
// Pointer to the 96-slot menu row DrawObject bone pool (matches nm::addr::row_object_pool).
constexpr u32 row_object_pool = 0x80155628u;
}  // namespace view_addr

// Scene draw-list emitter addresses read by arcade_scene.cpp.
namespace scene_addr {
// Sorted draw-group count (matches nm::addr::draw_group_count).
constexpr u32 draw_group_count = 0x800619B4u;
// Primary light / prim-colour table (matches nm::addr::colour_tint_amounts).
constexpr u32 colour_tint_amounts = 0x80062B68u;
// Secondary light / env-colour table (matches nm::addr::colour_tint_signs).
constexpr u32 colour_tint_signs = 0x80062B88u;
// Stock/added arena overhead light truss & hanging banners bone (matches nm::addr::arena_screen_bone_2).
constexpr u32 arena_screen_bone_2 = 0x80078164u;
// Stock/added arena 12 overhead light flare bones (matches nm::addr::arena_light_flare_bones).
constexpr u32 arena_light_flare_bones = 0x800771D0u;
}  // namespace scene_addr

// Arenas, content packs, and menus boundary addresses (arcade_arenas.cpp,
// arcade_packs.cpp, arcade_menus.cpp).
namespace arena_addr {
constexpr u32 front_end_mode = addr::front_end_mode;
constexpr u32 menu_screen = addr::menu_screen;
constexpr u32 match_venue = addr::match_venue;
constexpr u32 front_end_sequence = addr::front_end_sequence;
constexpr u32 content_pack_base = mem_addr::content_base;
constexpr u32 content_pack_top = mem_addr::content_top;
}  // namespace arena_addr

// QA telemetry, flight recorder, pack guard, and hardware write-watch
// addresses read by crash_report.cpp and main.cpp.
namespace qa_addr {
// Arcade flight recorder base ('ARCL'; matches nm::addr::flight).
constexpr u32 flight_log = 0x807F2000u;
// Flight recorder frame counter (flight_log + 0x04).
constexpr u32 flight_frame = 0x807F2004u;
// Bad-matrix counter (matches nm::addr::flight_badmtx).
constexpr u32 flight_badmtx = 0x807F206Cu;
// Last bad-matrix node address (flight_badmtx + 0x04).
constexpr u32 flight_badmtx_node = 0x807F2070u;
// Pack guard mailbox magic ('GARD') and [start, end) range words.
constexpr u32 pack_guard_magic = 0x807F2F00u;
constexpr u32 pack_guard_start = 0x807F2F04u;
constexpr u32 pack_guard_end = 0x807F2F08u;
// Hardware write-watch mailbox magic ('WTCH'; matches nm::addr::qa_watch_magic).
constexpr u32 qa_watch_magic = 0x807F2F10u;
// Hardware write-watch watched-address slot array (matches nm::addr::qa_watch_slots).
constexpr u32 qa_watch_slots = 0x807F2F14u;
// Palette group guard last-call snapshot words (qa_watch_slots + 0x1C..0x34).
constexpr u32 pal_guard_part = 0x807F2F30u;
constexpr u32 pal_guard_palette = 0x807F2F34u;
constexpr u32 pal_guard_room = 0x807F2F38u;
constexpr u32 pal_guard_at_n = 0x807F2F3Cu;
constexpr u32 pal_guard_slot = 0x807F2F48u;
// QA telemetry CSV block base ('QAST'; matches nm::addr::qa_state).
constexpr u32 qa_state = 0x807F3000u;
// Announcer pose NaN diagnostic marker ('ADIA'; matches nm::addr::announce_diag_state).
constexpr u32 announce_diag_state = 0x807F3240u;
}  // namespace qa_addr

namespace detail {

inline u32 phys_offset(u32 guest_addr) noexcept {
    return guest_addr & 0x1FFFFFFFu;
}

inline u8 read_u8(const std::uint8_t* rdram, u32 guest_addr) noexcept {
    if (!rdram) return 0;
    return rdram[phys_offset(guest_addr) ^ 3u];
}

inline u16 read_u16(const std::uint8_t* rdram, u32 guest_addr) noexcept {
    if (!rdram) return 0;
    u16 value = 0;
    std::memcpy(&value, rdram + (phys_offset(guest_addr) ^ 2u), sizeof(value));
    return value;
}

inline s16 read_s16(const std::uint8_t* rdram, u32 guest_addr) noexcept {
    if (!rdram) return 0;
    s16 value = 0;
    std::memcpy(&value, rdram + (phys_offset(guest_addr) ^ 2u), sizeof(value));
    return value;
}

inline u32 read_u32(const std::uint8_t* rdram, u32 guest_addr) noexcept {
    if (!rdram) return 0;
    u32 value = 0;
    std::memcpy(&value, rdram + phys_offset(guest_addr), sizeof(value));
    return value;
}

inline s32 read_s32(const std::uint8_t* rdram, u32 guest_addr) noexcept {
    if (!rdram) return 0;
    s32 value = 0;
    std::memcpy(&value, rdram + phys_offset(guest_addr), sizeof(value));
    return value;
}

}  // namespace detail

// =============================================================================
// 8 mutable Tier 1 scalars read across host/engine boundaries (pure native)
// =============================================================================

inline s32 front_end_mode() noexcept {
    return nm::state::tier1().menu.front_end_mode;
}

inline s16 menu_screen() noexcept {
    return nm::state::tier1().menu.menu_screen;
}

inline u8 match_venue() noexcept {
    return nm::state::tier1().match_setup.match_venue;
}

inline s16 camera_area() noexcept {
    return nm::state::tier1().camera_mode.camera_area;
}

inline s32 match_area() noexcept {
    return nm::state::tier1().match_progress.match_area;
}

inline s32 front_end_sequence() noexcept {
    return nm::state::tier1().menu.front_end_sequence;
}

inline u16 match_frames() noexcept {
    return nm::state::tier1().match_progress.match_frames;
}

inline u32 scene_word() noexcept {
    return static_cast<u32>(nm::state::tier1().match_progress.scene_word);
}

inline u16 audio_active_mask() noexcept {
    return nm::state::tier1().match_progress.audio_active_mask;
}

inline s16 arena_shake_offset() noexcept {
    return nm::state::tier1().match_progress.arena_shake_offset;
}

// =============================================================================
// 4 scene/lighting scalars read by renderer & scene draw-list emitter
// =============================================================================

inline s16 colour_tint_frame(const std::uint8_t* rdram) noexcept {
    return detail::read_s16(rdram, addr::colour_tint_frame);
}

inline s16 light_colour_red(const std::uint8_t* rdram) noexcept {
    return detail::read_s16(rdram, addr::light_colour_red);
}

inline s16 light_colour_green(const std::uint8_t* rdram) noexcept {
    return detail::read_s16(rdram, addr::light_colour_green);
}

inline s16 light_colour_blue(const std::uint8_t* rdram) noexcept {
    return detail::read_s16(rdram, addr::light_colour_blue);
}

}  // namespace nm::host
