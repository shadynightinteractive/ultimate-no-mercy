// ri_vpw2import.cpp (2026-12-03): Virtual Pro Wrestling 2 (Japan, NA2J, 98 wrestlers) wrestler folders -- see ri_vpw2import.h.
// C++ twin of tools\handlers\handlers\vpw2\game.py.
#include "ri_vpw2import.h"
#include "ri_akimodel.h"
#include "ri_capture.h"
#include "ri_models.h"
#include "ri_redux.h"
#include "ri_themes.h"
#include "ri_wmmedia.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <set>

namespace ri {

namespace {

constexpr uint32_t VPW2_MAIN_ROM = 0x1000, VPW2_MAIN_END = 0x4BF40, VPW2_MAIN_RAM = 0x80000400;
constexpr uint32_t VPW2_ROSTER = 0x8003FAB0;
constexpr uint32_t VPW2_HAND_KINDS = 0x8004067C;
constexpr uint32_t VPW2_SCALE0 = 0x800704D8, VPW2_SCALE_STRIDE = 0xC0;
constexpr uint32_t VPW2_APP_FILE = 0x6B;
constexpr size_t VPW2_APP_STRIDE = 49;
constexpr uint32_t VPW2_ID0 = 0x061C;
constexpr int SKEL_WM_HANDS = 0x262, NM_PAL_SIZE = 0x200;
constexpr int VPW2_MUSIC_SLOT = 64;
constexpr uint32_t NM_MAIN_VRAM = 0x80000400, NM_MAIN_ROM = 0x1000, NM_ROSTER_TABLE = 0x80047124;

// The name of one of Virtual Pro Wrestling 2's roster groups, or an empty
// string.
const char* vpw2_group_name(int g) {
    static const char* const N[] = {
        "All Japan", "All Japan Foreigners", "New Japan", "nWo Japan",
        "New Japan Juniors", "FMW", "Michinoku Pro", "RINGS",
        "BattlARTS", "Pancrase", "PRIDE", "Legends"
    };
    return (g >= 0 && g < 12) ? N[g] : "";
}

// The name of a body type number.
const char* vpw2_body_name(int bt) {
    switch (bt) {
        case 0: return "Skinny 1";
        case 1: return "Skinny 2";
        case 2: return "Medium 1";
        case 3: return "Medium 2";
        case 4: return "Thick 1";
        case 5: return "Thick 2";
        case 6: return "Fat 1";
        case 7: return "Fat 2";
        case 9: return "Giant";
        default: return "?";
    }
}

// The No Mercy body type for a costume of a Virtual Pro Wrestling 2 wrestler,
// with a sentence saying how it was chosen: the game's Giant (8) becomes No
// Mercy's Giant (9), 0..7 carry over, and anything else becomes Medium 2.
std::pair<int, std::string> vpw2_body_type(const Vpw2Record& e, int c) {
    int bt = e.body_types[c];
    if (bt == 8) return { 9, "Virtual Pro Wrestling 2's Giant body type (8): No Mercy's Giant (type 9, heavy hand class)" };
    if (bt >= 0 && bt <= 7) return { bt, strf("Virtual Pro Wrestling 2's body type (%d: No Mercy's %s)", bt, vpw2_body_name(bt)) };
    return { 3, strf("Virtual Pro Wrestling 2's body type (%d): No Mercy's Medium 2", bt) };
}

// The hand kind for a body type from the game's table; kinds of 3 and above
// count as 0.
uint8_t hand_kind_for(const uint8_t* kinds, int bt) {
    uint8_t hk = (bt >= 0 && bt < 0x20) ? kinds[bt] : 1;
    return hk >= 3 ? 0 : hk;
}

// Same body/belt tables as ri_wtimport.cpp / ri_wmimport.cpp (nm_scale / nm_size_for_scale / scale_of_size / base_looks_one in ri_revimport.h)
const int NM_BELT[] = { 0, 0, 1, 1, 2, 2, 3, 4, 1, 5, 1, 0, 2, 6, 6, 7, 7, 8, 9, 9, 9, 10, 1, 1 };
const int NM_HAND_CLASS[] = { 0, 1, 1, 2, 3, 2, 4, 4, 4, 4, 4 };

// Reads a big-endian 32-bit value from No Mercy's main segment by game
// address.
uint32_t nm_main32(const Bytes& nm, uint32_t a) { return be32(nm, a - NM_MAIN_VRAM + NM_MAIN_ROM); }
// Reads a big-endian 16-bit value from No Mercy's main segment by game
// address.
uint16_t nm_main16(const Bytes& nm, uint32_t a) { return be16(nm, a - NM_MAIN_VRAM + NM_MAIN_ROM); }

// The average skin colour of a model's head parts, if they have any
// skin-coloured pixels.
std::optional<std::array<double, 3>> head_tone(const Bytes& d, const Pool& pool) {
    double acc[3] = { 0, 0, 0 }; long n = 0;
    for (int k : { 4, 5 }) {
        uint32_t t = be16(d, 8 * k + 2), q = be16(d, 8 * k + 4);
        if (!(t && pool.ours(t) && pool.ours(q))) continue;
        const Bytes& pal = pool.get(q);
        std::vector<std::array<int, 3>> cs;
        for (size_t i = 0; i + 1 < pal.size(); i += 2) cs.push_back(rgb5551(be16(pal, i)));
        for (int i : tex_pixels(pool.get(t)))
            if (i < (int)cs.size() && wm_skin(cs[i][0], cs[i][1], cs[i][2])) {
                for (int j = 0; j < 3; j++) acc[j] += cs[i][j];
                n++;
            }
    }
    if (!n) return std::nullopt;
    return std::array<double, 3>{ acc[0] / n, acc[1] / n, acc[2] / n };
}

// A stock skin colour for a tone number, used when the model itself gives
// none.
std::array<double, 3> fallback_skin(int tone) {
    switch (tone) {
        case 1: return { 216.0, 160.0, 120.0 };
        case 2: return { 184.0, 128.0, 88.0 };
        case 3: return { 128.0, 80.0, 56.0 };
        default: return { 224.0, 176.0, 144.0 };
    }
}

// A wrestler's model scale as the game holds it in memory for a slot.
double vpw2_scale_of(const Bytes& ram, int slot) {
    float s[3];
    for (int i = 0; i < 3; i++) {
        uint32_t v = be32(ram, (VPW2_SCALE0 + VPW2_SCALE_STRIDE * slot + 0x14 * i) & 0x7FFFFF);
        std::memcpy(&s[i], &v, 4);
    }
    double mx = std::max({ (double)s[0], (double)s[1], (double)s[2] });
    double mn = std::min({ (double)s[0], (double)s[1], (double)s[2] });
    if (!(mx - mn < 1e-6 && 0.85 < s[0] && s[0] < 1.25)) fail("vpw2: non-uniform scale at slot %d", slot);
    return (double)s[0];
}

struct Vpw2Model { std::vector<Bytes> descs; Pool pool; };

// Builds a Virtual Pro Wrestling 2 wrestler's costume models in No Mercy's
// form from the captured loads: descriptions converted, hands given the right
// kit and skin tone.
Vpw2Model vpw2_build_model(const Bytes& rom, const RomFiles& F, const RomFiles& nm,
                           const std::vector<WmCapture>& caps, const Vpw2Record& e) {
    Vpw2Model M;
    const uint8_t* kinds = rom.data() + VPW2_MAIN_ROM + (VPW2_HAND_KINDS - VPW2_MAIN_RAM);
    for (int c = 0; c < 4; c++) {
        const WmCapture& cap = caps[c];
        int p21_slot = -1;
        Bytes nmd = vpw2_nm_descriptor(cap.desc, &p21_slot);
        for (int o = 8; o < 0xB0; o += 8) std::memset(&nmd[o], 0, 6);
        for (int o = 0xC8; o < 0xE0; o += 8) std::memset(&nmd[o], 0, 6);
        for (const WmPart& p : cap.parts) {
            int o = p.k <= 20 ? p.at : (p.k == 21 ? 0xC8 + 8 * p21_slot : 0xC8 + 8 * (p.k - 22));
            uint32_t m = M.pool.one(F(p.mesh)), t = 0, q = 0;
            if (p.tex && !p.tex->empty()) {
                if (!p.pal) fail("%s costume %d part %d: a picture with no palette", e.sid.c_str(), c, p.k);
                std::tie(t, q) = M.pool.pair(*p.tex, *p.pal);
            }
            put_be16(&nmd[o], m); put_be16(&nmd[o + 2], t); put_be16(&nmd[o + 4], q);
        }
        nmd[SKEL_WM_HANDS] = hand_kind_for(kinds, e.body_types[c]);
        M.descs.push_back(std::move(nmd));
    }
    Skins skins;
    std::vector<Bytes> out(4);
    std::vector<int> later;
    for (int c = 0; c < 4; c++) {
        try { out[c] = nm_hands(M.descs[c], M.pool, nm, skins, e.sid, man_kit(), false, e.gloves[c] != 0); }
        catch (const NoSkin&) { later.push_back(c); }
    }
    if (!later.empty() && !skins.tone.count(e.sid)) {
        std::optional<std::array<double, 3>> tone;
        for (int c = 0; c < 4 && !tone; c++) tone = head_tone(M.descs[c], M.pool);
        skins.tone[e.sid] = tone ? *tone : fallback_skin(e.skin_tones[0]);
    }
    for (int c : later) out[c] = nm_hands(M.descs[c], M.pool, nm, skins, e.sid, man_kit(), false, e.gloves[c] != 0);
    M.descs = fit_wrists(out, M.pool, nm);
    std::set<uint32_t> pals;
    for (const Bytes& d : M.descs)
        for (int kk = 1; kk < 28; kk++) {
            uint32_t q = be16(d, part_offset(kk) + 4);
            if (M.pool.ours(q)) pals.insert(q);
        }
    for (uint32_t q : pals) {
        Bytes& b = M.pool.data[q - POOL0];
        if (b.size() < (size_t)NM_PAL_SIZE) b.resize(NM_PAL_SIZE, 0);
    }
    return M;
}

const char* const VPW2_ABOUT =
    "%s from Virtual Pro Wrestling 2, made from the player's ROM: the model as Virtual Pro Wrestling 2's own code builds "
    "it (its game ID 0x%04X), the name, size and record from the ROM, the photo rendered from the model, the theme by the "
    "importer's rule (\"source\".\"theme\"). Edit freely: wrestler.override.json keeps a player's changes.";
const char* const VPW2_MUSIC_WHY =
    "music slot 64, every import's: its plain entrance lights; his theme files play over its song (Virtual Pro Wrestling "
    "2 themes use the importer's 4-tier rule)";
const char* const VPW2_MOVES_WHY =
    "his moves (\"moveset\" and moves.json): his own Virtual Pro Wrestling 2 moves, made from the ROM by the importer's "
    "rules -- tools/romimport/vpw2moves.py; moves.json's \"about\" says slot by slot where each comes from";

// The game's costume file with the corrections from a costumes JSON applied;
// unchanged if there is no such JSON.
Bytes vpw2_patched_f6b(const Bytes& rom, const RomFiles& F, const fs::path& costumes_json) {
    Bytes f6b = F(VPW2_APP_FILE);
    Bytes cb;
    if (!read_file_if(costumes_json, cb)) return f6b;
    const ojson cj = ojson::parse(std::string(cb.begin(), cb.end()));
    if (!cj.contains("costumes") || !cj["costumes"].is_object()) return f6b;
    const ojson& cost = cj["costumes"];
    auto at = [](uint32_t a) -> size_t {
        if (a < VPW2_MAIN_RAM || a - VPW2_MAIN_RAM >= VPW2_MAIN_END - VPW2_MAIN_ROM)
            fail("0x%08X is outside Virtual Pro Wrestling 2's main segment", a);
        return VPW2_MAIN_ROM + (a - VPW2_MAIN_RAM);
    };
    for (int k = 1; k <= 98; k++) {
        uint32_t ptr = be32(rom, at(VPW2_ROSTER + 4 * k));
        size_t o = at(ptr);
        uint32_t gid = be16(rom, o);
        int app_idx = be16(rom, o + 0x0E);
        const std::string gk = strf("0x%04X", gid);
        if (!cost.contains(gk) || !cost[gk].is_object()) continue;
        for (auto ci = cost[gk].begin(); ci != cost[gk].end(); ++ci) {
            int c = std::stoi(ci.key());
            if (c < 0 || c >= 4 || !ci.value().is_object()) continue;
            size_t base = (size_t)(app_idx + c) * VPW2_APP_STRIDE;
            for (auto fi = ci.value().begin(); fi != ci.value().end(); ++fi) {
                int off = std::stoi(fi.key());
                if (off >= 0 && off < (int)VPW2_APP_STRIDE && base + (size_t)off < f6b.size())
                    f6b[base + (size_t)off] = (uint8_t)fi.value().get<int>();
            }
        }
    }
    return f6b;
}

}  // namespace

// Reads Virtual Pro Wrestling 2's roster from its ROM: each wrestler's record
// with names, group, body types and costumes, with display names taken from
// the aliases file where it has them.
std::vector<Vpw2Record> vpw2_roster(const Bytes& rom, const RomFiles& F, const fs::path& aliases_json) {
    if (rom.size() < VPW2_MAIN_END) fail("Virtual Pro Wrestling 2's ROM is shorter than its main segment");
    auto at = [](uint32_t a) -> size_t {
        if (a < VPW2_MAIN_RAM || a - VPW2_MAIN_RAM >= VPW2_MAIN_END - VPW2_MAIN_ROM)
            fail("0x%08X is outside Virtual Pro Wrestling 2's main segment", a);
        return VPW2_MAIN_ROM + (a - VPW2_MAIN_RAM);
    };
    const fs::path cost_path = aliases_json.parent_path() / "costumes.json";
    const Bytes f6b = vpw2_patched_f6b(rom, F, cost_path);
    ojson bio_ovr = ojson::object();
    {
        Bytes cb;
        if (read_file_if(cost_path, cb)) {
            ojson cj = ojson::parse(std::string(cb.begin(), cb.end()));
            if (cj.contains("bio") && cj["bio"].is_object()) bio_ovr = std::move(cj["bio"]);
        }
    }
    Bytes ab = read_file(aliases_json);
    const ojson aliases = ojson::parse(std::string(ab.begin(), ab.end()))["names"];
    std::vector<Vpw2Record> out;
    std::set<std::string> seen;
    for (int k = 1; k <= 98; k++) {
        uint32_t ptr = be32(rom, at(VPW2_ROSTER + 4 * k));
        size_t o = at(ptr);
        Vpw2Record e;
        e.k = k;
        e.gid = be16(rom, o);
        e.ordinal = be16(rom, o + 2);
        e.music_slot = rom[o + 4];
        e.call_id = rom[o + 5];
        e.height_cm = 150 + rom[o + 6];
        e.weight_kg = 65 + rom[o + 7];
        e.moves_file = be16(rom, o + 0x0A);
        e.abilities_file = be16(rom, o + 0x0C);
        e.app_idx = be16(rom, o + 0x0E);
        e.name_idx = be16(rom, o + 0x10);
        e.group = (int)(e.gid >> 8);
        const std::string gk = strf("0x%04X", e.gid);
        if (bio_ovr.contains(gk)) {
            if (bio_ovr[gk].contains("height_cm")) e.height_cm = bio_ovr[gk]["height_cm"].get<int>();
            if (bio_ovr[gk].contains("weight_kg")) e.weight_kg = bio_ovr[gk]["weight_kg"].get<int>();
        }
        if (!aliases.contains(gk)) fail("vpw2/aliases.json missing entry for %s (k=%d)", gk.c_str(), k);
        e.name = aliases[gk][0].get<std::string>();
        e.short_name = aliases[gk][1].get<std::string>();
        long long hv = ((long long)e.height_cm * 100 + 127) / 254 - 60;
        long long wv = ((long long)e.weight_kg * 220462 + 50000) / 100000 - 100;
        if (0 <= hv && hv <= 255) e.height = (int)hv;
        if (wv >= 0) e.weight = (int)wv;
        for (int c = 0; c < 4; c++) {
            size_t ao = (size_t)(e.app_idx + c) * VPW2_APP_STRIDE;
            if (ao + 13 > f6b.size()) fail("vpw2: appearance entry %d out of range", e.app_idx + c);
            e.body_types[c] = f6b[ao];
            e.skin_tones[c] = f6b[ao + 1];
            e.gloves[c] = f6b[ao + 12];
        }
        e.sid = rev_slug(e.name) + "_vpw2";
        if (seen.count(e.sid)) e.sid = rev_slug(vpw2_group_name(e.group)) + "_" + e.sid;
        seen.insert(e.sid);
        out.push_back(std::move(e));
    }
    return out;
}

// Decides where a wrestler's entrance theme comes from: a theme the themes
// table assigns him, taken from a ROM that is present, or none, with the
// reason in words.
WtThemePlan vpw2_theme_plan(const Vpw2Record& e, Roms& R, const ojson& T,
                            const std::vector<std::pair<std::string, uint32_t>>* rev,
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
        p.text = strf("Revenge's song 0x%03X: Virtual Pro Wrestling 2's %s (no Revenge man of his) -- themes.json",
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

// Builds a wrestler's wrestler.json: names, group, size, looks, theme and
// moveset references.
ojson vpw2_wrestler_json(const Vpw2Record& e, Roms& R, const double scales[4],
                         const std::string& theme_text, const std::string* moveset) {
    const Bytes& nm = *R.rom("nomercy");
    const RomFiles& nmf = *R.files("nomercy");
    int bodies[4]; std::string why;
    for (int c = 0; c < 4; c++) {
        auto [bt, w] = vpw2_body_type(e, c);
        bodies[c] = bt;
        if (c == 0) why = w;
    }
    const int body = bodies[0];
    const int ref = (e.weight ? *e.weight : 0) >= 200 ? 4 : 1;
    const int size = nm_size_for_scale(scales[0]);
    ojson w = ojson::object();
    w["about"] = strf(VPW2_ABOUT, e.name.c_str(), e.gid);
    w["id"] = strf("0x%04X", VPW2_ID0 + (uint32_t)(e.k - 1));
    w["string_id"] = e.sid;
    w["name"] = rev_upper(e.name, 20);
    w["short_name"] = rev_upper(e.short_name, 10);
    w["nick"] = nullptr;
    if (e.height) w["height"] = *e.height;
    if (e.weight) w["weight"] = *e.weight;
    w["based_on"] = strf("0x%04X", nm_main16(nm, nm_main32(nm, NM_ROSTER_TABLE + 16 * (uint32_t)ref)));
    ojson s = ojson::object();
    s["game"] = "Virtual Pro Wrestling 2";
    s["handler"] = "vpw2";
    s["roster_index"] = e.k;
    s["game_id"] = strf("0x%04X", e.gid);
    s["group"] = vpw2_group_name(e.group);
    s["moves_file"] = strf("0x%X", e.moves_file);
    s["abilities_file"] = strf("0x%X", e.abilities_file);
    ojson b = ojson::object();
    b["vpw2_body_types"] = ojson::array({ e.body_types[0], e.body_types[1], e.body_types[2], e.body_types[3] });
    b["scale"] = ojson::array({ py_round(scales[0], 5), py_round(scales[1], 5), py_round(scales[2], 5), py_round(scales[3], 5) });
    const int belt = NM_BELT[body];
    b["nm_body_type"] = body;
    b["nm_name"] = vpw2_body_name(body);
    b["why"] = why;
    b["nm_belt"] = belt;
    b["nm_hand_class"] = NM_HAND_CLASS[belt];
    b["nm_height_scale"] = e.height ? ojson(nm_scale(*e.height)) : ojson(nullptr);
    b["nm_size"] = size;
    b["nm_size_scale"] = scale_of_size(size);
    s["body"] = b;
    s["model"] = "Virtual Pro Wrestling 2's own model build (its 0x80014730), run from the ROM: tools/romimport/vpw2models.py";
    s["photo"] = PHOTO_HOW;
    s["theme"] = theme_text;
    s["music"] = VPW2_MUSIC_WHY;
    if (moveset) s["moves"] = VPW2_MOVES_WHY;
    w["source"] = s;
    ojson looks = ojson::array();
    const Bytes& app = nmf(1);
    for (uint32_t c = 0; c < 4; c++) {
        uint32_t a = nm_main16(nm, nm_main32(nm, NM_ROSTER_TABLE + 16 * (uint32_t)ref + 4 * c) + 0xE);
        if ((size_t)(a + 1) * 0x26 > app.size()) fail("No Mercy's appearance file has no entry %u", a);
        std::vector<int> l = base_looks_one(app.data() + (size_t)a * 0x26);
        l[0] = bodies[c];
        looks.push_back(l);
    }
    w["looks"] = looks;
    w["size"] = size;
    if (moveset) w["moveset"] = *moveset;
    w["model"] = "model/model.json";
    w["music"] = VPW2_MUSIC_SLOT;
    w["class"] = "wrestler";
    w["class_from"] = "Virtual Pro Wrestling 2's 98 wrestlers";
    return w;
}

// Writes a folder for each Virtual Pro Wrestling 2 wrestler (or only the
// named ones): models, photo, looks, moves and theme. Stops with a message if
// the ROM isn't there.
WtFoldersResult vpw2_folders(Roms& R, const RevImportData& D, const fs::path& out,
                             const std::vector<std::string>& only, const WtMovesResult* moves) {
    auto rom = R.rom("vpw2");
    if (!rom) fail("the Virtual Pro Wrestling 2 ROM isn't there");
    if (!R.rom("nomercy")) fail("the No Mercy ROM isn't there");
    const RomFiles& F = *R.files("vpw2");
    const RomFiles& nm = *R.files("nomercy");
    const Bytes f6b = vpw2_patched_f6b(*rom, F, D.handler_dir / "costumes.json");
    Bytes sel = vpw2_select_built(*rom, F, &f6b);
    WtFoldersResult res;
    const ojson T = ojson::parse([&] { Bytes b = read_file(D.handler_dir / "themes.json"); return std::string(b.begin(), b.end()); }());
    std::vector<std::pair<std::string, uint32_t>> rev;
    if (R.rom("revenge")) rev = wt_revenge_names(R, D.ri);
    std::map<std::pair<std::string, int>, std::pair<Bytes, Bytes>> made_themes;
    for (const Vpw2Record& e : vpw2_roster(*rom, F, D.handler_dir / "aliases.json")) {
        if (!only.empty() && std::find(only.begin(), only.end(), e.sid) == only.end()) continue;
        std::vector<WmCapture> caps;
        double scales[4] = {};
        for (uint32_t c = 0; c < 4; c++) {
            Bytes ram = vpw2_load(sel, F, e.gid, c, &f6b);
            caps.push_back(vpw2_capture(ram, 0));
            scales[c] = vpw2_scale_of(ram, 0);
        }
        Vpw2Model M = vpw2_build_model(*rom, F, nm, caps, e);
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
        WtThemePlan tp = vpw2_theme_plan(e, R, T, R.rom("revenge") ? &rev : nullptr, have);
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
        if (moves) for (const auto& [sid, m] : moves->men) if (sid == e.sid) { mv = &m; break; }
        if (mv) write_new_file(d / "moves.json", mv->moves_json);
        PyDump h; h.indent = 1; h.ensure_ascii = true;
        write_new_file(d / "wrestler.json", py_dumps(vpw2_wrestler_json(e, R, scales, tp.text, mv ? &mv->moveset : nullptr), h));
        res.made.push_back(e.sid);
    }
    return res;
}

}  // namespace ri
