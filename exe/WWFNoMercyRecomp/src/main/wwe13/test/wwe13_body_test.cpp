// [wwe13crowd 2026-11-30] Test tool for wwe13_body: a skinned body part read as the game reads it, written as the canonical
// JSON for tools/wwe13/body.py --check; with --skin, also the body posed by a set of skin matrices as WWE '13 holds them
// (bones x 16 big-endian floats, e.g. read from its memory), written as JSON for body.py --skin ... --check-skin.
//   wwe13_body_test <part.bin> <out.json> [--skin <mats.bin> <posed.json>]
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include "../wwe13_body.h"

static std::vector<uint8_t> slurp(const char* p) {
    std::ifstream in(p, std::ios::binary);
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

int main(int argc, char** argv) {
    if (argc != 3 && !(argc == 6 && !std::strcmp(argv[3], "--skin"))) {
        std::fprintf(stderr, "usage: wwe13_body_test <part.bin> <out.json> [--skin <mats.bin> <posed.json>]\n");
        return 2;
    }
    const std::vector<uint8_t> d = slurp(argv[1]);
    wwe13_body::Body b;
    std::string why;
    if (!wwe13_body::read(d, b, why)) { std::fprintf(stderr, "%s\n", why.c_str()); return 1; }
    std::ofstream(argv[2], std::ios::binary) << wwe13_body::to_json(b).dump() << "\n";
    std::printf("%zu bones, %zu vertices, %zu triangles\n", b.bones.size(), b.meshes.empty() ? 0 : b.meshes[0].vertices.size(),
                b.meshes.empty() ? 0 : b.meshes[0].tris.size());
    if (argc == 6 && !b.meshes.empty()) {
        const std::vector<uint8_t> raw = slurp(argv[4]);
        std::vector<wwe13_body::Matrix> mats(raw.size() / 64);
        for (size_t j = 0; j < mats.size(); j++)
            for (size_t e = 0; e < 16; e++) {
                const uint8_t* q = raw.data() + 64 * j + 4 * e;
                const uint32_t u = uint32_t(q[0]) << 24 | uint32_t(q[1]) << 16 | uint32_t(q[2]) << 8 | q[3];
                float f;
                std::memcpy(&f, &u, 4);
                mats[j][e] = f;
            }
        std::ofstream(argv[5], std::ios::binary) << nlohmann::json(wwe13_body::skin(b.meshes[0], mats)).dump() << "\n";
    }
    return 0;
}
