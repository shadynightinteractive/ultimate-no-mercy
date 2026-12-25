// nm_universe.h -- WM2000-Scaffolded Year-Long Career / Season / Universe Mode Engine.
//
// Provides:
//   - Classic WM2000 12-month Apr->Mar Road to WrestleMania calendar (48 weeks/year, infinite multi-year loop)
//   - Weekly shows (RAW IS WAR, Sunday Night Heat / SmackDown!) + 12 authentic Attitude Era monthly PPVs
//   - Player Superstar Career (any roster wrestler or CAW): momentum, alignment, target belt ladder,
//     tag partner chemistry & betrayal, weekly backstage actions, career milestones & Hall of Fame stats
//   - Signature tentpole events: June King of the Ring 8-man bracket, Nov Survivor Series 4v4 elimination,
//     Jan 30-man Royal Rumble (winner earns WrestleMania Main Event), Mar WrestleMania Finale
//   - Dynamic feud escalation (Spark -> Heated -> Boiling -> PPV Blowoff with stipulations/backstage/run-ins)
//   - Weekly Dirt Sheet news feed + realistic match/show simulation
//   - Atomic persistence inside <save>.career.json ("universe_state")
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "json/json.hpp"

namespace nm::universe {

constexpr int kWeeksPerYear = 48; // 12 months x 4 weeks (Weeks 1-3 TV + Week 4 Monthly PPV)

struct BrandShow {
    std::string id;        // e.g. "raw", "heat", "ppv_wrestlemania"
    std::string name;      // e.g. "RAW IS WAR", "Sunday Night Heat", "WrestleMania"
    std::string arena_id;  // preferred arena name/folder CSV fallback list
    int day_of_week = 1;   // 1=Mon .. 7=Sun
    bool is_ppv = false;
    int ppv_week = 0;      // 4, 8, 12, ... 48 for PPVs; 0 for weekly shows
    std::vector<std::string> roster_sids;
    std::vector<std::string> title_ids;
};

struct Faction {
    std::string id;
    std::string name;
    std::string leader_sid;
    std::string alignment = "heel"; // "face" | "heel" | "tweener"
    std::vector<std::string> member_sids;
};

struct Rivalry {
    std::string id;
    std::vector<std::string> side_a_sids;
    std::vector<std::string> side_b_sids;
    int intensity = 30;     // 0..100 (0-39 Spark, 40-69 Heated, 70-89 Boiling, 90+ PPV Blowoff)
    int weeks_remaining = 4;
    std::string title_id;   // optional championship feud
    std::string blowoff_stip; // "no_dq" | "cage" | "ladder" | "first_blood" | "falls_anywhere" | "backstage_parking" | "backstage_boiler"
    std::string reason;     // human-readable feud origin/reason
    bool active = true;
};

struct ScheduledMatch {
    std::string match_id;
    std::string match_type = "single"; // single, tag, tag_6man, tag_8man, triple, fourway, six_pack, handicap, cage, ladder, ironman, survivor_4v4, survivor_5v5, lumberjack, battle_royal_8, rumble
    std::string arena_id;
    std::string title_id;   // non-empty if championship is on the line
    std::string rivalry_id; // non-empty if part of an active rivalry
    std::string stipulation; // "", "no_dq", "first_blood", "falls_anywhere", "backstage_pool", "backstage_parking", "backstage_boiler", "kotr_qf", "kotr_sf", "kotr_final", "kotr_qual", "rumble_qual"
    std::string promo_kind;  // "", "ring_callout", "titantron", "backstage_ambush", "title_hype", "survivor_recruit", "faction_war", "rumble_qualifier", "finale_contract"
    std::vector<std::string> promo_candidates; // candidate teammate SIDs for survivor_recruit 3D cutscene
    std::string story_tag;   // optional PPV build badge ("5v5 RECRUITMENT", "RUMBLE QUALIFIER", "ROAD TO MANIA", etc.)
    std::string runin_sid;   // optional mid-match rival run-in
    std::vector<std::string> team_a_sids;
    std::vector<std::string> team_b_sids;
    std::vector<std::string> extra_sids; // additional participants (Rumble / Battle Royal / Lumberjacks, up to 32)
    bool is_main_event = false;
    bool involves_player = false;
    bool completed = false;
    bool is_draw = false;
    std::vector<std::string> winner_sids;
    std::vector<std::string> loser_sids;
    std::string finish_method; // "Pinfall", "Submission", "KO", "DQ", "Count-Out", "Cage", "Ladder", "Rumble", "Simulated"
    int rating = 0;         // 0..100 (maps to 1.0..5.0 stars)
};

struct ShowCard {
    int year = 1;
    int week = 1;
    std::string show_id;
    std::string show_name;
    std::string arena_id;
    bool is_ppv = false;
    bool opening_played = false;
    std::vector<ScheduledMatch> matches;
    bool completed = false;
};

struct PowerRankEntry {
    std::string wrestler_sid;
    int score = 0;
    int wins = 0;
    int losses = 0;
    int momentum = 50;
    int win_streak = 0;
};

struct CareerPlayer {
    bool active = false;
    std::string sid;
    int costume = 0;
    std::string alignment = "face";     // "face" | "heel" | "tweener"
    std::string target_title = "european";
    std::string partner_sid;
    int partner_chemistry = 0;          // 0..100
    int condition = 100;                // 0..100
    int kotr_wins = 0;
    int rumble_wins = 0;
    int wm_main_events = 0;
    int ppv_wins = 0;
    std::string kotr_winner_sid;        // current season's King of the Ring winner
    std::string rumble_winner_sid;      // current season's Royal Rumble winner (WM Main Event shot)
    int action_used_week = 0;           // tracks weekly backstage action usage
    int action_used_year = 0;
    std::string last_rival_sid;         // previous rivalry opponent (avoid immediate back-to-back repeat feuds)
    std::string last_recap;             // post-match recap banner message
    std::vector<std::string> squad_sids;       // recruited 5-on-5 Survivor Series / WarGames / VPW Tag War teammates
    std::vector<std::string> enemy_squad_sids; // rival captain's 5-on-5 squad
    int rumble_entry_slot = 0;          // Rumble / WW3 / Grand Prix entry advantage (28 = earned late spot)
    bool rumble_qualified = false;
    bool kotr_qualified = false;
    std::string finale_stip;            // WrestleMania / Starrcade / Tokyo Dome stipulation locked at Wk 47 Contract Signing
    std::string active_arc_id;          // current monthly PPV build storyline label
};

struct KotrBracket {
    bool active = false;
    int year = 1;
    int round = 0;                      // 0=QF, 1=SF, 2=Final, 3=Complete
    std::vector<std::string> qf_sids;   // 8 entrants (pairs: 0v1, 2v3, 4v5, 6v7)
    std::vector<std::string> sf_sids;   // 4 semifinalists
    std::vector<std::string> final_sids;// 2 finalists
    std::string champion_sid;
};

struct NewsItem {
    int year = 1;
    int week = 1;
    std::string category = "NEWS";      // "TITLE" | "FEUD" | "PPV" | "TAG" | "KOTR" | "RUMBLE" | "NEWS"
    std::string headline;
    std::string detail;
};

struct SeasonEvent {
    std::string kind; // "show_start" | "match_end" | "title_change" | "promo_choice" | "week_advance"
    int year = 1;
    int week = 1;
    std::string show_id;
    std::string title_id;
    std::vector<std::string> involved_sids;
    nlohmann::json payload = nlohmann::json::object();
};

using EventHook = std::function<void(const SeasonEvent&)>;

struct CareerConfig {
    std::string scaffold_id = "no_mercy";           // "no_mercy" | "wm2000" | "wcw" | "vpw"
    bool all_groups = false;                        // true = union every installed Character Select group
    std::vector<std::string> selected_groups;       // Selected Character Select group names
    bool custom_roster_active = false;              // true when specific wrestlers were customized in Advanced Settings
    std::vector<std::string> custom_roster_sids;    // Explicit active wrestler SIDs when custom_roster_active is true
    std::map<std::string, std::string> event_arenas;// show.id -> arena id_key override (empty = scaffold default)
};

struct CareerTitleState {
    std::string holder_sid;
    std::string partner_sid;
    int days = 1;
    int defenses = 0;
};

struct CareerScaffoldInfo {
    std::string id;
    std::string name;
    std::string subtitle;
    std::string default_group;
    std::string finale_name;
    std::string news_header;
    std::string titles_header;
    std::string bracket_name;
    std::string rumble_name;
    int start_month = 3;      // 0=Jan .. 11=Dec (3=Apr for WWF/WM2000, 0=Jan for WCW/VPW)
    int weeks_per_year = kWeeksPerYear; // 48 for full 12-PPV calendars; 20 for abridged 5-PPV WCW calendar
    int bracket_week = 12;
    int summer_shot_week = 20;
    int survivor_week = 32;
    int rumble_week = 40;
    std::string tv_summary;
    std::string ppv_summary;
};

struct ScaffoldEventDef {
    std::string id;
    std::string name;
    std::string default_arena_spec;
    std::string tagline;
    int day_of_week = 1;
    bool is_ppv = false;
    int ppv_week = 0;
    bool is_big4 = false;
};

struct ArenaOption {
    int32_t choice_idx = 0;
    int32_t game_cat = 0;
    std::string id_key;
    std::string display_name;
    std::string category_name;
};

struct SeasonUniverse {
    bool initialized = false;
    std::string season_id = "no_mercy";
    std::string season_name = "WWF No Mercy Career";
    CareerConfig config;
    std::map<std::string, CareerTitleState> career_titles;
    int year = 1;
    int week = 1;           // 1..48
    int current_show_idx = 0;
    uint32_t season_seed = 0x51A7BEEFu; // per-career/per-year seed driving storyline & event build variations!
    CareerPlayer player;
    KotrBracket kotr;
    std::vector<BrandShow> shows;
    std::vector<Faction> factions;
    std::vector<Rivalry> rivalries;
    ShowCard current_card;
    std::vector<ShowCard> history; // recent completed show cards
    std::vector<NewsItem> news;    // weekly Dirt Sheet headlines
};

}  // namespace nm::universe

namespace native {

nm::universe::SeasonUniverse& universe();

// Initializes the default Career season (or loads a custom pack from seasons/*.json).
void universe_init_default();
bool universe_load_season_pack(const std::string& season_id);
std::vector<std::string> universe_list_season_packs();

// Event Scaffoldings, Roster Group Resolution & Arena Catalog.
std::vector<nm::universe::CareerScaffoldInfo> universe_list_scaffolds();
nm::universe::CareerScaffoldInfo universe_scaffold_info(const std::string& scaffold_id = "");
std::vector<nm::universe::ScaffoldEventDef> universe_scaffold_events(const std::string& scaffold_id = "");
std::string universe_default_group_for_scaffold(const std::string& scaffold_id);
std::vector<std::string> universe_resolve_roster_for_config(const nm::universe::CareerConfig& cfg,
                                                            const std::string& player_sid = "");
std::vector<nm::universe::ArenaOption> universe_list_available_arenas();
std::string universe_arena_display_name(const std::string& arena_spec);

// Starts a brand-new player-centric Career Mode save (legacy overload + fully configured overload).
void universe_start_new_career(const std::string& player_sid,
                               int costume = 0,
                               const std::string& alignment = "face",
                               const std::string& target_title = "european",
                               const std::string& season_preset = "no_mercy");
void universe_start_new_career_configured(const std::string& player_sid,
                                          int costume,
                                          const std::string& alignment,
                                          const std::string& target_title,
                                          const nm::universe::CareerConfig& cfg);
void universe_apply_config_mid_career(const nm::universe::CareerConfig& cfg);
bool universe_get_title_holder(const std::string& title_id,
                               std::string& holder_sid,
                               std::string& partner_sid,
                               int& days,
                               int& defenses);

// Persistence hooks wired into <save>.career.json ("universe_state" + "career_saves").
void universe_on_save_loaded();
void universe_on_save_flush();

// Multi-career save slot management (stored atomically in <save>.career.json["career_saves"]).
struct CareerSlotSummary {
    std::string career_id;
    std::string player_sid;
    std::string player_name;
    std::string scaffold_id;
    std::string scaffold_name;
    std::string target_title;
    std::string alignment;
    int year = 1;
    int week = 1;
    int weeks_per_year = 48;
    int ppv_wins = 0;
    int roster_count = 0;
    uint64_t saved_unix_ms = 0;
    bool is_active = false;
};
std::vector<CareerSlotSummary> universe_list_career_saves();
std::string universe_active_career_id();
bool universe_load_career_save(const std::string& career_id);
bool universe_delete_career_save(const std::string& career_id);

// Card generation, match completion, rivalry progression, simulation, and week/year advancement.
void universe_build_current_show_card();
void universe_record_match_outcome(const std::vector<std::string>& winner_sids,
                                   const std::vector<std::string>& loser_sids,
                                   bool is_draw,
                                   const std::string& title_id = "",
                                   int match_index = -1,
                                   const std::string& finish_method = "Pinfall",
                                   int rating = 75);
void universe_simulate_match(int match_index);
void universe_simulate_rest_of_show();
void universe_advance_show();
void universe_advance_week();

// WM2000 Weekly Backstage Actions (1 action per week).
bool universe_can_use_weekly_action();
std::string universe_action_callout_rival(const std::string& rival_sid = "");
std::string universe_action_challenge_champion(const std::string& title_id = "");
std::string universe_action_form_or_split_tag(const std::string& partner_sid = "");
std::string universe_action_turn_alignment();
std::string universe_action_set_target_title(const std::string& title_id);

// Dirt Sheet news helper.
void universe_add_news(const std::string& category, const std::string& headline, const std::string& detail = "");

// Calendar & Roster Display Helpers.
int universe_weeks_per_year(const std::string& scaffold_id = "");
const char* universe_month_name(int week);
const char* universe_month_name_for(const std::string& scaffold_id, int week);
int universe_month_index(int week);          // 1..(weeks_per_year/4)
int universe_week_in_month(int week);        // 1..4
int universe_weeks_to_wrestlemania(int week);
std::string universe_next_ppv_name(int week);
std::string universe_wrestler_display_name(const std::string& sid);
std::string universe_title_display_name(const std::string& title_id);
std::string universe_title_display_name_for(const std::string& scaffold_id, const std::string& title_id);
std::string universe_stipulation_label(const std::string& match_type, const std::string& stip);
int32_t universe_resolve_arena_choice(const std::string& arena_spec);

// Queries & Career Dashboard data bridge.
std::vector<nm::universe::PowerRankEntry> universe_power_rankings(const std::string& brand_id = "", size_t max_entries = 20);
std::vector<nm::universe::PowerRankEntry> universe_title_contenders(const std::string& title_id, size_t max_entries = 10);
int universe_player_rank_for_title(const std::string& title_id);
std::string universe_dashboard_summary();

// Event hook registration for storyline/rivalry plugins.
void universe_register_hook(nm::universe::EventHook hook);
void universe_emit_event(const nm::universe::SeasonEvent& ev);

}  // namespace native
