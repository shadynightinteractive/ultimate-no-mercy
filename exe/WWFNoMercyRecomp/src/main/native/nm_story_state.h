// nm_story_state.h -- pure C++ unbounded Story Runtime backing store (Waves 1 & 3).
//
// Replaces fixed-size N64 overlay overwrites (STORY_SAVE_A = 8 KB, STORY_SAVE_B = 8 KB,
// 334-node, 401-scene, 2,048-command, 11-chapter, 64 KB string, 32-variable, 8-role,
// 16-trigger, and 4-slot caps) with host-heap std::vectors accessed through clean native APIs.
#pragma once

#include <cstdint>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace nm::state {

struct StoryNodeRec {
    uint8_t bytes[18]{};
};

struct StoryPartRec {
    uint8_t bytes[12]{};
};

struct StorySceneRec {
    uint8_t bytes[6]{};
};

struct StoryCmdRec {
    uint8_t bytes[4]{};
};

// Wave 3 per-node extended match metadata: supports up to 32 wrestlers, wide-slot match
// formats (3v3, 4v4, Survivor Series, Lumberjack, Royal Rumble, Battle Royal, Multi-Man),
// individual attires, player/CPU assignments, Rumble ordering, show openings, and live title commits.
struct StoryNodeMatchExt {
    uint16_t node_id = 0;
    std::string match_kind;      // e.g., "3v3", "4v4", "survivor_4v4", "lumberjack", "rumble", "battle_royal", "multiman"
    int team_size = 0;           // 3..5 for team / Survivor matches
    int lumberjack_count = 0;    // 2..28 outside lumberjacks
    bool elimination = false;
    std::string commit_title_id; // when non-empty, commits title win/defense to CareerSaveStore
    std::vector<uint16_t> extra_slots;   // up to 32 match slot wrestler/role codes (bits 12..13 = attire for direct IDs)
    std::vector<uint8_t> extra_costumes; // explicit attire override 0..3 per slot (0xFF = inherit from role/code)
    std::vector<int8_t> slot_controls;   // -1 = default, 0 = CPU, 1..4 = P1..P4

    // Royal Rumble / Battle Royal configuration:
    std::string rumble_order;    // "fixed" (default) or "random"
    int player_entry = 0;        // 1..30 explicit 1-based player entry position (0 = slot 0 / auto)
    int rumble_entrants = 0;     // 4..30 total entrants
    int rumble_in_ring = 4;      // 4..30 simultaneous ring cap
    int rumble_interval = 30;    // seconds between entrants

    // Optional show-opening broadcast sequence (WM2000 pyro & camera dive):
    bool has_show_opening = false;
    bool show_opening_before_scene = true; // true = before pre-match scene; false = before match
    std::string show_opening_name;
    std::string show_opening_subtitle;
    std::string show_opening_theme;        // "raw", "heat", "rumble", "nitro", "ppv"
    bool show_opening_ppv = false;
};

// Wave 3 unbounded match script trigger (>16 per node, arbitrary timestamps).
struct StoryMatchScriptExt {
    uint16_t node_id = 0;
    uint8_t when_kind = 0;
    uint8_t act_kind = 0;
    int32_t when_val = 0;
    int32_t act_val = 0;
    uint16_t who_code = 0;
    bool fired = false;
};

struct StoryRuntimeState {
    bool active = false;
    uint16_t belt = 0;
    uint16_t start_node = 1;
    std::string story_id;
    std::string title;

    // 1-based tables (index 1 -> [0]) matching No Mercy's story table indexing:
    std::vector<StoryNodeRec> nodes;
    std::vector<StoryPartRec> parts_orig;
    std::vector<StoryPartRec> parts_live;
    std::vector<StorySceneRec> scenes;

    // 0-based scene script commands (unbounded length):
    std::vector<StoryCmdRec> cmds;

    // Unbounded chapter start nodes (1-based node indices; replaces 11-chapter / 28-byte cap):
    std::vector<uint16_t> chapter_first_nodes;

    // Unbounded Latin-1 strings (replaces 64 KB u16 offset cap):
    std::vector<std::string> strings;

    // Unbounded per-node arena overrides (node_id -> venue_id):
    std::vector<std::pair<uint16_t, uint16_t>> xarena;

    // Unbounded story variables (mirrored to legacy st_var[0..31] when index < 32):
    std::vector<std::string> var_names;
    std::vector<int64_t> vars;

    // Unbounded cast roles (roles 0..7 mirrored to nm::addr::story_champion[0..7]):
    std::vector<uint16_t> roles;
    std::vector<uint8_t> role_costumes;

    // Unbounded node-seen set (replaces 392-bit FlashRAM cap):
    std::set<int> nodes_seen;

    // Unbounded scene-op condition latch bits:
    std::vector<uint8_t> so_latch;

    // Wave 3 wide-slot match extensions & unlimited match script triggers:
    std::unordered_map<uint16_t, StoryNodeMatchExt> match_ext;
    std::vector<StoryMatchScriptExt> extra_scripts;

    // Defensive substitution map (missing wrestler ID -> consistent replacement ID) & diagnostic warnings:
    std::unordered_map<std::string, uint16_t> sub_map;
    std::vector<std::string> warnings;
    uint16_t opening_played_node = 0;

    void clear() {
        active = false;
        belt = 0;
        start_node = 1;
        story_id.clear();
        title.clear();
        nodes.clear();
        parts_orig.clear();
        parts_live.clear();
        scenes.clear();
        cmds.clear();
        chapter_first_nodes.clear();
        strings.clear();
        xarena.clear();
        var_names.clear();
        vars.clear();
        roles.clear();
        role_costumes.clear();
        nodes_seen.clear();
        so_latch.clear();
        match_ext.clear();
        extra_scripts.clear();
        sub_map.clear();
        warnings.clear();
        opening_played_node = 0;
    }
};

inline StoryRuntimeState& story_rt() {
    static StoryRuntimeState s;
    return s;
}

}  // namespace nm::state
