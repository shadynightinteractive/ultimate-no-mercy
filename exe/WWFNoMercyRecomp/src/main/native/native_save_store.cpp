// native_save_store.cpp -- authoritative native JSON save store (<save>.career.json).
//
// Persists full championship lineages (stock + custom belts, unlimited reign histories),
// exhibition/show card presets (up to 32+ wrestlers), multi-slot story/career saves,
// career W/L/D stats, int64_t money, and Season/Universe calendar state atomically to disk
// keyed by stable wrestler string IDs.
#include "native_belts.h"
#include "native_save_store.h"
#include "nm_story_state.h"
#include "nm_universe.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>

#include "ultramodern/ultramodern.hpp"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_globals.h"
#include "nm_tier2_state.h"
#include "nm_views.h"
#include "native_roster.h"

std::string arcade_wrestlers_sid_for_id(uint16_t id);
uint16_t arcade_wrestlers_id_for_sid(const std::string& sid);
int32_t arcade_wrestler_find_native(uint32_t id);

namespace {

using json = nlohmann::json;

constexpr u32 kRtTitleSize  = 0x34u;
constexpr u32 kRtPresetSize = 0x22u;
constexpr u32 kStockTitleCount = 7u;
constexpr u32 kStockPresetCount = 15u;

struct StockBeltDef {
    const char* id;
    const char* name;
    bool is_tag;
};

constexpr StockBeltDef kStockBelts[kStockTitleCount] = {
    { "world",      "WWF Championship",         false },
    { "tag",        "WWF Tag Team Championship", true },
    { "ic",         "Intercontinental Championship", false },
    { "european",   "European Championship",    false },
    { "hardcore",   "Hardcore Championship",    false },
    { "lightheavy", "Light Heavyweight Championship", false },
    { "womens",     "Women's Championship",     false },
};

inline nm::view::TitleRecordView rt_title_entry(u32 t, u32 i) {
    return nm::view::TitleRecordView(nm::addr::title_records + kRtTitleSize * t + 8u * i);
}

inline nm::view::PresetRecordView rt_preset_entry(u32 p) {
    return nm::view::PresetRecordView(nm::addr::card_entries + p * kRtPresetSize);
}

std::filesystem::path career_save_path() {
    std::filesystem::path p = ultramodern::get_save_file_path();
    if (p.empty()) return {};
    p += ".career.json";
    return p;
}

uint64_t now_unix_ms() {
    using namespace std::chrono;
    return static_cast<uint64_t>(duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count());
}

std::string sid_from_ord(uint8_t ord) {
    if (ord == 0u || ord == 0xFFu) return "";
    const u32 id = native::roster_ord_to_id(static_cast<s32>(ord));
    if (id == 0u) return "";
    return arcade_wrestlers_sid_for_id(static_cast<uint16_t>(id & 0xFFFFu));
}

uint8_t ord_from_sid(const std::string& sid) {
    if (sid.empty()) return 0u;
    const uint16_t id = arcade_wrestlers_id_for_sid(sid);
    if (id == 0u) return 0u;
    if (native::roster_id_removed(id)) return 0u;
    s32 ord = native::roster_id_to_ord(static_cast<s32>(id));
    if (ord <= 0 || ord > 0xFE) {
        // Unseated folder wrestler (Revenge / WM2000 / VPW2 / Mod): seat cleanly so their championship reign loads!
        const int32_t f = arcade_wrestler_find_native(id);
        if (f >= 0) ord = native::roster_ord_of_folder(f);
    }
    if (ord <= 0 || ord > 0xFE) return 0u;
    return static_cast<uint8_t>(ord);
}

json reign_to_json(const nm::save::TitleReign& r) {
    json j = {
        { "holder_id", r.holder_id },
        { "holder_costume", r.holder_costume },
        { "defenses", r.defenses },
        { "days", r.days },
        { "won_week", r.won_week },
        { "won_year", r.won_year },
        { "active", r.active },
    };
    if (!r.partner_id.empty()) {
        j["partner_id"] = r.partner_id;
        j["partner_costume"] = r.partner_costume;
    }
    return j;
}

nm::save::TitleReign reign_from_json(const json& j) {
    nm::save::TitleReign r;
    if (!j.is_object()) return r;
    r.holder_id       = j.value("holder_id", "");
    r.partner_id      = j.value("partner_id", "");
    r.holder_costume  = j.value("holder_costume", 0);
    r.partner_costume = j.value("partner_costume", 0);
    r.defenses        = j.value("defenses", 0);
    r.days            = j.value("days", 0);
    r.won_week        = j.value("won_week", 0);
    r.won_year        = j.value("won_year", 0);
    r.active          = j.value("active", false);
    return r;
}

json story_slot_to_json(const nm::save::StorySaveSlot& s) {
    json roles_j = json::object();
    for (const auto& kv : s.roles) roles_j[std::to_string(kv.first)] = kv.second;
    json rc_j = json::object();
    for (const auto& kv : s.role_costumes) rc_j[std::to_string(kv.first)] = kv.second;
    json seen_j = json::array();
    for (int n : s.nodes_seen) seen_j.push_back(n);
    return json{
        { "slot_id", s.slot_id },
        { "story_id", s.story_id },
        { "story_title", s.story_title },
        { "belt", s.belt },
        { "current_node", s.current_node },
        { "retries_left", s.retries_left },
        { "money", s.money },
        { "vars", s.vars },
        { "string_vars", s.string_vars },
        { "roles", roles_j },
        { "role_costumes", rc_j },
        { "nodes_seen", seen_j },
        { "saved_unix_ms", s.saved_unix_ms },
    };
}

nm::save::StorySaveSlot story_slot_from_json(const json& j) {
    nm::save::StorySaveSlot s;
    if (!j.is_object()) return s;
    s.slot_id       = j.value("slot_id", "");
    s.story_id      = j.value("story_id", "");
    s.story_title   = j.value("story_title", "");
    s.belt          = j.value("belt", 0);
    s.current_node  = j.value("current_node", 1);
    s.retries_left  = j.value("retries_left", 0);
    s.money         = j.value("money", int64_t(0));
    s.saved_unix_ms = j.value("saved_unix_ms", uint64_t(0));
    if (j.contains("vars") && j["vars"].is_object()) {
        for (auto it = j["vars"].begin(); it != j["vars"].end(); ++it) {
            if (it.value().is_number_integer()) s.vars[it.key()] = it.value().get<int64_t>();
        }
    }
    if (j.contains("string_vars") && j["string_vars"].is_object()) {
        for (auto it = j["string_vars"].begin(); it != j["string_vars"].end(); ++it) {
            if (it.value().is_string()) s.string_vars[it.key()] = it.value().get<std::string>();
        }
    }
    if (j.contains("roles") && j["roles"].is_object()) {
        for (auto it = j["roles"].begin(); it != j["roles"].end(); ++it) {
            if (it.value().is_string()) s.roles[std::atoi(it.key().c_str())] = it.value().get<std::string>();
        }
    }
    if (j.contains("role_costumes") && j["role_costumes"].is_object()) {
        for (auto it = j["role_costumes"].begin(); it != j["role_costumes"].end(); ++it) {
            if (it.value().is_number_integer()) s.role_costumes[std::atoi(it.key().c_str())] = it.value().get<int>();
        }
    }
    if (j.contains("nodes_seen") && j["nodes_seen"].is_array()) {
        for (const auto& v : j["nodes_seen"]) {
            if (v.is_number_integer()) s.nodes_seen.insert(v.get<int>());
        }
    }
    return s;
}

}  // namespace

namespace nm::save {

void CareerSaveStore::ensure_stock_titles() {
    for (int i = 0; i < static_cast<int>(kStockTitleCount); i++) {
        if (find_stock_title(i) != nullptr) continue;
        TitleLineage tl;
        tl.id = kStockBelts[i].id;
        tl.name = kStockBelts[i].name;
        tl.is_tag = kStockBelts[i].is_tag;
        tl.stock_index = i;
        titles.push_back(std::move(tl));
    }
}

TitleLineage* CareerSaveStore::find_title(const std::string& id) {
    for (auto& t : titles) {
        if (t.id == id) return &t;
    }
    return nullptr;
}

TitleLineage* CareerSaveStore::find_stock_title(int stock_idx) {
    for (auto& t : titles) {
        if (t.stock_index == stock_idx) return &t;
    }
    return nullptr;
}

}  // namespace nm::save

namespace native {

nm::save::CareerSaveStore& save_store() {
    static nm::save::CareerSaveStore g_store;
    return g_store;
}

bool save_store_load() {
    auto& st = save_store();
    st.ensure_stock_titles();
    const std::filesystem::path path = career_save_path();
    if (path.empty()) return false;
    auto try_parse = [](const std::filesystem::path& p, json& out) -> bool {
        std::ifstream in(p, std::ios::binary);
        if (!in) return false;
        out = json::parse(in, nullptr, false);
        return !out.is_discarded() && out.is_object();
    };
    json j;
    if (!try_parse(path, j)) {
        std::filesystem::path bak = path;
        bak += ".bak";
        if (try_parse(bak, j)) {
            std::fprintf(stderr, "[career_save] primary %s unavailable; recovered from %s\n",
                         path.filename().string().c_str(), bak.filename().string().c_str());
        } else {
            std::error_code ec;
            if (std::filesystem::exists(path, ec)) {
                std::fprintf(stderr, "[career_save] %s invalid JSON; starting clean\n", path.filename().string().c_str());
            }
            st.loaded = true;
            belts_sync_to_save_store();
            return false;
        }
    }
    st.schema_version = j.value("schema_version", 1);
    st.money = j.value("money", int64_t(0));
    if (j.contains("titles") && j["titles"].is_array()) {
        st.titles.clear();
        for (const auto& tj : j["titles"]) {
            if (!tj.is_object()) continue;
            nm::save::TitleLineage tl;
            tl.id = tj.value("id", "");
            tl.name = tj.value("name", tl.id);
            tl.is_tag = tj.value("is_tag", false);
            tl.stock_index = tj.value("stock_index", -1);
            if (tj.contains("reigns") && tj["reigns"].is_array()) {
                for (const auto& rj : tj["reigns"]) tl.reigns.push_back(reign_from_json(rj));
            }
            if (!tl.id.empty()) st.titles.push_back(std::move(tl));
        }
        st.ensure_stock_titles();
    }
    if (j.contains("presets") && j["presets"].is_array()) {
        st.presets.clear();
        for (const auto& pj : j["presets"]) {
            if (!pj.is_object()) continue;
            nm::save::MatchCardPreset mp;
            mp.id = pj.value("id", "");
            mp.name = pj.value("name", "");
            mp.match_type = pj.value("match_type", "single");
            mp.arena_id = pj.value("arena_id", "");
            mp.title_id = pj.value("title_id", "");
            mp.rules_mask = pj.value("rules_mask", 0u);
            mp.stock_slot = pj.value("stock_slot", -1);
            if (pj.contains("entrants") && pj["entrants"].is_array()) {
                for (const auto& ej : pj["entrants"]) {
                    if (!ej.is_object()) continue;
                    mp.entrants.push_back({
                        ej.value("wrestler_id", ""),
                        ej.value("costume", 0),
                        ej.value("team", 0),
                        ej.value("control", 0),
                    });
                }
            }
            st.presets.push_back(std::move(mp));
        }
    }
    if (j.contains("story_slots") && j["story_slots"].is_object()) {
        st.story_slots.clear();
        for (auto it = j["story_slots"].begin(); it != j["story_slots"].end(); ++it) {
            auto slot = story_slot_from_json(it.value());
            if (slot.slot_id.empty()) slot.slot_id = it.key();
            st.story_slots[slot.slot_id] = std::move(slot);
        }
    }
    if (j.contains("wrestler_stats") && j["wrestler_stats"].is_object()) {
        st.wrestler_stats.clear();
        for (auto it = j["wrestler_stats"].begin(); it != j["wrestler_stats"].end(); ++it) {
            if (!it.value().is_object()) continue;
            nm::save::WrestlerCareerStats ws;
            ws.wins           = it.value().value("wins", 0);
            ws.losses         = it.value().value("losses", 0);
            ws.draws          = it.value().value("draws", 0);
            ws.title_reigns   = it.value().value("title_reigns", 0);
            ws.title_defenses = it.value().value("title_defenses", 0);
            ws.win_streak     = it.value().value("win_streak", 0);
            ws.momentum       = it.value().value("momentum", 50);
            ws.alignment      = it.value().value("alignment", "face");
            ws.brand          = it.value().value("brand", "");
            ws.faction        = it.value().value("faction", "");
            st.wrestler_stats[it.key()] = std::move(ws);
        }
    }
    if (j.contains("stable_pages") && j["stable_pages"].is_array()) {
        st.stable_pages.clear();
        for (const auto& sj : j["stable_pages"]) {
            if (!sj.is_object()) continue;
            nm::save::StablePageEntry sp;
            sp.base_name = sj.value("base_name", "");
            sp.part = sj.value("part", 1);
            if (sj.contains("wrestlers") && sj["wrestlers"].is_array()) {
                for (const auto& wj : sj["wrestlers"]) {
                    if (wj.is_string()) sp.wrestlers.push_back(wj.get<std::string>());
                }
            }
            st.stable_pages.push_back(std::move(sp));
        }
    }
    if (j.contains("universe_state") && j["universe_state"].is_object()) {
        st.universe_state = j["universe_state"];
    }
    st.active_career_id = j.value("active_career_id", std::string());
    st.career_saves.clear();
    if (j.contains("career_saves") && j["career_saves"].is_object()) {
        for (auto it = j["career_saves"].begin(); it != j["career_saves"].end(); ++it) {
            if (it.value().is_object() && it.value().value("initialized", false)) {
                st.career_saves[it.key()] = it.value();
            }
        }
    }
    // Seamless migration: promote a legacy single-slot universe_state into career_saves["career_1"].
    if (st.career_saves.empty() && st.universe_state.is_object() &&
        st.universe_state.value("initialized", false) &&
        st.universe_state.contains("player") && st.universe_state["player"].is_object() &&
        st.universe_state["player"].value("active", false)) {
        const std::string cid = st.active_career_id.empty() ? std::string("career_1") : st.active_career_id;
        st.active_career_id = cid;
        st.career_saves[cid] = st.universe_state;
    }
    st.loaded = true;
    st.dirty = false;
    belts_sync_to_save_store();
    universe_on_save_loaded();
    std::fprintf(stderr, "[career_save] loaded %s (%zu titles, %zu presets, %zu story slots, %zu stats)\n",
                 path.filename().string().c_str(), st.titles.size(), st.presets.size(),
                 st.story_slots.size(), st.wrestler_stats.size());
    std::fflush(stderr);
    return true;
}

bool save_store_flush() {
    auto& st = save_store();
    st.ensure_stock_titles();
    universe_on_save_flush();
    const std::filesystem::path path = career_save_path();
    if (path.empty()) return false;

    json titles_j = json::array();
    for (const auto& tl : st.titles) {
        json reigns_j = json::array();
        for (const auto& r : tl.reigns) reigns_j.push_back(reign_to_json(r));
        titles_j.push_back({
            { "id", tl.id },
            { "name", tl.name },
            { "is_tag", tl.is_tag },
            { "stock_index", tl.stock_index },
            { "reigns", reigns_j },
        });
    }

    json presets_j = json::array();
    for (const auto& mp : st.presets) {
        json ents_j = json::array();
        for (const auto& e : mp.entrants) {
            ents_j.push_back({
                { "wrestler_id", e.wrestler_id },
                { "costume", e.costume },
                { "team", e.team },
                { "control", e.control },
            });
        }
        presets_j.push_back({
            { "id", mp.id },
            { "name", mp.name },
            { "match_type", mp.match_type },
            { "arena_id", mp.arena_id },
            { "title_id", mp.title_id },
            { "rules_mask", mp.rules_mask },
            { "stock_slot", mp.stock_slot },
            { "entrants", ents_j },
        });
    }

    json slots_j = json::object();
    for (const auto& kv : st.story_slots) slots_j[kv.first] = story_slot_to_json(kv.second);

    json stats_j = json::object();
    for (const auto& kv : st.wrestler_stats) {
        stats_j[kv.first] = {
            { "wins", kv.second.wins },
            { "losses", kv.second.losses },
            { "draws", kv.second.draws },
            { "title_reigns", kv.second.title_reigns },
            { "title_defenses", kv.second.title_defenses },
            { "win_streak", kv.second.win_streak },
            { "momentum", kv.second.momentum },
            { "alignment", kv.second.alignment },
            { "brand", kv.second.brand },
            { "faction", kv.second.faction },
        };
    }

    json stables_j = json::array();
    for (const auto& sp : st.stable_pages) {
        stables_j.push_back({
            { "base_name", sp.base_name },
            { "part", sp.part },
            { "wrestlers", sp.wrestlers },
        });
    }

    json careers_j = json::object();
    for (const auto& kv : st.career_saves) {
        if (kv.second.is_object()) careers_j[kv.first] = kv.second;
    }

    json root = {
        { "about", "Ultimate No Mercy authoritative career/save store (unbounded titles, reigns, presets, story slots, stats, season state)" },
        { "schema_version", st.schema_version },
        { "money", st.money },
        { "titles", titles_j },
        { "presets", presets_j },
        { "story_slots", slots_j },
        { "wrestler_stats", stats_j },
        { "stable_pages", stables_j },
        { "universe_state", st.universe_state },
        { "active_career_id", st.active_career_id },
        { "career_saves", careers_j },
    };

    std::error_code ec;
    if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path(), ec);
    std::filesystem::path tmp = path;
    tmp += ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out << root.dump(2) << "\n";
        out.flush();
        if (!out.good()) return false;
    }
    // Keep a rotating .bak snapshot of the last known-good career save before replacing.
    if (std::filesystem::is_regular_file(path, ec)) {
        std::filesystem::path bak = path;
        bak += ".bak";
        std::filesystem::copy_file(path, bak, std::filesystem::copy_options::overwrite_existing, ec);
        ec.clear();
    }
    std::filesystem::rename(tmp, path, ec);
    if (ec) {
        // Fallback on Windows if destination exists during replace.
        std::filesystem::remove(path, ec);
        ec.clear();
        std::filesystem::rename(tmp, path, ec);
    }
    if (ec) {
        std::fprintf(stderr, "[career_save] atomic write failed for %s: %s\n",
                     path.filename().string().c_str(), ec.message().c_str());
        return false;
    }
    st.dirty = false;
    return true;
}

void save_store_capture_live_state() {
    auto& st = save_store();
    if (!st.loaded) save_store_load();
    st.ensure_stock_titles();

    // Capture live money (keeping int64_t high watermark if larger than stock s16).
    const int64_t live_money = static_cast<int64_t>(static_cast<s16>(nm::story_money()));
    if (live_money > st.money || st.money <= 32767) {
        st.money = live_money;
    }

    // Capture all 7 stock title histories (entries 0..5) by stable string ID before Flash sanitization strips added wrestlers.
    for (u32 t = 0; t < kStockTitleCount; t++) {
        auto* tl = st.find_stock_title(static_cast<int>(t));
        if (!tl) continue;
        std::vector<nm::save::TitleReign> captured;
        for (u32 i = 0; i < 6u; i++) {
            const auto e = rt_title_entry(t, i);
            const auto he = nm::view::TitleHistoryRecordView(nm::addr::title_records + kRtTitleSize * t + 8u * i);
            const std::string h_sid = sid_from_ord(static_cast<uint8_t>(e.holder()));
            const std::string p_sid = sid_from_ord(static_cast<uint8_t>(e.partner()));
            if (h_sid.empty() && p_sid.empty()) continue;
            nm::save::TitleReign r;
            r.holder_id = h_sid;
            r.partner_id = p_sid;
            r.holder_costume = static_cast<int>(static_cast<uint8_t>(e.holder_costume()));
            r.partner_costume = static_cast<int>(static_cast<uint8_t>(e.partner_costume()));
            r.defenses = static_cast<int>(static_cast<uint8_t>(he.defenses()));
            r.days = static_cast<int>(static_cast<uint16_t>(he.days()));
            r.active = (i == 0u);
            captured.push_back(std::move(r));
        }
        if (!captured.empty()) {
            // Preserve any deeper historical reigns beyond entry 5 that were already recorded in the JSON store.
            if (tl->reigns.size() > 6u) {
                captured.insert(captured.end(), tl->reigns.begin() + 6, tl->reigns.end());
            }
            tl->reigns = std::move(captured);
        }
    }

    // Capture any stock exhibition presets that include folder wrestlers (so Flash sanitization doesn't lose them).
    for (u32 p = 0; p < kStockPresetCount; p++) {
        const auto pr = rt_preset_entry(p);
        bool any_ent = false;
        bool has_added = false;
        nm::save::MatchCardPreset mp;
        mp.id = "stock_preset_" + std::to_string(p);
        mp.name = "Preset " + std::to_string(p + 1);
        mp.stock_slot = static_cast<int>(p);
        for (u32 s = 0; s < 4u; s++) {
            const uint16_t wid = static_cast<uint16_t>(pr.superstar_u(s));
            if (wid == 0u || wid == 0xFFFFu) continue;
            any_ent = true;
            const s32 ord = native::roster_id_to_ord(static_cast<s32>(wid & 0x0FFFu));
            if (ord > 0 && native::roster_ord_is_new(ord)) has_added = true;
            mp.entrants.push_back({
                arcade_wrestlers_sid_for_id(wid & 0x0FFFu),
                static_cast<int>(static_cast<uint8_t>(pr.costume(s))),
                static_cast<int>(s / 2u),
                0,
            });
        }
        if (!any_ent || !has_added) continue;
        bool updated = false;
        for (auto& existing : st.presets) {
            if (existing.stock_slot == static_cast<int>(p)) {
                existing = mp;
                updated = true;
                break;
            }
        }
        if (!updated) st.presets.push_back(std::move(mp));
    }

    st.dirty = true;
    save_store_flush();
}

void save_store_apply_to_live_state() {
    auto& st = save_store();
    if (!st.loaded) save_store_load();
    st.ensure_stock_titles();

    // Restore saved reigns (both added/imported wrestlers AND stock reigns stripped/vacant in Flash) into live title_records.
    for (u32 t = 0; t < kStockTitleCount; t++) {
        auto* tl = st.find_stock_title(static_cast<int>(t));
        if (!tl || tl->reigns.empty()) continue;
        const size_t limit = std::min<size_t>(tl->reigns.size(), 6u);
        size_t applied_reigns = 0u;
        for (size_t i = 0; i < limit; i++) {
            const auto& r = tl->reigns[i];
            const uint8_t h_ord = ord_from_sid(r.holder_id);
            const uint8_t p_ord = ord_from_sid(r.partner_id);
            if (h_ord == 0u && p_ord == 0u) continue;
            const auto e = rt_title_entry(t, static_cast<u32>(i));
            const auto he = nm::view::TitleHistoryRecordView(nm::addr::title_records + kRtTitleSize * t + 8u * static_cast<u32>(i));
            const bool any_new = (h_ord != 0u && native::roster_ord_is_new(h_ord)) ||
                                 (p_ord != 0u && native::roster_ord_is_new(p_ord));
            const bool live_vacant = (static_cast<uint8_t>(e.holder()) == 0u);
            if (!any_new && !live_vacant) {
                applied_reigns++;
                continue;
            }
            if (h_ord != 0u) {
                e.holder() = h_ord;
                e.holder_costume() = static_cast<uint8_t>(r.holder_costume);
            }
            if (p_ord != 0u) {
                e.partner() = p_ord;
                e.partner_costume() = static_cast<uint8_t>(r.partner_costume);
            }
            if (r.defenses > 0 && static_cast<uint8_t>(he.defenses()) == 0u) {
                he.defenses() = static_cast<s8>(std::min(r.defenses, 99));
            }
            if (r.days > 0 && static_cast<uint16_t>(he.days()) == 0u) {
                he.days() = static_cast<s16>(std::min(r.days, 9999));
            }
            applied_reigns++;
        }
        const auto rec = nm::view::TitleRecordView(nm::addr::title_records + kRtTitleSize * t);
        if (applied_reigns > 0u && static_cast<u16>(rec.holder_u()) < applied_reigns) {
            rec.holder_u() = static_cast<u16>(std::min<size_t>(tl->reigns.size(), 99u));
        }
    }

    // Restore stock exhibition preset slots that had folder wrestlers stripped during Flash write.
    for (const auto& mp : st.presets) {
        if (mp.stock_slot < 0 || mp.stock_slot >= static_cast<int>(kStockPresetCount)) continue;
        const auto pr = rt_preset_entry(static_cast<u32>(mp.stock_slot));
        for (size_t s = 0; s < mp.entrants.size() && s < 4u; s++) {
            const uint16_t wid = arcade_wrestlers_id_for_sid(mp.entrants[s].wrestler_id);
            if (wid == 0u || native::roster_id_removed(wid)) continue;
            pr.superstar_u(static_cast<u32>(s)) = wid;
            pr.costume(static_cast<u32>(s)) = static_cast<uint8_t>(mp.entrants[s].costume);
        }
    }
}

void save_store_record_title_change(const std::string& title_id,
                                    const std::string& new_holder_sid,
                                    int holder_costume,
                                    const std::string& new_partner_sid,
                                    int partner_costume,
                                    int week,
                                    int year) {
    auto& st = save_store();
    if (!st.loaded) save_store_load();
    st.ensure_stock_titles();
    auto* tl = st.find_title(title_id);
    if (!tl) {
        nm::save::TitleLineage created;
        created.id = title_id;
        created.name = title_id;
        created.is_tag = !new_partner_sid.empty();
        st.titles.push_back(std::move(created));
        tl = &st.titles.back();
    }
    for (auto& r : tl->reigns) r.active = false;
    nm::save::TitleReign reign;
    reign.holder_id = new_holder_sid;
    reign.partner_id = new_partner_sid;
    reign.holder_costume = holder_costume;
    reign.partner_costume = partner_costume;
    reign.won_week = week;
    reign.won_year = year;
    reign.active = !new_holder_sid.empty();
    tl->reigns.insert(tl->reigns.begin(), std::move(reign));

    if (!new_holder_sid.empty()) st.wrestler_stats[new_holder_sid].title_reigns++;
    if (!new_partner_sid.empty()) st.wrestler_stats[new_partner_sid].title_reigns++;

    // Mirror onto live stock title record if this is one of the 7 stock belts.
    if (tl->stock_index >= 0 && tl->stock_index < static_cast<int>(kStockTitleCount)) {
        const u32 t = static_cast<u32>(tl->stock_index);
        for (int i = 5; i > 0; i--) nm::state::copy_title_entry(t, static_cast<u32>(i), static_cast<u32>(i - 1));
        nm::state::zero_title_entry(t, 0u);
        const uint8_t h_ord = ord_from_sid(new_holder_sid);
        const uint8_t p_ord = ord_from_sid(new_partner_sid);
        const auto e = rt_title_entry(t, 0u);
        if (h_ord != 0u) { e.holder() = h_ord; e.holder_costume() = static_cast<uint8_t>(holder_costume); }
        if (p_ord != 0u) { e.partner() = p_ord; e.partner_costume() = static_cast<uint8_t>(partner_costume); }
    }
    st.dirty = true;
    save_store_flush();
}

void save_store_record_title_defense(const std::string& title_id) {
    auto& st = save_store();
    if (!st.loaded) save_store_load();
    auto* tl = st.find_title(title_id);
    if (!tl || tl->reigns.empty() || !tl->reigns[0].active) return;
    tl->reigns[0].defenses++;
    if (!tl->reigns[0].holder_id.empty()) st.wrestler_stats[tl->reigns[0].holder_id].title_defenses++;
    if (!tl->reigns[0].partner_id.empty()) st.wrestler_stats[tl->reigns[0].partner_id].title_defenses++;
    st.dirty = true;
    save_store_flush();
}

void save_store_record_match_result(const std::vector<std::string>& winner_sids,
                                    const std::vector<std::string>& loser_sids,
                                    bool is_draw) {
    auto& st = save_store();
    if (!st.loaded) save_store_load();
    if (is_draw) {
        for (const auto& s : winner_sids) if (!s.empty()) st.wrestler_stats[s].draws++;
        for (const auto& s : loser_sids) if (!s.empty()) st.wrestler_stats[s].draws++;
    } else {
        for (const auto& s : winner_sids) {
            if (s.empty()) continue;
            auto& ws = st.wrestler_stats[s];
            ws.wins++;
            ws.win_streak = (ws.win_streak >= 0) ? (ws.win_streak + 1) : 1;
            ws.momentum = std::min(100, ws.momentum + 6);
        }
        for (const auto& s : loser_sids) {
            if (s.empty()) continue;
            auto& ws = st.wrestler_stats[s];
            ws.losses++;
            ws.win_streak = (ws.win_streak <= 0) ? (ws.win_streak - 1) : -1;
            ws.momentum = std::max(0, ws.momentum - 4);
        }
    }
    st.dirty = true;
    save_store_flush();
}

void save_store_record_match_slots(const int32_t* winners, const int32_t* losers, int32_t how) {
    if (!winners && !losers) return;
    // Story Mode matches are recorded by career_on_story_match_end (with title/universe metadata).
    if (nm::state::story_rt().active) return;
    const nm::view::WrestlerView wrestlers(nm::addr::wrestler_records);
    const int slot_cap = nm::consts::Slots::kMaxWideSlots;
    std::vector<std::string> win_sids, lose_sids;
    auto collect = [&](const int32_t* list, std::vector<std::string>& dst) {
        if (!list) return;
        for (int i = 0; i < 32; ++i) {
            const int32_t slot = list[i];
            if (slot < 0) break;
            if (slot >= slot_cap) continue;
            const s16 raw = wrestlers[slot].superstar_s();
            if (raw <= 0) continue;
            const std::string sid = arcade_wrestlers_sid_for_id(static_cast<uint16_t>(raw) & 0x0FFFu);
            if (!sid.empty()) dst.push_back(sid);
        }
    };
    collect(winners, win_sids);
    collect(losers, lose_sids);
    if (win_sids.empty() && lose_sids.empty()) return;
    const bool is_draw = win_sids.empty() || ((static_cast<uint32_t>(how) & 0x10u) != 0u);
    save_store_record_match_result(win_sids, lose_sids, is_draw);
}

bool save_store_save_story_slot(const nm::save::StorySaveSlot& slot, bool flush_now) {
    if (slot.slot_id.empty()) return false;
    auto& st = save_store();
    if (!st.loaded) save_store_load();
    nm::save::StorySaveSlot copy = slot;
    if (copy.saved_unix_ms == 0) copy.saved_unix_ms = now_unix_ms();
    st.story_slots[copy.slot_id] = std::move(copy);
    st.dirty = true;
    return flush_now ? save_store_flush() : true;
}

bool save_store_load_story_slot(const std::string& slot_id, nm::save::StorySaveSlot& out) {
    auto& st = save_store();
    if (!st.loaded) save_store_load();
    const auto it = st.story_slots.find(slot_id);
    if (it == st.story_slots.end()) return false;
    out = it->second;
    return true;
}

bool save_store_delete_story_slot(const std::string& slot_id, bool flush_now) {
    auto& st = save_store();
    if (!st.loaded) save_store_load();
    if (st.story_slots.erase(slot_id) == 0) return false;
    st.dirty = true;
    return flush_now ? save_store_flush() : true;
}

std::vector<std::string> save_store_list_story_slots() {
    auto& st = save_store();
    if (!st.loaded) save_store_load();
    std::vector<std::string> out;
    out.reserve(st.story_slots.size());
    for (const auto& kv : st.story_slots) out.push_back(kv.first);
    std::sort(out.begin(), out.end());
    return out;
}

}  // namespace native
