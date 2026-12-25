// nm_custom_groups.cpp -- Persistent player-created custom wrestler groups (content/custom_groups.json).
#include "nm_custom_groups.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <unordered_map>
#include <unordered_set>

#include "json/json.hpp"
#include "../arcade_host.h"

// Host roster SID <-> 16-bit ID resolution (arcade_wrestlers.cpp)
uint16_t arcade_wrestlers_id_for_sid(const std::string& sid);
std::string arcade_wrestlers_sid_for_id(uint16_t id);

namespace nm::custom_groups {
namespace {

using json = nlohmann::json;
namespace fs = std::filesystem;

std::mutex g_mu;
bool g_loaded = false;
std::vector<Group> g_groups;
std::vector<std::string> g_favorites;
std::unordered_set<uint16_t> g_fav_id_cache;
bool g_fav_cache_dirty = true;
std::vector<std::string> g_arena_favorites;
std::unordered_set<std::string> g_arena_fav_set;
std::unordered_map<std::string, uint16_t> g_builtin_sids;
std::unordered_map<uint16_t, std::string> g_builtin_id_to_sid;
bool g_builtin_loaded = false;

fs::path store_path() {
    return arcade::program_folder() / "content" / "custom_groups.json";
}

std::string clean_group_name(const std::string& raw) {
    std::string out;
    out.reserve(20);
    bool prev_sp = true;
    for (unsigned char c : raw) {
        if (c < 32 || c > 126) continue;
        if (c == ' ') {
            if (prev_sp || out.empty()) continue;
            prev_sp = true;
            out.push_back(' ');
        } else {
            prev_sp = false;
            out.push_back(static_cast<char>(std::toupper(c)));
        }
        if (out.size() >= 20u) break;
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

std::string lower_ascii(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (unsigned char c : s) out.push_back(static_cast<char>(std::tolower(c)));
    return out;
}

void ensure_builtins_locked() {
    if (g_builtin_loaded) return;
    g_builtin_loaded = true;
    std::ifstream in(arcade::program_folder() / "stories" / "_roster.json");
    if (!in) return;
    json j = json::parse(in, nullptr, false);
    if (!j.is_object()) return;
    for (auto it = j.begin(); it != j.end(); ++it) {
        if (!it.value().is_number_integer()) continue;
        const int64_t v = it.value().get<int64_t>();
        if (v <= 0 || v >= 0x1000) continue;
        if (it.key().rfind("@ID:", 0) == 0) {
            const std::string low = lower_ascii(it.key().substr(4));
            const uint16_t wid = static_cast<uint16_t>(v);
            g_builtin_sids[low] = wid;
            if (!g_builtin_id_to_sid.count(wid)) g_builtin_id_to_sid[wid] = low;
        }
    }
}

uint16_t resolve_one_sid_unlocked_builtins(const std::string& raw_sid) {
    const std::string s = lower_ascii(raw_sid);
    if (s.empty()) return 0u;
    uint16_t id = arcade_wrestlers_id_for_sid(s);
    if (id == 0 && s.rfind("caw_", 0) == 0) {
        const int k = std::atoi(s.c_str() + 4);
        if (k >= 1 && k <= 18 && s == "caw_" + std::to_string(k)) {
            id = static_cast<uint16_t>(0x0A00 + k);
        }
    }
    if (id == 0) {
        auto it = g_builtin_sids.find(s);
        if (it != g_builtin_sids.end()) id = it->second;
    }
    return id;
}

std::string sid_for_id_locked(uint16_t raw_id) {
    const uint16_t id = static_cast<uint16_t>(raw_id & 0x0FFFu);
    if (id == 0u) return "";
    ensure_builtins_locked();
    if ((id & 0x0F00u) == 0x0A00u) {
        const int k = int(id & 0xFFu);
        if (k >= 1 && k <= 18) return "caw_" + std::to_string(k);
    }
    auto bit = g_builtin_id_to_sid.find(id);
    if (bit != g_builtin_id_to_sid.end() && !bit->second.empty()) return bit->second;
    std::string s = lower_ascii(arcade_wrestlers_sid_for_id(id));
    return s;
}

void rebuild_fav_cache_locked() {
    ensure_builtins_locked();
    g_fav_id_cache.clear();
    for (const std::string& s : g_favorites) {
        const uint16_t id = resolve_one_sid_unlocked_builtins(s);
        if (id != 0u) g_fav_id_cache.insert(static_cast<uint16_t>(id & 0x0FFFu));
    }
    g_fav_cache_dirty = false;
}

void load_locked() {
    g_loaded = true;
    g_groups.clear();
    g_favorites.clear();
    g_fav_id_cache.clear();
    g_fav_cache_dirty = true;
    g_arena_favorites.clear();
    g_arena_fav_set.clear();
    std::error_code ec;
    const fs::path p = store_path();
    if (!fs::is_regular_file(p, ec)) return;
    std::ifstream in(p);
    if (!in) return;
    json j = json::parse(in, nullptr, false);
    if (!j.is_object()) return;
    if (j.contains("favorites") && j["favorites"].is_array()) {
        for (const json& w : j["favorites"]) {
            if (!w.is_string()) continue;
            const std::string sid = lower_ascii(w.get<std::string>());
            if (sid.empty()) continue;
            if (std::find(g_favorites.begin(), g_favorites.end(), sid) == g_favorites.end()) {
                g_favorites.push_back(sid);
            }
        }
    }
    if (j.contains("arena_favorites") && j["arena_favorites"].is_array()) {
        for (const json& a : j["arena_favorites"]) {
            if (!a.is_string()) continue;
            const std::string sid = lower_ascii(a.get<std::string>());
            if (sid.empty()) continue;
            if (g_arena_fav_set.insert(sid).second) {
                g_arena_favorites.push_back(sid);
            }
        }
    }
    if (j.contains("groups") && j["groups"].is_array()) {
        for (const json& item : j["groups"]) {
            if (!item.is_object()) continue;
            const std::string nm = clean_group_name(item.value("name", std::string()));
            if (nm.empty()) continue;
            Group grp;
            grp.name = nm;
            grp.logo = item.value("logo", std::string());
            if (item.contains("wrestlers") && item["wrestlers"].is_array()) {
                for (const json& w : item["wrestlers"]) {
                    if (!w.is_string()) continue;
                    const std::string sid = lower_ascii(w.get<std::string>());
                    if (sid.empty()) continue;
                    if (std::find(grp.wrestlers.begin(), grp.wrestlers.end(), sid) == grp.wrestlers.end()) {
                        grp.wrestlers.push_back(sid);
                    }
                }
            }
            g_groups.push_back(std::move(grp));
        }
    }
    if (!g_groups.empty() || !g_favorites.empty()) {
        std::fprintf(stderr, "[groups] loaded %zu custom group(s) and %zu favorite(s) from %s\n",
                     g_groups.size(), g_favorites.size(), arcade::shown(p).c_str());
    }
}

bool save_locked() {
    std::error_code ec;
    const fs::path p = store_path();
    fs::create_directories(p.parent_path(), ec);
    json arr = json::array();
    for (const Group& g : g_groups) {
        json obj = {
            { "name", g.name },
            { "wrestlers", g.wrestlers },
        };
        if (!g.logo.empty()) obj["logo"] = g.logo;
        arr.push_back(std::move(obj));
    }
    json root = {
        { "about", "Player-created Custom Roster Groups & Favorites for Ultimate No Mercy (edited via Commissioner -> Roster Groups, Z on Superstar/Arena Select, or directly)." },
        { "favorites", g_favorites },
        { "arena_favorites", g_arena_favorites },
        { "groups", std::move(arr) },
    };
    const fs::path tmp = p.string() + ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out << root.dump(2) << "\n";
        if (!out.good()) return false;
    }
    fs::rename(tmp, p, ec);
    if (ec) {
        fs::remove(p, ec);
        ec.clear();
        fs::rename(tmp, p, ec);
        if (ec) return false;
    }
    return true;
}

}  // namespace

void ensure_loaded() {
    std::lock_guard<std::mutex> lk(g_mu);
    if (!g_loaded) load_locked();
}

void reload() {
    std::lock_guard<std::mutex> lk(g_mu);
    load_locked();
}

bool save() {
    std::lock_guard<std::mutex> lk(g_mu);
    if (!g_loaded) load_locked();
    return save_locked();
}

std::vector<Group> list() {
    std::lock_guard<std::mutex> lk(g_mu);
    if (!g_loaded) load_locked();
    return g_groups;
}

int create_group(const std::string& name) {
    std::lock_guard<std::mutex> lk(g_mu);
    if (!g_loaded) load_locked();
    const std::string nm = clean_group_name(name);
    if (nm.empty()) return -1;
    for (const Group& g : g_groups) {
        if (g.name == nm) return -1;
    }
    if (g_groups.size() >= 36u) return -1;
    Group g;
    g.name = nm;
    g_groups.push_back(std::move(g));
    save_locked();
    return static_cast<int>(g_groups.size()) - 1;
}

bool rename_group(int idx, const std::string& new_name) {
    std::lock_guard<std::mutex> lk(g_mu);
    if (!g_loaded) load_locked();
    if (idx < 0 || static_cast<size_t>(idx) >= g_groups.size()) return false;
    const std::string nm = clean_group_name(new_name);
    if (nm.empty()) return false;
    for (size_t i = 0; i < g_groups.size(); ++i) {
        if (static_cast<int>(i) != idx && g_groups[i].name == nm) return false;
    }
    g_groups[static_cast<size_t>(idx)].name = nm;
    return save_locked();
}

bool delete_group(int idx) {
    std::lock_guard<std::mutex> lk(g_mu);
    if (!g_loaded) load_locked();
    if (idx < 0 || static_cast<size_t>(idx) >= g_groups.size()) return false;
    g_groups.erase(g_groups.begin() + idx);
    return save_locked();
}

bool has_wrestler(int idx, const std::string& sid) {
    std::lock_guard<std::mutex> lk(g_mu);
    if (!g_loaded) load_locked();
    if (idx < 0 || static_cast<size_t>(idx) >= g_groups.size()) return false;
    const std::string s = lower_ascii(sid);
    const auto& ws = g_groups[static_cast<size_t>(idx)].wrestlers;
    return std::find(ws.begin(), ws.end(), s) != ws.end();
}

bool toggle_wrestler(int idx, const std::string& sid) {
    std::lock_guard<std::mutex> lk(g_mu);
    if (!g_loaded) load_locked();
    if (idx < 0 || static_cast<size_t>(idx) >= g_groups.size()) return false;
    const std::string s = lower_ascii(sid);
    if (s.empty()) return false;
    auto& ws = g_groups[static_cast<size_t>(idx)].wrestlers;
    auto it = std::find(ws.begin(), ws.end(), s);
    bool now_in = false;
    if (it != ws.end()) {
        ws.erase(it);
        now_in = false;
    } else {
        ws.push_back(s);
        now_in = true;
    }
    save_locked();
    return now_in;
}

std::vector<uint16_t> resolve_ids(const Group& g) {
    std::vector<uint16_t> out;
    std::lock_guard<std::mutex> lk(g_mu);
    ensure_builtins_locked();
    for (const std::string& raw_sid : g.wrestlers) {
        const uint16_t id = resolve_one_sid_unlocked_builtins(raw_sid);
        if (id != 0 && std::find(out.begin(), out.end(), id) == out.end()) {
            out.push_back(id);
        }
    }
    return out;
}

std::vector<std::string> favorite_sids() {
    std::lock_guard<std::mutex> lk(g_mu);
    if (!g_loaded) load_locked();
    return g_favorites;
}

std::vector<uint16_t> resolve_favorite_ids() {
    std::vector<uint16_t> out;
    std::lock_guard<std::mutex> lk(g_mu);
    if (!g_loaded) load_locked();
    ensure_builtins_locked();
    for (const std::string& s : g_favorites) {
        const uint16_t id = resolve_one_sid_unlocked_builtins(s);
        if (id != 0 && std::find(out.begin(), out.end(), id) == out.end()) {
            out.push_back(id);
        }
    }
    return out;
}

bool is_favorite_id(uint16_t id) {
    const uint16_t masked = static_cast<uint16_t>(id & 0x0FFFu);
    if (masked == 0u) return false;
    std::lock_guard<std::mutex> lk(g_mu);
    if (!g_loaded) load_locked();
    if (g_fav_cache_dirty) rebuild_fav_cache_locked();
    return g_fav_id_cache.find(masked) != g_fav_id_cache.end();
}

bool is_favorite_sid(const std::string& sid) {
    std::lock_guard<std::mutex> lk(g_mu);
    if (!g_loaded) load_locked();
    const std::string s = lower_ascii(sid);
    if (s.empty()) return false;
    return std::find(g_favorites.begin(), g_favorites.end(), s) != g_favorites.end();
}

bool toggle_favorite_sid(const std::string& sid) {
    std::lock_guard<std::mutex> lk(g_mu);
    if (!g_loaded) load_locked();
    const std::string s = lower_ascii(sid);
    if (s.empty()) return false;
    auto it = std::find(g_favorites.begin(), g_favorites.end(), s);
    bool now_fav = false;
    if (it != g_favorites.end()) {
        g_favorites.erase(it);
        now_fav = false;
    } else {
        g_favorites.push_back(s);
        now_fav = true;
    }
    g_fav_cache_dirty = true;
    rebuild_fav_cache_locked();
    save_locked();
    return now_fav;
}

bool toggle_favorite_id(uint16_t id) {
    std::string sid;
    {
        std::lock_guard<std::mutex> lk(g_mu);
        if (!g_loaded) load_locked();
        sid = sid_for_id_locked(id);
    }
    if (sid.empty()) return false;
    return toggle_favorite_sid(sid);
}

std::vector<std::string> arena_favorite_sids() {
    std::lock_guard<std::mutex> lk(g_mu);
    if (!g_loaded) load_locked();
    return g_arena_favorites;
}

bool is_arena_favorite_sid(const std::string& sid) {
    std::lock_guard<std::mutex> lk(g_mu);
    if (!g_loaded) load_locked();
    const std::string s = lower_ascii(sid);
    if (s.empty()) return false;
    return g_arena_fav_set.find(s) != g_arena_fav_set.end();
}

bool toggle_arena_favorite_sid(const std::string& sid) {
    std::lock_guard<std::mutex> lk(g_mu);
    if (!g_loaded) load_locked();
    const std::string s = lower_ascii(sid);
    if (s.empty()) return false;
    auto it = std::find(g_arena_favorites.begin(), g_arena_favorites.end(), s);
    bool now_fav = false;
    if (it != g_arena_favorites.end()) {
        g_arena_favorites.erase(it);
        g_arena_fav_set.erase(s);
        now_fav = false;
    } else {
        g_arena_favorites.push_back(s);
        g_arena_fav_set.insert(s);
        now_fav = true;
    }
    save_locked();
    return now_fav;
}

}  // namespace nm::custom_groups
