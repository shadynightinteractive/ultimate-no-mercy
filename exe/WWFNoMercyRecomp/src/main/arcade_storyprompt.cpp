// arcade_storyprompt.cpp -- New feature (Ultimate No Mercy) -- storyprompt, 2026-11-27: the AI story prompt with the player's own
// roster.
//
// (2026-11-27) A generator for the prompt, so it names the player's own folders. stories\AI_STORY_PROMPT.md
// is the prompt a player gives an AI so it writes a story that compiles (stories\README.md says how). Its rules, samples and
// checklist come from the story compiler's own tables (mod gen\storyprompt.py); its ROSTER and GROUPS are the player's real
// roster: every wrestler folder in his game (the built-ins as he edited them, the imported ones, his own), not those hidden by
// a families.json, each by the string ID a story names him by, with his voice. The release ships the prompt as a TEMPLATE
// (firstrun\stories\AI_STORY_PROMPT.template.md: the text with the lines @@ROSTER@@ and @@GROUPS@@), and this fills it:
//   - each man's line: his string ID; his name when the game ships no voice for him; his voice -- stories\_voices.json's (by
//     his game number, as the story compiler reads it), each field his folder's "voice" gives in its place (the compiler's
//     voice tokens do the same: arcade_stories.cpp load_roster) -- else his nickname. In game-number order.
//   - each group of stories\_roster.json ("@GROUP:<NAME>", in the file's order): its members on that roster, by string ID.
// It is written on a start where the text changed (the roster, the groups, the voices or a new release's template): its
// SHA-256 and what it was made from are kept in content\story_prompt.json. So it is never in the zip (an unzip can't write
// over it), and a start whose text is the same leaves the file alone. gen\storyprompt.py --check <game folder> makes the same
// text from that record and the install's files, and compares (the two generators must agree).
// A game folder without the template (a developer's install) gets no prompt.
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <map>
#include <stdexcept>
#include <string>
#include <tuple>
#include <vector>
#include "json/json.hpp"
#include "arcade_host.h"
#include "arcade_startup_status.h"
#include "../romimport/ri_core.h"

void arcade_wrestlers_each_prompt_row(const std::function<void(const std::string&, int, const std::string&, const std::string&, bool, const nlohmann::json&)>& use);

namespace {
namespace fs = std::filesystem;
using json = nlohmann::json;
using ojson = nlohmann::ordered_json;     // (the files' own key order, as Python's json reads them)
using Voice = std::map<int, std::vector<std::string>>;

// the compilers' voice fields and limits (storyc.py VOICE_KEYS / VOICE_MAX, arcade_stories.cpp: the same)
const std::vector<std::pair<std::string, int>> VKEYS = { {"nickname", 1}, {"catchphrases", 2}, {"signoff", 3}, {"finisher", 4}, {"insult", 5} };
const std::map<int, size_t> VMAX = { {1, 20}, {2, 40}, {3, 40}, {4, 24}, {5, 16} };
// a line's order of them
const std::vector<std::pair<std::string, int>> SHOWN = { {"nickname", 1}, {"finisher", 4}, {"insult", 5}, {"catchphrases", 2}, {"signoff", 3} };

// printable ASCII, not empty (a signoff may hold its line break)
bool plain(const std::string& t, bool newline = false) {
    if (t.empty()) return false;
    for (unsigned char c : t) if (!((c >= 0x20 && c <= 0x7E) || (newline && c == '\n'))) return false;
    return true;
}
// The members of a "voice" field as a list: a single text gives one item, a
// list gives its members, anything else gives none.
template <class J> std::vector<const J*> items(const J& v) {     // a text, or a list's members ("voice" fields)
    std::vector<const J*> out;
    if (v.is_string()) out.push_back(&v);
    else if (v.is_array()) for (const J& x : v) out.push_back(&x);
    return out;
}
// Splits text at line feeds. There is always at least one line, and a
// trailing line feed gives a last empty one.
std::vector<std::string> split_lines(const std::string& t) {
    std::vector<std::string> out(1);
    for (char c : t) { if (c == '\n') out.emplace_back(); else out.back() += c; }
    return out;
}

// stories\_voices.json as the compilers read it (storyc.py voices(), arcade_stories.cpp load_voices: the same leniency) ->
// game number -> his fields; the default left out
std::map<int, Voice> shipped_voices(const fs::path& path) {
    std::map<int, Voice> out;
    ri::Bytes b;
    if (!ri::read_file_if(path, b)) return out;
    ojson j;
    try { j = ojson::parse(std::string(b.begin(), b.end())); } catch (const std::exception&) { return out; }
    if (!j.is_object()) return out;
    for (auto it = j.begin(); it != j.end(); ++it) {
        if (it.key() == "default" || !it.value().is_object()) continue;
        const ojson& d = it.value();
        if (!d.contains("id") || !d["id"].is_string()) continue;
        const std::string& s = d["id"].get_ref<const std::string&>();
        if (s.size() < 3 || s.size() > 6 || s[0] != '0' || s[1] != 'x') continue;
        bool ok = true;
        for (size_t k = 2; k < s.size(); k++) ok = ok && isxdigit((unsigned char)s[k]);
        if (!ok) continue;
        const int vid = int(strtol(s.c_str() + 2, nullptr, 16));
        if (!(vid > 0 && vid < 0x1000)) continue;
        Voice f;
        for (const auto& [key, fld] : VKEYS) {
            if (!d.contains(key)) continue;
            std::vector<std::string> v;
            for (const ojson* x : items(d[key])) if (x->is_string() && v.size() < 15) v.push_back(x->get<std::string>());
            if (!v.empty()) f[fld] = v;
        }
        out[vid] = f;
    }
    return out;
}

// one ROSTER line (gen\storyprompt.py row_line: the same)
std::string row_line(const std::string& sid, const std::string& name, const std::string& nick, bool shipped, const Voice& voice) {
    std::string out = sid;
    if (!shipped && plain(name)) out += " | name: " + name;
    if (!voice.empty()) {
        for (const auto& [label, fld] : SHOWN) {
            const auto it = voice.find(fld);
            if (it == voice.end()) continue;
            std::string t;
            if (fld == 2) { for (size_t k = 0; k < it->second.size(); k++) t += (k ? " / " : "") + it->second[k]; }
            else { t = it->second[0]; std::replace(t.begin(), t.end(), '\n', ' '); }
            out += " | " + label + ": " + t;
        }
    } else if (plain(nick)) out += " | nickname: " + nick;
    return out;
}
// A copy of text with the first occurrence of "what" replaced.
std::string replace_first(std::string t, const std::string& what, const std::string& with) {
    const size_t at = t.find(what);
    if (at != std::string::npos) t.replace(at, what.size(), with);
    return t;
}
}  // namespace

// A wrestler folder's "voice" as the game uses it: each field a text or a list of texts, every one plain ASCII within the
// compilers' limits (nickname 20 characters, catchphrase 40, signoff two lines of 40, finisher 24, insult 16), 15 at most; what
// doesn't fit is left out -- said in the log when `where` names the folder (the scan, once). (gen\storyprompt.py folder_voice:
// the same.)
std::map<int, std::vector<std::string>> arcade_folder_voice(const json& d, const std::string& where) {
    Voice f;
    if (!d.is_object()) {
        if (!where.empty() && !d.is_null()) fprintf(stderr, "[wrestlers] %s: \"voice\" must be an object (nickname, finisher, insult, catchphrases, signoff): not used\n", where.c_str());
        return f;
    }
    for (const auto& [key, fld] : VKEYS) {
        if (!d.contains(key)) continue;
        std::vector<std::string> ok;
        for (const json* x : items(d[key])) {
            bool good = x->is_string() && plain(x->get_ref<const std::string&>(), fld == 3);
            if (good) {
                const std::vector<std::string> ls = split_lines(x->get_ref<const std::string&>());
                good = ls.size() <= (fld == 3 ? 2u : 1u);
                for (const std::string& l : ls) good = good && !l.empty() && l.size() <= VMAX.at(fld);
            }
            if (good) ok.push_back(x->get<std::string>());
            else if (!where.empty())
                fprintf(stderr, "[wrestlers] %s: \"voice\" %s %s left out (plain text, %zu characters a line at most%s)\n", where.c_str(), key.c_str(),
                        x->dump().c_str(), VMAX.at(fld), fld == 3 ? ", two lines" : ", one line");
        }
        if (ok.size() > 15) ok.resize(15);
        if (!ok.empty()) f[fld] = ok;
    }
    if (!where.empty()) fflush(stderr);
    return f;
}

// Writes the story-writing prompt file from its template, filling in the
// roster: every wrestler folder that isn't hidden, by game number, and the
// groups of stories\_roster.json. Skipped on a developer's install with no
// template. A prompt file the player has changed is never lost: it is kept
// aside before a new one is written.
void arcade_storyprompt_write() {
    const fs::path top = arcade::program_folder();
    const fs::path tpath = top / "firstrun" / "stories" / "AI_STORY_PROMPT.template.md";
    ri::Bytes tb;
    if (!ri::read_file_if(tpath, tb)) {
        fprintf(stderr, "[stories] no %s: the AI story prompt isn't written (a developer's install)\n", arcade::shown(tpath).c_str());
        fflush(stderr);
        return;
    }
    const std::string tmpl(tb.begin(), tb.end());
    // the roster: every wrestler folder but the hidden, by game number
    struct Row { std::string sid; int number; std::string name, nick; bool hidden; json voice; };
    std::vector<Row> rows;
    arcade_wrestlers_each_prompt_row([&](const std::string& sid, int number, const std::string& name, const std::string& nick, bool hidden, const json& voice) {
        rows.push_back({ sid, number, name, nick, hidden, voice });
    });
    const std::map<int, Voice> sv = shipped_voices(top / "stories" / "_voices.json");
    std::vector<const Row*> listed;
    for (const Row& r : rows) if (!r.hidden) listed.push_back(&r);
    std::stable_sort(listed.begin(), listed.end(), [](const Row* a, const Row* b) { return a->number < b->number; });
    std::string roster;
    std::map<int, std::string> sid_of;
    for (const Row* r : listed) {
        const auto s = sv.find(r->number);
        Voice v = s != sv.end() ? s->second : Voice();
        for (auto& [fld, lines] : arcade_folder_voice(r->voice, std::string())) v[fld] = lines;
        roster += (roster.empty() ? "" : "\n") + row_line(r->sid, r->name, r->nick, s != sv.end(), v);
        sid_of.emplace(r->number, r->sid);
    }
    if (roster.empty()) roster = "(none)";
    // the groups: stories\_roster.json's, in its order, their members on that roster
    std::string groups;
    {
        ri::Bytes rb;
        ojson rj;
        if (ri::read_file_if(top / "stories" / "_roster.json", rb)) {
            try { rj = ojson::parse(std::string(rb.begin(), rb.end())); } catch (const std::exception&) { rj = ojson(); }
        }
        if (rj.is_object())
            for (auto it = rj.begin(); it != rj.end(); ++it) {
                if (it.key().rfind("@GROUP:", 0) != 0 || !it.value().is_array()) continue;
                std::string members;
                for (const ojson& x : it.value()) {
                    if (!x.is_number_integer()) continue;
                    const auto m = sid_of.find(int(x.get<int64_t>()));
                    if (m != sid_of.end()) members += (members.empty() ? "" : ", ") + m->second;
                }
                if (members.empty()) continue;
                std::string name = it.key().substr(7);
                for (char& c : name) if (c >= 'A' && c <= 'Z') c = char(c + 32);
                char head[64];
                snprintf(head, sizeof head, "  %-16s ", name.c_str());
                std::string line = name.size() < 40 ? std::string(head) : "  " + name + " ";
                groups += (groups.empty() ? "" : "\n") + line + members;
            }
    }
    if (groups.empty()) groups = "  (none)";
    const std::string text = replace_first(replace_first(tmpl, "@@ROSTER@@", roster), "@@GROUPS@@", groups);
    const std::string sha = ri::sha256_hex(reinterpret_cast<const uint8_t*>(text.data()), text.size());

    const fs::path out = top / "stories" / "AI_STORY_PROMPT.md", note = top / "content" / "story_prompt.json";
    json rec;
    {
        ri::Bytes nb;
        if (ri::read_file_if(note, nb)) { try { rec = json::parse(std::string(nb.begin(), nb.end())); } catch (const std::exception&) { rec = json(); } }
        if (!rec.is_object()) rec = json::object();
    }
    const std::string was = rec.contains("sha256") && rec["sha256"].is_string() ? rec["sha256"].get<std::string>() : std::string();
    ri::Bytes have;
    const bool there = ri::read_file_if(out, have);
    const bool same = there && std::string(have.begin(), have.end()) == text;
    if (there && !same && was == sha) {
        // (what it would say is what it said when written: the player changed it -- kept until the roster does)
        fprintf(stderr, "[stories] %s: kept as it is (changed since the game wrote it; your roster is the same)\n", arcade::shown(out).c_str());
        fflush(stderr);
        return;
    }
    json nrec = json::object();
    nrec["about"] = "What the game wrote stories\\AI_STORY_PROMPT.md from (arcade_storyprompt.cpp): its SHA-256, and each wrestler folder's "
                    "string ID, game number, name, nickname, hidden or not and \"voice\" as written. Written again when the prompt's text changes.";
    nrec["sha256"] = sha;
    json list = json::array();
    for (const Row& r : rows) {
        json o = { {"id", r.sid}, {"number", r.number}, {"name", r.name}, {"nick", r.nick}, {"hidden", r.hidden} };
        if (!r.voice.is_null()) o["voice"] = r.voice;
        list.push_back(o);
    }
    nrec["roster"] = list;
    // (rel 2026-11-28, the coordinator: a prompt the player changed is never lost) the file there is about to be written over
    //  and is not what the game last wrote -- its SHA-256 isn't the recorded one (content\story_prompt.json), or there is no
    //  record: the player's own text, kept beside it first as stories\AI_STORY_PROMPT.edited.md (AI_STORY_PROMPT.edited2.md,
    //  3, ... when that name is taken: never written over one), said in the start-up window and the log as packstamp's .new
    //  files are. A backup that can't be made leaves the prompt as it is.
    if (there && !same && ri::sha256_hex(have) != was) {
        fs::path keep;
        for (int n = 1; n < 1000 && keep.empty(); n++) {
            const fs::path p = top / "stories" / (n == 1 ? std::string("AI_STORY_PROMPT.edited.md") : "AI_STORY_PROMPT.edited" + std::to_string(n) + ".md");
            std::error_code ec;
            if (!fs::exists(p, ec) && !ec) keep = p;
        }
        try {
            if (keep.empty()) throw std::runtime_error("no free AI_STORY_PROMPT.edited<n>.md name");
            ri::write_file(keep, have);
        } catch (const std::exception& e) {
            fprintf(stderr, "[stories] %s: kept as it is -- you changed it, and its copy could not be made (%s)\n", arcade::shown(out).c_str(), e.what());
            fflush(stderr);
            return;
        }
        startup_status::say(startup_status::Kind::Added, arcade::shown(keep) + ", your own " + arcade::shown(out) +
                                                         " (you changed it), kept before the game wrote the prompt again with your roster");
    }
    try {
        if (!same) ri::write_file(out, text);
        // (a nickname cut to the game's 16 bytes may end inside a character: written as U+FFFD, not refused)
        if (!same || was != sha || !rec.contains("roster") || rec["roster"] != list)
            ri::write_file(note, nrec.dump(1, ' ', false, json::error_handler_t::replace) + "\n");
    } catch (const std::exception& e) {
        fprintf(stderr, "[stories] %s: not written (%s)\n", arcade::shown(out).c_str(), e.what());
        fflush(stderr);
        return;
    }
    fprintf(stderr, "[stories] %s: %s (%zu Superstars, %zu hidden left out)\n", arcade::shown(out).c_str(),
            same ? "up to date" : "written with your roster", listed.size(), rows.size() - listed.size());
    fflush(stderr);
}
