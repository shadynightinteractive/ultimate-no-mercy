// [arcade] Custom stories for the No Mercy Arcade mod: the exe's own story compiler. The Custom Story menu
// lists <program folder>\stories\*.json (not test_* / _*), each compiled here at run time into a "story pack"
// (the game's Story Mode data + the mod's: story.c runs it). A faithful port of mod\gen\storyc.py (Pack.build()
// + check()): the same JSON, the same packs byte for byte (big-endian). The roster (names -> Superstar IDs)
// is <program folder>\stories\_roster.json, made by `storyc.py --roster` (build_mod.ps1).
// The mod calls these through RECOMP_IMPORT (recomp_arcade_story_*): strings and pack bytes go into the
// game's memory a byte at a time (MEM_B: the game's byte order, as the mod reads a u8 array).
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <map>
#include <set>
#include <unordered_map>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <mutex>
#include <algorithm>
#include <functional>
#include <stdexcept>
#include <cmath>

#include "json/json.hpp"
#include "arcade_roster.h"

#ifndef ARCADE_STORIES_TEST
#include "arcade_host.h"
#include "librecomp/helpers.hpp"
#include "librecomp/overlays.hpp"
#include "native/nm_story_state.h"
#endif

#ifndef ARCADE_STORIES_TEST
#include <functional>
void arcade_wrestlers_each_name(const std::function<void(const std::string&, int)>& use);    // (arcade_wrestlers.cpp)
void arcade_wrestlers_each_id(const std::function<void(const std::string&, int)>& use);      // (arcade_wrestlers.cpp)
void arcade_arenas_each_name(int first, const std::function<void(const std::string&, int)>& use);    // (arcade_arenas.cpp)
void arcade_arenas_each_sid(const std::function<void(const std::string&, int)>& use);               // (arcade_arenas.cpp)
int32_t arcade_arenas_added_count_native();                                                         // (arcade_arenas.cpp)
int32_t arcade_choice_venue_native(int32_t a);                                                       // (arcade_arenas.cpp)
void arcade_wrestlers_each_removed(const std::function<void(const std::string&, int)>& use);   // (arcade_wrestlers.cpp, 2026-11-13)
// (storyprompt, 2026-11-27) each wrestler folder's "voice" (arcade_wrestlers.cpp), as the game uses it (arcade_storyprompt.cpp)
void arcade_wrestlers_each_voice(const std::function<void(int, const nlohmann::json&)>& use);
std::map<int, std::vector<std::string>> arcade_folder_voice(const nlohmann::json& voice, const std::string& where);
#endif

namespace arcade_stories {

using json = nlohmann::ordered_json;     // (the file's key order: "nodes" and "cast" depend on it, as in storyc)
// the roster: arcade_roster.h (startup 2026-11-19: one definition for the story compiler and the select's pages)

struct StoryError : std::runtime_error { using std::runtime_error::runtime_error; };
[[noreturn]] static void fail(const std::string& s) { throw StoryError(s); }

constexpr int64_t TEXT0 = 0xE000;
constexpr int64_t MAGIC = 0x4E4D5350;
constexpr int C_VAR = 1, C_CHOICE = 2, C_CHANCE = 3, C_ROLE_IS = 4;
constexpr int S_SET = 1, S_ADD = 2, S_ROLE_COPY = 3, S_ROLE_SET = 4;
// (2026-11-02, the story upgrade: storyc.py's) more terms, a condition as a postfix program (the branch's flags & 1)
constexpr int C_GAME = 5, C_HOW = 6, C_ROLE_IN = 7, C_AND = 0x10, C_OR = 0x11, C_NOT = 0x12, COND_DEPTH = 16;
constexpr int S_STORE = 5, VARS_MAX = 32;
static const std::vector<std::pair<std::string, int>> HOW = { {"pinfall", 1}, {"pin", 1}, {"submission", 2},
    {"tap out", 2}, {"dq", 3}, {"disqualification", 3}, {"countout", 4}, {"count-out", 4}, {"count out", 4},
    {"tko", 5}, {"ladder", 6}, {"escape", 7}, {"draw", 8}, {"decision", 9} };
static const std::map<std::string, int> VOICE_FIELDS = { {"nickname", 1}, {"catchphrase", 2}, {"signoff", 3},
    {"finisher", 4}, {"insult", 5} };
static const std::vector<std::pair<std::string, int>> VOICE_KEYS = { {"nickname", 1}, {"catchphrases", 2},
    {"signoff", 3}, {"finisher", 4}, {"insult", 5} };
static const std::map<int, int> VOICE_MAX = { {1, 20}, {2, 40}, {3, 40}, {4, 24}, {5, 16} };
constexpr int STORY_LINE_MAX = 48, OPTION_MAX = 28, NAME_LEN = 10;   // (what fits on the screen: storyc.py)
static const std::map<std::string, int> LINES = { {"say", 3}, {"page", 7}, {"requirement", 3}, {"ask", 5} };
constexpr int X_RECAST = 1, X_GROUPDEF = 2, X_GROUPMEM = 3, X_VARIANT = 4, X_VOICE = 5, X_SCENEOP = 6, X_MSCRIPT = 7;
constexpr int SO_COND = 1, SO_SET = 2, SO_STORE = 3, SO_TRON = 4, SO_CAM = 5, SO_BIND = 6, SO_CAM_FOCUS = 7;
constexpr int SCENE_MAX_SLOTS = 8, SCENE_MAX_CAST = 32;
constexpr int COMMENTARY_SHOT = 67;      // the ring shot that frames JR and King at their table (storyc.py)

static const std::map<std::string, int> BELTS = { {"world", 0}, {"tag", 1}, {"ic", 2}, {"intercontinental", 2},
    {"european", 3}, {"hardcore", 4}, {"lightheavy", 5}, {"light heavyweight", 5}, {"womens", 6}, {"women's", 6} };
static const std::map<std::string, std::pair<int, int>> TYPES = { {"single", {0, 2}}, {"tag", {1, 4}},
    {"triple", {2, 3}}, {"handicap", {3, 3}}, {"fourway", {13, 4}}, {"rumble", {9, 36}}, {"single_runin", {14, 4}},
    {"cage", {4, 2}}, {"ladder", {5, 2}}, {"ironman", {17, 2}}, {"handicap_runin", {18, 4}},
    // Wave 3 wide-slot & multi-man match formats (up to 32 wrestlers via native career engine):
    {"3v3", {1, 6}}, {"6man", {1, 6}}, {"4v4", {1, 8}}, {"8man", {1, 8}},
    {"survivor", {1, 8}}, {"survivor_3v3", {1, 6}}, {"survivor_4v4", {1, 8}}, {"survivor_5v5", {1, 10}},
    {"lumberjack", {0, 32}}, {"battle_royal", {9, 32}}, {"multiman", {13, 32}} };
// a match's rules: node +E, the engine's rule preset, by match type (storyc.py RULES; the first the type's default)
using RuleList = std::vector<std::pair<std::string, int>>;
static const RuleList R_SINGLE = { {"normal", 0x0F}, {"no dq", 0x19}, {"hardcore", 0x11}, {"submission", 0x13},
    {"anywhere", 0x15}, {"street fight", 0x16}, {"pinfall only", 0x17}, {"first blood", 0x18} };
static const RuleList R_TAG = { {"normal", 0x1A}, {"tornado", 0x1B}, {"no dq", 0x1E}, {"hardcore", 0x20} };
static const RuleList R_HANDICAP = { {"normal", 0x25}, {"hardcore", 0x26} };
static const std::map<std::string, RuleList> RULES = { {"single", R_SINGLE}, {"single_runin", R_SINGLE},
    {"lumberjack", R_SINGLE},
    {"tag", R_TAG}, {"3v3", R_TAG}, {"6man", R_TAG}, {"4v4", R_TAG}, {"8man", R_TAG},
    {"survivor", R_TAG}, {"survivor_3v3", R_TAG}, {"survivor_4v4", R_TAG}, {"survivor_5v5", R_TAG},
    {"triple", { {"normal", 0x23}, {"hardcore", 0x24} }}, {"handicap", R_HANDICAP}, {"handicap_runin", R_HANDICAP},
    {"fourway", { {"normal", 0x28}, {"no dq", 0x2A} }}, {"multiman", { {"normal", 0x28}, {"no dq", 0x2A} }},
    {"rumble", { {"normal", 0x29} }}, {"battle_royal", { {"normal", 0x29} }}, {"cage", { {"normal", 0x2B} }},
    {"ladder", { {"normal", 0x2B} }}, {"ironman", { {"normal", 0x2C} }} };
// a match held backstage: node +A's high nibble (storyc.py LOCATIONS)
static const std::map<std::string, int> LOCATIONS = { {"ring", 0x50}, {"pool hall", 0x90}, {"parking lot", 0xA0},
    {"boiler room", 0xB0} };
// ---- 3D scenes: storyc.py's tables (PLACES, SPOTS, DOORS, ANIMS, WALKS, CLOSE, PAIR, SHOT1..3, EFFECTS) ----
static const std::map<std::string, int> PLACES = { {"hall", 1}, {"hallway", 1}, {"locker room", 2}, {"dressing room", 2},
    {"boiler room", 3}, {"pool hall", 4}, {"sports lounge", 4}, {"bar", 4}, {"parking lot", 5}, {"garage", 5},
    {"stage", 6}, {"entrance", 6}, {"ramp", 6}, {"ring", 7} };
static const std::map<int, std::vector<int>> SPOTS = { {1, {59, 60, 62, 64, 65, 63}}, {2, {38, 39, 40, 44, 45, 46, 47, 48}},
    {3, {77, 79, 76, 78}}, {4, {51, 52, 49, 50, 53, 54}}, {5, {66, 67, 69, 68, 70, 72}}, {6, {33, 34, 35, 36, 37}},
    {7, {3, 4, 9, 1, 2, 5, 6, 7, 8, 10}} };
static const std::map<int, std::vector<int>> DOORS = { {1, {55, 57}}, {5, {70, 72, 74}} };
static const std::map<int, int> DOORCAM = { {55, 77}, {57, 83}, {70, 112}, {72, 114}, {74, 113} };
static const std::map<std::string, int> ANIMS = { {"stand", 2}, {"mic", 3}, {"talk", 4}, {"entrance", 0},
    {"tag entrance", 26}, {"walk", 10}, {"run", 22}, {"shout", 5}, {"point", 6}, {"interview", 7}, {"shrug", 8},
    {"rub face", 9}, {"turn away", 11}, {"drink", 13}, {"laugh", 14}, {"punch", 15}, {"fist up", 16}, {"arms up", 17},
    {"hurt", 23}, {"hold out mic", 27}, {"swing", 28}, {"fall", 29}, {"down", 30}, {"get up", 33}, {"bring it", 41},
    // (2026-11-02) his own taunts (storyc.py: story.c points 18..21 / 24 at his moveset's 227..230 / 235)
    {"taunt", 18}, {"taunt 1", 18}, {"taunt 2", 19}, {"taunt 3", 20}, {"taunt 4", 21}, {"win taunt", 24} };
// Whether an animation number is one of the taunts.
static bool is_taunt(int a) { return (a >= 18 && a <= 21) || a == 24; }
constexpr int A_STAND = 2, A_MIC = 3, A_TALK = 4, A_ENTRANCE = 0, A_TAG_ENTRANCE = 26;
// Whether an animation number is a walk.
static bool is_walk(int a) { return a == 10 || a == 22; }
static const std::map<int, int> CLOSE = { {59, 79}, {56, 79}, {60, 81}, {62, 84}, {64, 107}, {65, 106}, {38, 89},
    {39, 93}, {44, 94}, {42, 93}, {77, 119}, {79, 118}, {51, 99}, {52, 101}, {50, 97}, {53, 103}, {66, 111}, {71, 111},
    {67, 109}, {70, 115}, {0, 73}, {33, 73}, {34, 75}, {37, 75}, {3, 67}, {4, 65}, {1, 59}, {2, 60}, {5, 71}, {7, 67},
    {28, 61} };
static const std::map<std::pair<int, int>, int> PAIR = { {{59, 60}, 78}, {{56, 60}, 78}, {{64, 65}, 106}, {{38, 39}, 87},
    {{45, 47}, 96}, {{77, 79}, 118}, {{51, 52}, 101}, {{66, 67}, 117}, {{67, 71}, 117}, {{33, 34}, 76}, {{3, 4}, 58} };
static const std::map<int, int> SHOT1 = { {1, 82}, {2, 94}, {3, 120}, {4, 101}, {5, 108}, {6, 74}, {7, 63} };
static const std::map<int, int> SHOT2 = { {1, 82}, {2, 86}, {3, 118}, {4, 101}, {5, 108}, {6, 76}, {7, 57} };
static const std::map<int, int> SHOT3 = { {1, 82}, {2, 94}, {3, 120}, {4, 98}, {5, 108}, {6, 74}, {7, 63} };
constexpr int EFFECT_MUSIC = 7, EFFECT_QUIET = 8;
// a match's arena: node +A's low nibble -- the venue byte (0..9), as Exhibition numbers them (storyc.py ARENAS)
static const char* const ARENAS[10] = { "raw is war", "no mercy", "smackdown", "king of the ring", "summerslam",
    "survivor series", "royal rumble", "wrestlemania", "backlash", "armageddon" };
static const std::map<std::string, int> RUNIN = { {"opponents", 0x0002}, {"player", 0x0003} };
// (a run-in: the slot his side, the byte when -- storyc.py RUNIN_AT; a match's script: storyc.py MS_* / MA_* / END_HOW)
static const std::map<int64_t, int> RUNIN_AT = { {15, 1}, {30, 2}, {35, 3}, {40, 4}, {45, 5}, {60, 6}, {70, 7}, {90, 8},
    {120, 9}, {180, 10} };
static const std::map<std::string, int> END_HOW = { {"pinfall", 1}, {"pin", 1}, {"submission", 2}, {"tko", 3}, {"dq", 4},
    {"countout", 5}, {"count-out", 5}, {"count out", 5}, {"ladder", 6}, {"escape", 7} };
static const std::map<std::string, int> GAME = { {"win", 0x1}, {"lose", 0x2}, {"notlose", 0x4} };

// ---- Python's ways, for the JSON values ------------------------------------------------------------
static std::string repr(const json& j) { return j.dump(); }

// Decodes UTF-8 text into code points. A malformed or cut-off sequence
// becomes U+FFFD and decoding carries on with the next byte.
static std::vector<uint32_t> utf8_decode(const std::string& s) {
    std::vector<uint32_t> out;
    for (size_t i = 0; i < s.size();) {
        uint8_t c = (uint8_t)s[i];
        int n = c < 0x80 ? 0 : (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : (c & 0xF8) == 0xF0 ? 3 : -1;
        // A bad lead byte, or a sequence cut off by the end of the text: the
        // replacement character, then on to the next byte.
        if (n < 0 || i + n >= s.size()) { out.push_back(0xFFFD); i++; continue; }
        uint32_t cp = n == 0 ? c : n == 1 ? (c & 0x1F) : n == 2 ? (c & 0x0F) : (c & 0x07);
        bool ok = true;
        for (int k = 1; k <= n; k++) {
            if (i + k >= s.size() || ((uint8_t)s[i + k] & 0xC0) != 0x80) { ok = false; break; }
            cp = (cp << 6) | ((uint8_t)s[i + k] & 0x3F);
        }
        if (!ok) { out.push_back(0xFFFD); i++; continue; }
        out.push_back(cp);
        i += n + 1;
    }
    return out;
}

// Encodes one code point as UTF-8.
static std::string utf8_encode(uint32_t cp) {
    std::string s;
    if (cp < 0x80) s += (char)cp;
    else if (cp < 0x800) { s += (char)(0xC0 | (cp >> 6)); s += (char)(0x80 | (cp & 0x3F)); }
    else if (cp < 0x10000) { s += (char)(0xE0 | (cp >> 12)); s += (char)(0x80 | ((cp >> 6) & 0x3F)); s += (char)(0x80 | (cp & 0x3F)); }
    else { s += (char)(0xF0 | (cp >> 18)); s += (char)(0x80 | ((cp >> 12) & 0x3F)); s += (char)(0x80 | ((cp >> 6) & 0x3F)); s += (char)(0x80 | (cp & 0x3F)); }
    return s;
}

// str.upper() (ASCII and Latin-1: the roster's names)
static std::string py_upper(const std::string& s) {
    std::string out;
    for (uint32_t c : utf8_decode(s)) {
        if (c >= 'a' && c <= 'z') c -= 32;
        else if (c >= 0xE0 && c <= 0xFE && c != 0xF7) c -= 32;
        else if (c == 0xFF) c = 0x178;
        else if (c == 0xB5) c = 0x39C;
        else if (c == 0xDF) { out += "SS"; continue; }
        out += utf8_encode(c);
    }
    return out;
}

// Lower-cases text as far as the story compiler needs: ASCII letters and the
// Latin-1 capitals (the multiplication sign left alone).
static std::string py_lower(const std::string& s) {
    std::string out;
    for (uint32_t c : utf8_decode(s)) {
        if (c >= 'A' && c <= 'Z') c += 32;
        else if (c >= 0xC0 && c <= 0xDE && c != 0xD7) c += 32;
        out += utf8_encode(c);
    }
    return out;
}

// t.encode("latin1", "replace")
static std::string latin1(const std::string& s) {
    std::string out;
    for (uint32_t c : utf8_decode(s)) out += c <= 0xFF ? (char)c : '?';
    return out;
}

// Whether a JSON value counts as true by Python's rules: null, false, zero,
// and empty strings, lists and objects are false.
static bool truthy(const json& j) {
    switch (j.type()) {
    case json::value_t::null: return false;
    case json::value_t::boolean: return j.get<bool>();
    case json::value_t::number_integer: return j.get<int64_t>() != 0;
    case json::value_t::number_unsigned: return j.get<uint64_t>() != 0;
    case json::value_t::number_float: return j.get<double>() != 0.0;
    case json::value_t::string: return !j.get_ref<const std::string&>().empty();
    case json::value_t::array: case json::value_t::object: return !j.empty();
    default: return false;
    }
}

// iterating a value (for x in v / list(v)): a list's items, a string's letters, a dict's keys
static std::vector<json> py_iter(const json& j) {
    std::vector<json> out;
    if (j.is_array()) for (const json& x : j) out.push_back(x);
    else if (j.is_string()) for (uint32_t c : utf8_decode(j.get_ref<const std::string&>())) out.push_back(utf8_encode(c));
    else if (j.is_object()) for (auto it = j.begin(); it != j.end(); ++it) out.push_back(it.key());
    else fail(repr(j) + " isn't a list");
    return out;
}

// d.get(key, default): d a dict
static json get(const json& d, const char* key, const json& def) {
    if (!d.is_object()) fail(repr(d) + " isn't a dict");
    auto it = d.find(key);
    return it == d.end() ? def : *it;
}

// Whether a character is white space, by Python's str.strip() rules for
// ASCII.
static bool is_ws(char c) { return c == ' ' || (c >= '\t' && c <= '\r') || (c >= 0x1C && c <= 0x1F); }
// A copy of a string without leading and trailing white space.
static std::string strip(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && is_ws(s[a])) a++;
    while (b > a && is_ws(s[b - 1])) b--;
    return s.substr(a, b - a);
}

// digits (a run of 0-9, maybe with single '_' between) -> a number (saturating: too big for any field anyway)
static int64_t digits_value(const std::string& d) {
    int64_t v = 0;
    for (char c : d) if (c != '_') v = v > (int64_t)1e15 ? v : v * 10 + (c - '0');
    return v;
}

// int(v)
// Converts a JSON value to a whole number the way Python's int() does for the
// cases stories use: a boolean counts as 0 or 1, a whole number passes
// through, and a string is parsed as Python parses one (white space round it,
// an optional sign, and underscores allowed between digits but not at either
// end).
static int64_t py_int(const json& j) {
    if (j.is_boolean()) return j.get<bool>() ? 1 : 0;
    if (j.is_number_integer() && !j.is_number_unsigned()) return j.get<int64_t>();
    if (j.is_number_unsigned()) {
        uint64_t u = j.get<uint64_t>();
        return u > (uint64_t)INT64_MAX ? INT64_MAX : (int64_t)u;
    }
    if (j.is_number_float()) {
        double d = j.get<double>();
        if (!std::isfinite(d)) fail("int(" + repr(j) + ")");
        d = std::trunc(d);
        return d > 9e18 ? INT64_MAX : d < -9e18 ? INT64_MIN : (int64_t)d;
    }
    if (j.is_string()) {
        std::string s = strip(j.get_ref<const std::string&>());
        size_t i = 0;
        bool neg = false;
        if (i < s.size() && (s[i] == '+' || s[i] == '-')) neg = s[i++] == '-';
        std::string d = s.substr(i);
        bool ok = !d.empty() && d.front() != '_' && d.back() != '_';
        for (size_t k = 0; ok && k < d.size(); k++)
            if (!(d[k] >= '0' && d[k] <= '9') && !(d[k] == '_' && d[k - 1] != '_')) ok = false;
        if (!ok) fail("invalid literal for int(): " + repr(j));
        int64_t v = digits_value(d);
        return neg ? -v : v;
    }
    fail("int(" + repr(j) + ")");
}

// a value struct.pack takes for an integer field: an int (or a bool)
static int64_t strict_int(const json& j) {
    if (j.is_boolean() || j.is_number_integer()) return py_int(j);
    fail("struct: " + repr(j) + " isn't an integer");
}

// ---- struct.pack (big-endian), range-checked as struct does ---------------------------------------------
using Bytes = std::vector<uint8_t>;
struct Out {
    Bytes b;
    Out& B(int64_t v) { if (v < 0 || v > 0xFF) fail("struct: " + std::to_string(v) + " out of range (B)"); b.push_back((uint8_t)v); return *this; }
    Out& H(int64_t v) { if (v < 0 || v > 0xFFFF) fail("struct: " + std::to_string(v) + " out of range (H)"); return raw16((uint16_t)v); }
    Out& h(int64_t v) { if (v < -0x8000 || v > 0x7FFF) fail("struct: " + std::to_string(v) + " out of range (h)"); return raw16((uint16_t)(int16_t)v); }
    Out& I(int64_t v) { if (v < 0 || v > 0xFFFFFFFFll) fail("struct: " + std::to_string(v) + " out of range (I)"); return raw32((uint32_t)v); }
    Out& i(int64_t v) { if (v < INT32_MIN || v > INT32_MAX) fail("struct: " + std::to_string(v) + " out of range (i)"); return raw32((uint32_t)(int32_t)v); }
    Out& x(int n) { while (n-- > 0) b.push_back(0); return *this; }
    Out& raw16(uint16_t v) { b.push_back(v >> 8); b.push_back(v & 0xFF); return *this; }
    Out& raw32(uint32_t v) { raw16(v >> 16); return raw16(v & 0xFFFF); }
};

// ---- 3D scenes: storyc.py's Scene and its helpers (num, texts, steps_of, cast_list, place7, spots, place_of, anim_of,
// wait_of, shot_for) ---------------------------------------------------------------------------------------------
static bool has(const json& d, const char* k) { return d.is_object() && d.contains(k); }
// Whether a JSON value is a whole number in Python's sense: not a boolean and
// not a float.
static bool is_int(const json& v) { return v.is_number_integer(); }   // (not a bool, not a float: Python's int)
// A whole number from a JSON value, checked against a range. Anything else
// stops the story's compilation with a message naming what it was for and the
// allowed range.
static int num(const json& v, int64_t lo, int64_t hi, const std::string& what) {
    if (!is_int(v)) fail(what + " " + repr(v) + ": " + std::to_string(lo) + " to " + std::to_string(hi));
    int64_t x = py_int(v);
    if (x < lo || x > hi) fail(what + " " + repr(v) + ": " + std::to_string(lo) + " to " + std::to_string(hi));
    return (int)x;
}
// A text or a list of texts, always as a list.
static std::vector<json> texts(const json& v) { if (v.is_array()) return py_iter(v); return { v }; }
// A scene's steps as a list. A scene written as a list is taken as it is; one
// written as an object has its place, cast, fade and camera keys gathered
// into a first step, followed by its own steps.
static std::vector<json> steps_of(const json& sc) {
    if (sc.is_array()) return py_iter(sc);
    if (sc.is_object()) {
        json head = json::object();
        for (const char* k : { "place", "cast", "fade", "camera" }) if (sc.contains(k)) head[k] = sc.at(k);
        std::vector<json> out;
        if (head.contains("place")) out.push_back(head);
        for (const json& x : py_iter(get(sc, "steps", json::array()))) out.push_back(x);
        return out;
    }
    fail("a scene " + repr(sc) + " isn't a list or a dict");
}
// A scene's cast as a list of objects: a bare name becomes {"who": name}.
// Anything that isn't a list is an error.
static std::vector<json> cast_list(const json& c) {
    if (!c.is_array()) fail("cast " + repr(c) + " isn't a list");
    std::vector<json> out;
    for (const json& x : c) {
        if (x.is_object()) out.push_back(x);
        else { json d = json::object(); d["who"] = x; out.push_back(d); }
    }
    return out;
}
// Place 8 uses place 7's tables.
static int place7(int pl) { return pl == 8 ? 7 : pl; }
// The standing spots of a place. A step that comes before any place has been
// set is an error.
static const std::vector<int>& spots(int pl) {
    auto it = SPOTS.find(place7(pl));
    if (it == SPOTS.end()) fail("a step before any place");
    return it->second;
}
// A place from its number (1..8) or its name. Anything else is an error that
// lists the names.
static int place_of(const json& v) {
    if (is_int(v)) { int64_t x = py_int(v); if (x >= 1 && x <= 8) return (int)x; }
    if (v.is_string()) { auto it = PLACES.find(py_lower(v.get<std::string>())); if (it != PLACES.end()) return it->second; }
    std::string names;
    for (auto& kv : PLACES) names += (names.empty() ? "" : ", ") + kv.first;
    fail("place " + repr(v) + " (one of " + names + ")");
}
// An animation from its number (0..60) or its name. Anything else is an error
// that lists the names.
static int anim_of(const json& v) {
    if (is_int(v)) { int64_t x = py_int(v); if (x >= 0 && x <= 60) return (int)x; }
    if (v.is_string()) { auto it = ANIMS.find(py_lower(v.get<std::string>())); if (it != ANIMS.end()) return it->second; }
    std::string names;
    for (auto& kv : ANIMS) names += (names.empty() ? "" : ", ") + kv.first;
    fail("do " + repr(v) + " (one of " + names + ")");
}
// A step's "wait": the default when it isn't given, 0xFF for true (wait until
// the action is done), 0 for false, otherwise a number of frames from 0 to
// 254.
static int wait_of(const json& v, int dflt) {     // (v null: not given)
    if (v.is_null()) return dflt;
    if (v.is_boolean()) return v.get<bool>() ? 0xFF : 0;
    return num(v, 0, 254, "wait (frames, or true: till it's done)");
}
// Chooses the camera shot for a place by who is marked: a close shot for one,
// a two-shot for a pair when there is one for those two spots, otherwise the
// place's general shots.
static int shot_for(int pl, const std::vector<int>& marks) {
    int p = place7(pl);
    if (marks.size() == 1) { auto it = CLOSE.find(marks[0]); return it != CLOSE.end() ? it->second : SHOT1.at(p); }
    if (marks.size() == 2) {
        auto it = PAIR.find({ std::min(marks[0], marks[1]), std::max(marks[0], marks[1]) });
        return it != PAIR.end() ? it->second : SHOT2.at(p);
    }
    return SHOT3.at(p);
}
// "choice\s*(==|=)?\s*(\d+)$" -> the number (-1: not that)
static int64_t choice_term(const std::string& term) {
    if (term.compare(0, 6, "choice") != 0) return -1;
    size_t i = 6;
    while (i < term.size() && is_ws(term[i])) i++;
    if (term.compare(i, 2, "==") == 0) i += 2; else if (term.compare(i, 1, "=") == 0) i += 1;
    while (i < term.size() && is_ws(term[i])) i++;
    size_t a = i;
    while (i < term.size() && term[i] >= '0' && term[i] <= '9') i++;
    if (i == a || i != term.size()) return -1;
    return digits_value(term.substr(a, i - a));
}

// "1:30" / "90" -> seconds (storyc.py clock_of)
static int64_t clock_of(const json& t) {
    if (t.is_string()) {
        const std::string& s = t.get_ref<const std::string&>();
        size_t c = s.find(':');
        auto digits = [](const std::string& d) { if (d.empty()) return false; for (char ch : d) if (ch < '0' || ch > '9') return false; return true; };
        if (c != std::string::npos) {
            std::string m = s.substr(0, c), sec = s.substr(c + 1);
            if (digits(m) && m.size() <= 3 && digits(sec) && sec.size() == 2 && digits_value(sec) < 60) return digits_value(m) * 60 + digits_value(sec);
        } else if (digits(s) && s.size() <= 4) return digits_value(s);
    }
    fail("time " + repr(t) + ": M:SS or seconds");
}

// "teams" -> the match type (its slots in out): supports 1v1, 2v2, 3v3, 4v4, 5v5, 1v2, 2v1, 1v1v1, 1v1v1v1
static json teams_of(const json& m, std::vector<json>& out) {
    if (m.contains("slots")) fail("a match has slots or teams, not both");
    const json& tm = m.at("teams");
    bool ok = tm.is_array();
    if (ok) for (const json& t : tm) ok = ok && t.is_array();
    if (!ok) fail("teams " + repr(tm) + ": a list of teams, each a list");
    std::vector<size_t> sh;
    for (const json& t : tm) sh.push_back(t.size());
    std::string t;
    bool wide_tag = false;
    if (sh == std::vector<size_t>{ 1, 1 }) t = "single";
    else if (sh == std::vector<size_t>{ 2, 2 }) t = "tag";
    else if (sh == std::vector<size_t>{ 3, 3 }) { t = "3v3"; wide_tag = true; }
    else if (sh == std::vector<size_t>{ 4, 4 }) { t = "4v4"; wide_tag = true; }
    else if (sh == std::vector<size_t>{ 5, 5 }) { t = "survivor_5v5"; wide_tag = true; }
    else if (sh == std::vector<size_t>{ 1, 1, 1 }) t = "triple";
    else if (sh == std::vector<size_t>{ 1, 1, 1, 1 }) t = "fourway";
    else if (sh == std::vector<size_t>{ 1, 2 } || sh == std::vector<size_t>{ 2, 1 }) t = "handicap";
    else fail("teams " + repr(tm) + ": 1v1, 2v2, 3v3, 4v4, 5v5, 1v2, 2v1, triple (1v1v1) or fourway (1v1v1v1)");
    json ty = get(m, "type", t);
    const std::string ty_s = ty.is_string() ? ty.get<std::string>() : std::string();
    const bool valid_override =
        (ty_s == t) ||
        (t == "single" && (ty_s == "cage" || ty_s == "ladder" || ty_s == "ironman" || ty_s == "lumberjack")) ||
        (t == "3v3" && (ty_s == "6man" || ty_s == "survivor_3v3" || ty_s == "survivor")) ||
        (t == "4v4" && (ty_s == "8man" || ty_s == "survivor_4v4" || ty_s == "survivor")) ||
        (t == "survivor_5v5" && (ty_s == "survivor"));
    if (!valid_override)
        fail("teams " + repr(tm) + " make a " + t + " match, not " + repr(ty));
    if (sh == std::vector<size_t>{ 1, 2 }) {
        for (const json& x : tm[1]) out.push_back(x);
        out.push_back(tm[0][0]);
    } else if (wide_tag) {
        // Canonical wide-team slot order for No Mercy + teams_arm_direct:
        // [A0, A1, B0, B1, A2..A_{n-1}, B2..B_{n-1}]
        out.push_back(tm[0][0]);
        out.push_back(tm[0][1]);
        out.push_back(tm[1][0]);
        out.push_back(tm[1][1]);
        for (size_t k = 2; k < tm[0].size(); k++) out.push_back(tm[0][k]);
        for (size_t k = 2; k < tm[1].size(); k++) out.push_back(tm[1][k]);
    } else {
        for (const json& team : tm) for (const json& x : team) out.push_back(x);
    }
    return ty;
}

// ---- the compiler (storyc.py's Pack) ----------------------------------------------------------------
struct Pack {
    const json& st;
    const Roster& R;
    std::vector<std::string> strings;
    std::vector<Bytes> parts, scenes, cmds, branches, conds, sets;
    std::map<std::string, int64_t> vars;
    std::vector<std::string> var_names;
    std::vector<int64_t> var_init;
    std::map<std::string, int64_t> roles = { {"player", 0}, {"partner", 1}, {"champion", 2}, {"champion2", 3} };
    std::vector<int64_t> role_init = std::vector<int64_t>(8, 0);
    std::vector<uint8_t> role_costume_init = std::vector<uint8_t>(8, 0);
    std::vector<std::pair<int64_t, int64_t>> xarena;   // (node, arena) for the arenas of ours (storyc.py xarenas)
    mutable std::unordered_map<std::string, int64_t> sub_map; // missing wrestler key -> consistent stand-in ID
    mutable std::set<int64_t> used_ids;
    mutable std::vector<std::string> warnings;
#ifndef ARCADE_STORIES_TEST
    std::unordered_map<uint16_t, nm::state::StoryNodeMatchExt> match_ext;
#endif
    std::map<int, std::vector<Bytes>> ext = { {X_RECAST, {}}, {X_GROUPDEF, {}}, {X_GROUPMEM, {}}, {X_VARIANT, {}},
                                              {X_VOICE, {}}, {X_SCENEOP, {}}, {X_MSCRIPT, {}} };
    std::map<std::string, int64_t> gidx;
    std::set<int> voice_used;

    Pack(const json& story, const Roster& roster) : st(story), R(roster) {
        // Reserve cmds[0] as a sentinel END command (matching stock ROM G_SCRIPTS[0]) so scene 0
        // ("no scene") never accidentally executes the first real scene's commands at index 0.
        cmds.push_back(Out().B(0x00).B(0xFF).H(0x0000).b);
        json cast = get(story, "cast", json::object());
        if (!cast.is_object()) fail("cast: " + repr(cast) + " isn't a dict");
        // (a title on the line: the engine moves the old champion to role 4 when the belt changes hands -- the
        // story's own roles from 5 then; storyc.py)
        int r0 = 4;
        json nodes_j = get(story, "nodes", json::object());
        if (nodes_j.is_object())
            for (auto it = nodes_j.begin(); it != nodes_j.end(); ++it)
                if (has(it.value(), "match") && has(it.value().at("match"), "title")) r0 = 5;
        int i = 0;
        for (auto it = cast.begin(); it != cast.end(); ++it, i++) {
            const size_t ridx = static_cast<size_t>(r0 + i);
            if (ridx >= role_init.size()) {
                role_init.resize(ridx + 1, 0);
                role_costume_init.resize(ridx + 1, 0);
            }
            roles[it.key()] = static_cast<int64_t>(ridx);
            if (it.value().is_array()) {     // a recast: the first of these who isn't the player (or another role's man)
                const json& l = it.value();
                if (l.empty()) fail("cast " + json(it.key()).dump() + ": an empty list");
                std::vector<int64_t> ids;
                listing = true;
                for (const json& x : l) {
                    int64_t c = try_who_no_sub(x);
                    if (c > 0) ids.push_back(c);
                }
                listing = false;
                if (ids.empty()) {
                    // Every candidate in the list is missing: substitute the first candidate deterministically.
                    ids.push_back(who(l[0]));
                }
                for (int64_t c : ids) if (!c || (c & 0x8000)) fail("cast " + json(it.key()).dump() + ": a list of Superstars (no roles)");
                // (2026-11-13, removal) A removed man in the list is passed over, as if the story hadn't named him: the next
                // stands in. If the list is only removed men it stays as it is: the mod casts the first one's stand-in.
                if (!R.removed.empty()) {
                    std::vector<int64_t> on;
                    for (int64_t c : ids) if (!R.removed.count(c & 0x0FFF)) on.push_back(c);
                    if (on.empty()) stand_in(ids[0] & 0x0FFF);
                    else ids = on;
                }
                if (ids.size() > 8) fail("cast " + json(it.key()).dump() + ": 8 Superstars at most");
                role_init[ridx] = ids[0] & 0x0FFF;
                role_costume_init[ridx] = static_cast<uint8_t>((ids[0] >> 12) & 3);
                used_ids.insert(role_init[ridx]);
                if (ids.size() > 1 && ridx < 256) {
                    for (int64_t c : ids) {
                        const uint8_t att = static_cast<uint8_t>((c >> 12) & 3);
                        ext[X_RECAST].push_back(Out().B(ridx).B(att).H((int64_t(att) << 12) | (c & 0x0FFF)).b);
                    }
                }
            } else {
                const int64_t packed = who(it.value());
                role_init[ridx] = packed & 0x0FFF;
                role_costume_init[ridx] = (packed & 0x8000) ? 0u : static_cast<uint8_t>((packed >> 12) & 3);
                if (role_init[ridx] && !(packed & 0x8000)) used_ids.insert(role_init[ridx]);
            }
        }
        json vs = get(story, "vars", json::object());
        if (!vs.is_object()) fail("vars: " + repr(vs) + " isn't a dict");
        for (auto it = vs.begin(); it != vs.end(); ++it) {
            vars[it.key()] = (int64_t)var_init.size();
            var_names.push_back(it.key());
            var_init.push_back(py_int(it.value()));
        }
    }

    // A Superstar from a story: his string ID ("stone_cold", a folder's name), else a name (the stories before IDs), else
    // "0x0340". 0 if none of those. (2026-11-09)
    int64_t lookup(const std::string& s) const {
        auto i = R.find("@ID:" + s);
        if (i != R.end()) return i->second;
        {   // (an ID written in capitals or with spaces, "Rock On Austin": as the folder scan makes IDs, 2026-11-12)
            std::string l;
            for (char c : s) l += (c == ' ' || c == '-') ? '_' : (char)tolower((uint8_t)c);
            i = R.find("@ID:" + l);
            if (i != R.end()) return i->second;
        }
        auto x = R.find(py_upper(s));
        if (x != R.end()) return x->second;
        if (s.size() > 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
            char* end = nullptr;
            const long v = strtol(s.c_str() + 2, &end, 16);
            if (end && *end == 0 && v > 0 && v < 0x1000) {
                if (const int64_t r = retired_stand_in(R, int64_t(v))) { retired_said(s, r); return r; }   // (no2k15)
                if (R.valid_ids.empty() || R.valid_ids.count(v)) return v;
                return 0; // Uninstalled hex wrestler ID -> handled by safe substitution!
            }
        }
        // QA-23: Legacy Vader-only Badd Blood import ("vader" / "0x0391") migrated to full Badd Blood import.
        {
            std::string l;
            for (char c : s) l += (c == ' ' || c == '-') ? '_' : (char)tolower((uint8_t)c);
            if (l == "vader" || l == "0x0391" || l == "0x391") {
                auto bb = R.find("@ID:wwf_warzone_badd_blood_usa_v1_0_vader");
                if (bb != R.end()) return bb->second;
            }
        }
        // (no2k15, 2026-11-23) one taken out for good (mod gen/retired_ids.json): his stand-in plays (arcade_roster.h)
        if (const int64_t r = retired_stand_in(R, s)) { retired_said(s, r); return r; }
        return 0;
    }

    // Defensive missing-wrestler substitution: resolves to the next available valid wrestler in roster order
    // (wrapping around the end of the roster, avoiding duplicate assignments, and keeping the mapping consistent
    // across the entire story). Reports a recoverable error if the active roster is empty.
    int64_t substitute_missing(const std::string& raw_key, const std::string& where) const {
        const std::string norm = sid_key(raw_key);
        if (auto it = sub_map.find(norm); it != sub_map.end()) return it->second;
        if (R.ordered_roster.empty()) {
            fail(where + ": missing wrestler " + json(raw_key).dump() + " and no valid replacement exists in the active roster");
        }
        size_t start_idx = 0;
        if (raw_key.size() > 2 && raw_key[0] == '0' && (raw_key[1] == 'x' || raw_key[1] == 'X')) {
            char* end = nullptr;
            const long hv = strtol(raw_key.c_str() + 2, &end, 16);
            if (end && *end == 0 && hv > 0) {
                start_idx = R.ordered_roster.size();
                for (size_t k = 0; k < R.ordered_roster.size(); k++) {
                    if (R.ordered_roster[k].second > hv) { start_idx = k; break; }
                }
                if (start_idx >= R.ordered_roster.size()) start_idx = 0; // wrap around end of roster
            }
        } else {
            // Deterministic insertion point in roster order based on normalized ID (wrapping cleanly).
            size_t best = R.ordered_roster.size();
            for (size_t k = 0; k < R.ordered_roster.size(); k++) {
                if (R.ordered_roster[k].first >= norm) { best = k; break; }
            }
            start_idx = (best < R.ordered_roster.size()) ? best : 0;
        }
        size_t chosen = start_idx;
        for (size_t step = 0; step < R.ordered_roster.size(); step++) {
            const size_t cand = (start_idx + step) % R.ordered_roster.size();
            const int64_t cid = R.ordered_roster[cand].second;
            if (!used_ids.count(cid) && !R.removed.count(cid)) {
                chosen = cand;
                break;
            }
        }
        const std::string& rep_sid = R.ordered_roster[chosen].first;
        const int64_t rep_id = R.ordered_roster[chosen].second;
        sub_map[norm] = rep_id;
        used_ids.insert(rep_id);
        char msg[256];
        snprintf(msg, sizeof msg, "SUBSTITUTION (%s): missing wrestler '%s' -> '%s' (0x%04X)",
                 where.c_str(), raw_key.c_str(), rep_sid.c_str(), (unsigned)rep_id);
        warnings.push_back(msg);
        fprintf(stderr, "[story_sub] %s\n", msg);
        return rep_id;
    }

    // Extracts optional attire/costume from an object ({"attire": 1..4} or {"costume": 0..3}).
    // Out-of-range attire values clamp safely to attire 0 with a diagnostic warning.
    uint8_t extract_attire_obj(const json& w, bool& has_attire) const {
        has_attire = false;
        if (!w.is_object()) return 0u;
        if (w.contains("attire")) {
            has_attire = true;
            const json& a = w.at("attire");
            if (!is_int(a)) {
                warnings.push_back("WARNING: non-integer attire " + repr(a) + " clamped to attire 1");
                return 0u;
            }
            const int64_t v = py_int(a);
            if (v >= 1 && v <= 4) return static_cast<uint8_t>(v - 1);
            if (v == 0) return 0u;
            warnings.push_back("WARNING: unavailable attire " + std::to_string(v) + " clamped to attire 1");
            return 0u;
        }
        if (w.contains("costume")) {
            has_attire = true;
            const json& c = w.at("costume");
            if (!is_int(c)) {
                warnings.push_back("WARNING: non-integer costume " + repr(c) + " clamped to costume 0");
                return 0u;
            }
            const int64_t v = py_int(c);
            if (v >= 0 && v <= 3) return static_cast<uint8_t>(v);
            warnings.push_back("WARNING: unavailable costume " + std::to_string(v) + " clamped to costume 0");
            return 0u;
        }
        return 0u;
    }

    // Splits optional compact attire suffix "<id>#<1..4>" from a wrestler string.
    std::string split_attire_str(const std::string& raw, uint8_t& attire_out, bool& has_attire) const {
        has_attire = false;
        attire_out = 0u;
        const size_t h = raw.rfind('#');
        if (h == std::string::npos || h == 0 || h + 1 >= raw.size()) return raw;
        const std::string tail = raw.substr(h + 1);
        for (char c : tail) if (c < '0' || c > '9') return raw;
        const int v = atoi(tail.c_str());
        has_attire = true;
        if (v >= 1 && v <= 4) attire_out = static_cast<uint8_t>(v - 1);
        else {
            warnings.push_back("WARNING: unavailable attire #" + tail + " on '" + raw.substr(0, h) + "' clamped to attire 1");
            attire_out = 0u;
        }
        return raw.substr(0, h);
    }

    // Extracts optional per-slot control assignment ("player"|"p1".."p4"|"cpu"). Returns -1 if unspecified.
    static int8_t extract_control_obj(const json& w) {
        if (!w.is_object() || !w.contains("control")) return -1;
        const json& cj = w.at("control");
        if (!cj.is_string()) fail("slot control " + repr(cj) + ": must be \"player\", \"p1\"..\"p4\", or \"cpu\"");
        const std::string s = py_lower(strip(cj.get<std::string>()));
        if (s == "player" || s == "p1" || s == "human") return 1;
        if (s == "p2") return 2;
        if (s == "p3") return 3;
        if (s == "p4") return 4;
        if (s == "cpu" || s == "ai") return 0;
        fail("slot control " + repr(cj) + ": must be \"player\", \"p1\"..\"p4\", or \"cpu\"");
    }
    // (no2k15) what a story names of a Superstar taken out for good, once each, in the log
    mutable std::set<std::string> retired_seen;
    void retired_said(const std::string& what, int64_t stand_in) const {
        if (!retired_seen.insert(what).second) return;
        fprintf(stderr, "[stories] %s: taken out of the game (mod gen/retired_ids.json) -- his stand-in 0x%04X plays his parts\n",
                what.c_str(), (unsigned)stand_in);
    }
    std::string nearest(const std::string& s) const {     // the IDs most like it, for the message
        std::vector<std::pair<int, std::string>> d;
        for (auto& kv : R) {
            if (kv.first.rfind("@ID:", 0) != 0) continue;
            const std::string id = kv.first.substr(4);
            std::vector<int> row(id.size() + 1);
            for (size_t j = 0; j <= id.size(); j++) row[j] = (int)j;
            for (size_t i = 1; i <= s.size(); i++) {
                int prev = row[0]; row[0] = (int)i;
                for (size_t j = 1; j <= id.size(); j++) { int t = row[j]; row[j] = std::min({ row[j] + 1, row[j - 1] + 1, prev + (tolower((uint8_t)s[i - 1]) != id[j - 1]) }); prev = t; }
            }
            d.push_back({ row[id.size()], id });
        }
        std::sort(d.begin(), d.end());
        std::string out;
        for (size_t k = 0; k < d.size() && k < 4; k++) out += (k ? ", " : "") + d[k].second;
        return out;
    }
    // (startup 2026-11-19) A Superstar named by both his string ID and his game number, {"id": "aki_man", "game_number":
    // "0x0379"}: by the number when that wrestler is aki_man, else by the string ID (arcade_roster.h resolve_ref; never by
    // the name on screen). 0 if neither finds anyone. What the fallback did goes in the log.
    int64_t ref_object(const json& w) const {
        int64_t number = 0;
        if (w.contains("game_number")) {
            const json& g = w.at("game_number");
            if (g.is_number_integer()) number = g.get<int64_t>();
            else if (g.is_string()) {
                const std::string& t = g.get_ref<const std::string&>();
                char* end = nullptr;
                const long v = t.size() > 2 && t[0] == '0' && (t[1] == 'x' || t[1] == 'X') ? strtol(t.c_str() + 2, &end, 16) : -1;
                if (end && *end == 0) number = v;
            }
            if (number <= 0 || number >= 0x1000) fail("game_number " + repr(g) + " isn't a game number (0x1 .. 0xFFF)");
        }
        const std::string sid = w.contains("id") && w.at("id").is_string() ? w.at("id").get<std::string>() : std::string();
        if (!number && sid.empty()) fail(repr(w) + ": a Superstar needs \"id\" (his string ID) and/or \"game_number\"");
        std::string note;
        int64_t id = resolve_ref(R, number, sid, note);
        if (!note.empty()) fprintf(stderr, "[stories] %s: %s\n", repr(w).c_str(), note.c_str());
        // (no2k15, 2026-11-23) one taken out for good: his stand-in -- by the string ID when nobody has it, else by the number
        // when nobody has that (gen/storyc.py ref_object the same)
        if (sid.empty() || !number_of_sid(R, sid)) {
            int64_t r = sid.empty() ? 0 : retired_stand_in(R, sid);
            if (!r) r = retired_stand_in(R, number);
            if (r) { retired_said(repr(w), r); id = r; }
        }
        return id;
    }
    int64_t star(const json& w) {          // a Superstar by ID or name (not a role) -> his ID
        if (w.is_object()) {               // (startup 2026-11-19: string ID + game number)
            if (w.contains("who")) return star(w.at("who"));
            if (int64_t id = ref_object(w)) { used_ids.insert(id); return id; }
            const std::string key = w.contains("id") && w.at("id").is_string() ? w.at("id").get<std::string>() : repr(w);
            return substitute_missing(key, "superstar");
        }
        if (w.is_string() && !roles.count(w.get<std::string>())) {
            uint8_t att = 0u; bool has_att = false;
            const std::string base = split_attire_str(w.get<std::string>(), att, has_att);
            if (int64_t id = lookup(base)) { used_ids.insert(id); return id; }
            return substitute_missing(base, "superstar");
        }
        fail(repr(w) + " isn't a Superstar on the roster");
    }

    int64_t group(const std::string& name) {   // a group ("dx") -> its index in the pack (its members put in once)
        std::string g = py_upper(strip(name));
        auto it = R.groups.find(g);
        if (it == R.groups.end()) {
            std::string names;
            for (auto& kv : R.groups) names += (names.empty() ? "" : ", ") + py_lower(kv.first);
            fail("no group " + json(name).dump() + " (" + names + ")");
        }
        if (!gidx.count(g)) {
            gidx[g] = (int64_t)ext[X_GROUPDEF].size();
            ext[X_GROUPDEF].push_back(Out().H((int64_t)ext[X_GROUPMEM].size()).H((int64_t)it->second.size()).b);
            for (int64_t i : it->second) ext[X_GROUPMEM].push_back(Out().H(i).H(0).b);
        }
        return gidx[g];
    }

    int64_t sceneop(int kind, int64_t first, int64_t n, int64_t a) {   // -> the 0x7F command's param
        if (ext[X_SCENEOP].size() >= 0x1000) fail("too many scene tests / sets");
        ext[X_SCENEOP].push_back(Out().B(kind).B(n).H(first).H(a).H(0).b);
        return 0xF000 | (int64_t)(ext[X_SCENEOP].size() - 1);
    }

    // a {...} in text: {kind, who, field}: kind 0 a name, 1 a voice token (storyc.py token)
    struct Tok { int kind; std::string who; int field; };
    static Tok token(const std::string& inner) {
        size_t d = inner.rfind('.');
        if (d != std::string::npos) {
            std::string w = inner.substr(0, d), f = py_lower(strip(inner.substr(d + 1)));
            auto v = VOICE_FIELDS.find(f);
            if (v != VOICE_FIELDS.end()) return { 1, strip(w), v->second };
            if (f == "name") return { 0, strip(w), 0 };
        }
        return { 0, inner, 0 };
    }
    std::string voice(const std::string& w, int field) {   // a voice token's bytes (ESC ...)
        voice_used.insert(field);
        auto r = roles.find(w);
        if (r != roles.end()) return "\x1b" + utf8_encode(0x80 | field) + utf8_encode(0x80 | (uint32_t)r->second);
        int64_t i = star(json(w));
        return "\x1b" + utf8_encode(0xC0 | field) + utf8_encode(0x80 | (uint32_t)(i >> 6)) + utf8_encode(0x80 | (uint32_t)(i & 63));
    }
    // a text's fit (LINES, STORY_LINE_MAX: a {name} counts NAME_LEN letters, a voice token its field's longest)
    void fit(const json& tj, const std::string& what) {
        if (!tj.is_string()) fail("text " + repr(tj) + " isn't a string");
        const std::string& t = tj.get_ref<const std::string&>();
        std::string u;
        for (size_t i = 0; i < t.size();) {
            if (t[i] == '{') {
                size_t j = i + 1;
                while (j < t.size() && t[j] != '{' && t[j] != '}') j++;
                if (j < t.size() && t[j] == '}' && j > i + 1) {
                    Tok k = token(t.substr(i + 1, j - i - 1));
                    if (k.kind == 1) {
                        u += std::string(VOICE_MAX.at(k.field), 'X');
                        if (k.field == 3) u += "\n" + std::string(VOICE_MAX.at(3), 'X');
                    } else u += std::string(NAME_LEN, 'X');
                    i = j + 1;
                    continue;
                }
            }
            u += t[i++];
        }
        std::vector<std::string> ls;
        for (size_t a = 0;;) {
            size_t b = u.find('\n', a);
            ls.push_back(u.substr(a, b == std::string::npos ? std::string::npos : b - a));
            if (b == std::string::npos) break;
            a = b + 1;
        }
        int nl = LINES.at(what);
        if ((int)ls.size() > nl) fail(repr(tj) + ": " + std::to_string(nl) + " lines at most here");
        for (const std::string& l : ls)
            if ((int)utf8_decode(l).size() > STORY_LINE_MAX)
                fail(repr(tj) + ": " + std::to_string(STORY_LINE_MAX) + " characters a line at most (a {name} counts " +
                     std::to_string(NAME_LEN) + ", a voice token its longest)");
    }
    // a line of text, or one per player: {"THE ROCK": "...", "group:dx": "...", "default": "..."} -> its text id
    int64_t vtext(const json& t, std::vector<int64_t>& cast, const std::string& what) {
        if (t.is_object()) {
            if (!t.contains("default")) fail("lines by Superstar need a \"default\"");
            int64_t tid = vtext(t.at("default"), cast, what);
            for (auto it = t.begin(); it != t.end(); ++it) {
                const std::string& k = it.key();
                if (k == "default") continue;
                int64_t key = py_lower(k).rfind("group:", 0) == 0 ? (0x8000 | group(k.substr(6))) : star(json(k));
                if (!it.value().is_string()) fail("text " + repr(it.value()) + " isn't a string");
                int64_t vid = vtext(it.value(), cast, what);
                ext[X_VARIANT].push_back(Out().H(tid - TEXT0).H(key).H(vid - TEXT0).H(0).b);
            }
            return tid;
        }
        fit(t, what);
        return text(json(names(t.get<std::string>(), cast)));
    }

    int64_t text(const json& t) {
        if (!t.is_string()) fail("text " + repr(t) + " isn't a string");
        strings.push_back(t.get<std::string>());
        return TEXT0 + (int64_t)strings.size() - 1;
    }

    // Resolves a wrestler or role WITHOUT missing-wrestler substitution (returns 0 if missing).
    // Preserves explicit attire on BOTH direct IDs (bits 12..13) AND role references (0xC000 | (att << 12) | role_idx).
    int64_t try_who_no_sub(const json& w) {
        if (w.is_null()) return 0;
        if (w.is_object()) {
            bool has_att = false;
            const uint8_t att = extract_attire_obj(w, has_att);
            if (w.contains("who")) {
                const int64_t inner = try_who_no_sub(w.at("who"));
                if (!inner) return 0;
                if (inner & 0x8000) {
                    return has_att ? (0xC000 | (int64_t(att & 3u) << 12) | (inner & 0x0FFF)) : inner;
                }
                return has_att ? ((int64_t(att & 3u) << 12) | (inner & 0x0FFF)) : inner;
            }
            if (int64_t id = ref_object(w)) {
                if (!listing && R.removed.count(id)) stand_in(id);
                used_ids.insert(id);
                return (int64_t(att & 3u) << 12) | (id & 0x0FFF);
            }
            return 0;
        }
        if (!w.is_string()) fail("unknown Superstar or role: " + repr(w));
        const std::string& raw = w.get_ref<const std::string&>();
        if (raw.empty() || raw == "-") return 0;
        uint8_t att = 0u; bool has_att = false;
        const std::string s = split_attire_str(raw, att, has_att);
        auto r = roles.find(s);
        if (r != roles.end()) {
            return has_att ? (0xC000 | (int64_t(att & 3u) << 12) | r->second) : (0x8000 + r->second);
        }
        if (int64_t id = lookup(s)) {
            if (!listing && R.removed.count(id)) stand_in(id);
            used_ids.insert(id);
            return (int64_t(att & 3u) << 12) | (id & 0x0FFF);
        }
        return 0;
    }

    int64_t who(const json& w) {          // a slot's part code (with attire packed in bits 12..13; bit 14 = explicit role attire override)
        if (w.is_null()) return 0;
        if (w.is_object()) {
            bool has_att = false;
            const uint8_t att = extract_attire_obj(w, has_att);
            if (w.contains("who")) {
                const int64_t inner = who(w.at("who"));
                if (!inner) return 0;
                if (inner & 0x8000) {
                    return has_att ? (0xC000 | (int64_t(att & 3u) << 12) | (inner & 0x0FFF)) : inner;
                }
                return has_att ? ((int64_t(att & 3u) << 12) | (inner & 0x0FFF)) : inner;
            }
            if (int64_t id = ref_object(w)) {
                if (!listing && R.removed.count(id)) stand_in(id);
                used_ids.insert(id);
                return (int64_t(att & 3u) << 12) | (id & 0x0FFF);
            }
            const std::string key = w.contains("id") && w.at("id").is_string() ? w.at("id").get<std::string>() : repr(w);
            const int64_t rep = substitute_missing(key, "wrestler");
            return (int64_t(att & 3u) << 12) | (rep & 0x0FFF);
        }
        if (!w.is_string()) fail("unknown Superstar or role: " + repr(w));
        const std::string& raw = w.get_ref<const std::string&>();
        if (raw.empty() || raw == "-") return 0;
        uint8_t att = 0u; bool has_att = false;
        const std::string s = split_attire_str(raw, att, has_att);
        auto r = roles.find(s);
        if (r != roles.end()) {
            return has_att ? (0xC000 | (int64_t(att & 3u) << 12) | r->second) : (0x8000 + r->second);
        }
        if (int64_t id = lookup(s)) {
            if (!listing && R.removed.count(id)) stand_in(id);
            used_ids.insert(id);
            return (int64_t(att & 3u) << 12) | (id & 0x0FFF);
        }
        const int64_t rep = substitute_missing(s, "wrestler");
        return (int64_t(att & 3u) << 12) | (rep & 0x0FFF);
    }
    // (2026-11-13, removal) A Superstar the story puts in a role, a match or a scene by himself who is removed: the story is
    // compiled as it is, naming him, and the mod gives his places to his stand-in when it runs (mod story.c: the man after
    // him on his select page). Only noted here, for the log. Lines keyed by him, "role is" tests and voice tokens naming him
    // aren't changed: they just never come up.
    bool listing = false;                // (in a cast list: its own rule, above)
    std::vector<std::string> standins;   // the removed men it names, in the order named (the log's line)
    void stand_in(int64_t id) {
        const auto r = R.removed.find(id);
        const std::string n = r != R.removed.end() ? r->second : std::to_string(id);
        if (std::find(standins.begin(), standins.end(), n) == standins.end()) standins.push_back(n);
    }

    int64_t part(std::vector<int64_t> codes, int64_t extra = 0) {
        codes.resize(5, 0);
        Out o;
        for (int64_t c : codes) o.H(c);
        o.H(extra);
        parts.push_back(o.b);
        return (int64_t)parts.size();     // (index from 1)
    }

    // names in text: {player}, {rival}, {KANE} ... -> the engine's %cNN (re.sub(r"\{([^{}]+)\}", ...))
    std::string names(const std::string& text, std::vector<int64_t>& cast) {
        std::string out;
        size_t i = 0;
        while (i < text.size()) {
            if (text[i] == '{') {
                size_t j = i + 1;
                while (j < text.size() && text[j] != '{' && text[j] != '}') j++;
                if (j < text.size() && text[j] == '}' && j > i + 1) {
                    Tok k = token(text.substr(i + 1, j - i - 1));
                    if (k.kind == 1) { out += voice(k.who, k.field); i = j + 1; continue; }
                    int64_t code = who(json(k.who));
                    auto it = std::find(cast.begin(), cast.end(), code);
                    if (it == cast.end()) { cast.push_back(code); it = cast.end() - 1; }
                    char sz[32];
                    snprintf(sz, sizeof sz, "%%c%02d", (int)(it - cast.begin()) + 1);
                    out += sz;
                    i = j + 1;
                    continue;
                }
            }
            out += text[i++];
        }
        return out;
    }

    static bool has_names(const std::string& text) {
        for (size_t i = 0; i < text.size(); i++) {
            if (text[i] != '{') continue;
            size_t j = i + 1;
            while (j < text.size() && text[j] != '{' && text[j] != '}') j++;
            if (j < text.size() && text[j] == '}' && j > i + 1) return true;
        }
        return false;
    }

    // a scene: narration pages; "also": texts named with the scene's cast (returned converted)
    int64_t narration(const json& pages, std::vector<std::string>* also = nullptr) {
        if (!truthy(pages)) return 0;
        int64_t pos = (int64_t)cmds.size();
        std::vector<int64_t> cast;
        cmds.push_back(Out().B(0x10).B(0x00).H(0x0002).b);
        for (const json& p : py_iter(pages)) {
            int64_t t = vtext(p, cast, "page");
            cmds.push_back(Out().B(0x32).B(0xFF).H(t).b);
        }
        if (also) for (std::string& t : *also) t = names(t, cast);
        cmds.push_back(Out().B(0x00).B(0xFF).H(0x0000).b);
        int64_t first = 0;
        for (int64_t c : cast) {
            int64_t k = part({ c });
            if (!first) first = k;
        }
        if (cast.size() > 32) fail("a scene names 32 Superstars at most");
        scenes.push_back(Out().H(first).H(pos).B((int64_t)std::min<size_t>(cast.size(), 8)).B(5).b);
        return (int64_t)scenes.size();
    }


    // ---- a 3D scene (storyc.py's class Scene, extended to 8 simultaneous slots & up to 32 cast via SO_BIND) ----
    struct Scene {
        std::vector<int64_t> cast;            // unique actor codes in the scene (up to 32)
        int slot_of_cast[SCENE_MAX_CAST]{};   // cast index -> active slot 0..7, or -1 if not bound
        int cast_in_slot[SCENE_MAX_SLOTS]{};  // active slot 0..7 -> cast index, or -1 if free
        std::vector<size_t> bind_ops;         // ext[X_SCENEOP] indices of SO_BIND ops awaiting base_part backpatch
        std::vector<Bytes> out;
        int place = 0, real = 0, speaker = -1;
        std::map<int, int> on, doing;         // keyed by active slot 0..7
        bool dirty = false;
        bool bindings_dirty = false;
        Scene() {
            for (int i = 0; i < SCENE_MAX_CAST; ++i) slot_of_cast[i] = -1;
            for (int i = 0; i < SCENE_MAX_SLOTS; ++i) cast_in_slot[i] = -1;
        }
    };

    // Registers a wrestler/role code into the scene's cast list (up to 32 unique actors).
    int cast_index_for(Scene& sc, int64_t code) {
        auto it = std::find(sc.cast.begin(), sc.cast.end(), code);
        if (it == sc.cast.end()) {
            if ((int)sc.cast.size() >= SCENE_MAX_CAST) fail("a scene names 32 Superstars at most");
            sc.cast.push_back(code);
            it = sc.cast.end() - 1;
        }
        return (int)(it - sc.cast.begin());
    }

    int gather_actor(Scene& sc, const json& w, const std::string& ctx) {
        int64_t code = who(w);
        if (!code) fail(ctx + ": who is " + repr(w) + "?");
        return cast_index_for(sc, code);
    }

    void emit_bind_slot(Scene& sc, int slot, int ci) {
        const size_t op_idx = ext[X_SCENEOP].size();
        cmd(sc, 0x70, 0x00, sceneop(SO_BIND, ci, slot, 0));
        sc.bind_ops.push_back(op_idx);
    }

    // Ensures `code` is bound to an active 3D scene slot (0..7), emitting SO_BIND if it needs to
    // swap into an off-screen slot not in `pinned_slots`.
    int bind_code(Scene& sc, int64_t code, const std::set<int>& pinned_slots = {}) {
        const int ci = cast_index_for(sc, code);
        if (sc.slot_of_cast[ci] >= 0) return sc.slot_of_cast[ci];

        int victim = -1;
        // 1. Prefer an unbound slot.
        for (int s = 0; s < SCENE_MAX_SLOTS; ++s) {
            if (sc.cast_in_slot[s] < 0 && !pinned_slots.count(s) && !sc.on.count(s)) {
                victim = s;
                break;
            }
        }
        // 2. Otherwise pick an off-screen, unpinned slot (preferring non-speaker).
        if (victim < 0) {
            for (int s = 0; s < SCENE_MAX_SLOTS; ++s) {
                if (!pinned_slots.count(s) && !sc.on.count(s) && s != sc.speaker) {
                    victim = s;
                    break;
                }
            }
        }
        if (victim < 0) {
            for (int s = 0; s < SCENE_MAX_SLOTS; ++s) {
                if (!pinned_slots.count(s) && !sc.on.count(s)) {
                    victim = s;
                    break;
                }
            }
        }
        if (victim < 0) fail("a scene shows 8 Superstars on screen at once at most");

        const int old_ci = sc.cast_in_slot[victim];
        if (old_ci >= 0) sc.slot_of_cast[old_ci] = -1;
        sc.cast_in_slot[victim] = ci;
        sc.slot_of_cast[ci] = victim;
        emit_bind_slot(sc, victim, ci);
        return victim;
    }

    int actor(Scene& sc, const json& w, const std::string& ctx, const std::set<int>& pinned_slots = {}) {
        int64_t code = who(w);
        if (!code) fail(ctx + ": who is " + repr(w) + "?");
        return bind_code(sc, code, pinned_slots);
    }

    void gather(Scene& sc, const std::vector<json>& steps) {
        for (const json& st : steps) {
            if (!st.is_object()) fail("a scene step " + repr(st) + " isn't a dict");
            if (st.contains("place"))
                for (const json& c : cast_list(get(st, "cast", json::array()))) gather_actor(sc, c, "cast");
            if (st.contains("who")) gather_actor(sc, (st.contains("attire") || st.contains("costume")) ? st : st.at("who"), "a step");
            if (st.contains("with")) gather_actor(sc, st.at("with"), "a step");
            if (st.contains("tron") && get(st, "tron_mode", "live") != "video") {
                const json& tr = st.at("tron");
                auto try_add = [&](const json& item) {
                    int64_t code = who(item);
                    if (!code) fail("tron: who is " + repr(item) + "?");
                    cast_index_for(sc, code);
                };
                if (tr.is_array()) { for (const json& item : tr) try_add(item); }
                else try_add(tr);
            }
            if (st.contains("on")) {
                const json& on = st.at("on");
                if (on.is_array()) { for (const json& w : on) gather_actor(sc, w, "camera"); }
                else gather_actor(sc, on, "camera");
            }
            if (st.contains("if")) {
                gather(sc, steps_of(get(st, "then", json::array())));
                gather(sc, steps_of(get(st, "else", json::array())));
            }
        }
    }

    static void cmd(Scene& sc, int64_t b0, int64_t b1, int64_t p) { sc.out.push_back(Out().B(b0).B(b1).H(p).b); }

    // Expands {name} tokens against the scene's live 8-slot bindings (emitting SO_BIND if needed).
    std::string scene_names(Scene& sc, const std::string& text) {
        std::string out;
        size_t i = 0;
        while (i < text.size()) {
            if (text[i] == '{') {
                size_t j = i + 1;
                while (j < text.size() && text[j] != '{' && text[j] != '}') j++;
                if (j < text.size() && text[j] == '}' && j > i + 1) {
                    Tok k = token(text.substr(i + 1, j - i - 1));
                    if (k.kind == 1) { out += voice(k.who, k.field); i = j + 1; continue; }
                    int64_t code = who(json(k.who));
                    const int slot = bind_code(sc, code);
                    char sz[32];
                    snprintf(sz, sizeof sz, "%%c%02d", slot + 1);
                    out += sz;
                    i = j + 1;
                    continue;
                }
            }
            out += text[i++];
        }
        return out;
    }

    int64_t scene_vtext(Scene& sc, const json& t, const std::string& what) {
        if (t.is_object()) {
            if (!t.contains("default")) fail("lines by Superstar need a \"default\"");
            int64_t tid = scene_vtext(sc, t.at("default"), what);
            for (auto it = t.begin(); it != t.end(); ++it) {
                const std::string& k = it.key();
                if (k == "default") continue;
                int64_t key = py_lower(k).rfind("group:", 0) == 0 ? (0x8000 | group(k.substr(6))) : star(json(k));
                if (!it.value().is_string()) fail("text " + repr(it.value()) + " isn't a string");
                int64_t vid = scene_vtext(sc, it.value(), what);
                ext[X_VARIANT].push_back(Out().H(tid - TEXT0).H(key).H(vid - TEXT0).H(0).b);
            }
            return tid;
        }
        fit(t, what);
        return text(json(scene_names(sc, t.get<std::string>())));
    }

    void line(Scene& sc, int op, const json& t) {
        cmd(sc, op, 0xFF, scene_vtext(sc, t, op == 0x32 ? "page" : "say"));
    }

    void restore(Scene& sc) {
        if (!sc.real) fail("a scene step before any place");
        cmd(sc, 0x10 | sc.real, 0x00, 0x0002);
        if (sc.bindings_dirty) {
            for (auto& kv : sc.on) {
                const int ci = sc.cast_in_slot[kv.first];
                if (ci >= 0) emit_bind_slot(sc, kv.first, ci);
            }
            sc.bindings_dirty = false;
        }
        for (auto& kv : sc.on) cmd(sc, 0x20 | kv.first, 0x00, (kv.second << 8) | sc.doing[kv.first]);
        sc.place = sc.real; sc.dirty = false; sc.speaker = -1;
    }
    void need3d(Scene& sc) { if (sc.place == 0 || sc.dirty) restore(sc); }

    int mark_of(Scene& sc, const json& st, int a) {     // (-1: none)
        if (has(st, "mark")) return num(st.at("mark"), 0, 98, "mark");
        if (has(st, "at")) {
            const std::vector<int>& sp = spots(sc.place);
            return sp[num(st.at("at"), 1, (int64_t)sp.size(), "at (this place's spots)") - 1];
        }
        auto it = sc.on.find(a);
        return it != sc.on.end() ? it->second : -1;
    }

    void camera(Scene& sc, const std::vector<int>& acts, int shot) {
        int mask = 0;
        for (int a : acts) mask |= 1 << a;
        if ((mask & ~0xF) == 0) {
            cmd(sc, 0x60 | mask, 0x00, shot);
        } else {
            cmd(sc, 0x70, 0x00, sceneop(SO_CAM_FOCUS, shot, mask & 0xFF, 0));
        }
    }
    int shot(Scene& sc, const json& v, const std::vector<int>& acts) {
        std::vector<int> marks;
        for (int a : acts) { auto it = sc.on.find(a); if (it != sc.on.end()) marks.push_back(it->second); }
        if ((v.is_boolean() && v.get<bool>()) || v == "auto") return shot_for(sc.place, marks);
        if (is_int(v) && py_int(v) >= 0 && py_int(v) <= 0xFFFF) return (int)py_int(v);
        if (v == "close") { if (marks.empty()) marks.push_back(-1); marks.resize(1); return shot_for(sc.place, marks); }
        if (v == "two") { marks.push_back(-1); marks.push_back(-1); marks.resize(2); return shot_for(sc.place, marks); }
        if (v == "wide") return SHOT3.at(place7(sc.place));
        fail("camera " + repr(v) + ": close, two, wide or a number");
    }

    void stand_down_speaker(Scene& sc, int next_actor) {
        int b = sc.speaker;
        if (b >= 0 && b != next_actor && sc.on.count(b)) {
            int d = sc.doing.count(b) ? sc.doing[b] : A_STAND;
            if (d != A_STAND && !is_walk(d)) {
                sc.doing[b] = A_STAND;
                cmd(sc, 0x20 | b, 0x00, (sc.on[b] << 8) | A_STAND);
            }
        }
    }

    void frame(Scene& sc, int a, const json& st, bool force_speak_anim = true) {   // a speaker: the camera on him, him talking, the one before standing
        if (a < 0 || !sc.on.count(a)) return;
        stand_down_speaker(sc, a);
        json cam = get(st, "camera", true);
        if (!(cam.is_boolean() && !cam.get<bool>())) camera(sc, { a }, shot(sc, cam, { a }));
        if (force_speak_anim || st.contains("do")) {
            int an = st.contains("do") ? anim_of(st.at("do")) : (sc.place == 6 || sc.place == 7 || sc.place == 8) ? A_MIC : A_TALK;
            sc.doing[a] = an;
            cmd(sc, 0x20 | a, 0x00, (sc.on[a] << 8) | an);
        }
        sc.speaker = a;
    }

    void steps(Scene& sc, const std::vector<json>& list) {
        for (size_t k = 0; k < list.size(); k++) {
            try { step(sc, list[k]); }
            catch (const StoryError& e) { fail("step " + std::to_string(k + 1) + ": " + e.what()); }
        }
    }

    void step(Scene& sc, const json& st) {
        if (!st.is_object()) fail(repr(st) + " isn't a step (a dict)");
        {
            if (st.contains("place")) {
                int pl = place_of(st.at("place"));
                cmd(sc, 0x10 | pl, 0x00, num(get(st, "fade", 2), 0, 3, "fade"));
                sc.place = sc.real = pl; sc.on.clear(); sc.doing.clear(); sc.speaker = -1; sc.dirty = false;
                std::vector<int> acts;
                std::vector<json> cl = cast_list(get(st, "cast", json::array()));
                if ((int)cl.size() > SCENE_MAX_SLOTS) fail("a place shows 8 Superstars on screen at once at most");
                std::vector<int64_t> cl_codes;
                cl_codes.reserve(cl.size());
                std::set<int> pinned;
                for (const json& c : cl) {
                    int64_t code = who(c);
                    if (!code) fail("cast: who is " + repr(get(c, "who", nullptr)) + "?");
                    cl_codes.push_back(code);
                    const int ci = cast_index_for(sc, code);
                    if (sc.slot_of_cast[ci] >= 0) pinned.insert(sc.slot_of_cast[ci]);
                }
                for (size_t i = 0; i < cl.size(); i++) {
                    const json& c = cl[i];
                    int a = bind_code(sc, cl_codes[i], pinned);
                    pinned.insert(a);
                    int m = mark_of(sc, c, -1);
                    if (m < 0) {
                        const std::vector<int>& sp = spots(pl);
                        if (i >= sp.size()) fail("cast: say where (\"at\")");
                        m = sp[i];
                    }
                    int an = anim_of(get(c, "do", "stand"));
                    cmd(sc, 0x20 | a, wait_of(get(c, "wait", nullptr), 0), (m << 8) | an);
                    sc.on[a] = m; sc.doing[a] = an; acts.push_back(a);
                }
                json cam = get(st, "camera", true);
                if (!acts.empty() && !(cam.is_boolean() && !cam.get<bool>())) camera(sc, acts, shot(sc, cam, acts));
            } else if (st.contains("narrate")) {
                if (sc.place != 0 || sc.dirty) cmd(sc, 0x10, 0x00, 0x0002);
                sc.place = 0; sc.dirty = false;
                for (const json& t : texts(st.at("narrate"))) line(sc, 0x32, t);
            } else if (st.contains("tron")) {   // live backstage 3D wrestler(s) on the Titantron ("live" | "video" | "stage")
                if (!st.contains("say")) fail("tron: what he says (\"say\")");
                const json& tm_j = get(st, "tron_mode", "live");
                if (!tm_j.is_string()) fail("tron_mode " + repr(tm_j) + ": \"live\", \"video\", or \"stage\"");
                const std::string tm_s = py_lower(tm_j.get<std::string>());
                if (tm_s != "live" && tm_s != "video" && tm_s != "stage")
                    fail("tron_mode " + repr(tm_j) + ": \"live\", \"video\", or \"stage\"");
                const bool want_video = (tm_s == "video");
                const bool want_stage = (tm_s == "stage");
                struct TronSpeaker { int slot; int anim; };
                std::vector<TronSpeaker> speakers;
                const json& tr = st.at("tron");
                std::vector<json> items;
                if (tr.is_array()) {
                    if (tr.empty()) fail("tron: empty speaker list");
                    for (const json& x : tr) items.push_back(x);
                } else {
                    items.push_back(tr);
                }
                if (sc.place == 0) restore(sc);
                std::set<int> pinned;
                for (const auto& kv : sc.on) pinned.insert(kv.first);
                bool all_in_3d = !want_video;
                int64_t first_k = 0;
                for (size_t i = 0; i < items.size(); i++) {
                    const json& item = items[i];
                    const bool is_spec = item.is_object() && item.contains("who");
                    int64_t code = who(item);
                    if (!code) fail("tron: who is " + repr(item) + "?");
                    int k = bind_code(sc, code, pinned);
                    pinned.insert(k);
                    if (i == 0) first_k = k;
                    int an = (is_spec && item.contains("do")) ? anim_of(item.at("do"))
                           : (i == 0 && st.contains("do")) ? anim_of(st.at("do"))
                           : (i == 0 ? A_MIC : A_STAND);
                    speakers.push_back({ k, an });
                }
                if (sc.place != 6 && sc.place != 7 && sc.place != 8)    // (the fallback: never a reason to refuse the story)
                    fprintf(stderr, "[stories] warning: tron %s: no Titantron backstage (ring or stage only): the bubble alone\n", repr(st.at("tron")).c_str());
                const bool arena = sc.place == 6 || sc.place == 7 || sc.place == 8;
                const bool use_live = arena && all_in_3d && !speakers.empty();
                int live_mask = 0, temp_mask = 0;
                if (use_live) {
                    stand_down_speaker(sc, speakers[0].slot);
                    const std::vector<int>& sp = spots(sc.place);
                    for (size_t i = 0; i < speakers.size(); i++) {
                        const int a = speakers[i].slot;
                        const int an = speakers[i].anim;
                        const int mk = sp.empty() ? 1 : sp[i % sp.size()];
                        cmd(sc, 0x20 | a, 0x00, (mk << 8) | an);
                        live_mask |= (1 << a);
                        if (!sc.on.count(a)) temp_mask |= (1 << a);
                    }
                    sc.speaker = speakers[0].slot;
                }
                for (const json& t : texts(st.at("say"))) {
                    if (use_live) {
                        cmd(sc, 0x70, 0x01, sceneop(SO_TRON, live_mask, temp_mask, (first_k & 7) | 0x100 | (want_stage ? 0x400 : 0) | (sc.place == 6 ? 0x40 : 0)));
                        cmd(sc, 0x54, 0x00, 0);
                    } else if (arena) {
                        cmd(sc, 0x70, 0x01, sceneop(SO_TRON, 0, 0, (first_k & 7) | (want_video ? 0x200 : 0) | (sc.place == 6 ? 0x40 : 0)));
                        cmd(sc, 0x54, 0x00, 0);
                    }
                    line(sc, 0x30, t);
                }
                if (arena) {
                    cmd(sc, 0x70, 0x00, sceneop(SO_TRON, live_mask, temp_mask, 0x80));
                    std::vector<int> acts;
                    for (auto& kv : sc.on) acts.push_back(kv.first);
                    if (!acts.empty()) camera(sc, acts, shot(sc, true, acts));
                }
            } else if (st.contains("commentary")) {   // JR / King at the announce table (storyc.py)
                const json& c = st.at("commentary");
                std::string cl = c.is_string() ? py_lower(c.get<std::string>()) : "";
                if (cl != "jr" && cl != "king") fail("commentary " + repr(c) + ": \"jr\" or \"king\"");
                if (!st.contains("say")) fail("commentary: what he says (\"say\")");
                if (sc.real != 7) fail("commentary: in the ring (place \"ring\"), where the announce table is");
                if (sc.place == 0 || sc.dirty) restore(sc);
                std::string pre = cl == "jr" ? "JR: " : "KING: ";
                std::vector<int> acts;
                for (auto& kv : sc.on) acts.push_back(kv.first);
                cmd(sc, 0x70, 0x01, sceneop(SO_CAM, 0, 0, 0));
                camera(sc, acts, COMMENTARY_SHOT);
                for (json t : texts(st.at("say"))) {
                    if (t.is_string()) t = pre + t.get<std::string>();
                    else if (t.is_object()) for (auto it = t.begin(); it != t.end(); ++it) if (it.value().is_string()) it.value() = pre + it.value().get<std::string>();
                    line(sc, 0x30, t);
                }
                if (!acts.empty()) camera(sc, acts, shot(sc, true, acts));
            } else if (st.contains("say")) {
                int a = st.contains("who") ? actor(sc, st.at("who"), "say") : -1;
                if (a >= 0) need3d(sc);
                frame(sc, a, st);
                for (const json& t : texts(st.at("say"))) line(sc, 0x30, t);
            } else if (st.contains("ask")) {
                json opts = get(st, "options", nullptr);
                if (!opts.is_array() || opts.size() < 2 || opts.size() > 4) fail("ask: 2 to 4 options");
                const json& q = st.at("ask");
                bool ok = q.is_string();
                for (const json& o : opts) ok = ok && o.is_string();
                if (!ok) fail("ask: text");
                int a = st.contains("who") ? actor(sc, st.at("who"), "ask") : -1;
                if (a >= 0) need3d(sc);
                frame(sc, a, st, /*force_speak_anim=*/false);
                std::string all = q.get<std::string>();
                for (const json& o : opts) {
                    if (o.get<std::string>().find('\n') != std::string::npos) fail("ask: an option is one line");
                    all += "\n" + o.get<std::string>();
                }
                fit(json(all), "ask");
                cmd(sc, 0x40 | (int64_t)opts.size(), 0x00, text(json(scene_names(sc, all))));
                if (st.contains("store")) {     // the answer kept in a variable (1, 2 ...): a scene op after the question
                    const json& v = st.at("store");
                    if (!v.is_string() || !vars.count(v.get<std::string>())) fail("store " + repr(v) + ": a variable (\"vars\")");
                    cmd(sc, 0x70, 0x00, sceneop(SO_STORE, 0, 0, vars.at(v.get<std::string>())));
                }
            } else if (st.contains("if")) {
                const json& c = st.at("if");
                int64_t n = c.is_string() ? choice_term(strip(c.get<std::string>())) : -1;
                if (n == 0) fail("if: choices count from 1");
                std::pair<const char*, int> ops[2] = { { "then", 0x79 }, { "else", 0x78 } };
                if (n >= 1) n -= 1;      // (as before: the engine's own choice test)
                else {                   // any condition: a scene op of ours (story.c story_scene_cond)
                    if (!c.is_string()) fail("if " + repr(c) + ": a condition");
                    std::vector<Bytes> cs;
                    bool prog = false;
                    cond(c, cs, prog, true);
                    n = sceneop(SO_COND, (int64_t)conds.size(), (int64_t)cs.size(), 0);
                    conds.insert(conds.end(), cs.begin(), cs.end());
                    ops[0].second = 0x71;
                    ops[1].second = st.contains("then") ? 0x74 : 0x70;
                }
                std::vector<Bytes> keep_out = std::move(sc.out);
                int k_place = sc.place, k_real = sc.real, k_speaker = sc.speaker;
                std::map<int, int> k_on = sc.on, k_doing = sc.doing;
                int k_slot_of[SCENE_MAX_CAST], k_cast_in[SCENE_MAX_SLOTS];
                std::memcpy(k_slot_of, sc.slot_of_cast, sizeof(k_slot_of));
                std::memcpy(k_cast_in, sc.cast_in_slot, sizeof(k_cast_in));
                bool k_dirty = sc.dirty, k_bdirty = sc.bindings_dirty, changed = false, bchanged = false;
                for (auto& kv : ops) {
                    if (!st.contains(kv.first)) continue;
                    sc.out.clear(); sc.place = k_place; sc.real = k_real; sc.on = k_on; sc.doing = k_doing; sc.dirty = k_dirty;
                    sc.bindings_dirty = k_bdirty; sc.speaker = k_speaker;
                    std::memcpy(sc.slot_of_cast, k_slot_of, sizeof(k_slot_of));
                    std::memcpy(sc.cast_in_slot, k_cast_in, sizeof(k_cast_in));
                    steps(sc, steps_of(st.at(kv.first)));
                    changed = changed || sc.place != k_place || sc.real != k_real || sc.on != k_on;   // (a place, or men moved)
                    bchanged = bchanged || (std::memcmp(sc.cast_in_slot, k_cast_in, sizeof(k_cast_in)) != 0);
                    if (sc.out.size() > 255) fail("if: 255 commands at most");
                    keep_out.push_back(Out().B(kv.second).B((int64_t)sc.out.size()).H(n).b);
                    keep_out.insert(keep_out.end(), sc.out.begin(), sc.out.end());
                }
                sc.out = std::move(keep_out);
                sc.place = k_place; sc.real = k_real; sc.on = k_on; sc.doing = k_doing; sc.dirty = k_dirty;
                sc.bindings_dirty = k_bdirty || bchanged; sc.speaker = k_speaker;
                std::memcpy(sc.slot_of_cast, k_slot_of, sizeof(k_slot_of));
                std::memcpy(sc.cast_in_slot, k_cast_in, sizeof(k_cast_in));
                if (changed || bchanged) sc.dirty = true;
            } else if (st.contains("set")) {     // variables / roles changed in the scene (a branch's "set")
                std::vector<Bytes> ss = setops(st.at("set"));
                cmd(sc, 0x70, 0x00, sceneop(SO_SET, (int64_t)sets.size(), (int64_t)ss.size(), 0));
                sets.insert(sets.end(), ss.begin(), ss.end());
            } else if (st.contains("who")) {
                need3d(sc);
                int a = actor(sc, st.at("who"), "a step");
                int an = anim_of(get(st, "do", "stand"));
                if (is_walk(an)) {
                    int m;
                    if (st.contains("mark")) m = num(st.at("mark"), 0, 97, "mark");
                    else {
                        auto d = DOORS.find(place7(sc.place));
                        if (d == DOORS.end()) fail("walk: this place has no door (\"mark\" for one)");
                        m = d->second[num(get(st, "door", 1), 1, (int64_t)d->second.size(), "door") - 1];
                    }
                    json cam = get(st, "camera", true);
                    if (!(cam.is_boolean() && !cam.get<bool>()) && DOORCAM.count(m)) camera(sc, { a }, DOORCAM.at(m));
                    cmd(sc, 0x20 | a, wait_of(get(st, "wait", nullptr), 60), (m << 8) | an);
                    sc.on[a] = m + 1; sc.doing[a] = A_STAND;
                } else if (an == A_ENTRANCE || an == A_TAG_ENTRANCE) {
                    if (sc.place != 6) fail("an entrance is made on the stage");
                    if (an == A_TAG_ENTRANCE && (!st.contains("with") || actor(sc, st.at("with"), "with") != a + 1))
                        fail("a tag entrance: \"with\" his partner, the next man in the scene's cast");
                    cmd(sc, 0x20 | a, wait_of(get(st, "wait", nullptr), 0xFF), an);
                    sc.on.erase(a); sc.doing.erase(a);
                } else {
                    int m = mark_of(sc, st, a);
                    if (m < 0) fail(repr(st.at("who")) + " isn't on screen: say where (\"at\")");
                    cmd(sc, 0x20 | a, wait_of(get(st, "wait", nullptr), is_taunt(an) ? 120 : 0), (m << 8) | an);
                    sc.on[a] = m; sc.doing[a] = an;
                }
                if (sc.speaker == a) sc.speaker = -1;
            } else if (st.contains("camera")) {
                need3d(sc);
                std::vector<int> acts;
                if (st.contains("on")) {
                    const json& on = st.at("on");
                    if (on.is_array()) { for (const json& w : on) acts.push_back(actor(sc, w, "camera")); }
                    else acts.push_back(actor(sc, on, "camera"));
                } else for (auto& kv : sc.on) acts.push_back(kv.first);
                if (acts.empty()) fail("camera: on whom?");
                camera(sc, acts, shot(sc, st.at("camera"), acts));
            } else if (st.contains("music")) {
                const json& v = st.at("music");
                if (v != "on" && v != "off") fail("music: \"on\" or \"off\"");
                cmd(sc, 0x50 | (v == "on" ? EFFECT_MUSIC : EFFECT_QUIET), 0x00, 0);
            } else if (st.contains("wait")) {
                cmd(sc, 0x53, num(st.at("wait"), 1, 254, "wait (frames)"), 0);
            } else if (st.contains("effect")) {
                cmd(sc, 0x50 | num(st.at("effect"), 0, 10, "effect"), 0x00, 0);
            } else if (st.contains("raw")) {
                const json& r = st.at("raw");
                bool ok = r.is_string() && r.get_ref<const std::string&>().size() == 8;
                if (ok) for (char ch : r.get_ref<const std::string&>()) ok = ok && isxdigit((uint8_t)ch);
                if (!ok) fail("raw " + repr(r) + ": 8 hex digits");
                uint32_t v = (uint32_t)strtoul(r.get_ref<const std::string&>().c_str(), nullptr, 16);
                sc.out.push_back(Out().raw32(v).b);
            } else {
                fail(repr(st) + ": a step is place, who, say, tron, commentary, ask, narrate, if, set, camera, music, wait, effect or raw");
            }
        }
    }

    // storyc.py's Pack.scene3d: the pages, then the scene; up to 8 on screen at once & up to 32 unique via SO_BIND
    int64_t scene3d(const json& pages, const json& scd, std::vector<std::string>* also = nullptr) {
        Scene sc;
        std::vector<json> list = steps_of(scd);
        gather(sc, list);
        // Initial slots 0..min(8, cast.size())-1 are pre-loaded by gea_fill_cast_names.
        const int init_n = (int)std::min<size_t>(sc.cast.size(), SCENE_MAX_SLOTS);
        for (int i = 0; i < init_n; ++i) {
            sc.slot_of_cast[i] = i;
            sc.cast_in_slot[i] = i;
        }
        int64_t pos = (int64_t)cmds.size();
        if (truthy(pages)) {
            cmd(sc, 0x10, 0x00, 0x0002);
            for (const json& p : py_iter(pages)) line(sc, 0x32, p);
        }
        // Item 3: Restore stock No Mercy story dialogue background music (opcode 0x57 -> song 7 = 0x02C0)
        // by default in 3D story cutscenes unless the scene explicitly sets "music" or an audio effect
        // (7=music, 8=quiet, 9=fade) in its opening setup! Explicit {"music": "off"} still silences cleanly.
        bool has_explicit_music = false;
        for (const json& st : list) {
            if (!st.is_object()) continue;
            if (st.contains("music")) { has_explicit_music = true; break; }
            if (st.contains("effect") && st["effect"].is_number_integer()) {
                const int ef = st["effect"].get<int>();
                if (ef == EFFECT_MUSIC || ef == EFFECT_QUIET || ef == 9) { has_explicit_music = true; break; }
            }
            if (st.contains("say") || st.contains("ask") || st.contains("tron") || st.contains("narrate")) break;
        }
        if (!has_explicit_music && !list.empty()) {
            cmd(sc, 0x50 | EFFECT_MUSIC, 0x00, 0);
        }
        steps(sc, list);
        cmd(sc, 0x00, 0xFF, 0x0000);
        if (also) for (std::string& t : *also) t = names(t, sc.cast);
        if ((int)sc.cast.size() > SCENE_MAX_CAST) fail("a scene names 32 Superstars at most");
        cmds.insert(cmds.end(), sc.out.begin(), sc.out.end());
        int64_t first = 0;
        for (int64_t c : sc.cast) {
            int64_t k = part({ c });
            if (!first) first = k;
        }
        // Backpatch all SO_BIND sceneop records from cast_idx -> 1-based part index (first + cast_idx).
        for (size_t op_idx : sc.bind_ops) {
            if (op_idx < ext[X_SCENEOP].size() && ext[X_SCENEOP][op_idx].size() >= 4) {
                Bytes& rec = ext[X_SCENEOP][op_idx];
                const int64_t ci = ((int64_t)rec[2] << 8) | (int64_t)rec[3];
                const int64_t part_id = first + ci;
                rec[2] = (uint8_t)((part_id >> 8) & 0xFF);
                rec[3] = (uint8_t)(part_id & 0xFF);
            }
        }
        scenes.push_back(Out().H(first).H(pos).B((int64_t)std::min<size_t>(sc.cast.size(), SCENE_MAX_SLOTS)).B(5).b);
        return (int64_t)scenes.size();
    }

    // a condition (storyc.py cond): terms with and / or / not and ( ). With "and" alone -> (the game's mask, [our
    // terms], all to hold); otherwise (or program) a postfix program in the conds -> (0, [records], prog = true)
    struct CTok { std::string kind, text; };
    static std::vector<CTok> cond_tokens(const std::string& expr) {
        std::vector<CTok> toks;
        std::vector<std::string> words;
        auto flush = [&]() {
            if (words.empty()) return;
            std::string t;
            for (size_t k = 0; k < words.size(); k++) t += (k ? " " : "") + words[k];
            toks.push_back({ "t", t });
            words.clear();
        };
        auto sp = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
        size_t i = 0, n = expr.size();
        while (i < n) {
            char c = expr[i];
            if (sp(c)) { i++; continue; }
            if (c == '(' || c == ')') { flush(); toks.push_back({ std::string(1, c), std::string(1, c) }); i++; continue; }
            size_t j = i;
            while (j < n && !sp(expr[j]) && expr[j] != '(' && expr[j] != ')') j++;
            std::string w = expr.substr(i, j - i);
            i = j;
            std::string lw = py_lower(w);
            if (lw == "and" || lw == "or" || lw == "not") { flush(); toks.push_back({ lw, w }); }
            else words.push_back(w);
        }
        flush();
        return toks;
    }
    static Bytes rec(int kind, int op = 0, int64_t a = 0, int64_t b = 0) { return Out().B(kind).B(op).H(a).i(b).b; }
    // one term -> the game's mask, and records (all to hold)
    int64_t term(const std::string& term, std::vector<Bytes>& out) {
        std::string low = py_lower(term);
        auto g = GAME.find(low);
        if (g != GAME.end()) return g->second;
        static const std::pair<const char*, int> pre[3] = { { "win by ", 0x1 }, { "lose by ", 0x2 }, { "ended by ", 0 } };
        for (auto& p : pre) {
            if (low.rfind(p.first, 0) != 0) continue;
            std::string h = strip(low.substr(strlen(p.first)));
            for (auto& kv : HOW) if (kv.first == h) { out.push_back(rec(C_HOW, 0, 0, kv.second)); return p.second; }
            std::string names;
            for (auto& kv : HOW) names += (names.empty() ? "" : ", ") + kv.first;
            fail(json(term).dump() + ": by " + names);
        }
        auto skip_ws = [](const std::string& t, size_t& i) { while (i < t.size() && is_ws(t[i])) i++; };
        auto take_digits = [](const std::string& t, size_t& i) {
            size_t a = i;
            while (i < t.size() && t[i] >= '0' && t[i] <= '9') i++;
            return t.substr(a, i - a);
        };
        size_t i;
        int64_t ch = choice_term(low);       // choice\s*(==|=)?\s*(\d+)$
        if (ch >= 0) {
            if (ch < 1) fail(json(term).dump() + ": choices count from 1");
            out.push_back(rec(C_CHOICE, 0, 0, ch - 1));
            return 0;
        }
        if (low.compare(0, 6, "chance") == 0) {   // chance\s+(\d+)%?$
            i = 6;
            size_t a = i;
            skip_ws(low, i);
            if (i > a) {
                std::string d = take_digits(low, i);
                if (i < low.size() && low[i] == '%') i++;
                if (!d.empty() && i == low.size()) { out.push_back(rec(C_CHANCE, 0, 0, digits_value(d))); return 0; }
            }
        }
        {   // (\w+)\s*(==|!=|<=|>=|<|>)\s*(-?\d+)$, the name a variable
            i = 0;
            while (i < term.size() && (isalnum((uint8_t)term[i]) || term[i] == '_' || (uint8_t)term[i] >= 0x80)) i++;
            std::string name = term.substr(0, i);
            skip_ws(term, i);
            static const char* const ops[] = { "==", "!=", "<=", ">=", "<", ">" };
            static const int opv[] = { 0, 1, 3, 5, 2, 4 };
            int op = -1;
            for (int k = 0; k < 6 && op < 0 && !name.empty(); k++)
                if (term.compare(i, strlen(ops[k]), ops[k]) == 0) { op = opv[k]; i += strlen(ops[k]); }
            if (op >= 0) {
                skip_ws(term, i);
                bool neg = i < term.size() && term[i] == '-';
                if (neg) i++;
                std::string d = take_digits(term, i);
                auto v = vars.find(name);
                if (!d.empty() && i == term.size() && v != vars.end()) {
                    int64_t n = digits_value(d);
                    out.push_back(rec(C_VAR, op, v->second, neg ? -n : n));
                    return 0;
                }
            }
        }
        for (int is = 1; is >= 0; is--) {      // "<role> is <Superstar>", then "<role> in <group>"
            size_t k = low.find(is ? " is " : " in ");
            if (k == std::string::npos || k == 0) continue;
            std::string r = strip(term.substr(0, k)), w = strip(term.substr(k + 4));
            auto ro = roles.find(r);
            if (ro == roles.end()) fail(json(term).dump() + ": " + json(r).dump() + " isn't a role (player, partner, a cast role)");
            if (is) out.push_back(rec(C_ROLE_IS, 0, ro->second, star(json(w))));
            else out.push_back(rec(C_ROLE_IN, 0, ro->second, group(w)));
            return 0;
        }
        fail("can't read the condition " + json(term).dump());
    }
    typedef std::pair<std::vector<Bytes>, int> Prog;   // (records, stack depth)
    int64_t cond(const json& expr_j, std::vector<Bytes>& out, bool& prog, bool program = false) {
        if (!expr_j.is_string()) fail("can't read the condition " + repr(expr_j));
        const std::string& expr = expr_j.get_ref<const std::string&>();
        std::vector<CTok> toks = cond_tokens(expr);
        prog = false;
        if (toks.empty()) fail("can't read the condition " + json(expr).dump());
        bool plain = !program;
        for (auto& t : toks) if (t.kind == "or" || t.kind == "not" || t.kind == "(" || t.kind == ")") plain = false;
        if (plain) {
            bool ok = toks.size() % 2 == 1;
            for (size_t k = 0; k < toks.size(); k++) if (toks[k].kind != (k % 2 == 0 ? "t" : "and")) ok = false;
            if (!ok) fail("can't read the condition " + json(expr).dump());
            int64_t mask = 0;
            for (size_t k = 0; k < toks.size(); k += 2) mask |= term(toks[k].text, out);
            return mask;
        }
        size_t pos = 0;
        auto peek = [&]() -> std::string { return pos < toks.size() ? toks[pos].kind : std::string(); };
        std::function<Prog()> unary, conj, disj;
        auto binary = [&](std::function<Prog()>& sub, const char* op, int code) {
            Prog r = sub();
            while (peek() == op) {
                pos++;
                Prog r2 = sub();
                r.first.insert(r.first.end(), r2.first.begin(), r2.first.end());
                r.first.push_back(rec(code));
                r.second = std::max(r.second, r2.second + 1);
            }
            return r;
        };
        unary = [&]() -> Prog {
            std::string k = peek();
            if (k == "not") { pos++; Prog r = unary(); r.first.push_back(rec(C_NOT)); return r; }
            if (k == "(") {
                pos++;
                Prog r = disj();
                if (peek() != ")") fail(json(expr).dump() + ": a ( without its )");
                pos++;
                return r;
            }
            if (k == "t") {
                std::string t = toks[pos++].text;
                std::vector<Bytes> o;
                int64_t m = term(t, o);
                std::vector<Bytes> r;
                if (m) r.push_back(rec(C_GAME, 0, 0, m));
                r.insert(r.end(), o.begin(), o.end());
                size_t n = r.size();
                for (size_t q = 1; q < n; q++) r.push_back(rec(C_AND));
                return { r, (int)std::min<size_t>(n, 2) };
            }
            fail(json(expr).dump() + ": a term missing" + (k.empty() ? std::string(" at the end") : " before " + json(toks[pos].text).dump()));
        };
        conj = [&]() { return binary(unary, "and", C_AND); };
        disj = [&]() { return binary(conj, "or", C_OR); };
        Prog r = disj();
        if (pos != toks.size()) fail(json(expr).dump() + ": " + json(toks[pos].text).dump() + " out of place");
        if (r.second > COND_DEPTH || r.first.size() > 255) fail(json(expr).dump() + ": too long");
        out.insert(out.end(), r.first.begin(), r.first.end());
        prog = true;
        return 0;
    }

    std::vector<Bytes> setops(const json& d) {
        if (!d.is_object()) fail("set: " + repr(d) + " isn't a dict");
        std::vector<Bytes> out;
        for (auto it = d.begin(); it != d.end(); ++it) {
            const std::string& k = it.key();
            const json& v = it.value();
            auto r = roles.find(k);
            if (r != roles.end()) {      // a role takes another's Superstar ("rival": "partner") or a named one
                auto rv = v.is_string() ? roles.find(v.get<std::string>()) : roles.end();
                if (rv != roles.end()) out.push_back(Out().B(S_ROLE_COPY).B(r->second).h(rv->second).b);
                else out.push_back(Out().B(S_ROLE_SET).B(r->second).h(who(v)).b);
                continue;
            }
            auto var = vars.find(k);
            if (var == vars.end()) fail("unknown variable " + json(k).dump());
            if (v.is_string() && (v.get_ref<const std::string&>().empty() || v.get_ref<const std::string&>()[0] == '+' ||
                                  v.get_ref<const std::string&>()[0] == '-'))
                out.push_back(Out().B(S_ADD).B(var->second).h(py_int(v)).b);
            else out.push_back(Out().B(S_SET).B(var->second).h(py_int(v)).b);
        }
        return out;
    }

    Bytes node(const std::string& n, const json& d, std::map<std::string, int64_t>& idx) {   // a node -> its 18 bytes
            if (!d.is_object()) fail("isn't a node (a dict)");
            int64_t title = text(get(d, "chapter", ""));
            json reqtext_j = get(d, "requirement", "");
            if (!reqtext_j.is_string()) fail("requirement " + repr(reqtext_j) + " isn't a string");
            fit(reqtext_j, "requirement");
            std::vector<std::string> also = { reqtext_j.get<std::string>() };
            int64_t scene;
            if (d.contains("scene")) scene = scene3d(get(d, "pages", json::array()), d.at("scene"), &also);
            else {
                if (has_names(also[0]) && !truthy(get(d, "pages", nullptr)))
                    fail("a requirement that names Superstars needs pages or a scene before the match (the names come from them)");
                scene = narration(get(d, "pages", json::array()), &also);
            }
            const std::string& reqtext = also[0];
            if (!d.contains("match")) fail("no match");
            const json& m = d.at("match");
            if (!m.is_object()) fail("match " + repr(m) + " isn't a dict");
            json type_j = get(m, "type", "single");
            std::vector<json> tslots;
            if (m.contains("teams")) type_j = teams_of(m, tslots);
            if (!type_j.is_string() || !TYPES.count(type_j.get<std::string>())) fail("match type " + repr(type_j));
            const std::string tname = type_j.get<std::string>();
            int typ = TYPES.at(tname).first;
            size_t nslots = (size_t)TYPES.at(tname).second;
            std::vector<json> slots = m.contains("teams") ? tslots : py_iter(get(m, "slots", json::array({ "player", "-" })));
            json runins = get(m, "runins", json::array());
            std::map<size_t, int64_t> rslot;      // (slot -> its part's low byte: when he comes; storyc.py)
            if (truthy(runins)) {
                // singles: one a side (type 14: slot 2 the player's man, slot 3 the opponents'); handicap: one (type 18)
                bool ok = runins.is_array();
                if (ok) for (const json& r : runins) ok = ok && r.is_object() && r.contains("who");
                if (!ok) fail("runins: a list of {\"who\": ...}");
                if (typ == 0 && runins.size() <= 2) {
                    typ = TYPES.at("single_runin").first; nslots = (size_t)TYPES.at("single_runin").second;
                    slots.resize(std::min<size_t>(slots.size(), 2));
                } else if (typ == 3 && runins.size() == 1) {
                    typ = TYPES.at("handicap_runin").first; nslots = (size_t)TYPES.at("handicap_runin").second;
                    slots.resize(std::min<size_t>(slots.size(), 3));
                } else fail("run-ins: two in a singles match, one in a handicap match");
                std::map<size_t, json> who_at;
                for (const json& r : runins) {
                    json side = get(r, "helps", "opponents");
                    if (!side.is_string() || !RUNIN.count(side.get<std::string>())) fail("run-in helps " + repr(side) + ": player or opponents");
                    if (typ == 18 && side != "opponents") fail("a handicap match's run-in helps the opponents");
                    size_t i = side == "opponents" ? 3 : 2;
                    if (rslot.count(i)) fail("run-ins: one for each side");
                    int64_t at = RUNIN.at(side.get<std::string>());
                    if (r.contains("at")) {
                        const json& t = r.at("at");
                        int64_t sec = is_int(t) ? py_int(t) : clock_of(t);
                        auto c = RUNIN_AT.find(sec);
                        if (c == RUNIN_AT.end()) fail("run-in at " + repr(t) + ": one of 0:15, 0:30, 0:35, 0:40, 0:45, 1:00, 1:10, 1:30, 2:00, 3:00");
                        at = c->second;
                    }
                    rslot[i] = at;
                    who_at[i] = (r.contains("attire") || r.contains("costume")) ? r : r.at("who");
                }
                for (size_t i = slots.size(); i < nslots; i++) slots.push_back(who_at.count(i) ? who_at[i] : json("-"));
            }
            const bool is_wide_type = (tname == "3v3" || tname == "6man" || tname == "4v4" || tname == "8man" ||
                                       tname == "survivor" || tname == "survivor_3v3" || tname == "survivor_4v4" ||
                                       tname == "survivor_5v5" || tname == "lumberjack" || tname == "battle_royal" ||
                                       tname == "rumble" || tname == "multiman");
            if (!is_wide_type && slots.size() != nslots && typ != 9)
                fail("a " + repr(get(m, "type", nullptr)) + " match takes " + std::to_string(nslots));
            if (is_wide_type && (slots.size() < 2 || slots.size() > 32))
                fail("a " + tname + " match takes 2 to 32 Superstars");
            // a slot: a role / Superstar, or a list of them (the engine takes the first that can be in the match)
            auto cands = [&](const json& w) {
                std::vector<int64_t> cs;
                if (w.is_array()) { for (const json& x : w) if (int64_t c = who(x)) cs.push_back(c); }
                else if (int64_t c = who(w)) cs.push_back(c);
                return cs;
            };
            int64_t p0 = -1;
            std::vector<uint16_t> ext_slot_codes;
            std::vector<uint8_t> ext_slot_costumes;
            std::vector<int8_t> ext_slot_controls;
            bool has_custom_control = false;
            bool has_custom_costume = false;
            for (size_t i = 0; i < slots.size(); i++) {
                int64_t extra = rslot.count(i) ? rslot[i] : 0;
                const int8_t ctrl = extract_control_obj(slots[i]);
                if (ctrl >= 0) has_custom_control = true;
                bool has_att = false;
                uint8_t explicit_att = 0xFFu;
                if (slots[i].is_object()) {
                    const uint8_t a = extract_attire_obj(slots[i], has_att);
                    if (has_att) { explicit_att = a; has_custom_costume = true; }
                } else if (slots[i].is_string()) {
                    uint8_t a = 0u;
                    split_attire_str(slots[i].get_ref<const std::string&>(), a, has_att);
                    if (has_att) { explicit_att = a; has_custom_costume = true; }
                }
                std::vector<int64_t> cs = cands(slots[i]);
                if (cs.size() > 5) fail("5 candidates a slot at most");
                ext_slot_codes.push_back(cs.empty() ? 0u : static_cast<uint16_t>(cs[0]));
                ext_slot_costumes.push_back(explicit_att);
                ext_slot_controls.push_back(ctrl);
                int64_t k = part(cs, extra);
                if (p0 < 0) p0 = k;
            }
            if (p0 < 0) fail("no slots");
            // Optional node.show_opening validation & metadata capture
            bool has_show_open = false;
            bool show_open_before_scene = true;
            std::string show_open_name, show_open_sub, show_open_theme;
            bool show_open_ppv = false;
            if (d.contains("show_opening")) {
                const json& so = d.at("show_opening");
                if (so.is_boolean()) {
                    has_show_open = so.get<bool>();
                } else if (so.is_object()) {
                    has_show_open = get(so, "enabled", true).is_boolean() ? get(so, "enabled", true).get<bool>() : true;
                    if (so.contains("when")) {
                        const json& wj = so.at("when");
                        if (!wj.is_string()) fail("show_opening.when " + repr(wj) + ": \"scene\" or \"match\"");
                        const std::string ws = py_lower(strip(wj.get<std::string>()));
                        if (ws == "scene" || ws == "start" || ws == "night") show_open_before_scene = true;
                        else if (ws == "match" || ws == "entrances") show_open_before_scene = false;
                        else fail("show_opening.when " + repr(wj) + ": \"scene\" or \"match\"");
                    }
                    if (so.contains("show_name") && so.at("show_name").is_string()) show_open_name = so.at("show_name").get<std::string>();
                    if (so.contains("subtitle") && so.at("subtitle").is_string()) show_open_sub = so.at("subtitle").get<std::string>();
                    if (so.contains("theme") && so.at("theme").is_string()) show_open_theme = py_lower(so.at("theme").get<std::string>());
                    if (so.contains("ppv") && so.at("ppv").is_boolean()) show_open_ppv = so.at("ppv").get<bool>();
                } else {
                    fail("show_opening " + repr(so) + ": must be true/false or an object");
                }
            }
#ifndef ARCADE_STORIES_TEST
            if (is_wide_type || m.contains("commit_title") || m.contains("lumberjacks") ||
                m.contains("rumble_order") || m.contains("player_entry") || m.contains("entrants") ||
                m.contains("in_ring") || m.contains("interval") || slots.size() > 4 ||
                has_custom_control || has_custom_costume || has_show_open) {
                nm::state::StoryNodeMatchExt mex;
                mex.node_id = static_cast<uint16_t>(idx[n]);
                mex.match_kind = tname;
                if (tname == "3v3" || tname == "6man" || tname == "survivor_3v3") mex.team_size = 3;
                else if (tname == "4v4" || tname == "8man" || tname == "survivor" || tname == "survivor_4v4") mex.team_size = 4;
                else if (tname == "survivor_5v5") mex.team_size = 5;
                mex.elimination = (tname.rfind("survivor", 0) == 0 || tname == "battle_royal" || tname == "rumble");
                if (m.contains("elimination") && m.at("elimination").is_boolean()) {
                    mex.elimination = m.at("elimination").get<bool>();
                }
                if (tname == "lumberjack") {
                    const int def_lj = std::max<int>(2, static_cast<int>(ext_slot_codes.size()) > 2 ? static_cast<int>(ext_slot_codes.size()) - 2 : 8);
                    mex.lumberjack_count = m.contains("lumberjacks") ? (int)num(m.at("lumberjacks"), 2, 28, "lumberjacks") : std::min(def_lj, 28);
                }
                if (tname == "rumble" || tname == "battle_royal") {
                    mex.rumble_order = "fixed";
                    if (m.contains("rumble_order")) {
                        const json& ro = m.at("rumble_order");
                        if (!ro.is_string()) fail("rumble_order " + repr(ro) + ": \"fixed\" or \"random\"");
                        const std::string ros = py_lower(strip(ro.get<std::string>()));
                        if (ros != "fixed" && ros != "random") fail("rumble_order " + repr(ro) + ": \"fixed\" or \"random\"");
                        mex.rumble_order = ros;
                    }
                    const int def_ent = std::max<int>(4, static_cast<int>(ext_slot_codes.size()));
                    mex.rumble_entrants = m.contains("entrants") ? (int)num(m.at("entrants"), 4, 30, "entrants") : std::min(def_ent, 30);
                    if (m.contains("player_entry")) {
                        mex.player_entry = (int)num(m.at("player_entry"), 1, mex.rumble_entrants, "player_entry");
                    }
                    mex.rumble_in_ring = m.contains("in_ring") ? (int)num(m.at("in_ring"), 4, std::min(mex.rumble_entrants, 30), "in_ring") : 4;
                    mex.rumble_interval = m.contains("interval") ? (int)num(m.at("interval"), 5, 120, "interval") : 30;
                }
                if (m.contains("commit_title")) {
                    const json& ct = m.at("commit_title");
                    if (ct.is_string()) mex.commit_title_id = py_lower(ct.get<std::string>());
                    else if (ct.is_boolean() && ct.get<bool>() && m.contains("title") && m.at("title").is_string())
                        mex.commit_title_id = py_lower(m.at("title").get<std::string>());
                }
                mex.has_show_opening = has_show_open;
                mex.show_opening_before_scene = show_open_before_scene;
                mex.show_opening_name = show_open_name;
                mex.show_opening_subtitle = show_open_sub;
                mex.show_opening_theme = show_open_theme;
                mex.show_opening_ppv = show_open_ppv;
                mex.extra_slots = std::move(ext_slot_codes);
                mex.extra_costumes = std::move(ext_slot_costumes);
                mex.slot_controls = std::move(ext_slot_controls);
                match_ext[mex.node_id] = std::move(mex);
            }
#endif
            {
                int k = 0;
                json sj = get(m, "script", json::array());
                if (!sj.is_array()) fail("script: must be a list of triggers");
                for (const json& tr : py_iter(sj)) {
                    k++;
                    try { trigger(tr, idx[n], typ, rslot); }
                    catch (const StoryError& e) { fail("script " + std::to_string(k) + ": " + e.what()); }
                }
            }
            int64_t req = text(reqtext);
            int64_t b0 = (int64_t)branches.size();
            int bi = 0;
            for (const json& b : py_iter(get(d, "branches", json::array()))) {
                bi++;
                try { branch(b, idx); }
                catch (const StoryError& e) { fail("branch " + std::to_string(bi) + ": " + e.what()); }
            }
            if ((int64_t)branches.size() == b0 || branches.back()[0] || branches.back()[1] || branches.back()[2] ||
                branches.back()[3] || branches.back()[6])
                branches.push_back(Out().I(0).H(0).B(0).B(0).h(0).H(0xFFFF).H(0).H(0).B(0).B(0).x(2).b);  // (the default: the end)
            std::map<std::string, json> nd = { {"a", 0x50}, {"b", 0x02}, {"c", 0x00}, {"e", 0x0F}, {"f", 0x00}, {"flags", 0x0008} };
            if (d.contains("retries")) nd["f"] = (strict_int(nd["f"]) & 0xF0) | (py_int(d.at("retries")) & 0xF);
            // the rules (node +E): the type's own unless named
            auto rl = RULES.find(tname);
            if (m.contains("rules")) {
                const json& rj = m.at("rules");
                std::string rn = py_lower(rj.is_string() ? rj.get<std::string>() : repr(rj));
                int e = -1;
                if (rl != RULES.end()) for (auto& kv : rl->second) if (kv.first == rn) { e = kv.second; break; }
                if (e < 0) fail("rules " + repr(rj) + " (not one for " + tname + ")");
                nd["e"] = e;
            } else if (rl != RULES.end()) nd["e"] = rl->second[0].second;
            // a title on the line (node +C: the belt + 1)
            if (m.contains("title")) {
                const json& tj = m.at("title");
                std::string tb = py_lower(tj.is_string() ? tj.get<std::string>() : repr(tj));
                if (!BELTS.count(tb)) fail("title " + repr(tj) + ": a championship");
                nd["c"] = (strict_int(nd["c"]) & 0xF0) | (BELTS.at(tb) + 1);
            }
            // a match backstage (node +A bits 4-7)
            if (m.contains("location")) {
                const json& lj = m.at("location");
                std::string ln = py_lower(lj.is_string() ? lj.get<std::string>() : repr(lj));
                if (!LOCATIONS.count(ln)) fail("location " + repr(lj) + ": ring, pool hall, parking lot or boiler room");
                nd["a"] = (strict_int(nd["a"]) & 0x0F) | LOCATIONS.at(ln);
            }
            if (m.contains("arena")) {
                const json& aj = m.at("arena");
                if (!aj.is_string()) fail("arena " + repr(aj) + " must be a string");
                std::string an = strip(aj.get<std::string>());
                for (char& ch : an) if (ch >= 'A' && ch <= 'Z') ch = (char)(ch - 'A' + 'a');
                const std::string asid = sid_key(an);
                int ai = -1;
                for (int k = 0; k < 10; k++) {
                    if (an == ARENAS[k] || asid == sid_key(ARENAS[k])) { ai = k; break; }
                }
                // Check installed arcade/folder arenas by canonical string ID or display name.
                auto xa = R.find("@ARENA_SID:" + asid);
                if (xa == R.end()) xa = R.find("@ARENA:" + py_upper(an));
                auto xb = R.find("@ARENA_BASE");
                if (ai < 0 && xa != R.end()) {
                    if (xa->second >= 0 && xa->second < 10) {
                        ai = (int)xa->second;
                    } else {
                        xarena.push_back({ idx[n], xa->second });
#ifndef ARCADE_STORIES_TEST
                        const int32_t base_v = arcade_choice_venue_native(static_cast<int32_t>(xa->second));
                        ai = (base_v >= 0 && base_v < 10) ? static_cast<int>(base_v) : ((xb != R.end()) ? (int)xb->second : 7);
#else
                        ai = (xb != R.end()) ? (int)xb->second : 7;
#endif
                    }
                }
                if (ai < 0) {
                    fail("arena " + repr(aj) + " was not found among installed arenas; check the Arena Catalog or install the required arena pack");
                }
                nd["a"] = (strict_int(nd["a"]) & 0xF0) | ai;
            }
            json raw = get(d, "raw", json::object());
            if (raw.is_object()) {
                for (auto it = raw.begin(); it != raw.end(); ++it) nd[it.key()] = it.value();
            } else if (raw.is_array()) {      // (dict.update() takes pairs too)
                for (const json& pr : raw) {
                    std::vector<json> kv = py_iter(pr);
                    if (kv.size() != 2) fail("raw " + repr(raw));
                    if (kv[0].is_string()) nd[kv[0].get<std::string>()] = kv[1];
                }
            } else fail("raw " + repr(raw) + " isn't a dict");
            return Out().H(title).H(scene).H(req).H(p0).H(b0).B(strict_int(nd["a"])).B(strict_int(nd["b"]))
                        .B(strict_int(nd["c"])).B(typ).B(strict_int(nd["e"])).B(strict_int(nd["f"]))
                        .H(strict_int(nd["flags"])).b;
    }

    // a match's trigger (storyc.py trigger): -> X_MSCRIPT (u16 node, u8 when, u8 its role, u16 its number, u8 do, u8 a1..a3)
    void trigger(const json& tr, int64_t node, int typ, std::map<size_t, int64_t>& rslot) {
        if (!tr.is_object() || !tr.contains("when") || !tr.contains("do")) fail(repr(tr) + ": {\"when\": ..., \"do\": ...}");
        const json& wj = tr.at("when");
        if (!wj.is_string()) fail("when " + repr(wj));
        std::string w1;                       // " ".join(w.split())
        {
            const std::string& w = wj.get_ref<const std::string&>();
            size_t i = 0;
            while (i < w.size()) {
                while (i < w.size() && is_ws(w[i])) i++;
                size_t j = i;
                while (j < w.size() && !is_ws(w[j])) j++;
                if (j > i) w1 += (w1.empty() ? "" : " ") + w.substr(i, j - i);
                i = j;
            }
        }
        std::string low = py_lower(w1);
        auto role = [&](const json& x) -> int64_t {
            json y = x.is_string() ? json(strip(x.get<std::string>())) : x;
            if (!y.is_string() || !roles.count(y.get<std::string>())) fail(repr(y) + ": a role (player, a cast role) in this match");
            return roles.at(y.get<std::string>());
        };
        auto ends = [&](const char* e) { size_t n = strlen(e); return low.size() >= n && low.compare(low.size() - n, n, e) == 0; };
        int64_t ck = 0, cr = 0, cv = 0;
        if (low.rfind("time ", 0) == 0) { ck = 1; cv = clock_of(json(low.substr(5))); }
        else if (low.rfind("health ", 0) == 0) {
            // health (.+?) ?< ?(\d+)%?$
            size_t lt = w1.rfind('<');
            bool ok = lt != std::string::npos && lt > 7;
            std::string who, num;
            if (ok) {
                who = w1.substr(7, lt - 7);
                if (!who.empty() && who.back() == ' ') who.pop_back();
                size_t i = lt + 1;
                if (i < w1.size() && w1[i] == ' ') i++;
                size_t a = i;
                while (i < w1.size() && w1[i] >= '0' && w1[i] <= '9') i++;
                num = w1.substr(a, i - a);
                if (i < w1.size() && w1[i] == '%') i++;
                ok = !who.empty() && !num.empty() && i == w1.size() && who.find('<') == std::string::npos;
            }
            int64_t pct = ok ? digits_value(num) : 0;
            if (!ok || pct < 1 || pct > 99) fail("when " + repr(wj) + ": \"health <role> < 30%\"");
            ck = 2; cr = role(json(who)); cv = pct;
        }
        else if (ends(" outside")) { ck = 3; cr = role(json(w1.substr(0, w1.size() - 8))); }
        else if (ends(" in a hold")) { ck = 4; cr = role(json(w1.substr(0, w1.size() - 10))); }
        else if (low.rfind("finisher by ", 0) == 0) { ck = 5; cr = role(json(w1.substr(12))); }
        else fail("when " + repr(wj) + ": time M:SS, health <role> < N%, <role> outside, <role> in a hold, finisher by <role>");
        const json& d = tr.at("do");
        int64_t ak = 0, a1 = 0, a2 = 0, a3 = 0;
        if (d == "end") {
            a1 = role(get(tr, "winner", nullptr));
            if (tr.contains("loser")) a2 = role(tr.at("loser"));
            else if (typ == 0 || typ == 4 || typ == 5 || typ == 14 || typ == 17) a2 = 0xFF;   // (one on one: the other man)
            else fail("end: \"loser\" (this match has more than two)");
            json h = get(tr, "how", "pinfall");
            auto e = h.is_string() ? END_HOW.find(h.get<std::string>()) : END_HOW.end();
            if (e == END_HOW.end()) fail("end: how " + repr(h) + " (pinfall, pin, submission, tko, dq, countout, count-out, count out, ladder, escape)");
            ak = 1; a3 = e->second;
        } else if (d == "runin") {
            json side = get(tr, "side", rslot.count(3) ? "opponents" : "player");
            if (!side.is_string() || !RUNIN.count(side.get<std::string>()) || !rslot.count(side == "opponents" ? 3 : 2))
                fail("runin: the match's run-in for " + repr(side) + " (\"runins\")");
            ak = 2; a1 = side == "opponents" ? 1 : 0;
        } else if (d == "no dq") ak = 3;
        else if (d == "no countout") ak = 4;
        else fail("do " + repr(d) + ": end, runin, no dq or no countout");
        ext[X_MSCRIPT].push_back(Out().H(node).B(ck).B(cr).H(cv).B(ak).B(a1).B(a2).B(a3).H(0).b);
    }

    void branch(const json& b, std::map<std::string, int64_t>& idx) {
        if (!b.is_object()) fail(repr(b) + " isn't a branch (a dict)");
        int64_t mask = 0;
        std::vector<Bytes> cs;
        bool prog = false;
        if (b.contains("if")) mask = cond(b.at("if"), cs, prog);
        std::vector<Bytes> ss = setops(get(b, "set", json::object()));
        json nxt_j = get(b, "next", "end");
        int64_t nxt;
        if (nxt_j == "end") nxt = 0xFFFF;
        else if (nxt_j == "gameover") nxt = 0;
        else if (nxt_j.is_string() && idx.count(nxt_j.get<std::string>())) nxt = idx[nxt_j.get<std::string>()];
        else fail("a branch goes to " + repr(nxt_j) + ", which isn't a node");
        int64_t after = b.contains("scene") ? scene3d(get(b, "pages", json::array()), b.at("scene"))
                                            : narration(get(b, "pages", json::array()));
        int64_t money = py_int(get(b, "money", 0));
        branches.push_back(Out().I(mask).H((int64_t)conds.size()).B((int64_t)cs.size()).B(0).h(money).H(nxt)
                                .H(after).H((int64_t)sets.size()).B((int64_t)ss.size()).B(prog ? 1 : 0).x(2).b);
        conds.insert(conds.end(), cs.begin(), cs.end());
        sets.insert(sets.end(), ss.begin(), ss.end());
    }

    // the voices the story's tokens use: for each field used, every Superstar's (ID order; 0 the default)
    void voice_tables() {
        for (int f : voice_used)
            for (auto& v : R.voices) {
                auto it = v.second.find(f);
                if (it == v.second.end() || it->second.empty()) continue;
                int64_t first = (int64_t)strings.size();
                for (const std::string& t : it->second) strings.push_back(t);
                ext[X_VOICE].push_back(Out().H(v.first).B(f).B((int64_t)it->second.size()).H(first).H(0).b);
            }
    }

    std::vector<Bytes> built_nodes;
    std::vector<uint16_t> built_chapters;
    std::vector<std::string> built_strings;
    uint16_t built_start = 1;

    Bytes build(int belt) {
        const json& nodes_j = st.at("nodes");
        std::vector<std::string> order;
        for (auto it = nodes_j.begin(); it != nodes_j.end(); ++it) order.push_back(it.key());
        std::map<std::string, int64_t> idx;
        for (size_t i = 0; i < order.size(); i++) idx[order[i]] = (int64_t)i + 1;   // node indexes from 1, in the file's order
        // chapters: a run of nodes with the same chapter title (unbounded in native runtime; legacy v1 header keeps first 11)
        std::vector<int64_t> ch_first;
        json last = nullptr;
        for (const std::string& n : order) {
            json t = get(nodes_j.at(n), "chapter", last);
            if (t != last) { ch_first.push_back(idx[n]); last = t; }
        }
        std::vector<Bytes> nodes;
        for (const std::string& n : order) {
            try { nodes.push_back(node(n, nodes_j.at(n), idx)); }
            catch (const StoryError& e) { fail("node " + json(n).dump() + ": " + e.what()); }
        }
        voice_tables();
        if (order.empty()) fail("no nodes");
        json start_j = get(st, "start", order[0]);
        if (!start_j.is_string() || !idx.count(start_j.get<std::string>())) fail("start " + repr(start_j) + " isn't a node");
        int64_t start = idx[start_j.get<std::string>()];
        built_nodes = nodes;
        built_start = static_cast<uint16_t>(start);
        built_chapters.clear();
        for (int64_t cf : ch_first) built_chapters.push_back(static_cast<uint16_t>(cf));
        built_strings.clear();
        built_strings.reserve(strings.size());
        for (const std::string& t : strings) built_strings.push_back(latin1(t));
        std::vector<int64_t> chapters = { start, start };
        for (size_t k = 0; k < ch_first.size() && k < 11; k++) chapters.push_back(ch_first[k]);
        while (chapters.size() < 14) chapters.push_back((int64_t)order.size() + 1);
        Out out;
        out.I(MAGIC).H(1).H(belt).H(start).H((int64_t)nodes.size()).H((int64_t)parts.size()).H((int64_t)scenes.size())
           .H((int64_t)cmds.size()).H((int64_t)branches.size()).H((int64_t)conds.size()).H((int64_t)sets.size())
           .H((int64_t)strings.size()).H((int64_t)var_init.size());
        for (size_t k = 0; k < 14; k++) out.H(chapters[k]);
        int64_t nsecs = 0;
        for (auto& kv : ext) if (!kv.second.empty()) nsecs++;
        out.H((int64_t)xarena.size()).H(nsecs).x(4);   // (+0x38: the arena list's length; +0x3A the extension sections')
        auto put = [&](const std::vector<Bytes>& chunks) {
            for (const Bytes& c : chunks) out.b.insert(out.b.end(), c.begin(), c.end());
            while (out.b.size() % 4) out.b.push_back(0);
        };
        put(nodes); put(parts); put(scenes); put(cmds); put(branches); put(conds); put(sets);
        std::vector<Bytes> vi;
        for (int64_t v : var_init) vi.push_back(Out().i(v).b);
        put(vi);
        for (size_t k = 0; k < 8; k++) out.H(k < role_init.size() ? role_init[k] : 0);
        for (auto& xa : xarena) out.H(xa.first).H(xa.second);
        for (auto& kv : ext) {               // (the extension sections: kind, count, records)
            if (kv.second.empty()) continue;
            out.H(kv.first).H((int64_t)kv.second.size());
            for (const Bytes& r : kv.second) out.b.insert(out.b.end(), r.begin(), r.end());
        }
        std::string blob;
        for (const std::string& t : built_strings) {
            const int64_t off = blob.size() <= 0xFFFF ? (int64_t)blob.size() : 0xFFFF;
            out.H(off);
            blob += t;
            blob += '\0';
        }
        out.b.insert(out.b.end(), blob.begin(), blob.end());
        while (out.b.size() % 4) out.b.push_back(0);
        return out.b;
    }
};

// storyc.py's check(): -> the championship (BELTS)
static int check(const json& st) {
    if (!st.is_object()) fail("not a story (a JSON object)");
    if (!st.contains("nodes")) fail("no \"nodes\"");
    json ch = get(st, "championship", "world");
    std::string names;
    for (auto& b : BELTS) names += (names.empty() ? "" : ", ") + b.first;
    if (!ch.is_string() || !BELTS.count(py_lower(ch.get<std::string>())))
        fail("championship " + repr(ch) + ": one of " + names);
    int belt = BELTS.at(py_lower(ch.get<std::string>()));
    const json& nodes = st.at("nodes");
    if (!nodes.is_object()) fail("\"nodes\" isn't a dict");
    for (auto it = nodes.begin(); it != nodes.end(); ++it) {
        const json& d = it.value();
        if (!d.is_object() || !d.contains("match")) fail("node " + json(it.key()).dump() + " has no match");
        for (const json& b : py_iter(get(d, "branches", json::array()))) {
            json nx = get(b, "next", "end");
            if (nx != "end" && nx != "gameover" && !(nx.is_string() && nodes.contains(nx.get<std::string>())))
                fail("node " + json(it.key()).dump() + ": a branch goes to " + repr(nx) + ", which isn't a node");
        }
    }
    json menu = get(st, "menu", "Custom Story");
    if (!menu.is_string()) fail("menu " + repr(menu) + " isn't a string");
    if (utf8_decode(menu.get<std::string>()).size() > 24) fail("menu " + repr(menu) + ": 24 letters at most");
    return belt;
}

struct Story {
    std::string file, stem, title, menu;
    int belt = 0;                         // (7: a story that doesn't compile -- on the list as "ERROR: <file>", its reason)
    uint16_t start_node = 1;
    Bytes pack;
    std::vector<Bytes> nodes, parts, scenes, cmds;
    std::vector<uint16_t> chapters;
    std::vector<std::string> strings;
    std::vector<std::pair<uint16_t, uint16_t>> xarena;
    std::vector<std::string> var_names;
    std::vector<int64_t> var_init;
    std::vector<uint16_t> role_init;
    std::vector<uint8_t> role_costume_init;
    std::unordered_map<std::string, uint16_t> sub_map;
    std::vector<std::string> warnings;
#ifndef ARCADE_STORIES_TEST
    std::unordered_map<uint16_t, nm::state::StoryNodeMatchExt> match_ext;
#endif
    std::string error;
    std::vector<std::string> standins;    // (2026-11-13, removal: the removed men it names -- stand-ins play them, mod story.c)
};

// a story file -> its pack (false: err says why)
bool compile_file(const std::filesystem::path& path, const Roster& roster, Story& out, std::string& err) {
    try {
        std::ifstream in(path, std::ios::binary);
        if (!in) fail("can't read it");
        std::stringstream ss;
        ss << in.rdbuf();
        json st;
        try { st = json::parse(ss.str()); }
        catch (const json::exception& e) { fail(std::string("JSON: ") + e.what()); }
        int belt = check(st);
        Pack p(st, roster);
        out.pack = p.build(belt);
        out.belt = belt;
        out.start_node = p.built_start;
        out.nodes = std::move(p.built_nodes);
        out.parts = std::move(p.parts);
        out.scenes = std::move(p.scenes);
        out.cmds = std::move(p.cmds);
        out.chapters = std::move(p.built_chapters);
        out.strings = std::move(p.built_strings);
        out.xarena.clear();
        for (const auto& xa : p.xarena) out.xarena.push_back({ static_cast<uint16_t>(xa.first), static_cast<uint16_t>(xa.second) });
        out.var_names = std::move(p.var_names);
        out.var_init = std::move(p.var_init);
        out.role_init.clear();
        for (int64_t r : p.role_init) out.role_init.push_back(static_cast<uint16_t>(r));
        out.role_costume_init = std::move(p.role_costume_init);
        out.sub_map.clear();
        for (const auto& kv : p.sub_map) out.sub_map[kv.first] = static_cast<uint16_t>(kv.second);
        out.warnings = std::move(p.warnings);
#ifndef ARCADE_STORIES_TEST
        out.match_ext = std::move(p.match_ext);
#endif
        out.file = std::string(reinterpret_cast<const char*>(path.filename().u8string().c_str()));
        out.stem = std::string(reinterpret_cast<const char*>(path.stem().u8string().c_str()));
        json title = get(st, "title", "");
        out.title = title.is_string() ? title.get<std::string>() : title.dump();
        out.menu = get(st, "menu", "Custom Story").get<std::string>();
        out.standins = p.standins;       // (2026-11-13, removal: said in the log by the caller; the story plays with stand-ins)
        return true;
    } catch (const StoryError& e) {
        err = e.what();
    } catch (const std::exception& e) {
        err = e.what();
    }
    return false;
}

// _voices.json (storyc.py voices(): the same leniency -- what isn't right is left out; a file that isn't JSON: none)
static void load_voices(const std::filesystem::path& path, Roster& r) {
    try {
        std::ifstream in(path, std::ios::binary);
        if (!in) return;
        std::stringstream ss;
        ss << in.rdbuf();
        json j = json::parse(ss.str());
        if (!j.is_object()) return;
        for (auto it = j.begin(); it != j.end(); ++it) {
            const json& d = it.value();
            if (!d.is_object()) continue;
            int64_t vid = 0;
            if (it.key() != "default") {
                auto i = d.find("id");
                if (i == d.end() || !i->is_string()) continue;
                const std::string& s = i->get_ref<const std::string&>();
                if (s.size() < 3 || s.size() > 6 || s[0] != '0' || s[1] != 'x') continue;
                bool ok = true;
                for (size_t k = 2; k < s.size(); k++) ok = ok && isxdigit((uint8_t)s[k]);
                if (!ok) continue;
                vid = strtol(s.c_str() + 2, nullptr, 16);
                if (!(vid > 0 && vid < 0x1000)) continue;
            }
            std::map<int, std::vector<std::string>> f;
            for (auto& kv : VOICE_KEYS) {
                auto x = d.find(kv.first);
                std::vector<std::string> v;
                if (x != d.end()) {
                    if (x->is_string()) v.push_back(x->get<std::string>());
                    else if (x->is_array()) for (const json& e : *x) if (e.is_string()) v.push_back(e.get<std::string>());
                }
                if (v.size() > 15) v.resize(15);
                if (!v.empty()) f[kv.second] = v;
            }
            r.voices[vid] = f;
        }
    } catch (const std::exception&) { r.voices.clear(); }
}

// Loads the roster stories are checked against: stories\_roster.json, then
// the wrestlers and arenas that come from folders, so they can be named in
// stories too. A name already on the roster keeps the Superstar it had. err
// says why a roster couldn't be loaded.
Roster load_roster(const std::filesystem::path& path, std::string& err) {
    Roster r;
    std::set<int64_t> seen_ordered;
    try {
        std::ifstream in(path, std::ios::binary);
        if (!in) { err = "can't read it"; return r; }
        std::stringstream ss;
        ss << in.rdbuf();
        json j = json::parse(ss.str());
        for (auto it = j.begin(); it != j.end(); ++it) {
            if (it.value().is_number_integer()) {
                const int64_t val = it.value().get<int64_t>();
                r[it.key()] = val;
                if (it.key().rfind("@ID:", 0) == 0 && val > 0 && val < 0x1000) {
                    r.valid_ids.insert(val);
                    if (seen_ordered.insert(val).second) {
                        r.ordered_roster.push_back({ it.key().substr(4), val });
                    }
                }
            }
            else if (it.key().rfind("@GROUP:", 0) == 0 && it.value().is_array()) {   // (a group: its IDs in order)
                std::vector<int64_t>& g = r.groups[it.key().substr(7)];
                for (const json& x : it.value()) if (x.is_number_integer()) g.push_back(x.get<int64_t>());
            }
        }
    } catch (const std::exception& e) {
        err = e.what();
    }
    load_voices(path.parent_path() / "_voices.json", r);
    // Wrestlers from folders can be named too, in stories and select_pages.json, by their name or short name in capitals.
#ifndef ARCADE_STORIES_TEST     // (Built alone to check it against the Python compiler, there are no folder wrestlers.)
    // (2026-11-09: a name already on the roster keeps its Superstar, so a folder wrestler named like another, or two folders
    //  alike, don't take a name from the one a story meant. Every one has his string ID too: "@ID:<id>", the folder's.)
    static bool logged_name_dups = false;
    arcade_wrestlers_each_name([&](const std::string& name, int id) {
        auto [it, fresh] = r.emplace(name, id);
        if (!fresh && it->second != id && !logged_name_dups) {
            fprintf(stderr, "[stories] the name %s stays with 0x%04X; 0x%04X is named by his ID\n", name.c_str(), (int)it->second, id);
        }
    });
    logged_name_dups = true;
    arcade_wrestlers_each_id([&](const std::string& sid, int id) {
        r["@ID:" + sid] = id;
        if (id > 0 && id < 0x1000) {
            r.valid_ids.insert(id);
            if (seen_ordered.insert(id).second) r.ordered_roster.push_back({ sid, id });
        }
    });
    arcade_wrestlers_each_removed([&](const std::string& sid, int id) { r.removed[id] = sid; });   // (2026-11-13, removal)
    // Filter out removed wrestlers from ordered_roster so stand-ins always point to active installed wrestlers.
    if (!r.removed.empty()) {
        r.ordered_roster.erase(
            std::remove_if(r.ordered_roster.begin(), r.ordered_roster.end(),
                           [&](const auto& kv) { return r.removed.count(kv.second) != 0; }),
            r.ordered_roster.end());
    }
    // New feature (Ultimate No Mercy) -- storyprompt, 2026-11-27: a wrestler folder's "voice" -- each field it gives is his, over
    // _voices.json's (the AI story prompt lists him with the same words: arcade_storyprompt.cpp); what it doesn't give stays
    // _voices.json's, else the default's
    arcade_wrestlers_each_voice([&](int id, const nlohmann::json& v) {
        for (auto& [field, lines] : arcade_folder_voice(v, std::string())) r.voices[id][field] = lines;
    });
    // Arenas from folders & ROM packs: use actual runtime added_n() so choice indices never shift when packs are absent.
    {
        const int built_in = arcade_arenas_added_count_native();
        arcade_arenas_each_name(10 + built_in, [&](const std::string& name, int number) { r["@ARENA:" + name] = number; });
        arcade_arenas_each_sid([&](const std::string& sid, int choice) { r["@ARENA_SID:" + sid_key(sid)] = choice; });
    }
#endif
    return r;
}

// the stories folder: *.json (not test_* / _*), by file name -> the good ones
std::vector<Story> scan_folder(const std::filesystem::path& folder) {
    std::vector<Story> out;
    std::string err;
    Roster roster = load_roster(folder / "_roster.json", err);
    if (!err.empty()) fprintf(stderr, "[stories] _roster.json: %s (no Superstars by name)\n", err.c_str());
    std::vector<std::filesystem::path> files;
    std::error_code ec;
    for (auto& e : std::filesystem::directory_iterator(folder, ec)) {
        if (!e.is_regular_file(ec)) continue;
        std::u8string ext = e.path().extension().u8string();
        std::string x(reinterpret_cast<const char*>(ext.c_str()));
        for (char& c : x) c = (char)tolower((uint8_t)c);
        if (x != ".json") continue;
        std::u8string name = e.path().filename().u8string();
        if (name.rfind(u8"test_", 0) == 0 || name.rfind(u8"_", 0) == 0 || name.rfind(u8".", 0) == 0 || name == u8"story.schema.json") continue;
        files.push_back(e.path());
    }
    std::sort(files.begin(), files.end(), [](const auto& a, const auto& b) { return a.filename().u8string() < b.filename().u8string(); });
    std::ostringstream diag;
    int diag_errors = 0;
    int diag_warnings = 0;
    diag << "Ultimate No Mercy -- Custom Story Diagnostics Log\n";
    diag << "Stories scanned: " << files.size() << " | Active roster entries: " << roster.ordered_roster.size() << "\n";
    diag << "========================================================================\n";
    for (const auto& f : files) {
        Story s;
        std::string name(reinterpret_cast<const char*>(f.filename().u8string().c_str()));
        if (compile_file(f, roster, s, err)) {
            fprintf(stderr, "[stories] %s -> %d bytes (%s)\n", name.c_str(), (int)s.pack.size(), s.title.c_str());
            for (const std::string& m : s.standins)   // (2026-11-13, removal)
                fprintf(stderr, "[stories] %s names %s, removed from the game (his folder is gone): his stand-in plays his parts\n", name.c_str(), m.c_str());
            if (!s.warnings.empty() || !s.standins.empty()) {
                diag << "\n[OK WITH WARNINGS] " << name << " (title: \"" << s.title << "\", nodes: " << s.nodes.size() << ")\n";
                for (const std::string& w : s.warnings) { diag << "  - " << w << "\n"; diag_warnings++; }
                for (const std::string& m : s.standins) { diag << "  - STAND-IN: removed wrestler '" << m << "' replaced by stand-in\n"; diag_warnings++; }
            }
            out.push_back(std::move(s));
        } else {
            fprintf(stderr, "[stories] %s: %s\n", name.c_str(), err.c_str());
            diag << "\n[ERROR] " << name << "\n";
            diag << "  Cause: " << err << "\n";
            diag << "  Action: Fix the reported JSON syntax, node/field name, match configuration, or branch target,\n";
            diag << "          or validate/repair this file in the standalone Custom Story Creator GUI.\n";
            diag_errors++;
            // (2026-11-02: it stays on the list, its reason shown when it's picked -- story.c / logic.c)
            Story b;
            b.file = name;
            std::string stem(reinterpret_cast<const char*>(f.stem().u8string().c_str()));
            b.menu = "ERROR: " + stem;
            std::vector<uint32_t> cps = utf8_decode(b.menu);
            if (cps.size() > 24) { b.menu.clear(); for (size_t k = 0; k < 24; k++) b.menu += utf8_encode(cps[k]); }
            b.belt = 7;
            b.error = name + ": " + err;
            out.push_back(std::move(b));
        }
    }
    if (diag_errors == 0 && diag_warnings == 0) {
        diag << "\nAll discovered custom stories validated cleanly with 0 errors and 0 warnings.\n";
    } else {
        diag << "\nSummary: " << diag_errors << " error(s), " << diag_warnings << " warning(s)/substitution(s).\n";
    }
    try {
        std::ofstream df(folder / "story_diagnostics.log", std::ios::binary | std::ios::trunc);
        if (df) df << diag.str();
    } catch (...) {}
    return out;
}

} // namespace arcade_stories

#ifndef ARCADE_STORIES_TEST
namespace {

std::mutex stories_mutex;
std::vector<arcade_stories::Story> stories;
bool scanned = false;
uint64_t last_scan_fp = 0;

uint64_t stories_folder_fingerprint(const std::filesystem::path& folder) {
    uint64_t h = 1469598103934665603ULL;
    auto mix = [&](uint64_t v) { h ^= v; h *= 1099511628211ULL; };
    std::error_code ec;
    std::vector<std::filesystem::path> files;
    for (auto& e : std::filesystem::directory_iterator(folder, ec)) {
        if (!e.is_regular_file(ec)) continue;
        std::u8string ext = e.path().extension().u8string();
        std::string x(reinterpret_cast<const char*>(ext.c_str()));
        for (char& c : x) c = (char)tolower((uint8_t)c);
        if (x == ".json") files.push_back(e.path());
    }
    std::sort(files.begin(), files.end(), [](const auto& a, const auto& b) { return a.filename().u8string() < b.filename().u8string(); });
    mix(static_cast<uint64_t>(files.size()));
    for (const auto& f : files) {
        const auto name = f.filename().u8string();
        for (char8_t ch : name) mix(static_cast<uint64_t>(ch));
        mix(static_cast<uint64_t>(std::filesystem::file_size(f, ec)));
        auto mt = std::filesystem::last_write_time(f, ec);
        mix(static_cast<uint64_t>(mt.time_since_epoch().count()));
    }
    return h ? h : 1ULL;
}

// Reads the stories folder again and returns how many stories there are.
// Skips full recompile when stories/*.json timestamps/sizes are unchanged (eliminates menu stall).
int rescan() {
    std::lock_guard<std::mutex> lock(stories_mutex);
    const auto folder = arcade::program_folder() / "stories";
    const uint64_t fp = stories_folder_fingerprint(folder);
    if (scanned && fp == last_scan_fp) {
        return (int)stories.size();
    }
    stories = arcade_stories::scan_folder(folder);
    last_scan_fp = fp;
    scanned = true;
    return (int)stories.size();
}

// Story number i, scanning the folder first if that hasn't been done; null
// when out of range.
const arcade_stories::Story* story_at(int i) {
    if (!scanned) rescan();
    std::lock_guard<std::mutex> lock(stories_mutex);
    return i >= 0 && i < (int)stories.size() ? &stories[i] : nullptr;
}

// recomp_arcade_story_scan() -> the number of good stories (<program folder>\stories\*.json, compiled again)
void story_scan(uint8_t* rdram, recomp_context* ctx) {
    _return(ctx, rescan());
}

// recomp_arcade_story_menu(i, buf, len) -> story i's championship (0..6; its menu name in buf), -1 if no story i
void story_menu(uint8_t* rdram, recomp_context* ctx) {
    int i = _arg<0, int>(rdram, ctx);
    gpr buf = ctx->r5;
    int len = _arg<2, int>(rdram, ctx);
    const arcade_stories::Story* s = story_at(i);
    std::string name = s ? arcade_stories::latin1(s->menu) : "";
    if (len > 0) {
        int n = 0;
        for (; n < (int)name.size() && n < len - 1; n++) MEM_B(n, buf) = (uint8_t)name[n];
        MEM_B(n, buf) = 0;
    }
    _return(ctx, s ? s->belt : -1);
}

// recomp_arcade_story_error(i, buf, len) -> the length of story i's reason it doesn't compile (in buf; 0: it does)
void story_error(uint8_t* rdram, recomp_context* ctx) {
    int i = _arg<0, int>(rdram, ctx);
    gpr buf = ctx->r5;
    int len = _arg<2, int>(rdram, ctx);
    const arcade_stories::Story* s = story_at(i);
    std::string e = s ? arcade_stories::latin1(s->error) : "";
    int n = 0;
    if (len > 0) {
        for (; n < (int)e.size() && n < len - 1; n++) MEM_B(n, buf) = (uint8_t)e[n];
        MEM_B(n, buf) = 0;
    }
    _return(ctx, n);
}

// recomp_arcade_story_pack(i, dst, maxlen) -> the size of story i's pack (copied to dst), 0 if no story i or too big
void story_pack(uint8_t* rdram, recomp_context* ctx) {
    int i = _arg<0, int>(rdram, ctx);
    gpr dst = ctx->r5;
    int maxlen = _arg<2, int>(rdram, ctx);
    const arcade_stories::Story* s = story_at(i);
    if (!s || s->pack.empty() || (int)s->pack.size() > maxlen) { _return(ctx, 0); return; }
    for (int k = 0; k < (int)s->pack.size(); k++) MEM_B(k, dst) = s->pack[k];
    _return(ctx, (int)s->pack.size());
}

} // namespace

// Native entry: rescans the stories folder.
int arcade_stories_scan_native() { return rescan(); }

// Native entry: copies a story's menu name (as Latin-1, cut to fit) into buf.
// Returns the story's belt, or -1 when there is no such story.
int arcade_stories_menu_native(int i, char* buf, int len) {
    const arcade_stories::Story* s = story_at(i);
    std::string name = s ? arcade_stories::latin1(s->menu) : "";
    if (len > 0) {
        int n = 0;
        for (; n < (int)name.size() && n < len - 1; n++) buf[n] = name[n];
        buf[n] = 0;
    }
    return s ? s->belt : -1;
}

// Native entry: copies a story's error text, if it has one, into buf. Returns
// the length copied.
int arcade_stories_error_native(int i, char* buf, int len) {
    const arcade_stories::Story* s = story_at(i);
    std::string e = s ? arcade_stories::latin1(s->error) : "";
    int n = 0;
    if (len > 0) {
        for (; n < (int)e.size() && n < len - 1; n++) buf[n] = e[n];
        buf[n] = 0;
    }
    return n;
}

// Native entry: copies a story's compiled pack into game memory. Returns its
// size, or 0 when the story has none or it doesn't fit.
int arcade_stories_pack_native(int i, uint8_t* rdram, uint32_t dst_addr, int maxlen) {
    const arcade_stories::Story* s = story_at(i);
    if (!s || s->pack.empty() || (int)s->pack.size() > maxlen) return 0;
    const gpr dst = static_cast<gpr>(static_cast<int32_t>(dst_addr));
    for (int k = 0; k < (int)s->pack.size(); k++) MEM_B(k, dst) = s->pack[k];
    return (int)s->pack.size();
}

// Native entry: populates the pure C++ StoryRuntimeState directly with unbounded tables
// (no overlay size limit, no 11-chapter limit, no 64 KB string blob cap).
bool arcade_stories_load_runtime_native(int i, nm::state::StoryRuntimeState& out) {
    const arcade_stories::Story* s = story_at(i);
    if (!s || s->belt == 7 || s->nodes.empty()) return false;
    out.clear();
    out.active = true;
    out.belt = static_cast<uint16_t>(s->belt);
    out.start_node = s->start_node;
    out.story_id = s->stem;
    out.title = s->title;
    out.nodes.resize(s->nodes.size());
    for (size_t k = 0; k < s->nodes.size(); k++) {
        if (s->nodes[k].size() >= 18) std::memcpy(out.nodes[k].bytes, s->nodes[k].data(), 18);
    }
    out.parts_orig.resize(s->parts.size());
    for (size_t k = 0; k < s->parts.size(); k++) {
        if (s->parts[k].size() >= 12) std::memcpy(out.parts_orig[k].bytes, s->parts[k].data(), 12);
    }
    out.parts_live = out.parts_orig;
    out.scenes.resize(s->scenes.size());
    for (size_t k = 0; k < s->scenes.size(); k++) {
        if (s->scenes[k].size() >= 6) std::memcpy(out.scenes[k].bytes, s->scenes[k].data(), 6);
    }
    out.cmds.resize(s->cmds.size());
    for (size_t k = 0; k < s->cmds.size(); k++) {
        if (s->cmds[k].size() >= 4) std::memcpy(out.cmds[k].bytes, s->cmds[k].data(), 4);
    }
    out.chapter_first_nodes = s->chapters;
    out.strings = s->strings;
    out.xarena = s->xarena;
    out.var_names = s->var_names;
    out.vars = s->var_init;
    out.roles = s->role_init;
    out.role_costumes = s->role_costume_init;
    if (out.role_costumes.size() < out.roles.size()) out.role_costumes.resize(out.roles.size(), 0u);
    out.match_ext = s->match_ext;
    out.sub_map = s->sub_map;
    out.warnings = s->warnings;
    out.opening_played_node = 0;
    return true;
}

// Native entry: compiles an in-memory Story JSON (used by Career Mode procedural promos,
// Titantron callouts, backstage ambushes & run-in angles) directly into StoryRuntimeState + pack.
bool arcade_stories_compile_json_native(const nlohmann::json& st,
                                        nm::state::StoryRuntimeState& out,
                                        std::vector<uint8_t>& out_pack,
                                        std::string& err) {
    try {
        std::string rerr;
        arcade_stories::Roster roster = arcade_stories::load_roster(arcade::program_folder() / "stories" / "_roster.json", rerr);
        // Materialize an ordered_json with full function lifetime (Pack holds a const ordered_json&).
        const arcade_stories::json ord_st = arcade_stories::json::parse(st.dump());
        const int belt = arcade_stories::check(ord_st);
        arcade_stories::Pack p(ord_st, roster);
        out_pack = p.build(belt);
        out.clear();
        out.active = true;
        out.belt = static_cast<uint16_t>(belt);
        out.start_node = p.built_start;
        out.story_id = "career_dynamic";
        out.title = st.value("title", std::string("Career Mode"));
        out.nodes.resize(p.built_nodes.size());
        for (size_t k = 0; k < p.built_nodes.size(); k++) {
            if (p.built_nodes[k].size() >= 18) std::memcpy(out.nodes[k].bytes, p.built_nodes[k].data(), 18);
        }
        out.parts_orig.resize(p.parts.size());
        for (size_t k = 0; k < p.parts.size(); k++) {
            if (p.parts[k].size() >= 12) std::memcpy(out.parts_orig[k].bytes, p.parts[k].data(), 12);
        }
        out.parts_live = out.parts_orig;
        out.scenes.resize(p.scenes.size());
        for (size_t k = 0; k < p.scenes.size(); k++) {
            if (p.scenes[k].size() >= 6) std::memcpy(out.scenes[k].bytes, p.scenes[k].data(), 6);
        }
        out.cmds.resize(p.cmds.size());
        for (size_t k = 0; k < p.cmds.size(); k++) {
            if (p.cmds[k].size() >= 4) std::memcpy(out.cmds[k].bytes, p.cmds[k].data(), 4);
        }
        out.chapter_first_nodes = std::move(p.built_chapters);
        out.strings = std::move(p.built_strings);
        out.xarena.clear();
        for (const auto& xa : p.xarena) out.xarena.push_back({ static_cast<uint16_t>(xa.first), static_cast<uint16_t>(xa.second) });
        out.var_names = std::move(p.var_names);
        out.vars = std::move(p.var_init);
        out.roles.clear();
        for (int64_t r : p.role_init) out.roles.push_back(static_cast<uint16_t>(r));
        out.role_costumes = std::move(p.role_costume_init);
        if (out.role_costumes.size() < out.roles.size()) out.role_costumes.resize(out.roles.size(), 0u);
        out.match_ext = std::move(p.match_ext);
        out.sub_map.clear();
        for (const auto& kv : p.sub_map) out.sub_map[kv.first] = static_cast<uint16_t>(kv.second);
        out.warnings = std::move(p.warnings);
        out.opening_played_node = 0;
        return true;
    } catch (const arcade_stories::StoryError& e) {
        err = e.what();
    } catch (const std::exception& e) {
        err = e.what();
    }
    return false;
}

// Registers the story functions under the names the mod imports them by.
void arcade_stories_register_exports() {
    recomp::overlays::register_base_export("recomp_arcade_story_scan", story_scan);
    recomp::overlays::register_base_export("recomp_arcade_story_menu", story_menu);
    recomp::overlays::register_base_export("recomp_arcade_story_pack", story_pack);
    recomp::overlays::register_base_export("recomp_arcade_story_error", story_error);
}
#endif
