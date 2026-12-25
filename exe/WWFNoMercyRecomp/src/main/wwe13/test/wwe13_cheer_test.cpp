// [wwe13crowd step 5, 2026-11-30] Test tool for wwe13_cheer, written as JSON for its developer twin tools/wwe13/cheer.py --check:
// a match's events ({"ticks": n, "events": [[clock, name, a, b], ...]}, the game's "[crowd] event" lines' values) run update by
// update, every call made with the update it is made in (the crowd's update count after it, as the game's log has it).
//   wwe13_cheer_test <in.json> <out.json>
#include <cstdio>
#include <fstream>
#include <string>
#include "json/json.hpp"
#include "../wwe13_cheer.h"

using json = nlohmann::json;

int main(int argc, char** argv) {
    if (argc != 3) { std::fprintf(stderr, "usage: wwe13_cheer_test <in.json> <out.json>\n"); return 2; }
    std::ifstream in(argv[1]);
    const json j = json::parse(in);
    wwe13_cheer::Cheer c;
    c.reset();
    json calls = json::array();
    const auto& ev = j["events"];
    size_t k = 0;
    const int ticks = j["ticks"];
    for (int t = 0; t < ticks; t++) {
        for (; k < ev.size() && int(ev[k][0]) <= c.clock(); k++) {
            const auto& e = ev[k];
            const std::string n = e[1];
            const int a = e[2], b = e[3];
            if (n == "cue") c.cue(a);
            else if (n == "move") c.move(a, b != 0);
            else if (n == "special") c.special();
            else if (n == "near_fall") c.near_fall();
            else if (n == "rope_break") c.rope_break();
            else if (n == "end") c.end(a != 0);
            else if (n == "entrance") c.entrance();
        }
        for (const auto& x : c.due()) calls.push_back({ c.clock(), x.op, x.a, x.b, x.c });
    }
    std::ofstream(argv[2]) << json({ { "calls", calls } }).dump();
    std::printf("%zu calls\n", calls.size());
    return 0;
}
