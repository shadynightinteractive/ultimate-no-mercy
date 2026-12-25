// [wwe13scale 2026-11-30] Test tool for wwe13_walk: an arena's own walk, made as the game makes it, and the triangles it was made
// from, for tools/wwe13/walk_twin.py (which runs the Python the walk ports on the same triangles and compares).
//   wwe13_walk_test <bg.pac> <stage, e.g. 0030> <scale> <mouth_z> <aisle_x> <door_line> <door_id> <walk.json> <tris.json>
// (the recipe's "scale" and "walk"; the skip and crowd lists as arenas.json's; no fit)
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include "../wwe13_arena.h"
#include "../wwe13_walk.h"

int main(int argc, char** argv) {
    if (argc < 10) { std::fprintf(stderr, "usage: wwe13_walk_test <bg.pac> <stage> <scale> <mouth_z> <aisle_x> <door_line> <door_id> <walk.json> <tris.json> [dol=main.dol] [x_max=N] [walk_max=N]\n"); return 2; }
    std::ifstream in(argv[1], std::ios::binary);
    std::vector<uint8_t> bg((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    wwe13_arena::Recipe r;
    r.stage = argv[2];
    r.scale = std::atof(argv[3]);
    r.fit_aisle = false;
    r.skip = { "cross", "blood", "kyouki" };
    r.crowd = { "audi" };
    r.walk = true;
    r.walk_p.mouth_z = std::atoi(argv[4]); r.walk_p.aisle_x = std::atoi(argv[5]);
    r.walk_p.door_line = std::atoi(argv[6]); r.walk_p.door_id = std::atoi(argv[7]);
    for (int i = 10; i < argc; i++) {
        const std::string arg = argv[i];
        if (arg.rfind("dol=", 0) == 0) {
            std::ifstream df(arg.substr(4), std::ios::binary);
            const std::vector<uint8_t> dol((std::istreambuf_iterator<char>(df)), std::istreambuf_iterator<char>());
            std::string w;
            if (!wwe13_arena::stage_rules(dol, r.rules, w) || !wwe13_arena::light_rules(dol, r.light, w)) { std::fprintf(stderr, "%s\n", w.c_str()); return 1; }
        } else if (arg.rfind("x_max=", 0) == 0) {
            r.walk_p.x_max = std::atoi(arg.c_str() + 6);
        } else if (arg.rfind("walk_max=", 0) == 0) {
            r.walk_max = std::atof(arg.c_str() + 9);
        } else if (arg == "ringfit") {
            r.ring.on = true;
        }
    }
    std::vector<uint8_t> pic;
    std::string why;
    wwe13_arena::WalkInput wi;
    if (!wwe13_arena::make_picture(bg, r, pic, why, nullptr, &wi)) { std::fprintf(stderr, "%s\n", why.c_str()); return 1; }
    nlohmann::json w;
    if (!wwe13_walk::make(wi.set, wi.crowd, r.walk_p, w, why)) { std::fprintf(stderr, "walk: %s\n", why.c_str()); return 1; }
    std::ofstream(argv[8], std::ios::binary) << w.dump() << "\n";
    nlohmann::json t = { { "params", { r.walk_p.mouth_z, r.walk_p.aisle_x, r.walk_p.door_line, r.walk_p.door_id, r.walk_p.x_max } },
                         { "set", wi.set }, { "crowd", wi.crowd } };
    std::ofstream(argv[9], std::ios::binary) << t.dump() << "\n";
    std::printf("%s: %zu aisle triangles, %zu crowd; walk %zu walls on the path, %zu props, grid %dx%d, front %d\n", r.stage.c_str(),
                wi.set.size(), wi.crowd.size(), w["path"].size(), w["props"].size(), int(w["grid"]["w"]), int(w["grid"]["h"]), int(w["front"]));
    return 0;
}
