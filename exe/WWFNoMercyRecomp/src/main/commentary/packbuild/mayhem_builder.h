// Native C++ WCW Mayhem (PS1) commentary pack builder.
// Reads clean-room recipe (assets/commentary/wcwmayhem/), decodes PSX SPU ADPCM
// BNKl & SCHl streams directly from the player's own WCW Mayhem PS1 disc image
// (ZZSPEECH.BIG), resamples to 20 kHz, encodes mono Ogg Vorbis via comm_encode,
// and assembles commentary/wcwmayhem.pak (NMCP v4) with Tony Schiavone & Bobby
// Heenan lines and dynamic wrestler name-splicing.
#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include "comm_builder.h"
#include "comm_pack.h"
#include "psx_disc.h"

namespace comm_build {

struct MayhemClip {
    int clip = 0;
    bool is_schl = false;       // false = BNKl, true = SCHl
    uint32_t entry_idx = 0;
    uint32_t sub_idx = 0;
    int64_t samples = 0;        // expected 20 kHz sample length
    double rms = 0.0;           // expected RMS dB
    uint32_t serial = 0;        // deterministic Ogg serial number
};

struct MayhemRecipe {
    Recipe base;                // name, source, pack, comment, rate, lines, moves, move_refs
    std::string disc_file;      // "ZZSPEECH.BIG"
    std::vector<MayhemClip> clips;
};

// Loads assets/commentary/wcwmayhem/{recipe.json, clips.tsv, lines.tsv, moves_refs.tsv}.
bool load_mayhem_recipe(const std::filesystem::path& dir, MayhemRecipe& r, std::string& why);

// Builds wcwmayhem.pak in parallel across worker threads from the player's PS1 disc image.
bool build_mayhem_pack(const PsxBigfSource& disc,
                       const MayhemRecipe& r,
                       std::vector<uint8_t>& pack,
                       BuildReport& rep,
                       std::string& why,
                       int threads,
                       const std::function<void(size_t, size_t)>& progress,
                       const std::atomic<bool>* stop = nullptr,
                       void (*thread_start)() = nullptr);

}  // namespace comm_build
