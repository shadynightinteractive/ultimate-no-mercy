// ri_build.cpp (phase3, 2026-11-19): the ROM importer's first-start step (ri_build.h).
#include "ri_build.h"
#include "ri_movelib.h"
#include "ri_place.h"
#include "ri_redux.h"
#include "ri_wmimport.h"
#include "ri_wmmoves.h"
#include "ri_revimport.h"
#include "ri_revmoves.h"
#include "ri_imports2.h"
#include "ri_goldust.h"
#include "ri_wmport.h"
#include "ri_ports.h"
#include "ri_content.h"
#include "ri_photos.h"
#include "ri_hdrfill.h"
#include "ri_images.h"
#include "ri_builtins.h"
#include "ri_wtimport.h"
#include "ri_vpw2import.h"
#include "ri_wtmoves.h"
#include <map>
#include <memory>
#include <set>
#include <optional>
#include <algorithm>
#include <chrono>
#include <ctime>

namespace ri {

using json = nlohmann::json;

// Which source ROMs are present, as a set of bits.
uint32_t sources_present(Roms& R) {
    uint32_t s = 0;
    if (R.rom("revenge")) s |= SRC_REVENGE;
    if (R.rom("wm2000")) s |= SRC_WM2000;
    if (R.rom("nmplus_v3")) s |= SRC_NMPLUS;
    if (R.rom("revenge_redux")) s |= SRC_REDUX;
    if (R.rom("worldtour")) s |= SRC_WORLDTOUR;          // (worldtour: the importer's own bit, never the mod's -- ri_build.h)
    if (R.rom("vpw64")) s |= SRC_VPW64;                  // (vpw64: the importer's own bit, never the mod's -- ri_build.h)
    if (R.rom("vpw2")) s |= SRC_VPW2;                    // (vpw2: the importer's own bit, never the mod's -- ri_build.h)
    return s;
}

// (startup 2026-11-19) the names people know the sources by, for the start-up status window
const char* game_title(const std::string& game) {
    if (game == "nomercy") return "WWF No Mercy (Rev 1)";
    if (game == "nomercy10") return "WWF No Mercy (v1.0)";
    if (game == "nmplus_v3") return "No Mercy Plus V3 (v1.0 + its patch)";
    if (game == "revenge") return "WCW/nWo Revenge";
    if (game == "wm2000") return "WWF WrestleMania 2000";
    if (game == "baddblood") return "WWF WarZone - Badd Blood";
    if (game == "revenge_redux") return "WCW/nWo Revenge Redux patch";
    if (game == "worldtour") return "WCW vs. nWo: World Tour";
    if (game == "vpw64") return "Virtual Pro Wrestling 64";
    if (game == "vpw2") return "Virtual Pro Wrestling 2";
    return "another game";
}
// What a content pack is, in words, for the start-up status window.
static const char* pack_title(const std::string& file) {
    if (file == "movelib_revenge.bin") return "WCW/nWo Revenge's moves";
    if (file == "movelib_revenge_taunts.bin") return "WCW/nWo Revenge's taunts";
    if (file == "movelib_wm2000.bin") return "WrestleMania 2000's moves";
    if (file == "movelib_worldtour.bin") return "WCW vs. nWo: World Tour's moves";
    if (file == "movelib_vpw64.bin") return "Virtual Pro Wrestling 64's moves";
    if (file == "movelib_vpw2.bin") return "Virtual Pro Wrestling 2's moves";
    if (file == "content.bin") return "the themes and Titantron videos of the built-in extras";
    if (file == "wmport.bin") return "the arenas and built-in Superstars from WrestleMania 2000 and/or Revenge";   // (arenasplit: either)
    if (file == "modextra.bin") return "the built-in extras' tables (Superstars, arenas, media)";
    return "a content pack";
}

// The local date and time as text, "YYYY-MM-DD HH:MM", for the record.
static std::string now_text() {
    std::time_t t = std::time(nullptr);
    char b[32]; std::strftime(b, sizeof b, "%Y-%m-%d %H:%M", std::localtime(&t));
    return b;
}

// ---- the game's own packs -------------------------------------------------------------------------------------------
// One entry per pack: its file in content\, the sources it is made from at all, and how it is made (empty: no source of
// it there). A maker that gives no bytes leaves its pack unmade: the game plays without it (the mod leaves out what needs it).
//
// The packs share the steps they are made from -- each made once a start, on first need, and kept until the packs are done
// (Made): the built-in ports' tables (ri_ports: mkroster's roster_ext.h, revanims' rev_anims.json, mkparts, mkovr, move_lib.h),
// the content pack (ri_content: content.bin + content_index.h), wmport (ri_wmport: wmport.bin, its 11 headers, its models).
struct Made {
    std::unique_ptr<Ports> ports;
    std::map<std::string, std::string> headers;      // (the generated headers' text, by name: the mod's src\<name>)
    std::optional<std::string> rev_anims;            // (data\gen_data\rev_anims.json)
    std::optional<ContentPack> content;
    std::optional<WmportOut> wmport;
};
static Made g_made;
// (nmplus 2026-11-19) the build's layouts (firstrun\hdrfill.bin): the shape a source game's absent rows are written in
static std::optional<HdrFill> g_shape;
// The shape of the mod's holes (hdrfill.bin), read on first use.
static const HdrFill& shape_of(const BuildPaths& P) {
    if (!g_shape) g_shape = read_hdrfill(read_file(P.data.parent_path() / "hdrfill.bin"));
    return *g_shape;
}
static std::vector<std::pair<std::string, std::string>> g_wmport_headers;
// The headers made for the last wmport build, as (name, text) pairs.
const std::vector<std::pair<std::string, std::string>>& wmport_headers_made() { return g_wmport_headers; }
// Reads a whole file as text.
static std::string text_file(const fs::path& p) { Bytes b = read_file(p); return std::string(b.begin(), b.end()); }

// The ports object (the Superstars and arenas brought over from the other
// games), made on first use.
static Ports& ports(Roms& R, const BuildPaths& P) {
    if (!g_made.ports) {
        g_made.ports = std::make_unique<Ports>(R, P.data);
        // (nmplus: No Mercy Plus's men's rows zero, in the build's shape; c2hands: WrestleMania 2000's two likewise)
        // (romsets 2026-11-24: Revenge's likewise -- its ports, Jarrett and the Meanie -- when No Mercy Plus comes without it)
        if (!R.rom("nmplus_v3") || !R.rom("wm2000") || !R.rom("revenge") ||
            fs::is_regular_file(P.data.parent_path() / "hdrfill.bin")) {
            g_made.ports->set_shape(&shape_of(P));
        }
    }
    return *g_made.ports;
}
// A generated header's text by name, made on first use and then kept.
static const std::string& header_made(const std::string& name, const std::function<std::string()>& make) {
    auto it = g_made.headers.find(name);
    if (it == g_made.headers.end()) it = g_made.headers.emplace(name, make()).first;
    return it->second;
}
// mkroster (gen/mkroster.py): roster_ext.h
static const std::string& roster_ext(Roms& R, const BuildPaths& P) { return header_made("roster_ext.h", [&] { return ports(R, P).roster_ext_h(); }); }
// revanims (gen/revanims.py): rev_anims.json -- an input of wmport.bin and of move_lib.h
static const std::string& rev_anims(Roms& R, const BuildPaths& P) {
    if (!g_made.rev_anims) g_made.rev_anims = ports(R, P).revanims().json;
    return *g_made.rev_anims;
}
// mkcontent (gen/mkcontent.py: ri_content): the themes' samples and the Titantron frames; it reads the roster_ext.h text and our
// mod/gen/roster_base.json (firstrun/romimport/roster_base.json). The player's own music files are not here: the pack is the
// no-music-files configuration.
static const ContentPack& content_made(Roms& R, const BuildPaths& P) {
    if (!g_made.content) {
        // (nmplus: without Revenge Redux, user_music's rows past the made ones are no one's -- the build's count of them)
        const size_t um = R.rom("revenge_redux") ? 0 : hdr_symbol_size(shape_of(P), "user_music") / 4;
        // (content2: without No Mercy Plus, the build's rows -- ct_song's 28 bytes each, the made music slots' effects 4 -- so
        //  every row is where the build has it)
        ContentShape cs;
        if (!R.rom("nmplus_v3")) { cs.songs = hdr_symbol_size(shape_of(P), "ct_song") / 28; cs.ext_slots = hdr_symbol_size(shape_of(P), "ext_slot_fx") / 4; }
        g_made.content = make_content(R, P.data / "loadmaps", text_file(P.data / "roster_base.json"), roster_ext(R, P), um,
                                      R.rom("nmplus_v3") ? nullptr : &cs);
        g_made.headers["content_index.h"] = g_made.content->index_h;
    }
    return *g_made.content;
}
// (content2 2026-11-19) the content pack is made when a source of its added themes is there: No Mercy Plus (its own themes and
// videos) or Revenge (the built-in ports' themes: Revenge's song 0x214, Redux's songs; WrestleMania 2000's two with it)
// (arenasplit 2026-11-24) or WrestleMania 2000: Jeff Jarrett's and The Blue Meanie's themes, from its own music bank
static bool content_wanted(Roms& R) { return R.rom("nmplus_v3") || R.rom("revenge") || R.rom("wm2000"); }
// (romsets 2026-11-24) the extras' tables (modextra.bin) are made when a source of a built-in Superstar is there: Revenge (its
// ports) or No Mercy Plus V3 (its men, Big Show's moves, its themes and videos). They needed Revenge before, so No Mercy Plus
// without Revenge gave nothing at all. (arenasplit 2026-11-24) Or WrestleMania 2000: Jeff Jarrett, The Blue Meanie and its
// seven arenas, made from it alone now (wmport.bin is made from either of it and Revenge).
static bool extras_wanted(Roms& R) { return R.rom("nmplus_v3") || R.rom("revenge") || R.rom("wm2000"); }
// (arenasplit 2026-11-24) wmport.bin -- the built-in ports' models and the arcade's arenas -- is made from Revenge (its ports,
// its six arenas) or WrestleMania 2000 (Jarrett, the Meanie, its hands and videos, its seven arenas), or both as always
static bool wmport_wanted(Roms& R) { return R.rom("revenge") || R.rom("wm2000"); }
// wmport (gen/wmport.py twice with gen/arenas_collide.py between: ri_wmport + ri_collide): the pack, its 11 headers, its models
static const WmportOut& wmport_made(Roms& R, const BuildPaths& P) {
    if (!g_made.wmport) {
        // (arenasplit 2026-11-24: Revenge's move animations only with Revenge; the build's layouts for an absent game's rows)
        const bool full = R.rom("revenge") && R.rom("wm2000");
        g_made.wmport = wmport_build(R, RiData{ P.data }, R.rom("revenge") ? rev_anims(R, P) : std::string(), false,
                                     full ? nullptr : &shape_of(P));
        g_wmport_headers = g_made.wmport->headers;
        for (auto& [name, text] : g_made.wmport->headers) g_made.headers[name] = text;
    }
    return *g_made.wmport;
}

// The mod's extras holes' text (ri_hdrfill's HeaderText): every header the holes are made from, made here from the ROMs --
//   roster_ext.h, parts_ext.h, parts_ovr.h, move_lib.h (ri_ports), content_index.h (ri_content), wmport_files.h and the arena
//   headers (ri_wmport), rev_photos.h, jarrett_photo.h, meanie_photo.h, photos_nm.h, mideon / droz / bigshow_photo.h,
//   tv_carriers.h (ri_photos). (handsrom 2026-11-25: WrestleMania 2000's hand poses are wmport_files.h's wmh_pose.)
// (no2k15, 2026-11-23: hd_index.h / hd_index_rock.h, the WWE 2K15 test slots' models -- no ROM gave them -- are gone with them.)
// (nmplus 2026-11-19) No Mercy Plus V3 is a source game of its own: without it, its photo headers aren't made -- their holes
// zero --, and its men's rows in roster_ext.h, parts_ext.h and parts_ovr.h are zeros (ri_ports set_shape). (content2
// 2026-11-19) content_index.h is made with it or with Revenge (the ports' themes): its absent sources' rows empty.
// (romsets 2026-11-24) Without Revenge: no wmport (its 11 headers' holes zero -- the game's own arenas' stage sets come from
// content\wmport_base.bin, as with No Mercy alone), no move library (move_lib.h's hole zero), no Revenge port photos; the ports'
// tables made with Revenge's rows zero in the build's shape (ri_ports rev()). The mod leaves out what needs Revenge (extras.c).
static void extras_headers(Roms& R, const BuildPaths& P) {
    roster_ext(R, P);
    if (content_wanted(R)) content_made(R, P);
    const bool rv = R.rom("revenge") != nullptr;
    static const WmportOut no_wmport{};
    const WmportOut& W = wmport_wanted(R) ? wmport_made(R, P) : no_wmport;   // (arenasplit: Revenge or WrestleMania 2000)
    Ports& X = ports(R, P);
    if (!g_made.headers.count("parts_ext.h")) g_made.headers["parts_ext.h"] = X.mkparts().parts_ext_h;
    if (!g_made.headers.count("parts_ovr.h")) g_made.headers["parts_ovr.h"] = X.parts_ovr_h(W.models);
    if (!g_made.headers.count("move_lib.h") && rv)
        g_made.headers["move_lib.h"] = X.move_lib_h(movelib_revenge(R, P.data / "handlers" / "revenge" / "library_index.json"), rev_anims(R, P),
                                                    P.data / "handlers" / "revenge" / "library_index.json");
    if (!g_made.headers.count("rev_photos.h")) {
        for (auto& [name, text] : port_photo_headers(R, RiData{ P.data })) g_made.headers[name] = text;
        for (auto& [name, text] : nm_photo_headers(R, RiData{ P.data })) g_made.headers[name] = text;
    }
    // (handsrom 2026-11-25: WrestleMania 2000's hand poses, hands.c's wm_pose before, are wmport_files.h's wmh_pose now -- made with
    //  the other tables of its hands in ri_wmport -- so no "hands.c" text is made: hands.c holds none of the game's data)
}

// modextra.bin (tools/firstrun/mkplan.py's file): the mod's extras holes filled from the headers' text by firstrun\hdrfill.bin's
// layouts (ri_hdrfill). arcade_extras_in (extras.c) is COMPUTED: the source bits there (the first-start builder sets it again
// from its record when it makes the mod); a hole whose header no ROM gives is zero.
const std::map<std::string, std::string>& extras_texts(Roms& R, const BuildPaths& P) { extras_headers(R, P); return g_made.headers; }
// Makes modextra.bin from the header texts: fills the mod's extras holes from
// the values the texts define. A hole whose header has no text is left zero,
// as are the rows of extras whose source ROM isn't present.
Bytes modextra_from_texts(const HdrFill& F, const std::map<std::string, std::string>& texts, uint32_t bits) {
    HdrFill G = F;
    for (auto& h : G.holes)
        if (h.header != "extras.c" && !texts.count(h.header)) h.flags |= HF_COMPUTED;    // (no text: zero)
    // (nmplus 2026-11-19) without No Mercy Plus its men's symbols aren't in the texts (zero) and tables of them end early;
    // without Revenge Redux, the made music slots' tables end before its songs' rows (zero)
    const uint32_t all = SRC_REVENGE | SRC_WM2000 | SRC_NMPLUS | SRC_REDUX;
    const bool partial = (bits & all) != all;
    auto holes = fill_holes(G, [&](const std::string& name) { return texts.at(name); },
                            [&](const HdrHole& h) {
                                Bytes b(h.size);
                                if (h.symbol == "arcade_extras_in" && h.size == 4) put_be32(b.data(), bits);
                                return b; }, partial);
    return modextra_bin(F, holes);
}
// Makes modextra.bin for the ROMs that are present; the header texts it was
// made from can be returned too.
Bytes modextra_made(Roms& R, const BuildPaths& P, std::map<std::string, std::string>* texts) {
    const auto& T = extras_texts(R, P);
    if (texts) *texts = T;
    // (relclean 2026-11-19: load_hdrfill -- the pointer words come from firstrun\mod_binary.holes and plan.bin beside it)
    // (worldtour: the mod's extras bits only -- World Tour gives none of its extras)
    return modextra_from_texts(load_hdrfill(P.data.parent_path() / "hdrfill.bin"), T, sources_present(R) & SRC_MOD_EXTRAS);
}
// (worldtour, 2026-12-01) World Tour's moves (ri_wtmoves wt_moves, tools\romimport\wtmoves.py): its library is the pack
// content\movelib_worldtour.bin, every man's moveset (moves.json, wrestler.json "moveset") goes in his folder -- one run's, made on
// first need and kept until the start's import is done, so the folders name the library's moves exactly
static std::optional<WtMovesResult> g_wt_moves, g_vpw64_moves, g_vpw2_moves;
// World Tour's moves, made on first use.
static const WtMovesResult& wt_moves_made(Roms& R, const BuildPaths& P) {
    if (!g_wt_moves) {
        const fs::path h = P.data / "handlers";
        auto r = wt_moves(R, h / "worldtour", h / "revenge", P.data / "loadmaps");
        if (!r) fail("World Tour's moves: the World Tour and No Mercy ROMs are needed");
        g_wt_moves = std::move(*r);
    }
    return *g_wt_moves;
}
// VPW64's moves, made on first use.
static const WtMovesResult& vpw64_moves_made(Roms& R, const BuildPaths& P) {
    if (!g_vpw64_moves) {
        const fs::path h = P.data / "handlers";
        auto r = vpw64_moves(R, h / "vpw64", h / "worldtour", h / "revenge", P.data / "loadmaps");
        if (!r) fail("Virtual Pro Wrestling 64's moves: the VPW64 and No Mercy ROMs are needed");
        g_vpw64_moves = std::move(*r);
    }
    return *g_vpw64_moves;
}
// VPW2's moves, made on first use.
static const WtMovesResult& vpw2_moves_made(Roms& R, const BuildPaths& P) {
    if (!g_vpw2_moves) {
        const fs::path h = P.data / "handlers";
        auto r = vpw2_moves(R, h / "vpw2", P.data / "loadmaps");
        if (!r) fail("Virtual Pro Wrestling 2's moves: the VPW2 and No Mercy ROMs are needed");
        g_vpw2_moves = std::move(*r);
    }
    return *g_vpw2_moves;
}

// Forgets everything made so far, so the next build starts clean.
void made_reset() { g_made.ports.reset(); g_made.headers.clear(); g_made.rev_anims.reset(); g_made.content.reset(); g_made.wmport.reset(); g_shape.reset(); }

// (packstamp 2026-11-27) Each pack's FORMAT -- what its bytes depend on besides the player's ROMs -- is stamped when it is
// made, so a release whose importer makes a pack differently makes that pack again on its first start (an update unzipped
// over an install keeps content\ as it is, and the mod of the new release must not run on packs made for an older one).
// The stamp (pack_stamp below) is the SHA-256 of:
//   - the maker's own version, `format` here: BUMP IT when a change to the importer's code makes this pack's bytes differ
//     for the same ROMs and data (a fix, a new field, another order). Nothing else of the code counts;
//   - every file of firstrun\ the maker read while making it (ri_core.h ReadLog: the importer's data; firstrun\hdrfill.bin
//     where it writes rows in the build's layouts) with its SHA-256, and every data folder it listed, with its file names --
//     so a release that ships other data for it makes it again, and one whose data for it is the same doesn't;
//   - for modextra.bin, the mod's link words it holds (`links`: ri_hdrfill.h hdr_link_digest) in place of
//     firstrun\mod_binary.holes and plan.bin, which differ in every release while the words it copies from them may not.
// The packs made from the shared steps (Made: content.bin, wmport.bin, modextra.bin -- `shared`) are made one after another
// in a start, and a step one of them made is not made (nor its files read) again by the next: such a pack is stamped with
// what it read and what the shared packs made before it in that start read (content.bin, the first, with its own reads
// only -- not firstrun\hdrfill.bin, which modextra.bin reads, unless it writes rows in the build's layouts). A pack the record
// has no stamp for (an install made by 0.86.0 or earlier) is made again once.
struct PackMaker {
    const char* file;
    uint32_t needs;          // made only when all of these are there
    std::function<Bytes(Roms&, const BuildPaths&)> make;
    bool (*wanted)(Roms&) = nullptr;   // (romsets: and, when given, only when this says so -- one of several sources there)
    int format = 1;          // (packstamp) the maker's own version: see above
    bool shared = false;     // (packstamp) made from the shared steps
    bool links = false;      // (packstamp) holds the mod's link words
};
// The list of content packs this importer makes: each with its file name, the
// source ROMs it needs, the function that makes it, and its format number.
// Raising a format number makes installs rebuild that pack; the notes inside
// say why each was raised.
static std::vector<PackMaker> pack_makers() {
    return {
        { "movelib_revenge.bin", SRC_REVENGE, [](Roms& R, const BuildPaths& P) {
              return movelib_revenge(R, P.data / "handlers" / "revenge" / "library_index.json"); }, nullptr, 6 },
        { "movelib_revenge_taunts.bin", SRC_REVENGE, [](Roms& R, const BuildPaths& P) {
              return movelib_revenge_taunts(R, P.data); }, nullptr, 1 },
        // (ringfall, 2026-11-28: format 2 -- a twin's record is the one that ends where the source's own does, ri_movelib.cpp
        //  xref / ri_wmmoves.cpp get: revenge:126e_1272's and wm2000:4360's man no longer end at the climb's level 7)
        // (revreview, 2026-11-29: format 3 -- a converted file's end pose is never one of No Mercy's link poses, 48 and up,
        //  ri_movelib.cpp pose_class: 7 headers -- revenge:1342_1343's pair, 1572_1573's, 12d2_12d3's and 1c37_1c38's
        //  slider -- end standing; Kidman's 1342_1343 on 1310 froze the game when its daze came up)
        { "movelib_wm2000.bin", SRC_WM2000, [](Roms& R, const BuildPaths& P) {
              // (wmlib.py lib: ri_wmmoves -- its two JSON beside it are the developer build's, not needed here)
              WmMoveLib L(R, P.data, P.data / "handlers" / "wm2000" / "wrestlers");
              const fs::path tmp = P.content / "_import_tmp" / "wmlib";
              std::error_code ec; fs::remove_all(tmp, ec);
              L.write_lib(tmp);
              Bytes b = read_file(tmp / "movelib_wm2000.bin");
              fs::remove_all(tmp, ec);
              return b; }, nullptr, 6 },
        // (worldtour, 2026-12-01) WCW vs. nWo: World Tour's moves its men name (ri_wtmoves: wtmoves.py's library), read by the
        //  exe after the others (arcade_wrestlers.cpp move_library_fill); its men's folders are made from the same run
        // (worldtour, 2026-12-02: format 2 -- a move's continuation and ending the Revenge way, ri_wtmoves.cpp: a World Tour hold
        //  on a No Mercy move whose continuation starts where the hold's loop starts, a move that ends never on one that goes on)
        // (worldtour, 2026-12-02: format 3 -- World Tour's carries, the walk to the ropes or a corner and the drop there, on No
        //  Mercy's carries with their 4-file block: the library's "NMLIBX02" block lengths)
        // (worldtour, 2026-12-03: format 4 -- a World Tour move that ends (next slot == 0) is never played on a No Mercy move
        //  with a non-zero stage link (record +4: e.g. 5380 -> 70, 5580 -> 81), which would chain into an unrelated follow-up)
        // (worldtour, 2026-12-03: format 5 -- entrance walk list-122 guard, stage main taunt list-114, ring taunt lists 115+73)
        { "movelib_worldtour.bin", SRC_WORLDTOUR, [](Roms& R, const BuildPaths& P) { return wt_moves_made(R, P).library; }, nullptr, 9 },
        // (vpw64, 2026-12-03: format 3 -- entrance walk list-122 guard, stage main taunt list-114, ring taunt lists 115+73; format 4 -- exact 6-way MoveKind, hb==0, 4/6-file holds)
        { "movelib_vpw64.bin", SRC_VPW64, [](Roms& R, const BuildPaths& P) { return vpw64_moves_made(R, P).library; }, nullptr, 7 },
        // (vpw2, 2026-12-03: format 2 -- entrance walk list-122 guard, stage main taunt list-114, ring taunt lists 115+73; format 3 -- exact 6-way MoveKind, derived MMA carriers)
        { "movelib_vpw2.bin", SRC_VPW2, [](Roms& R, const BuildPaths& P) { return vpw2_moves_made(R, P).library; }, nullptr, 6 },
        // (nmplus 2026-11-19) No Mercy Plus V3 is a source game of its own: the mod's extras (modextra.bin) are made from
        //  Revenge and WrestleMania 2000 with it or without it (its parts zero, in the build's layout: firstrun\hdrfill.bin).
        //  (c2hands 2026-11-19) wmport.bin and the extras' tables are made from Revenge with WrestleMania 2000 or without it:
        //  without it the Revenge ports alone (Revenge's own hands), WrestleMania 2000's two, hands, videos and the arenas left
        //  out (their rows zero, in the build's layout).
        // (content2 2026-11-19) The content pack is every added theme's sample (and No Mercy Plus's Titantron frames), each
        //  played through our own sound script: made with whichever of its sources are there (content_wanted).
        //  With Revenge alone (c2hands) the ports' themes are in it too: Revenge's 0x214, Redux's songs.
        // (romsets 2026-11-24) content.bin and modextra.bin with Revenge OR No Mercy Plus V3 (content_wanted, extras_wanted):
        //  they needed Revenge, so No Mercy Plus alone gave the player nothing of it. wmport.bin is Revenge's (its ports'
        //  models, and WrestleMania 2000's with it): without Revenge the game's own arenas' stage sets come from
        //  content\wmport_base.bin (arcade_firstrun.cpp), as with No Mercy alone.
        { "content.bin", 0, [](Roms& R, const BuildPaths& P) { return content_made(R, P).bin; }, content_wanted, 1, true },
        // (arenasplit 2026-11-24) wmport.bin with Revenge OR WrestleMania 2000 (wmport_wanted): each game's own part, the
        //  other's arenas' rows zero; content.bin and modextra.bin with WrestleMania 2000 too (Jarrett's and the Meanie's
        //  themes, its arenas' tables).
        { "wmport.bin", 0, [](Roms& R, const BuildPaths& P) { return wmport_made(R, P).pack; }, wmport_wanted, 4, true },
        // (revreview, 2026-11-29: modextra.bin format 2 -- its parts_ovr.h holds the Revenge ports' models (wmport nm_skin): a
        //  costume whose own hands aren't bare keeps them -- Sting's gloves, Hogan's, Savage's, Booker's, Stevie Ray's,
        //  Bischoff's; wmport.bin's bytes are the same)
        // (revreview, 2026-11-30: format 3 -- the hold / pin rule for the built-in Revenge ports, in roster_ext.h's movesets and
        //  move_lib.h's port lists: a pair that ends where a No Mercy move's hold or pin begins is played on that move, the
        //  moveset's own (Sting's 60 on 830 Powerbomb Pin 01, Scott Steiner's 238 on 12050 Camel Clutch, Rey Mysterio's 75 / 76
        //  on 2860), and a pair whose start doesn't fit its slot is left out (Steiner's 246: No Mercy's own 12070); move_lib.h
        //  numbers each row by the library's own move, found by its content)
        { "modextra.bin", 0, [](Roms& R, const BuildPaths& P) { return modextra_made(R, P, nullptr); }, extras_wanted, 8, true, true },
    };
}

// (packstamp 2026-11-27) A pack's format stamp (above), from what its record says it read -- those files and folders as they
// are now. reads / listings: paths relative to firstrun\ ('/' between folders); links: the mod's link words' digest.
static fs::path u8path_of(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }
// A path as UTF-8 text with forward slashes.
static std::string text_of(const fs::path& p) { const std::u8string u = p.generic_u8string(); return std::string(u.begin(), u.end()); }
// A stamp for a pack: a hash of its maker's format and of the data files it
// was made from, so a change to either marks the pack as stale.
static std::string pack_stamp(const fs::path& firstrun, const PackMaker& m, const json& reads, const json& listings, const std::string& links) {
    std::string t = std::string("unm pack format stamp 1\n") + m.file + "\nmaker " + std::to_string(m.format) + "\n";
    std::vector<std::string> rs, ls;
    if (reads.is_array()) for (const auto& r : reads) if (r.is_string()) rs.push_back(r.get<std::string>());
    if (listings.is_array()) for (const auto& l : listings) if (l.is_string()) ls.push_back(l.get<std::string>());
    std::sort(rs.begin(), rs.end()); std::sort(ls.begin(), ls.end());
    for (const std::string& r : rs) {
        Bytes b;
        t += r + " " + (read_file_if(firstrun / u8path_of(r), b) ? sha256_hex(b) : std::string("-")) + "\n";
    }
    for (const std::string& l : ls) {
        std::vector<std::string> names;
        std::error_code ec;
        for (auto it = fs::directory_iterator(firstrun / u8path_of(l), ec); !ec && it != fs::directory_iterator(); it.increment(ec))
            names.push_back(text_of(it->path().filename()));
        std::sort(names.begin(), names.end());
        t += "list " + l + ":";
        for (const std::string& n : names) t += " " + n;
        t += "\n";
    }
    if (m.links) t += "links " + links + "\n";
    return sha256_hex(reinterpret_cast<const uint8_t*>(t.data()), t.size());
}
// the mod's link words modextra.bin holds (firstrun\hdrfill.bin with mod_binary.holes and plan.bin beside it); "" if they can't
// be read (the stamp then differs, and the maker, which reads them too, says why)
static std::string link_words(const fs::path& firstrun) {
    try { return hdr_link_digest(load_hdrfill(firstrun / "hdrfill.bin")); }
    catch (const std::exception&) { return std::string(); }
}
// the paths a maker read (ReadLog), relative to firstrun\: only firstrun\'s; mod_binary.holes and plan.bin left out (the link
// words stand for them)
static json firstrun_paths(const fs::path& firstrun, const std::vector<std::string>& seen) {
    std::set<std::string> out;
    const fs::path top = firstrun.lexically_normal();
    for (const std::string& s : seen) {
        const fs::path rel = u8path_of(s).lexically_normal().lexically_relative(top);
        if (rel.empty() || *rel.begin() == "..") continue;
        const std::string r = text_of(rel);
        if (r == "." || r == "mod_binary.holes" || r == "plan.bin") continue;
        out.insert(r);
    }
    return json(std::vector<std::string>(out.begin(), out.end()));
}

// The packs on record whose stamp no longer matches, that is, the ones to
// make again; "why" receives a reason for each.
std::vector<std::string> packs_stale(const json& ri, const fs::path& firstrun, std::vector<std::string>* why) {
    std::vector<std::string> out;
    if (!ri.is_object() || !ri.contains("packs") || !ri["packs"].is_object()) return out;
    const json* stamps = ri.contains("pack_stamps") && ri["pack_stamps"].is_object() ? &ri["pack_stamps"] : nullptr;
    std::optional<std::string> links;
    for (const auto& m : pack_makers()) {
        if (!ri["packs"].contains(m.file)) continue;                        // (not one the importer made here)
        const json* st = stamps && stamps->contains(m.file) && (*stamps)[m.file].is_object() ? &(*stamps)[m.file] : nullptr;
        if (!st) { out.push_back(m.file); if (why) why->push_back(std::string(m.file) + ": made before the packs had a format stamp"); continue; }
        if (m.links && !links) links = link_words(firstrun);
        const std::string now = pack_stamp(firstrun, m, st->value("reads", json::array()), st->value("listings", json::array()),
                                           m.links ? *links : std::string());
        if (now == st->value("stamp", std::string())) continue;
        out.push_back(m.file);
        if (why) why->push_back(std::string(m.file) + (st->value("maker", 0) != m.format ? ": this release's importer makes it differently"
                                                       : ": made from other data or for another mod layout than this release's"));
    }
    return out;
}

// ---- the player's content: wrestler folders, per source ROM ---------------------------------------------------------
// maker(R, P, tmp) builds that source's folders into tmp\<collection>\<name>\ and returns them as (collection, name).
struct FolderMaker {
    const char* game;        // the source ROM (roms.py's name)
    uint32_t needs;
    std::function<std::vector<std::pair<std::string, std::string>>(Roms&, const BuildPaths&, const fs::path&)> make;
    const char* also = nullptr;   // another ROM the folders need (not a source bit): until it is there the maker waits
    // Changed for new features (Ultimate No Mercy) -- revdive, 2026-11-29: the maker's own version, recorded with the
    // folders it made (an install's record without one: 1). BUMP IT when a change to the importer's code or data makes this
    // game's folders differ for the same ROM: an install whose folders an older one made has them made again at its next
    // start (folders_stale) -- the unchanged ones refreshed in place, the player's left as they are.
    // (revdive2, 2026-11-29) And make, beside each folder, the files an importer of each older format made otherwise
    // (tmp\_older\<format>\<collection>\<name>\<file>): a folder with no record of what the game wrote (an install from
    // before the record) is the game's own when it is exactly what this format or an older one makes.
    int format = 1;
};
// The list of wrestler-folder makers, one per source game, each with a format
// number; the notes inside say what each format change corrected.
static std::vector<FolderMaker> folder_makers() {
    return {
        // (revdive, 2026-11-29: format 2 -- handlers\revenge\library_ids.json: entry 97 is no later step of Revenge's (revlib.py
        //  man_steps); 52 men played a dive to the floor there, their double team on a running man's second step)
        // (revdive2, 2026-11-29: format 3 -- the same folders, and its earlier ones known: format 2 took an install's folders made
        //  before the record of what the game wrote ("own") for the player's, so they kept entry 97's dive; format 2 is made again)
        // (revreview, 2026-11-29: format 4 -- handlers\revenge\library_ids.json: entries 131 / 133 / 135 / 137 are no later steps
        //  of Revenge's (revlib.py man_steps: their bases' places are entries 92's / 15's exactly); 45 men played those grapples'
        //  variants there. Formats 2 and 3's moves known by library_ids_format3.json, format 1's by that and _format1.json)
        // (revreview holds and pins, 2026-11-29: format 5 -- a Revenge pair whose end is where a No Mercy hold or pin begins is
        //  played on that move (library_ids.json, 9 slots: Revenge's powerbomb on 830 Powerbomb Pin 01, Juventud Guerrera's
        //  victory roll on 2890 Jumping HH Pin ...). Format 4's moves known by library_ids_format4.json)
        // (stylefb, 2026-11-30: format 6 -- the style fallback: a move of his from another place of his list only where it fits
        //  the slot (its home there in No Mercy's roster), else the move of the No Mercy man nearest his style -- never one
        //  specific to another wrestler -- and his taunts his own (ri_revmoves.cpp own_slots). Format 5's moves known as made)
        { "revenge", SRC_REVENGE, [](Roms& R, const BuildPaths& P, const fs::path& tmp) {
              // (aki_import.py revenge --all --rest-only --legacy-ids 0x0340 --records, then --refresh: ri_revimport + ri_revmoves --
              //  the 52 never-ported men. Their themes: Revenge's own 0x214; the Redux step below gives those Redux has a song for
              //  theirs. c2hands 2026-11-19: with WrestleMania 2000 their hands as always; without it Revenge's own hands --
              //  rev_build_model. A folder is made once: a WrestleMania 2000 ROM added later doesn't make them again)
              RevImportData D{ { P.data }, P.data / "handlers" / "revenge" };
              RevMoves M(R, D.ri.dir, D.handler_dir);
              RevFoldersResult r = revenge_folders(R, D, tmp / "Revenge", {}, M.fn());
              std::vector<std::pair<std::string, std::string>> made;
              for (auto& sid : r.made) made.push_back({ "Revenge", sid });
              // (revdive2, 2026-11-29) the files an importer of an older format made otherwise: tmp\_older\<format>\Revenge\<sid>\<file>
              for (auto& [sid, by] : r.older)
                  for (auto& [fm, files] : by)
                      for (auto& [name, text] : files) write_file(tmp / "_older" / std::to_string(fm) / "Revenge" / sid / name, text);
              return made; }, nullptr, 15 },
        { "wm2000", SRC_WM2000, [](Roms& R, const BuildPaths& P, const fs::path& tmp) {
              // (wm2k_import.py + wm2k_refresh.py: ri_wmimport -- the 56 men, the two built-in ports left out as the Python does)
              WmImportData D{ { P.data }, P.data / "handlers" / "wm2000" / "wrestlers", P.data / "roster_ids.json" };
              const fs::path col = tmp / "WrestleMania 2000";
              wm2000_folders(R, D, col);
              std::vector<std::pair<std::string, std::string>> made;
              for (auto& d : fs::directory_iterator(col)) if (d.is_directory()) made.push_back({ "WrestleMania 2000", d.path().filename().string() });
              std::sort(made.begin(), made.end());
              return made; }, nullptr, 5 },
        // (QA-23) Legacy Vader-only Badd Blood folder maker retired: WWF WarZone - Badd Blood is now
        // imported in full (58 Superstars including Vader) by the stock Mod Importer. Existing installs
        // are safely migrated by retire_legacy_baddblood_vader() in arcade_firstrun.cpp.
        // (worldtour, 2026-12-01) WCW vs. nWo: World Tour's 43 men (ri_wtimport wt_folders: tools\handlers\handlers\worldtour\
        //  game.py, the Revenge handler's model steps), their moves from the same run as content\movelib_worldtour.bin
        //  (wt_moves_made), into wrestlers\World Tour\ -- a base AKI game's own first-level folder, as Revenge's
        // (worldtour, 2026-12-02: format 2 -- the moves' "@" by Revenge's continuation / ending rule, the library's format 2: an
        //  install whose World Tour folders format 1 made -- the first preview -- has them made again; format 3, 2026-12-02: his
        //  carries on No Mercy's carries -- an install of the first test build has them made again)
        // (worldtour, 2026-12-03: format 4 -- stage-link ending guard, matching movelib_worldtour.bin format 4)
        // (worldtour, 2026-12-03: format 5 -- entrance walk, stage main taunt, ring taunt guards, matching movelib_worldtour.bin format 5)
        { "worldtour", SRC_WORLDTOUR, [](Roms& R, const BuildPaths& P, const fs::path& tmp) {
              RevImportData D{ { P.data }, P.data / "handlers" / "worldtour" };
              WtFoldersResult r = wt_folders(R, D, tmp / "World Tour", {}, &wt_moves_made(R, P));
              std::vector<std::pair<std::string, std::string>> made;
              for (auto& sid : r.made) made.push_back({ "World Tour", sid });
              return made; }, nullptr, 11 },
        // (vpw64, 2026-12-03) Virtual Pro Wrestling 64's 99 wrestlers (ri_wtimport vpw64_folders: handlers\vpw64\game.py),
        //  their moves from the same run as content\movelib_vpw64.bin (vpw64_moves_made), into wrestlers\VPW64 (first-level)
        // (vpw64, 2026-12-06: format 7 -- restored real names in aliases.json + 84-wrestler/258-costume + bio corrections in costumes.json)
        { "vpw64", SRC_VPW64, [](Roms& R, const BuildPaths& P, const fs::path& tmp) {
              RevImportData D{ { P.data }, P.data / "handlers" / "vpw64" };
              WtFoldersResult r = vpw64_folders(R, D, tmp / "VPW64", {}, &vpw64_moves_made(R, P));
              std::vector<std::pair<std::string, std::string>> made;
              for (auto& sid : r.made) made.push_back({ "VPW64", sid });
              return made; }, nullptr, 10 },
        // (vpw2, 2026-12-03) Virtual Pro Wrestling 2's 98 wrestlers (ri_vpw2import vpw2_folders: handlers\vpw2\game.py),
        //  their moves from the same run as content\movelib_vpw2.bin (vpw2_moves_made), into wrestlers\VPW2 (first-level)
        // (vpw2, 2026-12-06: format 5 -- restored 77-wrestler/308-costume File 0x6B recipes + bio height fix in costumes.json)
        { "vpw2", SRC_VPW2, [](Roms& R, const BuildPaths& P, const fs::path& tmp) {
              RevImportData D{ { P.data }, P.data / "handlers" / "vpw2" };
              WtFoldersResult r = vpw2_folders(R, D, tmp / "VPW2", {}, &vpw2_moves_made(R, P));
              std::vector<std::pair<std::string, std::string>> made;
              for (auto& sid : r.made) made.push_back({ "VPW2", sid });
              return made; }, nullptr, 7 },
        // (nmplus 2026-11-19: Goldust is no longer made -- project rule, no item may need two source games: he is No
        //  Mercy Plus V3's Create-a-Wrestler parts with Badd Blood's record, moveset, theme and Titantron, and his photo is a
        //  stand-in (his face paint), not a photo. A folder made by an earlier start stays, as every folder of the player's.
        //  ri_goldust keeps the developer's twin of imports2.py goldust: ri_cli goldust.)
    };
}

// Changed for new features (Ultimate No Mercy) -- revdive, 2026-11-29: a game's folders done by a maker of another format
// (none recorded: 1), its ROM there at the last import
static bool folders_old(const FolderMaker& m, const json& fr) {
    return fr.is_object() && fr.value("state", std::string()) == "done" && fr.value("format", 1) != m.format;
}
// The source games whose wrestler folders were made by an older format and
// should be made again.
std::vector<std::string> folders_stale(const json& ri, uint32_t sources, std::vector<std::string>* why) {
    std::vector<std::string> out;
    if (!ri.is_object() || !ri.contains("folders") || !ri["folders"].is_object()) return out;
    for (const auto& m : folder_makers()) {
        if ((sources & m.needs) != m.needs || !ri["folders"].contains(m.game) || !folders_old(m, ri["folders"][m.game])) continue;
        out.push_back(m.game);
        if (why) why->push_back(std::string(game_title(m.game)) + "'s wrestler folders: this release's importer makes them differently");
    }
    return out;
}

// The importer's entry point: works out which ROMs are present, makes every
// pack and wrestler folder that is missing, stale or asked for, records each
// result (calling "save" as it goes so an interrupted run can carry on), and
// reports what was added, removed or couldn't be made.
BuildResult romimport_build(const BuildPaths& P, json& rec, const std::function<void()>& save) {
    BuildResult res;
    g_wt_moves.reset();
    g_vpw64_moves.reset();
    g_vpw2_moves.reset();
    struct WtMovesDone { ~WtMovesDone() { g_wt_moves.reset(); g_vpw64_moves.reset(); g_vpw2_moves.reset(); } } wt_moves_done;   // (kept for this start's import only)
    auto say = [&](Say k, const std::string& t) { if (P.say) P.say(k, t); };   // (startup: the status window's list)
    Roms R(P.roms);
    res.sources = sources_present(R);
    for (const char* const* g = ALL_GAMES; *g; g++) if (R.rom(*g)) say(Say::Found, game_title(*g));
    // (romsets 2026-11-24) what is here but can't be used (yet): a patch without the ROM it patches, a ROM that is only a patch's
    // base -- said in the status window, so the player knows what is left out and why
    {
        const bool nm10 = R.rom("nomercy10") != nullptr, rv = R.rom("revenge") != nullptr;
        if (!R.rom("nmplus_v3")) {
            if (R.has_patch("nmplus_v3"))
                say(Say::Removed, nm10 ? std::string("No Mercy Plus V3: its patch doesn't make it from the WWF No Mercy (USA) v1.0 here -- left out")
                                       : std::string("No Mercy Plus V3: its patch is here, but not WWF No Mercy (USA) v1.0, the ROM it patches -- left out"));
            else if (nm10) say(Say::Note, "WWF No Mercy (v1.0) is only No Mercy Plus V3's base: put \"No Mercy Plus V3.xdelta\" beside it for No Mercy Plus");
        }
        if (!R.rom("revenge_redux") && R.has_patch("revenge_redux"))
            say(Say::Removed, rv ? std::string("Revenge Redux: its patch doesn't make it from the WCW/nWo Revenge here -- left out")
                                 : std::string("Revenge Redux: its patch is here, but not WCW/nWo Revenge (USA), the ROM it patches -- left out"));
        // (arenasplit 2026-11-24: Badd Blood's Vader is made from Badd Blood alone now -- no line for him either)
        // (arenasplit 2026-11-24: Jeff Jarrett, The Blue Meanie and the WrestleMania 2000 / Revenge arenas are made from their own
        //  game alone now -- nothing left out with one of the two, so no line for them)
    }
    if (!R.rom("nomercy")) { res.log.push_back("no No Mercy ROM: nothing imported"); return res; }
    std::error_code ec;
    const bool reimport = fs::is_regular_file(P.content / "reimport.txt", ec);
    if (!rec.contains("romimport") || !rec["romimport"].is_object()) rec["romimport"] = json::object();
    json& ri = rec["romimport"];
    std::vector<std::string> report;

    // 1. the packs: made again only when the set of sources changed (or one is missing, or the player asked)
    const uint32_t had = ri.value("packs_sources", 0u);
    for (const auto& [g, bit] : { std::pair<const char*, uint32_t>{ "revenge", SRC_REVENGE }, { "wm2000", SRC_WM2000 },
                                  { "nmplus_v3", SRC_NMPLUS }, { "revenge_redux", SRC_REDUX }, { "worldtour", SRC_WORLDTOUR },
                                  { "vpw64", SRC_VPW64 }, { "vpw2", SRC_VPW2 } })   // (a source there last time, gone now)
        if (ri.contains("packs_sources") && (had & ~res.sources & bit))
            say(Say::Removed, std::string(game_title(g)) + " isn't in roms\\ any more: what needs it is left out (wrestler folders made from it stay)");
    bool missing = false;
    // (romsets: a pack is made when its sources are there -- needs, and wanted when it has one)
    auto can_make = [&](const PackMaker& m) { return m.make && (res.sources & m.needs) == m.needs && (!m.wanted || m.wanted(R)); };
    for (auto& m : pack_makers())
        if (can_make(m) && !fs::is_regular_file(P.content / m.file, ec)) missing = true;
    // (relprep 2026-11-23) content\modextra.bin holds the mod's extras tables in the hole layout of the release that made it
    // (firstrun\hdrfill.bin): a release whose layout differs made it again ("modextra_layout": hdrfill.bin's SHA-256, still
    // written). (packstamp 2026-11-27) Now every pack has its format stamp (PackMaker, above) -- modextra.bin's covers that
    // layout and the mod's link words it holds -- and a pack whose stamp isn't this release's is made again alone, from the
    // same ROMs; the others stay as they are.
    Bytes layout_bytes;
    const std::string layout = read_file_if(P.data.parent_path() / "hdrfill.bin", layout_bytes) ? sha256_hex(layout_bytes) : std::string();
    const fs::path firstrun = P.data.parent_path();
    if (!ri.contains("pack_stamps") || !ri["pack_stamps"].is_object()) ri["pack_stamps"] = json::object();
    // (packstamp) what the packs made this start read: each pack's own, a shared steps' pack's with the shared packs' before it
    struct Read { json files, listings; };
    std::map<std::string, Read> reads;
    std::set<std::string> shared_files, shared_listings;     // (the shared packs' so far this start, made or not)
    // one pack made and written; its SHA-256 recorded in `files`
    auto make_pack = [&](const PackMaker& m, json& files, const char* why) {
        say(Say::Making, pack_title(m.file));
        auto t0 = std::chrono::steady_clock::now();
        Bytes b;
        ReadLog seen;                                   // (packstamp: what it reads, for its stamp)
        // (a pack that can't be made is left out -- said in the log -- and the rest go on: e.g. modextra.bin when the mod's
        //  hole layouts, firstrun\hdrfill.bin, were made from other headers than the ones made here)
        bool made = true;
        try { b = m.make(R, P); }
        catch (const std::exception& e) {
            res.log.push_back(strf("content\\%s not made: %s", m.file, e.what()));
            say(Say::Note, std::string(pack_title(m.file)) + ": not made (" + e.what() + ")");
            made = false;
        }
        // (packstamp) its reads -- a shared pack's with the shared packs' before it, whose steps it may have used as they were
        // made; one that stopped half way counts too (the steps it finished stay made for the next)
        Read own{ firstrun_paths(firstrun, seen.files), firstrun_paths(firstrun, seen.listings) };
        if (m.shared) {
            for (const auto& f : own.files) shared_files.insert(f.get<std::string>());
            for (const auto& f : own.listings) shared_listings.insert(f.get<std::string>());
            own = { json(std::vector<std::string>(shared_files.begin(), shared_files.end())),
                    json(std::vector<std::string>(shared_listings.begin(), shared_listings.end())) };
        }
        say(Say::Step, "");
        if (!made || b.empty()) return;
        write_file(P.content / m.file, b);
        files[m.file] = sha256_hex(b);
        reads[m.file] = own;
        res.changed = true;
        res.log.push_back(strf("made content\\%s (%zu bytes, %.1f s)%s", m.file, b.size(),
                               std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(), why));
        say(Say::Added, std::string(pack_title(m.file)) + " (content\\" + m.file + ")");
    };
    // (packstamp) the stamps of the packs made this start, once they are all made
    auto stamp_made = [&]() {
        std::optional<std::string> links;
        for (const auto& m : pack_makers()) {
            auto it = reads.find(m.file);
            if (it == reads.end()) continue;
            const json& files = it->second.files;
            const json& listings = it->second.listings;
            if (m.links && !links) links = link_words(firstrun);
            ri["pack_stamps"][m.file] = { { "stamp", pack_stamp(firstrun, m, files, listings, m.links ? *links : std::string()) },
                                          { "maker", m.format }, { "reads", files }, { "listings", listings } };
        }
    };
    std::vector<std::string> stale_why;
    std::vector<std::string> stale = (had != res.sources || missing || reimport) ? std::vector<std::string>() : packs_stale(ri, firstrun, &stale_why);
    if (had != res.sources || missing || reimport) {
        json files = json::object();
        int n_make = 0;
        for (auto& m : pack_makers()) if (can_make(m)) n_make++;
        say(Say::Plan, std::to_string(n_make));
        for (auto& m : pack_makers()) {
            if (!m.make) continue;
            if (!can_make(m)) {
                if (fs::is_regular_file(P.content / m.file, ec) && ri.contains("packs") && ri["packs"].contains(m.file)) {
                    fs::remove(P.content / m.file, ec);         // (ours, made from a source no longer there)
                    res.log.push_back(std::string("removed content\\") + m.file + " (its source ROM is gone)");
                    say(Say::Removed, std::string(pack_title(m.file)) + " (content\\" + m.file + "): its source ROM is gone");
                }
                continue;
            }
            make_pack(m, files, "");
        }
        ri["packs"] = files;
        ri["packs_sources"] = res.sources;
        ri["pack_stamps"] = json::object();
        stamp_made();
        if (!layout.empty()) ri["modextra_layout"] = layout;
        save();
    } else if (!stale.empty()) {
        // (packstamp) the same set of sources; packs made for another release's format: those made again, from the same ROMs
        for (const std::string& w : stale_why) res.log.push_back("content\\" + w + ": made again");
        int n_make = 0;
        for (auto& m : pack_makers())
            if (can_make(m) && std::find(stale.begin(), stale.end(), m.file) != stale.end()) n_make++;
        say(Say::Plan, std::to_string(n_make));
        for (auto& m : pack_makers()) {
            if (!can_make(m) || std::find(stale.begin(), stale.end(), m.file) == stale.end()) continue;
            make_pack(m, ri["packs"], ": made for another release's format (its stamp)");
        }
        stamp_made();
        if (!layout.empty()) ri["modextra_layout"] = layout;
        save();
    }
    res.packs_built_for = ri.value("packs_sources", 0u);
    made_reset();                                // (the packs' steps' state: not needed past the packs)

    // 2. the folders: once per source ROM
    if (!ri.contains("folders") || !ri["folders"].is_object()) ri["folders"] = json::object();
    std::vector<std::pair<std::string, std::string>> refreshed;   // (folderdata: (game, path) written this start: their digests, at the end)
    bool any_folder_work = false;
    {
        int n_import = 1;                                       // (and the Redux step below)
        if (reimport || builtin_folders_pending(ri, res.sources)) n_import++;   // (allfolders: the built-ins' folders, below)
        for (auto& f : folder_makers()) {
            if (!R.rom(f.game) || !f.make || (res.sources & f.needs) != f.needs || (f.also && !R.rom(f.also))) continue;
            const json& fr = ri["folders"].contains(f.game) ? ri["folders"][f.game] : json();
            if (reimport || !fr.is_object() || fr.value("state", std::string()) != "done" || fr.value("sha1", std::string()) != sha1_hex(*R.rom(f.game)) ||
                folders_old(f, fr)) { n_import++; any_folder_work = true; }
        }
        say(Say::Plan, std::to_string(n_import));
    }
    Taken taken;
    if (any_folder_work) taken.scan(P.wrestlers);
    bool refolded = false;          // (revdive: a game's folders made again for this release's importer -- Redux's themes again)
    for (auto& f : folder_makers()) {
        auto rom = R.rom(f.game);
        if (!rom || !f.make) continue;
        if ((res.sources & f.needs) != f.needs) continue;     // (another ROM it needs isn't there yet: made when it comes)
        if (f.also && !R.rom(f.also)) continue;
        const std::string sha = sha1_hex(*rom);
        json& fr = ri["folders"][f.game];
        const bool old_format = folders_old(f, fr);
        if (!reimport && fr.is_object() && fr.value("sha1", std::string()) == sha && fr.value("state", std::string()) == "done" && !old_format) continue;
        // (revdive, 2026-11-29) made by an older importer (FolderMaker's format): made again, as reimport.txt would for this game
        if (old_format && !reimport) {
            refolded = true;
            res.log.push_back(std::string(f.game) + ": its folders were made by an older importer -- made again (each still as the game wrote it refreshed in place)");
        }
        const json was = fr.is_object() ? fr : json::object();      // (folderdata: what it wrote before -- its own folders)
        fr = { { "sha1", sha }, { "state", "failed" }, { "when", now_text() } };
        if (was.contains("own")) fr["own"] = was["own"];          // (kept until this run says otherwise: a stop half way loses nothing)
        if (was.contains("folders")) fr["folders"] = was["folders"];
        save();
        const fs::path tmp = P.content / "_import_tmp" / f.game;
        fs::remove_all(tmp, ec);
        fs::create_directories(tmp, ec);
        say(Say::Making, std::string("the wrestlers from ") + game_title(f.game));
        auto made = f.make(R, P, tmp);
        json list = json::array();
        // Changed for new features (Ultimate No Mercy) -- folderdata, 2026-11-26 (requirement: reimport.txt must not duplicate):
        // each wrestler this importer made who has a folder of its own from before (ri_place.h "an importer's own folders") is
        // put in THAT folder -- refreshed in place while it is exactly as the game wrote it, left as it is once the player has
        // changed it -- and only the others (new, or deleted by the player) go in as new folders. Before, every one went in
        // again under a new name (<name>_revenge ...), and his old folder stayed: two of him.
        json own = json::object();
        std::vector<std::pair<std::string, std::string>> fresh;      // (those placed as new folders)
        {
            std::map<std::string, std::vector<fs::path>> by_id;    // (every wrestler folder by its ID: a moved folder is found)
            bool scanned_ids = false;
            const auto find_by_id = [&](const std::string& id) -> std::vector<fs::path> {
                if (!scanned_ids) {
                    scanned_ids = true;
                    std::error_code e1;
                    for (auto it = fs::recursive_directory_iterator(P.wrestlers, fs::directory_options::skip_permission_denied, e1);
                         !e1 && it != fs::recursive_directory_iterator(); it.increment(e1)) {
                        std::error_code e2;
                        if (!it->is_directory(e2)) continue;
                        const std::string leaf = it->path().filename().string();
                        if (leaf.empty() || leaf[0] == '_' || leaf[0] == '.') { it.disable_recursion_pending(); continue; }
                        if (!fs::is_regular_file(it->path() / "wrestler.json", e2)) continue;
                        by_id[folder_id(it->path())].push_back(it->path());
                    }
                }
                const auto b = by_id.find(id);
                return b == by_id.end() ? std::vector<fs::path>() : b->second;
            };
            const json own_was = was.contains("own") && was["own"].is_object() ? was["own"] : json::object();
            for (const auto& m : made) {
                const std::string key = m.first + "/" + m.second;
                const fs::path built = tmp / m.first / m.second;
                const std::string new_id = folder_id(built);
                // (revdive2, 2026-11-29) his folder as this importer makes it and as each older format made it: their digests
                std::map<int, std::map<std::string, Bytes>> older;
                {
                    std::error_code e1;
                    for (auto ft = fs::directory_iterator(tmp / "_older", e1); !e1 && ft != fs::directory_iterator(); ft.increment(e1)) {
                        const int fm = atoi(ft->path().filename().string().c_str());
                        const fs::path at = ft->path() / m.first / m.second;
                        std::error_code e2;
                        if (fm <= 0 || fm >= f.format || !fs::is_directory(at, e2)) continue;
                        for (auto it = fs::recursive_directory_iterator(at, e2); !e2 && it != fs::recursive_directory_iterator(); it.increment(e2)) {
                            Bytes b;
                            std::error_code e3;
                            if (it->is_regular_file(e3) && read_file_if(it->path(), b)) older[fm][it->path().lexically_relative(at).generic_string()] = b;
                        }
                    }
                }
                const std::string built_digest = folder_digest(built);
                std::set<std::string> ours = { built_digest };
                for (const auto& [fm, files] : older) ours.insert(folder_digest(built, files));
                // his folder from before: the record's entry for what the importer made, at its path, else (moved) by its ID;
                // an install from before the record: one of the importer's listed folders with his ID
                fs::path dir; std::string rec_id, rec_sha, rel_was;
                for (auto it = own_was.begin(); it != own_was.end(); ++it)
                    if (it.value().is_object() && it.value().value("made", std::string()) == key) {
                        rel_was = it.key(); rec_id = it.value().value("id", std::string()); rec_sha = it.value().value("sha1", std::string());
                        break;
                    }
                // (vpw64 real-name upgrade: if a wrestler's string_id changed, match his previous folder by his pinned ID)
                if (rel_was.empty() && !new_id.empty()) {
                    for (auto it = own_was.begin(); it != own_was.end(); ++it)
                        if (it.value().is_object() && id_key(it.value().value("id", std::string())) == new_id) {
                            rel_was = it.key(); rec_id = it.value().value("id", std::string()); rec_sha = it.value().value("sha1", std::string());
                            break;
                        }
                }
                if (!rel_was.empty()) {
                    const fs::path at = P.wrestlers / fs::path(rel_was);
                    if (!rec_id.empty() && folder_id(at) == id_key(rec_id)) dir = at;
                    else if (!rec_id.empty()) {
                        const std::vector<fs::path> all = find_by_id(id_key(rec_id));
                        for (const fs::path& d : all) if (folder_digest(d) == rec_sha) { dir = d; break; }
                        if (dir.empty() && !all.empty()) dir = all.front();
                    }
                } else if (was.contains("folders") && was["folders"].is_array() && !new_id.empty()) {
                    // (this importer ran here before the record was kept: his folder is the one with his ID, wherever it is
                    //  now -- one the same as what it makes now first)
                    const std::vector<fs::path> all = find_by_id(new_id);
                    for (const fs::path& d : all) if (ours.count(folder_digest(d))) { dir = d; break; }   // (revdive2: or an older format's)
                    if (dir.empty() && !all.empty()) dir = all.front();
                    if (!dir.empty()) rec_id = folder_id_text(dir);
                }
                if (dir.empty()) {            // (new, or the player deleted his folder: made again, as a new folder)
                    if (!rel_was.empty()) res.log.push_back(key + ": his folder isn't there (deleted): made again");
                    fresh.push_back(m);
                    continue;
                }
                const std::string rel = fs::relative(dir, P.wrestlers).generic_string();
                const std::string now = folder_digest(dir);
                // (no record: the game's own when it is exactly what this importer makes, or (revdive2) what one of an older format made)
                const bool unchanged = !rec_sha.empty() ? now == rec_sha : ours.count(now) > 0;
                if (!unchanged) {
                    // the player's now: never written over -- and no second one of him
                    report.push_back(rel + (rec_sha.empty() ? ": not the same as an import now or by an earlier version (changed) -- left exactly as it is (not imported again)"
                                                            : ": changed since the game wrote it -- left exactly as it is (not imported again)"));
                    // (revdive2, 2026-11-29) a folder kept while this release's importer makes some of its files otherwise: each such
                    // file of this release beside the player's as <file>.new, said with an ADDED line (arcade_defaults.cpp's rule for
                    // a default the player changed) -- once: one there with the same bytes isn't written again
                    std::set<std::string> differs;
                    for (const auto& [fm, files] : older) for (const auto& [name, b] : files) differs.insert(name);
                    for (const std::string& name : differs) {
                        Bytes nb, have, side_was;
                        const fs::path to = dir / fs::path(name);
                        if (!read_file_if(built / fs::path(name), nb) || (read_file_if(to, have) && have == nb)) continue;
                        fs::path side = to; side += ".new";
                        if (read_file_if(side, side_was) && side_was == nb) continue;
                        try { write_file(side, nb); }
                        catch (const std::exception& ex) { report.push_back(rel + "/" + name + ".new: not written -- " + ex.what()); continue; }
                        const std::string shown = "wrestlers\\" + fs::path(rel).make_preferred().string() + "\\" + fs::path(name).make_preferred().string();
                        report.push_back(shown + ".new: this version's, beside your own " + shown + " (you changed his folder: it is kept as it is)");
                        say(Say::Added, shown + ".new, this version's -- your own " + shown + " (you changed his folder) is kept as it is");
                    }
                    own[rel] = { { "made", key }, { "id", rec_id }, { "sha1", rec_sha } };
                    list.push_back(rel);
                    std::error_code e3; fs::remove_all(built, e3);
                    continue;
                }
                std::string wrong;
                bool refreshed_ok = true;
                if (rec_sha.empty() && now == built_digest) { std::error_code e3; fs::remove_all(built, e3); }   // (an older install's folder, the same as made now: kept)
                else if (!refresh_folder(built, dir, rec_id, wrong)) { refreshed_ok = false; report.push_back(rel + ": not refreshed -- " + wrong); }
                if (!refreshed_ok) {
                    own[rel] = { { "made", key }, { "id", rec_id }, { "sha1", rec_sha } };
                    list.push_back(rel);
                    std::error_code e3; fs::remove_all(built, e3);
                    continue;
                }
                std::string final_rel = rel;
                // (vpw64 real-name upgrade: if an unchanged folder still sat at its old default name under the same collection, rename cleanly)
                if (rel != key && dir.parent_path() == P.wrestlers / fs::path(m.first)) {
                    const fs::path dst = P.wrestlers / fs::path(key);
                    std::error_code er;
                    if (!fs::exists(dst, er)) {
                        fs::rename(dir, dst, er);
                        if (!er) final_rel = key;
                    }
                }
                own[final_rel] = { { "made", key }, { "id", rec_id }, { "sha1", "" } };     // (its digest: at the end of the start)
                list.push_back(final_rel);
                refreshed.push_back({ f.game, final_rel });
            }
        }
        // (startup 2026-11-19: the whole batch at once -- its own IDs reserved first, only a clashing man renumbered: ri_place.h)
        const size_t report_was = report.size();
        const std::vector<PlaceResult> placed = place_batch(tmp, fresh, P.wrestlers, f.game, taken, report);
        for (size_t k = report_was; k < report.size(); k++) say(Say::Note, report[k]);   // (startup: a rename or a new ID, in the list too)
        for (size_t i = 0; i < fresh.size(); i++) {
            const PlaceResult& pr = placed[i];
            if (pr.placed) {
                const std::string rel = fs::relative(pr.where, P.wrestlers).generic_string();
                list.push_back(rel);
                own[rel] = { { "made", fresh[i].first + "/" + fresh[i].second }, { "id", folder_id_text(pr.where) }, { "sha1", "" } };
                refreshed.push_back({ f.game, rel });
            }
            else report.push_back(fresh[i].first + "\\" + fresh[i].second + ": not imported -- " + pr.note);
        }
        fr["own"] = own;
        fs::remove_all(tmp, ec);
        // (rostertags, 2026-11-21) the game's rivals into its collection (aki_import.py / wm2k_import.py: the handler's
        // rivals.json as it is -- Revenge's men's real feuds, WrestleMania 2000's own Rival 1-3), never over one there
        {
            const std::string g = f.game;
            const char* col = g == "revenge" ? "Revenge" : g == "wm2000" ? "WrestleMania 2000" : nullptr;
            const fs::path to = col ? P.wrestlers / col / "rivals.json" : fs::path();
            Bytes rv;
            if (col && !list.empty() && !fs::exists(to, ec) && read_file_if(P.data / "handlers" / g / "rivals.json", rv)) {
                write_file(to, rv);
                res.log.push_back(std::string("wrote wrestlers\\") + col + "\\rivals.json");
            }
        }
        fr["state"] = "done"; fr["folders"] = list;
        if (f.format != 1) fr["format"] = f.format;          // (revdive: 1, every maker's first, isn't written -- records as before)
        res.changed = true;
        res.log.push_back(strf("%s: %zu wrestler folders imported", f.game, list.size()));
        say(Say::Added, strf("%zu wrestler%s from %s (wrestlers\\)", list.size(), list.size() == 1 ? "" : "s", game_title(f.game)));
        say(Say::Step, "");
        save();
    }

    // 2b. (allfolders 2026-11-26) a folder for every built-in Superstar of the games there -- No Mercy's 64, the Revenge ports,
    //  WrestleMania 2000's and No Mercy Plus's built-ins (ri_builtins.h) -- after the imports, so theirs are placed as always.
    //  Once per source game; a man with a folder anywhere already is left as he is.
    {
        const bool pending = reimport || builtin_folders_pending(ri, res.sources);
        if (pending) say(Say::Making, "the built-in Superstars' folders");
        const BuiltinFoldersResult b = builtin_folders(P, R, ri, reimport, save, res.log, report);
        if (b.ran) res.changed = true;
        if (b.written) say(Say::Added, strf("folders for %d built-in Superstar%s (wrestlers\\)", b.written, b.written == 1 ? "" : "s"));
        if (pending) say(Say::Step, "");
    }

    // 3. Revenge Redux's themes into the folders already there (a patch added later; reduxthemes.py)
    {
        nlohmann::ordered_json sec = rec.contains("redux_themes") ? nlohmann::ordered_json::parse(rec["redux_themes"].dump()) : nlohmann::ordered_json::object();
        auto save_sec = [&]() { rec["redux_themes"] = json::parse(sec.dump()); save(); };
        // (folderdata 2026-11-26) a re-import puts the importer's own theme back into the folders it refreshes: Redux's goes in
        //  again (its own rule: only over the importer's theme or its own). And a folder Redux writes into that was still
        //  exactly as the game wrote it is the game's still (its digest made again below); one the player changed stays his.
        if (reimport && sec.is_object() && sec.contains("state")) sec["state"] = "again (reimport.txt)";
        // (revdive, 2026-11-29) and so does a game's import made again for this release's importer (FolderMaker's format)
        else if (refolded && sec.is_object() && sec.contains("state")) sec["state"] = "again (folders made again by this release's importer)";
        // Changed for new features (Ultimate No Mercy) -- starthang, 2026-11-29: whether a folder Redux writes into was still
        // exactly as the game wrote it is decided for that folder alone, just before Redux writes there (redux_themes_apply's
        // before_write). Before, every importer's folder was read through first -- folder_digest opens and hashes each of their
        // files, about 7,700 for Revenge's and WrestleMania 2000's men -- on every start that came this far, also when Redux's
        // step then had nothing to do (QA copies; a player's second start, while the runtime's stored ROM copy counted as a new
        // input: main.cpp standalone_select_rom; any start with a new or changed input). From a hard disk the files weren't
        // cached for, with other work on it, that was minutes of start-up with no window and nothing said (QA runs 2026-11-29
        // _091742, _110513, _115121: 5-6 minutes and more after "progress 0/1"). The same folders count as clean as before:
        // Redux writes each folder once, and nothing else writes into the wrestler folders between here and its write.
        std::set<std::string> clean;                                  // (the importers' folders unchanged before Redux's step)
        const auto look_before_write = [&](const std::string& rel) {
            const bool fresh_now = std::any_of(refreshed.begin(), refreshed.end(), [&](const auto& x) { return x.second == rel; });
            std::optional<std::string> now;                       // (its digest, made once, only if a record asks for it)
            for (auto gi = ri["folders"].begin(); gi != ri["folders"].end(); ++gi)
                if (gi.value().is_object() && gi.value().contains("own") && gi.value()["own"].is_object() && gi.value()["own"].contains(rel)) {
                    const std::string want = gi.value()["own"][rel].value("sha1", std::string());
                    if (!fresh_now && !want.empty() && !now) now = folder_digest(P.wrestlers / fs::path(rel));
                    if (fresh_now || (!want.empty() && *now == want)) clean.insert(rel);
                }
        };
        // (starthang, 2026-11-29) said only when the step has work to do: a Making line opens the status window (say(): only
        //  real work opens it), and a start that came this far with Redux's themes done already showed it for nothing
        if (redux_themes_pending(R, sec)) say(Say::Making, "the Revenge Redux themes");
        ReduxResult rr = redux_themes_apply(P.wrestlers, R, sec, save_sec, look_before_write);
        if (rr.ran) { res.changed = true; for (auto& l : rr.log) report.push_back(l); }
        for (const std::string& rel : rr.wrote)
            if (clean.count(rel))
                for (auto gi = ri["folders"].begin(); gi != ri["folders"].end(); ++gi)
                    if (gi.value().is_object() && gi.value().contains("own") && gi.value()["own"].is_object() && gi.value()["own"].contains(rel)) refreshed.push_back({ gi.key(), rel });
        if (rr.done) say(Say::Added, strf("Revenge Redux themes for %d wrestler%s", rr.done, rr.done == 1 ? "" : "s"));
        say(Say::Step, "");
    }

    // 3b. (folderdata 2026-11-26) the digest of every folder the game wrote into this start (imported, refreshed, Redux's theme):
    //  what a later re-import compares with -- the same, the game's still; anything else, the player's (ri_place.h)
    if (!refreshed.empty()) {
        for (const auto& [g, rel] : refreshed) {
            json& fr = ri["folders"][g];
            if (fr.is_object() && fr.contains("own") && fr["own"].is_object() && fr["own"].contains(rel)) fr["own"][rel]["sha1"] = folder_digest(P.wrestlers / fs::path(rel));
        }
        save();
    }

    // 4. the player's report: every rename, every theme kept (appended: a record of each start that imported)
    if (!report.empty()) {
        Bytes old;
        read_file_if(P.content / "import_report.txt", old);
        std::string text(old.begin(), old.end());
        text += "== " + now_text() + "\n";
        for (auto& l : report) text += l + "\n";
        write_file(P.content / "import_report.txt", text);
    }
    return res;
}

}  // namespace ri
