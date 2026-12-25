// arcade_menus.cpp: the menu system's data (menus, phase 1; docs/MENUS.md sections 2 and 7).
//
// The match-selection pages are data: <program folder>\menus\menus.json, made from defaults\menus\menus.json by the
// packstamp rule (arcade_defaults.cpp: a missing file from the default, an untouched old default replaced, an edited one
// kept with the new default beside it as menus.json.new). Read once at start, checked (section 4 of the design), and kept
// here as the model native/native_menus.cpp runs the pages from.
//
// What the file holds (phase 1):
//   - "kinds": what a row is -- a match type (its set-up bits and count, and the mode it asks for), a setting (its values,
//     one picture each), a row that opens a page of ours, or a stock action. Each kind gets labels of its own, from 0x8531 on
//     (the game's picture labels end at 0x8530): nothing of the game's is lent to a row of ours.
//   - "pages": a stock page declared by its menu context (the game's own rows from the ROM: identical by construction), a page
//     of ours (its rows), or a stock page with rows of ours after the game's ("base": "stock": Multi Play, Arcade's Versus).
// A page that does not check out is said in the start-up status window and the log, and is taken from the default file
// instead; a page the default does not have either is left out (the game's own page in its place). Never a crash.
#include "arcade_menus.h"
#include "native/native_hiac.h"
#include "native/nm_vfile_ranges.h"

#include <cstdio>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <vector>
#include "json/json.hpp"
#include "librecomp/helpers.hpp"
#include "librecomp/overlays.hpp"
#include "arcade_host.h"
#include "arcade_startup_status.h"
#include "native/nm_host_bridge.h"
#include "../romimport/ri_core.h"

namespace {
namespace fs = std::filesystem;
using json = nlohmann::ordered_json;

menus::Model the_model;
uint32_t block_at = 0, block_bytes = 0;   // the mod's block (recomp_arcade_menus_share)

constexpr int MATCH_ROWS = 17;            // screen 7's rows (its 17 definitions, 0x8014CAA4)
constexpr int MULTI_PLAY_ROOM = 16;       // Multi Play's definitions with ours, in the mod's block (native_menus.cpp)
constexpr int MULTI_PLAY_STOCK = 7;

struct Loaded {
    std::vector<menus::Kind> kinds;
    std::vector<menus::Page> pages;
    std::map<std::string, std::vector<std::string>> page_rows;   // a page's rows by kind id (resolved when put together)
    std::map<std::string, std::string> page_error;               // a page that does not check out, and why
    std::vector<std::string> errors;                             // everything said
    bool read = false;
};

// Reads a JSON value that is either a whole number or a string holding one
// ("0x1F" and plain decimal both work). Returns false for anything else.
bool hex_or_number(const json& v, long& out) {
    if (v.is_number_integer()) { out = v.get<long>(); return true; }
    if (v.is_string()) {
        const std::string s = v.get<std::string>();
        try { size_t n = 0; out = std::stol(s, &n, 0); return n == s.size(); } catch (...) { return false; }
    }
    return false;
}

// One kind from its JSON. Empty `why`: it checks out.
menus::Kind read_kind(const json& k, std::string& why) {
    menus::Kind out;
    if (!k.is_object() || !k.contains("id") || !k["id"].is_string() || k["id"].get<std::string>().empty()) { why = "a kind without an \"id\""; return out; }
    out.id = k["id"].get<std::string>();
    auto picture = [&](const json& p, const char* file_key) {
        long f = 0, v = 0;
        if (!p.is_object() || !p.contains(file_key) || !hex_or_number(p[file_key], f) || f <= 0 || f > 0x7FFF) { why = std::string("its picture's \"") + file_key + "\" is not a file number (1..0x7FFF)"; return; }
        if (p.contains("variant") && (!hex_or_number(p["variant"], v) || v < 0 || v > 0x1F)) { why = "its picture's \"variant\" is not 0..31"; return; }
        out.file = (uint16_t)f; out.variant = (uint16_t)v;
    };
    if (k.contains("setting")) {
        const json& s = k["setting"];
        if (!s.is_object()) { why = "\"setting\" is not an object"; return out; }
        if (s.contains("choices")) {
            if (!s["choices"].is_array() || s["choices"].size() < 2 || s["choices"].size() > 64) { why = "\"choices\" is not a list of 2..64"; return out; }
            out.values = (int)s["choices"].size();
        } else {
            long lo = 0, hi = 0;
            if (!s.contains("min") || !s.contains("max") || !hex_or_number(s["min"], lo) || !hex_or_number(s["max"], hi) || hi <= lo || hi - lo > 63) { why = "a number setting needs \"min\" < \"max\", 64 values at most"; return out; }
            out.numeric = true; out.min = (int)lo; out.values = (int)(hi - lo + 1);
        }
        if (s.contains("default")) {
            const json& dv = s["default"];
            if (dv.is_number_integer() && out.numeric) {
                const long n = dv.get<long>();
                out.default_val = (int)(n - out.min);
            } else if (dv.is_string()) {
                const std::string d = dv.get<std::string>();
                if (d.rfind("f2:", 0) == 0) {
                    out.default_f2 = d.substr(3);
                } else if (!out.numeric && s.contains("choices") && s["choices"].is_array()) {
                    for (size_t ci = 0; ci < s["choices"].size(); ci++) {
                        if (s["choices"][ci].is_string() && s["choices"][ci].get<std::string>() == d) {
                            out.default_val = (int)ci;
                            break;
                        }
                    }
                    if (out.default_val < 0) { why = "a setting's \"default\" is \"f2:<setting>\" or a choice name"; return out; }
                } else {
                    why = "a setting's \"default\" is \"f2:<setting>\" or a valid default value"; return out;
                }
            } else {
                why = "a setting's \"default\" is \"f2:<setting>\" or a valid default value"; return out;
            }
        }
        if (!k.contains("pictures")) { why = "a setting has \"pictures\" (one file a value, from \"first_file\" on)"; return out; }
        picture(k["pictures"], "first_file");
        if (!why.empty()) return out;
        if ((long)out.file + out.values - 1 > 0x7FFF) { why = "its pictures run past file 0x7FFF"; return out; }
        return out;
    }
    if (!k.contains("picture")) { why = "it has no \"picture\""; return out; }
    picture(k["picture"], "file");
    if (!why.empty()) return out;
    int roles = 0;
    if (k.contains("opens")) {
        if (!k["opens"].is_string()) { why = "\"opens\" is not a page id"; return out; }
        out.opens = k["opens"].get<std::string>(); roles++;
    }
    if (k.contains("action")) {
        // (the stock actions a row of ours may do: Multi Play's Ladder Match, the game's own action word 0x040E)
        if (k["action"] != "ladder_match") { why = "\"action\" is not one the menu system knows (\"ladder_match\")"; return out; }
        out.action = 0x040E; roles++;
    }
    if (k.contains("match")) {
        const json& m = k["match"];
        if (m.is_object() && m.contains("f2")) {
            if (m["f2"] != "lumberjack_variant") { why = "\"match\": {\"f2\": ...} is \"lumberjack_variant\""; return out; }
            out.match_f2_lumberjack = true;
        } else {
            long b = 0, c = 0;
            if (!m.is_object() || !m.contains("bits") || !m.contains("count") || !hex_or_number(m["bits"], b) || !hex_or_number(m["count"], c) ||
                b <= 0 || b > 0xFFFF || c < 1 || c > 8) { why = "\"match\" needs \"bits\" (1..0xFFFF) and \"count\" (1..8)"; return out; }
            out.bits = (uint32_t)b; out.count = (int)c;
        }
        out.match = true; roles++;
    }
    if (roles != 1) { why = "a kind is one of: a setting, a match type (\"match\"), a row that opens a page (\"opens\"), a stock action (\"action\")"; return out; }
    if (k.contains("mode")) {
        const json& m = k["mode"];
        if (!out.match || !m.is_object() || !m.contains("request")) { why = "\"mode\" goes with a match type, and has a \"request\""; return out; }
        if (m["request"] == "survivor_series") {
            out.request = menus::Request::survivor;
            out.survivor_f2 = m.contains("settings") && m["settings"] == "f2";
        } else if (m["request"] == "tag_team") {
            out.request = menus::Request::tag_team;
        } else if (m["request"] == "lumberjack") {
            out.request = menus::Request::lumberjack;
            const std::string v = m.contains("variant") && m["variant"].is_string() ? m["variant"].get<std::string>() : "";
            out.lumberjack_variant = v == "single" ? 0 : v == "triple" ? 1 : v == "tag" ? 2 : v == "f2" ? -1 : -2;
            if (out.lumberjack_variant == -2) { why = "a Lumberjack request's \"variant\" is single, tag, triple or f2"; return out; }
        } else { why = "\"request\" is survivor_series, tag_team or lumberjack"; return out; }
    }
    return out;
}

// Reads and checks one menus.json. Everything wrong with it is collected in
// the result's error list instead of stopping at the first fault; a file that
// isn't there gives an empty result with no errors.
Loaded read_file(const fs::path& path) {
    Loaded L;
    ri::Bytes b;
    if (!ri::read_file_if(path, b)) return L;
    json j;
    try { j = json::parse(std::string(b.begin(), b.end())); }
    catch (const json::exception& e) { L.errors.push_back(arcade::shown(path) + ": not JSON (" + e.what() + ")"); return L; }
    L.read = true;
    if (!j.is_object() || !j.contains("kinds") || !j["kinds"].is_array() || !j.contains("pages") || !j["pages"].is_array()) {
        L.errors.push_back(arcade::shown(path) + ": it needs \"kinds\" and \"pages\" lists");
        L.read = false;
        return L;
    }
    std::set<std::string> bad_kinds;
    for (const json& k : j["kinds"]) {
        std::string why;
        menus::Kind kind = read_kind(k, why);
        if (!why.empty()) {
            L.errors.push_back("kind \"" + (kind.id.empty() ? std::string("?") : kind.id) + "\": " + why);
            if (!kind.id.empty()) bad_kinds.insert(kind.id);
            continue;
        }
        bool twice = false;
        for (const auto& o : L.kinds) twice |= o.id == kind.id;
        if (twice) { L.errors.push_back("kind \"" + kind.id + "\" is there twice: the first kept"); continue; }
        L.kinds.push_back(kind);
    }
    for (const json& p : j["pages"]) {
        menus::Page page;
        if (!p.is_object() || !p.contains("id") || !p["id"].is_string()) { L.errors.push_back("a page without an \"id\": left out"); continue; }
        page.id = p["id"].get<std::string>();
        std::string why;
        const std::string screen = p.contains("screen") && p["screen"].is_string() ? p["screen"].get<std::string>() : "";
        if (screen == "multi_play") page.screen = menus::Screen::multi_play;
        else if (screen == "match") page.screen = menus::Screen::match;
        else why = "\"screen\" is multi_play or match";
        if (p.contains("modes") && p["modes"].is_array())
            for (const json& m : p["modes"]) page.modes |= m == "regular" ? menus::MODE_REGULAR : m == "arcade" ? menus::MODE_ARCADE : 0;
        if (!page.modes && why.empty()) why = "\"modes\" names none of regular, arcade";
        long ctx = 0;
        if (p.contains("stock")) {
            if (!p["stock"].is_object() || !p["stock"].contains("context") || !hex_or_number(p["stock"]["context"], ctx) || ctx < 0 || ctx > 127) why = "\"stock\" is {\"context\": <the game's menu context>}";
            page.stock_only = true; page.context = (int)ctx;
        } else {
            if (page.screen == menus::Screen::match && (!p.contains("context") || !hex_or_number(p["context"], ctx) || ctx < 0 || ctx > 127)) {
                if (why.empty()) why = "a MATCH page runs in one of the game's menu contexts: \"context\"";
            }
            page.context = (int)ctx;
            page.base_stock = p.contains("base") && p["base"] == "stock";
            if (!p.contains("rows") || !p["rows"].is_array() || p["rows"].empty()) { if (why.empty()) why = "a page of ours has rows"; }
            else
                for (const json& r : p["rows"]) {
                    if (!r.is_object() || !r.contains("kind") || !r["kind"].is_string()) { if (why.empty()) why = "a row is {\"kind\": <kind id>}"; continue; }
                    if (r.contains("hidden") && r["hidden"] == true) continue;
                    L.page_rows[page.id].push_back(r["kind"].get<std::string>());
                }
            if (why.empty() && page.screen == menus::Screen::multi_play && !page.base_stock) why = "Multi Play's page is the game's rows and ours after them (\"base\": \"stock\")";
        }
        bool twice = false;
        for (const auto& o : L.pages) twice |= o.id == page.id;
        if (twice) { L.errors.push_back("page \"" + page.id + "\" is there twice: the first kept"); continue; }
        if (!why.empty()) L.page_error[page.id] = why;
        L.pages.push_back(page);
    }
    // the rows' kinds: known, and of the right sort for the page's screen
    for (auto& page : L.pages) {
        if (L.page_error.count(page.id) || page.stock_only) continue;
        const auto& ids = L.page_rows[page.id];
        const int room = page.screen == menus::Screen::multi_play ? MULTI_PLAY_ROOM - MULTI_PLAY_STOCK : MATCH_ROWS - (page.base_stock ? 5 : 0);
        if ((int)ids.size() > room) { L.page_error[page.id] = "more rows than the screen holds (" + std::to_string(room) + ")"; continue; }
        if (ids.empty()) { L.page_error[page.id] = "a page of ours has rows (all of them hidden)"; continue; }
        for (const auto& id : ids) {
            const menus::Kind* k = nullptr;
            for (const auto& o : L.kinds) if (o.id == id) k = &o;
            if (!k) { L.page_error[page.id] = "row kind \"" + id + "\"" + (bad_kinds.count(id) ? " does not check out" : " is not one of the kinds"); break; }
            if (page.screen == menus::Screen::multi_play && k->opens.empty()) { L.page_error[page.id] = "Multi Play's rows of ours open pages (\"opens\"): \"" + id + "\" does not"; break; }
            if (page.screen == menus::Screen::match && !k->opens.empty()) { L.page_error[page.id] = "a MATCH page's row is a match type, a setting or an action: \"" + id + "\" opens a page"; break; }
        }
    }
    return L;
}

// Puts the player's file (or the default) together with the default's pages for any that do not check out.
void assemble(const Loaded& mine, const Loaded& dflt, menus::Model& out, std::vector<std::string>& said) {
    std::vector<menus::Kind> kinds;
    std::vector<menus::Page> pages;
    std::map<std::string, std::vector<std::string>> rows_of;
    auto add_kind = [&](const menus::Kind& k) {
        for (const auto& o : kinds) if (o.id == k.id) return;
        kinds.push_back(k);
    };
    auto take_page = [&](const Loaded& from, const menus::Page& p) {
        pages.push_back(p);
        rows_of[p.id] = from.page_rows.count(p.id) ? from.page_rows.at(p.id) : std::vector<std::string>{};
        for (const auto& id : rows_of[p.id])
            for (const auto& k : from.kinds) if (k.id == id) add_kind(k);
    };
    for (const auto& p : mine.pages) {
        if (!mine.page_error.count(p.id)) { take_page(mine, p); continue; }
        const menus::Page* d = nullptr;
        for (const auto& q : dflt.pages) if (q.id == p.id && !dflt.page_error.count(q.id)) d = &q;
        said.push_back("page \"" + p.id + "\": " + mine.page_error.at(p.id) + (d ? " -- the default's page in its place" : " -- left out (the game's own page in its place)"));
        if (d) take_page(dflt, *d);
    }
    // the kinds the pages open must be there too (Multi Play's rows open our pages)
    for (const auto& k : mine.kinds) add_kind(k);
    // Ensure the regular multi-man Tag Team options page ("tag_match") is always available even if an
    // older user-edited menus.json has not added it yet.
    bool has_tag_page = false;
    for (const auto& p : pages) if (p.id == "tag_match") { has_tag_page = true; break; }
    if (!has_tag_page) {
        menus::Kind k_tag;
        k_tag.id = "tag_regular"; k_tag.file = 0x44A2; k_tag.variant = 10;
        k_tag.match = true; k_tag.bits = 0x2; k_tag.count = 4; k_tag.request = menus::Request::tag_team;
        menus::Kind k_sz;
        k_sz.id = "tag.size"; k_sz.file = 0x4E28; k_sz.variant = 9;
        k_sz.numeric = true; k_sz.min = 2; k_sz.values = 7; k_sz.default_val = 0; // 2 on 2
        menus::Kind k_p1;
        k_p1.id = "tag.team1_pick"; k_p1.file = 0x4E2F; k_p1.variant = 9;
        k_p1.values = 2; k_p1.default_val = 1; // Select
        menus::Kind k_p2;
        k_p2.id = "tag.team2_pick"; k_p2.file = 0x4E31; k_p2.variant = 9;
        k_p2.values = 2; k_p2.default_val = 1; // Select
        add_kind(k_tag); add_kind(k_sz); add_kind(k_p1); add_kind(k_p2);
        menus::Page tp;
        tp.id = "tag_match"; tp.screen = menus::Screen::match; tp.context = 0; tp.modes = menus::MODE_REGULAR;
        pages.push_back(tp);
        rows_of["tag_match"] = { "tag_regular", "tag.size", "tag.team1_pick", "tag.team2_pick" };
    }
    if (native::hiac_enabled()) {
        menus::Kind k_hiac;
        k_hiac.id = "hell_in_a_cell";
        k_hiac.file = static_cast<uint16_t>(nm::vfile::kMenuLabelHiac);
        k_hiac.variant = 9; // QA-10: 80x20 quad matching Single Match / Handicap Match (avoids squashing 14 chars)
        k_hiac.match = true;
        k_hiac.bits = 0x1;   // Single Match rules/picks base with isolated HIAC engine
        k_hiac.count = 2;
        k_hiac.request = menus::Request::hell_in_a_cell;
        add_kind(k_hiac);
        for (auto& p : pages) {
            if (p.id == "exhibition" || p.id == "versus") {
                p.stock_only = false;
                p.base_stock = true;
                auto& rlist = rows_of[p.id];
                if (std::find(rlist.begin(), rlist.end(), "hell_in_a_cell") == rlist.end()) {
                    rlist.push_back("hell_in_a_cell");
                }
            }
        }
    }
    // labels: one a kind, one a value for a setting, from 0x8531 on
    uint32_t next = menus::FIRST_LABEL;
    for (auto& k : kinds) {
        const int n = k.setting() ? k.values : 1;
        if (next + (uint32_t)n - 1 > menus::LAST_LABEL) { said.push_back("kind \"" + k.id + "\": no labels left (0x8531..0x85FF): left out"); k.label = 0; continue; }
        k.label = (uint16_t)next;
        next += (uint32_t)n;
    }
    // what each kind opens, by page
    for (auto& k : kinds) {
        if (k.opens.empty()) continue;
        for (size_t i = 0; i < pages.size(); i++) if (pages[i].id == k.opens) k.opens_page = (int)i;
        if (k.opens_page < 0) said.push_back("kind \"" + k.id + "\" opens page \"" + k.opens + "\", which is not there: its row does nothing of ours");
    }
    for (auto& p : pages) {
        for (const auto& id : rows_of[p.id])
            for (size_t i = 0; i < kinds.size(); i++)
                if (kinds[i].id == id && kinds[i].label) p.rows.push_back((int)i);
    }
    out.kinds = std::move(kinds);
    out.pages = std::move(pages);
    out.loaded = !out.pages.empty();
}

// recomp_arcade_menus_share(addr, size): the mod's block for the menu system (the mailbox both read, and the room for Multi
// Play's row definitions: native_menus.cpp). The mod tells it whenever an overlay is loaded, before any page is built.
void menus_share(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    const uint32_t at = _arg<0, uint32_t>(rdram, ctx), bytes = _arg<1, uint32_t>(rdram, ctx);
    if (at >= nm::host::mem_addr::rdram_min && at < nm::host::mem_addr::readable_end && bytes >= 0x200u) { block_at = at; block_bytes = bytes; }
}
}  // namespace

namespace menus {

// Loads the menu model: the player's own menus\menus.json when it is there
// and sound, otherwise the release's default. Errors in the player's file are
// reported and the default is used in its place.
void load() {
    const fs::path top = arcade::program_folder();
    const fs::path mine_path = top / "menus" / "menus.json", default_path = top / "defaults" / "menus" / "menus.json";
    Loaded dflt = read_file(default_path);
    Loaded mine = read_file(mine_path);
    std::vector<std::string> said = mine.errors;
    const Loaded* use = &mine;
    if (!mine.read) {
        if (fs::exists(mine_path)) said.push_back(arcade::shown(mine_path) + " does not check out: the default file in its place");
        use = &dflt;
        if (!dflt.read) {
            fprintf(stderr, "[menus] no menus\\menus.json (nor defaults\\menus\\menus.json): the game's own menus only\n");
            the_model = Model{};
            return;
        }
        said.insert(said.end(), dflt.errors.begin(), dflt.errors.end());
    }
    assemble(*use, dflt, the_model, said);
    for (const auto& s : said) {
        fprintf(stderr, "[menus] %s\n", s.c_str());
        startup_status::say(startup_status::Kind::Note, "menus\\menus.json: " + s);
    }
    int ours = 0;
    for (const auto& p : the_model.pages) ours += p.stock_only ? 0 : 1;
    fprintf(stderr, "[menus] %d pages (%d of ours), %d row kinds, labels 0x%04X..0x%04X\n", (int)the_model.pages.size(), ours,
            (int)the_model.kinds.size(), FIRST_LABEL,
            the_model.kinds.empty() ? FIRST_LABEL : the_model.kinds.back().label + (the_model.kinds.back().setting() ? the_model.kinds.back().values - 1 : 0));
}

// The loaded menu model.
const Model& model() { return the_model; }

// Which row kind a label number belongs to, or -1 if none. For a setting,
// whose values take consecutive labels, *value receives which value it is.
int kind_of_label(uint16_t label, int* value) {
    if (label < FIRST_LABEL || label > LAST_LABEL) return -1;
    for (size_t i = 0; i < the_model.kinds.size(); i++) {
        const Kind& k = the_model.kinds[i];
        const int n = k.setting() ? k.values : 1;
        if (k.label && label >= k.label && label < k.label + n) {
            if (value) *value = label - k.label;
            return (int)i;
        }
    }
    return -1;
}

// The position of the page with this id, or -1.
int page_index(const std::string& id) {
    for (size_t i = 0; i < the_model.pages.size(); i++) if (the_model.pages[i].id == id) return (int)i;
    return -1;
}

}  // namespace menus

// Notes the block of game memory the mod shares for the menus, if the address
// and size are plausible.
void arcade_menus_share_native(uint32_t at, uint32_t bytes) {
    if (at >= nm::host::mem_addr::rdram_min && at < nm::host::mem_addr::readable_end && bytes >= 0x200u) { block_at = at; block_bytes = bytes; }
}
// Registers the share function under the name the mod imports it by.
void arcade_menus_register_exports() { recomp::overlays::register_base_export("recomp_arcade_menus_share", menus_share); }
// The address of the shared menus block (0 until the mod has shared one).
uint32_t arcade_menus_block() { return block_at; }
// The size of the shared menus block.
uint32_t arcade_menus_block_size() { return block_bytes; }
