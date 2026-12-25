#pragma once
// nm_custom_groups.h -- Persistent player-created custom wrestler groups (content/custom_groups.json).
// Non-destructive: wrestlers remain in their original game/mod packs AND also appear in any custom group
// the player adds them to (both in Game/Pack Select's CUSTOM GROUPS page and in flat L/R page cycling).

#include <cstdint>
#include <string>
#include <vector>

namespace nm::custom_groups {

struct Group {
    std::string name;                   // Display name (up to 20 chars, uppercase recommended)
    std::vector<std::string> wrestlers; // Ordered wrestler string IDs ("the_rock", "aew_don_cope_0a0b", ...)
    std::string logo;                   // Optional custom logo PNG path (relative to program folder or absolute)
};

// Ensures content/custom_groups.json is loaded into memory (idempotent).
void ensure_loaded();

// Forces a fresh read from disk.
void reload();

// Saves the current in-memory groups list atomically to content/custom_groups.json.
bool save();

// Returns a snapshot copy of all custom groups.
std::vector<Group> list();

// Creates a new empty group with the given name (trimmed/clamped to 20 chars) and saves.
// Returns the new group index, or -1 if invalid/duplicate.
int create_group(const std::string& name);

// Renames group at `idx` and saves. Returns true on success.
bool rename_group(int idx, const std::string& new_name);

// Deletes group at `idx` and saves. Returns true on success.
bool delete_group(int idx);

// Returns true if `sid` is currently in group `idx`.
bool has_wrestler(int idx, const std::string& sid);

// Adds `sid` if not present, or removes it if already present, and saves.
// Returns true if `sid` is now IN the group, false if now removed.
bool toggle_wrestler(int idx, const std::string& sid);

// Resolves a custom group's wrestler SIDs to currently active 16-bit roster IDs.
std::vector<uint16_t> resolve_ids(const Group& g);

// ---- Favorites (persisted under "favorites" in content/custom_groups.json) ----
// Returns a snapshot copy of all favorited wrestler SIDs (in order added).
std::vector<std::string> favorite_sids();

// Returns currently active 16-bit roster IDs for all favorited wrestlers.
std::vector<uint16_t> resolve_favorite_ids();

// Fast O(1) favorite membership check by 16-bit roster ID (safe at 60fps in portrait draw).
bool is_favorite_id(uint16_t id);

// Favorite membership check by wrestler string ID.
bool is_favorite_sid(const std::string& sid);

// Adds or removes `sid` from Favorites and saves atomically. Returns true if now favorited.
bool toggle_favorite_sid(const std::string& sid);

// Adds or removes 16-bit roster `id` from Favorites and saves atomically. Returns true if now favorited.
bool toggle_favorite_id(uint16_t id);

// ---- Arena Favorites (persisted under "arena_favorites" in content/custom_groups.json) ----
// Returns a snapshot copy of all favorited arena SIDs (in order added).
std::vector<std::string> arena_favorite_sids();

// Fast O(1) arena favorite membership check by canonical arena SID.
bool is_arena_favorite_sid(const std::string& sid);

// Adds or removes arena `sid` from Arena Favorites and saves atomically. Returns true if now favorited.
bool toggle_arena_favorite_sid(const std::string& sid);

}  // namespace nm::custom_groups
