// [wwe13crowd step 12, 2026-12-02] Test tool for wwe13_signs, for its twin tools/wwe13/signs.py:
//   wwe13_signs_test make <main.dol> <bg.pac> <audience.pac> <stage> <signs.json> <out.w13g>     the signs file
//   wwe13_signs_test choose <file.w13g> <cases.json> <out.json>                                   the choice, focus, colours
//   wwe13_signs_test held <file.w13g> <captures.json> <out.json>                                  board points held up
// cases.json: [{"crand": u32, "running": u8, "table": [256 bytes], "men": [[slot, person, sid, game] ...], "focus": [slot ...],
//               "colours": [[word, r, g, b, play] ...]}]; captures.json: [{"bone": [16], "member": [x, y, z, word]} ...]
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include "../wwe13_signs.h"
#include "json/json.hpp"

using json = nlohmann::json;
static std::vector<uint8_t> slurp(const char* p) {
    std::ifstream in(p, std::ios::binary);
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}
static uint32_t bits(float f) { uint32_t u; std::memcpy(&u, &f, 4); return u; }

int main(int argc, char** argv) {
    const std::string mode = argc > 1 ? argv[1] : "";
    std::string why;
    if (mode == "make" && argc == 8) {
        const auto dol = slurp(argv[2]), bg = slurp(argv[3]), aud = slurp(argv[4]);
        std::ifstream rf(argv[6], std::ios::binary);
        const json recipe = json::parse(rf, nullptr, false);
        std::vector<uint8_t> out;
        std::string line;
        if (!wwe13_signs::make_file(dol, bg, aud, argv[5], recipe, out, why, &line)) { std::fprintf(stderr, "%s\n", why.c_str()); return 1; }
        std::ofstream(argv[7], std::ios::binary).write(reinterpret_cast<const char*>(out.data()), std::streamsize(out.size()));
        std::printf("%s: %zu bytes; %s\n", argv[5], out.size(), line.c_str());
        return 0;
    }
    if ((mode == "choose" || mode == "held") && argc == 5) {
        wwe13_signs::Signs s;
        if (!s.load(argv[2], why)) { std::fprintf(stderr, "%s\n", why.c_str()); return 1; }
        std::ifstream cf(argv[3], std::ios::binary);
        const json cases = json::parse(cf, nullptr, false);
        json out = json::array();
        for (const json& c : cases) {
            if (mode == "held") {
                std::array<float, 16> b{};
                for (int i = 0; i < 16; i++) b[size_t(i)] = c["bone"][size_t(i)].get<float>();
                const json& m = c["member"];
                json pts = json::array();
                for (const auto& p : s.board().points) {
                    const auto q = wwe13_signs::held_point(p, b, m[0].get<float>(), m[1].get<float>(), m[2].get<float>(), m[3].get<uint32_t>());
                    pts.push_back({ bits(q[0]), bits(q[1]), bits(q[2]) });
                }
                out.push_back(pts);
                continue;
            }
            uint32_t crand = c["crand"].get<uint32_t>();
            uint8_t running = uint8_t(c["running"].get<int>());
            uint8_t table[256];
            for (int i = 0; i < 256; i++) table[i] = uint8_t(c["table"][size_t(i)].get<int>());
            std::vector<wwe13_signs::Man> men;
            for (const json& m : c["men"]) men.push_back({ m[0].get<int>(), m[1].get<std::string>(), m[2].get<std::string>(), m[3].get<std::string>() });
            s.choose(men, crand, running, table);
            json o;
            o["loaded"] = s.loaded();
            json shown = json::array();
            for (int i = 0; i < wwe13_signs::SLOTS; i++) shown.push_back(s.shown(i));
            o["shown"] = shown;
            json recs = json::array();
            for (const auto& [slot, rec] : s.records()) recs.push_back({ slot, rec });
            o["records"] = recs;
            json foc = json::array();
            for (const json& f : c.value("focus", json::array())) {
                s.focus(f.get<int>());
                json sh = json::array();
                for (int i = 0; i < wwe13_signs::SLOTS; i++) sh.push_back(s.shown(i));
                foc.push_back(sh);
            }
            o["focus"] = foc;
            json col = json::array();
            for (const json& k : c.value("colours", json::array())) {
                const float light[3] = { k[1].get<float>(), k[2].get<float>(), k[3].get<float>() };
                const auto v = s.colour(k[0].get<uint32_t>(), light, k[4].get<float>());
                col.push_back({ v[0], v[1], v[2] });
            }
            o["colours"] = col;
            o["crand"] = crand; o["running"] = int(running);
            out.push_back(o);
        }
        json top;
        top["cases"] = out;
        json board = json::array();
        for (const auto& p : s.board().points) board.push_back({ bits(p[0]), bits(p[1]), bits(p[2]) });
        top["board"] = board;
        json tris = json::array();
        for (const auto& t : s.board().tris) tris.push_back({ t.v[0], t.v[1], t.v[2], bits(t.s[0]), bits(t.s[1]), bits(t.s[2]), bits(t.t[0]), bits(t.t[1]), bits(t.t[2]) });
        top["tris"] = tris;
        top["bone"] = s.bone();
        top["pictures"] = s.pictures();
        std::ofstream(argv[4], std::ios::binary) << top.dump(1) << "\n";
        std::printf("%zu cases\n", out.size());
        return 0;
    }
    std::fprintf(stderr, "usage: wwe13_signs_test make <main.dol> <bg.pac> <audience.pac> <stage> <signs.json> <out.w13g>\n"
                         "       wwe13_signs_test choose|held <file.w13g> <cases.json> <out.json>\n");
    return 2;
}
