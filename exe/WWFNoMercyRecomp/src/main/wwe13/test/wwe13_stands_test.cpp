// [wwe13crowd step 4, 2026-11-30] Test tool for wwe13_stands: the stands file made from the disc's files as the game makes it at
// the first start, then read back and run as a match runs it -- the stands built twice (the ring's build, then its build again
// at the entrances' end), then n updates with the camera at eight places round the ring in turn (facing each update) -- written as JSON for its
// developer twin tools/wwe13/stands.py --check: the running counters, each body's motion and pose every 25 updates, every seat's
// word and card colour (its shade x the stage's light tint) at the end.
//   wwe13_stands_test <main.dol> <bg.pac> <m2.pac> <audience.pac> <stage> <scale> <out.w13d> <out.json> <updates> [<match.json>]
// (step 5) match.json: {"events": [[update, name, a, b], ...]} -- the match's events (wwe13_cheer_test events' names and values)
// given before that update, so the run takes the calls as the game does; without it, no events.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include "json/json.hpp"
#include "../wwe13_stands.h"

static std::vector<uint8_t> slurp(const char* p) {
    std::ifstream in(p, std::ios::binary);
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

int main(int argc, char** argv) {
    std::string far_rows;                             // (step 7.2: far=rows.txt, the far crowd's quads -- stands.py --far)
    if (argc > 1 && std::string(argv[argc - 1]).rfind("far=", 0) == 0) {
        const std::vector<uint8_t> f = slurp(argv[argc - 1] + 4);
        far_rows.assign(f.begin(), f.end());
        argc--;
    }
    if (argc != 10 && argc != 11) {
        std::fprintf(stderr, "usage: wwe13_stands_test <main.dol> <bg.pac> <m2.pac> <audience.pac> <stage> <scale> <out.w13d> <out.json> <updates> [<match.json>]\n");
        return 2;
    }
    std::string why, summary;
    std::vector<uint8_t> file;
    if (!wwe13_stands::make_file(slurp(argv[1]), slurp(argv[2]), slurp(argv[3]), slurp(argv[4]), argv[5], std::atof(argv[6]), file, why, &summary, far_rows)) {
        std::fprintf(stderr, "make_file: %s\n", why.c_str());
        return 1;
    }
    std::ofstream(argv[7], std::ios::binary).write(reinterpret_cast<const char*>(file.data()), std::streamsize(file.size()));
    std::printf("%s: %zu bytes (%s)\n", argv[7], file.size(), summary.c_str());
    wwe13_stands::Stands s;
    if (!s.load(argv[7], why)) { std::fprintf(stderr, "load: %s\n", why.c_str()); return 1; }
    nlohmann::json out, counters = nlohmann::json::array(), frames = nlohmann::json::array();
    nlohmann::json match = { { "events", nlohmann::json::array() } };
    if (argc == 11) { std::ifstream mi(argv[10]); match = nlohmann::json::parse(mi); }
    s.built();
    uint32_t j = 0, r = 0;
    wwe13_stands::Stands::counters(j, r); counters.push_back({ j, r });
    s.built();
    wwe13_stands::Stands::counters(j, r); counters.push_back({ j, r });
    const int n = std::atoi(argv[9]);
    size_t ek = 0;
    const auto& ev = match["events"];
    for (int u = 0; u <= n; u++) {
        if (u) {
            for (; ek < ev.size() && int(ev[ek][0]) <= u; ek++) {        // (the match's events before this update)
                const auto& e = ev[ek];
                const std::string nm = e[1];
                const int a = e[2], b = e[3];
                wwe13_cheer::Cheer& c = s.cheer();
                if (nm == "cue") c.cue(a);
                else if (nm == "move") c.move(a, b != 0);
                else if (nm == "special") c.special();
                else if (nm == "near_fall") c.near_fall();
                else if (nm == "rope_break") c.rope_break();
                else if (nm == "end") c.end(a != 0);
                else if (nm == "entrance") c.entrance();
            }
            s.update();
            static const float EYES[8][3] = { { 900, -300, 0 }, { 636, -250, 990 }, { 0, -320, 1400 }, { -636, -280, 990 },
                                              { -900, -300, 0 }, { -636, -200, -990 }, { 0, -350, -1400 }, { 636, -300, -990 } };
            s.face(EYES[(u / 40) % 8]);
        }
        if (u % 25) continue;
        nlohmann::json f, posed = nlohmann::json::array();
        f["u"] = u; f["motions"] = s.state();
        for (int b = 0; b < wwe13_stands::BODIES; b++) {
            nlohmann::json p = nlohmann::json::array();
            for (const auto& v : s.posed(b)) p.push_back({ v[0], v[1], v[2] });
            posed.push_back(p);
        }
        f["posed"] = posed;
        frames.push_back(f);
    }
    nlohmann::json words = nlohmann::json::array();
    for (const auto& g : s.groups()) { nlohmann::json w = nlohmann::json::array(); for (const auto& m : g) w.push_back(m.word); words.push_back(w); }
    nlohmann::json colours = nlohmann::json::array();       // every seat's card colour (r g b): its shade x the stage's light tint
    for (const auto& g : s.groups()) { nlohmann::json w = nlohmann::json::array(); for (const auto& m : g) { const auto c = s.card_colour(m.word); w.push_back({ c[0], c[1], c[2] }); } colours.push_back(w); }
    // (the ringside fans: every member's place (the floats' bits as hex), word, sign and colour, as this build seated them)
    nlohmann::json ring = nlohmann::json::array();
    auto hexf = [](float f) { uint32_t u; std::memcpy(&u, &f, 4); char b[12]; std::snprintf(b, sizeof b, "%08x", u); return std::string(b); };
    for (const auto& G : s.ringside()) {
        nlohmann::json w = nlohmann::json::array();
        for (size_t i = 0; i < G.members.size(); i++) {
            const auto& m = G.members[i];
            const auto c = s.ringside_colour(m.word);
            w.push_back({ hexf(m.x), hexf(m.y), hexf(m.z), m.word, G.signs.empty() ? 255 : int(G.signs[i]), { c[0], c[1], c[2] } });
        }
        ring.push_back(w);
    }
    out["counters"] = counters; out["frames"] = frames; out["words"] = words; out["colours"] = colours; out["ringside"] = ring;
    out["impostor"] = { s.impostor_top(false), s.impostor_right(false), s.impostor_top(true), s.impostor_right(true), s.impostor_near(), s.impostor_far(),
                        s.impostor_eye()[0], s.impostor_eye()[1], s.impostor_eye()[2] };
    std::ofstream(argv[8]) << out.dump();
    std::printf("%d updates, %zu groups of %zu seats; counters %u %u\n", n, s.groups().size(), s.groups().empty() ? size_t(0) : s.groups()[0].size(), j, r);
    return 0;
}
