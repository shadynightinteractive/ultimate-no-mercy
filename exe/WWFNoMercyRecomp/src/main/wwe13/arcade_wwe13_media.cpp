// [wwe13 2026-11-28] Titantron videos and entrance themes from the player's own WWE '13 (Wii) disc, made once by the game
// (decided 2026-11-28; wwe13_media.h says what is made and how).
//
// When: at a start, in the start-up builders' turn (main.cpp, after the first-start builder has written the built-in
// wrestlers' folders and before the media player lists the folders' files), when a WWE '13 disc image is in roms\ -- the
// commentary builder's rule for the same disc: an RVZ / WIA image, an extracted disc folder, or a plain .iso / .wbfs with the
// player's own Wii key file. About 20 s, under the start-up status window.
// Once for each entry of the recipe, as the package's stamp is kept ([wwe13 2026-11-29]): content\firstrun.json records, for
// each wrestler of assets\wwe13\media.json and each arena of assets\wwe13\arenas.json, the hash of its recipe entry and what
// was made. A start makes only the entries the record doesn't have, or has with another hash (a newer recipe: a wrestler
// or an arena added, or one changed), or recorded as failed; the others are left alone. So an upgrade's new entries are
// made at its first start with the disc, and nothing else is touched. With nothing to make the disc isn't even opened;
// with no disc in roms\ nothing at all happens.
// Where ([wwe13 2026-11-30]): a wrestler's files go into the wwe13\ folder inside his own folder, as options. The game never
// uses them on its own -- WWE '13's Titantrons and themes don't always fit the wrestler's era, so nothing is assigned: the
// media player reads a wrestler folder's top level only (arcade_media.cpp names_in), and the player uses one by moving or
// copying it up into the folder. Nothing here writes a wrestler folder's top level. An install that an earlier build gave
// the files at the top level is put right at its next start (move_to_options: only the files the record says this made,
// still exactly as made, are moved into wwe13\; anything else at the top level is the player's and stays).
// Never over a player's file: a wwe13\ folder with a theme.*, titantron.* or video.* this didn't make is left alone, and a
// file is only ever written where nothing is (wwe13_media.cpp write_new). What this made for an entry whose recipe changed
// is made again only while it is still exactly what was made (the same files, the same bytes: the record's SHA-1s);
// anything else there is the player's and stays. An arena's folder likewise. The reports
// (wrestlers\wwe13_import_report.txt, content\wwe13_arenas\wwe13_import_report.txt, under free names) say what each got.
// Not in lockstep (QA replays: the same folders every run) and not with NM_WWE13_MEDIA=0.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <thread>

#include "../arcade_host.h"
#include "../arcade_platform.h"
#include "../arcade_startup_status.h"
#include "json/json.hpp"
#include "../commentary/packbuild/comm_pack.h"
#include "../commentary/packbuild/wwise_decode.h"
#include "ultramodern/lockstep.hpp"
#include "wwe13_arena.h"
#include "wwe13_media.h"
#include "wwe13_stands.h"
#include "wwe13_signs.h"
#include "wwe13_wrestler.h"
#include "../../romimport/ri_roms.h"
#include "../../romimport/rr_core.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

std::vector<std::pair<int, std::filesystem::path>> arcade_wrestlers_folders();   // (arcade_wrestlers.cpp: each built-in's own folder, by number)

namespace fs = std::filesystem;
using nlohmann::json;

namespace {

const char* const KEY = "wwe13_media";      // (its entry in content\firstrun.json)
const char* const ARENAS_KEY = "wwe13_arenas";   // ([wwe13 2026-11-28] the arenas' entry)
const char* const WWE12_ARENAS_KEY = "wwe12_arenas"; // (WWE '12 arenas built from player's own WWE '12 disc)
const char* const WRESTLERS_KEY = "wwe13_wrestlers";  // (WWE '13 native 3D wrestlers)
const char* const SFX_KEY = "wwe13_sfx";        // (high-res WWE '13 ring bell & mat slam SFX -> content\sfx\)
const char* const SHOW_THEMES_KEY = "wwe13_show_themes"; // (28 kHz stereo Attitude Era show themes -> content\show_themes\)
const char* const SIGNS_KEY = "wwe13_signs";    // (non-destructive signs.w13g updater when assets\wwe13\signs.json changes)
const char* const WWF_LOGOS_KEY = "wwe13_wwf_logos"; // (non-destructive Attitude Era WWF logo reconstruction updater)
constexpr int WWF_LOGOS_VERSION = 8;            // v8: all 22 Attitude Era WWE '13 stages (0028..0049) WWF scratch logos (incl. Raw '97 *_sc, SD99 apron, WMXV logo, JD98/SVDM99 skirts) + crisp ad_1/ad_2/ad_3 ribbons

// Writes one line to the error log with the "[wwe13 media] " prefix.
void log(const std::string& s) { fprintf(stderr, "[wwe13 media] %s\n", s.c_str()); fflush(stderr); }

// Lowers the priority of the calling thread (on Windows), so the work done
// here doesn't take time from the game.
void low_priority() {
#ifdef _WIN32
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
#endif
}

// A copy of a string in lower case.
std::string lower(std::string s) { for (char& c : s) c = (char)std::tolower((unsigned char)c); return s; }

// The local date and time as text, "YYYY-MM-DD HH:MM", for the record.
std::string now_text() {
    const std::time_t t = std::time(nullptr);
    char b[32];
    std::strftime(b, sizeof b, "%Y-%m-%d %H:%M", std::localtime(&t));
    return b;
}

// content\firstrun.json: read whole, change only our entry, write whole (the first-start builder and the commentary builder
// keep their own keys; both run at other times than this: the first-start builder before, the commentary's thread after).
// An open or a rename refused for a moment (an antivirus scan, a sync tool) is tried again, as the commentary builder does.
template <class F> bool with_retries(F&& attempt) {
    for (int k = 0;; k++) {
        if (attempt()) return true;
        if (k == 9) return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(std::min(100 * (k + 1), 1000)));
    }
}
// Reads the shared record file as a JSON object, retrying for a while if it
// is busy. A file that isn't there, or isn't an object, gives an empty one.
json read_record(const fs::path& note) {
    std::error_code ec;
    std::string text;
    with_retries([&] {
        std::ifstream in(note, std::ios::binary | std::ios::ate);
        if (!in) return !fs::exists(note, ec);
        const std::streamoff sz = in.tellg();
        if (sz < 0) return false;
        text.resize(static_cast<size_t>(sz));
        if (sz > 0) {
            in.seekg(0, std::ios::beg);
            in.read(text.data(), static_cast<std::streamsize>(sz));
            if (in.gcount() != static_cast<std::streamsize>(sz)) {
                text.clear();
                return false;
            }
        }
        return !in.bad();
    });
    const json j = json::parse(text, nullptr, false);
    return j.is_object() ? j : json::object();
}
// Stores one entry under a key in the shared record file, keeping every other
// key, written through a temporary file with retries. Returns whether it was
// written.
bool write_record(const fs::path& note, const json& entry, const char* key) {
    json rec = read_record(note);
    rec[key] = entry;
    std::error_code ec;
    fs::create_directories(note.parent_path(), ec);
    const fs::path tmp = note.string() + ".tmp";
    const std::string text = rec.dump(1) + "\n";
    const bool ok = with_retries([&] {
        {
            std::ofstream o(tmp, std::ios::binary);
            if (!o) return false;
            o << text;
            if (!o) return false;
        }
        fs::rename(tmp, note, ec);
        return !ec;
    });
    if (!ok) fs::remove(tmp, ec);
    return ok;
}
// ([wwe13 2026-11-29] our entry with these fields changed and the rest -- each wrestler's or arena's own record -- kept)
json entry_in(const json& rec, const char* key) {
    return rec.is_object() && rec.contains(key) && rec[key].is_object() ? rec[key] : json::object();
}
json entry_of(const fs::path& note, const char* key) {
    return entry_in(read_record(note), key);
}
// Updates some fields of an entry in the record, leaving its other fields as
// they were.
void update_record(const fs::path& note, const char* key, const json& fields) {
    json e = entry_of(note, key);
    for (auto it = fields.begin(); it != fields.end(); ++it) e[it.key()] = it.value();
    write_record(note, e, key);
}

// The SHA-1 of a block of bytes, as hexadecimal text.
std::string sha1_hex(const uint8_t* p, size_t n) { const comm_build::Sha1 h = comm_build::sha1(p, n); return comm_build::hex(h.data(), h.size()); }
// The SHA-1 of a text.
std::string sha1_text(const std::string& s) { return sha1_hex(reinterpret_cast<const uint8_t*>(s.data()), s.size()); }
// The SHA-1 of a file's contents; an empty string if the file can't be
// opened.
std::string sha1_file(const fs::path& p) {
    std::ifstream in(p, std::ios::binary | std::ios::ate);
    if (!in) return "";
    const std::streamoff sz = in.tellg();
    if (sz < 0) return "";
    std::vector<uint8_t> b(static_cast<size_t>(sz));
    if (sz > 0) {
        in.seekg(0, std::ios::beg);
        in.read(reinterpret_cast<char*>(b.data()), static_cast<std::streamsize>(sz));
        if (in.gcount() != static_cast<std::streamsize>(sz)) return "";
    }
    return sha1_hex(b.data(), b.size());
}

// ([wwe13 2026-11-29] each entry's own record: its recipe hash, what came of it, the files made with their SHA-1s)
// Due: not recorded, recorded with another recipe hash, or recorded as failed.
bool due(const json& items, const std::string& id, const std::string& hash) {
    if (!items.is_object() || !items.contains(id) || !items[id].is_object()) return true;
    const json& it = items[id];
    return it.value("hash", std::string()) != hash || it.value("result", std::string()) == "failed";
}
// The files this made in `dir` for an entry (its record's "files": name -> SHA-1) are all still there as they were made, and
// `extra` (a test of a name: true for a file that counts) finds nothing else there: the folder's media are still ours alone.
template <class Extra> bool still_ours(const fs::path& dir, const json& item, Extra extra) {
    const std::string res = item.is_object() ? item.value("result", std::string()) : std::string();
    if ((res != "made" && res != "failed") || !item.contains("files") || !item["files"].is_object() || item["files"].empty())
        return false;           // (failed: a wrestler with one of his two files made, the other not -- the one made is still ours)
    std::error_code ec;
    for (auto it = item["files"].begin(); it != item["files"].end(); ++it)
        if (!it.value().is_string() || sha1_file(dir / fs::u8path(it.key())) != it.value().get<std::string>()) return false;
    for (const auto& e : fs::directory_iterator(dir, ec)) {
        const std::string n = arcade::platform::utf8(e.path().filename());
        if (extra(e.path()) && !item["files"].contains(n)) return false;
    }
    return true;
}

// Files written by the arena maker itself (shipped HD overlay art such as backdrop_hd.png,
// nameplate_*.png, preview_hd.png, show_open_*.png are preserved across arena upgrades).
bool is_generated_arena_file(const std::string& name) {
    return name == "arena.json" || name == "arena.w13" || name == "stands.w13d" || name == "signs.w13g" ||
           name == "stage_wall.bik" || name == "stage_banner.bik" || name == "preview.bin";
}

json read_json(const fs::path& p);

// True when an existing disc-generated arena folder still holds a v1 walk (before solid stage
// video-wall collision and unobstructed entrance-opening door placement) and needs upgrading.
bool arena_needs_walk_upgrade(const fs::path& dir) {
    std::error_code ec;
    const fs::path aj_path = dir / "arena.json";
    if (!fs::is_regular_file(aj_path, ec)) return false;
    const json aj = read_json(aj_path);
    if (!aj.is_object() || !aj.value("game_arena", false)) return false;
    if (!aj.contains("walk") || !aj["walk"].is_object()) return false;
    return aj["walk"].value("version", 1) < wwe13_walk::kWalkVersion;
}

// Copies non-generated files (HD overlays, preview art, show-open banners, user PNGs) from an
// existing arena directory into the freshly built staging folder before swapping it in.
bool copy_extra_arena_files(const fs::path& src_dir, const fs::path& dst_dir) {
    std::error_code ec;
    if (!fs::is_directory(src_dir, ec)) return true;
    for (const auto& e : fs::directory_iterator(src_dir, ec)) {
        if (ec) return false;
        const std::string name = arcade::platform::utf8(e.path().filename());
        if (is_generated_arena_file(name)) continue;
        const fs::path dst = dst_dir / e.path().filename();
        if (fs::exists(dst, ec)) continue;
        fs::copy(e.path(), dst, fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
        if (ec) return false;
    }
    return true;
}

// a name in `dir` nothing has: base.ext, base_2.ext, ...
fs::path free_name(const fs::path& dir, const std::string& base, const std::string& ext) {
    std::error_code ec;
    for (int k = 1;; k++) {
        const fs::path p = dir / (base + (k == 1 ? "" : "_" + std::to_string(k)) + ext);
        if (!fs::exists(p, ec)) return p;
    }
}

// Cached WWE '13 disc presence (-1 = unchecked, 0 = absent, 1 = found in roms\ or game folder).
static int g_wwe13_disc_present = -1;

// the disc images (and extracted disc folders) in `dir`, as the commentary builder lists them
std::vector<fs::path> disc_candidates(const fs::path& dir) {
    std::vector<fs::path> out;
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(dir, ec)) {
        const std::string ext = lower(e.path().extension().string());
        if (e.is_regular_file(ec) && (ext == ".rvz" || ext == ".wia" || ext == ".iso" || ext == ".wbfs" || ext == ".gcz" ||
                                      ext == ".ciso" || ext == ".gcm" || ext == ".wdf"))
            out.push_back(e.path());
        else if (e.is_directory(ec) && fs::is_directory(e.path() / "sys", ec) && fs::is_directory(e.path() / "files", ec))
            out.push_back(e.path());
    }
    std::sort(out.begin(), out.end());
    return out;
}

// each built-in's string ID -> his game number (stories\_roster.json's "@ID:<id>", the frozen IDs)
std::map<std::string, int> builtin_numbers(const fs::path& top) {
    std::map<std::string, int> out;
    std::ifstream f(top / "stories" / "_roster.json");
    const json r = f.good() ? json::parse(f, nullptr, false) : json();
    if (r.is_object())
        for (auto it = r.begin(); it != r.end(); ++it)
            if (it.key().rfind("@ID:", 0) == 0 && it.value().is_number_integer()) out[it.key().substr(4)] = it.value().get<int>();
    return out;
}

// Reads a JSON file; an unreadable or malformed one gives a null or discarded
// value, never an exception.
json read_json(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return in ? json::parse(in, nullptr, false) : json();
}

// ([wwe13 2026-11-29] the recipe hashes: a wrestler's entry with the theme quality; an arena's entry with the name lists and
//  the pack -- json's dump keeps keys in order, so the same entry always has the same hash, whatever else the file says)
std::map<std::string, std::string> media_hashes(const json& mj) {
    std::map<std::string, std::string> out;
    if (!mj.is_object() || !mj.contains("men") || !mj["men"].is_array()) return out;
    const json q = mj.contains("theme_quality") ? mj["theme_quality"] : json();
    for (const auto& m : mj["men"])
        if (m.is_object() && m.contains("builtin") && m["builtin"].is_string())
            out[m["builtin"].get<std::string>()] = sha1_text(json{ { "man", m }, { "theme_quality", q } }.dump());
    return out;
}
// A hash for each arena in the recipe, taken over everything that goes into
// making it (its own entry, the shared settings and the signs' recipe), so a
// change to any of them makes that arena due again.
std::map<std::string, std::string> arena_hashes(const json& aj, const json& sj) {
    std::map<std::string, std::string> out;
    if (!aj.is_object() || !aj.contains("arenas") || !aj["arenas"].is_array()) return out;
    auto get = [&](const char* k) { return aj.contains(k) ? aj[k] : json(); };
    for (const auto& a : aj["arenas"])
        if (a.is_object() && a.contains("folder") && a["folder"].is_string()) {
            json key_obj = { { "arena", a },
                             { "skip", get("skip") }, { "crowd", get("crowd") }, { "pack", get("pack") }, { "stands", get("stands") },
                             { "far_tier", get("far_tier") }, { "ring", get("ring") }, { "signs", sj }, { "screens", get("screens") },
                             { "maker", wwe13_arena::MAKER_VERSION } };
            if (aj.contains("wwe12_ver")) key_obj["wwe12_ver"] = aj["wwe12_ver"];
            out[a["folder"].get<std::string>()] = sha1_text(key_obj.dump());
        }
    return out;
}

// A hash for each wrestler in the recipe, over his entry and the maker's
// version.
std::map<std::string, std::string> wrestler_hashes(const json& wj) {
    std::map<std::string, std::string> out;
    if (!wj.is_object() || !wj.contains("wrestlers") || !wj["wrestlers"].is_array()) return out;
    for (const auto& w : wj["wrestlers"])
        if (w.is_object() && w.contains("id") && w["id"].is_string())
            out[w["id"].get<std::string>()] = sha1_text(json{ { "wrestler", w }, { "maker", wwe13_wrestler::WRESTLER_MAKER_VERSION } }.dump());
    return out;
}

void media_part(const fs::path& top, const fs::path& note, const fs::path& disc, const std::string& game_id, const wwe13_media::Recipe& r,
                const std::map<std::string, std::string>& hashes, const std::set<std::string>& todo);
void move_to_options(const fs::path& top, const fs::path& note, json& rec);
void retire_removed_wrestlers(const fs::path& top, const fs::path& note, json& rec, const json& wj);
void arenas_part(const fs::path& top, const fs::path& note, const fs::path& disc, const std::string& game_id, const json& j,
                 const std::map<std::string, std::string>& hashes, const std::set<std::string>& todo, const json& sj,
                 const wwe13_signs::ExtraSigns* extra_signs = nullptr);
void wwe12_arenas_part(const fs::path& top, const fs::path& note, const fs::path& disc12, const std::string& gid12,
                       const fs::path& disc13, const json& aj12, const json& aj13, const json& sj13, const json& sj12,
                       const std::map<std::string, std::string>& hashes, const std::set<std::string>& todo);
void wrestlers_part(const fs::path& top, const fs::path& note, const fs::path& disc, const std::string& game_id, const json& j,
                    const std::map<std::string, std::string>& hashes, const std::set<std::string>& todo);
void stage_movies_part(const fs::path& top, const fs::path& note, const fs::path& disc, const std::string& game_id, const json& mj);
void fx_part(const fs::path& top, const fs::path& disc);
void cell_fx_part(const fs::path& top, const fs::path& disc);
void sfx_part(const fs::path& top, const fs::path& note, const fs::path& disc, const std::string& game_id, const json& sfxj, const std::string& sfx_hash);
void show_themes_part(const fs::path& top, const fs::path& note, const fs::path& disc, const std::string& game_id);
void signs_part(const fs::path& top, const fs::path& note, const fs::path& disc, const std::string& game_id, const json& aj, const json& sj, const std::string& signs_hash,
                const wwe13_signs::ExtraSigns* extra_signs = nullptr);
void wwf_logos_part(const fs::path& top, const fs::path& note, const fs::path& disc, const std::string& game_id, const json& aj, const json& sj,
                    const wwe13_signs::ExtraSigns* extra_signs = nullptr);
wwe13_arena::WwfLogos load_wwf_logos(const fs::path& top);

// Extracts one Bink video entry (e.g. MOV/M001, MVAB/M001, MVSW/M131, MVSB/M131) from a loaded evtmov.pac buffer.
bool slice_evtmov(const std::vector<uint8_t>& evtmov, const std::string& tag, const std::string& name, std::vector<uint8_t>& out) {
    out.clear();
    if (evtmov.empty()) return false;
    const auto hits = wwe13_arena::pack_entries(evtmov, tag, name);
    if (hits.empty()) return false;
    const size_t off = hits.back().first, sz = hits.back().second;
    if (off + sz > evtmov.size() || sz < 16) return false;
    out.assign(evtmov.begin() + ptrdiff_t(off), evtmov.begin() + ptrdiff_t(off + sz));
    return true;
}
}  // namespace

// The entry point, run at start-up: makes whatever the WWE '13 recipes say is
// due and isn't recorded as made: Titantron videos and themes, arenas,
// wrestler models, the announcers' chair and the entrance smoke. Does nothing
// when NM_WWE13_MEDIA=0, in a lockstep run, without the recipe or a roms
// folder, when nothing is due, or when no disc image there is WWE '13.
void arcade_wwe13_media_build() {
    const char* off = std::getenv("NM_WWE13_MEDIA");
    if ((off && std::strcmp(off, "0") == 0) || ultramodern::lockstep::on()) return;
    const fs::path top = arcade::program_folder(), note = top / "content" / "firstrun.json";
    json rec = read_record(note);
    move_to_options(top, note, rec);          // ([wwe13 2026-11-30] an earlier build's files at a folder's top level: into wwe13\)
    const fs::path recipe_file = top / "assets" / "wwe13" / "media.json";
    std::error_code ec;
    const fs::path arenas_file = top / "assets" / "wwe13" / "arenas.json";
    const fs::path wrestlers_file = top / "assets" / "wwe13" / "wrestlers.json";
    if (!fs::is_regular_file(recipe_file, ec) || !fs::is_directory(top / "roms", ec)) return;
    // ([wwe13 2026-11-29] what is due: each recipe entry the record doesn't have with its hash)
    const json mj = read_json(recipe_file);
    const json aj = fs::is_regular_file(arenas_file, ec) ? read_json(arenas_file) : json();
    const json wj = fs::is_regular_file(wrestlers_file, ec) ? read_json(wrestlers_file) : json();
    retire_removed_wrestlers(top, note, rec, wj);
    // ([wwe13crowd step 12] the crowd's signs: their recipe, part of each arena's hash)
    const fs::path signs_file = top / "assets" / "wwe13" / "signs.json";
    const json sj = fs::is_regular_file(signs_file, ec) ? read_json(signs_file) : json();
    const fs::path arenas12_file = top / "assets" / "wwe12" / "arenas.json";
    const fs::path signs12_file = top / "assets" / "wwe12" / "signs.json";
    const json aj12 = fs::is_regular_file(arenas12_file, ec) ? read_json(arenas12_file) : json();
    const json sj12 = fs::is_regular_file(signs12_file, ec) ? read_json(signs12_file) : json();
    const std::map<std::string, std::string> mh = media_hashes(mj), ah = arena_hashes(aj, sj), wh = wrestler_hashes(wj);
    const std::map<std::string, std::string> ah12 = arena_hashes(aj12, sj12);
    const json mrec = entry_in(rec, KEY), arec = entry_in(rec, ARENAS_KEY), wrec = entry_in(rec, WRESTLERS_KEY), a12rec = entry_in(rec, WWE12_ARENAS_KEY);
    std::set<std::string> media_todo, arenas_todo, wrestlers_todo, wwe12_todo;
    for (const auto& [id, h] : mh) if (due(mrec.value("men", json::object()), id, h)) media_todo.insert(id);
    for (const auto& [id, h] : ah)
        if (due(arec.value("arenas", json::object()), id, h) || arena_needs_walk_upgrade(top / "content" / "wwe13_arenas" / fs::u8path(id)))
            arenas_todo.insert(id);
    for (const auto& [id, h] : ah12)
        if (due(a12rec.value("arenas", json::object()), id, h) || arena_needs_walk_upgrade(top / "content" / "wwe12_arenas" / fs::u8path(id)))
            wwe12_todo.insert(id);
    for (const auto& [id, h] : wh)
        if (due(wrec.value("wrestlers", json::object()), id, h) || !fs::is_regular_file(top / "wrestlers" / "WWE '13" / fs::u8path(id) / "wrestler.json", ec))
            wrestlers_todo.insert(id);
    const bool chair_due = aj.is_object() && !fs::is_regular_file(top / "content" / "wwe13_arenas" / "chair.w13", ec);
    const bool smoke_due = !fs::is_regular_file(top / "content" / "wwe13_fx" / "smoke.w13f", ec);
    const bool cell_due  = !fs::is_regular_file(top / "content" / "wwe13_fx" / "cell.w13c", ec);
    const json smrec = entry_in(rec, "wwe13_stage_movies");
    const bool stage_movies_due = mj.is_object() && (smrec.value("state", std::string()) != "done" || smrec.value("version", 0) < 2);
    const fs::path sfx_file = top / "assets" / "wwe13" / "sfx.json";
    const json sfxj = fs::is_regular_file(sfx_file, ec) ? read_json(sfx_file) : json();
    const std::string sfx_hash = sfxj.is_object() ? sha1_text(sfxj.dump()) : std::string();
    const json sfxrec = entry_in(rec, SFX_KEY);
    const bool sfx_due = sfxj.is_object() && (sfxrec.value("state", std::string()) != "done" || sfxrec.value("hash", std::string()) != sfx_hash);
    const json strec = entry_in(rec, SHOW_THEMES_KEY);
    const bool show_themes_due = (strec.value("state", std::string()) != "done" || strec.value("version", 0) < 2 ||
                                  !fs::is_regular_file(top / "content" / "show_themes" / "wwe13_rumble.ogg", ec) ||
                                  !fs::is_regular_file(top / "content" / "show_themes" / "wwe13_nitro.ogg", ec));
    const json sgrec = entry_in(rec, SIGNS_KEY);
    const json wlrec = entry_in(rec, WWF_LOGOS_KEY);
    const bool wwf_logos_due = aj.is_object() &&
                               (wlrec.value("state", std::string()) != "done" || wlrec.value("version", 0) < WWF_LOGOS_VERSION) &&
                               fs::is_regular_file(top / "content" / "wwe13_arenas" / "raw_is_war_98_wwe13" / "arena.w13", ec);
    const std::string signs_hash_base = sj.is_object() ? sha1_text(sj.dump()) : std::string();
    const std::string signs_hash_with12 = (sj.is_object() && sj12.is_object()) ? sha1_text(sj.dump() + "|wwe12|" + sj12.dump()) : signs_hash_base;
    const bool signs_maybe_due = aj.is_object() && sj.is_object() &&
        (sgrec.value("state", std::string()) != "done" ||
         (sgrec.value("hash", std::string()) != signs_hash_base && sgrec.value("hash", std::string()) != signs_hash_with12) ||
         (sj12.is_object() && sgrec.value("hash", std::string()) != signs_hash_with12));
    if (media_todo.empty() && arenas_todo.empty() && wwe12_todo.empty() && wrestlers_todo.empty() && !chair_due && !smoke_due && !cell_due && !stage_movies_due && !sfx_due && !show_themes_due && !signs_maybe_due && !wwf_logos_due) {
        if (fs::is_directory(top / "content" / "wwe13_arenas", ec) || fs::is_directory(top / "content" / "wwe12_arenas", ec)) {
            g_wwe13_disc_present = 1;
        }
        return;
    }
    const std::vector<fs::path> candidates = disc_candidates(top / "roms");
    if (candidates.empty()) return;
    wwe13_media::Recipe r;
    std::string why;
    const bool have_r = wwe13_media::load_recipe(recipe_file, r, why);
    if (!have_r) log("the recipe: " + why);
    // Discover WWE '13 (S3X*) and WWE '12 (SW6*) discs in roms\.
    fs::path disc, disc12;
    std::string game_id, gid12;
    std::vector<std::string> refused;
    for (const fs::path& p : candidates) {
        std::string w;
        std::unique_ptr<wwe13_media::Source> s = wwe13_media::Source::open(p, w);
        if (!s) { refused.push_back(arcade::shown(p) + ": " + w); continue; }
        const std::string sid = s->game_id();
        if (disc12.empty() && aj12.is_object()) {
            const bool is12_id = (sid.rfind("SW6", 0) == 0);
            uint64_t bgsz = 0;
            const bool is12_pack = !is12_id && s->size_of("pac/bg/bg.pac", bgsz) && bgsz == aj12["pack"].value("bytes", uint64_t(0));
            if (is12_id || is12_pack) { disc12 = p; gid12 = sid; continue; }
        }
        if (disc.empty() && have_r) {
            size_t needed = 0;
            const size_t found = wwe13_media::recipe_files_found(r, *s, needed);
            const bool known = std::find(r.game_ids.begin(), r.game_ids.end(), sid) != r.game_ids.end();
            if ((known || found * 2 >= needed) && found > 0) { disc = p; game_id = sid; }
        }
    }
    if (disc.empty() && disc12.empty()) {
        if (!refused.empty()) {
            for (const std::string& s : refused) log(s);
            if (!media_todo.empty()) update_record(note, KEY, { { "state", "failed" }, { "when", now_text() }, { "why", refused } });
            if (!arenas_todo.empty()) update_record(note, ARENAS_KEY, { { "state", "failed" }, { "when", now_text() }, { "why", refused } });
            if (!wrestlers_todo.empty()) update_record(note, WRESTLERS_KEY, { { "state", "failed" }, { "when", now_text() }, { "why", refused } });
        }
        return;
    }
    if (!disc.empty() || !disc12.empty()) g_wwe13_disc_present = 1;

    // Load WWE '12 pac/audience.pac once when present so WWE '13 & WWE '12 arenas both get era-filtered WWE '12 crowd signs.
    std::vector<uint8_t> aud12;
    wwe13_signs::ExtraSigns extra_signs;
    const wwe13_signs::ExtraSigns* extra_ptr = nullptr;
    if (!disc12.empty() && sj12.is_object()) {
        std::string aw;
        if (auto s12 = wwe13_media::Source::open(disc12, aw)) {
            if (s12->read("pac/audience.pac", aud12, aw) && !aud12.empty()) {
                extra_signs.audience = &aud12;
                extra_signs.recipe = &sj12;
                extra_ptr = &extra_signs;
            }
        }
    }
    const std::string signs_hash = extra_ptr ? signs_hash_with12 : signs_hash_base;
    const bool signs_due = !disc.empty() && aj.is_object() && sj.is_object() &&
                           (sgrec.value("state", std::string()) != "done" || sgrec.value("hash", std::string()) != signs_hash);

    if (!disc.empty()) {
        // Build WWE '13 wrestlers FIRST, before media_part() triggers arcade_wrestlers_folders() / scan()!
        if (!wrestlers_todo.empty() && wj.is_object()) wrestlers_part(top, note, disc, game_id, wj, wh, wrestlers_todo);
        if (!media_todo.empty()) media_part(top, note, disc, game_id, r, mh, media_todo);
        if (stage_movies_due && mj.is_object()) stage_movies_part(top, note, disc, game_id, mj);
        if ((!arenas_todo.empty() || chair_due) && aj.is_object()) arenas_part(top, note, disc, game_id, aj, ah, arenas_todo, sj, extra_ptr);
        if (wwf_logos_due) wwf_logos_part(top, note, disc, game_id, aj, sj, extra_ptr);
        if (signs_due) signs_part(top, note, disc, game_id, aj, sj, signs_hash, extra_ptr);
        if (smoke_due) fx_part(top, disc);
        if (cell_due) cell_fx_part(top, disc);
        if (sfx_due && sfxj.is_object()) sfx_part(top, note, disc, game_id, sfxj, sfx_hash);
        if (show_themes_due) show_themes_part(top, note, disc, game_id);
    }
    if (!disc12.empty() && aj12.is_object()) {
        // If WWE '12 arenas were previously built without WWE '13 (missing stands/signs) and WWE '13
        // is now present (or shared stands.w13d now exists), automatically re-queue them for upgrade.
        const bool have_wwe13_now = !disc.empty() || fs::is_regular_file(top / "content" / "wwe13_arenas" / "raw_is_war_98_wwe13" / "stands.w13d", ec);
        if (have_wwe13_now && aj12.contains("arenas") && aj12["arenas"].is_array()) {
            for (const json& a : aj12["arenas"]) {
                if (!a.is_object() || !a.value("stands", false)) continue;
                const std::string folder = a.value("folder", std::string());
                if (folder.empty() || wwe12_todo.count(folder)) continue;
                const fs::path ajp = top / "content" / "wwe12_arenas" / fs::u8path(folder) / "arena.json";
                const json existing = fs::is_regular_file(ajp, ec) ? read_json(ajp) : json();
                if (!existing.is_object() || !existing.contains("stands") || (!disc.empty() && !existing.contains("signs"))) {
                    wwe12_todo.insert(folder);
                }
            }
        }
        if (!wwe12_todo.empty()) {
            wwe12_arenas_part(top, note, disc12, gid12, disc, aj12, aj, sj, sj12, ah12, wwe12_todo);
        }
    }
}

namespace {
// a theme / Titantron file of a wrestler's folder, as own_media counts them (theme.*, titantron.*, video.*)
bool media_name(const fs::path& p) {
    const std::string stem = lower(arcade::platform::utf8(p.stem()));
    return stem == "theme" || stem == "titantron" || stem == "video";
}

// each built-in's own folder (the one whose theme and video the game plays for him: arcade_wrestlers.cpp), by his string ID
std::map<std::string, fs::path> builtin_folders(const fs::path& top) {
    std::map<int, fs::path> folder_of;
    for (const auto& [id, folder] : arcade_wrestlers_folders()) folder_of.emplace(id, folder);
    std::map<std::string, fs::path> folders;
    for (const auto& [sid, number] : builtin_numbers(top)) {
        auto f = folder_of.find(number);
        if (f != folder_of.end()) folders[sid] = f->second;
    }
    return folders;
}

// ([wwe13 2026-11-30] the record's "dir": where a wrestler's files are. "wwe13" = his wwe13\ folder; an entry without it was
//  made by an earlier build, at his folder's top level)
const char* const DIR_FIELD = "dir";

// An earlier build put each wrestler's files at the top of his folder, where the game used them on its own. At each start
// (no disc needed) every such entry of the record is put right: each file the record says was made there, still exactly as
// made (its SHA-1), is moved into his wwe13\ folder; a file the player changed or replaced is his and stays where it is, and
// one he deleted stays gone. The entry then says "dir": "wwe13". If not all his files could be moved as made, or he got
// nothing then (a folder with a theme or video of its own was left alone: "kept"), his entry is made due again, so the next
// start with the disc makes his options in wwe13\ -- a file moved there, still as made, is taken away first and made again
// (media_part), the rest of wwe13\ left alone. The player's own media are never touched.
void move_to_options(const fs::path& top, const fs::path& note, json& rec) {
    json e = entry_in(rec, KEY);
    if (!e.contains("men") || !e["men"].is_object()) return;
    std::vector<std::string> old;
    for (auto it = e["men"].begin(); it != e["men"].end(); ++it)
        if (it.value().is_object() && it.value().value(DIR_FIELD, std::string()) != wwe13_media::OPTIONS_DIR) old.push_back(it.key());
    if (old.empty()) return;
    const std::map<std::string, fs::path> folders = builtin_folders(top);
    int moved = 0, left = 0;
    for (const std::string& id : old) {
        json& item = e["men"][id];
        const std::string res = item.value("result", std::string());
        const json files = item.contains("files") && item["files"].is_object() ? item["files"] : json::object();
        json now = json::object();
        auto f = folders.find(id);
        if (f != folders.end()) {
            const fs::path to_dir = wwe13_media::options_dir(f->second);
            for (auto it = files.begin(); it != files.end(); ++it) {
                if (!it.value().is_string()) continue;
                const std::string sha = it.value().get<std::string>();
                const fs::path at = f->second / fs::u8path(it.key());
                std::error_code ec;
                if (!fs::is_regular_file(at, ec) || sha1_file(at) != sha) { left++; continue; }   // (changed or deleted: the player's)
                fs::create_directories(to_dir, ec);
                fs::path to = to_dir / fs::u8path(it.key());
                if (fs::exists(to, ec)) {
                    if (sha1_file(to) == sha) {           // (the same file there already: the top one goes)
                        fs::remove(at, ec);
                        if (!ec) { now[it.key()] = sha; moved++; }
                        continue;
                    }
                    to = free_name(to_dir, arcade::platform::utf8(to.stem()), arcade::platform::utf8(to.extension()));
                }
                fs::rename(at, to, ec);
                if (ec) { log(id + ": can't move " + arcade::shown(at) + " into " + arcade::shown(to_dir) + ": " + ec.message()); continue; }
                now[arcade::platform::utf8(to.filename())] = sha;
                moved++;
            }
        }
        const bool whole = res == "made" && !files.empty() && now.size() == files.size();
        item["files"] = now;
        item[DIR_FIELD] = wwe13_media::OPTIONS_DIR;
        if (!whole && res != "no_folder") item["hash"] = "";      // (due again: his options made in wwe13\ at the next start with the disc)
        if (now.empty() && res == "made") item["result"] = "failed";
    }
    e["moved_to_options"] = moved;
    write_record(note, e, KEY);
    rec[KEY] = std::move(e);
    log("an earlier build's Titantron videos and themes at the wrestlers' folders' top level: " + std::to_string(moved) +
        " moved into their wwe13 folders, " + std::to_string(left) + " changed or deleted by the player left as they are");
}

// Removes any WWE '13 wrestler folder previously built by this importer when its id is no longer
// listed in assets\wwe13\wrestlers.json — only when every file in the folder still matches our
// recorded SHA-1s (player-edited or custom wrestler folders are never touched).
void retire_removed_wrestlers(const fs::path& top, const fs::path& note, json& rec, const json& wj) {
    if (!wj.is_object() || !wj.contains("wrestlers") || !wj["wrestlers"].is_array()) return;
    json e = entry_in(rec, WRESTLERS_KEY);
    if (!e.contains("wrestlers") || !e["wrestlers"].is_object()) return;
    std::set<std::string> keep;
    for (const auto& w : wj["wrestlers"])
        if (w.is_object() && w.contains("id") && w["id"].is_string()) keep.insert(w["id"].get<std::string>());
    std::vector<std::string> drop;
    for (auto it = e["wrestlers"].begin(); it != e["wrestlers"].end(); ++it)
        if (!keep.count(it.key())) drop.push_back(it.key());
    if (drop.empty()) return;
    std::error_code ec;
    const fs::path coll = top / "wrestlers" / "WWE '13";
    int removed = 0;
    for (const std::string& id : drop) {
        const json& item = e["wrestlers"][id];
        const fs::path dir = coll / fs::u8path(id);
        if (fs::exists(dir, ec)) {
            if (item.is_object() && still_ours(dir, item, [](const fs::path&) { return true; })) {
                fs::remove_all(dir, ec);
                if (!ec) {
                    removed++;
                    log("wrestler " + id + ": retired from WWE '13 recipe; removed game-generated folder");
                }
            } else {
                log("wrestler " + id + ": retired from WWE '13 recipe, but folder was modified by player; left as it is");
            }
        }
        e["wrestlers"].erase(id);
    }
    if (fs::is_directory(coll, ec) && fs::is_empty(coll, ec)) {
        fs::remove(coll, ec);
    }
    if (e["wrestlers"].empty()) {
        e["state"] = "done";
        e["made"] = 0;
    }
    write_record(note, e, WRESTLERS_KEY);
    rec[WRESTLERS_KEY] = std::move(e);
    (void)removed;
}

// Makes the Titantron videos and themes for the wrestlers that are due, into
// their folders, and records each. A wrestler whose earlier files are still
// exactly what was made for him has them replaced; anything else found there
// is left alone. A report is written beside the folders it changed.
void media_part(const fs::path& top, const fs::path& note, const fs::path& disc, const std::string& game_id, const wwe13_media::Recipe& r,
                const std::map<std::string, std::string>& hashes, const std::set<std::string>& todo) {
    const std::string gid = game_id.empty() ? std::string() : " (" + game_id + ")";
    log("Titantron videos and themes from " + arcade::shown(disc) + gid + ": " + std::to_string(todo.size()) + " wrestler(s) to do");
    startup_status::say(startup_status::Kind::Making, "Titantron videos and entrance themes from " + disc.filename().string() + gid);
    update_record(note, KEY, { { "state", "failed" }, { "when", now_text() }, { "image", arcade::shown(disc) }, { "why", "stopped while making" } });

    const std::map<std::string, fs::path> folders = builtin_folders(top);
    // ([wwe13 2026-11-29] the wrestlers to do; one whose entry changed and whose wwe13\ folder still holds exactly what this
    //  made for him has those files taken away first, to be made again. Anything else there stays: then he is left alone)
    json men = entry_of(note, KEY).value("men", json::object());
    if (!men.is_object()) men = json::object();
    wwe13_media::Recipe sub = r;
    sub.men.clear();
    for (const wwe13_media::Recipe::Man& m : r.men) {
        if (!todo.count(m.builtin)) continue;
        sub.men.push_back(m);
        auto f = folders.find(m.builtin);
        const fs::path opt = f != folders.end() ? wwe13_media::options_dir(f->second) : fs::path();
        if (f != folders.end() && men.contains(m.builtin) && still_ours(opt, men[m.builtin], media_name)) {
            std::error_code ec;
            for (auto it = men[m.builtin]["files"].begin(); it != men[m.builtin]["files"].end(); ++it) fs::remove(opt / fs::u8path(it.key()), ec);
            log(m.builtin + ": his entry is due again (a newer recipe, or an earlier build's files not all as made): his wwe13 files made again");
        }
    }
    const auto t0 = std::chrono::steady_clock::now();
    wwe13_media::Report rep;
    const int threads = std::max(1, std::min(4, (int)std::thread::hardware_concurrency() / 2));
    wwe13_media::place(disc, sub, folders, rep, threads, low_priority);
    const int secs = (int)std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();

    // each one's record
    for (const wwe13_media::Outcome& o : rep.men) {
        json item = { { "hash", hashes.count(o.builtin) ? hashes.at(o.builtin) : std::string() }, { "when", now_text() },
                      { DIR_FIELD, wwe13_media::OPTIONS_DIR } };
        json files = json::object();
        if (o.video == "placed") files["titantron.bik"] = sha1_file(o.folder / "titantron.bik");
        if (o.theme == "placed") files["theme.ogg"] = sha1_file(o.folder / "theme.ogg");
        const bool bad = (!o.video.empty() && o.video != "placed") || (!o.theme.empty() && o.theme != "placed");
        item["result"] = o.folder.empty() ? "no_folder" : o.kept ? "kept" : bad ? "failed" : "made";
        item["files"] = files;
        men[o.builtin] = item;
    }

    // the report, beside the folders it changed, under a free name
    std::ostringstream t;
    t << "Titantron videos and entrance themes made by the game from your own WWE '13 disc (" << now_text() << ")\n\n"
      << "They are options, in the wwe13 folder inside each wrestler's folder. The game doesn't use them on its own: to use one,\n"
      << "move or copy titantron.bik and/or theme.ogg from <wrestler>\\wwe13\\ up into <wrestler>\\ (a theme or video file of\n"
      << "your own there is played instead of it, so take that out first).\n\n"
      << "disc:    " << arcade::shown(disc) << gid << "\n"
      << "made:    " << rep.videos << " Titantron videos (titantron.bik) and " << rep.themes << " themes (theme.ogg), in " << secs << " s\n"
      << "         " << rep.kept << " wrestler(s) left alone (their wwe13 folder already has a theme or video), " << rep.no_folder
      << " not in this game, " << rep.failed << " file(s) not made\n\n";
    for (size_t k = 0; k < rep.men.size(); k++) {
        const wwe13_media::Outcome& o = rep.men[k];
        t << "  " << o.builtin << ": ";
        if (o.folder.empty()) t << "not in this game (no folder of his)";
        else if (o.kept) t << arcade::shown(o.folder) << " already has a theme or video: left as it is";
        else {
            t << arcade::shown(o.folder) << ": ";
            const auto say = [&](const char* what, const std::string& s) { t << what << (s == "placed" ? "made" : s.empty() ? "none on the disc" : "not made (" + s + ")"); };
            say("video ", o.video);
            t << ", ";
            say("theme ", o.theme);
        }
        if (k < sub.men.size() && !sub.men[k].note.empty()) t << "  [" << sub.men[k].note << "]";
        t << "\n";
    }
    t << "\nEach wrestler is done once. The game won't make these again or change them. A newer version of the game that has more\n"
      << "wrestlers in its recipe makes theirs at its first start with the disc, still only into wwe13 folders with none there.\n"
      << "To have one made again, delete his wwe13 folder's files and his line in the \"" << KEY << "\" entry of content\\firstrun.json.\n";
    const std::string text = t.str();
    const fs::path report = free_name(top / "wrestlers", "wwe13_import_report", ".txt");
    bool report_ok = false;
    {
        std::ofstream o(report, std::ios::binary);
        o << text;
        report_ok = bool(o);
    }
    update_record(note, KEY, { { "state", "done" }, { "when", now_text() }, { "image", arcade::shown(disc) }, { "game_id", game_id },
                               { "videos", rep.videos }, { "themes", rep.themes }, { "kept", rep.kept }, { "no_folder", rep.no_folder },
                               { "failed", rep.failed }, { "report", report_ok ? report.filename().string() : std::string() }, { "why", json() },
                               { "men", men } });
    log("done in " + std::to_string(secs) + " s: " + std::to_string(rep.videos) + " videos, " + std::to_string(rep.themes) + " themes, " +
        std::to_string(rep.kept) + " left alone, " + std::to_string(rep.failed) + " not made");
    if (rep.videos || rep.themes)
        startup_status::say(startup_status::Kind::Added, std::to_string(rep.videos) + " Titantron videos and " + std::to_string(rep.themes) +
                            " entrance themes from WWE '13, as options in the wrestlers' wwe13 folders");
}

// ---- [wwe13 2026-11-28] the arenas: a folder arena each, made from the disc (wwe13_arena.cpp) ----------------------------------
// For each arena of assets\wwe13\arenas.json that is due: content\wwe13_arenas\<folder>\ with arena.json (its name, "game_arena"
// based on the No Mercy arena it plays as, its barricade: "walls", its "picture") and arena.w13, the picture the native view
// draws. A folder already there is left as it is, unless it is exactly the one this made for an older recipe entry (then it
// is made again and put in its place whole). Recorded as "wwe13_arenas" in content\firstrun.json, each arena by its folder
// name; the report is content\wwe13_arenas\wwe13_import_report.txt. Without the disc nothing is made. (Kept in content\ until
// the ARENA page offers it: the native menus and the arena's native walls come first; arenas\ is read by the mod's folder-arena
// code as it is.)
// Quantize a 128x96 RGBA Arena Select preview card into 6 x 2,576-byte CI8 TEX tiles (15,456 bytes),
// matching ri_wmarenas.cpp rr_page_tiles() and ROM file 0x4641's 16-byte CI8 TEX header.
std::vector<uint8_t> pack_preview_tiles(const std::vector<uint8_t>& img) {
    std::vector<uint8_t> out;
    out.reserve(6u * 2576u);
    auto c555 = [](int r, int g, int b) -> rr::C3 {
        return { (r * 31 + 127) / 255, (g * 31 + 127) / 255, (b * 31 + 127) / 255 };
    };
    auto p5551 = [](const rr::C3& p) -> uint16_t {
        return uint16_t((p[0] << 11) | (p[1] << 6) | (p[2] << 1) | 1);
    };
    for (int k = 0; k < 6; k++) {
        const int x0 = 64 * (k / 3), y0 = 32 * (k % 3);
        std::vector<size_t> op;
        std::vector<rr::C3> cols;
        std::vector<const uint8_t*> tile;
        tile.reserve(64 * 32);
        for (int y = 0; y < 32; y++)
            for (int x = 0; x < 64; x++)
                tile.push_back(&img[4u * (size_t(y0 + y) * 128u + size_t(x0 + x))]);
        for (size_t i = 0; i < tile.size(); i++)
            if (tile[i][3] >= 128) { op.push_back(i); cols.push_back(c555(tile[i][0], tile[i][1], tile[i][2])); }
        std::vector<rr::C3> pal;
        std::vector<rr::i64> idx;
        rr::quantise(cols, 255, pal, idx);
        std::vector<uint8_t> ci(tile.size(), 0);
        for (size_t j = 0; j < op.size(); j++) ci[op[j]] = uint8_t(idx[j] + 1);
        const size_t h0 = out.size();
        out.resize(h0 + 16u, 0u);
        out[h0 + 0] = 'T'; out[h0 + 1] = 'E'; out[h0 + 2] = 'X';
        out[h0 + 5] = 64u; out[h0 + 7] = 32u;
        out[h0 + 8] = 8u;  out[h0 + 9] = 2u;  out[h0 + 10] = 1u;
        std::vector<uint16_t> tl = { 0 };
        for (const auto& p : pal) tl.push_back(p5551(p));
        tl.resize(256, 0);
        for (uint16_t c : tl) { out.push_back(uint8_t(c >> 8)); out.push_back(uint8_t(c)); }
        out.insert(out.end(), ci.begin(), ci.end());
    }
    return out;
}

// Makes the arenas that are due from the disc's arena pack: reads and checks
// the pack (and the stands' files for arenas that have stands), builds each
// arena's folder, and records each result.
void arenas_part(const fs::path& top, const fs::path& note, const fs::path& disc, const std::string& game_id, const json& j,
                 const std::map<std::string, std::string>& hashes, const std::set<std::string>& todo, const json& sj,
                 const wwe13_signs::ExtraSigns* extra_signs) {
    if (!j.contains("arenas") || !j["arenas"].is_array() || !j.contains("pack")) { log("arenas.json isn't a recipe"); return; }
    const std::string gid = game_id.empty() ? std::string() : " (" + game_id + ")";
    startup_status::say(startup_status::Kind::Making, "arenas from " + disc.filename().string() + gid);
    update_record(note, ARENAS_KEY, { { "state", "failed" }, { "when", now_text() }, { "image", arcade::shown(disc) }, { "why", "stopped while making" } });
    std::string why;
    std::unique_ptr<wwe13_media::Source> src = wwe13_media::Source::open(disc, why);
    std::vector<uint8_t> pack;
    const std::string pack_path = j["pack"].value("file", std::string());
    if (!src || !src->read(pack_path, pack, why)) { log("the arena pack: " + why); update_record(note, ARENAS_KEY, { { "state", "failed" }, { "when", now_text() }, { "why", why } }); return; }
    json items = entry_of(note, ARENAS_KEY).value("arenas", json::object());
    if (!items.is_object()) items = json::object();
    {
        if (pack.size() != j["pack"].value("bytes", uint64_t(0)) || sha1_hex(pack.data(), pack.size()) != j["pack"].value("sha1", std::string())) {
            log(pack_path + " isn't the expected file (another version of the disc?): no arenas made");
            for (const std::string& id : todo) items[id] = { { "hash", hashes.count(id) ? hashes.at(id) : std::string() }, { "when", now_text() }, { "result", "not_this_disc" } };
            update_record(note, ARENAS_KEY, { { "state", "done" }, { "when", now_text() }, { "image", arcade::shown(disc) }, { "made", 0 },
                                              { "why", "the arena pack isn't the expected one" }, { "arenas", items } });
            return;
        }
    }
    auto names = [&](const char* key) { std::vector<std::string> v; if (j.contains(key) && j[key].is_array()) for (const auto& x : j[key]) if (x.is_string()) v.push_back(x.get<std::string>()); return v; };
    // [wwe13crowd step 4] the stands' files (the recipe's "stands": the program, the motions, the audience's tables), read when an
    // arena that has stands is due, each checked as the pack is (its size and SHA-1)
    std::map<std::string, std::vector<uint8_t>> stand_files;
    std::string stands_why;
    auto stands_files = [&]() -> bool {
        if (!stand_files.empty()) return true;
        if (!stands_why.empty()) return false;
        if (!j.contains("stands") || !j["stands"].is_object()) { stands_why = "the recipe has no \"stands\" files"; return false; }
        for (const char* key : { "program", "motions", "audience" }) {
            const json e = j["stands"].value(key, json());
            const std::string path = e.is_object() ? e.value("file", std::string()) : std::string();
            std::vector<uint8_t> b;
            std::string w;
            if (path.empty() || !src->read(path, b, w)) { stands_why = (path.empty() ? std::string(key) : path) + ": " + (w.empty() ? "not in the recipe" : w); stand_files.clear(); return false; }
            if (b.size() != e.value("bytes", uint64_t(0)) || sha1_hex(b.data(), b.size()) != e.value("sha1", std::string())) {
                stands_why = path + " isn't the expected file (another version of the disc?)"; stand_files.clear(); return false;
            }
            stand_files[key] = std::move(b);
        }
        return true;
    };
    std::ostringstream t;
    t << "Arenas made by the game from your own WWE '13 disc (" << now_text() << ")\n\ndisc: " << arcade::shown(disc) << gid << "\n\n";
    int made = 0, kept = 0, failed = 0;
    std::error_code ec;
    // Extract the WWE '13 announce swivel chair once into content\wwe13_arenas\chair.w13 (for JR & King in all arenas)
    {
        const fs::path chair_path = top / "content" / "wwe13_arenas" / "chair.w13";
        if (!fs::is_regular_file(chair_path, ec) || !todo.empty()) {
            wwe13_arena::LightRules lr;
            std::string cw;
            std::vector<uint8_t> cb;
            if (stands_files() && wwe13_arena::light_rules(stand_files["program"], lr, cw) && wwe13_arena::make_chair(pack, lr, cb, cw)) {
                fs::create_directories(chair_path.parent_path(), ec);
                const fs::path tmp = chair_path.string() + ".part";
                bool cok = false;
                { std::ofstream o(tmp, std::ios::binary); o.write(reinterpret_cast<const char*>(cb.data()), std::streamsize(cb.size())); cok = bool(o); }
                if (cok) { fs::remove(chair_path, ec); fs::rename(tmp, chair_path, ec); cok = !ec; }
                if (!cok) fs::remove(tmp, ec);
                else log("chair.w13: made (" + std::to_string(cb.size()) + " bytes)");
            } else {
                log("chair.w13: not made (" + (stands_why.empty() ? cw : stands_why) + ")");
            }
        }
    }
    std::vector<uint8_t> evtmov_pack;
    bool evtmov_loaded = false;
    auto get_evtmov = [&]() -> const std::vector<uint8_t>& {
        if (!evtmov_loaded) {
            evtmov_loaded = true;
            std::string ew;
            if (!src->read("pac/evt/evtmov.pac", evtmov_pack, ew)) evtmov_pack.clear();
        }
        return evtmov_pack;
    };
    const wwe13_arena::WwfLogos wwf_logos = load_wwf_logos(top);
    for (const auto& a : j["arenas"]) {
        const std::string folder = a.value("folder", std::string()), name = a.value("name", std::string());
        if (folder.empty() || name.empty() || !todo.count(folder)) continue;
        json item = { { "hash", hashes.count(folder) ? hashes.at(folder) : std::string() }, { "when", now_text() }, { "files", json::object() } };
        const fs::path dir = top / "content" / "wwe13_arenas" / fs::u8path(folder);
        const bool again = fs::exists(dir, ec) && (arena_needs_walk_upgrade(dir) ||
            (items.contains(folder) && still_ours(dir, items[folder], [](const fs::path& p) { return is_generated_arena_file(arcade::platform::utf8(p.filename())); })));
        if (fs::exists(dir, ec) && !again) {
            t << "  " << name << ": " << arcade::shown(dir) << " is already there: left as it is\n";
            kept++; item["result"] = "kept"; items[folder] = item;
            continue;
        }
        wwe13_arena::Recipe r;
        r.stage = a.value("stage", std::string());
        r.scale = a.value("scale", 0.836);
        r.skip = names("skip"); r.crowd = names("crowd");
        r.screens = names("screens");      // (wwe13crowd step 13: the stage's movie screens, for the Titantron's video)
        r.mini_still = a.value("mini_still", std::string());
        // (wwe13crowd step 7.2) the far crowd: its pictures not made, its places the card crowd's (the recipe's "far_tier")
        // Gate on stands=true so empty arenas without stands (e.g. Halftime Heat 0048) keep their empty bleacher geometry.
        if (a.value("stands", false) && j.contains("far_tier") && j["far_tier"].is_object()) {
            const json& ft = j["far_tier"];
            if (ft.contains("pictures") && ft["pictures"].is_array()) for (const auto& x : ft["pictures"]) if (x.is_string()) r.far_tier.push_back(x.get<std::string>());
            r.seat_picture = ft.value("seat_picture", std::string());
        }
        if (a.contains("fit") && a["fit"].is_object()) {
            const auto& f = a["fit"];
            if (f.contains("w13_ramp") && f["w13_ramp"].size() == 3) { r.fit.w13_foot = f["w13_ramp"][0]; r.fit.w13_top = f["w13_ramp"][1]; r.fit.w13_height = f["w13_ramp"][2]; }
            if (f.contains("nm_ramp") && f["nm_ramp"].size() == 3) { r.fit.nm_foot = f["nm_ramp"][0]; r.fit.nm_top = f["nm_ramp"][1]; r.fit.nm_height = f["nm_ramp"][2]; }
            if (f.contains("aisle_z") && f["aisle_z"].size() == 2) { r.fit.aisle_min = f["aisle_z"][0]; r.fit.aisle_max = f["aisle_z"][1]; }
            if (f.contains("stage_back") && f["stage_back"].size() == 2) { r.fit.w13_back = f["stage_back"][0]; r.fit.nm_back = f["stage_back"][1]; }
        } else r.fit_aisle = false;
        // (wwe13scale 2026-11-30) the arena's own walk, made from its own pieces: its aisle where it stands (no "fit"), the walk's
        // mouth at its barricade's face, the aisle's half width there, the aisle walkable to the end of its rails, the door at the
        // stage's back the based-on arena's stage area has (mod gen/arenas_walls.py DOOR_ID)
        if (a.contains("walk") && a["walk"].is_object()) {
            static const int door_ids[10] = { 306, 357, 95, 288, 218, 266, 402, 340, 231, 373 };
            const auto& w = a["walk"];
            const int based = a.value("based_on", 0);
            r.walk = true; r.fit_aisle = false;
            if (w.contains("aisle_z") && w["aisle_z"].size() == 2) { r.walk_min = w["aisle_z"][0]; r.walk_max = w["aisle_z"][1]; }
            r.walk_p.mouth_z = w.value("mouth_z", 530); r.walk_p.aisle_x = w.value("aisle_x", 140);
            r.walk_p.door_line = w.value("door_line", 800);
            r.walk_p.door_id = based >= 0 && based < 10 ? door_ids[based] : 0;
            r.walk_p.x_max = w.value("x_max", 0);
        }
        // (wwe13crowd 2026-12-01) WWE '13's own rules for the stage's pieces, from its program (the stands' "program"): which
        // parts are the stage's models, where its barricade's corners stand (wwe13_arena::stage_rules); how it lights them in a match
        // (wwe13_arena::light_rules)
        if (!stands_files() || !wwe13_arena::stage_rules(stand_files["program"], r.rules, why) || !wwe13_arena::light_rules(stand_files["program"], r.light, why)) {
            if (!stands_why.empty()) why = stands_why;
            t << "  " << name << ": not made (" << why << ")\n";
            failed++; item["result"] = "failed"; items[folder] = item;
            continue;
        }
        // (wwe13crowd step 9) WWE '13's ring art on No Mercy's ring (the recipe's top-level "ring": No Mercy's mat edge and height, its
        // posts, its ropes' corner and heights; how WWE '13 builds its ring read from its program, wwe13_arena::ring_rules). An arena
        // whose ring can't be made is made without it: No Mercy's ring art stays.
        std::string ring_line;
        if (j.contains("ring") && j["ring"].is_object()) {
            const json& g = j["ring"];
            auto num = [&](const json& v, double& out) { if (v.is_number()) out = v.get<double>(); };
            if (g.contains("mat") && g["mat"].is_array() && g["mat"].size() == 2) { num(g["mat"][0], r.ring_art.mat_edge); num(g["mat"][1], r.ring_art.mat_height); }
            num(g.value("post", json()), r.ring_art.post);
            num(g.value("rope_corner", json()), r.ring_art.rope_corner);
            if (g.contains("ropes") && g["ropes"].is_array() && g["ropes"].size() == 3) for (size_t k = 0; k < 3; k++) num(g["ropes"][k], r.ring_art.ropes[k]);
            std::string rw;
            if (wwe13_arena::ring_rules(stand_files["program"], r.ring_prog, rw)) r.ring_art.on = true;
            else ring_line = "No Mercy's (" + rw + ")";
        }
        // (wwe13crowd step 7.3) the ring area round No Mercy's ring (the recipe's "ring_fit")
        if (a.contains("ring_fit") && a["ring_fit"].is_object()) {
            const auto& g = a["ring_fit"];
            r.ring.on = true;
            if (g.contains("ring") && g["ring"].size() == 2) { r.ring.ring_w13 = g["ring"][0]; r.ring.ring_nm = g["ring"][1]; }
            if (g.contains("outer") && g["outer"].size() == 3) { r.ring.outer_x = g["outer"][0]; r.ring.outer_zp = g["outer"][1]; r.ring.outer_zm = g["outer"][2]; }
            r.ring.aisle = g.value("aisle", 200.0); r.ring.height = g.value("height", 150.0);
        }
        r.wwf_logos = wwf_logos;
        wwe13_arena::WalkInput wi;
        wwe13_arena::Barricade barricade;
        nlohmann::json walk;
        std::vector<uint8_t> pic;
        size_t tris = 0;
        std::string far_rows;
        wwe13_arena::RingMade ring_made;
        if (!wwe13_arena::make_picture(pack, r, pic, why, &tris, r.walk ? &wi : nullptr, &far_rows, &ring_made, a.contains("walls") ? &barricade : nullptr)
            || (r.walk && !wwe13_walk::make(wi.set, wi.crowd, r.walk_p, walk, why, &wi.screens))) {
            t << "  " << name << ": not made (" << why << ")\n";
            failed++; item["result"] = "failed"; items[folder] = item;
            continue;
        }
        // the folder: written under a temporary name, then put in place whole (never half a folder); one made for an older
        // recipe entry moved aside first and deleted after
        const fs::path part = top / "content" / "wwe13_arenas" / fs::u8path("_" + folder + ".part");
        const fs::path old = top / "content" / "wwe13_arenas" / fs::u8path("_" + folder + ".old");
        fs::remove_all(part, ec);
        fs::create_directories(part, ec);
        json aj = { { "name", name }, { "based_on", a.value("based_on", 0) }, { "game_arena", true }, { "picture", "arena.w13" },
                    { "about", "Made by the game from your own WWE '13 disc (" + now_text() + "): delete this folder to have it gone. Changed, it is "
                               "yours: the game won't change it again." } };
        if (a.contains("walls")) aj["walls"] = a["walls"];
        if (!barricade.segs.empty() && barricade.back >= 0) {
            json segs = json::array();
            for (const auto& s : barricade.segs) segs.push_back({ s[0], s[1], s[2], s[3] });
            aj["barricade"] = { { "back", barricade.back }, { "segs", segs } };
        }
        if (r.walk) aj["walk"] = walk;
        // (wwe13crowd step 9) its own ring art: the ring's pieces are in its picture; No Mercy's ropes take these colours
        if (ring_made.made) {
            json ropes = json::array();
            for (const auto& c : ring_made.ropes) ropes.push_back({ c[0], c[1], c[2] });
            json corners = json::array();
            for (const auto& c : ring_made.corners) corners.push_back({ c[0], c[1], c[2] });
            aj["ring"] = { { "ropes", ropes }, { "corners", corners } };
            ring_line = "WWE '13's mat, aprons, posts, pads and turnbuckles on No Mercy's ring; No Mercy's ropes in WWE '13's rope colour";
        } else if (r.ring_art.on) {
            ring_line = "No Mercy's (" + ring_made.why + ")";
            log(name + ": its ring: " + ring_line);
        }
        // [wwe13crowd step 4] its stands: WWE '13's bowl crowd (wwe13_stands.cpp) -- the seats, the audience bodies and their
        // pictures, the motions and the chooser's tables, from the disc; an arena whose stands can't be made is made without them
        std::vector<uint8_t> stands;
        std::string stands_line;
        if (a.value("stands", false)) {
            std::string w;
            if (!stands_files() || !wwe13_stands::make_file(stand_files["program"], pack, stand_files["motions"], stand_files["audience"], r.stage, r.scale, stands, w, &stands_line, far_rows)) {
                stands.clear();
                stands_line = "its crowd not made (" + (stands_why.empty() ? w : stands_why) + ")";
                log(name + ": " + stands_line);
            } else aj["stands"] = "stands.w13d";
        }
        // [wwe13crowd step 12] its crowd's signs (wwe13_signs.cpp): WWE '13's sign pictures for the ringside fans, as the recipe
        // assets\wwe13\signs.json lets them be held; with the stands only
        std::vector<uint8_t> signs;
        std::string signs_line;
        if (!stands.empty()) {
            std::string w;
            if (!sj.is_object()) signs_line = "none (the game has no signs recipe)";
            else if (!wwe13_signs::make_file(stand_files["program"], pack, stand_files["audience"], r.stage, sj, signs, w, &signs_line, &wwf_logos, extra_signs)) {
                signs.clear();
                signs_line = "not made (" + w + ")";
                log(name + ": its signs " + signs_line);
            } else aj["signs"] = "signs.w13g";
        }
        // Stock arena secondary stage screen movies from pac/evt/evtmov.pac:
        // MOV/M<stage> -> stage_wall.bik (128x64 header/wall/minitron atlas)
        // MVAB/M<stage> -> stage_banner.bik (512x16 scrolling LED ribbon/banner)
        std::vector<uint8_t> stage_wall_bik, stage_banner_bik;
        if (r.stage.size() >= 3) {
            const std::string mkey = "M" + r.stage.substr(r.stage.size() - 3);
            const auto& em = get_evtmov();
            if (slice_evtmov(em, "MOV", mkey, stage_wall_bik)) aj["stage_wall"] = "stage_wall.bik";
            if (slice_evtmov(em, "MVAB", mkey, stage_banner_bik)) aj["stage_banner"] = "stage_banner.bik";
        }
        const std::string ajt = aj.dump(1) + "\n";
        std::vector<uint8_t> preview_bin;
        {
            std::vector<uint8_t> rgba;
            std::string pw;
            const std::string logo = a.value("preview_logo", std::string());
            if (wwe13_arena::render_preview(pack, r.stage, pic, logo, &ring_made, rgba, pw) && rgba.size() == 128u * 96u * 4u)
                preview_bin = pack_preview_tiles(rgba);
            else if (!pw.empty())
                log(name + ": preview not made (" + pw + ")");
        }
        bool ok = true;
        { std::ofstream o(part / "arena.json", std::ios::binary); o << ajt; ok = ok && bool(o); }
        { std::ofstream o(part / "arena.w13", std::ios::binary); o.write(reinterpret_cast<const char*>(pic.data()), std::streamsize(pic.size())); ok = ok && bool(o); }
        if (!stands.empty()) { std::ofstream o(part / "stands.w13d", std::ios::binary); o.write(reinterpret_cast<const char*>(stands.data()), std::streamsize(stands.size())); ok = ok && bool(o); }
        if (!signs.empty()) { std::ofstream o(part / "signs.w13g", std::ios::binary); o.write(reinterpret_cast<const char*>(signs.data()), std::streamsize(signs.size())); ok = ok && bool(o); }
        if (!stage_wall_bik.empty()) { std::ofstream o(part / "stage_wall.bik", std::ios::binary); o.write(reinterpret_cast<const char*>(stage_wall_bik.data()), std::streamsize(stage_wall_bik.size())); ok = ok && bool(o); }
        if (!stage_banner_bik.empty()) { std::ofstream o(part / "stage_banner.bik", std::ios::binary); o.write(reinterpret_cast<const char*>(stage_banner_bik.data()), std::streamsize(stage_banner_bik.size())); ok = ok && bool(o); }
        if (!preview_bin.empty()) { std::ofstream o(part / "preview.bin", std::ios::binary); o.write(reinterpret_cast<const char*>(preview_bin.data()), std::streamsize(preview_bin.size())); ok = ok && bool(o); }
        if (ok && again) ok = copy_extra_arena_files(dir, part);
        if (ok && again) { fs::remove_all(old, ec); fs::rename(dir, old, ec); ok = !ec; }
        if (ok && !fs::exists(dir, ec)) { fs::rename(part, dir, ec); ok = !ec; }
        else ok = false;
        if (again) { if (ok) fs::remove_all(old, ec); else if (!fs::exists(dir, ec)) fs::rename(old, dir, ec); }
        if (!ok) {
            fs::remove_all(part, ec);
            t << "  " << name << ": not made (can't write " << arcade::shown(dir) << ")\n";
            failed++; item["result"] = "failed"; items[folder] = item;
            continue;
        }
        t << "  " << name << ": " << arcade::shown(dir) << " -- WWE '13's stage " << r.stage << ", " << tris << " triangles" << (again ? " (made again: its recipe changed)" : "") << "\n";
        if (!stands_line.empty()) t << "    its stands: " << stands_line << "\n";
        if (!signs_line.empty()) t << "    its crowd's signs: " << signs_line << "\n";
        if (!ring_line.empty()) t << "    its ring: " << ring_line << "\n";
        made++;
        item["result"] = "made";
        item["files"] = { { "arena.json", sha1_text(ajt) }, { "arena.w13", sha1_hex(pic.data(), pic.size()) } };
        if (!stands.empty()) item["files"]["stands.w13d"] = sha1_hex(stands.data(), stands.size());
        if (!signs.empty()) item["files"]["signs.w13g"] = sha1_hex(signs.data(), signs.size());
        if (!stage_wall_bik.empty()) item["files"]["stage_wall.bik"] = sha1_hex(stage_wall_bik.data(), stage_wall_bik.size());
        if (!stage_banner_bik.empty()) item["files"]["stage_banner.bik"] = sha1_hex(stage_banner_bik.data(), stage_banner_bik.size());
        if (!preview_bin.empty()) item["files"]["preview.bin"] = sha1_hex(preview_bin.data(), preview_bin.size());
        items[folder] = item;
    }
    t << "\nEach arena is made once. The game won't make it again or change it. A newer version of the game with more arenas in\n"
      << "its recipe makes those at its first start with the disc. To have one made again, delete its folder and its line in the\n"
      << "\"" << ARENAS_KEY << "\" entry of content\\firstrun.json.\n";
    const fs::path report = free_name(top / "content" / "wwe13_arenas", "wwe13_import_report", ".txt");
    bool report_ok = false;
    { std::ofstream o(report, std::ios::binary); o << t.str(); report_ok = bool(o); }
    update_record(note, ARENAS_KEY, { { "state", "done" }, { "when", now_text() }, { "image", arcade::shown(disc) }, { "game_id", game_id }, { "made", made },
                                      { "kept", kept }, { "failed", failed }, { "report", report_ok ? report.filename().string() : std::string() },
                                      { "why", json() }, { "arenas", items } });
    // Fresh full WWE '13 arena builds already patch WWF logos inline into every Attitude Era stage and sign;
    // stamp WWF_LOGOS_KEY now so Launch #2 doesn't redundantly rebuild all 22 Attitude Era arenas.
    if (failed == 0 && made > 0 && todo.count("raw_is_war_98_wwe13") &&
        j.contains("arenas") && j["arenas"].is_array() && todo.size() >= j["arenas"].size()) {
        update_record(note, WWF_LOGOS_KEY, { { "state", "done" }, { "version", WWF_LOGOS_VERSION },
                                             { "when", now_text() }, { "image", arcade::shown(disc) }, { "game_id", game_id },
                                             { "updated", made }, { "failed", 0 } });
    }
    log("arenas: " + std::to_string(made) + " made, " + std::to_string(kept) + " left as they were, " + std::to_string(failed) + " not made");
    if (made) startup_status::say(startup_status::Kind::Added, std::to_string(made) + (made == 1 ? " arena" : " arenas") + " from WWE '13");
}

// Makes the wrestler models that are due from the disc's character packs,
// each into his own folder, and records each result.
void wrestlers_part(const fs::path& top, const fs::path& note, const fs::path& disc, const std::string& game_id, const json& j,
                    const std::map<std::string, std::string>& hashes, const std::set<std::string>& todo) {
    if (!j.contains("wrestlers") || !j["wrestlers"].is_array()) { log("wrestlers.json isn't a recipe"); return; }
    const std::string gid = game_id.empty() ? std::string() : " (" + game_id + ")";
    startup_status::say(startup_status::Kind::Making, "wrestlers from " + disc.filename().string() + gid);
    update_record(note, WRESTLERS_KEY, { { "state", "failed" }, { "when", now_text() }, { "image", arcade::shown(disc) }, { "why", "stopped while making" } });
    std::string why;
    std::unique_ptr<wwe13_media::Source> src = wwe13_media::Source::open(disc, why);
    if (!src) {
        log("wrestlers: can't open disc: " + why);
        update_record(note, WRESTLERS_KEY, { { "state", "failed" }, { "when", now_text() }, { "why", why } });
        return;
    }
    json items = entry_of(note, WRESTLERS_KEY).value("wrestlers", json::object());
    if (!items.is_object()) items = json::object();
    std::map<std::string, std::vector<uint8_t>> pac_cache;
    std::vector<std::string> pac_order;
    auto read_cached = [&](const std::string& p, std::vector<uint8_t>& out, std::string& w) -> bool {
        auto it = pac_cache.find(p);
        if (it != pac_cache.end()) { out = it->second; return true; }
        if (!src->read(p, out, w)) return false;
        while (pac_order.size() >= 2u) {
            pac_cache.erase(pac_order.front());
            pac_order.erase(pac_order.begin());
        }
        pac_cache[p] = out;
        pac_order.push_back(p);
        return true;
    };
    int made = 0, kept = 0, failed = 0;
    std::error_code ec;
    const fs::path coll = top / "wrestlers" / "WWE '13";
    fs::create_directories(coll, ec);
    for (const auto& w : j["wrestlers"]) {
        const std::string id = w.value("id", std::string());
        const std::string name = w.value("name", std::string());
        if (id.empty() || name.empty() || !todo.count(id)) continue;
        json item = { { "hash", hashes.count(id) ? hashes.at(id) : std::string() }, { "when", now_text() }, { "files", json::object() } };
        const fs::path dir = coll / fs::u8path(id);
        const bool again = fs::exists(dir, ec) && items.contains(id) && still_ours(dir, items[id], [](const fs::path&) { return true; });
        if (fs::exists(dir, ec) && !again) {
            kept++; item["result"] = "kept"; items[id] = item;
            log("wrestler " + id + ": already there, left as it is");
            continue;
        }
        const fs::path part = coll / fs::u8path("_" + id + ".part");
        const fs::path old  = coll / fs::u8path("_" + id + ".old");
        fs::remove_all(part, ec);
        fs::create_directories(part, ec);
        json files = json::object();
        bool ok = true;
        auto write_bin = [&](const std::string& fname, const std::vector<uint8_t>& data) -> bool {
            std::ofstream o(part / fs::u8path(fname), std::ios::binary);
            o.write(reinterpret_cast<const char*>(data.data()), std::streamsize(data.size()));
            if (!o) return false;
            files[fname] = sha1_hex(data.data(), data.size());
            return true;
        };
        // 1. Character PAC -> .w13w skinned models
        const std::string pac_path = w.value("pac", std::string());
        const float scale = w.value("scale", 0.95f);
        std::vector<uint8_t> ch_pac;
        std::string err;
        if (pac_path.empty() || !src->read(pac_path, ch_pac, err)) {
            log("wrestler " + id + ": " + pac_path + ": " + err);
            ok = false;
        }
        if (ok && w.contains("attires") && w["attires"].is_array()) {
            for (const auto& att : w["attires"]) {
                const std::string fname = att.value("file", std::string());
                const std::string entry = att.value("entry", std::string());
                if (fname.empty() || entry.empty()) continue;
                std::vector<uint8_t> w13w;
                if (!wwe13_wrestler::build_from_pac(ch_pac, entry, scale, w13w, err)) {
                    log("wrestler " + id + " attire " + entry + ": " + err);
                    ok = false; break;
                }
                if (!write_bin(fname, w13w)) { ok = false; break; }
                log("wrestler " + id + ": built " + fname + " (" + std::to_string(w13w.size()) + " bytes)");
            }
        }
        // 2. Portrait (menuHD.pac -> photo.bin)
        if (ok && w.contains("portrait_pac")) {
            std::vector<uint8_t> menu_pac, photo;
            const std::string mp = w.value("portrait_pac", std::string());
            if (read_cached(mp, menu_pac, err) &&
                wwe13_wrestler::make_photo_bin(menu_pac, w.value("portrait_group", "SSFA"), w.value("portrait_entry", std::string()), photo, err)) {
                write_bin("photo.bin", photo);
            } else {
                log("wrestler " + id + ": photo.bin warning: " + err);
            }
        }
        // 3. Titantron video (movies/titantron/NNN.bik -> titantron.bik) + walltron/banner from pac/evt/evtmov.pac
        if (ok && w.contains("titantron") && w["titantron"].is_string()) {
            std::vector<uint8_t> bik;
            const std::string tp = w["titantron"].get<std::string>();
            if (src->read(tp, bik, err)) write_bin("titantron.bik", bik);
            else log("wrestler " + id + ": titantron warning: " + err);
        }
        if (ok) {
            const int wid = w.value("wwe13_id", 0);
            if (wid > 0 && wid < 1000) {
                char mk[16]; std::snprintf(mk, sizeof mk, "M%03d", wid);
                std::vector<uint8_t> evtmov, wbik, bbik;
                if (read_cached("pac/evt/evtmov.pac", evtmov, err)) {
                    if (slice_evtmov(evtmov, "MVSW", mk, wbik)) write_bin("walltron.bik", wbik);
                    if (slice_evtmov(evtmov, "MVSB", mk, bbik)) write_bin("banner.bik", bbik);
                }
            }
        }
        // 4. Entrance theme (sound/Music.pck stream -> theme.ogg)
        if (ok && w.contains("theme_stream") && w["theme_stream"].is_number_unsigned()) {
            const uint32_t sid = w["theme_stream"].get<uint32_t>();
            std::vector<uint8_t> wem;
            std::vector<float> pcm;
            int rate = 0, ch = 0;
            if (src->music(sid, wem, err) && comm_build::wem_decode_float(wem.data(), wem.size(), pcm, rate, ch, err) && ch > 0) {
                const std::vector<uint8_t> ogg = wwe13_media::encode_ogg(pcm.data(), pcm.size() / size_t(ch), ch, rate, 0.5f);
                if (!ogg.empty()) write_bin("theme.ogg", ogg);
                else log("wrestler " + id + ": theme encode failed");
            } else {
                log("wrestler " + id + ": theme warning: " + err);
            }
        }
        // 5. wrestler.json
        if (ok) {
            json wj_out = {
                { "id", id },
                { "name", name },
                { "short_name", w.value("short_name", name) },
                { "nick", w.value("nick", std::string()) },
                { "based_on", w.value("based_on", "chris_jericho") },
                { "class", w.value("class", "wrestler") },
                { "height", w.value("height", 14) },
                { "weight", w.value("weight", 118) },
                { "wwe13_models", w.value("wwe13_models", json::array()) },
                { "entrance_model", w.value("entrance_model", std::string()) },
                { "source", { { "game", "WWE '13" }, { "wwe13_id", w.value("wwe13_id", 0) } } },
                { "about", "Made by the game from your own WWE '13 disc (" + now_text() + "): delete this folder to remove him." }
            };
            const std::string wjt = wj_out.dump(1) + "\n";
            std::ofstream o(part / "wrestler.json", std::ios::binary);
            o << wjt;
            if (o) files["wrestler.json"] = sha1_text(wjt);
            else ok = false;
        }
        if (ok && again) { fs::remove_all(old, ec); fs::rename(dir, old, ec); ok = !ec; }
        if (ok && !fs::exists(dir, ec)) { fs::rename(part, dir, ec); ok = !ec; }
        else ok = false;
        if (again) { if (ok) fs::remove_all(old, ec); else if (!fs::exists(dir, ec)) fs::rename(old, dir, ec); }
        if (!ok) {
            fs::remove_all(part, ec);
            failed++; item["result"] = "failed"; items[id] = item;
            log("wrestler " + id + ": failed");
        } else {
            made++; item["result"] = "made"; item["files"] = files; items[id] = item;
            log("wrestler " + id + ": wrote " + arcade::shown(dir));
        }
    }
    update_record(note, WRESTLERS_KEY, { { "state", "done" }, { "when", now_text() }, { "image", arcade::shown(disc) }, { "game_id", game_id },
                                         { "made", made }, { "kept", kept }, { "failed", failed }, { "why", json() }, { "wrestlers", items } });
    log("wrestlers: " + std::to_string(made) + " made, " + std::to_string(kept) + " kept, " + std::to_string(failed) + " failed");
    if (made) startup_status::say(startup_status::Kind::Added, std::to_string(made) + (made == 1 ? " wrestler" : " wrestlers") + " from WWE '13");
}

// Extracts per-wrestler Walltron (MVSW/M<id>) and LED Banner (MVSB/M<id>) movies from pac/evt/evtmov.pac
// into built-in wrestlers' wwe13\ folders without overwriting any player-supplied files.
void stage_movies_part(const fs::path& top, const fs::path& note, const fs::path& disc, const std::string& game_id, const json& mj) {
    std::string why;
    std::unique_ptr<wwe13_media::Source> src = wwe13_media::Source::open(disc, why);
    if (!src) { log("stage_movies: can't open disc: " + why); return; }
    std::vector<uint8_t> evtmov;
    if (!src->read("pac/evt/evtmov.pac", evtmov, why)) { log("stage_movies: " + why); return; }
    const std::map<std::string, fs::path> folders = builtin_folders(top);
    int walls = 0, banners = 0;
    std::error_code ec;
    // Built-in Attitude Era superstars whose modern WWE '13 counterparts have dedicated MVSW/MVSB stage videos.
    static const std::map<std::string, int> modern_stage_id = {
        { "the_rock",      100 },
        { "triple_h",      102 },
        { "chris_jericho", 104 },
        { "kane",          107 },
        { "edge",          110 },
        { "big_show",      125 },
        { "christian",     276 },
    };
    if (mj.contains("men") && mj["men"].is_array()) {
        for (const auto& m : mj["men"]) {
            if (!m.is_object() || !m.contains("builtin") || !m["builtin"].is_string()) continue;
            const std::string sid = m["builtin"].get<std::string>();
            auto fit = folders.find(sid);
            if (fit == folders.end()) continue;
            int wid = 0;
            if (m.contains("titantron") && m["titantron"].is_object() && m["titantron"].contains("file") && m["titantron"]["file"].is_string()) {
                const std::string stem = fs::path(m["titantron"]["file"].get<std::string>()).stem().string();
                wid = std::atoi(stem.c_str());
            }
            const auto mit = modern_stage_id.find(sid);
            const int alt_wid = (mit != modern_stage_id.end()) ? mit->second : 0;
            if ((wid <= 0 || wid >= 1000) && alt_wid <= 0) continue;
            const fs::path wdir = fit->second / wwe13_media::OPTIONS_DIR;
            auto put_if_missing = [&](const char* tag, const char* fname, int& counter) {
                std::vector<uint8_t> bik;
                bool found = false;
                if (wid > 0 && wid < 1000) {
                    char mk[16]; std::snprintf(mk, sizeof mk, "M%03d", wid);
                    found = slice_evtmov(evtmov, tag, mk, bik);
                }
                if (!found && alt_wid > 0 && alt_wid != wid) {
                    char mk[16]; std::snprintf(mk, sizeof mk, "M%03d", alt_wid);
                    found = slice_evtmov(evtmov, tag, mk, bik);
                }
                if (!found) return;
                fs::create_directories(wdir, ec);
                const fs::path dst = wdir / fname;
                if (fs::exists(dst, ec)) return;
                const fs::path tmp = wdir / (std::string(fname) + ".part");
                { std::ofstream o(tmp, std::ios::binary); o.write(reinterpret_cast<const char*>(bik.data()), std::streamsize(bik.size())); }
                fs::rename(tmp, dst, ec);
                if (!ec) counter++; else fs::remove(tmp, ec);
            };
            put_if_missing("MVSW", "walltron.bik", walls);
            put_if_missing("MVSB", "banner.bik", banners);
        }
    }
    update_record(note, "wwe13_stage_movies", { { "state", "done" }, { "version", 2 }, { "when", now_text() }, { "image", arcade::shown(disc) },
                                                { "game_id", game_id }, { "walls", walls }, { "banners", banners } });
    log("stage_movies: extracted " + std::to_string(walls) + " walltron and " + std::to_string(banners) + " banner videos for built-in wrestlers");
}

// Makes the entrance smoke effect file from the disc's particle pack.
void fx_part(const fs::path& top, const fs::path& disc) {
    std::string why;
    std::unique_ptr<wwe13_media::Source> src = wwe13_media::Source::open(disc, why);
    std::vector<uint8_t> prtcls, w13f;
    if (!src || !src->read("pac/prtcls.pac", prtcls, why)) { log("entrance smoke fx: " + why); return; }
    if (!wwe13_arena::make_smoke_fx(prtcls, w13f, why)) { log("entrance smoke fx: " + why); return; }
    std::error_code ec;
    const fs::path dir = top / "content" / "wwe13_fx";
    fs::create_directories(dir, ec);
    const fs::path tmp = dir / "smoke.w13f.part", dst = dir / "smoke.w13f";
    { std::ofstream o(tmp, std::ios::binary); o.write(reinterpret_cast<const char*>(w13f.data()), std::streamsize(w13f.size())); }
    fs::rename(tmp, dst, ec);
    if (!ec) log("entrance smoke fx: wrote " + arcade::shown(dst) + " (" + std::to_string(w13f.size()) + " bytes)");
}

// Extracts authentic WWE '13 Hell in a Cell textures (cage_ami, cell_hone, cell_pipe) from
// pac/bg/bg.pac -> STG/CELL into content/wwe13_fx/cell.w13c (Round 9 Item 2).
void cell_fx_part(const fs::path& top, const fs::path& disc) {
    std::string why;
    std::unique_ptr<wwe13_media::Source> src = wwe13_media::Source::open(disc, why);
    std::vector<uint8_t> bg_pac, w13c;
    if (!src || !src->read("pac/bg/bg.pac", bg_pac, why)) { log("hiac cell fx: " + why); return; }
    if (!wwe13_arena::make_cell_fx(bg_pac, w13c, why)) { log("hiac cell fx: " + why); return; }
    std::error_code ec;
    const fs::path dir = top / "content" / "wwe13_fx";
    fs::create_directories(dir, ec);
    const fs::path tmp = dir / "cell.w13c.part", dst = dir / "cell.w13c";
    { std::ofstream o(tmp, std::ios::binary); o.write(reinterpret_cast<const char*>(w13c.data()), std::streamsize(w13c.size())); }
    fs::rename(tmp, dst, ec);
    if (!ec) log("hiac cell fx: wrote " + arcade::shown(dst) + " (" + std::to_string(w13c.size()) + " bytes)");
}

// Extracts crisp 28 kHz WWE '13 combat SFX (ring bell & wooden ring mat slams) from sound/Game.pck into content/sfx/<id>.wav
// for the native host SFX mixer (gated at runtime by F2 -> SOUND & FEEL -> CUSTOM HD SFX). Never overwrites player files.
void sfx_part(const fs::path& top, const fs::path& note, const fs::path& disc, const std::string& game_id, const json& sfxj, const std::string& sfx_hash) {
    if (!sfxj.contains("sfx") || !sfxj["sfx"].is_array()) return;
    const std::string pck = sfxj.value("pck", std::string("sound/Game.pck"));
    const uint32_t bank_id = sfxj.value("bank", uint32_t(0));
    if (bank_id == 0) return;
    std::string why;
    std::unique_ptr<wwe13_media::Source> src = wwe13_media::Source::open(disc, why);
    if (!src) { log("sfx: can't open disc: " + why); return; }

    auto rd32 = [](const uint8_t* p, bool be) -> uint32_t {
        return be ? ((uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3])
                  : ((uint32_t)p[3] << 24 | (uint32_t)p[2] << 16 | (uint32_t)p[1] << 8 | p[0]);
    };

    // Read AKPK header and locate the single target soundbank (only ~1.9 MB read instead of the whole 19 MB package).
    uint8_t hdr[32] = {};
    uint64_t total = 0;
    if (!src->size_of(pck, total) || total < sizeof(hdr) || !src->read_at(pck, 0, hdr, sizeof(hdr), why)) {
        log("sfx: can't read " + pck + ": " + why);
        return;
    }
    if (std::memcmp(hdr, "AKPK", 4) != 0) { log("sfx: " + pck + " isn't AKPK"); return; }
    const bool be = rd32(hdr + 8, false) != 1;
    if (rd32(hdr + 8, be) != 1) { log("sfx: " + pck + " unsupported AKPK version"); return; }
    const uint32_t hsize = rd32(hdr + 4, be), lmap = rd32(hdr + 12, be), bnk_sz = rd32(hdr + 16, be), stm_sz = rd32(hdr + 20, be);
    uint32_t pos = (16ull + lmap + bnk_sz + stm_sz == hsize) ? 24u : 28u;
    if (hsize > (64u << 20) || 8ull + hsize > total) { log("sfx: " + pck + " bad header size"); return; }
    std::vector<uint8_t> blob(8u + size_t(hsize));
    if (!src->read_at(pck, 0, blob.data(), blob.size(), why)) { log("sfx: header read failed: " + why); return; }

    pos += lmap;
    if (pos + 4 > blob.size()) { log("sfx: bank table out of range"); return; }
    const uint32_t bank_count = rd32(blob.data() + pos, be);
    pos += 4;
    std::map<uint32_t, std::pair<uint64_t, uint64_t>> bank_loc;
    for (uint32_t i = 0; i < bank_count && pos + 20 <= blob.size(); ++i, pos += 20) {
        const uint32_t fid = rd32(blob.data() + pos, be);
        const uint32_t blk = rd32(blob.data() + pos + 4, be);
        const uint64_t bsz = rd32(blob.data() + pos + 8, be);
        const uint64_t boff = uint64_t(rd32(blob.data() + pos + 12, be)) * uint64_t(blk);
        if (bsz > 0 && boff + bsz <= total) bank_loc[fid] = { boff, bsz };
    }

    struct LoadedBank {
        std::vector<uint8_t> raw;
        std::map<uint32_t, std::pair<uint32_t, uint32_t>> didx;
        size_t data_off = 0;
        bool valid = false;
    };
    std::map<uint32_t, LoadedBank> loaded_banks;
    auto get_bank = [&](uint32_t bid) -> const LoadedBank* {
        auto it = loaded_banks.find(bid);
        if (it != loaded_banks.end()) return it->second.valid ? &it->second : nullptr;
        LoadedBank& lb = loaded_banks[bid];
        const auto lit = bank_loc.find(bid);
        if (lit == bank_loc.end()) { log("sfx: bank " + std::to_string(bid) + " not found in " + pck); return nullptr; }
        lb.raw.resize(static_cast<size_t>(lit->second.second));
        if (!src->read_at(pck, lit->second.first, lb.raw.data(), lb.raw.size(), why)) {
            log("sfx: bank " + std::to_string(bid) + " read failed: " + why);
            return nullptr;
        }
        const bool bnk_be = (lb.raw.size() >= 8 && rd32(lb.raw.data() + 4, true) < 0x10000u);
        bool has_data = false;
        for (size_t off = 0; off + 8 <= lb.raw.size(); ) {
            const uint32_t csz = rd32(lb.raw.data() + off + 4, bnk_be);
            if (off + 8 + csz > lb.raw.size()) break;
            if (std::memcmp(lb.raw.data() + off, "DIDX", 4) == 0) {
                for (size_t i = 0; i + 12 <= csz; i += 12) {
                    const uint32_t wid = rd32(lb.raw.data() + off + 8 + i, bnk_be);
                    const uint32_t woff = rd32(lb.raw.data() + off + 8 + i + 4, bnk_be);
                    const uint32_t wsz = rd32(lb.raw.data() + off + 8 + i + 8, bnk_be);
                    lb.didx[wid] = { woff, wsz };
                }
            } else if (std::memcmp(lb.raw.data() + off, "DATA", 4) == 0) {
                lb.data_off = off + 8;
                has_data = true;
            }
            off += 8 + size_t(csz);
        }
        lb.valid = has_data && !lb.didx.empty();
        if (!lb.valid) { log("sfx: bank " + std::to_string(bid) + " missing DIDX/DATA"); return nullptr; }
        return &lb;
    };

    if (!get_bank(bank_id)) return;

    const fs::path out_dir = top / "content" / "sfx";
    std::error_code ec;
    fs::create_directories(out_dir, ec);
    const json prev = entry_of(note, SFX_KEY);
    const json prev_files = (prev.is_object() && prev.contains("files") && prev["files"].is_object()) ? prev["files"] : json::object();
    json files = json::object();
    int made = 0, kept = 0, failed = 0;

    auto wr16le = [](std::vector<uint8_t>& v, uint16_t x) { v.push_back(uint8_t(x & 0xFF)); v.push_back(uint8_t((x >> 8) & 0xFF)); };
    auto wr32le = [](std::vector<uint8_t>& v, uint32_t x) {
        v.push_back(uint8_t(x & 0xFF)); v.push_back(uint8_t((x >> 8) & 0xFF));
        v.push_back(uint8_t((x >> 16) & 0xFF)); v.push_back(uint8_t((x >> 24) & 0xFF));
    };

    for (const auto& entry : sfxj["sfx"]) {
        if (!entry.is_object()) continue;
        const std::string nm_id = entry.value("nm_id", std::string());
        const uint32_t wem_id = entry.value("wem", uint32_t(0));
        const uint32_t entry_bank = entry.value("bank", bank_id);
        const float gain = entry.value("gain", 0.88f);
        if (nm_id.empty() || wem_id == 0) continue;
        const std::string fname = nm_id + ".wav";
        const fs::path dst = out_dir / fs::u8path(fname);

        // Never clobber a player-provided SFX file; only regenerate files whose SHA-1 still matches what we wrote.
        if (fs::exists(dst, ec)) {
            const bool ours = prev_files.contains(fname) && prev_files[fname].is_string() && sha1_file(dst) == prev_files[fname].get<std::string>();
            if (!ours) { kept++; continue; }
        }

        const LoadedBank* lb = get_bank(entry_bank);
        if (!lb) { failed++; continue; }
        const auto it = lb->didx.find(wem_id);
        if (it == lb->didx.end() || lb->data_off + size_t(it->second.first) + size_t(it->second.second) > lb->raw.size()) {
            failed++;
            log("sfx " + nm_id + ": WEM " + std::to_string(wem_id) + " not in bank " + std::to_string(entry_bank));
            continue;
        }
        std::vector<float> pcm;
        int rate = 0, ch = 0;
        std::string derr;
        if (!comm_build::wem_decode_float(lb->raw.data() + lb->data_off + it->second.first, it->second.second, pcm, rate, ch, derr) ||
            pcm.empty() || rate <= 0 || (ch != 1 && ch != 2)) {
            failed++;
            log("sfx " + nm_id + ": decode failed: " + derr);
            continue;
        }

        // Encode crisp 16-bit PCM WAV at native 28 kHz (arcade_sfx resamples cleanly to 48 kHz on playback).
        const uint32_t data_bytes = uint32_t(pcm.size() * 2u);
        std::vector<uint8_t> wav;
        wav.reserve(44u + data_bytes);
        wav.insert(wav.end(), { 'R','I','F','F' }); wr32le(wav, 36u + data_bytes);
        wav.insert(wav.end(), { 'W','A','V','E','f','m','t',' ' }); wr32le(wav, 16u);
        wr16le(wav, 1u); // PCM
        wr16le(wav, uint16_t(ch));
        wr32le(wav, uint32_t(rate));
        wr32le(wav, uint32_t(rate * ch * 2));
        wr16le(wav, uint16_t(ch * 2));
        wr16le(wav, 16u);
        wav.insert(wav.end(), { 'd','a','t','a' }); wr32le(wav, data_bytes);
        for (float s : pcm) {
            float v = s * gain;
            if (v > 1.0f) v = 1.0f; else if (v < -1.0f) v = -1.0f;
            const int16_t q = static_cast<int16_t>(std::lround(v * 32767.0f));
            wr16le(wav, static_cast<uint16_t>(q));
        }

        const fs::path tmp = out_dir / fs::u8path(fname + ".part");
        bool ok = false;
        {
            std::ofstream o(tmp, std::ios::binary);
            o.write(reinterpret_cast<const char*>(wav.data()), std::streamsize(wav.size()));
            ok = bool(o);
        }
        if (ok) {
            fs::remove(dst, ec);
            fs::rename(tmp, dst, ec);
            ok = !ec;
        }
        if (ok) {
            made++;
            files[fname] = sha1_hex(wav.data(), wav.size());
        } else {
            fs::remove(tmp, ec);
            failed++;
        }
    }

    update_record(note, SFX_KEY, { { "state", "done" }, { "when", now_text() }, { "image", arcade::shown(disc) },
                                   { "game_id", game_id }, { "hash", sfx_hash }, { "made", made }, { "kept", kept },
                                   { "failed", failed }, { "files", files } });
    log("sfx: " + std::to_string(made) + " made, " + std::to_string(kept) + " kept, " + std::to_string(failed) + " failed");
    if (made > 0) startup_status::say(startup_status::Kind::Added, std::to_string(made) + " crisp combat SFX from WWE '13");
}

// Extracts the era-authentic 28 kHz stereo show opening themes that genuinely exist on the WWE '13 disc
// (Royal Rumble '99 "No Chance in Hell" from sound/R2WM.pck and WCW Nitro from sound/Music.pck) into
// content/show_themes/wwe13_<key>.ogg. (RAW IS WAR uses WWF No Mercy's own built-in native song 0x29,
// and Sunday Night HeAT uses WM2000's authentic ROM theme.)
void show_themes_part(const fs::path& top, const fs::path& note, const fs::path& disc, const std::string& game_id) {
    struct ShowTrack { const char* key; const char* pck; uint32_t media_id; };
    static constexpr ShowTrack kTracks[] = {
        { "rumble", "sound/R2WM.pck",   615424773u }, // Play_AEM_Menu_Music: Full 28 kHz stereo "No Chance in Hell" (Royal Rumble '99)
        { "nitro",  "sound/Music.pck",  435065811u }, // Play_MUS_0529: WCW Nitro show intro (28 kHz stereo)
    };

    std::string why;
    std::unique_ptr<wwe13_media::Source> src = wwe13_media::Source::open(disc, why);
    if (!src) {
        log("show_themes: can't open disc: " + why);
        return;
    }
    const fs::path out_dir = top / "content" / "show_themes";
    std::error_code ec;
    fs::create_directories(out_dir, ec);

    // Clean up non-Attitude-Era v1 files (modern 2012 RAW/PPV) if present from an earlier build.
    for (const char* stale : { "wwe13_raw.ogg", "wwe13_heat.ogg", "wwe13_ppv.ogg", "wwe13_mania.ogg" }) {
        fs::remove(out_dir / stale, ec);
    }

    int made = 0, kept = 0, failed = 0;
    for (const ShowTrack& tr : kTracks) {
        const std::string fname = std::string("wwe13_") + tr.key + ".ogg";
        const fs::path dst = out_dir / fname;
        if (fs::is_regular_file(dst, ec) && fs::file_size(dst, ec) > 4096u) {
            kept++;
            continue;
        }
        std::vector<uint8_t> ogg;
        std::string err;
        if (!wwe13_media::decode_pck_wem_to_ogg(*src, tr.pck, tr.media_id, ogg, 0.55f, err)) {
            log("show_themes " + fname + ": " + err);
            failed++;
            continue;
        }
        const fs::path tmp = out_dir / (fname + ".part");
        bool ok = false;
        {
            std::ofstream o(tmp, std::ios::binary);
            o.write(reinterpret_cast<const char*>(ogg.data()), std::streamsize(ogg.size()));
            ok = bool(o);
        }
        if (ok) {
            fs::remove(dst, ec);
            fs::rename(tmp, dst, ec);
            ok = !ec;
        }
        if (ok) made++;
        else { fs::remove(tmp, ec); failed++; }
    }
    update_record(note, SHOW_THEMES_KEY, { { "state", "done" }, { "version", 2 }, { "when", now_text() },
                                           { "image", arcade::shown(disc) }, { "game_id", game_id },
                                           { "made", made }, { "kept", kept }, { "failed", failed } });
    log("show_themes: " + std::to_string(made) + " made, " + std::to_string(kept) + " kept, " + std::to_string(failed) + " failed");
    if (made > 0) startup_status::say(startup_status::Kind::Added, std::to_string(made) + " HD Attitude Era show intro themes from WWE '13");
}

// Non-destructive crowd signs updater: when assets/wwe13/signs.json changes, rebuilds ONLY signs.w13g
// inside every existing WWE '13 arena folder that has stands.w13d, preserving HD backdrops/nameplates/previews.
void signs_part(const fs::path& top, const fs::path& note, const fs::path& disc, const std::string& game_id,
                const json& aj, const json& sj, const std::string& signs_hash, const wwe13_signs::ExtraSigns* extra_signs) {
    if (!aj.contains("arenas") || !aj["arenas"].is_array() || !aj.contains("pack") || !aj.contains("stands")) return;
    const std::string gid = game_id.empty() ? std::string() : " (" + game_id + ")";
    startup_status::say(startup_status::Kind::Making, "crowd signs from " + disc.filename().string() + gid);
    std::string why;
    std::unique_ptr<wwe13_media::Source> src = wwe13_media::Source::open(disc, why);
    if (!src) { log("signs_part: " + why); return; }
    std::vector<uint8_t> pack, prog, aud;
    const std::string pack_path = aj["pack"].value("file", std::string());
    const std::string prog_path = aj["stands"].value("program", json()).value("file", std::string());
    const std::string aud_path = aj["stands"].value("audience", json()).value("file", std::string());
    if (pack_path.empty() || prog_path.empty() || aud_path.empty() ||
        !src->read(pack_path, pack, why) || !src->read(prog_path, prog, why) || !src->read(aud_path, aud, why)) {
        log("signs_part read failed: " + why);
        return;
    }
    int updated = 0, skipped = 0, failed = 0;
    const wwe13_arena::WwfLogos wwf_logos = load_wwf_logos(top);
    std::error_code ec;
    for (const json& a : aj["arenas"]) {
        if (!a.is_object() || !a.value("stands", false)) continue;
        const std::string folder = a.value("folder", std::string());
        const std::string stage = a.value("stage", std::string());
        if (folder.empty() || stage.empty()) continue;
        const fs::path dir = top / "content" / "wwe13_arenas" / fs::u8path(folder);
        if (!fs::is_regular_file(dir / "stands.w13d", ec)) { skipped++; continue; }
        std::vector<uint8_t> signs;
        std::string sw, summary;
        if (!wwe13_signs::make_file(prog, pack, aud, stage, sj, signs, sw, &summary, &wwf_logos, extra_signs) || signs.empty()) {
            log("signs_part " + folder + ": " + sw);
            failed++;
            continue;
        }
        const fs::path dst = dir / "signs.w13g";
        const fs::path tmp = dir / "signs.w13g.part";
        bool ok = false;
        {
            std::ofstream o(tmp, std::ios::binary);
            o.write(reinterpret_cast<const char*>(signs.data()), std::streamsize(signs.size()));
            ok = bool(o);
        }
        if (ok) {
            fs::remove(dst, ec);
            fs::rename(tmp, dst, ec);
            ok = !ec;
        }
        if (ok) {
            updated++;
            if (updated <= 4) log("signs_part " + folder + ": " + summary);
        } else {
            fs::remove(tmp, ec);
            failed++;
        }
    }
    update_record(note, SIGNS_KEY, { { "state", failed == 0 ? "done" : "partial" }, { "when", now_text() },
                                     { "image", arcade::shown(disc) }, { "game_id", game_id },
                                     { "hash", signs_hash }, { "updated", updated }, { "skipped", skipped }, { "failed", failed } });
    log("signs_part: " + std::to_string(updated) + " updated, " + std::to_string(skipped) + " skipped, " + std::to_string(failed) + " failed");
}

// Loads authentic WWF Attitude Scratch emblem natively from the player's own WWF No Mercy base ROM
// (file 0x0077: TEX0 CI4 480x240 boot splash, byte-identical in Rev 1 and v1.0). Crops out the text
// and isolated registered mark, keys black to smooth transparent alpha, and aspect-corrects 249x155 -> 166x155.
wwe13_arena::WwfLogos load_wwf_logos(const fs::path& top) {
    wwe13_arena::WwfLogos out;
    std::unique_ptr<ri::RomFiles> direct_rf;
    std::unique_ptr<ri::Roms> roms_dir;
    const ri::RomFiles* rf = nullptr;

    // Prefer the mandatory base ROM right in the program folder, then fall back to roms\.
    std::error_code ec;
    const fs::path base_rom = top / "wwf.nomercy.us.z64";
    if (fs::is_regular_file(base_rom, ec)) {
        ri::Bytes bytes = ri::read_rom_file(base_rom);
        if (!bytes.empty()) {
            const std::string h = sha1_hex(bytes.data(), bytes.size());
            for (const char* name : { "nomercy", "nomercy10" }) {
                const ri::GameInfo* gi = ri::game_info(name);
                if (gi && h == gi->sha1) {
                    direct_rf = std::make_unique<ri::RomFiles>(std::make_shared<const ri::Bytes>(std::move(bytes)), *gi);
                    rf = direct_rf.get();
                    break;
                }
            }
        }
    }
    if (!rf && fs::is_directory(top / "roms", ec)) {
        roms_dir = std::make_unique<ri::Roms>(top / "roms");
        rf = roms_dir->files("nomercy");
        if (!rf) rf = roms_dir->files("nomercy10");
    }
    if (!rf) {
        log("wwf_logos: WWF No Mercy base ROM not found; skipping WWF logo reconstruction");
        return out;
    }

    const ri::Bytes* raw = rf->get(0x0077u);
    if (!raw || raw->size() < 48u || std::memcmp(raw->data(), "TEX\0", 4) != 0) {
        log("wwf_logos: failed to unpack No Mercy ROM file 0x0077");
        return out;
    }
    auto rd16be = [&](size_t off) -> uint16_t { return uint16_t(uint16_t((*raw)[off]) << 8 | (*raw)[off + 1]); };
    const int w = int(rd16be(4)), h = int(rd16be(6)), ncl = int(rd16be(10));
    if (w != 480 || h != 240 || ncl <= 0 || ncl > 16 || raw->size() < size_t(16 + 2 * ncl + (w * h) / 2)) {
        log("wwf_logos: unexpected TEX0 format for No Mercy file 0x0077");
        return out;
    }

    // Decode 16-entry RGBA5551 palette.
    uint8_t pal[16][4]{};
    for (int i = 0; i < ncl; ++i) {
        const uint16_t v = rd16be(size_t(16 + 2 * i));
        pal[i][0] = uint8_t(((v >> 11) & 31u) * 255u / 31u);
        pal[i][1] = uint8_t(((v >> 6) & 31u) * 255u / 31u);
        pal[i][2] = uint8_t(((v >> 1) & 31u) * 255u / 31u);
        pal[i][3] = (v & 1u) ? 255u : 0u;
    }
    const uint8_t* pix = raw->data() + 16 + 2 * ncl;

    // Crop strictly to the WWF Attitude Scratch emblem + detached red registered mark (x=[130..379], y=[23..178]),
    // keeping native 250x156 un-downscaled pixels so make_picture performs a single-pass cubic resample with zero
    // intermediate blur. White strokes use sharpened coverage (pow 1.35) so narrow black hand-scratched gaps and
    // tapered tips stay crisp; the main red underline gets richer continuous crimson paint-slash thickness while
    // white W stems always pass cleanly in front of it.
    constexpr int cx0 = 130, cy0 = 23, cw = 250, ch = 156;
    std::vector<float> cr(size_t(cw) * size_t(ch), 0.0f);
    std::vector<float> cg(size_t(cw) * size_t(ch), 0.0f);
    std::vector<float> cb(size_t(cw) * size_t(ch), 0.0f);
    std::vector<float> ca(size_t(cw) * size_t(ch), 0.0f);
    std::vector<float> red_mask(size_t(cw) * size_t(ch), 0.0f);

    for (int y = 0; y < ch; ++y) {
        const int sy = cy0 + y;
        for (int x = 0; x < cw; ++x) {
            const int sx = cx0 + x;
            const uint8_t b = pix[(sy * w + sx) / 2];
            const int ix = (sx & 1) == 0 ? (b >> 4) : (b & 15);
            const uint8_t r = pal[ix][0], g = pal[ix][1], bl = pal[ix][2];
            const int mx = std::max({ int(r), int(g), int(bl) });
            if (mx == 0) continue;

            const size_t idx = size_t(y) * size_t(cw) + size_t(x);
            if (int(r) > int(g) + 20 && int(r) > int(bl) + 15) {
                // Keep only the aggressive crimson paint slash (omit the detached (R) copyright mark at sx>=324, sy>=140
                // because in-arena WWF Attitude logos on curtains, turnbuckles, aprons, fascia, and signs do not carry (R)).
                if (sx < 324) {
                    red_mask[idx] = std::min(1.0f, std::pow(float(r) / 175.0f, 0.72f));
                }
            } else {
                // Hand-scratched white strokes: preserve narrow internal black gaps & tapered points without bloating.
                cr[idx] = 255.0f; cg[idx] = 255.0f; cb[idx] = 255.0f;
                ca[idx] = std::min(1.0f, std::pow(float(mx) / 255.0f, 1.35f));
            }
        }
    }

    // Gently close 1px gaps between red brush hairs on the main underline so it reads as a bold continuous slash,
    // while keeping white W stems cleanly on top.
    for (int y = 0; y < ch; ++y) {
        for (int x = 0; x < cw; ++x) {
            const size_t idx = size_t(y) * size_t(cw) + size_t(x);
            const float a0 = red_mask[idx];
            float nb_max = a0, nb_sum = 0.0f;
            int nb_cnt = 0;
            for (int dy = -1; dy <= 1; ++dy) {
                const int ny = y + dy;
                if (ny < 0 || ny >= ch) continue;
                for (int dx = -1; dx <= 1; ++dx) {
                    const int nx = x + dx;
                    if (nx < 0 || nx >= cw) continue;
                    const float v = red_mask[size_t(ny) * size_t(cw) + size_t(nx)];
                    if (v > nb_max) nb_max = v;
                    nb_sum += v;
                    ++nb_cnt;
                }
            }
            const float a_thick = std::min(1.0f, std::max(a0, 0.55f * nb_max + 0.35f * (nb_sum / float(std::max(1, nb_cnt))) - 0.12f));
            if (a_thick > 0.05f && ca[idx] < 0.35f) {
                const float wa = ca[idx];
                const float ra = a_thick * (1.0f - wa);
                const float tot = wa + ra;
                if (tot > 0.001f) {
                    cr[idx] = (cr[idx] * wa + 215.0f * ra) / tot;
                    cg[idx] = (cg[idx] * wa + 16.0f * ra) / tot;
                    cb[idx] = (cb[idx] * wa + 28.0f * ra) / tot;
                    ca[idx] = std::min(1.0f, tot);
                }
            }
        }
    }

    out.scratch.w = uint32_t(cw);
    out.scratch.h = uint32_t(ch);
    out.scratch_pixel_aspect = 2.0f / 3.0f;
    out.scratch.rgba.assign(size_t(cw) * size_t(ch) * 4u, 0);
    for (size_t i = 0; i < size_t(cw) * size_t(ch); ++i) {
        if (ca[i] <= 0.002f) continue;
        uint8_t* dst = &out.scratch.rgba[4u * i];
        dst[0] = uint8_t(std::clamp(int(std::lround(cr[i])), 0, 255));
        dst[1] = uint8_t(std::clamp(int(std::lround(cg[i])), 0, 255));
        dst[2] = uint8_t(std::clamp(int(std::lround(cb[i])), 0, 255));
        dst[3] = uint8_t(std::clamp(int(std::lround(ca[i] * 255.0f)), 0, 255));
    }
    log("wwf_logos: decoded WWF Attitude Scratch emblem from No Mercy ROM 0x0077 (" + std::to_string(cw) + "x" + std::to_string(ch) + " native)");
    return out;
}

// Non-destructive Attitude Era WWF logo updater: rebuilds arena.w13 (and signs.w13g) in-place for affected WWE '13
// arena(s) using the player's WWE '13 disc + WWF No Mercy base ROM, preserving all sibling HD UI/crowd files.
void wwf_logos_part(const fs::path& top, const fs::path& note, const fs::path& disc, const std::string& game_id, const json& aj, const json& sj,
                    const wwe13_signs::ExtraSigns* extra_signs) {
    if (!aj.contains("arenas") || !aj["arenas"].is_array() || !aj.contains("pack") || !aj.contains("stands")) return;
    const wwe13_arena::WwfLogos logos = load_wwf_logos(top);
    if (logos.scratch.rgba.empty()) return;

    const std::string gid = game_id.empty() ? std::string() : " (" + game_id + ")";
    startup_status::say(startup_status::Kind::Making, "WWF logo restoration from " + disc.filename().string() + gid);
    std::string why;
    std::unique_ptr<wwe13_media::Source> src = wwe13_media::Source::open(disc, why);
    if (!src) { log("wwf_logos_part: " + why); return; }
    std::vector<uint8_t> pack, prog, aud;
    const std::string pack_path = aj["pack"].value("file", std::string());
    const std::string prog_path = aj["stands"].value("program", json()).value("file", std::string());
    const std::string aud_path  = aj["stands"].value("audience", json()).value("file", std::string());
    if (pack_path.empty() || prog_path.empty() || !src->read(pack_path, pack, why) || !src->read(prog_path, prog, why)) {
        log("wwf_logos_part read failed: " + why);
        return;
    }
    if (!aud_path.empty() && sj.is_object()) { std::string aw; src->read(aud_path, aud, aw); }
    auto names = [&](const char* key) {
        std::vector<std::string> v;
        if (aj.contains(key) && aj[key].is_array())
            for (const auto& x : aj[key]) if (x.is_string()) v.push_back(x.get<std::string>());
        return v;
    };

    int updated = 0, failed = 0;
    std::error_code ec;
    for (const json& a : aj["arenas"]) {
        if (!a.is_object()) continue;
        const std::string stage = a.value("stage", std::string());
        const std::string folder = a.value("folder", std::string());
        // Apply WWF Attitude Scratch restoration across all 22 Attitude Era stages (0028..0049); modern arenas stay WWE.
        if (!wwe13_arena::is_attitude_era_stage(stage) || folder.empty()) continue;
        const fs::path dir = top / "content" / "wwe13_arenas" / fs::u8path(folder);
        if (!fs::is_regular_file(dir / "arena.w13", ec)) continue;

        wwe13_arena::Recipe r;
        r.stage = stage;
        r.scale = a.value("scale", 0.836);
        r.skip = names("skip");
        r.crowd = names("crowd");
        r.screens = names("screens");
        r.mini_still = a.value("mini_still", std::string());
        if (a.value("stands", false) && aj.contains("far_tier") && aj["far_tier"].is_object()) {
            const json& ft = aj["far_tier"];
            if (ft.contains("pictures") && ft["pictures"].is_array())
                for (const auto& x : ft["pictures"]) if (x.is_string()) r.far_tier.push_back(x.get<std::string>());
            r.seat_picture = ft.value("seat_picture", std::string());
        }
        if (a.contains("fit") && a["fit"].is_object()) {
            const auto& f = a["fit"];
            if (f.contains("w13_ramp") && f["w13_ramp"].size() == 3) { r.fit.w13_foot = f["w13_ramp"][0]; r.fit.w13_top = f["w13_ramp"][1]; r.fit.w13_height = f["w13_ramp"][2]; }
            if (f.contains("nm_ramp") && f["nm_ramp"].size() == 3) { r.fit.nm_foot = f["nm_ramp"][0]; r.fit.nm_top = f["nm_ramp"][1]; r.fit.nm_height = f["nm_ramp"][2]; }
            if (f.contains("aisle_z") && f["aisle_z"].size() == 2) { r.fit.aisle_min = f["aisle_z"][0]; r.fit.aisle_max = f["aisle_z"][1]; }
            if (f.contains("stage_back") && f["stage_back"].size() == 2) { r.fit.w13_back = f["stage_back"][0]; r.fit.nm_back = f["stage_back"][1]; }
        } else r.fit_aisle = false;
        if (a.contains("walk") && a["walk"].is_object()) {
            static const int door_ids[10] = { 306, 357, 95, 288, 218, 266, 402, 340, 231, 373 };
            const auto& w = a["walk"];
            const int based = a.value("based_on", 0);
            r.walk = true; r.fit_aisle = false;
            if (w.contains("aisle_z") && w["aisle_z"].size() == 2) { r.walk_min = w["aisle_z"][0]; r.walk_max = w["aisle_z"][1]; }
            r.walk_p.mouth_z = w.value("mouth_z", 530); r.walk_p.aisle_x = w.value("aisle_x", 140);
            r.walk_p.door_line = w.value("door_line", 800);
            r.walk_p.door_id = based >= 0 && based < 10 ? door_ids[based] : 0;
            r.walk_p.x_max = w.value("x_max", 0);
        }
        if (!wwe13_arena::stage_rules(prog, r.rules, why) || !wwe13_arena::light_rules(prog, r.light, why)) {
            log("wwf_logos_part " + folder + ": " + why);
            failed++;
            continue;
        }
        if (aj.contains("ring") && aj["ring"].is_object()) {
            const json& g = aj["ring"];
            auto num = [&](const json& v, double& val) { if (v.is_number()) val = v.get<double>(); };
            if (g.contains("mat") && g["mat"].is_array() && g["mat"].size() == 2) { num(g["mat"][0], r.ring_art.mat_edge); num(g["mat"][1], r.ring_art.mat_height); }
            num(g.value("post", json()), r.ring_art.post);
            num(g.value("rope_corner", json()), r.ring_art.rope_corner);
            if (g.contains("ropes") && g["ropes"].is_array() && g["ropes"].size() == 3) for (size_t k = 0; k < 3; k++) num(g["ropes"][k], r.ring_art.ropes[k]);
            std::string rw;
            if (wwe13_arena::ring_rules(prog, r.ring_prog, rw)) r.ring_art.on = true;
        }
        if (a.contains("ring_fit") && a["ring_fit"].is_object()) {
            const auto& g = a["ring_fit"];
            r.ring.on = true;
            if (g.contains("ring") && g["ring"].size() == 2) { r.ring.ring_w13 = g["ring"][0]; r.ring.ring_nm = g["ring"][1]; }
            if (g.contains("outer") && g["outer"].size() == 3) { r.ring.outer_x = g["outer"][0]; r.ring.outer_zp = g["outer"][1]; r.ring.outer_zm = g["outer"][2]; }
            r.ring.aisle = g.value("aisle", 200.0); r.ring.height = g.value("height", 150.0);
        }
        r.wwf_logos = logos;

        std::vector<uint8_t> pic;
        size_t tris = 0;
        wwe13_arena::RingMade ring_made;
        if (!wwe13_arena::make_picture(pack, r, pic, why, &tris, nullptr, nullptr, &ring_made, nullptr) || pic.empty()) {
            log("wwf_logos_part " + folder + ": " + why);
            failed++;
            continue;
        }
        const fs::path dst = dir / "arena.w13";
        const fs::path tmp = dir / "arena.w13.part";
        bool ok = false;
        {
            std::ofstream o(tmp, std::ios::binary);
            o.write(reinterpret_cast<const char*>(pic.data()), std::streamsize(pic.size()));
            ok = bool(o);
        }
        if (ok) {
            fs::remove(dst, ec);
            fs::rename(tmp, dst, ec);
            ok = !ec;
        }
        if (ok) {
            updated++;
            log("wwf_logos_part " + folder + ": rebuilt arena.w13 (" + std::to_string(pic.size()) + " bytes, " + std::to_string(tris) + " tris)");
            // Also update signs.w13g in-place (Sign 5091 "[WW] ATTITUDE" -> "[WWF] ATTITUDE") when stands exist.
            if (!aud.empty() && sj.is_object() && fs::is_regular_file(dir / "stands.w13d", ec)) {
                std::vector<uint8_t> signs;
                std::string sw, summary;
                if (wwe13_signs::make_file(prog, pack, aud, stage, sj, signs, sw, &summary, &logos, extra_signs) && !signs.empty()) {
                    const fs::path sdst = dir / "signs.w13g", stmp = dir / "signs.w13g.part";
                    bool sok = false;
                    { std::ofstream o(stmp, std::ios::binary); o.write(reinterpret_cast<const char*>(signs.data()), std::streamsize(signs.size())); sok = bool(o); }
                    if (sok) { fs::remove(sdst, ec); fs::rename(stmp, sdst, ec); sok = !ec; }
                    if (sok) log("wwf_logos_part " + folder + ": rebuilt signs.w13g (" + summary + ")");
                    else fs::remove(stmp, ec);
                }
            }
        } else {
            fs::remove(tmp, ec);
            failed++;
        }
    }
    update_record(note, WWF_LOGOS_KEY, { { "state", failed == 0 ? "done" : "partial" }, { "version", WWF_LOGOS_VERSION },
                                         { "when", now_text() }, { "image", arcade::shown(disc) }, { "game_id", game_id },
                                         { "updated", updated }, { "failed", failed } });
    log("wwf_logos_part: " + std::to_string(updated) + " updated, " + std::to_string(failed) + " failed");
}

// Builds all WWE '12 (Wii) arenas from the player's own WWE '12 disc into content\wwe12_arenas\<folder>\,
// reusing the existing shared AKI / WWE '13 3D stadium audience (stands.w13d) and building era-filtered signs.w13g.
void wwe12_arenas_part(const fs::path& top, const fs::path& note, const fs::path& disc12, const std::string& gid12,
                       const fs::path& disc13, const json& aj12, const json& aj13, const json& sj13, const json& sj12,
                       const std::map<std::string, std::string>& hashes, const std::set<std::string>& todo) {
    if (!aj12.contains("arenas") || !aj12["arenas"].is_array() || !aj12.contains("pack") || !aj12.contains("program")) return;
    const std::string gid = gid12.empty() ? std::string() : " (" + gid12 + ")";
    startup_status::say(startup_status::Kind::Making, "Arenas from " + disc12.filename().string() + gid);
    std::string why;
    std::unique_ptr<wwe13_media::Source> src12 = wwe13_media::Source::open(disc12, why);
    if (!src12) { log("wwe12_arenas_part: " + why); return; }
    std::vector<uint8_t> pack12, prog12, aud12, evtmov12;
    const std::string pack_path = aj12["pack"].value("file", std::string());
    const std::string prog_path = aj12["program"].value("file", std::string());
    const std::string aud_path = aj12.contains("audience") ? aj12["audience"].value("file", std::string()) : std::string();
    if (pack_path.empty() || prog_path.empty() || !src12->read(pack_path, pack12, why) || !src12->read(prog_path, prog12, why)) {
        log("wwe12_arenas_part read failed: " + why);
        return;
    }
    if (!aud_path.empty()) { std::string aw; src12->read(aud_path, aud12, aw); }
    { std::string ew; src12->read("pac/evt/evtmov.pac", evtmov12, ew); }

    // Optional WWE '13 sign board / base signs + shared crowd motion source (for era-filtered signs.w13g
    // and custom-bleacher stands.w13d on outdoor WWE '12 arenas such as Tribute to the Troops).
    std::vector<uint8_t> prog13, pack13, aud13, m2_13;
    bool have_signs13_base = false;
    bool have_m2_13 = false;
    if (!disc13.empty() && aj13.is_object() && sj13.is_object() && aj13.contains("stands") && aj13.contains("pack")) {
        std::string w13;
        if (auto src13 = wwe13_media::Source::open(disc13, w13)) {
            const std::string p13_pack = aj13["pack"].is_object() ? aj13["pack"].value("file", std::string()) : std::string();
            const json& st13 = aj13["stands"];
            const std::string p13_prog = (st13.is_object() && st13.contains("program") && st13["program"].is_object()) ? st13["program"].value("file", std::string()) : std::string();
            const std::string p13_aud  = (st13.is_object() && st13.contains("audience") && st13["audience"].is_object()) ? st13["audience"].value("file", std::string()) : std::string();
            const std::string p13_m2   = (st13.is_object() && st13.contains("motions") && st13["motions"].is_object()) ? st13["motions"].value("file", std::string()) : std::string();
            if (!p13_pack.empty() && !p13_prog.empty() && !p13_aud.empty() &&
                src13->read(p13_pack, pack13, w13) && src13->read(p13_prog, prog13, w13) && src13->read(p13_aud, aud13, w13)) {
                have_signs13_base = true;
                if (!p13_m2.empty() && src13->read(p13_m2, m2_13, w13)) have_m2_13 = true;
            }
        }
    }

    auto names = [&](const char* key) {
        std::vector<std::string> v;
        if (aj12.contains(key) && aj12[key].is_array())
            for (const auto& x : aj12[key]) if (x.is_string()) v.push_back(x.get<std::string>());
        return v;
    };
    const json prev = entry_of(note, WWE12_ARENAS_KEY).value("arenas", json::object());
    json items = prev.is_object() ? prev : json::object();
    std::error_code ec;
    fs::create_directories(top / "content" / "wwe12_arenas", ec);
    const bool shared_stands_ok = fs::is_regular_file(top / "content" / "wwe13_arenas" / "raw_is_war_98_wwe13" / "stands.w13d", ec);

    int made = 0, kept = 0, failed = 0;
    for (const json& a : aj12["arenas"]) {
        if (!a.is_object()) continue;
        const std::string folder = a.value("folder", std::string());
        const std::string name = a.value("name", std::string());
        if (folder.empty() || name.empty() || !todo.count(folder)) continue;
        const fs::path dir = top / "content" / "wwe12_arenas" / fs::u8path(folder);
        json item = { { "hash", hashes.count(folder) ? hashes.at(folder) : std::string() }, { "when", now_text() } };
        const bool again = fs::exists(dir, ec) && (arena_needs_walk_upgrade(dir) ||
            (items.contains(folder) && still_ours(dir, items[folder], [](const fs::path& p) { return is_generated_arena_file(arcade::platform::utf8(p.filename())); })));
        if (fs::exists(dir, ec) && !again) {
            kept++; item["result"] = "kept"; items[folder] = item;
            continue;
        }

        wwe13_arena::Recipe r;
        r.stage = a.value("stage", std::string());
        r.scale = a.value("scale", 0.95);
        r.skip = names("skip");
        r.crowd = names("crowd");
        r.screens = names("screens");
        r.mini_still = a.value("mini_still", std::string());
        const bool is_outdoor = a.value("outdoor", false);
        if (a.value("stands", false) && !is_outdoor && aj12.contains("far_tier") && aj12["far_tier"].is_object()) {
            const json& ft = aj12["far_tier"];
            if (ft.contains("pictures") && ft["pictures"].is_array())
                for (const auto& x : ft["pictures"]) if (x.is_string()) r.far_tier.push_back(x.get<std::string>());
            r.seat_picture = ft.value("seat_picture", std::string());
        }
        r.fit_aisle = false;
        if (a.contains("walk") && a["walk"].is_object()) {
            static const int door_ids[10] = { 306, 357, 95, 288, 218, 266, 402, 340, 231, 373 };
            const auto& w = a["walk"];
            const int based = a.value("based_on", 0);
            r.walk = true;
            if (w.contains("aisle_z") && w["aisle_z"].size() == 2) { r.walk_min = w["aisle_z"][0]; r.walk_max = w["aisle_z"][1]; }
            r.walk_p.mouth_z = w.value("mouth_z", 530); r.walk_p.aisle_x = w.value("aisle_x", 140);
            r.walk_p.door_line = w.value("door_line", 800);
            r.walk_p.door_id = based >= 0 && based < 10 ? door_ids[based] : 0;
            r.walk_p.x_max = w.value("x_max", 0);
        }
        if (!wwe13_arena::stage_rules(prog12, r.rules, why) || !wwe13_arena::light_rules(prog12, r.light, why)) {
            log("wwe12 " + name + ": " + why);
            failed++; item["result"] = "failed"; items[folder] = item;
            continue;
        }
        if (aj12.contains("ring") && aj12["ring"].is_object()) {
            const json& g = aj12["ring"];
            auto num = [&](const json& v, double& out) { if (v.is_number()) out = v.get<double>(); };
            if (g.contains("mat") && g["mat"].is_array() && g["mat"].size() == 2) { num(g["mat"][0], r.ring_art.mat_edge); num(g["mat"][1], r.ring_art.mat_height); }
            num(g.value("post", json()), r.ring_art.post);
            num(g.value("rope_corner", json()), r.ring_art.rope_corner);
            if (g.contains("ropes") && g["ropes"].is_array() && g["ropes"].size() == 3) for (size_t k = 0; k < 3; k++) num(g["ropes"][k], r.ring_art.ropes[k]);
            std::string rw;
            if (wwe13_arena::ring_rules(prog12, r.ring_prog, rw)) r.ring_art.on = true;
            else log("wwe12 " + name + " ring: " + rw);
        }
        if (a.contains("ring_fit") && a["ring_fit"].is_object()) {
            const auto& g = a["ring_fit"];
            r.ring.on = true;
            if (g.contains("ring") && g["ring"].size() == 2) { r.ring.ring_w13 = g["ring"][0]; r.ring.ring_nm = g["ring"][1]; }
            if (g.contains("outer") && g["outer"].size() == 3) { r.ring.outer_x = g["outer"][0]; r.ring.outer_zp = g["outer"][1]; r.ring.outer_zm = g["outer"][2]; }
            r.ring.aisle = g.value("aisle", 200.0); r.ring.height = g.value("height", 150.0);
        }

        wwe13_arena::WalkInput wi;
        wwe13_arena::Barricade barricade;
        nlohmann::json walk;
        std::vector<uint8_t> pic;
        size_t tris = 0;
        wwe13_arena::RingMade ring_made;
        if (!wwe13_arena::make_picture(pack12, r, pic, why, &tris, r.walk ? &wi : nullptr, nullptr, &ring_made, a.contains("walls") ? &barricade : nullptr)
            || (r.walk && !wwe13_walk::make(wi.set, wi.crowd, r.walk_p, walk, why, &wi.screens))) {
            log("wwe12 " + name + ": not made (" + why + ")");
            failed++; item["result"] = "failed"; items[folder] = item;
            continue;
        }

        const fs::path part = top / "content" / "wwe12_arenas" / fs::u8path("_" + folder + ".part");
        const fs::path old = top / "content" / "wwe12_arenas" / fs::u8path("_" + folder + ".old");
        fs::remove_all(part, ec);
        fs::create_directories(part, ec);
        const std::string era = a.value("era", std::string("modern"));
        json out_aj = {
            { "name", name },
            { "based_on", a.value("based_on", 0) },
            { "game_arena", true },
            { "picture", "arena.w13" },
            { "modern", a.value("modern", true) },
            { "era", era },
            { "about", "Made by the game from your own WWE '12 disc (" + now_text() + "). Uses shared AKI / WWE '13 stadium audience." }
        };
        if (is_outdoor) out_aj["outdoor"] = true;
        if (a.contains("walls")) out_aj["walls"] = a["walls"];
        if (!barricade.segs.empty() && barricade.back >= 0) {
            json segs = json::array();
            for (const auto& s : barricade.segs) segs.push_back({ s[0], s[1], s[2], s[3] });
            out_aj["barricade"] = { { "back", barricade.back }, { "segs", segs } };
        }
        if (r.walk) out_aj["walk"] = walk;
        if (ring_made.made) {
            json ropes = json::array();
            for (const auto& c : ring_made.ropes) ropes.push_back({ c[0], c[1], c[2] });
            json corners = json::array();
            for (const auto& c : ring_made.corners) corners.push_back({ c[0], c[1], c[2] });
            out_aj["ring"] = { { "ropes", ropes }, { "corners", corners } };
        }
        // Outdoor arenas (e.g. Tribute to the Troops STG/0020) build their own stands.w13d from their own
        // stage bleacher geometry (pid 20000/21201/21100) so fans sit strictly on the military bleachers
        // instead of floating in the desert. Indoor WWE '12 arenas share the existing stadium stands.w13d.
        std::vector<uint8_t> own_stands;
        if (a.value("stands", false) && is_outdoor && have_signs13_base && have_m2_13) {
            std::string stw, stsum;
            if (wwe13_stands::make_file(prog13, pack12, m2_13, aud13, r.stage, r.scale, own_stands, stw, &stsum) && !own_stands.empty()) {
                out_aj["stands"] = "stands.w13d";
                log("wwe12 " + name + " own outdoor stands: " + stsum);
            } else {
                own_stands.clear();
                log("wwe12 " + name + " own outdoor stands fallback: " + stw);
            }
        }
        if (a.value("stands", false) && !out_aj.contains("stands") && shared_stands_ok) {
            out_aj["stands"] = "../../wwe13_arenas/raw_is_war_98_wwe13/stands.w13d";
        }
        // Era-filtered crowd signs (WCW arenas get WCW/nWo + timeless pool; modern arenas get modern pool).
        std::vector<uint8_t> signs;
        if (a.value("stands", false) && out_aj.contains("stands") && have_signs13_base) {
            wwe13_signs::ExtraSigns ex;
            if (!aud12.empty() && sj12.is_object()) { ex.audience = &aud12; ex.recipe = &sj12; }
            ex.era_override = era;
            std::string sw, summary;
            if (wwe13_signs::make_file(prog13, pack13, aud13, "0030", sj13, signs, sw, &summary, nullptr, &ex) && !signs.empty()) {
                out_aj["signs"] = "signs.w13g";
            } else {
                signs.clear();
                log("wwe12 " + name + " signs: " + sw);
            }
        }
        std::vector<uint8_t> stage_wall_bik, stage_banner_bik;
        if (r.stage.size() >= 3 && !evtmov12.empty()) {
            const std::string mkey = "M" + r.stage.substr(r.stage.size() - 3);
            if (slice_evtmov(evtmov12, "MOV", mkey, stage_wall_bik)) out_aj["stage_wall"] = "stage_wall.bik";
            if (slice_evtmov(evtmov12, "MVAB", mkey, stage_banner_bik)) out_aj["stage_banner"] = "stage_banner.bik";
        }
        const std::string ajt = out_aj.dump(1) + "\n";
        std::vector<uint8_t> preview_bin;
        {
            std::vector<uint8_t> rgba;
            std::string pw;
            const std::string logo = a.value("preview_logo", std::string());
            if (wwe13_arena::render_preview(pack12, r.stage, pic, logo, &ring_made, rgba, pw) && rgba.size() == 128u * 96u * 4u)
                preview_bin = pack_preview_tiles(rgba);
        }

        bool ok = true;
        { std::ofstream o(part / "arena.json", std::ios::binary); o << ajt; ok = ok && bool(o); }
        { std::ofstream o(part / "arena.w13", std::ios::binary); o.write(reinterpret_cast<const char*>(pic.data()), std::streamsize(pic.size())); ok = ok && bool(o); }
        if (!own_stands.empty()) { std::ofstream o(part / "stands.w13d", std::ios::binary); o.write(reinterpret_cast<const char*>(own_stands.data()), std::streamsize(own_stands.size())); ok = ok && bool(o); }
        if (!signs.empty()) { std::ofstream o(part / "signs.w13g", std::ios::binary); o.write(reinterpret_cast<const char*>(signs.data()), std::streamsize(signs.size())); ok = ok && bool(o); }
        if (!stage_wall_bik.empty()) { std::ofstream o(part / "stage_wall.bik", std::ios::binary); o.write(reinterpret_cast<const char*>(stage_wall_bik.data()), std::streamsize(stage_wall_bik.size())); ok = ok && bool(o); }
        if (!stage_banner_bik.empty()) { std::ofstream o(part / "stage_banner.bik", std::ios::binary); o.write(reinterpret_cast<const char*>(stage_banner_bik.data()), std::streamsize(stage_banner_bik.size())); ok = ok && bool(o); }
        if (!preview_bin.empty()) { std::ofstream o(part / "preview.bin", std::ios::binary); o.write(reinterpret_cast<const char*>(preview_bin.data()), std::streamsize(preview_bin.size())); ok = ok && bool(o); }
        if (ok && again) ok = copy_extra_arena_files(dir, part);
        if (ok && again) { fs::remove_all(old, ec); fs::rename(dir, old, ec); ok = !ec; }
        if (ok && !fs::exists(dir, ec)) { fs::rename(part, dir, ec); ok = !ec; }
        else ok = false;
        if (again) { if (ok) fs::remove_all(old, ec); else if (!fs::exists(dir, ec)) fs::rename(old, dir, ec); }
        if (!ok) {
            fs::remove_all(part, ec);
            failed++; item["result"] = "failed"; items[folder] = item;
            continue;
        }
        made++;
        item["result"] = "made";
        item["files"] = { { "arena.json", sha1_text(ajt) }, { "arena.w13", sha1_hex(pic.data(), pic.size()) } };
        if (!own_stands.empty()) item["files"]["stands.w13d"] = sha1_hex(own_stands.data(), own_stands.size());
        if (!signs.empty()) item["files"]["signs.w13g"] = sha1_hex(signs.data(), signs.size());
        if (!stage_wall_bik.empty()) item["files"]["stage_wall.bik"] = sha1_hex(stage_wall_bik.data(), stage_wall_bik.size());
        if (!stage_banner_bik.empty()) item["files"]["stage_banner.bik"] = sha1_hex(stage_banner_bik.data(), stage_banner_bik.size());
        if (!preview_bin.empty()) item["files"]["preview.bin"] = sha1_hex(preview_bin.data(), preview_bin.size());
        items[folder] = item;
        log("wwe12 " + name + ": made (" + std::to_string(tris) + " tris, " + (ring_made.made ? "ring ok" : ("nm ring: " + ring_made.why)) + ")");
    }
    update_record(note, WWE12_ARENAS_KEY, { { "state", failed == 0 ? "done" : "partial" }, { "when", now_text() },
                                            { "image", arcade::shown(disc12) }, { "game_id", gid12 },
                                            { "made", made }, { "kept", kept }, { "failed", failed }, { "arenas", items } });
    log("wwe12 arenas: " + std::to_string(made) + " made, " + std::to_string(kept) + " kept, " + std::to_string(failed) + " failed");
    if (made) startup_status::say(startup_status::Kind::Added, std::to_string(made) + (made == 1 ? " arena" : " arenas") + " from WWE '12");
}
// Fast (< 0.1 ms) raw 6-byte Wii/GC disc game-ID probe so F2 -> Game Settings NEVER blocks the
// game thread mounting multi-GB RVZ/ISO/WBFS disc images or parsing full Wii FSTs.
std::string fast_probe_wii_game_id(const fs::path& p) {
    std::error_code ec;
    auto read_id6 = [](const fs::path& fp, std::streamoff off) -> std::string {
        std::ifstream f(fp, std::ios::binary);
        if (!f) return {};
        f.seekg(off, std::ios::beg);
        char id[6] = {};
        if (!f.read(id, 6)) return {};
        for (char c : id) {
            if (!std::isalnum(static_cast<unsigned char>(c))) return {};
        }
        return std::string(id, 6);
    };
    if (fs::is_directory(p, ec)) {
        return read_id6(p / "sys" / "boot.bin", 0);
    }
    std::ifstream f(p, std::ios::binary);
    if (!f) return {};
    uint8_t hdr[16] = {};
    if (!f.read(reinterpret_cast<char*>(hdr), 16)) return {};
    // RVZ / WIA: uncompressed 6-byte Wii disc header sits at file offset 0x58
    if ((std::memcmp(hdr, "RVZ\x01", 4) == 0) || (std::memcmp(hdr, "WIA\x01", 4) == 0)) {
        return read_id6(p, 0x58);
    }
    // WBFS: disc header starts at offset 0x200
    if (std::memcmp(hdr, "WBFS", 4) == 0) {
        return read_id6(p, 0x200);
    }
    // CISO: 0x8000-byte header followed by raw ISO disc header
    if (std::memcmp(hdr, "CISO", 4) == 0) {
        return read_id6(p, 0x8000);
    }
    // Plain ISO / GCM / NKit ISO: 6-byte game ID at offset 0x00
    std::string raw(reinterpret_cast<const char*>(hdr), 6);
    bool ok = true;
    for (char c : raw) if (!std::isalnum(static_cast<unsigned char>(c))) { ok = false; break; }
    if (ok) return raw;
    return {};
}
}  // namespace

// Returns 1 when a WWE '13 (S3X*) or WWE '12 (SW6*) Wii disc image/folder (or built arenas) is present.
int arcade_wwe13_disc_present_native() {
    if (g_wwe13_disc_present >= 0) return g_wwe13_disc_present;
    std::error_code ec;
    const fs::path top = arcade::program_folder();
    if (fs::is_directory(top / "content" / "wwe13_arenas", ec) || fs::is_directory(top / "content" / "wwe12_arenas", ec)) {
        g_wwe13_disc_present = 1;
        return 1;
    }
    std::vector<fs::path> cands = disc_candidates(top / "roms");
    const std::vector<fs::path> root_cands = disc_candidates(top);
    cands.insert(cands.end(), root_cands.begin(), root_cands.end());
    for (const fs::path& p : cands) {
        const std::string sid = fast_probe_wii_game_id(p);
        if (sid.rfind("S3X", 0) == 0 || sid.rfind("SW6", 0) == 0) {
            g_wwe13_disc_present = 1;
            return 1;
        }
    }
    g_wwe13_disc_present = 0;
    return 0;
}
