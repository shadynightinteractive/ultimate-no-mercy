// ri_builtins.h (allfolders, 2026-11-26): a folder for every built-in Superstar, made by the first start.
//
// (2026-11-25) The requirement: EVERY wrestler, No Mercy's too, gets a folder when the game data is imported (on the first
// start for No Mercy, and for any ROM in the folder then or later), and the original Revenge ports go in
// folders in the Revenge section of wrestlers\, all working the same way. So a player can drop theme.mp3,
// titantron.mp4 and the rest into any wrestler's folder. The importers already write folders for the wrestlers they bring
// in (ri_revimport, ri_wmimport, ri_imports2). This step writes one for each BUILT-IN Superstar of the source games the
// player has:
//   wrestlers\No Mercy\                 the 64 stock men of WWF No Mercy (always: the game needs that ROM)
//   wrestlers\Revenge\                  the built-in WCW/nWo Revenge ports (Bret Hart, Hollywood Hogan, Sting ...)
//   wrestlers\WrestleMania 2000\        its built-ins (Jeff Jarrett, The Blue Meanie)
//   wrestlers\Other\No Mercy Plus\      No Mercy Plus V3's built-ins (Big Show, the 1999 Undertaker, Droz ...)
// The layout (2026-11-25): only the base AKI games get first-level folders; mods and other games go under Other\. It
// is the default organisation only: the game finds folders at any depth and knows a man by his ID, never by his path.
//
// What a folder holds: a wrestler.json whose "builtin" names him by his frozen string ID (mod\gen\roster_ids.json). Such a
// folder IS that built-in Superstar (exe arcade_wrestlers.cpp): everything it doesn't give is the game's own data, so with
// nothing else in it he plays exactly as before -- the game passes a stock folder with no data of its own nowhere but its
// ID list and the media player. No data is copied in on purpose: a copy would freeze today's tables in the player's folder
// (the folder always wins). Whatever the player puts in goes over the built-in's data, for every built-in alike (folderdata
// 2026-11-26: mod roster.c "stock folders" -- before, only No Mercy's own men's records were read). "source": {"game"} keeps
// the game he is from, which MERGE SAME WRESTLERS orders families by.
// Each collection also gets a stock_roster.json listing the men written there; a list already there is added to, never
// rewritten. Deleting a man's folder removes him from the game (a project decision, 2026-11-25) -- by the record below
// (recorded_builtins, folderdata 2026-11-26), so deleting the list or the whole collection with it removes them too.
//
// The rules (2026-11-18 and 2026-11-26): a folder for a man who has one ANYWHERE in wrestlers\ (a "builtin" or
// "replaces" folder of his, wherever the player put it) is never written again; a path already taken gets another name;
// nothing of the player's is ever written over, moved or deleted. Each source's men are written once (content\firstrun.json
// "romimport" -> "builtin_folders"), so a folder the player deleted stays deleted; content\reimport.txt adds the missing
// ones again.
#pragma once
#include "ri_build.h"

namespace ri {

// What builtin_folders did: folders written, men who already had one (had), and whether the step ran.
struct BuiltinFoldersResult { int written = 0, had = 0; bool ran = false; };

// (folderdata 2026-11-26) The rule: a wrestler whose folder can't be found is gone, whatever else the player did. So
// whether a missing folder removes a built-in Superstar no longer depends on a stock_roster.json surviving beside it: every
// built-in of a source the first start has written folders for (ri["builtin_folders"][game] "done") is RECORDED, and a
// recorded man with no folder of his anywhere in wrestlers\ is removed (exe arcade_wrestlers.cpp). Only the sources there
// now count (`sources`: the record's "packs_sources", SRC_* bits; No Mercy's always): a man whose game isn't there isn't in
// the game to remove. content\reimport.txt writes the missing ones again. Each: his frozen ID, and his collection folder.
struct RecordedBuiltin { std::string sid; std::string collection; };
std::vector<RecordedBuiltin> recorded_builtins(const nlohmann::json& ri, uint32_t sources);
// The source game a built-in Superstar is from ("nomercy", "revenge", "wm2000", "nmplus_v3"), nullptr for none; and whether
// that game is there (`sources` as above).
const char* builtin_game_of(const std::string& sid);
bool builtin_game_present(const std::string& game, uint32_t sources);

// The sources whose built-ins have no folders recorded yet (ri["builtin_folders"]): No Mercy's, and each source game in
// `sources` (SRC_* bits). The first-start builder asks this to run the importer on an install made before this step.
bool builtin_folders_pending(const nlohmann::json& ri, uint32_t sources);

// Writes the missing folders of each present source not recorded as done (or of every present source, with reimport).
// ri: content\firstrun.json's "romimport" object; save: writes the record. log / report: the game's log and the player's
// content\import_report.txt; say: the start-up status window.
BuiltinFoldersResult builtin_folders(const BuildPaths& P, Roms& R, nlohmann::json& ri, bool reimport, const std::function<void()>& save,
                                     std::vector<std::string>& log, std::vector<std::string>& report);

// Round 8 Item #1: Extracts available No Mercy Plus V3 entrance themes (theme.bin + theme.meta)
// and Titantron videos (video.bin) into per-wrestler `<wrestler>\nmplus\` folders for applicable
// stock WWF No Mercy wrestlers (mirroring `<wrestler>\wwe13\`), and performs one-time idempotent
// migration for existing installs that had legacy global `nmplus_media` enabled.
void sync_nmplus_wrestler_media(const BuildPaths& P, nlohmann::json& firstrun_rec, bool reimport,
                                const std::function<void()>& save, std::vector<std::string>& log);

}  // namespace ri
