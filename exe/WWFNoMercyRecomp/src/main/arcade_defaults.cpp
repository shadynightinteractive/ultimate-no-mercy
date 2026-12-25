// arcade_defaults.cpp (packstamp 2026-11-27): the files a player may edit are never in the release zip, so an update unzipped
// over the game's folder can't write over them.
//
// (2026-11-27) The requirement: a new release can be unzipped over an install without touching the player's
// customizations or settings. Settings, saves, controls, wrestler folders, families.json / rivals.json, commentary and the
// ROMs were never in the zip. These were: select_pages.json, data\aliases.json, data\builtin_roster.json and the shipped
// stories (stories\*.json). Now the release has their defaults in defaults\, at the same paths under it -- the game's own
// folder, which no player edits and every update replaces -- and the game reads the editable copies at the paths it always
// did. On every start, for each file in defaults\:
//   - its editable copy isn't there (a new install, or the player deleted it to get the default back): the default is copied
//     there;
//   - it is the default (the same bytes): nothing;
//   - it is a default this game wrote there before (content\defaults.json keeps the SHA-256 of each one it wrote) or one a
//     release shipped at that path (firstrun\released_defaults.json: the SHA-256s of 0.86.0's, whose zip had them there):
//     the player hasn't changed it, so the new default quietly takes its place;
//   - anything else is the player's own edit: kept as it is, and the new default is written beside it as <name>.new (once
//     per new default: content\defaults.json "offered"), said in the start-up status window and the log.
// A game folder without defaults\ (a developer's install, deploy.ps1) is left alone.
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>
#include "json/json.hpp"
#include "arcade_host.h"
#include "arcade_startup_status.h"
#include "../romimport/ri_core.h"

namespace {
namespace fs = std::filesystem;
using json = nlohmann::json;

// A path as UTF-8 text with forward slashes, the form used for keys in the
// record.
std::string text_of(const fs::path& p) { const std::u8string u = p.generic_u8string(); return std::string(u.begin(), u.end()); }
// Reads a JSON file; anything missing, unreadable or not an object gives an
// empty object.
json read_json(const fs::path& p) {
    ri::Bytes b;
    if (!ri::read_file_if(p, b)) return json::object();
    try { json j = json::parse(std::string(b.begin(), b.end())); return j.is_object() ? j : json::object(); }
    catch (const json::exception&) { return json::object(); }
}
// Writes a file, reporting a failure in the log instead of throwing. Returns
// whether it was written.
bool write(const fs::path& p, const ri::Bytes& b) {
    try { ri::write_file(p, b); return true; }
    catch (const std::exception& e) { fprintf(stderr, "[defaults] %s: not written (%s)\n", arcade::shown(p).c_str(), e.what()); return false; }
}
}  // namespace

// Run at every start: for each file under defaults\, copies it to its
// editable place when that copy is missing or is still an older default, and
// leaves a copy the player changed alone (offering the new default beside it
// once). What was written and offered is recorded in content\defaults.json.
void arcade_defaults_sync() {
    const fs::path top = arcade::program_folder(), defaults = top / "defaults";
    std::error_code ec;
    if (!fs::is_directory(defaults, ec)) return;
    const fs::path note = top / "content" / "defaults.json";
    json rec = read_json(note);
    if (!rec.contains("written") || !rec["written"].is_object()) rec["written"] = json::object();
    const json released = read_json(top / "firstrun" / "released_defaults.json");
    bool rec_changed = false;
    std::vector<fs::path> files;
    for (auto it = fs::recursive_directory_iterator(defaults, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec))
        if (it->is_regular_file(ec)) files.push_back(it->path());
    std::sort(files.begin(), files.end());
    for (const fs::path& from : files) {
        const fs::path rel = from.lexically_relative(defaults);
        const std::string key = text_of(rel);
        const fs::path to = top / rel;
        ri::Bytes def, have;
        if (!ri::read_file_if(from, def)) continue;
        const std::string d = ri::sha256_hex(def);
        auto wrote = [&]() { rec["written"][key] = d; rec_changed = true; };
        if (!ri::read_file_if(to, have)) {
            if (write(to, def)) { wrote(); fprintf(stderr, "[defaults] %s: made from defaults\\\n", arcade::shown(to).c_str()); }
            continue;
        }
        const std::string h = ri::sha256_hex(have);
        if (h == d) { if (rec["written"].value(key, std::string()) != d) wrote(); continue; }
        bool shipped = rec["written"].value(key, std::string()) == h;
        for (const auto& [ver, list] : released.items())
            if (list.is_object() && list.value(key, std::string()) == h) shipped = true;
        if (shipped) {
            if (write(to, def)) { wrote(); fprintf(stderr, "[defaults] %s: the new default (the old one was never changed)\n", arcade::shown(to).c_str()); }
            continue;
        }
        // the player's own: kept; this release's default beside it, once per default (content\defaults.json "offered": a .new
        // the player deleted doesn't come back until another default does)
        fs::path side = to; side += ".new";
        ri::Bytes was;
        if (!rec.contains("offered") || !rec["offered"].is_object()) rec["offered"] = json::object();
        if (rec["offered"].value(key, std::string()) == d || (ri::read_file_if(side, was) && was == def)) continue;
        if (!write(side, def)) continue;
        rec["offered"][key] = d; rec_changed = true;
        const std::string line = "kept your " + arcade::shown(to) + " (you changed it): this version's default is beside it, " +
                                 arcade::shown(side);
        fprintf(stderr, "[defaults] %s\n", line.c_str());
        // (an ADDED line, not a NOTE: a note alone opens no status window, and this must be seen -- an update whose mod is the
        //  same as before makes nothing else that would open it)
        startup_status::say(startup_status::Kind::Added, arcade::shown(side) + ", this version's default -- your own " + arcade::shown(to) +
                                                         " (you changed it) is kept as it is");
    }
    if (rec_changed) {
        const std::string s = rec.dump(1) + "\n";
        try { ri::write_file(note, s); } catch (const std::exception& e) { fprintf(stderr, "[defaults] %s: not written (%s)\n", arcade::shown(note).c_str(), e.what()); }
    }
    fflush(stderr);
}
