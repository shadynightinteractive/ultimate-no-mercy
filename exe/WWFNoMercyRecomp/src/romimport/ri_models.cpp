// ri_models.cpp (phase3, 2026-11-19): the source games' models by their own code (ri_models.h) -- wmmodels.py and
// revmodels.py, step for step.
#include "ri_models.h"
#include "ri_mips.h"
#include "json/json.hpp"
#include <map>

namespace ri {

using json = nlohmann::ordered_json;    // (the files' own key order, as Python's json.load keeps it)

// Reads a JSON file.
static json load_json(const fs::path& p) {
    Bytes b = read_file(p);
    return json::parse(std::string(b.begin(), b.end()));
}
// Builds the named RAM image from its load map.
static Bytes map_image(Roms& R, const RiData& D, const std::string& name) {
    Bytes t = read_file(D.dir / "loadmaps" / (name + ".json"));
    return image_from_map(std::string(t.begin(), t.end()), R);
}

// ---- WrestleMania 2000 (wmmodels.py) --------------------------------------------------------------------------------
static const uint32_t ROSTER = 0x800411B0;        // roster place -> record pointer (76)
static const uint32_t COSTUMES = 0x80090320;      // 4 x 66-byte costume record a place; packed looks at +45 (21 bytes)
static const uint32_t RECORDS = 0x80294A10;       // the 188-byte records (the table *0x8004138C; the capture's heap block)
static const uint32_t PART_LIST = 0x800B0FC0, PART_STRUCT = 0x8008DC30, PART_COSTUME = 0x8009E8F0;
static const uint32_t POOL = 0x80700000;

// The emulator with WrestleMania 2000's hooks: a bump heap for its malloc, its file info / read answered from the ROM's
// files (unpacked), free and two other calls that only return.
struct WmEmu : Emu {
    uint32_t heap;
    WmEmu(const Bytes& img, const RomFiles& F, uint32_t heap0) : Emu(img), heap(heap0) {
        hooks[0x80000898] = [this](Emu& e) { uint32_t n = (e.r[4] + 15) & ~15u; e.r[2] = heap; heap += n; return true; };
        hooks[0x800009A0] = [](Emu&) { return true; };
        hooks[0x80003DD4] = [&F](Emu& e) { e.w32(e.r[4] + 8, (uint32_t)F(e.r[5] & 0xFFFF).size()); e.r[2] = e.r[4]; return true; };
        hooks[0x80003E98] = [&F](Emu& e) {
            const Bytes& d = F(e.r[5] & 0xFFFF); e.w32(e.r[4] + 8, (uint32_t)d.size()); e.wbytes(e.r[6], d); e.r[2] = e.r[4]; return true;
        };
        auto ret0 = [](Emu& e) { e.r[2] = 0; return true; };
        hooks[0x8002A250] = ret0; hooks[0x8002A2C0] = ret0;
    }
    Bytes image() const { return Bytes(mem(), mem() + SIZE); }
};

// Step 1: the Select image with the game's roster built (its move tables 0x800F6180, then the roster builder 0x8000ADA4).
static std::unique_ptr<WmEmu> select_built(Roms& R, const RiData& D, const std::string& game, const std::string& sel_map) {
    auto S = std::make_unique<WmEmu>(map_image(R, D, sel_map), *R.files(game), 0x80600000);
    S->call(0x800F6180, {}, {}, 0x807FF000, 50'000'000);
    S->w32(0x8004138C, RECORDS); S->wbytes(RECORDS, Bytes(76 * 188, 0));
    S->call(0x8000ADA4, {}, {}, 0x807FF000, 300'000'000);
    return S;
}

// Step 2: his 244-byte participant struct, by the game's 0x8000B048 on the built Select image (its RAM from 6 MB on put
// back after, as the Python does -- the heap pointer is not, so the calls' order matters and is kept).
static Bytes participant(WmEmu& S, uint32_t gid, uint32_t c) {
    Bytes snap(S.mem() + 0x600000, S.mem() + 0x800000);
    S.wbytes(0x807A0000, Bytes(244, 0));
    S.call(0x8000B048, { gid, c, 0x807A0000 }, {}, 0x807FF000, 20'000'000);
    Bytes p = S.rbytes(0x807A0000, 244);
    memcpy(S.mem() + 0x600000, snap.data(), snap.size());
    return p;
}

// Step 3's base: the match image + the costume records' packed looks + an empty object pool at our scratch block.
static Bytes match_base(Roms& R, const RiData& D, const WmEmu& S, const std::string& match_map) {
    Bytes m = map_image(R, D, match_map);
    for (int i = 0; i < 76 * 4; i++) {
        uint32_t a = (COSTUMES & 0x7FFFFF) + 66 * i + 45;
        memcpy(&m[a], S.mem() + a, 21);
    }
    put_be32(&m[0x55C10], POOL);                    // the object pool (0x800018FC)
    put_be16(&m[0x56580], 0); put_be16(&m[0x56582], 0);   // (its count; the registered list's count)
    return m;
}

// The ID of each of the 76 roster entries, read through the roster's pointers
// in a RAM image.
static std::map<int, uint32_t> ids_of(const Bytes& img) {
    std::map<int, uint32_t> out;
    for (int k = 0; k < 76; k++) out[k] = be16(&img[(be32(&img[(ROSTER + 4 * k) & 0x7FFFFF]) + 4) & 0x7FFFFF]);
    return out;
}

struct Man { uint32_t gid, c; };
// Step 3: the per-slot loader 0x800144C0(slot, ID, costume), one slot after another -> the match RAM.
static Bytes load_match(const Bytes& base, const RomFiles& F, const std::vector<Man>& men, const std::vector<Bytes>& parts, int swap = -1) {
    Bytes m = base;
    if (swap >= 0) {                                 // (wmcap.py: man k's record pointer in place 29, and 29's in k's)
        uint32_t a = (ROSTER & 0x7FFFFF) + 4 * swap, b = (ROSTER & 0x7FFFFF) + 4 * 29;
        for (int i = 0; i < 4; i++) std::swap(m[a + i], m[b + i]);
    }
    uint16_t lst[40]; for (auto& x : lst) x = 0xFF;
    for (size_t i = 0; i < men.size(); i++) {
        lst[i] = (uint16_t)men[i].gid;
        memcpy(&m[(PART_STRUCT & 0x7FFFFF) + 244 * i], parts[i].data(), 244);
        m[(PART_COSTUME & 0x7FFFFF) + i] = (uint8_t)men[i].c;
    }
    for (int i = 0; i < 40; i++) put_be16(&m[(PART_LIST & 0x7FFFFF) + 2 * i], lst[i]);
    WmEmu E(m, F, 0x80600000);
    for (size_t s = 0; s < men.size(); s++) E.call(0x800144C0, { (uint32_t)s, men[s].gid, men[s].c }, {}, 0x807FF000, 200'000'000);
    return E.image();
}

// Runs WrestleMania 2000's own model loading in the emulator for the wanted
// set of wrestlers and hands each resulting RAM image to "out". The order
// matters, since the select screen's heap carries over from one load to the
// next.
void wm_models(Roms& R, const RiData& D, const std::string& want,
               const std::function<void(const std::string&, const Bytes&)>& out) {
    // (the order is wmmodels.py's full run -- the Select's heap carries from one participant call to the next)
    if (want == "wmport" || want == "rig" || want == "all") {
        if (!R.rom("wm2000")) fail("the WrestleMania 2000 ROM isn't there");
        const RomFiles& F = *R.files("wm2000");
        auto S = select_built(R, D, "wm2000", "wm_sel1");
        Bytes base = match_base(R, D, *S, "wm_match");
        auto ids = ids_of(base);
        for (int k : { 29, 41 })
            for (uint32_t c = 0; c < 4; c++) {
                Bytes p = participant(*S, 0x406, c);
                Bytes m = load_match(base, F, { { 0x406, c } }, { p }, k);
                if (want == "wmport" || want == "all") out(strf("wmport/cap/k%d_c%u/ram.bin", k, c), m);
            }
        if (want == "rig" || want == "all") {
            json idx = load_json(D.dir / "frozen" / "wm2000_rig_index.json");
            std::map<std::string, std::map<int, std::pair<int, int>>> files;     // file -> slot -> (k, c)
            for (auto it = idx.begin(); it != idx.end(); ++it) {
                std::string key = it.key();
                size_t colon = key.find(':');
                int k = std::stoi(key.substr(0, colon)), c = std::stoi(key.substr(colon + 1));
                files[it.value()[0].get<std::string>()][it.value()[1].get<int>()] = { k, c };
            }
            for (auto& [fn, slots] : files) {           // (sorted by file name, slots in order: as rig_plan)
                std::vector<Man> men; std::vector<Bytes> parts;
                for (auto& [slot, kc] : slots) men.push_back({ ids[kc.first], (uint32_t)kc.second });
                for (auto& mm : men) parts.push_back(participant(*S, mm.gid, mm.c));
                out("handlers_rig/wm2000/cap/" + fn, load_match(base, F, men, parts));
            }
        }
    }
    if (want == "baddblood" || want == "all") {
        // Badd Blood (a WrestleMania 2000 mod, the same code at every address used): Vader, Select ID 0x204 in slot 0
        if (!R.rom("baddblood")) fail("the Badd Blood ROM isn't there");
        const RomFiles& Fb = *R.files("baddblood");
        auto Sb = select_built(R, D, "baddblood", "bb_vsel");
        Bytes bbase = match_base(R, D, *Sb, "bb_match");
        for (uint32_t c = 0; c < 4; c++) {
            Bytes p = participant(*Sb, 0x204, c);
            out(strf("handlers_rig/imports2/cap/vader_c%u_ram.bin", c), load_match(bbase, Fb, { { 0x204, c } }, { p }));
        }
    }
}

// ---- WCW/nWo Revenge (revmodels.py) ---------------------------------------------------------------------------------
Bytes rev_match_image(Roms& R, const RiData& D) {
    Bytes m = map_image(R, D, "rev_bm");
    rev_boot_extra(m);                                              // the costume table the boot builds
    put_be32(&m[0x46858], 0x80700000); put_be16(&m[0x47060], 0);   // the object pool: our scratch block, empty
    return m;
}

// Runs Revenge's function that finds a wrestler's costume entry and returns
// the 42 bytes it points to.
Bytes rev_entry(const Bytes& img, uint32_t code, uint32_t costume) {
    Emu E(img);
    return E.rbytes(E.call(0x8002B7E0, { code, costume }), 42);
}

// Per slot, as in a match: the slot's two display-list arenas (0x80007A74), the model 0x8000CFD4(slot, code, attire, mask;
// the costume's colour rows on the stack), the picture step 0x8000C1B8(slot, 0) and (slot, 1). Hooks: file info 0x800035B4 /
// read 0x80003684 from the ROM's files, a bump heap for malloc 0x80000854, free 0x80000958 nothing; the part loader
// 0x8000498C logged (not handled: it runs).
RevLoad rev_load(const Bytes& img, const RomFiles& F, const std::vector<RevMan>& men) {
    Emu E(img);
    uint32_t heap = 0x80600000;
    RevLoad out;
    E.hooks[0x80000854] = [&heap](Emu& x) { uint32_t n = (x.r[4] + 15) & ~15u; x.r[2] = heap; heap += n; return true; };
    E.hooks[0x80000958] = [](Emu&) { return true; };
    E.hooks[0x800035B4] = [&F](Emu& x) { x.w32(x.r[4] + 8, (uint32_t)F(x.r[5] & 0xFFFF).size()); x.r[2] = x.r[4]; return true; };
    E.hooks[0x80003684] = [&F](Emu& x) {
        const Bytes& d = F(x.r[5] & 0xFFFF); x.w32(x.r[4] + 8, (uint32_t)d.size()); x.wbytes(x.r[6], d); x.r[2] = x.r[4]; return true;
    };
    E.hooks[0x8000498C] = [&out](Emu& x) { out.calls.push_back({ x.r[4], x.r[5], x.r[6] }); return false; };
    for (size_t slot = 0; slot < men.size(); slot++) {
        const RevMan& m = men[slot];
        Bytes e = rev_entry(img, m.code, m.costume);
        E.call(0x80007A74, { 0x8007C3D0 + 16 * (uint32_t)slot, 0x2BC, 0x4B0 });
        E.call(0x8000CFD4, { (uint32_t)slot, m.code, m.attire, m.mask },
               { (uint32_t)sx8(e[38]), (uint32_t)sx8(e[39]), (uint32_t)sx8(e[40]) }, 0x807FF000, 30'000'000);
        for (uint32_t half = 0; half < 2; half++) E.call(0x8000C1B8, { (uint32_t)slot, half }, {}, 0x807FF000, 30'000'000);
    }
    out.ram.assign(E.mem(), E.mem() + Emu::SIZE);
    return out;
}

// Runs Revenge's model loading for each of the ported wrestlers and hands
// each load to "out". Stops with a message if the Revenge ROM isn't there.
void rev_port_models(Roms& R, const RiData& D, const std::function<void(const std::string&, const RevLoad&)>& out) {
    if (!R.rom("revenge")) fail("the Revenge ROM isn't there");
    const RomFiles& F = *R.files("revenge");
    Bytes img = rev_match_image(R, D);
    json J = load_json(D.dir / "frozen" / "revenge_caps.json");
    for (auto it = J["tags"].begin(); it != J["tags"].end(); ++it) {
        std::vector<RevMan> men;
        for (auto& s : it.value()["slots"]) men.push_back({ s[0].get<uint32_t>(), s[1].get<uint32_t>(), s[2].get<uint32_t>(), s[3].get<uint32_t>() });
        out(it.value()["dir"].get<std::string>() + "/" + it.key() + "_ram.bin", rev_load(img, F, men));
    }
}

// ---- WCW vs. nWo: World Tour (worldtour, 2026-12-01): wtmodels.py, line for line ---------------------------------------------
namespace {
constexpr uint32_t WT_MAIN_ROM = 0x1000, WT_MAIN_RAM = 0x80000400, WT_MAIN_END = 0x39490;
constexpr uint32_t WT_POOL_BASE = 0x80041058, WT_POOL_COUNT = 0x80041860, WT_SCRATCH = 0x80700000, WT_HEAP0 = 0x80600000;
constexpr uint32_t WT_MALLOC = 0x800007F4, WT_FREE = 0x800008FC, WT_FILE_INFO = 0x80004D24, WT_FILE_READ = 0x80004DDC;
constexpr uint32_t WT_MESH_LOAD = 0x80005D20, WT_PICTURE_LOAD = 0x80006478, WT_BUILD = 0x8000C854, WT_COSTUMES = 0x8000B950;
// libultra's long-long helpers in World Tour (ll.c, llcvt.c, in their source order)
const std::vector<std::pair<std::string, uint32_t>> WT_LL = {
    { "__ull_div", 0x800134E8 }, { "__ll_lshift", 0x80013524 }, { "__ll_rem", 0x80013550 }, { "__ll_div", 0x8001358C },
    { "__ll_mul", 0x800135E8 }, { "__ll_rshift", 0x80013714 }, { "__ll_to_d", 0x800138B4 }, { "__ll_to_f", 0x800138CC },
    { "__ull_to_d", 0x800138E4 }, { "__ull_to_f", 0x80013918 },
};
}  // namespace

// A RAM image for World Tour holding its main segment, with the memory pool
// set up as the loader expects.
Bytes wt_match_image(const Bytes& rom) {
    if (rom.size() < WT_MAIN_END) fail("World Tour's ROM is shorter than its main segment");
    Bytes m(Emu::SIZE, 0);
    memcpy(m.data() + (WT_MAIN_RAM & 0x7FFFFF), rom.data() + WT_MAIN_ROM, WT_MAIN_END - WT_MAIN_ROM);
    put_be32(m.data() + (WT_POOL_BASE & 0x7FFFFF), WT_SCRATCH);
    put_be16(m.data() + (WT_POOL_COUNT & 0x7FFFFF), 0);
    return m;
}

// Runs World Tour's model loading for a wrestler and costume in the emulator.
// Memory allocation and file reads are replaced by hooks, and every mesh and
// picture the loader asks for is recorded.
WtLoad wt_load(const Bytes& img, const RomFiles& F, uint32_t code, uint32_t costume, const int colours[3]) {
    Emu E(img);
    uint32_t heap = WT_HEAP0;
    WtLoad out;
    add_ll_hooks(E, WT_LL);
    E.hooks[WT_MALLOC] = [&heap](Emu& x) { uint32_t n = (x.r[4] + 15) & ~15u; x.r[2] = heap; heap += n; return true; };
    E.hooks[WT_FREE] = [](Emu&) { return true; };
    E.hooks[WT_FILE_INFO] = [&F](Emu& x) {
        uint32_t a = x.r[4];
        x.w32(a, 0); x.w32(a + 4, 0); x.w32(a + 8, (uint32_t)F(x.r[5] & 0xFFFF).size()); x.w32(a + 12, 0); x.r[2] = a; return true;
    };
    E.hooks[WT_FILE_READ] = [&F](Emu& x) { x.wbytes(x.r[6], F(x.r[5] & 0xFFFF)); x.r[2] = x.r[6]; return true; };
    E.hooks[WT_MESH_LOAD] = [&out](Emu& x) { out.calls.push_back({ true, x.r[4], x.r[5] & 0xFFFF, 0 }); return false; };
    E.hooks[WT_PICTURE_LOAD] = [&out](Emu& x) { out.calls.push_back({ false, x.r[4], x.r[5] & 0xFFFF, x.r[6] & 0xFFFF }); return false; };
    std::vector<uint32_t> st;
    for (int i = 0; i < 3; i++) st.push_back(colours ? (uint32_t)colours[i] : 0);
    E.call(WT_BUILD, { 0, code, costume, 0 }, st, 0x807FF000, 30'000'000);
    out.ram.assign(E.mem(), E.mem() + Emu::SIZE);
    return out;
}

// The recorded load calls as text, one per line, for comparing with the
// reference.
std::string wt_calls_text(const std::vector<WtCall>& calls) {
    std::string s;
    for (const auto& c : calls)
        s += c.mesh ? strf("mesh %X %X\n", c.part, c.a) : strf("picture %X %X %X\n", c.part, c.a, c.b);
    return s;
}

// How many costumes a World Tour wrestler has, by the game's own function.
uint32_t wt_costumes(const Bytes& img, uint32_t code) {
    Emu E(img);
    return E.call(WT_COSTUMES, { code });
}

// ---- Virtual Pro Wrestling 64 (Japan, NVPJ): wtmodels.py vpw64_match_image / vpw64_load -------------------------------------
namespace {
constexpr uint32_t VPW64_MAIN_ROM = 0x1000, VPW64_MAIN_RAM = 0x80000400, VPW64_MAIN_END = 0x4AD00;
constexpr uint32_t VPW64_POOL_BASE = 0x800528C8, VPW64_POOL_COUNT = 0x800530D0, VPW64_SCRATCH = 0x80700000;
constexpr uint32_t VPW64_INIT_HEAP0 = 0x80500000, VPW64_HEAP0 = 0x80600000;
constexpr uint32_t VPW64_MALLOC = 0x800007F4, VPW64_FREE = 0x80000904, VPW64_FILE_INFO = 0x80004E44, VPW64_FILE_READ = 0x80004F24;
constexpr uint32_t VPW64_MESH_LOAD = 0x80005E90, VPW64_PICTURE_LOAD = 0x80006D64, VPW64_BUILD = 0x8000DF3C;
constexpr uint32_t VPW64_COSTUME_INIT = 0x8002A46C, VPW64_COSTUME_ENTRY = 0x8002A500;
const std::vector<std::pair<std::string, uint32_t>> VPW64_LL = {
    { "__ull_rshift", 0x80013B10 }, { "__ull_rem", 0x80013B3C }, { "__ull_div", 0x80013B78 }, { "__ll_lshift", 0x80013BB4 },
    { "__ll_rem", 0x80013BE0 }, { "__ll_div", 0x80013C1C }, { "__ll_mul", 0x80013C78 }, { "__ll_rshift", 0x80013DA4 },
    { "__ll_to_d", 0x80013F44 }, { "__ll_to_f", 0x80013F5C }, { "__ull_to_d", 0x80013F74 }, { "__ull_to_f", 0x80013FA8 },
};
}  // namespace

// A RAM image for Virtual Pro Wrestling 64 with its main segment loaded and
// its start-up tables initialised by the game's own code.
Bytes vpw64_match_image(const Bytes& rom) {
    if (rom.size() < VPW64_MAIN_END) fail("Virtual Pro Wrestling 64's ROM is shorter than its main segment");
    Bytes m(Emu::SIZE, 0);
    memcpy(m.data() + (VPW64_MAIN_RAM & 0x7FFFFF), rom.data() + VPW64_MAIN_ROM, VPW64_MAIN_END - VPW64_MAIN_ROM);
    put_be32(m.data() + (VPW64_POOL_BASE & 0x7FFFFF), VPW64_SCRATCH);
    put_be16(m.data() + (VPW64_POOL_COUNT & 0x7FFFFF), 0);
    Emu E(m);
    uint32_t heap = VPW64_INIT_HEAP0;
    add_ll_hooks(E, VPW64_LL);
    E.hooks[VPW64_MALLOC] = [&heap](Emu& x) { uint32_t n = (x.r[4] + 15) & ~15u; x.r[2] = heap; heap += n; return true; };
    E.hooks[VPW64_FREE] = [](Emu&) { return true; };
    E.call(VPW64_COSTUME_INIT, {}, {}, 0x807FF000, 10'000'000);
    return Bytes(E.mem(), E.mem() + Emu::SIZE);
}

// Runs Virtual Pro Wrestling 64's model loading for a wrestler and costume
// (or an overriding costume description) and records every mesh and picture
// asked for.
WtLoad vpw64_load(const Bytes& img, const RomFiles& F, uint32_t code, uint32_t costume, const Vpw64Costume* ovr) {
    uint32_t mask = 0, attire = 0;
    std::vector<uint32_t> st;
    if (ovr) {
        attire = ovr->attire;
        mask = ovr->mask;
        st = { (uint32_t)sx8(ovr->col[0]), (uint32_t)sx8(ovr->col[1]), (uint32_t)sx8(ovr->col[2]) };
    } else {
        uint32_t ea = 0;
        {
            Emu E0(img);
            add_ll_hooks(E0, VPW64_LL);
            ea = E0.call(VPW64_COSTUME_ENTRY, { code, costume }) & 0x7FFFFF;
        }
        mask = img[ea + 0x32];
        attire = img[ea + 0x33];
        st = { (uint32_t)sx8(img[ea + 0x34]), (uint32_t)sx8(img[ea + 0x35]), (uint32_t)sx8(img[ea + 0x36]) };
    }
    Emu E(img);
    uint32_t heap = VPW64_HEAP0;
    WtLoad out;
    add_ll_hooks(E, VPW64_LL);
    E.hooks[VPW64_MALLOC] = [&heap](Emu& x) { uint32_t n = (x.r[4] + 15) & ~15u; x.r[2] = heap; heap += n; return true; };
    E.hooks[VPW64_FREE] = [](Emu&) { return true; };
    E.hooks[VPW64_FILE_INFO] = [&F](Emu& x) {
        uint32_t a = x.r[4];
        x.w32(a, 0); x.w32(a + 4, 0); x.w32(a + 8, (uint32_t)F(x.r[5] & 0xFFFF).size()); x.w32(a + 12, 0); x.r[2] = a; return true;
    };
    E.hooks[VPW64_FILE_READ] = [&F](Emu& x) { x.wbytes(x.r[6], F(x.r[5] & 0xFFFF)); x.r[2] = x.r[6]; return true; };
    E.hooks[VPW64_MESH_LOAD] = [&out](Emu& x) { out.calls.push_back({ true, x.r[4], x.r[5] & 0xFFFF, 0 }); return false; };
    E.hooks[VPW64_PICTURE_LOAD] = [&out](Emu& x) { out.calls.push_back({ false, x.r[4], x.r[5] & 0xFFFF, x.r[6] & 0xFFFF }); return false; };
    E.call(VPW64_BUILD, { 0, code, attire, mask }, st, 0x807FF000, 30'000'000);
    out.ram.assign(E.mem(), E.mem() + Emu::SIZE);
    return out;
}

// ---- Virtual Pro Wrestling 2 (Japan, NA2J): vpw2models.py twin --------------------------------------------------------------
namespace {
constexpr uint32_t VPW2_MAIN_ROM = 0x1000, VPW2_MAIN_END = 0x4BF40, VPW2_MAIN_RAM = 0x80000400;
constexpr uint32_t VPW2_OVL0_ROM = 0x4BF40, VPW2_OVL0_END = 0x71A90, VPW2_OVL0_RAM = 0x800E6AF0;
constexpr uint32_t VPW2_MALLOC = 0x80000898, VPW2_FREE = 0x80000A00;
constexpr uint32_t VPW2_FILE_INFO = 0x80003DC4, VPW2_FILE_READ = 0x80003E88;
constexpr uint32_t VPW2_RET0_A = 0x8002B020, VPW2_RET0_B = 0x8002B090;
constexpr uint32_t VPW2_MOVE_TABLES_INIT = 0x800FDD2C, VPW2_ROSTER_BUILD = 0x8000B3E4;
constexpr uint32_t VPW2_PARTICIPANT = 0x8000B748, VPW2_SLOT_LOADER = 0x80014730;
constexpr uint32_t VPW2_PART_LIST = 0x800B5CC0, VPW2_PART_STRUCT = 0x800980D0, VPW2_PART_COSTUME = 0x800A3FA0;
constexpr uint32_t VPW2_PART_SIZE = 0x131;
constexpr uint32_t VPW2_POOL_BASE = 0x800559F0, VPW2_POOL_COUNT = 0x80056360, VPW2_POOL_SCRATCH = 0x80700000;
constexpr uint32_t VPW2_INIT_HEAP0 = 0x80600000, VPW2_LOAD_HEAP0 = 0x80680000;

struct Vpw2Emu : Emu {
    uint32_t heap;
    Vpw2Emu(const Bytes& img, const RomFiles& F, uint32_t heap0, const Bytes* f6b_ovr = nullptr) : Emu(img), heap(heap0) {
        hooks[VPW2_MALLOC] = [this](Emu& e) { uint32_t n = (e.r[4] + 15) & ~15u; e.r[2] = heap; heap += n; return true; };
        hooks[VPW2_FREE] = [](Emu&) { return true; };
        hooks[VPW2_FILE_INFO] = [&F, f6b_ovr](Emu& e) {
            const uint32_t fid = e.r[5] & 0xFFFF;
            const Bytes* d = (fid == 0x6B && f6b_ovr) ? f6b_ovr : F.get(fid);
            e.w32(e.r[4] + 8, d ? (uint32_t)d->size() : 0u);
            e.r[2] = e.r[4]; return true;
        };
        hooks[VPW2_FILE_READ] = [&F, f6b_ovr](Emu& e) {
            const uint32_t fid = e.r[5] & 0xFFFF;
            const Bytes& d = (fid == 0x6B && f6b_ovr) ? *f6b_ovr : F(fid);
            e.w32(e.r[4] + 8, (uint32_t)d.size()); e.wbytes(e.r[6], d); e.r[2] = e.r[4]; return true;
        };
        auto ret0 = [](Emu& e) { e.r[2] = 0; return true; };
        hooks[VPW2_RET0_A] = ret0; hooks[VPW2_RET0_B] = ret0;
    }
    Bytes image() const { return Bytes(mem(), mem() + SIZE); }
};
}  // namespace

// A RAM image for Virtual Pro Wrestling 2 with its main segment and first
// overlay loaded.
Bytes vpw2_base_image(const Bytes& rom) {
    if (rom.size() < VPW2_OVL0_END) fail("Virtual Pro Wrestling 2's ROM is shorter than its main + overlay 0 segments");
    Bytes m(Emu::SIZE, 0);
    memcpy(m.data() + (VPW2_MAIN_RAM & 0x7FFFFF), rom.data() + VPW2_MAIN_ROM, VPW2_MAIN_END - VPW2_MAIN_ROM);
    memcpy(m.data() + (VPW2_OVL0_RAM & 0x7FFFFF), rom.data() + VPW2_OVL0_ROM, VPW2_OVL0_END - VPW2_OVL0_ROM);
    return m;
}

// Virtual Pro Wrestling 2's RAM after its own code has initialised the move
// tables and built the roster.
Bytes vpw2_select_built(const Bytes& rom, const RomFiles& F, const Bytes* f6b_ovr) {
    Vpw2Emu E(vpw2_base_image(rom), F, VPW2_INIT_HEAP0, f6b_ovr);
    E.call(VPW2_MOVE_TABLES_INIT, {}, {}, 0x807FF000, 50'000'000);
    E.w32(0x8003FD8C, 0x80500000);
    E.w32(0x8003FD90, 0x80520000);
    E.call(VPW2_ROSTER_BUILD, {}, {}, 0x807FF000, 300'000'000);
    return E.image();
}

// Runs Virtual Pro Wrestling 2's model loading for a wrestler and costume,
// starting from the built select image, and returns the resulting RAM.
Bytes vpw2_load(const Bytes& sel_img, const RomFiles& F, uint32_t gid, uint32_t costume, const Bytes* f6b_ovr) {
    Bytes part;
    {
        Vpw2Emu E0(sel_img, F, VPW2_LOAD_HEAP0, f6b_ovr);
        E0.wbytes(0x807A0000, Bytes(VPW2_PART_SIZE, 0));
        E0.call(VPW2_PARTICIPANT, { gid, costume, 0x807A0000 }, {}, 0x807FF000, 20'000'000);
        part = E0.rbytes(0x807A0000, VPW2_PART_SIZE);
    }
    Bytes m = sel_img;
    put_be32(&m[VPW2_POOL_BASE & 0x7FFFFF], VPW2_POOL_SCRATCH);
    put_be16(&m[VPW2_POOL_COUNT & 0x7FFFFF], 0);
    put_be16(&m[(VPW2_POOL_COUNT + 2) & 0x7FFFFF], 0);
    for (int i = 0; i < 40; i++) put_be16(&m[(VPW2_PART_LIST & 0x7FFFFF) + 2 * i], i == 0 ? (uint16_t)gid : 0xFF);
    memcpy(&m[VPW2_PART_STRUCT & 0x7FFFFF], part.data(), VPW2_PART_SIZE);
    m[VPW2_PART_COSTUME & 0x7FFFFF] = (uint8_t)costume;
    Vpw2Emu E(m, F, VPW2_LOAD_HEAP0, f6b_ovr);
    E.call(VPW2_SLOT_LOADER, { 0, gid, costume }, {}, 0x807FF000, 200'000'000);
    return E.image();
}

}  // namespace ri
