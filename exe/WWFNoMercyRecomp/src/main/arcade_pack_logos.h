// arcade_pack_logos.h -- Automated pack/game logo resolution, native ROM TEX extraction,
// and crisp mock-logo badge generation for the native 2-level Game/Pack Select grid.
#pragma once
#include <filesystem>
#include <string>

// Returns the absolute path to a 256x256 RGBA8 PNG logo tile for the given pack/game.
// Priority:
//   1. Imported/user pack_logo.png or logo.png inside wrestlers/Mods/<pack>/ or wrestlers/<pack>/
//   2. Cached content/pack_logos/v1_<slug>.png
//   3. Native AKI ROM title TEX\0 decoded directly from the player's own ROMs
//   4. Automatically generated crisp stylized mock-logo badge (works for any unsupported mod/pack)
std::filesystem::path arcade_pack_logo_path(const std::string& pack_name, bool is_mod);

// Returns the absolute path to a crisp 64x64 transparent gold-star PNG badge for favorited wrestlers.
std::filesystem::path arcade_favorite_star_icon_path();
