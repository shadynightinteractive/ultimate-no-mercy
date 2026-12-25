#pragma once

// Startup detector and interactive prompt for user mods (texture packs, save packs,
// and AKI ROM hacks) placed in mods\ or roms\.
//
// Fast (<1 ms) when no new mods are present: compares fingerprints in mods\ and roms\
// (skipping official base AKI ROMs and internal .nrm files) against content\mod_imports.json.
// When unseen mods are found, prompts the player to Auto Import All, Select Wrestlers &
// Arenas (launching the standalone importer GUI), or Skip.
void arcade_mod_importer_startup_check();

// CLI helper: `Ultimate No Mercy.exe --mod-rom-extract <jobs.json>`
// Runs native C++ MIPS-emulated 3D model extraction (WM2000 & NMPlus V3 ROM hacks)
// using the game's existing romimport engine, writing model/model.json + c0..3.bin +
// files/*.bin + photo.bin for each requested wrestler folder. Returns process exit code.
int arcade_mod_importer_rom_extract_cli(int argc, char** argv);
