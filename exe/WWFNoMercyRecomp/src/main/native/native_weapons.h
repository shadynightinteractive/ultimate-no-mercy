#pragma once
// native_weapons.h -- Non-destructive weapon registry, AKI ROM & mod-pack weapon importer,
// per-weapon availability settings (persisted to mod_config/weapons.json), and runtime slot
// variant model binding for WWF No Mercy.
//
// Design invariant: NEVER overwrite, replace, or delete any stock weapon or existing variant.
// Every imported weapon or variant receives its own stable string ID, provenance metadata,
// virtual file IDs (nm::vfile::kWeaponBegin..kWeaponEnd), and dedicated RDRAM model pool alongside the untouched
// stock object_model_pools[0..29].
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace native {

enum WeaponGroup : int32_t {
    WG_NOMERCY = 0,
    WG_NOMERCY_ALT = 1,
    WG_REVENGE = 2,
    WG_WM2000 = 3,
    WG_MODS = 4,
    WG_COUNT = 5,
};

struct WeaponEntry {
    std::string id;          // Stable unique identifier (persisted in mod_config/weapons.json)
    std::string name;        // Uppercase display label for F2 -> Game Settings -> Weapons
    std::string source;      // Provenance tag: "nomercy", "nomercy_alt", "revenge", "wm2000", "mod:..."
    WeaponGroup group = WG_NOMERCY;
    int32_t base_kind = 0;   // Stock MatchObject kind (0..24) governing physics, grip, damage & SFX
    int32_t enabled = 1;     // Live toggle bound directly to F2 settings rows (0 = OFF, 1 = ON)
    int32_t default_enabled = 1;
    bool custom_model = false; // false = stock object_model_pools[base_kind]; true = own dedicated pool
    int32_t part_count = 1;    // 1..3 model parts
    uint16_t mesh_files[3] = {};
    uint16_t pic_files[3] = {};
    uint32_t rdram_parts = 0;  // Allocated per match in weapons_load_extra_pools()
    uint32_t rdram_pool = 0;   // Display-list pool built by gcf_load_model_parts()
};

// Startup: extract available AKI ROM & mod-pack weapons non-destructively into content/weapons/,
// register all stock + imported entries, and load saved availability from mod_config/weapons.json.
void weapons_init();

// Settings persistence & bulk controls for F2 -> Game Settings -> Weapons.
void weapons_load_config();
void weapons_save_config();
void weapons_reset_defaults();
void weapons_set_all(int32_t on);
void weapons_set_group(WeaponGroup group, int32_t on);

// Queries for building F2 -> Game Settings -> Weapons and per-AKI-game sub-menus.
int32_t weapons_group_count(WeaponGroup group);
int32_t weapons_group_enabled_count(WeaponGroup group);
std::vector<WeaponEntry*>& weapons_entries_mut();
const char* weapons_group_title(WeaponGroup group);
const char* weapons_group_tip(WeaponGroup group);

// Virtual ROM file provider for nm::vfile::kWeaponBegin..kWeaponEnd (hooked into native_files.cpp).
bool weapons_virtual_file(uint32_t file_id, const uint8_t*& out_ptr, size_t& out_size);

// Match lifecycle hooks.
void weapons_load_extra_pools(); // Called at end of cfg_load_match_object_models()
void weapons_free_extra_pools(); // Called inside htm_free_match_object_models()
void weapons_clear_all_slots();
void weapons_clear_slot(int32_t obj_idx);
void weapons_set_slot(int32_t obj_idx, int32_t entry_idx);
bool weapons_slot_changed(int32_t obj_idx);
// The id of the registry entry the match object shows ("wm2000_guitar"), or nullptr for the game's own model.
const char* weapons_slot_entry_id(int32_t obj_idx);

// Attaches the active custom weapon pool for `obj_idx` when `kind` matches its `base_kind`.
// Returns true if a custom dedicated pool was attached (caller skips stock pool attach).
bool weapons_on_set_model(int32_t obj_idx, int32_t kind, uint32_t model_bone_addr);

// Runtime spawn selection helpers (return false when no enabled weapon is available).
bool weapons_pick_random(uint32_t match_flags, int32_t& out_kind, int32_t& out_entry_idx);
bool weapons_pick_for_kind(int32_t preferred_kind, uint32_t match_flags, int32_t& out_kind, int32_t& out_entry_idx);
bool weapons_pick_for_backstage_kind(int32_t preferred_kind, int32_t& out_kind, int32_t& out_entry_idx);

}  // namespace native
