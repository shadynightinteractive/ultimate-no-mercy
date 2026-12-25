// ri_models.h (phase3, 2026-11-19): the source games' wrestler models, built by the source games' own code from the ROMs --
// the C++ twin of tools\romimport\wmmodels.py (WrestleMania 2000, Badd Blood) and revmodels.py (WCW/nWo Revenge).
//
// A model is what a game's own loader leaves in RAM when it loads a wrestler into a match slot: his descriptor, his parts'
// meshes, pictures and palettes, his scale. The importer and the pack builder read them from those RAM images (as they
// read the emulator rig's captures before). The games' code runs in ri_mips on images made from the ROM (ri_images); the
// plan of which men, costumes and slots each image holds is our data (tools\romimport\frozen\*.json).
#pragma once
#include "ri_images.h"
#include <functional>

namespace ri {

// Where the shipped data lives: the folder with loadmaps\ and frozen\ (tools\romimport in the source tree).
struct RiData { fs::path dir; };

// ---- WrestleMania 2000 / Badd Blood -----------------------------------------------------------------------------------
// Each output image, by its path in the data folder (wmmodels.py writes the same paths): the 8 wmport captures
// (wmport\cap\k<k>_c<c>\ram.bin), the 60 rig captures (handlers_rig\wm2000\cap\all_c*_ram.bin) and Badd Blood's Vader
// (handlers_rig\imports2\cap\vader_c<c>_ram.bin). `want` picks: "wmport", "rig", "baddblood".
void wm_models(Roms& R, const RiData& D, const std::string& want,
               const std::function<void(const std::string& rel, const Bytes& ram)>& out);

// ---- WCW/nWo Revenge ----------------------------------------------------------------------------------------------------
// The match image the Revenge loads run on (loadmaps\rev_bm.json + the boot's costume table + an empty object pool).
Bytes rev_match_image(Roms& R, const RiData& D);
// The costume table's 42-byte entry for (code, costume), as the game's 0x8002B7E0 finds it.
Bytes rev_entry(const Bytes& img, uint32_t code, uint32_t costume);
// One part-loader call the load made: (2, a0, a1, a2) as revmodels.py logs it.
struct RevCall { uint32_t a0, a1, a2; };
// A load's outcome (the RAM after it and the part-loader calls it made), and one man to load (his model code,
// costume, and that costume's attire and mask).
struct RevLoad { Bytes ram; std::vector<RevCall> calls; };
struct RevMan { uint32_t code, costume, attire, mask; };
// Revenge's own loader run for `men` on the match image; F: Revenge's files.
RevLoad rev_load(const Bytes& img, const RomFiles& F, const std::vector<RevMan>& men);
// The ports' captures (frozen\revenge_caps.json "tags"): out(rel path of "<tag>_ram.bin", load) for each.
void rev_port_models(Roms& R, const RiData& D, const std::function<void(const std::string& rel, const RevLoad& load)>& out);

// ---- WCW vs. nWo: World Tour (worldtour, 2026-12-01) ---------------------------------------------------------------------
// tools\romimport\wtmodels.py's twin: World Tour's own model build 0x8000C854 run on an image made from the ROM alone (its
// main segment + the draw-node pool given a scratch base), one man in slot 0.
Bytes wt_match_image(const Bytes& rom);
// One loader call the build made: mesh (part, file, 0) or picture (part, picture file, palette file).
struct WtCall { bool mesh; uint32_t part, a, b; };
// A World Tour (or VPW64) build's outcome: the RAM after it and the loader calls it made.
struct WtLoad { Bytes ram; std::vector<WtCall> calls; };
// code: group << 8 | row (1-based); costume: as the game clamps it; colours: the three bytes on the stack.
WtLoad wt_load(const Bytes& img, const RomFiles& F, uint32_t code, uint32_t costume, const int colours[3] = nullptr);
std::string wt_calls_text(const std::vector<WtCall>& calls);      // wtmodels.py calls_text
uint32_t wt_costumes(const Bytes& img, uint32_t code);              // the game's 0x8000B950: how many costumes he has

// ---- Virtual Pro Wrestling 64 (Japan, NVPJ): wtmodels.py vpw64_* twin ---------------------------------------------------------
// Same 1997 engine: main segment + draw-node pool + COSTUME_INIT (0x8002A46C) run once; then per costume (0-3) COSTUME_ENTRY
// (0x8002A500) -- or an optional pure-data costume correction override -- supplies attire, mask and colours to MODEL_BUILD (0x8000DF3C).
struct Vpw64Costume { uint32_t attire = 0, mask = 0; uint8_t col[3] = {}; };
// The VPW64 match image, and one man's build on it (ovr: the costume correction used in COSTUME_ENTRY's place).
Bytes vpw64_match_image(const Bytes& rom);
WtLoad vpw64_load(const Bytes& img, const RomFiles& F, uint32_t code, uint32_t costume, const Vpw64Costume* ovr = nullptr);

// ---- Virtual Pro Wrestling 2 (Japan, NA2J, 98 wrestlers): vpw2models.py twin --------------------------------------------------
// Pure ROM-only (Main 0x1000..0x4BF40 -> 0x80000400, Ovl0 0x4BF40..0x71A90 -> 0x800E6AF0): MOVE_TABLES_INIT + ROSTER_BUILD
// once -> select RAM image; then per (game_id, costume 0-3), PARTICIPANT + SLOT_LOADER in slot 0 -> 8 MB match RAM image.
// Optional f6b_ovr replaces File 0x6B (appearance recipes) in memory with pure-data costume corrections.
// The base image (the two segments placed), the select image once the roster is built, and one wrestler's
// match image made from it.
Bytes vpw2_base_image(const Bytes& rom);
Bytes vpw2_select_built(const Bytes& rom, const RomFiles& F, const Bytes* f6b_ovr = nullptr);
Bytes vpw2_load(const Bytes& sel_img, const RomFiles& F, uint32_t gid, uint32_t costume, const Bytes* f6b_ovr = nullptr);

}  // namespace ri
