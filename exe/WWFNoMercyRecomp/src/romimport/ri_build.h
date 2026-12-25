// ri_build.h (phase3, 2026-11-19): the ROM importer's first-start step -- what the game builds from the other games' ROMs
// in roms\ (WCW/nWo Revenge, WrestleMania 2000, No Mercy Plus V3, Badd Blood, the Revenge Redux patch, WCW vs. nWo: World Tour),
// natively.
//
// Called by the first-start builder (src\main\arcade_firstrun.cpp) before it makes the mod. Two kinds of output, two rules
// (PHASE3 design, the rules of 2026-11-18):
//  * the PLAYER'S CONTENT -- wrestler folders (their models, photos, themes, moves) -- made ONCE per source ROM, in a
//    temporary folder, then moved into wrestlers\<collection>\ only under a free name (ri_place: a clash -> a new name and a
//    fresh ID, said in content\import_report.txt); never made again, never written over; a folder the player removed stays
//    removed. content\reimport.txt makes them again (it is removed by the mod builder once everything is made).
//  * THE GAME'S OWN PACKS -- content\content.bin, wmport.bin, movelib_*.bin, modextra.bin (the mod's extras tables) -- made
//    from the SET of source ROMs there; made again (whole: a temporary file, then renamed) only when that set changes, or
//    (packstamp 2026-11-27) when a new release's importer makes a pack differently (its format stamp: ri_build.cpp).
// What was done is recorded in content\firstrun.json under "romimport" (and "redux_themes"), so a start with nothing new
// does nothing and writes nothing.
#pragma once
#include "ri_roms.h"
#include "json/json.hpp"
#include <functional>
#include <map>

namespace ri {

// The sources the importer knows (one bit each in the mod's extras flag: mod src arcade.h EXTRAS_*).
// (no2k15, 2026-11-23: 16, SRC_HD2K15 -- the two WWE 2K15 test slots' model packs -- is gone with them)
// (worldtour, 2026-12-01) SRC_WORLDTOUR, WCW vs. nWo: World Tour, is the importer's own: its folders and its move library
// (content\movelib_worldtour.bin) are made from it, and the record's "packs_sources" says it was there -- but nothing of the mod's
// extras comes from it, so it is never one of the mod's extras bits (SRC_MOD_EXTRAS: modextra.bin's arcade_extras_in, the
// first-start builder's extras_bits). An install without it records and makes exactly what it did before.
enum : uint32_t { SRC_REVENGE = 1, SRC_WM2000 = 2, SRC_NMPLUS = 4, SRC_REDUX = 8, SRC_WORLDTOUR = 16, SRC_VPW64 = 32, SRC_VPW2 = 64 };
// The sources the mod's extras are made from (World Tour and the later ones are the importer's own: see above).
enum : uint32_t { SRC_MOD_EXTRAS = SRC_REVENGE | SRC_WM2000 | SRC_NMPLUS | SRC_REDUX };
uint32_t sources_present(Roms& R);           // the bits of the source ROMs the player has (No Mercy itself not counted)

// (startup 2026-11-19) What the importer says as it goes, for the start-up status window (src/main/arcade_startup_status.h):
// a line of the list (Found .. Note), or its progress bar (Plan: `text` is the number of steps to add; Step: one done).
enum class Say { Found, Making, Added, Removed, Note, Plan, Step };
const char* game_title(const std::string& game);   // a source ROM's name for people: "nmplus_v3" -> "No Mercy Plus V3 ..."

// Where the importer reads and writes, and how it says what it is doing.
struct BuildPaths {
    fs::path game;          // the game's folder
    fs::path roms;          // roms\ (the ROMs, any byte order or .zip; patches)
    fs::path content;       // content\ (packs, firstrun.json, import_report.txt)
    fs::path wrestlers;     // wrestlers\ (the player's wrestler folders)
    fs::path data;          // firstrun\romimport\ (our data: loadmaps\, frozen\, the handlers' tables)
    std::function<void(Say, const std::string&)> say = {};   // (startup) empty: nothing said (ri_cli)
};

// What one romimport_build call found and did.
struct BuildResult {
    uint32_t sources = 0;           // what is there
    uint32_t packs_built_for = 0;   // the set the packs in content\ are made from (as recorded)
    bool changed = false;           // something written this start
    std::vector<std::string> log;   // for the game's log ([romimport] lines)
};

// rec: content\firstrun.json as the first-start builder holds it (its "romimport" / "redux_themes" keys read and updated
// here); save: writes it out (called after each finished part, so a stop half way keeps what was done).
BuildResult romimport_build(const BuildPaths& P, nlohmann::json& rec, const std::function<void()>& save);

// (packstamp 2026-11-27) The packs in content\ the importer made (its record: rec["romimport"]) whose format stamp isn't this
// release's (ri_build.cpp, PackMaker): romimport_build makes them again. A pack made before the stamps existed counts once.
// firstrun: the game's firstrun\ folder; why: a line per pack, for the log.
std::vector<std::string> packs_stale(const nlohmann::json& ri, const fs::path& firstrun, std::vector<std::string>* why = nullptr);

// Changed for new features (Ultimate No Mercy) -- revdive, 2026-11-29: the source games whose wrestler folders the record
// (rec["romimport"]) says an older importer made -- a release whose importer makes them differently from the same ROM
// (ri_build.cpp FolderMaker's format). romimport_build makes them again, as content\reimport.txt does for that game: each
// folder still as the game wrote it refreshed in place, one the player changed left as it is (ri_place.h), Revenge Redux's
// themes put in again. sources: the source bits the record's last import had ("packs_sources"): a game whose ROM was taken out
// since isn't counted. why: a line per game, for the log.
std::vector<std::string> folders_stale(const nlohmann::json& ri, uint32_t sources, std::vector<std::string>* why = nullptr);

// The 11 headers' text (file name, CR LF text as the Python writes them) of the wmport.bin this start made (empty if it
// made none): wmport_files.h, rev_move_anims.h and the nine arena_*_files.h -- the mod's extras (ri_hdrfill) read them.
const std::vector<std::pair<std::string, std::string>>& wmport_headers_made();

// The mod's extras holes made from the player's ROMs (every generated header the holes read, then ri_hdrfill over
// firstrun/hdrfill.bin), as content/modextra.bin -- what the pack maker "modextra.bin" writes. texts: the headers' text it used
// (by name). The steps' state is kept between calls until made_reset() (the pack makers share it).
Bytes modextra_made(Roms& R, const BuildPaths& P, std::map<std::string, std::string>* texts);
// ... its two halves: the headers' text made from the ROMs (by name), and the fill of firstrun/hdrfill.bin's holes from texts
// (a hole whose header isn't among them: zero; arcade_extras_in: bits).
const std::map<std::string, std::string>& extras_texts(Roms& R, const BuildPaths& P);
struct HdrFill;
Bytes modextra_from_texts(const HdrFill& F, const std::map<std::string, std::string>& texts, uint32_t bits);
// Forgets the state the pack makers share (see modextra_made).
void made_reset();

}  // namespace ri
