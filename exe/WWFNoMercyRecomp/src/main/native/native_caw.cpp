// native_caw.cpp -- Extended CAW parts: the hooks' bodies. The only file that knows both the game (nm::, native::)
// and the library (caw::). What it decides is decided by caw_ext_parts / caw_host, which are tested without the game.
#include "native_caw.h"
#include "native_qa_cli.h"
#include "caw_ext_parts.h"
#include "caw_host.h"
#include "lift_call.h"
#include "native_rom_direct.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "nm_globals.h"
#include "native_direct_call.h"
#include "native_roster.h"

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <mutex>
#include <span>

int arcade_key_down_native(int scancode);
void arcade_quit_native();
void arcade_view_request_shot(const std::string& path);
bool arcade_view_shot_pending();

namespace native {
namespace logic_core_detail {
void inject_press(uint16_t bits);
}
s32 roster_record(s32 ord, s32 c);
s32 roster_moves(s32 ord);
void roster_save_one(s32 id_arg);
void parts_unpack_host(s32 src, u8 dst[0x40]);
s32 wh_slot_superstar(s32 slot);
void wh_clear_slot_loaded(s32 slot);

namespace {

constexpr size_t kMenuLabelChars = 18;        // fits inside Edit Superstar's gold row bar without touching the scrollbar
constexpr u32 kPackedLooksAt = 0x31u;         // a costume record's packed looks (gea_pack_looks_into_record_host)

caw::CawPartRegistry g_reg;
caw::CawBindings g_saved;                     // the save's wrestlers: written to <save>.caw.json
caw::CawBindings g_folders;                   // folder wrestlers': read from their wrestler.json, never written
caw::CawEditor g_ed;
bool g_loaded = false, g_on = false, g_saved_dirty = false, g_ed_has_record = false, g_ed_has_looks = false;
u32 g_ed_looks_buf = 0u;
bool g_counting = false, g_pack_guard = false;
caw::CawResolved g_pending;
bool g_pending_ok = false;
std::array<bool, 64> g_slot_overlay{};
struct ListNow { s32 part = -1, group = -1; u32 stock = 0, builder = 0; } g_list;
struct GamePickState {
    bool active = false;
    bool is_stock = true;
    s32 part = -1;
    s32 selected_idx = 0;
    caw::CawSource selected_src = caw::CawSource::NoMercy;
} g_game_pick;
std::mutex g_hud_lock;
NativeCawHud g_hud;
std::atomic<int> g_request{ 0 };

// Automated --qa-caw sweep override state (inactive unless --qa-caw is passed on CLI).
bool g_qa_override_active = false;
bool g_qa_build_seen = false;
caw::CawLooks g_qa_override_looks{};
caw::CawExtLooks g_qa_override_ext{};

void say(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    fprintf(stderr, "[caw] ");
    vfprintf(stderr, fmt, ap);
    fprintf(stderr, "\n");
    fflush(stderr);
    va_end(ap);
}
caw::CawLooks looks_of(const u8* un) { return caw::looks_from_unpacked(std::span<const u8>(un, 0x3F)); }
const caw::CawBinding* binding_of(const caw::CawLooks& l) {
    const caw::CawBinding* b = g_saved.find_binding(l);
    return (b && b->ext.any()) ? b : g_folders.find_binding(l);
}
u32 desc_of(s32 slot) { return nm::addr::model_slot_records + (u32)(slot * 0x270); }

// Whether a costume record other than the edited one has exactly these looks (it would be drawn with the edited
// costume's parts too): the save's wrestlers, built-in extension wrestlers (e.g. No Mercy Plus V3), then the folders'.
bool looks_in_records(const caw::CawLooks& l, bool but_edited) {
    u8 un[0x40];
    auto check_ord = [&](s32 ord) -> bool {
        const u32 id = roster_ord_to_id(ord);
        for (s32 c = 0; c < 4; c++) {
            if (but_edited && g_ed.is_open() && (u16)id == g_ed.owner() && (u8)c == g_ed.costume()) continue;
            const u32 rec = (u32)roster_record(ord, c);
            if (!rec || (nm::ref<u8>(rec + kPackedLooksAt + 0x16u) & 0x80u)) continue;      // (none; or a key, not looks)
            std::memset(un, 0, sizeof un);
            parts_unpack_host((s32)(rec + kPackedLooksAt), un);
            if (looks_of(un) == l) return true;
        }
        return false;
    };
    for (s32 ord = 1; ord <= 0x65; ord++) {                       // (created superstars are ordinals 0x54-0x65)
        if (ord >= 0x54 && static_cast<u32>(nm::edit_records()) == 0u) break;      // (their records are not loaded)
        if (check_ord(ord)) return true;
    }
    s32 ext0 = 0, ext_end = 0;
    roster_ext_builtin_range(ext0, ext_end);
    for (s32 ord = ext0; ord < ext_end; ord++) {
        if (check_ord(ord)) return true;
    }
    return false;
}
bool looks_taken(const caw::CawLooks& l) {
    if (looks_in_records(l, true)) return true;
    return arcade_caw_looks_in_folders(l.v.data(), g_ed.owner(), g_ed.costume());
}

void load_once() {
    if (g_loaded) return;
    g_loaded = true;
    if (const char* e = getenv("WCW_CAW_PARTS"); e && e[0] == '0') { say("off (WCW_CAW_PARTS=0)"); return; }
    const std::filesystem::path root = arcade_caw_root();
    const caw::CawLoadReport rep = g_reg.load(root);
    for (const std::string& line : rep.log) say("%s", line.c_str());
    g_on = g_reg.total_parts() != 0;
    say("%zu parts in %d packs (%d duplicates folded, %d errors)%s", g_reg.total_parts(), rep.packs, rep.duplicates, rep.errors,
        g_on ? "" : ": nothing to offer, the editor is as it was");
    if (!g_on) return;
    caw::Bytes text;
    if (caw::read_file(root / "editor_map.json", text))
        g_ed.map_from_json(std::string_view(reinterpret_cast<const char*>(text.data()), text.size()));
    // the folder wrestlers' parts ("caw_parts" in wrestler.json), bound to the looks they sit over
    for (const ArcadeCawFolderParts& f : arcade_caw_folder_parts()) {
        caw::CawExtLooks ext;
        std::vector<std::string> missing;
        std::string err;
        if (!g_reg.ext_from_json(f.json, ext, &missing, &err)) { say("%s costume %d: \"caw_parts\" not read: %s", f.sid.c_str(), f.costume, err.c_str()); continue; }
        for (const std::string& uid : missing) say("%s costume %d: part %s is not in the library: left off", f.sid.c_str(), f.costume, uid.c_str());
        for (int c = 0; c < caw::kCategories; c++) if (ext.part[size_t(c)]) g_reg.complete_set(ext, static_cast<caw::CawCategory>(c));
        if (!ext.any()) continue;
        caw::CawLooks l;
        std::copy(f.looks.begin(), f.looks.end(), l.v.begin());
        const caw::CawLooks was = l;
        g_folders.bind_unique(l, ext, g_reg, f.id, f.costume);
        if (!(l == was)) say("%s costume %d: another folder costume has the same \"looks\" and other parts: give one of them a different colour for something it does not wear", f.sid.c_str(), f.costume);
    }
    caw_sidecar_load();
}

}  // namespace

// ---- B1: before the game's builder -------------------------------------------------------------------------------
// Returns the looks the builder gets: `looks` itself, or `clean` (every token replaced by a stock number). Readies
// the overlay for B2.
const u8* caw_build_begin(s32 slot, const u8* looks, u8 clean[0x40], bool editor_buffer) {
    load_once();
    g_pending_ok = false;
    if (!g_on || looks == nullptr) return looks;
    const s32 s = (s32)(s16)slot;
    if (s >= 0 && (size_t)s < g_slot_overlay.size() && g_slot_overlay[(size_t)s]) {
        arcade_wrestler_model_loaded_native(desc_of(s));          // the slot is built again: its earlier overlay's files are done
        g_slot_overlay[(size_t)s] = false;
    }
    if (g_qa_override_active && s == 0) {
        std::memset(clean, 0, 0x40);
        caw::looks_to_unpacked(g_qa_override_looks, std::span<u8>(clean, 0x3F));
        g_pending_ok = g_reg.resolve(g_qa_override_looks, g_qa_override_ext, g_pending);
        g_qa_build_seen = true;
        return clean;
    }
    const caw::CawLooks l = looks_of(looks);
    caw::CawLooks cl = l;
    caw::CawExtLooks ext{};
    bool mine_done = false;
    if (g_ed.is_open()) {
        const caw::CawMine mine = editor_buffer ? caw::CawMine::Certain
            : ((u16)wh_slot_superstar(s) == g_ed.owner() ? caw::CawMine::SameOwner : caw::CawMine::Unknown);
        // (a costume whose looks were not at hand when the editor opened: its saved parts, taken up now)
        if (mine != caw::CawMine::Unknown && !g_ed.ext().any()) {
            const caw::CawBinding* b = binding_of(l);
            if (b && b->ext.any() && b->owner == g_ed.owner() && b->costume == g_ed.costume()) {
                const caw::CawMenuFilter keep = g_ed.filter();
                g_ed.open(&g_reg, b->owner, b->costume, l, &b->ext);
                g_ed.filter() = keep;
            }
        }
        caw::CawDecoded d;
        if (g_ed.decode(l, mine, d)) { cl = d.clean; ext = d.ext; mine_done = true; }
    }
    if (!mine_done) if (const caw::CawBinding* b = binding_of(l)) ext = b->ext;
    if (!(cl == l)) {
        std::memcpy(clean, looks, 0x40);
        caw::looks_to_unpacked(cl, std::span<u8>(clean, 0x3F));
        looks = clean;
    }
    if (ext.any()) {
        g_pending_ok = g_reg.resolve(cl, ext, g_pending);
        for (const std::string& note : g_pending.notes) say("slot %d: %s", s, note.c_str());
    }
    return looks;
}

// ---- B2: after the game's builder, before the skeleton reads the descriptor ------------------------------------------
void caw_build_overlay(s32 slot) {
    if (!g_pending_ok) return;
    g_pending_ok = false;
    const s32 s = (s32)(s16)slot;
    if (arcade_caw_overlay_native(lift_rdram, desc_of(s), g_pending)) {
        if (s >= 0 && (size_t)s < g_slot_overlay.size()) g_slot_overlay[(size_t)s] = true;
        // If an extended FrontHair set head_tex (0x24C) while head_pal (0x24E) was left 0
        // (e.g. bald/short hairstyle where max_front_hair == 0), supply No Mercy's hair-colour head_pal.
        auto desc = nm::view::CostumeDescriptorView(desc_of(s));
        if (desc.head_tex() != 0 && desc.head_pal() == 0) {
            const s32 fc = static_cast<s8>(static_cast<u8>(desc.facial_color()));
            desc.head_pal() = nm::ref<u16>(nm::addr::part_head_pal_table + static_cast<u32>(fc * 2));
        }
    } else {
        say("slot %d: the extended parts could not be put on: the stock parts under them are shown", s);
    }
}

// Resolves a No Mercy CAW appearance menu part index (4..26) to its CawCategory directly
// via No Mercy's own part_edit_looks_slot_table (so every part list works immediately on first open
// without waiting for editor_map.json self-learning).
std::optional<caw::CawCategory> category_of_editor_part(s32 part, s32 group) {
    if (const auto mapped = g_ed.list_category(part, group)) return mapped;
    if (part < 4 || part >= 27) return std::nullopt;
    const s32 looks_slot = *P<s32>(nm::addr::part_edit_looks_slot_table + (u32)((part - 4) * 4));
    if (looks_slot < 0 || looks_slot >= 21) return std::nullopt;
    const auto cat = caw::category_from_looks_offset(looks_slot * 3);
    if (!cat || !caw::token_first(*cat)) return std::nullopt;
    return cat;
}

// ---- P1-P3: the part lists ---------------------------------------------------------------------------------------------
bool caw_list_wants_count() { return g_on && g_ed.is_open() && !g_counting; }
CawCounting::CawCounting() { g_counting = true; }
CawCounting::~CawCounting() { g_counting = false; }
void caw_list_stock_entry(s32 part, s32 group, u8 id) {
    if (g_on && !g_counting && g_ed.is_open()) g_ed.list_stock_entry(part, group, id);
}
// `past`: how far past the game's own entries the wanted one is; `stock_count`: how many of those there are.
bool caw_list_past_end_host(s32 part, s32 group, s32 stock_count, s32 past, u8* out, size_t cap) {
    if (!g_on || !g_ed.is_open() || !out || cap < 3u || past < 0) return false;
    if (g_game_pick.active && g_game_pick.is_stock) return false;
    const auto cat = category_of_editor_part(part, group);
    if (!cat) return false;
    uint8_t token = 0;
    std::string label;
    const size_t max_chars = std::min<size_t>(kMenuLabelChars, cap - 3u);
    if (!g_ed.list_entry(*cat, (size_t)past, max_chars, token, label)) return false;
    if (g_game_pick.active && !g_game_pick.is_stock) {
        const caw::CawExtPart* p = g_reg.at(*cat, (size_t)past, g_ed.filter());
        if (p) label = caw::menu_label(p->label, max_chars);
    }
    out[0] = token;
    out[1] = 0u;
    for (size_t i = 0; i < label.size() && 2u + i + 1u < cap; i++) out[2u + i] = (u8)label[i];
    out[std::min<size_t>(2u + label.size(), cap - 1u)] = 0u;
    if (g_list.part != part || g_list.group != group) {
        g_list.part = part; g_list.group = group; g_list.stock = (u32)stock_count;
        g_list.builder = nm::ref<u32>(nm::addr::scroll_list_row_builder);
    }
    return true;
}
bool caw_list_past_end(s32 part, s32 group, s32 stock_count, s32 past, u32 out) {
    if (!g_on || !g_ed.is_open()) return false;
    if (g_counting) {
        g_list.part = part; g_list.group = group; g_list.stock = (u32)stock_count;
        g_list.builder = nm::ref<u32>(nm::addr::scroll_list_row_builder);
        return false;
    }
    u8 buf[0x40] = {};
    if (!caw_list_past_end_host(part, group, stock_count, past, buf, sizeof(buf))) return false;
    nm::view::BytePairView(P<void>(out)).b0() = buf[0];
    nm::view::BytePairView(P<void>(out)).b1() = buf[1];
    for (size_t i = 0; i < sizeof(buf) - 2u; i++) {
        *P<u8>(out + 2u + (u32)i) = buf[2u + i];
        if (buf[2u + i] == 0u) break;
    }
    return true;
}
s32 caw_list_extra_count(s32 part, s32 group) {
    if (!g_on || !g_ed.is_open()) return 0;
    if (g_game_pick.active && g_game_pick.is_stock) return 0;
    const auto cat = category_of_editor_part(part, group);
    return cat ? (s32)g_ed.list_count(*cat) : 0;
}
void caw_list_opened(s32 part, s32 group, s32 stock_count) {
    if (!g_on || !g_ed.is_open()) return;
    g_list.part = part;
    g_list.group = group;
    g_list.stock = (u32)std::max<s32>(0, stock_count);
    g_list.builder = nm::addr::menu_effect_callback_addr;
}
bool caw_is_part_token(s32 part, u8 id_byte) {
    if (!g_on || !g_ed.is_open()) return false;
    const auto cat = category_of_editor_part(part, 0);
    return cat ? caw::is_token(*cat, id_byte) : false;
}
bool caw_find_option_host(s32 part, u8 id_byte, u8* out, size_t cap) {
    if (!g_on || !g_ed.is_open() || !out || cap < 4u) return false;
    const auto cat = category_of_editor_part(part, 0);
    if (!cat || !caw::is_token(*cat, id_byte)) return false;
    caw::CawPartId pid = g_ed.part_of(*cat, id_byte);
    if (!pid) pid = g_ed.ext()[*cat];
    const caw::CawExtPart* p = pid ? g_reg.find(*cat, pid) : nullptr;
    const size_t max_chars = std::min<size_t>(kMenuLabelChars, cap - 4u);
    const std::string label = p ? caw::menu_label(caw::tagged_label(p->source, p->label), max_chars) : std::string("IMPORTED PART");
    out[0] = 0u;   // group 0
    out[1] = 0u;   // mask
    out[2] = 0u;   // extra (0 = no stock conflict list)
    for (size_t i = 0; i < label.size() && 3u + i + 1u < cap; i++) out[3u + i] = (u8)label[i];
    out[std::min<size_t>(3u + label.size(), cap - 1u)] = 0u;
    return true;
}
s32 caw_selected_index_for_token(s32 part, s32 group, u8 id_byte, s32 stock_visible) {
    if (!g_on || !g_ed.is_open()) return 0;
    const auto cat = category_of_editor_part(part, group);
    if (!cat || !caw::is_token(*cat, id_byte)) return 0;
    caw::CawPartId pid = g_ed.part_of(*cat, id_byte);
    if (!pid) pid = g_ed.ext()[*cat];
    if (!pid) return 0;
    const auto idx = g_reg.index_of(*cat, pid, g_ed.filter());
    return idx ? (stock_visible + (s32)*idx) : 0;
}

// ---- G2, G3: the scroll list's length ------------------------------------------------------------------------------------
void caw_list_fix_items() {
    if (!g_on || !g_ed.is_open() || g_list.part < 0) return;
    if (nm::ref<u32>(nm::addr::scroll_list_row_builder) != g_list.builder) return;      // another list is on screen
    const auto cat = category_of_editor_part(g_list.part, g_list.group);
    if (!cat) return;
    const s32 extra = (s32)g_ed.list_count(*cat);
    const s32 items = nm::scroll_list_items();
    if (extra <= 0 || items != (s32)g_list.stock) return;                               // not this list, or already widened
    nm::scroll_list_items() = items + extra;                                            // VERIFY (audit 9.4): storage width
    if (items + extra > nm::scroll_list_rows()) nm::scroll_list_overflows() = 1;
}

// ---- Two-step CAW Game-Filter Picker (Arena Picker style) ---------------------------------------------------------------
namespace {
constexpr caw::CawSource kGamePickOrder[] = {
    caw::CawSource::NoMercyPlus,
    caw::CawSource::WM2000,
    caw::CawSource::Revenge,
    caw::CawSource::VPW2,
    caw::CawSource::WorldTour,
    caw::CawSource::VPW64,
    caw::CawSource::BaddBlood,
    caw::CawSource::Custom,
};
const char* game_pick_short_name(caw::CawSource s) {
    switch (s) {
    case caw::CawSource::NoMercy:     return "WWF NO MERCY";
    case caw::CawSource::NoMercyPlus: return "NO MERCY PLUS";
    case caw::CawSource::WM2000:      return "WM 2000";
    case caw::CawSource::Revenge:     return "WCW REVENGE";
    case caw::CawSource::VPW2:        return "VPW 2";
    case caw::CawSource::WorldTour:   return "WORLD TOUR";
    case caw::CawSource::VPW64:       return "VPW 64";
    case caw::CawSource::BaddBlood:   return "BADD BLOOD";
    default:                          return "CUSTOM";
    }
}
std::vector<caw::CawSource> game_pick_sources_for(s32 part) {
    std::vector<caw::CawSource> out;
    if (!g_on || !g_ed.is_open()) return out;
    const auto cat = category_of_editor_part(part, 0);
    if (!cat) return out;
    for (caw::CawSource src : kGamePickOrder) {
        caw::CawMenuFilter f;
        f.source = src;
        f.skeleton = caw::CawSkeleton::NoMercy;
        if (g_reg.count(*cat, f) > 0) out.push_back(src);
    }
    return out;
}
}  // namespace

bool caw_game_picker_available(s32 part) {
    return !game_pick_sources_for(part).empty();
}
s32 caw_game_picker_count(s32 part) {
    const auto srcs = game_pick_sources_for(part);
    return srcs.empty() ? 0 : (1 + (s32)srcs.size());
}
s32 caw_game_picker_initial_index(s32 part, u8 cur_val) {
    const auto cat = category_of_editor_part(part, 0);
    if (!cat || !caw::is_token(*cat, cur_val)) return 0;
    caw::CawPartId pid = g_ed.part_of(*cat, cur_val);
    if (!pid) pid = g_ed.ext()[*cat];
    const caw::CawExtPart* p = pid ? g_reg.find(*cat, pid) : nullptr;
    if (!p) return 0;
    const auto srcs = game_pick_sources_for(part);
    for (size_t i = 0; i < srcs.size(); i++) {
        if (srcs[i] == p->source) return 1 + (s32)i;
    }
    return 0;
}
bool caw_game_picker_label(s32 part, s32 index, u8* out, size_t cap) {
    if (!out || cap < 2u) return false;
    const char* name = "WWF NO MERCY";
    if (index > 0) {
        const auto srcs = game_pick_sources_for(part);
        if ((size_t)(index - 1) >= srcs.size()) return false;
        name = game_pick_short_name(srcs[(size_t)(index - 1)]);
    }
    size_t n = std::strlen(name);
    if (n >= cap) n = cap - 1u;
    std::memcpy(out, name, n);
    out[n] = 0u;
    return true;
}
void caw_game_picker_select(s32 part, s32 index) {
    const auto srcs = game_pick_sources_for(part);
    g_game_pick.active = true;
    g_game_pick.part = part;
    if (index <= 0 || (size_t)(index - 1) >= srcs.size()) {
        g_game_pick.is_stock = true;
        g_game_pick.selected_idx = 0;
        g_game_pick.selected_src = caw::CawSource::NoMercy;
        g_ed.filter().source.reset();
    } else {
        g_game_pick.is_stock = false;
        g_game_pick.selected_idx = index;
        g_game_pick.selected_src = srcs[(size_t)(index - 1)];
        g_ed.filter().source = g_game_pick.selected_src;
    }
    g_ed.filter().skeleton = caw::CawSkeleton::NoMercy;
}
void caw_game_picker_clear() {
    g_game_pick = GamePickState{};
    g_ed.filter().source.reset();
    g_ed.filter().skeleton = caw::CawSkeleton::NoMercy;
}
bool caw_game_picker_is_active() { return g_game_pick.active; }
bool caw_game_picker_imported_only() { return g_game_pick.active && !g_game_pick.is_stock; }
s32 caw_game_picker_selected_index() { return g_game_pick.selected_idx; }
bool caw_game_picker_selected_label(u8* out, size_t cap) {
    if (!out || cap < 2u || !g_game_pick.active) return false;
    const char* name = game_pick_short_name(g_game_pick.selected_src);
    size_t n = std::strlen(name);
    if (n >= cap) n = cap - 1u;
    std::memcpy(out, name, n);
    out[n] = 0u;
    return true;
}

// ---- E1, E2: the editor ------------------------------------------------------------------------------------------------------
// `looks_buf`: the editor's unpacked looks in game memory, or 0 if not known here.
void caw_editor_open(s32 id, s32 costume, u32 looks_buf, bool has_record) {
    load_once();
    if (!g_on) return;
    u8 un[0x40]{};
    caw::CawLooks l{};
    if (looks_buf) { for (u32 i = 0; i < 0x3Fu; ++i) un[i] = *P<u8>(looks_buf + i); l = looks_of(un); }
    const caw::CawBinding* b = looks_buf ? binding_of(l) : nullptr;
    caw::CawMenuFilter keep = g_ed.filter();
    keep.skeleton = caw::CawSkeleton::NoMercy;  // only show true mix-and-match No Mercy parts (never whole-body swaps)
    g_ed.open(&g_reg, (u16)id, (u8)costume, l, b ? &b->ext : nullptr);
    g_ed.filter() = keep;
    g_game_pick = GamePickState{};
    g_ed_has_record = has_record;
    g_ed_has_looks = (looks_buf != 0u);
    g_ed_looks_buf = looks_buf;
    g_list = ListNow{};
    if (b && looks_buf) {                                         // a token in each field with a part: the lists open on it
        caw::CawLooks t = l;
        g_ed.encode(t);
        caw::looks_to_unpacked(t, std::span<u8>(un, 0x3F));
        for (u32 i = 0; i < 0x3Fu; ++i) *P<u8>(looks_buf + i) = un[i];
    }
}
void caw_editor_ensure_open(s32 id, s32 costume, u32 looks_buf, bool has_record) {
    load_once();
    if (!g_on) return;
    if (!g_ed.is_open() || g_ed.owner() != (u16)id || g_ed.costume() != (u8)costume || (!g_ed_has_looks && looks_buf != 0u && !g_ed.ext().any())) {
        caw_editor_open(id, costume, looks_buf, has_record);
    } else if (looks_buf != 0u) {
        g_ed_looks_buf = looks_buf;
        g_ed_has_looks = true;
    }
}
bool caw_is_editor_looks_addr(u32 addr) {
    if (!g_ed.is_open() || addr == 0u) return false;
    if (addr == static_cast<u32>(nm::ref<s32>(nm::addr::editor_looks))) return true;
    return g_ed_looks_buf != 0u && (addr == g_ed_looks_buf || addr + 0x3Fu == g_ed_looks_buf);
}
void caw_editor_close() {
    g_game_pick = GamePickState{};
    if (!g_ed.is_open()) return;
    g_ed.close();
    g_ed_has_looks = false;
    g_ed_looks_buf = 0u;
    g_list = ListNow{};
}

// ---- K1, K2: the looks are packed ----------------------------------------------------------------------------------------
// Returns the looks to pack: `unpacked` itself, or `clean` when these are the edited costume's (tokens out, its parts
// bound to what is packed).
CawPackGuard::CawPackGuard() { g_pack_guard = true; }
CawPackGuard::~CawPackGuard() { g_pack_guard = false; }
const u8* caw_looks_for_pack(const u8* unpacked, u8 clean[0x40], s32 packed, bool editor_buffer) {
    if (!g_on || g_pack_guard || !g_ed.is_open() || unpacked == nullptr) return unpacked;
    caw::CawLooks l = looks_of(unpacked);
    const bool record = g_ed_has_record && (u32)packed == (u32)nm::edit_costume_record() + kPackedLooksAt;
    bool unique = true;
    if (!g_ed.pack(g_saved, l, (editor_buffer || record) ? caw::CawMine::Certain : caw::CawMine::Unknown, looks_taken, &unique)) return unpacked;
    if (!unique) say("costume %d of 0x%04X wears every accessory, so its looks could not be told apart from a costume with the same looks and other parts: take one accessory off, or change any colour", g_ed.costume(), g_ed.owner());
    std::memcpy(clean, unpacked, 0x40);
    caw::looks_to_unpacked(l, std::span<u8>(clean, 0x3F));
    g_saved_dirty = true;
    return clean;
}

// ---- S1-S4: beside the save ----------------------------------------------------------------------------------------------
void caw_sidecar_save(int group) {
    load_once();
    if (!g_on) return;
    if (g_ed.map_dirty() && caw::write_text_atomic(arcade_caw_root() / "editor_map.json", g_ed.map_json())) g_ed.map_saved();
    if (!g_saved_dirty) return;
    // Bindings whose looks no costume of the group being saved has any more are dropped; the other group's are kept
    // as they are (its records may not be loaded: the created superstars live on the Controller Pak).
    std::map<std::array<uint8_t, caw::kLooksFields>, uint16_t> owner_of;
    for (const caw::CawBinding& b : g_saved.all()) owner_of[b.looks.v] = b.owner;
    g_saved.prune([&](const caw::CawLooks& l) {
        const bool created = (owner_of[l.v] & 0xF00u) == 0xB00u;                // (created superstars' ids are 0xB01 on)
        return (created != (group == 1)) || looks_in_records(l, false);
    });
    const std::filesystem::path p = arcade_caw_sidecar_path();
    std::error_code ec;
    if (g_saved.size() == 0 && !std::filesystem::exists(p, ec)) { g_saved_dirty = false; return; }
    if (caw::write_text_atomic(p, g_saved.to_json(g_reg))) { g_saved_dirty = false; say("%zu costumes' parts written beside the save", g_saved.size()); }
    else say("can't write %s", p.filename().string().c_str());
}
void caw_sidecar_load() {
    if (!g_on) return;
    caw::Bytes text;
    std::string err;
    g_saved.clear();
    g_saved_dirty = false;
    if (!caw::read_file(arcade_caw_sidecar_path(), text)) return;
    if (!g_saved.from_json(std::string_view(reinterpret_cast<const char*>(text.data()), text.size()), g_reg, &err)) say("the save's parts file is not read: %s", err.c_str());
    else say("%zu costumes' parts read with the save", g_saved.size());
}

// Reads a NUL-terminated 7-bit ASCII string from RDRAM, trimming any trailing spaces/control bytes.
static std::string read_rdram_ascii(u32 addr, size_t max_len) {
    std::string out;
    out.reserve(max_len);
    for (size_t i = 0; i < max_len; i++) {
        const u8 ch = nm::ref<u8>(addr + static_cast<u32>(i));
        if (ch == 0u) break;
        if (ch >= 0x20u && ch < 0x7Fu) out.push_back(static_cast<char>(ch));
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

void caw_sync_folders(int group, bool allow_delete) {
    if (group != 0 && group != 1) return;
    if (group == 0 && static_cast<u32>(nm::costume_records()) == 0u) return;
    if (group == 1 && static_cast<u32>(nm::edit_records()) == 0u) return;

    const s32 ord0 = (group == 0) ? 0x41 : 0x54;
    const u16 id0  = (group == 0) ? 0x0A01u : 0x0B01u;

    std::vector<ArcadeCawSlotData> slots;
    slots.reserve(18);
    bool any_occupied = false;

    for (s32 k = 0; k < 18; k++) {
        const s32 ord = ord0 + k;
        ArcadeCawSlotData s{};
        s.slot_id = static_cast<u16>(id0 + k);
        const u32 rec0 = static_cast<u32>(roster_record(ord, 0));
        if (rec0 != 0u) {
            const std::string n0 = read_rdram_ascii(rec0 + static_cast<u32>(nm::field::RosterRecord::name), 20u);
            const std::string sn0 = read_rdram_ascii(rec0 + static_cast<u32>(nm::field::RosterRecord::short_name), 10u);
            if (!n0.empty() || !sn0.empty()) {
                s.occupied = true;
                any_occupied = true;
            }
        }
        slots.push_back(std::move(s));
    }

    // Load CAW part registry + sidecar lazily if any occupied CAW exists and a sidecar is present.
    if (any_occupied && !g_loaded) {
        std::error_code ec;
        if (std::filesystem::is_regular_file(arcade_caw_sidecar_path(), ec)) {
            load_once();
        }
    }

    u8 un[0x40];
    for (s32 k = 0; k < 18; k++) {
        ArcadeCawSlotData& s = slots[static_cast<size_t>(k)];
        if (!s.occupied) continue;
        const s32 ord = ord0 + k;
        for (s32 c = 0; c < 4; c++) {
            const u32 rec = static_cast<u32>(roster_record(ord, c));
            if (rec == 0u) continue;
            auto& dst = s.costumes[static_cast<size_t>(c)];
            dst.name = read_rdram_ascii(rec + static_cast<u32>(nm::field::RosterRecord::name), 20u);
            dst.short_name = read_rdram_ascii(rec + static_cast<u32>(nm::field::RosterRecord::short_name), 10u);
            dst.nick = read_rdram_ascii(rec + static_cast<u32>(nm::field::RosterRecord::nickname), 16u);
            dst.weight = static_cast<int>(nm::ref<u16>(rec + static_cast<u32>(nm::field::RosterRecord::weight)));
            dst.height = static_cast<int>(nm::ref<u8>(rec + 0x4Au));
            dst.music  = static_cast<int>(nm::ref<u8>(rec + 0x4Bu));
            dst.video  = static_cast<int>(nm::ref<u8>(rec + static_cast<u32>(nm::field::RosterRecord::video)));

            std::memset(un, 0, sizeof un);
            parts_unpack_host(static_cast<s32>(rec + kPackedLooksAt), un);
            const caw::CawLooks l = looks_of(un);
            dst.looks = l.v;

            if (g_on) {
                const caw::CawBinding* b = binding_of(l);
                if (b && b->ext.any()) {
                    dst.caw_parts_json = g_reg.ext_to_json(b->ext);
                }
            }
        }
        const u32 mov = static_cast<u32>(roster_moves(ord));
        if (mov != 0u) {
            for (size_t i = 0; i < 216u; i++) {
                s.moveset[i] = nm::ref<u8>(mov + static_cast<u32>(i));
            }
        }
    }

    arcade_caw_folders_sync(slots, allow_delete);
}

void caw_save_builtin_override(uint32_t id, int32_t ord, bool full_record) {
    ArcadeCawSlotData s{};
    s.slot_id = static_cast<uint16_t>(id);
    s.occupied = true;

    const u32 mov = static_cast<u32>(roster_moves(ord));
    if (mov != 0u) {
        for (size_t i = 0; i < 216u; i++) {
            s.moveset[i] = nm::ref<u8>(mov + static_cast<u32>(i));
        }
    }

    if (full_record) {
        u8 un[0x40];
        for (s32 c = 0; c < 4; c++) {
            const u32 rec = static_cast<u32>(roster_record(ord, c));
            if (rec == 0u) continue;
            auto& dst = s.costumes[static_cast<size_t>(c)];
            dst.name       = read_rdram_ascii(rec + static_cast<u32>(nm::field::RosterRecord::name), 20u);
            dst.short_name = read_rdram_ascii(rec + static_cast<u32>(nm::field::RosterRecord::short_name), 10u);
            dst.nick       = read_rdram_ascii(rec + static_cast<u32>(nm::field::RosterRecord::nickname), 16u);
            dst.weight     = static_cast<int>(nm::ref<u16>(rec + static_cast<u32>(nm::field::RosterRecord::weight)));
            dst.height     = static_cast<int>(nm::ref<u8>(rec + 0x4Au));
            dst.music      = static_cast<int>(nm::ref<u8>(rec + 0x4Bu));
            dst.video      = static_cast<int>(nm::ref<u8>(rec + static_cast<u32>(nm::field::RosterRecord::video)));

            std::memset(un, 0, sizeof un);
            parts_unpack_host(static_cast<s32>(rec + kPackedLooksAt), un);
            const caw::CawLooks l = looks_of(un);
            dst.looks = l.v;

            if (g_on) {
                const caw::CawBinding* b = binding_of(l);
                if (b && b->ext.any()) {
                    dst.caw_parts_json = g_reg.ext_to_json(b->ext);
                }
            }
        }
    }

    arcade_save_builtin_override(static_cast<uint16_t>(id), s, full_record);
}

// ---- T1: once a frame, on the game's thread ------------------------------------------------------------------------------
void caw_frame() {
    if (!g_on) return;
    // Edge-triggered keyboard shortcuts while editing a superstar: PgDn (78) next game, PgUp (75) previous, Home (74) all games.
    if (g_ed.is_open()) {
        static bool prev_pgdn = false, prev_pgup = false, prev_home = false;
        const bool pgdn = ::arcade_key_down_native(78) != 0;
        const bool pgup = ::arcade_key_down_native(75) != 0;
        const bool home = ::arcade_key_down_native(74) != 0;
        if (pgdn && !prev_pgdn) g_request.store(1);
        else if (pgup && !prev_pgup) g_request.store(2);
        else if (home && !prev_home) g_request.store(3);
        prev_pgdn = pgdn; prev_pgup = pgup; prev_home = home;
    }
    // the view's requests: the source game filter (it takes effect in the next list opened)
    if (const int what = g_request.exchange(0)) {
        auto& src = g_ed.filter().source;
        int k = src ? static_cast<int>(*src) : -1;
        for (int tries = 0; tries <= caw::kSources; tries++) {
            if (what == 3) { k = -1; break; }
            k += what == 1 ? 1 : -1;
            if (k >= caw::kSources) k = -1;
            if (k < -1) k = caw::kSources - 1;
            if (k < 0) break;
            bool any = false;                                     // (a game with no parts in the library is skipped)
            for (int c = 0; c < caw::kCategories && !any; c++) any = g_reg.counts_by_source(static_cast<caw::CawCategory>(c))[size_t(k)] != 0;
            if (any) break;
        }
        if (k < 0) src.reset(); else src = static_cast<caw::CawSource>(k);
    }
    // what the view shows
    NativeCawHud h;
    h.on = g_ed.is_open();
    if (h.on) {
        h.filter = g_ed.filter().source ? caw::source_name(*g_ed.filter().source) : "All games";
        const auto cat = g_list.part >= 0 ? category_of_editor_part(g_list.part, g_list.group) : std::nullopt;
        if (cat && nm::ref<u32>(nm::addr::scroll_list_row_builder) == g_list.builder) {
            h.title = caw::category_info(*cat).label;
            h.count = (int)g_ed.list_count(*cat);
            const s32 at = nm::scroll_list_cursor() - (s32)g_list.stock;
            if (at >= 0)
                if (const caw::CawExtPart* p = g_reg.at(*cat, (size_t)at, g_ed.filter())) {
                    h.index = at + 1;
                    h.label = caw::tagged_label(p->source, p->label);
                    h.detail = std::string("from ") + p->wrestler + ((p->recolor & caw::kRecolorTint) ? " - takes the colour" : "");
                }
        }
    }
    std::lock_guard<std::mutex> g(g_hud_lock);
    g_hud = std::move(h);
}

// Automated 3D CAW visual QA sweeper (--qa-caw=<cat:count,...> --qa-out=<dir>).
// Runs inside gce_run_editor_frame() once SmackDown Mall is open, cycling through each requested
// imported part on a clean neutral wrestler, capturing front and back 3D engine screenshots,
// writing manifest.json, and exiting cleanly.
void caw_qa_sweep_frame() {
    const auto& cli = native::qa_cli();
    if (cli.caw_spec.empty()) return;

    // Built-in CAW folder sync verification (--qa-caw=folder_sync):
    // creates a CAW in slot 0x0A01 with an imported extended upper-body part, saves it,
    // verifies wrestlers\caw\qa_test_caw\wrestler.json + saves\caw_folders.json,
    // renames it to QA RENAMED CAW and saves again, then exits cleanly.
    if (cli.caw_spec == "folder_sync") {
        static int step = 0;
        if (static_cast<u32>(nm::costume_records()) == 0u) return;
        if (step++ < 30) return;
        if (step == 31) {
            load_once();
            const s32 ord = 0x41; // slot 0x0A01
            auto write_str = [](u32 addr, const char* txt, size_t max_len) {
                size_t i = 0;
                for (; txt[i] && i + 1 < max_len; ++i) nm::ref<u8>(addr + (u32)i) = static_cast<u8>(txt[i]);
                for (; i < max_len; ++i) nm::ref<u8>(addr + (u32)i) = 0u;
            };
            // Copy The Rock's costume 0 looks/moves into slot 0x0A01 as a clean base, then customize.
            const u32 src_rec = static_cast<u32>(roster_record(1, 0));
            const u32 src_mov = static_cast<u32>(roster_moves(1));
            const u32 dst_mov = static_cast<u32>(roster_moves(ord));
            if (src_mov && dst_mov) {
                for (u32 i = 0; i < 0xD8u; ++i) nm::ref<u8>(dst_mov + i) = nm::ref<u8>(src_mov + i);
            }
            for (s32 c = 0; c < 4; ++c) {
                const u32 rec = static_cast<u32>(roster_record(ord, c));
                if (!rec) continue;
                if (src_rec) {
                    for (u32 i = 0; i < 0x4Du; ++i) nm::ref<u8>(rec + i) = nm::ref<u8>(src_rec + i);
                }
                write_str(rec + (u32)nm::field::RosterRecord::name, "QA TEST CAW", 0x15u);
                write_str(rec + (u32)nm::field::RosterRecord::short_name, "QA TEST", 0x0Bu);
                write_str(rec + (u32)nm::field::RosterRecord::nickname, c == 0 ? "THE FOLDER" : "", 0x11u);
                nm::ref<u16>(rec + (u32)nm::field::RosterRecord::weight) = static_cast<u16>(235 + c);
                nm::ref<u8>(rec + 0x4Au) = 73u;
                nm::ref<u8>(rec + 0x4Bu) = 5u;
                nm::ref<u8>(rec + (u32)nm::field::RosterRecord::video) = 5u;
            }
            // Bind an imported upper-body CAW part to costume 0 if the library is loaded.
            if (g_on && g_reg.count(caw::CawCategory::UpperBody) > 0) {
                const caw::CawExtPart* up = g_reg.at(caw::CawCategory::UpperBody, 0);
                if (up != nullptr) {
                    const u32 rec0 = static_cast<u32>(roster_record(ord, 0));
                    u8 un[0x40]{};
                    parts_unpack_host(static_cast<s32>(rec0 + kPackedLooksAt), un);
                    caw::CawLooks l = looks_of(un);
                    caw::CawExtLooks ext{};
                    ext[caw::CawCategory::UpperBody] = up->id;
                    g_saved.bind_unique(l, ext, g_reg, 0x0A01u, 0u);
                    // Write updated looks back into costume 0 so the binding key matches the packed record!
                    const auto packed = caw::pack_looks(l);
                    for (size_t pi = 0; pi < packed.size(); ++pi) nm::ref<u8>(rec0 + kPackedLooksAt + (u32)pi) = packed[pi];
                    g_saved_dirty = true;
                    say("qa-folder_sync: bound extended part %s (%s) to 0x0A01 costume 0",
                        up->uid.c_str(), up->label.c_str());
                }
            }
            native::roster_save_one(0x0A01);
            say("qa-folder_sync: saved QA TEST CAW to 0x0A01");
            // Now test rename to QA MEGA CAW on the same slot!
            for (s32 c = 0; c < 4; ++c) {
                const u32 rec = static_cast<u32>(roster_record(ord, c));
                if (!rec) continue;
                write_str(rec + (u32)nm::field::RosterRecord::name, "QA MEGA CAW", 0x15u);
                write_str(rec + (u32)nm::field::RosterRecord::short_name, "QA MEGA", 0x0Bu);
            }
            native::roster_save_one(0x0A01);
            say("qa-folder_sync: renamed 0x0A01 -> QA MEGA CAW and saved");
            arcade_quit_native();
        }
        return;
    }

    // Built-in CAW folder delete verification (--qa-caw=folder_sync_delete):
    // clears slot 0x0A01 and saves, verifying wrestlers\caw\qa_mega_caw cleanup.
    if (cli.caw_spec == "folder_sync_delete") {
        static int step = 0;
        if (static_cast<u32>(nm::costume_records()) == 0u) return;
        if (step++ < 30) return;
        if (step == 31) {
            const s32 ord = 0x41;
            for (s32 c = 0; c < 4; ++c) {
                const u32 rec = static_cast<u32>(roster_record(ord, c));
                if (!rec) continue;
                for (u32 i = 0; i < 0x31u; ++i) nm::ref<u8>(rec + i) = 0u;
            }
            native::roster_save_one(0x0A01);
            say("qa-folder_sync_delete: cleared 0x0A01 and saved");
            arcade_quit_native();
        }
        return;
    }

    // Built-in quick boot-and-quit check (--qa-caw=boot_check) for verifying scan() logs.
    if (cli.caw_spec == "boot_check") {
        static int step = 0;
        if (static_cast<u32>(nm::costume_records()) == 0u) return;
        if (++step >= 35) {
            say("qa-boot_check: clean boot complete");
            arcade_quit_native();
        }
        return;
    }

    // Built-in UI portrait verification scenario (--qa-caw=portraits --qa-out=<dir>):
    // navigates SmackDown Mall -> Edit Superstar -> Created Superstars grid, Jeff Jarrett's
    // grid tile, Jeff Jarrett's Profile page, and a stock wrestler's Profile page.
    if (cli.caw_spec == "portraits") {
        enum class PSt {
            Init, EnterSuperstar, MoveCreate, EnterCreate, SnapCaw, WaitSnapCaw,
            BackFromCreate, MoveEdit, EnterEdit, WaitEditGrid,
            GoJarrettPage, MoveJarrett, SnapJarrettGrid, WaitSnapJarrettGrid,
            GoStockPage, MoveStock, OpenStockProfile, SnapStockProfile, WaitSnapStockProfile,
            Done
        };
        static PSt pst = PSt::Init;
        static int wait = 0;
        static int jarrett_page = -1;
        static int jarrett_slot = -1;
        static int stock_page = 0;
        static int stock_slot = 1;
        static int move_step = 0;
        static std::filesystem::path out_dir;

        constexpr u16 kBtnA  = 0x8000u;
        constexpr u16 kBtnB  = 0x4000u;
        constexpr u16 kBtnDR = 0x0100u;
        constexpr u16 kBtnDD = 0x0400u;
        constexpr u16 kBtnDU = 0x0800u;
        constexpr u16 kBtnR  = 0x0010u;

        auto jump_to_page = [](int target_pg) {
            const s32 total = static_cast<s32>(nm::select_box_count());
            if (total <= 0) return;
            const s32 prev = (target_pg + total - 1) % total;
            nm::select_box() = prev;
            native::logic_core_detail::inject_press(kBtnR);
        };
        auto log_profile = [](const char* tag) {
            const u32 ed = nm::addr::editor_scratch_buf;
            const s32 sup = static_cast<s32>(nm::view::EditorStateView(ed).superstar());
            const u32 act = static_cast<u32>(nm::view::EditorStateView(ed).actors());
            const u8 wp = act ? static_cast<u8>(nm::view::SceneActorView(act).wanted_photo()) : 0xFFu;
            const u8 rp = act ? *P<u8>(act + 0x2EBu) : 0xFFu;
            say("qa-portraits [%s]: sup=0x%X wanted_photo(tier2)=%u rdram_photo=%u", tag, sup, (unsigned)wp, (unsigned)rp);
        };

        if (wait > 0) { --wait; return; }
        switch (pst) {
        case PSt::Init:
            out_dir = cli.qa_out.empty() ? std::filesystem::path("qa_portraits_out") : std::filesystem::path(cli.qa_out);
            { std::error_code ec; std::filesystem::create_directories(out_dir, ec); }
            wait = 50;
            pst = PSt::EnterSuperstar;
            return;
        case PSt::EnterSuperstar:
            native::logic_core_detail::inject_press(kBtnA);
            wait = 45;
            pst = PSt::MoveCreate;
            return;
        case PSt::MoveCreate:
            // On Superstar submenu: Row 0 = Edit Superstar, Row 1 = Create a Wrestler (mode 3, 0x8A01..0x8A12).
            native::logic_core_detail::inject_press(kBtnDD);
            wait = 20;
            pst = PSt::EnterCreate;
            return;
        case PSt::EnterCreate:
            native::logic_core_detail::inject_press(kBtnA);
            wait = 55;
            pst = PSt::SnapCaw;
            return;
        case PSt::SnapCaw:
            say("qa-portraits: snapping 01_caw_slots mode=%d pages=%d box0_id=0x%04X",
                static_cast<s32>(nm::select_mode()),
                static_cast<s32>(nm::select_box_count()),
                static_cast<u16>(nm::ptr<s16>(nm::addr::select_box_ids)[0]));
            arcade_view_request_shot((out_dir / "01_caw_slots.bmp").string());
            pst = PSt::WaitSnapCaw;
            return;
        case PSt::WaitSnapCaw:
            if (!arcade_view_shot_pending()) {
                native::logic_core_detail::inject_press(kBtnB);
                wait = 45;
                pst = PSt::BackFromCreate;
            }
            return;
        case PSt::BackFromCreate:
            pst = PSt::MoveEdit;
            return;
        case PSt::MoveEdit:
            native::logic_core_detail::inject_press(kBtnDU);
            wait = 20;
            pst = PSt::EnterEdit;
            return;
        case PSt::EnterEdit:
            native::logic_core_detail::inject_press(kBtnA);
            wait = 55;
            pst = PSt::WaitEditGrid;
            return;
        case PSt::WaitEditGrid: {
            const s32 total = static_cast<s32>(nm::select_box_count());
            jarrett_page = -1;
            jarrett_slot = -1;
            stock_page = 0;
            stock_slot = 1;
            for (s32 pg = 0; pg < total && pg < 64; ++pg) {
                const s32 cnt = static_cast<s32>(nm::ref<s16>(nm::addr::select_boxes + static_cast<u32>(pg * 0x16) + 2u));
                for (s32 i = 0; i < cnt && i < 9; ++i) {
                    const u16 id = static_cast<u16>(nm::ptr<s16>(nm::addr::select_box_ids)[pg * 11 + i]);
                    if (jarrett_page < 0 && id == 0x030Bu) { jarrett_page = pg; jarrett_slot = i; }
                    if (id == 0x0002u) { stock_page = pg; stock_slot = i; }  // Stone Cold Steve Austin
                }
            }
            say("qa-portraits: edit_grid pages=%d jarrett=(%d,%d) austin=(%d,%d)",
                total, jarrett_page, jarrett_slot, stock_page, stock_slot);
            pst = (jarrett_page >= 0) ? PSt::GoJarrettPage : PSt::GoStockPage;
            return;
        }
        case PSt::GoJarrettPage:
            jump_to_page(jarrett_page);
            move_step = 0;
            wait = 35;
            pst = PSt::MoveJarrett;
            return;
        case PSt::MoveJarrett: {
            const u32 ed = nm::addr::editor_scratch_buf;
            const s32 cur = static_cast<s32>(nm::view::EditorPageView(nm::view::EditorStateView(ed).page()).cursor());
            if (cur == jarrett_slot || move_step > 12) {
                wait = 30;
                pst = PSt::SnapJarrettGrid;
            } else {
                ++move_step;
                const int cur_r = cur / 3, cur_c = cur % 3;
                const int dst_r = jarrett_slot / 3, dst_c = jarrett_slot % 3;
                if (cur_r < dst_r) native::logic_core_detail::inject_press(kBtnDD);
                else if (cur_c < dst_c) native::logic_core_detail::inject_press(kBtnDR);
                else native::logic_core_detail::inject_press(kBtnDR);
                wait = 16;
            }
            return;
        }
        case PSt::SnapJarrettGrid:
            say("qa-portraits: snapping 02_jarrett_grid page=%d sup=0x%X",
                static_cast<s32>(nm::select_box()),
                static_cast<s32>(nm::view::EditorStateView(nm::addr::editor_scratch_buf).superstar()));
            arcade_view_request_shot((out_dir / "02_jarrett_grid.bmp").string());
            pst = PSt::WaitSnapJarrettGrid;
            return;
        case PSt::WaitSnapJarrettGrid:
            if (!arcade_view_shot_pending()) {
                pst = PSt::GoStockPage;
            }
            return;
        case PSt::GoStockPage:
            if (static_cast<s32>(nm::select_box()) != stock_page) {
                jump_to_page(stock_page);
                wait = 35;
            }
            move_step = 0;
            pst = PSt::MoveStock;
            return;
        case PSt::MoveStock: {
            const u32 ed = nm::addr::editor_scratch_buf;
            const s32 cur = static_cast<s32>(nm::view::EditorPageView(nm::view::EditorStateView(ed).page()).cursor());
            if (cur == stock_slot || move_step > 12) {
                wait = 25;
                pst = PSt::OpenStockProfile;
            } else {
                ++move_step;
                const int cur_r = cur / 3, cur_c = cur % 3;
                const int dst_r = stock_slot / 3, dst_c = stock_slot % 3;
                if (cur_r < dst_r) native::logic_core_detail::inject_press(kBtnDD);
                else if (cur_c < dst_c) native::logic_core_detail::inject_press(kBtnDR);
                else native::logic_core_detail::inject_press(kBtnDR);
                wait = 16;
            }
            return;
        }
        case PSt::OpenStockProfile:
            native::logic_core_detail::inject_press(kBtnA);
            wait = 70;
            pst = PSt::SnapStockProfile;
            return;
        case PSt::SnapStockProfile:
            log_profile("stock_profile");
            arcade_view_request_shot((out_dir / "03_profile_stock.bmp").string());
            pst = PSt::WaitSnapStockProfile;
            return;
        case PSt::WaitSnapStockProfile:
            if (!arcade_view_shot_pending()) {
                say("qa-portraits: complete -> %s", out_dir.string().c_str());
                pst = PSt::Done;
                arcade_quit_native();
            }
            return;
        case PSt::Done:
            return;
        }
    }

    load_once();
    if (!g_on) {
        say("qa-caw: no CAW parts loaded; exiting");
        arcade_quit_native();
        return;
    }

    struct SweepJob {
        caw::CawCategory cat;
        size_t idx;
        const caw::CawExtPart* part;
        std::string front_file;
        std::string back_file;
    };
    enum class St { Init, Warmup, Load, WaitLoad, SnapFront, WaitFront, TurnBack, WaitBack, Done };
    static St st = St::Init;
    static std::vector<SweepJob> jobs;
    static size_t job_i = 0;
    static int frames = 0;
    static int load_frames = 0;
    static std::filesystem::path out_dir;

    auto sanitize = [](const std::string& s) {
        std::string o;
        o.reserve(s.size());
        for (char c : s) {
            if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) o.push_back(c);
            else if (c == ' ' || c == '-' || c == '_') { if (!o.empty() && o.back() != '_') o.push_back('_'); }
        }
        while (!o.empty() && o.back() == '_') o.pop_back();
        return o.empty() ? std::string("part") : o;
    };

    auto lock_actor = [](s32 facing) {
        const u32 ed = nm::addr::editor_scratch_buf;
        const u32 actor = static_cast<u32>(nm::view::EditorStateView(ed).actors());
        if (actor) {
            nm::view::SceneActorView(actor).x() = 80.0f;
            nm::view::SceneActorView(actor).y() = 55.0f;
            nm::view::SceneActorView(actor).z() = -700.0f;
            nm::view::SceneActorView(actor).facing() = facing;
        }
        nm::view::EditorStateView(ed).actor_draw_flags() = 4;
    };

    if (st == St::Init) {
        caw::CawMenuFilter filt;
        filt.skeleton = caw::CawSkeleton::NoMercy;
        out_dir = cli.qa_out.empty() ? std::filesystem::path("qa_caw_out") : std::filesystem::path(cli.qa_out);
        std::error_code ec;
        std::filesystem::create_directories(out_dir, ec);

        // Parse comma-separated spec entries: <category>[:<count>] or <category>:<start>:<count>
        size_t pos = 0;
        while (pos < cli.caw_spec.size()) {
            size_t comma = cli.caw_spec.find(',', pos);
            std::string tok = cli.caw_spec.substr(pos, comma == std::string::npos ? std::string::npos : comma - pos);
            pos = (comma == std::string::npos) ? cli.caw_spec.size() : comma + 1;
            if (tok.empty()) continue;

            std::vector<std::string> parts_tok;
            size_t p2 = 0;
            while (p2 <= tok.size()) {
                size_t c2 = tok.find(':', p2);
                parts_tok.push_back(tok.substr(p2, c2 == std::string::npos ? std::string::npos : c2 - p2));
                if (c2 == std::string::npos) break;
                p2 = c2 + 1;
            }
            const auto cat_opt = caw::category_from_key(parts_tok[0]);
            if (!cat_opt) {
                say("qa-caw: unknown category '%s'", parts_tok[0].c_str());
                continue;
            }
            const size_t avail = g_reg.count(*cat_opt, filt);
            size_t start_i = 0;
            size_t count_i = avail;
            if (parts_tok.size() == 2) {
                count_i = static_cast<size_t>(std::max(0, atoi(parts_tok[1].c_str())));
            } else if (parts_tok.size() >= 3) {
                start_i = static_cast<size_t>(std::max(0, atoi(parts_tok[1].c_str())));
                count_i = static_cast<size_t>(std::max(0, atoi(parts_tok[2].c_str())));
            }
            const size_t end_i = std::min(avail, start_i + count_i);
            for (size_t i = start_i; i < end_i; ++i) {
                if (const caw::CawExtPart* p = g_reg.at(*cat_opt, i, filt)) {
                    char stem[256];
                    snprintf(stem, sizeof stem, "%s_%02zu_%s",
                             caw::category_info(*cat_opt).key, i + 1, sanitize(p->label).c_str());
                    jobs.push_back(SweepJob{ *cat_opt, i, p, std::string(stem) + "_front.bmp", std::string(stem) + "_back.bmp" });
                }
            }
        }
        say("qa-caw: queued %zu items into %s (front=%d back=%d)", jobs.size(), out_dir.string().c_str(),
            (int)cli.view_front, (int)cli.view_back);
        if (jobs.empty()) {
            st = St::Done;
            return;
        }
        frames = 25;
        st = St::Warmup;
        return;
    }

    if (st == St::Warmup) {
        lock_actor(0x800);
        if (--frames <= 0) st = St::Load;
        return;
    }

    if (st == St::Load) {
        if (job_i >= jobs.size()) { st = St::Done; return; }
        const SweepJob& j = jobs[job_i];
        caw::CawLooks base{};
        base.v[static_cast<size_t>(caw::CawSlot::BodyType)] = 0;
        base.v[static_cast<size_t>(caw::CawSlot::Skin)] = 1;
        base.v[static_cast<size_t>(caw::CawSlot::RingAttire)] = 0;
        base.v[static_cast<size_t>(caw::CawSlot::UpperBody)] = 0;
        base.v[static_cast<size_t>(caw::CawSlot::Head)] = 0;
        base.v[static_cast<size_t>(caw::CawSlot::Face)] = 0;
        base.v[static_cast<size_t>(caw::CawSlot::Hair)] = 1;
        base.v[static_cast<size_t>(caw::CawSlot::HairColour)] = 1;
        base.v[static_cast<size_t>(caw::CawSlot::Boots)] = 1;
        const int part_slot = caw::category_info(j.cat).part_slot;
        if (part_slot >= 0 && part_slot < caw::kLooksFields) {
            base.v[static_cast<size_t>(part_slot)] = j.part->fallback;
        }

        caw::CawExtLooks ext{};
        ext.part[static_cast<size_t>(j.cat)] = j.part->id;

        g_qa_override_looks = base;
        g_qa_override_ext = ext;
        g_qa_override_active = true;
        g_qa_build_seen = false;

        const u32 ed = nm::addr::editor_scratch_buf;
        const u32 actor = static_cast<u32>(nm::view::EditorStateView(ed).actors());
        // Alternate superstar ID (1 vs 2) and clear slot 0 loaded cache so the preview model ALWAYS rebuilds fresh.
        const s32 dummy_sup = (job_i & 1u) ? 2 : 1;
        native::wh_clear_slot_loaded(0);
        if (actor) {
            nm::view::SceneActorView(actor).loaded_superstar() = -1;
        }
        nm::view::EditorStateView(ed).superstar() = dummy_sup;
        nm::view::EditorStateView(ed).costume() = 0;
        nm::view::EditorStateView(ed).state_264() = 1;
        lock_actor(0x800);
        frames = 0;
        load_frames = 0;
        st = St::WaitLoad;
        say("qa-caw [%zu/%zu] loading %s #%zu: %s (%s)", job_i + 1, jobs.size(),
            caw::category_info(j.cat).key, j.idx + 1, j.part->label.c_str(), caw::source_name(j.part->source));
        return;
    }

    if (st == St::WaitLoad) {
        lock_actor(0x800);
        load_frames++;
        // Fallback kick if editor preview state machine didn't start model slot 0 load within 15 frames.
        if (!g_qa_build_seen && load_frames == 15) {
            const s16 dummy_sup = (job_i & 1u) ? 2 : 1;
            *P<s16>(nm::addr::model_slot_ids) = dummy_sup;
            *P<s16>(nm::addr::model_slot_requested_costumes) = 0;
            *P<s8>(nm::addr::model_slot_load_states) = 0;
        }
        const bool slot_idle = (*P<s8>(nm::addr::model_slot_load_states) < 0) && (nm::preview_wait_frames() == 0);
        if ((g_qa_build_seen && slot_idle) || load_frames > 90) {
            if (++frames >= 18) {
                st = cli.view_front ? St::SnapFront : St::TurnBack;
                frames = 0;
            }
        }
        return;
    }

    if (st == St::SnapFront) {
        lock_actor(0x800);
        const auto p = (out_dir / jobs[job_i].front_file).string();
        arcade_view_request_shot(p);
        st = St::WaitFront;
        return;
    }

    if (st == St::WaitFront) {
        lock_actor(0x800);
        if (!arcade_view_shot_pending()) {
            if (cli.view_back) {
                lock_actor(0x000);
                frames = 20;
                st = St::TurnBack;
            } else {
                job_i++;
                st = St::Load;
            }
        }
        return;
    }

    if (st == St::TurnBack) {
        lock_actor(0x000);
        if (--frames <= 0) {
            const auto p = (out_dir / jobs[job_i].back_file).string();
            arcade_view_request_shot(p);
            st = St::WaitBack;
        }
        return;
    }

    if (st == St::WaitBack) {
        lock_actor(0x000);
        if (!arcade_view_shot_pending()) {
            job_i++;
            st = St::Load;
        }
        return;
    }

    if (st == St::Done) {
        static bool written = false;
        if (!written) {
            written = true;
            g_qa_override_active = false;
            auto esc = [](const std::string& s) {
                std::string o;
                for (char c : s) {
                    if (c == '"' || c == '\\') o.push_back('\\');
                    o.push_back(c);
                }
                return o;
            };
            std::ofstream mf(out_dir / "manifest.json", std::ios::binary | std::ios::trunc);
            mf << "[\n";
            for (size_t i = 0; i < jobs.size(); ++i) {
                const SweepJob& j = jobs[i];
                mf << "  {\"category\":\"" << caw::category_info(j.cat).key
                   << "\",\"index\":" << (j.idx + 1)
                   << ",\"id\":" << unsigned(j.part->id)
                   << ",\"source\":\"" << esc(caw::source_name(j.part->source))
                   << "\",\"label\":\"" << esc(j.part->label)
                   << "\",\"wrestler\":\"" << esc(j.part->wrestler)
                   << "\",\"fallback\":" << unsigned(j.part->fallback)
                   << ",\"front\":\"" << esc(cli.view_front ? j.front_file : "")
                   << "\",\"back\":\"" << esc(cli.view_back ? j.back_file : "") << "\"}"
                   << (i + 1 < jobs.size() ? "," : "") << "\n";
            }
            mf << "]\n";
            mf.close();
            say("qa-caw: finished %zu items -> %s", jobs.size(), (out_dir / "manifest.json").string().c_str());
            arcade_quit_native();
        }
    }
}

}  // namespace native

bool native_caw_hud(NativeCawHud& out) {
    std::lock_guard<std::mutex> g(native::g_hud_lock);
    out = native::g_hud;
    return out.on;
}
void native_caw_request(int what) { native::g_request.store(what); }
