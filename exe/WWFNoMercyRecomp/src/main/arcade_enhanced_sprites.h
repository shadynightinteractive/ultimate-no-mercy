#pragma once
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace arcade_enhanced_sprites {

// Builds or verifies content\enhanced_sprites.pak once on first launch (or on rescan / ROM changes).
// Skips immediately (0 ms) on subsequent launches when already up to date.
void ensure_built(const std::filesystem::path& top_dir,
                  const std::filesystem::path& content_dir,
                  bool force_rebuild);

// Exact 64-bit XXH3 hash matching arcade_view.cpp's texture-pack pixel hash.
uint64_t hash_rgba(const uint8_t* rgba, size_t bytes, uint32_t w, uint32_t h);

// Looks up a whole pre-upscaled TEX\0 image by its full-image RGBA hash and crops sub-rectangle
// (ox, oy, w, h) at 4x resolution (ZERO tile seams on 0xF4 overlapping N64 tiles!).
bool lookup_whole_and_crop(uint64_t whole_hash,
                           uint32_t full_w, uint32_t full_h,
                           uint32_t ox, uint32_t oy, uint32_t w, uint32_t h,
                           uint32_t& out_w, uint32_t& out_h,
                           std::vector<uint8_t>& out_rgba);

// Looks up a single-tile pre-upscaled sprite by its exact tile RGBA hash.
bool lookup_tile(uint64_t tile_hash,
                 uint32_t& out_w, uint32_t& out_h,
                 std::vector<uint8_t>& out_rgba);

// Fast native 4x edge-directed upscaler for dynamically generated 2D HUD text / palette-flashing sprites
// not present as static ROM TEX\0 files (e.g. wrestler nameplates, custom CAW names, dynamic prompts).
bool upscale_dynamic_2d(uint32_t& w, uint32_t& h, std::vector<uint8_t>& rgba);

// Returns true if the pre-built pack is currently loaded and has entries.
bool ready();

}  // namespace arcade_enhanced_sprites
