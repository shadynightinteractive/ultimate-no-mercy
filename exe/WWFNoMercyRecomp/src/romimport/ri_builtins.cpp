// ri_builtins.cpp (allfolders, 2026-11-26): a folder for every built-in Superstar (ri_builtins.h).
#include "ri_builtins.h"
#include "ri_images.h"
#include "ri_json.h"
#include "ri_revmoves.h"
#include "ri_themes.h"
#include "ri_wmmoves.h"
#include <algorithm>
#include <cctype>
#include <ctime>
#include <fstream>
#include <map>
#include <set>

namespace ri {

using json = nlohmann::json;

namespace {

constexpr int BUILTIN_MOVES_FMT = 2;

// The built-in Superstars of each source game, by frozen string ID (mod\gen\roster_ids.json), in roster order. Which game
// each is from is the mod's own rule (mod src\extras.c arcade_ro_needs, and the roster editor's data\builtin_roster.json
// "stock_folder" for No Mercy's 64). The Revenge ports' six second looks ("_b": randy_savage_b ...) have no folder: they were
// dropped (2026-11-15), and the game keeps them hidden whatever any file says (arcade_wrestlers.cpp DROPPED_LOOKS).
struct Collection {
    const char* game;          // the source ROM (ri_roms names); "nomercy": No Mercy itself, always there
    const char* folder;        // under wrestlers\ (the layout decided 2026-11-25)
    const char* game_name;     // "source": {"game"} -- as the roster editor's data names his game (aliases.json)
    std::vector<const char*> ids;
};
// The built-in Superstars grouped by the game they come from: each
// collection's game key, its short and full names, and the IDs of its
// Superstars.
const std::vector<Collection>& collections() {
    static const std::vector<Collection> C = {
        { "nomercy", "No Mercy", "WWF No Mercy", {
              "the_rock", "steve_austin", "undertaker", "kane", "steven_richards", "mankind", "cactus_jack", "mick_foley", "shawn_michaels",
              "triple_h", "x_pac", "mr_ass", "road_dogg",
              "dean_malenko", "perry_saturn", "eddie_guerrero", "chris_benoit",
              "chris_jericho", "kurt_angle", "tazz", "test", "godfather", "dlo_brown", "val_venis", "ken_shamrock",
              "rikishi", "grand_master_sexay", "scotty_too_hotty", "edge", "christian", "matt_hardy", "jeff_hardy",
              "faarooq", "bradshaw", "d_von_dudley", "buh_buh_ray_dudley", "hardcore_holly", "crash", "big_boss_man", "albert",
              "al_snow", "steve_blackman", "british_bulldog", "mark_henry", "viscera", "andre_the_giant", "bull_buchanan", "essa_rios", "taka_michinoku",
              "chyna", "stephanie_mcmahon", "tori", "terri", "trish_stratus", "lita",
              "ivory", "linda_mcmahon", "the_kat", "mae_young", "ho",
              "vince_mcmahon", "shane_mcmahon", "earl_hebner", "jim_ross" } },
        { "revenge", "Revenge", "WCW/nWo Revenge", {
              "hollywood_hogan", "kevin_nash", "scott_hall", "randy_savage", "mr_perfect", "the_giant", "sting", "lex_luger", "goldberg",
              "rick_steiner", "scott_steiner", "booker_t", "stevie_ray", "rey_mysterio", "roddy_piper", "eric_bischoff",
              "bret_hart", "jim_neidhart" } },
        { "wm2000", "WrestleMania 2000", "WWF WrestleMania 2000", { "jeff_jarrett", "the_blue_meanie" } },
        { "nmplus_v3", "Other/No Mercy Plus", "No Mercy Plus V3", {
              "undertaker_1999", "big_show", "mosh", "thrasher", "pete_gas", "rodney", "joey_abs", "william_regal",
              "gangrel", "tiger_ali_singh", "droz", "mideon", "funaki", "raven" } },
    };
    return C;
}
// The source bit of a game key (0 for a game that needs no extra ROM).
uint32_t bit_of(const std::string& game) {
    return game == "revenge" ? SRC_REVENGE : game == "wm2000" ? SRC_WM2000 : game == "nmplus_v3" ? SRC_NMPLUS : 0;
}

// The game's string IDs as arcade_wrestlers.cpp clean_id makes them (the same rule, so a folder's "builtin" matches as it does
// in the game).
std::string clean_id(const std::string& s) {
    std::string o;
    for (char c : s) {
        const uint8_t u = uint8_t(c);
        if (u >= 0x80 || isalnum(u) || c == '~') o += char(tolower(u));
        else if (o.empty() || o.back() != '_') o += '_';
    }
    while (!o.empty() && o.back() == '_') o.pop_back();
    while (!o.empty() && o[0] == '_') o.erase(0, 1);
    return o.empty() ? std::string("wrestler") : o;
}
// A JSON number, or a string that is wholly a number ("0x0105", "261"); -1 for anything else (arcade_wrestlers.cpp number_of).
int64_t number_of(const json& v) {
    if (v.is_number_integer()) return v.get<int64_t>();
    if (!v.is_string()) return -1;
    const std::string s = v.get<std::string>();
    if (s.empty()) return -1;
    char* end = nullptr;
    const long long n = strtoll(s.c_str(), &end, 0);
    return end && !*end ? n : -1;
}

// The built-in Superstars that have a folder of their own anywhere in wrestlers\ now, by game number: every wrestler.json
// (folders starting with _ or . skipped with all they hold, as the game skips them; nested wrestlers too) whose "builtin" is
// he (and no "based_on": the game's own test, read_one) or whose "replaces" is he -- either folder IS him in the game.
// Map every existing built-in Superstar's game number to his folder path in wrestlers\.
std::map<uint32_t, fs::path> builtin_folder_map(const fs::path& root, const std::map<std::string, uint32_t>& number_of_sid) {
    std::map<uint32_t, fs::path> out;
    std::error_code ec;
    if (!fs::is_directory(root, ec)) return out;
    const auto man = [&](const json& v) -> uint32_t {
        const int64_t n = number_of(v);
        if (n > 0 && n < 0x1000) return uint32_t(n);
        if (!v.is_string()) return 0;
        const auto it = number_of_sid.find(clean_id(v.get<std::string>()));
        return it == number_of_sid.end() ? 0 : it->second;
    };
    for (auto it = fs::recursive_directory_iterator(root, fs::directory_options::skip_permission_denied, ec);
         !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        std::error_code e2;
        if (!it->is_directory(e2)) continue;
        const std::string leaf = it->path().filename().string();
        if (leaf.empty() || leaf[0] == '_' || leaf[0] == '.') { it.disable_recursion_pending(); continue; }
        Bytes b;
        if (!read_file_if(it->path() / "wrestler.json", b)) continue;
        const json j = json::parse(std::string(b.begin(), b.end()), nullptr, false);
        if (!j.is_object()) continue;
        if (j.contains("builtin") && !j.contains("based_on")) if (uint32_t n = man(j["builtin"])) out.emplace(n, it->path());
        if (j.contains("replaces")) if (uint32_t n = man(j["replaces"])) out.emplace(n, it->path());
    }
    return out;
}

std::set<uint32_t> who_has_a_folder(const fs::path& root, const std::map<std::string, uint32_t>& number_of_sid) {
    std::set<uint32_t> out;
    for (const auto& [n, _] : builtin_folder_map(root, number_of_sid)) out.insert(n);
    return out;
}

// The local date and time as text, "YYYY-MM-DD HH:MM", for the record.
std::string now_text() {
    std::time_t t = std::time(nullptr);
    char b[32]; std::strftime(b, sizeof b, "%Y-%m-%d %H:%M", std::localtime(&t));
    return b;
}

// His wrestler.json: who he is, and what the folder is for (the player reads "about").
std::string wrestler_json(const Collection& c, const std::string& sid) {
    ojson w = ojson::object();
    w["about"] = std::string("A built-in Superstar of Ultimate No Mercy, from ") + c.game_name + ". This folder IS him: \"builtin\" names "
                 "him, and everything the folder doesn't give is the game's own data, so as it is he plays exactly as before. "
                 "Put theme.mp3 (or .ogg, .flac, .wav) in it for his entrance theme, titantron.mp4 (or another video) for his Titantron. "
                 "Any field a No Mercy wrestler.json has (name, height, music, looks, moveset ...) and a moves.json or photo.bin "
                 "put in here go over his built-in data. Deleting this folder removes him from the game (the game remembers "
                 "writing it); content\\reimport.txt brings him back. To keep him but leave him off the select, hide him in a "
                 "families.json instead (see the wrestlers folder's README.txt).";
    w["id"] = sid;
    w["builtin"] = sid;
    ojson s = ojson::object();
    s["game"] = c.game_name;
    s["made_by"] = "the game's first start: a built-in Superstar's own folder";
    w["source"] = s;
    return py_dumps(w, PyDump{ 1 }) + "\n";
}

// The collection's stock_roster.json with these IDs in it: the list there kept as it is, the new ones added at its end. A file
// there that isn't such a list is left alone (said in the report): the men written stay, they just aren't removed by deleting.
void add_to_stock_list(const fs::path& col, const std::vector<std::string>& ids, std::vector<std::string>& log, std::vector<std::string>& report) {
    const fs::path p = col / "stock_roster.json";
    ojson j = ojson::object();
    Bytes b;
    if (read_file_if(p, b)) {
        j = ojson::parse(std::string(b.begin(), b.end()), nullptr, false);
        if (!j.is_object() || (j.contains("builtin") && !j["builtin"].is_array())) {
            report.push_back(p.parent_path().filename().string() + "\\stock_roster.json isn't a list the game reads: left as it is (deleting a folder there won't remove him)");
            return;
        }
    } else {
        j["about"] = "The built-in Superstars whose folders this collection holds (their frozen IDs). A man listed here whose folder is gone "
                     "anywhere in wrestlers\\ is REMOVED from the game: no box, never drawn at random. Put his folder back (or take "
                     "his ID out of this list) to bring him back. Written by the game's first start; it only ever adds to it.";
    }
    if (!j.contains("builtin")) j["builtin"] = ojson::array();
    std::set<std::string> there;
    for (const auto& x : j["builtin"]) if (x.is_string()) there.insert(clean_id(x.get<std::string>()));
    int added = 0;
    for (const std::string& id : ids) if (there.insert(id).second) { j["builtin"].push_back(id); added++; }
    if (!added) return;
    write_file(p, py_dumps(j, PyDump{ 1 }) + "\n");
    log.push_back(strf("%s: %d added to its stock list", fs::path(col).filename().string().c_str(), added));
}

}  // namespace

// (folderdata 2026-11-26) the rule that a missing folder removes a man, from the record (ri_builtins.h)
std::vector<RecordedBuiltin> recorded_builtins(const json& ri, uint32_t sources) {
    std::vector<RecordedBuiltin> out;
    const json* rec = ri.is_object() && ri.contains("builtin_folders") && ri["builtin_folders"].is_object() ? &ri["builtin_folders"] : nullptr;
    if (!rec) return out;
    for (const Collection& c : collections()) {
        const uint32_t bit = bit_of(c.game);
        if (std::string(c.game) != "nomercy" && !(sources & bit)) continue;    // (his game isn't there now: he isn't in it)
        if (!rec->contains(c.game) || !(*rec)[c.game].is_object() || (*rec)[c.game].value("state", std::string()) != "done") continue;
        for (const char* id : c.ids) out.push_back({ id, c.folder });
    }
    return out;
}
// The game a built-in Superstar's ID belongs to, or null if the ID isn't a
// built-in one.
const char* builtin_game_of(const std::string& sid) {
    for (const Collection& c : collections())
        for (const char* id : c.ids) if (sid == id) return c.game;
    return nullptr;
}
// Whether a collection's game can be used with the ROMs present; No Mercy's
// always can.
bool builtin_game_present(const std::string& game, uint32_t sources) { return game == "nomercy" || (sources & bit_of(game)) != 0; }

// Whether any collection whose ROM is present still has to have its folders
// written, going by the record.
bool builtin_folders_pending(const json& ri, uint32_t sources) {
    const json* rec = ri.is_object() && ri.contains("builtin_folders") && ri["builtin_folders"].is_object() ? &ri["builtin_folders"] : nullptr;
    for (const Collection& c : collections()) {
        const uint32_t bit = bit_of(c.game);
        if (std::string(c.game) != "nomercy" && !(sources & bit)) continue;
        if (!rec || !rec->contains(c.game) || !(*rec)[c.game].is_object() || (*rec)[c.game].value("state", std::string()) != "done") return true;
        if ((std::string(c.game) == "revenge" || std::string(c.game) == "wm2000") &&
            (*rec)[c.game].value("moves_format", 0) != BUILTIN_MOVES_FMT) return true;
    }
    return false;
}

// Writes a folder for each built-in Superstar of every collection whose ROM
// is present and that hasn't been done (or all of them again on a re-import),
// recording each collection's state as it goes. A folder name that is already
// taken, by the player or anything else, is never reused: the new folder gets
// a suffix.
BuiltinFoldersResult builtin_folders(const BuildPaths& P, Roms& R, json& ri, bool reimport, const std::function<void()>& save,
                                     std::vector<std::string>& log, std::vector<std::string>& report) {
    BuiltinFoldersResult res;
    if (!ri.contains("builtin_folders") || !ri["builtin_folders"].is_object()) ri["builtin_folders"] = json::object();
    json& rec = ri["builtin_folders"];
    // the frozen IDs and their game numbers (firstrun\romimport\roster_ids.json: the mod's gen\roster_ids.json)
    std::map<std::string, uint32_t> number_of_sid;
    {
        Bytes b;
        const json j = read_file_if(P.data / "roster_ids.json", b) ? json::parse(std::string(b.begin(), b.end()), nullptr, false) : json();
        if (j.is_object()) for (auto it = j.begin(); it != j.end(); ++it) if (it.value().is_number_integer()) number_of_sid[it.key()] = it.value().get<uint32_t>();
        if (number_of_sid.empty()) { log.push_back("built-in Superstars' folders: roster_ids.json can't be read -- none written"); return res; }
    }
    std::set<uint32_t> has;
    bool scanned = false;
    for (const Collection& c : collections()) {
        const bool nm = std::string(c.game) == "nomercy";
        if (!nm && !R.rom(c.game)) continue;                       // (a source game the player hasn't got: made when it comes)
        if (!reimport && rec.contains(c.game) && rec[c.game].is_object() && rec[c.game].value("state", std::string()) == "done") continue;
        if (!scanned) { has = who_has_a_folder(P.wrestlers, number_of_sid); scanned = true; }
        res.ran = true;
        rec[c.game] = { { "state", "failed" }, { "when", now_text() } };
        save();
        const fs::path col = P.wrestlers / fs::path(c.folder);
        json list = json::array();
        std::vector<std::string> listed;
        for (const char* id : c.ids) {
            const auto n = number_of_sid.find(id);
            if (n == number_of_sid.end()) { log.push_back(strf("built-in %s isn't in roster_ids.json: no folder", id)); continue; }
            if (has.count(n->second)) { res.had++; continue; }     // (he has a folder already, wherever it is: his, as it is)
            // his folder's name: his ID; a name taken (anything there, the player's or not) gets "_builtin", then "~2" ...
            fs::path dir = col / id;
            std::error_code ec;
            for (int k = 1; fs::exists(dir, ec); k++)
                dir = col / (k == 1 ? std::string(id) + "_builtin" : strf("%s_builtin~%d", id, k));
            if (dir.filename() != id) report.push_back(strf("%s\\%s is taken: the built-in %s's folder is %s", fs::path(c.folder).make_preferred().string().c_str(), id, id, dir.filename().string().c_str()));
            write_file(dir / "wrestler.json", wrestler_json(c, id));
            has.insert(n->second);
            listed.push_back(id);
            list.push_back(fs::relative(dir, P.wrestlers).generic_string());
            res.written++;
        }
        if (!listed.empty()) add_to_stock_list(col, listed, log, report);
        if (nm) {
            std::error_code caw_ec;
            const fs::path caw_dir = P.wrestlers / "caw";
            fs::create_directories(caw_dir, caw_ec);
            const fs::path caw_readme = caw_dir / "README.txt";
            if (!fs::exists(caw_readme, caw_ec)) {
                write_file(caw_readme,
                    "Created Wrestlers (CAW)\n"
                    "=======================\n\n"
                    "Each Superstar you create and save in SmackDown Mall automatically gets\n"
                    "its own folder here (wrestlers\\caw\\<wrestler_name>\\wrestler.json).\n\n"
                    "- Custom entrance media: drop theme.mp3 (.ogg, .flac, .wav) and/or\n"
                    "  titantron.mp4 (or another video) inside your CAW's folder.\n"
                    "- Sharing CAWs: zip any CAW folder here and send it to another player;\n"
                    "  dropping it into their wrestlers\\caw\\ loads it as a playable folder\n"
                    "  wrestler (including all 4 attires, imported CAW parts, moveset, and\n"
                    "  custom media) without taking up any of their 18 Create-a-Wrestler slots.\n"
                    "- Unlimited CAWs: copy a finished CAW's folder to a new folder name here\n"
                    "  to keep it as a permanent folder wrestler and free up its in-game slot.\n");
            }
            log.push_back("nomercy: created wrestlers folder ready (wrestlers\\caw)");
        }
        rec[c.game] = { { "state", "done" }, { "when", now_text() }, { "folders", list } };
        log.push_back(strf("%s: %zu built-in Superstars' folders written (wrestlers\\%s)", c.game, list.size(), fs::path(c.folder).make_preferred().string().c_str()));
        save();
    }

    // Generate authentic native moves.json for the 18 built-in Revenge ports and 2 built-in WM2000 ports
    // (giving them full access to movelib_revenge.bin, movelib_revenge_taunts.bin, movelib_wm2000.bin,
    // derived steps, and per-slot records, while preserving any user-edited moves.json via SHA-256 check).
    auto write_builtin_moves_if_clean = [&](const fs::path& dir, const std::string& sid, const std::string& content,
                                            json& sha_map) -> bool {
        const fs::path mp = dir / "moves.json";
        Bytes existing;
        if (read_file_if(mp, existing)) {
            const std::string cur_sha = sha256_hex(existing);
            const std::string prev_sha = sha_map.is_object() ? sha_map.value(sid, std::string()) : std::string();
            if (prev_sha.empty() || cur_sha != prev_sha) return false;  // player-edited: never overwrite
        }
        write_file(mp, content);
        sha_map[sid] = sha256_hex(reinterpret_cast<const uint8_t*>(content.data()), content.size());
        return true;
    };

    if (R.rom("revenge") && rec.contains("revenge") && rec["revenge"].is_object() &&
        (reimport || rec["revenge"].value("moves_format", 0) != BUILTIN_MOVES_FMT)) {
        static const struct { const char* sid; int rev_file; int ref; } kRevBuiltins[] = {
            { "bret_hart", 0x143, 15 }, { "jim_neidhart", 0x1C1, 34 }, { "hollywood_hogan", 0x17F, 1 },
            { "kevin_nash", 0x1BE, 3 }, { "scott_hall", 0x173, 10 }, { "randy_savage", 0x1EB, 9 },
            { "mr_perfect", 0x17C, 19 }, { "the_giant", 0x167, 4 }, { "sting", 0x1F7, 1 },
            { "lex_luger", 0x1A9, 21 }, { "goldberg", 0x16D, 2 }, { "rick_steiner", 0x1DC, 34 },
            { "scott_steiner", 0x1EE, 19 }, { "booker_t", 0x140, 23 }, { "stevie_ray", 0x1F4, 33 },
            { "rey_mysterio", 0x1B8, 48 }, { "roddy_piper", 0x1D0, 6 }, { "eric_bischoff", 0x13A, 61 },
        };
        try {
            const auto fmap = builtin_folder_map(P.wrestlers, number_of_sid);
            RiData rid{ P.data };
            const std::vector<RevRecord> ros = rev_roster(R, rid);
            std::map<int, const RevRecord*> by_mf;
            std::vector<int> pop;
            for (const auto& r : ros) {
                if (r.moveset_file) {
                    by_mf.emplace(*r.moveset_file, &r);
                    pop.push_back(*r.moveset_file);
                }
            }
            RevMoves M(R, P.data, P.data / "handlers" / "revenge");
            if (!rec["revenge"].contains("moves_sha") || !rec["revenge"]["moves_sha"].is_object())
                rec["revenge"]["moves_sha"] = json::object();
            int wrote_n = 0;
            for (const auto& b : kRevBuiltins) {
                auto nit = number_of_sid.find(b.sid);
                if (nit == number_of_sid.end()) continue;
                auto fit = fmap.find(nit->second);
                if (fit == fmap.end()) continue;
                auto rit = by_mf.find(b.rev_file);
                if (rit == by_mf.end()) continue;
                RevManInfo info{ rit->second, b.sid, b.ref, 0, &pop };
                auto piece = M.man(info);
                if (piece && piece->moves_json && write_builtin_moves_if_clean(fit->second, b.sid, *piece->moves_json, rec["revenge"]["moves_sha"]))
                    wrote_n++;
            }
            rec["revenge"]["moves_format"] = BUILTIN_MOVES_FMT;
            res.ran = true;
            log.push_back(strf("revenge: %d built-in Superstars' moves.json updated (format %d)", wrote_n, BUILTIN_MOVES_FMT));
            save();
        } catch (const std::exception& e) {
            log.push_back(strf("revenge: built-in moves.json skipped (%s)", e.what()));
        }
    }

    if (R.rom("wm2000") && rec.contains("wm2000") && rec["wm2000"].is_object() &&
        (reimport || rec["wm2000"].value("moves_format", 0) != BUILTIN_MOVES_FMT)) {
        try {
            const auto fmap = builtin_folder_map(P.wrestlers, number_of_sid);
            auto wrom = R.rom("wm2000");
            const std::vector<WmRecord> ros = wm_roster(wm_main_ram(*wrom));
            WmMoveLib L(R, P.data, P.data / "handlers" / "wm2000" / "wrestlers");
            if (!rec["wm2000"].contains("moves_sha") || !rec["wm2000"]["moves_sha"].is_object())
                rec["wm2000"]["moves_sha"] = json::object();
            int wrote_n = 0;
            for (const auto& w : L.who()) {
                if (!w.ported) continue;
                auto nit = number_of_sid.find(w.sid);
                if (nit == number_of_sid.end()) continue;
                auto fit = fmap.find(nit->second);
                if (fit == fmap.end()) continue;
                WmMoves mv = L.man(w.sid, ros.at((size_t)w.roster_index), w.reference_ordinal);
                if (write_builtin_moves_if_clean(fit->second, w.sid, mv.moves_json, rec["wm2000"]["moves_sha"]))
                    wrote_n++;
            }
            rec["wm2000"]["moves_format"] = BUILTIN_MOVES_FMT;
            res.ran = true;
            log.push_back(strf("wm2000: %d built-in Superstars' moves.json updated (format %d)", wrote_n, BUILTIN_MOVES_FMT));
            save();
        } catch (const std::exception& e) {
            log.push_back(strf("wm2000: built-in moves.json skipped (%s)", e.what()));
        }
    }

    return res;
}

namespace {

constexpr int NMPLUS_MEDIA_FMT = 5;

bool folder_has_stem_media(const fs::path& dir, const std::vector<const char*>& stems, bool include_bin) {
    std::error_code ec;
    if (!fs::is_directory(dir, ec)) return false;
    for (const auto& entry : fs::directory_iterator(dir, ec)) {
        if (!entry.is_regular_file(ec)) continue;
        std::string stem = entry.path().stem().string();
        std::string ext = entry.path().extension().string();
        for (char& c : stem) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        for (char& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (ext.empty() || ext == ".meta" || ext == ".json" || ext == ".txt") continue;
        if (!include_bin && ext == ".bin") continue;
        for (const char* s : stems) {
            if (stem == s) return true;
        }
    }
    return false;
}

bool legacy_nmplus_media_was_enabled(const fs::path& top) {
    const fs::path cfg = top / "mod_config" / "nomercy_arcade.json";
    std::error_code ec;
    if (!fs::is_regular_file(cfg, ec)) return false; // Fresh install -> preserve stock No Mercy defaults
    std::ifstream f(cfg);
    if (!f.good()) return false;
    const json j = json::parse(f, nullptr, false);
    if (!j.is_object()) return false;
    const json& root = (j.contains("storage") && j["storage"].is_object()) ? j["storage"] : j;
    if (root.contains("nmplus_media")) {
        const auto& v = root["nmplus_media"];
        if (v.is_boolean()) return v.get<bool>();
        if (v.is_number_integer()) return v.get<int>() != 0;
        if (v.is_number_unsigned()) return v.get<unsigned>() != 0u;
        return false;
    }
    // Older existing install without explicit key (settings_version >= 1) previously defaulted nmplus_media = 1
    if (root.contains("settings_version") && root["settings_version"].is_number_integer() &&
        root["settings_version"].get<int>() >= 1) {
        return true;
    }
    return false;
}

}  // namespace

void sync_nmplus_wrestler_media(const BuildPaths& P, nlohmann::json& firstrun_rec, bool reimport,
                                const std::function<void()>& save, std::vector<std::string>& log) {
    if (!firstrun_rec.is_object()) return;
    json& nmp_rec = firstrun_rec["nmplus_media"];
    if (!nmp_rec.is_object()) nmp_rec = json::object();
    const bool need_extract = reimport || (nmp_rec.value("format", 0) != NMPLUS_MEDIA_FMT);
    const bool need_migrate = !nmp_rec.value("migrated", false) ||
                              (nmp_rec.value("format", 0) < 3 && !nmp_rec.value("legacy_enabled", false));
    if (!need_extract && !need_migrate) return;

    std::error_code ec;
    Roms R(P.roms);
    auto nmp = R.rom("nmplus_v3");
    auto van = R.rom("nomercy");
    if (!nmp || !van) {
        if (need_migrate) {
            nmp_rec["migrated"] = true;
            nmp_rec["legacy_enabled"] = false;
            save();
        }
        return;
    }

    // Load stock No Mercy roster_ids.json -> map frozen sid -> roster number -> wrestler folder
    std::map<std::string, uint32_t> number_of_sid;
    try {
        const Bytes rb = read_file(P.data / "roster_ids.json");
        const json rj = json::parse(std::string(rb.begin(), rb.end()));
        for (auto it = rj.begin(); it != rj.end(); ++it) {
            if (it.value().is_string()) {
                number_of_sid[it.key()] = static_cast<uint32_t>(std::stoul(it.value().get<std::string>(), nullptr, 0));
            } else if (it.value().is_number_integer()) {
                number_of_sid[it.key()] = static_cast<uint32_t>(it.value().get<int>());
            }
        }
    } catch (...) {
        return;
    }
    const auto fmap = builtin_folder_map(P.wrestlers, number_of_sid);
    const auto& nm_ids = collections()[0].ids; // 64 stock No Mercy wrestlers
    std::map<uint32_t, std::string> sid_of_number;
    for (const char* sid_c : nm_ids) {
        auto nit = number_of_sid.find(sid_c);
        if (nit != number_of_sid.end()) sid_of_number[nit->second] = sid_c;
    }

    if (need_extract) {
        try {
            const Bytes van_sel = make_image("van_sel", P.data / "loadmaps", R);
            const Bytes nm_ram = make_image("nm_pick", P.data / "loadmaps", R);
            const NmBank nb = nmplus_bank(nm_ram, R);
            const Bytes& n = nb.ram;
            const uint32_t B = nb.B, C = nb.C, NM_SONGS = 0x80470700u;
            constexpr uint32_t NM_STRUCTS = 0x80401010u;
            constexpr uint32_t NM_ENTR = 0x22C1F0u;
            auto u32 = [&](const Bytes& buf, uint32_t a) { return be32(buf, a & 0x7FFFFFu); };
            auto u16 = [&](const Bytes& buf, uint32_t a) { return (uint32_t)be16(buf, a & 0x7FFFFFu); };
            auto s16 = [&](const Bytes& buf, uint32_t a) { return sx16(be16(buf, a & 0x7FFFFFu)); };
            const uint32_t P_tbl = u32(n, C + 0x2Cu);
            const uint32_t LV_tbl = u32(n, C + 0x24u);
            const uint32_t TU_tbl = u32(n, C + 0x28u);
            const uint32_t recs_base = u32(van_sel, 0x80047E90u);
            const RomFiles& nmp_files = *R.files("nmplus_v3");

            // Map each wrestler ID in No Mercy Plus V3's NM_STRUCTS to its actual NM+ V3 (mus_slot, vid_slot).
            // Matching by wrestler ID (not ordinal) avoids ordinal collisions (e.g. ord 5 = Big Show in NM+ vs Richards)
            // and picks up relocated NM+ V3 slots such as Undertaker's biker theme (slot 72) and Angle/Benoit/Guerrero/etc.
            std::map<uint32_t, std::pair<uint8_t, uint8_t>> nmp_slots_by_wid;
            for (uint32_t o = 1u; o <= 96u; ++o) {
                const uint32_t a = (NM_STRUCTS + o * 0x50u) & 0x7FFFFFu;
                if (a + 6u > nm_ram.size()) break;
                const uint32_t nwid = be16(nm_ram, a);
                if (nwid != 0u && !nmp_slots_by_wid.count(nwid)) {
                    nmp_slots_by_wid[nwid] = { nm_ram[a + 4u], nm_ram[a + 5u] };
                }
            }

            if (!nmp_rec.contains("men") || !nmp_rec["men"].is_object()) nmp_rec["men"] = json::object();
            int themes_made = 0, videos_made = 0, skipped = 0;

            for (uint32_t ord = 1u; ord <= 64u; ++ord) {
                const uint32_t cs_ptr = u32(van_sel, 0x80047124u + 16u * ord);
                if ((cs_ptr & 0x7FFFFFu) + 2u > van_sel.size()) continue;
                const uint32_t wid = u16(van_sel, cs_ptr);
                // Chris Benoit's stock ROM ID (0x0201) is remapped to frozen roster ID 0x0205 (Big Show took 0x0201).
                const uint32_t lookup_wid = (wid == 0x0201u) ? 0x0205u : wid;
                auto sit = sid_of_number.find(lookup_wid);
                if (sit == sid_of_number.end()) continue;
                auto fit = fmap.find(lookup_wid);
                if (fit == fmap.end() || !fs::is_directory(fit->second, ec)) continue;
                const std::string& sid = sit->second;

                const uint32_t rec_addr = recs_base + (ord * 4u) * 0x4Eu;
                if ((rec_addr & 0x7FFFFFu) + 0x4Eu > van_sel.size()) continue;
                uint8_t mus_slot = van_sel[(rec_addr + 0x4Bu) & 0x7FFFFFu];
                uint8_t vid_slot = van_sel[(rec_addr + 0x4Cu) & 0x7FFFFFu];
                if (auto nit = nmp_slots_by_wid.find(wid); nit != nmp_slots_by_wid.end()) {
                    mus_slot = nit->second.first;
                    if (nit->second.second >= 1u && nit->second.second <= 43u) vid_slot = nit->second.second;
                }

                const fs::path opt_dir = fit->second / "nmplus";
                json& item = nmp_rec["men"][sid];
                if (!item.is_object()) item = json::object();
                if (!item.contains("files") || !item["files"].is_object()) item["files"] = json::object();

                // 1. Extract No Mercy Plus V3 entrance theme via NM+ V3's own NM_ENTR table (covers all bank-backed slots, including 65..87)
                if (mus_slot >= 1u && NM_ENTR + 12u * static_cast<uint32_t>(mus_slot) + 2u <= nmp->size()) {
                    const int song = sx16(be16(&(*nmp)[NM_ENTR + 12u * static_cast<uint32_t>(mus_slot)]));
                    const int k = (song >= 0 && song < 160) ? s16(n, NM_SONGS + 2u * static_cast<uint32_t>(song)) : -1;
                    if (k >= 0 && k < 0x2C0) {
                        uint32_t p = u32(n, B + 0x18u + 8u * static_cast<uint32_t>(k));
                        uint32_t q = p;
                        while ((q & 0x7FFFFFu) < n.size() && n[q & 0x7FFFFFu] != 0x80u) q++;
                        uint32_t inst_pos = p;
                        while (inst_pos < q && n[inst_pos & 0x7FFFFFu] != 0x81u) inst_pos++;
                        if (inst_pos + 1u < q) {
                            const uint32_t ni = u16(n, u32(n, B + 0x14u) + 2u * n[(inst_pos + 1u) & 0x7FFFFFu]);
                            const uint32_t e = u32(n, P_tbl + 4u * ni);
                            const uint32_t base = u32(n, e);
                            const uint32_t ln = u32(n, e + 4u);
                            if (ln >= 18u && base + ln <= nmp->size()) {
                                Bytes meta(0xD8, 0);
                                std::memcpy(&meta[0], &n[e & 0x7FFFFFu], 0x18);
                                put_be32(&meta[0], 0u);
                                put_be32(&meta[4], ln);
                                std::memcpy(&meta[0x18], &n[u32(n, e + 0x10u) & 0x7FFFFFu], 0x88);
                                const uint32_t lp = u32(n, e + 0x0Cu);
                                if (lp) std::memcpy(&meta[0xA0], &n[lp & 0x7FFFFFu], 0x2C);
                                meta[0xD0] = n[(LV_tbl & 0x7FFFFFu) + ni];
                                meta[0xD1] = lp ? 1u : 0u;
                                const uint32_t tune = u32(n, TU_tbl + 4u * ni);
                                put_be32(&meta[0xD4], tune);

                                const fs::path tbin = opt_dir / "theme.bin";
                                const fs::path tmeta = opt_dir / "theme.meta";
                                const bool can_write = !fs::exists(tbin, ec) ||
                                    (item["files"].contains("theme.bin") &&
                                     sha256_hex(read_file(tbin)) == item["files"]["theme.bin"].get<std::string>());
                                if (can_write) {
                                    fs::create_directories(opt_dir, ec);
                                    Bytes pcm(nmp->begin() + base, nmp->begin() + base + ln);
                                    write_file(tbin, pcm);
                                    write_file(tmeta, meta);
                                    item["files"]["theme.bin"] = sha256_hex(pcm);
                                    item["files"]["theme.meta"] = sha256_hex(meta);
                                    themes_made++;
                                } else {
                                    skipped++;
                                }
                            }
                        }
                    }
                }

                // 2. Extract No Mercy Plus V3 Titantron video (slots 1..43 -> 72 CI8 frames @ 4624 bytes)
                if (vid_slot >= 1u && vid_slot <= 43u) {
                    const fs::path vbin = opt_dir / "video.bin";
                    const bool can_write = !fs::exists(vbin, ec) ||
                        (item["files"].contains("video.bin") &&
                         sha256_hex(read_file(vbin)) == item["files"]["video.bin"].get<std::string>());
                    if (can_write) {
                        Bytes vid_bytes;
                        vid_bytes.reserve(72u * 4624u);
                        bool ok_vid = true;
                        for (int fi = 0; fi < 72; ++fi) {
                            const uint32_t fid = 0x6500u + 72u * static_cast<uint32_t>(vid_slot - 1u) + static_cast<uint32_t>(fi);
                            const Bytes* fd = nmp_files.get(fid);
                            if (!fd) { ok_vid = false; break; }
                            if (fd->size() == 4624u) {
                                vid_bytes.insert(vid_bytes.end(), fd->begin(), fd->end());
                            } else if (fd->size() == 2096u) {
                                static const uint8_t HDR2[8] = { 0x08, 0x02, 0x01, 0, 0, 0, 0, 0 };
                                vid_bytes.insert(vid_bytes.end(), fd->begin(), fd->begin() + 8);
                                vid_bytes.insert(vid_bytes.end(), HDR2, HDR2 + 8);
                                vid_bytes.insert(vid_bytes.end(), fd->begin() + 16, fd->begin() + 48);
                                vid_bytes.insert(vid_bytes.end(), 480u, 0u);
                                for (size_t b = 48u; b < fd->size(); ++b) {
                                    vid_bytes.push_back((*fd)[b] >> 4);
                                    vid_bytes.push_back((*fd)[b] & 15u);
                                }
                            } else {
                                ok_vid = false;
                                break;
                            }
                        }
                        if (ok_vid && vid_bytes.size() == 72u * 4624u) {
                            fs::create_directories(opt_dir, ec);
                            write_file(vbin, vid_bytes);
                            item["files"]["video.bin"] = sha256_hex(vid_bytes);
                            videos_made++;
                        }
                    } else {
                        skipped++;
                    }
                }
            }
            nmp_rec["format"] = NMPLUS_MEDIA_FMT;
            nmp_rec["dir"] = "nmplus";
            log.push_back(strf("nmplus_media: extracted %d themes and %d Titantron videos into per-wrestler nmplus\\ folders (%d player files preserved)",
                               themes_made, videos_made, skipped));
        } catch (const std::exception& ex) {
            log.push_back(std::string("nmplus_media: extraction skipped (") + ex.what() + ")");
        }
    }

    // One-time idempotent legacy migration: if this was an existing install with the old global
    // `nmplus_media` switch enabled, activate each wrestler's Plus assets at top-level ONLY where
    // the wrestler has no custom top-level theme/video already. Fresh installs & disabled legacy
    // installs stay on stock No Mercy defaults.
    if (need_migrate) {
        const bool was_enabled = legacy_nmplus_media_was_enabled(P.game);
        int mig_themes = 0, mig_videos = 0;
        if (was_enabled) {
            for (const char* sid_c : nm_ids) {
                auto nit = number_of_sid.find(sid_c);
                if (nit == number_of_sid.end()) continue;
                auto fit = fmap.find(nit->second);
                if (fit == fmap.end() || !fs::is_directory(fit->second, ec)) continue;
                const fs::path opt_dir = fit->second / "nmplus";
                if (!fs::is_directory(opt_dir, ec)) continue;
                if (!folder_has_stem_media(fit->second, { "theme" }, true) &&
                    fs::is_regular_file(opt_dir / "theme.bin", ec) &&
                    fs::is_regular_file(opt_dir / "theme.meta", ec)) {
                    fs::copy_file(opt_dir / "theme.bin", fit->second / "theme.bin", fs::copy_options::skip_existing, ec);
                    fs::copy_file(opt_dir / "theme.meta", fit->second / "theme.meta", fs::copy_options::skip_existing, ec);
                    if (!ec) mig_themes++;
                }
                if (!folder_has_stem_media(fit->second, { "titantron", "video" }, true) &&
                    fs::is_regular_file(opt_dir / "video.bin", ec)) {
                    fs::copy_file(opt_dir / "video.bin", fit->second / "video.bin", fs::copy_options::skip_existing, ec);
                    if (!ec) mig_videos++;
                }
            }
        }
        nmp_rec["migrated"] = true;
        nmp_rec["legacy_enabled"] = was_enabled;
        log.push_back(was_enabled
            ? strf("nmplus_media: migrated legacy enabled install (%d themes, %d videos activated per-wrestler; existing customizations preserved)",
                   mig_themes, mig_videos)
            : "nmplus_media: fresh/disabled install preserved on stock No Mercy defaults (Plus assets available in <wrestler>\\nmplus\\)");
    }
    save();
}

}  // namespace ri
