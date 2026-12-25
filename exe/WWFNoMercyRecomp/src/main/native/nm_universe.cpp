// nm_universe.cpp -- WM2000-Scaffolded Year-Long Career / Season / Universe Mode Engine.
#include "nm_universe.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <unordered_map>

#include "../arcade_host.h"
#include "native_roster.h"
#include "native_save_store.h"

// Live roster & arena queries (arcade_wrestlers.cpp / arcade_arenas.cpp).
uint16_t arcade_wrestlers_id_for_sid(const std::string& sid);
std::string arcade_wrestlers_sid_for_id(uint16_t id);
bool arcade_wrestlers_identity(uint32_t id, std::string& person, std::string& sid, std::string& game);
void arcade_wrestlers_each_id(const std::function<void(const std::string&, int)>& use);
void arcade_wrestlers_each_name(const std::function<void(const std::string&, int)>& use);
int32_t arcade_family_of_native(uint32_t id);
uint32_t arcade_wrestler_class_native(uint32_t id);
int32_t arcade_rivals_native(uint32_t a, uint32_t b);
bool arcade_defaults_title_native(int title_idx, uint16_t* holder_id, uint8_t* holder_cos,
                                  uint16_t* partner_id, uint8_t* partner_cos,
                                  std::string* holder_sid = nullptr, std::string* partner_sid = nullptr);

void arcade_arenas_each_name(int first, const std::function<void(const std::string&, int)>& use);
int32_t arcade_choice_count_native();
int32_t arcade_choice_there_native(int32_t a);
int32_t arcade_choice_game_native(int32_t a);

namespace {

using json = nlohmann::json;
using namespace nm::universe;

std::vector<EventHook>& event_hooks() {
    static std::vector<EventHook> hooks;
    return hooks;
}

uint32_t det_hash(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    x ^= x >> 16;
    return x;
}

std::string to_lower_copy(const std::string& s) {
    std::string o = s;
    for (char& c : o) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return o;
}

std::string to_upper_copy(const std::string& s) {
    std::string o = s;
    for (char& c : o) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return o;
}

static constexpr const char* kCalendarMonths[12] = {
    "JANUARY", "FEBRUARY", "MARCH", "APRIL", "MAY", "JUNE",
    "JULY", "AUGUST", "SEPTEMBER", "OCTOBER", "NOVEMBER", "DECEMBER"
};

static constexpr const char* kArenaCatNames[9] = {
    "WWF NO MERCY", "WRESTLEMANIA 2000", "WCW/NWO REVENGE", "WORLD TOUR",
    "VPW 64", "VPW 2", "WWE '13", "WWE '12", "MODS"
};

static constexpr const char* kBuiltinArenaNames[23] = {
    "RAW IS WAR", "NO MERCY", "SMACKDOWN", "KING OF THE RING", "SUMMERSLAM",
    "SURVIVOR SERIES", "ROYAL RUMBLE", "WRESTLEMANIA", "BACKLASH", "ARMAGEDDON",
    "MONDAY NITRO", "HALLOWEEN HAVOC", "BASH AT THE BEACH", "RAW IS WAR WM 2000",
    "SOULED OUT", "SUPERBRAWL", "STARRCADE", "SUNDAY NIGHT HEAT",
    "ROYAL RUMBLE WM 2000", "KING OF THE RING WM 2000", "SURVIVOR SERIES WM 2000",
    "WRESTLEMANIA WM 2000", "SUMMERSLAM WM 2000"
};

std::string normalize_scaffold_id(const std::string& raw) {
    const std::string low = to_lower_copy(raw);
    if (low == "wcw" || low == "revenge") return "wcw";
    if (low == "vpw" || low == "vpw2") return "vpw";
    if (low == "wm2000" || low == "wm2000_attitude" || low == "wm2000_road_to_wm") return "wm2000";
    return "no_mercy";
}

CareerScaffoldInfo scaffold_info_for(const std::string& raw_id) {
    const std::string id = normalize_scaffold_id(raw_id);
    if (id == "wm2000") {
        return {
            "wm2000", "WRESTLEMANIA 2000", "WM2000 ROAD TO MANIA", "WRESTLEMANIA 2000",
            "WRESTLEMANIA 2000", "WWF DIRT SHEET  -  WEEKLY HEADLINES", "WWF CHAMPIONSHIPS",
            "KING OF THE RING", "ROYAL RUMBLE",
            3, 48, 12, 20, 32, 40,
            "RAW IS WAR / HEAT + 12 WM2000 PPVS",
            "KOTR - SUMMERSLAM - RUMBLE - WRESTLEMANIA 2000"
        };
    }
    if (id == "wcw") {
        return {
            "wcw", "WCW", "WCW ROAD TO STARRCADE", "WCW/NWO REVENGE",
            "STARRCADE", "WCW HOTLINE  -  WEEKLY HEADLINES", "WCW CHAMPIONSHIPS",
            "SUPERBRAWL", "WORLD WAR 3",
            0, 20, 8, 0, 12, 16,
            "MONDAY NITRO WEEKLY + 5 WCW PPVS (20 WEEKS)",
            "SOULED OUT - SUPERBRAWL - BASH - HAVOC - STARRCADE"
        };
    }
    if (id == "vpw") {
        return {
            "vpw", "VPW", "VPW ROAD TO TOKYO DOME", "VPW 2",
            "TOKYO DOME", "WEEKLY PRO WRESTLING  -  HEADLINES", "VPW CHAMPIONSHIPS",
            "CHAMPION CARNIVAL", "WORLD GRAND PRIX RUMBLE",
            0, 48, 12, 28, 32, 40,
            "VPW SERIES / TV SPECIAL + 12 PURO TOURS",
            "CARNIVAL - STADIUM - GRAND PRIX - TOKYO DOME"
        };
    }
    return {
        "no_mercy", "WWF NO MERCY", "ROAD TO WRESTLEMANIA", "WWF NO MERCY",
        "WRESTLEMANIA", "WWF DIRT SHEET  -  WEEKLY HEADLINES", "WWF CHAMPIONSHIPS",
        "KING OF THE RING", "ROYAL RUMBLE",
        3, 48, 12, 20, 32, 40,
        "RAW IS WAR / SMACKDOWN! + 12 WWF PPVS",
        "KOTR - SUMMERSLAM - SURVIVOR - WRESTLEMANIA"
    };
}

std::vector<ScaffoldEventDef> scaffold_events_for(const std::string& raw_id) {
    const std::string id = normalize_scaffold_id(raw_id);
    if (id == "wm2000") {
        return {
            { "raw",               "RAW IS WAR",                  "raw is war wm 2000|raw_is_war_98_wwe13|raw is war",                          "Flagship Monday Broadcast",  1, false, 0,  false },
            { "heat",              "SUNDAY NIGHT HEAT",           "sunday night heat|sunday_night_heat_98_wwe13|smackdown",                   "Sunday Night Action",        7, false, 0,  false },
            { "ppv_backlash",      "BACKLASH",                    "backlash|raw is war wm 2000",                                              "Post-Mania Fallout",         7, true,  4,  false },
            { "ppv_over_the_edge", "OVER THE EDGE",               "over_the_edge_98_wwe13|no mercy|raw is war wm 2000",                       "Hardcore War",               7, true,  8,  false },
            { "ppv_kotr",          "KING OF THE RING",            "king of the ring wm 2000|king_of_the_ring_98_wwe13|king of the ring",      "8-Man Crown Bracket",        7, true,  12, true  },
            { "ppv_fully_loaded",  "FULLY LOADED",                "breakdown_98_wwe13|badd_blood_97_wwe13|raw is war wm 2000",                "Summer Contenders",          7, true,  16, false },
            { "ppv_summerslam",    "SUMMERSLAM",                  "summerslam wm 2000|summerslam_98_wwe13|summerslam",                        "BIG 4 - KOTR Shot",          7, true,  20, true  },
            { "ppv_unforgiven",    "UNFORGIVEN",                  "unforgiven_98_wwe13|backlash|raw is war wm 2000",                          "Grudge Matches",             7, true,  24, false },
            { "ppv_no_mercy",      "NO MERCY",                    "no mercy|raw is war wm 2000",                                              "Title Showdowns",            7, true,  28, false },
            { "ppv_survivor",      "SURVIVOR SERIES",             "survivor series wm 2000|survivor_series_98_wwe13|survivor series",         "BIG 4 - 5v5 Survivor",       7, true,  32, true  },
            { "ppv_rock_bottom",   "ROCK BOTTOM",                 "rock_bottom_98_wwe13|armageddon|raw is war wm 2000",                       "Year-End Chaos",             7, true,  36, false },
            { "ppv_rumble",        "ROYAL RUMBLE",                "royal rumble wm 2000|royal_rumble_99_wwe13|royal rumble",                  "BIG 4 - 30-Man Rumble",      7, true,  40, true  },
            { "ppv_massacre",      "ST. VALENTINE'S MASSACRE",    "st_valentines_day_massacre_99_wwe13|no mercy|raw is war wm 2000",          "Last Stop to Mania",         7, true,  44, false },
            { "ppv_wrestlemania",  "WRESTLEMANIA 2000",           "wrestlemania wm 2000|wrestlemania_xv_wwe13|wrestlemania",                  "SEASON FINALE!",             7, true,  48, true  },
        };
    }
    if (id == "wcw") {
        // Abridged authentic WCW calendar: Monday Nitro weekly + the 5 WCW/nWo Revenge PPVs (20 weeks/year, zero WWF fallbacks).
        return {
            { "nitro",             "WCW MONDAY NITRO",            "monday nitro|wcw_monday_nitro_wwe12|wcw monday nitro (wt)",  "Where the Big Boys Play",    1, false, 0,  false },
            { "ppv_souled_out",    "SOULED OUT",                  "souled out|monday nitro",                                    "nWo New Year War",           7, true,  4,  false },
            { "ppv_superbrawl",    "SUPERBRAWL",                  "superbrawl|monday nitro",                                    "8-Man Contender Bracket",    7, true,  8,  true  },
            { "ppv_bash",          "BASH AT THE BEACH",           "bash at the beach|monday nitro",                             "5v5 WCW vs nWo War",         7, true,  12, true  },
            { "ppv_havoc",         "HALLOWEEN HAVOC",             "halloween havoc|monday nitro",                               "30-Man Starrcade Shot!",     7, true,  16, true  },
            { "ppv_starrcade",     "STARRCADE",                   "starrcade|wcw_starrcade_wwe12|monday nitro",                 "SEASON FINALE!",             7, true,  20, true  },
        };
    }
    if (id == "vpw") {
        return {
            { "vpw_series",        "VPW CHAMPIONSHIP SERIES",     "aki hall (vpw2)|budokan (vpw2)|nsw (vpw64)|raw is war",                    "Puroresu Tour Show",         1, false, 0,  false },
            { "vpw_special",       "VPW TV SPECIAL",              "dome road (vpw2)|aki hall (vpw2)|ewf (vpw64)|smackdown",                   "Broadcast Tour Card",        5, false, 0,  false },
            { "ppv_new_year",      "NEW YEAR GIANT SERIES",       "budokan (vpw2)|aki hall (vpw2)|nsw (vpw64)|raw is war",                    "New Year Opening Tour",      7, true,  4,  false },
            { "ppv_excite",        "EXCITE SERIES",               "aki hall (vpw2)|budokan (vpw2)|ewf (vpw64)|raw is war",                    "Title Contenders Clash",     7, true,  8,  false },
            { "ppv_carnival",      "CHAMPION CARNIVAL",           "budokan (vpw2)|dome road (vpw2)|wou (vpw64)|king of the ring",             "8-Man Spring Bracket",       7, true,  12, true  },
            { "ppv_spring_action", "SPRING ACTION SERIES",        "aki hall (vpw2)|budokan (vpw2)|daw (vpw64)|raw is war",                    "Rivalries Escalate",         7, true,  16, false },
            { "ppv_super_power",   "SUPER POWER SERIES",          "dome road (vpw2)|budokan (vpw2)|ilw (vpw64)|no mercy",                     "Budokan Title Defense",      7, true,  20, false },
            { "ppv_summer_action", "SUMMER ACTION SERIES",        "budokan (vpw2)|outdoor stadium (vpw2)|raw is war",                         "Mid-Year Triple Crown",      7, true,  24, false },
            { "ppv_stadium",       "OUTDOOR SUMMER FESTIVAL",     "outdoor stadium (vpw2)|budokan (vpw2)|summerslam",                         "BIG 4 - Stadium Classic",    7, true,  28, true  },
            { "ppv_allstar_war",   "ALL-STAR TAG WAR",            "budokan (vpw2)|outdoor stadium (vpw2)|survivor series",                    "5v5 Promotion Warfare",      7, true,  32, true  },
            { "ppv_oct_giant",     "OCTOBER GIANT SERIES",        "dome road (vpw2)|aki hall (vpw2)|armageddon",                              "Autumn Grudge Matches",      7, true,  36, false },
            { "ppv_grand_prix",    "WORLD GRAND PRIX RUMBLE",     "budokan (vpw2)|tokyo dome (vpw2)|royal rumble",                            "30-Man Dome Qualifier",      7, true,  40, true  },
            { "ppv_tag_league",    "REAL WORLD TAG LEAGUE",       "dome road (vpw2)|budokan (vpw2)|no mercy",                                 "Last Stop to Tokyo Dome",    7, true,  44, false },
            { "ppv_tokyo_dome",    "TOKYO DOME FINALE",           "tokyo dome (vpw2)|budokan (vpw2)|wrestlemania",                            "SEASON FINALE!",             7, true,  48, true  },
        };
    }
    // Default: "no_mercy" (WWF No Mercy)
    return {
        { "raw",               "RAW IS WAR",                  "raw is war|raw_is_war_98_wwe13|raw is war wm 2000",                        "Monday Night Flagship",      1, false, 0,  false },
        { "smackdown",         "SMACKDOWN!",                  "smackdown|smackdown_99_wwe13|sunday night heat",                           "Thursday Night Thunder",     5, false, 0,  false },
        { "ppv_backlash",      "BACKLASH",                    "backlash",                                                                 "Post-Mania Fallout",         7, true,  4,  false },
        { "ppv_judgment",      "JUDGMENT DAY",                "judgment_day_98_wwe13|over_the_edge_98_wwe13|no mercy",                    "No Rules, No Mercy",         7, true,  8,  false },
        { "ppv_kotr",          "KING OF THE RING",            "king of the ring|king_of_the_ring_98_wwe13|king of the ring wm 2000",      "8-Man Crown Bracket",        7, true,  12, true  },
        { "ppv_fully_loaded",  "FULLY LOADED",                "breakdown_98_wwe13|badd_blood_97_wwe13|raw is war",                        "Summer Contenders",          7, true,  16, false },
        { "ppv_summerslam",    "SUMMERSLAM",                  "summerslam|summerslam_98_wwe13|summerslam wm 2000",                        "BIG 4 - KOTR Shot",          7, true,  20, true  },
        { "ppv_unforgiven",    "UNFORGIVEN",                  "unforgiven_98_wwe13|smackdown|backlash",                                   "Grudge Matches",             7, true,  24, false },
        { "ppv_no_mercy",      "NO MERCY",                    "no mercy",                                                                 "Show No Mercy",              7, true,  28, false },
        { "ppv_survivor",      "SURVIVOR SERIES",             "survivor series|survivor_series_98_wwe13|survivor series wm 2000",         "BIG 4 - 5v5 Survivor",       7, true,  32, true  },
        { "ppv_armageddon",    "ARMAGEDDON",                  "armageddon|rock_bottom_98_wwe13",                                          "Year-End Chaos",             7, true,  36, false },
        { "ppv_rumble",        "ROYAL RUMBLE",                "royal rumble|royal_rumble_99_wwe13|royal rumble wm 2000",                  "BIG 4 - 30-Man Rumble",      7, true,  40, true  },
        { "ppv_no_way_out",    "NO WAY OUT",                  "st_valentines_day_massacre_99_wwe13|no mercy",                             "Last Stop to Mania",         7, true,  44, false },
        { "ppv_wrestlemania",  "WRESTLEMANIA",                "wrestlemania|wrestlemania_xv_wwe13|wrestlemania wm 2000",                  "SEASON FINALE!",             7, true,  48, true  },
    };
}

static const std::vector<std::string> kAttitudeCoreSids = {
    "steve_austin", "the_rock", "triple_h", "undertaker", "kane", "mankind",
    "kurt_angle", "chris_jericho", "eddie_guerrero", "edge", "christian",
    "jeff_hardy", "matt_hardy", "bubba_ray_dudley", "d_von_dudley",
    "rikishi", "x_pac", "road_dogg", "billy_gunn", "big_show",
    "ken_shamrock", "val_venis", "godfather", "hardcore_holly", "crash_holly",
    "al_snow", "steve_blackman", "test", "tazz", "dean_malenko",
    "perry_saturn", "scotty_2_hotty", "grand_master_sexay", "bradshaw", "faarooq",
    "d_lo_brown", "shawn_michaels", "cactus_jack", "vince_mcmahon", "shane_mcmahon",
    "chyna", "lita", "trish_stratus", "ivory", "jacqueline"
};

// Build a clean deduplicated live roster (400+ roster + CAWs) respecting family deduplication.
std::vector<std::string> build_live_roster(const std::string& player_sid, const std::string& preset) {
    std::vector<std::string> out;
    std::set<std::string> seen_sid;
    std::set<int32_t> seen_family;

    auto try_add = [&](const std::string& sid, bool force) {
        if (sid.empty() || seen_sid.count(sid)) return;
        const uint16_t id = arcade_wrestlers_id_for_sid(sid);
        if (id == 0 && !force) return;
        if (id != 0 && !force) {
            const uint32_t cls = arcade_wrestler_class_native(id);
            if (cls >= 3u) return;
            const int32_t fam = arcade_family_of_native(id);
            if (fam >= 0 && seen_family.count(fam)) return;
            if (fam >= 0) seen_family.insert(fam);
        } else if (id != 0) {
            const int32_t fam = arcade_family_of_native(id);
            if (fam >= 0) seen_family.insert(fam);
        }
        seen_sid.insert(sid);
        out.push_back(sid);
    };

    if (!player_sid.empty()) try_add(player_sid, true);
    for (const auto& s : kAttitudeCoreSids) try_add(s, false);

    const size_t cap = (preset == "all_stars") ? 96u : 52u;
    arcade_wrestlers_each_id([&](const std::string& sid, int id) {
        if (out.size() >= cap) return;
        const bool is_caw = (sid.rfind("caw_", 0) == 0) || (id >= 0x0A01 && id <= 0x0B12);
        if (preset == "all_stars" || is_caw) {
            try_add(sid, false);
        }
    });

    if (out.size() < 12u) {
        for (const auto& s : kAttitudeCoreSids) {
            if (seen_sid.insert(s).second) out.push_back(s);
            if (out.size() >= 24u) break;
        }
    }
    return out;
}

bool sid_in_vec(const std::vector<std::string>& v, const std::string& s) {
    return !s.empty() && std::find(v.begin(), v.end(), s) != v.end();
}

bool scaffold_syncs_global_belts(const SeasonUniverse& u) {
    const std::string sid = normalize_scaffold_id(u.config.scaffold_id);
    return sid == "no_mercy" || sid == "wm2000";
}

std::string current_champion_sid(const std::string& title_id, std::string* out_partner = nullptr) {
    if (out_partner) out_partner->clear();
    const auto& u = native::universe();
    auto cit = u.career_titles.find(title_id);
    if (cit != u.career_titles.end() && !cit->second.holder_sid.empty()) {
        if (out_partner) *out_partner = cit->second.partner_sid;
        return cit->second.holder_sid;
    }
    const auto& st = native::save_store();
    for (const auto& tl : st.titles) {
        if (tl.id == title_id) {
            if (!tl.reigns.empty() && tl.reigns[0].active) {
                if (out_partner) *out_partner = tl.reigns[0].partner_id;
                return tl.reigns[0].holder_id;
            }
            break;
        }
    }
    return {};
}

bool player_holds_title(const std::string& player_sid, const std::string& title_id) {
    if (player_sid.empty() || title_id.empty()) return false;
    std::string partner;
    const std::string champ = current_champion_sid(title_id, &partner);
    return champ == player_sid || (!partner.empty() && partner == player_sid);
}

std::string pick_blowoff_stip(uint32_t seed, const std::string& title_id) {
    if (title_id == "hardcore") return (seed & 1u) ? "backstage_parking" : "falls_anywhere";
    if (title_id == "tag") return "ladder";
    if (title_id == "world") {
        static constexpr const char* kWorldStips[] = { "cage", "no_dq", "first_blood", "ironman", "ladder" };
        return kWorldStips[seed % 5u];
    }
    static constexpr const char* kMidStips[] = { "no_dq", "cage", "ladder", "falls_anywhere", "first_blood", "backstage_boiler" };
    return kMidStips[seed % 6u];
}

// ---- JSON Serialization ----

json config_to_json(const CareerConfig& cfg) {
    json ea = json::object();
    for (const auto& kv : cfg.event_arenas) {
        if (!kv.second.empty()) ea[kv.first] = kv.second;
    }
    return json{
        { "scaffold_id", normalize_scaffold_id(cfg.scaffold_id) },
        { "all_groups", cfg.all_groups },
        { "selected_groups", cfg.selected_groups },
        { "custom_roster_active", cfg.custom_roster_active },
        { "custom_roster_sids", cfg.custom_roster_sids },
        { "event_arenas", ea },
    };
}

CareerConfig config_from_json(const json& j) {
    CareerConfig cfg;
    if (!j.is_object()) return cfg;
    cfg.scaffold_id = normalize_scaffold_id(j.value("scaffold_id", "no_mercy"));
    cfg.all_groups = j.value("all_groups", false);
    cfg.custom_roster_active = j.value("custom_roster_active", false);
    if (j.contains("selected_groups") && j["selected_groups"].is_array()) {
        for (const auto& s : j["selected_groups"]) if (s.is_string()) cfg.selected_groups.push_back(s.get<std::string>());
    }
    if (j.contains("custom_roster_sids") && j["custom_roster_sids"].is_array()) {
        for (const auto& s : j["custom_roster_sids"]) if (s.is_string()) cfg.custom_roster_sids.push_back(s.get<std::string>());
    }
    if (j.contains("event_arenas") && j["event_arenas"].is_object()) {
        for (auto it = j["event_arenas"].begin(); it != j["event_arenas"].end(); ++it) {
            if (it.value().is_string() && !it.value().get<std::string>().empty()) {
                cfg.event_arenas[it.key()] = it.value().get<std::string>();
            }
        }
    }
    return cfg;
}

json career_titles_to_json(const std::map<std::string, CareerTitleState>& m) {
    json out = json::object();
    for (const auto& kv : m) {
        out[kv.first] = json{
            { "holder_sid", kv.second.holder_sid },
            { "partner_sid", kv.second.partner_sid },
            { "days", kv.second.days },
            { "defenses", kv.second.defenses },
        };
    }
    return out;
}

std::map<std::string, CareerTitleState> career_titles_from_json(const json& j) {
    std::map<std::string, CareerTitleState> out;
    if (!j.is_object()) return out;
    for (auto it = j.begin(); it != j.end(); ++it) {
        if (!it.value().is_object()) continue;
        CareerTitleState ts;
        ts.holder_sid = it.value().value("holder_sid", "");
        ts.partner_sid = it.value().value("partner_sid", "");
        ts.days = it.value().value("days", 1);
        ts.defenses = it.value().value("defenses", 0);
        if (!ts.holder_sid.empty()) out[it.key()] = std::move(ts);
    }
    return out;
}

json show_to_json(const BrandShow& b) {
    return json{
        { "id", b.id }, { "name", b.name }, { "arena_id", b.arena_id },
        { "day_of_week", b.day_of_week }, { "is_ppv", b.is_ppv }, { "ppv_week", b.ppv_week },
        { "roster_sids", b.roster_sids }, { "title_ids", b.title_ids },
    };
}

BrandShow show_from_json(const json& j) {
    BrandShow b;
    if (!j.is_object()) return b;
    b.id          = j.value("id", "");
    b.name        = j.value("name", b.id);
    b.arena_id    = j.value("arena_id", "raw is war");
    b.day_of_week = j.value("day_of_week", 1);
    b.is_ppv      = j.value("is_ppv", false);
    b.ppv_week    = j.value("ppv_week", 0);
    if (j.contains("roster_sids") && j["roster_sids"].is_array())
        for (const auto& s : j["roster_sids"]) if (s.is_string()) b.roster_sids.push_back(s.get<std::string>());
    if (j.contains("title_ids") && j["title_ids"].is_array())
        for (const auto& s : j["title_ids"]) if (s.is_string()) b.title_ids.push_back(s.get<std::string>());
    return b;
}

json faction_to_json(const Faction& f) {
    return json{ { "id", f.id }, { "name", f.name }, { "leader_sid", f.leader_sid },
                 { "alignment", f.alignment }, { "member_sids", f.member_sids } };
}

Faction faction_from_json(const json& j) {
    Faction f;
    if (!j.is_object()) return f;
    f.id = j.value("id", ""); f.name = j.value("name", f.id);
    f.leader_sid = j.value("leader_sid", ""); f.alignment = j.value("alignment", "heel");
    if (j.contains("member_sids") && j["member_sids"].is_array())
        for (const auto& s : j["member_sids"]) if (s.is_string()) f.member_sids.push_back(s.get<std::string>());
    return f;
}

json rivalry_to_json(const Rivalry& r) {
    return json{
        { "id", r.id }, { "side_a_sids", r.side_a_sids }, { "side_b_sids", r.side_b_sids },
        { "intensity", r.intensity }, { "weeks_remaining", r.weeks_remaining },
        { "title_id", r.title_id }, { "blowoff_stip", r.blowoff_stip },
        { "reason", r.reason }, { "active", r.active },
    };
}

Rivalry rivalry_from_json(const json& j) {
    Rivalry r;
    if (!j.is_object()) return r;
    r.id              = j.value("id", "");
    r.intensity       = j.value("intensity", 30);
    r.weeks_remaining = j.value("weeks_remaining", 4);
    r.title_id        = j.value("title_id", "");
    r.blowoff_stip    = j.value("blowoff_stip", "no_dq");
    r.reason          = j.value("reason", "Personal Grudge");
    r.active          = j.value("active", true);
    if (j.contains("side_a_sids") && j["side_a_sids"].is_array())
        for (const auto& s : j["side_a_sids"]) if (s.is_string()) r.side_a_sids.push_back(s.get<std::string>());
    if (j.contains("side_b_sids") && j["side_b_sids"].is_array())
        for (const auto& s : j["side_b_sids"]) if (s.is_string()) r.side_b_sids.push_back(s.get<std::string>());
    return r;
}

json match_to_json(const ScheduledMatch& m) {
    return json{
        { "match_id", m.match_id }, { "match_type", m.match_type }, { "arena_id", m.arena_id },
        { "title_id", m.title_id }, { "rivalry_id", m.rivalry_id }, { "stipulation", m.stipulation },
        { "promo_kind", m.promo_kind }, { "promo_candidates", m.promo_candidates },
        { "story_tag", m.story_tag }, { "runin_sid", m.runin_sid },
        { "team_a_sids", m.team_a_sids }, { "team_b_sids", m.team_b_sids }, { "extra_sids", m.extra_sids },
        { "is_main_event", m.is_main_event }, { "involves_player", m.involves_player },
        { "completed", m.completed }, { "is_draw", m.is_draw },
        { "winner_sids", m.winner_sids }, { "loser_sids", m.loser_sids },
        { "finish_method", m.finish_method }, { "rating", m.rating },
    };
}

ScheduledMatch match_from_json(const json& j) {
    ScheduledMatch m;
    if (!j.is_object()) return m;
    m.match_id        = j.value("match_id", "");
    m.match_type      = j.value("match_type", "single");
    m.arena_id        = j.value("arena_id", "raw is war");
    m.title_id        = j.value("title_id", "");
    m.rivalry_id      = j.value("rivalry_id", "");
    m.stipulation     = j.value("stipulation", "");
    m.promo_kind      = j.value("promo_kind", "");
    m.story_tag       = j.value("story_tag", "");
    m.runin_sid       = j.value("runin_sid", "");
    m.is_main_event   = j.value("is_main_event", false);
    m.involves_player = j.value("involves_player", false);
    m.completed       = j.value("completed", false);
    m.is_draw         = j.value("is_draw", false);
    m.finish_method   = j.value("finish_method", "");
    m.rating          = j.value("rating", 0);
    auto rd_arr = [&](const char* k, std::vector<std::string>& dst) {
        if (j.contains(k) && j[k].is_array())
            for (const auto& s : j[k]) if (s.is_string()) dst.push_back(s.get<std::string>());
    };
    rd_arr("team_a_sids", m.team_a_sids);
    rd_arr("team_b_sids", m.team_b_sids);
    rd_arr("extra_sids", m.extra_sids);
    rd_arr("promo_candidates", m.promo_candidates);
    rd_arr("winner_sids", m.winner_sids);
    rd_arr("loser_sids", m.loser_sids);
    return m;
}

json card_to_json(const ShowCard& c) {
    json ms = json::array();
    for (const auto& m : c.matches) ms.push_back(match_to_json(m));
    return json{
        { "year", c.year }, { "week", c.week }, { "show_id", c.show_id },
        { "show_name", c.show_name }, { "arena_id", c.arena_id },
        { "is_ppv", c.is_ppv }, { "opening_played", c.opening_played },
        { "completed", c.completed }, { "matches", ms },
    };
}

ShowCard card_from_json(const json& j) {
    ShowCard c;
    if (!j.is_object()) return c;
    c.year = j.value("year", 1); c.week = j.value("week", 1);
    c.show_id = j.value("show_id", ""); c.show_name = j.value("show_name", "");
    c.arena_id = j.value("arena_id", "raw is war"); c.is_ppv = j.value("is_ppv", false);
    c.opening_played = j.value("opening_played", false);
    c.completed = j.value("completed", false);
    if (j.contains("matches") && j["matches"].is_array())
        for (const auto& mj : j["matches"]) c.matches.push_back(match_from_json(mj));
    return c;
}

json player_to_json(const CareerPlayer& p) {
    return json{
        { "active", p.active }, { "sid", p.sid }, { "costume", p.costume },
        { "alignment", p.alignment }, { "target_title", p.target_title },
        { "partner_sid", p.partner_sid }, { "partner_chemistry", p.partner_chemistry },
        { "condition", p.condition }, { "kotr_wins", p.kotr_wins },
        { "rumble_wins", p.rumble_wins }, { "wm_main_events", p.wm_main_events },
        { "ppv_wins", p.ppv_wins }, { "kotr_winner_sid", p.kotr_winner_sid },
        { "rumble_winner_sid", p.rumble_winner_sid },
        { "action_used_week", p.action_used_week }, { "action_used_year", p.action_used_year },
        { "last_rival_sid", p.last_rival_sid },
        { "last_recap", p.last_recap },
        { "squad_sids", p.squad_sids },
        { "enemy_squad_sids", p.enemy_squad_sids },
        { "rumble_entry_slot", p.rumble_entry_slot },
        { "rumble_qualified", p.rumble_qualified },
        { "kotr_qualified", p.kotr_qualified },
        { "finale_stip", p.finale_stip },
        { "active_arc_id", p.active_arc_id },
    };
}

CareerPlayer player_from_json(const json& j) {
    CareerPlayer p;
    if (!j.is_object()) return p;
    p.active            = j.value("active", false);
    p.sid               = j.value("sid", "");
    p.costume           = j.value("costume", 0);
    p.alignment         = j.value("alignment", "face");
    p.target_title      = j.value("target_title", "european");
    p.partner_sid       = j.value("partner_sid", "");
    p.partner_chemistry = j.value("partner_chemistry", 0);
    p.condition         = j.value("condition", 100);
    p.kotr_wins         = j.value("kotr_wins", 0);
    p.rumble_wins       = j.value("rumble_wins", 0);
    p.wm_main_events    = j.value("wm_main_events", 0);
    p.ppv_wins          = j.value("ppv_wins", 0);
    p.kotr_winner_sid   = j.value("kotr_winner_sid", "");
    p.rumble_winner_sid = j.value("rumble_winner_sid", "");
    p.action_used_week  = j.value("action_used_week", 0);
    p.action_used_year  = j.value("action_used_year", 0);
    p.last_rival_sid    = j.value("last_rival_sid", "");
    p.last_recap        = j.value("last_recap", "");
    p.rumble_entry_slot = j.value("rumble_entry_slot", 0);
    p.rumble_qualified  = j.value("rumble_qualified", false);
    p.kotr_qualified    = j.value("kotr_qualified", false);
    p.finale_stip       = j.value("finale_stip", "");
    p.active_arc_id     = j.value("active_arc_id", "");
    if (j.contains("squad_sids") && j["squad_sids"].is_array())
        for (const auto& s : j["squad_sids"]) if (s.is_string()) p.squad_sids.push_back(s.get<std::string>());
    if (j.contains("enemy_squad_sids") && j["enemy_squad_sids"].is_array())
        for (const auto& s : j["enemy_squad_sids"]) if (s.is_string()) p.enemy_squad_sids.push_back(s.get<std::string>());
    return p;
}

json kotr_to_json(const KotrBracket& k) {
    return json{
        { "active", k.active }, { "year", k.year }, { "round", k.round },
        { "qf_sids", k.qf_sids }, { "sf_sids", k.sf_sids },
        { "final_sids", k.final_sids }, { "champion_sid", k.champion_sid },
    };
}

KotrBracket kotr_from_json(const json& j) {
    KotrBracket k;
    if (!j.is_object()) return k;
    k.active = j.value("active", false); k.year = j.value("year", 1);
    k.round = j.value("round", 0); k.champion_sid = j.value("champion_sid", "");
    auto rd = [&](const char* key, std::vector<std::string>& dst) {
        if (j.contains(key) && j[key].is_array())
            for (const auto& s : j[key]) if (s.is_string()) dst.push_back(s.get<std::string>());
    };
    rd("qf_sids", k.qf_sids); rd("sf_sids", k.sf_sids); rd("final_sids", k.final_sids);
    return k;
}

json news_to_json(const NewsItem& n) {
    return json{ { "year", n.year }, { "week", n.week }, { "category", n.category },
                 { "headline", n.headline }, { "detail", n.detail } };
}

NewsItem news_from_json(const json& j) {
    NewsItem n;
    if (!j.is_object()) return n;
    n.year = j.value("year", 1); n.week = j.value("week", 1);
    n.category = j.value("category", "NEWS");
    n.headline = j.value("headline", ""); n.detail = j.value("detail", "");
    return n;
}

std::vector<const BrandShow*> shows_for_week(const SeasonUniverse& u, int week) {
    std::vector<const BrandShow*> list;
    const bool is_ppv_week = ((week % 4) == 0);
    for (const auto& s : u.shows) {
        if (!s.is_ppv) {
            // On PPV week (Week 4 of month), keep Monday RAW IS WAR (Go-Home Show) and replace Sun Heat with the PPV!
            if (is_ppv_week && s.day_of_week >= 5) continue;
            list.push_back(&s);
        }
    }
    for (const auto& s : u.shows) {
        if (s.is_ppv && s.ppv_week == week) list.push_back(&s);
    }
    return list;
}

void seed_default_champions_if_vacant(const std::vector<std::string>& roster) {
    struct SeedBelt { const char* id; const char* h; const char* p; };
    static constexpr SeedBelt kSeed[7] = {
        { "world",      "triple_h",         "" },
        { "tag",        "edge",             "christian" },
        { "ic",         "chris_jericho",    "" },
        { "european",   "kurt_angle",       "" },
        { "hardcore",   "hardcore_holly",   "" },
        { "lightheavy", "dean_malenko",     "" },
        { "womens",     "chyna",            "" },
    };
    for (int idx = 0; idx < 7; idx++) {
        const auto& sb = kSeed[idx];
        if (!current_champion_sid(sb.id).empty()) continue;
        std::string holder = sb.h;
        std::string partner = sb.p;
        uint8_t hcos = 0u, pcos = 0u;
        uint16_t hid = 0u, pid = 0u;
        std::string tc_h, tc_p;
        if (arcade_defaults_title_native(idx, &hid, &hcos, &pid, &pcos, &tc_h, &tc_p) && !tc_h.empty()) {
            holder = tc_h;
            partner = tc_p;
        }
        if (arcade_wrestlers_id_for_sid(holder) == 0 && !roster.empty()) holder = roster[0];
        if (!partner.empty() && arcade_wrestlers_id_for_sid(partner) == 0 && roster.size() > 1) partner = roster[1];
        native::save_store_record_title_change(sb.id, holder, hcos, partner, pcos, 1, 1);
    }
}

bool is_female_wrestler_id(uint16_t id) {
    if (id == 0u) return false;
    const uint8_t grp = static_cast<uint8_t>((id >> 8) & 0xFFu);
    if (grp == 7u || grp == 8u) return true; // Stock WWF No Mercy women (Chyna, Lita, Trish, Jacqueline, Ivory, etc.)
    return native::roster_class(id) == 2;
}

bool is_lightheavy_eligible_id(uint16_t id) {
    if (id == 0u) return true;
    if (is_female_wrestler_id(id)) return false;
    const int wt = native::roster_wrestler_weight_lbs(id);
    return (wt <= 0 || wt <= 225);
}

void init_kotr_bracket(SeasonUniverse& u, const std::vector<std::string>& roster) {
    u.kotr = KotrBracket{};
    u.kotr.active = true;
    u.kotr.year = u.year;
    u.kotr.round = 0;
    std::set<std::string> picked;
    const bool player_is_female = u.player.active && is_female_wrestler_id(arcade_wrestlers_id_for_sid(u.player.sid));
    if (u.player.active && !u.player.sid.empty()) {
        u.kotr.qf_sids.push_back(u.player.sid);
        picked.insert(u.player.sid);
    }
    const auto ranks = native::universe_power_rankings("", 32u);
    for (const auto& r : ranks) {
        if (u.kotr.qf_sids.size() >= 8u) break;
        const uint16_t id = arcade_wrestlers_id_for_sid(r.wrestler_sid);
        if (!player_is_female && is_female_wrestler_id(id)) continue;
        if (picked.insert(r.wrestler_sid).second) u.kotr.qf_sids.push_back(r.wrestler_sid);
    }
    for (const auto& s : roster) {
        if (u.kotr.qf_sids.size() >= 8u) break;
        const uint16_t id = arcade_wrestlers_id_for_sid(s);
        if (!player_is_female && is_female_wrestler_id(id)) continue;
        if (picked.insert(s).second) u.kotr.qf_sids.push_back(s);
    }
    for (const auto& s : roster) {
        if (u.kotr.qf_sids.size() >= 8u) break;
        if (picked.insert(s).second) u.kotr.qf_sids.push_back(s);
    }
}

void seed_career_titles_for_scaffold(SeasonUniverse& u, const std::vector<std::string>& roster) {
    u.career_titles.clear();
    const std::string sc = normalize_scaffold_id(u.config.scaffold_id);
    const bool use_global = scaffold_syncs_global_belts(u);
    static constexpr const char* kIds[7] = { "world", "tag", "ic", "european", "hardcore", "lightheavy", "womens" };

    // Preferred authentic title-holder candidates per scaffolding (chosen only if present on active roster!)
    static const std::map<std::string, std::vector<std::string>> kWcwPrefs = {
        { "world",      { "goldberg", "hollywood_hogan", "sting", "kevin_nash", "diamond_dallas_page" } },
        { "tag",        { "scott_hall", "kevin_nash", "rick_steiner", "scott_steiner", "booker_t" } },
        { "ic",         { "diamond_dallas_page", "bret_hart", "lex_luger", "scott_steiner", "raven" } },
        { "european",   { "booker_t", "chris_benoit", "fit_finley", "scott_norton", "kanyon" } },
        { "hardcore",   { "raven", "saturn", "brian_adams", "meng", "barbarian" } },
        { "lightheavy", { "chris_jericho", "rey_mysterio_jr", "ultimo_dragon", "juventud_guerrera", "kidman", "dean_malenko" } },
        { "womens",     { "kimberly", "elizabeth", "chyna", "lita" } },
    };
    static const std::map<std::string, std::vector<std::string>> kVpwPrefs = {
        { "world",      { "mitsuharu_misawa_vpw2", "kenta_kobashi_vpw2", "toshiaki_kawada_vpw2", "stan_hansen_vpw2", "vader_vpw2" } },
        { "tag",        { "kenta_kobashi_vpw2", "jun_akiyama_vpw2", "toshiaki_kawada_vpw2", "akira_taue_vpw2" } },
        { "ic",         { "keiji_mutoh_vpw2", "shinya_hashimoto_vpw2", "masahiro_chono_vpw2", "kensuke_sasaki_vpw2" } },
        { "european",   { "jun_akiyama_vpw2", "yoshihiro_takayama_vpw2", "takao_omori_vpw2", "gary_albright_vpw2" } },
        { "hardcore",   { "kazushi_sakuraba_vpw2", "nobuhiko_takada_vpw2", "bas_rutten_vpw2", "hayabusa_vpw2" } },
        { "lightheavy", { "jushin_liger_vpw2", "ultimo_dragon_vpw2", "the_great_sasuke_vpw2", "yoshinobu_kanemaru_vpw2" } },
        { "womens",     { "yoshinari_ogawa_vpw2", "masahito_kakihara_vpw2" } },
    };

    std::set<std::string> used;
    auto pick_from_roster = [&](const std::string& belt_id, bool allow_used) -> std::string {
        const auto* prefs = (sc == "wcw") ? &kWcwPrefs : (sc == "vpw" ? &kVpwPrefs : nullptr);
        if (prefs) {
            auto pit = prefs->find(belt_id);
            if (pit != prefs->end()) {
                for (const auto& cand : pit->second) {
                    if (sid_in_vec(roster, cand) && (allow_used || !used.count(cand))) return cand;
                }
            }
        }
        // Prefer division-eligible wrestlers for Women's and Light Heavyweight titles
        if (belt_id == "womens") {
            for (const auto& s : roster) {
                const uint16_t id = arcade_wrestlers_id_for_sid(s);
                if (is_female_wrestler_id(id) && (allow_used || !used.count(s))) return s;
            }
        } else if (belt_id == "lightheavy") {
            for (const auto& s : roster) {
                const uint16_t id = arcade_wrestlers_id_for_sid(s);
                if (s != u.player.sid && is_lightheavy_eligible_id(id) && (allow_used || !used.count(s))) return s;
            }
        } else {
            for (const auto& s : roster) {
                const uint16_t id = arcade_wrestlers_id_for_sid(s);
                if (s != u.player.sid && !is_female_wrestler_id(id) && (allow_used || !used.count(s))) return s;
            }
        }
        for (const auto& s : roster) {
            if (s != u.player.sid && (allow_used || !used.count(s))) return s;
        }
        return !roster.empty() ? roster[0] : "";
    };

    for (int i = 0; i < 7; i++) {
        const std::string bid = kIds[i];
        CareerTitleState ts;
        if (use_global) {
            for (const auto& tl : native::save_store().titles) {
                if (tl.id == bid && !tl.reigns.empty() && tl.reigns[0].active) {
                    if (roster.empty() || sid_in_vec(roster, tl.reigns[0].holder_id)) {
                        ts.holder_sid = tl.reigns[0].holder_id;
                        ts.partner_sid = tl.reigns[0].partner_id;
                        ts.days = std::max(1, tl.reigns[0].days);
                        ts.defenses = tl.reigns[0].defenses;
                    }
                    break;
                }
            }
        }
        if (ts.holder_sid.empty()) {
            ts.holder_sid = pick_from_roster(bid, false);
            if (ts.holder_sid.empty()) ts.holder_sid = pick_from_roster(bid, true);
        }
        if (!ts.holder_sid.empty()) used.insert(ts.holder_sid);
        if (bid == "tag" && ts.partner_sid.empty()) {
            ts.partner_sid = pick_from_roster("tag", false);
            if (ts.partner_sid == ts.holder_sid) ts.partner_sid.clear();
            if (!ts.partner_sid.empty()) used.insert(ts.partner_sid);
        }
        if (!ts.holder_sid.empty()) {
            u.career_titles[bid] = std::move(ts);
        }
    }
}

void seed_factions_for_scaffold(SeasonUniverse& u, const std::vector<std::string>& roster) {
    u.factions.clear();
    auto try_add_faction = [&](const std::string& id, const std::string& name, const std::string& align,
                               const std::vector<std::string>& members) {
        std::vector<std::string> present;
        for (const auto& m : members) {
            if (sid_in_vec(roster, m)) present.push_back(m);
        }
        if (present.size() >= 2u) {
            u.factions.push_back({ id, name, present[0], align, present });
        }
    };
    const std::string sc = normalize_scaffold_id(u.config.scaffold_id);
    if (sc == "wcw") {
        try_add_faction("nwo_hollywood", "nWo Hollywood", "heel",
                        { "hollywood_hogan", "scott_hall", "the_giant", "scott_steiner", "scott_norton", "buff_bagwell", "brian_adams" });
        try_add_faction("nwo_wolfpac", "nWo Wolfpac", "face",
                        { "kevin_nash", "sting", "lex_luger", "macho_man", "konnan", "curt_hennig" });
        try_add_faction("flock", "Raven's Flock", "heel",
                        { "raven", "saturn", "kidman", "lodi", "reese", "riggs", "sick_boy", "kanyon" });
        try_add_faction("steiners", "The Steiner Brothers", "face", { "rick_steiner", "scott_steiner" });
        try_add_faction("harlem_heat", "Harlem Heat", "face", { "booker_t", "stevie_ray" });
    } else if (sc == "vpw") {
        try_add_faction("pillars", "Four Pillars of Heaven", "face",
                        { "mitsuharu_misawa_vpw2", "kenta_kobashi_vpw2", "toshiaki_kawada_vpw2", "akira_taue_vpw2", "jun_akiyama_vpw2" });
        try_add_faction("nwo_japan", "nWo Japan / Team 2000", "heel",
                        { "masahiro_chono_vpw2", "keiji_mutoh_vpw2", "hiroshi_tengan_vpw2", "satoshi_kojima_vpw2" });
        try_add_faction("uwfi", "Shoot Style Alliance", "tweener",
                        { "nobuhiko_takada_vpw2", "kazushi_sakuraba_vpw2", "kiyoshi_tamura_vpw2", "bas_rutten_vpw2" });
    } else {
        try_add_faction("dx", "D-Generation X", "heel", { "triple_h", "x_pac", "road_dogg", "billy_gunn" });
        try_add_faction("corporation", "The Corporation", "heel", { "vince_mcmahon", "the_rock", "big_show", "ken_shamrock" });
        try_add_faction("brothers", "Brothers of Destruction", "face", { "undertaker", "kane" });
        try_add_faction("hardyz", "The Hardy Boyz", "face", { "matt_hardy", "jeff_hardy" });
        try_add_faction("ec", "Edge & Christian", "heel", { "edge", "christian" });
    }
}

void populate_calendar_for_config(SeasonUniverse& u, const std::vector<std::string>& roster) {
    u.shows.clear();
    const auto evs = scaffold_events_for(u.config.scaffold_id);
    for (const auto& ev : evs) {
        std::string arena = ev.default_arena_spec;
        auto oit = u.config.event_arenas.find(ev.id);
        if (oit != u.config.event_arenas.end() && !oit->second.empty()) {
            arena = oit->second;
        }
        std::vector<std::string> titles = ev.is_ppv
            ? std::vector<std::string>{ "world", "ic", "tag", "european", "hardcore", "lightheavy", "womens" }
            : (ev.day_of_week <= 2
                ? std::vector<std::string>{ "world", "ic", "tag", "hardcore", "womens" }
                : std::vector<std::string>{ "european", "lightheavy", "hardcore", "tag", "ic" });
        u.shows.push_back({ ev.id, ev.name, arena, ev.day_of_week, ev.is_ppv, ev.ppv_week, roster, std::move(titles) });
    }
}

}  // namespace

namespace native {

SeasonUniverse& universe() {
    static SeasonUniverse g_uni;
    return g_uni;
}

std::vector<CareerScaffoldInfo> universe_list_scaffolds() {
    return {
        scaffold_info_for("no_mercy"),
        scaffold_info_for("wm2000"),
        scaffold_info_for("wcw"),
        scaffold_info_for("vpw"),
    };
}

CareerScaffoldInfo universe_scaffold_info(const std::string& scaffold_id) {
    const std::string id = scaffold_id.empty() ? universe().config.scaffold_id : scaffold_id;
    return scaffold_info_for(id);
}

std::vector<ScaffoldEventDef> universe_scaffold_events(const std::string& scaffold_id) {
    const std::string id = scaffold_id.empty() ? universe().config.scaffold_id : scaffold_id;
    return scaffold_events_for(id);
}

std::string universe_default_group_for_scaffold(const std::string& scaffold_id) {
    const std::string sc = normalize_scaffold_id(scaffold_id);
    const auto groups = roster_career_groups();
    auto find_matching = [&](const std::vector<std::string>& needles) -> std::string {
        for (const auto& needle : needles) {
            const std::string nu = to_upper_copy(needle);
            for (const auto& g : groups) {
                if (to_upper_copy(g.name) == nu) return g.name;
            }
            for (const auto& g : groups) {
                if (to_upper_copy(g.name).find(nu) != std::string::npos) return g.name;
            }
        }
        return {};
    };
    std::string hit;
    if (sc == "wcw")         hit = find_matching({ "WCW/NWO REVENGE", "REVENGE", "WCW/NWO WORLD TOUR", "WORLD TOUR" });
    else if (sc == "vpw")    hit = find_matching({ "VPW 2", "VPW2", "VPW 64", "VPW64" });
    else if (sc == "wm2000") hit = find_matching({ "WRESTLEMANIA 2000", "WM 2000", "WM2000" });
    else                     hit = find_matching({ "WWF NO MERCY", "NO MERCY" });
    if (!hit.empty()) return hit;
    return !groups.empty() ? groups[0].name : scaffold_info_for(sc).default_group;
}

std::vector<std::string> universe_resolve_roster_for_config(const CareerConfig& cfg,
                                                            const std::string& player_sid) {
    std::vector<std::string> out;
    std::set<std::string> seen_sid;
    std::set<int32_t> seen_family;

    auto try_add = [&](const std::string& raw_sid, bool force, bool dedup_family) {
        const std::string sid = to_lower_copy(raw_sid);
        if (sid.empty() || seen_sid.count(sid)) return;
        const uint16_t id = arcade_wrestlers_id_for_sid(sid);
        if (id == 0 && !force) return;
        if (id != 0 && !force) {
            if (arcade_wrestler_class_native(id) >= 3u) return;
            if (dedup_family) {
                const int32_t fam = arcade_family_of_native(id);
                if (fam >= 0 && seen_family.count(fam)) return;
                if (fam >= 0) seen_family.insert(fam);
            }
        } else if (id != 0 && dedup_family) {
            const int32_t fam = arcade_family_of_native(id);
            if (fam >= 0) seen_family.insert(fam);
        }
        seen_sid.insert(sid);
        out.push_back(sid);
    };

    if (!player_sid.empty()) try_add(player_sid, true, !cfg.custom_roster_active);

    if (cfg.custom_roster_active && !cfg.custom_roster_sids.empty()) {
        for (const auto& s : cfg.custom_roster_sids) {
            try_add(s, false, false);
        }
    } else {
        const auto groups = roster_career_groups();
        std::set<std::string> want_upper;
        if (cfg.all_groups) {
            for (const auto& g : groups) want_upper.insert(to_upper_copy(g.name));
        } else {
            for (const auto& sn : cfg.selected_groups) want_upper.insert(to_upper_copy(sn));
            if (want_upper.empty()) {
                want_upper.insert(to_upper_copy(universe_default_group_for_scaffold(cfg.scaffold_id)));
            }
        }
        const bool multi_group = cfg.all_groups || want_upper.size() > 1u;
        for (const auto& g : groups) {
            if (!want_upper.count(to_upper_copy(g.name))) continue;
            for (const auto& sid : g.sids) {
                try_add(sid, false, multi_group);
            }
        }
    }

    if (out.size() < 8u) {
        const auto fallback = build_live_roster(player_sid, "no_mercy");
        for (const auto& s : fallback) {
            try_add(s, false, true);
            if (out.size() >= 16u) break;
        }
    }
    return out;
}

std::vector<ArenaOption> universe_list_available_arenas() {
    std::vector<ArenaOption> out;
    for (int32_t i = 0; i < 23; i++) {
        if (!arcade_choice_there_native(i)) continue;
        const int32_t cat = std::clamp(arcade_choice_game_native(i), 0, 8);
        ArenaOption ao;
        ao.choice_idx = i;
        ao.game_cat = cat;
        ao.id_key = to_lower_copy(kBuiltinArenaNames[i]);
        ao.display_name = kBuiltinArenaNames[i];
        ao.category_name = kArenaCatNames[cat];
        out.push_back(std::move(ao));
    }
    arcade_arenas_each_name(23, [&](const std::string& nm, int idx) {
        if (!arcade_choice_there_native(idx)) return;
        const int32_t cat = std::clamp(arcade_choice_game_native(idx), 0, 8);
        ArenaOption ao;
        ao.choice_idx = idx;
        ao.game_cat = cat;
        ao.id_key = to_lower_copy(nm);
        ao.display_name = to_upper_copy(nm);
        ao.category_name = kArenaCatNames[cat];
        out.push_back(std::move(ao));
    });
    return out;
}

std::string universe_arena_display_name(const std::string& arena_spec) {
    const int32_t idx = universe_resolve_arena_choice(arena_spec);
    if (idx >= 0 && idx < 23) return kBuiltinArenaNames[idx];
    std::string found;
    arcade_arenas_each_name(23, [&](const std::string& nm, int i) {
        if (i == idx) found = to_upper_copy(nm);
    });
    if (!found.empty()) return found;
    return "RAW IS WAR";
}

bool universe_get_title_holder(const std::string& title_id,
                               std::string& holder_sid,
                               std::string& partner_sid,
                               int& days,
                               int& defenses) {
    holder_sid.clear();
    partner_sid.clear();
    days = 0;
    defenses = 0;
    const auto& u = universe();
    auto cit = u.career_titles.find(title_id);
    if (cit != u.career_titles.end() && !cit->second.holder_sid.empty()) {
        holder_sid = cit->second.holder_sid;
        partner_sid = cit->second.partner_sid;
        days = cit->second.days;
        defenses = cit->second.defenses;
        return true;
    }
    const auto& st = save_store();
    for (const auto& tl : st.titles) {
        if (tl.id == title_id && !tl.reigns.empty() && tl.reigns[0].active) {
            holder_sid = tl.reigns[0].holder_id;
            partner_sid = tl.reigns[0].partner_id;
            days = tl.reigns[0].days;
            defenses = tl.reigns[0].defenses;
            return true;
        }
    }
    return false;
}

int universe_weeks_per_year(const std::string& scaffold_id) {
    const std::string id = scaffold_id.empty() ? universe().config.scaffold_id : scaffold_id;
    return std::max(4, scaffold_info_for(id).weeks_per_year);
}

const char* universe_month_name_for(const std::string& scaffold_id, int week) {
    const std::string sc = normalize_scaffold_id(scaffold_id);
    const auto info = scaffold_info_for(sc);
    const int w = std::clamp(week, 1, std::max(4, info.weeks_per_year));
    const int m = (w - 1) / 4;
    if (sc == "wcw") {
        // Authentic calendar months for the 5 WCW PPVs: Souled Out, SuperBrawl, Bash at the Beach, Halloween Havoc, Starrcade.
        static constexpr int kWcwMonths[5] = { 0, 1, 6, 9, 11 };
        return kCalendarMonths[kWcwMonths[std::clamp(m, 0, 4)]];
    }
    return kCalendarMonths[(info.start_month + std::clamp(m, 0, 11)) % 12];
}

const char* universe_month_name(int week) {
    return universe_month_name_for(universe().config.scaffold_id, week);
}

int universe_month_index(int week) {
    const int w = std::clamp(week, 1, universe_weeks_per_year());
    return ((w - 1) / 4) + 1;
}

int universe_week_in_month(int week) {
    const int w = std::clamp(week, 1, universe_weeks_per_year());
    return ((w - 1) % 4) + 1;
}

int universe_weeks_to_wrestlemania(int week) {
    const int total = universe_weeks_per_year();
    const int w = std::clamp(week, 1, total);
    return total - w;
}

std::string universe_next_ppv_name(int week) {
    const auto& u = universe();
    const int total = universe_weeks_per_year(u.config.scaffold_id);
    const int w = std::clamp(week, 1, total);
    for (const auto& s : u.shows) {
        if (s.is_ppv && s.ppv_week >= w) return s.name;
    }
    const auto evs = scaffold_events_for(u.config.scaffold_id);
    for (const auto& ev : evs) {
        if (ev.is_ppv && ev.ppv_week >= w) return ev.name;
    }
    return scaffold_info_for(u.config.scaffold_id).finale_name;
}

std::string universe_wrestler_display_name(const std::string& sid) {
    if (sid.empty()) return "VACANT";
    static std::unordered_map<std::string, std::string> cache;
    auto it = cache.find(sid);
    if (it != cache.end()) return it->second;

    std::string best;
    const uint16_t id = arcade_wrestlers_id_for_sid(sid);
    if (id != 0) {
        arcade_wrestlers_each_name([&](const std::string& nm, int wid) {
            if (wid != static_cast<int>(id) || nm.empty()) return;
            if (nm.rfind("auto:", 0) == 0 || nm.find('_') != std::string::npos) return;
            if (best.empty() || nm.size() > best.size()) best = nm;
        });
    }
    if (best.empty()) {
        std::string s = sid;
        for (const char* suf : { "_wm2000", "_vpw2", "_vpw64", "_wt", "_revenge" }) {
            const size_t sl = std::strlen(suf);
            if (s.size() > sl && s.compare(s.size() - sl, sl, suf) == 0) { s.resize(s.size() - sl); break; }
        }
        if (s.rfind("caw_", 0) == 0) s = s.substr(4);
        for (char& c : s) c = (c == '_') ? ' ' : static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        best = s;
    } else {
        best = to_upper_copy(best);
    }
    cache[sid] = best;
    return best;
}

std::string universe_title_display_name_for(const std::string& scaffold_id, const std::string& title_id) {
    const std::string sc = normalize_scaffold_id(scaffold_id);
    if (sc == "wcw") {
        if (title_id == "world")      return "WCW WORLD HEAVYWEIGHT";
        if (title_id == "tag")        return "WCW WORLD TAG TEAM";
        if (title_id == "ic")         return "WCW UNITED STATES TITLE";
        if (title_id == "european")   return "WCW WORLD TELEVISION";
        if (title_id == "hardcore")   return "WCW HARDCORE TITLE";
        if (title_id == "lightheavy") return "WCW CRUISERWEIGHT TITLE";
        if (title_id == "womens")     return "WCW WOMEN'S TITLE";
    } else if (sc == "vpw") {
        if (title_id == "world")      return "TRIPLE CROWN HEAVYWEIGHT";
        if (title_id == "tag")        return "WORLD TAG TEAM TITLE";
        if (title_id == "ic")         return "IWGP HEAVYWEIGHT TITLE";
        if (title_id == "european")   return "ALL ASIA CHAMPIONSHIP";
        if (title_id == "hardcore")   return "OPENWEIGHT SHOOT TITLE";
        if (title_id == "lightheavy") return "WORLD JR. HEAVYWEIGHT";
        if (title_id == "womens")     return "JOSHI WORLD TITLE";
    }
    if (title_id == "world")      return "WWF CHAMPIONSHIP";
    if (title_id == "tag")        return "WWF TAG TEAM CHAMPIONSHIP";
    if (title_id == "ic")         return "INTERCONTINENTAL CHAMPIONSHIP";
    if (title_id == "european")   return "EUROPEAN CHAMPIONSHIP";
    if (title_id == "hardcore")   return "HARDCORE CHAMPIONSHIP";
    if (title_id == "lightheavy") return "LIGHT HEAVYWEIGHT CHAMPIONSHIP";
    if (title_id == "womens")     return "WOMEN'S CHAMPIONSHIP";
    for (const auto& tl : save_store().titles) {
        if (tl.id == title_id) return to_upper_copy(tl.name);
    }
    return to_upper_copy(title_id);
}

std::string universe_title_display_name(const std::string& title_id) {
    return universe_title_display_name_for(universe().config.scaffold_id, title_id);
}

std::string universe_stipulation_label(const std::string& match_type, const std::string& stip) {
    const auto sc = scaffold_info_for(universe().config.scaffold_id);
    const bool is_wcw = (sc.id == "wcw");
    const bool is_vpw = (sc.id == "vpw");
    if (match_type == "rumble") return "30-MAN " + sc.rumble_name;
    if (match_type == "battle_royal_8") return "8-MAN BATTLE ROYAL";
    if (match_type == "survivor_5v5") return is_wcw ? "5-ON-5 WCW vs nWo ELIMINATION" : (is_vpw ? "5-ON-5 ALL-STAR ELIMINATION" : "5-ON-5 SURVIVOR SERIES");
    if (match_type == "survivor_4v4") return "4-ON-4 ELIMINATION WARFARE";
    if (match_type == "tag_6man") return "6-MAN TAG TEAM MATCH";
    if (match_type == "tag_8man") return "8-MAN TAG TEAM WAR";
    if (match_type == "fourway") return "FATAL 4-WAY MATCH";
    if (match_type == "six_pack") return "6-PACK CHALLENGE";
    if (match_type == "lumberjack") return "LUMBERJACK MATCH";
    if (match_type == "cage" || stip == "cage") return "STEEL CAGE MATCH";
    if (match_type == "ladder" || stip == "ladder") return "LADDER MATCH";
    if (match_type == "ironman" || stip == "ironman") return "IRONMAN MATCH";
    if (stip == "kotr_qf") return sc.bracket_name + " - QUARTERFINAL";
    if (stip == "kotr_sf") return sc.bracket_name + " - SEMIFINAL";
    if (stip == "kotr_final") return sc.bracket_name + " - FINAL";
    if (stip == "kotr_qual") return sc.bracket_name + " QUALIFIER";
    if (stip == "rumble_qual") return sc.rumble_name + " QUALIFIER";
    if (stip == "backstage_pool") return "BACKSTAGE BRAWL (APA BAR)";
    if (stip == "backstage_parking") return "BACKSTAGE BRAWL (PARKING LOT)";
    if (stip == "backstage_boiler") return "BACKSTAGE BRAWL (BOILER ROOM)";
    if (stip == "first_blood") return "FIRST BLOOD MATCH";
    if (stip == "falls_anywhere") return "HARDCORE FALLS COUNT ANYWHERE";
    if (stip == "no_dq") return "NO DISQUALIFICATION";
    if (match_type == "tag") return "TAG TEAM MATCH";
    if (match_type == "triple") return "TRIPLE THREAT MATCH";
    if (match_type == "handicap") return "HANDICAP MATCH";
    return "SINGLES MATCH";
}

int32_t universe_resolve_arena_choice(const std::string& arena_spec) {
    std::unordered_map<std::string, int32_t> by_name;
    for (int32_t i = 0; i < 23; i++) {
        if (arcade_choice_there_native(i)) by_name[to_lower_copy(kBuiltinArenaNames[i])] = i;
    }
    arcade_arenas_each_name(23, [&](const std::string& nm, int idx) {
        if (arcade_choice_there_native(idx)) {
            by_name[to_lower_copy(nm)] = idx;
        }
    });

    auto norm = [](const std::string& s) -> std::string {
        std::string out;
        out.reserve(s.size());
        bool prev_sp = true;
        for (unsigned char ch : s) {
            if (std::isalnum(ch)) {
                out.push_back(static_cast<char>(std::tolower(ch)));
                prev_sp = false;
            } else if (!prev_sp) {
                out.push_back(' ');
                prev_sp = true;
            }
        }
        while (!out.empty() && out.back() == ' ') out.pop_back();
        return out;
    };

    std::stringstream ss(arena_spec);
    std::string tok;
    while (std::getline(ss, tok, '|')) {
        const std::string low = to_lower_copy(tok);
        auto it = by_name.find(low);
        if (it != by_name.end()) return it->second;
        const std::string clean = norm(tok);
        const size_t wpos = clean.find(" wwe13");
        const size_t w12pos = clean.find(" wwe12");
        const std::string stem = (wpos != std::string::npos) ? clean.substr(0, wpos)
                               : (w12pos != std::string::npos ? clean.substr(0, w12pos) : clean);
        for (const auto& kv : by_name) {
            const std::string kn = norm(kv.first);
            if (!stem.empty() && kn.find(stem) != std::string::npos) {
                if ((wpos == std::string::npos && w12pos == std::string::npos) || kn.find("wwe") != std::string::npos) {
                    return kv.second;
                }
            }
        }
    }
    return 0;
}

void universe_add_news(const std::string& category, const std::string& headline, const std::string& detail) {
    auto& u = universe();
    NewsItem ni;
    ni.year = u.year;
    ni.week = u.week;
    ni.category = category;
    ni.headline = headline;
    ni.detail = detail;
    u.news.insert(u.news.begin(), std::move(ni));
    if (u.news.size() > 40u) u.news.resize(40u);
}

void universe_init_default() {
    auto& u = universe();
    u = SeasonUniverse{};
    u.initialized = true;
    u.config = CareerConfig{};
    u.config.scaffold_id = "no_mercy";
    u.config.selected_groups = { universe_default_group_for_scaffold("no_mercy") };
    const auto sc = scaffold_info_for(u.config.scaffold_id);
    u.season_id = sc.id;
    u.season_name = sc.subtitle;
    u.year = 1;
    u.week = 1;
    u.current_show_idx = 0;
    const uint64_t now_ns = static_cast<uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
    u.season_seed = det_hash(static_cast<uint32_t>(now_ns ^ (now_ns >> 32)) ^ 0xA531C0DEu);

    const std::vector<std::string> roster = universe_resolve_roster_for_config(u.config, "");
    populate_calendar_for_config(u, roster);
    seed_default_champions_if_vacant(roster);
    seed_career_titles_for_scaffold(u, roster);
    seed_factions_for_scaffold(u, roster);

    auto try_bg = [&](const std::string& id, const std::string& a, const std::string& b, const std::string& belt, const std::string& reason) {
        if (sid_in_vec(roster, a) && sid_in_vec(roster, b)) {
            u.rivalries.push_back({ id, { a }, { b }, 55, 6, belt, pick_blowoff_stip(3u, belt), reason, true });
        }
    };
    try_bg("riv_world_1", "steve_austin", "triple_h", "world", "Championship War");
    try_bg("riv_ic_1", "chris_jericho", "kurt_angle", "ic", "Intercontinental Grudge");

    universe_add_news("NEWS", "WELCOME TO " + sc.subtitle + "!",
                      "A new 12-month " + sc.name + " season begins! Climb the rankings toward " + sc.finale_name + "!");
    universe_build_current_show_card();
}

void universe_start_new_career_configured(const std::string& player_sid,
                                          int costume,
                                          const std::string& alignment,
                                          const std::string& target_title,
                                          const CareerConfig& cfg) {
    // Preserve any currently active career save before creating a new career slot.
    if (universe().initialized && universe().player.active) {
        universe_on_save_flush();
    }
    auto& st = save_store();
    // Allocate a fresh unique career_id without overwriting any existing career save.
    std::string new_cid;
    for (int idx = 1; idx < 10000; ++idx) {
        const std::string cand = "career_" + std::to_string(idx);
        if (st.career_saves.find(cand) == st.career_saves.end()) {
            new_cid = cand;
            break;
        }
    }
    if (new_cid.empty()) new_cid = "career_" + std::to_string(st.career_saves.size() + 1u);
    st.active_career_id = new_cid;

    auto& u = universe();
    u = SeasonUniverse{};
    u.initialized = true;
    u.config = cfg;
    u.config.scaffold_id = normalize_scaffold_id(cfg.scaffold_id);
    if (!u.config.all_groups && !u.config.custom_roster_active && u.config.selected_groups.empty()) {
        u.config.selected_groups = { universe_default_group_for_scaffold(u.config.scaffold_id) };
    }
    const auto sc = scaffold_info_for(u.config.scaffold_id);
    u.season_id = sc.id;
    u.season_name = sc.subtitle;
    u.year = 1;
    u.week = 1;
    u.current_show_idx = 0;
    const uint64_t now_ns = static_cast<uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
    u.season_seed = det_hash(static_cast<uint32_t>(now_ns ^ (now_ns >> 32)) ^ 0xA531C0DEu);

    u.player = CareerPlayer{};
    u.player.active = true;
    u.player.sid = player_sid.empty() ? "steve_austin" : player_sid;
    u.player.costume = costume;
    u.player.alignment = alignment.empty() ? "face" : alignment;
    u.player.target_title = target_title.empty() ? "european" : target_title;
    u.player.condition = 100;

    auto& pstat = save_store().wrestler_stats[u.player.sid];
    pstat.alignment = u.player.alignment;
    pstat.momentum = std::max(pstat.momentum, 55);

    const std::vector<std::string> roster = universe_resolve_roster_for_config(u.config, u.player.sid);
    populate_calendar_for_config(u, roster);
    if (scaffold_syncs_global_belts(u)) seed_default_champions_if_vacant(roster);
    seed_career_titles_for_scaffold(u, roster);
    seed_factions_for_scaffold(u, roster);

    // Pick an authentic opening rival from the active career roster.
    std::string opening_rival;
    const uint16_t pid = arcade_wrestlers_id_for_sid(u.player.sid);
    for (const auto& s : roster) {
        if (s == u.player.sid) continue;
        const uint16_t oid = arcade_wrestlers_id_for_sid(s);
        if (pid != 0 && oid != 0 && arcade_rivals_native(pid, oid) != 0) {
            opening_rival = s;
            break;
        }
    }
    if (opening_rival.empty()) {
        const std::string champ = current_champion_sid(u.player.target_title);
        if (!champ.empty() && champ != u.player.sid && sid_in_vec(roster, champ)) opening_rival = champ;
        else if (roster.size() > 1) opening_rival = (roster[0] == u.player.sid) ? roster[1] : roster[0];
    }

    if (!opening_rival.empty()) {
        u.rivalries.push_back({
            "riv_player_1", { u.player.sid }, { opening_rival },
            45, 4, u.player.target_title, pick_blowoff_stip(1u, u.player.target_title),
            "Road to " + universe_title_display_name(u.player.target_title), true
        });
    }

    // Seed up to 2 background feuds from the active career roster!
    std::set<std::string> feud_used = { u.player.sid, opening_rival };
    auto try_bg_pair = [&](const std::string& id, const std::string& belt, const std::string& reason) {
        const std::string c = current_champion_sid(belt);
        std::string a = (!c.empty() && !feud_used.count(c) && sid_in_vec(roster, c)) ? c : "";
        std::string b;
        for (const auto& s : roster) {
            if (feud_used.count(s) || s == a) continue;
            if (a.empty()) a = s;
            else { b = s; break; }
        }
        if (!a.empty() && !b.empty()) {
            feud_used.insert(a);
            feud_used.insert(b);
            u.rivalries.push_back({ id, { a }, { b }, 50, 6, belt, pick_blowoff_stip(3u, belt), reason, true });
        }
    };
    try_bg_pair("riv_bg_world", "world", universe_title_display_name("world") + " Feud");
    try_bg_pair("riv_bg_ic", "ic", universe_title_display_name("ic") + " Clash");

    const std::string first_show = !u.shows.empty() ? u.shows[0].name : "TV";
    const std::string first_ppv = universe_next_ppv_name(1);
    universe_add_news("NEWS",
        universe_wrestler_display_name(u.player.sid) + " ENTERS " + sc.subtitle + "!",
        "Targeting the " + universe_title_display_name(u.player.target_title) + ". First PPV: " + first_ppv + " in 4 weeks!");
    if (!opening_rival.empty()) {
        universe_add_news("FEUD",
            universe_wrestler_display_name(opening_rival) + " CONFRONTS " + universe_wrestler_display_name(u.player.sid) + "!",
            "Tensions ignite on " + first_show + " as both stars eye gold.");
    }

    universe_build_current_show_card();
    save_store_flush();
}

void universe_start_new_career(const std::string& player_sid,
                               int costume,
                               const std::string& alignment,
                               const std::string& target_title,
                               const std::string& season_preset) {
    CareerConfig cfg;
    if (season_preset == "all_stars") {
        cfg.scaffold_id = "no_mercy";
        cfg.all_groups = true;
    } else {
        cfg.scaffold_id = normalize_scaffold_id(season_preset);
        cfg.selected_groups = { universe_default_group_for_scaffold(cfg.scaffold_id) };
    }
    universe_start_new_career_configured(player_sid, costume, alignment, target_title, cfg);
}

void universe_apply_config_mid_career(const CareerConfig& cfg) {
    auto& u = universe();
    if (!u.initialized) universe_init_default();
    const std::string old_sc = normalize_scaffold_id(u.config.scaffold_id);
    u.config = cfg;
    u.config.scaffold_id = normalize_scaffold_id(cfg.scaffold_id);
    const auto sc = scaffold_info_for(u.config.scaffold_id);
    u.season_id = sc.id;
    u.season_name = sc.subtitle;

    const std::vector<std::string> roster = universe_resolve_roster_for_config(u.config, u.player.sid);
    populate_calendar_for_config(u, roster);
    if (old_sc != u.config.scaffold_id) {
        seed_factions_for_scaffold(u, roster);
    }

    // Apply updated arena & show name immediately to tonight's unplayed matches!
    const auto week_shows = shows_for_week(u, u.week);
    if (!week_shows.empty()) {
        const int idx = std::clamp(u.current_show_idx, 0, static_cast<int>(week_shows.size()) - 1);
        const BrandShow* cur = week_shows[static_cast<size_t>(idx)];
        u.current_card.show_id = cur->id;
        u.current_card.show_name = cur->name;
        u.current_card.arena_id = cur->arena_id;
        for (auto& m : u.current_card.matches) {
            if (!m.completed) m.arena_id = cur->arena_id;
        }
    }
    save_store_flush();
}

std::vector<std::string> universe_list_season_packs() {
    std::vector<std::string> out;
    const std::filesystem::path dir = arcade::program_folder() / "seasons";
    std::error_code ec;
    if (!std::filesystem::exists(dir, ec)) return out;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        if (entry.is_regular_file() && entry.path().extension() == ".json") out.push_back(entry.path().stem().string());
        else if (entry.is_directory() && std::filesystem::exists(entry.path() / "season.json", ec)) out.push_back(entry.path().filename().string());
    }
    std::sort(out.begin(), out.end());
    return out;
}

bool universe_load_season_pack(const std::string& season_id) {
    const std::filesystem::path dir = arcade::program_folder() / "seasons";
    std::filesystem::path p = dir / (season_id + ".json");
    std::error_code ec;
    if (!std::filesystem::exists(p, ec)) p = dir / season_id / "season.json";
    std::ifstream in(p, std::ios::binary);
    if (!in) return false;
    json j = json::parse(in, nullptr, false);
    if (j.is_discarded() || !j.is_object()) return false;

    auto& u = universe();
    u = SeasonUniverse{};
    u.initialized = true;
    u.season_id = season_id;
    u.season_name = j.value("name", season_id);
    u.year = j.value("year", 1);
    u.week = std::clamp(j.value("week", 1), 1, kWeeksPerYear);
    u.current_show_idx = 0;
    if (j.contains("shows") && j["shows"].is_array())
        for (const auto& sj : j["shows"]) u.shows.push_back(show_from_json(sj));
    if (j.contains("factions") && j["factions"].is_array())
        for (const auto& fj : j["factions"]) u.factions.push_back(faction_from_json(fj));
    if (j.contains("rivalries") && j["rivalries"].is_array())
        for (const auto& rj : j["rivalries"]) u.rivalries.push_back(rivalry_from_json(rj));
    if (u.shows.empty()) universe_init_default();
    else universe_build_current_show_card();
    save_store_flush();
    return true;
}

static uint64_t now_unix_ms() {
    using namespace std::chrono;
    return static_cast<uint64_t>(duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count());
}

static std::string allocate_career_id_for(const nm::save::CareerSaveStore& st) {
    for (int idx = 1; idx < 10000; ++idx) {
        const std::string cand = "career_" + std::to_string(idx);
        if (st.career_saves.find(cand) == st.career_saves.end()) return cand;
    }
    return "career_" + std::to_string(st.career_saves.size() + 1u);
}

static json serialize_universe_to_json(const SeasonUniverse& u, const std::string& career_id) {
    json shows_j = json::array();
    for (const auto& s : u.shows) shows_j.push_back(show_to_json(s));
    json facs_j = json::array();
    for (const auto& f : u.factions) facs_j.push_back(faction_to_json(f));
    json rivs_j = json::array();
    for (const auto& r : u.rivalries) rivs_j.push_back(rivalry_to_json(r));
    json hist_j = json::array();
    const size_t h_start = u.history.size() > 24u ? (u.history.size() - 24u) : 0u;
    for (size_t i = h_start; i < u.history.size(); i++) hist_j.push_back(card_to_json(u.history[i]));
    json news_j = json::array();
    for (const auto& n : u.news) news_j.push_back(news_to_json(n));

    return json{
        { "initialized", true },
        { "career_id", career_id },
        { "saved_unix_ms", now_unix_ms() },
        { "season_id", u.season_id },
        { "season_name", u.season_name },
        { "config", config_to_json(u.config) },
        { "career_titles", career_titles_to_json(u.career_titles) },
        { "year", u.year },
        { "week", u.week },
        { "current_show_idx", u.current_show_idx },
        { "season_seed", u.season_seed },
        { "player", player_to_json(u.player) },
        { "kotr", kotr_to_json(u.kotr) },
        { "shows", shows_j },
        { "factions", facs_j },
        { "rivalries", rivs_j },
        { "current_card", card_to_json(u.current_card) },
        { "history", hist_j },
        { "news", news_j },
    };
}

static void deserialize_universe_from_json(const json& j) {
    if (!j.is_object() || j.empty() || !j.value("initialized", false)) {
        universe_init_default();
        return;
    }
    auto& u = universe();
    u = SeasonUniverse{};
    u.initialized      = true;
    u.season_id        = j.value("season_id", "wm2000");
    u.season_name      = j.value("season_name", "Road to WrestleMania");
    if (j.contains("config")) u.config = config_from_json(j["config"]);
    else u.config.scaffold_id = normalize_scaffold_id(u.season_id);
    if (j.contains("career_titles")) u.career_titles = career_titles_from_json(j["career_titles"]);
    u.year             = j.value("year", 1);
    const int max_weeks = universe_weeks_per_year(u.config.scaffold_id);
    u.week             = std::clamp(j.value("week", 1), 1, max_weeks);
    u.current_show_idx = j.value("current_show_idx", 0);
    u.season_seed      = j.value("season_seed", 0x51A7BEEFu);
    if (j.contains("player")) u.player = player_from_json(j["player"]);
    if (j.contains("kotr")) u.kotr = kotr_from_json(j["kotr"]);
    if (j.contains("shows") && j["shows"].is_array())
        for (const auto& sj : j["shows"]) u.shows.push_back(show_from_json(sj));
    if (j.contains("factions") && j["factions"].is_array())
        for (const auto& fj : j["factions"]) u.factions.push_back(faction_from_json(fj));
    if (j.contains("rivalries") && j["rivalries"].is_array())
        for (const auto& rj : j["rivalries"]) u.rivalries.push_back(rivalry_from_json(rj));
    if (j.contains("current_card") && j["current_card"].is_object())
        u.current_card = card_from_json(j["current_card"]);
    if (j.contains("history") && j["history"].is_array())
        for (const auto& hj : j["history"]) u.history.push_back(card_from_json(hj));
    if (j.contains("news") && j["news"].is_array())
        for (const auto& nj : j["news"]) u.news.push_back(news_from_json(nj));
    if (u.shows.empty() || (!u.player.active && u.season_id == "attitude_era_default")) {
        universe_init_default();
    } else {
        // Migrate legacy 48-week WCW saves seamlessly onto the abridged 20-week WCW calendar.
        if (normalize_scaffold_id(u.config.scaffold_id) == "wcw") {
            bool legacy_wcw = false;
            for (const auto& s : u.shows) {
                if (s.id == "thunder" || (s.is_ppv && s.ppv_week > max_weeks)) {
                    legacy_wcw = true;
                    break;
                }
            }
            if (legacy_wcw) {
                const std::vector<std::string> keep_roster = !u.shows.empty()
                    ? u.shows[0].roster_sids
                    : universe_resolve_roster_for_config(u.config, u.player.sid);
                populate_calendar_for_config(u, keep_roster);
                u.current_show_idx = 0;
                u.current_card.matches.clear();
            }
        }
        if (u.current_card.matches.empty()) {
            universe_build_current_show_card();
        }
    }
}

void universe_on_save_loaded() {
    auto& st = save_store();
    if (!st.active_career_id.empty()) {
        auto it = st.career_saves.find(st.active_career_id);
        if (it != st.career_saves.end() && it->second.is_object() && it->second.value("initialized", false)) {
            st.universe_state = it->second;
            deserialize_universe_from_json(it->second);
            return;
        }
    }
    if (st.universe_state.is_object() && !st.universe_state.empty() && st.universe_state.value("initialized", false)) {
        deserialize_universe_from_json(st.universe_state);
        return;
    }
    if (!universe().initialized) universe_init_default();
}

void universe_on_save_flush() {
    auto& u = universe();
    auto& st = save_store();
    if (!u.initialized || !u.player.active) {
        st.universe_state = json::object();
        st.active_career_id.clear();
        return;
    }
    if (st.active_career_id.empty()) {
        st.active_career_id = allocate_career_id_for(st);
    }
    json snap = serialize_universe_to_json(u, st.active_career_id);
    st.universe_state = snap;
    st.career_saves[st.active_career_id] = std::move(snap);
}

std::vector<CareerSlotSummary> universe_list_career_saves() {
    auto& st = save_store();
    if (!st.loaded) save_store_load();
    // Keep the currently loaded career's in-memory snapshot fresh before summarizing.
    if (universe().initialized && universe().player.active) {
        if (st.active_career_id.empty()) st.active_career_id = allocate_career_id_for(st);
        json snap = serialize_universe_to_json(universe(), st.active_career_id);
        st.universe_state = snap;
        st.career_saves[st.active_career_id] = std::move(snap);
    }
    std::vector<CareerSlotSummary> out;
    out.reserve(st.career_saves.size());
    for (const auto& kv : st.career_saves) {
        const json& j = kv.second;
        if (!j.is_object() || !j.value("initialized", false)) continue;
        if (!j.contains("player") || !j["player"].is_object() || !j["player"].value("active", false)) continue;
        const json& pj = j["player"];
        CareerSlotSummary s;
        s.career_id = kv.first;
        s.player_sid = pj.value("sid", std::string());
        s.player_name = universe_wrestler_display_name(s.player_sid);
        std::string sc_id;
        if (j.contains("config") && j["config"].is_object()) sc_id = j["config"].value("scaffold_id", std::string());
        if (sc_id.empty()) sc_id = j.value("season_id", std::string("wm2000_attitude"));
        sc_id = normalize_scaffold_id(sc_id);
        const auto sc = scaffold_info_for(sc_id);
        s.scaffold_id = sc.id;
        s.scaffold_name = sc.name;
        s.target_title = pj.value("target_title", std::string("european"));
        s.alignment = pj.value("alignment", std::string("face"));
        s.year = j.value("year", 1);
        s.weeks_per_year = universe_weeks_per_year(sc.id);
        s.week = std::clamp(j.value("week", 1), 1, s.weeks_per_year);
        s.ppv_wins = pj.value("ppv_wins", 0);
        if (j.contains("shows") && j["shows"].is_array() && !j["shows"].empty() &&
            j["shows"][0].is_object() && j["shows"][0].contains("roster_sids") && j["shows"][0]["roster_sids"].is_array()) {
            s.roster_count = static_cast<int>(j["shows"][0]["roster_sids"].size());
        }
        s.saved_unix_ms = j.value("saved_unix_ms", uint64_t(0));
        s.is_active = (!st.active_career_id.empty() && st.active_career_id == kv.first);
        out.push_back(std::move(s));
    }
    std::sort(out.begin(), out.end(), [](const CareerSlotSummary& a, const CareerSlotSummary& b) {
        if (a.saved_unix_ms != b.saved_unix_ms) return a.saved_unix_ms > b.saved_unix_ms;
        return a.career_id < b.career_id;
    });
    return out;
}

std::string universe_active_career_id() {
    return save_store().active_career_id;
}

bool universe_load_career_save(const std::string& career_id) {
    auto& st = save_store();
    if (!st.loaded) save_store_load();
    auto it = st.career_saves.find(career_id);
    if (it == st.career_saves.end() || !it->second.is_object()) return false;
    // Save current active career snapshot first so switching careers never loses progress.
    if (universe().initialized && universe().player.active &&
        !st.active_career_id.empty() && st.active_career_id != career_id) {
        st.career_saves[st.active_career_id] = serialize_universe_to_json(universe(), st.active_career_id);
    }
    st.active_career_id = career_id;
    st.universe_state = it->second;
    deserialize_universe_from_json(it->second);
    save_store_flush();
    return universe().player.active;
}

bool universe_delete_career_save(const std::string& career_id) {
    auto& st = save_store();
    if (!st.loaded) save_store_load();
    const bool existed = (st.career_saves.erase(career_id) > 0u);
    if (st.active_career_id == career_id) {
        st.active_career_id.clear();
        st.universe_state = json::object();
        universe() = SeasonUniverse{};
    }
    save_store_flush();
    return existed;
}

void universe_build_current_show_card() {
    auto& u = universe();
    if (!u.initialized || u.shows.empty()) return;
    const auto week_shows = shows_for_week(u, u.week);
    if (week_shows.empty()) return;
    const int idx = std::clamp(u.current_show_idx, 0, static_cast<int>(week_shows.size()) - 1);
    const BrandShow* show = week_shows[static_cast<size_t>(idx)];

    ShowCard card;
    card.year = u.year;
    card.week = u.week;
    card.show_id = show->id;
    card.show_name = show->name;
    card.arena_id = show->arena_id;
    card.is_ppv = show->is_ppv;

    std::set<std::string> booked;
    auto mark_booked = [&](const ScheduledMatch& m) {
        for (const auto& s : m.team_a_sids) booked.insert(s);
        for (const auto& s : m.team_b_sids) booked.insert(s);
        if (m.match_type != "rumble") {
            for (const auto& s : m.extra_sids) booked.insert(s);
        }
    };
    auto tag_player = [&](ScheduledMatch& m) {
        m.involves_player = u.player.active &&
            (sid_in_vec(m.team_a_sids, u.player.sid) ||
             sid_in_vec(m.team_b_sids, u.player.sid) ||
             sid_in_vec(m.extra_sids, u.player.sid));
        // Ensure player is always on Team A (Port 1) for non-Rumble matches.
        if (m.involves_player && m.match_type != "rumble" && sid_in_vec(m.team_b_sids, u.player.sid)) {
            std::swap(m.team_a_sids, m.team_b_sids);
        }
    };

    int mid = 1;
    const uint32_t arc_seed = det_hash((u.season_seed ? u.season_seed : 0x51A7E1u) ^ uint32_t(u.year * 7919u));
    const uint32_t seed = det_hash(arc_seed ^ uint32_t(u.year * 1009 + u.week * 37 + idx * 7));
    bool player_booked = false;

    // ---- 1. Signature PPV Tentpole Booking (Scaffold-Aware, Up to 10-Man & 30-Man!) ----
    const auto sc_info = scaffold_info_for(u.config.scaffold_id);
    const std::string sc_id = normalize_scaffold_id(u.config.scaffold_id);
    const int finale_week = std::max(4, sc_info.weeks_per_year);

    // Update current active storyline arc label for Career Hub UI.
    if (u.player.active) {
        if (u.week >= finale_week - 3 && u.week <= finale_week) {
            u.player.active_arc_id = "ROAD TO " + sc_info.finale_name;
        } else if (sc_info.survivor_week > 0 && u.week >= sc_info.survivor_week - 3 && u.week <= sc_info.survivor_week) {
            if (sc_id == "wcw") u.player.active_arc_id = "BASH AT THE BEACH: 5v5 WCW vs nWo";
            else if (sc_id == "vpw") u.player.active_arc_id = "ALL-STAR 5v5 TAG WAR";
            else u.player.active_arc_id = "SURVIVOR SERIES 5v5 RECRUITMENT";
        } else if (sc_info.rumble_week > 0 && u.week >= sc_info.rumble_week - 3 && u.week <= sc_info.rumble_week) {
            if (sc_id == "wcw") u.player.active_arc_id = "HALLOWEEN HAVOC: ROAD TO STARRCADE";
            else u.player.active_arc_id = "ROAD TO " + sc_info.rumble_name;
        } else if (sc_info.bracket_week > 0 && u.week >= sc_info.bracket_week - 3 && u.week <= sc_info.bracket_week) {
            u.player.active_arc_id = "ROAD TO " + sc_info.bracket_name;
        } else if (sc_info.summer_shot_week > 0 && u.week >= sc_info.summer_shot_week - 3 && u.week <= sc_info.summer_shot_week) {
            if (sc_id == "vpw") u.player.active_arc_id = "SUMMER STADIUM PREVIEW TOUR";
            else u.player.active_arc_id = "ROAD TO SUMMERSLAM";
        } else if (sc_id == "vpw" && u.week >= 41 && u.week <= 44) {
            u.player.active_arc_id = "REAL WORLD TAG LEAGUE";
        } else {
            u.player.active_arc_id = "ROAD TO " + universe_next_ppv_name(u.week);
        }
    }

    if (show->is_ppv && show->ppv_week == sc_info.bracket_week) {
        // 8-Man Single Elimination Tournament (KOTR / Uncensored / Champion Carnival)
        if (!u.kotr.active || u.kotr.year != u.year) init_kotr_bracket(u, show->roster_sids);
        if (u.kotr.round == 0 && u.kotr.qf_sids.size() >= 8u) {
            for (int q = 0; q < 4; q++) {
                ScheduledMatch m;
                m.match_id = show->id + "_kotr_qf_" + std::to_string(q + 1);
                m.match_type = "single";
                m.stipulation = "kotr_qf";
                m.arena_id = show->arena_id;
                m.team_a_sids = { u.kotr.qf_sids[size_t(q * 2)] };
                m.team_b_sids = { u.kotr.qf_sids[size_t(q * 2 + 1)] };
                tag_player(m);
                if (m.involves_player) {
                    m.promo_kind = "ring_callout";
                    m.story_tag = sc_info.bracket_name + " QUARTERFINAL";
                    player_booked = true;
                }
                mark_booked(m);
                card.matches.push_back(std::move(m));
            }
        }
    } else if (show->is_ppv && show->ppv_week == sc_info.survivor_week && show->roster_sids.size() >= 8u) {
        // 5-ON-5 ELIMINATION WARFARE (10 Men! Falls back to 4v4 only if roster < 10)
        const size_t team_sz = (show->roster_sids.size() >= 10u) ? 5u : 4u;
        ScheduledMatch sv;
        sv.match_id = show->id + "_y" + std::to_string(u.year) + (team_sz == 5u ? "_survivor5v5" : "_survivor4v4");
        sv.match_type = (team_sz == 5u) ? "survivor_5v5" : "survivor_4v4";
        sv.arena_id = show->arena_id;
        sv.is_main_event = true;
        if (sc_id == "wcw") sv.story_tag = "5-ON-5 WCW vs nWo WAR";
        else if (sc_id == "vpw") sv.story_tag = "5-ON-5 ALL-STAR TAG WAR";
        else sv.story_tag = "5-ON-5 SURVIVOR WARFARE";
        std::set<std::string> used;
        if (u.player.active && !u.player.sid.empty()) {
            sv.team_a_sids.push_back(u.player.sid); used.insert(u.player.sid);
            // Bring in the teammates the player recruited during the 3D locker room cutscenes!
            for (const auto& ally : u.player.squad_sids) {
                if (sv.team_a_sids.size() >= team_sz) break;
                if (!ally.empty() && sid_in_vec(show->roster_sids, ally) && used.insert(ally).second) {
                    sv.team_a_sids.push_back(ally);
                }
            }
            if (sv.team_a_sids.size() < team_sz && !u.player.partner_sid.empty() &&
                sid_in_vec(show->roster_sids, u.player.partner_sid) && used.insert(u.player.partner_sid).second) {
                sv.team_a_sids.push_back(u.player.partner_sid);
            }
            // Put player's top rival as opposing team captain + any enemy squad members!
            for (const auto& r : u.rivalries) {
                if (!r.active) continue;
                if (sid_in_vec(r.side_a_sids, u.player.sid) && !r.side_b_sids.empty()) {
                    sv.rivalry_id = r.id;
                    if (used.insert(r.side_b_sids[0]).second) sv.team_b_sids.push_back(r.side_b_sids[0]);
                    break;
                } else if (sid_in_vec(r.side_b_sids, u.player.sid) && !r.side_a_sids.empty()) {
                    sv.rivalry_id = r.id;
                    if (used.insert(r.side_a_sids[0]).second) sv.team_b_sids.push_back(r.side_a_sids[0]);
                    break;
                }
            }
            for (const auto& es : u.player.enemy_squad_sids) {
                if (sv.team_b_sids.size() >= team_sz) break;
                if (!es.empty() && sid_in_vec(show->roster_sids, es) && used.insert(es).second) {
                    sv.team_b_sids.push_back(es);
                }
            }
        }
        const bool sv_p_fem = u.player.active && is_female_wrestler_id(arcade_wrestlers_id_for_sid(u.player.sid));
        // Rotate roster by arc_seed so Survivor teams vary fresh every career & year!
        for (size_t k = 0; k < show->roster_sids.size(); k++) {
            const auto& s = show->roster_sids[(k + arc_seed) % show->roster_sids.size()];
            if (used.count(s)) continue;
            if (!sv_p_fem && is_female_wrestler_id(arcade_wrestlers_id_for_sid(s))) continue;
            if (sv.team_a_sids.size() < team_sz) { sv.team_a_sids.push_back(s); used.insert(s); }
            else if (sv.team_b_sids.size() < team_sz) { sv.team_b_sids.push_back(s); used.insert(s); }
            if (sv.team_a_sids.size() == team_sz && sv.team_b_sids.size() == team_sz) break;
        }
        for (const auto& s : show->roster_sids) {
            if (sv.team_a_sids.size() == team_sz && sv.team_b_sids.size() == team_sz) break;
            if (used.count(s)) continue;
            if (sv.team_a_sids.size() < team_sz) { sv.team_a_sids.push_back(s); used.insert(s); }
            else if (sv.team_b_sids.size() < team_sz) { sv.team_b_sids.push_back(s); used.insert(s); }
        }
        tag_player(sv);
        if (sv.involves_player) { sv.promo_kind = "faction_war"; player_booked = true; }
        mark_booked(sv);
        card.matches.push_back(std::move(sv));
    } else if (show->is_ppv && show->ppv_week == sc_info.rumble_week && show->roster_sids.size() >= 6u) {
        // 30-MAN BATTLE ROYAL / RUMBLE -> SEASON FINALE MAIN EVENT!
        ScheduledMatch rr;
        rr.match_id = show->id + "_y" + std::to_string(u.year) + "_rumble";
        rr.match_type = "rumble";
        rr.arena_id = show->arena_id;
        rr.is_main_event = true;
        const std::string world_champ = current_champion_sid("world");
        const bool p_fem = u.player.active && is_female_wrestler_id(arcade_wrestlers_id_for_sid(u.player.sid));
        std::vector<std::string> entrants;
        if (u.player.active && !u.player.sid.empty() && u.player.sid != world_champ) {
            entrants.push_back(u.player.sid);
            player_booked = true;
            rr.story_tag = (u.player.rumble_qualified && u.player.rumble_entry_slot > 0)
                ? (sc_info.rumble_name + " (QUALIFIED #" + std::to_string(u.player.rumble_entry_slot) + ")")
                : (sc_info.rumble_name + " - 30-MAN");
            rr.promo_kind = "rumble_qualifier";
        }
        // Pass 1: same division as player, excluding the reigning World Champion (who defends on the undercard!).
        for (size_t k = 0; k < show->roster_sids.size(); k++) {
            const auto& s = show->roster_sids[(k + arc_seed) % show->roster_sids.size()];
            if (entrants.size() >= 30u) break;
            if (s == world_champ) continue;
            if (!p_fem && is_female_wrestler_id(arcade_wrestlers_id_for_sid(s))) continue;
            if (std::find(entrants.begin(), entrants.end(), s) == entrants.end()) entrants.push_back(s);
        }
        // Pass 2: top off to 30 from remaining roster (still excluding reigning World Champion).
        for (const auto& s : show->roster_sids) {
            if (entrants.size() >= 30u) break;
            if (s == world_champ) continue;
            if (std::find(entrants.begin(), entrants.end(), s) == entrants.end()) entrants.push_back(s);
        }
        if (entrants.size() >= 2u) {
            rr.team_a_sids = { entrants[0] };
            rr.team_b_sids = { entrants[1] };
            for (size_t k = 2; k < entrants.size(); k++) rr.extra_sids.push_back(entrants[k]);
        }
        tag_player(rr);
        card.matches.push_back(std::move(rr));
    } else if (show->is_ppv && show->ppv_week == finale_week) {
        // SEASON FINALE MAIN EVENT: WRESTLEMANIA / STARRCADE / TOKYO DOME!
        const std::string champ = current_champion_sid("world");
        std::string challenger = u.player.rumble_winner_sid;
        if (challenger.empty() || challenger == champ) {
            if (u.player.active && u.player.sid != champ && universe_player_rank_for_title("world") <= 3)
                challenger = u.player.sid;
            else {
                const auto cont = universe_title_contenders("world", 4u);
                for (const auto& c : cont) if (c.wrestler_sid != champ) { challenger = c.wrestler_sid; break; }
            }
        }
        if (!champ.empty() && !challenger.empty() && champ != challenger) {
            ScheduledMatch wm;
            wm.match_id = show->id + "_y" + std::to_string(u.year) + "_main_event";
            wm.match_type = (u.player.finale_stip == "cage") ? "cage" : "single";
            if (u.player.finale_stip == "no_dq") wm.stipulation = "no_dq";
            wm.arena_id = show->arena_id;
            wm.title_id = "world";
            wm.is_main_event = true;
            wm.promo_kind = "title_hype";
            wm.story_tag = sc_info.finale_name + " MAIN EVENT";
            wm.team_a_sids = { challenger };
            wm.team_b_sids = { champ };
            tag_player(wm);
            if (wm.involves_player) player_booked = true;
            mark_booked(wm);
            card.matches.push_back(std::move(wm));
        }
    } else if (show->is_ppv && sc_id == "vpw" && show->ppv_week == 44 && u.player.active && show->roster_sids.size() >= 8u) {
        // VPW SPECIAL: REAL WORLD TAG LEAGUE FINALE (8-Man All-Star Tag!)
        ScheduledMatch tl;
        tl.match_id = show->id + "_y" + std::to_string(u.year) + "_tagleague";
        tl.match_type = "tag_8man";
        tl.arena_id = show->arena_id;
        tl.is_main_event = true;
        tl.story_tag = "REAL WORLD TAG LEAGUE 8-MAN";
        tl.promo_kind = "faction_war";
        std::set<std::string> used;
        tl.team_a_sids.push_back(u.player.sid); used.insert(u.player.sid);
        if (!u.player.partner_sid.empty() && used.insert(u.player.partner_sid).second)
            tl.team_a_sids.push_back(u.player.partner_sid);
        for (size_t k = 0; k < show->roster_sids.size(); k++) {
            const auto& s = show->roster_sids[(k + seed) % show->roster_sids.size()];
            if (used.count(s)) continue;
            if (tl.team_a_sids.size() < 4u) { tl.team_a_sids.push_back(s); used.insert(s); }
            else if (tl.team_b_sids.size() < 4u) { tl.team_b_sids.push_back(s); used.insert(s); }
            if (tl.team_a_sids.size() == 4u && tl.team_b_sids.size() == 4u) break;
        }
        tag_player(tl);
        if (tl.involves_player) player_booked = true;
        mark_booked(tl);
        card.matches.push_back(std::move(tl));
    }

    // ---- Recent Matchup & Faction Helpers (WM2000-authentic weekly TV variety!) ----
    auto count_recent_meetings = [&](const std::string& a, const std::string& b, size_t lookback_shows) -> int {
        int hits = 0;
        const size_t total = u.history.size();
        const size_t start = (total > lookback_shows) ? (total - lookback_shows) : 0u;
        for (size_t hi = start; hi < total; hi++) {
            for (const auto& hm : u.history[hi].matches) {
                if (hm.match_type == "rumble") continue;
                const bool a_in_a = sid_in_vec(hm.team_a_sids, a);
                const bool a_in_b = sid_in_vec(hm.team_b_sids, a);
                const bool b_in_a = sid_in_vec(hm.team_a_sids, b);
                const bool b_in_b = sid_in_vec(hm.team_b_sids, b);
                if ((a_in_a && b_in_b) || (a_in_b && b_in_a)) hits++;
            }
        }
        return hits;
    };

    auto recent_opponents_of = [&](const std::string& sid, size_t lookback_shows) -> std::set<std::string> {
        std::set<std::string> opps;
        const size_t total = u.history.size();
        const size_t start = (total > lookback_shows) ? (total - lookback_shows) : 0u;
        for (size_t hi = start; hi < total; hi++) {
            for (const auto& hm : u.history[hi].matches) {
                if (hm.match_type == "rumble") continue;
                if (sid_in_vec(hm.team_a_sids, sid)) {
                    for (const auto& o : hm.team_b_sids) opps.insert(o);
                    for (const auto& o : hm.extra_sids) opps.insert(o);
                } else if (sid_in_vec(hm.team_b_sids, sid)) {
                    for (const auto& o : hm.team_a_sids) opps.insert(o);
                    for (const auto& o : hm.extra_sids) opps.insert(o);
                } else if (sid_in_vec(hm.extra_sids, sid)) {
                    for (const auto& o : hm.team_a_sids) opps.insert(o);
                    for (const auto& o : hm.team_b_sids) opps.insert(o);
                }
            }
        }
        return opps;
    };

    auto is_non_wrestler_or_jobber_partner = [&](const std::string& sid) -> bool {
        static const std::set<std::string> kSkip = {
            "vince_mcmahon", "shane_mcmahon", "stephanie_mcmahon", "linda_mcmahon",
            "jim_ross", "earl_hebner", "eric_bischoff", "howard_finkel",
            "ho", "mae_young", "terri", "the_kat", "ivory", "trish_stratus", "lita", "tori",
            "pete_gas", "rodney", "joey_abs", "mean_street_posse"
        };
        if (kSkip.count(sid)) return true;
        const uint16_t wid = arcade_wrestlers_id_for_sid(sid);
        if (wid != 0u && is_female_wrestler_id(wid)) return true;
        return false;
    };

    auto find_faction_ally = [&](const std::string& sid, const std::set<std::string>& exclude) -> std::string {
        std::string fallback_mgr;
        for (const auto& f : u.factions) {
            if (!sid_in_vec(f.member_sids, sid)) continue;
            for (const auto& mem : f.member_sids) {
                if (mem != sid && !booked.count(mem) && !exclude.count(mem) && sid_in_vec(show->roster_sids, mem)) {
                    if (!is_non_wrestler_or_jobber_partner(mem)) return mem;
                    if (fallback_mgr.empty()) fallback_mgr = mem;
                }
            }
        }
        return fallback_mgr;
    };

    auto pick_tag_ally = [&](const std::string& star, const std::set<std::string>& exclude, uint32_t salt) -> std::string {
        std::string ally = find_faction_ally(star, exclude);
        if (!ally.empty()) return ally;
        const auto& stats = save_store().wrestler_stats;
        std::string star_align;
        if (auto it = stats.find(star); it != stats.end()) star_align = it->second.alignment;
        const auto p_ranks = universe_power_rankings(show->id, 18u);
        // Pass 1: upper-card peer with matching face/heel alignment (never managers/jobbers).
        for (size_t k = 0; k < p_ranks.size(); k++) {
            const auto& c = p_ranks[(k + seed + salt) % p_ranks.size()].wrestler_sid;
            if (booked.count(c) || exclude.count(c) || is_non_wrestler_or_jobber_partner(c)) continue;
            if (!star_align.empty()) {
                auto it = stats.find(c);
                if (it != stats.end() && !it->second.alignment.empty() && it->second.alignment != star_align) continue;
            }
            return c;
        }
        // Pass 2: any upper-card active wrestler (still excluding non-wrestlers/managers/jobbers).
        for (size_t k = 0; k < p_ranks.size(); k++) {
            const auto& c = p_ranks[(k + seed + salt) % p_ranks.size()].wrestler_sid;
            if (!booked.count(c) && !exclude.count(c) && !is_non_wrestler_or_jobber_partner(c)) return c;
        }
        return {};
    };

    // Identify player's active rivalry & rival (if any) so weekly TV builds toward the PPV blowoff
    // rather than repeating the exact same 1-on-1 match on every RAW and Heat!
    std::string active_player_rival;
    std::string active_player_riv_id;
    int active_player_riv_heat = 0;
    if (u.player.active && !u.player.sid.empty()) {
        for (const auto& r : u.rivalries) {
            if (!r.active) continue;
            if (sid_in_vec(r.side_a_sids, u.player.sid) && !r.side_b_sids.empty()) {
                active_player_rival = r.side_b_sids[0];
                active_player_riv_id = r.id;
                active_player_riv_heat = r.intensity;
                break;
            } else if (sid_in_vec(r.side_b_sids, u.player.sid) && !r.side_a_sids.empty()) {
                active_player_rival = r.side_a_sids[0];
                active_player_riv_id = r.id;
                active_player_riv_heat = r.intensity;
                break;
            }
        }
    }

    const int wim = universe_week_in_month(u.week); // 1, 2, 3 = TV build weeks; 4 = PPV week
    const bool is_raw = (!show->is_ppv && show->day_of_week <= 2);

    // ---- 1.5. PPV-Aware Weekly TV Storyline Arcs (Multi-Wrestler + Real 3D Cutscenes + Per-Year Variation!) ----
    if (!show->is_ppv && is_raw && u.player.active && !u.player.sid.empty() && !player_booked && show->roster_sids.size() >= 6u) {
        const bool arc_p_fem = is_female_wrestler_id(arcade_wrestlers_id_for_sid(u.player.sid));
        auto pick_pool = [&](size_t need, const std::set<std::string>& ex, uint32_t salt) -> std::vector<std::string> {
            std::vector<std::string> out;
            std::set<std::string> loc = ex;
            loc.insert(u.player.sid);
            for (size_t k = 0; k < show->roster_sids.size() && out.size() < need; k++) {
                const auto& c = show->roster_sids[(k + arc_seed + salt) % show->roster_sids.size()];
                if (booked.count(c) || loc.count(c)) continue;
                if (!arc_p_fem && is_female_wrestler_id(arcade_wrestlers_id_for_sid(c))) continue;
                out.push_back(c); loc.insert(c);
            }
            for (size_t k = 0; k < show->roster_sids.size() && out.size() < need; k++) {
                const auto& c = show->roster_sids[(k + salt) % show->roster_sids.size()];
                if (booked.count(c) || loc.count(c)) continue;
                out.push_back(c); loc.insert(c);
            }
            return out;
        };

        ScheduledMatch arc_m;
        arc_m.match_id = show->id + "_y" + std::to_string(u.year) + "_w" + std::to_string(u.week) + "_arc";
        arc_m.arena_id = show->arena_id;
        arc_m.involves_player = true;
        arc_m.rivalry_id = active_player_riv_id;
        bool built_arc = false;

        // (A) ROAD TO WRESTLEMANIA / STARRCADE / TOKYO DOME (Final 3 TV build weeks!)
        if (u.week >= finale_week - 3 && u.week <= finale_week - 1) {
            const uint32_t wm_var = (arc_seed >> 2) % 3u;
            const std::string wchamp = current_champion_sid("world");
            std::string f_opp = (!wchamp.empty() && wchamp != u.player.sid) ? wchamp : active_player_rival;
            if (f_opp.empty() || f_opp == u.player.sid) {
                auto p1 = pick_pool(1u, {}, 451u);
                if (!p1.empty()) f_opp = p1[0];
            }
            if (u.week == finale_week - 3) {
                // Build Week 1: Road to Finale kickoff — face-to-face hype + multi-man or ally clash!
                if (wm_var == 0u && show->roster_sids.size() >= 6u) {
                    auto p = pick_pool(3u, { f_opp }, 452u);
                    if (p.size() == 3u) {
                        arc_m.match_type = "fourway";
                        arc_m.team_a_sids = { u.player.sid };
                        arc_m.team_b_sids = { p[0] };
                        arc_m.extra_sids  = { p[1], p[2] };
                        arc_m.promo_kind  = "title_hype";
                        arc_m.story_tag   = "ROAD TO " + sc_info.finale_name + " - 4-WAY";
                        built_arc = true;
                    }
                } else {
                    auto p = pick_pool(1u, { f_opp }, 453u);
                    if (!p.empty()) {
                        arc_m.match_type  = "single";
                        arc_m.team_a_sids = { u.player.sid };
                        arc_m.team_b_sids = { p[0] };
                        arc_m.runin_sid   = f_opp;
                        arc_m.promo_kind  = (wm_var == 1u) ? "titantron" : "title_hype";
                        arc_m.story_tag   = "ROAD TO " + sc_info.finale_name + " - CONFRONTATION";
                        built_arc = true;
                    }
                }
            } else if (u.week == finale_week - 2) {
                // Build Week 2: Major Obstacle — 6-Man Tag War, Lumberjack Match, or Backstage Parking Lot Brawl!
                if (wm_var == 0u && show->roster_sids.size() >= 8u) {
                    auto p = pick_pool(4u, { f_opp }, 461u);
                    if (p.size() == 4u) {
                        arc_m.match_type  = "tag_6man";
                        arc_m.team_a_sids = { u.player.sid, p[0], p[1] };
                        arc_m.team_b_sids = { f_opp, p[2], p[3] };
                        arc_m.promo_kind  = "faction_war";
                        arc_m.story_tag   = sc_info.finale_name + " 6-MAN PREVIEW";
                        built_arc = true;
                    }
                } else if (wm_var == 1u && show->roster_sids.size() >= 10u) {
                    auto p = pick_pool(1u, { f_opp }, 462u);
                    if (!p.empty()) {
                        arc_m.match_type  = "lumberjack";
                        arc_m.team_a_sids = { u.player.sid };
                        arc_m.team_b_sids = { p[0] };
                        arc_m.runin_sid   = f_opp;
                        arc_m.promo_kind  = "titantron";
                        arc_m.story_tag   = sc_info.finale_name + " LUMBERJACK OBSTACLE";
                        built_arc = true;
                    }
                } else {
                    auto p = pick_pool(1u, { f_opp }, 463u);
                    if (!p.empty()) {
                        arc_m.match_type  = "single";
                        arc_m.stipulation = "backstage_parking";
                        arc_m.team_a_sids = { u.player.sid };
                        arc_m.team_b_sids = { p[0] };
                        arc_m.promo_kind  = "backstage_ambush";
                        arc_m.story_tag   = sc_info.finale_name + " BACKSTAGE AMBUSH";
                        built_arc = true;
                    }
                }
            } else if (u.week == finale_week - 1) {
                // Go-Home Show: 3D CONTRACT SIGNING CUTSCENE -> picks Finale stipulation!
                auto p = pick_pool(2u, { f_opp }, 471u);
                if (!p.empty()) {
                    arc_m.match_type  = "single";
                    arc_m.team_a_sids = { u.player.sid };
                    arc_m.team_b_sids = { p[0] };
                    arc_m.runin_sid   = f_opp;
                    arc_m.promo_kind  = "finale_contract";
                    arc_m.story_tag   = sc_info.finale_name + " CONTRACT SIGNING";
                    built_arc = true;
                }
            }
        }
        // (B) 5-ON-5 ELIMINATION BUILD (Survivor Series / WCW Road Wild / VPW All-Star Tag War: Wks 29-31!)
        else if (u.week >= sc_info.survivor_week - 3 && u.week <= sc_info.survivor_week - 1) {
            const uint32_t sv_var = (arc_seed >> 4) % 3u;
            const int build_step = u.week - (sc_info.survivor_week - 3); // 0=Wk29, 1=Wk30, 2=Wk31
            std::string rival_cap = active_player_rival;
            if (rival_cap.empty() || rival_cap == u.player.sid) {
                auto p1 = pick_pool(1u, {}, 291u);
                if (!p1.empty()) rival_cap = p1[0];
            }
            // Keep enemy_squad_sids populated for visual consistency across the build!
            if (u.player.enemy_squad_sids.size() < 4u) {
                std::set<std::string> ex = { rival_cap };
                for (const auto& a : u.player.squad_sids) ex.insert(a);
                for (const auto& e : u.player.enemy_squad_sids) ex.insert(e);
                auto ep = pick_pool(4u - u.player.enemy_squad_sids.size(), ex, 295u);
                for (const auto& s : ep) u.player.enemy_squad_sids.push_back(s);
            }
            // Pick 2 fresh unrecruited locker-room candidates for the 3D teammate recruitment cutscene!
            std::set<std::string> rec_ex = { rival_cap };
            for (const auto& a : u.player.squad_sids) rec_ex.insert(a);
            for (const auto& e : u.player.enemy_squad_sids) rec_ex.insert(e);
            auto cands = pick_pool(2u, rec_ex, uint32_t(300 + build_step * 17));

            if (build_step == 0) {
                // Week 29: First 3D Locker Room Recruitment + Singles/Tag Warmup!
                arc_m.promo_candidates = cands;
                arc_m.promo_kind = (cands.size() >= 2u) ? "survivor_recruit" : "faction_war";
                if (sv_var == 0u && !u.player.enemy_squad_sids.empty()) {
                    arc_m.match_type  = "single";
                    arc_m.team_a_sids = { u.player.sid };
                    arc_m.team_b_sids = { u.player.enemy_squad_sids[0] };
                    arc_m.runin_sid   = rival_cap;
                    arc_m.story_tag   = "5v5 TEAM RECRUITMENT (WK 1)";
                    built_arc = true;
                } else if (!cands.empty() && !u.player.enemy_squad_sids.empty()) {
                    arc_m.match_type  = "tag";
                    arc_m.team_a_sids = { u.player.sid, cands[0] };
                    arc_m.team_b_sids = { rival_cap, u.player.enemy_squad_sids[0] };
                    arc_m.story_tag   = "5v5 CAPTAINS TAG CLASH";
                    built_arc = true;
                }
            } else if (build_step == 1) {
                // Week 30: Second 3D Recruitment + 6-Man Tag Preview!
                std::vector<std::string> allies = u.player.squad_sids;
                std::set<std::string> ex = { rival_cap };
                for (const auto& a : allies) ex.insert(a);
                if (allies.size() < 2u) {
                    auto extra_a = pick_pool(2u - allies.size(), ex, 307u);
                    for (const auto& s : extra_a) { allies.push_back(s); ex.insert(s); }
                }
                std::vector<std::string> foes;
                if (!rival_cap.empty()) foes.push_back(rival_cap);
                for (const auto& e : u.player.enemy_squad_sids) {
                    if (foes.size() >= 3u) break;
                    if (!ex.count(e) && !sid_in_vec(foes, e)) { foes.push_back(e); ex.insert(e); }
                }
                if (foes.size() < 3u) {
                    auto ef = pick_pool(3u - foes.size(), ex, 311u);
                    for (const auto& s : ef) foes.push_back(s);
                }
                if (allies.size() >= 2u && foes.size() >= 3u) {
                    arc_m.match_type  = "tag_6man";
                    arc_m.team_a_sids = { u.player.sid, allies[0], allies[1] };
                    arc_m.team_b_sids = { foes[0], foes[1], foes[2] };
                    if (u.player.squad_sids.size() < 4u && cands.size() >= 2u) {
                        arc_m.promo_candidates = cands;
                        arc_m.promo_kind = "survivor_recruit";
                    } else {
                        arc_m.promo_kind = "faction_war";
                    }
                    arc_m.story_tag = "6-MAN 5v5 SQUAD PREVIEW";
                    built_arc = true;
                }
            } else {
                // Week 31 (Go-Home): 8-Man Tag War (4v4) OR Lumberjack War + Live 3D Titantron Faction Confrontation!
                if (sv_var != 1u && show->roster_sids.size() >= 10u) {
                    std::vector<std::string> allies = u.player.squad_sids;
                    std::set<std::string> ex = { rival_cap };
                    for (const auto& a : allies) ex.insert(a);
                    if (allies.size() < 3u) {
                        auto ea = pick_pool(3u - allies.size(), ex, 317u);
                        for (const auto& s : ea) { allies.push_back(s); ex.insert(s); }
                    }
                    std::vector<std::string> foes = { rival_cap };
                    for (const auto& e : u.player.enemy_squad_sids) {
                        if (foes.size() >= 4u) break;
                        if (!ex.count(e) && !sid_in_vec(foes, e)) { foes.push_back(e); ex.insert(e); }
                    }
                    if (foes.size() < 4u) {
                        auto ef = pick_pool(4u - foes.size(), ex, 323u);
                        for (const auto& s : ef) foes.push_back(s);
                    }
                    if (allies.size() >= 3u && foes.size() >= 4u) {
                        arc_m.match_type  = "tag_8man";
                        arc_m.team_a_sids = { u.player.sid, allies[0], allies[1], allies[2] };
                        arc_m.team_b_sids = { foes[0], foes[1], foes[2], foes[3] };
                        arc_m.promo_kind  = "faction_war";
                        arc_m.story_tag   = "8-MAN GO-HOME FACTION WAR";
                        built_arc = true;
                    }
                }
                if (!built_arc && show->roster_sids.size() >= 10u) {
                    arc_m.match_type  = "lumberjack";
                    arc_m.team_a_sids = { u.player.sid };
                    arc_m.team_b_sids = { rival_cap };
                    arc_m.promo_kind  = "faction_war";
                    arc_m.story_tag   = "5v5 CAPTAINS LUMBERJACK WAR";
                    built_arc = true;
                }
            }
        }
        // (C) RUMBLE / WCW WORLD WAR 3 / VPW WORLD GRAND PRIX QUALIFYING SERIES (3 Weeks Before Rumble!)
        else if (u.week >= sc_info.rumble_week - 3 && u.week <= sc_info.rumble_week - 1 &&
                 current_champion_sid("world") != u.player.sid) {
            const uint32_t rr_var = (arc_seed >> 6) % 3u;
            const int step = u.week - (sc_info.rumble_week - 3); // 0, 1, 2
            if (!u.player.rumble_qualified && (step == 0 || step == 1)) {
                // Qualifier for guaranteed late #28 Rumble entry advantage!
                if ((rr_var == 0u || step == 1) && show->roster_sids.size() >= 8u) {
                    auto p = pick_pool(5u, {}, uint32_t(370 + step * 13));
                    if (p.size() == 5u) {
                        arc_m.match_type  = "six_pack";
                        arc_m.stipulation = "rumble_qual";
                        arc_m.team_a_sids = { u.player.sid };
                        arc_m.team_b_sids = { p[0] };
                        arc_m.extra_sids  = { p[1], p[2], p[3], p[4] };
                        arc_m.promo_kind  = "rumble_qualifier";
                        arc_m.story_tag   = sc_info.rumble_name + " 6-PACK QUALIFIER";
                        built_arc = true;
                    }
                } else if (rr_var == 1u && show->roster_sids.size() >= 6u) {
                    auto p = pick_pool(3u, {}, uint32_t(375 + step * 13));
                    if (p.size() == 3u) {
                        arc_m.match_type  = "fourway";
                        arc_m.stipulation = "rumble_qual";
                        arc_m.team_a_sids = { u.player.sid };
                        arc_m.team_b_sids = { p[0] };
                        arc_m.extra_sids  = { p[1], p[2] };
                        arc_m.promo_kind  = "rumble_qualifier";
                        arc_m.story_tag   = sc_info.rumble_name + " 4-WAY QUALIFIER";
                        built_arc = true;
                    }
                } else {
                    auto p = pick_pool(1u, {}, uint32_t(381 + step * 13));
                    if (!p.empty()) {
                        arc_m.match_type  = "single";
                        arc_m.stipulation = "rumble_qual";
                        arc_m.team_a_sids = { u.player.sid };
                        arc_m.team_b_sids = { p[0] };
                        arc_m.promo_kind  = "rumble_qualifier";
                        arc_m.story_tag   = sc_info.rumble_name + " QUALIFIER";
                        built_arc = true;
                    }
                }
            } else if (step == 2 && show->roster_sids.size() >= 10u) {
                // Go-Home Show before Rumble / WW3 / Grand Prix: 8-MAN OVER-THE-TOP BATTLE ROYAL PREVIEW!
                auto p = pick_pool(7u, {}, 391u);
                if (p.size() == 7u) {
                    arc_m.match_type  = "battle_royal_8";
                    arc_m.team_a_sids = { u.player.sid };
                    arc_m.team_b_sids = { p[0] };
                    arc_m.extra_sids  = { p[1], p[2], p[3], p[4], p[5], p[6] };
                    arc_m.promo_kind  = "rumble_qualifier";
                    arc_m.story_tag   = "8-MAN " + sc_info.rumble_name + " PREVIEW";
                    built_arc = true;
                }
            }
        }
        // (D) BRACKET QUALIFYING SERIES (KOTR / WCW Uncensored / VPW Champion Carnival: Wks 9-11!)
        else if (u.week >= sc_info.bracket_week - 3 && u.week <= sc_info.bracket_week - 1) {
            const uint32_t br_var = (arc_seed >> 8) % 3u;
            const int step = u.week - (sc_info.bracket_week - 3);
            if (!u.player.kotr_qualified && (step == 0 || step == 2)) {
                if (br_var == 0u && show->roster_sids.size() >= 8u) {
                    auto p = pick_pool(5u, {}, uint32_t(91 + step * 11));
                    if (p.size() == 5u) {
                        arc_m.match_type  = "six_pack";
                        arc_m.stipulation = "kotr_qual";
                        arc_m.team_a_sids = { u.player.sid };
                        arc_m.team_b_sids = { p[0] };
                        arc_m.extra_sids  = { p[1], p[2], p[3], p[4] };
                        arc_m.promo_kind  = "ring_callout";
                        arc_m.story_tag   = sc_info.bracket_name + " 6-PACK QUALIFIER";
                        built_arc = true;
                    }
                } else if (br_var == 1u) {
                    auto p = pick_pool(2u, {}, uint32_t(95 + step * 11));
                    if (p.size() == 2u) {
                        arc_m.match_type  = "triple";
                        arc_m.stipulation = "kotr_qual";
                        arc_m.team_a_sids = { u.player.sid };
                        arc_m.team_b_sids = { p[0] };
                        arc_m.extra_sids  = { p[1] };
                        arc_m.promo_kind  = "titantron";
                        arc_m.story_tag   = sc_info.bracket_name + " TRIPLE QUALIFIER";
                        built_arc = true;
                    }
                } else {
                    auto p = pick_pool(1u, {}, uint32_t(99 + step * 11));
                    if (!p.empty()) {
                        arc_m.match_type  = "single";
                        arc_m.stipulation = (sc_id == "wcw") ? "backstage_boiler" : "kotr_qual";
                        arc_m.team_a_sids = { u.player.sid };
                        arc_m.team_b_sids = { p[0] };
                        arc_m.promo_kind  = (sc_id == "wcw") ? "backstage_ambush" : "ring_callout";
                        arc_m.story_tag   = sc_info.bracket_name + " QUALIFIER";
                        built_arc = true;
                    }
                }
            }
        }
        // (E) SUMMER TENTPOLE BUILD (SummerSlam / VPW Summer Festival)
        else if (sc_info.summer_shot_week > 0 && (u.week == sc_info.summer_shot_week - 2 || u.week == sc_info.summer_shot_week - 1)) {
            const uint32_t sm_var = (arc_seed >> 10) % 3u;
            if (sm_var != 2u && show->roster_sids.size() >= 8u && u.week == sc_info.summer_shot_week - 1) {
                std::set<std::string> ex;
                std::string riv = active_player_rival;
                if (!riv.empty()) ex.insert(riv);
                auto p = pick_pool(riv.empty() ? 5u : 4u, ex, 191u);
                if (p.size() >= (riv.empty() ? 5u : 4u)) {
                    arc_m.match_type  = "tag_6man";
                    arc_m.team_a_sids = { u.player.sid, p[0], p[1] };
                    arc_m.team_b_sids = riv.empty()
                        ? std::vector<std::string>{ p[2], p[3], p[4] }
                        : std::vector<std::string>{ riv, p[2], p[3] };
                    arc_m.promo_kind  = "faction_war";
                    if (sc_id == "wcw") arc_m.story_tag = "WCW vs nWo 6-MAN WAR";
                    else if (sc_id == "vpw") arc_m.story_tag = "SUMMER STADIUM 6-MAN PREVIEW";
                    else arc_m.story_tag = "SUMMERSLAM 6-MAN MAIN EVENT";
                    built_arc = true;
                }
            } else if (sm_var == 2u && u.week == sc_info.summer_shot_week - 1) {
                auto p = pick_pool(3u, {}, 197u);
                if (p.size() == 3u) {
                    arc_m.match_type  = "fourway";
                    arc_m.team_a_sids = { u.player.sid };
                    arc_m.team_b_sids = { p[0] };
                    arc_m.extra_sids  = { p[1], p[2] };
                    arc_m.promo_kind  = "titantron";
                    arc_m.story_tag   = "SUMMER CONTENDERS 4-WAY";
                    built_arc = true;
                }
            }
        }
        // (F) VPW REAL WORLD TAG LEAGUE BUILD (Wks 41-43)!
        else if (sc_id == "vpw" && u.week >= 41 && u.week <= 43 && show->roster_sids.size() >= 8u) {
            auto p = pick_pool(5u, {}, uint32_t(411 + u.week));
            if (p.size() == 5u) {
                arc_m.match_type  = "tag_6man";
                arc_m.team_a_sids = { u.player.sid, p[0], p[1] };
                arc_m.team_b_sids = { p[2], p[3], p[4] };
                arc_m.promo_kind  = (u.week == 43) ? "faction_war" : "ring_callout";
                arc_m.story_tag   = "TAG LEAGUE 6-MAN PREVIEW";
                built_arc = true;
            }
        }

        if (built_arc && !arc_m.team_a_sids.empty() && !arc_m.team_b_sids.empty()) {
            arc_m.is_main_event = true;
            tag_player(arc_m);
            mark_booked(arc_m);
            card.matches.push_back(std::move(arc_m));
            player_booked = true;
        }
    }

    // ---- 2. Book Active Rivalries (PPV Blowoffs + Authentic WM2000 TV Feud Pacing!) ----
    // On PPVs: every active rivalry clashes head-to-head (with title & blowoff stipulations).
    // On Weekly TV: DO NOT repeat the same 1-on-1 rivalry every show! Instead:
    //   - Week 2 RAW: Tag Team showdown (Player & Ally vs Rival & Ally) to build heat!
    //   - Week 1/3 RAW & Sunday Night Heat: Player faces fresh roster/faction opponents in Section 3
    //     with rival run-ins & promos, saving the direct 1-on-1 blowoff for the Week 4 PPV!
    for (size_t r_idx = 0; r_idx < u.rivalries.size(); r_idx++) {
        const auto& r = u.rivalries[r_idx];
        if (!r.active || r.side_a_sids.empty() || r.side_b_sids.empty()) continue;
        bool conflict = false;
        for (const auto& s : r.side_a_sids) if (booked.count(s)) conflict = true;
        for (const auto& s : r.side_b_sids) if (booked.count(s)) conflict = true;
        if (conflict) continue;

        const bool is_player_feud = u.player.active &&
            (sid_in_vec(r.side_a_sids, u.player.sid) || sid_in_vec(r.side_b_sids, u.player.sid));
        const bool is_tag_feud = (r.side_a_sids.size() >= 2u && r.side_b_sids.size() >= 2u);

        if (!show->is_ppv) {
            const int recent_hits = count_recent_meetings(r.side_a_sids[0], r.side_b_sids[0], 4u);
            if (is_player_feud) {
                // On Weekly TV, only put the rival directly across the ring as a Week 2 RAW Tag Clash
                // (or an existing tag feud when they haven't met recently); never repeat 1-on-1 week after week!
                if (is_tag_feud) {
                    if (!is_raw || recent_hits > 0) continue;
                } else if (is_raw && wim == 2 && recent_hits == 0) {
                    // Authentic WM2000 Week 2 RAW Tag Main Event: Player + Ally vs Rival + Aligned Peer/Stablemate!
                    const std::string rival = sid_in_vec(r.side_a_sids, u.player.sid) ? r.side_b_sids[0] : r.side_a_sids[0];
                    std::set<std::string> ex = { u.player.sid, rival };
                    std::string p_ally = (!u.player.partner_sid.empty() && !booked.count(u.player.partner_sid) && u.player.partner_sid != rival)
                        ? u.player.partner_sid : pick_tag_ally(u.player.sid, ex, 3u);
                    if (!p_ally.empty()) ex.insert(p_ally);
                    std::string r_ally = pick_tag_ally(rival, ex, 7u);
                    if (!p_ally.empty() && !r_ally.empty()) {
                        ScheduledMatch tm;
                        tm.match_id = show->id + "_y" + std::to_string(u.year) + "_w" + std::to_string(u.week) + "_m" + std::to_string(mid++);
                        tm.arena_id = show->arena_id;
                        tm.rivalry_id = r.id;
                        tm.match_type = "tag";
                        tm.team_a_sids = { u.player.sid, p_ally };
                        tm.team_b_sids = { rival, r_ally };
                        tm.promo_kind = (r.intensity >= 55) ? "titantron" : "ring_callout";
                        tag_player(tm);
                        player_booked = true;
                        mark_booked(tm);
                        card.matches.push_back(std::move(tm));
                    }
                    continue;
                } else {
                    // Save the direct 1-on-1 confrontation for the PPV! Section 3 will book a fresh opponent.
                    continue;
                }
            } else {
                // Background CPU rivalries: only clash head-to-head occasionally on TV (never back-to-back).
                if (recent_hits > 0 || (((u.week + idx + static_cast<int>(r_idx)) % 3) != 0)) continue;
            }
        }

        ScheduledMatch m;
        m.match_id = show->id + "_y" + std::to_string(u.year) + "_w" + std::to_string(u.week) + "_m" + std::to_string(mid++);
        m.arena_id = show->arena_id;
        m.rivalry_id = r.id;
        m.team_a_sids = r.side_a_sids;
        m.team_b_sids = r.side_b_sids;
        m.match_type = is_tag_feud ? "tag" : "single";

        // Championship on the line on PPVs (or Hardcore 24/7 defense)
        if (!r.title_id.empty()) {
            const std::string holder = current_champion_sid(r.title_id);
            const bool holder_in = sid_in_vec(r.side_a_sids, holder) || sid_in_vec(r.side_b_sids, holder);
            if (holder_in && (show->is_ppv || r.title_id == "hardcore")) {
                m.title_id = r.title_id;
            }
        }

        // Escalate stipulation & cutscene based on feud heat (plus WCW Halloween Havoc Spin-the-Wheel)!
        if (show->is_ppv && sc_id == "wcw" && show->ppv_week == 40 && is_player_feud) {
            static constexpr const char* kWheelStips[4] = { "cage", "falls_anywhere", "no_dq", "ladder" };
            const std::string wstip = kWheelStips[(arc_seed ^ uint32_t(u.week)) % 4u];
            if (wstip == "cage" || wstip == "ladder") m.match_type = wstip;
            else m.stipulation = wstip;
            m.story_tag = "SPIN THE WHEEL, MAKE THE DEAL";
            m.promo_kind = "backstage_ambush";
        } else if (show->is_ppv && r.intensity >= 60) {
            const std::string stip = r.blowoff_stip.empty() ? "no_dq" : r.blowoff_stip;
            if (stip == "cage" || stip == "ladder" || stip == "ironman") m.match_type = stip;
            else m.stipulation = stip;
            if (is_player_feud) m.promo_kind = m.title_id.empty() ? "ring_callout" : "title_hype";
        } else if (is_player_feud) {
            if (r.intensity >= 65) m.promo_kind = "titantron";
            else if (r.intensity >= 45) m.promo_kind = ((seed & 1u) ? "backstage_ambush" : "ring_callout");
        }

        tag_player(m);
        if (m.involves_player) player_booked = true;
        mark_booked(m);
        card.matches.push_back(std::move(m));
    }

    // ---- 3. Ensure Player ALWAYS Has a Fresh, Varied Match on Tonight's Show! ----
    if (u.player.active && !u.player.sid.empty() && !player_booked) {
        ScheduledMatch pm;
        pm.match_id = show->id + "_y" + std::to_string(u.year) + "_w" + std::to_string(u.week) + "_player";
        pm.arena_id = show->arena_id;
        pm.involves_player = true;

        const std::set<std::string> recent_opps = recent_opponents_of(u.player.sid, 4u);
        const auto ranks = universe_power_rankings(show->id, 28u);

        // Helper: pick a fresh opponent avoiding recent shows, opposite division, & (on TV) the player's PPV rival!
        const bool pm_p_fem = is_female_wrestler_id(arcade_wrestlers_id_for_sid(u.player.sid));
        auto pick_fresh_opp = [&](bool avoid_rival, const std::set<std::string>& extra_ex) -> std::string {
            auto eligible = [&](const std::string& c, bool strict_recent, bool strict_rival, bool strict_div) -> bool {
                if (c.empty() || c == u.player.sid || c == u.player.partner_sid) return false;
                if (booked.count(c) || extra_ex.count(c)) return false;
                if (strict_div && !pm_p_fem && is_female_wrestler_id(arcade_wrestlers_id_for_sid(c))) return false;
                if (strict_rival && avoid_rival && !active_player_rival.empty() && c == active_player_rival) return false;
                if (strict_recent && recent_opps.count(c)) return false;
                return true;
            };
            // Pass 1: fresh (not in last 4 shows), same division, & not PPV rival
            for (size_t k = 0; k < ranks.size(); k++) {
                const auto& cand = ranks[(k + seed) % ranks.size()].wrestler_sid;
                if (eligible(cand, true, true, true)) return cand;
            }
            for (size_t k = 0; k < show->roster_sids.size(); k++) {
                const auto& cand = show->roster_sids[(k + seed) % show->roster_sids.size()];
                if (eligible(cand, true, true, true)) return cand;
            }
            // Pass 2: allow older recent opponents, still same division & avoid immediate PPV rival on TV
            for (size_t k = 0; k < ranks.size(); k++) {
                const auto& cand = ranks[(k + seed) % ranks.size()].wrestler_sid;
                if (eligible(cand, false, true, true)) return cand;
            }
            // Pass 3: last resort any unbooked roster member
            for (const auto& s : show->roster_sids) {
                if (eligible(s, false, false, false)) return s;
            }
            return {};
        };

        // Check if player is champion and needs a PPV defense, or #1/#2 contender earning a PPV title shot!
        std::string title_for_match;
        for (const char* b : { "world", "ic", "european", "hardcore", "lightheavy", "womens", "tag" }) {
            if (player_holds_title(u.player.sid, b) && (show->is_ppv || std::string(b) == "hardcore")) {
                title_for_match = b;
                break;
            }
        }
        if (title_for_match.empty() && show->is_ppv) {
            const int rank = universe_player_rank_for_title(u.player.target_title);
            const bool kotr_shot = (sc_info.summer_shot_week > 0 && show->ppv_week == sc_info.summer_shot_week && u.player.kotr_winner_sid == u.player.sid);
            if (rank <= 2 || kotr_shot) {
                title_for_match = kotr_shot ? "world" : u.player.target_title;
            }
        }

        if (title_for_match == "tag" && !u.player.partner_sid.empty()) {
            pm.match_type = "tag";
            pm.title_id = "tag";
            pm.team_a_sids = { u.player.sid, u.player.partner_sid };
            std::string c2;
            const std::string c1 = current_champion_sid("tag", &c2);
            if (!c1.empty() && c1 != u.player.sid && c1 != u.player.partner_sid) {
                pm.team_b_sids.push_back(c1);
                if (!c2.empty()) pm.team_b_sids.push_back(c2);
            }
            for (const auto& s : show->roster_sids) {
                if (pm.team_b_sids.size() >= 2u) break;
                if (!booked.count(s) && s != u.player.sid && s != u.player.partner_sid && !sid_in_vec(pm.team_b_sids, s))
                    pm.team_b_sids.push_back(s);
            }
            pm.promo_kind = "title_hype";
        } else if (!title_for_match.empty() && title_for_match != "tag") {
            pm.match_type = "single";
            pm.title_id = title_for_match;
            pm.team_a_sids = { u.player.sid };
            const std::string champ = current_champion_sid(title_for_match);
            std::string opp = (champ != u.player.sid && !champ.empty()) ? champ : "";
            if (opp.empty()) {
                const auto cont = universe_title_contenders(title_for_match, 8u);
                for (const auto& c : cont) {
                    if (c.wrestler_sid != u.player.sid && !booked.count(c.wrestler_sid) && !recent_opps.count(c.wrestler_sid)) {
                        opp = c.wrestler_sid; break;
                    }
                }
                if (opp.empty()) {
                    for (const auto& c : cont) if (c.wrestler_sid != u.player.sid && !booked.count(c.wrestler_sid)) { opp = c.wrestler_sid; break; }
                }
            }
            if (opp.empty()) opp = pick_fresh_opp(false, {});
            if (!opp.empty()) pm.team_b_sids = { opp };
            if (title_for_match == "hardcore") pm.stipulation = "falls_anywhere";
            pm.promo_kind = "title_hype";
        } else if (!u.player.partner_sid.empty() && !booked.count(u.player.partner_sid) && ((u.week + idx) % 2 == 0)) {
            // Tag Team chemistry match when player has a partner!
            pm.match_type = "tag";
            pm.team_a_sids = { u.player.sid, u.player.partner_sid };
            std::set<std::string> ex;
            for (int k = 0; k < 2; k++) {
                std::string o = pick_fresh_opp(!show->is_ppv, ex);
                if (!o.empty()) { pm.team_b_sids.push_back(o); ex.insert(o); }
            }
        } else if (!show->is_ppv && is_raw && wim == 3 && (seed % 3u) == 0u) {
            // Go-Home RAW #1 Contender / Triple Threat Showcase!
            pm.match_type = "triple";
            pm.team_a_sids = { u.player.sid };
            std::string o1 = pick_fresh_opp(true, {});
            std::set<std::string> ex;
            if (!o1.empty()) { pm.team_b_sids = { o1 }; ex.insert(o1); }
            std::string o2 = pick_fresh_opp(true, ex);
            if (!o2.empty()) pm.extra_sids = { o2 };
            else pm.match_type = "single";
        } else {
            // Fresh Singles / Faction-Ally / Stipulation Showcase!
            pm.match_type = "single";
            pm.team_a_sids = { u.player.sid };
            std::string opp;
            // On Week 1 RAW, prefer facing a faction stablemate of your rival (classic Attitude Era storytelling!)
            if (!show->is_ppv && is_raw && wim == 1 && !active_player_rival.empty()) {
                std::set<std::string> ex = recent_opps;
                ex.insert(u.player.sid);
                ex.insert(active_player_rival);
                opp = find_faction_ally(active_player_rival, ex);
            }
            if (opp.empty()) opp = pick_fresh_opp(!show->is_ppv, {});
            if (!opp.empty()) pm.team_b_sids = { opp };

            // Sprinkle authentic Attitude Era TV stipulations cleanly without spamming them
            if (u.player.target_title == "hardcore") {
                pm.stipulation = ((seed % 3u) == 0u) ? "backstage_pool" : "falls_anywhere";
            } else if (!show->is_ppv && is_raw && wim == 3 && active_player_riv_heat >= 60) {
                pm.stipulation = ((seed & 1u) ? "no_dq" : "falls_anywhere");
            } else if (!show->is_ppv && !is_raw && (seed % 5u) == 0u) {
                pm.stipulation = "no_dq";
            }
        }

        if (!pm.team_a_sids.empty() && !pm.team_b_sids.empty()) {
            // Tie the match to the player's active rivalry via run-in or go-home promo on RAW!
            if (!active_player_rival.empty() && !sid_in_vec(pm.team_b_sids, active_player_rival)) {
                if (active_player_riv_heat >= 50 && (is_raw || (seed & 1u))) {
                    pm.runin_sid = active_player_rival;
                }
                if (pm.promo_kind.empty() && is_raw && wim == 3 && active_player_riv_heat >= 45) {
                    pm.promo_kind = (seed & 1u) ? "backstage_ambush" : "titantron";
                }
            }
            mark_booked(pm);
            card.matches.push_back(std::move(pm));
            player_booked = true;
        }
    }

    // ---- 4. Fill Remaining Card Slots (4 Weekly / 6 PPV) with Rotated, Non-Repeating Matchups ----
    const size_t target_matches = show->is_ppv ? 6u : 4u;
    if (show->is_ppv) {
        // Book unbooked championship defenses onto the PPV undercard (including Tag Team Championship!).
        for (const auto& bid : show->title_ids) {
            if (card.matches.size() >= target_matches) break;
            bool already = false;
            for (const auto& em : card.matches) if (em.title_id == bid) already = true;
            if (already) continue;
            if (bid == "tag") {
                std::string c2;
                const std::string c1 = current_champion_sid("tag", &c2);
                if (c1.empty() || c2.empty() || booked.count(c1) || booked.count(c2)) continue;
                std::vector<std::string> chall;
                // Prefer player + partner if unbooked and chemistry >= 60 or targeting Tag belts!
                if (u.player.active && !u.player.partner_sid.empty() &&
                    !booked.count(u.player.sid) && !booked.count(u.player.partner_sid) &&
                    u.player.sid != c1 && u.player.sid != c2 &&
                    u.player.partner_sid != c1 && u.player.partner_sid != c2 &&
                    (u.player.target_title == "tag" || u.player.partner_chemistry >= 60)) {
                    chall = { u.player.sid, u.player.partner_sid };
                }
                // Next prefer an unbooked authentic faction pair!
                if (chall.size() < 2u) {
                    for (const auto& f : u.factions) {
                        std::vector<std::string> mems;
                        for (const auto& ms : f.member_sids) {
                            if (!booked.count(ms) && ms != c1 && ms != c2 && sid_in_vec(show->roster_sids, ms)) mems.push_back(ms);
                        }
                        if (mems.size() >= 2u) { chall = { mems[0], mems[1] }; break; }
                    }
                }
                if (chall.size() < 2u) {
                    const auto cont = universe_title_contenders("tag", 12u);
                    for (const auto& e : cont) {
                        if (e.wrestler_sid != c1 && e.wrestler_sid != c2 && !booked.count(e.wrestler_sid) &&
                            !sid_in_vec(chall, e.wrestler_sid)) {
                            chall.push_back(e.wrestler_sid);
                            if (chall.size() >= 2u) break;
                        }
                    }
                }
                if (chall.size() == 2u) {
                    ScheduledMatch tm;
                    tm.match_id = show->id + "_y" + std::to_string(u.year) + "_t_tag";
                    tm.match_type = "tag";
                    tm.arena_id = show->arena_id;
                    tm.title_id = "tag";
                    tm.team_a_sids = chall;
                    tm.team_b_sids = { c1, c2 };
                    tag_player(tm);
                    if (tm.involves_player) { tm.promo_kind = "title_hype"; player_booked = true; }
                    mark_booked(tm);
                    card.matches.push_back(std::move(tm));
                }
                continue;
            }
            const std::string champ = current_champion_sid(bid);
            if (champ.empty() || booked.count(champ)) continue;
            std::string chall;
            const auto cont = universe_title_contenders(bid, 8u);
            for (const auto& c : cont) {
                if (c.wrestler_sid != champ && !booked.count(c.wrestler_sid) && count_recent_meetings(champ, c.wrestler_sid, 3u) == 0) {
                    chall = c.wrestler_sid; break;
                }
            }
            if (chall.empty()) {
                for (const auto& c : cont) if (c.wrestler_sid != champ && !booked.count(c.wrestler_sid)) { chall = c.wrestler_sid; break; }
            }
            if (chall.empty()) continue;
            ScheduledMatch tm;
            tm.match_id = show->id + "_y" + std::to_string(u.year) + "_t_" + bid;
            tm.match_type = "single";
            tm.arena_id = show->arena_id;
            tm.title_id = bid;
            tm.team_a_sids = { chall };
            tm.team_b_sids = { champ };
            if (bid == "hardcore") tm.stipulation = "falls_anywhere";
            tag_player(tm);
            mark_booked(tm);
            card.matches.push_back(std::move(tm));
        }
    }

    // Build rotated unbooked pool so undercard matchups vary freshly every single show!
    const auto ranks = universe_power_rankings(show->id, 32u);
    std::vector<std::string> avail;
    avail.reserve(ranks.size());
    for (const auto& e : ranks) {
        if (!booked.count(e.wrestler_sid)) avail.push_back(e.wrestler_sid);
    }
    if (!avail.empty()) {
        const size_t rot = static_cast<size_t>(seed % avail.size());
        std::rotate(avail.begin(), avail.begin() + static_cast<ptrdiff_t>(rot), avail.end());
    }

    // Optionally add 1 fresh Tag Team bout on weekly TV cards when none is booked yet!
    bool has_tag = false;
    for (const auto& cm : card.matches) if (cm.match_type == "tag") has_tag = true;
    if (!show->is_ppv && !has_tag && card.matches.size() < target_matches && avail.size() >= 4u && (((u.week + idx) & 1) == 1)) {
        std::vector<std::string> ta, tb;
        // Prefer an authentic unbooked Attitude Era tag faction if available!
        for (const auto& f : u.factions) {
            std::vector<std::string> mems;
            for (const auto& ms : f.member_sids) {
                if (!booked.count(ms) && sid_in_vec(avail, ms)) mems.push_back(ms);
            }
            if (mems.size() >= 2u) {
                if (ta.empty()) ta = { mems[0], mems[1] };
                else if (tb.empty()) { tb = { mems[0], mems[1] }; break; }
            }
        }
        for (const auto& s : avail) {
            if (ta.size() < 2u && !sid_in_vec(ta, s) && !sid_in_vec(tb, s)) ta.push_back(s);
            else if (tb.size() < 2u && !sid_in_vec(ta, s) && !sid_in_vec(tb, s)) tb.push_back(s);
            if (ta.size() == 2u && tb.size() == 2u) break;
        }
        if (ta.size() == 2u && tb.size() == 2u) {
            ScheduledMatch tm;
            tm.match_id = show->id + "_y" + std::to_string(u.year) + "_w" + std::to_string(u.week) + "_m" + std::to_string(mid++);
            tm.match_type = "tag";
            tm.arena_id = show->arena_id;
            tm.team_a_sids = ta;
            tm.team_b_sids = tb;
            tag_player(tm);
            mark_booked(tm);
            card.matches.push_back(std::move(tm));
        }
    }

    size_t a_idx = 0;
    while (card.matches.size() < target_matches && a_idx < avail.size()) {
        const std::string& a = avail[a_idx++];
        if (booked.count(a)) continue;
        // Find an unbooked partner who hasn't faced `a` in the last 3 shows!
        std::string b;
        for (size_t j = a_idx; j < avail.size(); j++) {
            const std::string& cand = avail[j];
            if (booked.count(cand) || cand == a) continue;
            if (count_recent_meetings(a, cand, 3u) == 0) { b = cand; break; }
        }
        if (b.empty()) {
            for (size_t j = a_idx; j < avail.size(); j++) {
                const std::string& cand = avail[j];
                if (!booked.count(cand) && cand != a) { b = cand; break; }
            }
        }
        if (b.empty()) break;
        ScheduledMatch m;
        m.match_id = show->id + "_y" + std::to_string(u.year) + "_w" + std::to_string(u.week) + "_m" + std::to_string(mid++);
        m.match_type = "single";
        m.arena_id = show->arena_id;
        m.team_a_sids = { a };
        m.team_b_sids = { b };
        tag_player(m);
        mark_booked(m);
        card.matches.push_back(std::move(m));
    }

    // Put Main Event at the end of the card!
    if (!card.matches.empty()) {
        int me_idx = -1;
        for (int i = 0; i < static_cast<int>(card.matches.size()); i++) {
            if (card.matches[size_t(i)].is_main_event) { me_idx = i; break; }
        }
        if (me_idx < 0) {
            // Prefer World Title match, then player's match on PPV, then last match.
            for (int i = 0; i < static_cast<int>(card.matches.size()); i++) {
                if (card.matches[size_t(i)].title_id == "world") { me_idx = i; break; }
            }
            if (me_idx < 0) {
                for (int i = 0; i < static_cast<int>(card.matches.size()); i++) {
                    if (card.matches[size_t(i)].involves_player && (!card.matches[size_t(i)].title_id.empty() || show->is_ppv)) {
                        me_idx = i; break;
                    }
                }
            }
            if (me_idx < 0) me_idx = static_cast<int>(card.matches.size()) - 1;
            card.matches[size_t(me_idx)].is_main_event = true;
        }
        if (me_idx != static_cast<int>(card.matches.size()) - 1) {
            ScheduledMatch me = std::move(card.matches[size_t(me_idx)]);
            card.matches.erase(card.matches.begin() + me_idx);
            card.matches.push_back(std::move(me));
        }
    }

    u.current_card = std::move(card);
    universe_emit_event({ "show_start", u.year, u.week, show->id, "", {}, {} });
}

void universe_record_match_outcome(const std::vector<std::string>& winner_sids,
                                   const std::vector<std::string>& loser_sids,
                                   bool is_draw,
                                   const std::string& title_id,
                                   int match_index,
                                   const std::string& finish_method,
                                   int rating) {
    auto& u = universe();
    if (!u.initialized) universe_init_default();

    std::string resolved_title = title_id;
    std::string stip_used;
    std::string mtype_used = "single";
    bool was_main_event = false;
    bool was_player_match = false;

    if (match_index >= 0 && static_cast<size_t>(match_index) < u.current_card.matches.size()) {
        auto& sm = u.current_card.matches[static_cast<size_t>(match_index)];
        sm.completed = true;
        sm.is_draw = is_draw;
        sm.winner_sids = winner_sids;
        sm.loser_sids = loser_sids;
        sm.finish_method = finish_method.empty() ? "Pinfall" : finish_method;
        sm.rating = std::clamp(rating, 20, 100);
        if (resolved_title.empty()) resolved_title = sm.title_id;
        stip_used = sm.stipulation;
        mtype_used = sm.match_type;
        was_main_event = sm.is_main_event;
        was_player_match = sm.involves_player;
    }

    // 1. Update wrestler career W-L-D & momentum in save_store.
    save_store_record_match_result(winner_sids, loser_sids, is_draw);

    // 2. Handle Championship Title Change or Defense!
    const auto sc_now = scaffold_info_for(u.config.scaffold_id);
    if (!resolved_title.empty() && !is_draw && !winner_sids.empty()) {
        std::string cur_p;
        const std::string cur_h = current_champion_sid(resolved_title, &cur_p);
        const bool retained = (cur_h == winner_sids[0]) ||
            (!cur_p.empty() && sid_in_vec(winner_sids, cur_p) && sid_in_vec(winner_sids, cur_h));
        if (retained) {
            auto& cts = u.career_titles[resolved_title];
            if (cts.holder_sid.empty()) { cts.holder_sid = cur_h; cts.partner_sid = cur_p; cts.days = 1; }
            cts.defenses++;
            if (scaffold_syncs_global_belts(u)) save_store_record_title_defense(resolved_title);
            universe_add_news("TITLE",
                universe_wrestler_display_name(winner_sids[0]) + " RETAINS " + universe_title_display_name(resolved_title) + "!",
                "Successful defense at " + u.current_card.show_name + " via " + (finish_method.empty() ? "Pinfall" : finish_method) + ".");
        } else {
            const std::string new_partner = (resolved_title == "tag" && winner_sids.size() >= 2) ? winner_sids[1] : "";
            const int hcos = (winner_sids[0] == u.player.sid) ? u.player.costume : 0;
            u.career_titles[resolved_title] = CareerTitleState{ winner_sids[0], new_partner, 1, 0 };
            if (scaffold_syncs_global_belts(u)) {
                save_store_record_title_change(resolved_title, winner_sids[0], hcos, new_partner, 0, u.week, u.year);
            }
            universe_add_news("TITLE",
                "NEW CHAMPION! " + universe_wrestler_display_name(winner_sids[0]) + " WINS " + universe_title_display_name(resolved_title) + "!",
                "Defeated " + (cur_h.empty() ? "the field" : universe_wrestler_display_name(cur_h)) + " at " + u.current_card.show_name + "!");
            // Auto-advance player's ladder target when they win their target belt!
            if (u.player.active && sid_in_vec(winner_sids, u.player.sid)) {
                if (resolved_title == "european" || resolved_title == "hardcore" || resolved_title == "lightheavy") {
                    u.player.target_title = "ic";
                } else if (resolved_title == "ic" || resolved_title == "tag") {
                    u.player.target_title = "world";
                }
            }
        }
    }

    // 3. Handle King of the Ring 8-Man Tournament Progression!
    if ((stip_used == "kotr_qf" || stip_used == "kotr_sf" || stip_used == "kotr_final") && !winner_sids.empty() && u.kotr.active) {
        const std::string& w = winner_sids[0];
        if (stip_used == "kotr_qf") {
            if (!sid_in_vec(u.kotr.sf_sids, w)) u.kotr.sf_sids.push_back(w);
            if (u.kotr.sf_sids.size() >= 4u && u.kotr.round == 0) {
                u.kotr.round = 1;
                for (int s = 0; s < 2; s++) {
                    ScheduledMatch sf;
                    sf.match_id = u.current_card.show_id + "_kotr_sf_" + std::to_string(s + 1);
                    sf.match_type = "single";
                    sf.stipulation = "kotr_sf";
                    sf.arena_id = u.current_card.arena_id;
                    sf.team_a_sids = { u.kotr.sf_sids[size_t(s * 2)] };
                    sf.team_b_sids = { u.kotr.sf_sids[size_t(s * 2 + 1)] };
                    sf.involves_player = u.player.active && (sf.team_a_sids[0] == u.player.sid || sf.team_b_sids[0] == u.player.sid);
                    if (sf.involves_player && sf.team_b_sids[0] == u.player.sid) std::swap(sf.team_a_sids, sf.team_b_sids);
                    u.current_card.matches.push_back(std::move(sf));
                }
            }
        } else if (stip_used == "kotr_sf") {
            if (!sid_in_vec(u.kotr.final_sids, w)) u.kotr.final_sids.push_back(w);
            if (u.kotr.final_sids.size() >= 2u && u.kotr.round == 1) {
                u.kotr.round = 2;
                ScheduledMatch fin;
                fin.match_id = u.current_card.show_id + "_kotr_final";
                fin.match_type = "single";
                fin.stipulation = "kotr_final";
                fin.arena_id = u.current_card.arena_id;
                fin.is_main_event = true;
                fin.team_a_sids = { u.kotr.final_sids[0] };
                fin.team_b_sids = { u.kotr.final_sids[1] };
                fin.involves_player = u.player.active && (fin.team_a_sids[0] == u.player.sid || fin.team_b_sids[0] == u.player.sid);
                if (fin.involves_player && fin.team_b_sids[0] == u.player.sid) std::swap(fin.team_a_sids, fin.team_b_sids);
                u.current_card.matches.push_back(std::move(fin));
            }
        } else if (stip_used == "kotr_final") {
            u.kotr.round = 3;
            u.kotr.champion_sid = w;
            u.player.kotr_winner_sid = w;
            if (u.player.active && w == u.player.sid) u.player.kotr_wins++;
            universe_add_news("KOTR",
                universe_wrestler_display_name(w) + " WINS " + sc_now.bracket_name + "!",
                "Earns a " + universe_title_display_name("world") + " shot at the summer classic!");
        }
    }

    // 4. Handle 30-Man Rumble Winner, Qualifiers, 5v5 Survivor & Finale Cleanup!
    if (mtype_used == "rumble" && !winner_sids.empty()) {
        u.player.rumble_winner_sid = winner_sids[0];
        if (u.player.active && winner_sids[0] == u.player.sid) u.player.rumble_wins++;
        universe_add_news("RUMBLE",
            universe_wrestler_display_name(winner_sids[0]) + " WINS " + sc_now.rumble_name + "!",
            "Punches their ticket to the " + sc_now.finale_name + " Main Event!");
    }
    if (stip_used == "kotr_qual" && !is_draw && u.player.active && sid_in_vec(winner_sids, u.player.sid)) {
        u.player.kotr_qualified = true;
        universe_add_news("KOTR",
            universe_wrestler_display_name(u.player.sid) + " QUALIFIES FOR " + sc_now.bracket_name + "!",
            "Locks in a prime tournament seed ahead of Week " + std::to_string(sc_now.bracket_week) + ".");
    }
    if (stip_used == "rumble_qual" && !is_draw && u.player.active && sid_in_vec(winner_sids, u.player.sid)) {
        u.player.rumble_qualified = true;
        u.player.rumble_entry_slot = 28;
        universe_add_news("RUMBLE",
            universe_wrestler_display_name(u.player.sid) + " QUALIFIES FOR " + sc_now.rumble_name + "!",
            "Earns late #28 entry advantage heading into the 30-man classic!");
    }
    if ((mtype_used == "survivor_5v5" || mtype_used == "survivor_4v4") && !winner_sids.empty()) {
        universe_add_news("PPV",
            "TEAM " + universe_wrestler_display_name(winner_sids[0]) + " SURVIVES " + u.current_card.show_name + "!",
            "Victory in the " + std::to_string(winner_sids.size()) + "-on-" + std::to_string(loser_sids.size()) + " elimination war!");
        if (u.current_card.is_ppv && u.week == sc_now.survivor_week) {
            u.player.squad_sids.clear();
            u.player.enemy_squad_sids.clear();
        }
    }
    const int finale_week = universe_weeks_per_year(u.config.scaffold_id);
    if (u.current_card.is_ppv && u.week == finale_week && was_main_event) {
        u.player.finale_stip.clear();
    }

    // 5. Player Milestones, Tag Partner Chemistry & Betrayal!
    if (u.player.active && was_player_match) {
        const bool p_won = !is_draw && sid_in_vec(winner_sids, u.player.sid);
        const bool p_lost = !is_draw && sid_in_vec(loser_sids, u.player.sid);
        if (p_won && u.current_card.is_ppv) u.player.ppv_wins++;
        if (u.current_card.is_ppv && u.week == finale_week && was_main_event) u.player.wm_main_events++;
        u.player.condition = std::max(40, u.player.condition - (u.current_card.is_ppv ? 18 : 10));

        // Recap banner text for immediate player feedback on returning to Career Hub!
        if (p_won) {
            u.player.last_recap = "VICTORY at " + u.current_card.show_name + " (" +
                (finish_method.empty() ? "Pinfall" : finish_method) + ")! Momentum rising!";
        } else if (p_lost) {
            u.player.last_recap = "DEFEAT at " + u.current_card.show_name + " (" +
                (finish_method.empty() ? "Pinfall" : finish_method) + "). Regroup for next show!";
        } else {
            u.player.last_recap = "DRAW at " + u.current_card.show_name + ". The score remains unsettled!";
        }

        // Tag partner chemistry & classic WM2000 Partner Betrayal!
        if (mtype_used == "tag" && !u.player.partner_sid.empty() &&
            (sid_in_vec(winner_sids, u.player.partner_sid) || sid_in_vec(loser_sids, u.player.partner_sid))) {
            if (p_won) {
                const int old_chem = u.player.partner_chemistry;
                u.player.partner_chemistry = std::min(100, u.player.partner_chemistry + 15);
                if ((old_chem < 60 && u.player.partner_chemistry >= 60) ||
                    (old_chem < 100 && u.player.partner_chemistry >= 100)) {
                    universe_add_news("TAG",
                        universe_wrestler_display_name(u.player.sid) + " & " + universe_wrestler_display_name(u.player.partner_sid) + " ON FIRE!",
                        "Team chemistry hits " + std::to_string(u.player.partner_chemistry) + "% - Tag Title shot imminent!");
                }
            } else if (p_lost) {
                u.player.partner_chemistry = std::max(0, u.player.partner_chemistry - 18);
                if (u.player.partner_chemistry <= 15) {
                    const std::string ex = u.player.partner_sid;
                    u.player.partner_sid.clear();
                    u.player.partner_chemistry = 0;
                    u.rivalries.push_back({
                        "riv_betray_" + std::to_string(u.year) + "_" + std::to_string(u.week),
                        { u.player.sid }, { ex }, 80, 6, "", "cage", "Tag Partner Betrayal!", true
                    });
                    universe_add_news("FEUD",
                        "BETRAYAL! " + universe_wrestler_display_name(ex) + " TURNS ON " + universe_wrestler_display_name(u.player.sid) + "!",
                        "After a tough tag loss, former partners explode into a bitter blood feud!");
                    u.player.last_recap = "BETRAYAL! " + universe_wrestler_display_name(ex) + " turned on you! Blood feud ignited!";
                }
            }
        }
    }

    // 6. Escalate or Resolve Active Rivalries!
    for (auto& r : u.rivalries) {
        if (!r.active) continue;
        auto has_any = [&](const std::vector<std::string>& side) {
            for (const auto& s : side) {
                if (sid_in_vec(winner_sids, s) || sid_in_vec(loser_sids, s)) return true;
            }
            return false;
        };
        const bool is_p_riv = u.player.active &&
            (sid_in_vec(r.side_a_sids, u.player.sid) || sid_in_vec(r.side_b_sids, u.player.sid));
        if (has_any(r.side_a_sids) && has_any(r.side_b_sids)) {
            if (u.current_card.is_ppv && r.intensity >= 75 && !is_draw) {
                r.active = false; // Decisive PPV blowoff concludes the feud!
                if (is_p_riv) {
                    const std::string ex_riv = sid_in_vec(r.side_a_sids, u.player.sid)
                        ? (!r.side_b_sids.empty() ? r.side_b_sids[0] : "")
                        : (!r.side_a_sids.empty() ? r.side_a_sids[0] : "");
                    if (!ex_riv.empty()) u.player.last_rival_sid = ex_riv;
                }
                universe_add_news("FEUD",
                    "FEUD SETTLED AT " + u.current_card.show_name + "!",
                    (!winner_sids.empty() ? universe_wrestler_display_name(winner_sids[0]) : "Winner") + " stands tall in the blowoff.");
            } else {
                r.intensity = std::min(100, r.intensity + (is_draw ? 18 : 15));
            }
        } else if (is_p_riv && was_player_match && !u.current_card.is_ppv) {
            // Winning/battling on weekly TV while feuding builds organic heat toward the Week 4 PPV blowoff!
            r.intensity = std::min(100, r.intensity + (sid_in_vec(winner_sids, u.player.sid) ? 10 : 6));
        }
    }

    std::vector<std::string> all = winner_sids;
    all.insert(all.end(), loser_sids.begin(), loser_sids.end());
    universe_emit_event({ "match_end", u.year, u.week, u.current_card.show_id, resolved_title, all,
                          { { "is_draw", is_draw }, { "finish_method", finish_method }, { "rating", rating } } });
    save_store_flush();
}

void universe_simulate_match(int match_index) {
    auto& u = universe();
    if (match_index < 0 || static_cast<size_t>(match_index) >= u.current_card.matches.size()) return;
    const auto sm = u.current_card.matches[static_cast<size_t>(match_index)];
    if (sm.completed) return;

    const auto& stats = save_store().wrestler_stats;
    auto team_score = [&](const std::vector<std::string>& team) {
        int s = 50;
        for (const auto& sid : team) {
            auto it = stats.find(sid);
            if (it != stats.end()) s += it->second.momentum + it->second.win_streak * 6;
            else s += 50;
        }
        return s;
    };

    const uint32_t rnd = det_hash(uint32_t(u.year * 4099 + u.week * 131 + match_index * 29 + int(u.history.size()) * 17));

    if (sm.match_type == "rumble" || sm.match_type == "battle_royal_8") {
        std::vector<std::string> all = sm.team_a_sids;
        all.insert(all.end(), sm.team_b_sids.begin(), sm.team_b_sids.end());
        all.insert(all.end(), sm.extra_sids.begin(), sm.extra_sids.end());
        if (all.empty()) return;
        const size_t win_i = rnd % all.size();
        const std::string win = all[win_i];
        std::vector<std::string> losers;
        for (size_t i = 0; i < all.size(); i++) if (i != win_i) losers.push_back(all[i]);
        const char* br_fin = (sm.match_type == "rumble") ? "Rumble Elimination" : "Over-the-Top Elimination";
        universe_record_match_outcome({ win }, losers, false, "", match_index, br_fin, 82 + int(rnd % 16));
        return;
    }

    if ((sm.match_type == "triple" || sm.match_type == "fourway" || sm.match_type == "six_pack") &&
        !sm.team_a_sids.empty() && !sm.team_b_sids.empty() && !sm.extra_sids.empty()) {
        std::vector<std::string> cont = sm.team_a_sids;
        cont.insert(cont.end(), sm.team_b_sids.begin(), sm.team_b_sids.end());
        cont.insert(cont.end(), sm.extra_sids.begin(), sm.extra_sids.end());
        int best_i = 0, best_sc = -1;
        for (size_t i = 0; i < cont.size(); i++) {
            const uint32_t rmix = det_hash(rnd ^ uint32_t(i * 2654435761u));
            const int sc = team_score({ cont[i] }) + int(rmix % 55u);
            if (sc > best_sc) { best_sc = sc; best_i = static_cast<int>(i); }
        }
        std::vector<std::string> losers;
        for (size_t i = 0; i < cont.size(); i++) if (static_cast<int>(i) != best_i) losers.push_back(cont[i]);
        static constexpr const char* kMultiFin[] = { "Pinfall", "Submission", "Pinfall", "KO" };
        const int rating = 72 + int((rnd >> 20) % 26u);
        universe_record_match_outcome({ cont[size_t(best_i)] }, losers, false, sm.title_id, match_index,
                                      kMultiFin[(rnd >> 16) % 4u], rating);
        return;
    }

    const int sa = team_score(sm.team_a_sids) + int(rnd % 55u);
    const int sb = team_score(sm.team_b_sids) + int((rnd >> 8) % 55u);
    const bool a_wins = (sa >= sb);
    static constexpr const char* kFinishes[] = { "Pinfall", "Submission", "Pinfall", "KO", "Count-Out" };
    const std::string fin = (sm.match_type == "cage") ? "Cage Escape"
                          : (sm.match_type == "ladder") ? "Ladder Pull"
                          : (sm.match_type == "survivor_5v5" || sm.match_type == "survivor_4v4") ? "Sole Survivor Elimination"
                          : kFinishes[(rnd >> 16) % 5u];
    const int rating = 65 + int((rnd >> 20) % 30u);
    universe_record_match_outcome(a_wins ? sm.team_a_sids : sm.team_b_sids,
                                  a_wins ? sm.team_b_sids : sm.team_a_sids,
                                  false, sm.title_id, match_index, fin, rating);
}

void universe_simulate_rest_of_show() {
    auto& u = universe();
    if (!u.initialized) universe_init_default();
    // Loop with growing matches (handles KOTR SF/Final dynamically added during simulation!).
    for (int guard = 0; guard < 16; guard++) {
        bool did_any = false;
        for (int i = 0; i < static_cast<int>(u.current_card.matches.size()); i++) {
            if (!u.current_card.matches[size_t(i)].completed) {
                universe_simulate_match(i);
                did_any = true;
            }
        }
        if (!did_any) break;
    }
    universe_advance_show();
}

void universe_advance_show() {
    auto& u = universe();
    if (!u.initialized) universe_init_default();
    u.current_card.completed = true;
    u.history.push_back(u.current_card);
    if (u.history.size() > 48u) u.history.erase(u.history.begin());

    const auto week_shows = shows_for_week(u, u.week);
    if (u.current_show_idx + 1 < static_cast<int>(week_shows.size())) {
        u.current_show_idx++;
        universe_build_current_show_card();
    } else {
        universe_advance_week();
    }
    save_store_flush();
}

void universe_advance_week() {
    auto& u = universe();
    if (!u.initialized) universe_init_default();

    // Advance active title reign days (+7 days/week).
    for (auto& kv : u.career_titles) {
        if (!kv.second.holder_sid.empty()) kv.second.days += 7;
    }
    if (scaffold_syncs_global_belts(u)) {
        auto& st = save_store();
        for (auto& tl : st.titles) {
            if (!tl.reigns.empty() && tl.reigns[0].active) tl.reigns[0].days += 7;
        }
    }

    // Recover player stamina/condition.
    if (u.player.active) u.player.condition = std::min(100, u.player.condition + 18);

    // Tick rivalries and retire finished ones (remembering player's last rival to avoid repeat loops).
    for (auto& r : u.rivalries) {
        if (!r.active) continue;
        if (r.weeks_remaining > 0) r.weeks_remaining--;
        if (r.weeks_remaining <= 0) {
            r.active = false;
            if (u.player.active && !u.player.sid.empty()) {
                if (sid_in_vec(r.side_a_sids, u.player.sid) && !r.side_b_sids.empty()) u.player.last_rival_sid = r.side_b_sids[0];
                else if (sid_in_vec(r.side_b_sids, u.player.sid) && !r.side_a_sids.empty()) u.player.last_rival_sid = r.side_a_sids[0];
            }
        }
    }
    u.rivalries.erase(std::remove_if(u.rivalries.begin(), u.rivalries.end(),
                                     [](const Rivalry& r) { return !r.active; }), u.rivalries.end());

    // Keep at least 1 active player rivalry alive if none are running — rotating to a FRESH rival!
    if (u.player.active && !u.player.sid.empty()) {
        bool has_p_feud = false;
        for (const auto& r : u.rivalries) {
            if (sid_in_vec(r.side_a_sids, u.player.sid) || sid_in_vec(r.side_b_sids, u.player.sid)) {
                has_p_feud = true; break;
            }
        }
        if (!has_p_feud && !u.shows.empty()) {
            const auto& roster = u.shows[0].roster_sids;
            const std::string champ = current_champion_sid(u.player.target_title);
            const int p_rank = universe_player_rank_for_title(u.player.target_title);
            std::string rival;
            std::string reason = "Pursuit of " + universe_title_display_name(u.player.target_title);
            std::string belt_for_riv = u.player.target_title;

            const int finale_week = universe_weeks_per_year(u.config.scaffold_id);
            const int next_week = (u.week >= finale_week) ? 1 : (u.week + 1);
            const bool player_is_champ = (champ == u.player.sid);

            // Only pick the target champion if player is a Top-4 contender AND we didn't JUST feud with them!
            if (!champ.empty() && !player_is_champ && champ != u.player.last_rival_sid && p_rank <= 4) {
                rival = champ;
            } else {
                // Pick a fresh top contender / roster rival who is NOT last_rival_sid!
                const auto cont = universe_title_contenders(u.player.target_title, 16u);
                const uint32_t h = det_hash(uint32_t(u.year * 97 + u.week * 29 + int(u.history.size()) * 7));
                for (size_t k = 0; k < cont.size(); k++) {
                    const auto& cand = cont[(k + h) % cont.size()].wrestler_sid;
                    if (cand != u.player.sid && cand != u.player.partner_sid && cand != u.player.last_rival_sid) {
                        rival = cand; break;
                    }
                }
                if (rival.empty()) {
                    for (size_t k = 0; k < roster.size(); k++) {
                        const auto& cand = roster[(k + h) % roster.size()];
                        if (cand != u.player.sid && cand != u.player.partner_sid && cand != u.player.last_rival_sid) {
                            rival = cand; break;
                        }
                    }
                }
                if (rival.empty() && !champ.empty() && champ != u.player.sid) rival = champ;
                if (player_is_champ) {
                    // Reigning Champion defends their championship against the top challenger at the next PPV!
                    reason = universe_title_display_name(u.player.target_title) + " Defense";
                    belt_for_riv = u.player.target_title;
                } else {
                    static constexpr const char* kFreshReasons[4] = {
                        "No. 1 Contender War", "Locker Room Vendetta", "Championship Crossroads", "Personal Grudge"
                    };
                    reason = kFreshReasons[h % 4u];
                    if (rival != champ) belt_for_riv.clear();
                }
            }
            if (!rival.empty()) {
                // Duration aligned cleanly to the NEXT monthly PPV (at least 4 weeks)!
                const int wks_to_ppv = 4 - universe_week_in_month(next_week);
                const int dur = std::max(4, wks_to_ppv + 1);
                u.rivalries.push_back({
                    "riv_auto_" + std::to_string(u.year) + "_" + std::to_string(next_week),
                    { u.player.sid }, { rival }, 40, dur, belt_for_riv,
                    pick_blowoff_stip(uint32_t(next_week), u.player.target_title),
                    reason, true
                });
                universe_add_news("FEUD",
                    "NEW RIVALRY: " + universe_wrestler_display_name(u.player.sid) + " vs " + universe_wrestler_display_name(rival) + "!",
                    reason + " heats up heading into " + universe_next_ppv_name(next_week) + ".");
            }
        }
    }

    u.current_show_idx = 0;
    const int finale_week_roll = universe_weeks_per_year(u.config.scaffold_id);
    if (u.week >= finale_week_roll) {
        const auto sc_roll = scaffold_info_for(u.config.scaffold_id);
        const std::string first_tv = !u.shows.empty() ? u.shows[0].name : "TV";
        universe_add_news("PPV",
            "SEASON " + std::to_string(u.year) + " COMPLETE! ENTERING YEAR " + std::to_string(u.year + 1) + "!",
            sc_roll.subtitle + " begins anew on " + first_tv + "!");
        u.week = 1;
        u.year++;
        u.season_seed = det_hash(u.season_seed ^ uint32_t(u.year * 2654435761u + 0x9E3779B9u));
        u.kotr = KotrBracket{};
        u.player.kotr_winner_sid.clear();
        u.player.rumble_winner_sid.clear();
        u.player.squad_sids.clear();
        u.player.enemy_squad_sids.clear();
        u.player.rumble_entry_slot = 0;
        u.player.rumble_qualified = false;
        u.player.kotr_qualified = false;
        u.player.finale_stip.clear();
        u.player.active_arc_id.clear();
    } else {
        u.week++;
    }

    universe_emit_event({ "week_advance", u.year, u.week, "", "", {}, {} });
    universe_build_current_show_card();
    save_store_flush();
}

// ---- WM2000 Weekly Backstage Actions ----

bool universe_can_use_weekly_action() {
    const auto& u = universe();
    if (!u.player.active) return false;
    return !(u.player.action_used_year == u.year && u.player.action_used_week == u.week);
}

static void mark_weekly_action_used() {
    auto& u = universe();
    u.player.action_used_year = u.year;
    u.player.action_used_week = u.week;
}

std::string universe_action_callout_rival(const std::string& rival_sid) {
    auto& u = universe();
    if (!u.player.active) return "Start a Career first.";
    if (!universe_can_use_weekly_action()) return "Already used your backstage action this week!";

    // Heat up existing player rivalry or start a new one!
    for (auto& r : u.rivalries) {
        if (!r.active) continue;
        if (sid_in_vec(r.side_a_sids, u.player.sid) || sid_in_vec(r.side_b_sids, u.player.sid)) {
            if (rival_sid.empty() || sid_in_vec(r.side_a_sids, rival_sid) || sid_in_vec(r.side_b_sids, rival_sid)) {
                r.intensity = std::min(100, r.intensity + 22);
                r.weeks_remaining = std::max(r.weeks_remaining, 4);
                const std::string opp = sid_in_vec(r.side_a_sids, u.player.sid) ? r.side_b_sids[0] : r.side_a_sids[0];
                // Attach live Titantron / ring promo to player's match tonight!
                for (auto& m : u.current_card.matches) {
                    if (m.involves_player && !m.completed) { m.promo_kind = "titantron"; break; }
                }
                auto& ps = save_store().wrestler_stats[u.player.sid];
                ps.momentum = std::min(100, ps.momentum + 6);
                mark_weekly_action_used();
                const std::string msg = "Called out " + universe_wrestler_display_name(opp) + "! Feud heat -> " + std::to_string(r.intensity) + "%!";
                universe_add_news("FEUD", universe_wrestler_display_name(u.player.sid) + " CALLS OUT " + universe_wrestler_display_name(opp) + "!",
                                  "Explosive promo raises the stakes ahead of " + universe_next_ppv_name(u.week) + "!");
                u.player.last_recap = msg;
                save_store_flush();
                return msg;
            }
        }
    }

    // No active rivalry: pick target champion or top contender!
    std::string target = rival_sid;
    if (target.empty()) target = current_champion_sid(u.player.target_title);
    if (target.empty() || target == u.player.sid) {
        if (!u.shows.empty() && u.shows[0].roster_sids.size() > 1)
            target = (u.shows[0].roster_sids[0] == u.player.sid) ? u.shows[0].roster_sids[1] : u.shows[0].roster_sids[0];
    }
    if (target.empty()) return "No rival available.";
    u.rivalries.push_back({
        "riv_call_" + std::to_string(u.year) + "_" + std::to_string(u.week),
        { u.player.sid }, { target }, 55, 5, u.player.target_title,
        pick_blowoff_stip(uint32_t(u.week + 7), u.player.target_title), "In-Ring Callout", true
    });
    mark_weekly_action_used();
    const std::string msg = "New rivalry ignited with " + universe_wrestler_display_name(target) + " (Heat 55%)!";
    universe_add_news("FEUD", universe_wrestler_display_name(u.player.sid) + " TARGETS " + universe_wrestler_display_name(target) + "!", msg);
    u.player.last_recap = msg;
    save_store_flush();
    return msg;
}

std::string universe_action_challenge_champion(const std::string& title_id) {
    auto& u = universe();
    if (!u.player.active) return "Start a Career first.";
    if (!universe_can_use_weekly_action()) return "Already used your backstage action this week!";
    const std::string tid = title_id.empty() ? u.player.target_title : title_id;
    const std::string champ = current_champion_sid(tid);
    if (champ.empty()) return "No champion currently holds that belt.";
    if (champ == u.player.sid) return "You already hold the " + universe_title_display_name(tid) + "!";
    const int rank = universe_player_rank_for_title(tid);
    if (rank > 5 && tid != "hardcore") {
        return "Need Top 5 rank to challenge for " + universe_title_display_name(tid) + " (currently #" + std::to_string(rank) + ").";
    }

    // Upgrade player's tonight match into a Championship Match!
    for (auto& m : u.current_card.matches) {
        if (m.involves_player && !m.completed && m.match_type == "single") {
            m.title_id = tid;
            m.team_b_sids = { champ };
            m.promo_kind = "title_hype";
            m.is_main_event = true;
            if (tid == "hardcore") m.stipulation = "falls_anywhere";
            mark_weekly_action_used();
            const std::string msg = "BOOKED! Championship Match vs " + universe_wrestler_display_name(champ) + " TONIGHT!";
            universe_add_news("TITLE", "TITLE CHALLENGE ACCEPTED!",
                              universe_wrestler_display_name(u.player.sid) + " vs " + universe_wrestler_display_name(champ) + " for the " + universe_title_display_name(tid) + "!");
            u.player.last_recap = msg;
            save_store_flush();
            return msg;
        }
    }
    return "Your match tonight is already set (try on a singles show!).";
}

std::string universe_action_form_or_split_tag(const std::string& partner_sid) {
    auto& u = universe();
    if (!u.player.active) return "Start a Career first.";
    if (!universe_can_use_weekly_action()) return "Already used your backstage action this week!";

    if (!u.player.partner_sid.empty() && partner_sid.empty()) {
        const std::string ex = u.player.partner_sid;
        u.player.partner_sid.clear();
        u.player.partner_chemistry = 0;
        mark_weekly_action_used();
        const std::string msg = "Split tag team with " + universe_wrestler_display_name(ex) + ".";
        universe_add_news("TAG", universe_wrestler_display_name(u.player.sid) + " & " + universe_wrestler_display_name(ex) + " GO SEPARATE WAYS!", msg);
        u.player.last_recap = msg;
        save_store_flush();
        return msg;
    }

    std::string chosen = partner_sid;
    if (chosen.empty() && !u.shows.empty()) {
        // Pick a non-rival roster member!
        for (const auto& s : u.shows[0].roster_sids) {
            if (s == u.player.sid) continue;
            bool is_rival = false;
            for (const auto& r : u.rivalries) {
                if (r.active && (sid_in_vec(r.side_a_sids, s) || sid_in_vec(r.side_b_sids, s)) &&
                    (sid_in_vec(r.side_a_sids, u.player.sid) || sid_in_vec(r.side_b_sids, u.player.sid))) is_rival = true;
            }
            if (!is_rival) { chosen = s; break; }
        }
    }
    if (chosen.empty()) return "No tag partner available.";
    u.player.partner_sid = chosen;
    u.player.partner_chemistry = 40;
    mark_weekly_action_used();
    const std::string msg = "Formed Tag Team with " + universe_wrestler_display_name(chosen) + " (Chemistry 40%)!";
    universe_add_news("TAG", "NEW TAG TEAM FORMED!",
                      universe_wrestler_display_name(u.player.sid) + " joins forces with " + universe_wrestler_display_name(chosen) + "!");
    u.player.last_recap = msg;
    save_store_flush();
    return msg;
}

std::string universe_action_turn_alignment() {
    auto& u = universe();
    if (!u.player.active) return "Start a Career first.";
    if (!universe_can_use_weekly_action()) return "Already used your backstage action this week!";
    u.player.alignment = (u.player.alignment == "face") ? "heel" : "face";
    save_store().wrestler_stats[u.player.sid].alignment = u.player.alignment;
    mark_weekly_action_used();
    const std::string msg = "Turned " + to_upper_copy(u.player.alignment) + "! The crowd reacts loudly!";
    universe_add_news("NEWS",
        universe_wrestler_display_name(u.player.sid) + " TURNS " + to_upper_copy(u.player.alignment) + "!",
        "Shocking attitude shift shakes up the WWF locker room.");
    u.player.last_recap = msg;
    save_store_flush();
    return msg;
}

std::string universe_action_set_target_title(const std::string& title_id) {
    auto& u = universe();
    if (!u.player.active || title_id.empty()) return "";
    u.player.target_title = title_id;
    const std::string msg = "Now chasing the " + universe_title_display_name(title_id) + "!";
    u.player.last_recap = msg;
    save_store_flush();
    return msg;
}

std::vector<PowerRankEntry> universe_power_rankings(const std::string& brand_id, size_t max_entries) {
    const auto& u = universe();
    const auto& stats = save_store().wrestler_stats;
    std::vector<std::string> pool;
    if (!brand_id.empty()) {
        for (const auto& s : u.shows) {
            if (s.id == brand_id) { pool = s.roster_sids; break; }
        }
    }
    if (pool.empty() && !u.shows.empty()) pool = u.shows[0].roster_sids;
    if (pool.empty()) for (const auto& kv : stats) pool.push_back(kv.first);

    struct RankedEntry {
        PowerRankEntry entry;
        size_t roster_idx = 0;
    };
    std::vector<RankedEntry> ranked;
    ranked.reserve(pool.size());
    for (size_t idx = 0; idx < pool.size(); ++idx) {
        const auto& sid = pool[idx];
        PowerRankEntry e;
        e.wrestler_sid = sid;
        const auto it = stats.find(sid);
        if (it != stats.end()) {
            e.wins = it->second.wins;
            e.losses = it->second.losses;
            e.momentum = it->second.momentum;
            e.win_streak = it->second.win_streak;
            e.score = e.momentum * 2 + (e.wins - e.losses) * 12 + e.win_streak * 6 + it->second.title_reigns * 15;
        } else {
            e.score = 100;
        }
        // Subtle card-order prestige bonus so early-season ties favor real main eventers
        // over lower-card/Mean Street Posse entries (never alphabetical SID tie-breaks!).
        const int prestige = std::max(0, 16 - static_cast<int>(idx) / 2);
        e.score += prestige;
        ranked.push_back({ std::move(e), idx });
    }
    std::sort(ranked.begin(), ranked.end(), [](const RankedEntry& a, const RankedEntry& b) {
        if (a.entry.score != b.entry.score) return a.entry.score > b.entry.score;
        return a.roster_idx < b.roster_idx;
    });
    std::vector<PowerRankEntry> out;
    const size_t n = std::min(ranked.size(), max_entries);
    out.reserve(n);
    for (size_t i = 0; i < n; ++i) out.push_back(std::move(ranked[i].entry));
    return out;
}

std::vector<PowerRankEntry> universe_title_contenders(const std::string& title_id, size_t max_entries) {
    const auto all = universe_power_rankings("", 64u);
    const std::string champ = current_champion_sid(title_id);
    const auto& u = universe();
    const bool player_is_female = u.player.active && is_female_wrestler_id(arcade_wrestlers_id_for_sid(u.player.sid));
    std::vector<PowerRankEntry> out;
    for (const auto& e : all) {
        if (e.wrestler_sid == champ) continue;
        const uint16_t id = arcade_wrestlers_id_for_sid(e.wrestler_sid);
        const bool is_player = (u.player.active && e.wrestler_sid == u.player.sid);
        if (title_id == "womens") {
            if (id != 0 && !is_female_wrestler_id(id) && !(is_player && u.player.target_title == "womens")) continue;
        } else if (title_id == "lightheavy") {
            if (id != 0 && !is_lightheavy_eligible_id(id) && !(is_player && u.player.target_title == "lightheavy")) continue;
        } else {
            // Keep Women's division wrestlers competing for Women's Championship unless the player is female!
            if (id != 0 && is_female_wrestler_id(id) && !player_is_female) continue;
        }
        out.push_back(e);
        if (out.size() >= max_entries) break;
    }
    return out;
}

int universe_player_rank_for_title(const std::string& title_id) {
    const auto& u = universe();
    if (!u.player.active || u.player.sid.empty()) return 99;
    if (player_holds_title(u.player.sid, title_id)) return 0; // Champion!
    const auto cont = universe_title_contenders(title_id, 40u);
    for (size_t i = 0; i < cont.size(); i++) {
        if (cont[i].wrestler_sid == u.player.sid) return static_cast<int>(i) + 1;
    }
    return static_cast<int>(cont.size()) + 1;
}

std::string universe_dashboard_summary() {
    auto& u = universe();
    if (!u.initialized) universe_init_default();
    std::ostringstream os;
    os << u.season_name << " | Year " << u.year << " " << universe_month_name(u.week)
       << " Wk " << universe_week_in_month(u.week) << " (" << u.week << "/" << universe_weeks_per_year(u.config.scaffold_id) << ")"
       << " | Show: " << u.current_card.show_name << " (" << u.current_card.matches.size() << " matches)";
    return os.str();
}

void universe_register_hook(EventHook hook) {
    if (hook) event_hooks().push_back(std::move(hook));
}

void universe_emit_event(const SeasonEvent& ev) {
    for (const auto& h : event_hooks()) h(ev);
}

}  // namespace native
