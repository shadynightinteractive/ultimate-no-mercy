// native_save_store.h -- authoritative native JSON save store (<save>.career.json).
//
// Decouples championships (unbounded belts + unbounded reign history), exhibition/show card
// presets (up to 32 wrestlers), multi-slot story/career saves, economy (int64_t money),
// wrestler career stats, and season/universe state from the 29 KB N64 FlashRAM image and
// 7-bit roster ordinal limits. Every wrestler reference is persisted by stable string ID.
#pragma once

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include "json/json.hpp"

namespace nm::save {

struct TitleReign {
    std::string holder_id;
    std::string partner_id;
    int holder_costume = 0;
    int partner_costume = 0;
    int defenses = 0;
    int days = 0;
    int won_week = 0;
    int won_year = 0;
    bool active = false;
};

struct TitleLineage {
    std::string id;       // e.g., "world", "tag", "ic", "european", "hardcore", "lightheavy", "womens", or custom ID
    std::string name;     // display name
    bool is_tag = false;
    int stock_index = -1; // 0..6 for the 7 stock No Mercy belts; -1 for custom belts
    std::vector<TitleReign> reigns; // [0] = current reign (if active), [1..] = full historical lineage
};

struct MatchCardPreset {
    std::string id;
    std::string name;
    std::string match_type; // e.g., "single", "tag", "triple", "fourway", "survivor_4v4", "rumble", etc.
    std::string arena_id;
    std::string title_id;
    uint32_t rules_mask = 0;
    int stock_slot = -1; // 0..14 when mirrored from a stock exhibition preset slot
    struct Entrant {
        std::string wrestler_id;
        int costume = 0;
        int team = 0;
        int control = 0;
    };
    std::vector<Entrant> entrants; // supports up to 32+ wrestlers
};

struct StorySaveSlot {
    std::string slot_id;     // e.g. "autosave", "slot_1", "custom:screwjob"
    std::string story_id;    // filename stem or "stock:<belt>"
    std::string story_title;
    int belt = 0;
    int current_node = 1;
    int retries_left = 0;
    int64_t money = 0;
    std::map<std::string, int64_t> vars;
    std::map<std::string, std::string> string_vars;
    std::map<int, std::string> roles;         // role index -> stable wrestler string ID
    std::map<int, int> role_costumes;         // role index -> costume
    std::set<int> nodes_seen;                 // unbounded node-seen set (no 392-bit limit)
    uint64_t saved_unix_ms = 0;
};

struct WrestlerCareerStats {
    int wins = 0;
    int losses = 0;
    int draws = 0;
    int title_reigns = 0;
    int title_defenses = 0;
    int win_streak = 0;
    int momentum = 50; // 0..100
    std::string alignment = "face"; // "face" | "heel" | "tweener"
    std::string brand;
    std::string faction;
};

struct StablePageEntry {
    std::string base_name;
    int part = 1;
    std::vector<std::string> wrestlers; // stable string IDs (sid)
};

struct CareerSaveStore {
    int schema_version = 1;
    bool loaded = false;
    bool dirty = false;
    int64_t money = 0;

    std::vector<TitleLineage> titles;
    std::vector<MatchCardPreset> presets;
    std::unordered_map<std::string, StorySaveSlot> story_slots;
    std::map<std::string, WrestlerCareerStats> wrestler_stats;
    std::vector<StablePageEntry> stable_pages; // persisted Edit Stables layout (empty = default)

    // Wave 4 Season / Universe calendar state persisted atomically with the save store:
    nlohmann::json universe_state = nlohmann::json::object();
    std::string active_career_id;
    std::map<std::string, nlohmann::json> career_saves; // career_id -> serialized SeasonUniverse JSON

    void ensure_stock_titles();
    TitleLineage* find_title(const std::string& id);
    TitleLineage* find_stock_title(int stock_idx);
};

}  // namespace nm::save

namespace native {

nm::save::CareerSaveStore& save_store();
bool save_store_load();
bool save_store_flush();

// Snapshot live No Mercy title histories, exhibition presets, and active story state into CareerSaveStore
// by stable string ID (called BEFORE FlashRAM sanitization strips folder wrestlers).
void save_store_capture_live_state();

// Re-apply authoritative CareerSaveStore title histories (current + former reigns for folder wrestlers)
// and presets back into live No Mercy runtime structures after a save load.
void save_store_apply_to_live_state();

// High-level career mutation APIs (used by Waves 2, 3, and 4):
void save_store_record_title_change(const std::string& title_id,
                                    const std::string& new_holder_sid,
                                    int holder_costume,
                                    const std::string& new_partner_sid = "",
                                    int partner_costume = 0,
                                    int week = 0,
                                    int year = 0);
void save_store_record_title_defense(const std::string& title_id);
void save_store_record_match_result(const std::vector<std::string>& winner_sids,
                                    const std::vector<std::string>& loser_sids,
                                    bool is_draw = false);
// Records completed Exhibition / Royal Rumble / Tag match results from slot lists (-1 terminated)
// directly into <save>.career.json (skips if Story Mode is active so career_on_story_match_end owns it).
void save_store_record_match_slots(const int32_t* winners, const int32_t* losers, int32_t how);
bool save_store_save_story_slot(const nm::save::StorySaveSlot& slot, bool flush_now = true);
bool save_store_load_story_slot(const std::string& slot_id, nm::save::StorySaveSlot& out);
bool save_store_delete_story_slot(const std::string& slot_id, bool flush_now = true);
std::vector<std::string> save_store_list_story_slots();

}  // namespace native
