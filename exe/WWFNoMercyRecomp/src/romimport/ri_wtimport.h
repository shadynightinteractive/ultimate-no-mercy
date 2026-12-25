// ri_wtimport.h (worldtour, 2026-12-01): WCW vs. nWo: World Tour's wrestlers as standard wrestler folders -- the C++ twin of the
// World Tour handler (tools\handlers\handlers\worldtour\game.py) with the Revenge handler's model steps it shares
// (ri_revimport rev_build_model) and World Tour's own model build (ri_models wt_load; tools\romimport\wtmodels.py capture).
//
// Per man: his record (name and short name by Revenge's marks, height, weight, class), his costumes' size class, his model as
// World Tour's own code builds it (four costumes) made a No Mercy model the Revenge way (No Mercy's hands in his own skin, his
// wrists fitted; World Tour's soles, its parts 21 / 22, merged into the feet: game.py with_soles, ri_partmerge.cpp), his photo
// rendered from it; his wrestler.json (number 0x0420 + record - 1, body type, size, looks) and his theme (themes.json's order).
// His moves: his moves.json and wrestler.json "moveset" from ri_wtmoves (tools\romimport\wtmoves.py), when given. The first start
// (ri_build.cpp, the maker "worldtour") makes them into wrestlers\World Tour\.
#pragma once
#include "ri_revimport.h"
#include "ri_wtmoves.h"

namespace ri {

// ---- game.py roster ------------------------------------------------------------------------------------------------------------
struct WtRecord {
    int number, group, row, cls;              // the record's: its number, internal group, row (1-based), class (5 / 6)
    int rc = 0, fed = 0;                      // VPW64: record code (1-99), select-screen federation (0-8)
    bool woman = false;                       // WT: group 5; VPW64: body hword & 0x7F == 0x2A (0x610 Pretty Tomoko)
    uint32_t code;                            // group << 8 | row: the model build's
    std::string name, short_name, sid;        // UTF-8; sid: the folder's string ID (slug + "_wt" / "_vpw64")
    std::optional<int> height, weight;        // inches over 5'0", lbs - 100
    std::vector<uint32_t> costumes;           // each costume record's first half-word (VPW64: its body half-word)
    int scale_class;                          // bits 12-14 of his first costume's
    std::optional<double> scale;              // World Tour's / VPW64's float for it
};
// Every record of World Tour's roster / of VPW64's (aliases_json: its names file).
std::vector<WtRecord> wt_roster(const Bytes& rom);
std::vector<WtRecord> vpw64_roster(const Bytes& rom, const fs::path& aliases_json);

// ---- wtmodels.py capture: {k: (mesh, picture, palette)} of slot 0 after a build, every part 1-22 it loaded --------------------
std::map<int, RevPart> wt_capture(const WtLoad& L, uint32_t parts = 0x800507D0);

// ---- game.py his wrestler.json and theme -----------------------------------------------------------------------------------------
std::string wt_match_key(const std::string& name);                // the editor's match_key on an ASCII / latin-1 name
// Revenge's roster as its boot builds it: (full name, model code), its groups 0-9
std::vector<std::pair<std::string, uint32_t>> wt_revenge_names(Roms& R, const RiData& D);
// themes.json's order: own (his folder's theme files), revenge (Revenge's song), redux (Redux's song), nomercy (No Mercy's song of
// its record `record`, costume `costume`, the song alone); text: the folder's "source"."theme"
struct WtThemePlan { std::string kind, text, record; int song = 0, costume = 0; };
// One man's theme choice, World Tour's and VPW64's.
WtThemePlan wt_theme_plan(const WtRecord& e, Roms& R, const ojson& themes, const std::vector<std::pair<std::string, uint32_t>>* rev,
                          const std::vector<std::string>& have);
WtThemePlan vpw64_theme_plan(const WtRecord& e, Roms& R, const ojson& themes, const std::vector<std::pair<std::string, uint32_t>>* rev,
                             const std::vector<std::string>& have);
// moveset: his packed moveset, hex (ri_wtmoves), or nullptr (no "moveset" key)
ojson wt_wrestler_json(const WtRecord& e, Roms& R, const std::string& theme_text, const std::string* moveset = nullptr);
ojson vpw64_wrestler_json(const WtRecord& e, Roms& R, const std::string& theme_text, const std::string* moveset = nullptr);

// ---- the folders: model\, photo.bin, theme.bin / theme.meta, wrestler.json ------------------------------------------------------
// What a folders call made, and its lines for the log.
struct WtFoldersResult { std::vector<std::string> made, log; };
// D.handler_dir: tools\handlers\handlers\worldtour (or vpw64). only: those string IDs (empty: all). moves: every man's moves
// (ri_wtmoves wt_moves / vpw64_moves), or nullptr (no moves.json, no "moveset").
WtFoldersResult wt_folders(Roms& R, const RevImportData& D, const fs::path& out, const std::vector<std::string>& only = {},
                           const WtMovesResult* moves = nullptr);
WtFoldersResult vpw64_folders(Roms& R, const RevImportData& D, const fs::path& out, const std::vector<std::string>& only = {},
                              const WtMovesResult* moves = nullptr);

}  // namespace ri
