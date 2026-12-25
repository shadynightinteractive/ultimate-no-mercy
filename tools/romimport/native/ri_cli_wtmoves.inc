// ri_cli_wtmoves.inc (worldtour, 2026-12-01): ri_cli's "wtmoves" step -- World Tour's men's movesets and their library
// (ri_wtmoves.h), for tools\romimport\native\wtmoves_check.py. Writes what tools\romimport\wtmoves.py writes:
//
//   ri_cli wtmoves <roms folder> <source root> <out folder> [sid,sid,...]
//       -> <out>\movelib_worldtour.bin, <out>\<sid>\moves.json, <out>\<sid>\moveset.json, <out>\report.txt
#include "../../../exe/WWFNoMercyRecomp/src/romimport/ri_wtmoves.h"

static int wtmoves_cmd(int argc, char** argv, Roms& R, const std::string& game = "worldtour") {
    const char* tag = game == "vpw2" ? "vpw2" : (game == "vpw64" ? "vpw64" : "wt");
    if (argc < 5) { fprintf(stderr, "usage: ri_cli %smoves <roms> <source root> <out> [sid,...]\n", tag); return 2; }
    fs::path src = argv[3], out = argv[4];
    std::set<std::string> only;
    if (argc >= 6) { std::string s = argv[5]; size_t a = 0; while (a <= s.size()) { size_t b = s.find(',', a); if (b == std::string::npos) b = s.size(); if (b > a) only.insert(s.substr(a, b - a)); a = b + 1; } }
    auto t0 = std::chrono::steady_clock::now();
    fs::path h = src / "tools" / "handlers" / "handlers";
    auto r = game == "vpw2"
        ? vpw2_moves(R, h / "vpw2", src / "tools" / "romimport" / "loadmaps", only)
        : (game == "vpw64"
            ? vpw64_moves(R, h / "vpw64", h / "worldtour", h / "revenge", src / "tools" / "romimport" / "loadmaps", only)
            : wt_moves(R, h / "worldtour", h / "revenge", src / "tools" / "romimport" / "loadmaps", only));
    if (!r) { fprintf(stderr, "no %s ROM (or no No Mercy ROM): nothing made\n", game.c_str()); return 1; }
    fs::create_directories(out);
    write_file(out / ("movelib_" + game + ".bin"), r->library);
    std::string rep;
    for (auto& [sid, m] : r->men) {
        write_file(out / sid / "moves.json", m.moves_json);
        ojson j = ojson::object();
        j["moveset"] = m.moveset; j["abilities"] = m.abilities; j["counts"] = m.counts;
        PyDump d; d.indent = 1;
        write_file(out / sid / "moveset.json", py_dumps(j, d));
        auto c = [&](const char* k) { return m.counts[k].get<int>(); };
        if (game == "vpw2")
            rep += strf("%-26s own %3d (twin %3d, lib %3d)  fallback: style %3d, taunt %2d, gen %2d  empty %3d  nearest %2d\n",
                        sid.c_str(), c("own"), c("twin"), c("library"), c("style"), c("common"), c("generic"), c("empty"), m.nearest);
        else
            rep += strf("%-26s own %3d (library %3d)  fallback: style %3d, taunt %2d, generic %2d  empty %3d  nearest man %d\n",
                        sid.c_str(), c("own"), c("library"), c("style"), c("common"), c("generic"), c("empty"), m.nearest);
    }
    rep += strf("library: %d moves, %d bytes, md5 %s\n", (int)r->library_moves, (int)r->library.size(), md5_hex(r->library).c_str());
    write_file(out / "report.txt", rep);
    printf("%s", rep.c_str());
    printf("%smoves: %.2f s\n", tag, std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
    return 0;
}
