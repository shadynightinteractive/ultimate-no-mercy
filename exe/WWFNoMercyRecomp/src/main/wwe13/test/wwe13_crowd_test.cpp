// [wwe13crowd 2026-11-30] Test tool for wwe13_crowd: a stage's seat grid made as the game makes it, for tools/wwe13/crowd_fill.py
// (which makes it with the Python it ports and compares the bytes).
//   wwe13_crowd_test <bg.pac> <main.dol> <stage, e.g. 0030> <level> <jitter start> <shuffle start> <out.w13c>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include "../wwe13_crowd.h"

static std::vector<uint8_t> slurp(const char* p) {
    std::ifstream in(p, std::ios::binary);
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

int main(int argc, char** argv) {
    if (argc != 8) { std::fprintf(stderr, "usage: wwe13_crowd_test <bg.pac> <main.dol> <stage> <level> <jitter start> <shuffle start> <out.w13c>\n"); return 2; }
    const std::vector<uint8_t> bg = slurp(argv[1]), dol = slurp(argv[2]);
    std::vector<uint8_t> out;
    std::string why;
    size_t n = 0;
    if (!wwe13_crowd::make_grid_file(dol, bg, argv[3], std::atoi(argv[4]), uint8_t(std::atoi(argv[5])), uint8_t(std::atoi(argv[6])), out, why, &n)) {
        std::fprintf(stderr, "%s\n", why.c_str());
        return 1;
    }
    std::ofstream(argv[7], std::ios::binary).write(reinterpret_cast<const char*>(out.data()), std::streamsize(out.size()));
    std::printf("stage %s level %s: %zu members kept, %zu bytes\n", argv[3], argv[4], n, out.size());
    return 0;
}
