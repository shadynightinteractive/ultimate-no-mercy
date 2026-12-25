// [commentary2 2026-11-18] The commentary pack made from the player's own WWE '13 (Wii) disc image, on the PC, by the game
// itself: no Python, no other program, nothing for the player to do but put the image in roms\.
//
// The rules (2026-11-18):
//  - built only the FIRST time the game sees a WWE '13 image in roms\ (on the first start or a later one); after that the
//    pack stays in the game folder for good: never built again, never written over. The "already built" mark is the
//    "commentary" entry of firstrun's record of processed inputs, content\firstrun.json ({"commentary": {"wwe13":
//    {"state": "done", ...}}}); a build that fails is "failed" and tried again on the next start.
//  - existing content always wins: nothing in the commentary folder is ever written over; if the pack's name is taken,
//    it is written under another (wwe13_built.pak, wwe13_built2.pak, ...) and the import report says so. A pack the
//    player put there is used as it is (arcade_commentary_packs.cpp: the player's pack beats the built one).
// How: packbuild\ (comm_builder.cpp) with the shipped recipe assets\commentary\wwe13\, in a background thread at low
// priority (half the cores, at most 4) while the game runs; then the packs are loaded again. Disc images: RVZ or WIA
// (Dolphin's), or a folder of the disc's files; a plain .iso / .wbfs is encrypted and is reported ("convert it to RVZ").
// Not in lockstep (QA replays: the same packs every run) and not with NM_COMMENTARY_BUILD=0.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>
#include <thread>

#include "../arcade_host.h"
#include "../arcade_startup_status.h"
#include "json/json.hpp"
#include "packbuild/comm_builder.h"
#include "packbuild/comm_moves.h"
#include "packbuild/mayhem_builder.h"
#include "packbuild/psx_disc.h"
#include "ultramodern/lockstep.hpp"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace fs = std::filesystem;

namespace {

// Lowers the priority of the calling thread (on Windows), so the build
// doesn't take time from the game.
void low_priority() {
#ifdef _WIN32
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
#endif
}

// Writes one line to the error log with the "[commentary build]" prefix.
void log(const std::string& s) { fprintf(stderr, "[commentary build] %s\n", s.c_str()); fflush(stderr); }

// A copy of a string in lower case.
std::string lower(std::string s) { for (char& c : s) c = (char)std::tolower((unsigned char)c); return s; }

// content\firstrun.json: read whole, change only our "commentary" entry, write whole (firstrun.cpp keeps other keys)
// (firstrun3 2026-11-18) Another program -- an antivirus scan, a backup or sync tool, a copy of the folder -- may hold a file
// for a moment: an open or a rename refused is tried again a few times, waiting a little longer each time (about 5 s in all).
// Reading the record matters most: read as empty, writing it back would lose the mod builder's keys.
template <class F> bool with_retries(F&& attempt) {
    for (int k = 0;; k++) {
        if (attempt()) return true;
        if (k == 9) return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(std::min(100 * (k + 1), 1000)));
    }
}
std::mutex record_mtx;
// Reads the shared record file as a JSON object, retrying for a while if it
// is busy. No record yet, or one that can't be parsed, gives an empty object.
nlohmann::json read_record(const fs::path& note) {
    std::error_code ec;
    std::string text;
    with_retries([&] {
        std::ifstream in(note, std::ios::binary | std::ios::ate);
        if (!in) return !fs::exists(note, ec);   // (no record yet: nothing to wait for)
        const std::streamoff sz = in.tellg();
        if (sz < 0) return false;
        in.seekg(0, std::ios::beg);
        text.resize(static_cast<size_t>(sz));
        if (sz > 0) {
            in.read(text.data(), static_cast<std::streamsize>(sz));
            text.resize(static_cast<size_t>(in.gcount()));
        }
        return !in.bad();
    });
    try {
        nlohmann::json j = nlohmann::json::parse(text);
        return j.is_object() ? j : nlohmann::json::object();
    } catch (const nlohmann::json::exception&) {
        return nlohmann::json::object();
    }
}
// Stores one source's entry under "commentary" in the shared record, keeping
// everything else in the file. Written through a temporary file with retries,
// under a lock so two builders don't interleave. Returns whether it was
// written.
bool write_record_entry(const fs::path& note, const std::string& source, const nlohmann::json& entry) {
    std::lock_guard<std::mutex> lk(record_mtx);
    nlohmann::json rec = read_record(note);
    if (!rec.contains("commentary") || !rec["commentary"].is_object()) rec["commentary"] = nlohmann::json::object();
    rec["commentary"][source] = entry;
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

// a name in the commentary folder that nothing has: base.ext, base_built.ext, base_built2.ext, ...
fs::path free_name(const fs::path& dir, const std::string& base, const std::string& ext) {
    std::error_code ec;
    for (int k = 0;; k++) {
        const std::string n = base + (k == 0 ? "" : k == 1 ? "_built" : "_built" + std::to_string(k)) + ext;
        // (a pack's parts count too: name.pak.1 taken means name.pak is someone's)
        if (!fs::exists(dir / n, ec) && !fs::exists(dir / (n + ".1"), ec)) return dir / n;
    }
}

// Writes a new file through a ".part" file. It never writes over an existing
// file: if the target has appeared meanwhile the new one is dropped and false
// is returned.
bool write_new(const fs::path& to, const void* data, size_t n) {
    const fs::path tmp = to.string() + ".part";
    {
        std::ofstream o(tmp, std::ios::binary);
        if (!o) return false;
        o.write((const char*)data, (std::streamsize)n);
        if (!o) return false;
    }
    std::error_code ec;
    if (fs::exists(to, ec)) { fs::remove(tmp, ec); return false; }   // (never over anything: someone wrote it meanwhile)
    if (!with_retries([&] { fs::rename(tmp, to, ec); return !ec; })) { fs::remove(tmp, ec); return false; }
    return true;
}

// The local date and time as text, "YYYY-MM-DD HH:MM", for the record.
std::string now_text() {
    const std::time_t t = std::time(nullptr);
    char b[32];
    std::strftime(b, sizeof b, "%Y-%m-%d %H:%M", std::localtime(&t));
    return b;
}

// the Wii disc images (and extracted disc folders) in roms\: candidates, by name
std::vector<fs::path> disc_candidates(const fs::path& roms) {
    std::vector<fs::path> out;
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(roms, ec)) {
        const std::string ext = lower(e.path().extension().string());
        if (e.is_regular_file(ec) && (ext == ".rvz" || ext == ".wia" || ext == ".iso" || ext == ".wbfs" || ext == ".gcz" ||
                                      ext == ".ciso" || ext == ".gcm" || ext == ".wdf"))
            out.push_back(e.path());
        else if (e.is_directory(ec))
            out.push_back(e.path());   // (a folder of the disc's files, as Dolphin's "Extract Entire Disc" writes it)
    }
    std::sort(out.begin(), out.end());
    return out;
}

// PS1 disc images (.bin / .iso / extracted folders) in roms\ (including one subfolder level, e.g. roms\WCW Mayhem\*.bin)
std::vector<fs::path> psx_candidates(const fs::path& roms) {
    std::vector<fs::path> out;
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(roms, ec)) {
        const std::string ext = lower(e.path().extension().string());
        if (e.is_regular_file(ec) && (ext == ".bin" || ext == ".iso" || ext == ".img")) {
            out.push_back(e.path());
        } else if (e.is_directory(ec)) {
            out.push_back(e.path());
            for (const auto& sub : fs::directory_iterator(e.path(), ec)) {
                const std::string sext = lower(sub.path().extension().string());
                if (sub.is_regular_file(ec) && (sext == ".bin" || sext == ".iso" || sext == ".img"))
                    out.push_back(sub.path());
            }
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

// Checks if roms\ holds an unextracted WCW Mayhem archive (.7z / .zip / .rar) or lonely .cue without a .bin/.iso.
std::string find_unextracted_mayhem_archive(const fs::path& roms) {
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(roms, ec)) {
        if (!e.is_regular_file(ec)) continue;
        const std::string fn = lower(e.path().filename().string());
        const std::string ext = lower(e.path().extension().string());
        if (fn.find("mayhem") != std::string::npos && (ext == ".7z" || ext == ".zip" || ext == ".rar" || ext == ".cue"))
            return e.path().filename().string();
    }
    return {};
}

bool source_state_is(const nlohmann::json& rec, const std::string& src, const char* want) {
    return rec.contains("commentary") && rec["commentary"].is_object() &&
           rec["commentary"].contains(src) && rec["commentary"][src].is_object() &&
           rec["commentary"][src].value("state", std::string()) == want;
}

bool source_has_any_state(const nlohmann::json& rec, const std::string& src) {
    return rec.contains("commentary") && rec["commentary"].is_object() &&
           rec["commentary"].contains(src) && rec["commentary"][src].is_object() &&
           !rec["commentary"][src].value("state", std::string()).empty();
}

bool build_wwe13_source(const fs::path& top, const fs::path& note, const fs::path& recipe_dir) {
    using namespace comm_build;
    Recipe r;
    std::string why;
    if (!load_recipe(recipe_dir, r, why)) { log("the recipe: " + why); return false; }
    // which image in roms\ is WWE '13: the one holding the recipe's lines (at least half of them)
    std::unique_ptr<Media> media;
    fs::path image;
    std::vector<std::string> refused;
    for (const fs::path& p : disc_candidates(top / "roms")) {
        // Don't report a PS1 WCW Mayhem .iso as a failed Wii disc image!
        if (lower(p.extension().string()) == ".iso") {
            std::string dummy;
            if (PsxBigfSource::open(p, "ZZSPEECH.BIG", dummy)) continue;
        }
        std::string w;
        std::unique_ptr<Media> m = Media::open(p, w);
        if (!m) {
            if (!fs::is_directory(p)) refused.push_back(arcade::shown(p) + ": " + w);
            continue;
        }
        size_t needed = 0;
        const size_t found = recipe_media_found(r, *m, needed);
        if (found * 2 >= needed && found > 0) { media = std::move(m); image = p; break; }
        log(arcade::shown(p) + ": " + std::to_string(found) + " of WWE '13's " + std::to_string(needed) + " lines: not WWE '13 (Wii)");
    }
    if (!media) {
        for (const std::string& s : refused) log(s);
        if (!refused.empty()) {
            const nlohmann::json old = read_record(note);
            const bool same = source_state_is(old, r.source, "failed") &&
                              old["commentary"][r.source].contains("why") &&
                              old["commentary"][r.source]["why"] == nlohmann::json(refused);
            if (!same) {
                const fs::path dir = top / "commentary";
                std::error_code ec3;
                fs::create_directories(dir, ec3);
                const fs::path report = free_name(dir, fs::path(r.pack).stem().string() + "_import_report", ".txt");
                std::string text = "Commentary pack: not made yet (" + now_text() + ")\n\nA disc image in roms\\ could not be read:\n";
                for (const std::string& s : refused) text += "  " + s + "\n";
                text += "\nThe game tries again on its next start.\n";
                const bool report_ok = write_new(report, text.data(), text.size());
                write_record_entry(note, r.source, { { "state", "failed" }, { "when", now_text() }, { "why", refused },
                                                     { "report", report_ok ? report.filename().string() : std::string() } });
            }
        }
        return false;
    }
    if (r.moves.empty() && !moves_from_rom(r, find_nomercy_rom({ top / "roms", top }), why)) {
        log("the moves table: " + why);
        write_record_entry(note, r.source, { { "state", "failed" }, { "when", now_text() }, { "why", why } });
        return false;
    }
    const std::string gid = media->game_id().empty() ? std::string() : " (" + media->game_id() + ")";
    log("making the commentary pack from " + arcade::shown(image) + gid + ", in the background");
    startup_status::say(startup_status::Kind::Making, "the commentary pack from " + image.filename().string() + gid);
    {
        nlohmann::json e = { { "state", "failed" }, { "when", now_text() }, { "image", arcade::shown(image) }, { "why", "stopped while building" } };
        write_record_entry(note, r.source, e);
    }
    const int threads = std::max(1, std::min(4, (int)std::thread::hardware_concurrency() / 2));
    std::vector<uint8_t> pack;
    BuildReport rep;
    const auto t0 = std::chrono::steady_clock::now();
    std::atomic<int> last_tenth{0};
    const bool ok = build_pack(*media, r, pack, rep, why, threads, [&](size_t d, size_t n) {
        const int tenth = (int)(d * 10 / n);
        if (tenth > last_tenth.exchange(tenth)) log(std::to_string(d) + " of " + std::to_string(n) + " clips");
    }, nullptr, low_priority);
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    if (!ok) {
        log("failed: " + why);
        write_record_entry(note, r.source, { { "state", "failed" }, { "when", now_text() }, { "image", arcade::shown(image) }, { "why", why } });
        return false;
    }
    const fs::path dir = top / "commentary";
    std::error_code ec2;
    fs::create_directories(dir, ec2);
    const std::string stem = fs::path(r.pack).stem().string();
    const fs::path out = free_name(dir, stem, ".pak");
    const fs::path report = free_name(dir, stem + "_import_report", ".txt");
    if (!write_new(out, pack.data(), pack.size())) {
        log("can't write " + arcade::shown(out));
        write_record_entry(note, r.source, { { "state", "failed" }, { "when", now_text() }, { "why", "can't write " + arcade::shown(out) } });
        return false;
    }
    std::ostringstream t;
    t << "Commentary pack made by the game from your own disc (" << now_text() << ")\n\n"
      << "disc:    " << arcade::shown(image) << gid << "\n"
      << "pack:    " << arcade::shown(out) << " -- " << rep.clips << " clips, " << rep.lines << " lines, SHA-1 " << rep.pack_sha1 << "\n";
    if (out.filename().string() != r.pack)
        t << "         (" << r.pack << " was already in the commentary folder: it is kept as it is, and the game uses it --\n"
          << "          a pack you put there always comes first. Remove it to use the one made from your disc.)\n";
    t << "clips:   " << rep.identical << " identical to the expected ones, " << rep.equivalent << " the same lines encoded slightly\n"
      << "         differently, " << rep.wrong << " left out (not the expected line), " << rep.missing << " left out (not on this disc,\n"
      << "         or not yet placed in this version's recipe)\n"
      << "result:  " << (rep.same_as_target ? "the pack is byte for byte the expected one (" : "the pack is not byte for byte the expected one (") << r.target_sha1 << ")\n"
      << "time:    " << (int)secs << " s\n\n"
      << "It is made once. The game will not make it again or change it: delete it and the \"commentary\" entry of\n"
      << "content\\firstrun.json to have it made again.\n";
    if (!rep.notes.empty()) {
        t << "\nNotes:\n";
        for (const std::string& n : rep.notes) t << "  " << n << "\n";
    }
    const std::string text = t.str();
    const bool report_ok = write_new(report, text.data(), text.size());
    write_record_entry(note, r.source, {
        { "state", "done" }, { "when", now_text() }, { "image", arcade::shown(image) }, { "game_id", media->game_id() },
        { "pack", out.filename().string() }, { "pack_sha1", rep.pack_sha1 }, { "same_as_expected", rep.same_as_target },
        { "clips", rep.clips }, { "identical", rep.identical }, { "equivalent", rep.equivalent }, { "wrong", rep.wrong },
        { "missing", rep.missing }, { "report", report_ok ? report.filename().string() : std::string() } });
    log("done in " + std::to_string((int)secs) + " s: " + arcade::shown(out) + " (" + std::to_string(rep.clips) + " clips; " +
        (rep.same_as_target ? "byte for byte the expected pack" : "not byte for byte the expected pack: see the report") + ")");
    startup_status::say(startup_status::Kind::Added, "the commentary pack " + out.filename().string() + " (" + std::to_string(rep.lines) + " lines)");
    return true;
}

bool build_mayhem_source(const fs::path& top, const fs::path& note, const fs::path& recipe_dir) {
    using namespace comm_build;
    MayhemRecipe r;
    std::string why;
    if (!load_mayhem_recipe(recipe_dir, r, why)) { log("wcwmayhem recipe: " + why); return false; }

    std::unique_ptr<PsxBigfSource> disc;
    fs::path image;
    for (const fs::path& p : psx_candidates(top / "roms")) {
        std::string w;
        auto s = PsxBigfSource::open(p, r.disc_file, w);
        if (s && s->entry_count() > 1543u) {
            disc = std::move(s);
            image = p;
            break;
        }
    }
    if (!disc) {
        // Helpful one-time report if the player dropped an unextracted WCW Mayhem .7z/.zip/.cue into roms\.
        const std::string arch = find_unextracted_mayhem_archive(top / "roms");
        if (!arch.empty()) {
            const std::string msg = arch + " is an archive or cue sheet; extract the .bin (or .iso) disc image into roms\\ and restart.";
            log("wcwmayhem: " + msg);
            const nlohmann::json old = read_record(note);
            const bool same = source_state_is(old, r.base.source, "failed") &&
                              old["commentary"][r.base.source].value("why", std::string()) == msg;
            if (!same) {
                const fs::path dir = top / "commentary";
                std::error_code ec3;
                fs::create_directories(dir, ec3);
                const fs::path report = free_name(dir, fs::path(r.base.pack).stem().string() + "_import_report", ".txt");
                const std::string text = "WCW Mayhem commentary pack: not made yet (" + now_text() + ")\n\n" +
                    "Found " + arch + " in roms\\, which cannot be read directly.\n" +
                    "Please extract the WCW Mayhem (USA) .bin (or .iso) disc image into roms\\ and restart the game.\n";
                const bool report_ok = write_new(report, text.data(), text.size());
                write_record_entry(note, r.base.source, {
                    { "state", "failed" }, { "when", now_text() }, { "why", msg },
                    { "report", report_ok ? report.filename().string() : std::string() } });
            }
        }
        return false;
    }

    if (r.base.moves.empty() && !moves_from_rom(r.base, find_nomercy_rom({ top / "roms", top }), why)) {
        log("wcwmayhem moves table: " + why);
        write_record_entry(note, r.base.source, { { "state", "failed" }, { "when", now_text() }, { "why", why } });
        return false;
    }

    log("making WCW Mayhem commentary pack from " + arcade::shown(image) + " (" + disc->format_desc() + "), in the background");
    startup_status::say(startup_status::Kind::Making, "WCW commentary pack from " + image.filename().string());
    write_record_entry(note, r.base.source, {
        { "state", "failed" }, { "when", now_text() }, { "image", arcade::shown(image) }, { "why", "stopped while building" } });

    const int threads = std::max(1, std::min(4, (int)std::thread::hardware_concurrency() / 2));
    std::vector<uint8_t> pack;
    BuildReport rep;
    const auto t0 = std::chrono::steady_clock::now();
    std::atomic<int> last_tenth{0};
    const bool ok = build_mayhem_pack(*disc, r, pack, rep, why, threads, [&](size_t d, size_t n) {
        const int tenth = (int)(d * 10 / n);
        if (tenth > last_tenth.exchange(tenth)) log("wcwmayhem: " + std::to_string(d) + " of " + std::to_string(n) + " clips");
    }, nullptr, low_priority);
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    if (!ok) {
        log("wcwmayhem failed: " + why);
        write_record_entry(note, r.base.source, { { "state", "failed" }, { "when", now_text() }, { "image", arcade::shown(image) }, { "why", why } });
        return false;
    }

    const fs::path dir = top / "commentary";
    std::error_code ec2;
    fs::create_directories(dir, ec2);
    const std::string stem = fs::path(r.base.pack).stem().string();
    const fs::path out = free_name(dir, stem, ".pak");
    const fs::path report = free_name(dir, stem + "_import_report", ".txt");
    if (!write_new(out, pack.data(), pack.size())) {
        log("can't write " + arcade::shown(out));
        write_record_entry(note, r.base.source, { { "state", "failed" }, { "when", now_text() }, { "why", "can't write " + arcade::shown(out) } });
        return false;
    }

    std::ostringstream t;
    t << "WCW commentary pack made by the game from your own WCW Mayhem (PS1) disc (" << now_text() << ")\n\n"
      << "disc:    " << arcade::shown(image) << " (" << disc->format_desc() << ")\n"
      << "pack:    " << arcade::shown(out) << " -- " << rep.clips << " clips, " << rep.lines << " lines, SHA-1 " << rep.pack_sha1 << "\n";
    if (out.filename().string() != r.base.pack)
        t << "         (" << r.base.pack << " was already in the commentary folder: it is kept as it is, and the game uses it --\n"
          << "          a pack you put there always comes first. Remove it to use the one made from your disc.)\n";
    t << "clips:   " << rep.identical << " extracted, " << rep.wrong << " skipped (mismatch), " << rep.missing << " missing\n"
      << "time:    " << (int)secs << " s\n\n"
      << "Includes Tony Schiavone & Bobby Heenan commentary and dynamic wrestler name-splicing.\n"
      << "It is made once. Delete it and the \"wcwmayhem\" entry in content\\firstrun.json to rebuild.\n";
    if (!rep.notes.empty()) {
        t << "\nNotes:\n";
        for (const std::string& n : rep.notes) t << "  " << n << "\n";
    }
    const std::string text = t.str();
    const bool report_ok = write_new(report, text.data(), text.size());
    write_record_entry(note, r.base.source, {
        { "state", "done" }, { "when", now_text() }, { "image", arcade::shown(image) },
        { "pack", out.filename().string() }, { "pack_sha1", rep.pack_sha1 },
        { "clips", rep.clips }, { "lines", rep.lines }, { "wrong", rep.wrong }, { "missing", rep.missing },
        { "report", report_ok ? report.filename().string() : std::string() } });
    log("wcwmayhem done in " + std::to_string((int)secs) + " s: " + arcade::shown(out) + " (" +
        std::to_string(rep.clips) + " clips, " + std::to_string(rep.lines) + " lines)");
    startup_status::say(startup_status::Kind::Added, "WCW commentary pack " + out.filename().string() + " (" + std::to_string(rep.lines) + " lines)");
    return true;
}

std::atomic<bool> running{false};

}  // namespace

// (startup 2026-11-19) Whether this start will make a commentary pack (WWE '13 Wii or WCW Mayhem PS1):
// the recipe is there, it was never made (nor failed), and roms\ holds a disc image file or extracted disc.
bool arcade_commentary_will_build() {
    const char* off = std::getenv("NM_COMMENTARY_BUILD");
    if ((off && std::strcmp(off, "0") == 0) || ultramodern::lockstep::on()) return false;
    const fs::path top = arcade::program_folder();
    std::error_code ec;
    const nlohmann::json rec = read_record(top / "content" / "firstrun.json");

    if (fs::is_regular_file(top / "assets" / "commentary" / "wwe13" / "recipe.json", ec) &&
        !source_has_any_state(rec, "wwe13")) {
        for (const fs::path& p : disc_candidates(top / "roms"))
            if (!fs::is_directory(p, ec) || (fs::is_directory(p / "sys", ec) && fs::is_directory(p / "files", ec))) return true;
    }
    if (fs::is_regular_file(top / "assets" / "commentary" / "wcwmayhem" / "recipe.json", ec) &&
        !source_has_any_state(rec, "wcwmayhem")) {
        for (const fs::path& p : psx_candidates(top / "roms")) {
            if (!fs::is_directory(p, ec)) return true;
            if (fs::is_regular_file(p / "ZZSPEECH.BIG", ec) || fs::is_regular_file(p / "zzspeech.big", ec)) return true;
        }
    }
    return false;
}

// Starts the commentary pack builder on a background thread for any unbuilt source
// whose recipe and disc image are present (WWE '13 Wii and/or WCW Mayhem PS1).
void arcade_commentary_build_start(void (*done)()) {
    const char* off = std::getenv("NM_COMMENTARY_BUILD");
    if (off && std::strcmp(off, "0") == 0) return;
    if (ultramodern::lockstep::on()) return;
    if (running.exchange(true)) return;
    const fs::path top = arcade::program_folder(), note = top / "content" / "firstrun.json";
    std::error_code ec;
    if (!fs::is_directory(top / "roms", ec)) { running = false; return; }

    const fs::path w13_dir = top / "assets" / "commentary" / "wwe13";
    const fs::path wcw_dir = top / "assets" / "commentary" / "wcwmayhem";
    const nlohmann::json rec = read_record(note);
    const bool want_w13 = fs::is_regular_file(w13_dir / "recipe.json", ec) && !source_state_is(rec, "wwe13", "done");
    const bool want_wcw = fs::is_regular_file(wcw_dir / "recipe.json", ec) && !source_state_is(rec, "wcwmayhem", "done");
    if (!want_w13 && !want_wcw) { running = false; return; }

    std::thread([top, note, w13_dir, wcw_dir, want_w13, want_wcw, done]() {
        low_priority();
        if (want_wcw) {
            if (build_mayhem_source(top, note, wcw_dir) && done) done();
        }
        if (want_w13) {
            if (build_wwe13_source(top, note, w13_dir) && done) done();
        }
        running = false;
    }).detach();
}
