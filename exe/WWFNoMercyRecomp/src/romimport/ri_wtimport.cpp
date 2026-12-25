// ri_wtimport.cpp (worldtour, 2026-12-01): WCW vs. nWo: World Tour's wrestlers as folders -- see ri_wtimport.h. Each part names the
// Python it mirrors (tools\handlers\handlers\worldtour\game.py, tools\romimport\wtmodels.py).
#include "ri_wtimport.h"
#include "ri_aki97.h"
#include "ri_images.h"
#include "ri_themes.h"
#include "ri_wmmedia.h"
#include <algorithm>
#include <cstring>
#include <set>

namespace ri {

// ---- game.py ---------------------------------------------------------------------------------------------------------------------
static constexpr const char* WT_GAME = "worldtour";
static constexpr uint32_t WT_MAIN_RAM = 0x80000400, WT_MAIN_ROM = 0x1000, WT_MAIN_END = 0x39490;
static constexpr uint32_t WT_COSTUMES = 0x80032B40, WT_SCALES = 0x8002E5B0;
static constexpr int WT_N_SCALES = 5;
static constexpr int WT_WOMEN_GROUP = 5;                  // WOMEN_GROUPS: Black Widow's (No Mercy's women's hands)
// The name of one of World Tour's roster groups, or an empty string.
static const char* wt_group_name(int g) {                 // GROUPS: names only, for the ID rule
    static const char* N[] = { "nWo", "WCW", "DOA", "IU", "Joe Bruiser", "Black Widow" };
    return g >= 0 && g < 6 ? N[g] : "";
}

// decode: the JIS row-1 marks World Tour writes for ' and " as the ASCII ones (the rest is latin-1)
static std::string wt_decode(const Bytes& b) {
    std::string o;
    for (size_t i = 0; i < b.size(); i++) {
        if ((unsigned char)b[i] == 0xA1 && i + 1 < b.size() && ((unsigned char)b[i + 1] == 0xC7 || (unsigned char)b[i + 1] == 0xC9)) {
            o += (unsigned char)b[i + 1] == 0xC7 ? '\'' : '"'; i++;
        } else o += (char)b[i];
    }
    return o;
}
// re.match(r"(\d+)'(\d+)") / re.match(r"(\d+)") at the text's start
static bool digits(const std::string& s, size_t& at, long long& v) {
    size_t b = at; v = 0;
    while (at < s.size() && s[at] >= '0' && s[at] <= '9') { v = v * 10 + (s[at] - '0'); at++; if (v > 1000000000) v = 1000000000; }
    return at > b;
}

// Reads World Tour's roster from its ROM: each wrestler's record read through
// the game's own tables. An address outside the main segment stops the
// import.
std::vector<WtRecord> wt_roster(const Bytes& rom) {
    if (rom.size() < WT_MAIN_END) fail("World Tour's ROM is shorter than its main segment");
    auto at = [](uint32_t a) -> size_t {
        if (a < WT_MAIN_RAM || a - WT_MAIN_RAM >= WT_MAIN_END - WT_MAIN_ROM) fail("0x%08X is outside World Tour's main segment", a);
        return WT_MAIN_ROM + (a - WT_MAIN_RAM);
    };
    auto r32 = [&](uint32_t a) { return be32(rom, at(a)); };
    auto r16 = [&](uint32_t a) { return (uint32_t)be16(rom, at(a)); };
    double scales[WT_N_SCALES];
    for (int i = 0; i < WT_N_SCALES; i++) { uint32_t v = r32(WT_SCALES + 4 * i); float f; std::memcpy(&f, &v, 4); scales[i] = f; }
    std::vector<WtRecord> out;
    std::set<std::string> seen;
    for (const Aki97Record& r : aki97_roster(rom, WT_GAME)) {
        WtRecord e;
        e.number = r.number; e.group = r.group; e.fed = r.group; e.row = r.row; e.cls = r.cls; e.woman = (r.group == WT_WOMEN_GROUP);
        e.code = (uint32_t)(r.group << 8 | r.row);
        rev_marks(wt_decode(r.name), e.name, e.short_name);
        std::string ht = wt_decode(r.height), wt = wt_decode(r.weight);
        size_t p = 0; long long a1, a2;
        if (digits(ht, p, a1) && p < ht.size() && ht[p] == '\'' && (++p, digits(ht, p, a2))) {
            long long hv = (a1 - 5) * 12 + a2;
            if (0 <= hv && hv <= 255) e.height = (int)hv;
        }
        p = 0;
        if (digits(wt, p, a1)) { long long wv = a1 - 100; if (wv >= 0) e.weight = (int)wv; }
        uint32_t lst = r32(r32(WT_COSTUMES + 4 * r.group) + 4 * (r.row - 1));
        while (r32(lst + 4 * (uint32_t)e.costumes.size())) e.costumes.push_back(r16(r32(lst + 4 * (uint32_t)e.costumes.size())));
        if (e.costumes.empty()) fail("World Tour's record %d has no costume", r.number);
        e.scale_class = (int)((e.costumes[0] & 0x7000) >> 12);
        if (e.scale_class < WT_N_SCALES) e.scale = py_round(scales[e.scale_class], 4);
        e.sid = rev_slug(e.name) + "_wt";
        if (seen.count(e.sid)) e.sid = rev_slug(wt_group_name(e.group)) + "_" + e.sid;
        seen.insert(e.sid);
        out.push_back(std::move(e));
    }
    return out;
}

// ---- wtmodels.py capture -------------------------------------------------------------------------------------------------------
static Bytes rb(const Bytes& ram, uint32_t a, size_t n) {          // (as ri_capture.cpp's: bytes of a RAM image by address)
    size_t at = a & 0x7FFFFF;
    if (at + n > ram.size()) n = at < ram.size() ? ram.size() - at : 0;
    return Bytes(ram.begin() + at, ram.begin() + at + n);
}
static constexpr uint32_t WT_PARTS = 0x800507D0;          // slot 0's part structs: + 0x28 k; + 0x18 its picture, + 0x1C its palette
// Turns a recorded World Tour model load into the captured parts: each part's
// mesh and the pictures loaded for it.
std::map<int, RevPart> wt_capture(const WtLoad& L, uint32_t parts) {
    std::map<int, uint32_t> mesh;
    for (const WtCall& c : L.calls) {
        if (!c.mesh) continue;
        int64_t o = (int64_t)c.part - (int64_t)parts;
        if (o > 0 && o < 23 * 0x28 && o % 0x28 == 0) mesh[(int)(o / 0x28)] = c.a;
    }
    std::map<int, RevPart> out;
    for (auto& [k, m] : mesh) {
        uint32_t ps = parts + 0x28 * (uint32_t)k;
        uint32_t ta = be32(&L.ram[(ps + 0x18) & 0x7FFFFF]), pa = be32(&L.ram[(ps + 0x1C) & 0x7FFFFF]);
        RevPart p{ m, std::nullopt, std::nullopt };
        if (ta) { Bytes h = rb(L.ram, ta, 8); p.tex = rb(L.ram, ta, tex_size(h.data())); }
        if (p.tex && pa) p.pal = rb(L.ram, pa, pal_size(p.tex->data()));
        out[k] = std::move(p);
    }
    return out;
}

// ---- game.py: his wrestler.json ---------------------------------------------------------------------------------------------------
static constexpr uint32_t WT_ID0 = 0x0420;                // (ri_place: the importer's range 0x0420-0x044A, World Tour's 43)
static constexpr int WT_MUSIC_SLOT = 64;
static constexpr int WT_NM_WOMAN = 15, WT_NM_WOMAN_LOOKS = 51, WT_NM_WOMAN_HEIGHT = 36, WT_NM_WOMAN_WEIGHT = 500;
static constexpr uint32_t NM_MAIN_VRAM = 0x80000400, NM_MAIN_ROM = 0x1000, NM_ROSTER_TABLE = 0x80047124;
static const char* const WT_SOURCE = "WCW vs. nWo: World Tour";
static const char* const WT_ABOUT =
    "%s from WCW vs. nWo: World Tour, made from the player's ROM: the model as World Tour's own code builds it (its model code "
    "0x%03X), the name, size and record from the ROM, the photo rendered from the model, the theme by the importer's rule "
    "(\"source\".\"theme\"). Edit freely: wrestler.override.json keeps a player's changes.";
static const char* const WT_HW_WOMAN_WHY =
    "World Tour's record: %s, %d lbs -- as every imported woman, No Mercy's own women's codes, height %d and weight %d (the "
    "select screen's text for a woman and the engine's woman's weight class)";
static const char* const WT_MUSIC_WHY =
    "music slot 64, every import's: its plain entrance lights; his theme files play over its song (World Tour has no entrance themes)";
static const char* const WT_MOVES_WHY =
    "his moves (\"moveset\" and moves.json): his own World Tour moves, made from the ROM by the importer's rules -- "
    "tools/romimport/wtmoves.py; moves.json's \"about\" says slot by slot where each comes from";

// The No Mercy body type for a World Tour wrestler, with a sentence saying
// how it was chosen: a woman's type for the women's group, the two light
// types for the game's light class, and otherwise a type by weight (the
// standard build when his record has no weight).
static std::pair<int, std::string> wt_body_type(const WtRecord& e) {          // game.py body_type
    std::optional<int> lbs; if (e.weight) lbs = *e.weight + 100;
    if (e.group == WT_WOMEN_GROUP) return { WT_NM_WOMAN, strf("World Tour's group %d (%s): a woman -- No Mercy's women's type", e.group, wt_group_name(e.group)) };
    if (e.cls == 6) {
        if (lbs && *lbs >= 180) return { 1, strf("World Tour's class 6 (its light men), %d lbs: Skinny 2", *lbs) };
        return { 0, std::string("World Tour's class 6 (its light men)") + (lbs ? strf(", %d lbs", *lbs) : std::string()) + ": Skinny 1" };
    }
    if (!lbs) return { 3, strf("World Tour's class %d, no weight on his record: Medium 2 (the standard build)", e.cls) };
    static const int STEPS[][2] = { { 230, 2 }, { 265, 3 }, { 275, 4 } };
    for (auto& s : STEPS) if (*lbs < s[0]) return { s[1], strf("World Tour's class %d, %d lbs: %s", e.cls, *lbs, nm_name(s[1]).c_str()) };
    return { 5, strf("World Tour's class %d, %d lbs: Thick 2", e.cls, *lbs) };
}

// Reads a big-endian 32-bit value from No Mercy's main segment by game
// address.
static uint32_t nm_main32(const Bytes& rom, uint32_t a) { return be32(rom, a - NM_MAIN_VRAM + NM_MAIN_ROM); }
// Reads a big-endian 16-bit value from No Mercy's main segment by game
// address.
static uint32_t nm_main16(const Bytes& rom, uint32_t a) { return be16(rom, a - NM_MAIN_VRAM + NM_MAIN_ROM); }

// game.py match_key: the editor's match_key for an ASCII / latin-1 name
std::string wt_match_key(const std::string& name) {
    std::string s, t;
    for (size_t i = 0; i < name.size(); i++) {
        if (name[i] == '{') { size_t e = name.find('}', i + 1); if (e != std::string::npos) { i = e; continue; } }
        if (name[i] == '<' || name[i] == '>') continue;
        s += name[i];
    }
    for (char c : s) if ((unsigned char)c >= ' ' && c != 0x7F) t += (char)((c >= 'a' && c <= 'z') ? c - 32 : c);
    auto strip = [](const std::string& x) { size_t a = x.find_first_not_of(" \t\r\n\v\f"); if (a == std::string::npos) return std::string();
                                            size_t b = x.find_last_not_of(" \t\r\n\v\f"); return x.substr(a, b - a + 1); };
    t = strip(t);
    if (t.size() >= 2 && t.front() == '"' && t.back() == '"' && std::count(t.begin(), t.end(), '"') == 2) t = t.substr(1, t.size() - 2);
    else {
        std::string o;
        for (size_t i = 0; i < t.size(); i++) {
            if (t[i] == '"') { size_t e = t.find('"', i + 1); if (e != std::string::npos) { o += ' '; i = e; continue; } }
            o += t[i];
        }
        t = o;
    }
    t = strip(t);
    if (t.size() > 3 && t.compare(0, 3, "THE") == 0 && !isalnum((unsigned char)t[3])) t = t.substr(3);
    std::string k;
    for (char c : t) if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) k += c;
    return k;
}

// game.py revenge_names: Revenge's roster as its boot builds it -- (full name, model code), groups 0-9
std::vector<std::pair<std::string, uint32_t>> wt_revenge_names(Roms& R, const RiData& D) {
    Bytes r = make_image("rev_boot", D.dir / "loadmaps", R);
    auto r32 = [&](uint32_t a) { return be32(r, a & 0x7FFFFF); };
    auto r16 = [&](uint32_t a) { return (uint32_t)be16(r, a & 0x7FFFFF); };
    std::vector<std::pair<std::string, uint32_t>> out;
    for (uint32_t g = 0; g < 11; g++) {
        uint32_t p = r32(0x8003A4F8 + 8 * g), n = r16(0x8003A4F8 + 8 * g + 4);
        for (uint32_t i = 0; i < n; i++) {
            uint32_t rec = r32(p + 4 * i), code = r16(rec);
            if (code >> 8 >= 10) continue;
            size_t o = r32(rec + 8) & 0x7FFFFF;
            std::string full;
            for (size_t k = 0; k < 40 && r[o + k]; k++) full += (char)r[o + k];
            std::string nm, sh;
            rev_marks(full, nm, sh);
            out.push_back({ nm, code });
        }
    }
    return out;
}

// Decides where a World Tour wrestler's entrance theme comes from: a theme
// the themes table assigns him, from a ROM that is present, or none, with the
// reason in words.
WtThemePlan wt_theme_plan(const WtRecord& e, Roms& R, const ojson& T, const std::vector<std::pair<std::string, uint32_t>>* rev,
                          const std::vector<std::string>& have) {
    WtThemePlan p;
    if (!have.empty()) {
        std::vector<std::string> h = have; std::sort(h.begin(), h.end());
        p.kind = "own"; p.text = "his own theme kept (";
        for (size_t i = 0; i < h.size(); i++) p.text += (i ? ", " : "") + h[i];
        p.text += ")";
        return p;
    }
    if (R.rom("revenge")) {
        std::string want = T["revenge_same"].contains(e.sid) ? T["revenge_same"][e.sid].get<std::string>() : e.name;
        if (want.empty()) want = e.name;
        const std::string key = wt_match_key(want);
        if (rev)
            for (auto& [n, code] : *rev) {
                if (wt_match_key(n) != key) continue;
                if (auto rx = R.rom("revenge_redux")) {
                    bool port = false;
                    for (auto& pr : redux_ports()) if (norm_name(pr.name) == norm_name(n)) port = true;
                    std::optional<int> song = port ? redux_song_of(*rx, n) : redux_song_for(*rx, code);
                    if (song) {
                        p.kind = "redux"; p.song = *song;
                        p.text = strf("Revenge Redux's song 0x%02X: the theme his WCW/nWo Revenge folder gets with the Redux patch (he is "
                                      "Revenge's %s, its model code 0x%03X)", *song, n.c_str(), code);
                        return p;
                    }
                }
                p.kind = "revenge"; p.song = 0x214;
                p.text = strf("Revenge's song 0x214: the theme his WCW/nWo Revenge folder gets (he is Revenge's %s, its model code 0x%03X)",
                              n.c_str(), code);
                return p;
            }
        const ojson& g = T["revenge_song_by_group"][std::to_string(e.group)];
        p.kind = "revenge"; p.song = (int)std::stoul(g["song"].get<std::string>(), nullptr, 16);
        p.text = strf("Revenge's song 0x%03X: World Tour's %s (no Revenge man of his) -- themes.json", p.song, g["group"].get<std::string>().c_str());
        return p;
    }
    const ojson& lr = T["last_resort"];
    auto nm = R.rom("nomercy");
    p.record = lr["no_mercy_record_name"].get<std::string>(); p.costume = lr["costume"].get<int>();
    auto [o, slot] = nm_record_by_name(*nm, *R.files("nomercy"), p.record, p.costume);
    p.kind = "nomercy"; p.song = sx16(be16(*nm, 0x800F50D0u - 0x800D9960u + 0x00057310u + 12 * (uint32_t)slot));
    p.text = strf("No Mercy's song %d, the song alone (his entrance lights his own music slot's): the one its record %s (ordinal %d, "
                  "music slot %d) plays -- there is no WCW/nWo Revenge ROM", p.song, p.record.c_str(), o, slot);
    return p;
}

// Builds a World Tour wrestler's wrestler.json: names, group, body type (with
// the reason it was chosen), size, looks, theme and moveset references.
ojson wt_wrestler_json(const WtRecord& e, Roms& R, const std::string& theme_text, const std::string* moveset) {
    const Bytes& nm = *R.rom("nomercy");
    const RomFiles& nmf = *R.files("nomercy");
    auto [body, why] = wt_body_type(e);
    const bool woman = body == WT_NM_WOMAN;
    const int ref = woman ? WT_NM_WOMAN_LOOKS : (e.weight ? *e.weight : 0) >= 200 ? 4 : 1;
    const int size = nm_size_for_scale(*e.scale);
    ojson w = ojson::object();
    w["about"] = strf(WT_ABOUT, e.name.c_str(), e.code);
    w["id"] = strf("0x%04X", WT_ID0 + (uint32_t)e.number - 1);
    w["string_id"] = e.sid;
    w["name"] = rev_upper(e.name, 20); w["short_name"] = rev_upper(e.short_name, 10);
    w["nick"] = nullptr;
    if (woman) { w["height"] = WT_NM_WOMAN_HEIGHT; w["weight"] = WT_NM_WOMAN_WEIGHT; }
    else { if (e.height) w["height"] = *e.height; if (e.weight) w["weight"] = *e.weight; }
    w["based_on"] = strf("0x%04X", nm_main16(nm, nm_main32(nm, NM_ROSTER_TABLE + 16 * (uint32_t)ref)));
    ojson s = ojson::object();
    s["game"] = WT_SOURCE; s["handler"] = "worldtour"; s["record"] = e.number; s["group"] = wt_group_name(e.group);
    s["code"] = strf("0x%03X", e.code); s["class"] = e.cls;
    ojson cs = ojson::array();
    for (uint32_t c : e.costumes) cs.push_back(strf("0x%04X", c));
    s["costumes"] = cs;
    ojson b = ojson::object();
    b["scale_class"] = e.scale_class; b["scale"] = *e.scale;
    const int belt = nm_belt(body);
    b["nm_body_type"] = body; b["nm_name"] = nm_name(body); b["why"] = why; b["nm_belt"] = belt; b["nm_hand_class"] = nm_hand_class(belt);
    b["nm_height_scale"] = e.height ? ojson(nm_scale(*e.height)) : ojson(nullptr);
    b["nm_size"] = size; b["nm_size_scale"] = scale_of_size(size);
    s["body"] = b;
    if (woman) {
        s["looks_from"] = strf("No Mercy's ordinal %d (a woman: type 15)", WT_NM_WOMAN_LOOKS);
        std::string h = e.height ? strf("%d'%d\"", 5 + *e.height / 12, *e.height % 12) : std::string("no height");
        s["height_from"] = strf(WT_HW_WOMAN_WHY, h.c_str(), e.weight ? *e.weight + 100 : 0, WT_NM_WOMAN_HEIGHT, WT_NM_WOMAN_WEIGHT);
    }
    s["model"] = "World Tour's own model build (its 0x8000C854), run from the ROM: tools/romimport/wtmodels.py";
    s["photo"] = PHOTO_HOW;
    s["theme"] = theme_text;
    s["music"] = WT_MUSIC_WHY;
    if (moveset) s["moves"] = WT_MOVES_WHY;
    w["source"] = s;
    ojson looks = ojson::array();
    const Bytes& app = nmf(1);
    for (uint32_t c = 0; c < 4; c++) {
        uint32_t a = nm_main16(nm, nm_main32(nm, NM_ROSTER_TABLE + 16 * (uint32_t)ref + 4 * c) + 0xE);
        if ((size_t)(a + 1) * 0x26 > app.size()) fail("No Mercy's appearance file has no entry %u", a);
        std::vector<int> l = base_looks_one(app.data() + (size_t)a * 0x26);
        l[0] = body;
        looks.push_back(l);
    }
    w["looks"] = looks;
    w["size"] = size;
    if (moveset) w["moveset"] = *moveset;
    w["model"] = "model/model.json";
    w["music"] = WT_MUSIC_SLOT;
    w["class"] = woman ? "woman" : "wrestler";
    w["class_from"] = woman ? "World Tour's group 5 (its model code 0x501): its woman" : "World Tour's own wrestlers' groups (its model codes 0x0xx-0x4xx)";
    return w;
}

// ---- the folders -----------------------------------------------------------------------------------------------------------------
WtFoldersResult wt_folders(Roms& R, const RevImportData& D, const fs::path& out, const std::vector<std::string>& only,
                           const WtMovesResult* moves) {
    auto rom = R.rom(WT_GAME);
    if (!rom) fail("the World Tour ROM isn't there");
    if (!R.rom("nomercy")) fail("the No Mercy ROM isn't there");
    const RomFiles& F = *R.files(WT_GAME);
    const RomFiles& nm = *R.files("nomercy");
    Bytes img = wt_match_image(*rom);
    WtFoldersResult res;
    // his theme's rule (themes.json) and, with the Revenge ROM, Revenge's roster (who is also in Revenge)
    const ojson T = ojson::parse([&] { Bytes b = read_file(D.handler_dir / "themes.json"); return std::string(b.begin(), b.end()); }());
    std::vector<std::pair<std::string, uint32_t>> rev;
    if (R.rom("revenge")) rev = wt_revenge_names(R, D.ri);
    std::map<std::pair<std::string, int>, std::pair<Bytes, Bytes>> made_themes;     // (each theme made once a run)
    for (const WtRecord& e : wt_roster(*rom)) {
        if (!only.empty() && std::find(only.begin(), only.end(), e.sid) == only.end()) continue;
        // his four costumes as World Tour builds them; the parts Revenge's kind has (1-20: game.py BODY_PARTS), each sole merged
        // into its foot (game.py with_soles: ri_partmerge.cpp)
        uint32_t n = wt_costumes(img, e.code);
        std::map<int, RevPart> caps[4];
        const std::map<int, RevPart>* got[4];
        for (uint32_t c = 0; c < 4; c++) {
            std::map<int, RevPart> all = wt_capture(wt_load(img, F, e.code, std::min(c, n - 1)));
            for (auto& [k, p] : all) if (k >= 1 && k <= 20) caps[c][k] = p;
            for (auto [foot, sole] : { std::pair<int, int>{ 8, 21 }, std::pair<int, int>{ 15, 22 } }) {
                auto fi = all.find(foot), si = all.find(sole);
                if (fi == all.end() || si == all.end()) continue;
                const RevPart &f = fi->second, &s = si->second;
                if (!f.tex || !f.pal || !s.tex || !s.pal) fail("%s costume %u: a foot or sole with no picture", e.sid.c_str(), c);
                MergedPart mp = merge_rigid_part(F(f.mesh), *f.tex, *f.pal, F(s.mesh), *s.tex, *s.pal);
                RevPart m{ f.mesh, mp.tex, mp.pal };
                m.mesh_bytes = std::move(mp.mesh);
                caps[c][foot] = std::move(m);
            }
            got[c] = &caps[c];
        }
        std::vector<std::string> rep;
        RevModel M = rev_build_model(R, D, e.sid, got, e.group == WT_WOMEN_GROUP, rep, &F);
        Bytes photo = photo_from_pool(M.descs[0], M.pool, nm);
        fs::path d = out / e.sid;
        fs::create_directories(d);
        write_new_file(d / "photo.bin", photo);
        model_write(d, M.descs, M.pool);
        // his theme (game.py theme_plan): never over a theme file his folder has
        std::vector<std::string> have;
        for (auto& f : fs::directory_iterator(d)) {
            std::string n = f.path().filename().string(), l = n;
            for (auto& ch : l) ch = (char)std::tolower((unsigned char)ch);
            if (l.rfind("theme.", 0) == 0) have.push_back(n);
        }
        WtThemePlan tp = wt_theme_plan(e, R, T, R.rom("revenge") ? &rev : nullptr, have);
        if (tp.kind != "own") {
            auto key = std::make_pair(tp.kind, tp.song);
            auto it = made_themes.find(key);
            if (it == made_themes.end()) {
                Bytes bin, meta;
                if (tp.kind == "revenge") { ThemeFiles t = revenge_theme_files(*R.rom("revenge"), tp.song); bin = t.bin; meta = t.meta; }
                else if (tp.kind == "redux") { ThemeFiles t = redux_theme_files(*R.rom("revenge_redux"), tp.song); bin = t.bin; meta = t.meta; }
                else { FolderTheme t = nm_record_song_theme(R, tp.record, tp.costume); bin = t.bin; meta = t.meta; }
                it = made_themes.emplace(key, std::make_pair(bin, meta)).first;
            }
            write_new_file(d / "theme.bin", it->second.first);
            write_new_file(d / "theme.meta", it->second.second);
        }
        // his moves (wtfolders_check.py reference: wtmoves.py build): moves.json and wrestler.json "moveset"
        const WtManMoves* mv = nullptr;
        if (moves) for (auto& [sid, m] : moves->men) if (sid == e.sid) mv = &m;
        if (moves && !mv) fail("World Tour's %s: no moves made for him", e.sid.c_str());
        if (mv) write_new_file(d / "moves.json", mv->moves_json);
        write_new_file(d / "wrestler.json", py_dumps(wt_wrestler_json(e, R, tp.text, mv ? &mv->moveset : nullptr), PyDump{ 1 }));
        res.made.push_back(e.sid);
        std::string line = e.sid + ":";
        for (auto& r : rep) line += " " + r;
        res.log.push_back(line);
    }
    return res;
}

// ---- Virtual Pro Wrestling 64 (Japan, NVPJ): handlers\vpw64\game.py, line for line ---------------------------------------------
static constexpr const char* VPW64_GAME = "vpw64";
static constexpr uint32_t VPW64_MAIN_RAM = 0x80000400, VPW64_MAIN_ROM = 0x1000, VPW64_MAIN_END = 0x4AD00;
static constexpr uint32_t VPW64_GROUP_TABLE = 0x80048C9C, VPW64_HWORD_TABLE = 0x8002F448, VPW64_SCALES = 0x8002F194;
static constexpr int VPW64_N_SCALES = 5;
static constexpr uint32_t VPW64_WOMAN_BODY = 0x2A;
static constexpr uint32_t VPW64_PARTS = 0x80061FA0;
static constexpr uint32_t VPW64_ID0 = 0x051C;
static const char* const VPW64_SOURCE = "Virtual Pro Wrestling 64";
static const char* const VPW64_ABOUT =
    "%s from Virtual Pro Wrestling 64, made from the player's ROM: the model as Virtual Pro Wrestling 64's own code builds "
    "it (its model code 0x%03X), the name, size and record from the ROM, the photo rendered from the model, the theme by the "
    "importer's rule (\"source\".\"theme\"). Edit freely: wrestler.override.json keeps a player's changes.";
static const char* const VPW64_HW_WOMAN_WHY =
    "Virtual Pro Wrestling 64's record: %s, %d lbs -- as every imported woman, No Mercy's own women's codes, height "
    "%d and weight %d (the select screen's text for a woman and the engine's woman's weight class)";
static const char* const VPW64_MUSIC_WHY =
    "music slot 64, every import's: its plain entrance lights; his theme files play over its song (Virtual Pro Wrestling "
    "64 has no entrance themes)";
static const char* const VPW64_MOVES_WHY =
    "his moves (\"moveset\" and moves.json): his own Virtual Pro Wrestling 64 moves, made from the ROM by the importer's "
    "rules -- tools/romimport/wtmoves.py; moves.json's \"about\" says slot by slot where each comes from";

// The name of one of Virtual Pro Wrestling 64's roster groups.
static const char* vpw64_group_name(int g) {
    static const char* N[] = { "WCW", "nWo", "New Japan", "All Japan", "Shoot Style", "Indies", "Michinoku", "Legends", "Extra" };
    return g >= 0 && g < 9 ? N[g] : "";
}

// Decodes EUC-JP bytes to code points, as far as the game's names need.
static std::u32string vpw64_decode_euc(const Bytes& b) {
    std::u32string out;
    for (size_t i = 0; i < b.size();) {
        uint8_t c = b[i];
        if (c < 0x80) { out.push_back((char32_t)c); i++; }
        else if (i + 1 < b.size()) {
            uint8_t c2 = b[i + 1]; i += 2;
            if (c == 0xA1) {
                if (c2 == 0xA1 || c2 == 0xA6) out.push_back(U' ');
                else if (c2 == 0xBC) out.push_back(0x30FC);
            } else if (c == 0xA3 && c2 >= 0xA1 && c2 <= 0xFE) out.push_back((char32_t)(c2 - 0x80));
            else if (c == 0xA4 && c2 >= 0xA1 && c2 <= 0xF3) out.push_back((char32_t)(0x3041 + (c2 - 0xA1)));
            else if (c == 0xA5 && c2 >= 0xA1 && c2 <= 0xF6) out.push_back((char32_t)(0x30A1 + (c2 - 0xA1)));
        } else i++;
    }
    return out;
}

// The romanisation of a kana followed by a small ya, yu or yo, or null if the
// pair isn't such a combination.
static const char* vpw64_digraph(char32_t a, char32_t b) {
    if (b != 0x3083 && b != 0x3085 && b != 0x3087) return nullptr;
    const int v = b == 0x3083 ? 0 : b == 0x3085 ? 1 : 2;
    switch (a) {
    case 0x304D: { static const char* T[3] = { "kya", "kyu", "kyo" }; return T[v]; }
    case 0x3057: { static const char* T[3] = { "sha", "shu", "sho" }; return T[v]; }
    case 0x3061: { static const char* T[3] = { "cha", "chu", "cho" }; return T[v]; }
    case 0x306B: { static const char* T[3] = { "nya", "nyu", "nyo" }; return T[v]; }
    case 0x3072: { static const char* T[3] = { "hya", "hyu", "hyo" }; return T[v]; }
    case 0x307F: { static const char* T[3] = { "mya", "myu", "myo" }; return T[v]; }
    case 0x308A: { static const char* T[3] = { "rya", "ryu", "ryo" }; return T[v]; }
    case 0x304E: { static const char* T[3] = { "gya", "gyu", "gyo" }; return T[v]; }
    case 0x3058: { static const char* T[3] = { "ja",  "ju",  "jo"  }; return T[v]; }
    case 0x3073: { static const char* T[3] = { "bya", "byu", "byo" }; return T[v]; }
    case 0x3074: { static const char* T[3] = { "pya", "pyu", "pyo" }; return T[v]; }
    default: return nullptr;
    }
}

// The romanisation of a single hiragana, or null for anything else.
static const char* vpw64_mono(char32_t c) {
    // U+3041..U+3093 (hiragana a..n)
    static const char* const T[0x53] = {
        "a", "a", "i", "i", "u", "u", "e", "e", "o", "o",
        "ka", "ga", "ki", "gi", "ku", "gu", "ke", "ge", "ko", "go",
        "sa", "za", "shi", "ji", "su", "zu", "se", "ze", "so", "zo",
        "ta", "da", "chi", "ji", nullptr, "tsu", "zu", "te", "de", "to", "do",
        "na", "ni", "nu", "ne", "no",
        "ha", "ba", "pa", "hi", "bi", "pi", "fu", "bu", "pu", "he", "be", "pe", "ho", "bo", "po",
        "ma", "mi", "mu", "me", "mo",
        "ya", "ya", "yu", "yu", "yo", "yo",
        "ra", "ri", "ru", "re", "ro",
        "wa", "wa", "i", "e", "o", "n"
    };
    return (c >= 0x3041 && c <= 0x3093) ? T[c - 0x3041] : nullptr;
}

// A copy of a string with every occurrence of one text replaced by another.
static std::string vpw64_replace_all(std::string s, const char* from, const char* to) {
    const size_t fl = std::strlen(from), tl = std::strlen(to);
    size_t pos = 0;
    while ((pos = s.find(from, pos)) != std::string::npos) { s.replace(pos, fl, to); pos += tl; }
    return s;
}

// Romanises one Japanese word: katakana folded to hiragana, then digraphs,
// doubled consonants, long vowels and single kana.
static std::string vpw64_romanize_word(const std::u32string& w) {
    std::u32string h;
    for (char32_t c : w) {
        if (c >= 0x30A1 && c <= 0x30F3) h.push_back(c - 0x60);
        else if (c != 0x30FC) h.push_back(c);
    }
    std::string s;
    for (size_t i = 0; i < h.size();) {
        char32_t c = h[i];
        if (c == 0x3063) {
            const char* nxt = (i + 2 < h.size()) ? vpw64_digraph(h[i + 1], h[i + 2]) : nullptr;
            if (!nxt && i + 1 < h.size()) nxt = vpw64_mono(h[i + 1]);
            if (nxt && nxt[0]) s += (nxt[0] == 'c' && nxt[1] == 'h') ? 't' : nxt[0];
            i++; continue;
        }
        if (i + 1 < h.size()) if (const char* d = vpw64_digraph(c, h[i + 1])) { s += d; i += 2; continue; }
        if (const char* m = vpw64_mono(c)) { s += m; i++; continue; }
        if (c < 0x80) s += (char)c;
        i++;
    }
    s = vpw64_replace_all(vpw64_replace_all(vpw64_replace_all(s, "ou", "o"), "oo", "o"), "uu", "u");
    bool all_lower = !s.empty();
    for (char ch : s) if (ch < 'a' || ch > 'z') { all_lower = false; break; }
    if (all_lower) s[0] = (char)(s[0] - 32);
    return s;
}

// Romanises text word by word, keeping what isn't kana as it is.
static std::string vpw64_join_words(const std::u32string& u) {
    std::string out;
    size_t i = 0;
    while (i < u.size()) {
        while (i < u.size() && (u[i] == U' ' || u[i] == U'\t' || u[i] == U'\r' || u[i] == U'\n')) i++;
        size_t b = i;
        while (i < u.size() && u[i] != U' ' && u[i] != U'\t' && u[i] != U'\r' && u[i] != U'\n') i++;
        if (i > b) { if (!out.empty()) out += ' '; out += vpw64_romanize_word(u.substr(b, i - b)); }
    }
    return out;
}

// Makes a wrestler's full and short names from the game's Japanese name text:
// the surname and given name are recognised and written given name first,
// with the surname as the short name.
static void vpw64_romanize_name(const Bytes& raw_bytes, std::string& full_out, std::string& short_out) {
    std::u32string raw = vpw64_decode_euc(raw_bytes);
    auto is_ws = [](char32_t c) { return c == U' ' || c == U'\t' || c == U'\r' || c == U'\n'; };
    while (!raw.empty() && is_ws(raw.front())) raw.erase(raw.begin());
    while (!raw.empty() && is_ws(raw.back())) raw.pop_back();
    // Match <surname> + given -> Given Surname, short = Surname
    if (!raw.empty() && raw[0] == U'<') {
        size_t gt = raw.find(U'>', 1);
        if (gt != std::u32string::npos && gt > 1 && gt + 1 < raw.size() && raw[gt + 1] == U' ') {
            size_t p = gt + 1;
            while (p < raw.size() && raw[p] == U' ') p++;
            bool ok = p < raw.size();
            for (size_t k = p; ok && k < raw.size(); k++)
                if (raw[k] == U'<' || raw[k] == U'>' || raw[k] == U'{' || raw[k] == U'}') ok = false;
            if (ok) {
                std::string sur = vpw64_join_words(raw.substr(1, gt - 1));
                std::string giv = vpw64_join_words(raw.substr(p));
                full_out = giv + " " + sur;
                short_out = sur;
                return;
            }
        }
    }
    std::u32string spaced;
    for (size_t i = 0; i < raw.size(); i++) {
        if (raw[i] == U'<' && !spaced.empty() && !is_ws(spaced.back()) && spaced.back() != U'<') spaced.push_back(U' ');
        spaced.push_back(raw[i]);
    }
    std::u32string fu, su;
    for (size_t i = 0; i < spaced.size(); i++) {
        if (spaced[i] == U'{') {
            size_t e = spaced.find(U'}', i + 1);
            if (e != std::u32string::npos) { su += spaced.substr(i + 1, e - i - 1); i = e; continue; }
        }
        if (spaced[i] == U'<') {
            size_t e = spaced.find(U'>', i + 1);
            if (e != std::u32string::npos) {
                std::u32string inner = spaced.substr(i + 1, e - i - 1);
                fu += inner; su += inner; i = e; continue;
            }
        }
        if (spaced[i] != U'<' && spaced[i] != U'>') fu.push_back(spaced[i]);
    }
    full_out = vpw64_join_words(fu);
    short_out = vpw64_join_words(su);
    if (short_out.empty()) short_out = full_out;
}

// Reads Virtual Pro Wrestling 64's roster from its ROM, with each wrestler's
// group taken from the select screen's lists and his display name from the
// aliases file where it has one.
std::vector<WtRecord> vpw64_roster(const Bytes& rom, const fs::path& aliases_json) {
    if (rom.size() < VPW64_MAIN_END) fail("Virtual Pro Wrestling 64's ROM is shorter than its main segment");
    auto at = [](uint32_t a) -> size_t {
        if (a < VPW64_MAIN_RAM || a - VPW64_MAIN_RAM >= VPW64_MAIN_END - VPW64_MAIN_ROM)
            fail("0x%08X is outside Virtual Pro Wrestling 64's main segment", a);
        return VPW64_MAIN_ROM + (a - VPW64_MAIN_RAM);
    };
    auto r32 = [&](uint32_t a) { return be32(rom, at(a)); };
    auto r16 = [&](uint32_t a) { return (uint32_t)be16(rom, at(a)); };
    double scales[VPW64_N_SCALES];
    for (int i = 0; i < VPW64_N_SCALES; i++) { uint32_t v = r32(VPW64_SCALES + 4 * i); float f; std::memcpy(&f, &v, 4); scales[i] = f; }
    // Select-screen federations (0-8) where each record is first listed in 0x80048C9C
    std::map<std::pair<int, int>, int> feds;
    std::set<uint32_t> seen_rec;
    for (int i = 0; i < 9; i++) {
        uint32_t lst = r32(VPW64_GROUP_TABLE + 16 * i), cnt = r32(VPW64_GROUP_TABLE + 16 * i + 4);
        for (uint32_t k = 0; k < cnt; k++) {
            uint32_t rec = r32(lst + 4 * k);
            if (!seen_rec.insert(rec).second) continue;
            size_t o = at(rec);
            feds[{ (int)rom[o + 2], (int)rom[o + 3] }] = i;
        }
    }
    Bytes ab = read_file(aliases_json);
    const ojson aliases = ojson::parse(std::string(ab.begin(), ab.end()))["names"];
    ojson bio_ovr = ojson::object();
    {
        Bytes cb;
        if (read_file_if(aliases_json.parent_path() / "costumes.json", cb)) {
            ojson cj = ojson::parse(std::string(cb.begin(), cb.end()));
            if (cj.contains("bio") && cj["bio"].is_object()) bio_ovr = std::move(cj["bio"]);
        }
    }
    auto ascii_digits = [](const Bytes& b) {
        std::u32string u = vpw64_decode_euc(b);
        std::string s;
        for (char32_t c : u) if (c < 0x80) s += (char)c;
        size_t p = 0; while (p < s.size() && (s[p] == ' ' || s[p] == '\t')) p++;
        return s.substr(p);
    };
    std::vector<WtRecord> out;
    std::set<std::string> seen;
    for (const Aki97Record& r : aki97_roster(rom, VPW64_GAME)) {
        WtRecord e;
        e.number = r.number; e.rc = r.code; e.group = r.group; e.row = r.row;
        e.code = (uint32_t)(r.group << 8 | r.row);
        auto fi = feds.find({ r.group, r.row });
        e.fed = fi != feds.end() ? fi->second : 0;
        const std::string ck = strf("0x%03X", e.code);
        if (aliases.contains(ck)) {
            e.name = aliases[ck][0].get<std::string>();
            e.short_name = aliases[ck][1].get<std::string>();
        } else {
            vpw64_romanize_name(r.name, e.name, e.short_name);
        }
        std::string ht = ascii_digits(r.height), wt = ascii_digits(r.weight);
        size_t p = 0; long long a1;
        bool has_h = digits(ht, p, a1);
        if (bio_ovr.contains(ck) && bio_ovr[ck].contains("height_cm")) {
            a1 = bio_ovr[ck]["height_cm"].get<long long>();
            has_h = true;
        }
        if (has_h) {
            long long hv = (a1 * 100 + 127) / 254 - 60;
            if (0 <= hv && hv <= 255) e.height = (int)hv;
        }
        p = 0;
        bool has_w = digits(wt, p, a1);
        if (bio_ovr.contains(ck) && bio_ovr[ck].contains("weight_kg")) {
            a1 = bio_ovr[ck]["weight_kg"].get<long long>();
            has_w = true;
        }
        if (has_w) {
            long long wv = (a1 * 220462 + 50000) / 100000 - 100;
            if (wv >= 0) e.weight = (int)wv;
        }
        const uint32_t hw = r16(r32(VPW64_HWORD_TABLE + 4 * r.group) + 2 * (r.row - 1));
        e.costumes.push_back(hw);
        e.scale_class = (int)((hw & 0x7000) >> 12);
        if (e.scale_class < VPW64_N_SCALES) e.scale = py_round(scales[e.scale_class], 4);
        e.woman = (hw & 0x7F) == VPW64_WOMAN_BODY;
        e.cls = (r.cls == 2 || r.cls == 6) ? 6 : 5;
        e.sid = rev_slug(e.name) + "_vpw64";
        if (seen.count(e.sid)) e.sid = rev_slug(vpw64_group_name(e.fed)) + "_" + e.sid;
        seen.insert(e.sid);
        out.push_back(std::move(e));
    }
    return out;
}

// The No Mercy body type for a Virtual Pro Wrestling 64 wrestler, chosen the
// same way as for World Tour.
static std::pair<int, std::string> vpw64_body_type(const WtRecord& e) {
    std::optional<int> lbs; if (e.weight) lbs = *e.weight + 100;
    if (e.woman) return { WT_NM_WOMAN, strf("Virtual Pro Wrestling 64's body 0x2A (0x%03X): a woman -- No Mercy's women's type", e.code) };
    if (e.cls == 6) {
        if (lbs && *lbs >= 180) return { 1, strf("Virtual Pro Wrestling 64's light class, %d lbs: Skinny 2", *lbs) };
        return { 0, std::string("Virtual Pro Wrestling 64's light class") + (lbs ? strf(", %d lbs", *lbs) : std::string()) + ": Skinny 1" };
    }
    if (!lbs) return { 3, "Virtual Pro Wrestling 64's heavyweight class, no weight on his record: Medium 2 (the standard build)" };
    static const int STEPS[][2] = { { 230, 2 }, { 265, 3 }, { 275, 4 } };
    for (auto& s : STEPS) if (*lbs < s[0]) return { s[1], strf("Virtual Pro Wrestling 64's heavyweight class, %d lbs: %s", *lbs, nm_name(s[1]).c_str()) };
    return { 5, strf("Virtual Pro Wrestling 64's heavyweight class, %d lbs: Thick 2", *lbs) };
}

// Decides where a Virtual Pro Wrestling 64 wrestler's entrance theme comes
// from, as wt_theme_plan does for World Tour.
WtThemePlan vpw64_theme_plan(const WtRecord& e, Roms& R, const ojson& T, const std::vector<std::pair<std::string, uint32_t>>* rev,
                             const std::vector<std::string>& have) {
    WtThemePlan p;
    if (!have.empty()) {
        std::vector<std::string> h = have; std::sort(h.begin(), h.end());
        p.kind = "own"; p.text = "his own theme kept (";
        for (size_t i = 0; i < h.size(); i++) p.text += (i ? ", " : "") + h[i];
        p.text += ")";
        return p;
    }
    if (R.rom("revenge")) {
        std::string want = T["revenge_same"].contains(e.sid) ? T["revenge_same"][e.sid].get<std::string>() : e.name;
        if (want.empty()) want = e.name;
        const std::string key = wt_match_key(want);
        if (rev)
            for (auto& [n, code] : *rev) {
                if (wt_match_key(n) != key) continue;
                if (auto rx = R.rom("revenge_redux")) {
                    bool port = false;
                    for (auto& pr : redux_ports()) if (norm_name(pr.name) == norm_name(n)) port = true;
                    std::optional<int> song = port ? redux_song_of(*rx, n) : redux_song_for(*rx, code);
                    if (song) {
                        p.kind = "redux"; p.song = *song;
                        p.text = strf("Revenge Redux's song 0x%02X: the theme his WCW/nWo Revenge folder gets with the Redux patch (he is "
                                      "Revenge's %s, its model code 0x%03X)", *song, n.c_str(), code);
                        return p;
                    }
                }
                p.kind = "revenge"; p.song = 0x214;
                p.text = strf("Revenge's song 0x214: the theme his WCW/nWo Revenge folder gets (he is Revenge's %s, its model code 0x%03X)",
                              n.c_str(), code);
                return p;
            }
        const ojson& g = T["revenge_song_by_group"][std::to_string(e.fed)];
        p.kind = "revenge"; p.song = (int)std::stoul(g["song"].get<std::string>(), nullptr, 16);
        p.text = strf("Revenge's song 0x%03X: Virtual Pro Wrestling 64's %s (no Revenge man of his) -- themes.json",
                      p.song, g["group"].get<std::string>().c_str());
        return p;
    }
    const ojson& lr = T["last_resort"];
    auto nm = R.rom("nomercy");
    p.record = lr["no_mercy_record_name"].get<std::string>(); p.costume = lr["costume"].get<int>();
    auto [o, slot] = nm_record_by_name(*nm, *R.files("nomercy"), p.record, p.costume);
    p.kind = "nomercy"; p.song = sx16(be16(*nm, 0x800F50D0u - 0x800D9960u + 0x00057310u + 12 * (uint32_t)slot));
    p.text = strf("No Mercy's song %d, the song alone (his entrance lights his own music slot's): the one its record %s (ordinal %d, "
                  "music slot %d) plays -- there is no WCW/nWo Revenge ROM", p.song, p.record.c_str(), o, slot);
    return p;
}

// Builds a Virtual Pro Wrestling 64 wrestler's wrestler.json.
ojson vpw64_wrestler_json(const WtRecord& e, Roms& R, const std::string& theme_text, const std::string* moveset) {
    const Bytes& nm = *R.rom("nomercy");
    const RomFiles& nmf = *R.files("nomercy");
    auto [body, why] = vpw64_body_type(e);
    const bool woman = body == WT_NM_WOMAN;
    const int ref = woman ? WT_NM_WOMAN_LOOKS : (e.weight ? *e.weight : 0) >= 200 ? 4 : 1;
    const int size = nm_size_for_scale(*e.scale);
    ojson w = ojson::object();
    w["about"] = strf(VPW64_ABOUT, e.name.c_str(), e.code);
    w["id"] = strf("0x%04X", VPW64_ID0 + (uint32_t)e.rc - 1);
    w["string_id"] = e.sid;
    w["name"] = rev_upper(e.name, 20); w["short_name"] = rev_upper(e.short_name, 10);
    w["nick"] = nullptr;
    if (woman) { w["height"] = WT_NM_WOMAN_HEIGHT; w["weight"] = WT_NM_WOMAN_WEIGHT; }
    else { if (e.height) w["height"] = *e.height; if (e.weight) w["weight"] = *e.weight; }
    w["based_on"] = strf("0x%04X", nm_main16(nm, nm_main32(nm, NM_ROSTER_TABLE + 16 * (uint32_t)ref)));
    ojson s = ojson::object();
    s["game"] = VPW64_SOURCE; s["handler"] = "vpw64"; s["record"] = e.number; s["group"] = vpw64_group_name(e.fed);
    s["code"] = strf("0x%03X", e.code); s["class"] = e.cls;
    ojson cs = ojson::array();
    for (uint32_t c : e.costumes) cs.push_back(strf("0x%04X", c));
    s["costumes"] = cs;
    ojson b = ojson::object();
    b["scale_class"] = e.scale_class; b["scale"] = *e.scale;
    const int belt = nm_belt(body);
    b["nm_body_type"] = body; b["nm_name"] = nm_name(body); b["why"] = why; b["nm_belt"] = belt; b["nm_hand_class"] = nm_hand_class(belt);
    b["nm_height_scale"] = e.height ? ojson(nm_scale(*e.height)) : ojson(nullptr);
    b["nm_size"] = size; b["nm_size_scale"] = scale_of_size(size);
    s["body"] = b;
    if (woman) {
        s["looks_from"] = strf("No Mercy's ordinal %d (a woman: type 15)", WT_NM_WOMAN_LOOKS);
        std::string h = e.height ? strf("%d'%d\"", 5 + *e.height / 12, *e.height % 12) : std::string("no height");
        s["height_from"] = strf(VPW64_HW_WOMAN_WHY, h.c_str(), e.weight ? *e.weight + 100 : 0, WT_NM_WOMAN_HEIGHT, WT_NM_WOMAN_WEIGHT);
    }
    s["model"] = "Virtual Pro Wrestling 64's own model build (its 0x8000DF3C), run from the ROM: tools/romimport/wtmodels.py";
    s["photo"] = PHOTO_HOW;
    s["theme"] = theme_text;
    s["music"] = VPW64_MUSIC_WHY;
    if (moveset) s["moves"] = VPW64_MOVES_WHY;
    w["source"] = s;
    ojson looks = ojson::array();
    const Bytes& app = nmf(1);
    for (uint32_t c = 0; c < 4; c++) {
        uint32_t a = nm_main16(nm, nm_main32(nm, NM_ROSTER_TABLE + 16 * (uint32_t)ref + 4 * c) + 0xE);
        if ((size_t)(a + 1) * 0x26 > app.size()) fail("No Mercy's appearance file has no entry %u", a);
        std::vector<int> l = base_looks_one(app.data() + (size_t)a * 0x26);
        l[0] = body;
        looks.push_back(l);
    }
    w["looks"] = looks;
    w["size"] = size;
    if (moveset) w["moveset"] = *moveset;
    w["model"] = "model/model.json";
    w["music"] = WT_MUSIC_SLOT;
    w["class"] = woman ? "woman" : "wrestler";
    w["class_from"] = woman ? "Virtual Pro Wrestling 64's body 0x2A (model code 0x610): its woman" : "Virtual Pro Wrestling 64's male wrestlers";
    return w;
}

// Writes a folder for each Virtual Pro Wrestling 64 wrestler (or only the
// named ones): models, photo, looks, moves and theme. Stops with a message if
// the ROM isn't there.
WtFoldersResult vpw64_folders(Roms& R, const RevImportData& D, const fs::path& out, const std::vector<std::string>& only,
                              const WtMovesResult* moves) {
    auto rom = R.rom(VPW64_GAME);
    if (!rom) fail("the Virtual Pro Wrestling 64 ROM isn't there");
    if (!R.rom("nomercy")) fail("the No Mercy ROM isn't there");
    const RomFiles& F = *R.files(VPW64_GAME);
    const RomFiles& nm = *R.files("nomercy");
    Bytes img = vpw64_match_image(*rom);
    WtFoldersResult res;
    const ojson T = ojson::parse([&] { Bytes b = read_file(D.handler_dir / "themes.json"); return std::string(b.begin(), b.end()); }());
    std::map<std::pair<uint32_t, uint32_t>, Vpw64Costume> cost_ovr;
    {
        Bytes cb;
        if (read_file_if(D.handler_dir / "costumes.json", cb)) {
            ojson cj = ojson::parse(std::string(cb.begin(), cb.end()));
            if (cj.contains("costumes") && cj["costumes"].is_object()) {
                for (auto it = cj["costumes"].begin(); it != cj["costumes"].end(); ++it) {
                    const uint32_t code = (uint32_t)std::stoul(it.key(), nullptr, 0);
                    for (auto ci = it.value().begin(); ci != it.value().end(); ++ci) {
                        const uint32_t c = (uint32_t)std::stoul(ci.key(), nullptr, 10);
                        const auto& arr = ci.value();
                        cost_ovr[{ code, c }] = Vpw64Costume{
                            arr[0].get<uint32_t>(), arr[1].get<uint32_t>(),
                            { (uint8_t)arr[2].get<int>(), (uint8_t)arr[3].get<int>(), (uint8_t)arr[4].get<int>() }
                        };
                    }
                }
            }
        }
    }
    std::vector<std::pair<std::string, uint32_t>> rev;
    if (R.rom("revenge")) rev = wt_revenge_names(R, D.ri);
    std::map<std::pair<std::string, int>, std::pair<Bytes, Bytes>> made_themes;
    for (const WtRecord& e : vpw64_roster(*rom, D.handler_dir / "aliases.json")) {
        if (!only.empty() && std::find(only.begin(), only.end(), e.sid) == only.end()) continue;
        std::map<int, RevPart> caps[4];
        const std::map<int, RevPart>* got[4];
        for (uint32_t c = 0; c < 4; c++) {
            auto oi = cost_ovr.find({ e.code, c });
            const Vpw64Costume* ovr = (oi != cost_ovr.end()) ? &oi->second : nullptr;
            std::map<int, RevPart> all = wt_capture(vpw64_load(img, F, e.code, c, ovr), VPW64_PARTS);
            for (auto& [k, p] : all) if (k >= 1 && k <= 20) caps[c][k] = p;
            for (auto [foot, sole] : { std::pair<int, int>{ 8, 21 }, std::pair<int, int>{ 15, 22 } }) {
                auto fi = all.find(foot), si = all.find(sole);
                if (fi == all.end() || si == all.end()) continue;
                const RevPart &f = fi->second, &s = si->second;
                if (!f.tex || !f.pal || !s.tex || !s.pal) fail("%s costume %u: a foot or sole with no picture", e.sid.c_str(), c);
                MergedPart mp = merge_rigid_part(F(f.mesh), *f.tex, *f.pal, F(s.mesh), *s.tex, *s.pal);
                RevPart m{ f.mesh, mp.tex, mp.pal };
                m.mesh_bytes = std::move(mp.mesh);
                caps[c][foot] = std::move(m);
            }
            got[c] = &caps[c];
        }
        std::vector<std::string> rep;
        RevModel M = rev_build_model(R, D, e.sid, got, e.woman, rep, &F);
        Bytes photo = photo_from_pool(M.descs[0], M.pool, nm);
        fs::path d = out / e.sid;
        fs::create_directories(d);
        write_new_file(d / "photo.bin", photo);
        model_write(d, M.descs, M.pool);
        std::vector<std::string> have;
        for (auto& f : fs::directory_iterator(d)) {
            std::string n = f.path().filename().string(), l = n;
            for (auto& ch : l) ch = (char)std::tolower((unsigned char)ch);
            if (l.rfind("theme.", 0) == 0) have.push_back(n);
        }
        WtThemePlan tp = vpw64_theme_plan(e, R, T, R.rom("revenge") ? &rev : nullptr, have);
        if (tp.kind != "own") {
            auto key = std::make_pair(tp.kind, tp.song);
            auto it = made_themes.find(key);
            if (it == made_themes.end()) {
                Bytes bin, meta;
                if (tp.kind == "revenge") { ThemeFiles t = revenge_theme_files(*R.rom("revenge"), tp.song); bin = t.bin; meta = t.meta; }
                else if (tp.kind == "redux") { ThemeFiles t = redux_theme_files(*R.rom("revenge_redux"), tp.song); bin = t.bin; meta = t.meta; }
                else { FolderTheme t = nm_record_song_theme(R, tp.record, tp.costume); bin = t.bin; meta = t.meta; }
                it = made_themes.emplace(key, std::make_pair(bin, meta)).first;
            }
            write_new_file(d / "theme.bin", it->second.first);
            write_new_file(d / "theme.meta", it->second.second);
        }
        const WtManMoves* mv = nullptr;
        if (moves) for (auto& [sid, m] : moves->men) if (sid == e.sid) mv = &m;
        if (moves && !mv) fail("Virtual Pro Wrestling 64's %s: no moves made for him", e.sid.c_str());
        if (mv) write_new_file(d / "moves.json", mv->moves_json);
        write_new_file(d / "wrestler.json", py_dumps(vpw64_wrestler_json(e, R, tp.text, mv ? &mv->moveset : nullptr), PyDump{ 1 }));
        res.made.push_back(e.sid);
        std::string line = e.sid + ":";
        for (auto& r : rep) line += " " + r;
        res.log.push_back(line);
    }
    return res;
}

}  // namespace ri
