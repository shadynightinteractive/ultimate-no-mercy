// [wwe13 2026-11-28] Test tool for wwe13_arena: the W13A picture of a stage, made as the game makes it.
//   wwe13_arena_test <bg.pac> <stage, e.g. 0030> <out.w13> [nofit | w13_foot w13_top w13_height nm_foot nm_top nm_height [aisle_min aisle_max [w13_back nm_back]]] [scale=S] [dol=main.dol] [far=names:seat_picture:rows.txt] [ringfit=R,r,A,ox,ozp,ozm,H] [ring=E,H,P,C,r0,r1,r2:ropes.txt] [screens=a,b]
// (ring=: the recipe's "ring" -- No Mercy's mat edge and height, post, rope corner, rope heights; the ropes' colours to ropes.txt,
//  as arena_pack.py's --ring)
// (dol=: WWE '13's stage rules and stage light from its program, wwe13_arena::stage_rules / light_rules -- arena_pack.py's --dol)
// (the fit as in assets/wwe13/arenas.json's "fit": w13_ramp, nm_ramp, aisle_z, stage_back; nofit: no "fit", the aisle as it is;
//  scale=S the recipe's "scale")
// With the arena_pack.py defaults (scale 0.836, the RAW IS WAR walk, its name lists): its bytes must be arena_pack.py's.
#include "../wwe13_arena.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <fstream>
#include <iterator>

int main(int argc, char** argv) {
    if (argc < 4) { std::fprintf(stderr, "usage: wwe13_arena_test <bg.pac> <stage> <out.w13> [nofit | 6 or 8 fit numbers]\n"); return 2; }
    std::ifstream in(argv[1], std::ios::binary);
    const std::vector<uint8_t> bg((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    wwe13_arena::Recipe r;
    r.stage = argv[2];
    r.skip = { "cross", "blood", "kyouki" };
    r.crowd = { "audi" };
    std::string ring_out;
    if (argc > 4 && std::string(argv[argc - 1]).rfind("screens=", 0) == 0) {       // screens=name,name (the recipe's "screens", step 13)
        std::string a = argv[argc - 1] + 8, cur;
        for (char c : a) { if (c == ',') { if (!cur.empty()) r.screens.push_back(cur); cur.clear(); } else cur += c; }
        if (!cur.empty()) r.screens.push_back(cur);
        argc--;
    }
    if (argc > 4 && std::string(argv[argc - 1]).rfind("ring=", 0) == 0) {          // ring=E,H,P,C,r0,r1,r2:ropes.txt
        const std::string a = argv[argc - 1] + 5;
        const size_t colon = a.find(':');
        double v[7] = {};
        const char* q = a.c_str();
        for (double& x : v) { char* e = nullptr; x = std::strtod(q, &e); q = *e == ',' ? e + 1 : e; }
        r.ring_art.on = true;
        r.ring_art.mat_edge = v[0]; r.ring_art.mat_height = v[1]; r.ring_art.post = v[2]; r.ring_art.rope_corner = v[3];
        r.ring_art.ropes = { v[4], v[5], v[6] };
        ring_out = colon == std::string::npos ? std::string() : a.substr(colon + 1);
        argc--;
    }
    if (argc > 4 && std::string(argv[argc - 1]).rfind("ringfit=", 0) == 0) {   // ringfit=ring_w13,ring_nm,aisle,outer_x,outer_zp,outer_zm,height
        double* g[] = { &r.ring.ring_w13, &r.ring.ring_nm, &r.ring.aisle, &r.ring.outer_x, &r.ring.outer_zp, &r.ring.outer_zm, &r.ring.height };
        const char* q = argv[argc - 1] + 8;
        for (double* v : g) { char* e = nullptr; *v = std::strtod(q, &e); q = *e == ',' ? e + 1 : e; }
        r.ring.on = true;
        argc--;
    }
    std::string far_out;
    if (argc > 4 && std::string(argv[argc - 1]).rfind("far=", 0) == 0) {     // far=audi,sheat:fleet_sh2:rows.txt (the recipe's far_tier)
        const std::string a = argv[argc - 1] + 4;
        const size_t c1 = a.find(':'), c2 = a.find(':', c1 + 1);
        if (c1 == std::string::npos || c2 == std::string::npos) { std::fprintf(stderr, "far=names:seat_picture:rows.txt\n"); return 2; }
        std::string names = a.substr(0, c1);
        for (size_t at = 0; at <= names.size();) { const size_t e = names.find(',', at); const std::string n = names.substr(at, e == std::string::npos ? std::string::npos : e - at); if (!n.empty()) r.far_tier.push_back(n); if (e == std::string::npos) break; at = e + 1; }
        r.seat_picture = a.substr(c1 + 1, c2 - c1 - 1);
        far_out = a.substr(c2 + 1);
        argc--;
    }
    if (argc > 4 && std::string(argv[argc - 1]).rfind("dol=", 0) == 0) {
        std::ifstream f(argv[argc - 1] + 4, std::ios::binary);
        const std::vector<uint8_t> dol((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        std::string w;
        if (!wwe13_arena::stage_rules(dol, r.rules, w) || !wwe13_arena::light_rules(dol, r.light, w)
            || (r.ring_art.on && !wwe13_arena::ring_rules(dol, r.ring_prog, w))) { std::fprintf(stderr, "%s\n", w.c_str()); return 1; }
        argc--;
    }
    if (argc > 4 && std::string(argv[argc - 1]).rfind("scale=", 0) == 0) { r.scale = std::atof(argv[argc - 1] + 6); argc--; }
    if (argc == 5 && std::string(argv[4]) == "nofit") r.fit_aisle = false;
    else if (argc == 10 || argc == 12 || argc == 14) {
        double* f[] = { &r.fit.w13_foot, &r.fit.w13_top, &r.fit.w13_height, &r.fit.nm_foot, &r.fit.nm_top, &r.fit.nm_height, &r.fit.aisle_min, &r.fit.aisle_max,
                        &r.fit.w13_back, &r.fit.nm_back };
        for (int i = 4; i < argc; i++) *f[i - 4] = std::atof(argv[i]);
    } else if (argc != 4) { std::fprintf(stderr, "the fit: nofit, or 6, 8 or 10 numbers\n"); return 2; }
    std::vector<uint8_t> out;
    std::string why;
    size_t tris = 0;
    std::string rows;
    wwe13_arena::RingMade made;
    if (!wwe13_arena::make_picture(bg, r, out, why, &tris, nullptr, far_out.empty() ? nullptr : &rows, &made)) { std::fprintf(stderr, "%s\n", why.c_str()); return 1; }
    if (!ring_out.empty()) {
        std::ofstream o(ring_out, std::ios::binary);
        if (!made.made) { o << "none\n"; std::fprintf(stderr, "the ring: none (%s)\n", made.why.c_str()); }
        else {
            for (const auto& c : made.ropes) o << c[0] << ' ' << c[1] << ' ' << c[2] << '\n';
            for (const auto& c : made.corners) o << c[0] << ' ' << c[1] << ' ' << c[2] << '\n';
        }
    }
    std::ofstream(argv[3], std::ios::binary).write(reinterpret_cast<const char*>(out.data()), std::streamsize(out.size()));
    if (!far_out.empty()) std::ofstream(far_out, std::ios::binary) << rows;
    std::printf("%s: %zu triangles, %zu bytes\n", argv[2], tris, out.size());
    return 0;
}
