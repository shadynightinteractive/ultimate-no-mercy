// nm_career_launcher.cpp -- Programmatic Career Mode Match Launcher & Live Result Capture Bridge.
#include "nm_career_launcher.h"
#include "native_hiac.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <unordered_map>
#include <vector>

#include "json/json.hpp"
#include "../arcade_host.h"
#include "nm_constants.h"
#include "nm_globals.h"
#include "nm_views.h"
#include "native_belts.h"
#include "native_direct_call.h"
#include "native_roster.h"
#include "native_rom_direct.h"
#include "native_save_store.h"
#include "native_slots.h"
#include "nm_career_cutscenes.h"
#include "nm_show_opening.h"
#include "native_fullent_plan.h"
#include "nm_universe.h"

// Extern host helpers.
uint16_t arcade_wrestlers_id_for_sid(const std::string& sid);
std::string arcade_wrestlers_sid_for_id(uint16_t id);
int32_t arcade_wrestler_find_native(uint32_t id);
int32_t arcade_choice_venue_native(int32_t a);
const char* arcade_choice_comm_tag_native(int32_t choice);

namespace native {
void arena_choose_direct(int32_t a);
void gce_set_match_flags_from_kind();
void awa_clear_match_slots(void);
void hooks_build_match_records();
void career_hub_open(bool open, bool show_selector = false);
bool career_hub_is_open();
} // namespace native

namespace {

int g_active_match_idx = -1;
bool g_match_entered_live = false;
bool g_reopen_hub_pending = false;
bool g_armed_survivor = false;
bool g_armed_lumberjack = false;
int g_reopen_cooldown = 0;

int stock_belt_index(const std::string& title_id) {
    if (title_id == "world")      return 0;
    if (title_id == "tag")        return 1;
    if (title_id == "ic")         return 2;
    if (title_id == "european")   return 3;
    if (title_id == "hardcore")   return 4;
    if (title_id == "lightheavy") return 5;
    if (title_id == "womens")     return 6;
    return -1;
}

uint16_t resolve_id_or_fallback(const std::string& sid, uint16_t fallback) {
    const uint16_t id = arcade_wrestlers_id_for_sid(sid);
    return (id != 0) ? id : fallback;
}

std::string decode_finish_method(int32_t how, const std::string& match_type) {
    const uint32_t h = static_cast<uint32_t>(how);
    if (match_type == "rumble") return "Rumble Elimination";
    if (h & 0x02000000u) return "Cage Escape";
    if (h & 0x00040000u) return "Ladder Pull";
    if (h & 0x01000000u) return "Ironman Decision";
    if (h & 0x00010000u) return "KO / TKO";
    if (h & 0x00020000u) return "Disqualification";
    if (h & 0x00080000u) return "Count-Out";
    if (h & 0x00002000u) return "Submission";
    if (h & 0x00004000u) return "Pinfall";
    if (h & 0x00001000u) return "Draw";
    return "Pinfall";
}

// Cached _voices.json lookup for authentic Attitude Era promo text!
const nlohmann::json& voices_db() {
    static bool loaded = false;
    static nlohmann::json db = nlohmann::json::object();
    if (!loaded) {
        loaded = true;
        const std::filesystem::path p = arcade::program_folder() / "stories" / "_voices.json";
        std::ifstream in(p, std::ios::binary);
        if (in) {
            nlohmann::json parsed = nlohmann::json::parse(in, nullptr, false);
            if (!parsed.is_discarded() && parsed.is_object()) db = std::move(parsed);
        }
    }
    return db;
}

} // namespace

namespace native {

std::string career_wrestler_voice_line(const std::string& sid, const std::string& field) {
    const auto& db = voices_db();
    const auto& u = universe();
    const size_t pick_seed = static_cast<size_t>(std::max(0, u.year * 131 + u.week * 7 + u.current_show_idx * 3));
    auto read_from = [&](const nlohmann::json& obj) -> std::string {
        if (!obj.is_object() || !obj.contains(field)) return {};
        const auto& v = obj[field];
        if (v.is_string()) return v.get<std::string>();
        if (v.is_array() && !v.empty()) {
            const auto& elem = v[pick_seed % v.size()];
            if (elem.is_string()) return elem.get<std::string>();
            if (v[0].is_string()) return v[0].get<std::string>();
        }
        return {};
    };
    // _voices.json is keyed by wrestler sid (e.g., "the_rock", "triple_h", "steve_austin"); try sid first!
    if (!sid.empty()) {
        std::string low = sid;
        for (char& ch : low) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        if (db.contains(low)) {
            const std::string r = read_from(db[low]);
            if (!r.empty()) return r;
        }
    }
    const uint16_t id = arcade_wrestlers_id_for_sid(sid);
    if (id != 0) {
        char hexbuf[16];
        std::snprintf(hexbuf, sizeof(hexbuf), "0x%04X", id);
        if (db.contains(hexbuf)) {
            const std::string r = read_from(db[hexbuf]);
            if (!r.empty()) return r;
        }
    }
    if (db.contains("default")) {
        const std::string r = read_from(db["default"]);
        if (!r.empty()) return r;
    }
    if (field == "catchphrases") return "Tonight, I'm taking everything you've got!";
    if (field == "insult")       return "you're all talk and no action";
    if (field == "finisher")     return "my finisher";
    if (field == "signoff")      return "And that's the bottom line!";
    return universe_wrestler_display_name(sid);
}

bool career_try_arm_show_opening(int32_t arena_choice, const std::string& arena_id,
                                 bool is_backstage, bool handoff_to_cutscene) {
    auto& u = universe();
    if (!u.initialized || is_backstage || u.current_card.opening_played) {
        show_opening_clear();
        return false;
    }
    ShowOpeningSpec spec;
    spec.show_name = u.current_card.show_name;
    for (char& ch : spec.show_name) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    spec.arena_choice = arena_choice;
    spec.is_ppv = u.current_card.is_ppv;
    spec.handoff_to_cutscene = handoff_to_cutscene;
    spec.subtitle = "YEAR " + std::to_string(u.year) + "  -  " + universe_month_name(u.week) +
                    "  WEEK " + std::to_string(universe_week_in_month(u.week)) +
                    (spec.is_ppv ? "  -  MONTHLY PAY-PER-VIEW" : "");
    std::string arena_lo = arena_id;
    for (char& ch : arena_lo) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    std::string scaf_lo = u.config.scaffold_id;
    for (char& ch : scaf_lo) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    std::string name_lo = u.current_card.show_name;
    for (char& ch : name_lo) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    const char* comm_tag = (arena_choice >= 0) ? ::arcade_choice_comm_tag_native(arena_choice) : nullptr;
    const bool arena_is_wcw = (comm_tag && std::strcmp(comm_tag, "@wcw") == 0);
    if (arena_is_wcw || u.current_card.show_id == "nitro" || scaf_lo.find("wcw") != std::string::npos ||
        arena_lo.find("nitro") != std::string::npos || arena_lo.find("thunder") != std::string::npos ||
        arena_lo.find("wcw") != std::string::npos || arena_lo.find("starrcade") != std::string::npos ||
        arena_lo.find("havoc") != std::string::npos || arena_lo.find("bash") != std::string::npos ||
        arena_lo.find("souled") != std::string::npos || arena_lo.find("superbrawl") != std::string::npos ||
        arena_lo.find("fall_brawl") != std::string::npos || arena_lo.find("stampede") != std::string::npos ||
        arena_lo.find("uncensored") != std::string::npos || arena_lo.find("slamboree") != std::string::npos ||
        name_lo.find("wcw") != std::string::npos || name_lo.find("nitro") != std::string::npos ||
        name_lo.find("thunder") != std::string::npos || name_lo.find("starrcade") != std::string::npos ||
        name_lo.find("havoc") != std::string::npos || name_lo.find("bash") != std::string::npos ||
        name_lo.find("souled out") != std::string::npos || name_lo.find("superbrawl") != std::string::npos) {
        spec.theme_key = "nitro";
    } else if (u.current_card.show_id == "heat") {
        spec.theme_key = "heat";
    } else if (u.current_card.show_id == "royal_rumble" || u.current_card.show_id == "ppv_rumble" || u.week == 40) {
        spec.theme_key = "rumble";
    } else if (u.current_card.show_id == "ppv_wrestlemania" || u.week == 48) {
        spec.theme_key = "mania";
    } else if (u.current_card.is_ppv) {
        spec.theme_key = "ppv";
    } else {
        spec.theme_key = "raw";
    }
    show_opening_arm(spec);
    u.current_card.opening_played = true;
    save_store_flush();
    return true;
}

bool career_match_in_flight() {
    return g_active_match_idx >= 0 || g_reopen_hub_pending || career_cutscene_in_flight();
}

bool career_launch_match(int match_index) {
    auto& u = universe();
    if (!u.initialized || match_index < 0 || static_cast<size_t>(match_index) >= u.current_card.matches.size()) {
        return false;
    }
    const auto& sm = u.current_card.matches[static_cast<size_t>(match_index)];
    if (sm.completed) return false;

    // Disarm any stale wide-slot flags from prior matches.
    survivor_arm_direct(0);
    lumberjack_arm_direct(0);
    native::hiac_set_armed(false);
    g_armed_survivor = false;
    g_armed_lumberjack = false;

    // 1. Select arena (WWE '13 HD -> WM2000 -> Stock No Mercy fallback).
    const int32_t arena_choice = universe_resolve_arena_choice(sm.arena_id);
    arena_choose_direct(arena_choice);
    const u8 venue_byte = static_cast<u8>(arcade_choice_venue_native(arena_choice));
    nm::select_arena() = venue_byte;
    nm::venue() = venue_byte;

    // Backstage brawl starting room override (Pool Hall=21, Parking Lot=22, Boiler Room=23).
    // Applied after gce_set_match_flags_from_kind() so it isn't reset back to select_arena().
    bool is_backstage = false;
    u8 start_area = venue_byte;
    if (sm.stipulation == "backstage_pool")         { start_area = 21u; is_backstage = true; }
    else if (sm.stipulation == "backstage_parking") { start_area = 22u; is_backstage = true; }
    else if (sm.stipulation == "backstage_boiler")  { start_area = 23u; is_backstage = true; }

    // 2. Sync live championship holders from THIS career instance (not global WWF Exhibition state!)
    //    and arm the active promotion's authentic 3D waist belt + title match presentation overlays.
    save_store_apply_to_live_state();
    {
        static constexpr const char* kSlotIds[7] = { "world", "tag", "ic", "european", "hardcore", "lightheavy", "womens" };
        auto seat_ord_for = [](const std::string& sid) -> u8 {
            if (sid.empty()) return 0u;
            const uint16_t wid = arcade_wrestlers_id_for_sid(sid);
            if (wid == 0u || native::roster_id_removed(wid)) return 0u;
            s32 ord = native::roster_id_to_ord(static_cast<s32>(wid));
            if (ord <= 0 || ord > 0xFE) {
                const int32_t f = arcade_wrestler_find_native(wid);
                if (f >= 0) ord = native::roster_ord_of_folder(f);
            }
            return (ord > 0 && ord <= 0xFE) ? static_cast<u8>(ord) : 0u;
        };
        for (u32 t = 0; t < 7u; ++t) {
            std::string h_sid, p_sid;
            int days = 1, defs = 0;
            native::universe_get_title_holder(kSlotIds[t], h_sid, p_sid, days, defs);
            const u8 h_ord = seat_ord_for(h_sid);
            const u8 p_ord = (t == 1u) ? seat_ord_for(p_sid) : 0u;
            const auto tr = nm::view::TitleRecordView(nm::addr::title_records + 0x34u * t);
            const auto he = nm::view::TitleHistoryRecordView(nm::addr::title_records + 0x34u * t);
            tr.holder() = h_ord;
            tr.partner() = p_ord;
            he.defenses() = static_cast<s8>(std::clamp(defs, 0, 99));
            he.days() = static_cast<s16>(std::clamp(days, 1, 9999));
        }
    }
    // 3. Configure match type and context, then populate slots BEFORE gce_set_match_flags_from_kind()
    //    (which inspects match_slot_superstars & match_slot_controllers to assign CPU flags!).
    const bool is_rumble   = (sm.match_type == "rumble" || sm.match_type == "battle_royal_8");
    const bool is_surv5    = (sm.match_type == "survivor_5v5");
    const bool is_surv4    = (sm.match_type == "survivor_4v4");
    const bool is_survivor = (is_surv4 || is_surv5);
    const bool is_tag6     = (sm.match_type == "tag_6man");
    const bool is_tag8     = (sm.match_type == "tag_8man");
    const bool is_multitag = (is_tag6 || is_tag8);
    const bool is_lj       = (sm.match_type == "lumberjack");
    const bool is_tag      = (sm.match_type == "tag" || is_survivor || is_multitag);
    const bool is_triple   = (sm.match_type == "triple");
    const bool is_fourway  = (sm.match_type == "fourway");
    const bool is_sixpack  = (sm.match_type == "six_pack");
    const bool is_handicap = (sm.match_type == "handicap");
    const bool is_cage     = (sm.match_type == "cage" || sm.stipulation == "cage");
    const bool is_ladder   = (sm.match_type == "ladder" || sm.stipulation == "ladder");
    const bool is_ironman  = (sm.match_type == "ironman" || sm.stipulation == "ironman");

    int belt_idx = stock_belt_index(sm.title_id);
    if ((is_survivor || is_multitag) && belt_idx >= 0 && native::belts_index_is_tag(belt_idx)) {
        // Round 9 Item 16: ordinary 2-man tag championships cannot be defended in 3v3 / 4v4+ matches.
        belt_idx = -1;
        native::belts_clear_active_match_title();
    } else {
        native::belts_set_active_match_title(u.config.scaffold_id, sm.title_id);
    }
    nm::title_on_the_line() = static_cast<s8>(belt_idx);
    nm::belt_carrier_titles() = -1;
    nm::belt_carrier_titles_1() = -1;
    nm::belt_carrier_titles_2() = -1;
    nm::belt_carrier_titles_3() = -1;

    nm::menu_context() = is_rumble ? 1 : 0;

    s32 mtype = 0x001; // Singles
    if (is_rumble)                    mtype = static_cast<s32>(nm::consts::MatchType::kRoyalRumble); // 0x200
    else if (is_cage)                 mtype = 0x010;
    else if (is_ladder)               mtype = is_tag ? 0x042 : 0x041;
    else if (is_ironman)              mtype = 0x101;
    else if (is_tag)                  mtype = 0x002;
    else if (is_fourway || is_sixpack) mtype = 0x084; // 4-Way base (+2 wide slots for 6-Pack!)
    else if (is_triple)               mtype = 0x004;
    else if (is_handicap)             mtype = 0x008;
    nm::match_type() = mtype;

    // 4. Populate entrant slots & controllers (Port 1 controls player's superstar!).
    //    Use stock clear_match_slots() so unused slots get -1 (not 0=CPU), matching Exhibition.
    native::awa_clear_match_slots();
    const P<s32> slot_ids(nm::addr::match_slot_superstars);
    const P<s32> slot_cos(nm::addr::match_slot_costumes);
    const P<s32> slot_ctl(nm::addr::match_slot_controllers);

    auto cost_for = [&](const std::string& sid) -> int {
        return (u.player.active && sid == u.player.sid) ? u.player.costume : 0;
    };
    auto ctl_for = [&](const std::string& sid, bool fallback_p1) -> int {
        if (u.player.active && sid == u.player.sid) return 1;
        return fallback_p1 ? 1 : 0;
    };

    // Pending wide-slot arming for 6-Pack Challenge (executed right after gce_set_match_flags_from_kind() / before hooks_build_match_records()).
    int pending_sixpack_extras = 0;
    uint16_t sixpack_extra_ids[4]{};
    uint8_t sixpack_extra_looks[4]{};

    if (is_rumble) {
        std::vector<std::string> all = sm.team_a_sids;
        all.insert(all.end(), sm.team_b_sids.begin(), sm.team_b_sids.end());
        all.insert(all.end(), sm.extra_sids.begin(), sm.extra_sids.end());
        const int max_cnt = (sm.match_type == "battle_royal_8") ? 8 : 30;
        const int cnt = std::min<int>(static_cast<int>(all.size()), max_cnt);
        const P<u16> eids(nm::addr::entrant_ids);
        const P<u8> ecos(nm::addr::entrant_costumes);
        for (int i = 0; i < cnt; i++) {
            const uint16_t wid = resolve_id_or_fallback(all[size_t(i)], static_cast<uint16_t>(1 + (i % 8)));
            eids[i] = wid;
            ecos[i] = static_cast<u8>(cost_for(all[size_t(i)]));
            if (i < 4) {
                slot_ids[i] = static_cast<s32>(wid);
                slot_cos[i] = cost_for(all[size_t(i)]);
                slot_ctl[i] = ctl_for(all[size_t(i)], i == 0 && !sm.involves_player);
            }
        }
        nm::entrant_list_count() = static_cast<s16>(cnt);
    } else if (is_tag) {
        const std::string a0 = sm.team_a_sids.size() > 0 ? sm.team_a_sids[0] : "steve_austin";
        const std::string a1 = sm.team_a_sids.size() > 1 ? sm.team_a_sids[1] : "the_rock";
        const std::string b0 = sm.team_b_sids.size() > 0 ? sm.team_b_sids[0] : "triple_h";
        const std::string b1 = sm.team_b_sids.size() > 1 ? sm.team_b_sids[1] : "x_pac";
        slot_ids[0] = static_cast<s32>(resolve_id_or_fallback(a0, 1));
        slot_ids[1] = static_cast<s32>(resolve_id_or_fallback(a1, 2));
        slot_ids[2] = static_cast<s32>(resolve_id_or_fallback(b0, 0x0101));
        slot_ids[3] = static_cast<s32>(resolve_id_or_fallback(b1, 0x0102));
        slot_cos[0] = cost_for(a0); slot_cos[1] = cost_for(a1);
        slot_cos[2] = cost_for(b0); slot_cos[3] = cost_for(b1);
        slot_ctl[0] = ctl_for(a0, !sm.involves_player);
        slot_ctl[1] = ctl_for(a1, false);
        slot_ctl[2] = ctl_for(b0, false);
        slot_ctl[3] = ctl_for(b1, false);
        if (is_survivor || is_multitag) {
            const int want_sz = is_surv5 ? 5 : (is_survivor || is_tag8 ? 4 : 3);
            const int avail_sz = static_cast<int>(std::min(sm.team_a_sids.size(), sm.team_b_sids.size()));
            const int sz = std::clamp(avail_sz >= 3 ? std::min(avail_sz, want_sz) : want_sz, 3, 5);
            if (avail_sz >= sz) {
                auto write_extra = [&](int pick_idx, const std::string& sid, uint16_t fb) {
                    const u32 at = nm::addr::select_picks + static_cast<u32>(pick_idx) * 12u;
                    const u16 wid = resolve_id_or_fallback(sid, fb);
                    for (u32 b = 0u; b < 12u; b++) nm::ref<u8>(at + b) = 0u;
                    nm::ref<u16>(at + 0u) = wid;
                    nm::ref<u8>(at + 2u) = static_cast<u8>(cost_for(sid));
                    nm::ref<u8>(at + 3u) = 0u; // CPU teammate
                };
                const int extra_n = sz - 2;
                for (int k = 0; k < extra_n; k++) {
                    write_extra(4 + k,           sm.team_a_sids[size_t(2 + k)], static_cast<uint16_t>(3 + k));
                    write_extra(4 + extra_n + k, sm.team_b_sids[size_t(2 + k)], static_cast<uint16_t>(0x0103 + k));
                }
                survivor_menu_set_direct(sz, 3); // Both teams' full squads picked from booked card!
            } else {
                survivor_menu_set_direct(sz, 0);
            }
            // Mode 1 = Survivor Series (elimination); Mode 2 = Regular Multi-Man Tag (single fall, elim = 0)!
            survivor_arm_direct(is_survivor ? 1 : 2);
            g_armed_survivor = true;
        }
    } else {
        const std::string a0 = sm.team_a_sids.size() > 0 ? sm.team_a_sids[0] : "steve_austin";
        const std::string b0 = sm.team_b_sids.size() > 0 ? sm.team_b_sids[0] : "the_rock";
        slot_ids[0] = static_cast<s32>(resolve_id_or_fallback(a0, 1));
        slot_ids[1] = static_cast<s32>(resolve_id_or_fallback(b0, 2));
        slot_cos[0] = cost_for(a0);
        slot_cos[1] = cost_for(b0);
        slot_ctl[0] = ctl_for(a0, !sm.involves_player);
        slot_ctl[1] = ctl_for(b0, false);
        if ((is_triple || is_fourway || is_sixpack) && sm.extra_sids.size() > 0) {
            slot_ids[2] = static_cast<s32>(resolve_id_or_fallback(sm.extra_sids[0], 0x0101));
            slot_cos[2] = cost_for(sm.extra_sids[0]);
            slot_ctl[2] = ctl_for(sm.extra_sids[0], false);
        }
        if ((is_fourway || is_sixpack) && sm.extra_sids.size() > 1) {
            slot_ids[3] = static_cast<s32>(resolve_id_or_fallback(sm.extra_sids[1], 0x0102));
            slot_cos[3] = cost_for(sm.extra_sids[1]);
            slot_ctl[3] = ctl_for(sm.extra_sids[1], false);
        }
        if (is_sixpack && sm.extra_sids.size() >= 4) {
            pending_sixpack_extras = 2;
            sixpack_extra_ids[0] = resolve_id_or_fallback(sm.extra_sids[2], 3);
            sixpack_extra_looks[0] = static_cast<uint8_t>(cost_for(sm.extra_sids[2]));
            sixpack_extra_ids[1] = resolve_id_or_fallback(sm.extra_sids[3], 4);
            sixpack_extra_looks[1] = static_cast<uint8_t>(cost_for(sm.extra_sids[3]));
        }
        if (is_lj) {
            lumberjack_arm_qa_direct(10);
            lumberjack_arm_direct(1);
            g_armed_lumberjack = true;
        }
    }

    // 5. Configure stock No Mercy rules_page_choices (0 = ON, 1 = OFF; choice 2 = Count-Out 0:10s, 3:OFF; choice 8 = Blood 0:ON, 1:FirstBlood).
    const P<u8> rules(nm::addr::rules_page_choices);
    rules[1] = 0u; // Time limit: No Time Limit (overridden below for Ironman)
    rules[2] = 0u; // Count-Out: 10 count
    rules[3] = 0u; // Pinfall: ON
    rules[4] = 0u; // Submission: ON
    rules[5] = 0u; // TKO: ON
    rules[6] = 0u; // Rope Break: ON
    rules[7] = 0u; // DQ: ON
    rules[8] = 0u; // Blood: ON (normal, not First Blood)
    rules[9] = sm.runin_sid.empty() ? 1u : 0u; // Interference ON when rival run-in active!
    rules[10] = 0u;

    if (sm.stipulation == "no_dq" || sm.stipulation == "falls_anywhere" || is_backstage) {
        rules[2] = 3u; // Count-Out OFF
        rules[7] = 1u; // DQ OFF
    } else if (sm.stipulation == "first_blood") {
        rules[3] = 1u; // Pinfall OFF
        rules[4] = 1u; // Submission OFF
        rules[7] = 1u; // DQ OFF
        rules[8] = 1u; // First Blood!
    }

    native::gce_set_match_flags_from_kind();
    nm::match_venue() = start_area;
    nm::time_limit() = is_ironman ? 3 : 0; // 0 = No Time Limit; 3 = 15-Min Ironman
    nm::match_result_bits() = 0;

    // Arm 6-Pack Challenge wide slots BEFORE hooks_build_match_records().
    if (pending_sixpack_extras > 0) {
        native::slots_add_direct(pending_sixpack_extras, sixpack_extra_ids, sixpack_extra_looks, 1, 0);
    }

    // 6. Standard Screen 42 (0x2A = MenuScreenId::kEntrance) match hand-off:
    //    Transition menu_screen to 42 just like Exhibition (native_menu_loop.cpp:1056-1061)
    //    so entrances_apply_camera, WWE '13 entrance attire/lighting/stage screens, Titantrons,
    //    native wrestler themes, and Show Opening lighting all recognize the active entrance!
    nm::view::MenuScreenView(nm::addr::menu_records)[static_cast<s32>(nm::consts::MenuScreenId::kEntrance)].cursor() = 0;
    nm::menu_screen() = static_cast<s16>(nm::consts::MenuScreenId::kEntrance);
    nm::page_colour() = 0;
    nm::page_colour_frames() = 0;
    nm::match_flags() = static_cast<s32>(static_cast<u32>(nm::match_flags()) & ~0x08000000u);
    nm::actor_mode_3() = -1;
    nm::actor_mode_2() = -1;
    nm::actor_mode_1() = -1;
    nm::actor_modes() = -1;
    native::hooks_build_match_records();
    nm::front_end_timer() = 0;
    nm::front_end_sequence() = 1;

    // 7. Arm authentic WM2000 Broadcast Show Opening (camera swoop, 5-group pyro, show theme song)
    //    if not already played for tonight's show (e.g., when starting directly into a match with no opening promo).
    (void)career_try_arm_show_opening(arena_choice, sm.arena_id, is_backstage, /*handoff_to_cutscene=*/false);

    g_active_match_idx = match_index;
    g_match_entered_live = false;
    g_reopen_hub_pending = false;
    career_hub_open(false);

    std::fprintf(stderr, "[career] launched match #%d (%s, arena choice %d, area %u, belt %d)\n",
                 match_index, sm.match_type.c_str(), arena_choice, unsigned(start_area), belt_idx);
    return true;
}

void career_on_live_match_result(const int32_t* winners, const int32_t* losers, int32_t how) {
    if (g_active_match_idx < 0) return;
    const auto& u = universe();
    if (static_cast<size_t>(g_active_match_idx) >= u.current_card.matches.size()) {
        g_active_match_idx = -1;
        return;
    }

    const auto& sm = u.current_card.matches[static_cast<size_t>(g_active_match_idx)];
    const nm::view::WrestlerView wrestlers(nm::addr::wrestler_records);
    std::vector<std::string> win_sids, lose_sids;

    auto collect = [&](const int32_t* slots, std::vector<std::string>& dst) {
        if (!slots) return;
        for (int k = 0; k < 32; k++) {
            const int32_t sl = slots[k];
            if (sl < 0 || sl >= 32) break;
            const uint16_t wid = static_cast<uint16_t>(static_cast<s16>(wrestlers[sl].superstar_s()) & 0x0FFF);
            if (wid == 0) continue;
            const std::string sid = arcade_wrestlers_sid_for_id(wid);
            if (!sid.empty() && std::find(dst.begin(), dst.end(), sid) == dst.end()) {
                dst.push_back(sid);
            }
        }
    };

    collect(winners, win_sids);
    collect(losers, lose_sids);
    const bool is_draw = ((static_cast<uint32_t>(how) & 0x1000u) != 0u) || win_sids.empty();
    const std::string finish = decode_finish_method(how, sm.match_type);

    // Compute dynamic star rating (55..100) from match duration, PPV prestige, and title stakes.
    const int mins = static_cast<int>(nm::match_minutes());
    int rating = 65 + std::min(18, mins * 3) + (u.current_card.is_ppv ? 8 : 0) + (!sm.title_id.empty() ? 6 : 0);
    rating = std::clamp(rating, 55, 100);

    const int finished_idx = g_active_match_idx;
    g_active_match_idx = -1;
    g_reopen_hub_pending = true;
    g_reopen_cooldown = 12;

    // Reset any leftover special mode / Career entrance plans from a previous match.
    fullent::clear_career_entrance_plan();
    if (g_armed_survivor)   { survivor_arm_direct(0);   g_armed_survivor = false; }
    if (g_armed_lumberjack) { lumberjack_arm_direct(0); g_armed_lumberjack = false; }

    universe_record_match_outcome(win_sids, lose_sids, is_draw, sm.title_id, finished_idx, finish, rating);
    std::fprintf(stderr, "[career] captured result for match #%d: %s (rating %d)\n",
                 finished_idx, finish.c_str(), rating);
}

void career_launcher_tick() {
    // Service active Career Mode 3D Story cutscenes first (seamless Cutscene -> Match handoff!).
    if (career_cutscene_in_flight()) {
        career_cutscene_tick();
        return;
    }

    const s32 mode = nm::front_end_mode();
    const u8 vmode = nm::venue_mode();
    const bool in_menus = (vmode == 0u && mode == 0 && nm::front_end_sequence() == 0);

    // Track whether the launched match has transitioned out of menus into entrances (vmode=3) or match (vmode=1).
    if (g_active_match_idx >= 0) {
        if (vmode != 0u || mode == -5 || mode == -2 || mode == -9) {
            g_match_entered_live = true;
        } else if (g_match_entered_live && in_menus) {
            // Player quit mid-match via Pause -> Quit: clean up and re-open Career Hub without recording a loss.
            show_opening_clear();
            belts_clear_active_match_title();
            g_active_match_idx = -1;
            g_match_entered_live = false;
            // Reset any leftover special mode / Career entrance plans from a previous match.
    fullent::clear_career_entrance_plan();
    if (g_armed_survivor)   { survivor_arm_direct(0);   g_armed_survivor = false; }
            if (g_armed_lumberjack) { lumberjack_arm_direct(0); g_armed_lumberjack = false; }
            g_reopen_hub_pending = true;
            g_reopen_cooldown = 10;
        }
    }

    if (g_reopen_hub_pending && in_menus) {
        if (g_reopen_cooldown > 0) {
            g_reopen_cooldown--;
        } else {
            g_reopen_hub_pending = false;
            belts_clear_active_match_title();
            career_hub_open(true);
        }
    }
}

} // namespace native
