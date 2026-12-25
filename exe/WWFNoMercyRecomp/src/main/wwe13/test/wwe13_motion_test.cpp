// [wwe13crowd 2026-11-30] Test tool for wwe13_motion: every crowd motion of the disc's m2.pac read as the game reads it,
// written as the canonical JSON for tools/wwe13/motion.py --check.   wwe13_motion_test <m2.pac> <main.dol> <out.json>
// With --play <body 0> .. <body 5> (DUMY parts 20000..20005): the playback run motion.py --play makes (each body plays
// every sixth motion once through; per motion an FNV-1a 64 of every update's local, world and skin matrices, and the last
// update's skin matrices).
#include <cstdio>
#include <cstring>
#include <cstring>
#include <fstream>
#include <iterator>
#include "../wwe13_motion.h"

static std::vector<uint8_t> slurp(const char* p) {
    std::ifstream in(p, std::ios::binary);
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

static uint64_t fnv(uint64_t h, const wwe13_motion::Mat& m) {
    for (float f : m) {
        uint32_t w;
        std::memcpy(&w, &f, 4);
        for (int k = 0; k < 4; k++) h = (h ^ ((w >> (8 * k)) & 0xFF)) * 0x100000001B3ull;
    }
    return h;
}

int main(int argc, char** argv) {
    if (argc != 4 && argc != 11) {
        std::fprintf(stderr, "usage: wwe13_motion_test <m2.pac> <main.dol> <out.json> [--play <body 0> .. <body 5>]\n");
        return 2;
    }
    std::vector<uint8_t> bank;
    std::vector<wwe13_motion::Entry> es;
    wwe13_motion::Format f;
    size_t data_at = 0, keys = 0;
    std::string why;
    if (!wwe13_motion::bank_from_pac(slurp(argv[1]), bank, why) || !wwe13_motion::audience_format(slurp(argv[2]), f, why) ||
        !wwe13_motion::read_bank(bank, es, data_at, why)) {
        std::fprintf(stderr, "%s\n", why.c_str());
        return 1;
    }
    nlohmann::json out = nlohmann::json::array();
    std::vector<wwe13_motion::Motion> ms;
    for (const auto& e : es) {
        wwe13_motion::Motion m;
        if (!wwe13_motion::decode(bank, data_at, e, f, m, why)) { std::fprintf(stderr, "%s\n", why.c_str()); return 1; }
        keys += m.keys.size();
        out.push_back(wwe13_motion::to_json(m));
        ms.push_back(std::move(m));
    }
    if (argc == 4) {
        std::ofstream(argv[3], std::ios::binary) << out.dump() << "\n";
        std::printf("%zu motions, %zu keys\n", es.size(), keys);
        return 0;
    }
    wwe13_motion::PlayTables T;
    if (!wwe13_motion::play_tables(slurp(argv[2]), T, why)) { std::fprintf(stderr, "%s\n", why.c_str()); return 1; }
    out = nlohmann::json::array();
    size_t updates = 0;
    for (int i = 0; i < 6; i++) {
        wwe13_body::Body b;
        if (!wwe13_body::read(slurp(argv[5 + i]), b, why)) { std::fprintf(stderr, "%s: %s\n", argv[5 + i], why.c_str()); return 1; }
        wwe13_motion::Player P(T, f, b.bones);
        for (size_t mi = size_t(i); mi < ms.size(); mi += 6) {
            const auto& m = ms[mi];
            P.play(&m, 0.0f);
            uint64_t h = 0xCBF29CE484222325ull;
            int n = 0;
            std::vector<wwe13_motion::Mat> world, skin;
            for (;;) {
                n++;
                const int again = P.update();
                P.pose(world, skin);
                for (const auto& x : P.locals()) h = fnv(h, x);
                for (const auto& x : world) h = fnv(h, x);
                for (const auto& x : skin) h = fnv(h, x);
                if (again || n > int(m.entry.frames) + 2) break;
            }
            updates += size_t(n);
            char hx[17];
            std::snprintf(hx, sizeof hx, "%016llx", static_cast<unsigned long long>(h));
            nlohmann::json sk = nlohmann::json::array();
            for (const auto& x : skin) {
                nlohmann::json r = nlohmann::json::array();
                for (float v : x) r.push_back(double(v));
                sk.push_back(r);
            }
            out.push_back({ { "body", i }, { "id", m.entry.id }, { "sub", m.entry.sub }, { "updates", n }, { "fnv", hx }, { "skin", sk } });
        }
    }
    std::ofstream(argv[3], std::ios::binary) << out.dump() << "\n";
    std::printf("%zu motions played, %zu updates\n", out.size(), updates);
    return 0;
}
