// native_hiac_anim.h -- Pure native C++ 19-bone AKI procedural animations for Hell in a Cell
// (AttachWall, MountRoof, DismountRoof, DetachWall). Zero external assets required.
#pragma once

#include <cstdint>

namespace native {

enum class HiacAnimKind : uint8_t {
    kNone = 0,
    kMountRoof,
    kDismountRoof,
    kAttachWall,
    kDetachWall,
    kCrashThroughWall,
    kCellBreakOmg4Atk,
    kCellBreakOmg4Vic,
    kRoofDropStand,
    kRoofDropHang,
    kRoofCrashSolo,
    kRoofCrash2Atk,
    kRoofCrash2Vic,
    kThrowOff6Atk,
    kThrowOff6Vic,
};

// Carrier stock animation IDs (frame durations overridden cleanly in movex_anim_details):
//   0x3249 -> kMountRoof        (75 frames / 38 kf @ 30 Hz = 2.50s, matching WWE '13 speed)
//   0x3214 -> kDismountRoof     (67 frames / 34 kf @ 30 Hz = 2.23s, matching WWE '13 speed)
//   0x321B -> kAttachWall       (17 frames / 10 kf @ 30 Hz)
//   0x321C -> kDetachWall       (17 frames / 10 kf @ 30 Hz)
//   0x32CA -> kCrashThroughWall (45 frames / 23 kf @ 30 Hz = 1.50s, blast through wall/door onto outside floor)
//   0x32CB -> kCellBreakOmg4Atk (64 frames / 33 kf @ 30 Hz = 2.13s, OMG! Cell Break #4 Attacker running powerslam)
//   0x32CC -> kCellBreakOmg4Vic (64 frames / 33 kf @ 30 Hz = 2.13s, OMG! Cell Break #4 Victim crash through wall)
//   0x32CD -> kRoofDropStand    (66 frames / 34 kf @ 30 Hz = 2.20s, Roof-Hole Dropdown Standing -> Feet)
//   0x32CE -> kRoofDropHang     (65 frames / 33 kf @ 30 Hz = 2.17s, Roof-Hole Hang & Drop -> Feet)
//   0x32CF -> kRoofCrashSolo    (64 frames / 33 kf @ 30 Hz = 2.13s, Solo Crash Through Roof Hole -> Supine)
//   0x32D0 -> kRoofCrash2Atk    (64 frames / 33 kf @ 30 Hz = 2.13s, 2-Man Crash Through Roof Hole Attacker)
//   0x32D1 -> kRoofCrash2Vic    (64 frames / 33 kf @ 30 Hz = 2.13s, 2-Man Crash Through Roof Hole Victim)
//   0x32D2 -> kThrowOff6Atk     (62 frames / 32 kf @ 30 Hz = 2.07s, Throw Off Cell #6 Attacker boot/strike)
//   0x32D3 -> kThrowOff6Vic     (62 frames / 32 kf @ 30 Hz = 2.07s, Throw Off Cell #6 Victim plummet off roof)
constexpr uint32_t kHiacCarrierMountRoof     = 0x3249u;
constexpr uint32_t kHiacCarrierDismountRoof  = 0x3214u;
constexpr uint32_t kHiacCarrierAttachWall    = 0x321Bu;
constexpr uint32_t kHiacCarrierDetachWall    = 0x321Cu;
constexpr uint32_t kHiacCarrierCrashThrough  = 0x32CAu;
constexpr uint32_t kHiacCarrierOmg4Atk       = 0x32CBu;
constexpr uint32_t kHiacCarrierOmg4Vic       = 0x32CCu;
constexpr uint32_t kHiacCarrierRoofDropStand = 0x32CDu;
constexpr uint32_t kHiacCarrierRoofDropHang  = 0x32CEu;
constexpr uint32_t kHiacCarrierRoofCrashSolo = 0x32CFu;
constexpr uint32_t kHiacCarrierRoofCrash2Atk = 0x32D0u;
constexpr uint32_t kHiacCarrierRoofCrash2Vic = 0x32D1u;
constexpr uint32_t kHiacCarrierThrowOff6Atk  = 0x32D2u;
constexpr uint32_t kHiacCarrierThrowOff6Vic  = 0x32D3u;

void hiac_anim_set_slot(int32_t slot, HiacAnimKind kind);
HiacAnimKind hiac_anim_slot_kind(int32_t slot);
bool hiac_anim_matches_carrier(HiacAnimKind kind, uint32_t file_id);
uint8_t hiac_anim_frame_count(HiacAnimKind kind, uint32_t file_id);
uint32_t hiac_anim_ensure_rom(HiacAnimKind kind, uint32_t* out_size);
bool hiac_anim_read_chunk(uint32_t rom, uint32_t dst_buf, uint32_t len);

}  // namespace native
