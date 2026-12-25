// ri_caw_rom_parts.h -- True per-part mix-and-match CAW extractor for WWF No Mercy.
//
// Extracts standalone, No Mercy-compatible (CawSkeleton::NoMercy) clothing layers directly
// from the player's own WM2000 and VPW2 ROMs (Upper Body, Ring Attire, Entrance Attire,
// Boots, Elbows, Knees, Wrist) plus standalone 32x64 CI8 Faces from imported wrestler folders
// (WM2000, VPW2, Revenge, World Tour, VPW64, Badd Blood).
//
// Every extracted part stamps cleanly onto an existing No Mercy wrestler's body parts without
// changing their skeleton, body type, face, hair, or other clothing slots.
#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace caw {

struct RomPartsReport {
    int packs_written = 0;
    int parts_written = 0;
    int skipped_stock_dups = 0;
    std::vector<std::string> log;
};

// Extracts standalone No Mercy-family CAW parts into `caw_root` (content/caw_parts/) from
// ROMs found in `roms_dir` (and `program_dir`) plus standalone faces from `wrestlers_root`.
// Uses `data_dir` (optional, e.g. content/romimport_data) for VPW2 English wrestler aliases.
RomPartsReport extract_nm_rom_caw_parts(const std::filesystem::path& caw_root,
                                        const std::filesystem::path& roms_dir,
                                        const std::filesystem::path& wrestlers_root,
                                        const std::filesystem::path& data_dir = {});

}  // namespace caw
