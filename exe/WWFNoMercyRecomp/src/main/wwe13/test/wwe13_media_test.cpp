// [wwe13 2026-11-28] Test tool for wwe13_media (the Titantron videos and themes from the player's WWE '13 disc):
//   wwe13_media_test <disc image or folder> <media.json> <wrestlers folder> [threads]
//       places the files as the game does, in the built-in folders found under <wrestlers folder> (a folder whose
//       wrestler.json has "builtin": "<id>"; the first by path for each), and prints each man's outcome
//   wwe13_media_test <disc image or folder> <media.json> --check
//       only reads: each recipe file found on the disc, its size and SHA-1 as the recipe says, each theme decoded
// Exit code 0 when everything asked for came out as expected.
#include "../wwe13_media.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <string>

#include "json/json.hpp"
#include "../../commentary/packbuild/comm_pack.h"
#include "../../commentary/packbuild/wwise_decode.h"

namespace fs = std::filesystem;

int main(int argc, char** argv) {
    if (argc < 4) { std::fprintf(stderr, "usage: wwe13_media_test <disc> <media.json> <wrestlers folder> [threads] | --check\n"); return 2; }
    wwe13_media::Recipe r;
    std::string why;
    if (!wwe13_media::load_recipe(argv[2], r, why)) { std::fprintf(stderr, "recipe: %s\n", why.c_str()); return 2; }
    if (std::string(argv[3]) == "--check") {
        auto s = wwe13_media::Source::open(argv[1], why);
        if (!s) { std::fprintf(stderr, "disc: %s\n", why.c_str()); return 1; }
        size_t needed = 0;
        const size_t found = wwe13_media::recipe_files_found(r, *s, needed);
        std::printf("disc %s: %zu of %zu videos\n", s->game_id().c_str(), found, needed);
        int bad = 0;
        for (const auto& m : r.men) {
            if (m.video) {
                std::vector<uint8_t> b;
                const bool ok = s->read(m.video->file, b, why);
                const comm_build::Sha1 h = comm_build::sha1(b.data(), b.size());
                const bool same = ok && b.size() == m.video->bytes && comm_build::hex(h.data(), h.size()) == m.video->sha1;
                bad += !same;
                std::printf("%-20s video %s %s\n", m.builtin.c_str(), m.video->file.c_str(), same ? "as expected" : ok ? "DIFFERENT" : why.c_str());
            }
            if (m.theme) {
                std::vector<uint8_t> w;
                std::vector<float> pcm;
                int rate = 0, ch = 0;
                const bool ok = s->music(m.theme->media, w, why);
                const comm_build::Sha1 h = comm_build::sha1(w.data(), w.size());
                const bool same = ok && w.size() == m.theme->bytes && comm_build::hex(h.data(), h.size()) == m.theme->sha1;
                const bool dec = same && comm_build::wem_decode_float(w.data(), w.size(), pcm, rate, ch, why);
                bad += !dec;
                std::printf("%-20s theme %u %s%s\n", m.builtin.c_str(), m.theme->media, same ? "as expected" : ok ? "DIFFERENT" : why.c_str(),
                            dec ? (", " + std::to_string(ch) + " ch " + std::to_string(rate) + " Hz " + std::to_string(pcm.size() / ch / (double)rate) + " s").c_str() : same ? (" decode: " + why).c_str() : "");
            }
        }
        return bad ? 1 : 0;
    }
    // the built-in folders, by the simple rule (the game's own scan decides in the game: arcade_wrestlers_folders)
    std::map<std::string, fs::path> folders;
    std::vector<fs::path> all;
    std::error_code ec;
    for (auto it = fs::recursive_directory_iterator(argv[3], ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        const std::string leaf = it->path().filename().string();
        if (it->is_directory() && !leaf.empty() && (leaf[0] == '_' || leaf[0] == '.')) { it.disable_recursion_pending(); continue; }
        if (it->is_regular_file() && leaf == "wrestler.json") all.push_back(it->path().parent_path());
    }
    std::sort(all.begin(), all.end());
    for (const fs::path& f : all) {
        std::ifstream in(f / "wrestler.json");
        const nlohmann::json j = nlohmann::json::parse(in, nullptr, false);
        if (j.is_object() && j.contains("builtin") && j["builtin"].is_string() && !j.contains("based_on")) folders.emplace(j["builtin"].get<std::string>(), f);
    }
    wwe13_media::Report rep;
    wwe13_media::place(argv[1], r, folders, rep, argc > 4 ? std::atoi(argv[4]) : 4);
    for (const auto& o : rep.men)
        std::printf("%-20s %s%s%s\n", o.builtin.c_str(), o.folder.empty() ? "no folder" : o.kept ? "kept (his own media)" : "",
                    o.video.empty() ? "" : ("video: " + o.video + "  ").c_str(), o.theme.empty() ? "" : ("theme: " + o.theme).c_str());
    std::printf("videos %d, themes %d, kept %d, no folder %d, failed %d\n", rep.videos, rep.themes, rep.kept, rep.no_folder, rep.failed);
    return rep.failed ? 1 : 0;
}
