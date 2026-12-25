// ri_vpw2import.h (2026-12-03): Virtual Pro Wrestling 2 - Oudou Keishou (Japan, NA2J, 98 wrestlers) as standard wrestler
// folders -- the C++ twin of tools\handlers\handlers\vpw2\game.py.
//
// Pure ROM-only (no load maps, no captures): vpw2_select_built + vpw2_load (ri_models.cpp), vpw2_capture + vpw2_nm_descriptor
// (ri_capture.cpp, preserving part 21 on head bone 5 via a free attachment slot), No Mercy hands + wrist fitting (ri_akimodel),
// rendered photo, VPW2 movesets + movelib_vpw2.bin (ri_wtmoves.cpp vpw2_moves), and the 4-tier Revenge/Redux/No Mercy theme
// pipeline. Pinned IDs 0x061C..0x067D (ri_place.cpp IMPORTER_NUMBERS).
#pragma once
#include "ri_wtimport.h"

namespace ri {

// One VPW2 wrestler's record, as vpw2_roster reads it.
struct Vpw2Record {
    int k = 0;                                // 1..98
    uint32_t gid = 0;                         // 0x0001..0x0B03
    int ordinal = 0, group = 0;               // group = gid >> 8 (0..11)
    int music_slot = 0, call_id = 0;
    int height_cm = 0, weight_kg = 0;
    std::optional<int> height, weight;        // inches over 5'0", lbs - 100
    uint32_t moves_file = 0, abilities_file = 0;
    int app_idx = 0, name_idx = 0;
    int body_types[4] = {};                   // VPW2 body type 0..8 per costume
    int skin_tones[4] = {};                   // VPW2 skin tone 0..3 per costume
    int gloves[4] = {};                       // VPW2 file 0x6B byte 12 per costume (non-zero = gloves)
    std::string name, short_name, sid;        // English name from aliases.json; sid = <slug>_vpw2
};

// Every record from the ROM; aliases_json gives the English names.
std::vector<Vpw2Record> vpw2_roster(const Bytes& rom, const RomFiles& F, const fs::path& aliases_json);

// His theme choice (the VPW2 form of ri_wtimport's wt_theme_plan).
WtThemePlan vpw2_theme_plan(const Vpw2Record& e, Roms& R, const ojson& themes,
                            const std::vector<std::pair<std::string, uint32_t>>* rev,
                            const std::vector<std::string>& have);

// His wrestler.json; scales: one per costume; moveset: his packed moveset as hex, or nullptr (no "moveset" key).
ojson vpw2_wrestler_json(const Vpw2Record& e, Roms& R, const double scales[4],
                         const std::string& theme_text, const std::string* moveset = nullptr);

// D.handler_dir: tools\handlers\handlers\vpw2 (contains aliases.json, themes.json).
WtFoldersResult vpw2_folders(Roms& R, const RevImportData& D, const fs::path& out,
                             const std::vector<std::string>& only = {},
                             const WtMovesResult* moves = nullptr);

}  // namespace ri
