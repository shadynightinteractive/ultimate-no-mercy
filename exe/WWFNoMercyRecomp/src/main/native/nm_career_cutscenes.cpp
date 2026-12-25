// nm_career_cutscenes.cpp -- Dynamic Native 3D Story Mode Cutscene Generator & Runner.
#include "native_belts.h"
#include "nm_career_cutscenes.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

#include "json/json.hpp"
#include "nm_constants.h"
#include "nm_globals.h"
#include "nm_career_engine.h"
#include "nm_career_launcher.h"
#include "nm_universe.h"
#include "lifted_overrides.h"
#include "native_direct_call.h"
#include "native_rom_direct.h"
#include "native_save_store.h"
#include "native_story_rt.h"
#include "native_roster.h"
#include "native_fullent_plan.h"

uint16_t arcade_wrestlers_id_for_sid(const std::string& sid);
int32_t arcade_choice_venue_native(int32_t a);
bool arcade_choice_has_titantron_native(int32_t a);
bool arcade_arenas_no_stage();

namespace native {
void arena_choose_direct(int32_t a);
void career_hub_open(bool open, bool show_selector = false);
void story_set_node(s32 n);
void gea_fill_cast_names(s32 arg0);
}  // namespace native

namespace {

using json = nlohmann::json;

struct ActiveCutscene {
    bool active = false;
    bool entered_scene = false;
    bool used_stage_promo = false;
    bool played_pre_entrance = false;
    int match_idx = -1;
    int launch_delay = 0;
    std::string promo_kind;
    std::string rival_sid;
    std::string title_id;
    std::string backstage_venue; // "hall" | "parking lot" | "boiler room"
    std::vector<std::string> candidates;
};

ActiveCutscene g_cs;

// Ensure every line stays cleanly within arcade_stories.cpp's 48-char line limit (and max 3 lines for say).
std::string wrap_story_text(const std::string& raw, size_t max_cols = 42u, size_t max_lines = 3u) {
    // Strip newlines / extra spaces first
    std::string clean;
    clean.reserve(raw.size());
    bool prev_sp = true;
    for (char c : raw) {
        unsigned char uc = static_cast<unsigned char>(c);
        if (uc < 32u || uc > 126u) c = ' ';
        if (c == ' ') {
            if (!prev_sp) { clean.push_back(' '); prev_sp = true; }
        } else {
            clean.push_back(c);
            prev_sp = false;
        }
    }
    while (!clean.empty() && clean.back() == ' ') clean.pop_back();
    if (clean.empty()) return "...";

    std::vector<std::string> lines;
    size_t pos = 0;
    while (pos < clean.size() && lines.size() < max_lines) {
        if (clean.size() - pos <= max_cols) {
            lines.push_back(clean.substr(pos));
            break;
        }
        size_t cut = clean.rfind(' ', pos + max_cols);
        if (cut == std::string::npos || cut <= pos) cut = pos + max_cols;
        lines.push_back(clean.substr(pos, cut - pos));
        pos = cut;
        while (pos < clean.size() && clean[pos] == ' ') pos++;
    }
    std::string out;
    for (size_t i = 0; i < lines.size(); i++) {
        if (i > 0) out += "\n";
        out += lines[i];
    }
    return out;
}

// Keep interactive choice options cleanly under arcade_stories.cpp's 28-char option cap!
std::string trim_option(const std::string& raw, size_t max_len = 26u) {
    std::string s;
    for (char c : raw) {
        unsigned char uc = static_cast<unsigned char>(c);
        if (uc >= 32u && uc <= 126u) s.push_back(c);
    }
    if (s.size() > max_len) s = s.substr(0, max_len);
    while (!s.empty() && s.back() == ' ') s.pop_back();
    return s.empty() ? "Accept" : s;
}

std::string short_name(const std::string& sid, size_t max_len = 16u) {
    std::string nm = native::universe_wrestler_display_name(sid);
    if (nm.size() > max_len) nm = nm.substr(0, max_len);
    return nm;
}

// Returns the iconic third-person self-reference persona for superstars who canonically
// speak in the third person (e.g., The Rock, Macho Man, Hulk Hogan, Ric Flair, Ultimate Warrior).
std::string third_person_persona(const std::string& sid) {
    std::string lo = sid;
    for (char& c : lo) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (lo.find("the_rock") != std::string::npos || lo == "rock") return "The Rock";
    if (lo.find("macho_man") != std::string::npos || lo.find("macho_king") != std::string::npos ||
        lo.find("randy_savage") != std::string::npos) return "The Macho Man";
    if (lo.find("hollywood_hogan") != std::string::npos) return "Hollywood";
    if (lo.find("hulk_hogan") != std::string::npos) return "The Hulkster";
    if (lo.find("ric_flair") != std::string::npos) return "The Nature Boy";
    if (lo.find("ultimate_warrior") != std::string::npos) return "The Warrior";
    return {};
}

// Rewrites first-person self-references ("I", "I'm", "my", "me", "mine", "myself") into
// grammatically clean third-person speech for personas like The Rock, using "his"/"him"
// when the persona already appeared earlier in the same sentence to avoid awkward repetition.
std::string rewrite_third_person(const std::string& raw, const std::string& persona) {
    if (persona.empty() || raw.empty()) return raw;
    auto is_word = [](char c) {
        return std::isalnum(static_cast<unsigned char>(c)) || c == '\'';
    };
    auto match_ci = [&](size_t pos, const char* pat) -> size_t {
        size_t len = std::strlen(pat);
        if (pos + len > raw.size()) return 0u;
        for (size_t i = 0; i < len; ++i) {
            if (std::tolower(static_cast<unsigned char>(raw[pos + i])) !=
                std::tolower(static_cast<unsigned char>(pat[i]))) return 0u;
        }
        if (pos > 0 && is_word(raw[pos - 1])) return 0u;
        if (pos + len < raw.size() && is_word(raw[pos + len])) return 0u;
        return len;
    };

    std::string out;
    out.reserve(raw.size() + 32u);
    bool named_in_sentence = false;
    auto check_already_named = [&](size_t pos) {
        if (pos + persona.size() <= raw.size()) {
            bool eq = true;
            for (size_t i = 0; i < persona.size(); ++i) {
                if (std::tolower(static_cast<unsigned char>(raw[pos + i])) !=
                    std::tolower(static_cast<unsigned char>(persona[i]))) { eq = false; break; }
            }
            if (eq) named_in_sentence = true;
        }
    };

    struct PhraseRule { const char* src; const char* rep_suffix; };
    static constexpr PhraseRule kRules[] = {
        { "I'm",        " is" },
        { "I am",       " is" },
        { "I've",       " has" },
        { "I have",     " has" },
        { "I'll",       " will" },
        { "I'd",        " would" },
        { "I don't",    " doesn't" },
        { "I can't",    " can't" },
        { "I won't",    " won't" },
        { "I need",     " needs" },
        { "I want",     " wants" },
        { "I take",     " takes" },
        { "I walk",     " walks" },
        { "I punch",    " punches" },
        { "I run",      " runs" },
        { "I say",      " says" },
        { "I know",     " knows" },
        { "I guarantee"," guarantees" },
        { "I own",      " owns" },
        { "I lay",      " lays" },
    };

    for (size_t i = 0; i < raw.size(); ) {
        if (raw[i] == '.' || raw[i] == '!' || raw[i] == '?') {
            named_in_sentence = false;
        }
        check_already_named(i);

        bool matched = false;
        for (const auto& r : kRules) {
            if (const size_t n = match_ci(i, r.src)) {
                out += persona;
                out += r.rep_suffix;
                named_in_sentence = true;
                i += n;
                matched = true;
                break;
            }
        }
        if (matched) continue;

        if (const size_t n = match_ci(i, "myself")) {
            out += named_in_sentence ? "himself" : persona;
            named_in_sentence = true;
            i += n;
            continue;
        }
        if (const size_t n = match_ci(i, "mine")) {
            out += named_in_sentence ? "his" : (persona + "'s");
            named_in_sentence = true;
            i += n;
            continue;
        }
        if (const size_t n = match_ci(i, "my")) {
            const bool cap = std::isupper(static_cast<unsigned char>(raw[i])) != 0;
            if (named_in_sentence) out += cap ? "His" : "his";
            else out += persona + "'s";
            named_in_sentence = true;
            i += n;
            continue;
        }
        if (const size_t n = match_ci(i, "me")) {
            out += named_in_sentence ? "him" : persona;
            named_in_sentence = true;
            i += n;
            continue;
        }
        // Standalone capital "I" (never lowercase 'i'!)
        if (raw[i] == 'I' &&
            (i == 0 || !is_word(raw[i - 1])) &&
            (i + 1 >= raw.size() || !is_word(raw[i + 1]))) {
            out += persona;
            named_in_sentence = true;
            i += 1u;
            continue;
        }

        out.push_back(raw[i++]);
    }
    return out;
}

void apply_persona_to_steps(json& arr,
                            const std::string& p_persona,
                            const std::string& r_persona,
                            const std::string& a1_persona,
                            const std::string& a2_persona) {
    if (!arr.is_array()) return;
    for (auto& st : arr) {
        if (!st.is_object()) continue;
        if (st.contains("say") && st["say"].is_string()) {
            std::string role;
            if (st.contains("who") && st["who"].is_string()) role = st["who"].get<std::string>();
            else if (st.contains("tron") && st["tron"].is_string()) role = st["tron"].get<std::string>();
            const std::string* per = nullptr;
            if (role == "player") per = &p_persona;
            else if (role == "rival") per = &r_persona;
            else if (role == "ally1") per = &a1_persona;
            else if (role == "ally2") per = &a2_persona;
            if (per && !per->empty()) {
                std::string flat = st["say"].get<std::string>();
                for (char& ch : flat) if (ch == '\n') ch = ' ';
                st["say"] = wrap_story_text(rewrite_third_person(flat, *per));
            }
        }
        if (st.contains("then")) apply_persona_to_steps(st["then"], p_persona, r_persona, a1_persona, a2_persona);
        if (st.contains("else")) apply_persona_to_steps(st["else"], p_persona, r_persona, a1_persona, a2_persona);
    }
}

int belt_index_for_scene(const std::string& title_id) {
    if (title_id == "world")      return 0;
    if (title_id == "tag")        return 1;
    if (title_id == "ic")         return 2;
    if (title_id == "european")   return 3;
    if (title_id == "hardcore")   return 4;
    if (title_id == "lightheavy") return 5;
    if (title_id == "womens")     return 6;
    return -1;
}

// Resolve a distinct wrestler ID for a cast role (avoiding duplicates across the 8 role slots).
// Prefers members of the active career roster so WCW/VPW/Mod careers never pull unrelated WWF fallbacks.
uint16_t pick_unique_id(const std::string& sid,
                        std::set<uint16_t>& used,
                        const std::vector<std::string>& career_roster) {
    const uint16_t id = sid.empty() ? 0u : arcade_wrestlers_id_for_sid(sid);
    if (id != 0u && used.insert(id).second) return id;
    for (const auto& rs : career_roster) {
        const uint16_t rid = arcade_wrestlers_id_for_sid(rs);
        if (rid != 0u && used.insert(rid).second) return rid;
    }
    static constexpr uint16_t kLastResort[10] = {
        0x0001u, 0x0002u, 0x0003u, 0x0004u, 0x0301u,
        0x0102u, 0x0006u, 0x0302u, 0x0404u, 0x0101u
    };
    for (uint16_t fb : kLastResort) {
        if (used.insert(fb).second) return fb;
    }
    return 0x0001u;
}

// Build the dynamic in-memory Story JSON for the requested Career Mode promo/cutscene.
// Note on cast roles: nlohmann::json orders object keys alphabetically, so in
//   "cast": { "ally1": ..., "ally2": ..., "ally3": ..., "rival": ... }
// arcade_stories.cpp assigns (since dummy match has no "title"):
//   role 0 = player, role 1 = partner, role 2 = champion, role 3 = champion2,
//   role 4 = ally1,  role 5 = ally2,   role 6 = ally3,    role 7 = rival.
// After compilation we overwrite roles 0..7 with the EXACT live Career Mode wrestler IDs
// (so WCW, VPW, WM2000, Mod, and CAW wrestlers work 100% natively!).
json build_cutscene_json(const std::string& kind,
                         const std::string& scaffold_id,
                         const std::string& show_name,
                         const std::string& ppv_name,
                         const std::string& title_name,
                         const std::string& player_sid,
                         const std::string& rival_sid,
                         const std::string& ally1_sid,
                         const std::string& ally2_sid,
                         const std::string& rival_partner_sid,
                         bool is_tag_match,
                         const std::vector<std::string>& candidates,
                         const std::string& backstage_venue,
                         uint32_t seed,
                         bool use_stage_promo,
                         bool arena_has_stage,
                         bool rival_has_valet,
                         bool title_vacant,
                         bool player_is_champ) {
    const std::string r_catch  = native::career_wrestler_voice_line(rival_sid, "catchphrases");
    const std::string r_insult = native::career_wrestler_voice_line(rival_sid, "insult");
    const std::string r_fin    = native::career_wrestler_voice_line(rival_sid, "finisher");
    const std::string p_catch  = native::career_wrestler_voice_line(player_sid, "catchphrases");
    const std::string a1_catch = native::career_wrestler_voice_line(ally1_sid, "catchphrases");
    const std::string a2_catch = native::career_wrestler_voice_line(ally2_sid, "catchphrases");
    const std::string p_partner_nm = !ally1_sid.empty() ? short_name(ally1_sid, 15u) : "my partner";
    const std::string r_partner_nm = !rival_partner_sid.empty() ? short_name(rival_partner_sid, 15u) : "my partner";

    const bool is_wcw = (scaffold_id == "wcw");
    const bool is_vpw = (scaffold_id == "vpw");

    json steps = json::array();

    if (kind == "survivor_recruit") {
        // Backstage Locker Room + Hallway Teammate Recruitment for 5-on-5 Survivor Series / WarGames / VPW All-Star Tag War!
        const std::string c0 = candidates.size() > 0 ? short_name(candidates[0], 18u) : "Partner A";
        const std::string c1 = candidates.size() > 1 ? short_name(candidates[1], 18u) : "Partner B";
        const std::string event_lbl = is_wcw ? "WARGAMES 5-ON-5" : (is_vpw ? "ALL-STAR TAG WAR" : "SURVIVOR SERIES 5v5");

        steps.push_back({ { "place", "locker room" }, { "cast", json::array({
            { { "who", "player" }, { "at", 1 } },
            { { "who", "ally1" },  { "at", 2 } },
            { { "who", "ally2" },  { "at", 3 } }
        }) } });
        steps.push_back(json::object({ { "music", "on" } }));
        steps.push_back({ { "who", "player" }, { "do", "talk" }, { "camera", "close" },
            { "say", wrap_story_text(event_lbl + " is coming up! I need warriors for my 5-man squad.") } });
        steps.push_back({ { "who", "ally1" }, { "do", "point" }, { "camera", "close" },
            { "say", wrap_story_text(a1_catch + " Put me on your team and we run right through them!") } });
        steps.push_back({ { "who", "ally2" }, { "do", "bring it" }, { "camera", "close" },
            { "say", wrap_story_text(a2_catch + " Forget him - pick me and we leave them broken!") } });

        json opts = json::array();
        opts.push_back(trim_option("Recruit " + c0));
        opts.push_back(trim_option("Recruit " + c1));
        opts.push_back("Recruit Both (+10 HEAT)");
        steps.push_back({ { "ask", "Who joins your 5-on-5 squad?" }, { "options", opts }, { "who", "player" } });

        steps.push_back({ { "if", "choice 1" },
            { "then", json::array({
                { { "who", "ally1" }, { "do", "fist up" }, { "camera", "close" },
                  { "say", wrap_story_text("Deal! Count me in for " + event_lbl + ", partner!") } },
                { { "who", "ally2" }, { "do", "turn away" }, { "camera", "wide" },
                  { "say", wrap_story_text("Your mistake. Don't come crying when their squad jumps you.") } }
            }) },
            { "else", json::array({
                { { "if", "choice 2" },
                  { "then", json::array({
                      { { "who", "ally2" }, { "do", "fist up" }, { "camera", "close" },
                        { "say", wrap_story_text("Smart move! Together we own " + ppv_name + "!") } },
                      { { "who", "ally1" }, { "do", "turn away" }, { "camera", "wide" },
                        { "say", wrap_story_text("Suit yourself. Remember who offered first!") } }
                  }) },
                  { "else", json::array({
                      { { "who", "ally1" }, { "do", "fist up" }, { "camera", "two" },
                        { "say", wrap_story_text("Both of us on the squad? Nobody survives that!") } },
                      { { "who", "ally2" }, { "do", "arms up" }, { "camera", "two" },
                        { "say", wrap_story_text("Deal! Together we own " + ppv_name + "!") } }
                  }) }
                }
            }) }
        });
        // Multi-location cut to Hallway where the rival captain reacts (4 unique 3D actors total across locker room + hallway!)
        steps.push_back({ { "place", "hall" }, { "cast", json::array({
            { { "who", "rival" }, { "at", 1 } }
        }) } });
        steps.push_back({ { "who", "rival" }, { "do", "laugh" }, { "camera", "close" },
            { "say", wrap_story_text(r_catch + " Recruit whoever you want - my 5-man squad is unstoppable!") } });
        steps.push_back({ { "who", "rival" }, { "do", "point" }, { "camera", "close" },
            { "say", wrap_story_text("Tonight we send a message before " + ppv_name + "!") } });
    } else if (kind == "faction_war") {
        // Multi-man Ring Confrontation (3 squadmates in ring) + LIVE 3D TITANTON Hijack by Rival Captain (4 unique 3D actors)!
        steps.push_back({ { "place", "ring" }, { "cast", json::array({
            { { "who", "player" }, { "at", 1 } },
            { { "who", "ally1" },  { "at", 2 } },
            { { "who", "ally2" },  { "at", 3 } }
        }) } });
        steps.push_back({ { "who", "player" }, { "do", "mic" }, { "camera", "wide" },
            { "say", wrap_story_text(p_catch + " Our squad is standing right here in this ring!") } });
        steps.push_back({ { "who", "ally1" }, { "do", "arms up" }, { "camera", "close" },
            { "say", wrap_story_text(a1_catch + " Bring your whole crew out here right now!") } });
        // LIVE 3D INTERRUPTION by the rival captain:
        // If responding on the arena stage (not Titantron), enter to their music & stage taunt first,
        // stay on stage for their promo (no ramp walk), then cut back to the ring for the player's response!
        if (use_stage_promo && arena_has_stage) {
            json stage_cast = json::array({ { { "who", "rival" }, { "at", 1 } } });
            if (rival_has_valet) stage_cast.push_back({ { "who", "ally3" }, { "at", 2 } });
            steps.push_back({ { "place", "stage" }, { "cast", stage_cast } });
            steps.push_back({ { "who", "rival" }, { "do", "entrance" } });
            steps.push_back(json::object({ { "music", "on" } }));
            steps.push_back({
                { "tron", "rival" }, { "tron_mode", "stage" }, { "do", "mic" },
                { "say", wrap_story_text(r_catch + " Look up at the stage, " +
                                         r_insult + "! My whole faction is coming!") }
            });
            steps.push_back({ { "place", "ring" }, { "cast", json::array({
                { { "who", "player" }, { "at", 1 } },
                { { "who", "ally1" },  { "at", 2 } },
                { { "who", "ally2" },  { "at", 3 } }
            }) } });
        } else {
            steps.push_back({
                { "tron", "rival" }, { "do", "mic" },
                { "say", wrap_story_text(r_catch + (use_stage_promo ? " Look up at the stage, " : " Look up at the screen, ") +
                                         r_insult + "! My whole faction is coming!") }
            });
        }
        steps.push_back({ { "ask", "How does your squad respond?" },
            { "options", json::array({ "Rally the Crowd (+5 MOM)", "Taunt Them Back (+10 HEAT)", "Charge the Ramp (+15 HEAT)" }) },
            { "who", "player" } });
        steps.push_back({ { "if", "choice 3" },
            { "then", json::array({
                { { "who", "player" }, { "do", "bring it" }, { "camera", "wide" },
                  { "say", wrap_story_text("Get down here right now! No waiting - ring the bell!") } }
            }) },
            { "else", json::array({
                { { "who", "player" }, { "do", "taunt" }, { "camera", "wide" },
                  { "say", wrap_story_text("We are ready for war tonight at " + show_name + "!") } }
            }) }
        });
    } else if (kind == "rumble_qualifier") {
        // Rumble / World War 3 / World Grand Prix Qualifying & Entry Spot Confrontation!
        const std::string r_lbl = is_wcw ? "WORLD WAR 3" : (is_vpw ? "WORLD GRAND PRIX" : "ROYAL RUMBLE");
        const std::string place_nm = (seed & 1u) ? "locker room" : "ring";
        steps.push_back({ { "place", place_nm }, { "cast", json::array({
            { { "who", "player" }, { "at", 1 } },
            { { "who", "rival" },  { "at", 2 } }
        }) } });
        steps.push_back({ { "who", "rival" }, { "do", place_nm == "ring" ? "mic" : "talk" }, { "camera", "two" },
            { "say", wrap_story_text(r_catch + " Tonight is for a prime " + r_lbl + " spot, " + r_insult + "!") } });
        steps.push_back({ { "who", "player" }, { "do", place_nm == "ring" ? "mic" : "point" }, { "camera", "close" },
            { "say", wrap_story_text(p_catch + " Win tonight and I punch my ticket to " + ppv_name + "!") } });
        steps.push_back({ { "ask", r_lbl + " stakes:" },
            { "options", json::array({ "Win Cleanly (+5 MOM)", "Talk Trash (+10 HEAT)", "Make It No DQ (+15 HEAT)" }) },
            { "who", "player" } });
        steps.push_back({ { "if", "choice 3" },
            { "then", json::array({
                { { "who", "rival" }, { "do", "shout" }, { "camera", "close" },
                  { "say", wrap_story_text("No rules? Fine by me! You are going over the top rope!") } }
            }) },
            { "else", json::array({
                { { "who", "player" }, { "do", "bring it" }, { "camera", "two" },
                  { "say", wrap_story_text("Ring the bell! That " + r_lbl + " spot is mine!") } }
            }) }
        });
    } else if (kind == "finale_contract") {
        // Road to WrestleMania / Starrcade / Tokyo Dome Go-Home Contract Signing!
        const std::string fin_lbl = is_wcw ? "STARRCADE" : (is_vpw ? "TOKYO DOME" : "WRESTLEMANIA");
        steps.push_back({ { "place", "ring" }, { "cast", json::array({
            { { "who", "player" }, { "at", 1 } },
            { { "who", "rival" },  { "at", 2 } }
        }) } });
        steps.push_back({ { "who", "rival" }, { "do", "mic" }, { "camera", "two" },
            { "say", wrap_story_text(r_catch + " The " + fin_lbl + " Main Event contract is right here!") } });
        steps.push_back({ { "who", "rival" }, { "do", "point" }, { "camera", "close" },
            { "say", wrap_story_text("Sign on the dotted line, " + r_insult + " - if you have the guts!") } });
        steps.push_back({ { "ask", "Pick " + fin_lbl + " Main Event:" },
            { "options", json::array({ "Classic 1-on-1 (+8 MOM)", "No DQ Street Fight", "Steel Cage Main Event!" }) },
            { "who", "player" } });
        steps.push_back({ { "if", "choice 3" },
            { "then", json::array({
                { { "who", "player" }, { "do", "shout" }, { "camera", "close" },
                  { "say", wrap_story_text("Lock the cage door at " + fin_lbl + "! Nowhere left to run!") } },
                { { "who", "rival" }, { "do", "bring it" }, { "camera", "two" },
                  { "say", wrap_story_text("You signed your own death warrant!") } }
            }) },
            { "else", json::array({
                { { "who", "player" }, { "do", "mic" }, { "camera", "two" },
                  { "say", wrap_story_text("Contract signed! At " + fin_lbl + ", the world watches me win!") } }
            }) }
        });
    } else if (kind == "backstage_ambush") {
        // Real 3D Backstage Ambush in Hallway, Parking Lot, or Boiler Room with live punch/fall brawl!
        const std::string loc = backstage_venue.empty() ? "hall" : backstage_venue;
        steps.push_back({ { "place", loc }, { "cast", json::array({
            { { "who", "player" }, { "at", 1 } },
            { { "who", "rival" },  { "at", 2 } }
        }) } });
        steps.push_back(json::object({ { "music", "on" } }));
        steps.push_back({ { "who", "rival" }, { "do", "shout" }, { "camera", "two" },
            { "say", wrap_story_text("Caught you backstage before the bell! " + r_catch) } });
        steps.push_back({ { "who", "rival" }, { "do", "punch" }, { "camera", "two" } });
        steps.push_back(json::object({ { "effect", 0 } }));
        steps.push_back({ { "who", "player" }, { "do", "hurt" }, { "camera", "close" },
            { "say", wrap_story_text("Cheap shot! You want a fight before " + ppv_name + "?") } });
        steps.push_back({ { "ask", "How do you retaliate?" },
            { "options", json::array({ "Settle It In Ring (+5 MOM)", "Brawl Backstage NOW!", "Unleash Fury (+15 HEAT)" }) },
            { "who", "player" } });
        steps.push_back({ { "if", "choice 2" },
            { "then", json::array({
                { { "who", "player" }, { "do", "swing" }, { "camera", "two" } },
                json::object({ { "effect", 0 } }),
                { { "who", "rival" }, { "do", "fall" }, { "camera", "two" } },
                { { "who", "player" }, { "do", "bring it" }, { "camera", "wide" },
                  { "say", wrap_story_text("Let's tear this whole building apart right now!") } }
            }) },
            { "else", json::array({
                { { "who", "player" }, { "do", "bring it" }, { "camera", "two" },
                  { "say", wrap_story_text("Get to the ring! You are going to pay for that!") } }
            }) }
        });
    } else if (kind == "titantron") {
        // Real 3D In-Ring Promo Interrupted LIVE ON THE TITANTON (or physically on the entrance stage!)
        const bool tag_ring = is_tag_match && !ally1_sid.empty();
        json ring_cast = json::array({ { { "who", "player" }, { "at", 1 } } });
        if (tag_ring) ring_cast.push_back({ { "who", "ally1" }, { "at", 2 } });

        steps.push_back({ { "place", "ring" }, { "cast", ring_cast } });
        steps.push_back({ { "who", "player" }, { "do", "mic" }, { "camera", tag_ring ? "two" : "close" },
            { "say", wrap_story_text(is_tag_match
                ? (p_catch + " Tonight's tag match at " + show_name + " is ours with " + p_partner_nm + "!")
                : (p_catch + " Tonight at " + show_name + ", nobody stops me!")) } });
        // LIVE 3D INTERRUPTION:
        // If responding on the arena stage (not Titantron), rival enters to their music onto the stage,
        // performs their stage taunt, cuts their promo from the stage (no ramp walk), then cuts back to the ring!
        const std::string r_line2 = is_tag_match
            ? ("In tonight's tag match, " + r_partner_nm + " and I are taking you both out!")
            : ("Before " + ppv_name + " gets here, I'm hitting you with " + r_fin + "!");
        if (use_stage_promo && arena_has_stage) {
            json stage_cast = json::array({ { { "who", "rival" }, { "at", 1 } } });
            if (rival_has_valet) stage_cast.push_back({ { "who", "ally3" }, { "at", 2 } });
            steps.push_back({ { "place", "stage" }, { "cast", stage_cast } });
            steps.push_back({ { "who", "rival" }, { "do", "entrance" } });
            steps.push_back(json::object({ { "music", "on" } }));
            steps.push_back({
                { "tron", "rival" }, { "tron_mode", "stage" }, { "do", "mic" },
                { "say", wrap_story_text(r_catch + " Look up at the stage, " + r_insult + "!") }
            });
            steps.push_back({
                { "tron", "rival" }, { "tron_mode", "stage" }, { "do", "point" },
                { "say", wrap_story_text(r_line2) }
            });
            steps.push_back({ { "place", "ring" }, { "cast", ring_cast } });
        } else {
            steps.push_back({
                { "tron", "rival" }, { "do", "mic" },
                { "say", wrap_story_text(r_catch + (use_stage_promo ? " Look up at the stage, " : " Look up at the Titantron, ") +
                                         r_insult + "!") }
            });
            steps.push_back({
                { "tron", "rival" }, { "do", "point" },
                { "say", wrap_story_text(r_line2) }
            });
        }
        steps.push_back({ { "ask", use_stage_promo ? "Respond to the stage callout:" : "Respond to the Titantron:" },
            { "options", json::array({ "Fire Up Crowd (+5 MOM)", "Trash Talk Back (+10 HEAT)", "Call Them Out (+15 HEAT)" }) },
            { "who", "player" } });
        steps.push_back({ { "if", "choice 1" },
            { "then", json::array({
                { { "who", "player" }, { "do", "arms up" }, { "camera", "close" },
                  { "say", wrap_story_text(is_tag_match
                      ? "Bring your partner down here! Let's start this tag match!"
                      : "The fans paid for a war - come down here and fight!") } }
            }) },
            { "else", json::array({
                { { "who", "player" }, { "do", "point" }, { "camera", "close" },
                  { "say", wrap_story_text(use_stage_promo
                      ? (is_tag_match ? "Bring your partner off that ramp! Get in this ring NOW!"
                                      : "Stop hiding up on the ramp! Get in this ring NOW!")
                      : (is_tag_match ? "Bring your partner out here! Get in this ring NOW!"
                                      : "Stop hiding behind the screen! Get in this ring NOW!")) } }
            }) }
        });
    } else if (kind == "title_hype") {
        // Championship Confrontation in the Ring (Champion wears REAL 3D Title Belt when not vacant!)
        const std::string belt_lbl = title_name.empty() ? "CHAMPIONSHIP" : title_name;
        steps.push_back({ { "place", "ring" }, { "cast", json::array({
            { { "who", "player" }, { "at", 1 } },
            { { "who", "rival" },  { "at", 2 } }
        }) } });
        steps.push_back({ { "who", "rival" }, { "do", "mic" }, { "camera", "two" },
            { "say", wrap_story_text(r_catch + (title_vacant
                ? (" The vacant " + belt_lbl + " is up for grabs tonight!")
                : (player_is_champ
                    ? (" You've been holding that " + belt_lbl + " long enough!")
                    : (" The " + belt_lbl + " is on the line tonight!")))) } });
        steps.push_back({ { "who", "rival" }, { "do", "point" }, { "camera", "close" },
            { "say", wrap_story_text(title_vacant
                ? ("Nobody holds that gold yet, " + r_insult + " - and I'm taking it home!")
                : (player_is_champ
                    ? ("Tonight I take that gold right off your waist, " + r_insult + "!")
                    : ("You want this gold, " + r_insult + "? Come pry it from my hands!"))) } });
        steps.push_back({ { "ask", "Championship Stare-Down:" },
            { "options", json::array({
                player_is_champ ? "Defend With Pride (+5 MOM)" : "Respect the Gold (+5 MOM)",
                player_is_champ ? "Mock Challenger (+10 HEAT)" : "Mock Champion (+10 HEAT)",
                "Ring The Bell! (+15 HEAT)"
            }) },
            { "who", "player" } });
        steps.push_back({ { "if", "choice 3" },
            { "then", json::array({
                { { "who", "player" }, { "do", "bring it" }, { "camera", "two" },
                  { "say", wrap_story_text("Enough talk! Ring the bell and fight for the gold!") } }
            }) },
            { "else", json::array({
                { { "who", "player" }, { "do", "taunt" }, { "camera", "close" },
                  { "say", wrap_story_text(p_catch + (player_is_champ
                      ? " Tonight I walk out STILL your champion!"
                      : " Tonight I walk out holding that gold!")) } }
            }) }
        });
    } else {
        // Classic In-Ring Face-to-Face Callout!
        steps.push_back({ { "place", "ring" }, { "cast", json::array({
            { { "who", "player" }, { "at", 1 } },
            { { "who", "rival" },  { "at", 2 } }
        }) } });
        steps.push_back({ { "who", "rival" }, { "do", "mic" }, { "camera", "two" },
            { "say", wrap_story_text(is_tag_match
                ? (r_catch + " Tonight it's a tag match - " + r_partner_nm + " and I are ready, " + r_insult + "!")
                : (r_catch + " Step up and prove yourself, " + r_insult + "!")) } });
        steps.push_back({ { "ask", "How do you respond?" },
            { "options", json::array({ "Face Promo (+5 MOM)", "Heel Promo (+10 HEAT)", "Brawl NOW! (+15 HEAT)" }) },
            { "who", "player" } });
        steps.push_back({ { "if", "choice 3" },
            { "then", json::array({
                { { "who", "player" }, { "do", "bring it" }, { "camera", "two" },
                  { "say", wrap_story_text(is_tag_match
                      ? ("Me and " + p_partner_nm + " are ready! Ring the bell!")
                      : "Talk is cheap! Ring the bell right now!") } }
            }) },
            { "else", json::array({
                { { "who", "player" }, { "do", "mic" }, { "camera", "close" },
                  { "say", wrap_story_text(is_tag_match
                      ? (p_catch + " " + p_partner_nm + " and I are taking this tag match!")
                      : (p_catch + " Let's tear the house down!")) } }
            }) }
        });
    }

    // Apply iconic third-person self-reference speech (e.g., The Rock, Macho Man, Hogan, Flair, Warrior).
    apply_persona_to_steps(steps,
                           third_person_persona(player_sid),
                           third_person_persona(rival_sid),
                           third_person_persona(ally1_sid),
                           third_person_persona(ally2_sid));

    // Valid 1-node Story JSON using canonical stock placeholder names in "cast"
    // (overridden live via career_role_set 0..7 so ANY WWF/WM2000/WCW/VPW/Mod/CAW superstar works!).
    json cast_j = json::object();
    cast_j["ally1"] = "THE ROCK";
    cast_j["ally2"] = "STEVE AUSTIN";
    cast_j["ally3"] = "UNDERTAKER";
    cast_j["rival"] = "TRIPLE H";

    json match_j = json::object();
    match_j["slots"] = json::array({ "player", "rival" });
    match_j["arena"] = "RAW IS WAR";

    json branch_j = json::object();
    branch_j["next"] = "end";

    json node_j = json::object();
    node_j["chapter"] = "CAREER";
    node_j["scene"] = std::move(steps);
    node_j["match"] = std::move(match_j);
    node_j["requirement"] = "Career Mode Match.";
    node_j["branches"] = json::array({ std::move(branch_j) });

    json nodes_j = json::object();
    nodes_j["cutscene"] = std::move(node_j);

    json story = json::object();
    story["title"] = "Career Cutscene";
    story["menu"] = "Career Cutscene";
    story["championship"] = "world";
    story["cast"] = std::move(cast_j);
    story["start"] = "cutscene";
    story["nodes"] = std::move(nodes_j);
    return story;
}

void apply_cutscene_choice_to_universe(int choice) {
    auto& u = native::universe();
    if (!u.initialized || !u.player.active) return;
    auto& ps = native::save_store().wrestler_stats[u.player.sid];
    const auto sc = native::universe_scaffold_info(u.config.scaffold_id);

    auto boost_heat = [&](int delta) {
        for (auto& r : u.rivalries) {
            if (!r.active) continue;
            const bool is_p = (std::find(r.side_a_sids.begin(), r.side_a_sids.end(), u.player.sid) != r.side_a_sids.end()) ||
                              (std::find(r.side_b_sids.begin(), r.side_b_sids.end(), u.player.sid) != r.side_b_sids.end());
            if (is_p) r.intensity = std::min(100, r.intensity + delta);
        }
    };

    if (g_cs.promo_kind == "survivor_recruit") {
        std::vector<std::string> picked;
        if (choice == 0 && !g_cs.candidates.empty()) picked.push_back(g_cs.candidates[0]);
        else if (choice == 1 && g_cs.candidates.size() >= 2u) picked.push_back(g_cs.candidates[1]);
        else {
            for (size_t i = 0; i < g_cs.candidates.size() && i < 2u; i++) picked.push_back(g_cs.candidates[i]);
        }
        std::string names;
        for (const auto& s : picked) {
            if (s != u.player.sid && std::find(u.player.squad_sids.begin(), u.player.squad_sids.end(), s) == u.player.squad_sids.end()) {
                if (u.player.squad_sids.size() < 4u) u.player.squad_sids.push_back(s);
            }
            if (!names.empty()) names += " & ";
            names += native::universe_wrestler_display_name(s);
        }
        ps.momentum = std::min(100, ps.momentum + 6);
        boost_heat(10);
        if (!names.empty()) {
            const std::string ev_lbl = (u.config.scaffold_id == "wcw") ? "WARGAMES 5-ON-5"
                                     : (u.config.scaffold_id == "vpw") ? "ALL-STAR TAG WAR"
                                                                       : "SURVIVOR SERIES 5-ON-5";
            native::universe_add_news("FEUD",
                names + " JOINS " + native::universe_wrestler_display_name(u.player.sid) + "'S SQUAD!",
                "Recruited backstage for the " + ev_lbl + " war at " + native::universe_next_ppv_name(u.week) + "!");
            u.player.last_recap = names + " recruited to your 5-on-5 squad!";
        }
    } else if (g_cs.promo_kind == "finale_contract") {
        if (choice == 0) {
            u.player.finale_stip.clear();
            u.player.alignment = "face"; ps.alignment = "face";
            ps.momentum = std::min(100, ps.momentum + 8);
            u.player.last_recap = sc.finale_name + " Contract Signed: Classic Championship Main Event!";
        } else if (choice == 1) {
            u.player.finale_stip = "no_dq";
            boost_heat(15);
            u.player.last_recap = sc.finale_name + " Contract Signed: NO DISQUALIFICATION MAIN EVENT!";
        } else {
            u.player.finale_stip = "cage";
            boost_heat(20);
            u.player.last_recap = sc.finale_name + " Contract Signed: STEEL CAGE MAIN EVENT!";
        }
        native::universe_add_news("PPV",
            sc.finale_name + " MAIN EVENT CONTRACT SIGNED!",
            u.player.last_recap);
    } else if (g_cs.promo_kind == "backstage_ambush") {
        if (choice == 0) {
            u.player.alignment = "face"; ps.alignment = "face";
            ps.momentum = std::min(100, ps.momentum + 5);
        } else if (choice == 1 && g_cs.match_idx >= 0 && static_cast<size_t>(g_cs.match_idx) < u.current_card.matches.size()) {
            auto& sm = u.current_card.matches[size_t(g_cs.match_idx)];
            if (sm.match_type == "single") {
                if (g_cs.backstage_venue == "parking lot") sm.stipulation = "backstage_parking";
                else if (g_cs.backstage_venue == "boiler room") sm.stipulation = "backstage_boiler";
                else sm.stipulation = "falls_anywhere";
            }
            boost_heat(12);
        } else {
            boost_heat(15);
        }
    } else if (g_cs.promo_kind == "rumble_qualifier") {
        if (choice == 0) {
            u.player.alignment = "face"; ps.alignment = "face";
            ps.momentum = std::min(100, ps.momentum + 5);
        } else if (choice == 1) {
            u.player.alignment = "heel"; ps.alignment = "heel";
            ps.momentum = std::min(100, ps.momentum + 6);
            boost_heat(10);
        } else {
            boost_heat(15);
            if (g_cs.match_idx >= 0 && static_cast<size_t>(g_cs.match_idx) < u.current_card.matches.size()) {
                auto& sm = u.current_card.matches[size_t(g_cs.match_idx)];
                if (sm.match_type == "single" && sm.stipulation.empty()) sm.stipulation = "no_dq";
            }
        }
    } else {
        // titantron / ring_callout / title_hype / faction_war
        if (choice == 0) {
            u.player.alignment = "face"; ps.alignment = "face";
            ps.momentum = std::min(100, ps.momentum + 5);
        } else if (choice == 1) {
            u.player.alignment = "heel"; ps.alignment = "heel";
            ps.momentum = std::min(100, ps.momentum + 6);
            boost_heat(10);
        } else {
            boost_heat(15);
        }
    }

    if (g_cs.match_idx >= 0 && static_cast<size_t>(g_cs.match_idx) < u.current_card.matches.size()) {
        u.current_card.matches[size_t(g_cs.match_idx)].promo_kind.clear();
    }
    native::save_store_flush();
}

}  // namespace

namespace native {

bool career_cutscene_in_flight() {
    return g_cs.active;
}

bool career_cutscene_launch_for_match(int match_index) {
    auto& u = universe();
    if (!u.initialized || !u.player.active || match_index < 0 ||
        static_cast<size_t>(match_index) >= u.current_card.matches.size()) {
        return false;
    }
    const auto& sm = u.current_card.matches[static_cast<size_t>(match_index)];
    if (sm.promo_kind.empty()) return false;

    // Build active career roster pool for valid fallbacks (never pull unrelated WWF stars into WCW/VPW/Mod careers!).
    const std::vector<std::string> career_roster = (!u.shows.empty() && !u.shows[0].roster_sids.empty())
        ? u.shows[0].roster_sids
        : universe_resolve_roster_for_config(u.config, u.player.sid);

    // Resolve reigning champion for this match's championship (if any) from the active career save.
    std::string champ_h, champ_p;
    int cd = 0, cdf = 0;
    const bool has_champ = !sm.title_id.empty() && universe_get_title_holder(sm.title_id, champ_h, champ_p, cd, cdf) && !champ_h.empty();
    const bool title_vacant = !sm.title_id.empty() && !has_champ;

    // Resolve rival & supporting cast SIDs cleanly from the active match, career rivalries, active champion, and career roster.
    std::string rival_sid;
    if (!sm.team_b_sids.empty() && sm.team_b_sids[0] != u.player.sid) rival_sid = sm.team_b_sids[0];
    if (rival_sid.empty()) {
        for (const auto& s : sm.team_b_sids) { if (!s.empty() && s != u.player.sid) { rival_sid = s; break; } }
    }
    if (rival_sid.empty()) {
        for (const auto& s : sm.team_a_sids) { if (!s.empty() && s != u.player.sid) { rival_sid = s; break; } }
    }
    if (rival_sid.empty() && has_champ && champ_h != u.player.sid) {
        rival_sid = champ_h;
    }
    if (rival_sid.empty()) {
        for (const auto& r : u.rivalries) {
            if (!r.active) continue;
            if (std::find(r.side_a_sids.begin(), r.side_a_sids.end(), u.player.sid) != r.side_a_sids.end() && !r.side_b_sids.empty()) {
                rival_sid = r.side_b_sids[0]; break;
            }
            if (std::find(r.side_b_sids.begin(), r.side_b_sids.end(), u.player.sid) != r.side_b_sids.end() && !r.side_a_sids.empty()) {
                rival_sid = r.side_a_sids[0]; break;
            }
        }
    }
    if (rival_sid.empty() || rival_sid == u.player.sid) {
        for (const auto& rs : career_roster) {
            if (!rs.empty() && rs != u.player.sid && arcade_wrestlers_id_for_sid(rs) != 0u) {
                rival_sid = rs;
                break;
            }
        }
    }

    std::string ally1_sid, ally2_sid, ally3_sid;
    if (!sm.promo_candidates.empty()) {
        ally1_sid = sm.promo_candidates[0];
        if (sm.promo_candidates.size() >= 2u) ally2_sid = sm.promo_candidates[1];
    } else {
        if (sm.team_a_sids.size() >= 2u) ally1_sid = sm.team_a_sids[1];
        else if (!u.player.partner_sid.empty()) ally1_sid = u.player.partner_sid;
        else if (!u.player.squad_sids.empty()) ally1_sid = u.player.squad_sids[0];
        if (sm.team_a_sids.size() >= 3u) ally2_sid = sm.team_a_sids[2];
        else if (u.player.squad_sids.size() >= 2u) ally2_sid = u.player.squad_sids[1];
    }
    if (sm.team_b_sids.size() >= 2u) ally3_sid = sm.team_b_sids[1];
    else if (!u.player.enemy_squad_sids.empty()) ally3_sid = u.player.enemy_squad_sids[0];

    const uint32_t seed = u.season_seed ^ static_cast<uint32_t>(u.year * 1009 + u.week * 37 + match_index * 13);
    static constexpr const char* kBackstageLocs[3] = { "hall", "parking lot", "boiler room" };
    const std::string bs_loc = kBackstageLocs[seed % 3u];

    // Resolve & arm the show arena FIRST so we know whether it has a Titantron and an entrance stage!
    const int32_t arena_choice = universe_resolve_arena_choice(sm.arena_id);
    arena_choose_direct(arena_choice);
    const bool arena_has_stage = !arcade_arenas_no_stage();
    const bool arena_has_tron = arcade_choice_has_titantron_native(arena_choice);
    const bool tron_eligible_scene = (sm.promo_kind == "titantron" || sm.promo_kind == "faction_war");
    const bool stage_coin = ((((seed ^ (seed >> 16)) * 2654435761u) >> 31) != 0u);
    // Arenas without a Titantron ALWAYS use stage presentation; Titantron arenas split ~50/50 on eligible scenes.
    const bool use_stage_promo = tron_eligible_scene && (!arena_has_tron || stage_coin);

    const std::string ppv_name = universe_next_ppv_name(u.week);
    const std::string title_nm = sm.title_id.empty() ? "" : universe_title_display_name(sm.title_id);

    const bool is_tag_match = (sm.match_type == "tag" || sm.match_type == "tag_6man" ||
                               sm.match_type == "tag_8man" || sm.match_type == "survivor_4v4" ||
                               sm.match_type == "survivor_5v5");
    const bool player_is_champ = has_champ && !champ_h.empty() &&
                                 (champ_h == u.player.sid || champ_p == u.player.sid);

    // Resolve whether the rival has an assigned valet/manager (ability 0x22 / costume 0x26) so
    // stage cinematics automatically have their valet accompany them on stage!
    uint16_t rival_valet_id = 0u;
    uint8_t  rival_valet_cos = 0u;
    if (use_stage_promo && arena_has_stage) {
        const uint16_t raw_rid = arcade_wrestlers_id_for_sid(rival_sid);
        const uint16_t raw_pid = arcade_wrestlers_id_for_sid(u.player.sid);
        if (raw_rid != 0u) {
            const s32 vid = native::misc_superstar_ability(static_cast<s32>(raw_rid), 0x22);
            const s32 vcos = native::misc_superstar_ability(static_cast<s32>(raw_rid), 0x26);
            if (vid > 0 && static_cast<uint16_t>(vid) != raw_rid &&
                static_cast<uint16_t>(vid) != raw_pid &&
                !native::roster_id_removed(static_cast<uint16_t>(vid)) &&
                (native::ovl_item_unlock_state(0, static_cast<s32>(static_cast<s16>(vid)), 0) & 0xFF) != 0) {
                rival_valet_id = static_cast<uint16_t>(vid);
                rival_valet_cos = static_cast<uint8_t>(vcos & 3);
            }
        }
    }

    json story_j = build_cutscene_json(
        sm.promo_kind, u.config.scaffold_id, u.current_card.show_name, ppv_name, title_nm,
        u.player.sid, rival_sid, ally1_sid, ally2_sid, ally3_sid, is_tag_match,
        sm.promo_candidates, bs_loc, seed,
        use_stage_promo, arena_has_stage, rival_valet_id != 0u, title_vacant, player_is_champ);

    std::string err;
    if (!story_start_json_direct(story_j, &err)) {
        std::fprintf(stderr, "[career_cutscene] failed to start 3D cutscene (%s): %s\n",
                     sm.promo_kind.c_str(), err.c_str());
        return false;
    }

    // Arm the exact show arena (including WWE '13 / WM2000 / WCW / VPW arenas!) for ring/stage scenes.
    arena_choose_direct(arena_choice);
    const u8 venue_byte = static_cast<u8>(arcade_choice_venue_native(arena_choice));
    nm::select_arena() = venue_byte;
    nm::venue() = venue_byte;

    // Bind node 1 FIRST so story_begin_native() runs and consumes st_armed before we apply live Career roles!
    story_set_career_cutscene_mode(true);
    story_set_stage_promo_mode(use_stage_promo);
    nm::story_championship() = 0;
    story_set_node(1);

    // Now overwrite roles 0..7 with the EXACT live Career Mode wrestler IDs (supports WWF, WM2000, WCW, VPW, Mods, CAWs!)
    // AFTER story_begin_native() so placeholder cast entries (Triple H / Rock / Austin / Undertaker) NEVER overwrite them!
    std::set<uint16_t> used_ids;
    const uint16_t pid  = pick_unique_id(u.player.sid, used_ids, career_roster);
    const uint16_t rid  = pick_unique_id(rival_sid, used_ids, career_roster);
    const uint16_t a1id = pick_unique_id(ally1_sid, used_ids, career_roster);
    const uint16_t a2id = pick_unique_id(ally2_sid, used_ids, career_roster);
    const uint16_t a3id = pick_unique_id(ally3_sid, used_ids, career_roster);
    const uint16_t part_id = !u.player.partner_sid.empty()
        ? (arcade_wrestlers_id_for_sid(u.player.partner_sid) ? arcade_wrestlers_id_for_sid(u.player.partner_sid) : pick_unique_id("", used_ids, career_roster))
        : pick_unique_id("", used_ids, career_roster);
    const uint16_t ch1_raw = has_champ ? arcade_wrestlers_id_for_sid(champ_h) : 0u;
    const uint16_t ch1_id = ch1_raw != 0u ? ch1_raw : pick_unique_id("", used_ids, career_roster);
    const uint16_t ch2_raw = (has_champ && !champ_p.empty()) ? arcade_wrestlers_id_for_sid(champ_p) : 0u;
    const uint16_t ch2_id = ch2_raw != 0u ? ch2_raw : pick_unique_id("", used_ids, career_roster);

    career_role_set(0u, pid, static_cast<uint8_t>(u.player.costume));
    career_role_set(1u, part_id, 0u);
    career_role_set(2u, ch1_id, 0u);
    career_role_set(3u, ch2_id, 0u);
    career_role_set(4u, a1id, 0u); // "ally1"
    career_role_set(5u, a2id, 0u); // "ally2"
    if (rival_valet_id != 0u) {
        career_role_set(6u, rival_valet_id, rival_valet_cos); // "ally3" = rival's valet on stage!
    } else {
        career_role_set(6u, a3id, 0u); // "ally3"
    }
    career_role_set(7u, rid, 0u);  // "rival"

    // Re-resolve cast slots & scene cast names with the live Career roles now locked in!
    story_resolve_slots_rt();
    nm::story_scene() = 1;
    nm::story_phase() = 8;
    gea_fill_cast_names(1);
    nm::venue() = venue_byte;

    // Arm active promotion's 3D championship belt for cutscenes (WCW / VPW / WWF).
    native::belts_set_active_match_title(u.config.scaffold_id, sm.title_id);

    // Always clear stale story_cast_belts & belt_carrier_titles before assigning the active champion's belt.
    for (int slot = 0; slot < 4; slot++) {
        *P<u8>(nm::addr::story_cast_belts + static_cast<u32>(slot)) = 0u;
    }
    nm::belt_carrier_titles() = -1;
    nm::belt_carrier_titles_1() = -1;
    nm::belt_carrier_titles_2() = -1;
    nm::belt_carrier_titles_3() = -1;

    // Give the reigning champion their REAL 3D Championship Belt in title_hype & finale_contract cutscenes (unless vacant)!
    if (has_champ && !sm.title_id.empty()) {
        const int bidx = belt_index_for_scene(sm.title_id);
        if (bidx >= 0) {
            const uint16_t holder_id = arcade_wrestlers_id_for_sid(champ_h);
            const P<u16> eids(nm::addr::entrant_ids);
            for (int slot = 0; slot < 4; slot++) {
                if (holder_id != 0u && (static_cast<uint16_t>(eids[slot]) & 0x0FFFu) == holder_id) {
                    *P<u8>(nm::addr::story_cast_belts + static_cast<u32>(slot)) = static_cast<u8>(bidx + 1);
                    break;
                }
            }
        }
    }

    // Track active cutscene & hand off cleanly from menus -> 3D scene overlay (venue_mode == 3)!
    g_cs = ActiveCutscene{};
    g_cs.active = true;
    g_cs.entered_scene = false;
    g_cs.used_stage_promo = use_stage_promo;
    g_cs.match_idx = match_index;
    g_cs.launch_delay = 0;
    g_cs.promo_kind = sm.promo_kind;
    g_cs.rival_sid = rival_sid;
    g_cs.title_id = sm.title_id;
    g_cs.backstage_venue = bs_loc;
    g_cs.candidates = sm.promo_candidates;

    // When calling out an opponent who will fight the player immediately after ("titantron" / "faction_war"),
    // play the show opening (if needed) and the PLAYER's full entrance BEFORE the call-out cinematic so the
    // player is already in the ring for the promo (and won't get a duplicate intro afterwards!).
    const bool is_backstage_match = (sm.stipulation == "backstage_pool" ||
                                     sm.stipulation == "backstage_parking" ||
                                     sm.stipulation == "backstage_boiler");
    const bool run_pre_entrance = tron_eligible_scene && sm.involves_player && !is_backstage_match;
    g_cs.played_pre_entrance = run_pre_entrance;

    career_hub_open(false);
    nm::return_screen() = 2;        // Clean Main Menu return target (NEVER 23, or stock Story Chart runs!)
    nm::front_end_timer() = 0;
    nm::save_screen_kind() = 0;

    if (run_pre_entrance) {
        // Set up entrant slot 0 (and slot 1 when a tag match puts player + partner in the ring)
        // for the pre-cutscene entrance into the ring.
        native::awa_clear_match_slots();
        const P<s32> slot_ids(nm::addr::match_slot_superstars);
        const P<s32> slot_cos(nm::addr::match_slot_costumes);
        const P<s32> slot_ctl(nm::addr::match_slot_controllers);
        const bool tag_pre = is_tag_match && !ally1_sid.empty() && a1id != 0u && a1id != pid;
        slot_ids[0] = static_cast<s32>(pid);
        slot_cos[0] = u.player.costume & 3;
        slot_ctl[0] = 1;
        if (tag_pre) {
            slot_ids[1] = static_cast<s32>(a1id);
            slot_cos[1] = 0;
            slot_ctl[1] = 0;
        }
        nm::menu_context() = 0;
        nm::match_type() = tag_pre ? 0x002 : 0x001;
        nm::match_venue() = venue_byte;
        nm::match_flags() = static_cast<s32>(static_cast<u32>(nm::match_flags()) & ~0x08000000u);
        nm::title_on_the_line() = static_cast<s8>(player_is_champ ? belt_index_for_scene(sm.title_id) : -1);

        fullent::CareerEntrancePlan plan{};
        plan.active = true;
        plan.pre_cutscene_handoff = true;
        plan.skip_entrant_mask = tag_pre ? 0x0Cu : 0x0Eu; // Team A enters before the call-out promo!
        plan.stage_rush_mask = 0u;
        plan.skip_ring_intros = false;
        fullent::set_career_entrance_plan(plan);

        // Show opening (if not yet played tonight) hands off to entrance step 1 -> player entrance -> seq 0x29!
        (void)career_try_arm_show_opening(arena_choice, sm.arena_id, /*is_backstage=*/false, /*handoff_to_cutscene=*/false);

        nm::menu_screen() = static_cast<s16>(nm::consts::MenuScreenId::kEntrance);
        nm::front_end_sequence() = 1;
        nm::front_end_mode() = -8;
    } else {
        fullent::clear_career_entrance_plan();
        // Play the show's broadcast opening with pyro BEFORE the opening promo when the show has not opened yet!
        (void)career_try_arm_show_opening(arena_choice, sm.arena_id, /*is_backstage=*/false, /*handoff_to_cutscene=*/true);

        nm::menu_screen() = 23;          // Keep Titantron & story checks happy while scene runs
        nm::front_end_sequence() = 0x29; // 41 = gla_play_scene_script start
        nm::front_end_mode() = -8;       // Exit menu overlay -> route_flags=0x22 -> run 3D scene overlay!
    }

    std::fprintf(stderr,
                 "[career_cutscene] launched 3D cutscene '%s' for match #%d (arena choice %d, venue %u, has_tron=%d, stage_promo=%d, pre_ent=%d, player=%s[0x%04X], rival=%s[0x%04X])\n",
                 sm.promo_kind.c_str(), match_index, arena_choice, unsigned(venue_byte),
                 int(arena_has_tron), int(use_stage_promo), int(run_pre_entrance),
                 u.player.sid.c_str(), unsigned(pid), rival_sid.c_str(), unsigned(rid));
    return true;
}

void career_cutscene_tick() {
    if (!g_cs.active) return;

    const s32 mode = nm::front_end_mode();
    const u8 vmode = nm::venue_mode();
    const bool in_menus = (vmode == 0u && mode == 0 && nm::front_end_sequence() == 0);

    if (vmode == 3u) {
        g_cs.entered_scene = true;
        return;
    }

    if (g_cs.entered_scene && in_menus) {
        if (g_cs.launch_delay > 0) {
            g_cs.launch_delay--;
            return;
        }
        // Read player's interactive N64 choice BEFORE tearing down the dynamic story pack!
        const int choice = static_cast<int>(static_cast<u8>(nm::scene_choice()));
        const int next_match = g_cs.match_idx;
        const std::string kind = g_cs.promo_kind;
        const bool used_stage = g_cs.used_stage_promo;
        const bool had_pre_ent = g_cs.played_pre_entrance;

        story_set_career_cutscene_mode(false);
        story_stop_direct();

        apply_cutscene_choice_to_universe(choice);
        g_cs = ActiveCutscene{};

        std::fprintf(stderr, "[career_cutscene] finished 3D cutscene '%s' (choice=%d, stage=%d, pre_ent=%d) -> launching match #%d\n",
                     kind.c_str(), choice, int(used_stage), int(had_pre_ent), next_match);

        if (next_match >= 0) {
            if (career_launch_match(next_match)) {
                const bool is_callout = (kind == "titantron" || kind == "faction_war");
                const bool is_ring_promo = (kind == "ring_callout" || kind == "title_hype" || kind == "finale_contract");
                if (is_callout && had_pre_ent) {
                    // Identify player's side vs. called-out opponent's side in match_slot_controllers.
                    const bool is_tag = (nm::match_type() & 2) != 0;
                    const P<s32> slot_ctl(nm::addr::match_slot_controllers);
                    const P<s32> slot_ids(nm::addr::match_slot_superstars);
                    uint8_t player_mask = 0u;
                    uint8_t opp_mask = 0u;
                    int p_slot = 0;
                    for (int s = 0; s < 4; ++s) {
                        if (slot_ctl[s] > 0) { p_slot = s; break; }
                    }
                    if (is_tag) {
                        const bool p_on_a = (p_slot < 2);
                        player_mask = p_on_a ? 0x03u : 0x0Cu;
                        opp_mask    = p_on_a ? 0x0Cu : 0x03u;
                    } else {
                        player_mask = static_cast<uint8_t>(1u << p_slot);
                        for (int s = 0; s < 4; ++s) {
                            if (s != p_slot && slot_ctl[s] >= 0 && slot_ids[s] > 0) opp_mask |= static_cast<uint8_t>(1u << s);
                        }
                    }

                    fullent::CareerEntrancePlan post_plan{};
                    post_plan.active = true;
                    post_plan.pre_cutscene_handoff = false;
                    post_plan.skip_entrant_mask = player_mask;             // Player is ALREADY in the ring!
                    post_plan.stage_rush_mask   = used_stage ? opp_mask : 0u; // Stage opponent sprints down ramp; backstage opponent gets full intro!
                    post_plan.skip_ring_intros  = true;
                    fullent::set_career_entrance_plan(post_plan);
                    std::fprintf(stderr, "[career_cutscene] armed post-callout entrance plan (skip=0x%X, stage_rush=0x%X)\n",
                                 unsigned(post_plan.skip_entrant_mask), unsigned(post_plan.stage_rush_mask));
                } else if (is_ring_promo) {
                    // Both wrestlers are already standing face-to-face in the ring: go straight into the match!
                    fullent::CareerEntrancePlan post_plan{};
                    post_plan.active = true;
                    post_plan.skip_entrant_mask = 0x0Fu;
                    post_plan.skip_ring_intros = true;
                    fullent::set_career_entrance_plan(post_plan);
                }
            }
        } else {
            career_hub_open(true);
        }
    }
}

}  // namespace native
