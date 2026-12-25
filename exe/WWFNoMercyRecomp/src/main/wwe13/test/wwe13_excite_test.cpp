// [wwe13crowd 2026-11-30] Test tool for wwe13_excite: a scripted match (the start, then the match's calls at their updates)
// run through WWE '13's crowd motion chooser, written as the JSON tools/wwe13/excite.py --script --check compares.
//   wwe13_excite_test <script.json> <m2.pac> <audience.pac> <main.dol> <out.json>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <map>
#include <tuple>
#include "../wwe13_excite.h"

static std::vector<uint8_t> slurp(const char* p) {
    std::ifstream in(p, std::ios::binary);
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

int main(int argc, char** argv) {
    if (argc != 6) {
        std::fprintf(stderr, "usage: wwe13_excite_test <script.json> <m2.pac> <audience.pac> <main.dol> <out.json>\n");
        return 2;
    }
    std::string why;
    const auto m2 = slurp(argv[2]), aud = slurp(argv[3]), dol = slurp(argv[4]);
    std::vector<uint8_t> bank;
    wwe13_motion::Format f;
    std::vector<wwe13_motion::Entry> ents;
    size_t data_at = 0;
    if (!wwe13_motion::bank_from_pac(m2, bank, why) || !wwe13_motion::audience_format(dol, f, why) ||
        !wwe13_motion::read_bank(bank, ents, data_at, why)) { std::fprintf(stderr, "%s\n", why.c_str()); return 1; }
    std::vector<wwe13_motion::Motion> motions(ents.size());
    std::map<std::tuple<int, int, int>, const wwe13_motion::Motion*> by;
    for (size_t i = 0; i < ents.size(); i++) {
        if (!wwe13_motion::decode(bank, data_at, ents[i], f, motions[i], why)) { std::fprintf(stderr, "%s\n", why.c_str()); return 1; }
        by[{ ents[i].id, ents[i].sub, ents[i].a }] = &motions[i];
    }
    wwe13_excite::Tables t;
    if (!wwe13_excite::read_tables(dol, aud, t, why)) { std::fprintf(stderr, "%s\n", why.c_str()); return 1; }
    wwe13_excite::Excite X(t, [&](int id, int sub, int a) -> const wwe13_motion::Motion* {
        const auto it = by.find({ id, sub, a });
        return it == by.end() ? nullptr : it->second;
    });
    std::ifstream sin(argv[1]);
    const nlohmann::json sc = nlohmann::json::parse(sin);
    const int a = sc["sides"][0], b = sc["sides"][1];
    X.tick = sc["start_tick"];
    X.start(sc["seed_counter"], a, b);
    const auto& calls = sc["calls"];
    const int ticks = sc["ticks"];
    size_t ci = 0;
    for (;;) {
        while (ci < calls.size() && int(calls[ci][0]) <= X.tick) {
            const auto& c = calls[ci];
            const std::string k = c[1];
            if (k == "reaction") X.reaction(c[2], c[3], c[4]);
            else if (k == "burst") X.burst(c[2]);
            else if (k == "level") X.crowd_level(c[2]);
            else if (k == "start") X.start(c[2], a, b);
            ci++;
        }
        if (X.tick >= ticks) break;
        X.bodies();
        X.update();
    }
    nlohmann::json out, sets = nlohmann::json::array(), plays = nlohmann::json::array(), ctl = nlohmann::json::array();
    for (const auto& s : X.sets) sets.push_back({ s.tick, s.body, s.id, s.sub });
    for (const auto& p : X.plays) plays.push_back({ p.first, p.second });
    for (const auto& c : X.ctl) ctl.push_back({ c.st, c.idle, c.react, c.saved, c.n, c.x28 });
    out["sets"] = sets; out["plays"] = plays; out["ctl"] = ctl;
    out["rng"] = { X.rng.c[0], X.rng.c[1], X.rng.c[2], X.rng.c[3] };
    out["seed"] = X.rng.seed;
    std::ofstream(argv[5]) << out.dump();
    std::printf("%zu motion sets, %zu plays\n", X.sets.size(), X.plays.size());
    return 0;
}
