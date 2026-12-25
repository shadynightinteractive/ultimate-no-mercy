#pragma once

// nm_vfile_ranges.h -- Centralized 15-bit virtual ROM file ID registry.
// Every extended virtual file namespace is reserved here with compile-time non-overlap checks
// so synthetic UI/belt/weapon/arena files can NEVER collide with stock ROM files, No Mercy Plus
// / CAW body-part tables (parts_ext / parts_ovr), extended photos, or folder-wrestler pools.

#include <cstdint>

namespace nm::vfile {

// Stock WWF No Mercy ROM file count (0x0000 .. 0x4C02).
constexpr uint32_t kStockRomEnd       = 0x4C03u;

// Extended photos bank 1 (photos 100..127: tex + pal/ci4).
constexpr uint32_t kPhotoExt1Begin    = 0x4C03u;
constexpr uint32_t kPhotoExt1End      = 0x4C57u;

// Custom top-menu labels (Career Mode, Roster Groups, Hell in a Cell, Custom Stories).
constexpr uint32_t kMenuLabelCareer        = 0x4C59u;
constexpr uint32_t kMenuLabelGroups        = 0x4C5Au;
constexpr uint32_t kMenuLabelHiac          = 0x4C5Bu;
constexpr uint32_t kMenuLabelCustomStories = 0x4C5Cu;

// Protected No Mercy Plus V3 / CAW extended body parts (mod/src/parts_ext.h: 0x4C61..0x4CBE).
constexpr uint32_t kPartsExtBegin     = 0x4C60u;
constexpr uint32_t kPartsExtEnd       = 0x4D00u;

// Protected No Mercy Plus V3 / CAW override body parts (mod/src/parts_ovr.h: 0x4D00..0x4DF1).
constexpr uint32_t kPartsOvrBegin     = 0x4D00u;
constexpr uint32_t kPartsOvrEnd       = 0x4E00u;

// Dedicated imported championship belt virtual files (waist pal/tex, icons, banners, row labels, logos).
// Located in the 0x7600..0x769F band (completely disjoint from stock ROM, parts_ext/parts_ovr, AND
// menu row opcode high-bytes such as 0x7300..0x7500, 0x7900, 0x7B00..0x7D00), excluded from file leasing.
constexpr uint32_t kBeltBegin         = 0x7600u;
constexpr uint32_t kBeltRowLabelBase  = 0x7660u; // 0x7660..0x768F (up to 48 imported belt row labels)
constexpr uint32_t kBeltLogoWcw       = 0x7690u;
constexpr uint32_t kBeltLogoNwo       = 0x7691u;
constexpr uint32_t kBeltLogoVpw       = 0x7692u;
constexpr uint32_t kBeltEnd           = 0x76A0u;

// Dedicated selectable custom weapon virtual files (meshes + pal/ci8 pairs).
// Excluded from folder-wrestler file leasing.
constexpr uint32_t kWeaponBegin       = 0x76A0u;
constexpr uint32_t kWeaponEnd         = 0x7900u;

// Extended photos bank 2 (photos 128..255: tex 0x7C00..0x7C7F, pal/ci4 0x7C80..0x7D7F).
constexpr uint32_t kPhotoExt2Begin    = 0x7C00u;
constexpr uint32_t kPhotoExt2End      = 0x7D80u;

// Scoped per-arena extended ROM-hack files (e.g. NMPlus V3 arena overrides).
constexpr uint32_t kArenaExtBegin     = 0x7D80u;
constexpr uint32_t kArenaExtEnd       = 0x7F80u;

// Maximum 15-bit positive file ID (mod/src/files.c FILES_END).
constexpr uint32_t kFilesEnd          = 0x7FFFu;

constexpr bool ranges_disjoint(uint32_t a0, uint32_t a1, uint32_t b0, uint32_t b1) {
    return (a1 <= b0) || (b1 <= a0);
}

// Compile-time guarantees: belts & weapons NEVER collide with CAW/NMP parts, photos, arenas, or stock ROM.
static_assert(kBeltBegin < kBeltEnd && kBeltEnd <= kFilesEnd, "Belt virtual file range out of 15-bit bounds");
static_assert(kWeaponBegin < kWeaponEnd && kWeaponEnd <= kFilesEnd, "Weapon virtual file range out of 15-bit bounds");
static_assert(kBeltRowLabelBase > kBeltBegin && kBeltLogoVpw < kBeltEnd, "Belt sub-ranges out of bounds");
static_assert((kBeltRowLabelBase & 0xFF00u) == 0x7600u && ((kBeltEnd - 1u) & 0xFF00u) == 0x7600u,
              "Belt row labels must stay in unused menu-row high-byte 0x7600 (never 0x7300..0x7500/0x7900/0x7B00..0x7D00)");
static_assert(ranges_disjoint(kBeltBegin, kBeltEnd, 0u, kStockRomEnd), "Belt range overlaps stock ROM");
static_assert(ranges_disjoint(kBeltBegin, kBeltEnd, kPartsExtBegin, kPartsExtEnd), "Belt range overlaps CAW/NMP parts_ext");
static_assert(ranges_disjoint(kBeltBegin, kBeltEnd, kPartsOvrBegin, kPartsOvrEnd), "Belt range overlaps CAW/NMP parts_ovr");
static_assert(ranges_disjoint(kBeltBegin, kBeltEnd, kPhotoExt2Begin, kPhotoExt2End), "Belt range overlaps PhotoExt2");
static_assert(ranges_disjoint(kBeltBegin, kBeltEnd, kArenaExtBegin, kArenaExtEnd), "Belt range overlaps ArenaExt");
static_assert(ranges_disjoint(kWeaponBegin, kWeaponEnd, 0u, kStockRomEnd), "Weapon range overlaps stock ROM");
static_assert(ranges_disjoint(kWeaponBegin, kWeaponEnd, kPartsExtBegin, kPartsExtEnd), "Weapon range overlaps CAW/NMP parts_ext");
static_assert(ranges_disjoint(kWeaponBegin, kWeaponEnd, kPartsOvrBegin, kPartsOvrEnd), "Weapon range overlaps CAW/NMP parts_ovr");
static_assert(ranges_disjoint(kWeaponBegin, kWeaponEnd, kBeltBegin, kBeltEnd), "Weapon range overlaps Belt range");
static_assert(ranges_disjoint(kWeaponBegin, kWeaponEnd, kPhotoExt2Begin, kPhotoExt2End), "Weapon range overlaps PhotoExt2");
static_assert(ranges_disjoint(kWeaponBegin, kWeaponEnd, kArenaExtBegin, kArenaExtEnd), "Weapon range overlaps ArenaExt");

constexpr bool is_reserved_non_pool_vfile(uint32_t fid) {
    return (fid >= kArenaExtBegin && fid < kArenaExtEnd) ||
           (fid >= kBeltBegin && fid < kBeltEnd) ||
           (fid >= kWeaponBegin && fid < kWeaponEnd);
}

}  // namespace nm::vfile
