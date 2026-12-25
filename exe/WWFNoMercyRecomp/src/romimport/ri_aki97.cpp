// ri_aki97.cpp (worldtour, 2026-12-01): AKI's 1997 engine's shared parts (ri_aki97.h) -- the twin of
// tools\handlers\handlers\aki\roster97.py.
#include "ri_aki97.h"
#include <set>

namespace ri {

namespace {

constexpr uint32_t MAIN_ROM = 0x1000, MAIN_RAM = 0x80000400;

// game -> the group table's RAM address and its groups (roster97.py GAMES: measured once per game)
struct Aki97Game { const char* name; uint32_t groups; int count; };
const Aki97Game GAMES97[] = {
    { "worldtour", 0x800372C8, 6 },     // (its sixth group is the cruiserweights' list: men of the federations again)
    { "vpw64", 0x80048C9C, 11 },
};

// The table entry for a game of AKI's 1997 engine, or null if the name isn't
// one.
const Aki97Game* find97(const std::string& game) {
    for (const auto& g : GAMES97) if (game == g.name) return &g;
    return nullptr;
}

}  // namespace

// Whether a game is one of AKI's 1997-engine games.
bool aki97_game(const std::string& game) { return find97(game) != nullptr; }

// Reads the roster of a 1997-engine game from its ROM: each wrestler's
// record, with the pieces it points to, read through the game's own tables.
// An address outside the data stops the import with a message.
std::vector<Aki97Record> aki97_roster(const Bytes& rom, const std::string& game) {
    const Aki97Game* g = find97(game);
    const GameInfo* gi = game_info(game);
    if (!g || !gi) fail("%s: not a game of AKI's 1997 engine", game.c_str());
    if (rom.size() < gi->base) fail("%s: the ROM is shorter than its main segment", game.c_str());
    const uint8_t* seg = rom.data() + MAIN_ROM;
    const size_t n = gi->base - MAIN_ROM;               // (the main segment: up to the file data)
    auto at = [&](uint32_t a, size_t len) -> size_t {
        uint32_t o = a - MAIN_RAM;
        if (a < MAIN_RAM || o >= n || n - o < len) fail("0x%08X is outside %s's main segment", a, game.c_str());
        return o;
    };
    auto r32 = [&](uint32_t a) { return be32(seg + at(a, 4)); };
    auto text = [&](uint32_t a) {
        size_t o = at(a, 1), e = o;
        while (e < n && seg[e]) e++;
        if (e == n) fail("a text at 0x%08X runs past %s's main segment", a, game.c_str());
        return Bytes(seg + o, seg + e);
    };
    std::set<uint32_t> seen;
    std::vector<Aki97Record> out;
    for (int i = 0; i < g->count; i++) {
        uint32_t lst = r32(g->groups + 16 * i), cnt = r32(g->groups + 16 * i + 4);
        for (uint32_t k = 0; k < cnt; k++) {
            uint32_t rec = r32(lst + 4 * k);
            if (!seen.insert(rec).second) continue;
            const uint8_t* p = seg + at(rec, 24);
            Aki97Record r;
            r.number = be16(p); r.group = p[2]; r.row = p[3]; r.code = p[4]; r.cls = p[5]; r.word = be16(p + 6);
            r.name = text(r32(rec + 8)); r.profile = text(r32(rec + 12));
            r.height = text(r32(rec + 16)); r.weight = text(r32(rec + 20));
            out.push_back(std::move(r));
        }
    }
    return out;
}

// The roster as text, one line per record with its bytes in hexadecimal, for
// comparing with the reference.
std::string aki97_roster_lines(const std::vector<Aki97Record>& recs) {
    auto hex = [](const Bytes& b) {
        static const char* d = "0123456789abcdef";
        std::string s;
        for (uint8_t c : b) { s += d[c >> 4]; s += d[c & 15]; }
        return s;
    };
    std::string out;
    for (const auto& r : recs)
        out += strf("%d\t%d\t%d\t%d\t%d\t%d\t", r.number, r.group, r.row, r.code, r.cls, r.word) + hex(r.name) + "\t" +
               hex(r.profile) + "\t" + hex(r.height) + "\t" + hex(r.weight) + "\n";
    return out;
}

}  // namespace ri
