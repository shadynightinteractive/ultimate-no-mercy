// [wwe13crowd, the ringside fans, 2026-11-30] Test tool for wwe13_ringside: a stage's ringside seats read and turned as the game
// does it, printed for tools/wwe13/ringside.py (which makes them with the Python it ports and compares the text).
//   wwe13_ringside_test <bg.pac> <main.dol> <stage, e.g. 0030, or file:PATH a seat file's text> <out.txt> [--turn x y z]
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include "../wwe13_crowd.h"
#include "../wwe13_ringside.h"

static std::vector<uint8_t> slurp(const char* p) {
    std::ifstream in(p, std::ios::binary);
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}
static uint32_t bits(float f) { uint32_t u; std::memcpy(&u, &f, 4); return u; }

int main(int argc, char** argv) {
    if (argc != 5 && argc != 9) { std::fprintf(stderr, "usage: wwe13_ringside_test <bg.pac> <main.dol> <stage> <out.txt> [--turn x y z]\n"); return 2; }
    const std::vector<uint8_t> bg = slurp(argv[1]), dol = slurp(argv[2]);
    std::string why;
    wwe13_crowd::Constants k{};
    std::vector<uint8_t> text;
    std::vector<wwe13_ringside::Group> groups;
    if (!wwe13_crowd::read_constants(dol, k, why) || !(std::strncmp(argv[3], "file:", 5) ? wwe13_ringside::seat_file(bg, argv[3], text, why) : (text = slurp(argv[3] + 5), true)) || !wwe13_ringside::parse(text, groups, why)) {
        std::fprintf(stderr, "%s\n", why.c_str());
        return 1;
    }
    wwe13_ringside::setup(k, groups);
    if (argc == 9) {
        const double p[3] = { double(float(std::strtod(argv[6], nullptr))), double(float(std::strtod(argv[7], nullptr))), double(float(std::strtod(argv[8], nullptr))) };
        wwe13_ringside::turn(k, groups, p);
    }
    std::string o;
    char line[160];
    size_t total = 0;
    for (size_t g = 0; g < groups.size(); g++) {
        const auto& G = groups[g];
        std::snprintf(line, sizeof line, "group %zu n %d count %zu\n", g, G.n, G.members.size()); o += line;
        for (size_t i = 0; i < G.members.size(); i++) {
            const auto& m = G.members[i];
            std::snprintf(line, sizeof line, "%zu %zu %08x %08x %08x %08x %d\n", g, i, bits(m.x), bits(m.y), bits(m.z), m.word, G.signs.empty() ? 255 : int(G.signs[i]));
            o += line;
        }
        total += G.members.size();
    }
    std::ofstream(argv[4], std::ios::binary).write(o.data(), std::streamsize(o.size()));
    std::printf("stage %s: %zu ringside members\n", argv[3], total);
    return 0;
}
