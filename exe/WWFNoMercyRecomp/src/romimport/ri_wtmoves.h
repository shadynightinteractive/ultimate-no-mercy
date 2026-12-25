// ri_wtmoves.h (worldtour, 2026-12-01): every WCW vs. nWo: World Tour man's moveset as his folder has it (moves.json, wrestler.json
// "moveset") and the library of World Tour's moves they name (content\movelib_worldtour.bin) -- the C++ twin of
// tools\romimport\wtmoves.py, line for line (its docstring has the rules).
//
// Inputs: the World Tour and No Mercy ROMs; our data: handlers\worldtour\moves.json, nm_slots.json, handlers\revenge\
// nm_band_abilities.json, and loadmaps\van_sel.json (No Mercy's select-screen RAM image made from its ROM).
#pragma once
#include "ri_roms.h"
#include "ri_json.h"
#include <map>
#include <optional>
#include <set>

namespace ri {

// One man's moves, as his folder gets them.
struct WtManMoves {
    std::string moves_json;                 // his moves.json (json.dumps: one line)
    std::string moveset;                    // his packed moveset, hex (wrestler.json "moveset")
    std::vector<int> abilities;
    int nearest = 0;                        // the No Mercy man nearest his style (ordinal)
    ojson counts;                           // {own, library, style, common, generic, empty, nearest}
};
// One game's whole result: its move library and every man's moves.
struct WtMovesResult {
    Bytes library;                          // movelib_worldtour.bin
    size_t library_moves = 0;
    std::vector<std::pair<std::string, WtManMoves>> men;   // (sid, his moves) in roster order
};

// nullopt when the World Tour or No Mercy ROM isn't there. worldtour_dir: handlers\worldtour; revenge_dir: handlers\revenge;
// maps_dir: tools\romimport\loadmaps. only: the string IDs to make (empty: every man; the library has only their moves).
std::optional<WtMovesResult> wt_moves(Roms& R, const fs::path& worldtour_dir, const fs::path& revenge_dir, const fs::path& maps_dir,
                                      const std::set<std::string>& only = {});
// Virtual Pro Wrestling 64 (Japan, NVPJ): same 1997-engine pipeline -> movelib_vpw64.bin and 99 moves.json / movesets.
std::optional<WtMovesResult> vpw64_moves(Roms& R, const fs::path& vpw64_dir, const fs::path& worldtour_dir, const fs::path& revenge_dir,
                                         const fs::path& maps_dir, const std::set<std::string>& only = {});
// Virtual Pro Wrestling 2 (Japan, NA2J, 98 wrestlers): WM2000-family movesets + movelib_vpw2.bin (tools\romimport\vpw2moves.py).
std::optional<WtMovesResult> vpw2_moves(Roms& R, const fs::path& vpw2_dir, const fs::path& maps_dir,
                                        const std::set<std::string>& only = {});

}  // namespace ri
